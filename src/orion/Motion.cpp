#define GLM_ENABLE_EXPERIMENTAL
#include <algorithm>
#include <cmath>
#include <glm/gtx/euler_angles.hpp>
#include <orion/Motion.h>
#include <orion/Simulation.h>
#include <stdexcept>

namespace orion {
void Sequence::advance()
{
    ++m_ticks;
}
void Sequence::reset()
{
    m_ticks = 0;
}
float Sequence::seconds() const
{
    return float(double(m_ticks) * Step::seconds);
}
bool Sequence::crossed(float cue) const
{
    return static_cast<bool>(m_ticks) && (float(double(m_ticks - 1) * Step::seconds) < cue) && (cue <= seconds());
}
float Sequence::ramp(float start, float end) const
{
    return glm::smoothstep(start, end, seconds());
}

/// @brief Convert a rotation matrix to engine angles.
/// @details Transform composes rotations in ZYX order.
/// @param matrix Orthonormal rotation basis.
/// @return XYZ angles in degrees.
static glm::vec3 angles(const glm::mat4& matrix)
{
    glm::vec3 result;
    glm::extractEulerAngleZYX(matrix, result.z, result.y, result.x);
    return glm::degrees(result);
}

void FlightSample::climb(float time, float start, float end, float metres)
{
    if (!(end > start))
        throw std::invalid_argument("Invalid climb interval");
    float u = std::clamp((time - start) / (end - start), 0.f, 1.f);
    position.y += metres * glm::smoothstep(0.f, 1.f, u);
    velocity.y += metres * 6 * u * (1 - u) / (end - start);
}

Transform FlightSample::pose() const
{
    return { position, angles(glm::yawPitchRoll(glm::radians(heading), glm::radians(pitch), glm::radians(bank))) };
}

/// @brief Validate flight leg.
/// @details Check durations and finite flight parameters before integration.
/// @param leg Input leg.
/// @param length Input length.
static void validateFlightLeg(const FlightLeg& leg, float length)
{
    if (!((leg.duration > 0) && (leg.speed >= 0) && (leg.ease >= 0)) || !std::isfinite(length)
        || !std::isfinite(leg.turn) || !std::isfinite(leg.bank) || !std::isfinite(leg.shift)
        || !std::isfinite(leg.ease))
        throw std::invalid_argument("Invalid flight leg");
}

FlightSample sampleFlight(glm::vec3 origin, std::span<const FlightLeg> legs, float seconds)
{
    FlightSample sample { origin };
    float speed = 0;
    for (const FlightLeg& leg : legs) {
        float length = (speed + leg.speed) * .5f * leg.duration;
        validateFlightLeg(leg, length);
        if ((static_cast<bool>(leg.turn) && ((!orion::exactEqual(speed, leg.speed)) || static_cast<bool>(leg.shift)))
            || (static_cast<bool>(leg.shift) && !((leg.distance > 0) && (leg.distance <= length))))
            throw std::invalid_argument("Invalid flight leg");
        float t   = std::clamp(seconds, 0.f, leg.duration);
        float u   = t / leg.duration;
        float yaw = glm::radians(sample.heading);
        glm::vec3 right(std::cos(yaw), 0, -std::sin(yaw));
        glm::vec3 forward(right.z, 0, -right.x);
        sample.bank = leg.bank;
        if (leg.ease > 0)
            sample.bank *= glm::smoothstep(0.f, leg.ease, std::min(t, leg.duration - t));
        if (static_cast<bool>(leg.turn)) {
            float sweep  = glm::radians(leg.turn);
            float angle  = sweep * u;
            float radius = length / sweep;
            sample.position += radius * (forward * std::sin(angle) + right * (std::cos(angle) - 1));
            sample.velocity = speed * (forward * std::cos(angle) - right * std::sin(angle));
            sample.heading += u * leg.turn;
        } else {
            float current = glm::mix(speed, leg.speed, u);
            float travel  = .5f * (speed + current) * t;
            sample.position += forward * travel;
            float slope = 0;
            if (static_cast<bool>(leg.shift)) {
                float fraction = std::min(1.f, travel / leg.distance);
                sample.position += right * leg.shift * glm::smoothstep(0.f, 1.f, fraction);
                slope = 6 * fraction * (1 - fraction) * leg.shift / leg.distance;
            }
            sample.velocity = current * (forward + slope * right);
            sample.heading -= glm::degrees(std::atan(slope));
        }
        if (seconds <= leg.duration)
            break;
        seconds -= leg.duration;
        speed = leg.speed;
    }
    return sample;
}

bool TrackingShot::apply(Entity& camera, const FlightSample& subject) const
{
    glm::mat3 basis(glm::eulerAngleY(glm::radians(subject.heading)));
    glm::vec3 offset    = glm::mix(basis * eye, fixedEye, blend);
    glm::vec3 direction = basis * target - offset;
    if (!camera.camera || (std::hypot(direction.x, direction.z) < .00001f))
        return false;
    camera.transform            = { subject.position + offset };
    camera.camera->viewRotation = glm::transpose(glm::mat3(glm::lookAt(glm::vec3(0), direction, glm::vec3(0, 1, 0))));
    return true;
}

float waterHeight(const glm::mat4& model, const Surface& waves, glm::vec3 point, float level, float weight)
{
    glm::mat4 inverse = glm::inverse(model);
    point.y           = 0;
    glm::vec3 local(inverse * glm::vec4(point, 1));
    // Refine the horizontal wave coordinates after intersecting the base plane.
    float y = (level - local.y) / inverse[1].y;
    for (int i = 0; i < 2; ++i) {
        glm::vec3 plane(local.x + y * inverse[1].x, local.z + y * inverse[1].z, 1);
        glm::vec2 phase(glm::dot(waves.swell, plane), glm::dot(waves.chop, plane));
        y = (level + weight * glm::dot(waves.amplitudes, glm::sin(phase)) - local.y) / inverse[1].y;
    }
    return y;
}

bool Payload::release(World& world, Id child, glm::vec3 velocity)
{
    if (!world.contains(child) || !static_cast<bool>(world.parent(child)) || !world.visible(child))
        return false;
    glm::mat4 model = world.matrix(child);
    glm::mat3 basis(model);
    glm::vec3 scale;
    for (int i = 0; i < 3; ++i) {
        scale[i] = glm::length(basis[i]);
        if (!(scale[i] > 0))
            return false;
        basis[i] /= scale[i];
    }
    // A sheared parent chain cannot be represented by a single TRS root.
    if ((std::abs(glm::dot(basis[0], basis[1])) > .00001f) || (std::abs(glm::dot(basis[1], basis[2])) > .00001f)
        || (std::abs(glm::dot(basis[2], basis[0])) > .00001f))
        return false;
    if (!world.reparent(child, 0))
        return false;
    m_id                      = child;
    m_origin                  = { glm::vec3(model[3]), angles(glm::mat4(basis)), scale };
    world.at(child).transform = m_origin;
    m_velocity                = velocity;
    m_impact.reset();
    return true;
}

bool Payload::update(
    World& world, float time, const std::function<float(glm::vec3)>& height, Entity& splash, glm::vec3 drift)
{
    if (!world.contains(m_id) || static_cast<bool>(world.parent(m_id)))
        return false;
    bool hit = false;
    if (!m_impact) {
        Entity& object          = world.at(m_id);
        constexpr float gravity = 9.81f;
        glm::vec3& p            = object.transform.position;
        p                       = m_origin.position + time * m_velocity;
        p.y -= .5f * gravity * time * time;
        // Rotate through the change in flight angle, retaining the mount's initial attitude.
        float speed = std::hypot(m_velocity.x, m_velocity.z);
        if ((speed > .0001f) && (time > 0)) {
            glm::vec3 axis(-m_velocity.z, 0, m_velocity.x);
            float pitch = std::atan2(m_velocity.y - gravity * time, speed) - std::atan2(m_velocity.y, speed);
            Transform rotation;
            rotation.rotation         = m_origin.rotation;
            object.transform.rotation = angles(glm::rotate(glm::mat4(1), pitch, axis / speed) * rotation.matrix());
        }
        if (p.y > height(p))
            return false;
        object.enabled = false;
        m_impact       = time;
        m_contact      = p;
        hit            = true;
    }
    float age      = time - *m_impact;
    splash.enabled = age < 1.65f;
    if (splash.enabled) {
        glm::vec3& p           = splash.transform.position;
        p                      = m_contact + drift * age;
        p.y                    = height(p);
        float width            = .65f + 2.3f * age;
        float rise             = glm::smoothstep(0.f, .25f, age) * (1 - glm::smoothstep(.25f, 1.65f, age));
        splash.transform.scale = { width, .08f + 4 * rise, width };
    }
    return hit;
}
}
