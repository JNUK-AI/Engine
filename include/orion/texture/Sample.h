#pragma once
#include <functional>
#include <orion/World.h>

namespace orion::texture {
/// @brief Generate repeatable, decorrelated grain.
/// @details Unsigned arithmetic wraps identically across the supported compilers.
/// @param x Horizontal lattice position.
/// @param y Vertical lattice position.
/// @return Signed intensity in [-1,1].
float grain(unsigned x, unsigned y);

/// @brief Sample a seamless field of smooth value noise.
/// @details Wrap the lattice before interpolation to match value and slope at tile boundaries. Throws invalid_argument
/// for invalid dimensions or coordinates.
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
/// @param sample Synchronous callback receiving normalised U and V coordinates.
/// @return Packed layer ready for a DetailMaps library.
DetailLayer bake(int size, const std::function<Sample(float, float)>& sample);
}
