#pragma once
#include <processor/Media.h>

namespace Engine::Media::Detail {
/// Keep the public error category next to the condition that establishes it.
inline void require(bool condition, ErrorCode code, const char* message)
{
    if (!condition)
        throw Error(code, message);
}

/// Validate a complete I420 frame before deriving plane addresses.
inline size_t lumaSize(const VideoFrame& frame)
{
    size_t area = static_cast<size_t>(frame.width) * frame.height;
    bool even = !(frame.width % 2) && !(frame.height % 2);
    bool complete = area <= SIZE_MAX - area / 2 && frame.pixels.size() == area + area / 2;
    require(area && even && complete, ErrorCode::InvalidArgument, "Expected a complete even-sized I420 frame");
    return area;
}

/// Validate the AudioSpecificConfig subset shared by the container and codecs.
inline void checkAudioFormat(AacConfig format)
{
    require((format.channels == 1 || format.channels == 2) && (format.sampleRate == 44100 || format.sampleRate == 48000), ErrorCode::Unsupported, "Expected 44.1 or 48 kHz mono or stereo AAC-LC");
}
}
