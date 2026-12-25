#include "Handling.h"
#include <algorithm>
#include <cmath>
#include <numbers>

namespace Courageous {
namespace {
/// @brief Generate a radial exhaust loop or a three-blade air pulse loop.
/// @details Four seconds at 900 rpm contain 60 revolutions. Warm the noise
/// filters with the loop tail and vary combustion strength across cylinders.
/// @param blades Select propeller wash instead of the nine-cylinder exhaust.
/// @return Shared, bounded mono samples at 48 kHz.
std::shared_ptr<const std::vector<float>> recording(bool blades)
{
    constexpr int count  = 4 * 48000;
    constexpr double tau = 2 * std::numbers::pi;
    auto samples         = std::make_shared<std::vector<float>>(count);
    uint32_t seed        = static_cast<unsigned int>(blades ? 1939 : 1936);
    for (float& sample : *samples) {
        seed   = 1664525u * seed + 1013904223u;
        sample = float(seed >> 8u) / 8388608.f - 1;
    }
    double bass = 0;
    double wash = 0;
    double hiss = 0;
    for (int i = -4096; i < count; ++i) {
        double noise = (*samples)[static_cast<unsigned long>(i < 0 ? i + count : i)];
        bass += .019 * (noise - bass);
        wash += .11 * (noise - wash);
        hiss += .43 * (noise - hiss);
        if (i < 0)
            continue;
        double cycle  = tau * i / count;
        double shaft  = 60 * cycle;
        double output = 0.0;
        if (blades) {
            double pass = 3 * shaft;
            double gust = .5 + .5 * std::cos(pass);
            output      = 0.17 * std::sin(pass) + 0.075 * std::sin(2 * pass + 0.4) + (0.27 + 0.98 * gust * gust) * bass
                + (.12 + .34 * gust) * (wash - bass);
        } else {
            // Nine uneven exhaust beats per pair of crankshaft turns.
            double fire     = 4.5 * shaft + .16 * std::sin(shaft) + .09 * std::sin(13 * cycle);
            double strength = .84 + .13 * std::sin(.5 * shaft) + .12 * std::cos(2 * shaft) + .08 * std::sin(31 * cycle);
            double bark     = std::pow(.5 + .5 * std::cos(fire), 8);
            output          = strength
                * (.22 * std::sin(fire) + .14 * std::sin(2 * fire + .8) + .09 * std::sin(3 * fire)
                    + 0.055 * std::sin(7 * fire) + 0.08 * std::cos(2 * shaft) + 0.85 * bass
                    + (.24 + .65 * bark) * (wash - bass) + .38 * bark * (hiss - wash));
        }
        (*samples)[static_cast<unsigned long>(i)] = float(std::tanh(output));
    }
    return samples;
}
}

/// @brief Update engine rate.
/// @details Limit throttle changes and coast down when parked below deck.
/// @param throttle Input throttle.
/// @param plane Aircraft under control.
/// @param dt Duration in seconds.
/// @param body Input body.
static void updateEngineRate(float throttle, Aircraft& plane, float dt, const Orion::Entity& body)
{
    if (throttle > 0) {
        plane.running = 0;
        plane.rate += std::clamp(throttle - plane.rate, -.56f * dt, .56f * dt);
    } else {
        if (orion::exactEqual(body.transform.position.y, flight) && (plane.aboard < 0) && !plane.closing
            && (plane.fold == 0)) {
            plane.running += Orion::Step::seconds;
            // Catch, settle at idle, then open the throttle and ease back between checks.
            float t         = float(std::fmod(plane.running, 18.));
            float load      = glm::smoothstep(4.f, 7.5f, t) - glm::smoothstep(12.f, 15.f, t);
            float requested = .64f + 1.04f * load + .022f * std::sin(6 * t) + .012f * std::sin(13 * t);
            plane.rate += std::clamp(requested - plane.rate, -.56f * dt, .56f * dt);
        } else {
            plane.running = 0;
            plane.rate    = std::max(0.f, plane.rate - .86f * dt);
        }
    }
}

void Handling::runEngine(Orion::World& world, Aircraft& plane, const Point* eye, float throttle) const
{
    Orion::Entity& body  = world.at(plane.body);
    Orion::Entity& rotor = world.at(plane.propeller);
    float dt             = float(Orion::Step::seconds);
    updateEngineRate(throttle, plane, dt, body);

    rotor.transform.rotation.z = std::fmod(rotor.transform.rotation.z + 360 * 15 * plane.rate * dt, 360.f);
    int rotorIndex             = 4;
    if (plane.rate >= 1.1f) {
        rotorIndex = 6;
    } else if (plane.rate >= .42f) {
        rotorIndex = 5;
    } else {
        // Low rate retains the default blade mesh index.
    }
    const Orion::Surface& exposure = parts[static_cast<unsigned long>(rotorIndex)];
    if (rotor.surface->mesh != exposure.mesh) {
        rotor.surface->key  = exposure.key;
        rotor.surface->mesh = exposure.mesh;
    }
    if ((orion::exactEqual(plane.rate, 0)) || !static_cast<bool>(eye) || !world.visible(plane.propeller)) {
        body.ambience.reset();
        rotor.ambience.reset();
        return;
    }
    static const std::shared_ptr<const std::vector<float>> radial = recording(false);
    static const std::shared_ptr<const std::vector<float>> blades = recording(true);

    Point offset     = Point(body.transform.matrix() * glm::vec4(rotor.transform.position, 1)) - *eye;
    float range      = 1 / (1 + glm::dot(offset, offset) / 169.f);
    float deck       = throttle > 0 ? 1.f : glm::smoothstep(upper, flight, eye->y - eyes);
    float gain       = range * (.055f + .945f * deck) * glm::smoothstep(0.f, .32f, plane.rate);
    float power      = plane.rate / 1.8f;
    float brightness = .2f + .8f * range * deck;
    float speed      = std::max(.25f, plane.rate);
    body.ambience    = Orion::AmbientLayer { radial, { gain * (.36f + .56f * power), brightness, speed } };
    rotor.ambience   = Orion::AmbientLayer { blades, { gain * (.07f + .84f * power * power), brightness, speed } };
}
}
