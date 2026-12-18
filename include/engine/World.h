#pragma once
#include <cstdint>
#include <filesystem>
#include <glm/glm.hpp>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

/// Public model, authoring, simulation and graphics interfaces.
namespace Engine {
/// Stable within a world. Zero is reserved for the root and unoccupied pixels.
using Id = std::uint32_t;

/// Object coordinates in metres, Euler degrees about X, Y, Z and positive local scale.
struct Transform {
    /// Translation measured in the parent frame.
    glm::vec3 position { 0 };
    /// Euler angles in degrees, applied X first.
    glm::vec3 rotation { 0 };
    /// Per-axis multiplier. Zero would make normal transformation singular.
    glm::vec3 scale { 1 };
    /// Scale, rotate X then Y then Z, finally translate.
    glm::mat4 matrix() const;
    /// Exact value comparison for undo, without a geometric tolerance.
    bool operator==(const Transform&) const = default;
};

/// Object-space position and unit surface normal for one triangle corner.
struct Vertex {
    /// Object-space offset from the entity origin.
    glm::vec3 position;
    /// Surface direction before inverse-transpose transformation.
    glm::vec3 normal;
    /// Display RGB multipliers in [0,1]. White preserves the surface colour.
    glm::vec3 tint { 1 };
    /// Blend from shaded (0) to the unlit tinted surface (1).
    float unlit { 0 };
    /// Interpolated coverage in [0,1]. Zero is invisible and unpickable.
    float opacity { 1 };
};

/// Shared triangle list. Snapshots never duplicate vertex storage.
using Mesh = std::shared_ptr<const std::vector<Vertex>>;

/// Geometry is resolved by registry key or by an absolute external OBJ path.
struct Surface {
    /// Strong reference held by the document, history and extracted frames.
    Mesh mesh;
    /// Stable registry name, empty for a linked asset.
    std::string key;
    /// Absolute linked file, converted to a relative path on save.
    std::filesystem::path source;
    /// Display-encoded RGB in the unit interval.
    glm::vec3 color { .49f, .68f, .92f };
    /// Fraction of the base colour used for specular reflection.
    float metallic { 0 };
    /// Unit interval from glossy to matte.
    float roughness { .55f };
    /// Snapshot equality uses mesh identity to avoid scanning vertices.
    bool operator==(const Surface&) const = default;
};

/// Omnidirectional light with inverse-square falloff.
struct Light {
    /// Linear RGB weights per channel.
    glm::vec3 color { 1 };
    /// Relative energy before distance attenuation.
    float intensity { 15 };
    /// Compare authored light settings.
    bool operator==(const Light&) const = default;
};

/// Perspective camera looking along the local negative Z axis.
struct Lens {
    /// Vertical field of view in degrees, from 5 to 150.
    float verticalFov { 55 };
    /// Compare authored projection settings.
    bool operator==(const Lens&) const = default;
};

/// Persisted numeric fields exposed automatically in the inspector.
using Parameters = std::map<std::string, float>;

/// A serializable reference to a registered callback and its per-instance settings.
struct Script {
    /// Behaviour name, stable across project reloads.
    std::string key;
    /// Named overrides copied from the registry at attachment time.
    Parameters parameters;
    /// Compare definition and values independently of runtime state.
    bool operator==(const Script&) const = default;
};

/// Editable components. Structural identity and parent links belong to World.
struct Entity {
    /// Human-readable label. Names need not be unique.
    std::string name;
    /// Disabling a node suppresses drawing and behaviours throughout its subtree.
    bool enabled { true };
    /// Pose relative to the parent or world origin.
    Transform transform;
    /// Optional visible geometry and its material.
    std::optional<Surface> surface;
    /// Optional source centred at the transformed origin.
    std::optional<Light> light;
    /// Optional runtime viewpoint, resolved in identity order.
    std::optional<Lens> camera;
    /// Ordered attachments, with independent callback state during Play.
    std::vector<Script> scripts;
    /// Compare editable state only. Identity belongs to the world.
    bool operator==(const Entity&) const = default;
};

/// Ordered, acyclic forest. References expire on deletion or snapshot replacement.
class World {
public:
    /// Allocate a fresh identity, or restore a specific unused ID when loading.
    Id create(std::string name, std::optional<Id> restored = { });
    /// Clone an entire subtree, preserving the root's parent.
    Id duplicate(Id);
    /// Erase the entire subtree, leaving unrelated IDs unchanged.
    void erase(Id);
    /// Preserve local coordinates and reject missing nodes or cycles without mutation.
    bool reparent(Id child, Id parent);
    /// Return the composed transform from local space to world space.
    glm::mat4 matrix(Id) const;
    /// All ancestors and the entity itself must be enabled.
    bool visible(Id) const;
    /// Return the direct parent or zero for a root.
    Id parent(Id id) const { return m_parents.at(id); }
    /// Check a selection or asset reference before dereferencing.
    bool contains(Id id) const { return m_entities.contains(id); }
    /// Read or edit components without changing identity.
    Entity& at(Id id) { return m_entities.at(id); }
    /// Read a component bundle, throwing for stale IDs.
    const Entity& at(Id id) const { return m_entities.at(id); }
    /// Iterate in deterministic identity order.
    const auto& entities() const { return m_entities; }
    /// Compare structure, component values and identity allocation state.
    bool operator==(const World&) const = default;

private:
    std::vector<Id> branch(Id) const;
    std::map<Id, Entity> m_entities;
    std::map<Id, Id> m_parents;
    Id m_next { 1 };
};
}
