#include <algorithm>
#include <cmath>
#include <engine/Navigation.h>
#include <stdexcept>

namespace Engine {
bool Footprint::contains(float x, float z, float margin) const
{
    return x >= left + margin && x <= right - margin && z >= minZ + margin && z <= maxZ - margin;
}

bool intersectsConvexOutline(std::span<const glm::vec2> outline, glm::vec2 centre, float radius)
{
    if (outline.size() < 3)
        return false;

    // An interior point lies on the same side of every directed edge.
    bool left = false, right = false, contact = false;
    float twiceArea = 0;
    glm::vec2 a = outline.back();
    for (glm::vec2 b : outline) {
        glm::vec2 edge = b - a, offset = centre - a;
        a = b;
        float squaredLength = glm::dot(edge, edge);
        if (squaredLength == 0)
            continue;
        float side = edge.x * offset.y - edge.y * offset.x;
        twiceArea += side;
        left |= side > 0;
        right |= side < 0;
        float along = glm::clamp(glm::dot(offset, edge) / squaredLength, 0.f, 1.f);
        glm::vec2 gap = offset - along * edge;
        contact |= glm::dot(gap, gap) <= radius * radius;
    }
    return twiceArea != 0 && (contact || !(left && right));
}

void CollisionMap::block(float level, float x, float z, float width, float depth)
{
    solids.push_back({ level, { x - width / 2, x + width / 2, z - depth / 2, z + depth / 2 } });
}

bool CollisionMap::blocked(float level, float x, float z, float radius) const
{
    return std::ranges::any_of(solids, [&](const Platform& obstacle) {
        return obstacle.level == level && obstacle.area.contains(x, z, -radius);
    });
}

int StairFlight::treadCount() const
{
    return maximumRise > 0 ? int(std::ceil(std::abs(end.y - start.y) / maximumRise)) : 0;
}

bool StairFlight::supports(glm::vec3 floor, float approach) const
{
    glm::vec2 axis(end.x - start.x, end.z - start.z);
    float length = glm::length(axis);
    if (length == 0 || !treadCount())
        return false;
    axis /= length;
    glm::vec2 offset(floor.x - start.x, floor.z - start.z);
    float along = glm::dot(offset, axis);
    float across = std::abs(offset.x * axis.y - offset.y * axis.x);
    return across <= halfWidth && along >= -approach && along <= length + approach
        && std::abs(floor.y - height(std::clamp(along / length, 0.f, 1.f))) < .005f;
}

float StairFlight::height(float fraction) const { return std::lerp(start.y, end.y, fraction); }

std::optional<glm::vec3> StairFlight::step(glm::vec3 from, float x, float z, WalkerShape shape) const
{
    float feet = from.y - shape.eyes;
    if (feet < std::min(start.y, end.y) - shape.step || feet > std::max(start.y, end.y) + shape.step)
        return { };
    glm::vec2 axis(end.x - start.x, end.z - start.z);
    float length = glm::length(axis);
    if (length == 0)
        return { };
    axis /= length;
    glm::vec2 offset(x - start.x, z - start.z);
    float along = glm::dot(offset, axis);
    float across = std::abs(offset.x * axis.y - offset.y * axis.x);
    float clearance = shape.radius + railRadius;
    if (across > halfWidth + clearance)
        return { };
    if (along < 0 || along > length) {
        // Only the rail ends extend onto the landing. Leave the centre open.
        if (railRadius > 0 && along >= -clearance && along <= length + clearance && across > halfWidth - clearance)
            return from;
        return { };
    }
    float level = height(along / length);
    if (across > halfWidth - clearance || std::abs(feet - level) > shape.step)
        return from;
    return glm::vec3(x, level + shape.eyes, z);
}

TravelDrive::TravelDrive(int duration, bool extended)
    : m_duration(duration)
    , m_tick(extended ? duration : 0)
    , m_extended(extended)
{
    if (duration <= 0)
        throw std::invalid_argument("Travel requires a positive tick count");
}

void TravelDrive::reverse() { m_extended = !m_extended; }

bool TravelDrive::arrived() const { return m_tick == (m_extended ? m_duration : 0); }

float TravelDrive::fraction() const { return glm::smoothstep(0.f, 1.f, float(m_tick) / m_duration); }

void TravelDrive::advance()
{
    if (!arrived())
        m_tick += m_extended ? 1 : -1;
}

float TravelDrive::next() const
{
    TravelDrive proposal = *this;
    proposal.advance();
    return proposal.fraction();
}

glm::vec3 SlidingDoor::leaf(float side, float fraction) const
{
    return sill + glm::vec3(side * width * (.5f + fraction), height / 2, 0);
}

bool SlidingDoor::blocks(glm::vec3 eye, float fraction, WalkerShape shape) const
{
    float across = std::abs(eye.x - sill.x);
    return std::abs(eye.y - shape.eyes - sill.y) < shape.step
        && std::abs(eye.z - sill.z) < shape.radius + halfDepth
        && across < frameHalfWidth + shape.radius && across + shape.radius > fraction * width;
}

void SlidingDoor::advance(TravelDrive& drive, const glm::vec3* eye, WalkerShape shape) const
{
    float proposed = drive.next();
    if (eye && proposed < drive.fraction() && blocks(*eye, proposed, shape))
        return;
    drive.advance();
}

float Lift::height(float fraction) const { return std::lerp(top.y, bottom + offset, fraction); }

bool Lift::contains(glm::vec3 point, float margin) const
{
    return std::ranges::any_of(sections, [&](Footprint section) { return section.contains(point.x - top.x, point.z - top.z, margin); });
}

bool Lift::riding(glm::vec3 eye, float fraction, WalkerShape shape) const
{
    return fraction > 0 && fraction < 1 && std::abs(eye.y - shape.eyes - height(fraction)) < contact && contains(eye);
}

bool Lift::blocks(glm::vec3 eye, float fraction, WalkerShape shape) const
{
    float feet = eye.y - shape.eyes;
    return contains(eye, -shape.radius) && ((std::abs(feet - top.y) < shape.step && fraction > 0) || (std::abs(feet - bottom) < shape.step && fraction < 1 && height(fraction) - bottom < shape.clearance));
}

void Lift::advance(TravelDrive& drive, glm::vec3* eye, WalkerShape shape) const
{
    if (drive.arrived())
        return;
    if (eye && contains(*eye, -shape.radius)) {
        float feet = eye->y - shape.eyes;
        float nextHeight = height(drive.next());
        if (std::abs(feet - height(drive.fraction())) < contact && contains(*eye))
            eye->y = nextHeight + shape.eyes;
        else if (std::abs(feet - top.y) < landing || (drive.next() > drive.fraction() && std::abs(feet - bottom) < landing && nextHeight - bottom < shape.clearance))
            return;
    }
    drive.advance();
}

LiftRoute::LiftRoute(std::span<const Lift> legs, int ticks, size_t start)
    : m_legs(legs)
    , m_ticks(ticks)
    , m_leg(start ? start - 1 : 0)
    , m_drive(ticks, start != 0)
{
    if (legs.empty() || start > legs.size())
        throw std::invalid_argument("Invalid lift landing");
    for (size_t i = 0; i < legs.size(); ++i) {
        const Lift& leg = legs[i];
        if (!std::isfinite(glm::length(leg.top)) || !std::isfinite(leg.bottom) || !std::isfinite(leg.offset)
            || leg.bottom + leg.offset >= leg.top.y || leg.offset < 0 || leg.sections.empty()
            || leg.sections.data() != legs.front().sections.data() || leg.sections.size() != legs.front().sections.size()
            || (i && (legs[i - 1].offset != 0 || leg.top.y != legs[i - 1].bottom || leg.top.x != legs.front().top.x || leg.top.z != legs.front().top.z)))
            throw std::invalid_argument("Expected connected downward legs sharing a platform");
    }
}

void LiftRoute::request(bool down)
{
    if (arrived()) {
        size_t stop = m_leg + (m_drive.fraction() == 1);
        down = stop == 0 || (down && stop < m_legs.size());
        m_leg = down ? stop : stop - 1;
        m_drive = TravelDrive(m_ticks, !down);
    }
    m_drive.reverse();
}

float LiftRoute::advance(glm::vec3* eye, WalkerShape shape)
{
    float previous = m_drive.fraction();
    m_legs[m_leg].advance(m_drive, eye, shape);
    return m_drive.fraction() - previous;
}

float LiftRoute::height() const { return m_legs[m_leg].height(m_drive.fraction()); }

bool LiftRoute::arrived() const { return m_drive.arrived(); }

float LiftRoute::fraction(size_t leg) const
{
    if (leg >= m_legs.size())
        throw std::out_of_range("Unknown lift leg");
    return leg == m_leg ? m_drive.fraction() : float(leg < m_leg);
}

bool LiftRoute::riding(glm::vec3 eye, WalkerShape shape) const
{
    return m_legs[m_leg].riding(eye, m_drive.fraction(), shape);
}

bool LiftRoute::blocks(glm::vec3 eye, WalkerShape shape) const
{
    if (!m_legs.front().contains(eye, -shape.radius))
        return false;
    float feet = eye.y - shape.eyes;
    for (size_t i = 0; i < m_legs.size(); ++i) {
        if (std::abs(feet - m_legs[i].top.y) < shape.step)
            return !arrived() || height() != m_legs[i].top.y;
    }
    return m_legs.back().blocks(eye, fraction(m_legs.size() - 1), shape);
}

HingedDoor::HingedDoor(glm::vec3 pivot, float width, float clearance, float closed, float swing, float enter, float leave, int ticks)
    : hinge(pivot)
    , m_width(width)
    , m_clearance(clearance)
    , m_closed(closed)
    , m_swing(swing)
    , m_enter(enter)
    , m_leave(leave)
    , m_drive(ticks)
{
    if (!(width > 0 && clearance >= 0 && enter > 0 && leave >= enter)
        || !std::isfinite(width + clearance + leave) || !std::isfinite(closed + swing) || !std::isfinite(glm::length(pivot)))
        throw std::invalid_argument("Invalid hinged door");
}

float HingedDoor::yaw() const { return m_closed + m_swing * m_drive.fraction(); }

bool HingedDoor::blocks(glm::vec3 eye, WalkerShape shape) const
{
    return overlaps(eye, shape, yaw());
}

bool HingedDoor::overlaps(glm::vec3 eye, WalkerShape shape, float angle) const
{
    if (std::abs(eye.y - shape.eyes - hinge.y) > shape.step)
        return false;
    float radians = glm::radians(angle);
    glm::vec2 axis(std::sin(radians), std::cos(radians));
    glm::vec2 delta(eye.x - hinge.x, eye.z - hinge.z);
    glm::vec2 nearest = axis * std::clamp(glm::dot(delta, axis), 0.f, m_width);
    return glm::length(delta - nearest) < shape.radius + m_clearance;
}

void HingedDoor::advance(const glm::vec3* eye, WalkerShape shape)
{
    float angle = glm::radians(m_closed);
    glm::vec3 centre = hinge + .5f * m_width * glm::vec3(std::sin(angle), 0, std::cos(angle));
    bool near = eye && std::abs(eye->y - shape.eyes - hinge.y) < shape.step
        && std::hypot(eye->x - centre.x, eye->z - centre.z) < (m_opening ? m_leave : m_enter);
    if (near != m_opening) {
        m_drive.reverse();
        m_opening = near;
    }
    if (!eye || !overlaps(*eye, shape, m_closed + m_swing * m_drive.next()))
        m_drive.advance();
}
}
