#pragma once
#include <engine/Simulation.h>
#include <istream>

namespace Engine {
/// @brief Parse a Wavefront OBJ triangle mesh.
/// @details Accepts planar convex faces in either winding, ignores normal and UV channels and throws
/// std::runtime_error for invalid geometry.
/// @param stream OBJ text consumed from the current position.
/// @return Shared triangle list with generated flat unit normals.
Mesh readObj(std::istream& stream);

/// @brief Link an OBJ file to a surface.
/// @details Resolution errors include the offending path. The returned link uses an absolute path.
/// @param path Mesh file to open.
/// @return Surface with loaded geometry and a persistent source link.
Surface importObj(const std::filesystem::path& path);

/// @brief Check persisted component invariants.
/// @details Throws std::runtime_error for invalid numeric values or inconsistent component data.
/// @param e Entity to validate without modification.
void validateEntity(const Entity& e);

/// @brief Save a project atomically on Linux.
/// @details Validates components and writes a temporary sibling before renaming it over the destination.
/// @param path Destination project file.
/// @param world Authored state to serialize.
void saveProject(const std::filesystem::path& path, const World& world);

/// @brief Load a complete project.
/// @details Resolves assets and validates parent links before publishing the result. Errors leave the
/// caller’s world untouched.
/// @param path Project file used as the base for relative assets.
/// @param registry Available mesh and behaviour definitions.
/// @return New world with restored identities and shared assets.
World loadProject(const std::filesystem::path& path, const Registry& registry);
}
