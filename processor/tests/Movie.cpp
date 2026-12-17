#include "Test.h"
#include <cmath>
#include <fstream>
#include <processor/Aac.h>
#include <processor/Avc.h>
#include <processor/Filters.h>
#include <processor/QuickTime.h>

namespace Test {
/// P07. Build matching two-block timelines with an explicit priming edit.
/// An optional path lets a caller retain the generated movie for inspection.
void outputMovie(const char* path)
{
    AvcEncoder video(18, 16);
    AacConfig audioFormat { 48000, 2 };
    AacEncoder audio(audioFormat);
    Track pictures { video.config(), 48000, { } };
    Track sound { audioFormat, 48000, { }, { { 2048, 1024 } } };
    VideoFrame frame { 18, 16, Bytes(432, 23) };
    grayscale(frame);
    AudioFrame samples(2048);
    for (unsigned i = 0; i < 1024; ++i) {
        samples[2 * i] = 0.5 * std::sin(0.13 * i);
        samples[2 * i + 1] = 0.3 * std::cos(0.25 * i);
    }
    applyGain(samples, 0.5);
    for (unsigned i = 0; i < 2; ++i) {
        pictures.packets.push_back(video.encode(frame, 1024));
        sound.packets.push_back(audio.encode(samples));
    }
    sound.packets.push_back(audio.finish());
    Movie movie { 48000, { pictures, sound } };
    auto bytes = muxQuickTime(movie);
    auto result = demuxQuickTime(bytes);
    check(result == movie);
    AvcDecoder playback(std::get<AvcConfig>(result.tracks[0].config));
    for (auto& packet : result.tracks[0].packets)
        check(playback.decode(packet.data).pixels == frame.pixels);
    AacDecoder decoder(std::get<AacConfig>(result.tracks[1].config));
    auto& packets = result.tracks[1].packets;
    decoder.decode(packets.front().data);
    for (unsigned i = 1; i < packets.size(); ++i) {
        auto decoded = decoder.decode(packets[i].data);
        double error = 0;
        for (unsigned j = 0; j < decoded.size(); ++j)
            error += std::pow(decoded[j] - samples[j], 2);
        check(error / samples.size() < 0.0001);
    }
    if (path) {
        std::ofstream stream(path, std::ios::binary | std::ios::noreplace);
        stream.write(reinterpret_cast<const char*>(bytes.data()), bytes.size());
        stream.close();
        check(stream.good());
    }
    movie.tracks[0].packets[0].compositionOffset = 10;
    movie.tracks[0].packets[1].compositionOffset = -10;
    check(demuxQuickTime(muxQuickTime(movie)) == movie);
    movie.tracks[0].packets[0].duration = 0;
    rejects(ErrorCode::InvalidArgument, [&] { muxQuickTime(movie); });
    rejects(ErrorCode::InvalidArgument, [] { muxQuickTime({ 0, { } }); });
}
}
