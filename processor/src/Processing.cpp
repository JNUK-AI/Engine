#include "AacInternal.h"
#include <algorithm>
#include <cmath>
#include <processor/Aac.h>
#include <processor/Avc.h>
#include <processor/Filters.h>
#include <processor/Processing.h>
#include <processor/QuickTime.h>

namespace Engine::Media {
namespace {
    using namespace Detail;

    /// Preserve random access boundaries and the composition timeline.
    void convertPictureTrack(Track& track, const AvcConfig& config)
    {
        AvcDecoder decoder(config);
        AvcEncoder encoder(config.width, config.height);
        for (auto& packet : track.packets) {
            auto frame = decoder.decode(packet.data);
            grayscale(frame);
            auto replacement = encoder.encode(frame, packet.duration, packet.sync);
            replacement.compositionOffset = packet.compositionOffset;
            packet = std::move(replacement);
        }
        track.config = encoder.config();
    }

    /// Calculate the audible duration before adding delay. A short final block
    /// is represented by its duration, independently of its coded sample count.
    uint64_t audioDuration(const Track& track, AacConfig format)
    {
        require(track.timeScale == format.sampleRate, ErrorCode::Unsupported, "Gain requires a sample-rate track clock");
        uint64_t duration = 0;
        for (auto& packet : track.packets) {
            bool last = &packet == &track.packets.back();
            require(!packet.compositionOffset && (packet.duration == hop || (last && packet.duration < hop)), ErrorCode::Unsupported, "Gain requires contiguous AAC blocks");
            duration += packet.duration;
        }
        return duration;
    }

    /// An empty edit has no media position. Only real media starts advance by a hop.
    void compensateDelay(Track& track, uint64_t duration, uint32_t movieScale)
    {
        if (track.edits.empty()) {
            auto ticks = (duration * movieScale + track.timeScale - 1) / track.timeScale;
            track.edits.push_back({ ticks, 0 });
        }
        for (auto& edit : track.edits) {
            if (edit.mediaStart >= 0) {
                require(edit.mediaStart <= INT32_MAX - static_cast<int64_t>(hop), ErrorCode::Unsupported, "AAC edit start exceeds output range");
                edit.mediaStart += hop;
            }
        }
    }

    /// Decode the first packet even if the edit list hides it. Its overlap is
    /// needed by the next packet. Reuse this slot for new priming when possible.
    void convertSoundTrack(Track& track, AacConfig format, float gain, uint32_t movieScale)
    {
        auto duration = audioDuration(track, format);
        bool hidden = track.packets.size() > 1 && !track.edits.empty() && std::ranges::all_of(track.edits, [](auto& edit) {
            return edit.mediaStart == -1 || edit.mediaStart >= hop;
        });
        if (!hidden)
            compensateDelay(track, duration, movieScale);

        AacDecoder decoder(format);
        AacEncoder encoder(format);
        std::vector<Packet> packets;
        packets.reserve(track.packets.size() + !hidden);
        for (size_t i = 0; i < track.packets.size(); ++i) {
            auto samples = decoder.decode(track.packets[i].data);
            if (!i && hidden)
                continue;
            applyGain(samples, gain);
            packets.push_back(encoder.encode(samples));
        }
        packets.push_back(encoder.finish());
        packets.back().duration = track.packets.back().duration;
        track.packets = std::move(packets);
    }
}

Bytes processQuickTime(ByteView file, ProcessingOptions options)
{
    if (options.gain)
        require(std::isfinite(*options.gain) && *options.gain >= 0, ErrorCode::InvalidArgument, "Expected nonnegative finite gain");
    auto movie = demuxQuickTime(file);
    for (auto& track : movie.tracks) {
        if (auto* video = std::get_if<AvcConfig>(&track.config)) {
            if (options.grayscale)
                convertPictureTrack(track, *video);
        } else if (options.gain)
            convertSoundTrack(track, std::get<AacConfig>(track.config), *options.gain, movie.timeScale);
    }
    return muxQuickTime(movie);
}
}
