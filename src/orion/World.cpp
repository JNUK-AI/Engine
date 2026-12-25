#include "History.h"
#include <algorithm>
#include <cmath>
#include <glm/gtc/matrix_transform.hpp>
#include <limits>
#include <orion/Document.h>
#include <stdexcept>

namespace orion {
void Entity::replaceSurface(std::optional<Surface> next, float seconds)
{
    if (!std::isfinite(seconds) || (seconds < 0))
        throw std::invalid_argument("Invalid surface transition duration");
    const bool keepOutgoing = (seconds > 0) && surface.has_value();

    outgoing          = keepOutgoing ? std::make_shared<const Surface>(std::move(*surface)) : nullptr;
    surface           = std::move(next);
    transitionSeconds = seconds;
    progress          = seconds > 0 ? 0.f : 1.f;
}

void Entity::advanceSurface(float seconds)
{
    if (!std::isfinite(seconds) || (seconds < 0))
        throw std::invalid_argument("Invalid surface transition interval");
    if (!static_cast<bool>(transitionSeconds))
        return;
    progress = std::min(1.f, progress + seconds / transitionSeconds);
    if (orion::exactEqual(progress, 1)) {
        outgoing.reset();
        transitionSeconds = 0;
    }
}

/// @brief Wet cell.
/// @details Drain canopy storage before applying evaporation.
/// @param rain Input rain.
/// @param cell Updated cell.
/// @param evaporation Input evaporation.
static void wetCell(float rain, RainCell& cell, float evaporation)
{
    // Drain previously intercepted rain before filling the leaves again.
    // Excess beyond the storage capacity reaches the ground immediately.
    float input = .25f * rain;
    if ((cell.canopy > cell.elevation) || (cell.storage > 0)) {
        float drip    = std::min(.01f, cell.storage);
        float capture = cell.canopy > cell.elevation ? std::min(.6f * input, .6f - cell.storage + drip) : 0.f;
        cell.storage += capture - drip;
        input += drip - capture;
    }
    cell.water = std::max(0.f, cell.water + input - .25f * (evaporation + cell.loss));
}

void RainField::advance(float rain, float evaporation)
{
    if (!std::isfinite(rain) || !std::isfinite(evaporation) || (rain < 0) || (evaporation < 0))
        throw std::invalid_argument("Invalid rain or evaporation rate");
    for (RainCell& cell : cells) {
        wetCell(rain, cell, evaporation);
    }

    // Each shared face is processed once. A cell can give at most a quarter
    // of its water to each neighbour. Apply transfers simultaneously.
    std::array<float, static_cast<unsigned long>(side * side)> change { };
    auto flow = [&](int i, int j) {
        const RainCell& a = cells[static_cast<unsigned long>(i)];
        const RainCell& b = cells[static_cast<unsigned long>(j)];
        float head        = (a.elevation - b.elevation) * 1000 + a.water - b.water;
        float transfer    = std::clamp(.125f * head, -.25f * b.water, .25f * a.water);
        change[static_cast<unsigned long>(i)] -= transfer;
        change[static_cast<unsigned long>(j)] += transfer;
    };
    for (int i = 0; i < side * side; ++i) {
        if (static_cast<bool>(i % side))
            flow(i, i - 1);
        if (i >= side)
            flow(i, i - side);
    }
    for (int i = 0; i < side * side; ++i)
        cells[static_cast<unsigned long>(i)].water += change[static_cast<unsigned long>(i)];
}

float RainField::exposure(glm::vec3 point) const
{
    glm::vec2 offset = (glm::vec2(point.x, point.z) - origin) / spacing;
    if (!((offset.x >= 0) && (offset.y >= 0) && (offset.x < side) && (offset.y < side)))
        return 1;
    const RainCell& cell = cells[static_cast<unsigned long>(int(offset.y) * side + int(offset.x))];
    if (point.y + .05f < cell.cover)
        return 0;
    return point.y < cell.canopy ? .4f : 1.f;
}

bool RainField::sheltered(glm::vec3 point) const
{
    return orion::exactEqual(exposure(point), 0);
}

glm::mat4 Transform::matrix() const
{
    glm::mat4 result  = glm::translate(glm::mat4(1), position);
    glm::vec3 radians = glm::radians(rotation);
    result            = glm::rotate(result, radians.z, { 0, 0, 1 });
    result            = glm::rotate(result, radians.y, { 0, 1, 0 });
    result            = glm::rotate(result, radians.x, { 1, 0, 0 });
    return glm::scale(result, scale);
}

Id World::create(std::string name, std::optional<Id> restored)
{
    Id id = restored.value_or(m_next);
    if (!static_cast<bool>(id) || (id == std::numeric_limits<Id>::max()) || contains(id))
        throw std::invalid_argument("Invalid or duplicate entity ID");
    m_entities[id].name = std::move(name);
    m_parents[id]       = 0;
    m_next              = std::max(m_next, id + 1);
    return id;
}

bool World::reparent(Id child, Id target)
{
    if (!contains(child) || (static_cast<bool>(target) && !contains(target)))
        return false;
    for (Id ancestor = target; static_cast<bool>(ancestor); ancestor = parent(ancestor)) {
        if (ancestor == child)
            return false;
    }
    m_parents.at(child) = target;
    return true;
}

// Breadth-first order guarantees each cloned parent exists before its children.
std::vector<Id> World::branch(Id root) const
{
    if (!contains(root))
        throw std::out_of_range("Unknown entity");
    std::multimap<Id, Id> children;
    for (auto [id, ancestor] : m_parents)
        children.emplace(ancestor, id);
    std::vector<Id> result { root };
    for (size_t i = 0; i < result.size(); ++i) {
        auto [it, end] = children.equal_range(result[i]);
        for (; it != end; ++it)
            result.push_back(it->second);
    }
    return result;
}

Id World::duplicate(Id root)
{
    std::map<Id, Id> copies;
    for (Id source : branch(root)) {
        Id copy            = create(at(source).name);
        at(copy)           = at(source);
        copies[source]     = copy;
        m_parents.at(copy) = source == root ? parent(source) : copies.at(parent(source));
    }
    at(copies.at(root)).name += " copy";
    return copies.at(root);
}

void World::erase(Id root)
{
    for (Id id : branch(root)) {
        m_entities.erase(id);
        m_parents.erase(id);
    }
}

glm::mat4 World::matrix(Id id) const
{
    glm::mat4 result(1);
    for (; static_cast<bool>(id); id = parent(id))
        result = at(id).transform.matrix() * result;
    return result;
}

bool World::visible(Id id) const
{
    for (; static_cast<bool>(id); id = parent(id)) {
        if (!at(id).enabled)
            return false;
    }
    return true;
}

Document::Document(World world)
    : m_draft(std::move(world))
    , m_committed(m_draft)
    , m_saved(m_draft)
{
}

void Document::markSaved()
{
    commit();
    m_saved = m_draft;
}

void Document::commit()
{
    if (m_committed == m_draft)
        return;
    m_past.push_back(std::move(m_committed));
    if (evictOldest(m_past.size()))
        m_past.pop_front();
    m_committed = m_draft;
    m_future.clear();
}

bool Document::undo()
{
    commit();
    if (m_past.empty())
        return false;
    m_future.push_back(std::move(m_committed));
    m_committed = std::move(m_past.back());
    m_past.pop_back();
    m_draft = m_committed;
    return true;
}

bool Document::redo()
{
    commit();
    if (m_future.empty())
        return false;
    m_past.push_back(std::move(m_committed));
    m_committed = std::move(m_future.back());
    m_future.pop_back();
    m_draft = m_committed;
    return true;
}

Id World::parent(Id id) const
{
    return m_parents.at(id);
}

bool World::contains(Id id) const
{
    return m_entities.contains(id);
}

Entity& World::at(Id id)
{
    return m_entities.at(id);
}

const Entity& World::at(Id id) const
{
    return m_entities.at(id);
}

const std::map<Id, Entity>& World::entities() const
{
    return m_entities;
}

World& Document::draft()
{
    return m_draft;
}

const World& Document::draft() const
{
    return m_draft;
}

bool Document::dirty() const
{
    return m_saved != m_draft;
}

bool Transform::operator==(const Transform& other) const
{
    return (position == other.position) && (rotation == other.rotation) && (scale == other.scale);
}

bool Weather::operator==(const Weather& other) const
{
    return exactEqual(cloudCover, other.cloudCover) && exactEqual(rain, other.rain)
        && exactEqual(wetness, other.wetness) && exactEqual(phase, other.phase) && exactEqual(night, other.night)
        && exactEqual(lampPower, other.lampPower);
}

bool Whitewater::operator==(const Whitewater& other) const
{
    return (velocity == other.velocity) && exactEqual(phase, other.phase) && (obstacles == other.obstacles);
}

/// @brief Compare authored geometry and material properties of two surfaces.
/// @details Checks mesh identity, keys, colour, roughness, metallic and detail maps.
/// @param a First surface snapshot.
/// @param b Second surface snapshot.
/// @return True when appearance fields match exactly.
static bool sameSurfaceAppearance(const Surface& a, const Surface& b)
{
    return (a.mesh == b.mesh) && (a.key == b.key) && (a.source == b.source) && (a.color == b.color)
        && exactEqual(a.metallic, b.metallic) && exactEqual(a.roughness, b.roughness) && (a.details == b.details);
}

/// @brief Compare runtime wave, weather and foliage properties of two surfaces.
/// @details Checks dynamic animation, weather override and wind state fields.
/// @param a First surface snapshot.
/// @param b Second surface snapshot.
/// @return True when runtime fields match exactly.
static bool sameSurfaceRuntime(const Surface& a, const Surface& b)
{
    return (a.swell == b.swell) && (a.chop == b.chop) && (a.amplitudes == b.amplitudes)
        && (a.whitewater == b.whitewater) && (a.drift == b.drift) && (a.rainField == b.rainField)
        && (a.downlights == b.downlights) && (a.weather == b.weather) && (a.wind == b.wind)
        && (a.foliageFade == b.foliageFade);
}

bool Surface::operator==(const Surface& other) const
{
    return sameSurfaceAppearance(*this, other) && sameSurfaceRuntime(*this, other);
}

bool Light::operator==(const Light& other) const
{
    return (color == other.color) && exactEqual(intensity, other.intensity) && exactEqual(halfAngle, other.halfAngle);
}

bool Lens::operator==(const Lens& other) const
{
    return exactEqual(verticalFov, other.verticalFov) && (viewRotation == other.viewRotation)
        && exactEqual(eyeLift, other.eyeLift);
}

bool Script::operator==(const Script& other) const
{
    return (key == other.key) && (parameters == other.parameters);
}

bool AmbientMix::operator==(const AmbientMix& other) const
{
    return exactEqual(gain, other.gain) && exactEqual(brightness, other.brightness) && exactEqual(rate, other.rate);
}

bool AmbientLayer::operator==(const AmbientLayer& other) const
{
    return (loop == other.loop) && (mix == other.mix);
}

bool Entity::operator==(const Entity& other) const
{
    return (name == other.name) && (enabled == other.enabled) && (transform == other.transform)
        && (surface == other.surface) && (light == other.light) && (camera == other.camera)
        && (scripts == other.scripts) && (ambience == other.ambience) && (outgoing == other.outgoing)
        && exactEqual(progress, other.progress) && exactEqual(transitionSeconds, other.transitionSeconds);
}

bool SoundCue::operator==(const SoundCue& other) const
{
    return exactEqual(time, other.time) && (samples == other.samples) && exactEqual(gain, other.gain);
}

bool World::operator==(const World& other) const
{
    return (apertures == other.apertures) && (ambience == other.ambience) && (sounds == other.sounds)
        && (ambientMix == other.ambientMix) && (m_entities == other.m_entities) && (m_parents == other.m_parents)
        && (m_next == other.m_next);
}
}
