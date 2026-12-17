#pragma once
#include <processor/Media.h>

namespace Engine::Media {
/// Set both chroma planes to neutral without modifying luma.
/// @throws Error InvalidArgument for an incomplete or odd-sized I420 picture.
void grayscale(VideoFrame&);

/// Multiply normalized samples by a finite nonnegative factor and clip to [-1, 1].
/// @throws Error InvalidArgument before mutation if any operand is invalid.
void applyGain(std::span<float>, float factor);
}
