#include "History.h"
#include <algorithm>
#include <cmath>
#include <glm/gtc/matrix_transform.hpp>
#include <limits>
#include <orion/Document.h>
#include <stdexcept>

namespace Orion {
void Entity::replaceSurface(std::optional<Surface> next, float seconds)
{
    if (!std::isfinite(seconds) || seconds < 0)
        throw std::invalid_argument("Invalid surface transition duration");
    outgoing = seconds > 0 && surface ? std::make_shared<const Surface>(std::move(*surface)) : nullptr;
    surface = std::move(next);
    transitionSeconds = seconds;
    progress = seconds > 0 ? 0.f : 1.f;
}

void Entity::advanceSurface(float seconds)
{
    if (!std::isfinite(seconds) || seconds < 0)
        throw std::invalid_argument("Invalid surface transition interval");
    if (!transitionSeconds)
        return;
    progress = std::min(1.f, progress + seconds / transitionSeconds);
    if (progress == 1) {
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
    if (cell.canopy > cell.elevation || cell.storage > 0) {
        float drip = std::min(.01f, cell.storage);
        float capture = cell.canopy > cell.elevation
            ? std::min(.6f * input, .6f - cell.storage + drip)
            : 0.f;
        cell.storage += capture - drip;
        input += drip - capture;
    }
    cell.water = std::max(0.f, cell.water + input - .25f * (evaporation + cell.loss));
}

void RainField::advance(float rain, float evaporation)
{
    if (!std::isfinite(rain) || !std::isfinite(evaporation) || rain < 0 || evaporation < 0)
        throw std::invalid_argument("Invalid rain or evaporation rate");
    for (RainCell& cell : cells) {
        wetCell(rain, cell, evaporation);
    }

    // Each shared face is processed once. A cell can give at most a quarter
    // of its water to each neighbour. Apply transfers simultaneously.
    std::array<float, side * side> change { };
    auto flow = [&](int i, int j) {
        const RainCell& a = cells[i];
        const RainCell& b = cells[j];
        float head = (a.elevation - b.elevation) * 1000 + a.water - b.water;
        float transfer = std::clamp(.125f * head, -.25f * b.water, .25f * a.water);
        change[i] -= transfer;
        change[j] += transfer;
    };
    for (int i = 0; i < side * side; ++i) {
        if (i % side)
            flow(i, i - 1);
        if (i >= side)
            flow(i, i - side);
    }
    for (int i = 0; i < side * side; ++i)
        cells[i].water += change[i];
}

float RainField::exposure(glm::vec3 point) const
{
    glm::vec2 offset = (glm::vec2(point.x, point.z) - origin) / spacing;
    if (!(offset.x >= 0 && offset.y >= 0 && offset.x < side && offset.y < side))
        return 1;
    const RainCell& cell = cells[int(offset.y) * side + int(offset.x)];
    if (point.y + .05f < cell.cover)
        return 0;
    return point.y < cell.canopy ? .4f : 1.f;
}

bool RainField::sheltered(glm::vec3 point) const
{
    return exposure(point) == 0;
}

glm::mat4 Transform::matrix() const
{
    glm::mat4 result = glm::translate(glm::mat4(1), position);
    glm::vec3 radians = glm::radians(rotation);
    result = glm::rotate(result, radians.z, { 0, 0, 1 });
    result = glm::rotate(result, radians.y, { 0, 1, 0 });
    result = glm::rotate(result, radians.x, { 1, 0, 0 });
    return glm::scale(result, scale);
}

Id World::create(std::string name, std::optional<Id> restored)
{
    Id id = restored.value_or(m_next);
    if (!id || id == std::numeric_limits<Id>::max() || contains(id))
        throw std::invalid_argument("Invalid or duplicate entity ID");
    m_entities[id].name = std::move(name);
    m_parents[id] = 0;
    m_next = std::max(m_next, id + 1);
    return id;
}

bool World::reparent(Id child, Id target)
{
    if (!contains(child) || (target && !contains(target)))
        return false;
    for (Id ancestor = target; ancestor; ancestor = parent(ancestor)) {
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
        Id copy = create(at(source).name);
        at(copy) = at(source);
        copies[source] = copy;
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
    for (; id; id = parent(id))
        result = at(id).transform.matrix() * result;
    return result;
}

bool World::visible(Id id) const
{
    for (; id; id = parent(id)) {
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

Id World::parent(Id id) const { return m_parents.at(id); }

bool World::contains(Id id) const { return m_entities.contains(id); }

Entity& World::at(Id id) { return m_entities.at(id); }

const Entity& World::at(Id id) const { return m_entities.at(id); }

const std::map<Id, Entity>& World::entities() const { return m_entities; }

World& Document::draft() { return m_draft; }

const World& Document::draft() const { return m_draft; }

bool Document::dirty() const { return m_saved != m_draft; }
}
