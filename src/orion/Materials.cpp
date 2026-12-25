#include <algorithm>
#include <array>
#include <cmath>
#include <orion/Materials.h>
#include <stdexcept>

namespace orion {

/// @brief Check bake bounds.
/// @details Check room dimensions and the sampling callback.
/// @param direct Input direct.
/// @param bake Input bake.
static void checkBakeBounds(const std::function<glm::vec3(float, float, float, int)>& direct, const LightBake& bake)
{
    const int n             = bake.resolution;
    const Footprint& bounds = bake.bounds;
    const float height      = bake.height;
    if (!direct || (n < 1) || (n > 4096) || (bake.bounces < 0)
        || !((height > 0) && (bounds.left < bounds.right) && (bounds.minZ < bounds.maxZ))
        || !std::isfinite(bounds.right - bounds.left) || !std::isfinite(bounds.maxZ - bounds.minZ)
        || !std::isfinite(height))
        throw std::invalid_argument("Invalid interior lighting parameters");
}

/// @brief Bounce light.
/// @details Exchange the incident energy of parallel and adjacent faces at each station.
/// @param direct Input direct.
/// @param bake Input bake.
/// @return Accumulated indirect light per longitudinal station.
static std::vector<std::array<glm::vec3, 4>> bounceLight(
    const std::function<glm::vec3(float, float, float, int)>& direct, const LightBake& bake)
{
    const int n             = bake.resolution;
    const Footprint& bounds = bake.bounds;
    const float height      = bake.height;
    float width             = bounds.right - bounds.left;
    float diagonal          = std::hypot(width, height);
    float oppositeWall      = (diagonal - width) / height;
    float oppositeDeck      = (diagonal - height) / width;
    std::vector<std::array<glm::vec3, 4>> bounced(static_cast<unsigned long>(n));
    for (int j = 0; static_cast<bool>(bake.bounces) && (j < n); ++j) {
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
                energy[static_cast<unsigned long>(i)] *= i == 2 ? bake.floor : bake.walls;
            std::array<glm::vec3, 4> next;
            for (int i = 0; i < 4; ++i) {
                float parallel     = i < 2 ? oppositeWall : oppositeDeck;
                const unsigned idx = static_cast<unsigned>(i);
                const float mix    = 0.5f * (1 - parallel);
                next[static_cast<unsigned long>(i)]
                    = parallel * energy[idx ^ 1u] + mix * (energy[idx ^ 2u] + energy[idx ^ 3u]);
                bounced[static_cast<unsigned long>(j)][static_cast<unsigned long>(i)]
                    += next[static_cast<unsigned long>(i)];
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
    int station = face < 2 ? i : face < 4 ? j : face == 4 ? 0 : n - 1;
    return station;
}

std::vector<glm::vec3> LightBake::bake(const std::function<glm::vec3(float, float, float, int)>& direct) const
{
    int n = resolution;
    checkBakeBounds(direct, *this);
    if ((glm::clamp(walls, 0.f, 1.f) != walls) || (glm::clamp(floor, 0.f, 1.f) != floor))
        throw std::invalid_argument("Invalid interior lighting parameters");

    std::vector<glm::vec3> output;

    output.reserve(static_cast<unsigned long>(6 * n * n));
    const std::vector<std::array<glm::vec3, 4>> bounced = bounceLight(direct, *this);
    for (int face = 0; face < 6; ++face) {
        for (int j = 0; j < n; ++j) {
            for (int i = 0; i < n; ++i) {
                float u     = (i + .5f) / n;
                float v     = (j + .5f) / n;
                float x     = std::lerp(bounds.left, bounds.right, face < 2 ? float(face) : u);
                float y     = height * (face == 2 ? 0.f : face == 3 ? 1.f : v);
                int station = lightStation(face, i, j, n);
                float z     = std::lerp(bounds.minZ, bounds.maxZ, face >= 4 ? float(face - 4) : (station + .5f) / n);
                output.push_back(direct(x, y, z, face)
                    + bounced[static_cast<unsigned long>(station)][static_cast<unsigned long>(face < 4 ? face : 0)]);
            }
        }
    }
    return output;
}
}
