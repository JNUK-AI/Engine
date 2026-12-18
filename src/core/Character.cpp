#include <algorithm>
#include <cmath>
#include <engine/Character.h>
#include <engine/Navigation.h>
#include <glm/gtc/constants.hpp>
#include <stdexcept>

namespace Engine {
glm::vec3 WalkingMotion::displacement(Transform& pose, const Step& tick) const
{
    pose.rotation.x = std::clamp(pose.rotation.x + tick.controls.look.y, -pitchLimit, pitchLimit);
    pose.rotation.y = std::remainder(pose.rotation.y - tick.controls.look.x, 360.f);
    float yaw = glm::radians(pose.rotation.y);
    float stride = float(tick.seconds) * (tick.controls.fast ? fastSpeed : speed);
    return stride * glm::vec3(tick.input.x * std::cos(yaw) + tick.input.z * std::sin(yaw), 0, tick.input.z * std::cos(yaw) - tick.input.x * std::sin(yaw));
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

bool FollowCamera::following() const { return m_following; }

float FollowCamera::turn(float degrees, float rate)
{
    if (!m_following || rate <= 0) {
        m_turn = 0;
        return degrees;
    }
    float limit = rate * float(Step::seconds);
    float sample = std::clamp(degrees, -limit, limit);
    if (m_turn * sample < 0)
        m_turn = 0;
    float retained = turnHalfLife > 0 ? std::exp2(-float(Step::seconds) / turnHalfLife) : 0;
    m_turn = std::lerp(sample, std::clamp(m_turn, -limit, limit), retained);
    if (sample == 0 && std::abs(m_turn) < .005f)
        m_turn = 0;
    return m_turn;
}

glm::vec3 FollowCamera::backward(const Transform& eye)
{
    float yaw = glm::radians(eye.rotation.y);
    return { std::sin(yaw), 0, std::cos(yaw) };
}

float FollowCamera::stairReach(const Transform& eye, const StairFlight& stairs, float height, float reach, float minimumPitch) const
{
    glm::vec3 floor = eye.position - glm::vec3(0, height, 0);
    if (!stairs.supports(floor, reach))
        return reach;
    glm::vec3 low = stairs.start, high = stairs.end;
    if (low.y > high.y)
        std::swap(low, high);
    glm::vec3 uphill = high - low;
    uphill.y = 0;
    float run = glm::length(uphill);
    uphill /= run;
    float grade = (high.y - low.y) / run;
    float slope = grade * glm::dot(backward(eye), uphill);
    if (slope <= 0)
        return reach;

    // Intersect the boom with a plane above the highest tread edges.
    // The horizontal part of a lower landing adds clearance before the rise.
    float pitch = glm::radians(std::clamp(eye.rotation.x - downwardBias, minimumPitch, maximumPitch));
    float closing = slope * std::cos(pitch) + std::sin(pitch);
    if (closing <= 0)
        return reach;
    float along = glm::dot(floor - low, uphill);
    float clearance = .3f + .5f * (high.y - low.y) / stairs.treadCount();
    float gap = height - targetDrop - clearance + grade * std::max(0.f, -along);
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
    if (!m_following || reach < minimumReach)
        return false;
    m_eye = eye;
    m_offset = true;
    eye.rotation.x = angle;
    eye.position += backward(eye) * (reach * std::cos(pitch));
    eye.position.y += std::min(headroom, -targetDrop - reach * std::sin(pitch));
    return true;
}

void Biped::create(World& world, const std::array<Surface, 3>& parts)
{
    if (body)
        throw std::logic_error("Biped already created");
    auto add = [&](const Surface& part) {
        Id id = world.create(part.key);
        world.at(id).surface = part;
        if (body)
            world.reparent(id, body);
        return id;
    };
    body = add(parts[0]);
    arms = { add(parts[1]), add(parts[1]) };
    legs = { add(parts[2]), add(parts[2]) };
}

void Biped::pose(World& world, const Transform& eye, float height, float distance)
{
    if (feet[0]) {
        pose(world, eye, height, -distance * FollowCamera::backward(eye));
        return;
    }
    phase = std::remainder(phase + distance * cadence, glm::two_pi<float>());
    float swing = distance > 0 ? swingAngle * std::sin(phase) : 0;
    Transform& root = world.at(body).transform;
    root.position = eye.position - glm::vec3(0, height, 0);
    root.rotation.y = eye.rotation.y;
    for (int i = 0; i < 2; ++i) {
        float side = i ? 1.f : -1.f;
        glm::vec3 mirror(side, 1, 1);
        world.at(arms[i]).transform = { shoulder * mirror, { side * swing, 0, side * armSpread } };
        world.at(legs[i]).transform = { hip * mirror, { -side * swing, 0, 0 } };
    }
}

void Biped::articulate(World& world, const std::array<Surface, 3>& parts)
{
    if (!body || feet[0])
        throw std::logic_error("Articulation requires an existing rigid figure");
    if (!(upperArm > 0 && thigh > 0 && ankleHeight > 0 && hip.y > thigh + ankleHeight && stepLength > 0 && sideStep > 0))
        throw std::invalid_argument("Invalid biped dimensions");
    if (parts[2].mesh) {
        for (const Vertex& vertex : *parts[2].mesh) {
            glm::vec3 p = vertex.position;
            m_shoeBounds = glm::max(m_shoeBounds, glm::vec3(std::abs(p.x), -p.z, p.z));
        }
    }
    auto joint = [&](Id parent, const Surface& surface) {
        Id id = world.create(surface.key);
        world.at(id).surface = surface;
        world.reparent(id, parent);
        return id;
    };
    for (int i = 0; i < 2; ++i) {
        elbows[i] = joint(arms[i], parts[0]);
        knees[i] = joint(legs[i], parts[1]);
        feet[i] = joint(knees[i], parts[2]);
    }
}

void Biped::resetStride()
{
    footfall.reset();
    m_initialized = false;
    m_stopping = false;
    m_progress = 0;
    m_direction = { };
}

namespace {
    /// @brief Aim a two-segment leg at a foot contact.
    /// @details Roll into the target plane, bend the knee forward and counter-rotate
    /// the ankle using the engine's ZYX Euler convention to keep the sole horizontal.
    /// @param upper Thigh pose relative to the pelvis with hip position already set.
    /// @param lower Shin pose relative to the knee.
    /// @param shoe Shoe pose relative to the ankle.
    /// @param offset Hip-to-ankle vector in body metres.
    /// @param a Thigh length in metres.
    /// @param b Shin length in metres.
    /// @param yaw Shoe heading relative to the body in degrees.
    void placeLeg(Transform& upper, Transform& lower, Transform& shoe, glm::vec3 offset, float a, float b, float yaw)
    {
        float roll = std::atan2(offset.x, -offset.y);
        float pitch = std::atan2(-offset.z, std::hypot(offset.x, offset.y));
        float reach = glm::length(offset);
        float knee = std::acos(std::clamp((reach * reach - a * a - b * b) / (2 * a * b), -1.f, 1.f));
        pitch += std::atan2(b * std::sin(knee), a + b * std::cos(knee));
        upper.rotation = glm::degrees(glm::vec3(pitch, 0, roll));
        lower = { { 0, -a, 0 }, { -glm::degrees(knee), 0, 0 } };
        glm::mat3 inverse = glm::transpose(glm::mat3(upper.matrix()) * glm::mat3(lower.matrix()));
        Transform heading;
        heading.rotation.y = yaw;
        inverse *= glm::mat3(heading.matrix());
        shoe = { { 0, -b, 0 }, glm::degrees(glm::vec3(std::atan2(inverse[1].z, inverse[2].z), std::asin(std::clamp(-inverse[0].z, -1.f, 1.f)), std::atan2(inverse[0].y, inverse[0].x))) };
    }

    /// @brief Fit an ankle to a tread or an adjacent landing.
    /// @details Keep the shoe clear of the next riser even when facing downhill.
    /// @param flight Supporting stair geometry.
    /// @param axis Horizontal unit direction from start to end.
    /// @param depth Horizontal tread depth in metres.
    /// @param point Proposed contact in world XZ coordinates.
    /// @param right Unit direction to the walker's right.
    /// @param bounds Shoe half-width, toe and heel distances in metres.
    /// @return Adjusted world position at sole level in metres.
    glm::vec3 stairContact(const StairFlight& flight, glm::vec3 axis, float depth, glm::vec3 point, glm::vec3 right, glm::vec3 bounds)
    {
        float length = depth * flight.treadCount();
        float along = glm::dot(point - flight.start, axis);
        float centre = (std::floor(along / depth) + .5f) * depth;
        point.y = flight.height(std::clamp(centre / length, 0.f, 1.f));
        // Leave any overhang on the downhill side of a narrow tread.
        // The bottom landing also needs clearance from the first riser.
        glm::vec3 uphill = flight.end.y > flight.start.y ? axis : -axis;
        float facing = glm::dot(uphill, glm::vec3(right.z, 0, -right.x));
        float reach = std::abs(glm::dot(uphill, right)) * bounds.x
            + std::abs(facing) * (facing > 0 ? bounds.y : bounds.z) + .005f;
        if (along >= 0 && along < length) {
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

void Biped::stepFeet(const std::array<glm::vec3, 2>& neutral, glm::vec3 displacement, glm::vec3 right, float yaw, float floor, const StairFlight* stairs)
{
    footfall.reset();
    glm::vec3 axis(0);
    float depth = 0;
    int count = stairs ? stairs->treadCount() : 0;
    if (count) {
        axis = stairs->end - stairs->start;
        axis.y = 0;
        depth = glm::length(axis) / count;
        if (depth > 0)
            axis = glm::normalize(axis);
    }
    // Anchors are relative to the moving walking plane. On stairs their
    // world elevations must remain fixed as that plane rises or falls.
    if (depth > 0 && m_initialized) {
        for (glm::vec3& anchor : m_anchors)
            anchor.y += m_floor - floor;
        m_launch.y += m_floor - floor;
    }
    m_floor = floor;
    auto contact = [&](glm::vec3 point) {
        if (depth > 0) {
            point = stairContact(*stairs, axis, depth, point, right, m_shoeBounds);
            point.y -= floor;
        }
        return point;
    };
    if (!m_initialized) {
        m_previousYaw = yaw;
        for (int i = 0; i < 2; ++i)
            m_anchors[i] = contact(neutral[i] - displacement);
        m_heading.fill(yaw);
        m_initialized = true;
    }
    // Advance footfalls with body rotation as well as translation. A shoe
    // should be released before the hip turns too far over the planted ankle.
    float turn = std::abs(std::remainder(yaw - m_previousYaw, 360.f));
    m_previousYaw = yaw;
    float distance = glm::length(displacement);
    bool moving = distance > .00001f;
    glm::vec3 direction = moving ? displacement / distance : glm::vec3(0);
    float lateral = std::clamp(glm::dot(direction, right), -1.f, 1.f);
    float sideways = std::abs(lateral);
    bool starting = moving && (m_stopping || glm::dot(direction, m_direction) < .5f);
    if (!moving && !m_stopping && glm::length(m_direction) == 0) {
        // Let small look adjustments turn the hips over planted shoes.
        // Start a pivot with the foot on the inside of the turn, then use
        // the same alternating short steps that settle a walking stride.
        float pivot = std::remainder(yaw - m_heading[0], 360.f);
        if (std::abs(pivot) < 8.f)
            return;
        m_swing = pivot > 0 ? 0 : 1;
    }
    if (starting || (!moving && !m_stopping)) {
        // Finish an airborne step before switching support on a reversal.
        if (starting && m_progress == 0)
            m_swing = lateral > 0 ? 1 : 0;
        m_progress = 0;
    }
    m_stopping = !moving;
    m_direction = direction;
    float stride = std::lerp(stepLength, sideStep, sideways);
    float advance = glm::dot(direction, axis);
    // A nearby flight supplies shoe clearance on both landings. Only use
    // tread spacing between the two edges, rounded to the nearest tick.
    bool aligned = depth > 0 && std::abs(advance) > .5f;
    float entry = 0, remaining = 0;
    if (aligned) {
        glm::vec3 exit = advance > 0 ? stairs->end : stairs->start;
        remaining = glm::dot(exit - (neutral[0] + neutral[1]) * .5f, axis) / advance;
        entry = remaining - count * depth / std::abs(advance);
    }
    bool approaching = aligned && entry > -.5f * distance;
    bool climbing = aligned && !approaching && remaining > -.5f * distance;
    if (climbing)
        stride = depth / std::abs(advance);
    constexpr float turnPerStep = 36;
    if (m_progress == 0)
        m_turnStride = turn > 0 ? distance * turnPerStep / turn : stepLength;
    if (!climbing && !approaching && moving)
        stride = std::min(stride, m_turnStride);
    float lead = (m_swing ? 1.f : -1.f) * lateral;
    bool launching = m_progress == 0;
    if (launching) {
        m_launch = m_anchors[m_swing];
        m_launchYaw = m_heading[m_swing];
        if (moving) {
            float travel = starting ? stride * (.5f + .5f * sideways) : stride;
            if (starting && lead < 0)
                travel *= .5f;
            // Align the body with a riser at touchdown. Correct fractional
            // tick drift each step so even long flights never skip a tread.
            if (approaching && entry + distance <= travel + .25f * stride)
                travel = entry + distance;
            if (climbing) {
                float along = glm::dot(neutral[m_swing] - displacement - stairs->start, axis);
                float edge = std::round((along + advance * travel) / depth) * depth;
                travel = (edge - along) / advance;
            }
            // Plan touchdown on a tick boundary at the current walking speed.
            m_stride = std::max(1.f, std::round(travel / distance)) * distance;
        }
    }
    bool levelStep = moving && !climbing && !approaching;
    if (levelStep) {
        // Intersect the hip's path with the planted leg's reach circle.
        // Bring touchdown forward if a direction change would pull it too far.
        int support = 1 - m_swing;
        glm::vec3 offset = neutral[support] - displacement - m_anchors[support];
        float along = glm::dot(offset, direction);
        float radius = .4f * (hip.y - ankleHeight);
        float available = std::sqrt(std::max(0.f, radius * radius - glm::dot(offset, offset) + along * along)) - along;
        // Land the trailing foot before the supporting ankle crosses the body centre.
        if (lead < 0) {
            float inward = glm::dot(offset, right) * std::copysign(1.f, lateral);
            available = std::min(available, (hip.x - inward) / sideways);
        }
        m_stride = std::min(m_stride, std::max(distance, available) / (1 - m_progress));
    }
    if (launching) {
        float lift = clearance * (1 - .45f * sideways);
        m_lift = moving ? lift * std::min(1.f, 2 * m_stride / stride) : .03f;
    }
    float increment = moving ? distance / m_stride : .1f;
    if (levelStep) {
        // A late change of course must not collapse an airborne step into one tick.
        float maxProgress = std::max(.16f, distance / (stepLength / 3));
        increment = std::clamp(increment, 0.f, maxProgress);
        increment = std::max(increment, turn / turnPerStep);
    }
    m_progress = std::min(1.f, m_progress + increment);
    if (m_progress > .99999f)
        m_progress = 1;
    // A lateral lead foot opens the stance. Its partner steps up to the hip.
    float ahead = .5f * stride * (climbing ? 1.f : 1 + lead);
    float travelLeft = (1 - m_progress) * m_stride;
    if (approaching) {
        // The last deck stride lands on the first tread. Earlier footfalls
        // stay on the landing even when the next riser is within reach.
        float gap = entry - travelLeft;
        ahead = gap <= .5f * distance ? .5f * depth / std::abs(advance) : std::min(ahead, gap - .005f);
    }
    if (climbing && remaining <= travelLeft + .5f * distance)
        ahead = .5f * stepLength;
    glm::vec3 landing = neutral[m_swing] + direction * (ahead + travelLeft);
    landing = contact(landing);
    // Lift before clearing the riser going up and lower only after
    // passing its edge going down.
    float rise = landing.y - m_launch.y;
    float blend = glm::smoothstep(rise > .001f ? .25f : 0.f, rise < -.001f ? .75f : 1.f, m_progress);
    glm::vec3& foot = m_anchors[m_swing];
    glm::vec3 before = foot;
    foot = glm::mix(m_launch, landing, blend);
    m_heading[m_swing] = m_launchYaw + blend * std::remainder(yaw - m_launchYaw, 360.f);
    if (rise > .001f)
        foot.y = std::lerp(m_launch.y, landing.y, glm::smoothstep(0.f, .42f, m_progress));
    else if (rise < -.001f)
        foot.y = std::lerp(m_launch.y, landing.y, glm::smoothstep(.58f, 1.f, m_progress));
    foot.y += m_lift * std::sin(glm::pi<float>() * m_progress);
    // During steering constrain only the free shoe. Leave the stance foot fixed.
    glm::vec3 outward = m_swing ? right : -right;
    float separation = glm::dot(foot - m_anchors[1 - m_swing], outward);
    foot += outward * std::max(0.f, 1.8f * hip.x - separation);
    // Bound horizontal swing speed when the landing target moves abruptly.
    // Stair contacts must still hit the selected tread exactly.
    if (moving && !stairs) {
        glm::vec3 change = foot - before;
        change.y = 0;
        float length = glm::length(change);
        float limit = std::max(2.65f * distance, 4.5f * float(Step::seconds));
        if (length > limit)
            foot -= change * (1 - limit / length);
    }
    if (m_progress == 1) {
        foot.y = landing.y;
        footfall = foot + glm::vec3(0, floor, 0);
        m_swing = 1 - m_swing;
        m_progress = 0;
        if (!moving && glm::distance(m_anchors[m_swing], contact(neutral[m_swing])) < .001f
            && std::abs(std::remainder(yaw - m_heading[m_swing], 360.f)) < .01f)
            m_stopping = false;
    }
}

void Biped::pose(World& world, const Transform& eye, float height, glm::vec3 displacement, const StairFlight* stairs)
{
    displacement.y = 0;
    float distance = glm::length(displacement);
    if (!feet[0]) {
        pose(world, eye, height, distance);
        return;
    }
    Transform& root = world.at(body).transform;
    root.position = eye.position - glm::vec3(0, height, 0);
    root.rotation.y = eye.rotation.y;
    glm::mat3 basis(root.matrix());
    std::array<glm::vec3, 2> neutral;
    for (int i = 0; i < 2; ++i) {
        glm::vec3 pivot = hip * glm::vec3(i ? 1.f : -1.f, 1, 1);
        world.at(legs[i]).transform.position = pivot;
        neutral[i] = root.position + basis * pivot;
        neutral[i].y = 0;
    }
    stepFeet(neutral, displacement, basis[0], eye.rotation.y, root.position.y, stairs);

    // Lower the pelvis just enough to keep both ankle targets within reach.
    float leg = hip.y - ankleHeight;
    float pelvis = leg;
    std::array<glm::vec3, 2> targets;
    for (int i = 0; i < 2; ++i) {
        targets[i] = glm::transpose(basis) * (m_anchors[i] - neutral[i]);
        float reach = std::hypot(targets[i].x, targets[i].z);
        pelvis = std::min(pelvis, targets[i].y + std::sqrt(std::max(0.f, leg * leg - reach * reach)));
    }
    root.position.y += pelvis - leg;
    for (int i = 0; i < 2; ++i) {
        glm::vec3 target = targets[i];
        target.y -= pelvis;
        placeLeg(world.at(legs[i]).transform, world.at(knees[i]).transform, world.at(feet[i]).transform, target, thigh, leg - thigh, m_heading[i] - root.rotation.y);
        float side = i ? 1.f : -1.f;
        float swing = std::clamp((targets[i].z - targets[1 - i].z) / stepLength, -1.f, 1.f);
        float spread = std::clamp((targets[1].x - targets[0].x) / (2 * sideStep), 0.f, 1.f);
        float bend = 10 + 12 * std::max(0.f, swing) + 8 * spread;
        world.at(arms[i]).transform = { shoulder * glm::vec3(side, 1, 1), { swingAngle * swing - 5, 0, side * (armSpread + 7 * spread) } };
        world.at(elbows[i]).transform = { { 0, -upperArm, 0 }, { bend, 0, 0 } };
    }
}
}
