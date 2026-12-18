#include "Handling.h"
#include "Aircraft.h"
#include <algorithm>
#include <cmath>

namespace Courageous {
/// @brief Ease the mirrored wing stroke.
/// @details Use the same angle for rendering, obstruction checks and walking.
/// @param ticks Completed fixed steps since fully spread.
/// @return Positive aft rotation in degrees.
static float foldAngle(int ticks)
{
    return 90 * glm::smoothstep(0.f, 1.f, float(ticks) / Aircraft::duration);
}

void Aircraft::block(Passage& path, Point p) const
{
    float level = std::abs(p.y - upper) < .04f ? upper : p.y;
    path.wings.push_back({ p, foldAngle(fold) });
    // Reserve the swept disc even at idle so starting the engine is safe.
    path.block(level, p.x, p.z + propellerHub.z, 2 * propellerRadius, .2f);
    path.block(level, p.x, p.z + propellerHub.z - .118f, .356f, .236f);
    path.block(level, p.x, p.z - .96f, 3.1f, 4.08f);
    path.block(level, p.x, p.z + 3, 1.38f, 6);
    path.block(level, p.x, p.z + 7, 4.76f, 2.18f);
}

void Handling::bind(Engine::World& world, Engine::Id group)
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
    spray = attach(8, 0, Point(0));
    world.at(spray).enabled = false;
    for (Point p : aircraftPositions) {
        Engine::Id body = attach(0, group, p);
        planes.push_back({ body, { attach(1, body, hinges[0]), attach(2, body, hinges[1]) }, attach(3, body, Point(0)), attach(4, body, propellerHub), attach(7, body, torpedoMount) });
    }
}

int Handling::nearest(const Engine::World& world, Point eye) const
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

void Handling::request(const Engine::World& world, int selected, int lift)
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
    if (plane.fold != Aircraft::duration || !plane.closing || std::abs(p.y - aircraftLifts[lift].height(travel)) > .04f)
        return;
    if (plane.aboard == lift)
        target = travel == 0 ? Point(0, flight, lift ? 65 : 0) : Point(0, upper, hangarStands[lift]);
    else {
        if (plane.aboard >= 0)
            return;
        target = { 0, aircraftLifts[lift].height(travel), liftStations[lift] - 2.5f };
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

void Handling::update(Engine::World& world, const Point* eye, unsigned actions)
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
            p.y = aircraftLifts[plane.aboard].height(world.apertures[plane.aboard + 1]);
        world.at(plane.crew).enabled = p.y == flight;
        runEngine(world, plane, eye);
        int next = std::clamp(plane.fold + (plane.closing ? 1 : -1), 0, Aircraft::duration);
        if (next == plane.fold)
            continue;
        WingPair proposed { p, foldAngle(next) };
        if (eye && proposed.blocks(*eye))
            continue;
        plane.fold = next;
        float angle = proposed.degrees;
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
}
