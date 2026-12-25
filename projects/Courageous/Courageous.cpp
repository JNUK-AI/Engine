#include "Aircraft.h"
#include "Decks.h"
#include "Exterior.h"
#include "Machinery.h"
#include "Portals.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace {
/// @brief Generate a seamless loop of breaking waves.
/// @details Filter noise into low wash and brighter spray. Periodic envelopes
/// cross at different rates. Warm up the filters with the end of the loop.
/// @return Shared mono audio at 48 kHz.
std::shared_ptr<const std::vector<float>> surf()
{
    constexpr int count = 48000 * 24;
    auto samples        = std::make_shared<std::vector<float>>(count);
    uint32_t seed       = 1939;
    for (float& sample : *samples) {
        seed   = 1664525u * seed + 1013904223u;
        sample = float(seed >> 8u) / 8388608.f - 1;
    }
    float low    = 0;
    float spray  = 0;
    float rumble = 0;
    for (int i = -4096; i < count; ++i) {
        float noise = (*samples)[static_cast<unsigned long>(i < 0 ? count + i : i)];
        low += .027f * (noise - low);
        rumble += .006f * (low - rumble);
        spray += .34f * (noise - spray);
        if (i < 0)
            continue;
        float phase = i * (2 * std::numbers::pi_v<float> / count);
        float surge = .55f + .27f * std::sin(4 * phase) + .18f * std::sin(7 * phase + 1);
        (*samples)[static_cast<unsigned long>(i)]
            = (.24f + .34f * surge) * (low - rumble) + (.014f + .08f * surge * surge) * (spray - low);
    }
    return samples;
}

/// @brief Measure the mean incline of the swell across a hull section.
/// @details The difference of the two endpoint heights averages out waves
/// shorter than the ship. Roll trails the swell as the hull responds.
/// @param height Wave amplitude in metres.
/// @param wavenumber Angular frequency along the section in radians per metre.
/// @param phase Wave phase at midships in radians.
/// @param span Distance between samples in metres.
/// @return Inclination in degrees.
float incline(float height, float wavenumber, float phase, float span)
{
    float rise = 2 * height * std::sin(.5f * span * wavenumber) * std::cos(phase);
    return glm::degrees(std::atan2(rise, span));
}

/// @brief Walking lens.
/// @details Read sea state and reset the visible walking camera.
/// @param world World borrowed for the duration of the call.
/// @param state Updated state.
/// @return Borrowed camera lens or null if the walking camera is inactive.
static Orion::Lens* walkingLens(Orion::World& world, float& state)
{
    Orion::Lens* lens = nullptr;
    for (const auto& [id, entity] : world.entities()) {
        if (!entity.camera || !world.visible(id))
            continue;
        std::vector<Orion::Script>::const_iterator walk
            = std::ranges::find(entity.scripts, "Deck walk", &Orion::Script::key);
        if (walk == entity.scripts.end())
            continue;
        Orion::Parameters::const_iterator setting = walk->parameters.find("Sea state");
        if (setting != walk->parameters.end())
            state = std::clamp(setting->second, 0.f, 2.f);
        lens               = &*world.at(id).camera;
        lens->viewRotation = glm::mat3(1);
        break;
    }
    return lens;
}

/// @brief Sail forward in the deck's reference frame.
/// @details Translate the water aft, adding the intrinsic phase speed of each
/// wave train. Reduce phases before conversion to float on long voyages.
/// @param origins Session-local rest poses indexed by Atlantic entity.
/// @param world Disposable Play copy containing the Atlantic.
/// @param tick Simulation time and controls.
void sail(std::map<Orion::Id, Orion::Transform>& origins, Orion::World& world, const Orion::Step& tick)
{
    float state       = 1;
    Orion::Lens* lens = walkingLens(world, state);
    world.ambience.reset();
    for (const auto& [id, entity] : world.entities()) {
        if (!entity.surface || entity.surface->key != "North Atlantic" || !world.visible(id))
            continue;
        static const std::shared_ptr<const std::vector<float>> sound = surf();
        world.ambience                                               = sound;
        // Even in calm weather the moving ship produces a wash. Portals
        // attenuates this open-water mix at the resolved walking position.
        world.ambientMix    = { .24f + .38f * state, .22f + .39f * state };
        Orion::Surface& sea = *world.at(id).surface;
        double time         = tick.time + Orion::Step::seconds;
        double distance     = 8 * time;
        auto wave           = [&](float x, float z, double frequency) {
            double phase = std::remainder(frequency * time - z * distance, 2 * std::numbers::pi);
            return glm::vec3(x, z, float(phase));
        };
        // A long oblique swell meets the bow about every ten seconds.
        sea.swell      = wave(.023f, .0125f, -.507);
        sea.chop       = wave(-0.18f, 0.38f, 2.03);
        sea.amplitudes = state * glm::vec2(.48f, .19f);
        sea.drift      = { 0, -float(std::fmod(distance, Courageous::seaTile) / Courageous::seaTile) };

        // In deck coordinates the sea and horizon take the inverse tilt.
        // Pivot at the waterline so the opening stays centred inside the hull.
        float pitch                  = incline(sea.amplitudes.x, sea.swell.y, sea.swell.z, 200);
        float roll                   = incline(sea.amplitudes.x, sea.swell.x, sea.swell.z + .4f, Courageous::beam);
        Orion::Transform& ocean      = world.at(id).transform;
        const Orion::Transform& rest = origins.try_emplace(id, ocean).first->second;
        Orion::Transform tilt;
        tilt.rotation = { pitch, 0, -roll };
        ocean         = rest;
        ocean.rotation += tilt.rotation;
        glm::vec4 pivot(0, Courageous::water, 0, 1);
        ocean.position += glm::vec3(rest.matrix() * pivot - ocean.matrix() * pivot);
        if (static_cast<bool>(lens)) {
            // The head follows part of the horizon. Keep the remainder
            // visible and leave locomotion and user look angles untouched.
            tilt.rotation *= .4f;
            lens->viewRotation = glm::mat3(tilt.matrix());
        }
    }
}
}

namespace Courageous {
/// @brief Register the ship geometry and populate its walking routes.
/// @details Publish each mesh before starting the next assembly.
/// @param registry Project registry receiving the ship surfaces.
/// @param mesh Reusable geometry builder, empty after publication.
/// @param path Walking routes for the moving assemblies.
static void registerShip(Orion::Registry& registry, Geometry& mesh, Passage& path)
{
    Portholes crewPorts = crewPortholes();
    hull(mesh, crewPorts);
    mesh.publishExterior(registry, "Courageous hull");
    landingArea(mesh, path);
    mesh.publishExterior(registry, "Flight deck");
    lift(mesh);
    mesh.publishExterior(registry, "Aircraft lift");
    for (float level : { upper, lower }) {
        bool top = orion::exactEqual(level, upper);
        plating(mesh, rgb(0x81898d), level, { -hangarHalf, hangarHalf, hangarFore, hangarAft });
        mesh.publish(registry, top ? "Upper hangar" : "Lower hangar");
        hangar(mesh, path, level);
        mesh.publish(registry, top ? "Upper gallery" : "Lower gallery");
    }
    accommodation(mesh, path, crewPorts);
    mesh.publish(registry, "Ship accommodation");
    machinery(mesh, path);
    registry.addMesh("Machinery spaces", mesh.release(), Courageous::detail::machineryLibrary());
    fittings(mesh);
    forecastle(mesh, path);
    mesh.publishExterior(registry, "Flying-off deck");
    island(mesh, path);
    mesh.publishExterior(registry, "Island");
    islandDoor(mesh);
    mesh.publishExterior(registry, "Island door");
    companionways(mesh, path);
    mesh.publish(registry, "Companionways");
    aircraft(registry);
    atlantic(mesh);
    mesh.publish(registry, "North Atlantic");
}
}

void Orion::extendProject(Registry& registry)
{
    Courageous::Geometry mesh;
    Courageous::Passage path;
    Courageous::registerShip(registry, mesh, path);
    mesh.box(Courageous::enamel, { 0, 0, 0 }, { Courageous::bowDoor.width, Courageous::bowDoor.height, .14f });
    for (float x : { -1.95f, -1.f, 0.f, 1.f, 1.95f })
        mesh.box(Courageous::steel, { x, 0, 0 }, { .075f, Courageous::bowDoor.height, .21f });
    mesh.publish(registry, "Bow shutter");
    Surface leaf   = registry.surface("Bow shutter");
    leaf.color     = Courageous::Point(1);
    leaf.roughness = .83f;
    Courageous::Handling handling { { registry.surface("Swordfish body"), registry.surface("Swordfish port"),
        registry.surface("Swordfish starboard"), registry.surface("Swordfish crew"),
        registry.surface("Swordfish propeller"), registry.surface("Swordfish idle"),
        registry.surface("Swordfish run-up"), registry.surface("Swordfish torpedo"),
        registry.surface("Practice splash") } };
    registry.addSystem("Underway", [origins = std::map<Id, Transform> { }](World& world, const Step& tick) mutable {
        sail(origins, world, tick);
    });
    registry.addSystem("Hangar machinery",
        Courageous::Portals { leaf, std::move(handling), std::move(path), Courageous::Sailor::build(registry) });
    // The attachment selects the walker and requests mouse capture. The world
    // system integrates movement with the moving lift and aircraft footprints.
    registry.addBehaviour(
        "Deck walk", { { "Sea state", 1.f } }, [](Entity&, const Parameters&, const Step&) { }, MouseMode::Relative);
}
