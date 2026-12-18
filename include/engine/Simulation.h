#pragma once
#include <engine/World.h>
#include <functional>
#include <set>

namespace Engine {
/// Optional first-person controls. Behaviours choose which inputs to consume.
struct Controls {
    /// Angular displacement in degrees to the right and up.
    glm::vec2 look { 0 };
    /// Request faster travel.
    bool fast { false };
};

/// One fixed update, with movement sampled by the host.
struct Step {
    /// Exact fixed-update duration used by both hosts.
    static constexpr double seconds = 1.0 / 60.0;
    /// Movement along X, Y and Z, normally of length at most one.
    glm::vec3 input;
    /// Elapsed simulation seconds at the start of this tick.
    double time;
    /// Convert a world displacement to the entity's parent space. Identity for roots and world systems.
    glm::mat3 worldToParent { 1 };
    /// Input for this tick, including its share of the frame's rotation.
    Controls controls { };
};

/// Copied once per attachment on Play. Capture per-instance state by value.
using Tick = std::function<void(Entity&, const Parameters&, const Step&)>;

/// A project-wide pass. Structural changes are permitted before entity dispatch.
using System = std::function<void(World&, const Step&)>;

/// Pointer behaviour requested by the active camera during Play.
enum class MouseMode { Free,
    Relative };

/// Native extension point shared by both hosts. Populate before opening a project.
class Registry {
public:
    /// Install built-in shapes, leaving behaviours to project modules.
    Registry();
    /// Register an immutable, complete triangle list under a new key.
    void addMesh(std::string key, Mesh);
    /// Register an update and its editable parameter defaults. Relative mode
    /// requests automatic mouse look only on the active camera during Play.
    void addBehaviour(std::string key, Parameters, Tick, MouseMode = MouseMode::Free);
    /// True when a behaviour on the first visible camera requests relative motion.
    bool wantsMouseLook(const World&) const;
    /// Append an ordered world update. Names must be unique within the registry.
    void addSystem(std::string key, System);
    /// Systems are copied on Play, in registration order.
    const auto& systems() const { return m_systems; }
    /// Resolve a mesh or throw std::out_of_range.
    Mesh mesh(const std::string& key) const { return m_meshes.at(key); }
    /// Instantiate a renderable with the default material.
    Surface surface(const std::string& key) const { return { mesh(key), key, { } }; }
    /// Make an independent editable parameter set.
    Script script(const std::string& key) const { return { key, m_behaviours.at(key).first }; }
    /// Copy the registered update to isolate mutable state.
    Tick tick(const std::string& key) const { return m_behaviours.at(key).second; }
    /// Discover the mesh palette.
    const auto& meshes() const { return m_meshes; }
    /// Discover inspector extensions.
    const auto& behaviours() const { return m_behaviours; }

private:
    std::vector<std::pair<std::string, System>> m_systems;
    std::map<std::string, Mesh> m_meshes;
    std::set<std::string> m_mouseLookBehaviours;
    std::map<std::string, std::pair<Parameters, Tick>> m_behaviours;
};

/// Optional entry point defined by the source passed to ENGINE_EXTENSION.
void extendProject(Registry&);

/// Install standard project behaviours and any linked extension into both hosts.
void registerProject(Registry&);

/// Owns a disposable copy of the authored world. A stopped session has no world.
class Simulation {
public:
    /// Copy the draft and bind attachments, or resume a paused session in place.
    /// Throws std::logic_error if already running. Stop before starting a fresh copy.
    void play(const World&, const Registry&);
    /// Release all callback instances and runtime changes.
    void stop();
    /// Suspend or resume fixed updates.
    void pause(bool paused)
    {
        m_paused = active() && paused;
        if (m_paused)
            m_pendingLook = { };
    }
    /// True only while a live session is suspended.
    bool paused() const { return m_paused; }
    /// Whether a runtime world is available for extraction.
    bool active() const { return m_world.has_value(); }
    /// Read the simulated state for extraction.
    const World& world() const { return m_world.value(); }
    /// Execute at most eight ticks and drop excess stall time.
    /// Look is a frame delta, accumulated until ticks run and divided among them.
    void advance(double seconds, glm::vec3 input, Controls = { });
    /// Execute one tick while paused.
    void step(glm::vec3 input, Controls = { });

private:
    struct Instance {
        std::string key;
        Parameters parameters;
        Tick tick;
    };
    void update(glm::vec3, Controls);
    glm::vec2 m_pendingLook { 0 };
    std::optional<World> m_world;
    void bind();
    std::map<Id, std::vector<Instance>> m_instances;
    std::vector<System> m_systems;
    std::map<std::string, Tick> m_prototypes;
    bool m_paused { false };
    double m_fractionalTicks { 0 };
    std::uint64_t m_ticks { 0 };
};
}
