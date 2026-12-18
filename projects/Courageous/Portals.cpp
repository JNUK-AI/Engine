#include "Portals.h"
#include <algorithm>
#include <cmath>

namespace Courageous {
void Portals::bind(Engine::World& world)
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
    for (int i = 0; i < 3; ++i)
        world.apertures[i] = drives[i].fraction();
}

Engine::Id Portals::walker(const Engine::World& world) const
{
    for (const auto& [id, e] : world.entities())
        if (e.camera && world.visible(id) && std::ranges::any_of(e.scripts, [](const Engine::Script& s) { return s.key == "Deck walk"; }))
            return id;
    return 0;
}

void Portals::advance(int index, Engine::World& world, Point* eye)
{
    Engine::TravelDrive& drive = drives[index];
    if (!index) {
        bowDoor.advance(drive, eye, walkerShape);
        for (int i = 0; i < 2; ++i)
            world.at(doors[i]).transform.position = bowDoor.leaf(i ? 1.f : -1.f, drive.fraction());
    } else {
        int i = index - 1;
        const Engine::Lift& lift = aircraftLifts[i];
        lift.advance(drive, eye, walkerShape);
        world.at(lifts[i]).transform.position.y = lift.height(drive.fraction());
    }
    world.apertures[index] = drive.fraction();
}

void Portals::operator()(Engine::World& world, const Engine::Step& tick)
{
    if (tick.time == 0)
        bind(world);
    bool bound = world.contains(doors[0]) && world.contains(doors[1]);
    Engine::Id camera = walker(world);
    if (camera)
        sailor.begin(world, camera, tick.input.y < 0);
    Point* eye = camera ? &world.at(camera).transform.position : nullptr;
    for (int i = 0; bound && i < 3; ++i) {
        if (i && (!world.contains(lifts[i - 1]) || handling.destination == i - 1))
            continue;
        if (tick.controls.actions & (1u << i))
            drives[i].reverse();
        advance(i, world, eye);
    }
    unsigned actions = tick.controls.actions;
    for (int i : { 0, 1 })
        if (!world.contains(lifts[i]) || !drives[i + 1].arrived())
            actions &= ~(16u << i);
    handling.update(world, eye, actions);
    // Resolve walking against the same poses that this tick will render.
    size_t fixed = path.solids.size();
    for (const Aircraft& plane : handling.planes)
        plane.block(path, world.at(plane.body).transform.position);
    Engine::Step movement = tick;
    movement.apertures = world.apertures;
    if (camera) {
        movement.controls.look.x = sailor.perspective.turn(tick.controls.look.x, 180);
        path(world.at(camera), { }, movement);
    }
    if (camera && sailor.perspective.following())
        sailor.follow(world, camera, path);
    path.solids.resize(fixed);
}
}
