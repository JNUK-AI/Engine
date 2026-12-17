#include "Test.h"
#include <algorithm>
#include <processor/Avc.h>

namespace Test {
/// Independently packed 16x16 SPS, PPS and single I_PCM slice with flat planes.
void pictures()
{
    AvcEncoder encoder(16, 16);
    AvcConfig reference { 16, 16, { 1, 66, 192, 52, 255, 225, 0, 6, 0x67, 66, 192, 52, 0xda, 0x79, 1, 0, 4, 0x68, 0xce, 0x3c, 0x80 } };
    check(encoder.config() == reference);
    VideoFrame flat { 16, 16, Bytes(384, 128) };
    Bytes idr { 0, 0, 1, 134, 0x65, 0xb8, 0x4a, 0x0d, 0 };
    idr.insert(idr.end(), 384, 128);
    idr.push_back(0x80);
    check(encoder.encode(flat, 100).data == idr);
    AvcDecoder decoder(reference);
    check(decoder.decode(idr).pixels == flat.pixels);
    auto predicted = encoder.encode(flat, 100);
    check(!predicted.sync && predicted.data.size() < 12);
    check(decoder.decode(predicted.data).pixels == flat.pixels);
    rejects(ErrorCode::InvalidArgument, [] { AvcEncoder odd(15, 16); });
    // Same picture at a different level with two-byte lengths and an AUD.
    auto alternate = reference;
    alternate.avcC[3] = alternate.avcC[11] = 31;
    alternate.avcC[4] = 0xfd;
    Bytes access { 0, 2, 9, 0x10 };
    access.insert(access.end(), idr.begin() + 2, idr.end());
    check(AvcDecoder(alternate).decode(access).pixels == flat.pixels);
    alternate.width = 14;
    rejects(ErrorCode::InvalidData, [&] { AvcDecoder mismatch(alternate); });
    auto truncated = reference;
    truncated.avcC.pop_back();
    rejects(ErrorCode::InvalidData, [&] { AvcDecoder invalid(truncated); });
    reference.avcC[1] = 100;
    rejects(ErrorCode::Unsupported, [&] { AvcDecoder unsupported(reference); });

    AvcEncoder cropped(34, 18);
    AvcDecoder playback(cropped.config());
    VideoFrame frame { 34, 18, Bytes(34 * 27) };
    for (size_t i = 0; i < frame.pixels.size(); ++i)
        frame.pixels[i] = i % 4 == 3 ? (i / 4) % 256 : 0;
    for (unsigned i = 0; i < 21; ++i) {
        frame.pixels[i * 17] ^= 251;
        auto sample = cropped.encode(frame, 42, i == 19);
        check(sample.sync == (!i || i == 19));
        check(sample.duration == 42);
        auto decoded = playback.decode(sample.data);
        check(decoded.width == 34 && decoded.height == 18 && decoded.pixels == frame.pixels);
    }
}

/// A rejected slice cannot replace the previous decoded reference.
void videoLifecycle()
{
    AvcEncoder encoder(16, 16);
    AvcDecoder decoder(encoder.config());
    VideoFrame frame { 16, 16, Bytes(384, 30) };
    auto first = encoder.encode(frame, 1);
    auto second = encoder.encode(frame, 1);
    rejects(ErrorCode::InvalidState, [&] { decoder.decode(second.data); });
    for (size_t i = 0; i < first.data.size(); ++i)
        rejects(ErrorCode::InvalidData, [&] { decoder.decode(ByteView(first.data).first(i)); });
    decoder.decode(first.data);
    auto broken = first.data;
    broken[10] = 100;
    broken.back() = 0;
    rejects(ErrorCode::InvalidData, [&] { decoder.decode(broken); });
    check(decoder.decode(second.data).pixels == frame.pixels);
}
}
