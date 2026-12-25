#include <algorithm>
#include <cmath>
#include <glm/gtc/constants.hpp>
#include <limits>
#include <orion/Simulation.h>
#include <orion/Vehicle.h>
#include <queue>
#include <stdexcept>
#include <tuple>

namespace orion {
void DriverVision::look(float degrees)
{
    if (!std::isfinite(degrees) || !((turnLimit >= 0) && (turnRate >= 0)))
        throw std::invalid_argument("Invalid head rotation");
    float step = turnRate * float(Step::seconds);
    yaw += std::clamp(std::clamp(degrees, -turnLimit, turnLimit) - yaw, -step, step);
}

bool DriverVision::includes(glm::vec3 delta) const
{
    float bearing   = glm::degrees(std::atan2(delta.x, -delta.z));
    float elevation = glm::degrees(std::atan2(delta.y, std::hypot(delta.x, delta.z)));
    return (glm::length(delta) <= range) && (std::abs(std::remainder(bearing - yaw, 360.f)) <= horizontal * .5f)
        && (std::abs(elevation) <= vertical * .5f);
}

/// @brief Intersects wall.
/// @details Test the height-clipped sight ray against the barrier centre line.
/// @tparam CrossFn Callable for cross.
/// @param cross Input cross.
/// @param ray Input ray.
/// @param edge Input edge.
/// @param wall Input wall.
/// @param a First operand.
/// @return Whether the clipped sight line crosses the wall.
template <typename CrossFn>
static bool intersectsWall(const CrossFn& cross, glm::vec2 ray, glm::vec2 edge, const WalkerBarrier& wall, glm::vec2 a)
{
    float det = cross(ray, edge);
    if (!orion::exactEqual(det, 0)) {
        float t = cross(wall.a - a, edge) / det;
        float u = cross(wall.a - a, ray) / det;
        if ((t >= 0) && (t <= 1) && (u >= 0) && (u <= 1))
            return true;
    }
    return false;
}

bool DriverVision::blocked(glm::vec3 eye, glm::vec3 target, const WalkerBarrier& wall)
{
    if ((std::min(eye.y, target.y) > wall.top) || (std::max(eye.y, target.y) < wall.bottom))
        return false;
    glm::vec2 a(eye.x, eye.z), b(target.x, target.z);
    if (!orion::exactEqual(target.y, eye.y)) {
        float low     = (wall.bottom - eye.y) / (target.y - eye.y);
        float high    = (wall.top - eye.y) / (target.y - eye.y);
        glm::vec2 ray = b - a;
        b             = a + ray * std::min(1.f, std::max(low, high));
        a += ray * std::max(0.f, std::min(low, high));
    }
    auto cross     = [](glm::vec2 u, glm::vec2 v) { return u.x * v.y - u.y * v.x; };
    glm::vec2 ray  = b - a;
    glm::vec2 edge = wall.b - wall.a;
    if (intersectsWall(cross, ray, edge, wall, a))
        return true;
    auto touches = [&](glm::vec2 p, glm::vec2 start, glm::vec2 axis) {
        float length = glm::dot(axis, axis);
        float t      = length > 0 ? std::clamp(glm::dot(p - start, axis) / length, 0.f, 1.f) : 0;
        return glm::distance(p, start + t * axis) <= wall.radius;
    };
    return (touches(a, wall.a, edge)) || (touches(b, wall.a, edge)) || (touches(wall.a, a, ray))
        || (touches(wall.b, a, ray));
}

std::optional<glm::vec3> VisualTrack::update(std::optional<glm::vec3> sighting, ObservedTurn flash)
{
    if ((m_turn != ObservedTurn::None) && (++m_flashAge > 60))
        m_turn = ObservedTurn::None;
    if (sighting) {
        glm::vec3 p = *sighting;
        if (!std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z))
            throw std::invalid_argument("Invalid visual observation");
        if (flash != ObservedTurn::None) {
            m_turn     = flash;
            m_flashAge = 0;
        }
        if (m_seen) {
            glm::vec3 delta = p - *m_seen;
            m_velocity      = glm::vec2(delta.x, delta.z) / float((m_age + 1) * Step::seconds);
        }
        m_seen = p;
        m_age  = 0;
        return p;
    }
    if (!m_seen)
        return std::nullopt;
    if (++m_age > retention) {
        *this = { };
        return std::nullopt;
    }
    return *m_seen + glm::vec3(m_velocity.x, 0, m_velocity.y) * float(m_age * Step::seconds);
}

void DriverAttention::rememberGaze(const DriverVision& eyes, const std::optional<float>& bearing)
{
    if (static_cast<bool>(m_left))
        --m_left;
    if (static_cast<bool>(m_right))
        --m_right;
    // Looking at crossing traffic already covers that side. Only credit
    // observations made after the head actually turned toward the threat.
    if (bearing.has_value() && (eyes.yaw >= 25) && (*bearing > 0))
        m_watch = std::clamp(m_watch + 1, 1, 9);
    else if (bearing.has_value() && (eyes.yaw <= -25) && (*bearing < 0))
        m_watch = std::clamp(m_watch - 1, -9, -1);
    else
        m_watch = 0;
    if (std::abs(m_watch) == 9)
        (m_watch > 0 ? m_right : m_left) = VisualTrack::retention;
}

bool DriverAttention::trackHazard(DriverVision& eyes, const std::optional<float>& bearing, bool blocked)
{
    if (bearing.has_value() || blocked) {
        m_side  = 0;
        m_dwell = 0;
        if (std::abs(m_watch) == 9) {
            m_forward = 12;
        } else if (static_cast<bool>(m_forward) && (orion::exactEqual(eyes.yaw, 0))) {
            --m_forward;
        } else {
            // Retain the forward hold counter until eyes return to centre.
        }
        // The eyes can follow the last part of a turn without rotating the head fully.
        float target = bearing.value_or(0);
        eyes.look(std::clamp(.75f * target, -55.f, 55.f));
        return true;
    }
    return false;
}

bool DriverAttention::scanJunction(DriverVision& eyes)
{
    if (!static_cast<bool>(m_side) && (!static_cast<bool>(m_left) || !static_cast<bool>(m_right)))
        m_side = static_cast<bool>(m_right) ? -1 : 1;
    if (!static_cast<bool>(m_side)) {
        eyes.look(0);
        return orion::exactEqual(eyes.yaw, 0);
    }
    float target = m_side * std::min(45.f, eyes.turnLimit);
    if ((orion::exactEqual(eyes.yaw, target)) && (++m_dwell >= 9)) {
        (m_side > 0 ? m_right : m_left) = VisualTrack::retention;
        m_side                          = 0;
        m_dwell                         = 0;
        m_forward                       = (static_cast<bool>(m_left) && static_cast<bool>(m_right)) ? 0u : 12u;
        target                          = 0;
    }
    eyes.look(target);
    return false;
}

bool DriverAttention::advance(DriverVision& eyes, bool approaching, bool blocked, std::optional<float> bearing)
{
    if (!approaching) {
        *this = { };
        eyes.look(0);
        return true;
    }
    rememberGaze(eyes, bearing);
    if (trackHazard(eyes, bearing, blocked))
        return false;
    if (static_cast<bool>(m_forward)) {
        if (orion::exactEqual(eyes.yaw, 0))
            --m_forward;
        eyes.look(0);
        return false;
    }
    return scanJunction(eyes);
}

void LaneNetwork::measureSegments()
{
    for (const LaneNode& node : m_nodes) {
        if ((node.next >= m_nodes.size()) || !std::isfinite(node.limit) || (node.limit <= 0)
            || !std::isfinite(node.setback) || (node.setback < 0))
            throw std::invalid_argument("Invalid lane link or speed");
        float length = glm::distance(node.point, m_nodes[node.next].point);
        if (!std::isfinite(length) || ((node.next != m_lengths.size()) && (length < .01f)))
            throw std::invalid_argument("Degenerate lane segment");
        m_lengths.push_back(length);
    }
}

void LaneNetwork::indexBranches(const std::vector<std::pair<size_t, size_t>>& branches)
{
    for (auto [from, to] : branches) {
        if ((from >= size()) || (to >= size()) || (m_nodes[from].next == to) || !static_cast<bool>(m_lengths[from]))
            throw std::invalid_argument("Invalid lane branch");
        float length = glm::distance(m_nodes[from].point, m_nodes[to].point);
        if (!((length >= .01f) && std::isfinite(length))
            || std::ranges::find(m_branches[from], to) != m_branches[from].end())
            throw std::invalid_argument("Degenerate or duplicate lane branch");
        m_branches[from].push_back(to);
    }
}

LaneNetwork::LaneNetwork(std::vector<LaneNode> nodes, std::vector<std::pair<size_t, size_t>> branches)
    : m_nodes(std::move(nodes))
{
    if (m_nodes.empty())
        throw std::invalid_argument("Empty lane network");
    measureSegments();
    indexBranches(branches);
    for (size_t i = 0; i < size(); ++i) {
        if (!m_nodes[i].circulating)
            continue;
        size_t next = m_nodes[i].next;
        if (!m_nodes[next].circulating)
            next = i;
        decltype(m_branches.begin()) branchesAt = m_branches.find(i);
        if (branchesAt != m_branches.end()) {
            for (size_t branch : branchesAt->second) {
                if (!m_nodes[branch].circulating)
                    continue;
                if (next != i) {
                    next = i;
                    break;
                }
                next = branch;
            }
        }
        if (next != i)
            m_rim.emplace(i, next);
    }
}

unsigned LaneNetwork::closestSharedSection(glm::vec2 eye, float radius) const
{
    if (!((radius > 0) && std::isfinite(radius) && std::isfinite(glm::length(eye))))
        throw std::invalid_argument("Invalid shared lane search");
    unsigned section = 0;
    for (const LaneNode& node : m_nodes) {
        float distance = glm::distance(node.point, eye);
        if (static_cast<bool>(node.shared) && (distance <= radius)) {
            radius  = distance;
            section = node.shared;
        }
    }

    return section;
}

std::vector<std::vector<size_t>> LaneNetwork::incomingLinks() const
{
    std::vector<std::vector<size_t>> incoming(size());
    for (size_t i = 0; i < size(); ++i) {
        if (i != m_nodes[i].next)
            incoming[m_nodes[i].next].push_back(i);
        decltype(m_branches.begin()) it = m_branches.find(i);
        if (it != m_branches.end()) {
            for (size_t next : it->second) {
                incoming[next].push_back(i);
            }
        }
    }

    return incoming;
}

size_t LaneNetwork::traceApproach(size_t i, const std::vector<std::vector<size_t>>& incoming, float& approach) const
{
    size_t first    = i;
    glm::vec2 along = glm::normalize(m_nodes[m_nodes[i].next].point - m_nodes[i].point);
    while ((approach < 55) && !incoming[first].empty()) {
        auto score = [&](size_t n) { return glm::dot(along, glm::normalize(m_nodes[first].point - m_nodes[n].point)); };
        size_t previous = *std::ranges::max_element(incoming[first], { }, score);
        if (static_cast<bool>(shared(previous)))
            break;
        glm::vec2 delta = m_nodes[first].point - m_nodes[previous].point;
        along           = glm::normalize(delta);
        approach += glm::length(delta);
        first = previous;
    }

    return first;
}

void LaneNetwork::extendDeparture(size_t& last) const
{
    for (float distance = 0;
        (distance < 55) && static_cast<bool>((m_lengths[last])) && !static_cast<bool>(shared(m_nodes[last].next));) {
        distance += m_lengths[last];
        last = m_nodes[last].next;
    }
}

bool LaneNetwork::startsSection(size_t i, unsigned int section, const std::vector<std::vector<size_t>>& incoming) const
{
    if ((shared(i) != section) || incoming[i].empty() || !static_cast<bool>(m_lengths[i]))
        return false;
    if (std::ranges::any_of(incoming[i], [&](size_t n) { return shared(n) == section; }))
        return false;
    return true;
}

std::vector<std::shared_ptr<const LaneNetwork>> LaneNetwork::sharedRoutes(glm::vec2 eye, float radius) const
{
    unsigned section = closestSharedSection(eye, radius);
    if (!static_cast<bool>(section))
        return { };
    std::vector<std::vector<size_t>> incoming = incomingLinks();
    std::vector<std::shared_ptr<const LaneNetwork>> trips;
    for (size_t i = 0; i < size(); ++i) {
        if (!startsSection(i, section, incoming))
            continue;
        float approach = 0;
        size_t first   = traceApproach(i, incoming, approach);
        size_t last    = i;
        for (size_t step = 0; (step < size()) && (shared(last) == section); ++step)
            last = m_nodes[last].next;
        if (static_cast<bool>(shared(last)) || (approach < 12))
            continue;
        extendDeparture(last);
        std::shared_ptr<const LaneNetwork> trip = route(first, last);
        if ((trip != nullptr)
            && (std::ranges::any_of(trip->m_nodes, [&](const LaneNode& n) { return n.shared == section; })))
            trips.push_back(std::move(trip));
    }
    return trips;
}

unsigned SharedTraffic::locatePassage(const LaneRequest& car, float& distance) const
{
    const LaneNetwork& path = *car.path;
    LanePosition at         = path.ahead(car.at, 0);
    size_t n                = at.node;
    distance                = -at.offset;
    while (!static_cast<bool>(path.shared(n)) && static_cast<bool>((path.m_lengths[n])) && (distance < 50)) {
        distance += path.m_lengths[n];
        n = path.m_nodes[n].next;
    }
    unsigned key = path.shared(n);

    return key;
}

/// @brief Must wait.
/// @details Let vehicles already inside the passage leave.
/// @param distance Input distance.
/// @param car Vehicle under consideration.
/// @return Whether the vehicle must wait outside the passage.
static bool mustWait(float distance, const LaneRequest& car)
{
    // A vehicle already in the passage must always be able to leave.
    // Wait outside the junction until there is room to enter.
    return ((distance > 0) && ((distance > 30) || (car.clear < distance)));
}

void SharedTraffic::restrictApproaches(std::span<LaneRequest> fleet,
    const std::vector<std::pair<unsigned int, float>>& requests,
    const std::unordered_map<unsigned int, size_t>& grants) const
{
    for (size_t slot = 0; slot < fleet.size(); ++slot) {
        auto [key, distance] = requests[slot];
        if (static_cast<bool>(key) && (distance > 0) && grants.contains(key) && (grants.at(key) != slot))
            fleet[slot].clear = std::min(fleet[slot].clear, std::max(0.f, distance - 11));
    }
}

void SharedTraffic::admit(std::span<LaneRequest> fleet)
{
    std::unordered_map<unsigned, size_t> grants;
    std::vector<std::pair<unsigned, float>> requests(fleet.size());
    for (size_t slot = 0; slot < fleet.size(); ++slot) {
        LaneRequest& car = fleet[slot];
        if (!static_cast<bool>(car.path))
            continue;
        float distance = 0;
        unsigned key   = locatePassage(car, distance);
        if (!static_cast<bool>(key) || (distance > 50))
            continue;
        requests[slot] = { key, distance };
        if (mustWait(distance, car))
            continue;
        auto [it, fresh] = grants.emplace(key, slot);
        if (fresh)
            continue;
        size_t other                     = it->second;
        decltype(m_grants.begin()) prior = m_grants.find(key);
        auto rank                        = [&](size_t index) {
            float d = requests[index].second;
            return std::tuple(d > 0, (prior == m_grants.end()) || (prior->second != index), d, index);
        };
        if (rank(slot) < rank(other))
            it->second = slot;
    }
    restrictApproaches(fleet, requests, grants);
    m_grants = std::move(grants);
}

void LaneNetwork::validateStations(size_t origin, const std::optional<size_t>& destination) const
{
    if ((origin >= size()) || (destination.has_value() && (*destination >= size())))
        throw std::out_of_range("Unknown lane station");
}

void LaneNetwork::reconstructPath(size_t at, const std::vector<size_t>& previous, std::vector<size_t>& result) const
{
    for (size_t n = at; n != size(); n = previous[n])
        result.push_back(n);
    std::ranges::reverse(result);
}

std::vector<size_t> LaneNetwork::search(
    size_t origin, std::optional<size_t> destination, float minimum, float maximum) const
{
    validateStations(origin, destination);
    std::vector<size_t> result;
    if (destination == origin)
        return result;
    /// @brief Queue a station by distance.
    /// @details The station index breaks equal-distance ties.
    using Visit = std::pair<float, size_t>;
    std::priority_queue<Visit, std::vector<Visit>, std::greater<>> pending;
    std::vector<float> distances(size(), std::numeric_limits<float>::infinity());
    std::vector<size_t> previous(size(), size());
    distances[origin] = 0;
    pending.emplace(0, origin);
    while (!pending.empty()) {
        auto [distance, at] = pending.top();
        pending.pop();
        if (!orion::exactEqual(distance, distances[at]))
            continue;
        if (destination == at) {
            reconstructPath(at, previous, result);
            break;
        }
        if (!destination && (at != origin) && (distance >= minimum))
            result.push_back(at);
        auto visit = [&](size_t next) {
            float cost = distance + glm::distance(m_nodes[at].point, m_nodes[next].point);
            if ((cost <= maximum) && (cost < distances[next])) {
                distances[next] = cost;
                previous[next]  = at;
                pending.emplace(cost, next);
            }
        };
        visit(m_nodes[at].next);
        decltype(m_branches.begin()) found = m_branches.find(at);
        if (found != m_branches.end()) {
            for (size_t next : found->second) {
                visit(next);
            }
        }
    }
    return result;
}

std::vector<size_t> LaneNetwork::destinations(size_t origin, float minimum, float maximum) const
{
    if (!((minimum >= 0) && (minimum <= maximum) && std::isfinite(maximum)))
        throw std::invalid_argument("Invalid journey distance");
    return search(origin, std::nullopt, minimum, maximum);
}

std::shared_ptr<const LaneNetwork> LaneNetwork::route(size_t origin, size_t destination) const
{
    std::vector<size_t> path = search(origin, destination, 0, std::numeric_limits<float>::infinity());
    if (path.empty())
        return { };
    std::vector<LaneNode> nodes;
    nodes.reserve(path.size());
    for (size_t n : path) {
        LaneNode node = m_nodes[n];
        node.next     = nodes.size() + 1;
        nodes.push_back(node);
    }
    nodes.back().next = nodes.size() - 1;
    return std::make_shared<LaneNetwork>(std::move(nodes));
}

LaneNetwork LaneNetwork::followedBy(const LaneNetwork& onward) const
{
    auto linear = [](const LaneNetwork& path) {
        for (size_t i = 0; i < path.size(); ++i)
            if (path.m_nodes[i].next != std::min(i + 1, path.size() - 1))
                return false;
        return path.m_branches.empty();
    };
    if (!linear(*this) || !linear(onward) || (m_nodes.back().point != onward.m_nodes.front().point))
        throw std::invalid_argument("Routes must meet at a shared endpoint");
    std::vector<LaneNode> nodes(m_nodes.begin(), m_nodes.end() - 1);
    for (LaneNode node : onward.m_nodes) {
        node.next += size() - 1;
        nodes.push_back(node);
    }
    return LaneNetwork(std::move(nodes));
}

void LaneNetwork::requireOrderedRoute() const
{
    for (size_t i = 0; i < size(); ++i)
        if (m_nodes[i].next != std::min(i + 1, size() - 1))
            throw std::invalid_argument("Manoeuvres require an ordered route");
}

/// @brief Turn angle.
/// @details Measure the signed angle between successive directions.
/// @param a First operand.
/// @param b Second operand.
/// @return Signed angle in degrees.
static float turnAngle(glm::vec2 a, glm::vec2 b)
{
    return glm::degrees(std::atan2(a.x * b.y - a.y * b.x, glm::dot(a, b)));
}

bool LaneNetwork::ordinaryJunction(size_t i) const
{
    return (static_cast<bool>(i) && (i + 2 < size()) && m_nodes[i].junction && !m_nodes[i + 1].circulating);
}

std::vector<LaneManoeuvre> LaneNetwork::manoeuvres() const
{
    requireOrderedRoute();
    auto tangent = [&](size_t i) { return m_nodes[i + 1].point - m_nodes[i].point; };

    std::vector<LaneManoeuvre> result;
    for (size_t i = 0; i + 1 < size(); ++i) {
        if (!m_nodes[i].circulating) {
            if (ordinaryJunction(i))
                result.push_back({ i, i + 1, std::nullopt, turnAngle(tangent(i - 1), tangent(i + 1)), false });

            continue;
        }
        size_t first = i;
        std::optional<size_t> preceding;
        float sweep = 0;
        while ((i + 1 < size()) && m_nodes[i + 1].circulating) {
            if (m_nodes[i].exit)
                preceding = i;
            if (i > first)
                sweep += turnAngle(tangent(i - 1), tangent(i));
            ++i;
        }
        if (i + 1 < size())
            result.push_back({ static_cast<bool>(first) ? first - 1 : 0, i + 1, preceding, sweep, true });
    }
    return result;
}

LanePosition LaneNetwork::ahead(LanePosition from, float metres) const
{
    if (!((metres >= 0) && (metres <= 10000) && (from.offset >= 0) && (from.offset <= m_lengths.at(from.node))))
        throw std::invalid_argument("Invalid lane distance");
    double remaining = double(from.offset) + metres;
    while ((m_lengths[from.node] > 0) && (remaining >= m_lengths[from.node])) {
        remaining -= m_lengths[from.node];
        from.node = m_nodes[from.node].next;
    }
    return { from.node, static_cast<bool>(m_lengths[from.node]) ? float(remaining) : 0.f };
}

LanePosition LaneNetwork::project(LanePosition from, glm::vec2 position, float reach) const
{
    if (!((reach >= 0) && (reach <= 10000) && std::isfinite(position.x) && std::isfinite(position.y)))
        throw std::invalid_argument("Invalid projection");
    from              = ahead(from, 0);
    LanePosition best = from;
    float nearest     = glm::distance(position, point(from));
    double remaining  = reach;
    while ((remaining > 0) && (m_lengths[from.node] > 0)) {
        const LaneNode& node = m_nodes[from.node];
        float length         = m_lengths[from.node];
        glm::vec2 along      = (m_nodes[node.next].point - node.point) / length;
        float end            = std::min(length, from.offset + float(remaining));
        float offset         = std::clamp(glm::dot(position - node.point, along), from.offset, end);
        float distance       = glm::distance(position, node.point + along * offset);
        if (distance < nearest) {
            nearest = distance;
            best    = { from.node, offset };
        }
        remaining -= length - from.offset;
        from = { node.next, 0 };
    }
    return ahead(best, 0);
}

glm::vec2 LaneNetwork::point(LanePosition at) const
{
    const LaneNode& node = m_nodes.at(at.node);
    float length         = m_lengths[at.node];
    return static_cast<bool>(length) ? glm::mix(node.point, m_nodes[node.next].point, at.offset / length) : node.point;
}
}
