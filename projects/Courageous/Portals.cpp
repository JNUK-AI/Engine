#include "Portals.h"
#include "Machinery.h"
#include <algorithm>
#include <cmath>
#include <numbers>

namespace Courageous {

/// @brief Align hangar light.
/// @details Retain the relocated shade position when playing older worlds.
/// @param entity Input entity.
/// @param world World borrowed for the duration of the call.
/// @param id Identity of the item being processed.
static void alignHangarLight(const Orion::Entity& entity, Orion::World& world, Orion::Id id)
{
    // Older worlds mount the lower hangar light inside the forward shaft.
    // Follow its relocated shade in Play without changing authored lighting.
    if (entity.light.has_value() && (entity.transform.position == Point(3.45f, -5.96f, -11))
        && static_cast<bool>(world.parent(id))) {
        const Orion::Entity& parent = world.at(world.parent(id));
        if (parent.surface.has_value() && (parent.surface->key == "Lower hangar"))
            world.at(id).transform.position.z = -7;
    }
}

void Portals::locateFixtures(Orion::World& world, Orion::Id& hangar, Orion::Id& formation)
{
    for (const auto& [id, entity] : world.entities()) {
        alignHangarLight(entity, world, id);
        if (!entity.surface)
            continue;
        if ((entity.surface->key == "Swordfish") && world.visible(id))
            formation = id;
        if (entity.surface->key == "Island door")
            entrance = id;
        if (entity.surface->key == "North Atlantic")
            handling.ocean = id;
        if (entity.surface->key == "Machinery spaces")
            plant = id;
        if (entity.surface->key == "Upper hangar")
            hangar = id;
        if (entity.surface->key == "Aircraft lift") {
            for (int i = 0; i < 2; ++i)
                if (std::abs(entity.transform.position.z - liftStations[i]) < .01f)
                    lifts[static_cast<unsigned long>(i)] = id;
        }
    }
}

void Portals::bind(Orion::World& world)
{
    Orion::Id hangar    = 0;
    Orion::Id formation = 0;
    locateFixtures(world, hangar, formation);
    if (!static_cast<bool>(hangar))
        return;
    if (static_cast<bool>(formation))
        handling.bind(world, formation);
    for (int i = 0; i < 2; ++i) {
        doors[static_cast<unsigned long>(i)]
            = world.create(static_cast<bool>(i) ? "Starboard bow door" : "Port bow door");
        world.reparent(doors[static_cast<unsigned long>(i)], hangar);
        world.at(doors[static_cast<unsigned long>(i)]).surface = leaf;
    }
    world.apertures.x = shutters.fraction();
    for (int i : { 0, 1 }) {
        handling.liftHeights[i] = path.hoists[i].height();
        world.apertures[i + 1]  = path.hoists[i].fraction(0);
    }
}

Orion::Id Portals::walker(const Orion::World& world) const
{
    for (const auto& [id, e] : world.entities())
        if (e.camera.has_value() && world.visible(id)
            && (std::ranges::any_of(e.scripts, [](const Orion::Script& s) { return s.key == "Deck walk"; })))
            return id;
    return 0;
}

namespace {
/// @brief Share a mono recording between instances of a drive.
/// @details Immutable 48 kHz samples remain valid through playback.
using Recording = std::shared_ptr<const std::vector<float>>;

/// @brief Synthesize rail chatter or the heavier hoist motor.
/// @details Integer cycles over two seconds and a filter primed from
/// the tail keep the loop continuous as playback speed varies.
/// @param door Select rolling shutters instead of an aircraft lift.
/// @param second Vary the paired leaf or aft lift to avoid coherent doubling.
/// @return Normalized mono samples.
Recording motor(bool door, bool second)
{
    constexpr int count = 96000;
    auto samples        = std::make_shared<std::vector<float>>(count);
    uint32_t seed       = static_cast<unsigned int>(second ? 1939 : 1928);
    for (float& sample : *samples) {
        seed   = 1664525u * seed + 1013904223u;
        sample = float(seed >> 8u) / 8388608.f - 1;
    }
    float low    = 0;
    float scrape = 0;
    for (int i = -2048; i < count; ++i) {
        float noise = (*samples)[static_cast<unsigned long>(i < 0 ? count + i : i)];
        low += .048f * (noise - low);
        scrape += .42f * (noise - scrape);
        if (i < 0)
            continue;
        double cycle = std::numbers::pi * i / 48000;
        double shaft = cycle * ((door ? 312 : 176) + int(second)) + .14 * std::sin(9 * cycle);
        if (door) {
            double roller                             = std::pow(.5 + .5 * std::cos(25 * cycle + int(second)), 8);
            (*samples)[static_cast<unsigned long>(i)] = float(0.054 * std::sin(shaft) + 0.031 * std::sin(4 * shaft)
                + 0.36 * low + (.15 + .55 * roller) * (scrape - low));
        } else {
            double load                               = 1 + .14 * std::sin(13 * cycle);
            (*samples)[static_cast<unsigned long>(i)] = float(
                load * (0.12 * std::sin(shaft) + 0.052 * std::sin(2 * shaft) + 0.026 * std::sin(7 * shaft) + 0.42 * low)
                + 0.06 * scrape);
        }
    }
    return samples;
}

/// @brief Synthesize the latch or platform settling against its stop.
/// @details Two damped strikes give the shutter a short metallic click
/// and the lift a lower, longer impact.
/// @param door Select the shutter latch.
/// @return Finite mono recording with a quiet tail.
Recording stopSound(bool door)
{
    auto samples = std::make_shared<std::vector<float>>(24000);
    auto hit     = [door](double age) {
        if (age < 0)
            return 0.;
        double phase = age * 2 * std::numbers::pi * (door ? 187 : 72);
        return .36 * std::sin(phase) * std::exp(-32 * age) + .14 * std::sin(phase * 2.74) * std::exp(-15 * age)
            + .22 * std::sin(phase * 8.3) * std::exp(-124 * age);
    };
    for (size_t i = 0; i < samples->size(); ++i) {
        double t      = double(i) / 48000;
        (*samples)[i] = float(hit(t) + 0.48 * hit(t - (door ? 0.032 : 0.075)));
    }
    return samples;
}
}

/// @brief Mix drive.
/// @details Set motor level and playback rate from travel and proximity.
/// @param source Updated source.
/// @param gain Input gain.
/// @param index Zero-based position.
/// @param part Input part.
/// @param travel Input travel.
static void mixDrive(Orion::Entity& source, float gain, int index, int part, const Point& travel)
{
    bool door = index == 0;
    // A smoothstep drive peaks at 1.5 times its mean speed.
    float speed = std::min(1.f, std::abs(travel[index]) * (door ? Portals::doorTicks : liftTicks) / 1.5f);
    float rate  = .54f + .48f * speed + (travel[index] < 0 ? .06f : 0.f);
    static const Recording motors[]
        = { motor(true, false), motor(true, true), motor(false, false), motor(false, true) };
    float level     = gain * (.16f + .84f * speed) * (door ? .65f : 1.f);
    source.ambience = Orion::AmbientLayer { motors[door ? part : index + 1], { level, .35f + .65f * gain, rate } };
}

float Portals::soundMotor(Orion::World& world, const Point*& eye, const Point& travel, int index, bool arrived) const
{
    bool door     = index == 0;
    float closest = 0;
    for (int part = 0; part < (door ? 2 : 1); ++part) {
        Orion::Id id = door ? doors[static_cast<unsigned long>(part)] : lifts[static_cast<unsigned long>(index - 1)];
        if (!world.contains(id))
            continue;
        Orion::Entity& source = world.at(id);
        if (!static_cast<bool>(eye) || !static_cast<bool>(travel[index]) || !world.visible(id)) {
            source.ambience.reset();
            continue;
        }
        Point offset = Point(world.matrix(id)[3]) - *eye;
        float range  = door ? 9.f : 12.f;
        float gain   = 1 / (1 + glm::dot(offset, offset) / (range * range));
        closest      = std::max(closest, gain);
        if (arrived) {
            source.ambience.reset();
            continue;
        }
        mixDrive(source, gain, index, part, travel);
    }

    return closest;
}

void Portals::soundDrives(Orion::World& world, const Point* eye, Point travel, double time) const
{
    for (int index = 0; index < 3; ++index) {
        bool door     = index == 0;
        bool arrived  = door ? shutters.arrived() : path.hoists[index - 1].arrived();
        float closest = soundMotor(world, eye, travel, index, arrived);
        if ((closest > 0) && arrived) {
            static const Recording latch   = stopSound(true);
            static const Recording landing = stopSound(false);
            world.sounds.push_back({ time, door ? latch : landing, closest });
        }
    }
}

/// @brief Estimate how much of the sea the walker can hear.
/// @details Blend between decks on stairs and lifts. The flying-off deck is
/// outside despite being level with the upper hangar. Its doors and the
/// open lower stern admit surf into their respective bays.
/// @param eye Walker's eye position in ship metres before follow-camera offsets.
/// @param openings Bow door and lift travel fractions.
/// @return Fraction of open-water gain and brightness from zero to one.
static float seaExposure(Point eye, Point openings)
{
    float level = eye.y - eyes;
    float side  = std::abs(eye.x);
    float rail  = glm::smoothstep(3.f, flightWidth / 2, side);
    float end   = glm::smoothstep(50.f, 95.f, std::abs(eye.z));
    float deck  = .78f + .22f * std::max(rail, end);
    deck        = glm::mix(deck, .3f, glm::smoothstep(flight, bridge, level));

    float bow     = 1 - glm::smoothstep(hangarFore, hangarFore + 16, eye.z);
    float outside = 1 - glm::smoothstep(hangarFore - 2, hangarFore, eye.z);
    float doorway = openings.x * (1 - glm::smoothstep(4.f, hangarHalf, side));
    float top     = glm::mix(.09f, 1.f, bow * glm::mix(doorway, 1.f, outside));
    for (int i : { 0, 1 }) {
        float distance = std::hypot(eye.x, eye.z - liftStations[i]);
        float shaft    = openings[i + 1] * (1 - glm::smoothstep(4.f, 12.f, distance));
        top            = std::max(top, .09f + .16f * shaft);
    }
    float bottom = .05f;
    if (arrangement() == Arrangement::Original) {
        float stern = glm::smoothstep(hangarAft - 18, hangarAft, eye.z);
        bottom += .59f * stern * (1 - glm::smoothstep(6.f, 9.f, side));
    }
    float inside = glm::mix(.025f, bottom, glm::smoothstep(mess, lower, level));
    inside       = glm::mix(inside, top, glm::smoothstep(lower, upper, level));
    return glm::mix(inside, deck, glm::smoothstep(upper, flight, level));
}

bool Portals::updateSortie(Orion::World& world, const Orion::Id& camera, bool launch)
{
    bool ready = world.contains(lifts[0]) && world.contains(lifts[1]) && shutters.arrived() && path.hoists[0].arrived()
        && path.hoists[1].arrived();
    if (static_cast<bool>(camera) && handling.sortie(world, camera, launch && ready)) {
        if (static_cast<bool>(sailor.figure.body))
            world.at(sailor.figure.body).enabled = false;
        if (world.contains(plant))
            world.at(plant).ambience.reset();
        return true;
    }
    return false;
}

Point Portals::advanceDoors(Orion::World& world, const Orion::Step& tick, Point* eye, bool bound)
{
    path.entranceActive = world.contains(entrance) && world.visible(entrance);
    if (path.entranceActive) {
        Orion::Transform& pose = world.at(entrance).transform;
        path.door.hinge        = pose.position;
        path.door.advance(eye, walkerShape);
        pose.rotation.y = path.door.yaw();
    }
    Point travel(0);
    if (bound) {
        if (static_cast<bool>(tick.controls.actions & 1))
            shutters.reverse();
        float previous = shutters.fraction();
        bowDoor.advance(shutters, eye, walkerShape);
        world.apertures.x = shutters.fraction();
        travel.x          = shutters.fraction() - previous;
        for (int i : { 0, 1 }) {
            world.at(doors[static_cast<unsigned long>(i)]).transform.position
                = bowDoor.leaf(static_cast<bool>(i) ? 1.f : -1.f, shutters.fraction());
            if (!world.contains(lifts[static_cast<unsigned long>(i)]) || (handling.destination == i))
                continue;
            Orion::LiftRoute& hoist = path.hoists[i];
            if (static_cast<bool>(tick.controls.actions & (2u << static_cast<unsigned>(i))))
                hoist.request(tick.controls.fast);
            travel[i + 1]                                                       = hoist.advance(eye, walkerShape);
            handling.liftHeights[i]                                             = hoist.height();
            world.at(lifts[static_cast<unsigned long>(i)]).transform.position.y = hoist.height();
            world.apertures[i + 1]                                              = hoist.fraction(0);
        }
    }

    return travel;
}

void Portals::handleAircraft(Orion::World& world, const Orion::Step& tick, Point* eye, bool launch)
{
    unsigned actions = tick.controls.actions;
    if (launch)
        actions &= ~8u;
    for (int i : { 0, 1 })
        if (!world.contains(lifts[static_cast<unsigned long>(i)]) || !path.hoists[i].arrived())
            actions &= ~(16u << static_cast<unsigned>(i));
    handling.update(world, eye, actions);
}

void Portals::moveWalker(Orion::World& world, const Orion::Step& tick, Point* eye, const Orion::Id& camera)
{
    Orion::Step movement = tick;
    movement.apertures   = world.apertures;
    if (static_cast<bool>(camera)) {
        movement.controls.look.x = sailor.perspective.turn(tick.controls.look.x, 180);
        path(world.at(camera), { }, movement);
        if (world.ambience) {
            float exposure = seaExposure(*eye, world.apertures);
            world.ambientMix.gain *= exposure;
            world.ambientMix.brightness *= exposure;
        }
    }
}

void Portals::updatePlant(Orion::World& world, Point* eye)
{
    if (world.contains(plant)) {
        Orion::Entity& source = world.at(plant);
        if (static_cast<bool>(eye) && world.visible(plant)) {
            Point local(glm::inverse(world.matrix(plant)) * glm::vec4(*eye, 1));
            source.ambience = engineSound(local);
        } else
            source.ambience.reset();
    }
}

void Portals::operator()(Orion::World& world, const Orion::Step& tick)
{
    if (orion::exactEqual(tick.time, 0))
        bind(world);
    bool bound       = world.contains(doors[0]) && world.contains(doors[1]);
    Orion::Id camera = walker(world);
    bool launch      = tick.controls.fast && static_cast<bool>((tick.controls.actions & 8));
    if (updateSortie(world, camera, launch))
        return;
    if (static_cast<bool>(camera))
        sailor.begin(world, camera, tick.input.y < 0);
    Point* eye   = static_cast<bool>(camera) ? &world.at(camera).transform.position : nullptr;
    Point travel = advanceDoors(world, tick, eye, bound);
    handleAircraft(world, tick, eye, launch);
    // Resolve walking against the same poses that this tick will render.
    size_t fixed = path.solids.size();
    for (const Aircraft& plane : handling.planes)
        plane.block(path, world.at(plane.body).transform.position);
    moveWalker(world, tick, eye, camera);
    soundDrives(world, eye, travel, tick.time);
    updatePlant(world, eye);
    if (static_cast<bool>(camera))
        sailor.update(world, camera, path, tick.time);
    path.solids.resize(fixed);
    path.wings.clear();
}
}
