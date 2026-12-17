#include "Validate.h"
#include <algorithm>
#include <cmath>
#include <processor/Filters.h>

namespace Engine::Media {
void grayscale(VideoFrame& frame)
{
    auto luma = Detail::lumaSize(frame);
    std::fill(frame.pixels.begin() + luma, frame.pixels.end(), 128);
}

void applyGain(std::span<float> pcm, float factor)
{
    Detail::require(std::isfinite(factor) && factor >= 0, ErrorCode::InvalidArgument, "Expected nonnegative finite gain");
    Detail::require(std::ranges::all_of(pcm, [](float value) { return std::isfinite(value); }), ErrorCode::InvalidArgument, "Nonfinite PCM sample");
    for (auto& value : pcm)
        value = std::clamp(value * factor, -1.0f, 1.0f);
}
}
