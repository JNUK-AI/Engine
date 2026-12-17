#include "Test.h"
#include <limits>
#include <processor/Filters.h>

namespace Test {
void filtering()
{
    VideoFrame image { 2, 2, { 0, 1, 199, 255, 30, 201 } };
    grayscale(image);
    check(image.pixels == Bytes({ 0, 1, 199, 255, 128, 128 }));
    image.pixels.pop_back();
    auto before = image.pixels;
    rejects(ErrorCode::InvalidArgument, [&] { grayscale(image); });
    check(before == image.pixels);
    AudioFrame pcm { -1, -0.25f, 0, 0.5f, 1 };
    applyGain(pcm, 2);
    check(pcm == AudioFrame({ -1, -0.5f, 0, 1, 1 }));
    rejects(ErrorCode::InvalidArgument, [&] { applyGain(pcm, -1); });
    rejects(ErrorCode::InvalidArgument, [&] { applyGain(pcm, std::numeric_limits<float>::infinity()); });
    pcm.back() = std::numeric_limits<float>::quiet_NaN();
    rejects(ErrorCode::InvalidArgument, [&] { applyGain(pcm, 0); });
    check(pcm.front() == -1);
}
}
