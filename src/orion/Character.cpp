#include <algorithm>
#include <cmath>
#include <glm/gtc/constants.hpp>
#include <orion/Character.h>
#include <orion/Navigation.h>
#include <stdexcept>

namespace orion {
glm::vec3 WalkingMotion::displacement(Transform& pose, const Step& tick) const
{
    pose.rotation.x = std::clamp(pose.rotation.x + tick.controls.look.y, -pitchLimit, pitchLimit);
    pose.rotation.y = std::remainder(pose.rotation.y - tick.controls.look.x, 360.f);
    float yaw       = glm::radians(pose.rotation.y);
    float stride    = float(tick.seconds) * (tick.controls.fast ? fastSpeed : speed);
    return stride
        * glm::vec3(tick.input.x * std::cos(yaw) + tick.input.z * std::sin(yaw), 0,
            tick.input.z * std::cos(yaw) - tick.input.x * std::sin(yaw));
}

void FollowCamera::begin(Transform& eye, bool pressed)
{
    if (m_offset)
        eye = m_eye;
    m_offset = false;
    if (pressed && !m_held)
        m_following = !m_following;
    m_held = pressed;
    if (!m_following)
        m_turn = 0;
}

bool FollowCamera::following() const
{
    return m_following;
}

float FollowCamera::turn(float degrees, float rate)
{
    if (!m_following || (rate <= 0)) {
        m_turn = 0;
        return degrees;
    }
    float limit  = rate * float(Step::seconds);
    float sample = std::clamp(degrees, -limit, limit);
    if (m_turn * sample < 0)
        m_turn = 0;
    float retained = turnHalfLife > 0 ? std::exp2(-float(Step::seconds) / turnHalfLife) : 0;
    m_turn         = std::lerp(sample, std::clamp(m_turn, -limit, limit), retained);
    if ((orion::exactEqual(sample, 0)) && (std::abs(m_turn) < .005f))
        m_turn = 0;
    return m_turn;
}

glm::vec3 FollowCamera::backward(const Transform& eye)
{
    float yaw = glm::radians(eye.rotation.y);
    return { std::sin(yaw), 0, std::cos(yaw) };
}

float FollowCamera::stairReach(
    const Transform& eye, const StairFlight& stairs, float height, float reach, float minimumPitch) const
{
    glm::vec3 floor = eye.position - glm::vec3(0, height, 0);
    if (!stairs.supports(floor, reach))
        return reach;
    glm::vec3 low  = stairs.start;
    glm::vec3 high = stairs.end;
    if (low.y > high.y)
        std::swap(low, high);
    glm::vec3 uphill = high - low;
    uphill.y         = 0;
    float run        = glm::length(uphill);
    uphill /= run;
    float grade = (high.y - low.y) / run;
    float slope = grade * glm::dot(backward(eye), uphill);
    if (slope <= 0)
        return reach;

    // Intersect the boom with a plane above the highest tread edges.
    // The horizontal part of a lower landing adds clearance before the rise.
    float pitch   = glm::radians(std::clamp(eye.rotation.x - downwardBias, minimumPitch, maximumPitch));
    float closing = slope * std::cos(pitch) + std::sin(pitch);
    if (closing <= 0)
        return reach;
    float along     = glm::dot(floor - low, uphill);
    float clearance = .3f + .5f * (high.y - low.y) / stairs.treadCount();
    float gap       = height - targetDrop - clearance + grade * std::max(0.f, -along);
    // Retract progressively on approach to the top edge.
    return std::clamp(gap / closing + std::max(0.f, along - run), 0.f, reach);
}

bool FollowCamera::place(Transform& eye, float reach, float minimumPitch, float headroom)
{
    float angle = std::clamp(eye.rotation.x - downwardBias, minimumPitch, maximumPitch);
    float pitch = glm::radians(angle);
    // Retract along the viewing ray so the target stays in frame under a ceiling.
    float rise = -std::sin(pitch);
    if (rise > 0)
        reach = std::min(reach, (headroom + targetDrop) / rise);
    if (!m_following || (reach < minimumReach))
        return false;
    m_eye          = eye;
    m_offset       = true;
    eye.rotation.x = angle;
    eye.position += backward(eye) * (reach * std::cos(pitch));
    eye.position.y += std::min(headroom, -targetDrop - reach * std::sin(pitch));
    return true;
}

void Biped::create(World& world, const std::array<Surface, 3>& parts)
{
    if (static_cast<bool>(body))
        throw std::logic_error("Biped already created");
    auto add = [&](const Surface& part) {
        Id id                = world.create(part.key);
        world.at(id).surface = part;
        if (static_cast<bool>(body))
            world.reparent(id, body);
        return id;
    };
    body = add(parts[0]);
    arms = { add(parts[1]), add(parts[1]) };
    legs = { add(parts[2]), add(parts[2]) };
}

void Biped::pose(World& world, const Transform& eye, float height, float distance)
{
    if (static_cast<bool>(feet[0])) {
        pose(world, eye, height, -distance * FollowCamera::backward(eye));
        return;
    }
    phase           = std::remainder(phase + distance * cadence, glm::two_pi<float>());
    float swing     = distance > 0 ? swingAngle * std::sin(phase) : 0;
    Transform& root = world.at(body).transform;
    root.position   = eye.position - glm::vec3(0, height, 0);
    root.rotation.y = eye.rotation.y;
    for (int i = 0; i < 2; ++i) {
        float side = static_cast<bool>(i) ? 1.f : -1.f;
        glm::vec3 mirror(side, 1, 1);
        world.at(arms[static_cast<unsigned long>(i)]).transform
            = { shoulder * mirror, { side * swing, 0, side * armSpread } };
        world.at(legs[static_cast<unsigned long>(i)]).transform = { hip * mirror, { -side * swing, 0, 0 } };
    }
}

void Biped::articulate(World& world, const std::array<Surface, 3>& parts)
{
    if (!static_cast<bool>(body) || static_cast<bool>((feet[0])))
        throw std::logic_error("Articulation requires an existing rigid figure");
    if (!((upperArm > 0) && (thigh > 0) && (ankleHeight > 0) && (hip.y > thigh + ankleHeight) && (stepLength > 0)
            && (sideStep > 0)))
        throw std::invalid_argument("Invalid biped dimensions");
    if (parts[2].mesh) {
        for (const Vertex& vertex : *parts[2].mesh) {
            glm::vec3 p  = vertex.position;
            m_shoeBounds = glm::max(m_shoeBounds, glm::vec3(std::abs(p.x), -p.z, p.z));
        }
    }
    auto joint = [&](Id parent, const Surface& surface) {
        Id id                = world.create(surface.key);
        world.at(id).surface = surface;
        world.reparent(id, parent);
        return id;
    };
    for (int i = 0; i < 2; ++i) {
        elbows[static_cast<unsigned long>(i)] = joint(arms[static_cast<unsigned long>(i)], parts[0]);
        knees[static_cast<unsigned long>(i)]  = joint(legs[static_cast<unsigned long>(i)], parts[1]);
        feet[static_cast<unsigned long>(i)]   = joint(knees[static_cast<unsigned long>(i)], parts[2]);
    }
}

void Biped::resetStride()
{
    footfall.reset();
    m_initialized = false;
    m_stairLead   = 0;
    m_drop        = 0;
    m_run         = 0;
    m_running     = false;
    m_stopping    = false;
    m_progress    = 0;
    m_direction   = { };
}

namespace {
/// @brief Extract the engine's local Euler rotation.
/// @details Resolve a joint orientation after compensating for its parent.
/// @param basis Orthonormal local axes.
/// @return XYZ angles in degrees for the ZYX transform convention.
glm::vec3 jointAngles(glm::mat3 basis)
{
    return glm::degrees(glm::vec3(std::atan2(basis[1].z, basis[2].z), std::asin(std::clamp(-basis[0].z, -1.f, 1.f)),
        std::atan2(basis[0].y, basis[0].x)));
}

/// @brief Borrow the three linked joint transforms.
/// @details References remain valid for one pose update.
struct LegPose {
    Transform& upper; ///< Thigh pose relative to the pelvis with hip position already set.
    Transform& lower; ///< Shin pose relative to the knee.
    Transform& shoe; ///< Shoe pose relative to the ankle.
};
/// @brief Aim a two-segment leg at a foot contact.
/// @details Roll into the target plane, bend the knee forward and counter-rotate
/// the ankle using the engine's ZYX Euler convention to keep the sole horizontal.
/// @param joints Local transforms to update.
/// @param offset Hip-to-ankle vector in body metres.
/// @param a Thigh length in metres.
/// @param b Shin length in metres.
/// @param yaw Shoe heading relative to the body in degrees.
void placeLeg(LegPose joints, glm::vec3 offset, float a, float b, float yaw)
{
    auto [upper, lower, shoe] = joints;
    float roll                = std::atan2(offset.x, -offset.y);
    float pitch               = std::atan2(-offset.z, std::hypot(offset.x, offset.y));
    float reach               = glm::length(offset);
    float knee                = std::acos(std::clamp((reach * reach - a * a - b * b) / (2 * a * b), -1.f, 1.f));
    pitch += std::atan2(b * std::sin(knee), a + b * std::cos(knee));
    upper.rotation    = glm::degrees(glm::vec3(pitch, 0, roll));
    lower             = { { 0, -a, 0 }, { -glm::degrees(knee), 0, 0 } };
    glm::mat3 inverse = glm::transpose(glm::mat3(upper.matrix()) * glm::mat3(lower.matrix()));
    Transform heading;
    heading.rotation.y = yaw;
    inverse *= glm::mat3(heading.matrix());
    shoe = { { 0, -b, 0 }, jointAngles(inverse) };
}

/// @brief Describe the horizontal tread spacing.
/// @details References remain valid for one pose update.
struct Treads {
    const StairFlight& flight; ///< Supporting stair geometry.
    glm::vec3 axis; ///< Horizontal unit direction from start to end.
    float depth; ///< Horizontal tread depth in metres.
};
/// @brief Fit an ankle to a tread or an adjacent landing.
/// @details Keep the shoe clear of the next riser even when facing downhill.
/// @param treads Supporting flight and horizontal spacing.
/// @param point Proposed contact in world XZ coordinates.
/// @param right Unit direction to the walker's right.
/// @param bounds Shoe half-width, toe and heel distances in metres.
/// @return Adjusted world position at sole level in metres.
glm::vec3 stairContact(Treads treads, glm::vec3 point, glm::vec3 right, glm::vec3 bounds)
{
    const auto [flight, axis, depth] = treads;
    float length                     = depth * flight.treadCount();
    float along                      = glm::dot(point - flight.start, axis);
    float centre                     = (std::floor(along / depth) + .5f) * depth;
    point.y                          = flight.height(std::clamp(centre / length, 0.f, 1.f));
    // Leave any overhang on the downhill side of a narrow tread.
    // The bottom landing also needs clearance from the first riser.
    glm::vec3 uphill = flight.end.y > flight.start.y ? axis : -axis;
    float facing     = glm::dot(uphill, glm::vec3(right.z, 0, -right.x));
    float reach
        = std::abs(glm::dot(uphill, right)) * bounds.x + std::abs(facing) * (facing > 0 ? bounds.y : bounds.z) + .005f;
    if ((along >= 0) && (along < length)) {
        point += axis * (centre - along);
        point -= uphill * std::clamp(reach - depth / 2, 0.f, .48f * depth);
    } else {
        float below = flight.end.y > flight.start.y ? -along : along - length;
        if (below >= 0)
            point -= uphill * std::max(0.f, reach - below);
    }
    return point;
}
}

/// @brief Per-tick walking geometry and swing plan.
/// @details The supporting flight is borrowed only for the current pose.
struct Biped::Gait {
    std::array<glm::vec3, 2> neutral { }; ///< Hip projections on the walking plane.
    glm::vec3 displacement { }; ///< World displacement in metres.
    glm::vec3 right { }; ///< Right direction.
    float yaw { }; ///< Body heading in degrees.
    float floor { }; ///< Walking plane in metres.
    const StairFlight* stairs { }; ///< Supporting flight or null.
    glm::vec3 axis { }; ///< Horizontal flight direction.
    glm::vec3 direction { }; ///< Travel direction.
    float depth { }; ///< Tread depth in metres.
    float turn { }; ///< Absolute heading change in degrees.
    float distance { }; ///< Distance this tick in metres.
    float lateral { }; ///< Signed lateral component.
    float sideways { }; ///< Absolute lateral component.
    float stride { }; ///< Planned stride in metres.
    float advance { }; ///< Travel component along flight.
    float entry { }; ///< Distance to first riser.
    float remaining { }; ///< Distance to exit.
    float lead { }; ///< Signed lead component.
    int count { }; ///< Tread count.
    bool moving { }; ///< Translating this tick.
    bool starting { }; ///< Starting or reversing.
    bool approaching { }; ///< On approach to flight.
    bool climbing { }; ///< Traversing flight.
    bool running { }; ///< Running on level ground.
    bool launching { }; ///< Beginning swing.
};

glm::vec3 Biped::contact(const Gait& gait, glm::vec3 point) const
{
    if (gait.depth > 0) {
        point = stairContact({ *gait.stairs, gait.axis, gait.depth }, point, gait.right, m_shoeBounds);
        point.y -= gait.floor;
    }
    return point;
}

void Biped::alignFloor(Gait& gait)
{
    gait.count = static_cast<bool>(gait.stairs) ? gait.stairs->treadCount() : 0;
    if (static_cast<bool>(gait.count)) {
        gait.axis   = gait.stairs->end - gait.stairs->start;
        gait.axis.y = 0;
        gait.depth  = glm::length(gait.axis) / gait.count;
        if (gait.depth > 0)
            gait.axis = glm::normalize(gait.axis);
    }
    // Anchors are relative to the moving walking plane. On stairs their
    // world elevations must remain fixed as that plane rises or falls.
    if ((gait.depth > 0) && m_initialized) {
        for (glm::vec3& anchor : m_anchors)
            anchor.y += m_floor - gait.floor;
        m_launch.y += m_floor - gait.floor;
    }
    m_floor = gait.floor;
}

void Biped::initialiseShoes(const Gait& gait)
{
    if (!m_initialized) {
        m_previousYaw = gait.yaw;
        for (int i = 0; i < 2; ++i)
            m_anchors[static_cast<unsigned long>(i)]
                = contact(gait, gait.neutral[static_cast<unsigned long>(i)] - gait.displacement);
        m_heading.fill(gait.yaw);
        m_initialized = true;
    }
}

bool Biped::beginMotion(const Gait& gait)
{
    if (!gait.moving && !m_stopping && (orion::exactEqual(glm::length(m_direction), 0))) {
        // Let small look adjustments turn the hips over planted shoes.
        // Start a pivot with the foot on the inside of the turn, then use
        // the same alternating short steps that settle a walking stride.
        float pivot = std::remainder(gait.yaw - m_heading[0], 360.f);
        if (std::abs(pivot) < 8.f)
            return false;
        m_swing = pivot > 0 ? 0 : 1;
    }
    if (gait.starting || (!gait.moving && !m_stopping)) {
        // Finish an airborne step before switching support on a reversal.
        if (gait.starting && (orion::exactEqual(m_progress, 0)))
            m_swing = gait.lateral > 0 ? 1 : 0;
        m_progress = 0;
    }
    m_stopping  = !gait.moving;
    m_direction = gait.direction;
    return true;
}

void Biped::planApproach(Gait& gait) const
{
    gait.stride  = std::lerp(stepLength, sideStep, gait.sideways);
    gait.advance = glm::dot(gait.direction, gait.axis);
    // A nearby flight supplies shoe clearance on both landings. Only use
    // tread spacing between the two edges, rounded to the nearest tick.
    bool aligned   = (gait.depth > 0) && (std::abs(gait.advance) > .5f);
    gait.entry     = 0;
    gait.remaining = 0;
    if (aligned) {
        glm::vec3 exit = gait.advance > 0 ? gait.stairs->end : gait.stairs->start;
        gait.remaining = glm::dot(exit - (gait.neutral[0] + gait.neutral[1]) * .5f, gait.axis) / gait.advance;
        gait.entry     = gait.remaining - gait.count * gait.depth / std::abs(gait.advance);
    }
    gait.approaching = aligned && (gait.entry > -.5f * gait.distance);
    gait.climbing    = aligned && !gait.approaching && (gait.remaining > -.5f * gait.distance);
    if (gait.climbing)
        gait.stride = gait.depth / std::abs(gait.advance);
}

void Biped::planStride(Gait& gait)
{
    // Release the trailing foot before touchdown on long running strides.
    // Treads and their approaches still need independent, exact contacts.
    gait.running = !gait.climbing && !gait.approaching && (gait.distance > 2.5f * float(Step::seconds));
    if (gait.running != m_running) {
        m_progress = 0;
        m_running  = gait.running;
    }
    if (gait.running)
        gait.stride = 2 * stepLength;

    if (orion::exactEqual(m_progress, 0))
        m_turnStride = gait.turn > 0 ? gait.distance * 36.f / gait.turn : std::max(stepLength, gait.stride);
    if (!gait.climbing && !gait.approaching && gait.moving)
        gait.stride = std::min(gait.stride, m_turnStride);
    gait.lead      = (static_cast<bool>(m_swing) ? 1.f : -1.f) * gait.lateral;
    gait.launching = orion::exactEqual(m_progress, 0);
}

void Biped::chooseTread(const Gait& gait, bool fast, float along, float& travel)
{
    // Count from the planted shoe even on the first walking
    // step after slowing. Finish odd flights one tread at a time.
    float planted = glm::dot(m_anchors[static_cast<unsigned long>(1 - m_swing)] - gait.stairs->start, gait.axis);
    int step      = gait.advance > 0 ? 1 : -1;
    int next      = int(std::floor(planted / gait.depth)) + step;
    if (fast && (next + step >= 0) && (next + step < gait.count))
        next += step;
    if ((next >= 0) && (next < gait.count)) {
        // Bias the hips downhill so the lower leg can extend.
        bool uphill = gait.advance * (gait.stairs->end.y - gait.stairs->start.y) > 0;
        if (fast)
            m_stairLead = (uphill ? 1.25f : .75f) * gait.stride;
        float leadDistance = fast ? m_stairLead : .5f * gait.stride;
        travel             = ((next + .5f) * gait.depth - along) / gait.advance - leadDistance;
    } else {
        travel = gait.remaining + gait.distance;
    }
}

void Biped::snapTravel(const Gait& gait, bool previousDouble, float& travel)
{
    if (gait.climbing) {
        float along = glm::dot(
            gait.neutral[static_cast<unsigned long>(m_swing)] - gait.displacement - gait.stairs->start, gait.axis);
        bool fast = (gait.distance * std::abs(gait.advance) > 2 * float(Step::seconds))
            && (gait.stride <= .55f * (hip.y - ankleHeight));
        if (fast || previousDouble) {
            chooseTread(gait, fast, along, travel);
        } else {
            float edge = std::round((along + gait.advance * travel) / gait.depth) * gait.depth;
            travel     = (edge - along) / gait.advance;
        }
    }
}

void Biped::launchShoe(const Gait& gait)
{
    if (gait.launching) {
        bool previousDouble = m_stairLead > 0;
        m_stairLead         = 0;
        m_launch            = m_anchors[static_cast<unsigned long>(m_swing)];
        m_launchYaw         = m_heading[static_cast<unsigned long>(m_swing)];
        if (gait.moving) {
            float travel = gait.starting ? gait.stride * (.5f + .5f * gait.sideways) : gait.stride;
            if (gait.starting && (gait.lead < 0))
                travel *= .5f;
            // Align the body with a riser at touchdown. Correct fractional
            // tick drift each step so even long flights never skip a tread.
            if (gait.approaching && (gait.entry + gait.distance <= travel + .25f * gait.stride))
                travel = gait.entry + gait.distance;
            snapTravel(gait, previousDouble, travel);
            // Plan touchdown on a tick boundary at the current walking speed.
            m_stride = std::max(1.f, std::round(travel / gait.distance)) * gait.distance;
        }
    }
}

void Biped::limitReach(const Gait& gait, bool levelStep)
{
    if (levelStep) {
        // Intersect the hip's path with the planted leg's reach circle.
        // Bring touchdown forward if a direction change would pull it too far.
        int support      = 1 - m_swing;
        glm::vec3 offset = gait.neutral[static_cast<unsigned long>(support)] - gait.displacement
            - m_anchors[static_cast<unsigned long>(support)];
        float along     = glm::dot(offset, gait.direction);
        float radius    = .4f * (hip.y - ankleHeight);
        float available = std::sqrt(std::max(0.f, radius * radius - glm::dot(offset, offset) + along * along)) - along;
        // Land the trailing foot before the supporting ankle crosses the body centre.
        if (gait.lead < 0) {
            float inward = glm::dot(offset, gait.right) * std::copysign(1.f, gait.lateral);
            available    = std::min(available, (hip.x - inward) / gait.sideways);
        }
        m_stride = std::min(m_stride, std::max(gait.distance, available) / (1 - m_progress));
    }
}

void Biped::advanceSwing(const Gait& gait, bool levelStep)
{
    if (gait.launching) {
        float lift = clearance * (1 - .45f * gait.sideways);
        m_lift     = gait.moving ? lift * std::min(1.f, 2 * m_stride / gait.stride) : .03f;
    }
    float increment = gait.moving ? gait.distance / m_stride : .1f;
    if (levelStep) {
        // A late change of course must not collapse an airborne step into one tick.
        float maxProgress = std::max(.16f, gait.distance / (stepLength / 3));
        increment         = std::clamp(increment, 0.f, maxProgress);
        increment         = std::max(increment, gait.turn / 36.f);
    }
    m_progress = std::min(1.f, m_progress + increment);
    if (m_progress > .99999f)
        m_progress = 1;
}

glm::vec3 Biped::landingPoint(const Gait& gait)
{
    // A lateral lead foot opens the stance. Its partner steps up to the hip.
    float ahead      = .5f * gait.stride * (gait.climbing ? 1.f : 1 + gait.lead);
    float travelLeft = (1 - m_progress) * m_stride;
    if (gait.approaching) {
        // The last deck stride lands on the first tread. Earlier footfalls
        // stay on the landing even when the next riser is within reach.
        float gap = gait.entry - travelLeft;
        ahead = gap <= .5f * gait.distance ? .5f * gait.depth / std::abs(gait.advance) : std::min(ahead, gap - .005f);
    }
    if (gait.climbing && (m_stairLead > 0))
        ahead = m_stairLead;
    if (gait.climbing && (gait.remaining <= travelLeft + .5f * gait.distance))
        ahead = .5f * stepLength;
    if (gait.running) {
        // Carry the swing trajectory with the hips until touchdown.
        ahead = .42f * stepLength * (1 + gait.lead);
        m_launch += gait.displacement;
        travelLeft = 0;
    }
    glm::vec3 landing = gait.neutral[static_cast<unsigned long>(m_swing)] + gait.direction * (ahead + travelLeft);
    landing           = contact(gait, landing);

    return landing;
}

void Biped::recoverSupport(const Gait& gait)
{
    glm::vec3& support = m_anchors[static_cast<unsigned long>(1 - m_swing)];
    if (gait.running) {
        // Recover the heel under the hip once the leg reaches toe-off.
        // The leading leg swings relative to the moving pelvis during flight.
        glm::vec3 trailing = gait.neutral[static_cast<unsigned long>(1 - m_swing)] - support;
        trailing.y         = 0;
        float reach        = .38f * (hip.y - ankleHeight);
        float excess       = glm::length(trailing) - reach;
        if (excess > 0) {
            support += glm::normalize(trailing) * excess;
            support.y = std::min(1.6f * clearance, support.y + .4f * excess);
        }
    } else if (m_run > 0) {
        // A stop or slowdown can interrupt flight with both shoes raised.
        support.y = std::max(contact(gait, support).y, support.y - .04f);
    } else {
        // Stationary stance leaves the support foot unchanged.
    }
}

void Biped::constrainSwing(const Gait& gait, float rise, glm::vec3 landing, glm::vec3& foot, glm::vec3 before)
{
    // A two-tread stride carries the free shoe over four risers. Spread
    // that rise across the swing so the knee clears each edge in turn.
    float verticalSpan = m_stairLead > 0 ? .7f : .42f;
    if (rise > .001f) {
        foot.y = std::lerp(m_launch.y, landing.y, glm::smoothstep(0.f, verticalSpan, m_progress));
    } else if (rise < -.001f) {
        foot.y = std::lerp(m_launch.y, landing.y, glm::smoothstep(1 - verticalSpan, 1.f, m_progress));
    } else {
        // Level strides keep the base interpolated height.
    }
    foot.y += (gait.running ? 1.65f : 1.f) * m_lift * std::sin(glm::pi<float>() * m_progress);
    // During steering constrain only the free shoe. Leave the stance foot fixed.
    glm::vec3 outward = static_cast<bool>(m_swing) ? gait.right : -gait.right;
    float separation  = glm::dot(foot - m_anchors[static_cast<unsigned long>(1 - m_swing)], outward);
    foot += outward * std::max(0.f, 1.8f * hip.x - separation);
    // Bound horizontal swing speed when the landing target moves abruptly.
    // Stair contacts must still hit the selected tread exactly.
    if (gait.moving && !static_cast<bool>(gait.stairs)) {
        glm::vec3 change = foot - before;
        change.y         = 0;
        float length     = glm::length(change);
        float limit      = std::max(2.65f * gait.distance, 4.5f * float(Step::seconds));
        if (length > limit)
            foot -= change * (1 - limit / length);
    }
}

void Biped::finishSwing(const Gait& gait, glm::vec3& foot, glm::vec3 landing)
{
    if (orion::exactEqual(m_progress, 1)) {
        foot.y     = landing.y;
        footfall   = foot + glm::vec3(0, gait.floor, 0);
        m_swing    = 1 - m_swing;
        m_progress = 0;
        if (!gait.moving
            && (glm::distance(m_anchors[static_cast<unsigned long>(m_swing)],
                    contact(gait, gait.neutral[static_cast<unsigned long>(m_swing)]))
                < .001f)
            && (std::abs(std::remainder(gait.yaw - m_heading[static_cast<unsigned long>(m_swing)], 360.f)) < .01f))
            m_stopping = false;
    }
}

void Biped::stepFeet(Gait gait)
{
    footfall.reset();
    alignFloor(gait);

    initialiseShoes(gait);
    // Advance footfalls with body rotation as well as translation. A shoe
    // should be released before the hip turns too far over the planted ankle.
    gait.turn      = std::abs(std::remainder(gait.yaw - m_previousYaw, 360.f));
    m_previousYaw  = gait.yaw;
    gait.distance  = glm::length(gait.displacement);
    gait.moving    = gait.distance > .00001f;
    gait.direction = gait.moving ? gait.displacement / gait.distance : glm::vec3(0);
    gait.lateral   = std::clamp(glm::dot(gait.direction, gait.right), -1.f, 1.f);
    gait.sideways  = std::abs(gait.lateral);
    gait.starting  = gait.moving && (m_stopping || (glm::dot(gait.direction, m_direction) < .5f));
    if (!beginMotion(gait))
        return;
    planApproach(gait);
    planStride(gait);
    launchShoe(gait);
    // The landing is still level ground. A run can leave the supporting
    // ankle behind the hips, so shorten the approach before the first riser.
    bool levelStep = gait.moving && !gait.running && !gait.climbing;
    limitReach(gait, levelStep);
    advanceSwing(gait, levelStep);
    glm::vec3 landing = landingPoint(gait);
    // Lift before clearing the riser going up and lower only after
    // passing its edge going down.
    float rise       = gait.running ? 0.f : landing.y - m_launch.y;
    float blend      = glm::smoothstep(rise > .001f ? .25f : 0.f, rise < -.001f ? .75f : 1.f, m_progress);
    glm::vec3& foot  = m_anchors[static_cast<unsigned long>(m_swing)];
    glm::vec3 before = foot;
    foot             = glm::mix(m_launch, landing, blend);
    recoverSupport(gait);
    m_heading[static_cast<unsigned long>(m_swing)]
        = m_launchYaw + blend * std::remainder(gait.yaw - m_launchYaw, 360.f);
    constrainSwing(gait, rise, landing, foot, before);
    finishSwing(gait, foot, landing);
}

void Biped::swingArms(int i, const std::array<glm::vec3, 2>& targets, World& world)
{
    float side  = static_cast<bool>(i) ? 1.f : -1.f;
    float swing = std::clamp(
        (targets[static_cast<unsigned long>(i)].z - targets[static_cast<unsigned long>(1 - i)].z) / stepLength, -1.f,
        1.f);
    float spread = std::clamp((targets[1].x - targets[0].x) / (2 * sideStep), 0.f, 1.f);
    float bend   = 10 + 12 * std::max(0.f, swing) + 8 * spread;
    bend         = std::lerp(bend, 74.f + 10 * swing, m_run);
    float pump   = std::lerp(swingAngle * swing - 5, 32.f * swing - 15, m_run);
    world.at(arms[static_cast<unsigned long>(i)]).transform
        = { shoulder * glm::vec3(side, 1, 1), { pump, 0, side * (armSpread + 7 * spread) } };
    world.at(elbows[static_cast<unsigned long>(i)]).transform = { { 0, -upperArm, 0 }, { bend, 0, 0 } };
}

float Biped::fitPelvis(const glm::mat3& basis, const std::array<glm::vec3, 2>& neutral,
    std::array<glm::vec3, 2>& targets, const StairFlight* stairs, float distance)
{
    // Lower the pelvis just enough to keep both ankle targets within reach.
    float leg    = hip.y - ankleHeight;
    float pelvis = leg;
    for (int i = 0; i < 2; ++i) {
        targets[static_cast<unsigned long>(i)] = glm::transpose(basis)
            * (m_anchors[static_cast<unsigned long>(i)] - neutral[static_cast<unsigned long>(i)]);
        float reach = std::hypot(targets[static_cast<unsigned long>(i)].x, targets[static_cast<unsigned long>(i)].z);
        pelvis      = std::min(
            pelvis, targets[static_cast<unsigned long>(i)].y + std::sqrt(std::max(0.f, leg * leg - reach * reach)));
    }
    // Absorb tread height changes with bent knees. Allow immediate lowering
    // for leg reach, but avoid straightening fully between successive risers.
    float recovery = static_cast<bool>(stairs) && (distance > 0) ? .0015f : .009f;
    m_drop         = std::max(leg - pelvis, m_drop - recovery);
    if (m_running)
        m_drop = std::max(m_drop, .055f + .014f * std::sin(glm::two_pi<float>() * m_progress));
    pelvis = leg - m_drop;

    return pelvis;
}

std::array<glm::vec3, 2> Biped::neutralFeet(World& world, const glm::mat3& basis, const Transform& root)
{
    std::array<glm::vec3, 2> neutral;
    for (int i = 0; i < 2; ++i) {
        glm::vec3 pivot = hip * glm::vec3(static_cast<bool>(i) ? 1.f : -1.f, 1, 1);

        world.at(legs[static_cast<unsigned long>(i)]).transform.position = pivot;
        neutral[static_cast<unsigned long>(i)]                           = root.position + basis * pivot;
        neutral[static_cast<unsigned long>(i)].y                         = 0;
    }

    return neutral;
}

void Biped::pose(World& world, const Transform& eye, float height, glm::vec3 displacement, const StairFlight* stairs)
{
    displacement.y = 0;
    float distance = glm::length(displacement);
    if (!static_cast<bool>(feet[0])) {
        pose(world, eye, height, distance);
        return;
    }
    Transform& root = world.at(body).transform;
    root.position   = eye.position - glm::vec3(0, height, 0);
    root.rotation   = { 0, eye.rotation.y, 0 };
    glm::mat3 basis(root.matrix());
    std::array<glm::vec3, 2> neutral = neutralFeet(world, basis, root);
    bool ascending                   = root.position.y > m_floor;
    stepFeet({ neutral, displacement, basis[0], eye.rotation.y, root.position.y, stairs });

    std::array<glm::vec3, 2> targets;
    float leg    = hip.y - ankleHeight;
    float pelvis = fitPelvis(basis, neutral, targets, stairs, distance);
    root.position.y -= m_drop;
    bool bounding = m_stairLead > 0;
    float effort  = m_running ? 1.f : .8f * float(bounding);
    m_run += std::clamp(effort - m_run, -.1f, .1f);
    // Pitch the torso about the hips, cancelling the tilt at each thigh
    // so the solved shoe contacts stay fixed in world space.
    root.rotation.x = -9 * m_run;
    glm::mat3 tilted(root.matrix());
    glm::vec3 centre(0, hip.y, hip.z);
    root.position += (basis - tilted) * centre;
    glm::mat3 untilt = glm::transpose(tilted) * basis;
    for (int i = 0; i < 2; ++i) {
        glm::vec3 target = targets[static_cast<unsigned long>(i)];
        target.y -= pelvis;
        placeLeg({ world.at(legs[static_cast<unsigned long>(i)]).transform,
                     world.at(knees[static_cast<unsigned long>(i)]).transform,
                     world.at(feet[static_cast<unsigned long>(i)]).transform },
            target, thigh, leg - thigh, m_heading[static_cast<unsigned long>(i)] - root.rotation.y);
        if (bounding && ascending && (i == m_swing)) {
            // Lift the heel behind the body and flatten the shoe before contact.
            float heel = glm::smoothstep(.12f, .35f, m_progress) * (1 - glm::smoothstep(.35f, .65f, m_progress));
            world.at(feet[static_cast<unsigned long>(i)]).transform.rotation.x -= 48 * heel;
        }
        if (m_run > 0) {
            Transform& upper = world.at(legs[static_cast<unsigned long>(i)]).transform;
            upper.rotation   = jointAngles(untilt * glm::mat3(upper.matrix()));
        }
        swingArms(i, targets, world);
    }
}
}
