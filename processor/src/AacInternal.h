#pragma once
#include "Binary.h"
#include <array>

namespace Engine::Media::Detail {
/// The long window advances by half its length every access unit.
constexpr unsigned hop = 1024;
/// Long-window scale factor band boundaries for 44.1 and 48 kHz (Table 45).
// clang-format off
constexpr std::array<unsigned, 50> bands {
    0, 4, 8, 12, 16, 20, 24, 28, 32, 36, 40, 48, 56, 64, 72, 80,
    88, 96, 108, 120, 132, 144, 160, 176, 196, 216, 240, 264, 292, 320, 352, 384,
    416, 448, 480, 512, 544, 576, 608, 640, 672, 704, 736, 768, 800, 832, 864, 896,
    928, 1024,
};
// clang-format on
/// Unquantized spectral lines for one channel.
using Spectrum = std::array<double, hop>;

/// Analyze two consecutive normalized PCM blocks with 50% overlap.
Spectrum analyze(std::span<const float> previous, std::span<const float> current, unsigned channel, unsigned channels);
/// Add the first half to the saved tail and replace the tail with the second.
void synthesize(Spectrum&, AudioFrame& tail, AudioFrame& output, unsigned channel, unsigned channels);

/// Decode a canonical table index. Book zero represents scale factor differences.
unsigned huffmanIndex(BitReader&, unsigned book);
/// Emit the shortest standard codeword for a symbol in a particular codebook.
void writeIndex(BitWriter&, unsigned book, unsigned index);
}
