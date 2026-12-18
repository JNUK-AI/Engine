#include <algorithm>
#include <cmath>
#include <engine/Simulation.h>
#include <engine/Vehicle.h>
#include <glm/gtc/constants.hpp>
#include <stdexcept>

namespace Engine {
void FourWheelCar::stop()
{
    speed = lateral = yawRate = 0;
}

glm::vec2 FourWheelCar::advance(float& yaw, float throttle, float turn, bool brake, const std::array<TyreContact, 4>& road)
{
    if (!std::isfinite(yaw) || !std::isfinite(throttle) || !std::isfinite(turn))
        throw std::invalid_argument("Invalid vehicle controls");
    for (const TyreContact& contact : road)
        if (!std::isfinite(contact.height) || !std::isfinite(contact.grip) || contact.grip < 0 || !std::isfinite(contact.resistance) || contact.resistance < 0)
            throw std::invalid_argument("Invalid tyre contact");

    constexpr float mass = 1200, gravity = 9.81f, centreHeight = .52f;
    constexpr float pitchInertia = 1750, rollInertia = 620, yawInertia = 1680;
    constexpr int steps = 4;
    constexpr float dt = float(Step::seconds) / steps;
    float grade = ((road[0].height - road[2].height) + (road[1].height - road[3].height)) / (4 * halfBase);
    if (!fitted) {
        for (size_t i = 0; i < road.size(); ++i) {
            previous[i] = road[i].height;
            height += previous[i] * .25f;
        }
        pitch = std::atan(grade);
        roll = std::atan(((previous[1] - previous[0]) + (previous[3] - previous[2])) / (4 * halfTrack));
        fitted = true;
    }
    throttle = std::clamp(throttle, -1.f, 1.f);
    float target = .55f * std::clamp(turn, -1.f, 1.f) / (1 + .012f * speed * speed);
    bool braking = brake || speed * throttle < 0;
    glm::vec2 travel(0);
    for (int step = 1; step <= steps; ++step) {
        steering += std::clamp(target - steering, -1.65f * dt, 1.65f * dt);
        float curve = std::tan(steering) / (2 * halfBase);
        float vertical = -mass * gravity, pitchTorque = 0, rollTorque = 0, yawTorque = 0;
        glm::vec2 force(0);
        float resistance = 0;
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
            float drive = braking ? -std::clamp(rolling * 12, -1.f, 1.f) * w.load : throttle * mass * 1.2f;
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
        // Horizontal forces at road level act below the centre of mass.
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
        float drag = (resistance / mass * (1 + speed * speed / 95) + .004f * speed * speed) * dt;
        speed -= std::clamp(speed, -drag, drag);
        speed = std::clamp(speed, -6.f, 20.f);
        if ((braking && speed * initial <= 0) || ((braking || throttle == 0) && std::abs(speed) < .015f && std::abs(lateral) < .02f && std::abs(yawRate) < .02f))
            stop();
        yaw = std::remainder(yaw - glm::degrees(yawRate * dt), 360.f);
        float angle = glm::radians(yaw);
        glm::vec2 forward(-std::sin(angle), -std::cos(angle));
        travel += (speed * forward + lateral * glm::vec2(-forward.y, forward.x)) * dt;
    }
    for (size_t i = 0; i < road.size(); ++i)
        previous[i] = road[i].height;
    return travel;
}
}
