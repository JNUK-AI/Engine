#include "Aircraft.h"
#include "Handling.h"
#include <numbers>

namespace Courageous {
namespace {
    constexpr float release = 31; ///< Seconds from launch command.
    constexpr float rearm = 99; ///< Seconds before the replacement store rises.

    /// @brief Specify the Swordfish route relative to the moving deck.
    /// @details The runway is one metre to port of centre to clear the bridge.
    /// After touchdown use two port turns to taxi to the original stand.
    /// @param clock Elapsed sortie time.
    /// @return Aircraft state in ship coordinates.
    Orion::FlightSample circuit(const Orion::Sequence& clock)
    {
        constexpr float pi = std::numbers::pi_v<float>;
        constexpr Orion::FlightLeg legs[] = {
            { 3, 0 },
            { .duration = 8, .speed = 25, .shift = -6, .distance = 18 },
            { 3, 25 },
            { 12, 25, 180, 32, 1.6f },
            { 12, 25 },
            { 12, 25, 180, 32, 1.6f },
            { 4, 20 },
            { 8, 3 },
            { 2 * pi / 3, 3, 180 },
            { 65.f / 3, 3 },
            { 5 * pi / 3, 3, 180 },
            { 16.f / 3, 0 }
        };
        // Finish at the exact authored pose rather than accumulating turn roundoff.
        if (clock.seconds() >= 97)
            return { aircraftPositions[0] };
        Orion::FlightSample sample = Orion::sampleFlight(aircraftPositions[0], legs, clock.seconds());
        sample.climb(clock.seconds(), 10, 18, 24);
        sample.climb(clock.seconds(), 21, 30, -24);
        sample.climb(clock.seconds(), 34, 41, 18);
        sample.climb(clock.seconds(), 46, 54, -18);
        sample.pitch = 10 * (clock.ramp(10, 12) - clock.ramp(16, 18)) - 9 * (clock.ramp(21, 24) - clock.ramp(27, 30))
            + 9 * (clock.ramp(34, 36) - clock.ramp(39, 41)) - 7 * (clock.ramp(46, 48) - clock.ramp(51, 53));
        return sample;
    }

    /// @brief Compose the camera moves for the deck and port circuit.
    /// @details Pan down for the drop, follow from astern on final and stay to
    /// port of the island while lowering the view towards the rack.
    /// @param clock Elapsed sortie time.
    /// @return Camera offsets in metres and blend towards ship axes.
    Orion::TrackingShot shot(const Orion::Sequence& clock)
    {
        float drop = clock.ramp(27, 31) - clock.ramp(34, 37);
        float final = clock.ramp(43, 49) - clock.ramp(55, 60);
        float rack = clock.ramp(94, 98);
        return { { -8 + 6 * final - 12 * drop, 6 + 2 * final, 13 + 3 * final - 6 * drop },
            { 0, 1.8f - 10 * drop - rack, 4 * drop },
            glm::mix(Point(-12, 8, 10), Point(-7, .9f, 2), rack), clock.ramp(56, 61) };
    }
}

bool Handling::launchReady(const Orion::World& world, bool launch) const
{
    if (!launch || planes.empty() || towing >= 0 || world.apertures.y != 0 || world.apertures.z != 0 || !world.contains(ocean))
        return false;
    return true;
}

bool Handling::aircraftReady(const Orion::World& world) const
{
    const Aircraft& parked = planes.front();
    if (parked.fold || parked.closing || parked.aboard >= 0 || world.at(parked.body).transform.position != aircraftPositions[0] || !world.visible(parked.body))
        return false;
    for (const Aircraft& other : planes)
        if (other.body != parked.body && world.at(other.body).transform.position.y == flight)
            return false;
    return true;
}

bool Handling::sortie(Orion::World& world, Orion::Id camera, bool launch)
{
    if (!sequence.seconds()) {
        if (!launchReady(world, launch))
            return false;
        if (!aircraftReady(world))
            return false;
        walking = world.at(camera).transform;
    }
    sequence.advance();
    Aircraft& plane = planes.front();
    Orion::FlightSample sample = circuit(sequence);
    world.at(plane.body).transform = sample.pose();
    if (sequence.crossed(release))
        payload.release(world, plane.store, sample.velocity);
    if (sequence.seconds() >= release && sequence.seconds() < rearm) {
        auto height = [&](Point p) {
            // The downwind leg stays entirely inside the full-amplitude wave grid.
            return Orion::waterHeight(world.matrix(ocean), *world.at(ocean).surface, p, water, .92f);
        };
        payload.update(world, sequence.seconds() - release, height, world.at(spray), { 0, 0, 8 });
    }
    if (sequence.crossed(rearm))
        world.reparent(plane.store, plane.body);
    if (sequence.seconds() >= rearm) {
        Orion::Entity& store = world.at(plane.store);
        store.enabled = true;
        store.transform = { };
        // Start level, then match the rack inclination as the tail clears.
        float remaining = 1 - sequence.ramp(rearm, 101);
        store.transform.position = torpedoMount - Point(0, .49f * remaining, 0);
        store.transform.rotation.x = -glm::degrees(std::atan(.115f)) * remaining;
    }
    Orion::Entity& view = world.at(camera);
    if (sequence.crossed(102)) {
        sequence.reset();
        view.transform = walking;
        return false;
    }
    shot(sequence).apply(view, sample);
    float throttle = 1.72f - .36f * sequence.ramp(14, 20) - .71f * sequence.ramp(47, 55);
    runEngine(world, plane, &view.transform.position, throttle);
    return true;
}
}
