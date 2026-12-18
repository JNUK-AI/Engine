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

float FourWheelCar::impact(float yaw, glm::vec2 offset, glm::vec2 normal, FourWheelCar* other, float otherYaw, glm::vec2 otherOffset)
{
    auto finite = [](glm::vec2 p) { return std::isfinite(p.x) && std::isfinite(p.y); };
    if (!finite(offset) || !finite(normal) || !finite(otherOffset) || other == this
        || !std::isfinite(yaw) || !std::isfinite(otherYaw) || std::abs(glm::length(normal) - 1) > .001f)
        throw std::invalid_argument("Invalid vehicle impact geometry");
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
    auto apply = [&](FourWheelCar& car, glm::vec2 axis, glm::vec2 arm, glm::vec2 kick) {
        car.speed += glm::dot(kick, axis) / mass;
        car.lateral += glm::dot(kick, right(axis)) / mass;
        car.yawRate += glm::dot(right(arm), kick) / yawInertia;
        float frontShare = std::clamp(.5f + glm::dot(arm, axis) * .25f, 0.f, 1.f);
        float side = std::min(1.f, std::abs(glm::dot(arm, right(axis))));
        float severity = energy / (other ? 240000.f : 120000.f);
        car.damage.drive = std::min(1.f, car.damage.drive + severity * (.4f + .6f * frontShare));
        car.damage.steering = std::min(1.f, car.damage.steering + severity * (.3f + .4f * frontShare + .6f * side));
        car.damage.brakes = std::min(1.f, car.damage.brakes + severity * (.55f + .3f * side));
    };
    apply(*this, front, offset, impulse);
    if (other)
        apply(*other, second, otherOffset, -impulse);
    return jn;
}

glm::vec2 FourWheelCar::advance(float& yaw, float throttle, float turn, bool brake, const std::array<TyreContact, 4>& road)
{
    if (!std::isfinite(yaw) || !std::isfinite(throttle) || !std::isfinite(turn))
        throw std::invalid_argument("Invalid vehicle controls");
    for (const TyreContact& contact : road)
        if (!std::isfinite(contact.height) || !std::isfinite(contact.grip) || contact.grip < 0 || !std::isfinite(contact.resistance) || contact.resistance < 0)
            throw std::invalid_argument("Invalid tyre contact");

    constexpr float gravity = 9.81f, centreHeight = .52f;
    constexpr float pitchInertia = 1750, rollInertia = 620;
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
    float target = .55f * (1 - .62f * damage.steering) * std::clamp(turn, -1.f, 1.f) / (1 + .012f * speed * speed);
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
            float drive = braking ? -std::clamp(rolling * 12, -1.f, 1.f) * w.load * (1 - .55f * damage.brakes) : throttle * mass * 1.2f * (1 - .75f * damage.drive);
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
        if (braking && speed * initial <= 0)
            speed = 0;
        if ((braking || throttle == 0) && std::abs(speed) < .015f && std::abs(lateral) < .02f && std::abs(yawRate) < .02f)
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
