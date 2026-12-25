#pragma once
#include <filesystem>
#include <glm/glm.hpp>
#include <memory>
#include <optional>
#include <orion/Namespace.h>
#include <span>

namespace orion {
/// @brief Page a north-first, regularly sampled terrain file.
/// @details The immutable file must remain unchanged during use. Each vertex
/// stores little-endian signed centimetres followed by one cover byte.
class Terrain {
public:
    /// @brief Map an entire grid without eagerly reading its pages.
    /// @details Throws std::invalid_argument for missing, misaligned or incorrectly sized input.
    /// @param path Read-only raster path.
    /// @param origin Minimum X and Z in metres.
    /// @param extent Width and depth in metres, excluding the final vertex.
    /// @param step Vertex interval in metres.
    Terrain(const std::filesystem::path& path, glm::ivec2 origin, glm::ivec2 extent, int step);

    /// @brief Sample the two terrain triangles in a cell.
    /// @details Clamp to the edge and interpolate on the northwest to southeast diagonal.
    /// @param point Finite world XZ in metres.
    /// @return Elevation in metres.
    float height(glm::vec2 point) const;

    /// @brief Read the nearest vertex class.
    /// @details Clamp coordinates to include the final grid row and column.
    /// @param point Finite world XZ in metres.
    /// @return Source cover code.
    unsigned cover(glm::vec2 point) const;

    /// @brief Select a resolution from the distance to a square terrain tile.
    /// @details Tiles outside the requested radius can release their meshes.
    /// @param eye Camera XZ in metres.
    /// @param corner North-west corner in metres.
    /// @param side Tile width in metres.
    /// @param radii Increasing fine and outer coverage distances in metres.
    /// @param coarse Far sample interval in metres.
    /// @return Grid interval near the camera, coarse interval farther away or zero outside.
    int spacing(glm::vec2 eye, glm::vec2 corner, int side, glm::vec2 radii, int coarse) const;

    /// @brief Interpolate a triangle fan joining two sampling resolutions.
    /// @details Return no override outside the triangle or for degenerate input.
    /// @param point Query XZ in metres.
    /// @param apex Common vertex in XYZ metres.
    /// @param first Start XZ of the subdivided edge.
    /// @param last End XZ of the subdivided edge.
    /// @param levels Evenly spaced elevations including both ends.
    /// @return Supporting height in metres within the fan.
    static std::optional<float> fanHeight(
        glm::vec2 point, glm::vec3 apex, glm::vec2 first, glm::vec2 last, std::span<const float> levels);

private:
    std::shared_ptr<const unsigned char> m_data; ///< Shared read-only mapping.
    glm::vec2 m_origin; ///< North-west corner in metres.
    glm::ivec2 m_last; ///< Indices of final vertex.
    int m_step; ///< Grid spacing in metres.
};
}
