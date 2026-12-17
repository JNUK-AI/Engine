#pragma once
#include <engine/Simulation.h>
#include <istream>

namespace Engine {
/// Parse planar convex OBJ faces in either winding, generating flat unit normals.
/// Ignore UV and normal channels. Throw std::runtime_error for invalid geometry.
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
