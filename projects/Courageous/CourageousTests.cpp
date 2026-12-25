#include "CourageousTestFixture.h"

/// @file
/// @brief Check the carrier layout, sightlines and island routes.

namespace Courageous {
namespace {

/// @brief Check the offshore view from the banked flight path.
/// @details Follow the same water material from the ship past the turn to the horizon.
TEST_F(DeckWalk, OffshoreWater)
{
    const Orion::Surface ocean = registry.surface("North Atlantic");
    unsigned tile              = 0;
    for (const Orion::Vertex& v : *ocean.mesh)
        if ((v.opacity < 1) && static_cast<bool>(v.detail))
            tile = v.detail;
    ASSERT_NE(tile, 0u);
    ASSERT_EQ(ocean.details->waterLayer, tile);
    int offshore = 0;
    int horizon  = 0;
    for (const Orion::Vertex& v : *ocean.mesh) {
        float range = std::hypot(v.position.x, v.position.z);
        if ((v.position.y < -16) && (v.position.y > -18) && (range > 260) && (range < 1000)) {
            ASSERT_EQ(v.detail, tile);
            ASSERT_LT(v.unlit, .95f);
            ASSERT_LT(v.opacity, 1);
            ++offshore;
        }
        if ((range > 1200) && (v.detail == tile) && (v.unlit > .98f))
            ++horizon;
    }
    EXPECT_GT(offshore, 500);
    EXPECT_GT(horizon, 100);
}

/// @brief Record bow wash and wake markers for a single ocean vertex.
/// @details Accumulates presence of translucent foam along the bow and stern wake zones.
/// @param vertex Ocean surface vertex under inspection.
/// @param bowWash Updated flag for bow wash foam presence.
/// @param wake Updated flag for stern wake foam presence.
static void classifyWakeFoam(const Orion::Vertex& vertex, bool& bowWash, bool& wake)
{
    if ((vertex.opacity < 1) && (vertex.tint.r > .33f) && (std::abs(vertex.position.x) < 20)) {
        bowWash = bowWash || ((orion::exactEqual(vertex.position.z, -90)) && (std::abs(vertex.position.x) >= 12));
        wake    = wake
            || ((vertex.position.z > 130) && (vertex.position.z < 150) && (orion::exactEqual(vertex.position.x, 0)));
    }
}

/// @brief Check the water around the moving carrier.
/// @details Require partial coverage near the hull while the sky remains opaque.
TEST_F(DeckWalk, Underway)
{
    int translucent = 0;
    bool bowWash    = false;
    bool wake       = false;
    for (const Orion::Vertex& vertex : *registry.mesh("North Atlantic")) {
        if (vertex.position.y > 0) {
            EXPECT_EQ(vertex.opacity, 1);
        } else if ((vertex.opacity > 0) && (vertex.opacity < 1)) {
            ++translucent;
        } else {
            // Opaque or fully transparent submerged vertices are ignored.
        }
        classifyWakeFoam(vertex, bowWash, wake);
    }
    EXPECT_GT(translucent, 1000);
    EXPECT_TRUE(bowWash);
    EXPECT_TRUE(wake);
    glm::vec3 eye               = walk({ }, 1);
    const Orion::World& runtime = session.world();
    const Orion::Surface& sea   = *runtime.at(14).surface;
    float initial               = sea.swell.z;
    EXPECT_LT(glm::distance(eye, walk({ }, 59)), .001f);
    EXPECT_NEAR(sea.drift.y * 256, -8, .0001f);
    EXPECT_GT(sea.amplitudes.x, 0);
    EXPECT_GT(std::abs(sea.swell.z - initial + 8 * sea.swell.y), .1f);
    EXPECT_EQ(draft.at(14).surface->drift.y, 0);
    ASSERT_TRUE(runtime.ambience);
    float peak = 0;
    for (float sample : *runtime.ambience)
        peak = std::max(peak, std::abs(sample));
    EXPECT_GT(peak, .02f);
    EXPECT_LT(peak, 1);
    session.stop();
    session.play(draft, registry);
    session.pause(true);
    walk({ }, 1);
    EXPECT_EQ(session.world().at(14).surface->swell.z, initial);
    session.stop();
    draft.at(14).enabled = false;
    session.play(draft, registry);
    session.pause(true);
    walk({ }, 1);
    EXPECT_FALSE(session.world().ambience);
}

/// @brief Follow the long swell without changing the deck walking frame.
/// @details Compare the Atlantic and camera with the deck over a full cycle,
/// then replay in calm and heavy seas to check scaling and limits.
TEST_F(DeckWalk, SwellResponse)
{
    glm::vec3 start = walk({ }, 0);
    glm::vec3 peak(0), trough(0), previous(0);
    for (int i = 0; i < 720; ++i) {
        session.step(i < 60 ? forward : glm::vec3(0));
        const Orion::Entity& ocean = session.world().at(14);
        glm::vec3 angles           = ocean.transform.rotation;
        peak                       = glm::max(peak, angles);
        trough                     = glm::min(trough, angles);
        if (i > 0) {
            ASSERT_LT(glm::distance(previous, angles), .025f);
        }
        previous = angles;
        glm::vec3 pivot(ocean.transform.matrix() * glm::vec4(0, -17, 0, 1));
        ASSERT_LT(glm::distance(pivot, glm::vec3(0, -17, 0)), .0001f);
        ASSERT_GT(angles.x * std::cos(ocean.surface->swell.z), -.0001f);
        ASSERT_LT(angles.z * std::cos(ocean.surface->swell.z + .4f), .0001f);
    }
    EXPECT_GT(peak.x, .15f);
    EXPECT_LT(trough.x, -.15f);
    EXPECT_GT(peak.z, .5f);
    EXPECT_LT(trough.z, -.5f);
    Orion::View view = extract(session.world(), { }).view;
    EXPECT_NEAR(view.eye.y, start.y, 0.001);
    EXPECT_NEAR(view.eye.z, start.z - 1.5f, 0.001);
    EXPECT_GT(std::abs(view.up.x), .0005f);
    EXPECT_EQ(draft.at(14).transform.rotation, glm::vec3(0));
    auto replay = [&](float state) {
        session.stop();
        draft.at(1).scripts.front().parameters["Sea state"] = state;
        session.play(draft, registry);
        session.pause(true);
        session.step({ });
        return session.world().at(14).transform.rotation;
    };
    EXPECT_EQ(replay(-1), glm::vec3(0));
    EXPECT_EQ(session.world().at(14).surface->amplitudes, glm::vec2(0));
    EXPECT_EQ(extract(session.world(), { }).view.up.x, 0);
    glm::vec3 normal = replay(1);
    glm::vec3 rough  = replay(2);
    EXPECT_NEAR(session.world().at(14).surface->amplitudes.x, 0.96f, 0.001);
    EXPECT_GT(std::abs(rough.z), std::abs(normal.z));
    EXPECT_LT(std::abs(rough.z), 2.f);
    EXPECT_LT(std::abs(rough.x), .6f);
    EXPECT_EQ(replay(10), rough);
}

/// @brief Listen to the same sea from exposed and enclosed locations.
/// @details Compare sea states, descend the island stairs, then probe hangar
/// openings and confirm that switching to follow mode preserves the listener.
TEST_F(DeckWalk, SurfExposure)
{
    auto listen = [&](glm::vec3 eye, float state = 1) {
        session.stop();
        draft.at(1).transform.position                         = eye;
        draft.at(1).scripts.front().parameters.at("Sea state") = state;
        session.play(draft, registry);
        session.pause(true);
        session.step({ });
        return session.world().ambientMix;
    };
    glm::vec3 start(-4, 1.65f, 40);
    Orion::AmbientMix calm   = listen(start, 0);
    Orion::AmbientMix normal = listen(start);
    Orion::AmbientMix rough  = listen(start, 2);
    EXPECT_GT(calm.gain, 0);
    EXPECT_LT(calm.gain, normal.gain);
    EXPECT_LT(normal.gain, rough.gain);
    EXPECT_LT(calm.brightness, rough.brightness);
    EXPECT_LE(rough.gain, 1);
    EXPECT_LT(listen({ 11, 4.85f, -26 }).gain, normal.gain);
    EXPECT_GT(listen({ 0, -3.53f, -95 }).gain, .8f * normal.gain);
    EXPECT_GT(listen({ 0, -8.71f, 99 }).gain, .4f * normal.gain);
    Orion::AmbientMix bow = listen({ 0, -3.53f, -62 });
    press(1, 181);
    EXPECT_LT(session.world().ambientMix.gain, bow.gain * .4f);
    Orion::AmbientMix rail = listen({ 10.85f, 1.65f, -7 });
    EXPECT_GT(rail.gain, normal.gain);
    const Orion::World& live                       = session.world();
    std::shared_ptr<const std::vector<float>> loop = live.ambience;
    float previous                                 = rail.gain;
    for (int i = 0; i < 240; ++i) {
        session.step(forward);
        ASSERT_LT(std::abs(live.ambientMix.gain - previous), .02f);
        previous = live.ambientMix.gain;
    }
    Orion::AmbientMix hangar = live.ambientMix;
    EXPECT_LT(hangar.gain, .16f * normal.gain);
    EXPECT_LT(hangar.brightness, .2f * normal.brightness);
    session.step({ 0, -1, 0 });
    EXPECT_EQ(live.ambientMix, hangar);
    EXPECT_EQ(live.ambience, loop);
    EXPECT_LT(listen({ -10, -11.51f, 0 }).gain, hangar.gain);
}

/// @brief Check that sunlight reaches Courageous and its shadow reaches the Atlantic.
/// @details Sample the mesh materials for the enclosing sky, nearby waves and solid ship assemblies.
TEST_F(DeckWalk, ShipShadowsReachTheWater)
{
    int waves                  = 0;
    int sky                    = 0;
    int litSky                 = 0;
    const Orion::Surface ocean = registry.surface("North Atlantic");
    ASSERT_TRUE(ocean.details);
    EXPECT_LT(ocean.details->diffuseFill, 1.f);
    EXPECT_TRUE(std::ranges::any_of(*ocean.mesh, [&](const Orion::Vertex& v) {
        return (v.position.y > 0) && (v.detail != 0) && (v.detail == ocean.details->skyLayer);
    }));
    for (const Orion::Vertex& v : *registry.mesh("North Atlantic")) {
        if (v.position.y > 0) {
            ++sky;
            if (v.unlit < 1)
                ++litSky;
        }
        if ((std::abs(v.position.x) < 60) && (std::abs(v.position.z) < 120) && (v.position.y < -16) && (v.unlit < 1))
            ++waves;
    }
    EXPECT_GT(waves, 0);
    EXPECT_GT(sky, 0);
    EXPECT_EQ(litSky, 0);
    for (const char* key : { "Courageous hull", "Flight deck", "Swordfish" }) {
        EXPECT_TRUE(std::ranges::any_of(*registry.mesh(key),
            [](const Orion::Vertex& v) { return (v.unlit < 1) && orion::exactEqual(v.opacity, 1); }));
    }
    checkTyreClearance();
}

/// @brief Check continuous reflections across round fittings.
/// @details Find the long pipe in the gallery and check that its side normals
/// point radially outwards at both corners of each segment.
TEST_F(DeckWalk, RoundPipeNormalsFollowTheRadius)
{
    const std::vector<Orion::Vertex>& galleryVertices = *registry.mesh("Upper gallery");
    int triangles                                     = 0;
    for (size_t i = 0; i < galleryVertices.size(); i += 3) {
        auto [fore, aft] = std::minmax(
            { galleryVertices[i].position.z, galleryVertices[i + 1].position.z, galleryVertices[i + 2].position.z });
        if ((aft - fore < 160) || (std::abs(galleryVertices[i].position.x - 6.84f) > .09f))
            continue;
        for (size_t j = i; j < i + 3; ++j) {
            const Orion::Vertex& v = galleryVertices[j];
            glm::vec3 radial       = v.position - glm::vec3(6.84f, -1.065f, v.position.z);
            EXPECT_NEAR(glm::dot(radial, v.normal), .086f, .0001f);
        }
        ++triangles;
    }
    EXPECT_GT(triangles, 0);
}

/// @brief Trace lamp rays.
/// @details Keep the nearest opaque intersection and its emission state.
/// @param local Input local.
/// @param source Input source.
/// @param nearest Updated nearest.
/// @param luminous Updated luminous.
/// @param triangle Input triangle.
static void traceLampRays(const std::array<glm::vec3, 7>& local, glm::vec3 source, std::array<float, 7>& nearest,
    std::array<bool, 7>& luminous, const Orion::Vertex* triangle)
{
    const Orion::Vertex &a = triangle[0], &b = triangle[1], &c = triangle[2];
    for (size_t j = 0; j < local.size(); ++j) {
        glm::vec3 ray  = local[j];
        glm::vec3 from = j == 0 ? source - ray : source;
        glm::vec2 uv;
        float t = 0.0f;
        if (glm::intersectRayTriangle(from, ray, a.position, b.position, c.position, uv, t) && (t > 0)
            && (t < nearest[j])) {
            nearest[j] = t;
            luminous[j]
                = (orion::exactEqual(a.unlit, 1)) && (orion::exactEqual(b.unlit, 1)) && (orion::exactEqual(c.unlit, 1));
        }
    }
}

/// @brief Lamp probe directions.
/// @details Offset rays from shared face diagonals.
/// @return Seven local test directions.
static constexpr std::array<glm::vec3, 7> lampProbeDirections()
{
    // Aim just off the shared diagonal of the two triangles forming each horizontal face.
    constexpr std::array rays { glm::vec3(.01f, .3f, 0), glm::vec3(.01f, .09f, 0), glm::vec3(-.01f, .09f, 0),
        glm::vec3(.8f, .04f, 0), glm::vec3(-.8f, .04f, 0), glm::vec3(0, .04f, .8f), glm::vec3(0, .04f, -.8f) };
    return rays;
}

/// @brief Locate each working lamp inside a visible ceiling fitting.
/// @details Trace from below to the luminous diffuser and from the source towards the ceiling.
/// Shallow rays check the sides of the shade as well as the backing directly overhead.
TEST_F(DeckWalk, InteriorLightsHaveVisibleDiffusersAndSolidShades)
{
    press(0, 1);
    const Orion::Frame frame = extract(session.world(), { });
    ASSERT_EQ(frame.lights.size(), 8u);
    for (const Orion::PointLight& lamp : frame.lights) {
        glm::vec3 p = lamp.position;
        SCOPED_TRACE(testing::Message() << "Lamp at " << p.x << ", " << p.y << ", " << p.z);
        constexpr std::array rays = lampProbeDirections();
        std::array<float, rays.size()> nearest;
        nearest.fill(2);
        std::array<bool, rays.size()> luminous { };
        for (const Orion::Draw& draw : frame.draws) {
            const std::vector<Orion::Vertex>& mesh = *draw.surface.mesh;
            glm::mat4 inverse                      = glm::inverse(draw.model);
            glm::vec3 source(inverse * glm::vec4(p, 1));
            // Skip triangles outside the height range of the short probes.
            std::array<glm::vec3, rays.size()> local;
            float low  = source.y;
            float high = source.y;
            for (size_t j = 0; j < rays.size(); ++j) {
                local[j] = glm::mat3(inverse) * rays[j];
                float y  = source.y + (j == 0 ? -local[j].y : local[j].y);
                low      = std::min(low, y);
                high     = std::max(high, y);
            }
            for (size_t i = 0; i < mesh.size(); i += 3) {
                const Orion::Vertex& a = mesh[i];
                const Orion::Vertex& b = mesh[i + 1];
                const Orion::Vertex& c = mesh[i + 2];
                if ((std::min({ a.position.y, b.position.y, c.position.y }) > high)
                    || (std::max({ a.position.y, b.position.y, c.position.y }) < low))
                    continue;
                if ((a.opacity < 1) || (b.opacity < 1) || (c.opacity < 1))
                    continue;
                traceLampRays(local, source, nearest, luminous, &mesh[i]);
            }
        }
        EXPECT_TRUE(luminous[0]);
        EXPECT_GT(nearest[0], .6f);
        EXPECT_LT(nearest[0], 1.f);
        for (size_t j = 1; j < rays.size(); ++j) {
            EXPECT_LT(nearest[j], 1.f) << "Unshielded ray " << j;
            EXPECT_GT(nearest[j] * glm::length(rays[j]), .02f) << "Housing inside the shadow near plane on ray " << j;
            EXPECT_FALSE(luminous[j]) << "No solid housing on ray " << j;
        }
    }
}

/// @brief Verify ship scale.
/// @details Measures the world-space bounds of registered assemblies against their dimensions in metres.
TEST_F(DeckWalk, DimensionsInMetres)
{
    glm::vec3 hull = extent("Courageous hull");
    EXPECT_NEAR(hull.z, 239.8014, 0.01);
    EXPECT_NEAR(hull.x, 27.5844, 0.01);
    glm::vec3 deck = extent("Flight deck");
    EXPECT_NEAR(deck.x, 28.0416, 0.01);
    EXPECT_NEAR(deck.z, 183.0648, 0.01);
    for (const char* name : { "Upper hangar", "Lower hangar" }) {
        glm::vec3 floor = extent(name);
        EXPECT_NEAR(floor.z, 167.64, 0.01);
        EXPECT_NEAR(floor.x, 15.24, 0.01);
    }
    glm::vec3 lift = extent("Aircraft lift");
    EXPECT_NEAR(lift.x, 13.4, 0.01);
    EXPECT_NEAR(lift.z, 14.6304, 0.01);
}

/// @brief Verify both stepped lifts against the 1935 plan.
/// @details Probe the flush surfaces in world coordinates. Each sample must belong to the platform
/// or the surrounding boards exclusively, including the unequal bow and stern shoulders.
TEST_F(DeckWalk, SteppedLiftWells)
{
    const Orion::Frame frame = extract(draft, { });
    auto check               = [&](float x, float z, bool platform) {
        SCOPED_TRACE(testing::Message() << "X=" << x << ", Z=" << z);
        int lifts  = 0;
        int boards = 0;
        for (const Orion::Draw& draw : frame.draws) {
            if (draw.surface.key != "Aircraft lift" && draw.surface.key != "Flight deck")
                continue;
            glm::vec3 origin(glm::inverse(draw.model) * glm::vec4(x, 1, z, 1));
            const std::vector<Orion::Vertex>& mesh = *draw.surface.mesh;
            for (size_t i = 0; i < mesh.size(); i += 3) {
                glm::vec2 uv;
                float distance = 0.0f;
                if (glm::intersectRayTriangle(origin, glm::vec3(0, -1, 0), mesh[i].position, mesh[i + 1].position,
                        mesh[i + 2].position, uv, distance)
                    && (std::abs(distance - 1) < .001f))
                    ++(draw.surface.key == "Aircraft lift" ? lifts : boards);
            }
        }
        EXPECT_EQ(lifts, int(platform));
        EXPECT_EQ(boards, int(!platform));
    };
    for (float z : { -18.f, 84.8f }) {
        for (float side : { -1.f, 1.f }) {
            check(side * 2.17f, z - 7.2f, true);
            check(side * 3.21f, z - 6, false);
            check(side * 6.56f, z - 5, true);
            check(side * 6.56f, z + 3.5f, true);
            check(side * 5.21f, z + 4, false);
            check(side * 3.91f, z + 7.2f, true);
            check(side * 1.21f, z + 7.5f, false);
        }
    }
}

/// @brief Check the 1935 plan silhouette.
/// @details Compare the centre and shoulders of the round-down, landing ring and masthead in metres.
TEST_F(DeckWalk, CarrierProfile)
{
    const std::vector<Orion::Vertex>& deck = *registry.mesh("Flight deck");
    float shoulder                         = 0;
    bool ring                              = false;
    for (const Orion::Vertex& vertex : deck) {
        glm::vec3 p = vertex.position;
        if (std::abs(p.x) > 13)
            shoulder = std::min(shoulder, p.z);
        if ((p.y > .04f) && (p.y < .05f) && (std::abs(p.x) < .01f) && (std::abs(p.z - 60.5f) < .3f))
            ring = true;
    }
    EXPECT_NEAR(shoulder, -70.8f, .6f);
    EXPECT_TRUE(ring);
    // The port shoulder stops the walker short of the centreline limit.
    EXPECT_NEAR(walk(forward, 4800).z, -74.88f, .05f);
    EXPECT_NEAR(walk(-port, 160).x, 0, .04f);
    EXPECT_NEAR(walk(forward, 80).z, -75.2f, .04f);
    const std::vector<Orion::Vertex>& island = *registry.mesh("Island");
    glm::vec3 mast
        = std::ranges::max_element(island, { }, [](const Orion::Vertex& v) { return v.position.y; })->position;
    EXPECT_NEAR(mast.y, 31.5f, .2f);
    EXPECT_NEAR(mast.z, -28, .2f);
}

/// @brief Keep both former port stairwells flush with the flight deck.
/// @details Check the planking and walk over the former rails and openings.
TEST_F(DeckWalk, ClearPortDeck)
{
    walk(port, 240);
    for (float z : { 25.f, -35.f }) {
        EXPECT_TRUE(crosses("Flight deck", { -10, .1f, z }, { -10, -.1f, z }));
        glm::vec3 eye = walk(forward, z > 0 ? 800 : 2400);
        EXPECT_NEAR(eye.y, 1.65f, .01f);
        EXPECT_NEAR(eye.z, z - 5, .05f);
    }
}

/// @brief Verify the forward island door and compact bridge.
/// @details Check the old cut-out, rounded jamb and bridge footprint at eye height.
TEST_F(DeckWalk, ForwardIslandEntrance)
{
    EXPECT_TRUE(crosses("Island", { 9, 1, -3 }, { 10, 1, -3 }));
    EXPECT_FALSE(crosses("Island", { 9, 1, -25 }, { 10, 1, -25 }));
    EXPECT_TRUE(crosses("Island", { 9, 2.11f, -24.44f }, { 10, 2.11f, -24.44f }));
    EXPECT_FALSE(crosses("Island", { 8, 0, -25 }, { 8, 7, -25 }));
    EXPECT_TRUE(crosses("Island", { 12, 3.4f, -30 }, { 12, 3, -30 }));
}

/// @brief Check the automatic hinged leaf from both sides.
/// @details Sample partial travel, closure, passage and reset in the authored world.
TEST_F(DeckWalk, IslandDoorSwing)
{
    session.stop();
    ASSERT_TRUE(draft.contains(25));
    draft.at(1).transform.position = { 8, 1.65f, -25 };
    session.play(draft, registry);
    session.pause(true);
    const Orion::Transform& door = session.world().at(25).transform;
    EXPECT_FLOAT_EQ(door.rotation.y, 0);
    walk({ }, 20);
    EXPECT_GT(door.rotation.y, 0);
    EXPECT_LT(door.rotation.y, 90);
    walk({ }, 40);
    EXPECT_FLOAT_EQ(door.rotation.y, 90);
    EXPECT_NEAR(walk(-port, 200).x, 13, .04f);
    walk({ }, 60);
    EXPECT_FLOAT_EQ(door.rotation.y, 0);
    EXPECT_NEAR(walk(port, 200).x, 8, .04f);
    EXPECT_FLOAT_EQ(door.rotation.y, 90);
    session.stop();
    EXPECT_FLOAT_EQ(draft.at(25).transform.rotation.y, 0);
}

/// @brief Reverse the door when a sailor turns away.
/// @details Retreat across the closing threshold before full travel and confirm a smooth return.
TEST_F(DeckWalk, IslandDoorReversal)
{
    session.stop();
    draft.at(1).transform.position = { 7.1f, 1.65f, -25 };
    session.play(draft, registry);
    session.pause(true);
    walk({ }, 10);
    const Orion::Transform& door = session.world().at(25).transform;
    walk(port, 18);
    float partial = door.rotation.y;
    EXPECT_GT(partial, 0);
    EXPECT_LT(partial, 90);
    walk({ }, 1);
    EXPECT_LT(door.rotation.y, partial);
    EXPECT_GT(door.rotation.y, partial - 4);
    walk({ }, 40);
    EXPECT_EQ(door.rotation.y, 0);
}

/// @brief Stop a swinging leaf against a walker standing inside the island.
/// @details Resume when the walker retreats, then close on leaving the approach zone.
TEST_F(DeckWalk, IslandDoorObstruction)
{
    session.stop();
    draft.at(1).transform.position = { 10.6f, 1.65f, -25 };
    session.play(draft, registry);
    session.pause(true);
    walk({ }, 60);
    const Orion::Transform& door = session.world().at(25).transform;
    float stopped                = door.rotation.y;
    EXPECT_GT(stopped, 0);
    EXPECT_LT(stopped, 90);
    walk({ }, 30);
    EXPECT_EQ(door.rotation.y, stopped);
    walk(-port, 60);
    EXPECT_EQ(door.rotation.y, 90);
    walk(-port, 60);
    walk({ }, 40);
    EXPECT_EQ(door.rotation.y, 0);
}

/// @brief Walk through the inboard island entrance.
/// @details Check the doorway, stair slope and return to the open deck.
TEST_F(DeckWalk, IslandDescent)
{
    EXPECT_FALSE(crosses("Island", { 9, 1.65f, -25 }, { 11, 1.65f, -25 }));
    // The island projects beyond the edge of the planking.
    EXPECT_TRUE(crosses("Island", { 14.2f, .2f, -5 }, { 14.2f, -.4f, -5 }));
    EXPECT_FALSE(crosses("Flight deck", { 13.74f, .12f, -7 }, { 13.74f, .01f, -7 }));
    approachIsland();
    EXPECT_NEAR(walk(forward, 280).y, -.94f, .02f);
    EXPECT_NEAR(walk(forward, 144).y, -3.53f, .01f);
    EXPECT_NEAR(walk(-forward, 400).z, -3.6f, .03f);
}

/// @brief Exercise the full vertical walking route.
/// @details Descends from the flight deck to the mess and returns through the same deck levels.
TEST_F(DeckWalk, WalkAllTheWayDownAndBack)
{
    glm::vec3 spawn = walk({ }, 0);
    EXPECT_NEAR(spawn.y, 1.65, 0.001);
    approachIsland();
    glm::vec3 midway = walk(forward, 280);
    EXPECT_NEAR(midway.y, 1.65 - 2.59, 0.02);
    glm::vec3 blocked = walk(port, 120);
    EXPECT_NEAR(blocked.x, midway.x, 1);
    EXPECT_NEAR(blocked.y, midway.y, 0.01);
    EXPECT_NEAR(walk(forward, 144).y, 1.65 - 5.18, 0.01);
    walk(-port, 16); // Centre on the stair again.
    EXPECT_NEAR(walk(forward, 656).z, -30, 0.04);
    EXPECT_NEAR(walk(port, 834).x, -10, 0.05);
    EXPECT_NEAR(walk(forward, 400).z, -40, 0.04);
    EXPECT_NEAR(walk(forward, 400).y, 1.65 - 10.36, 0.01);
    EXPECT_NEAR(walk(forward, 400).y, 1.65 - 13.16, 0.01);
    EXPECT_NEAR(walk(-forward, 800).y, -3.53f, 0.01);
    walk(-forward, 400);
    walk(-port, 834);
    EXPECT_NEAR(walk(-forward, 1080).y, spawn.y, 0.01);
    session.stop();
    EXPECT_EQ(extract(draft, { }).view.eye, spawn);
}

/// @brief Connect the island to the aft port stairs and machinery route.
/// @details Pass the workshop on the outboard side of the well before turning forward.
TEST_F(DeckWalk, IslandToAftStairs)
{
    approachIsland();
    EXPECT_NEAR(walk(forward, 1080).z, -30, 0.04);
    EXPECT_NEAR(walk(port, 894).x, -11.5f, 0.04);
    EXPECT_NEAR(walk(-forward, 2000).z, 20, 0.04);
    walk(-port, 60);
    EXPECT_NEAR(walk(forward, 800).y, -11.51f, 0.01);
}

/// @brief Check walking boundaries.
/// @details Attempts vertical travel and movement beyond the deck edge.
TEST_F(DeckWalk, CannotFlyOrWalkOffTheEdge)
{
    glm::vec3 spawn = walk({ }, 0);
    EXPECT_EQ(walk({ 0, 1, 0 }, 120), spawn);
    glm::vec3 edge = walk(port, 600);
    EXPECT_LT(edge.x, -13);
    EXPECT_GT(edge.x, -14);
    EXPECT_NEAR(walk(-port, 1800).x, 13.7, .15);
    glm::vec3 aft = walk(-forward, 3200);
    EXPECT_GT(aft.z, 80);
    EXPECT_LT(aft.z, 108);
}

/// @brief Check camera orientation and speed.
/// @details Exercises movement after turning, faster travel and the vertical look clamp.
TEST_F(DeckWalk, HeadingFastTravelAndLookLimits)
{
    glm::vec3 start = walk({ }, 0);
    session.step({ }, { { 90, 120 } });
    for (int i = 0; i < 60; ++i)
        session.step(forward, { { }, true });
    Orion::View view = extract(session.world(), { }).view;
    EXPECT_NEAR(view.eye.x, start.x + 4, 0.001);
    EXPECT_NEAR(view.eye.z, start.z, 0.001);
    EXPECT_NEAR(view.eye.y, start.y, 0.001);
    EXPECT_NEAR(view.target.y - view.eye.y, std::sin(glm::radians(85.f)), 0.001);
    session.step({ }, { { 0, -180 } });
    view = extract(session.world(), { }).view;
    EXPECT_NEAR(view.target.y - view.eye.y, -std::sin(glm::radians(85.f)), 0.001);
}

/// @brief Enter the island and climb inside the casing.
/// @details Walk around the hangar well, climb to the bridge and return through the same door.
TEST_F(DeckWalk, InternalBridge)
{
    EXPECT_FALSE(crosses("Island", { 12.5f, 1.65f, -16 }, { 12.5f, 4.85f, -22 }));
    EXPECT_TRUE(crosses("Island", { 10, 4.85f, -23 }, { 10, 4.85f, -21 }));
    enterIsland();
    EXPECT_NEAR(walk(forward, 340).y, 4.85f, .01f);
    EXPECT_NEAR(walk(-forward, 340).z, -14.5f, .03f);
    walk(port, 66);
    walk(forward, 420);
    EXPECT_NEAR(walk(port, 134).x, 7.5f, .03f);
}

}
} // namespace Courageous
