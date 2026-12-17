#include "Test.h"
#include <cmath>
#include <processor/Aac.h>
#include <processor/Avc.h>
#include <processor/Processing.h>
#include <processor/QuickTime.h>

namespace Test {
void processing()
{
    AvcEncoder video(16, 16);
    VideoFrame frame { 16, 16, Bytes(384, 33) };
    Track picture { video.config(), 48000, { video.encode(frame, 1024) } };
    AacConfig format { 48000, 1 };
    AacEncoder audio(format);
    Track sound { format, 48000, { audio.encode(AudioFrame(1024, 0.4f)), audio.finish() }, { { 1024, 1024 } } };
    auto input = muxQuickTime({ 48000, { picture, sound } });
    auto gray = demuxQuickTime(processQuickTime(input, { .grayscale = true }));
    check(gray.tracks[1] == sound);
    auto& processed = gray.tracks[0];
    auto image = AvcDecoder(std::get<AvcConfig>(processed.config)).decode(processed.packets.front().data);
    for (unsigned i = 0; i < image.pixels.size(); ++i)
        check(image.pixels[i] == (i < 256 ? 33 : 128));

    auto quiet = demuxQuickTime(processQuickTime(input, { .gain = 0.5f }));
    check(quiet.tracks[0] == picture);
    auto& track = quiet.tracks[1];
    check(track.edits == sound.edits && track.packets.size() == 2);
    AacDecoder playback(format);
    playback.decode(track.packets[0].data);
    auto samples = playback.decode(track.packets[1].data);
    check(std::abs(samples[512] - 0.2f) < 0.005f);

    sound.edits.clear();
    sound.packets.back().duration = 512;
    input = muxQuickTime({ 24000, { sound } });
    auto muted = demuxQuickTime(processQuickTime(input, { .gain = 0 }));
    auto& output = muted.tracks.front();
    check(output.edits == std::vector<Edit>({ { 768, 1024 } }));
    check(output.packets.size() == 3 && output.packets.back().duration == 512);
    AacDecoder silence(format);
    for (auto& packet : output.packets)
        check(silence.decode(packet.data) == AudioFrame(1024));
    sound.timeScale = 1000;
    input = muxQuickTime({ 24000, { sound } });
    rejects(ErrorCode::Unsupported, [&] { processQuickTime(input, { .gain = 1 }); });
}
}
