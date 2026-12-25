#include "Machinery.h"
#include "Decks.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <glm/gtc/constants.hpp>

namespace Courageous {
constexpr float turbineStations[] = { 18, 32 }; ///< Engine room centres along Z in metres.
constexpr float turbineOffset     = 4.8f; ///< Port and starboard bed offsets in metres.

/// @brief Synthesize the propulsion plant running at cruising speed.
/// @details Slightly different shaft harmonics beat against one another.
/// Integer cycles over twelve seconds and a noise filter warmed from the
/// loop tail avoid a discontinuity where the recording wraps.
/// @return Immutable mono samples at 48 kHz shared across sessions.
static std::shared_ptr<const std::vector<float>> propulsionLoop()
{
    constexpr int count = 12 * 48000;
    auto samples        = std::make_shared<std::vector<float>>(count);
    uint32_t seed       = 78675;
    for (float& sample : *samples) {
        seed   = 1664525u * seed + 1013904223u;
        sample = float(seed >> 8u) / 8388608.f - 1;
    }
    float vibration = 0;
    float steam     = 0;
    for (int i = -4096; i < count; ++i) {
        float noise = (*samples)[static_cast<unsigned long>(i < 0 ? count + i : i)];
        vibration += .018f * (noise - vibration);
        steam += .27f * (noise - steam);
        if (i < 0)
            continue;
        double phase  = glm::two_pi<double>() * i / count;
        double shaft  = 555 * phase + .18 * std::sin(3 * phase);
        double rumble = 0.085 * std::sin(shaft) + 0.033 * std::sin(558 * phase) + 0.045 * std::sin(2 * shaft)
            + .028 * std::sin(3 * shaft + .6);
        double gears                              = 0.014 * std::sin(9 * shaft) + 0.007 * std::sin(18 * shaft);
        double pulse                              = 1 + .12 * std::sin(37 * phase);
        (*samples)[static_cast<unsigned long>(i)] = float(rumble + pulse * (gears + .57 * vibration + .09 * steam));
    }
    return samples;
}

Orion::AmbientLayer engineSound(Point eye)
{
    static const std::shared_ptr<const std::vector<float>> loop = propulsionLoop();
    float depth = std::clamp((eyes - eye.y) / -machineryFloor, 0.f, 1.f);
    // Low vibration travels through the hull. Higher gear and steam sounds
    // become distinct within roughly one room of a turbine shaft.
    float proximity = 0;
    for (float z : turbineStations) {
        Point delta(std::abs(eye.x) - turbineOffset, eye.y - (machineryFloor + 1.86f), eye.z - z);
        proximity = std::max(proximity, 1 / (1 + glm::dot(delta, delta) / (13 * 13)));
    }
    float gain = .04f + .28f * depth * depth + .65f * proximity * (.08f + .92f * depth);
    return { loop, { gain, .05f + .95f * depth * proximity } };
}

/// @brief Gallery rails.
/// @details Protect the open machinery well and support the service mains.
/// @param path Updated path.
/// @param g Destination geometry.
static void galleryRails(Passage& path, Geometry& g)
{
    const Bounds& well = machineryWell;
    path.solids.push_back({ gallery, well });
    for (float x : { well.left, well.right })
        g.rail({ x, gallery, well.minZ }, { x, gallery, well.maxZ }, brass);
    for (float z : { well.minZ, well.maxZ })
        g.rail({ well.left, gallery, z }, { well.right, gallery, z }, brass);
    for (float side : { -1.f, 1.f }) {
        // Keep the service mains below the gallery edge, above the walking envelope.
        for (float offset : { 0.f, .38f })
            g.tube(orion::exactEqual(offset, 0) ? grey : teal, { side * (7.16f + offset), gallery - .51f, -26 },
                { side * (7.16f + offset), gallery - .51f, 39 }, .14f);
        for (float z = -24; z < 39; z += 6) {
            g.box(steel, { side * 7.5f, gallery - .69f, z }, { 1, .09f, .13f });
            g.box(steel, { side * 7.94f, gallery - .48f, z }, { .12f, .4f, .13f });
        }
    }
}

/// @brief Enclose the machinery spaces and protect the open lower gallery.
/// @details The side passages overlook the boilers and turbines. Full-width
/// platforms at the ends connect the port and starboard runs.
/// @param g Mesh receiving decks, shell lining, rails and lighting.
/// @param path Walking constraints for the gallery opening and perimeter.
static void machineryDecks(Geometry& g, Passage& path)
{
    for (float level : { mainDeck, gallery, machineryFloor }) {
        plating(g, orion::exactEqual(level, machineryFloor) ? steel : grey, level, machineryArea);
        float above   = orion::exactEqual(level, mainDeck) ? mess
            : orion::exactEqual(level, gallery)            ? mainDeck
                                                           : gallery;
        float ceiling = above - .3f;
        for (float side : { -1.f, 1.f }) {
            bulkhead(g, path, { level, side * 10.96f, -1, .16f, 86, ceiling - level });
            bulkhead(g, path, { level, 0, -1 + side * 42.92f, 21.76f, .16f, ceiling - level });
            for (float z = -41; z < 42; z += 6) {
                if (!belowOpening(side * 9.5f, z, level))
                    g.ceilingLamp({ side * 9.5f, ceiling, z }, .38f, 1);
                if (!orion::exactEqual(level, machineryFloor))
                    g.ceilingLamp({ side * 3, ceiling, z }, .38f, 1);
            }
        }
    }
    galleryRails(path, g);
}

/// @brief Divide two machinery rooms with a pierced transverse bulkhead.
/// @details Leave an outer doorway on each side and mark both approaches.
/// @param g Destination assembly.
/// @param path Collision map for the solid wall panels.
/// @param z Bulkhead station in metres.
/// @param fore Room entered walking towards the bow, empty between boiler banks.
/// @param aft Room entered walking towards the stern.
static void machineryDoor(Geometry& g, Passage& path, float z, const char* fore, const char* aft)
{
    float height = ((orion::exactEqual(z, machineryWell.minZ)) || (orion::exactEqual(z, machineryWell.maxZ)) ? gallery
                                                                                                             : mainDeck)
        - machineryFloor - .3f;
    bulkhead(g, path, { machineryFloor, 0, z, 14, .18f, height });
    for (float side : { -1.f, 1.f }) {
        bulkhead(g, path, { machineryFloor, side * 10.29f, z, 1.18f, .18f, 2.8f });
        g.box(steel, { side * 8.35f, machineryFloor + 2.5f, z }, { 2.7f, .6f, .2f });
        for (float edge : { 7.f, 9.7f })
            g.box(grey, { side * edge, machineryFloor + 1.1f, z }, { .09f, 2.2f, .24f });
        if (!static_cast<bool>(*fore))
            continue;
        Point head(side * 8.69f, machineryFloor + 2.44f, z);
        g.sign(fore, head + Point(0, 0, .11f), .055f);
        g.sign(aft, head - Point(0, 0, .11f), .055f, { -1, 0, 0 });
    }
}

static const Paint casing { grey, Finish::MachineEnamel };
static const Paint drivePaint { teal, Finish::MachineEnamel };
static const Paint machined { steel, Finish::MachinedSteel };
static const Paint polished { rgb(0xe4ac53), Finish::PolishedBrass };

/// @brief Build a bank of three boilers and its common exhaust hood.
/// @details The transverse section shows a central uptake fed from both sides.
/// The raised drums, furnace doors and pressure dials face the forward firing aisle.
/// @param g Destination assembly.
/// @param path Solid boiler beds on the machinery floor.
/// @param z Bank centre in metres aft of midships.
static void boilerBank(Geometry& g, Passage& path, float z)
{
    for (float x : { -5.f, 0.f, 5.f }) {
        path.block(machineryFloor, x, z, 3.7f, 5.4f);
        g.raised({ dark, Finish::Plate }, { x, machineryFloor, z }, { 3.7f, .38f, 5.4f });
        g.raised(machined, { x, machineryFloor + .38f, z }, { 3.4f, 2.2f, 4.8f });
        Point drum(x, machineryFloor + 2.55f, z);
        // Recess the drum ends 40 mm behind the casing so their lower halves
        // cannot compete with the flat firing and rear plates for depth.
        constexpr float drumHalf = 2.4f - .04f;
        g.tube(casing, drum - Point(0, 0, drumHalf), drum + Point(0, 0, drumHalf), 1.24f, 16);
        for (float offset : { -1.8f, 1.8f })
            g.tube(dark, drum + Point(0, 0, offset - .08f), drum + Point(0, 0, offset + .08f), 1.29f, 16);
        for (float offset : { -.84f, .84f }) {
            Point hatch(x + offset, machineryFloor + 1.17f, z - 2.39f);
            g.disc(machined, hatch, hatch - Point(0, 0, .18f), .56f, 12, { { .46f, black } });
            g.box(casing, hatch - Point(0, 0, .21f), { .81f, .09f, .1f });
        }
        Point dial = drum - Point(0, 0, 2.53f);
        g.disc(polished, drum - Point(0, 0, drumHalf - .01f), dial, .27f, 12, { { .22f, white } });
        g.tube(black, dial - Point(0, 0, .01f), dial + Point(.12f, .12f, -.01f), .022f, 5);
        g.tube({ steel, Finish::Plate }, drum + Point(0, .8f, 0), { x * .45f, -17.38f, z }, .84f, 8);
    }
    g.box({ grey, Finish::Plate }, { 0, -17.36f, z }, { 6.6f, 1.1f, 2.3f });
}

/// @brief Assemble a rotating machine on a stationary bed.
/// @details Turbines have a tapered exhaust end, a coupling and an aft reduction
/// gear. Shorter electric sets use a ribbed generator body and switch box.
/// @param g Destination mesh.
/// @param path Collision map for the entire bed.
/// @param base Centre of the bed at floor height in metres.
/// @param turbine Select the large propulsion set instead of an auxiliary dynamo.
static void machineSet(Geometry& g, Passage& path, Point base, bool turbine)
{
    float r         = turbine ? 1.52f : .77f;
    float bedLength = turbine ? 9.f : 4.6f;
    float width     = 2 * r + .54f;
    path.block(base.y, base.x, base.z, width, bedLength);
    g.raised({ dark, Finish::Plate }, base, { width, .36f, bedLength });
    auto axis = [&](float fraction) { return base + Point(0, r + .34f, bedLength * fraction); };
    g.tube(drivePaint, axis(-.44f), axis(.08f), r * .72f, 16, r);
    for (int i = 0; i < 5; ++i) {
        float t = -.42f + i * .12f;
        g.tube(machined, axis(t), axis(t + .018f), r * (.79f + .065f * i), 16);
    }
    g.tube(polished, axis(.07f), axis(.25f), r * .31f, 10);
    g.disc(casing, axis(.24f), axis(.46f), r, 16, { { .84f * r, machined }, { .38f * r, casing } });
    for (float t : { -.34f, .35f })
        g.raised(machined, base + Point(0, .36f, t * bedLength), { 2 * r, r, .52f });
    if (turbine) {
        // Stop the split flange 50 mm short of each circular end plate.
        g.box(casing, axis(-.18f), { 2.14f * r, .16f, bedLength * .52f - .1f });
        g.tube(casing, axis(-.34f), axis(-.34f) + Point(0, 2.34f, 0), .37f);
        Point inlet  = axis(-.34f) + Point(0, 2.32f, 0);
        Point outlet = inlet + Point(0, 0, bedLength * .62f);
        g.tube(casing, inlet, outlet, .34f);
        g.tube(casing, outlet, axis(.28f), .37f);
        for (float offset : { .56f, 4.98f })
            g.tube(machined, inlet + Point(0, 0, offset), inlet + Point(0, 0, offset + .13f), .44f, 12);
    } else {
        g.box(dark, axis(-.13f) + Point(0, .82f, 0), { .76f, .44f, .92f });
        for (float x : { -.18f, .18f })
            g.box(x > 0 ? signal : white, axis(-.13f) + Point(x, .83f, -.47f), { .18f, .14f, .04f }, .65f);
    }
}

/// @brief Connect the fuel pump drive to a valved delivery pipe.
/// @details A red handwheel faces the forward approach. The riser and its
/// pedestal share one solid footprint beside the electric drive.
/// @param g Machinery mesh.
/// @param path Walking constraints on the tank top.
/// @param x Pump centre in metres from the ship centreline.
static void fuelPump(Geometry& g, Passage& path, float x)
{
    machineSet(g, path, { x, machineryFloor, -31 }, false);
    path.block(machineryFloor, x, -34.5f, 1.45f, 2.4f);
    g.raised(dark, { x, machineryFloor, -34.5f }, { 1.45f, .32f, 2.4f });
    Point hub(x, machineryFloor + 1.1f, -35);
    g.disc(
        casing, hub - Point(0, 0, .28f), hub + Point(0, 0, .42f), .64f, 16, { { .5f, machined }, { .24f, polished } });
    g.tube(machined, hub, hub + Point(0, 0, 2.1f), .22f);
    g.tube(drivePaint, hub, hub + Point(0, 1.7f, 0), .16f);
    Point valve = hub + Point(0, .9f, 0);
    Point wheel = valve - Point(0, 0, .46f);
    g.tube(polished, valve, wheel, .09f);
    auto rim = [&](int i) {
        float a = i * glm::two_pi<float>() / 12;
        return wheel + Point(.31f * std::cos(a), .31f * std::sin(a), 0);
    };
    for (int i = 0; i < 12; ++i) {
        g.tube({ signal, Finish::MachineEnamel }, rim(i), rim(i + 1), .033f, 5);
        if (i % 3 == 0)
            g.tube({ signal, Finish::MachineEnamel }, wheel, rim(i), .024f, 5);
    }
}

void machinery(Geometry& g, Passage& path)
{
    machineryDecks(g, path);
    machineryDoor(g, path, -26, "PUMPS", "BOILERS");
    for (float z : { -16.5f, -7.5f, 1.5f })
        machineryDoor(g, path, z, "", "");
    machineryDoor(g, path, 11, "BOILERS", "ENGINES");
    machineryDoor(g, path, 25, "ENGINES", "ENGINES");
    for (float z : { -21.f, -12.f, -3.f, 6.f })
        boilerBank(g, path, z);
    constexpr float sources[] = { -21, -21, -12, -12, -3, 6 };
    static_assert(std::size(sources) == std::size(uptakeStations));
    for (size_t i = 0; i < std::size(sources); ++i) {
        float z    = uptakeStations[i];
        float bank = sources[i];
        g.tube(steel, { 0, -17.36f, bank }, { 0, mainDeck, z }, .72f);
        path.block(mainDeck, 3.1f, z, 8, 1.9f);
        g.tube(grey, { 0, mainDeck, z }, { 2.8f, mess - .95f, z }, .87f);
        g.tube(steel, { 2.8f, mess - .95f, z }, { 6.2f, mess - .6f, z }, .87f);
    }
    for (float side : { -1.f, 1.f }) {
        for (float z : turbineStations)
            machineSet(g, path, { side * turbineOffset, machineryFloor, z }, true);
        for (float x : { 2.4f, 5.8f }) {
            machineSet(g, path, { side * x, gallery, -35 }, false);
            fuelPump(g, path, side * x);
        }
        machineSet(g, path, { side * 4.8f, mainDeck, -36 }, false);
    }
    g.sign("DYNAMOS", { 0, gallery + 1.8f, -43.82f }, .09f);
    g.sign("GENERATORS", { 0, mainDeck + 1.8f, -43.82f }, .09f);
    g.sign("FUEL PUMPS", { 0, machineryFloor + 1.8f, -43.82f }, .09f);
}
}
