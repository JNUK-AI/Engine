#include <algorithm>
#include <cmath>
#include <orion/Navigation.h>
#include <orion/Simulation.h>
#include <stdexcept>

namespace orion {

/// @brief Join deck.
/// @details Fill only the wedge between spans with matching endpoints.
/// @param i Current index.
/// @param spans Input spans.
/// @param position Input position.
/// @param radius Updated radius.
/// @param inset Input inset.
/// @return Whether the two spans admit a common support radius.
static bool joinDeck(size_t i, const std::span<const DeckSpan>& spans, glm::vec2 position, float& radius, float inset)
{
    if (i + 1 == spans.size())
        return false;
    const DeckSpan& next = spans[i + 1];
    if ((next.a != spans[i].b) || (!orion::exactEqual(next.startHeight, spans[i].endHeight))
        || (glm::dot(position - next.a, next.b - next.a) >= 0))
        return false;
    radius = std::min(radius, next.width * .5f - inset);
    return true;
}

std::optional<float> deckSupport(
    std::span<const DeckSpan> spans, glm::vec2 position, float current, float tolerance, float inset)
{
    std::optional<float> result;
    float nearest = std::numeric_limits<float>::infinity();
    for (size_t i = 0; i < spans.size(); ++i) {
        const DeckSpan& span = spans[i];
        glm::vec2 axis       = span.b - span.a;
        float lengthSquared  = glm::dot(axis, axis);
        float along          = glm::dot(position - span.a, axis);
        if ((lengthSquared <= 0) || (along < 0))
            continue;
        float radius = span.width * .5f - inset;
        if (along > lengthSquared) {
            // A rounded cap would lift tyres before reaching the deck.
            // Only fill the wedge between two adjoining end planes.
            if (!joinDeck(i, spans, position, radius, inset))
                continue;
            along = lengthSquared;
        }
        float t          = along / lengthSquared;
        glm::vec2 offset = position - (span.a + t * axis);
        float squared    = glm::dot(offset, offset);
        float height     = std::lerp(span.startHeight, span.endHeight, t);
        if ((radius > 0) && (squared < nearest) && (squared < radius * radius)
            && (std::abs(current - height) < tolerance)) {
            nearest = squared;
            result  = height;
        }
    }
    return result;
}

glm::vec2 VehicleMotion::advance(float& yaw, float throttle, float turn, bool brake, RoadSurface surface)
{
    auto [grip, grade] = surface;
    constexpr float dt = float(Step::seconds);
    grip               = std::clamp(grip, 0.f, 1.f);
    throttle           = std::clamp(throttle, -1.f, 1.f);
    float lock         = .55f / (1 + .012f * speed * speed);
    float target       = lock * std::clamp(turn, -1.f, 1.f);
    steering += std::clamp(target - steering, -1.65f * dt, 1.65f * dt);
    auto slow = [&](float rate) { speed -= std::clamp(speed, -rate * dt, rate * dt); };
    if (brake || (speed * throttle < 0))
        slow(1 + 8 * grip);
    else {
        float acceleration = throttle * 4.8f * grip - 9.81f * std::clamp(grade, -1.f, 1.f);
        if ((!orion::exactEqual(speed, 0)) || (!orion::exactEqual(throttle, 0)))
            speed += acceleration * dt;
        slow(.35f + .004f * speed * speed + (1 - grip) * .9f);
        if (std::abs(speed) > 6 + 14 * grip)
            slow(5);
    }
    speed          = std::clamp(speed, -6.f, 20.f);
    float distance = speed * dt;
    float angle    = -distance * std::tan(steering) / 2.5f;
    float middle   = glm::radians(yaw) + angle * .5f;
    yaw            = std::remainder(yaw + glm::degrees(angle), 360.f);
    return -distance * glm::vec2(std::sin(middle), std::cos(middle));
}

namespace {
/// @brief Find the vector from a barrier to the walker.
/// @details Clamp the closest point to the finite segment.
/// @param wall Segment or post in survey metres.
/// @param p Horizontal centre in metres.
/// @return Outward separation in metres, excluding radii.
glm::vec2 separation(const WalkerBarrier& wall, glm::vec2 p)
{
    glm::vec2 edge   = wall.b - wall.a;
    float squared    = glm::dot(edge, edge);
    glm::vec2 offset = p - wall.a;
    return squared > 0 ? offset - edge * std::clamp(glm::dot(offset, edge) / squared, 0.f, 1.f) : offset;
}
}

std::optional<glm::vec2> barrierNormal(
    std::span<const WalkerBarrier> barriers, WalkerShape body, glm::vec2 position, float floor)
{
    std::optional<glm::vec2> normal;
    float deepest = 0;
    for (const WalkerBarrier& wall : barriers) {
        if ((wall.top <= floor) || (wall.bottom >= floor + body.clearance))
            continue;
        glm::vec2 gap     = separation(wall, position);
        float distance    = glm::length(gap);
        float penetration = body.radius + wall.radius - distance;
        if (penetration > deepest) {
            deepest = penetration;
            normal  = distance > 0 ? gap / distance : glm::vec2(0);
        }
    }
    return normal;
}

bool walkerBlocked(std::span<const WalkerBarrier> barriers, WalkerShape body, glm::vec2 position, float floor)
{
    for (const WalkerBarrier& wall : barriers)
        if ((wall.top > floor) && (wall.bottom < floor + body.clearance)
            && (glm::length(separation(wall, position)) < body.radius + wall.radius))
            return true;
    return false;
}

/// @brief Sweep segment.
/// @details Clip travel against the straight portion of the expanded wall.
/// @param wall Input wall.
/// @param direction Input direction.
/// @param position Input position.
/// @param radius Input radius.
/// @tparam HitFn Callable for hit.
/// @param hit Input hit.
template <typename HitFn>
static void sweepSegment(
    const WalkerBarrier& wall, glm::vec2 direction, glm::vec2 position, float radius, const HitFn& hit)
{
    // Intersect the expanded segment's straight faces.
    glm::vec2 edge = wall.b - wall.a;
    float span     = glm::length(edge);
    if (span > 0) {
        glm::vec2 axis = edge / span;
        glm::vec2 side(-axis.y, axis.x);
        if (glm::dot(direction, side) > 0)
            side = -side;
        float closing = -glm::dot(direction, side);
        if (closing > 0) {
            glm::vec2 start = position - wall.a;
            float t         = (glm::dot(start, side) - radius) / closing;
            float along     = glm::dot(start + t * direction, axis);
            if ((along >= 0) && (along <= span))
                hit(t, side);
        }
    }
}

/// @brief Sweep caps.
/// @details Check entry times against the two rounded segment ends.
/// @param wall Input wall.
/// @param position Input position.
/// @param direction Input direction.
/// @param radius Input radius.
/// @tparam HitFn Callable for hit.
/// @param hit Input hit.
template <typename HitFn>
static void sweepCaps(
    const WalkerBarrier& wall, glm::vec2 position, glm::vec2 direction, float radius, const HitFn& hit)
{
    // The remaining boundary consists of the two round caps.
    for (glm::vec2 centre : { wall.a, wall.b }) {
        glm::vec2 start = position - centre;
        float ahead     = -glm::dot(start, direction);
        if (ahead <= 0)
            continue;
        float lateral = start.x * direction.y - start.y * direction.x;
        float disc    = radius * radius - lateral * lateral;
        if (disc <= 0)
            continue;
        float t = ahead - std::sqrt(disc);
        hit(t, glm::normalize(start + t * direction));
    }
}

/// @brief Outside height.
/// @details Skip barriers above or below the walking volume.
/// @param wall Input wall.
/// @param floor Input floor.
/// @param body Input body.
/// @return Whether the barrier misses the walker's vertical extent.
static bool outsideHeight(const WalkerBarrier& wall, float floor, const WalkerShape& body)
{
    return ((wall.top <= floor) || (wall.bottom >= floor + body.clearance));
}

glm::vec2 slideWalker(
    std::span<const WalkerBarrier> barriers, WalkerShape body, glm::vec2 position, float floor, glm::vec2 travel)
{
    for (int pass = 0; pass < 4; ++pass) {
        float length = glm::length(travel);
        if (length < .00001f)
            break;
        glm::vec2 direction = travel / length;
        float first         = length;
        glm::vec2 normal(0);
        auto hit = [&](float distance, glm::vec2 outward) {
            if ((distance >= 0) && (distance < first) && (glm::dot(direction, outward) < -.00001f)) {
                first  = distance;
                normal = outward;
            }
        };
        for (const WalkerBarrier& wall : barriers) {
            if (outsideHeight(wall, floor, body))
                continue;
            // Include a millimetre of rounding clearance even if contact
            // falls exactly at the end of a tick at kilometre offsets.
            float radius  = body.radius + wall.radius + .001f;
            glm::vec2 gap = separation(wall, position);
            float near    = glm::length(gap);
            if (near >= length + radius)
                continue;
            if (near <= radius) {
                if (near > 0)
                    hit(0, gap / near);
                continue;
            }
            sweepSegment(wall, direction, position, radius, hit);
            sweepCaps(wall, position, direction, radius, hit);
        }
        if (orion::exactEqual(first, length))
            return position + travel;
        position += direction * first;
        travel = direction * (length - first);
        travel -= normal * glm::dot(travel, normal);
    }
    return position;
}

float WalkerView::advance(float rise, float speed)
{
    constexpr float dt = float(Step::seconds);
    float rate         = 20.f + 2.f * std::clamp(speed, 0.f, 6.f);
    float decay        = std::exp(-rate * dt);
    // Preserve eye height across the support change, then integrate the spring exactly.
    float error = offset - rise;
    float term  = velocity + rate * error;
    offset      = (error + term * dt) * decay;
    velocity    = (velocity - rate * term * dt) * decay;
    if ((error * offset < 0) || ((std::abs(offset) < .0001f) && (std::abs(velocity) < .002f))) {
        offset   = 0;
        velocity = 0;
    }
    return offset;
}

bool WalkerFall::jump(float velocity)
{
    if (inAir || !std::isfinite(velocity) || (velocity <= 0))
        return false;
    speed = -velocity;
    inAir = true;
    return true;
}

float WalkerFall::advance(float feet, float support, float snap, float limit)
{
    constexpr float dt = float(Step::seconds);
    float next         = feet - (speed + 4.905f * dt) * dt;
    if ((next <= support) || (!inAir && (feet - support <= snap))) {
        inAir = false;
        speed = 0;
        return support;
    }
    inAir = true;
    if (next >= limit) {
        speed = 0;
        inAir = limit > support;
        return std::max(support, limit);
    }
    speed += 9.81f * dt;
    return next;
}

bool Footprint::contains(float x, float z, float margin) const
{
    return (x >= left + margin) && (x <= right - margin) && (z >= minZ + margin) && (z <= maxZ - margin);
}

bool intersectsConvexOutline(std::span<const glm::vec2> outline, glm::vec2 centre, float radius)
{
    if (outline.size() < 3)
        return false;

    // An interior point lies on the same side of every directed edge.
    bool left       = false;
    bool right      = false;
    bool contact    = false;
    float twiceArea = 0;
    glm::vec2 a     = outline.back();
    for (glm::vec2 b : outline) {
        glm::vec2 edge      = b - a;
        glm::vec2 offset    = centre - a;
        a                   = b;
        float squaredLength = glm::dot(edge, edge);
        if (orion::exactEqual(squaredLength, 0))
            continue;
        float side = edge.x * offset.y - edge.y * offset.x;
        twiceArea += side;
        left          = left || (side > 0);
        right         = right || (side < 0);
        float along   = glm::clamp(glm::dot(offset, edge) / squaredLength, 0.f, 1.f);
        glm::vec2 gap = offset - along * edge;
        contact       = contact || (glm::dot(gap, gap) <= radius * radius);
    }
    return (!orion::exactEqual(twiceArea, 0)) && (contact || !(left && right));
}

void CollisionMap::block(float level, float x, float z, float width, float depth)
{
    solids.push_back({ level, { x - width / 2, x + width / 2, z - depth / 2, z + depth / 2 } });
}

bool CollisionMap::blocked(float level, float x, float z, float radius) const
{
    return std::ranges::any_of(solids, [&](const Platform& obstacle) {
        return (orion::exactEqual(obstacle.level, level)) && obstacle.area.contains(x, z, -radius);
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
    if ((orion::exactEqual(length, 0)) || !static_cast<bool>(treadCount()))
        return false;
    axis /= length;
    glm::vec2 offset(floor.x - start.x, floor.z - start.z);
    float along  = glm::dot(offset, axis);
    float across = std::abs(offset.x * axis.y - offset.y * axis.x);
    return (across <= halfWidth) && (along >= -approach) && (along <= length + approach)
        && (std::abs(floor.y - height(std::clamp(along / length, 0.f, 1.f))) < .005f);
}

float StairFlight::height(float fraction) const
{
    return std::lerp(start.y, end.y, fraction);
}

/// @brief Within landing.
/// @details Check longitudinal rail clearance.
/// @param along Input along.
/// @param clearance Input clearance.
/// @param length Input length.
/// @return Whether the rail extends to the proposed station.
static bool withinLanding(float along, float clearance, float length)
{
    return (along >= -clearance) && (along <= length + clearance);
}

std::optional<glm::vec3> StairFlight::step(glm::vec3 from, float x, float z, WalkerShape shape) const
{
    float feet = from.y - shape.eyes;
    if ((feet < std::min(start.y, end.y) - shape.step) || (feet > std::max(start.y, end.y) + shape.step))
        return { };
    glm::vec2 axis(end.x - start.x, end.z - start.z);
    float length = glm::length(axis);
    if (orion::exactEqual(length, 0))
        return { };
    axis /= length;
    glm::vec2 offset(x - start.x, z - start.z);
    float along     = glm::dot(offset, axis);
    float across    = std::abs(offset.x * axis.y - offset.y * axis.x);
    float clearance = shape.radius + railRadius;
    if (across > halfWidth + clearance)
        return { };
    if ((along < 0) || (along > length)) {
        // Only the rail ends extend onto the landing. Leave the centre open.
        if ((railRadius > 0) && withinLanding(along, clearance, length) && (across > halfWidth - clearance))
            return from;
        return { };
    }
    float level = height(along / length);
    if ((across > halfWidth - clearance) || (std::abs(feet - level) > shape.step))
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

void TravelDrive::reverse()
{
    m_extended = !m_extended;
}

bool TravelDrive::arrived() const
{
    return m_tick == (m_extended ? m_duration : 0);
}

float TravelDrive::fraction() const
{
    return glm::smoothstep(0.f, 1.f, float(m_tick) / m_duration);
}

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
    return (std::abs(eye.y - shape.eyes - sill.y) < shape.step) && (std::abs(eye.z - sill.z) < shape.radius + halfDepth)
        && (across < frameHalfWidth + shape.radius) && (across + shape.radius > fraction * width);
}

void SlidingDoor::advance(TravelDrive& drive, const glm::vec3* eye, WalkerShape shape) const
{
    float proposed = drive.next();
    if (static_cast<bool>(eye) && (proposed < drive.fraction()) && blocks(*eye, proposed, shape))
        return;
    drive.advance();
}

float Lift::height(float fraction) const
{
    return std::lerp(top.y, bottom + offset, fraction);
}

bool Lift::contains(glm::vec3 point, float margin) const
{
    return std::ranges::any_of(
        sections, [&](Footprint section) { return section.contains(point.x - top.x, point.z - top.z, margin); });
}

bool Lift::riding(glm::vec3 eye, float fraction, WalkerShape shape) const
{
    return (fraction > 0) && (fraction < 1) && (std::abs(eye.y - shape.eyes - height(fraction)) < contact)
        && contains(eye);
}

bool Lift::blocks(glm::vec3 eye, float fraction, WalkerShape shape) const
{
    float feet = eye.y - shape.eyes;
    return contains(eye, -shape.radius)
        && (((std::abs(feet - top.y) < shape.step) && (fraction > 0))
            || ((std::abs(feet - bottom) < shape.step) && (fraction < 1)
                && (height(fraction) - bottom < shape.clearance)));
}

void Lift::advance(TravelDrive& drive, glm::vec3* eye, WalkerShape shape) const
{
    if (drive.arrived())
        return;
    if (static_cast<bool>(eye) && contains(*eye, -shape.radius)) {
        float feet       = eye->y - shape.eyes;
        float nextHeight = height(drive.next());
        if ((std::abs(feet - height(drive.fraction())) < contact) && contains(*eye))
            eye->y = nextHeight + shape.eyes;
        else if ((std::abs(feet - top.y) < landing)
            || ((drive.next() > drive.fraction()) && (std::abs(feet - bottom) < landing)
                && (nextHeight - bottom < shape.clearance)))
            return;
    }
    drive.advance();
}

/// @brief Invalid lift.
/// @details Reject nonfinite poses and empty travel ranges.
/// @param leg Input leg.
/// @return Whether the lift has invalid geometry or no sections.
static bool invalidLift(const Lift& leg)
{
    return !std::isfinite(glm::length(leg.top)) || !std::isfinite(leg.bottom) || !std::isfinite(leg.offset)
        || (leg.bottom + leg.offset >= leg.top.y) || (leg.offset < 0) || leg.sections.empty();
}

/// @brief Validate the platform and connections of a lift route.
/// @details Reject disconnected legs and inconsistent footprints before the first trip.
/// @param legs Nonempty sequence from the highest landing to the lowest.
static void validateLiftLegs(std::span<const Lift> legs)
{
    for (size_t i = 0; i < legs.size(); ++i) {
        const Lift& leg = legs[i];
        if (invalidLift(leg) || (leg.sections.data() != legs.front().sections.data())
            || (leg.sections.size() != legs.front().sections.size())
            || (static_cast<bool>(i)
                && ((!orion::exactEqual(legs[i - 1].offset, 0)) || (!orion::exactEqual(leg.top.y, legs[i - 1].bottom))
                    || (!orion::exactEqual(leg.top.x, legs.front().top.x))
                    || (!orion::exactEqual(leg.top.z, legs.front().top.z)))))
            throw std::invalid_argument("Expected connected downward legs sharing a platform");
    }
}

LiftRoute::LiftRoute(std::span<const Lift> legs, int ticks, size_t start)
    : m_legs(legs)
    , m_ticks(ticks)
    , m_leg(static_cast<bool>(start) ? start - 1 : 0)
    , m_drive(ticks, start != 0)
{
    if (legs.empty() || (start > legs.size()))
        throw std::invalid_argument("Invalid lift landing");
    validateLiftLegs(legs);
}

void LiftRoute::request(bool down)
{
    if (arrived()) {
        size_t stop = m_leg + (orion::exactEqual(m_drive.fraction(), 1));
        down        = (stop == 0) || (down && (stop < m_legs.size()));
        m_leg       = down ? stop : stop - 1;
        m_drive     = TravelDrive(m_ticks, !down);
    }
    m_drive.reverse();
}

float LiftRoute::advance(glm::vec3* eye, WalkerShape shape)
{
    float previous = m_drive.fraction();
    m_legs[m_leg].advance(m_drive, eye, shape);
    return m_drive.fraction() - previous;
}

float LiftRoute::height() const
{
    return m_legs[m_leg].height(m_drive.fraction());
}

bool LiftRoute::arrived() const
{
    return m_drive.arrived();
}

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
            return !arrived() || (!orion::exactEqual(height(), m_legs[i].top.y));
    }
    return m_legs.back().blocks(eye, fraction(m_legs.size() - 1), shape);
}

HingedDoor::HingedDoor(glm::vec3 pivot, DoorLeaf leaf, float enter, float leave, int ticks)
    : hinge(pivot)
    , m_width(leaf.width)
    , m_clearance(leaf.clearance)
    , m_closed(leaf.closed)
    , m_swing(leaf.swing)
    , m_enter(enter)
    , m_leave(leave)
    , m_drive(ticks)
{
    if (!((leaf.width > 0) && (leaf.clearance >= 0) && (enter > 0) && (leave >= enter))
        || !std::isfinite(leaf.width + leaf.clearance + leave) || !std::isfinite(leaf.closed + leaf.swing)
        || !std::isfinite(glm::length(pivot)))
        throw std::invalid_argument("Invalid hinged door");
}

float HingedDoor::yaw() const
{
    return m_closed + m_swing * m_drive.fraction();
}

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
    float angle      = glm::radians(m_closed);
    glm::vec3 centre = hinge + .5f * m_width * glm::vec3(std::sin(angle), 0, std::cos(angle));
    bool near        = static_cast<bool>(eye) && (std::abs(eye->y - shape.eyes - hinge.y) < shape.step)
        && (std::hypot(eye->x - centre.x, eye->z - centre.z) < (m_opening ? m_leave : m_enter));
    if (near != m_opening) {
        m_drive.reverse();
        m_opening = near;
    }
    if (!static_cast<bool>(eye) || !overlaps(*eye, shape, m_closed + m_swing * m_drive.next()))
        m_drive.advance();
}
}
