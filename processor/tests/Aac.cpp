#include "Test.h"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <numbers>
#include <processor/Aac.h>

namespace Test {
namespace {
    /// A complete AAC-LC single-channel element with max_sfb zero and ID_END.
    constexpr uint8_t silence[] { 0, 0xc8, 0, 7 };

    /// With gain 200 the first bin has unit amplitude after IMDCT and PCM normalization.
    void knownSpectrum()
    {
        AacDecoder decoder({ 48000, 1 });
        auto zero = decoder.decode(silence);
        check(zero == AudioFrame(1024));
        // Same first bin, packed separately with each of the eleven spectral
        // books. The expected waveform is independent of the encoder and FFT.
        const Bytes vectors[] {
            { 0x01, 0x90, 0x00, 0x84, 0x21, 0x0e },
            { 0x01, 0x90, 0x00, 0x88, 0x20, 0x5c },
            { 0x01, 0x90, 0x00, 0x8c, 0x21, 0x0e },
            { 0x01, 0x90, 0x00, 0x90, 0x20, 0xae },
            { 0x01, 0x90, 0x00, 0x94, 0x21, 0x2e },
            { 0x01, 0x90, 0x00, 0x98, 0x20, 0x21, 0xc0 },
            { 0x01, 0x90, 0x00, 0x9c, 0x21, 0x0e },
            { 0x01, 0x90, 0x00, 0xa0, 0x20, 0x67, 0x70 },
            { 0x01, 0x90, 0x00, 0xa4, 0x21, 0x0e },
            { 0x01, 0x90, 0x00, 0xa8, 0x20, 0x74, 0x5c },
            { 0x01, 0x90, 0x00, 0xac, 0x20, 0x50, 0x70 },
        };
        for (auto& vector : vectors) {
            auto one = AacDecoder({ 48000, 1 }).decode(vector);
            for (unsigned i = 0; i < 1024; ++i) {
                double angle = std::numbers::pi * (i + 0.5) / 2048;
                check(std::abs(one[i] - std::sin(angle) * std::cos(angle + std::numbers::pi / 4)) < 1e-6);
            }
        }
        rejects(ErrorCode::Unsupported, [&] { decoder.decode(Bytes { 0, 0xc8, 0x80, 7 }); });
        rejects(ErrorCode::InvalidData, [&] { decoder.decode(Bytes { 0, 0xc8, 0, 7, 0 }); });
    }

    /// Include the first and last blocks so a dropped tail or one-block shift fails.
    void measureTone(AacConfig format)
    {
        AacEncoder encoder(format);
        AacDecoder decoder(format);
        AudioFrame source;
        AudioFrame result;
        for (unsigned block = 0; block < 5; ++block) {
            AudioFrame samples(1024 * format.channels);
            for (unsigned i = 0; i < 1024; ++i)
                samples[i * format.channels] = 0.6 * std::sin(2 * std::numbers::pi * 997 * (block * 1024 + i) / format.sampleRate);
            source.insert(source.end(), samples.begin(), samples.end());
            auto packet = encoder.encode(samples);
            check(packet.data.size() <= 768u * format.channels && packet.duration == 1024);
            auto decoded = decoder.decode(packet.data);
            if (block)
                result.insert(result.end(), decoded.begin(), decoded.end());
        }
        auto tail = decoder.decode(encoder.finish().data);
        result.insert(result.end(), tail.begin(), tail.end());
        check(source.size() == result.size());
        double signal = 0;
        double noise = 0;
        for (size_t i = 0; i < source.size(); ++i) {
            if (format.channels == 2 && i % 2)
                check(!result[i]);
            signal += source[i] * source[i];
            noise += std::pow(source[i] - result[i], 2);
        }
        double snr = 10 * std::log10(signal / noise);
        std::cout << format.sampleRate << " Hz tone SNR " << snr << " dB\n";
        check(snr > 35);
    }
}

void sound()
{
    knownSpectrum();
    measureTone({ 48000, 1 });
    measureTone({ 44100, 2 });
    rejects(ErrorCode::Unsupported, [] { AacDecoder surround({ 48000, 6 }); });
    rejects(ErrorCode::Unsupported, [] { AacEncoder lowRate({ 8000, 1 }); });
}

void audioLifecycle()
{
    AacEncoder encoder({ 48000, 1 });
    rejects(ErrorCode::InvalidState, [&] { encoder.finish(); });
    rejects(ErrorCode::InvalidArgument, [&] { encoder.encode(AudioFrame(1023)); });
    AacDecoder decoder({ 48000, 1 });
    AudioFrame input(1024, 0.3f);
    auto start = encoder.encode(input);
    decoder.decode(start.data);
    auto tail = encoder.finish();
    auto reference = decoder;
    for (size_t i = 0; i < tail.data.size(); ++i)
        rejects(ErrorCode::InvalidData, [&] { decoder.decode(ByteView(tail.data).first(i)); });
    check(decoder.decode(tail.data) == reference.decode(tail.data));
    rejects(ErrorCode::InvalidState, [&] { encoder.finish(); });
    rejects(ErrorCode::InvalidState, [&] { encoder.encode(input); });
}
}
