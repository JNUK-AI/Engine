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
    if (!std::isfinite(degrees) || !(turnLimit >= 0 && turnRate >= 0))
        throw std::invalid_argument("Invalid head rotation");
    float step = turnRate * float(Step::seconds);
    yaw += std::clamp(std::clamp(degrees, -turnLimit, turnLimit) - yaw, -step, step);
}

bool DriverVision::includes(glm::vec3 delta) const
{
    float bearing = glm::degrees(std::atan2(delta.x, -delta.z));
    float elevation = glm::degrees(std::atan2(delta.y, std::hypot(delta.x, delta.z)));
    return glm::length(delta) <= range && std::abs(std::remainder(bearing - yaw, 360.f)) <= horizontal * .5f && std::abs(elevation) <= vertical * .5f;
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
    if (det != 0) {
        float t = cross(wall.a - a, edge) / det;
        float u = cross(wall.a - a, ray) / det;
        if (t >= 0 && t <= 1 && u >= 0 && u <= 1)
            return true;
    }
    return false;
}

bool DriverVision::blocked(glm::vec3 eye, glm::vec3 target, const WalkerBarrier& wall)
{
    if (std::min(eye.y, target.y) > wall.top || std::max(eye.y, target.y) < wall.bottom)
        return false;
    glm::vec2 a(eye.x, eye.z), b(target.x, target.z);
    if (target.y != eye.y) {
        float low = (wall.bottom - eye.y) / (target.y - eye.y);
        float high = (wall.top - eye.y) / (target.y - eye.y);
        glm::vec2 ray = b - a;
        b = a + ray * std::min(1.f, std::max(low, high));
        a += ray * std::max(0.f, std::min(low, high));
    }
    auto cross = [](glm::vec2 u, glm::vec2 v) { return u.x * v.y - u.y * v.x; };
    glm::vec2 ray = b - a, edge = wall.b - wall.a;
    if (intersectsWall(cross, ray, edge, wall, a))
        return true;
    auto touches = [&](glm::vec2 p, glm::vec2 start, glm::vec2 axis) {
        float length = glm::dot(axis, axis);
        float t = length > 0 ? std::clamp(glm::dot(p - start, axis) / length, 0.f, 1.f) : 0;
        return glm::distance(p, start + t * axis) <= wall.radius;
    };
    return touches(a, wall.a, edge) || touches(b, wall.a, edge) || touches(wall.a, a, ray) || touches(wall.b, a, ray);
}

std::optional<glm::vec3> VisualTrack::update(std::optional<glm::vec3> sighting, ObservedTurn flash)
{
    if (m_turn != ObservedTurn::None && ++m_flashAge > 60)
        m_turn = ObservedTurn::None;
    if (sighting) {
        glm::vec3 p = *sighting;
        if (!std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z))
            throw std::invalid_argument("Invalid visual observation");
        if (flash != ObservedTurn::None) {
            m_turn = flash;
            m_flashAge = 0;
        }
        if (m_seen) {
            glm::vec3 delta = p - *m_seen;
            m_velocity = glm::vec2(delta.x, delta.z) / float((m_age + 1) * Step::seconds);
        }
        m_seen = p;
        m_age = 0;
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
    if (m_left)
        --m_left;
    if (m_right)
        --m_right;
    // Looking at crossing traffic already covers that side. Only credit
    // observations made after the head actually turned toward the threat.
    if (bearing && eyes.yaw >= 25 && *bearing > 0)
        m_watch = std::clamp(m_watch + 1, 1, 9);
    else if (bearing && eyes.yaw <= -25 && *bearing < 0)
        m_watch = std::clamp(m_watch - 1, -9, -1);
    else
        m_watch = 0;
    if (std::abs(m_watch) == 9)
        (m_watch > 0 ? m_right : m_left) = VisualTrack::retention;
}

bool DriverAttention::trackHazard(DriverVision& eyes, const std::optional<float>& bearing, bool blocked)
{
    if (bearing || blocked) {
        m_side = 0;
        m_dwell = 0;
        if (std::abs(m_watch) == 9)
            m_forward = 12;
        else if (m_forward && eyes.yaw == 0)
            --m_forward;
        // The eyes can follow the last part of a turn without rotating the head fully.
        float target = bearing.value_or(0);
        eyes.look(std::clamp(.75f * target, -55.f, 55.f));
        return true;
    }
    return false;
}

bool DriverAttention::scanJunction(DriverVision& eyes)
{
    if (!m_side && (!m_left || !m_right))
        m_side = m_right ? -1 : 1;
    if (!m_side) {
        eyes.look(0);
        return eyes.yaw == 0;
    }
    float target = m_side * std::min(45.f, eyes.turnLimit);
    if (eyes.yaw == target && ++m_dwell >= 9) {
        (m_side > 0 ? m_right : m_left) = VisualTrack::retention;
        m_side = 0;
        m_dwell = 0;
        m_forward = m_left && m_right ? 0 : 12;
        target = 0;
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
    if (m_forward) {
        if (eyes.yaw == 0)
            --m_forward;
        eyes.look(0);
        return false;
    }
    return scanJunction(eyes);
}

void LaneNetwork::measureSegments()
{
    for (const LaneNode& node : m_nodes) {
        if (node.next >= m_nodes.size() || !std::isfinite(node.limit) || node.limit <= 0 || !std::isfinite(node.setback) || node.setback < 0)
            throw std::invalid_argument("Invalid lane link or speed");
        float length = glm::distance(node.point, m_nodes[node.next].point);
        if (!std::isfinite(length) || (node.next != m_lengths.size() && length < .01f))
            throw std::invalid_argument("Degenerate lane segment");
        m_lengths.push_back(length);
    }
}

void LaneNetwork::indexBranches(const std::vector<std::pair<size_t, size_t>>& branches)
{
    for (auto [from, to] : branches) {
        if (from >= size() || to >= size() || m_nodes[from].next == to || !m_lengths[from])
            throw std::invalid_argument("Invalid lane branch");
        float length = glm::distance(m_nodes[from].point, m_nodes[to].point);
        if (!(length >= .01f && std::isfinite(length)) || std::ranges::find(m_branches[from], to) != m_branches[from].end())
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
        if (decltype(m_branches.begin()) branchesAt = m_branches.find(i); branchesAt != m_branches.end()) {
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
    if (!(radius > 0 && std::isfinite(radius) && std::isfinite(glm::length(eye))))
        throw std::invalid_argument("Invalid shared lane search");
    unsigned section = 0;
    for (const LaneNode& node : m_nodes) {
        float distance = glm::distance(node.point, eye);
        if (node.shared && distance <= radius) {
            radius = distance;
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
        if (decltype(m_branches.begin()) it = m_branches.find(i); it != m_branches.end())
            for (size_t next : it->second)
                incoming[next].push_back(i);
    }

    return incoming;
}

size_t LaneNetwork::traceApproach(size_t i, const std::vector<std::vector<size_t>>& incoming, float& approach) const
{
    size_t first = i;
    glm::vec2 along = glm::normalize(m_nodes[m_nodes[i].next].point - m_nodes[i].point);
    while (approach < 55 && !incoming[first].empty()) {
        auto score = [&](size_t n) {
            return glm::dot(along, glm::normalize(m_nodes[first].point - m_nodes[n].point));
        };
        size_t previous = *std::ranges::max_element(incoming[first], { }, score);
        if (shared(previous))
            break;
        glm::vec2 delta = m_nodes[first].point - m_nodes[previous].point;
        along = glm::normalize(delta);
        approach += glm::length(delta);
        first = previous;
    }

    return first;
}

void LaneNetwork::extendDeparture(size_t& last) const
{
    for (float distance = 0; distance < 55 && m_lengths[last] && !shared(m_nodes[last].next);) {
        distance += m_lengths[last];
        last = m_nodes[last].next;
    }
}

bool LaneNetwork::startsSection(size_t i, unsigned int section, const std::vector<std::vector<size_t>>& incoming) const
{
    if (shared(i) != section || incoming[i].empty() || !m_lengths[i])
        return false;
    if (std::ranges::any_of(incoming[i], [&](size_t n) { return shared(n) == section; }))
        return false;
    return true;
}

std::vector<std::shared_ptr<const LaneNetwork>> LaneNetwork::sharedRoutes(glm::vec2 eye, float radius) const
{
    unsigned section = closestSharedSection(eye, radius);
    if (!section)
        return { };
    std::vector<std::vector<size_t>> incoming = incomingLinks();
    std::vector<std::shared_ptr<const LaneNetwork>> trips;
    for (size_t i = 0; i < size(); ++i) {
        if (!startsSection(i, section, incoming))
            continue;
        float approach = 0;
        size_t first = traceApproach(i, incoming, approach);
        size_t last = i;
        for (size_t step = 0; step < size() && shared(last) == section; ++step)
            last = m_nodes[last].next;
        if (shared(last) || approach < 12)
            continue;
        extendDeparture(last);
        std::shared_ptr<const LaneNetwork> trip = route(first, last);
        if (trip && std::ranges::any_of(trip->m_nodes, [&](const LaneNode& n) { return n.shared == section; }))
            trips.push_back(std::move(trip));
    }
    return trips;
}

unsigned SharedTraffic::locatePassage(const LaneRequest& car, float& distance) const
{
    const LaneNetwork& path = *car.path;
    LanePosition at = path.ahead(car.at, 0);
    size_t n = at.node;
    distance = -at.offset;
    while (!path.shared(n) && path.m_lengths[n] && distance < 50) {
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
    return (distance > 0 && (distance > 30 || car.clear < distance));
}

void SharedTraffic::restrictApproaches(std::span<LaneRequest> fleet, const std::vector<std::pair<unsigned int, float>>& requests, const std::unordered_map<unsigned int, size_t>& grants) const
{
    for (size_t slot = 0; slot < fleet.size(); ++slot) {
        auto [key, distance] = requests[slot];
        if (key && distance > 0 && grants.contains(key) && grants.at(key) != slot)
            fleet[slot].clear = std::min(fleet[slot].clear, std::max(0.f, distance - 11));
    }
}

void SharedTraffic::admit(std::span<LaneRequest> fleet)
{
    std::unordered_map<unsigned, size_t> grants;
    std::vector<std::pair<unsigned, float>> requests(fleet.size());
    for (size_t slot = 0; slot < fleet.size(); ++slot) {
        LaneRequest& car = fleet[slot];
        if (!car.path)
            continue;
        float distance = 0;
        unsigned key = locatePassage(car, distance);
        if (!key || distance > 50)
            continue;
        requests[slot] = { key, distance };
        if (mustWait(distance, car))
            continue;
        auto [it, fresh] = grants.emplace(key, slot);
        if (fresh)
            continue;
        size_t other = it->second;
        decltype(m_grants.begin()) prior = m_grants.find(key);
        auto rank = [&](size_t index) {
            float d = requests[index].second;
            return std::tuple(d > 0, prior == m_grants.end() || prior->second != index, d, index);
        };
        if (rank(slot) < rank(other))
            it->second = slot;
    }
    restrictApproaches(fleet, requests, grants);
    m_grants = std::move(grants);
}

void LaneNetwork::validateStations(size_t origin, const std::optional<size_t>& destination) const
{
    if (origin >= size() || (destination && *destination >= size()))
        throw std::out_of_range("Unknown lane station");
}

void LaneNetwork::reconstructPath(size_t at, const std::vector<size_t>& previous, std::vector<size_t>& result) const
{
    for (size_t n = at; n != size(); n = previous[n])
        result.push_back(n);
    std::ranges::reverse(result);
}

std::vector<size_t> LaneNetwork::search(size_t origin, std::optional<size_t> destination, float minimum, float maximum) const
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
        if (distance != distances[at])
            continue;
        if (destination == at) {
            reconstructPath(at, previous, result);
            break;
        }
        if (!destination && at != origin && distance >= minimum)
            result.push_back(at);
        auto visit = [&](size_t next) {
            float cost = distance + glm::distance(m_nodes[at].point, m_nodes[next].point);
            if (cost <= maximum && cost < distances[next]) {
                distances[next] = cost;
                previous[next] = at;
                pending.emplace(cost, next);
            }
        };
        visit(m_nodes[at].next);
        if (decltype(m_branches.begin()) found = m_branches.find(at); found != m_branches.end())
            for (size_t next : found->second)
                visit(next);
    }
    return result;
}

std::vector<size_t> LaneNetwork::destinations(size_t origin, float minimum, float maximum) const
{
    if (!(minimum >= 0 && minimum <= maximum && std::isfinite(maximum)))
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
        node.next = nodes.size() + 1;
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
    if (!linear(*this) || !linear(onward) || m_nodes.back().point != onward.m_nodes.front().point)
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
    return (i && i + 2 < size() && m_nodes[i].junction && !m_nodes[i + 1].circulating);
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
        while (i + 1 < size() && m_nodes[i + 1].circulating) {
            if (m_nodes[i].exit)
                preceding = i;
            if (i > first)
                sweep += turnAngle(tangent(i - 1), tangent(i));
            ++i;
        }
        if (i + 1 < size())
            result.push_back({ first ? first - 1 : 0, i + 1, preceding, sweep, true });
    }
    return result;
}

LanePosition LaneNetwork::ahead(LanePosition from, float metres) const
{
    if (!(metres >= 0 && metres <= 10000 && from.offset >= 0 && from.offset <= m_lengths.at(from.node)))
        throw std::invalid_argument("Invalid lane distance");
    double remaining = double(from.offset) + metres;
    while (m_lengths[from.node] > 0 && remaining >= m_lengths[from.node]) {
        remaining -= m_lengths[from.node];
        from.node = m_nodes[from.node].next;
    }
    return { from.node, m_lengths[from.node] ? float(remaining) : 0.f };
}

LanePosition LaneNetwork::project(LanePosition from, glm::vec2 position, float reach) const
{
    if (!(reach >= 0 && reach <= 10000 && std::isfinite(position.x) && std::isfinite(position.y)))
        throw std::invalid_argument("Invalid projection");
    from = ahead(from, 0);
    LanePosition best = from;
    float nearest = glm::distance(position, point(from));
    double remaining = reach;
    while (remaining > 0 && m_lengths[from.node] > 0) {
        const LaneNode& node = m_nodes[from.node];
        float length = m_lengths[from.node];
        glm::vec2 along = (m_nodes[node.next].point - node.point) / length;
        float end = std::min(length, from.offset + float(remaining));
        float offset = std::clamp(glm::dot(position - node.point, along), from.offset, end);
        float distance = glm::distance(position, node.point + along * offset);
        if (distance < nearest) {
            nearest = distance;
            best = { from.node, offset };
        }
        remaining -= length - from.offset;
        from = { node.next, 0 };
    }
    return ahead(best, 0);
}

glm::vec2 LaneNetwork::point(LanePosition at) const
{
    const LaneNode& node = m_nodes.at(at.node);
    float length = m_lengths[at.node];
    return length ? glm::mix(node.point, m_nodes[node.next].point, at.offset / length) : node.point;
}

void SignalMemory::advance()
{
    for (Face& face : m_stops)
        ++face.age;
    for (Mark& mark : m_marks)
        ++mark.age;
    std::erase_if(m_stops, [](const Face& face) { return face.age > VisualTrack::retention; });
    std::erase_if(m_marks, [](const Mark& mark) { return mark.age > VisualTrack::retention; });
}

void SignalMemory::head(glm::vec2 position, glm::vec2 facing, bool red)
{
    float length = glm::length(facing);
    if (!(length > 0 && std::isfinite(length) && std::isfinite(glm::length(position))))
        throw std::invalid_argument("Invalid signal sighting");
    std::vector<Face>::iterator seen = std::ranges::find(m_stops, position, &Face::position);
    if (!red) {
        if (seen != m_stops.end())
            m_stops.erase(seen);
        return;
    }
    Face face { position, facing / length };
    if (seen == m_stops.end())
        m_stops.push_back(face);
    else
        *seen = face;
}

void SignalMemory::paint(glm::vec2 a, glm::vec2 b)
{
    float width = glm::distance(a, b);
    if (!(width > 0 && std::isfinite(width)))
        throw std::invalid_argument("Invalid paint sighting");
    for (Mark& mark : m_marks) {
        if ((mark.a == a && mark.b == b) || (mark.a == b && mark.b == a)) {
            mark.age = 0;
            return;
        }
    }
    m_marks.push_back({ a, b });
}

const SignalMemory::Mark* SignalMemory::nearestStripe(const Face& face) const
{
    const Mark* selected = nullptr;
    float best = std::numeric_limits<float>::infinity();
    for (const Mark& mark : m_marks) {
        glm::vec2 span = mark.b - mark.a;
        float width = glm::length(span);
        // The head should stand beside an end of the stripe, facing across it.
        // Reject skew above 15 degrees and offsets along the road over a metre.
        if (std::abs(glm::dot(span / width, face.facing)) > glm::sin(glm::radians(15.f)))
            continue;
        glm::vec2 end = glm::distance(face.position, mark.a) < glm::distance(face.position, mark.b) ? mark.a : mark.b;
        glm::vec2 delta = face.position - end;
        float gap = glm::length(delta);
        if (std::abs(glm::dot(delta, face.facing)) > 1 || gap > width || gap >= best)
            continue;
        selected = &mark;
        best = gap;
    }

    return selected;
}

float SignalMemory::stop(const LaneNetwork& intent, LanePosition at, SignalDecision* decision) const
{
    bool uncertain = false;
    float distance = std::numeric_limits<float>::infinity();
    for (const Face& face : m_stops) {
        const Mark* selected = nearestStripe(face);
        if (selected)
            distance = std::min(distance, intent.stopDistance(at, selected->a, selected->b, face.facing));
        else
            uncertain = true;
    }
    if (decision) {
        if (std::isfinite(distance))
            *decision = SignalDecision::Stop;
        else if (uncertain)
            *decision = SignalDecision::Uncertain;
        else
            *decision = m_stops.empty() ? SignalDecision::None : SignalDecision::OtherPath;
    }
    return distance;
}

float LaneNetwork::signPace(LanePosition at, glm::vec2 a, glm::vec2 b, glm::vec2 facing, float posted) const
{
    if (!(posted > 0 && std::isfinite(posted)))
        throw std::invalid_argument("Invalid posted speed");
    float distance = stopDistance(at, a, b, facing);
    return std::min(1.f, std::sqrt(posted * posted + 4.f * distance) / m_nodes.at(at.node).limit);
}

/// @brief Stop normal.
/// @details Orient a unit normal towards approaching traffic.
/// @param bar Input bar.
/// @param facing Input facing.
/// @return Unit normal oriented towards approaching traffic.
static glm::vec2 stopNormal(glm::vec2 bar, glm::vec2 facing)
{
    float width = glm::length(bar);
    if (!(width > 0 && std::isfinite(width) && glm::length(facing) > 0 && std::isfinite(glm::length(facing))))
        throw std::invalid_argument("Invalid directed stop line");
    glm::vec2 normal(-bar.y / width, bar.x / width);
    if (glm::dot(normal, facing) < 0)
        normal = -normal;
    if (glm::dot(normal, facing) == 0)
        throw std::invalid_argument("Stop direction parallel to line");
    return normal;
}

float LaneNetwork::stopDistance(LanePosition at, glm::vec2 a, glm::vec2 b, glm::vec2 facing) const
{
    glm::vec2 bar = b - a;
    glm::vec2 normal = stopNormal(bar, facing);
    at = ahead(at, 0);
    float distance = -at.offset;
    size_t node = at.node;
    while (distance <= 70 && m_lengths[node] > 0) {
        const LaneNode& start = m_nodes[node];
        glm::vec2 delta = m_nodes[start.next].point - start.point;
        float approach = -glm::dot(delta, normal);
        if (approach > 0) {
            float fraction = glm::dot(start.point - a, normal) / approach;
            float along = distance + fraction * m_lengths[node];
            if (fraction >= 0 && fraction <= 1 && along >= 0 && along <= 70) {
                float across = glm::dot(start.point + fraction * delta - a, bar);
                if (across >= 0 && across <= glm::dot(bar, bar))
                    return along;
            }
        }
        distance += m_lengths[node];
        node = start.next;
    }
    return std::numeric_limits<float>::infinity();
}

float LaneNetwork::nextHold(LanePosition at) const
{
    float distance = -at.offset;
    size_t node = at.node;
    while (distance < 70 && m_lengths.at(node) > 0) {
        float setback = m_nodes[node].setback;
        if (setback > 0 && distance - setback >= -.01f)
            return std::max(0.f, distance - setback);
        distance += m_lengths[node];
        node = m_nodes[node].next;
    }
    return std::numeric_limits<float>::infinity();
}

bool LaneNetwork::approachesOnRim(const LaneTraffic& other, glm::vec2 merge, float reach) const
{
    // Allow lateral motion within a running lane and roughly 30 degrees
    // of heading error on bends. Never snap an adjacent queue to the rim.
    float nearest = 1.75f;
    size_t node = size();
    float remaining = 0;
    for (auto [from, to] : m_rim) {
        glm::vec2 a = m_nodes[from].point;
        glm::vec2 edge = m_nodes[to].point - a;
        float length = glm::length(edge);
        glm::vec2 axis = edge / length;
        if (glm::dot(axis, other.direction) < .86f)
            continue;
        float along = std::clamp(glm::dot(other.origin - a, axis), 0.f, length);
        float error = glm::distance(other.origin, a + along * axis);
        if (error < nearest) {
            nearest = error;
            node = to;
            remaining = reach - (length - along);
        }
    }
    for (size_t steps = 0; node != size() && remaining >= 0 && steps < m_rim.size(); ++steps) {
        if (m_nodes[node].point == merge)
            return true;
        decltype(m_rim.begin()) link = m_rim.find(node);
        if (link == m_rim.end())
            break;
        remaining -= glm::distance(m_nodes[node].point, m_nodes[link->second].point);
        node = link->second;
    }
    return false;
}

bool LaneNetwork::approachingOnCircle(size_t node, const LaneTraffic& other, float reach, const LaneNetwork* roads) const
{
    const LaneNode& receiving = m_nodes[m_nodes[node].next];
    return (other.direction != glm::vec2(0) && other.speed > 0 && receiving.circulating
        && (roads ? roads : this)->approachesOnRim(other, receiving.point, reach + 3.25f));
}

/// @brief Validate traffic.
/// @details Reject nonfinite or negative speeds and clearance.
/// @param current Input current.
/// @param clear Input clear.
/// @param others Input others.
static void validateTraffic(float current, float clear, const std::span<const LaneTraffic>& others)
{
    if (!(current >= 0 && std::isfinite(current) && clear >= 0 && std::isfinite(clear)))
        throw std::invalid_argument("Invalid traffic speed or clearance");
    for (const LaneTraffic& other : others)
        if (!(other.speed >= 0 && std::isfinite(other.speed)))
            throw std::invalid_argument("Invalid approach speed");
}

bool LaneNetwork::turnsAcross(const LaneTraffic& other, glm::vec2 start, glm::vec2 joint, float reach, const Crossing& crossing) const
{
    const auto [at, node, distance, exit, horizon] = crossing;
    const bool freeMoving = other.direction != glm::vec2(0);
    if (freeMoving && other.turn != ObservedTurn::None && other.speed > 0) {
        glm::vec2 side(-other.direction.y, other.direction.x);
        if (other.turn == ObservedTurn::Left)
            side = -side;
        glm::vec2 relative = joint - start;
        float forward = glm::dot(relative, other.direction);
        float across = glm::dot(relative, side);
        if (forward >= 0 && forward <= reach && across > 0 && across <= m_lengths[node] + 7
            && glm::dot(point(at) - joint, side) > 0) {
            return true;
        }
    }
    return false;
}

bool LaneNetwork::queuedBehind(const LaneTraffic& other, float reach, size_t node) const
{
    size_t link = other.at.node;
    float remaining = reach + other.at.offset + 5;
    while (link != node && remaining > 0 && m_lengths[link] > 0) {
        remaining -= m_lengths[link];
        link = m_nodes[link].next;
    }
    return link == node;
}

bool LaneNetwork::sweepsCrossing(const LaneTraffic& other, glm::vec2 start, glm::vec2 joint, float reach, const Crossing& crossing) const
{
    const auto [at, node, distance, exit, horizon] = crossing;
    const bool freeMoving = other.direction != glm::vec2(0);
    for (float travel = 0; travel <= reach + .5f; travel += 1) {
        glm::vec2 p = freeMoving ? start + travel * other.direction : point(ahead(other.at, travel));
        if (glm::distance(p, joint) > m_lengths[node] + 7)
            continue;
        for (float d = distance; d <= exit + .5f; d += 1) {
            if (glm::distance(p, point(ahead(at, d))) < 3.25f) {
                return true;
            }
        }
    }
    return false;
}

bool LaneNetwork::findConflict(const Crossing& crossing, const std::span<const LaneTraffic>& others, TrafficContext context) const
{
    const auto [at, node, distance, exit, horizon] = crossing;
    const auto [conflict, roads] = context;
    glm::vec2 joint = m_nodes[node].point;
    for (const LaneTraffic& other : others) {
        const bool freeMoving = other.direction != glm::vec2(0);
        glm::vec2 start = freeMoving ? other.origin : point(other.at);
        float reach = std::min(500.f, horizon * other.speed);
        if (glm::distance(start, joint) > reach + m_lengths[node] + 7)
            continue;
        if (approachingOnCircle(node, other, reach, roads)) {
            if (conflict)
                *conflict = start;
            return true;
        }
        // A crossing vehicle may turn into the road we are leaving.
        // Project the mouth onto its measured course, then test whether
        // the indicated side leads back along our approach. Keep the
        // straight forecast too, since a flash is not a commitment.
        if (!turnsAcross(other, start, joint, reach, crossing)) {
            if (!freeMoving && queuedBehind(other, reach, node))
                continue;
            if (!sweepsCrossing(other, start, joint, reach, crossing))
                continue;
        }
        if (conflict)
            *conflict = start;
        return true;
    }
    return false;
}

float LaneNetwork::giveWay(LanePosition at, float current, float clear, std::span<const LaneTraffic> others, TrafficContext context) const
{
    if (context.conflict)
        context.conflict->reset();
    validateTraffic(current, clear, others);
    // Include the approach needed to decelerate even when the actual
    // junction link starts beyond the current braking distance.
    float distance = -at.offset;
    size_t node = at.node;
    while (distance < 70 && m_lengths.at(node) > 0) {
        float setback = m_nodes[node].setback;
        float hold = distance - setback;
        if (setback > 0 && hold >= -.01f) {
            hold = std::max(0.f, hold);
            if (hold >= clear || hold > std::max(12.f, current * current / 8 + 5))
                return clear;
            // Stay outside if the downstream queue would strand us across a lane.
            float exit = distance + m_lengths[node] + 3;
            if (clear < exit)
                return hold;
            // Sample through the full turn, including the first metres of
            // the receiving lane. Nearby paths are walked in metre steps.
            float horizon = std::clamp(hold / std::max(4.f, current) + 3.5f, 4.f, 6.f);
            if (findConflict({ at, node, distance, exit, horizon }, others, context))
                return hold;

            return clear;
        }
        distance += m_lengths[node];
        node = m_nodes[node].next;
    }
    return clear;
}

LanePosition LaneNetwork::afterSeconds(LanePosition at, double seconds) const
{
    if (!(seconds >= 0 && std::isfinite(seconds)))
        throw std::invalid_argument("Invalid elapsed travel time");
    at = ahead(at, 0);
    while (at.node < size()) {
        const LaneNode& segment = m_nodes[at.node];
        if (segment.next != std::min(at.node + 1, size() - 1))
            throw std::invalid_argument("Expected an ordered route");
        if (segment.next == at.node)
            break;
        double duration = (double(m_lengths[at.node]) - at.offset) / segment.limit;
        if (seconds < duration)
            return { at.node, float(at.offset + seconds * segment.limit) };
        seconds -= duration;
        at = { segment.next };
    }
    return at;
}

float LaneNetwork::travelTime(LanePosition at) const
{
    at = ahead(at, 0);
    float seconds = 0;
    for (size_t i = at.node; i < size(); ++i) {
        if (m_nodes[i].next != std::min(i + 1, size() - 1))
            throw std::invalid_argument("Expected an ordered route");
        seconds += (m_lengths[i] - at.offset) / m_nodes[i].limit;
        at.offset = 0;
    }
    return seconds;
}

float LaneNetwork::speed(LanePosition at, float current, float clear, float cruise) const
{
    if (!(cruise > 0 && cruise <= 1 && current >= 0 && std::isfinite(current) && clear >= 0 && std::isfinite(clear)))
        throw std::invalid_argument("Invalid traffic speed or clearance");
    constexpr float dt = float(Step::seconds), brake = 4.f;
    float target = speedPlan(at, current, clear, cruise);
    return std::min(clear / dt, std::clamp(target, current - brake * dt, current + 2.5f * dt));
}

float LaneNetwork::targetSpeed(LanePosition at, float clear, float cruise) const
{
    return speedPlan(at, 0, clear, cruise);
}

float LaneNetwork::speedPlan(LanePosition at, float current, float& clear, float cruise) const
{
    if (!(cruise > 0 && cruise <= 1 && std::isfinite(clear) && clear >= 0))
        throw std::invalid_argument("Invalid traffic speed or clearance");
    constexpr float brake = 4.f;
    float target = m_nodes.at(at.node).limit * cruise;
    float approach = std::max(current, target);
    float horizon = std::min(clear, std::max(50.f, approach * approach / (2 * brake) + 5));
    float distance = m_lengths.at(at.node) - at.offset;
    size_t i = at.node;
    while (distance < horizon) {
        size_t next = m_nodes[i].next;
        if (!m_lengths[next]) {
            clear = std::min(clear, distance);
            break;
        }
        glm::vec2 a = (m_nodes[next].point - m_nodes[i].point) / m_lengths[i];
        glm::vec2 b = (m_nodes[m_nodes[next].next].point - m_nodes[next].point) / m_lengths[next];
        float curvature = glm::length(b - a) / (.5f * (m_lengths[i] + m_lengths[next]));
        float limit = std::min(m_nodes[next].limit, std::sqrt(2.5f / std::max(.001f, curvature)));
        target = std::min(target, std::sqrt(limit * limit + 2 * brake * distance));
        i = next;
        distance += m_lengths[i];
    }
    return std::min({ target, clear / 1.2f, std::sqrt(2 * brake * clear) });
}

void FourWheelCar::stop()
{
    speed = lateral = yawRate = 0;
}

void FourWheelCar::validateImpact(float yaw, glm::vec2 offset, glm::vec2 normal, CollisionPartner partner) const
{
    const auto [other, otherYaw, otherOffset] = partner;
    auto finite = [](glm::vec2 p) { return std::isfinite(p.x) && std::isfinite(p.y); };
    if (!finite(offset) || !finite(normal) || !finite(otherOffset) || other == this
        || !std::isfinite(yaw) || !std::isfinite(otherYaw) || std::abs(glm::length(normal) - 1) > .001f)
        throw std::invalid_argument("Invalid vehicle impact geometry");
}

void FourWheelCar::applyImpulse(glm::vec2 axis, glm::vec2 arm, glm::vec2 kick, float severity)
{
    auto right = [](glm::vec2 v) { return glm::vec2(-v.y, v.x); };
    speed += glm::dot(kick, axis) / mass;
    lateral += glm::dot(kick, right(axis)) / mass;
    yawRate += glm::dot(right(arm), kick) / yawInertia;
    float frontShare = std::clamp(.5f + glm::dot(arm, axis) * .25f, 0.f, 1.f);
    float side = std::min(1.f, std::abs(glm::dot(arm, right(axis))));
    damage.drive = std::min(1.f, damage.drive + severity * (.4f + .6f * frontShare));
    damage.steering = std::min(1.f, damage.steering + severity * (.3f + .4f * frontShare + .6f * side));
    damage.brakes = std::min(1.f, damage.brakes + severity * (.55f + .3f * side));
}

float FourWheelCar::impact(float yaw, glm::vec2 offset, glm::vec2 normal, CollisionPartner partner)
{
    auto [other, otherYaw, otherOffset] = partner;
    validateImpact(yaw, offset, normal, partner);
    auto right = [](glm::vec2 v) { return glm::vec2(-v.y, v.x); };
    auto facing = [](float angle) { return glm::vec2(-std::sin(glm::radians(angle)), -std::cos(glm::radians(angle))); };
    auto velocity = [&](const FourWheelCar& car, glm::vec2 forward, glm::vec2 arm) {
        return car.speed * forward + car.lateral * right(forward) + car.yawRate * right(arm);
    };
    glm::vec2 front = facing(yaw), second = facing(otherYaw);
    glm::vec2 relative = velocity(*this, front, offset);
    if (other)
        relative -= velocity(*other, second, otherOffset);
    float closing = -glm::dot(relative, normal);
    if (closing <= 0)
        return 0;

    // Solve the two contact axes together. Coupling through yaw means
    // a friction impulse can also change normal separation speed.
    glm::vec2 tangent = right(normal);
    auto effective = [&](glm::vec2 a, glm::vec2 b) {
        float inertia = glm::dot(right(offset), a) * glm::dot(right(offset), b);
        if (other)
            inertia += glm::dot(right(otherOffset), a) * glm::dot(right(otherOffset), b);
        return (other ? 2.f : 1.f) * glm::dot(a, b) / mass + inertia / yawInertia;
    };
    float kn = effective(normal, normal), kt = effective(tangent, tangent), coupling = effective(normal, tangent);
    float restitution = .22f * std::clamp((closing - .4f) / 2, 0.f, 1.f);
    float separation = (1 + restitution) * closing;
    float sliding = glm::dot(relative, tangent);
    float jt = -(sliding + coupling * separation / kn) / (kt - coupling * coupling / kn);
    constexpr float friction = .2f;
    float divisor = kn + std::copysign(friction, jt) * coupling;
    if (divisor > 0)
        jt = std::copysign(std::min(std::abs(jt), friction * separation / divisor), jt);
    float jn = (separation - coupling * jt) / kn;
    glm::vec2 impulse = normal * jn + tangent * jt;

    // Only energy lost in the normal impact causes lasting mechanical wear.
    float energy = .5f * std::max(0.f, closing * closing - 1.44f) * (1 - restitution * restitution) / kn;
    float severity = energy / (other ? 240000.f : 120000.f);

    applyImpulse(front, offset, impulse, severity);
    if (other)
        other->applyImpulse(second, otherOffset, -impulse, severity);
    return jn;
}

/// @brief Compute speed-dependent rolling and aerodynamic deceleration.
/// @details Rolling resistance follows contact load. Air drag acts in flight.
/// @param speed Forward speed in metres per second.
/// @param rolling Low-speed rolling deceleration in metres per second squared.
/// @return Nonnegative deceleration magnitude in metres per second squared.
static float dragLoss(float speed, float rolling)
{
    // Deformation losses grow faster on soft ground than on asphalt.
    float soft = std::max(0.f, rolling - .025f * 9.81f);
    return rolling + speed * speed * (.0015f + rolling / 250 + .009f * soft);
}

/// @brief Compute available steering lock at the current forward speed.
/// @details The rack loses travel with mechanical damage.
/// @param speed Forward speed in metres per second.
/// @param wear Steering damage fraction.
/// @return Maximum centre steer in radians.
static float steeringLock(float speed, float wear)
{
    return .55f * (1 - .62f * wear) / (1 + .012f * speed * speed);
}

CarControls FourWheelCar::pursue(const LaneNetwork& route, LanePosition at, CarPose pose, float planned, const std::array<TyreContact, 4>& road) const
{
    auto [position, yaw] = pose;
    if (!(planned >= 0 && std::isfinite(planned) && std::isfinite(yaw) && std::isfinite(position.x) && std::isfinite(position.y)))
        throw std::invalid_argument("Invalid pursuit state");
    float angle = glm::radians(yaw);
    glm::vec2 forward(-std::sin(angle), -std::cos(angle));
    glm::vec2 right(-forward.y, forward.x);
    // Pure pursuit: fit a circle tangent to the rear axle's direction.
    float preview = 2.5f + .48f * std::max(0.f, speed);
    glm::vec2 delta = route.point(route.ahead(at, preview)) - position + halfBase * forward;
    float curvature = 2 * glm::dot(delta, right) / std::max(1.f, glm::dot(delta, delta));
    float turn = std::atan(2 * halfBase * curvature) / steeringLock(speed, damage.steering);
    constexpr float gravity = 9.81f;
    float grade = ((road[0].height - road[2].height) + (road[1].height - road[3].height)) / (4 * halfBase);
    float rolling = 0;
    for (const TyreContact& tyre : road)
        rolling += .25f * gravity * tyre.resistance;
    float acceleration = (planned - speed) / float(Step::seconds) + gravity * std::sin(std::atan(grade)) + dragLoss(speed, rolling);
    float brake = planned < .015f ? 1.f : std::clamp(-acceleration / gravity, 0.f, 1.f);
    return { brake > 0 ? 0.f : std::clamp(acceleration / 4.8f, 0.f, 1.f), std::clamp(turn, -1.f, 1.f), brake };
}

/// @brief Validate controls.
/// @details Reject nonfinite requests and out-of-range braking.
/// @param yaw Heading in degrees.
/// @param throttle Input throttle.
/// @param turn Input turn.
/// @param brake Input brake.
static void validateControls(float yaw, float throttle, float turn, float brake)
{
    if (!std::isfinite(yaw) || !std::isfinite(throttle) || !std::isfinite(turn) || !(brake >= 0 && brake <= 1))
        throw std::invalid_argument("Invalid vehicle controls");
}

/// @brief Validate contacts.
/// @details Reject invalid road heights and friction coefficients.
/// @param road Tyre contact samples for this tick.
static void validateContacts(const std::array<TyreContact, 4>& road)
{
    for (const TyreContact& contact : road)
        if (!std::isfinite(contact.height) || !std::isfinite(contact.grip) || contact.grip < 0 || !std::isfinite(contact.resistance) || contact.resistance < 0)
            throw std::invalid_argument("Invalid tyre contact");
}

void FourWheelCar::fitChassis(const std::array<TyreContact, 4>& road, float grade)
{
    if (!fitted) {
        height = 0;
        for (size_t i = 0; i < road.size(); ++i) {
            previous[i] = road[i].height;
            height += previous[i] * .25f;
        }
        pitch = std::atan(grade);
        roll = std::atan(((previous[1] - previous[0]) + (previous[3] - previous[2])) / (4 * halfTrack));
        fitted = true;
    }
}

void FourWheelCar::resolveWheels(const std::array<TyreContact, 4>& road, int step, CarControls controls, Loads& loads)
{
    constexpr float gravity = 9.81f;
    constexpr int steps = 4;
    constexpr float dt = float(Step::seconds) / steps;
    float curve = std::tan(steering) / (2 * halfBase);
    auto& [vertical, pitchTorque, rollTorque, yawTorque, force, resistance] = loads;
    const auto [throttle, turn, braking] = controls;
    for (size_t i = 0; i < wheels.size(); ++i) {
        WheelState& w = wheels[i];
        float x = i < 2 ? halfBase : -halfBase;
        float y = i % 2 ? halfTrack : -halfTrack;
        float ground = std::lerp(previous[i], road[i].height, float(step) / steps);
        float roadRate = std::clamp((road[i].height - previous[i]) / float(Step::seconds), -2.f, 2.f);
        float damper = roadRate - rise - x * pitchRate - y * rollRate;
        w.compression = ground - height - x * std::tan(pitch) - y * std::tan(roll);
        float spring = mass * gravity / 4 + 26000 * w.compression + 2600 * damper;
        w.load = w.compression < -.12f ? 0 : std::max(0.f, spring + 85000 * std::max(0.f, w.compression - .105f));
        vertical += w.load;
        resistance += road[i].resistance * w.load;
        pitchTorque += x * w.load;
        rollTorque += y * w.load;

        // Ackermann steering and velocity at this contact, including yaw.
        w.steer = i < 2 ? std::atan2(2 * halfBase * curve, 1 - y * curve) : 0;
        glm::vec2 forward(std::cos(w.steer), std::sin(w.steer));
        glm::vec2 right(-forward.y, forward.x);
        glm::vec2 local(speed - yawRate * y, lateral + yawRate * x);
        float rolling = glm::dot(local, forward);
        float slip = glm::dot(local, right) / std::max(2.f, std::abs(rolling));
        float drive = braking ? -braking * std::clamp(rolling * 12, -1.f, 1.f) * w.load * (1 - .55f * damage.brakes) : throttle * mass * 1.2f * (1 - .75f * damage.drive);
        // Share a single friction circle between cornering and braking.
        w.force = forward * drive - right * (slip * 10 * w.load);
        float demand = glm::length(w.force);
        if (demand > 0)
            w.force *= std::min(1.f, road[i].grip * w.load / demand);
        force += w.force;
        yawTorque += x * w.force.y - y * w.force.x;
        if (w.load > 0)
            w.spin = std::remainder(w.spin + rolling * dt / radius, glm::two_pi<float>());
    }
}

glm::vec2 FourWheelCar::integrateChassis(float& yaw, float grade, CarControls controls, const Loads& loads)
{
    constexpr float gravity = 9.81f, centreHeight = .52f;
    constexpr float pitchInertia = 1750, rollInertia = 620;
    constexpr int steps = 4;
    constexpr float dt = float(Step::seconds) / steps;
    auto& [vertical, pitchTorque, rollTorque, yawTorque, force, resistance] = loads;
    const auto [throttle, turn, braking] = controls; // Horizontal forces at road level act below the centre of mass.
    rise += vertical * dt / mass;
    pitchRate += (pitchTorque + centreHeight * force.x) * dt / pitchInertia;
    rollRate += (rollTorque + centreHeight * force.y) * dt / rollInertia;
    height += rise * dt;
    pitch += pitchRate * dt;
    roll += rollRate * dt;
    yawRate += yawTorque * dt / yawInertia;
    float initial = speed;
    float downhill = -gravity * std::sin(std::atan(grade));
    speed += (force.x / mass + yawRate * lateral + downhill) * dt;
    lateral += (force.y / mass - yawRate * initial) * dt;
    // Rolling losses rise on soft ground. Air drag remains without contact.
    float drag = dragLoss(speed, resistance / mass) * dt;
    speed -= std::clamp(speed, -drag, drag);
    speed = std::max(speed, -6.f);
    if (braking && speed * initial <= 0)
        speed = 0;
    if ((braking || throttle == 0) && std::abs(speed) < .015f && std::abs(lateral) < .02f && std::abs(yawRate) < .02f)
        stop();
    yaw = std::remainder(yaw - glm::degrees(yawRate * dt), 360.f);
    float angle = glm::radians(yaw);
    glm::vec2 forward(-std::sin(angle), -std::cos(angle));
    return (speed * forward + lateral * glm::vec2(-forward.y, forward.x)) * dt;
}

glm::vec2 FourWheelCar::advance(float& yaw, float throttle, float turn, float brake, const std::array<TyreContact, 4>& road)
{
    validateControls(yaw, throttle, turn, brake);
    validateContacts(road);

    constexpr float gravity = 9.81f;
    constexpr int steps = 4;
    constexpr float dt = float(Step::seconds) / steps;
    float grade = ((road[0].height - road[2].height) + (road[1].height - road[3].height)) / (4 * halfBase);
    fitChassis(road, grade);
    throttle = std::clamp(throttle, -1.f, 1.f);
    float target = steeringLock(speed, damage.steering) * std::clamp(turn, -1.f, 1.f);
    float braking = speed * throttle < 0 ? 1.f : brake;
    glm::vec2 travel(0);
    for (int step = 1; step <= steps; ++step) {
        steering += std::clamp(target - steering, -1.65f * dt, 1.65f * dt);
        Loads loads { -mass * gravity, 0, 0, 0, glm::vec2(0), 0 };
        CarControls controls { throttle, turn, braking };
        resolveWheels(road, step, controls, loads);
        travel += integrateChassis(yaw, grade, controls, loads);
    }
    for (size_t i = 0; i < road.size(); ++i)
        previous[i] = road[i].height;
    return travel;
}
}
