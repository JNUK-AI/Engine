#pragma once
#include "Layout.h"
#include <array>

namespace Courageous {
/// @brief Track one aircraft in a disposable Play session.
/// @details The body translates in ship metres. Both wing pairs rotate in its local frame.
struct Aircraft {
    Engine::Id body; ///< Runtime fuselage ID.
    Engine::Id panels[2]; ///< Port and starboard hinge IDs.
    int fold = 0; ///< Elapsed hinge ticks from fully spread.
    bool closing = false; ///< Requested folded state.
    int aboard = -1; ///< Lift index, or -1 while off the lift.
    static constexpr int duration = 180; ///< Ticks for a three-second stroke.

    /// @brief Register the current footprint for the walker.
    /// @details Reserve the sweep while the wings travel and release the tips when parked folded.
    /// @param path Current tick's walking constraints.
    /// @param p Body origin in ship metres.
    void block(Passage& path, Point p) const
    {
        float level = std::abs(p.y - upper) < .04f ? upper : p.y;
        if (fold == 0)
            path.block(level, p.x, p.z, 13.87f, 2.12f);
        else
            path.block(level, p.x, p.z + 3, fold == duration ? 7.3f : 15, 8);
        path.block(level, p.x, p.z - .96f, 3.1f, 4.08f);
        path.block(level, p.x, p.z + 3, 1.38f, 6);
        path.block(level, p.x, p.z + 7, 4.76f, 2.18f);
    }
};

/// @brief Coordinate wing hinges, towing and lift cargo.
/// @details One tow runs at a time. Only folded aircraft may cross a docked lift sill.
struct Handling {
    std::array<Engine::Surface, 3> parts; ///< Shared body, port and starboard meshes.
    std::vector<Aircraft> planes { }; ///< Live aircraft in authored stand order.
    int towing = -1; ///< Aircraft index in transit or -1 when idle.
    int destination = -1; ///< Locked lift index during loading or unloading, otherwise -1.
    Point target { 0 }; ///< Tow endpoint in ship metres.

    /// @brief Replace the authored formation with independent assemblies in Play.
    /// @details Preserve the formation parent and paint. Store IDs across all structural changes.
    /// @param world Disposable ship world.
    /// @param group Original formation with the project material.
    void bind(Engine::World& world, Engine::Id group)
    {
        Engine::Surface paint = *world.at(group).surface;
        world.at(group).surface.reset();
        auto attach = [&](int index, Engine::Id parent, Point offset) {
            Engine::Surface part = parts[index];
            part.color = paint.color;
            part.metallic = paint.metallic;
            part.roughness = paint.roughness;
            Engine::Id id = world.create(part.key);
            world.reparent(id, parent);
            world.at(id).transform.position = offset;
            world.at(id).surface = std::move(part);
            return id;
        };
        for (Point p : aircraftPositions) {
            Engine::Id body = attach(0, group, p);
            planes.push_back({ body, { attach(1, body, hinges[0]), attach(2, body, hinges[1]) } });
        }
    }

    /// @brief Identify the closest airframe on the walker's deck.
    /// @details An aircraft on a lift is operated by its lift key until unloaded.
    /// @param world Live aircraft poses.
    /// @param eye Walker eye in metres.
    /// @return Index in planes or -1 if no aircraft is available.
    int nearest(const Engine::World& world, Point eye) const
    {
        int best = -1;
        float distance = length;
        for (int i = 0; i < int(planes.size()); ++i) {
            Point p = world.at(planes[i].body).transform.position;
            float d = glm::distance(eye, p);
            if (std::abs(eye.y - eyes - p.y) < .05f && d < distance) {
                distance = d;
                best = i;
            }
        }
        return best;
    }

    /// @brief Request loading or unloading along the clear centre lane.
    /// @details Refuse travel across other parked aircraft, between decks or into an occupied stand.
    /// @param world Live ship poses and platform fractions.
    /// @param selected Nearest aircraft index or -1.
    /// @param lift Forward or aft platform index.
    void request(const Engine::World& world, int selected, int lift)
    {
        float travel = world.apertures[lift + 1];
        if (towing >= 0 || (travel != 0 && travel != 1))
            return;
        for (int i = 0; i < int(planes.size()); ++i)
            if (planes[i].aboard == lift)
                selected = i;
        if (selected < 0)
            return;
        const Aircraft& plane = planes[selected];
        Point p = world.at(plane.body).transform.position;
        if (plane.fold != Aircraft::duration || !plane.closing || std::abs(p.y - liftHeight(travel)) > .04f)
            return;
        if (plane.aboard == lift)
            target = travel == 0 ? Point(0, flight, lift ? 65 : 0) : Point(0, upper, hangarStands[lift]);
        else {
            if (plane.aboard >= 0)
                return;
            target = { 0, liftHeight(travel), liftStations[lift] - 2.5f };
        }
        // Never take a shortcut across the other lift, which may move independently.
        float otherStation = liftStations[1 - lift];
        if (otherStation > std::min(p.z, target.z) && otherStation < std::max(p.z, target.z))
            return;
        for (const Aircraft& other : planes) {
            Point q = world.at(other.body).transform.position;
            if (other.body != plane.body && std::abs(q.y - p.y) < .05f && q.z > std::min(p.z, target.z) - 11.3f && q.z < std::max(p.z, target.z) + 11.3f)
                return;
        }
        towing = selected;
        destination = lift;
    }

    /// @brief Advance one fixed step of the deck crew's work.
    /// @details Keep the paired wings and bracing rigid and stop the tow if the walker enters its path.
    /// @param world Live ship receiving body and panel poses.
    /// @param eye Walker eye in metres, or null when absent.
    /// @param actions One-shot number key mask.
    void update(Engine::World& world, const Point* eye, unsigned actions)
    {
        int selected = eye && (actions & 56) ? nearest(world, *eye) : -1;
        if ((actions & 8) && selected >= 0 && selected != towing && planes[selected].aboard < 0)
            planes[selected].closing = !planes[selected].closing;
        for (int i : { 0, 1 })
            if (actions & (16u << i))
                request(world, selected, i);
        for (Aircraft& plane : planes) {
            Point& p = world.at(plane.body).transform.position;
            if (plane.aboard >= 0 && destination != plane.aboard)
                p.y = liftHeight(world.apertures[plane.aboard + 1]);
            int next = std::clamp(plane.fold + (plane.closing ? 1 : -1), 0, Aircraft::duration);
            if (next == plane.fold)
                continue;
            if (eye && std::abs(eye->y - eyes - p.y) < .05f && std::abs(eye->x - p.x) < 7.8f && eye->z - p.z > -1.3f && eye->z - p.z < 7.3f)
                continue;
            plane.fold = next;
            float angle = 90 * glm::smoothstep(0.f, 1.f, float(next) / Aircraft::duration);
            world.at(plane.panels[0]).transform.rotation.y = angle;
            world.at(plane.panels[1]).transform.rotation.y = -angle;
        }
        if (towing < 0)
            return;
        Aircraft& plane = planes[towing];
        Point& p = world.at(plane.body).transform.position;
        float remaining = glm::distance(p, target);
        constexpr float stride = 2.f * float(Engine::Step::seconds);
        Point next = remaining <= stride ? target : glm::mix(p, target, stride / remaining);
        if (eye && std::abs(eye->y - eyes - next.y) < .05f && std::abs(eye->x - next.x) < 3.95f && eye->z - next.z > -3.4f && eye->z - next.z < 8.5f)
            return;
        p = next;
        if (remaining <= stride) {
            plane.aboard = plane.aboard < 0 ? destination : -1;
            towing = destination = -1;
        }
    }
};
}
