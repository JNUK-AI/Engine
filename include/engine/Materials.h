#pragma once
#include <engine/Navigation.h>
#include <engine/World.h>
#include <functional>

namespace Engine {
namespace Texture {
    /// @brief Generate repeatable, decorrelated grain.
    /// @details Unsigned arithmetic wraps identically across the supported compilers.
    /// @param x Horizontal lattice position.
    /// @param y Vertical lattice position.
    /// @return Signed intensity in [-1,1].
    float grain(unsigned x, unsigned y);

    /// @brief Sample a seamless field of smooth value noise.
    /// @details Wrap the lattice before interpolation to match value and slope at tile boundaries. Throws invalid_argument for invalid dimensions or coordinates.
    /// @param u Horizontal coordinate in tiles.
    /// @param v Vertical coordinate in tiles.
    /// @param columns Horizontal cell count.
    /// @param rows Vertical cell count.
    /// @return Signed intensity in [-1,1].
    float noise(float u, float v, int columns, int rows);

    /// @brief Describe local colour, reflectance and relief before filtering.
    /// @details Height is measured in texels for differentiation. The other components
    /// multiply the underlying finish or specify a metal fraction.
    struct Sample {
        glm::vec3 colour { 1 }; ///< Display RGB multipliers.
        float roughness { 1 }; ///< Fraction of the assembly roughness.
        float height { 0 }; ///< Relief above the surrounding surface in texels.
        float metal { 0 }; ///< Blend towards a fully metallic finish.
        float visibility { 1 }; ///< Ambient light reaching the surface.
    };

    /// @brief Pack a repeating colour and response tile.
    /// @details Samples each texel centre once in row order and wraps the central
    /// height differences. Clamps channels to bytes. Throws invalid_argument for
    /// invalid size, missing sampler or nonfinite samples.
    /// @param size Texels along each edge, from 1 to 4096.
    /// @param sample Synchronous callback receiving normalized U and V coordinates.
    /// @return Packed layer ready for a DetailMaps library.
    DetailLayer bake(int size, const std::function<Sample(float, float)>& sample);
}

/// @brief Bake the six faces of a rectangular interior.
/// @details Approximates diffuse transport at each Z station with crossed-string
/// form factors between side walls, floor and ceiling. End faces use the adjacent
/// station's wall bounce. Direct and daylight fields can be baked independently.
struct LightBake {
    Footprint bounds; ///< Floor limits in metres.
    float height; ///< Positive ceiling height in metres above the floor.
    int resolution; ///< Texels along each face edge, from 1 to 4096.
    glm::vec3 walls { 0 }; ///< Wall and ceiling reflectance in [0,1].
    glm::vec3 floor { 0 }; ///< Floor reflectance in [0,1].
    int bounces { 0 }; ///< Number of diffuse exchanges, zero for direct lighting alone.

    /// @brief Sample direct light and add the requested diffuse exchanges.
    /// @details Throws invalid_argument for invalid geometry, settings or missing callback.
    /// @param direct Synchronous linear RGB field of X, height above floor and Z in metres
    /// and face index in Interior order (-X, +X, -Y, +Y, -Z, +Z).
    /// @return Row-major face maps for Interior::faces or Interior::daylight.
    std::vector<glm::vec3> bake(const std::function<glm::vec3(float, float, float, int)>& direct) const;
};
}
