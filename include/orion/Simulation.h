#pragma once
#include <functional>
#include <initializer_list>
#include <orion/PhysicalProfile.h>
#include <orion/World.h>
#include <set>

namespace orion {
/// @brief Collect optional first-person input.
/// @details Behaviours consume angular displacement and a speed modifier independently of movement axes.
struct Controls {
    /// Angular displacement in degrees to the right and up.
    glm::vec2 look { 0 };
    /// Request faster travel.
    bool fast { false };
    unsigned actions { 0 }; ///< One-shot presses of keys 1 through 7 in bits 0 through 6.
};

/// @brief Describe a single fixed update.
/// @details Systems receive world space. Each behaviour also receives the inverse basis of its entity’s
/// parent.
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
    glm::vec3 apertures { 0 }; ///< Opening fractions after system dispatch for entity callbacks.
    bool manual = false; ///< Explicit single step requested while paused.
    PhysicalClock clock { }; ///< Exact boundary for this update.
    PhysicalProfile physics = physicalProfileDefaultGravity(); ///< Frozen local conditions.
};

/// @brief Update one runtime entity.
/// @details The callback receives the entity, a snapshot of its parameters and the current step. Capture
/// state by value for a separate copy per attachment.
using Tick = std::function<void(Entity&, const Parameters&, const Step&)>;

/// @brief Update the entire runtime world.
/// @details The callback receives the mutable world and current step before entity dispatch, so it can change
/// the hierarchy.
using System = std::function<void(World&, const Step&)>;

/// @brief Select pointer handling for a camera behaviour.
/// @details Relative mode requests automatic mouse look while the active camera has focus in Play.
enum class MouseMode {
    Free, ///< Leave the pointer available for UI interaction.
    Relative ///< Capture motion automatically for the running camera.
};

/// @brief Register meshes and simulation callbacks for both hosts.
/// @details Populate before opening a project. Saved keys must remain stable between sessions.
class Registry {
public:
    /// @brief Install the built-in geometry.
    /// @details New registries contain a plane, cube, cylinder and sphere. Project registration supplies
    /// behaviours.
    Registry();

    /// @brief Select local conditions for future sessions.
    /// @details A new batch starts from Earth. Invalid input throws invalid_argument and preserves the prior selection.
    /// @param settings Up to four distinct local measurements.
    void selectEnvironment(std::initializer_list<EnvironmentSetting> settings);

    /// @brief Construct the next session snapshot.
    /// @details An absent selection uses the legacy defaults.
    /// @return Complete local conditions by value.
    PhysicalProfile sessionProfile() const;

    /// @brief Register an immutable mesh.
    /// @details Throws std::invalid_argument for invalid vertices, incomplete triangles, invalid
    /// detail layers or invalid keys. Paint errors identify the mesh, zero-based vertex index,
    /// position, affected channel and rejected value.
    /// @param key Unique nonempty asset name.
    /// @param mesh Shared, nonempty triangle list.
    /// @param details Optional immutable material tiles referenced by the vertices.
    void addMesh(std::string key, Mesh mesh, std::shared_ptr<const DetailMaps> details = { });

    /// @brief Register a behaviour prototype.
    /// @details Throws std::invalid_argument for a missing callback, invalid key, unnamed field or nonfinite
    /// default.
    /// @param key Unique nonempty behaviour name.
    /// @param defaults Editable numeric defaults.
    /// @param tick Callback copied for each attachment.
    /// @param mode Pointer handling when attached to the active camera.
    void addBehaviour(std::string key, Parameters defaults, Tick tick, MouseMode mode = MouseMode::Free);

    /// @brief Query the runtime pointer policy.
    /// @details Matches frame extraction by considering only the first visible camera in ID order.
    /// @param world Runtime hierarchy to inspect.
    /// @return True if any attachment on that camera requests relative motion.
    bool wantsMouseLook(const World& world) const;

    /// @brief Append a world update.
    /// @details Systems run in registration order. Invalid names and empty callbacks throw
    /// std::invalid_argument.
    /// @param key Unique nonempty system name.
    /// @param system Callback copied into each new session.
    void addSystem(std::string key, System system);

    /// @brief Enumerate world updates.
    /// @details Simulation copies the callbacks in this order at the start of Play.
    /// @return Borrowed sequence of keys and system prototypes.
    const std::vector<std::pair<std::string, System>>& systems() const;

    /// @brief Resolve a registered mesh.
    /// @details A missing key throws std::out_of_range.
    /// @param key Registered geometry name.
    /// @return Shared ownership of immutable vertices.
    Mesh mesh(const std::string& key) const;

    /// @brief Replace geometry and detail maps while preserving material controls.
    /// @details Clears any linked file path. A missing key throws std::out_of_range.
    /// @param target Surface to update.
    /// @param key Registered geometry name.
    void setMesh(Surface& target, const std::string& key) const;

    /// @brief Create a default material for registered geometry.
    /// @details A missing key throws std::out_of_range.
    /// @param key Registered geometry name.
    /// @return Surface retaining the mesh and its registry key.
    Surface surface(const std::string& key) const;

    /// @brief Create an editable behaviour attachment.
    /// @details Copies parameter defaults so edits remain local. Missing keys throw std::out_of_range.
    /// @param key Registered behaviour name.
    /// @return New script with its own parameter map.
    Script script(const std::string& key) const;

    /// @brief Instantiate a behaviour callback.
    /// @details Copies the prototype and its value captures. Missing keys throw std::out_of_range.
    /// @param key Registered behaviour name.
    /// @return Independent callback copy.
    Tick tick(const std::string& key) const;

    /// @brief List the available geometry.
    /// @details The editor uses these names to populate its palette.
    /// @return Read-only mesh table owned by the registry.
    const std::map<std::string, Mesh>& meshes() const;

    /// @brief List the available behaviours.
    /// @details The inspector uses the defaults to construct editable fields.
    /// @return Read-only table of default parameters and callback prototypes.
    const std::map<std::string, std::pair<Parameters, Tick>>& behaviours() const;

private:
    std::optional<PhysicalProfile> m_selection; ///< Validated settings for future sessions.
    std::vector<std::pair<std::string, System>> m_systems; ///< Ordered system prototypes.
    std::map<std::string, Mesh> m_meshes; ///< Shared immutable mesh library.
    std::map<std::string, std::shared_ptr<const DetailMaps>> m_details; ///< Optional tiles by mesh key.
    std::set<std::string> m_mouseLookBehaviours; ///< Keys requesting relative pointer input.
    std::map<std::string, std::pair<Parameters, Tick>>
        m_behaviours; ///< Defaults and tick prototypes indexed by script key.
};

/// @brief Install the optional project extension.
/// @details The source selected by ORION_EXTENSION defines this entry point for both hosts.
/// @param registry Registry to populate after standard registration.
void extendProject(Registry& registry);

/// @brief Install shared project behaviours.
/// @details Registers Spin, Move and Bob, then invokes the linked extension when present.
/// @param registry Registry to populate before loading projects.
void registerProject(Registry& registry);

/// @brief Run a disposable copy of the authored world.
/// @details A session owns its callbacks and advances at 60 Hz. Stopping releases all runtime changes.
class Simulation {
public:
    /// @brief Start Play or resume a paused session.
    /// @details A fresh session copies the world and binds callbacks before replacing state. Calling while
    /// running throws std::logic_error.
    /// @param source Authored world to copy on a fresh start.
    /// @param registry Callback prototypes for the new session.
    void play(const World& source, const Registry& registry);

    /// @brief End the current session.
    /// @details Releases the runtime world, callback instances, pending motion and accumulated time.
    void stop();

    /// @brief Inspect the active physical environment.
    /// @details Throws bad_optional_access while stopped. Stop invalidates the reference.
    /// @return Borrowed immutable session snapshot.
    const PhysicalProfile& physics() const;

    /// @brief Suspend or resume updates.
    /// @details Pausing clears pending look input. A stopped session remains stopped.
    /// @param paused True to pause an active session.
    void pause(bool paused);

    /// @brief Check whether simulation time is suspended.
    /// @details A paused session retains its world and permits single stepping.
    /// @return True only for a live, paused session.
    bool paused() const;

    /// @brief Check for a runtime world.
    /// @details Both running and paused sessions retain a world.
    /// @return True from successful Play until stop().
    bool active() const;

    /// @brief Inspect simulated state.
    /// @details Throws std::bad_optional_access while stopped. Stopping invalidates the reference.
    /// @return Borrowed runtime world.
    const World& world() const;

    /// @brief Advance a running session by elapsed time.
    /// @details Runs at most eight ticks, dropping excess stall time. Look accumulates until ticks run and is
    /// divided between them.
    /// @param seconds Positive finite elapsed seconds, otherwise ignored.
    /// @param input Movement axes shared by the frame’s ticks.
    /// @param controls Frame look displacement and speed modifier.
    void advance(double seconds, glm::vec3 input, Controls controls = { });

    /// @brief Run one fixed tick while paused.
    /// @details Running and stopped sessions ignore this request.
    /// @param input Movement axes for the tick.
    /// @param controls Look displacement and speed modifier for the tick.
    void step(glm::vec3 input, Controls controls = { });

private:
    /// @brief Bind one script slot to runtime state.
    /// @details A stable entity, slot and behaviour key allow captured state to survive successive updates.
    struct Instance {
        std::string key; ///< Behaviour bound to this slot.
        Parameters parameters; ///< Settings copied before dispatch.
        Tick tick; ///< Callback with per-attachment state.
    };

    /// @brief Dispatch a single fixed update.
    /// @details Runs systems, reconciles script slots and invokes visible entities in ID order before
    /// incrementing time.
    /// @param input Movement axes for this tick.
    /// @param controls Look and speed for this tick.
    void update(glm::vec3 input, Controls controls);
    unsigned m_pendingActions { 0 }; ///< Coalesced action presses awaiting a fixed tick.
    glm::vec2 m_pendingLook { 0 }; ///< Undispatched angular displacement in degrees.
    std::optional<PhysicalProfile> m_physics; ///< Immutable during Play.
    std::optional<World> m_world; ///< Disposable runtime copy while active.

    /// @brief Reconcile runtime callbacks with the world.
    /// @details Copies parameters before dispatch so a callback can safely edit its own attachment. Matching
    /// slots retain captured state.
    void bind();
    std::map<Id, std::vector<Instance>> m_instances; ///< Per-entity script slots in dispatch order.
    std::vector<System> m_systems; ///< Session-local copies of world callbacks.
    std::map<std::string, Tick> m_prototypes; ///< Factories for new or changed script slots.
    bool m_paused { false }; ///< Whether fixed updates are suspended.
    double m_fractionalTicks { 0 }; ///< Elapsed fraction carried to the next frame.
    std::uint64_t m_ticks { 0 }; ///< Completed updates since Play began.
};
}
