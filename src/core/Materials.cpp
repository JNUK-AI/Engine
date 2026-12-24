#include <algorithm>
#include <array>
#include <cmath>
#include <orion/Materials.h>
#include <stdexcept>

namespace Orion {
namespace Texture {
    float grain(unsigned x, unsigned y)
    {
        unsigned h = x * 0x9e3779b1u + y * 0x85ebca77u;
        h = (h ^ (h >> 16)) * 0x7feb352du;
        h = (h ^ (h >> 15)) * 0x846ca68bu;
        return float(h ^ (h >> 16)) * (2.f / 4294967296.f) - 1;
    }

    float noise(float u, float v, int columns, int rows)
    {
        float x = u * columns, y = v * rows;
        if (columns <= 0 || rows <= 0 || !(std::abs(x) < 2147483648.f && std::abs(y) < 2147483648.f))
            throw std::invalid_argument("Expected finite lattice coordinates and positive cell counts");
        int i = int(std::floor(x)), j = int(std::floor(y));
        float a = glm::smoothstep(0.f, 1.f, x - i);
        float b = glm::smoothstep(0.f, 1.f, y - j);
        int left = i % columns;
        if (left < 0)
            left += columns;
        int right = (left + 1) % columns;
        auto row = [&](int k) {
            int r = k % rows;
            if (r < 0)
                r += rows;
            return std::lerp(grain(left, r), grain(right, r), a);
        };
        return std::lerp(row(j), row(j + 1), b);
    }

    /// @brief Validate texture sample.
    /// @details Reject nonfinite channels before quantisation.
    /// @param s Material sample to validate.
    static void validateTextureSample(const Sample& s)
    {
        if (!std::isfinite(s.colour.x) || !std::isfinite(s.colour.y) || !std::isfinite(s.colour.z)
            || !std::isfinite(s.height) || !std::isfinite(s.roughness) || !std::isfinite(s.metal) || !std::isfinite(s.visibility))
            throw std::invalid_argument("Nonfinite material sample");
    }

    DetailLayer bake(int size, const std::function<Sample(float, float)>& sample)
    {
        if (size < 1 || size > 4096 || !sample)
            throw std::invalid_argument("Expected a tile of 1 to 4096 texels per edge and a sampler");
        DetailLayer layer;
        std::vector<float> height(size * size);
        layer.colour.reserve(height.size());
        layer.response.reserve(height.size());
        auto byte = [](float value) { return std::uint8_t(std::clamp(value + .5f, 0.f, 255.f)); };
        for (int y = 0; y < size; ++y) {
            for (int x = 0; x < size; ++x) {
                Sample s = sample((x + .5f) / size, (y + .5f) / size);
                validateTextureSample(s);
                height[y * size + x] = s.height;
                layer.colour.emplace_back(byte(s.colour.r * 128), byte(s.colour.g * 128), byte(s.colour.b * 128), byte(s.roughness * 255));
                layer.response.emplace_back(128, 128, byte(s.metal * 255), byte(s.visibility * 255));
            }
        }
        auto h = [&](int x, int y) { return height[((y + size) % size) * size + (x + size) % size]; };
        for (int y = 0; y < size; ++y) {
            for (int x = 0; x < size; ++x) {
                glm::u8vec4& response = layer.response[y * size + x];
                response.r = byte(128 + 64 * (h(x - 1, y) - h(x + 1, y)));
                response.g = byte(128 + 64 * (h(x, y - 1) - h(x, y + 1)));
            }
        }
        return layer;
    }

}

/// @brief Check bake bounds.
/// @details Check room dimensions and the sampling callback.
/// @param direct Input direct.
/// @param bake Input bake.
static void checkBakeBounds(const std::function<glm::vec3(float, float, float, int)>& direct, const LightBake& bake)
{
    const int n = bake.resolution;
    const Footprint& bounds = bake.bounds;
    const float height = bake.height;
    if (!direct || n < 1 || n > 4096 || bake.bounces < 0 || !(height > 0 && bounds.left < bounds.right && bounds.minZ < bounds.maxZ)
        || !std::isfinite(bounds.right - bounds.left) || !std::isfinite(bounds.maxZ - bounds.minZ) || !std::isfinite(height))
        throw std::invalid_argument("Invalid interior lighting parameters");
}

/// @brief Bounce light.
/// @details Exchange the incident energy of parallel and adjacent faces at each station.
/// @param direct Input direct.
/// @param bake Input bake.
/// @return Accumulated indirect light per longitudinal station.
static std::vector<std::array<glm::vec3, 4>> bounceLight(const std::function<glm::vec3(float, float, float, int)>& direct, const LightBake& bake)
{
    const int n = bake.resolution;
    const Footprint& bounds = bake.bounds;
    const float height = bake.height;
    float width = bounds.right - bounds.left;
    float diagonal = std::hypot(width, height);
    float oppositeWall = (diagonal - width) / height, oppositeDeck = (diagonal - height) / width;
    std::vector<std::array<glm::vec3, 4>> bounced(n);
    for (int j = 0; bake.bounces && j < n; ++j) {
        float z = std::lerp(bounds.minZ, bounds.maxZ, (j + .5f) / n);
        std::array<glm::vec3, 4> energy { };
        for (int k = 0; k < 8; ++k) {
            float f = (k + .5f) / 8;
            float x = std::lerp(bounds.left, bounds.right, f);
            energy[0] += direct(bounds.left, height * f, z, 0) / 8.f;
            energy[1] += direct(bounds.right, height * f, z, 1) / 8.f;
            energy[2] += direct(x, 0, z, 2) / 8.f;
            energy[3] += direct(x, height, z, 3) / 8.f;
        }
        for (int pass = 0; pass < bake.bounces; ++pass) {
            for (int i = 0; i < 4; ++i)
                energy[i] *= i == 2 ? bake.floor : bake.walls;
            std::array<glm::vec3, 4> next;
            for (int i = 0; i < 4; ++i) {
                float parallel = i < 2 ? oppositeWall : oppositeDeck;
                next[i] = parallel * energy[i ^ 1] + .5f * (1 - parallel) * (energy[i ^ 2] + energy[i ^ 3]);
                bounced[j][i] += next[i];
            }
            energy = next;
        }
    }
    return bounced;
}

/// @brief Light station.
/// @details Select the longitudinal station for a cube face.
/// @param face Input face.
/// @param i Current index.
/// @param j Secondary index.
/// @param n Input n.
/// @return Station in the sampled room.
static int lightStation(int face, int i, int j, int n)
{
    int station = face < 2 ? i : face < 4 ? j
        : face == 4                       ? 0
                                          : n - 1;
    return station;
}

std::vector<glm::vec3> LightBake::bake(const std::function<glm::vec3(float, float, float, int)>& direct) const
{
    int n = resolution;
    checkBakeBounds(direct, *this);
    if (glm::clamp(walls, 0.f, 1.f) != walls || glm::clamp(floor, 0.f, 1.f) != floor)
        throw std::invalid_argument("Invalid interior lighting parameters");

    std::vector<glm::vec3> output;

    output.reserve(6 * n * n);
    const std::vector<std::array<glm::vec3, 4>> bounced = bounceLight(direct, *this);
    for (int face = 0; face < 6; ++face) {
        for (int j = 0; j < n; ++j) {
            for (int i = 0; i < n; ++i) {
                float u = (i + .5f) / n, v = (j + .5f) / n;
                float x = std::lerp(bounds.left, bounds.right, face < 2 ? float(face) : u);
                float y = height * (face == 2 ? 0.f : face == 3 ? 1.f
                                                                : v);
                int station = lightStation(face, i, j, n);
                float z = std::lerp(bounds.minZ, bounds.maxZ, face >= 4 ? float(face - 4) : (station + .5f) / n);
                output.push_back(direct(x, y, z, face) + bounced[station][face < 4 ? face : 0]);
            }
        }
    }
    return output;
}
}
