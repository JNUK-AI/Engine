#include <algorithm>
#include <cmath>
#include <engine/Simulation.h>
#include <stdexcept>

namespace Engine {
void Registry::addBehaviour(std::string key, Parameters defaults, Tick tick)
{
    for (auto& [name, value] : defaults) {
        if (name.empty() || !std::isfinite(value))
            throw std::invalid_argument("Invalid behaviour parameter");
    }
    if (key.empty() || !tick || !m_behaviours.try_emplace(key, std::move(defaults), std::move(tick)).second)
        throw std::invalid_argument("Invalid or duplicate behaviour: " + key);
}

void Registry::addSystem(std::string key, System system)
{
    if (key.empty() || !system || std::ranges::any_of(m_systems, [&](const auto& entry) { return entry.first == key; }))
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

/// A script retains state while its entity, slot and key match. Copy parameters
/// before dispatch so a callback editing its own entity cannot invalidate them.
void Simulation::bind()
{
    std::erase_if(m_instances, [this](auto& pair) {
        return !m_world->contains(pair.first) || m_world->at(pair.first).scripts.empty();
    });
    for (auto& [id, entity] : m_world->entities()) {
        if (entity.scripts.empty())
            continue;
        auto& slots = m_instances[id];
        slots.resize(entity.scripts.size());
        for (size_t i = 0; i < slots.size(); ++i) {
            auto& script = entity.scripts[i];
            auto& slot = slots[i];
            if (!slot.tick || slot.key != script.key) {
                slot.tick = m_prototypes.at(script.key);
                slot.key = script.key;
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

void Simulation::advance(double seconds, glm::vec3 input)
{
    if (!active() || paused() || !std::isfinite(seconds) || seconds <= 0)
        return;
    constexpr int maxSteps = 8;
    // Accumulate in ticks. Round only within a trillionth of a tick at
    // integral boundaries so a 144 Hz display cannot defer tick 60 by one frame.
    constexpr double tolerance = 1e-12;
    m_fractionalTicks += std::min(seconds / Step::seconds, double(maxSteps));
    int ticks = std::min(maxSteps, int(std::floor(m_fractionalTicks + tolerance)));
    m_fractionalTicks = std::max(0., m_fractionalTicks - ticks);
    for (int i = 0; i < ticks; ++i)
        update(input);
}

void Simulation::step(glm::vec3 input)
{
    if (paused())
        update(input);
}

void Simulation::update(glm::vec3 input)
{
    Step tick { input, m_ticks * Step::seconds };
    for (auto& system : m_systems)
        system(*m_world, tick);
    bind();
    for (auto& [id, slots] : m_instances) {
        if (!m_world->visible(id))
            continue;
        auto entityStep = tick;
        if (auto parent = m_world->parent(id)) {
            // The determinant can underflow in float even for an invertible parent.
            auto basis = glm::dmat3(m_world->matrix(parent));
            entityStep.worldToParent = glm::mat3(glm::inverse(basis));
        }
        for (auto& slot : slots)
            slot.tick(m_world->at(id), slot.parameters, entityStep);
    }
    ++m_ticks;
}
}
