#include "Binary.h"
#include <algorithm>
#include <processor/QuickTime.h>
#include <string_view>

namespace Engine::Media {
namespace {
    using namespace Detail;

    /// Assemble nested atoms in one buffer. Backpatch sizes after each body so
    /// offsets are always relative to the beginning of the file.
    class Writer {
    public:
        /// Append the low bytes of a field in file order.
        void number(uint64_t value, unsigned width = 4) { appendNumber(m_data, value, width); }
        /// Reserve cleared bytes for timestamps, flags or unused fields.
        void zeros(size_t count) { m_data.insert(m_data.end(), count, 0); }
        /// Append a four-character type verbatim, including spaces.
        void tag(std::string_view value) { m_data.insert(m_data.end(), value.begin(), value.end()); }
        /// Current absolute offset for chunk tables and atom backpatching.
        size_t position() const { return m_data.size(); }
        /// Transfer the completed file to the caller.
        Bytes finish() { return std::move(m_data); }

        /// Reject media that cannot fit in the writer's offset width.
        void append(ByteView bytes)
        {
            require(bytes.size() <= UINT32_MAX - position(), ErrorCode::Unsupported, "MOV exceeds 32-bit output limit");
            m_data.insert(m_data.end(), bytes.begin(), bytes.end());
        }

        /// Nest one atom and fill its inclusive size after its children.
        void atom(std::string_view type, auto body)
        {
            auto start = position();
            zeros(4);
            tag(type);
            body();
            require(position() <= UINT32_MAX, ErrorCode::Unsupported, "MOV exceeds 32-bit output limit");
            auto size = position() - start;
            for (unsigned i = 0; i < 4; ++i)
                m_data[start + i] = size >> (24 - 8 * i);
        }

        /// Prefix a payload with a one-byte version and three flag bytes.
        void fullAtom(std::string_view type, auto body, uint32_t versionAndFlags = 0)
        {
            atom(type, [&] {
                number(versionAndFlags);
                body();
            });
        }

    private:
        Bytes m_data; ///< Atom positions remain absolute across reallocations.
    };

    /// Values that must agree across the movie, track, and media headers.
    struct Layout {
        uint32_t offset; ///< Absolute position of the track's single chunk.
        uint32_t mediaDuration; ///< Sum of decode durations in track ticks.
        uint32_t movieDuration; ///< Edited presentation duration in movie ticks.
    };

    /// Validate version-zero fields and round unedited duration up to the next movie tick.
    Layout layout(const Track& track, uint32_t movieScale, size_t offset)
    {
        require(track.timeScale && !track.packets.empty(), ErrorCode::InvalidArgument, "Empty track or invalid time scale");
        uint64_t mediaDuration = 0;
        for (auto& packet : track.packets) {
            require(!packet.data.empty() && packet.duration, ErrorCode::InvalidArgument, "Empty packet or zero duration");
            mediaDuration += packet.duration;
            require(mediaDuration < UINT32_MAX, ErrorCode::Unsupported, "Media duration requires a version 1 header");
        }
        uint64_t duration = 0;
        if (track.edits.empty())
            duration = (mediaDuration * movieScale + track.timeScale - 1) / track.timeScale;
        for (auto& edit : track.edits) {
            require(edit.mediaStart >= -1 && edit.mediaStart <= INT32_MAX && edit.movieDuration && edit.movieDuration < UINT32_MAX - duration, ErrorCode::InvalidArgument, "Invalid version 0 edit");
            duration += edit.movieDuration;
        }
        require(duration < UINT32_MAX && offset <= UINT32_MAX, ErrorCode::Unsupported, "Track exceeds 32-bit limits");
        return { static_cast<uint32_t>(offset), static_cast<uint32_t>(mediaDuration), static_cast<uint32_t>(duration) };
    }

    /// QuickTime stores the identity matrix using 16.16 and 2.30 fixed-point values.
    void identity(Writer& writer)
    {
        writer.number(65536);
        writer.zeros(12);
        writer.number(65536);
        writer.zeros(12);
        writer.number(1 << 30);
    }

    /// Set normal playback rate, unity volume and no display transformation.
    void movieHeader(Writer& writer, uint32_t scale, uint32_t duration, uint32_t nextTrack)
    {
        writer.fullAtom("mvhd", [&] {
            writer.zeros(8);
            writer.number(scale);
            writer.number(duration);
            writer.number(65536);
            writer.number(256, 2);
            writer.zeros(10);
            identity(writer);
            writer.zeros(24);
            writer.number(nextTrack);
        });
    }

    /// Record display size and an optional unit-rate presentation timeline.
    void trackHeader(Writer& writer, const Track& track, uint32_t id, uint32_t duration)
    {
        auto* video = std::get_if<AvcConfig>(&track.config);
        writer.fullAtom("tkhd", [&] {
        writer.zeros(8);
        writer.number(id);
        writer.zeros(4);
        writer.number(duration);
        writer.zeros(12);
        writer.number(video ? 0 : 256, 2);
        writer.zeros(2);
        identity(writer);
        writer.number(video ? static_cast<uint32_t>(video->width) << 16 : 0);
        writer.number(video ? static_cast<uint32_t>(video->height) << 16 : 0); }, 7);
        if (track.edits.empty())
            return;
        writer.atom("edts", [&] {
            writer.fullAtom("elst", [&] {
                writer.number(track.edits.size());
                for (auto& edit : track.edits) {
                    writer.number(edit.movieDuration);
                    writer.number(edit.mediaStart);
                    writer.number(65536);
                }
            });
        });
    }

    /// Store the AVC decoder record after the fixed-size visual sample entry.
    void videoDescription(Writer& writer, const AvcConfig& config)
    {
        require(config.width && config.height && config.avcC.size() >= 7 && config.avcC[0] == 1, ErrorCode::InvalidArgument, "Invalid AVC description");
        writer.atom("avc1", [&] {
            writer.zeros(6);
            writer.number(1, 2);
            writer.zeros(16);
            writer.number(config.width, 2);
            writer.number(config.height, 2);
            writer.number(72 << 16);
            writer.number(72 << 16);
            writer.zeros(4);
            writer.number(1, 2);
            writer.zeros(32);
            writer.number(24, 2);
            writer.number(0xffff, 2);
            writer.atom("avcC", [&] { writer.append(config.avcC); });
        });
    }

    /// One AAC-LC AudioSpecificConfig, nested inside DecoderConfigDescriptor
    /// and ES_Descriptor. Descriptor lengths exclude their own tag and length.
    void audioDescription(Writer& writer, AacConfig config)
    {
        checkAudioFormat(config);
        writer.atom("mp4a", [&] {
            writer.zeros(6);
            writer.number(1, 2);
            writer.zeros(8);
            writer.number(config.channels, 2);
            writer.number(16, 2);
            writer.zeros(4);
            writer.number(config.sampleRate << 16);
            writer.fullAtom("esds", [&] {
                writer.number(0x0319, 2);
                writer.number(1, 2);
                writer.zeros(1);
                writer.number(0x04114015);
                writer.number(768 * config.channels, 3);
                writer.zeros(8);
                writer.number(0x0502, 2);
                unsigned frequencyIndex = config.sampleRate == 48000 ? 3 : 4;
                writer.number((2 << 11) | (frequencyIndex << 7) | (config.channels << 3), 2);
                writer.number(0x060102, 3);
            });
        });
    }

    /// Collapse consecutive equal durations or offsets into one timing run.
    void writeTiming(Writer& writer, const Track& track, bool composition)
    {
        auto& packets = track.packets;
        bool negative = std::ranges::any_of(packets, [](auto& p) { return p.compositionOffset < 0; });
        if (composition && std::ranges::all_of(packets, [](auto& p) { return !p.compositionOffset; }))
            return;
        auto value = [&](size_t index) {
            auto& packet = packets[index];
            if (!composition)
                return static_cast<int64_t>(packet.duration);
            int64_t limit = negative ? int64_t(INT32_MAX) : int64_t(UINT32_MAX);
            require(packet.compositionOffset >= INT32_MIN && packet.compositionOffset <= limit, ErrorCode::InvalidArgument, "Unrepresentable composition offset");
            return packet.compositionOffset;
        };
        writer.fullAtom(composition ? "ctts" : "stts", [&] {
        unsigned runs = 1;
        for (size_t i = 1; i < packets.size(); ++i)
            runs += value(i) != value(i - 1);
        writer.number(runs);
        size_t start = 0;
        for (size_t i = 1; i <= packets.size(); ++i) {
            if (i == packets.size() || value(i) != value(start)) {
                writer.number(i - start);
                writer.number(value(start));
                start = i;
            }
        } }, composition && negative ? 1 << 24 : 0);
    }

    /// Describe one contiguous chunk, eliding redundant sizes and sync flags.
    void sampleTable(Writer& writer, const Track& track, uint32_t offset)
    {
        writer.fullAtom("stsd", [&] {
            writer.number(1);
            if (auto* video = std::get_if<AvcConfig>(&track.config))
                videoDescription(writer, *video);
            else
                audioDescription(writer, std::get<AacConfig>(track.config));
        });
        writeTiming(writer, track, false);
        writeTiming(writer, track, true);
        auto& packets = track.packets;
        auto count = std::ranges::count(packets, true, &Packet::sync);
        if (static_cast<size_t>(count) != packets.size()) {
            writer.fullAtom("stss", [&] {
                writer.number(count);
                for (size_t i = 0; i < packets.size(); ++i) {
                    if (packets[i].sync)
                        writer.number(i + 1);
                }
            });
        }
        writer.fullAtom("stsc", [&] {
            writer.number(1);
            writer.number(1);
            writer.number(packets.size());
            writer.number(1);
        });
        writer.fullAtom("stsz", [&] {
            auto size = packets.front().data.size();
            bool fixed = std::ranges::all_of(packets, [&](auto& packet) { return packet.data.size() == size; });
            writer.number(fixed ? size : 0);
            writer.number(packets.size());
            if (!fixed) {
                for (auto& packet : packets)
                    writer.number(packet.data.size());
            }
        });
        writer.fullAtom("stco", [&] {
            writer.number(1);
            writer.number(offset);
        });
    }

    /// Write a QuickTime component handler with an empty Pascal name.
    void handler(Writer& writer, std::string_view type, std::string_view subtype)
    {
        writer.fullAtom("hdlr", [&] {
            writer.tag(type);
            writer.tag(subtype);
            writer.zeros(13);
        });
    }

    /// Bind the media clock and sample table to a self-contained data reference.
    void media(Writer& writer, const Track& track, Layout info)
    {
        bool video = std::holds_alternative<AvcConfig>(track.config);
        writer.fullAtom("mdhd", [&] {
            writer.zeros(8);
            writer.number(track.timeScale);
            writer.number(info.mediaDuration);
            writer.zeros(4);
        });
        handler(writer, "mhlr", video ? "vide" : "soun");
        writer.atom("minf", [&] {
            if (video)
                writer.fullAtom("vmhd", [&] { writer.zeros(8); }, 1);
            else
                writer.fullAtom("smhd", [&] { writer.zeros(4); });
            handler(writer, "dhlr", "alis");
            writer.atom("dinf", [&] {
                writer.fullAtom("dref", [&] {
                    writer.number(1);
                    writer.fullAtom("alis", [] { }, 1);
                });
            });
            writer.atom("stbl", [&] { sampleTable(writer, track, info.offset); });
        });
    }
}

Bytes muxQuickTime(const Movie& movie)
{
    require(movie.timeScale && !movie.tracks.empty(), ErrorCode::InvalidArgument, "Empty movie or invalid time scale");
    Writer writer;
    writer.atom("ftyp", [&] {
        writer.tag("qt  ");
        writer.zeros(4);
        writer.tag("qt  ");
    });
    std::vector<Layout> layouts;
    uint32_t duration = 0;
    size_t remaining = 1000000;
    writer.atom("mdat", [&] {
        for (auto& track : movie.tracks) {
            require(track.packets.size() <= remaining, ErrorCode::Unsupported, "Movie exceeds packet limit");
            remaining -= track.packets.size();
            auto info = layout(track, movie.timeScale, writer.position());
            layouts.push_back(info);
            duration = std::max(duration, info.movieDuration);
            for (auto& packet : track.packets)
                writer.append(packet.data);
        }
    });
    writer.atom("moov", [&] {
        movieHeader(writer, movie.timeScale, duration, movie.tracks.size() + 1);
        for (size_t i = 0; i < movie.tracks.size(); ++i) {
            writer.atom("trak", [&] {
                trackHeader(writer, movie.tracks[i], i + 1, layouts[i].movieDuration);
                writer.atom("mdia", [&] { media(writer, movie.tracks[i], layouts[i]); });
            });
        }
    });
    return writer.finish();
}
}
