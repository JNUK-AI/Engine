#pragma once
#include <engine/Simulation.h>
#include <istream>

namespace Engine {
/// Parse convex OBJ faces, generating flat normals and ignoring UV and normal channels.
Mesh readObj(std::istream&);
/// Link to an existing mesh on disk. Resolution errors include the offending path.
Surface importObj(const std::filesystem::path&);
/// Check an entity against the persisted numeric and component invariants.
void validateEntity(const Entity&);
/// Validate all components before atomically replacing the destination on Linux.
void saveProject(const std::filesystem::path&, const World&);
/// Resolve dependencies and validate the complete graph before returning ownership.
World loadProject(const std::filesystem::path&, const Registry&);
}
