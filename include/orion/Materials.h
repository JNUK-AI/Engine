#pragma once
#include <functional>
#include <orion/Navigation.h>
#include <orion/World.h>
#include <orion/texture/Sample.h>

namespace orion {
namespace Texture = texture;

/// @brief Bake the six faces of a rectangular interior.
/// @details Approximates diffuse transport at each Z station with crossed-string
/// form factors between side walls, floor and ceiling. End faces use the adjacent
/// station's wall bounce. Callers can bake direct and daylight fields independently.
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
