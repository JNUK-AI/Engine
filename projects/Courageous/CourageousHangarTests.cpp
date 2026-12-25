#include "CourageousTestFixture.h"

/// @file
/// @brief Check hangar openings, uptakes, lifts and door obstructions.

namespace Courageous {
namespace {

/// @brief Surface intersections.
/// @details Measure sorted distances along the inward ray.
/// @param frame Frame for the current operation.
/// @param eye Input eye.
/// @param outward Input outward.
/// @return Nonnegative hit distances in metres.
static std::vector<float> surfaceIntersections(const Orion::Frame& frame, glm::vec3 eye, glm::vec3 outward)
{
    std::vector<float> hits;
    for (const Orion::Draw& draw : frame.draws) {
        const std::vector<Orion::Vertex>& mesh = *draw.surface.mesh;
        glm::mat4 inverse                      = glm::inverse(draw.model);
        glm::vec3 origin(inverse * glm::vec4(eye, 1));
        glm::vec3 ray(inverse * glm::vec4(-outward, 0));
        for (size_t i = 0; i < mesh.size(); i += 3) {
            glm::vec2 barycentric;
            float distance = 0.0f;
            if (glm::intersectRayTriangle(
                    origin, ray, mesh[i].position, mesh[i + 1].position, mesh[i + 2].position, barycentric, distance)
                && (distance >= 0))
                hits.push_back(distance);
        }
    }
    std::ranges::sort(hits);
    return hits;
}

/// @brief Detect competing depth surfaces.
/// @details Probes exposed details for coincident or excessively close layers.
TEST_F(DeckWalk, ExposedSurfacesDoNotCompeteForDepth)
{
    const Orion::Frame frame = extract(draft, { });
    // Cast short rays into the finished ship, including contacts between
    // assemblies. Skip buried joints and sample away from triangle diagonals.
    auto check = [&](const char* detail, glm::vec3 point, glm::vec3 outward, float clearance = .001f) {
        SCOPED_TRACE(detail);
        glm::vec3 eye           = point + outward * .5f;
        std::vector<float> hits = surfaceIntersections(frame, eye, outward);
        ASSERT_FALSE(hits.empty());
        EXPECT_NEAR(hits.front(), .5f, .03f);
        if (hits.size() > 1) {
            EXPECT_GT(hits[1] - hits[0], clearance);
        }
    };
    constexpr glm::vec3 up { 0, 1, 0 }, starboard { 1, 0, 0 }, aft { 0, 0, 1 };
    check("Wheelhouse floor", { 12.1f, 3.2f, -25 }, up);
    check("Bridge stair landing", { 12.6f, 3.2f, -22.02f }, up);
    check("Flight deck stair landing", { 10.71f, 0, -6.98f }, up);
    check("Stair side panel", { 10.1f, -2.566f, -9.92f }, -starboard);
    check("Catapult track end", { 6.31f, .095f, -35.5f }, aft);
    check("Centreline under wing shadow", { .04f, .036f, 20.15f }, up);
    check("Swordfish fuselage roundel", { 5.495f, 1.429f, 23.945f }, starboard, .03f);
    check("Swordfish wing roundel", { 10.45f, 3.96f, 19.69f }, up, .03f);
    // Sample both sides of the boiler casing below the drum centre and
    // the turbine end plates where the horizontal flange meets them.
    for (float side : { -1.f, 1.f }) {
        check("Boiler casing", { -4.57f, -19.98f, -21 + side * 2.4f }, side * aft, .015f);
        check("Turbine end", { -4.07f, -20.21f, side < 0 ? 14.04f : 18.72f }, side * aft, .009f);
    }
    check("Boiler drum above casing", { -4.57f, -19.05f, -23.38f }, -aft);
    check("Boiler dial", { -4.91f, -19.6f, -23.53f }, -aft);
    check("Reduction gear", { -4.04f, -19.93f, 22.14f }, aft);
    check("Lower bunk frame", { -4.115f, -12.65f, -55.1f }, aft);
    for (float level : { -5.18f, -10.36f }) {
        check("Hangar door jamb", { 7.76f, level + 2.55f, 21.21f }, starboard);
        check("Gallery paint", { 7.72f, level + .75f, 3 }, starboard, .015f);
        check("Gallery scuttle", { 11.83f, level + 1.73f, 9.05f }, -starboard, .03f);
    }
    check("Island scuttle", { 9.4f, 1.87f, -5.96f }, -starboard, .03f);
    check("Island lettering", { 9.47f, 2.57f, -9.18f }, -starboard, .015f);
    check("Sea at the edge of the waves", { 229, -17, 190.54f }, up, .16f);
}

/// @brief Compare the two hangar sections with the illustrated carrier.
/// @details Probe the starboard casing, clear outer lobby, wing store and raised fire screen.
TEST_F(DeckWalk, UptakesAndHangarStores)
{
    for (const char* key : { "Upper gallery", "Lower gallery" }) {
        float eye = key == std::string_view("Upper gallery") ? -3.53f : -8.71f;
        EXPECT_TRUE(crosses(key, { 8, eye, -16 }, { 9.7f, eye, -16 }));
        EXPECT_FALSE(crosses(key, { -8, eye, -16 }, { -9.7f, eye, -16 }));
        EXPECT_FALSE(crosses(key, { 10, eye, -28 }, { 10, eye, 10 }));
        EXPECT_TRUE(crosses(key, { 2, eye + 2.4f, 51 }, { 2, eye + 2.4f, 53 }));
        // The folded upper wing must pass under the raised curtain.
        EXPECT_FALSE(crosses(key, { 2, eye + 2.35f, 51 }, { 2, eye + 2.35f, 53 }));
        EXPECT_FALSE(crosses(key, { 2, eye, 51 }, { 2, eye, 53 }));
    }
    for (float station : { -24.f, -20.f, -16.f, -12.f, -6.f, 6.f }) {
        EXPECT_TRUE(
            crosses("Ship accommodation", { 8.06f, -11.9f, station + .07f }, { 8.06f, -10.72f, station + .07f }))
            << station;
        EXPECT_TRUE(crosses("Lower gallery", { 8, -8.71f, station }, { 9.7f, -8.71f, station })) << station;
    }
    // Keep the 4 m folded envelope clear below the store and the spread tips below the pipes.
    EXPECT_FALSE(crosses("Upper gallery", { 2, -1.18f, -9.5f }, { 2, -1.18f, -.5f }));
    for (float side : { -1.f, 1.f }) {
        EXPECT_FALSE(crosses("Upper gallery", { side * 6.84f, -1.5f, 6 }, { side * 6.84f, -1.18f, 6 }));
        EXPECT_FALSE(crosses("Lower gallery", { side * 6.5f, -6.7f, -14 }, { side * 6.5f, -6.36f, -14 }));
    }
    EXPECT_TRUE(crosses("Upper gallery", { .3f, -1.6f, -5 }, { .3f, -.9f, -5 }));
    EXPECT_FALSE(crosses("Lower gallery", { .3f, -6.78f, -5 }, { .3f, -6.08f, -5 }));
}

/// @brief Check the section's different crew spaces.
/// @details Probe a bath rim, cabin partition and store shelf at separate stations.
TEST_F(DeckWalk, CrewFittingsFollowStation)
{
    EXPECT_TRUE(crosses("Ship accommodation", { 6, -12.62f, 15 }, { 6, -12.62f, 16 }));
    EXPECT_FALSE(crosses("Ship accommodation", { 6, -12.4f, 16 }, { 6, -12.9f, 16 }));
    EXPECT_TRUE(crosses("Ship accommodation", { -6, -11.5f, 33 }, { -6, -11.5f, 35 }));
    EXPECT_TRUE(crosses("Ship accommodation", { 7.9f, -12.2f, 57 }, { 7.9f, -11.8f, 57 }));
}

/// @brief Check the working width of the starboard lobby.
/// @details Walk along the casing, try to enter it and step through the next doorway.
TEST_F(DeckWalk, UptakeStopsWalkerButLeavesLobbyOpen)
{
    approachIsland();
    walk(forward, 424);
    walk(port, 34);
    EXPECT_NEAR(walk(forward, 96).z, -16, 0.05);
    EXPECT_NEAR(walk(port, 60).x, 9.84, 0.04);
    walk(forward, 560);
    EXPECT_NEAR(walk(port, 160).x, 5.84, 0.05);
}

/// @brief Listen for turbine noise through successive decks and rooms.
/// @details Sample the port aisle at both engine sets, check the follow
/// camera and sea state, and remove machinery without affecting the surf.
TEST_F(DeckWalk, EngineRumble)
{
    auto listen = [&](glm::vec3 eye, float state = 1) {
        session.stop();
        draft.at(1).transform.position                         = eye;
        draft.at(1).scripts.front().parameters.at("Sea state") = state;
        session.play(draft, registry);
        session.pause(true);
        session.step({ });
        return session.world().at(24).ambience->mix;
    };
    session.step({ });
    const Orion::Entity& plant = session.world().at(24);
    ASSERT_TRUE(plant.ambience);
    ASSERT_TRUE(plant.ambience->loop);
    EXPECT_NE(plant.ambience->loop, session.world().ambience);
    EXPECT_FALSE(draft.at(24).ambience);
    double energy = 0;
    for (float sample : *plant.ambience->loop)
        energy += sample * sample;
    EXPECT_GT(energy / plant.ambience->loop->size(), 0.001);
    Orion::AmbientMix deck       = listen({ -8, 1.65f, 18 });
    Orion::AmbientMix hangar     = listen({ -8, -3.53f, 18 });
    Orion::AmbientMix messMix    = listen({ -8, -11.51f, 18 });
    Orion::AmbientMix galleryMix = listen({ -8, -17.35f, 18 });
    Orion::AmbientMix pumps      = listen({ -8, -20.45f, -40 });
    Orion::AmbientMix boilers    = listen({ -8, -20.45f, -12 });
    Orion::AmbientMix engines    = listen({ -8, -20.45f, 18 });
    EXPECT_GT(deck.gain, 0);
    EXPECT_LT(deck.gain, .1f * engines.gain);
    EXPECT_LT(deck.gain, hangar.gain);
    EXPECT_LT(hangar.gain, messMix.gain);
    EXPECT_LT(messMix.gain, galleryMix.gain);
    EXPECT_LT(galleryMix.gain, engines.gain);
    EXPECT_LT(pumps.gain, boilers.gain);
    EXPECT_LT(boilers.gain, engines.gain);
    EXPECT_GT(engines.brightness, deck.brightness);
    EXPECT_GT(listen({ -8, -20.45f, 32 }).gain, boilers.gain);
    EXPECT_EQ(listen({ -8, -20.45f, 18 }, 0), engines);
    session.step({ 0, -1, 0 });
    EXPECT_EQ(session.world().at(24).ambience->mix, engines);
    session.stop();
    draft.at(24).enabled = false;
    session.play(draft, registry);
    session.pause(true);
    session.step({ });
    EXPECT_FALSE(session.world().at(24).ambience);
    EXPECT_TRUE(session.world().ambience);
}

/// @brief Follow the port companionways into the machinery spaces.
/// @details Visit the forward generators, boilers and aft turbines, test the machinery
/// collision boundaries and return to the crew deck by the same stairs.
TEST_F(DeckWalk, MachineryRoundTrip)
{
    portGallery();
    EXPECT_NEAR(walk(forward, 1600).y, -14.35, 0.02); // Main deck at -20 m.
    EXPECT_NEAR(walk(forward, 400).y, -17.35, 0.02); // Lower gallery at -30 m.
    glm::vec3 bottom = walk(forward, 400);
    EXPECT_NEAR(bottom.y, -20.45, 0.02);
    EXPECT_NEAR(bottom.z, -40, 0.04);
    walk(-port, 80); // Follow the port aisle clear of the stair casing.
    EXPECT_NEAR(walk(-forward, 760).z, -21, 0.05);
    glm::vec3 boiler = walk(-port, 200);
    EXPECT_LT(boiler.x, -6.5);
    EXPECT_GT(boiler.x, -7.7);
    walk(port, 240);
    EXPECT_NEAR(walk(-port, 116).x, -7.7, .15);
    EXPECT_NEAR(walk(-forward, 1560).z, 18, 0.06);
    EXPECT_LT(walk(-port, 220).x, -6);
    walk(port, 240);
    walk(-port, 100);
    EXPECT_NEAR(walk(forward, 2320).z, -40, .08);
    walk(port, 200);
    walk(-port, 28);
    EXPECT_NEAR(walk(-forward, 1600).y, -11.51, 0.02);
}

/// @brief Verify the dry volume and stair headroom below the crew spaces.
/// @details Trace all three descents, the lower gallery opening and its guard.
/// Check the sea still surrounds the ship outside the casing.
TEST_F(DeckWalk, DryMachinerySpaces)
{
    EXPECT_FALSE(crosses("North Atlantic", { -10, -15, -25 }, { -10, -20, -25 }));
    EXPECT_TRUE(crosses("North Atlantic", { -15, -15, -25 }, { -15, -20, -25 }));
    for (float z : { -35.f, -21.f, 18.f }) {
        EXPECT_FALSE(crosses("North Atlantic", { 1, -15, z }, { 1, -20, z }));
    }
    ASSERT_GT(extent("Machinery spaces").z, 80);
    for (glm::vec3 p : { glm::vec3(-10, -11.51, -12), glm::vec3(-10, -14.35, -22), glm::vec3(-10, -17.35, -32) }) {
        float drop = orion::exactEqual(p.z, -12) ? 2.84f : orion::exactEqual(p.z, -22) ? 3.f : 3.1f;
        for (const Orion::Draw& draw : extract(draft, { }).draws) {
            glm::mat4 inverse = glm::inverse(draw.model);
            glm::vec3 from(inverse * glm::vec4(p, 1));
            glm::vec3 to(inverse * glm::vec4(p - glm::vec3(0, drop, 6), 1));
            EXPECT_FALSE(crosses(draw.surface.key.c_str(), from, to)) << draw.surface.key;
        }
    }
    EXPECT_FALSE(crosses("Machinery spaces", { -2.5f, -18, 16 }, { -2.5f, -20, 16 }));
    EXPECT_TRUE(crosses("Machinery spaces", { -8, -18, 16 }, { -8, -20, 16 }));
    EXPECT_TRUE(crosses("Machinery spaces", { -8, -18.52f, 16 }, { -6, -18.52f, 16 }));
}

/// @brief Check access and containment around the open machinery well.
/// @details Follow the port gallery aft and try to walk through its rail. Probe the
/// intermediate boiler divisions and the forward fuel risers separately.
TEST_F(DeckWalk, MachineryGalleryAndBoilerDivisions)
{
    portGallery();
    walk(forward, 2000);
    walk(-port, 80);
    EXPECT_NEAR(walk(-forward, 1200).z, 0, 0.05);
    EXPECT_NEAR(walk(-port, 100).x, -7.3f, .04f);
    for (float z : { -16.5f, -7.5f, 1.5f }) {
        EXPECT_TRUE(crosses("Machinery spaces", { 2, -20.5f, z - .4f }, { 2, -20.5f, z + .4f }));
        EXPECT_FALSE(crosses("Machinery spaces", { -8, -20.5f, z - .4f }, { -8, -20.5f, z + .4f }));
    }
    EXPECT_TRUE(crosses("Machinery spaces", { 5.3f, -20.5f, -35 }, { 6.3f, -20.5f, -35 }));
}

/// @brief Check the fire bays and the daylight boundary independently of the GL driver.
/// @details Sample the bow aperture and the corresponding closed lower wall, and verify both pendant rows.
TEST_F(DeckWalk, FireBayLighting)
{
    Orion::Surface floor = registry.surface("Upper hangar");
    ASSERT_TRUE(floor.details);
    const std::vector<Orion::Interior>& rooms = floor.details->interiors;
    ASSERT_GE(rooms.size(), 4u);
    for (int i : { 0, 2 }) {
        const Orion::Interior& room = rooms[static_cast<unsigned long>(i)];
        EXPECT_FLOAT_EQ(room.high.z, rooms[static_cast<unsigned long>(i + 1)].low.z);
        // Retain at least 95% of the direct light over a 25 m lift-to-aircraft sightline.
        EXPECT_GT(room.extinction, 0.f);
        if (i == 0) {
            EXPECT_GT(std::exp(-25.f * room.extinction), .95f);
        }
        int n         = room.resolution;
        glm::vec3 bow = room.faces[static_cast<unsigned long>(4 * n * n + n * n / 2 + n / 2)];
        EXPECT_GT(bow.r, bow.b);
        if (i == 0) {
            ASSERT_EQ(room.daylight.size(), room.faces.size());
            float opening = room.daylight[static_cast<unsigned long>(4 * n * n + n * n / 2 + n / 2)].x;
            EXPECT_GT(opening, 0.f);
            EXPECT_LT(opening, 1.f);
        } else
            EXPECT_TRUE(room.daylight.empty());
        for (float x : { -3.45f, 3.45f })
            EXPECT_TRUE(crosses(static_cast<bool>(i) ? "Lower gallery" : "Upper gallery", { x, room.low.y + 4, 15 },
                { x, room.low.y + 4.85f, 15 }));
    }
}

/// @brief Exercise the optional hangar walkthrough in a separate player configuration.
/// @details Probe the doors, lift deck height, camera start and overhead lightmap.
TEST_F(DeckWalk, PortalConfiguration)
{
    const char* option = std::getenv("COURAGEOUS_HANGAR");
    if (!static_cast<bool>(option)) {
        EXPECT_NEAR(walk(glm::vec3(0), 1).y, 1.65f, .01f);
        return;
    }
    std::string_view mode(option);
    bool lowered = mode == "lifts";
    EXPECT_NEAR(walk(glm::vec3(0), 1).y, -3.53f, .01f);
    Orion::View start = extract(session.world(), { }).view;
    EXPECT_GT(start.target.x, start.eye.x);
    EXPECT_EQ(start.target.z > start.eye.z, mode == "closed");
    Orion::Frame frame = extract(session.world(), { });
    EXPECT_EQ(frame.apertures.x, mode == "bow" ? 1 : 0);
    int leaves = 0;
    for (const Orion::Draw& item : frame.draws) {
        if (item.surface.key != "Bow shutter")
            continue;
        ++leaves;
        EXPECT_FLOAT_EQ(std::abs(item.model[3].x), mode == "bow" ? 6.f : 2.f);
    }
    EXPECT_EQ(leaves, 2);
    EXPECT_TRUE(crosses("Lower gallery", { 1, -8, 101 }, { 1, -8, 102 }));
    for (Orion::Id id : { 4u, 5u })
        EXPECT_NEAR(session.world().at(id).transform.position.y, lowered ? -5.18f : 0.f, .001f);
    const Orion::Interior& room = registry.surface("Upper hangar").details->interiors.front();
    int n                       = room.resolution;
    int index                   = 3 * n * n + int(n * 48.f / 118) * n + n / 2;
    glm::vec3 sun
        = glm::vec3(.73f, .87f, 1) * glm::dot(room.daylight[static_cast<unsigned long>(index)], frame.apertures);

    glm::vec3 ceiling = room.faces[static_cast<unsigned long>(index)] + sun;
    EXPECT_EQ(ceiling.b > ceiling.r, lowered);
}

/// @brief Bow shutter.
/// @details Locate the shutter in the live hierarchy.
/// @param live Input live.
/// @return Shutter identity or zero.
static Orion::Id bowShutter(const Orion::World& live)
{
    Orion::Id door = 0;
    for (const auto& [id, entity] : live.entities()) {
        if (entity.surface.has_value() && (entity.surface->key == "Bow shutter"))
            door = id;
    }
    return door;
}

/// @brief Check silent drives.
/// @details Confirm the stationary shutter and lift start silent.
/// @param door Whether the drive operates the shutter.
/// @param live Input live.
static void checkSilentDrives(const Orion::Id& door, const Orion::World& live)
{
    ASSERT_NE(door, 0u);
    EXPECT_FALSE(live.at(4).ambience);
    EXPECT_FALSE(live.at(door).ambience);
}

/// @brief Listen to simultaneous lift and shutter movement.
/// @details Change listener position at the same stroke, reverse the doors,
/// and require exactly one attenuated arrival impact per drive.
TEST_F(DeckWalk, DriveSound)
{
    auto start = [&](glm::vec3 eye) {
        session.stop();
        draft.at(1).transform.position = eye;
        session.play(draft, registry);
        session.pause(true);
        session.step({ });
    };
    start({ 0, 1.65f, -18 });
    const Orion::World& live = session.world();
    Orion::Id door           = bowShutter(live);
    ASSERT_NO_FATAL_FAILURE(checkSilentDrives(door, live));
    press(7, 1);
    ASSERT_TRUE(live.at(4).ambience);
    ASSERT_TRUE(live.at(5).ambience);
    ASSERT_TRUE(live.at(door).ambience);
    Orion::AmbientLayer slow = *live.at(4).ambience;
    EXPECT_NE(slow.loop, live.at(door).ambience->loop);
    press(0, 89);
    float distantDoor = live.at(door).ambience->mix.gain;
    EXPECT_GT(live.at(4).ambience->mix.gain, 5 * live.at(5).ambience->mix.gain);
    EXPECT_GT(live.at(4).ambience->mix.rate, slow.mix.rate);
    EXPECT_GT(live.at(4).ambience->mix.gain, slow.mix.gain);
    press(1, 1);
    EXPECT_TRUE(live.at(door).ambience);
    EXPECT_TRUE(live.sounds.empty());
    press(0, 89);
    EXPECT_FALSE(live.at(door).ambience);
    ASSERT_EQ(live.sounds.size(), 1u);
    float distantStop = live.sounds.front().gain;
    press(0, 120);
    EXPECT_FALSE(live.at(4).ambience);
    EXPECT_FALSE(live.at(5).ambience);
    ASSERT_EQ(live.sounds.size(), 2u);
    EXPECT_GT(live.sounds[0].gain, 5 * live.sounds[1].gain);
    press(0, 1);
    EXPECT_TRUE(live.sounds.empty());
    press(6, 1);
    EXPECT_TRUE(live.at(4).ambience);
    EXPECT_TRUE(live.at(5).ambience);
    start({ 0, -3.53f, -62 });
    press(1, 90);
    ASSERT_TRUE(session.world().at(door).ambience);
    EXPECT_GT(session.world().at(door).ambience->mix.gain, 3 * distantDoor);
    press(0, 90);
    ASSERT_EQ(session.world().sounds.size(), 1u);
    EXPECT_GT(session.world().sounds.front().gain, 3 * distantStop);
}

/// @brief Reverse independent actuators and ride a platform during Play.
/// @details Start on the forward platform, check simultaneous motion, landing stops and session isolation.
TEST_F(DeckWalk, LiveMachinery)
{
    session.stop();
    draft.at(1).transform.position = { 0, 1.65f, -18 };
    session.play(draft, registry);
    session.pause(true);
    session.step({ }, Orion::Controls { .actions = 3 });
    walk({ }, 59);
    const Orion::World& live = session.world();
    EXPECT_GT(live.apertures.x, 0);
    EXPECT_LT(live.apertures.x, 1);
    EXPECT_GT(live.apertures.y, 0);
    EXPECT_LT(live.apertures.y, 1);
    EXPECT_FLOAT_EQ(live.apertures.z, 0);
    EXPECT_LT(live.at(4).transform.position.y, 0);
    EXPECT_NEAR(live.at(1).transform.position.y, live.at(4).transform.position.y + 1.65f, .001f);
    session.step({ }, Orion::Controls { .actions = 5 });
    walk({ }, 360);
    EXPECT_EQ(live.apertures, glm::vec3(1, 1, 1));
    EXPECT_NEAR(live.at(1).transform.position.y, -3.53f, .04f);
    session.step({ }, Orion::Controls { .actions = 2 });
    walk({ }, 360);
    EXPECT_NEAR(live.at(1).transform.position.y, 1.65f, .001f);
    EXPECT_EQ(live.apertures, glm::vec3(1, 0, 1));
    session.stop();
    EXPECT_FLOAT_EQ(draft.at(4).transform.position.y, 0);
    session.play(draft, registry);
    session.advance(Orion::Step::seconds, { });
    EXPECT_EQ(session.world().apertures, glm::vec3(1, 0, 0));
}

/// @brief Stop a closing door before trapping the walking camera.
/// @details The doorway clears again when the operator reverses travel.
TEST_F(DeckWalk, DoorObstruction)
{
    session.stop();
    draft.at(1).transform.position = { 0, -3.53f, -65.92f };
    session.play(draft, registry);
    session.pause(true);
    session.step({ }, Orion::Controls { .actions = 1 });
    walk({ }, 300);
    EXPECT_GE(session.world().apertures.x, .075f);
    EXPECT_LT(session.world().apertures.x, .2f);
    for (const auto& [id, entity] : session.world().entities()) {
        if (entity.surface.has_value() && (entity.surface->key == "Bow shutter")) {
            EXPECT_FALSE(entity.ambience);
        }
    }
    EXPECT_TRUE(session.world().sounds.empty());
    session.step({ }, Orion::Controls { .actions = 1 });
    walk({ }, 300);
    EXPECT_FLOAT_EQ(session.world().apertures.x, 1);
}

/// @brief Ride both stepped lifts through both hangars and back.
/// @details Check the opening, independent lower stroke, reversal and landing audio.
TEST_F(DeckWalk, ThreeLiftStops)
{
    for (int i : { 0, 1 }) {
        float z      = static_cast<bool>(i) ? 84.8f : -18.f;
        unsigned key = 2u << static_cast<unsigned>(i);
        for (const char* mesh : { "Upper hangar", "Lower gallery", "Upper gallery" }) {
            for (float x : { 1.1f, 5.85f, 6.5f })
                EXPECT_FALSE(crosses(mesh, { x, -10.25f, z }, { x, -.1f, z })) << mesh << x;
        }
        EXPECT_TRUE(crosses("Upper hangar", { 5, -6, z - 6 }, { 5, -4, z - 6 }));
        session.stop();
        draft.at(1).transform.position = { 0, 1.65f, z };
        session.play(draft, registry);
        session.pause(true);
        const Orion::World& live = session.world();
        press(key, 300);
        EXPECT_NEAR(live.at(1).transform.position.y, -3.53f, .001f);
        press(key, 150, true);
        EXPECT_NEAR(live.at(1).transform.position.y, -6.108f, .001f);
        EXPECT_TRUE(live.at(static_cast<Orion::Id>(4 + i)).ambience);
        EXPECT_FLOAT_EQ(live.apertures[i + 1], 1);
        press(key, 150);
        EXPECT_NEAR(live.at(1).transform.position.y, -3.53f, .001f);
        press(key, 300, true);
        EXPECT_NEAR(live.at(1).transform.position.y, -8.686f, .001f);
        EXPECT_NEAR(live.at(static_cast<Orion::Id>(4 + i)).transform.position.y, -10.336f, .001f);
        EXPECT_FALSE(live.at(static_cast<Orion::Id>(4 + i)).ambience);
        EXPECT_EQ(live.sounds.size(), 1u);
        EXPECT_NEAR(walk(forward, 320).y, -8.71f, .001f);
        EXPECT_NEAR(walk(-forward, 320).y, -8.686f, .001f);
        press(key, 300);
        EXPECT_NEAR(live.at(1).transform.position.y, -3.53f, .001f);
        press(key, 300);
        EXPECT_NEAR(live.at(1).transform.position.y, 1.65f, .001f);
    }
}

/// @brief Guard the intermediate landing from either direction.
/// @details Entry is possible only with the platform stopped at the upper hangar.
TEST_F(DeckWalk, UpperLiftOpening)
{
    session.stop();
    draft.at(1).transform.position = { 0, -3.53f, -8 };
    session.play(draft, registry);
    session.pause(true);
    EXPECT_GT(walk(forward, 180).z, -10.5f);
    press(2, 300);
    press(2, 300, true);
    EXPECT_GT(walk(forward, 180).z, -10.5f);
    press(2, 300);
    EXPECT_LT(walk(forward, 180).z, -13);
}

/// @brief Hold a descending lift above a walker until the footprint clears.
/// @details Walking out allows automatic completion. The vacated opening stops a flight-deck approach.
TEST_F(DeckWalk, LiftClearance)
{
    session.stop();
    draft.at(1).transform.position = { 0, -8.71f, -18 };
    session.play(draft, registry);
    session.pause(true);
    press(2, 300);
    press(2, 1, true);
    walk({ }, 330);
    float stalled = (-5.18f - session.world().at(4).transform.position.y) / 5.156f;
    EXPECT_GT(stalled, .45f);
    EXPECT_LT(stalled, .6f);
    EXPECT_FALSE(session.world().at(4).ambience);
    EXPECT_TRUE(session.world().sounds.empty());
    EXPECT_NEAR(walk({ 0, 0, 1 }, 340).y, -8.71f, .001f);
    EXPECT_TRUE(session.world().at(4).ambience);
    walk({ }, 180);
    EXPECT_NEAR(session.world().at(4).transform.position.y, -10.336f, .001f);
    session.stop();
    draft.at(1).transform.position = { 0, 1.65f, -8 };
    session.play(draft, registry);
    session.pause(true);
    session.step({ }, Orion::Controls { .actions = 2 });
    EXPECT_GT(walk({ 0, 0, -1 }, 300).z, -10.5f);
}

}
} // namespace Courageous
