#include "AacInternal.h"
#include <algorithm>
#include <cmath>
#include <processor/Aac.h>

namespace Engine::Media {
namespace {
    using namespace Detail;
    /// Signed spectral levels bounded to the AAC escape range.
    using Quantized = std::array<int, hop>;

    /// Encode magnitudes beyond codebook 11's last literal as unary width and suffix.
    void writeEscape(BitWriter& bits, unsigned magnitude)
    {
        if (magnitude < 16)
            return;
        unsigned width = std::bit_width(magnitude) - 1;
        bits.write((1u << (width - 4)) - 1, width - 4);
        bits.write(0, 1);
        bits.write(magnitude, width);
    }

    /// Book 11 packs two absolute values in radix 17, followed by signs and escapes.
    void writePair(BitWriter& bits, int left, int right)
    {
        auto index = 17 * std::min(16, std::abs(left)) + std::min(16, std::abs(right));
        writeIndex(bits, 11, index);
        for (int value : { left, right }) {
            if (value)
                bits.write(value < 0, 1);
        }
        writeEscape(bits, std::abs(left));
        writeEscape(bits, std::abs(right));
    }

    /// One escape-book section spans all non-trailing bands. A silent channel
    /// needs no sections. Scale factor deltas are zero for uniform quantization.
    void writeChannel(BitWriter& bits, const Quantized& values, unsigned gain)
    {
        unsigned end = hop;
        while (end && !values[end - 1])
            --end;
        unsigned count = std::ranges::lower_bound(bands, end) - bands.begin();
        bits.write(gain, 8);
        bits.write(0, 4); // Reserved bit, ONLY_LONG_SEQUENCE, sine shape.
        bits.write(count, 6);
        bits.write(0, 1); // Prediction is absent in LC.
        if (count) {
            bits.write(11, 4);
            if (count >= 31)
                bits.write(31, 5);
            bits.write(count % 31, 5);
            for (unsigned i = 0; i < count; ++i)
                writeIndex(bits, 0, 60);
        }
        bits.write(0, 3); // No pulse, TNS or gain control.
        for (unsigned i = 0; i < bands[count]; i += 2)
            writePair(bits, values[i], values[i + 1]);
    }

    /// Search for a fine quantizer that fits the LC per-channel buffer. Leave
    /// room for element IDs, the common-window bit, ID_END and byte alignment.
    void fitChannel(BitWriter& bits, const Spectrum& spectrum)
    {
        Quantized best { };
        unsigned low = 0;
        unsigned high = 255;
        while (low < high) {
            unsigned gain = (low + high) / 2;
            double step = std::exp2((static_cast<double>(gain) - 100) / 4);
            Quantized trial { };
            bool fits = true;
            for (unsigned i = 0; i < hop; ++i) {
                double level = std::pow(std::abs(spectrum[i]) / step, 0.75) + 0.4054;
                if (level >= 8192) {
                    fits = false;
                    break;
                }
                trial[i] = static_cast<int>(std::copysign(level, spectrum[i]));
            }
            if (fits) {
                BitWriter scratch;
                writeChannel(scratch, trial, gain);
                fits = scratch.size() <= 6120;
            }
            if (fits) {
                high = gain;
                best = trial;
            } else
                low = gain + 1;
        }
        writeChannel(bits, best, high);
    }
}

AacEncoder::AacEncoder(AacConfig config)
    : m_config(config)
{
    checkAudioFormat(config);
}

Packet AacEncoder::encode(std::span<const float> samples)
{
    require(!m_drained, ErrorCode::InvalidState, "AAC encoder already drained");
    unsigned channels = m_config.channels;
    require(samples.size() == hop * channels, ErrorCode::InvalidArgument, "Expected 1024 PCM samples per channel");
    auto normalized = [](float sample) { return std::abs(sample) <= 1; };
    require(std::ranges::all_of(samples, normalized), ErrorCode::InvalidArgument, "Expected PCM samples within [-1, 1]");
    AudioFrame silence;
    if (m_previous.empty())
        silence.resize(samples.size());
    BitWriter bits;
    bits.write(channels - 1, 3);
    bits.write(0, 4);
    if (channels == 2)
        bits.write(0, 1); // Independent channel windows.
    for (unsigned i = 0; i < channels; ++i)
        fitChannel(bits, analyze(m_previous.empty() ? silence : m_previous, samples, i, channels));
    bits.write(7, 3);
    m_previous.assign(samples.begin(), samples.end());
    return { bits.finish(), hop };
}

Packet AacEncoder::finish()
{
    require(!m_previous.empty() && !m_drained, ErrorCode::InvalidState, "Expected undrained AAC input");
    auto tail = encode(AudioFrame(m_previous.size()));
    m_drained = true;
    return tail;
}
}
