#include <algorithm>
#include <cmath>
#include <orion/Simulation.h>
#include <stdexcept>

namespace orion {
void Registry::addBehaviour(std::string key, Parameters defaults, Tick tick, MouseMode mode)
{
    for (auto& [name, value] : defaults) {
        if (name.empty() || !std::isfinite(value))
            throw std::invalid_argument("Invalid behaviour parameter");
    }
    if (key.empty() || !tick || !m_behaviours.try_emplace(key, std::move(defaults), std::move(tick)).second)
        throw std::invalid_argument("Invalid or duplicate behaviour: " + key);
    if (mode == MouseMode::Relative)
        m_mouseLookBehaviours.insert(std::move(key));
}

bool Registry::wantsMouseLook(const World& world) const
{
    if (m_mouseLookBehaviours.empty())
        return false;
    // Match extract() even if a system switches cameras while running.
    for (const auto& [id, entity] : world.entities()) {
        if (entity.camera.has_value() && world.visible(id))
            return std::ranges::any_of(
                entity.scripts, [&](const Script& script) { return m_mouseLookBehaviours.contains(script.key); });
    }
    return false;
}

void Registry::addSystem(std::string key, System system)
{
    if (key.empty() || !system || (std::ranges::any_of(m_systems, [&](const std::pair<std::string, System>& entry) {
            return entry.first == key;
        })))
        throw std::invalid_argument("Invalid or duplicate system: " + key);
    m_systems.emplace_back(std::move(key), std::move(system));
}

void Simulation::play(const World& source, const Registry& registry)
{
    if (paused()) {
        pause(false);
        return;
    }
    if (active())
        throw std::logic_error("Simulation is already running");
    Simulation candidate;
    candidate.m_world = source;
    for (auto& [key, behaviour] : registry.behaviours())
        candidate.m_prototypes.emplace(key, behaviour.second);
    for (auto& [key, system] : registry.systems())
        candidate.m_systems.push_back(system);
    candidate.bind();
    *this = std::move(candidate);
}

// A script retains state while its entity, slot and key match. Copy parameters
// before dispatch so a callback editing its own entity cannot invalidate them.
void Simulation::bind()
{
    std::erase_if(m_instances, [this](const std::pair<const Id, std::vector<Instance>>& pair) {
        return !m_world->contains(pair.first) || m_world->at(pair.first).scripts.empty();
    });
    for (auto& [id, entity] : m_world->entities()) {
        if (entity.scripts.empty())
            continue;
        std::vector<Instance>& slots = m_instances[id];
        slots.resize(entity.scripts.size());
        for (size_t i = 0; i < slots.size(); ++i) {
            const Script& script = entity.scripts[i];
            Instance& slot       = slots[i];
            if (!slot.tick || slot.key != script.key) {
                slot.tick = m_prototypes.at(script.key);
                slot.key  = script.key;
            }
            if (slot.parameters != script.parameters)
                slot.parameters = script.parameters;
        }
    }
}

void Simulation::stop()
{
    *this = Simulation();
}

void Simulation::advance(double seconds, glm::vec3 input, Controls controls)
{
    if (!active() || paused() || !std::isfinite(seconds) || (seconds <= 0))
        return;
    m_world->sounds.clear();
    constexpr int maxSteps = 8;
    // Accumulate in ticks. Round only within a trillionth of a tick at
    // integral boundaries so a 144 Hz display cannot defer tick 60 by one frame.
    constexpr double tolerance = 1e-12;
    m_fractionalTicks += std::min(seconds / Step::seconds, double(maxSteps));
    int ticks         = std::min(maxSteps, int(std::floor(m_fractionalTicks + tolerance)));
    m_fractionalTicks = std::max(0., m_fractionalTicks - ticks);
    m_pendingLook += controls.look;
    m_pendingActions |= controls.actions;
    if (!static_cast<bool>(ticks))
        return;
    controls.look    = m_pendingLook / float(ticks);
    m_pendingLook    = { };
    controls.actions = m_pendingActions;
    m_pendingActions = 0;
    for (int i = 0; i < ticks; ++i) {
        update(input, controls);
        controls.actions = 0;
    }
}

void Simulation::step(glm::vec3 input, Controls controls)
{
    if (paused()) {
        m_world->sounds.clear();
        update(input, controls);
    }
}

void Simulation::update(glm::vec3 input, Controls controls)
{
    Step tick { input, m_ticks * Step::seconds, glm::mat3(1), controls };
    tick.manual = paused();
    for (System& system : m_systems)
        system(*m_world, tick);
    tick.apertures = m_world->apertures;
    bind();
    for (auto& [id, slots] : m_instances) {
        if (!m_world->visible(id))
            continue;
        Step entityStep = tick;
        Id parent       = m_world->parent(id);
        if (parent != 0) {
            // The determinant can underflow in float even for an invertible parent.
            glm::dmat3 basis(m_world->matrix(parent));
            entityStep.worldToParent = glm::mat3(glm::inverse(basis));
        }
        for (Instance& slot : slots)
            slot.tick(m_world->at(id), slot.parameters, entityStep);
    }
    ++m_ticks;
}

const std::vector<std::pair<std::string, System>>& Registry::systems() const
{
    return m_systems;
}

Mesh Registry::mesh(const std::string& key) const
{
    return m_meshes.at(key);
}

Surface Registry::surface(const std::string& key) const
{
    Surface result;
    setMesh(result, key);
    return result;
}

Script Registry::script(const std::string& key) const
{
    return { key, m_behaviours.at(key).first };
}

Tick Registry::tick(const std::string& key) const
{
    return m_behaviours.at(key).second;
}

const std::map<std::string, Mesh>& Registry::meshes() const
{
    return m_meshes;
}

const std::map<std::string, std::pair<Parameters, Tick>>& Registry::behaviours() const
{
    return m_behaviours;
}

void Simulation::pause(bool paused)
{
    m_paused = active() && paused;
    if (m_paused) {
        m_pendingLook    = { };
        m_pendingActions = 0;
    }
}

bool Simulation::paused() const
{
    return m_paused;
}

bool Simulation::active() const
{
    return m_world.has_value();
}

const World& Simulation::world() const
{
    return m_world.value();
}
}
