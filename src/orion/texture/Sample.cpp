#include <algorithm>
#include <array>
#include <cmath>
#include <orion/texture/Sample.h>
#include <stdexcept>

namespace orion::texture {
float grain(unsigned x, unsigned y)
{
    unsigned h = x * 0x9e3779b1u + y * 0x85ebca77u;
    h          = (h ^ (h >> 16u)) * 0x7feb352du;
    h          = (h ^ (h >> 15u)) * 0x846ca68bu;
    return float(h ^ (h >> 16u)) * (2.f / 4294967296.f) - 1;
}

float noise(float u, float v, int columns, int rows)
{
    float x = u * columns;
    float y = v * rows;
    if ((columns <= 0) || (rows <= 0) || !((std::abs(x) < 2147483648.f) && (std::abs(y) < 2147483648.f)))
        throw std::invalid_argument("Expected finite lattice coordinates and positive cell counts");
    int i    = int(std::floor(x));
    int j    = int(std::floor(y));
    float a  = glm::smoothstep(0.f, 1.f, x - i);
    float b  = glm::smoothstep(0.f, 1.f, y - j);
    int left = i % columns;
    if (left < 0)
        left += columns;
    int right = (left + 1) % columns;
    auto row  = [&](int k) {
        int r = k % rows;
        if (r < 0)
            r += rows;
        return std::lerp(grain(static_cast<unsigned int>(left), static_cast<unsigned int>(r)),
            grain(static_cast<unsigned int>(right), static_cast<unsigned int>(r)), a);
    };
    return std::lerp(row(j), row(j + 1), b);
}

/// @brief Validate texture sample.
/// @details Reject nonfinite channels before quantisation.
/// @param s Material sample to validate.
static void validateTextureSample(const Sample& s)
{
    if (!std::isfinite(s.colour.x) || !std::isfinite(s.colour.y) || !std::isfinite(s.colour.z)
        || !std::isfinite(s.height) || !std::isfinite(s.roughness) || !std::isfinite(s.metal)
        || !std::isfinite(s.visibility))
        throw std::invalid_argument("Nonfinite material sample");
}

DetailLayer bake(int size, const std::function<Sample(float, float)>& sample)
{
    if ((size < 1) || (size > 4096) || !sample)
        throw std::invalid_argument("Expected a tile of 1 to 4096 texels per edge and a sampler");
    DetailLayer layer;
    std::vector<float> height(static_cast<unsigned long>(size * size));
    layer.colour.reserve(height.size());
    layer.response.reserve(height.size());
    auto byte = [](float value) { return std::uint8_t(std::clamp(value + .5f, 0.f, 255.f)); };
    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            Sample s = sample((x + .5f) / size, (y + .5f) / size);
            validateTextureSample(s);
            height[static_cast<unsigned long>(y * size + x)] = s.height;
            layer.colour.emplace_back(
                byte(s.colour.r * 128), byte(s.colour.g * 128), byte(s.colour.b * 128), byte(s.roughness * 255));
            layer.response.emplace_back(128, 128, byte(s.metal * 255), byte(s.visibility * 255));
        }
    }
    auto h = [&](int x, int y) {
        return height[static_cast<unsigned long>(((y + size) % size) * size + (x + size) % size)];
    };
    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            glm::u8vec4& response = layer.response[static_cast<unsigned long>(y * size + x)];
            response.r            = byte(128 + 64 * (h(x - 1, y) - h(x + 1, y)));
            response.g            = byte(128 + 64 * (h(x, y - 1) - h(x, y + 1)));
        }
    }
    return layer;
}

}
