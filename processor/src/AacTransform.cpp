#include "AacInternal.h"
#include <cmath>
#include <complex>
#include <numbers>

namespace Engine::Media::Detail {
namespace {
    /// Double precision keeps rounding out of the quantizer input.
    using Complex = std::complex<double>;
    /// Two adjacent hops participate in one MDCT.
    constexpr unsigned length = hop * 2;
    /// Phase increment for the long sine window, in radians.
    constexpr double angularStep = std::numbers::pi / length;
    /// Convert normalized PCM to the transform's signed 16-bit amplitude units.
    constexpr double pcmScale = 32768;

    /// Precompute channel-independent rotations once, shared immutably by all streams.
    struct Rotations {
        std::array<Complex, hop> fft; ///< Negative roots of unity used by butterfly stages.
        std::array<Complex, hop> before; ///< Shift the input by half a frequency bin.
        std::array<Complex, hop> after; ///< Rotate the output to obtain DCT-IV coefficients.
        std::array<double, length> window; ///< Analysis and synthesis share the same symmetric window.

        Rotations()
        {
            for (unsigned i = 0; i < hop; ++i) {
                fft[i] = std::polar(1.0, -2 * angularStep * i);
                before[i] = std::polar(1.0, -angularStep * i);
                after[i] = std::polar(1.0, -angularStep * (i + 0.5));
            }
            for (unsigned i = 0; i < length; ++i)
                window[i] = std::sin(angularStep * (i + 0.5));
        }
    };

    /// Construct immutable tables on first use, independently of initialization order.
    const Rotations& rotations()
    {
        static const Rotations table;
        return table;
    }

    /// In-place radix-2 FFT. Input and output use natural index order.
    void transform(std::array<Complex, length>& data)
    {
        for (unsigned i = 1, reverse = 0; i < length; ++i) {
            unsigned bit = length >> 1;
            while (reverse & bit) {
                reverse ^= bit;
                bit >>= 1;
            }
            reverse |= bit;
            if (i < reverse)
                std::swap(data[i], data[reverse]);
        }
        for (unsigned width = 2; width <= length; width *= 2) {
            for (unsigned start = 0; start < length; start += width) {
                for (unsigned j = 0; j < width / 2; ++j) {
                    auto& even = data[start + j];
                    auto& odd = data[start + j + width / 2];
                    auto rotated = odd * rotations().fft[j * (length / width)];
                    odd = even - rotated;
                    even += rotated;
                }
            }
        }
    }

    /// A DCT-IV is its own inverse up to scale. The two half-bin shifts become
    /// complex rotations on either side of a zero-padded transform.
    void cosineTransform(Spectrum& values)
    {
        std::array<Complex, length> work { };
        for (unsigned i = 0; i < hop; ++i)
            work[i] = values[i] * rotations().before[i];
        transform(work);
        for (unsigned i = 0; i < hop; ++i)
            values[i] = (work[i] * rotations().after[i]).real();
    }

    /// Reflect the MDCT's half-block phase shift at odd cosine symmetries.
    void visitWindow(auto operation)
    {
        for (unsigned i = 0; i < length; ++i) {
            unsigned shifted = i + hop / 2;
            unsigned index = shifted;
            if (shifted >= length)
                index = shifted - length;
            else if (shifted >= hop)
                index = length - 1 - shifted;
            operation(i, index, shifted < hop ? rotations().window[i] : -rotations().window[i]);
        }
    }
}

Spectrum analyze(std::span<const float> previous, std::span<const float> current, unsigned channel, unsigned channels)
{
    Spectrum lines { };
    visitWindow([&](unsigned i, unsigned bin, double weight) {
        auto input = i < hop ? previous : current;
        lines[bin] += 2 * pcmScale * weight * input[(i % hop) * channels + channel];
    });
    cosineTransform(lines);
    return lines;
}

void synthesize(Spectrum& lines, AudioFrame& tail, AudioFrame& output, unsigned channel, unsigned channels)
{
    cosineTransform(lines);
    visitWindow([&](unsigned i, unsigned bin, double weight) {
        auto index = (i % hop) * channels + channel;
        auto sample = static_cast<float>(lines[bin] * weight / (hop * pcmScale));
        if (i < hop)
            output[index] = tail[index] + sample;
        else
            tail[index] = sample;
    });
}
}
