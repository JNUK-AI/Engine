#pragma once
#include <functional>
#include <istream>
#include <orion/Navigation.h>
#include <orion/World.h>

namespace orion {
/// @brief Supply a supporting height in metres at local XZ.
/// @details Sample the same terrain used by navigation.
using SiteHeight = std::function<float(glm::vec2)>;

/// @brief Hold one compiled facility triangle, pitch or fixture.
/// @details Source identifiers and provenance remain available for inspection.
struct Facility {
    std::string kind; ///< Model or surface selector.
    glm::vec2 centre; ///< Object centre, first triangle corner or first pole.
    glm::vec2 axis; ///< Unit horizontal axis, second triangle corner or second pole.
    glm::vec2
        size; ///< Width and depth, pole width and height, sag and conductor count or third triangle corner in metres.
    std::string origin; ///< Mapped, adjusted or inferred.
    std::string source; ///< Survey object key.

    glm::vec3 firstArm { }; ///< Start crossarm XZ direction and attachment height in metres.
    glm::vec3 lastArm { }; ///< End crossarm XZ direction and attachment height in metres.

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

/// @brief Build a lattice network from mapped tower and span records.
/// @details Rejects invalid profiles, missing endpoints and duplicate links with
/// std::invalid_argument. Only in-bounds supports and conductor portions are visible.
/// @param input T and S records in survey order, consumed during the call.
/// @param bounds Minimum XZ followed by maximum XZ in metres.
/// @param ground Borrowed terrain sampler in metres within bounds.
/// @param detailed Separate bundle strands and add secondary steelwork.
/// @return Immutable triangle list in world metres.
Mesh transmissionMesh(std::istream& input, glm::vec4 bounds, const SiteHeight& ground, bool detailed);
}
