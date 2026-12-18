#pragma once
#include "Handling.h"
#include <array>

namespace Courageous {
/// @brief Drive the paired doors and the two stepped platforms in a Play copy.
/// @details Integral travel ticks avoid endpoint drift. Reversing changes direction
/// without resetting travel. Each new simulation copies the unbound prototype.
struct Portals {
    Engine::Surface leaf; ///< Shared registered shutter geometry.
    Handling handling; ///< Session-local aircraft and tow state.
    Passage path; ///< Static and moving obstacles for this walker.
    std::array<Engine::Id, 2> doors { }; ///< Port and starboard leaf IDs in the runtime world.
    std::array<Engine::Id, 2> lifts { }; ///< Forward and aft lift instances.
    std::array<int, 3> travel { }; ///< Elapsed opening ticks per actuator.
    std::array<bool, 3> opening { }; ///< Requested destinations, retained while obstructed.
    static constexpr int duration[3] = { 180, 300, 300 }; ///< Full travel in 60 Hz ticks.

    /// @brief Locate the authored ship and add the two sliding leaves.
    /// @details Match registry keys and station positions rather than labels. Leave unrelated projects alone.
    /// @param world Disposable simulation world.
    void bind(Engine::World& world)
    {
        Engine::Id hangar = 0, formation = 0;
        for (const auto& [id, entity] : world.entities()) {
            if (!entity.surface)
                continue;
            if (entity.surface->key == "Swordfish" && world.visible(id))
                formation = id;
            if (entity.surface->key == "Upper hangar")
                hangar = id;
            if (entity.surface->key == "Aircraft lift") {
                for (int i = 0; i < 2; ++i)
                    if (std::abs(entity.transform.position.z - liftStations[i]) < .01f)
                        lifts[i] = id;
            }
        }
        if (!hangar)
            return;
        if (formation)
            handling.bind(world, formation);
        for (int i = 0; i < 2; ++i) {
            doors[i] = world.create(i ? "Starboard bow door" : "Port bow door");
            world.reparent(doors[i], hangar);
            world.at(doors[i]).surface = leaf;
        }
        bool down = arrangement() == Arrangement::Lifts;
        opening = { arrangement() == Arrangement::Original || arrangement() == Arrangement::Bow, down, down };
        for (int i = 0; i < 3; ++i) {
            travel[i] = opening[i] ? duration[i] : 0;
            world.apertures[i] = opening[i] ? 1.f : 0.f;
        }
    }

    /// @brief Locate a walking camera affected by the mechanism.
    /// @details Ignore hidden and free cameras. The ship uses world-aligned root cameras.
    /// @param world Live session.
    /// @return Camera ID or zero without a walker.
    Engine::Id walker(const Engine::World& world) const
    {
        for (const auto& [id, e] : world.entities())
            if (e.camera && world.visible(id) && std::ranges::any_of(e.scripts, [](const Engine::Script& s) { return s.key == "Deck walk"; }))
                return id;
        return 0;
    }

    /// @brief Advance one mechanism if the occupied space is clear.
    /// @details Carry an embarked walker. Hold a descending platform above a walker underneath.
    /// @param index Zero for doors, one or two for forward or aft lift.
    /// @param world Runtime poses and aperture state.
    /// @param eye Borrowed walker position in metres, or null.
    void advance(int index, Engine::World& world, Point* eye)
    {
        int next = std::clamp(travel[index] + (opening[index] ? 1 : -1), 0, duration[index]);
        float fraction = glm::smoothstep(0.f, 1.f, float(next) / duration[index]);
        float previous = world.apertures[index];
        if (!index) {
            if (eye && fraction < previous && std::abs(eye->y - eyes - upper) < .1f && std::abs(eye->z - doorStation) < radius + .12f && std::abs(eye->x) + radius >= fraction * 4)
                return;
            for (int i = 0; i < 2; ++i)
                world.at(doors[i]).transform.position = { (i ? 1.f : -1.f) * (2 + 4 * fraction), upper + 1.98f, doorStation };
        } else {
            int i = index - 1;
            float station = liftStations[i];
            float y = liftHeight(fraction);
            if (eye && next != travel[index] && inWell(eye->x, eye->z - station, -radius)) {
                float feet = eye->y - eyes;
                if (std::abs(feet - liftHeight(previous)) < .04f && inWell(eye->x, eye->z - station, 0))
                    eye->y = y + eyes;
                else if (std::abs(feet - flight) < .05f || (fraction > previous && std::abs(feet - upper) < .05f && y - upper < 2.35f))
                    return;
            }
            world.at(lifts[i]).transform.position.y = y;
        }
        travel[index] = next;
        world.apertures[index] = fraction;
    }

    /// @brief Apply key edges before walking and frame extraction.
    /// @details All three drives can run independently in the same tick.
    /// @param world Disposable ship state.
    /// @param tick Current input and simulation time.
    void operator()(Engine::World& world, const Engine::Step& tick)
    {
        if (tick.time == 0)
            bind(world);
        bool bound = world.contains(doors[0]) && world.contains(doors[1]);
        Engine::Id camera = walker(world);
        Point* eye = camera ? &world.at(camera).transform.position : nullptr;
        for (int i = 0; bound && i < 3; ++i) {
            if (i && (!world.contains(lifts[i - 1]) || handling.destination == i - 1))
                continue;
            if (tick.controls.actions & (1u << i))
                opening[i] = !opening[i];
            advance(i, world, eye);
        }
        unsigned actions = tick.controls.actions;
        for (int i : { 0, 1 })
            if (!world.contains(lifts[i]) || travel[i + 1] != (opening[i + 1] ? duration[i + 1] : 0))
                actions &= ~(16u << i);
        handling.update(world, eye, actions);
        // Resolve walking against the same poses that this tick will render.
        size_t fixed = path.solids.size();
        for (const Aircraft& plane : handling.planes)
            plane.block(path, world.at(plane.body).transform.position);
        Engine::Step movement = tick;
        movement.apertures = world.apertures;
        if (camera)
            path(world.at(camera), { }, movement);
        path.solids.resize(fixed);
    }
};
}
