#include "Binary.h"
#include <algorithm>
#include <optional>
#include <processor/QuickTime.h>
#include <string_view>

namespace Engine::Media {
namespace {
    using namespace Detail;
    /// Four raw characters, including significant trailing spaces.
    using Tag = std::string_view;

    /// Atom sizes include their own header. Size zero extends to the enclosing end.
    struct Atom {
        Tag type; ///< Type code borrowed from the file.
        ByteView contents; ///< Payload limited to the declared size.
    };

    /// Preserve spaces and embedded zeros in the four-character code.
    Tag tag(Reader& reader)
    {
        return { reinterpret_cast<const char*>(reader.take(4).data()), 4 };
    }

    /// Consume one complete atom with a standard or extended size.
    Atom nextAtom(Reader& reader)
    {
        uint64_t size = reader.integer();
        auto type = tag(reader);
        if (!size)
            return { type, reader.take(reader.remaining()) };
        unsigned header = 8;
        if (size == 1) {
            size = reader.number(8);
            header = 16;
        }
        require(size >= header && size - header <= reader.remaining(), ErrorCode::InvalidData, "Atom exceeds parent");
        return { type, reader.take(size - header) };
    }

    /// Scan only direct children. Duplicate singleton atoms are ambiguous.
    std::optional<ByteView> findAtom(ByteView parent, Tag type)
    {
        Reader reader(parent);
        std::optional<ByteView> result;
        while (reader.remaining()) {
            auto atom = nextAtom(reader);
            if (atom.type == type) {
                require(!result, ErrorCode::InvalidData, "Duplicate singleton atom");
                result = atom.contents;
            }
        }
        return result;
    }

    /// Require a singleton child at the current nesting depth.
    ByteView child(ByteView parent, Tag type)
    {
        auto result = findAtom(parent, type);
        require(result.has_value(), ErrorCode::InvalidData, "Missing required QuickTime atom");
        return *result;
    }

    /// Consume the full-atom prefix and check the supported versions.
    unsigned version(Reader& reader, unsigned maximum = 0)
    {
        unsigned value = reader.byte();
        reader.take(3);
        require(value <= maximum, ErrorCode::Unsupported, "Unsupported QuickTime atom version");
        return value;
    }

    /// Read either media or movie timing after both creation timestamps.
    uint32_t timeScale(ByteView header)
    {
        Reader reader(header);
        unsigned width = version(reader, 1) ? 8 : 4;
        reader.take(2 * width);
        auto scale = reader.integer();
        reader.take(width);
        require(scale, ErrorCode::InvalidData, "Zero time scale");
        return scale;
    }

    /// Counted table lengths must match exactly before any allocation or expansion.
    uint32_t entries(Reader& reader, unsigned stride)
    {
        auto count = reader.integer();
        require(static_cast<uint64_t>(count) * stride == reader.remaining(), ErrorCode::InvalidData, "Invalid table size");
        return count;
    }

    /// Preserve gaps and priming trims in their native clock domains.
    std::vector<Edit> readEdits(ByteView track)
    {
        auto edits = findAtom(track, "edts");
        if (!edits)
            return { };
        Reader reader(child(*edits, "elst"));
        unsigned width = version(reader, 1) ? 8 : 4;
        auto count = entries(reader, width * 2 + 4);
        std::vector<Edit> result;
        for (unsigned i = 0; i < count; ++i) {
            auto duration = reader.number(width);
            int64_t start = width == 8 ? static_cast<int64_t>(reader.number(8)) : static_cast<int32_t>(reader.integer());
            require(start >= -1 && duration, ErrorCode::InvalidData, "Invalid edit interval");
            require(reader.integer() == 65536, ErrorCode::Unsupported, "Non-unit edit rate");
            result.push_back({ duration, start });
        }
        return result;
    }

    /// MPEG-4 descriptors use one to four seven-bit length groups.
    Reader descriptor(Reader& source, unsigned expected)
    {
        require(source.byte() == expected, ErrorCode::Unsupported, "Unexpected elementary stream descriptor");
        unsigned size = 0;
        for (unsigned i = 0; i < 4; ++i) {
            auto byte = source.byte();
            size = (size << 7) | (byte & 127);
            if (!(byte & 128))
                return Reader(source.take(size));
        }
        throw Error(ErrorCode::InvalidData, "Oversized descriptor length");
    }

    /// Resolve ES descriptors directly or inside the QuickTime wave extension.
    AacConfig audioConfig(Reader& entry)
    {
        unsigned revision = entry.word();
        require(revision <= 1, ErrorCode::Unsupported, "Unsupported audio description version");
        entry.take(18 + 16 * revision);
        auto extensions = entry.take(entry.remaining());
        if (auto wave = findAtom(extensions, "wave"))
            extensions = *wave;
        Reader esds(child(extensions, "esds"));
        version(esds);
        auto stream = descriptor(esds, 3);
        stream.take(2);
        auto flags = stream.byte();
        if (flags & 128)
            stream.take(2);
        if (flags & 64)
            stream.take(stream.byte());
        if (flags & 32)
            stream.take(2);
        auto decoder = descriptor(stream, 4);
        auto object = decoder.byte();
        require((object == 0x40 || object == 0x67) && (decoder.byte() >> 2) == 5, ErrorCode::Unsupported, "Expected MPEG AAC audio");
        decoder.take(11);
        auto setup = descriptor(decoder, 5);
        auto asc = setup.word();
        unsigned rate = (asc >> 7) & 15;
        require((asc >> 11) == 2 && (rate == 3 || rate == 4) && !(asc & 7), ErrorCode::Unsupported, "Expected AAC-LC AudioSpecificConfig");
        if (setup.remaining())
            require(setup.remaining() == 3 && setup.number(3) == 0x56e500, ErrorCode::Unsupported, "Unsupported AAC extension");
        AacConfig config { rate == 3 ? 48000u : 44100u, static_cast<uint16_t>((asc >> 3) & 15) };
        checkAudioFormat(config);
        return config;
    }

    /// Reject changes of sample format within one track.
    std::variant<AvcConfig, AacConfig> description(ByteView table, Tag handler)
    {
        Reader descriptions(child(table, "stsd"));
        version(descriptions);
        require(descriptions.integer() == 1, ErrorCode::Unsupported, "Expected one sample description");
        auto sample = nextAtom(descriptions);
        require(!descriptions.remaining(), ErrorCode::InvalidData, "Extra sample description data");
        Reader entry(sample.contents);
        entry.take(6);
        require(entry.word() == 1, ErrorCode::Unsupported, "Unsupported media reference");
        if (handler == "soun" && sample.type == "mp4a")
            return audioConfig(entry);
        require(handler == "vide" && sample.type == "avc1", ErrorCode::Unsupported, "Expected avc1 or mp4a");
        entry.take(16);
        auto width = entry.word();
        auto height = entry.word();
        entry.take(50);
        auto config = child(entry.take(entry.remaining()), "avcC");
        require(width && height && config.size() >= 7 && config[0] == 1, ErrorCode::InvalidData, "Invalid AVC description");
        return AvcConfig { width, height, Bytes(config.begin(), config.end()) };
    }

    /// Apply a timing run exactly once to each packet in decoding order.
    void timing(ByteView data, std::vector<Packet>& packets, bool composition)
    {
        Reader reader(data);
        bool signedOffsets = version(reader, composition ? 1 : 0);
        unsigned runs = entries(reader, 8);
        size_t position = 0;
        for (unsigned i = 0; i < runs; ++i) {
            auto length = reader.integer();
            int64_t value = reader.integer();
            if (signedOffsets)
                value = static_cast<int32_t>(value);
            require(length && length <= packets.size() - position && (composition || value), ErrorCode::InvalidData, "Invalid timing run");
            for (unsigned j = 0; j < length; ++j) {
                auto& packet = packets[position++];
                if (composition)
                    packet.compositionOffset = value;
                else
                    packet.duration = value;
            }
        }
        require(position == packets.size(), ErrorCode::InvalidData, "Missing sample times");
    }

    /// Map one-based sync indices onto the zero-based packet array.
    void syncSamples(ByteView data, std::vector<Packet>& packets)
    {
        Reader reader(data);
        version(reader);
        unsigned count = entries(reader, 4);
        for (auto& packet : packets)
            packet.sync = false;
        unsigned previous = 0;
        for (unsigned i = 0; i < count; ++i) {
            auto number = reader.integer();
            require(number > previous && number <= packets.size(), ErrorCode::InvalidData, "Invalid sync sample");
            packets[number - 1].sync = true;
            previous = number;
        }
    }

    /// File-relative half-open range of an mdat payload, excluding its header.
    struct Extent {
        uint64_t begin; ///< Absolute byte offset of the first media byte.
        uint64_t end; ///< First byte outside the payload.
    };

    /// Shared budgets prevent small tables from claiming arbitrarily many packet
    /// objects or copying the same bytes repeatedly across different tracks.
    struct Source {
        std::vector<Extent> chunks; ///< Claimed byte ranges for all media tracks.
        ByteView file; ///< Borrowed only while constructing the movie.
        std::vector<Extent> media; ///< Disjoint extents in increasing file order.
        size_t bytesLeft; ///< Remaining allowance for payload copies.
        unsigned samplesLeft { 1000000 }; ///< Aggregate allocation limit across tracks.

        /// Find the preceding extent start and verify the full range before copying.
        Bytes sample(uint64_t offset, uint32_t size)
        {
            auto range = std::ranges::upper_bound(media, offset, { }, &Extent::begin);
            require(range != media.begin(), ErrorCode::InvalidData, "Sample precedes media data");
            --range;
            require(size && size <= bytesLeft && offset < range->end && size <= range->end - offset, ErrorCode::InvalidData, "Sample outside media data");
            bytesLeft -= size;
            auto bytes = file.subspan(offset, size);
            return { bytes.begin(), bytes.end() };
        }
    };

    /// Expand the one-based stsc runs as chunks are consumed. Only the chunk ranges
    /// are retained for overlap checks. Each size and offset is read exactly once.
    void copyChunks(ByteView table, Source& source, Reader& sizes, uint32_t fixed, std::vector<Packet>& packets)
    {
        auto shortOffsets = findAtom(table, "stco");
        auto longOffsets = findAtom(table, "co64");
        require(shortOffsets.has_value() != longOffsets.has_value(), ErrorCode::InvalidData, "Expected one chunk offset table");
        Reader offsets(shortOffsets ? *shortOffsets : *longOffsets);
        version(offsets);
        unsigned width = shortOffsets ? 4 : 8;
        unsigned chunks = entries(offsets, width);
        Reader runs(child(table, "stsc"));
        version(runs);
        unsigned count = entries(runs, 12);
        require(count && count <= chunks && chunks <= packets.size() && runs.integer() == 1, ErrorCode::InvalidData, "Invalid first chunk");
        size_t index = 0;
        unsigned chunk = 1;
        for (unsigned i = 0; i < count; ++i) {
            auto perChunk = runs.integer();
            require(runs.integer() == 1, ErrorCode::Unsupported, "Sample description change");
            unsigned next = i + 1 < count ? runs.integer() : chunks + 1;
            require(perChunk && next > chunk && next <= chunks + 1 && (i + 1 == count || next <= chunks), ErrorCode::InvalidData, "Invalid chunk run");
            for (; chunk < next; ++chunk) {
                auto offset = offsets.number(width);
                auto begin = offset;
                require(perChunk <= packets.size() - index, ErrorCode::InvalidData, "Too many samples per chunk");
                for (unsigned j = 0; j < perChunk; ++j) {
                    auto size = fixed ? fixed : sizes.integer();
                    packets[index++].data = source.sample(offset, size);
                    offset += size;
                }
                source.chunks.push_back({ begin, offset });
            }
        }
        require(index == packets.size(), ErrorCode::InvalidData, "Missing sample locations");
    }

    /// Cross-check timing and chunk expansions against the authoritative size count.
    std::vector<Packet> readPackets(ByteView table, Source& source)
    {
        Reader sizes(child(table, "stsz"));
        version(sizes);
        auto fixed = sizes.integer();
        auto count = entries(sizes, fixed ? 0 : 4);
        require(count && count <= source.bytesLeft && (!fixed || count <= source.bytesLeft / fixed), ErrorCode::InvalidData, "Impossible sample count");
        require(count <= source.samplesLeft, ErrorCode::Unsupported, "Movie exceeds packet limit");
        source.samplesLeft -= count;
        std::vector<Packet> packets(count);
        timing(child(table, "stts"), packets, false);
        if (auto offsets = findAtom(table, "ctts"))
            timing(*offsets, packets, true);
        if (auto sync = findAtom(table, "stss"))
            syncSamples(*sync, packets);
        copyChunks(table, source, sizes, fixed, packets);
        return packets;
    }

    /// Local data can be implicit in older files. If a reference table is
    /// present, description index one must explicitly select the current file.
    void checkReferences(ByteView info)
    {
        auto container = findAtom(info, "dinf");
        if (!container)
            return;
        Reader references(child(*container, "dref"));
        version(references);
        require(references.integer() == 1, ErrorCode::Unsupported, "Expected one data reference");
        auto reference = nextAtom(references);
        require(!references.remaining(), ErrorCode::InvalidData, "Extra data references");
        Reader flags(reference.contents);
        require((reference.type == "alis" || reference.type == "url ") && flags.integer() == 1, ErrorCode::Unsupported, "External data reference");
    }

    /// Ignore non-media handlers while preserving the order of playable tracks.
    void readTrack(Movie& movie, ByteView track, Source& source)
    {
        auto media = child(track, "mdia");
        Reader handler(child(media, "hdlr"));
        handler.take(8);
        Tag type = tag(handler);
        if (type != "vide" && type != "soun")
            return;
        auto info = child(media, "minf");
        checkReferences(info);
        auto table = child(info, "stbl");
        movie.tracks.push_back({ description(table, type), timeScale(child(media, "mdhd")), readPackets(table, source), readEdits(track) });
    }

    /// Allow QuickTime as either the major or a compatible file brand.
    void checkBrand(ByteView data)
    {
        Reader brand(data);
        bool quickTime = tag(brand) == "qt  ";
        brand.take(4);
        while (brand.remaining()) {
            if (tag(brand) == "qt  ")
                quickTime = true;
        }
        require(quickTime, ErrorCode::Unsupported, "Expected QuickTime file brand");
    }
}

Movie demuxQuickTime(ByteView file)
{
    Source source { { }, file, { }, file.size() };
    Reader top(file);
    while (top.remaining()) {
        auto atom = nextAtom(top);
        require(atom.type != "moof", ErrorCode::Unsupported, "Fragmented media");
        if (atom.type == "mdat") {
            auto end = file.size() - top.remaining();
            source.media.push_back({ end - atom.contents.size(), end });
        }
    }
    auto metadata = child(file, "moov");
    require(!source.media.empty(), ErrorCode::InvalidData, "Missing media data");
    if (auto brand = findAtom(file, "ftyp"))
        checkBrand(*brand);
    require(!findAtom(metadata, "mvex"), ErrorCode::Unsupported, "Fragmented track metadata");
    Movie result { timeScale(child(metadata, "mvhd")), { } };
    Reader reader(metadata);
    while (reader.remaining()) {
        auto atom = nextAtom(reader);
        if (atom.type == "trak")
            readTrack(result, atom.contents, source);
    }
    require(!result.tracks.empty(), ErrorCode::Unsupported, "No audio or video tracks");
    std::ranges::sort(source.chunks, { }, &Extent::begin);
    for (size_t i = 1; i < source.chunks.size(); ++i)
        require(source.chunks[i - 1].end <= source.chunks[i].begin, ErrorCode::InvalidData, "Overlapping QuickTime chunks");
    return result;
}
}
