#pragma once
#include <functional>
#include <istream>
#include <orion/Navigation.h>
#include <orion/World.h>

namespace Orion {
/// @brief Supply a supporting height in metres at local XZ.
/// @details Sample the same terrain used by navigation.
using SiteHeight = std::function<float(glm::vec2)>;

/// @brief Hold one compiled facility triangle, pitch or fixture.
/// @details Source identifiers and provenance remain available for inspection.
struct Facility {
    std::string kind; ///< Model or surface selector.
    glm::vec2 centre; ///< Object centre or first triangle corner.
    glm::vec2 axis; ///< Unit horizontal axis or second triangle corner.
    glm::vec2 size; ///< Width and depth in metres or third triangle corner.
    std::string origin; ///< Mapped, adjusted or inferred.
    std::string source; ///< Survey object key.

    /// @brief Identify surface triangles.
    /// @details Surface records use all three coordinate pairs as points.
    /// @return True for a ground finish.
    bool floor() const;
    /// @brief Draw the oriented model or pitch markings.
    /// @details Ground finishes are rasterised by the host instead.
    /// @param ground World elevation sampler.
    /// @return Immutable triangle mesh.
    Mesh mesh(const SiteHeight& ground) const;
    /// @brief Locate solid parts independently of visible tile residency.
    /// @details Keep play surfaces and open goals accessible.
    /// @param ground World elevation sampler.
    /// @return Blocking segments in world metres.
    std::vector<WalkerBarrier> barriers(const SiteHeight& ground) const;
};

/// @brief Read bounded facility records.
/// @details Throws invalid_argument for unknown models, malformed frames or out-of-map data.
/// @param input Complete text export.
/// @param extent Map width and depth in metres.
/// @return Records in file order.
std::vector<Facility> readEnvironment(std::istream& input, glm::vec2 extent);
}
