#include <algorithm>
#include <cmath>
#include <engine/Character.h>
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
}

bool FollowCamera::following() const { return m_following; }

glm::vec3 FollowCamera::backward(const Transform& eye)
{
    float yaw = glm::radians(eye.rotation.y);
    return { std::sin(yaw), 0, std::cos(yaw) };
}

bool FollowCamera::place(Transform& eye, float reach, float minimumPitch, float headroom)
{
    if (!m_following || reach < minimumReach)
        return false;
    m_eye = eye;
    m_offset = true;
    eye.rotation.x = std::clamp(eye.rotation.x - downwardBias, minimumPitch, maximumPitch);
    float pitch = glm::radians(eye.rotation.x);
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
}
