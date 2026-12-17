#pragma once
#include <processor/Media.h>

namespace Engine::Media {
/// One unit-rate QuickTime edit. Empty edits delay the track presentation.
struct Edit {
    uint64_t movieDuration; ///< Duration in movie ticks.
    int64_t mediaStart; ///< Start in track ticks, or -1 for an empty edit.
    /// Compare both timelines without converting to seconds.
    bool operator==(const Edit&) const = default;
};

/// Configuration and decode-order samples for a single track.
struct Track {
    std::variant<AvcConfig, AacConfig> config; ///< Exactly one sample description.
    uint32_t timeScale; ///< Media ticks per second.
    std::vector<Packet> packets; ///< Decode time is the sum of prior durations.
    std::vector<Edit> edits { }; ///< Optional presentation mapping, in movie order.
    /// Compare configuration, clock, samples and presentation mapping.
    bool operator==(const Track&) const = default;
};

/// Audio and video tracks own their encoded samples independently of the file.
struct Movie {
    uint32_t timeScale; ///< Movie ticks per second, used by all edit lists.
    std::vector<Track> tracks; ///< Supported media tracks in file order.
    /// Compare the represented media independently of physical atom order.
    bool operator==(const Movie&) const = default;
};

/// Parse a complete self-contained, unfragmented QuickTime file.
/// Media payloads are copied but not decoded. Non-audio/video tracks are skipped.
/// @throws Error InvalidData for out-of-range tables, Unsupported for other profiles.
Movie demuxQuickTime(ByteView file);

/// Serialize all tracks to a self-contained MOV with 32-bit offsets and durations.
/// @throws Error for invalid timelines or files exceeding the writer limits.
Bytes muxQuickTime(const Movie&);
}
