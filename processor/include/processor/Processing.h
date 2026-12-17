#pragma once

#include <optional>
#include <processor/Media.h>

namespace Engine::Media {
/// Filter selection for a whole movie. By default both kinds of track pass through.
struct ProcessingOptions {
    bool grayscale { false }; ///< Decode, neutralize chroma and re-encode video.
    std::optional<float> gain { }; ///< Linear multiplier, or no audio transcoding.
};

/// Demux, filter selected tracks and return a new self-contained QuickTime file.
/// Untouched audio/video tracks retain their encoded packets. Ancillary metadata
/// and tracks are omitted. Gain requires contiguous AAC on its sample-rate clock.
/// @throws Error if a selected stream cannot be processed without changing timing.
Bytes processQuickTime(ByteView file, ProcessingOptions);
}
