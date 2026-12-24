#define GLM_ENABLE_EXPERIMENTAL
#include "Geometry.h"
#include <algorithm>
#include <array>
#include <cstdlib>
#include <glm/gtx/intersect.hpp>
#include <gtest/gtest.h>
#include <orion/Character.h>
#include <orion/Frame.h>
#include <orion/Project.h>

/// @file
/// @brief Check the carrier layout, sightlines and first-person walking routes.

namespace Courageous {

namespace {
    /// @brief Exercise the walkable carrier in a paused simulation.
    /// @details Each test receives its own loaded ship, registered meshes and deterministic step clock.
    class DeckWalk : public testing::Test {
    protected:
        /// @brief Prepare a fresh carrier fixture.
        /// @details Registers the extension, loads the authored project and pauses a new session before movement.
        void SetUp() override
        {
            extendProject(registry);
            draft = loadProject(COURAGEOUS_WORLD, registry);
            session.play(draft, registry);
            session.pause(true);
        }

        /// @brief Trigger one action and wait in simulation time.
        /// @details Apply the mask only on the first tick, keeping the walker stationary.
        /// @param mask Number key bits or zero for no action.
        /// @param ticks Positive number of fixed steps including the press.
        /// @param shift Hold Shift on the action tick.
        void press(unsigned mask, int ticks, bool shift = false)
        {
            session.step({ }, Orion::Controls { .fast = shift, .actions = mask });
            for (int i = 1; i < ticks; ++i)
                session.step({ });
        }

        /// @brief Walk for a fixed number of ticks.
        /// @details Samples the active camera after applying the same movement vector at every step.
        /// @param input Movement axes in the camera frame.
        /// @param ticks Number of fixed updates to run.
        /// @return Final eye position in metres.
        glm::vec3 walk(glm::vec3 input, int ticks)
        {
            for (int i = 0; i < ticks; ++i)
                session.step(input);
            return extract(session.world(), { }).view.eye;
        }

        /// @brief Enter the island and reach the shared landing.
        /// @details Pass the parked aircraft before crossing to starboard.
        void enterIsland()
        {
            walk(forward, 2600);
            EXPECT_NEAR(walk(-port, 594).x, 10.85f, .03f);
            EXPECT_NEAR(walk(-forward, 420).z, -14.5f, .03f);
            walk(-port, 66);
        }

        /// @brief Reach the head of the hangar stairs.
        /// @details Bypass the well on the outboard side and turn back towards the bow.
        void approachIsland()
        {
            enterIsland();
            walk(-forward, 460);
            EXPECT_NEAR(walk(port, 66).x, 10.85f, .03f);
        }

        /// @brief Start a below-decks check in the upper port gallery.
        /// @details Restart on level plating just aft of the selected stairs.
        /// @param z Longitudinal position in metres.
        void portGallery(float z = 20)
        {
            session.stop();
            draft.at(1).transform.position = { -10, -3.53f, z };
            session.play(draft, registry);
            session.pause(true);
        }

        /// @brief Measure the first matching assembly.
        /// @details Transforms all corners to world coordinates and records a test failure if the mesh is absent.
        /// @param name Registry mesh name.
        /// @return Axis-aligned dimensions in metres, or a zero vector after failure.
        glm::vec3 extent(std::string name) const
        {
            for (const Orion::Draw& draw : extract(draft, { }).draws) {
                if (draw.surface.key != name)
                    continue;
                glm::vec3 low(1e6);
                glm::vec3 high = -low;
                for (Orion::Vertex vertex : *draw.surface.mesh) {
                    glm::vec3 p(draw.model * glm::vec4(vertex.position, 1));
                    low = glm::min(low, p);
                    high = glm::max(high, p);
                }
                return high - low;
            }
            ADD_FAILURE() << "Missing mesh " << name;
            return { };
        }

        /// @brief Test a segment against a registered ship assembly.
        /// @details Tests triangle interiors in mesh coordinates, excluding segment endpoints.
        /// @param key Registered mesh name.
        /// @param from Start position in metres.
        /// @param to End position in metres.
        /// @return Whether any face crosses the segment.
        bool crosses(const char* key, glm::vec3 from, glm::vec3 to) const
        {
            const std::vector<Orion::Vertex>& mesh = *registry.mesh(key);
            for (size_t i = 0; i < mesh.size(); i += 3) {
                glm::vec2 uv;
                float distance;
                if (glm::intersectRayTriangle(from, to - from, mesh[i].position, mesh[i + 1].position,
                        mesh[i + 2].position, uv, distance)
                    && distance > 0 && distance < 1)
                    return true;
            }
            return false;
        }

        /// @brief Check a sightline through the island.
        /// @details Intersects the finite segment with the mesh and checks the interpolated opacity at every
        /// crossing.
        /// @param from Start of the test segment in metres.
        /// @param to End of the test segment in metres.
        /// @param expected Required number of translucent crossings.
        void expectIslandPanes(glm::vec3 from, glm::vec3 to, int expected)
        {
            SCOPED_TRACE(testing::Message() << "Island at X=" << to.x << ", Y=" << to.y << ", Z=" << to.z);
            const std::vector<Orion::Vertex>& mesh = *registry.mesh("Island");
            int hits = 0;
            for (size_t i = 0; i < mesh.size(); i += 3) {
                glm::vec2 uv;
                float distance;
                if (!glm::intersectRayTriangle(from, to - from, mesh[i].position,
                        mesh[i + 1].position, mesh[i + 2].position, uv, distance)
                    || distance < 0 || distance > 1)
                    continue;
                ++hits;
                float opacity = mesh[i].opacity * (1 - uv.x - uv.y) + mesh[i + 1].opacity * uv.x + mesh[i + 2].opacity * uv.y;
                EXPECT_GT(opacity, 0.f);
                EXPECT_LT(opacity, .6f);
            }
            EXPECT_EQ(hits, expected);
        }

        /// @brief Check tyre clearance.
        /// @details Limit the area of horizontal faces at deck height.
        void checkTyreClearance()
        {
            // Allow the narrow tyre treads, but no broad horizontal faces at deck level.
            const std::vector<Orion::Vertex>& aircraft = *registry.mesh("Swordfish");
            int patches = 0;
            for (size_t i = 0; i < aircraft.size(); i += 3) {
                glm::vec3 a = aircraft[i].position, b = aircraft[i + 1].position, c = aircraft[i + 2].position;
                if (std::abs(a.y) < .03f && b.y == a.y && c.y == a.y
                    && std::max({ glm::distance(a, b), glm::distance(b, c), glm::distance(c, a) }) > .4f)
                    ++patches;
            }
            EXPECT_EQ(patches, 0);
        }

        /// @brief Check brace seats.
        /// @details Probe forward and aft of each diagonal cap.
        /// @param mesh Geometry used for this operation.
        /// @param faces Input faces.
        /// @param ends Input ends.
        /// @param level Input level.
        static void checkBraceSeats(const std::vector<Orion::Vertex>& mesh, const std::vector<size_t>& faces, const std::vector<glm::vec3>& ends, float level)
        {
            // The post, beam or mounting plate must enclose the probe, with
            // a face just forward and just aft of it.
            auto enclosed = [&](glm::vec3 p) {
                bool fore = false, aft = false;
                for (size_t i : faces) {
                    glm::vec3 a = mesh[i].position;
                    if (std::abs(a.z - p.z) > .25f)
                        continue;
                    glm::vec2 uv;
                    float distance;
                    if (!glm::intersectRayTriangle(p, forward, a, mesh[i + 1].position, mesh[i + 2].position, uv, distance))
                        continue;
                    fore |= distance > 0;
                    aft |= distance < 0;
                }
                return fore && aft;
            };
            for (glm::vec3 p : ends) {
                EXPECT_TRUE(enclosed(p)) << "Unseated brace at " << p.x << ", " << p.y << ", " << p.z;
                if (level < 0 && p.y < level + 4.4f) {
                    EXPECT_TRUE(enclosed({ p.x, level + .001f, p.z })) << "Post above deck at " << p.x << ", " << p.z;
                }
            }
        }

        /// @brief Check sortie release.
        /// @details Follow payload detachment, splash and return to deck.
        /// @param live Input live.
        /// @param pose Input pose.
        /// @param store Input store.
        /// @param spray Input spray.
        void checkSortieRelease(const Orion::World& live, const Orion::Transform& pose, const Orion::Id& store, const Orion::Id& spray)
        {
            press(0, 15 * 60 - 1);
            EXPECT_LT(pose.position.x, -150);
            EXPECT_TRUE(live.visible(store));
            EXPECT_EQ(live.parent(store), 0u);
            EXPECT_LT(live.matrix(store)[3].y, pose.position.y - 3);
            press(0, 90);
            EXPECT_FALSE(live.visible(store));
            EXPECT_TRUE(live.visible(spray));
            EXPECT_NEAR(live.matrix(spray)[3].y, -17, 4);
            press(0, 17 * 60);
            EXPECT_FALSE(live.visible(spray));
            EXPECT_GT(pose.position.z, 100);
            EXPECT_GT(pose.position.y, 0);
            press(0, 6 * 60);
            EXPECT_FLOAT_EQ(pose.position.y, 0);
            EXPECT_LT(pose.position.z, 55);
            press(0, 3 * 60);
            EXPECT_LT(pose.position.x + 6.935f, 6.75f);
            press(0, 3 * 60);
        }

        /// @brief Check trouser flare.
        /// @details Compare hem and knee widths.
        /// @param hem Updated hem.
        /// @param knee Updated knee.
        void checkTrouserFlare(float& hem, float& knee)
        {
            for (const Orion::Vertex& v : *registry.mesh("Bell bottoms")) {
                if (v.position.y < -.77f)
                    hem = std::max(hem, std::abs(v.position.x));
                if (std::abs(v.position.y + .42f) < .04f)
                    knee = std::max(knee, std::abs(v.position.x));
            }
            EXPECT_GT(knee, .06f);
            EXPECT_GT(hem, knee);
            EXPECT_LT(hem, .093f);
        }

        /// @brief Check shoe proportions.
        /// @details Measure the pair of shoes in the walking pose.
        void checkShoeProportions()
        {
            int shoes = 0;
            for (const Orion::Draw& draw : extract(session.world(), { }).draws) {
                if (draw.surface.key != "Deck shoe")
                    continue;
                ++shoes;
                float sole = 1;
                for (const Orion::Vertex& v : *draw.surface.mesh)
                    sole = std::min(sole, (draw.model * glm::vec4(v.position, 1)).y);
                EXPECT_NEAR(sole, 0, .001f);
            }
            EXPECT_EQ(shoes, 2);
        }

        /// @brief Check camera stride.
        /// @details Keep footfall timing across camera changes.
        /// @tparam StartFn Callable for start.
        /// @param start Input start.
        /// @param deck Input deck.
        /// @param normal Input normal.
        /// @param wood Input wood.
        template <typename StartFn>
        void checkCameraStride(const StartFn& start, glm::vec3 deck, int normal, const std::shared_ptr<const std::vector<float>>& wood)
        {
            start(deck);
            session.step({ 0, -1, 0 });
            for (int tick = 1; tick <= normal; ++tick) {
                session.step(forward);
                EXPECT_EQ(session.world().sounds.size(), tick == normal ? 1u : 0u);
            }
            ASSERT_EQ(session.world().sounds.size(), 1u);
            EXPECT_EQ(session.world().sounds.front().samples, wood);
            int shoes = 0;
            for (const Orion::Draw& draw : extract(session.world(), { }).draws) {
                if (draw.surface.key == "Deck shoe") {
                    ++shoes;
                    EXPECT_NEAR(draw.model[3].y, .09f, .001f);
                }
            }
            EXPECT_EQ(shoes, 2);
            // Change camera during the stride. It must still take a full step.
            session.step({ 0, -1, -1 });
            EXPECT_TRUE(session.world().sounds.empty());
            for (int i = 2; i <= 22; ++i) {
                session.step(forward);
                EXPECT_EQ(session.world().sounds.size(), i == 22 ? 1u : 0u);
            }
            walk({ }, 60);
            EXPECT_TRUE(session.world().sounds.empty());
        }

        Orion::Registry registry; ///< Project meshes and walking behaviour.
        Orion::World draft; ///< Authored carrier project.
        Orion::Simulation session; ///< Paused runtime copy.
        static constexpr glm::vec3 forward { 0, 0, -1 }; ///< Input toward the bow at zero yaw.
        static constexpr glm::vec3 port { -1, 0, 0 }; ///< Input toward port at zero yaw.
    };
}

/// @brief Check the offshore view from the banked flight path.
/// @details Follow the same water material from the ship past the turn to the horizon.
TEST_F(DeckWalk, OffshoreWater)
{
    const Orion::Surface ocean = registry.surface("North Atlantic");
    unsigned tile = 0;
    for (const Orion::Vertex& v : *ocean.mesh)
        if (v.opacity < 1 && v.detail)
            tile = v.detail;
    ASSERT_NE(tile, 0u);
    ASSERT_EQ(ocean.details->waterLayer, tile);
    int offshore = 0, horizon = 0;
    for (const Orion::Vertex& v : *ocean.mesh) {
        float range = std::hypot(v.position.x, v.position.z);
        if (v.position.y < -16 && v.position.y > -18 && range > 260 && range < 1000) {
            ASSERT_EQ(v.detail, tile);
            ASSERT_LT(v.unlit, .95f);
            ASSERT_LT(v.opacity, 1);
            ++offshore;
        }
        if (range > 1200 && v.detail == tile && v.unlit > .98f)
            ++horizon;
    }
    EXPECT_GT(offshore, 500);
    EXPECT_GT(horizon, 100);
}

/// @brief Check the water around the moving carrier.
/// @details Require partial coverage near the hull while the sky remains opaque.
TEST_F(DeckWalk, Underway)
{
    int translucent = 0;
    bool bowWash = false, wake = false;
    for (const Orion::Vertex& vertex : *registry.mesh("North Atlantic")) {
        if (vertex.position.y > 0)
            EXPECT_EQ(vertex.opacity, 1);
        else if (vertex.opacity > 0 && vertex.opacity < 1)
            ++translucent;
        if (vertex.opacity < 1 && vertex.tint.r > .33f && std::abs(vertex.position.x) < 20) {
            bowWash |= vertex.position.z == -90 && std::abs(vertex.position.x) >= 12;
            wake |= vertex.position.z > 130 && vertex.position.z < 150 && vertex.position.x == 0;
        }
    }
    EXPECT_GT(translucent, 1000);
    EXPECT_TRUE(bowWash);
    EXPECT_TRUE(wake);
    glm::vec3 eye = walk({ }, 1);
    const Orion::World& runtime = session.world();
    const Orion::Surface& sea = *runtime.at(14).surface;
    float initial = sea.swell.z;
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
        glm::vec3 angles = ocean.transform.rotation;
        peak = glm::max(peak, angles);
        trough = glm::min(trough, angles);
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
    EXPECT_NEAR(view.eye.y, start.y, .001);
    EXPECT_NEAR(view.eye.z, start.z - 1.5f, .001);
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
    glm::vec3 rough = replay(2);
    EXPECT_NEAR(session.world().at(14).surface->amplitudes.x, .96f, .001);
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
        draft.at(1).transform.position = eye;
        draft.at(1).scripts.front().parameters.at("Sea state") = state;
        session.play(draft, registry);
        session.pause(true);
        session.step({ });
        return session.world().ambientMix;
    };
    glm::vec3 start(-4, 1.65f, 40);
    Orion::AmbientMix calm = listen(start, 0);
    Orion::AmbientMix normal = listen(start);
    Orion::AmbientMix rough = listen(start, 2);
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
    const Orion::World& live = session.world();
    std::shared_ptr<const std::vector<float>> loop = live.ambience;
    float previous = rail.gain;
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
    int waves = 0;
    int sky = 0;
    int litSky = 0;
    const Orion::Surface ocean = registry.surface("North Atlantic");
    ASSERT_TRUE(ocean.details);
    EXPECT_LT(ocean.details->diffuseFill, 1.f);
    EXPECT_TRUE(std::ranges::any_of(*ocean.mesh, [&](const Orion::Vertex& v) { return v.position.y > 0 && v.detail != 0 && v.detail == ocean.details->skyLayer; }));
    for (const Orion::Vertex& v : *registry.mesh("North Atlantic")) {
        if (v.position.y > 0) {
            ++sky;
            if (v.unlit < 1)
                ++litSky;
        }
        if (std::abs(v.position.x) < 60 && std::abs(v.position.z) < 120 && v.position.y < -16 && v.unlit < 1)
            ++waves;
    }
    EXPECT_GT(waves, 0);
    EXPECT_GT(sky, 0);
    EXPECT_EQ(litSky, 0);
    for (const char* key : { "Courageous hull", "Flight deck", "Swordfish" }) {
        EXPECT_TRUE(std::ranges::any_of(*registry.mesh(key), [](const Orion::Vertex& v) { return v.unlit < 1 && v.opacity == 1; }));
    }
    checkTyreClearance();
}

/// @brief Check continuous reflections across round fittings.
/// @details Find the long pipe in the gallery and check that its side normals
/// point radially outwards at both corners of each segment.
TEST_F(DeckWalk, RoundPipeNormalsFollowTheRadius)
{
    const std::vector<Orion::Vertex>& galleryVertices = *registry.mesh("Upper gallery");
    int triangles = 0;
    for (size_t i = 0; i < galleryVertices.size(); i += 3) {
        auto [fore, aft] = std::minmax({ galleryVertices[i].position.z, galleryVertices[i + 1].position.z, galleryVertices[i + 2].position.z });
        if (aft - fore < 160 || std::abs(galleryVertices[i].position.x - 6.84f) > .09f)
            continue;
        for (size_t j = i; j < i + 3; ++j) {
            const Orion::Vertex& v = galleryVertices[j];
            glm::vec3 radial = v.position - glm::vec3(6.84f, -1.065f, v.position.z);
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
static void traceLampRays(const std::array<glm::vec3, 7>& local, glm::vec3 source, std::array<float, 7>& nearest, std::array<bool, 7>& luminous, const Orion::Vertex* triangle)
{
    const Orion::Vertex &a = triangle[0], &b = triangle[1], &c = triangle[2];
    for (size_t j = 0; j < local.size(); ++j) {
        glm::vec3 ray = local[j];
        glm::vec3 from = j == 0 ? source - ray : source;
        glm::vec2 uv;
        float t;
        if (glm::intersectRayTriangle(from, ray, a.position, b.position, c.position, uv, t) && t > 0 && t < nearest[j]) {
            nearest[j] = t;
            luminous[j] = a.unlit == 1 && b.unlit == 1 && c.unlit == 1;
        }
    }
}

/// @brief Lamp probe directions.
/// @details Offset rays from shared face diagonals.
/// @return Seven local test directions.
static constexpr std::array<glm::vec3, 7> lampProbeDirections()
{
    // Aim just off the shared diagonal of the two triangles forming each horizontal face.
    constexpr std::array rays {
        glm::vec3(.01f, .3f, 0), glm::vec3(.01f, .09f, 0), glm::vec3(-.01f, .09f, 0),
        glm::vec3(.8f, .04f, 0), glm::vec3(-.8f, .04f, 0),
        glm::vec3(0, .04f, .8f), glm::vec3(0, .04f, -.8f)
    };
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
            glm::mat4 inverse = glm::inverse(draw.model);
            glm::vec3 source(inverse * glm::vec4(p, 1));
            // Skip triangles outside the height range of the short probes.
            std::array<glm::vec3, rays.size()> local;
            float low = source.y, high = source.y;
            for (size_t j = 0; j < rays.size(); ++j) {
                local[j] = glm::mat3(inverse) * rays[j];
                float y = source.y + (j == 0 ? -local[j].y : local[j].y);
                low = std::min(low, y);
                high = std::max(high, y);
            }
            for (size_t i = 0; i < mesh.size(); i += 3) {
                const Orion::Vertex& a = mesh[i];
                const Orion::Vertex& b = mesh[i + 1];
                const Orion::Vertex& c = mesh[i + 2];
                if (std::min({ a.position.y, b.position.y, c.position.y }) > high
                    || std::max({ a.position.y, b.position.y, c.position.y }) < low)
                    continue;
                if (a.opacity < 1 || b.opacity < 1 || c.opacity < 1)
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
    EXPECT_NEAR(hull.z, 239.8014, .01);
    EXPECT_NEAR(hull.x, 27.5844, .01);
    glm::vec3 deck = extent("Flight deck");
    EXPECT_NEAR(deck.x, 28.0416, .01);
    EXPECT_NEAR(deck.z, 183.0648, .01);
    for (const char* name : { "Upper hangar", "Lower hangar" }) {
        glm::vec3 floor = extent(name);
        EXPECT_NEAR(floor.z, 167.64, .01);
        EXPECT_NEAR(floor.x, 15.24, .01);
    }
    glm::vec3 lift = extent("Aircraft lift");
    EXPECT_NEAR(lift.x, 13.4, .01);
    EXPECT_NEAR(lift.z, 14.6304, .01);
}

/// @brief Verify both stepped lifts against the 1935 plan.
/// @details Probe the flush surfaces in world coordinates. Each sample must belong to the platform
/// or the surrounding boards exclusively, including the unequal bow and stern shoulders.
TEST_F(DeckWalk, SteppedLiftWells)
{
    const Orion::Frame frame = extract(draft, { });
    auto check = [&](float x, float z, bool platform) {
        SCOPED_TRACE(testing::Message() << "X=" << x << ", Z=" << z);
        int lifts = 0, boards = 0;
        for (const Orion::Draw& draw : frame.draws) {
            if (draw.surface.key != "Aircraft lift" && draw.surface.key != "Flight deck")
                continue;
            glm::vec3 origin(glm::inverse(draw.model) * glm::vec4(x, 1, z, 1));
            const std::vector<Orion::Vertex>& mesh = *draw.surface.mesh;
            for (size_t i = 0; i < mesh.size(); i += 3) {
                glm::vec2 uv;
                float distance;
                if (glm::intersectRayTriangle(origin, glm::vec3(0, -1, 0), mesh[i].position,
                        mesh[i + 1].position, mesh[i + 2].position, uv, distance)
                    && std::abs(distance - 1) < .001f)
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
    float shoulder = 0;
    bool ring = false;
    for (const Orion::Vertex& vertex : deck) {
        glm::vec3 p = vertex.position;
        if (std::abs(p.x) > 13)
            shoulder = std::min(shoulder, p.z);
        if (p.y > .04f && p.y < .05f && std::abs(p.x) < .01f && std::abs(p.z - 60.5f) < .3f)
            ring = true;
    }
    EXPECT_NEAR(shoulder, -70.8f, .6f);
    EXPECT_TRUE(ring);
    // The port shoulder stops the walker short of the centreline limit.
    EXPECT_NEAR(walk(forward, 4800).z, -74.88f, .05f);
    EXPECT_NEAR(walk(-port, 160).x, 0, .04f);
    EXPECT_NEAR(walk(forward, 80).z, -75.2f, .04f);
    const std::vector<Orion::Vertex>& island = *registry.mesh("Island");
    glm::vec3 mast = std::ranges::max_element(island, { }, [](const Orion::Vertex& v) { return v.position.y; })->position;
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
    float stopped = door.rotation.y;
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
    EXPECT_NEAR(spawn.y, 1.65, .001);
    approachIsland();
    glm::vec3 midway = walk(forward, 280);
    EXPECT_NEAR(midway.y, 1.65 - 2.59, .02);
    glm::vec3 blocked = walk(port, 120);
    EXPECT_NEAR(blocked.x, midway.x, 1);
    EXPECT_NEAR(blocked.y, midway.y, .01);
    EXPECT_NEAR(walk(forward, 144).y, 1.65 - 5.18, .01);
    walk(-port, 16); // Centre on the stair again.
    EXPECT_NEAR(walk(forward, 656).z, -30, .04);
    EXPECT_NEAR(walk(port, 834).x, -10, .05);
    EXPECT_NEAR(walk(forward, 400).z, -40, .04);
    EXPECT_NEAR(walk(forward, 400).y, 1.65 - 10.36, .01);
    EXPECT_NEAR(walk(forward, 400).y, 1.65 - 13.16, .01);
    EXPECT_NEAR(walk(-forward, 800).y, -3.53f, .01);
    walk(-forward, 400);
    walk(-port, 834);
    EXPECT_NEAR(walk(-forward, 1080).y, spawn.y, .01);
    session.stop();
    EXPECT_EQ(extract(draft, { }).view.eye, spawn);
}

/// @brief Connect the island to the aft port stairs and machinery route.
/// @details Pass the workshop on the outboard side of the well before turning forward.
TEST_F(DeckWalk, IslandToAftStairs)
{
    approachIsland();
    EXPECT_NEAR(walk(forward, 1080).z, -30, .04);
    EXPECT_NEAR(walk(port, 894).x, -11.5f, .04);
    EXPECT_NEAR(walk(-forward, 2000).z, 20, .04);
    walk(-port, 60);
    EXPECT_NEAR(walk(forward, 800).y, -11.51f, .01);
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
    EXPECT_NEAR(view.eye.x, start.x + 4, .001);
    EXPECT_NEAR(view.eye.z, start.z, .001);
    EXPECT_NEAR(view.eye.y, start.y, .001);
    EXPECT_NEAR(view.target.y - view.eye.y, std::sin(glm::radians(85.f)), .001);
    session.step({ }, { { 0, -180 } });
    view = extract(session.world(), { }).view;
    EXPECT_NEAR(view.target.y - view.eye.y, -std::sin(glm::radians(85.f)), .001);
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

/// @brief Check the rounded island outline and sole entrance.
/// @details Probe the inboard wall, rounded shoulders and former aft extension.
TEST_F(DeckWalk, IslandOutline)
{
    for (const Orion::Vertex& v : *registry.mesh("Island"))
        ASSERT_LT(v.position.z, .5f);
    for (float z : { -.5f, -30.5f }) {
        EXPECT_FALSE(crosses("Island", { 9, 1.4f, z }, { 9.9f, 1.4f, z }));
        EXPECT_TRUE(crosses("Island", { 9, 1.4f, z }, { 12, 1.4f, z }));
    }
    for (int z = -28; z <= -2; ++z)
        EXPECT_EQ(crosses("Island", { 9, 1.2f, z }, { 10, 1.2f, z }), z != -25) << z;
    walk(forward, 2120);
    walk(-port, 480);
    glm::vec3 deck = walk(forward, 400);
    EXPECT_NEAR(deck.y, 1.65f, .01f);
    EXPECT_NEAR(deck.z, -23, .04f);
}

/// @brief Check the flight deck fittings against the sailor's 30 cm clearance.
/// @details Approach projecting parts from deck level and cross the low wires and tracks.
TEST_F(DeckWalk, FlightDeckFittingClearance)
{
    auto approach = [&](float x, float z, glm::vec3 direction) {
        session.stop();
        draft.at(1).transform.position = { x, 1.65f, z };
        session.play(draft, registry);
        session.pause(true);
        return walk(direction, 80);
    };
    for (float side : { -1.f, 1.f }) {
        EXPECT_NEAR(approach(side * 11, 36, -side * port).x, side * 11.475f, .026f);
        EXPECT_NEAR(approach(side * 12.1f, 97, forward).z, 96.55f, .026f);
        EXPECT_NEAR(approach(side * 12.1f, 67, -side * port).x, side * 13.72f, .026f);
        EXPECT_NEAR(approach(5 + side * 3, 17.2f, side * port).x, 5 + side * 1.96f, .026f);
    }
    EXPECT_NEAR(approach(0, 37, forward).z, 35, .01f);
    EXPECT_NEAR(approach(5, -50, -port).x, 7, .01f);
    EXPECT_NEAR(approach(8, -5, -port).x, 9.2f, .026f);
    EXPECT_NEAR(approach(12, 1, forward).z, .325f, .026f);
    EXPECT_NEAR(approach(10.85f, -14, -forward).z, -13.337f, .026f);
    EXPECT_NEAR(approach(10.1f, -6, forward).z, -6.663f, .026f);
    EXPECT_NEAR(approach(12.5f, -23, -forward).z, -22.38f, .026f);
    EXPECT_NEAR(approach(13.25f, -15, forward).z, -15.663f, .026f);
}

/// @brief Keep the bridge rail clearance consistent at the bottom landing.
/// @details Descend against the handrail and continue onto the flight deck without sidestepping.
TEST_F(DeckWalk, BridgeRailExit)
{
    session.stop();
    draft.at(1).transform.position = { 12.5f, 1.65f, -13 };
    session.play(draft, registry);
    session.pause(true);
    walk(forward, 160);
    EXPECT_NEAR(walk(-port, 50).x, 12.913f, .026f);
    EXPECT_NEAR(walk(-forward, 160).z, -13, .026f);
}

/// @brief Check aircraft wing clearance.
/// @details Walks into the starboard wing and checks where movement stops.
TEST_F(DeckWalk, AircraftStopsWalkerAtStarboardWing)
{
    walk(-port, 200);
    glm::vec3 wing = walk(forward, 1000);
    EXPECT_GT(wing.z, 19);
    EXPECT_LT(wing.z, 24);
}

/// @brief Walk alongside the folded lower wing and up to its leading edge.
/// @details Start ahead of the aircraft and cross the former rectangular exclusion area.
TEST_F(DeckWalk, FoldedWingClearance)
{
    session.stop();
    draft.at(1).transform.position = { 8.3f, 1.65f, 18 };
    session.play(draft, registry);
    session.pause(true);
    press(8, 180);
    EXPECT_NEAR(walk(-forward, 200).z, 23, .03f);
    EXPECT_NEAR(walk(port, 80).x, 7.99f, .03f);
    EXPECT_NEAR(walk(-port, 40).x, 8.99f, .03f);
}

/// @brief Stop the moving wing short of the sailor and let the sailor walk out.
/// @details The stroke must advance until obstructed and finish automatically after withdrawal.
TEST_F(DeckWalk, WingPausesAtWalker)
{
    session.stop();
    draft.at(1).transform.position = { 9, 1.65f, 23 };
    session.play(draft, registry);
    session.pause(true);
    press(8, 180);
    const Orion::World& live = session.world();
    Orion::Id panel = 0;
    for (const auto& [id, entity] : live.entities())
        if (entity.surface && entity.surface->key == "Swordfish starboard" && live.at(live.parent(id)).transform.position.y == 0)
            panel = id;
    ASSERT_NE(panel, 0u);
    float angle = live.at(panel).transform.rotation.y;
    EXPECT_LT(angle, 0);
    EXPECT_GT(angle, -90);
    press(0, 10);
    EXPECT_FLOAT_EQ(live.at(panel).transform.rotation.y, angle);
    EXPECT_NEAR(walk(-forward, 200).z, 28, .03f);
    press(0, 180);
    EXPECT_FLOAT_EQ(live.at(panel).transform.rotation.y, -90);

    // Walk back into the sweep and withdraw sideways during spreading.
    EXPECT_NEAR(walk(forward, 200).z, 23, .03f);
    press(8, 180);
    EXPECT_GT(live.at(panel).transform.rotation.y, -90);
    EXPECT_LT(live.at(panel).transform.rotation.y, 0);
    EXPECT_NEAR(walk(-port, 160).x, 13, .03f);
    press(0, 180);
    EXPECT_FLOAT_EQ(live.at(panel).transform.rotation.y, 0);
}

/// @brief Check bridge glazing and access.
/// @details Samples finite sightlines through the panes and the open entrance.
TEST_F(DeckWalk, BridgeWindowsHaveSingleSeeThroughPanesAndAnOpenEntrance)
{
    auto probe = [&](glm::vec3 point, glm::vec3 direction, int expected) {
        expectIslandPanes(point - direction * .12f, point + direction * .12f, expected);
    };
    for (int i = 0; i < 8; ++i) {
        float z = -29 + (i + .5f) * .875f;
        probe({ 9.5f, 4.85f, z }, port, 1);
        probe({ 14.5f, 4.85f, z }, -port, 1);
    }
    probe({ 12, 4.85f, -31 }, forward, 1);
    for (float side : { -1.f, 1.f }) {
        for (int i = 0; i < 4; ++i) {
            float angle = (i + .5f) * glm::radians(22.5f);
            glm::vec3 direction(side * std::cos(angle), 0, -std::sin(angle));
            probe(glm::vec3(12 + side * .5f, 4.85f, -29) + 2.f * direction, direction, 1);
        }
    }
    probe({ 12.5f, 4.85f, -22 }, -forward, 0);
}

/// @brief Verify island porthole alignment.
/// @details Traces through both side walls to detect opaque obstructions and extra glazing.
TEST_F(DeckWalk, IslandPortholesGiveAClearViewThroughEachSide)
{
    for (float z = -28; z <= -6; z += 2) {
        for (float x : { 9.3f, 14.7f }) {
            // The two halves of a level sightline must each cross one pane.
            expectIslandPanes({ 12, 1.65f, z + .037f }, { x, 1.65f, z + .037f }, 1);
            // An oblique view must open into the room, clear of any long sleeve.
            expectIslandPanes({ 12, 1.82f, z + .7f }, { x, 1.82f, z }, 1);
        }
    }
}

/// @brief Count porthole hits.
/// @details Distinguish glazing from solid structure along a local ray.
/// @param mesh Geometry used for this operation.
/// @param origin Reference origin.
/// @param ray Input ray.
/// @param glass Updated glass.
/// @param solid Updated solid.
static void countPortholeHits(const std::vector<Orion::Vertex>& mesh, glm::vec3 origin, glm::vec3 ray, int& glass, int& solid)
{
    for (size_t i = 0; i < mesh.size(); i += 3) {
        const Orion::Vertex& a = mesh[i];
        const Orion::Vertex& b = mesh[i + 1];
        const Orion::Vertex& c = mesh[i + 2];
        if (origin.z < std::min({ a.position.z, b.position.z, c.position.z })
            || origin.z > std::max({ a.position.z, b.position.z, c.position.z }))
            continue;
        glm::vec2 uv;
        float distance;
        if (!glm::intersectRayTriangle(origin, ray, a.position, b.position, c.position, uv, distance)
            || distance < 0 || distance > 1.25f)
            continue;
        float opacity = a.opacity * (1 - uv.x - uv.y) + b.opacity * uv.x + c.opacity * uv.y;
        if (opacity > 0 && opacity < .6f)
            ++glass;
        else
            ++solid;
    }
}

/// @brief Verify below-deck sightlines.
/// @details Checks that hull and interior openings coincide at the crew portholes.
TEST_F(DeckWalk, PortholesLookThroughBothWallsAndHull)
{
    // A translucent disc over an intact wall still hides the sea. Trace
    // through the assembled ship to just outside the shell on either side.
    const Orion::Frame frame = extract(draft, { });
    auto probe = [&](float side, float y, float z, bool opening) {
        SCOPED_TRACE(testing::Message() << "Side " << side << ", Y=" << y << ", Z=" << z);
        int glass = 0, solid = 0;
        for (const Orion::Draw& draw : frame.draws) {
            glm::mat4 inverse = glm::inverse(draw.model);
            glm::vec3 origin(inverse * glm::vec4(side * 11.3f, y, z, 1));
            glm::vec3 ray(inverse * glm::vec4(side, 0, 0, 0));
            const std::vector<Orion::Vertex>& mesh = *draw.surface.mesh;
            countPortholeHits(mesh, origin, ray, glass, solid);
        }
        EXPECT_EQ(glass, opening ? 1 : 0);
        if (opening) {
            EXPECT_EQ(solid, 0);
        } else {
            EXPECT_GT(solid, 0);
        }
    };
    for (float side : { -1.f, 1.f }) {
        for (float level : { -5.18f, -10.36f }) {
            for (float z : { -63.f, 9.f, 21.f, 101.f })
                probe(side, level + 1.65f, z + .037f, true);
            probe(side, level + 1.65f, 21.38f, false);
            probe(side, level + 1.93f, 21.26f, false);
        }
        // Include the forward end wall and the two joints in the tapered shell.
        for (float z : { -64.5f, -62.5f, -24.5f, 0.f, 65.5f, 77.5f })
            probe(side, -11.50f, z + .037f, true);
        probe(side, -11.50f, .31f, false);
    }
}

/// @brief Preserve collision at glazed openings.
/// @details Attempts to walk through a bulkhead where the mesh has a porthole.
TEST_F(DeckWalk, PortholeWallsStillStopTheWalker)
{
    for (int ticks : { 0, 480, 840 }) {
        portGallery(21);
        walk(forward, ticks);
        glm::vec3 wall = walk(port, 200);
        EXPECT_NEAR(wall.x, ticks == 840 ? -11.42f : -11.61f, .03f);
        EXPECT_EQ(walk(port, 60), wall);
    }
}

/// @brief Exercise the gallery exits.
/// @details Walks through door openings into the hangar and onto the forward deck.
TEST_F(DeckWalk, GalleryDoorsLeadToHangarAndForecastle)
{
    portGallery(21); // z=21, jamb
    EXPECT_LT(walk(-port, 120).x, -7.9);
    walk(forward, 40);
    EXPECT_NEAR(walk(-port, 320).x, 0, .05);
    walk(-port, 350); // Keep inboard of the island stairs.
    walk(forward, 800);
    EXPECT_NEAR(walk(port, 350).x, 0, .06);
    press(2, 300); // Dock the forward platform to cross the upper well.
    glm::vec3 bow = walk(forward, 5600);
    EXPECT_NEAR(bow.z, -119.54, .04);
    EXPECT_NEAR(bow.y, 1.65 - 5.18, .001);
}

/// @brief Exercise the forward companionways.
/// @details Checks the walking route from the forward stairs into the berth spaces.
TEST_F(DeckWalk, ForwardStairsAndBerthAccess)
{
    portGallery(-40);
    walk(forward, 920); // Forward stair run to the cross-passage at z=-63.
    EXPECT_NEAR(walk({ }, 0).y, 1.65 - 13.16, .001);
    walk(-port, 400);
    EXPECT_NEAR(walk(-forward, 360).x, 0, .1);
    EXPECT_NEAR(walk(port, 200).x, -5, .1);
    walk(port, 60);
    glm::vec3 bunks = walk(forward, 120);
    EXPECT_NEAR(bunks.z, -54.76, .05);
}

/// @brief Check accommodation sign visibility.
/// @details Traces from the passage to the room boards, including the forward berths and mess.
TEST_F(DeckWalk, BerthAndMessSignsAreVisibleFromThePassage)
{
    const std::vector<Orion::Vertex>& mesh = *registry.mesh("Ship accommodation");
    auto check = [&](glm::vec3 eye, glm::vec3 letter) {
        // With the full eye-to-letter vector, a hit at 1 is the sign itself.
        float nearest = 2;
        for (size_t i = 0; i < mesh.size(); i += 3) {
            glm::vec2 uv;
            float distance;
            if (glm::intersectRayTriangle(eye, letter - eye, mesh[i].position,
                    mesh[i + 1].position, mesh[i + 2].position, uv, distance)
                && distance > 0)
                nearest = std::min(nearest, distance);
        }
        EXPECT_NEAR(nearest, 1.f, .001f) << "Sign at X=" << letter.x << ", Z=" << letter.z << " from Z=" << eye.z;
    };
    for (float z = -54; z <= 72; z += 18) {
        for (float side : { -1.f, 1.f }) {
            float span = side < 0 ? .39f : .29f;
            for (float approach : { -3.f, 0.f, 3.f }) {
                glm::vec3 eye(0, -11.51f, z + approach);
                for (float offset : { -span, 0.f, span })
                    check(eye, { side * 1.68f, -10.78f, z + offset });
            }
        }
    }
}

/// @brief Verify the contours of painted capitals.
/// @details Samples horizontal spans at different heights to detect stepped curves and diagonals.
TEST_F(DeckWalk, SignsHaveCurvedAndDiagonalLetterEdges)
{
    // Measure the leftmost painted stroke at successive heights on the C
    // of COURAGEOUS and the A of the hangar's AFT sign.
    auto leftEdge = [&](const char* name, float plane, float y, float right) {
        int axis = right > 0 ? 2 : 0;
        const std::vector<Orion::Vertex>& mesh = *registry.mesh(name);
        float left = 100;
        for (size_t i = 0; i < mesh.size(); i += 3) {
            const Orion::Vertex& first = mesh[i];
            if (std::abs(first.position[2 - axis] - plane) > .001f || first.tint.r < .99f || first.unlit < .7f)
                continue;
            for (int j = 0; j < 3; ++j) {
                glm::vec3 a = mesh[i + j].position, b = mesh[i + (j + 1) % 3].position;
                if ((a.y < y) != (b.y < y))
                    left = std::min(left, right * std::lerp(a[axis], b[axis], (y - a.y) / (b.y - a.y)));
            }
        }
        EXPECT_LT(left, 100) << name;
        return left;
    };
    auto curve = [&](float h) { return leftEdge("Island", 9.47f, 2.55f + h * .107f, 1); };
    auto diagonal = [&](float h) { return leftEdge("Upper gallery", 101.5f, -3.18f + h * .17f, -1); };
    float low = curve(.55f), middle = curve(1.3f), high = curve(2.05f);
    EXPECT_GT(middle - low, .002f);
    EXPECT_GT(high - middle, middle - low);
    float step = diagonal(.35f) - diagonal(-.65f);
    EXPECT_GT(step, .02f);
    EXPECT_NEAR(diagonal(1.35f) - diagonal(.35f), step, .001f);
}

/// @brief Check the raised hangar galleries and overhead framing.
/// @details Probe both sides, clear wing bays, beam webs and the shallow peak of the stern girder.
TEST_F(DeckWalk, HangarSection)
{
    for (const char* key : { "Upper gallery", "Lower gallery" }) {
        bool isUpper = key == std::string_view("Upper gallery");
        float level = isUpper ? -5.18f : -10.36f;
        for (float side : { -1.f, 1.f }) {
            float x = side * 6.85f;
            auto crossesGallery = [&](float z) { return crosses(key, { x, level + 2.4f, z }, { x, level + 3, z }); };
            EXPECT_TRUE(crossesGallery(90));
            EXPECT_FALSE(crossesGallery(isUpper ? 66 : 41));
        }
        auto web = [&](float x) { return crosses(key, { x, level + 4.69f, 92.5f }, { x, level + 4.69f, 93.5f }); };
        EXPECT_TRUE(web(.2f));
        EXPECT_FALSE(web(.5f));
    }
    EXPECT_TRUE(crosses("Flight deck", { 0, -1.8f, 103 }, { 0, -1.8f, 102 }));
    EXPECT_TRUE(crosses("Flight deck", { 6, -3.f, 103 }, { 6, -3.f, 102 }));
}

/// @brief Check the open stern and the structure above it.
/// @details Trace from astern through the lower hangar and its jambs, then probe the overhang
/// truss and the lower quarterdeck independently of the hangar floors.
TEST_F(DeckWalk, OpenSternAndCantilever)
{
    for (float x : { -6.f, .3f, 6.f }) {
        for (const char* key : { "Lower gallery", "Courageous hull", "Flight deck" })
            EXPECT_FALSE(crosses(key, { x, -8.71f, 121 }, { x, -8.71f, 95 })) << key << " X=" << x;
    }
    for (float side : { -1.f, 1.f }) {
        float x = side * 9;
        EXPECT_TRUE(crosses("Lower gallery", { x, -8, 103 }, { x, -8, 101 }));
        EXPECT_TRUE(crosses("Flight deck", { x, -6, 105 }, { x, -.6f, 105 }));
        EXPECT_TRUE(crosses("Flight deck", { side * 4, -1.1f, 108 }, { side * 4, -1.1f, 107 }));
    }
    EXPECT_FALSE(crosses("Courageous hull", { 1, -9, 112 }, { 1, -12, 112 }));
    EXPECT_TRUE(crosses("Courageous hull", { 1, -12, 112 }, { 1, -13.5f, 112 }));
}

/// @brief Approach the open stern from inside the lower hangar.
/// @details Bypass the aircraft via the starboard gallery and stop at the sill above the quarterdeck.
TEST_F(DeckWalk, SternRailStopsWalker)
{
    portGallery();
    walk(forward, 400);
    walk(-port, 800);
    walk(-forward, 3520);
    walk(port, 400);
    glm::vec3 stern = walk(-forward, 300);
    EXPECT_NEAR(stern.x, 0, .05);
    EXPECT_NEAR(stern.y, -8.71, .01);
    EXPECT_NEAR(stern.z, 101.34, .04);
}

/// @brief Check diagonal brace attachments.
/// @details Examines both ends of each support against the surrounding mounting geometry.
TEST_F(DeckWalk, DiagonalBracesSeatInStructureAtBothEnds)
{
    auto check = [&](const char* name, size_t braces, float level) {
        SCOPED_TRACE(name);
        const std::vector<Orion::Vertex>& mesh = *registry.mesh(name);
        std::vector<glm::vec3> ends;
        std::vector<size_t> faces;
        for (size_t i = 0; i < mesh.size(); i += 3) {
            glm::vec3 n = glm::abs(mesh[i].normal);
            if (n.z > .9999f)
                faces.push_back(i);
            if (n.x < .1f || n.y < .1f)
                continue;
            // Each diagonal tube cap is a fan of equal-radius triangles.
            glm::vec3 p = mesh[i].position;
            float r = glm::distance(p, mesh[i + 1].position);
            if ((std::abs(r - .075f) < .0001f || std::abs(r - .1f) < .0001f)
                && std::abs(glm::distance(p, mesh[i + 2].position) - r) < .0001f
                && std::ranges::find(ends, p) == ends.end()) {
                ends.push_back(p);
                // Keep the inboard diagonals above the Swordfish upper wing.
                if (std::abs(p.x) < 7.62f) {
                    EXPECT_GT(p.y - r, level + 3.75f) << "Brace at Z=" << p.z;
                }
            }
        }
        EXPECT_EQ(ends.size(), braces * 2);
        checkBraceSeats(mesh, faces, ends, level);
    };
    check("Flight deck", 2 * 44, 0);
    check("Upper gallery", 2 * (42 + 21), -5.18f);
    check("Lower gallery", 2 * (42 + 21), -10.36f);
}

/// @brief Check stair opening.
/// @details Test the corresponding opening on each gallery.
/// @param key Lookup key for the current record.
/// @param draw Input draw.
static void checkStairOpening(const std::string& key, const Orion::Draw& draw)
{
    bool island = key == "Upper gallery";
    float aft = island ? -7.f : key == "Lower gallery" ? 18.f
                                                       : 8.f;
    float clearance = island ? .749f : 1.149f;
    float x = island ? 10.85f : -10.f;
    for (const Orion::Vertex& vertex : *draw.surface.mesh) {
        glm::vec3 p = vertex.position;
        for (float entry : { aft, aft - 60 }) {
            if (island && entry != aft)
                continue;
            if (std::abs(p.x - x) < clearance && p.z > entry - 6 && p.z < entry)
                FAIL() << key << " intrudes into the stair well at X=" << p.x << ", Z=" << p.z;
        }
    }
}

/// @brief Check stairwell clearance.
/// @details Looks for overhead fixtures intruding into the deck openings.
TEST_F(DeckWalk, NoOverheadFixturesInTheStairOpenings)
{
    // Keep lamps, beams and braces out of the full stair opening.
    for (const Orion::Draw& draw : extract(draft, { }).draws) {
        std::string key = draw.surface.key;
        if (key != "Upper gallery" && key != "Lower gallery" && key != "Ship accommodation")
            continue;
        ASSERT_NO_FATAL_FAILURE(checkStairOpening(key, draw));
    }
}

/// @brief Check first-person pointer policy.
/// @details Queries the active carrier camera’s request for automatic mouse look.
TEST_F(DeckWalk, WalkingCameraRequestsMouseLook)
{
    EXPECT_TRUE(registry.wantsMouseLook(session.world()));
}

/// @brief Check both descents to the mess.
/// @details Tests the walking camera’s eye path for obstructing geometry along each staircase.
TEST_F(DeckWalk, BothMessStairsHaveAnUnobstructedEyePath)
{
    // A face can span the well even when every vertex lies outside it.
    for (float start : { 20.f, -40.f }) {
        portGallery(start);
        glm::vec3 top = walk(forward, 480);
        glm::vec3 bottom = walk(forward, 240);
        ASSERT_NEAR(top.y, -8.71, .01);
        ASSERT_NEAR(bottom.y, -11.51, .01);
        glm::vec3 direction = glm::normalize(bottom - top);
        for (const Orion::Draw& draw : extract(session.world(), { }).draws) {
            const std::vector<Orion::Vertex>& mesh = *draw.surface.mesh;
            auto point = [&](size_t i) { return glm::vec3(draw.model * glm::vec4(mesh[i].position, 1)); };
            for (size_t i = 0; i < mesh.size(); i += 3) {
                glm::vec2 barycentric;
                float distance;
                if (glm::intersectRayTriangle(top, direction, point(i), point(i + 1), point(i + 2), barycentric, distance)
                    && distance >= 0 && distance <= glm::distance(top, bottom)) {
                    ADD_FAILURE() << draw.surface.key << " crosses the mess stair at Z = " << (top + direction * distance).z;
                    break;
                }
            }
        }
    }
}

/// @brief Check paint boundaries on the island.
/// @details Samples the end faces at different heights for duplicate surfaces.
TEST_F(DeckWalk, IslandPaintHasOneSurfaceAtEachEnd)
{
    // Probe the flat between the curved shoulders, off the face diagonal. Two hits at the same
    // depth make the colour depend on rounding as the camera moves.
    const std::vector<Orion::Vertex>& mesh = *registry.mesh("Island");
    for (float direction : { -1.f, 1.f }) {
        float face = direction < 0 ? 0.f : -31.f;
        auto brightnessAt = [&](float height) {
            float brightness = 0;
            glm::vec3 origin(12.3f, height, face - direction);
            int hits = 0;
            for (size_t i = 0; i < mesh.size(); i += 3) {
                glm::vec2 barycentric;
                float distance;
                if (glm::intersectRayTriangle(origin, { 0, 0, direction }, mesh[i].position,
                        mesh[i + 1].position, mesh[i + 2].position, barycentric, distance)
                    && std::abs(distance - 1.f) < .001f) {
                    ++hits;
                    brightness = glm::length(mesh[i].tint);
                }
            }
            EXPECT_EQ(hits, 1) << "Island wall at Z=" << face << ", Y=" << height;
            return brightness;
        };
        EXPECT_LT(brightnessAt(.2f), brightnessAt(.65f));
    }
}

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
        glm::mat4 inverse = glm::inverse(draw.model);
        glm::vec3 origin(inverse * glm::vec4(eye, 1));
        glm::vec3 ray(inverse * glm::vec4(-outward, 0));
        for (size_t i = 0; i < mesh.size(); i += 3) {
            glm::vec2 barycentric;
            float distance;
            if (glm::intersectRayTriangle(origin, ray, mesh[i].position,
                    mesh[i + 1].position, mesh[i + 2].position, barycentric, distance)
                && distance >= 0)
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
        glm::vec3 eye = point + outward * .5f;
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
        EXPECT_TRUE(crosses("Ship accommodation", { 8.06f, -11.9f, station + .07f }, { 8.06f, -10.72f, station + .07f })) << station;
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
    EXPECT_NEAR(walk(forward, 96).z, -16, .05);
    EXPECT_NEAR(walk(port, 60).x, 9.84, .04);
    walk(forward, 560);
    EXPECT_NEAR(walk(port, 160).x, 5.84, .05);
}

/// @brief Listen for turbine noise through successive decks and rooms.
/// @details Sample the port aisle at both engine sets, check the follow
/// camera and sea state, and remove machinery without affecting the surf.
TEST_F(DeckWalk, EngineRumble)
{
    auto listen = [&](glm::vec3 eye, float state = 1) {
        session.stop();
        draft.at(1).transform.position = eye;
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
    EXPECT_GT(energy / plant.ambience->loop->size(), .001);
    Orion::AmbientMix deck = listen({ -8, 1.65f, 18 });
    Orion::AmbientMix hangar = listen({ -8, -3.53f, 18 });
    Orion::AmbientMix messMix = listen({ -8, -11.51f, 18 });
    Orion::AmbientMix galleryMix = listen({ -8, -17.35f, 18 });
    Orion::AmbientMix pumps = listen({ -8, -20.45f, -40 });
    Orion::AmbientMix boilers = listen({ -8, -20.45f, -12 });
    Orion::AmbientMix engines = listen({ -8, -20.45f, 18 });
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
    EXPECT_NEAR(walk(forward, 1600).y, -14.35, .02); // Main deck at -20 m.
    EXPECT_NEAR(walk(forward, 400).y, -17.35, .02); // Lower gallery at -30 m.
    glm::vec3 bottom = walk(forward, 400);
    EXPECT_NEAR(bottom.y, -20.45, .02);
    EXPECT_NEAR(bottom.z, -40, .04);
    walk(-port, 80); // Follow the port aisle clear of the stair casing.
    EXPECT_NEAR(walk(-forward, 760).z, -21, .05);
    glm::vec3 boiler = walk(-port, 200);
    EXPECT_LT(boiler.x, -6.5);
    EXPECT_GT(boiler.x, -7.7);
    walk(port, 240);
    EXPECT_NEAR(walk(-port, 116).x, -7.7, .15);
    EXPECT_NEAR(walk(-forward, 1560).z, 18, .06);
    EXPECT_LT(walk(-port, 220).x, -6);
    walk(port, 240);
    walk(-port, 100);
    EXPECT_NEAR(walk(forward, 2320).z, -40, .08);
    walk(port, 200);
    walk(-port, 28);
    EXPECT_NEAR(walk(-forward, 1600).y, -11.51, .02);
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
        float drop = p.z == -12 ? 2.84f : p.z == -22 ? 3.f
                                                     : 3.1f;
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
    EXPECT_NEAR(walk(-forward, 1200).z, 0, .05);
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
        const Orion::Interior& room = rooms[i];
        EXPECT_FLOAT_EQ(room.high.z, rooms[i + 1].low.z);
        // Retain at least 95% of the direct light over a 25 m lift-to-aircraft sightline.
        EXPECT_GT(room.extinction, 0.f);
        if (i == 0) {
            EXPECT_GT(std::exp(-25.f * room.extinction), .95f);
        }
        int n = room.resolution;
        glm::vec3 bow = room.faces[4 * n * n + n * n / 2 + n / 2];
        EXPECT_GT(bow.r, bow.b);
        if (i == 0) {
            ASSERT_EQ(room.daylight.size(), room.faces.size());
            float opening = room.daylight[4 * n * n + n * n / 2 + n / 2].x;
            EXPECT_GT(opening, 0.f);
            EXPECT_LT(opening, 1.f);
        } else
            EXPECT_TRUE(room.daylight.empty());
        for (float x : { -3.45f, 3.45f })
            EXPECT_TRUE(crosses(i ? "Lower gallery" : "Upper gallery", { x, room.low.y + 4, 15 }, { x, room.low.y + 4.85f, 15 }));
    }
}

/// @brief Exercise the optional hangar walkthrough in a separate player configuration.
/// @details Probe the doors, lift deck height, camera start and overhead lightmap.
TEST_F(DeckWalk, PortalConfiguration)
{
    const char* option = std::getenv("COURAGEOUS_HANGAR");
    if (!option) {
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
    for (Orion::Id id : { 4, 5 })
        EXPECT_NEAR(session.world().at(id).transform.position.y, lowered ? -5.18f : 0.f, .001f);
    const Orion::Interior& room = registry.surface("Upper hangar").details->interiors.front();
    int n = room.resolution;
    int index = 3 * n * n + int(n * 48.f / 118) * n + n / 2;
    glm::vec3 ceiling = room.faces[index] + glm::vec3(.73f, .87f, 1) * glm::dot(room.daylight[index], frame.apertures);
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
        if (entity.surface && entity.surface->key == "Bow shutter")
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
    Orion::Id door = bowShutter(live);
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
        if (entity.surface && entity.surface->key == "Bow shutter") {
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
        float z = i ? 84.8f : -18.f;
        unsigned key = 2u << i;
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
        EXPECT_TRUE(live.at(4 + i).ambience);
        EXPECT_FLOAT_EQ(live.apertures[i + 1], 1);
        press(key, 150);
        EXPECT_NEAR(live.at(1).transform.position.y, -3.53f, .001f);
        press(key, 300, true);
        EXPECT_NEAR(live.at(1).transform.position.y, -8.686f, .001f);
        EXPECT_NEAR(live.at(4 + i).transform.position.y, -10.336f, .001f);
        EXPECT_FALSE(live.at(4 + i).ambience);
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

/// @brief Check machine bed.
/// @details Detect a nonreflective painted base.
/// @param vertex Input vertex.
/// @param p Input p.
/// @param bed Updated bed.
/// @param reflective Input reflective.
/// @param finish Input finish.
static void checkMachineBed(const Orion::Vertex& vertex, glm::vec3 p, bool& bed, bool reflective, glm::vec2 finish)
{
    if (vertex.tint == Courageous::dark && p.y < .4f)
        bed = bed || (!reflective && finish.x > .6f);
}

/// @brief Average layer response.
/// @details Average roughness and metal response over every texel.
/// @param maps Surface texture and lighting data.
/// @return Layer responses indexed by vertex detail.
static std::vector<glm::vec2> averageLayerResponse(const Orion::DetailMaps& maps)
{
    std::vector<glm::vec2> response(1);
    for (const Orion::DetailLayer& layer : maps.layers) {
        glm::vec2 sum(0);
        for (size_t i = 0; i < layer.colour.size(); ++i)
            sum += glm::vec2(layer.colour[i].a, layer.response[i].b);
        response.push_back(sum / (255.f * layer.colour.size()));
    }
    return response;
}

/// @brief Outside machine.
/// @details Exclude vertices outside the selected equipment envelope.
/// @param p Input p.
/// @param extent Input extent.
/// @param vertex Input vertex.
/// @return Whether this vertex should be skipped.
static bool outsideMachine(glm::vec3 p, float extent, const Orion::Vertex& vertex)
{
    return std::abs(p.x) > 1.86f || p.y < 0 || p.y > 2.9f || std::abs(p.z) > extent || !vertex.detail;
}

/// @brief Check machine metals.
/// @details Collect evidence of paint, steel and brass on glossy surfaces.
/// @param vertex Input vertex.
/// @param hasSteel Updated has steel.
/// @param hasBrass Updated has brass.
/// @param metal Input metal.
/// @param allowBrass Input allow brass.
static void checkMachineMetals(const Orion::Vertex& vertex, bool& hasSteel, bool& hasBrass, float metal, bool allowBrass)
{
    hasSteel = hasSteel || (vertex.tint == Courageous::steel && metal > .6f);
    hasBrass = hasBrass || (vertex.tint == Courageous::brass.tint && metal > .8f && allowBrass);
}

/// @brief Inspect the finishes on each type of machinery.
/// @details Sample a representative unit on each deck, including the pump end cap.
TEST_F(DeckWalk, MachineryFinishes)
{
    Orion::Surface surface = registry.surface("Machinery spaces");
    ASSERT_NE(surface.details->environment, 0u);
    EXPECT_NE(surface.details, registry.surface("Flight deck").details);
    const Orion::DetailMaps& maps = *surface.details;
    std::vector<glm::vec2> response = averageLayerResponse(maps);
    for (glm::vec3 base : { glm::vec3(2.4f, -22.1f, -35), { 2.4f, -22.1f, -31 },
             { 2.4f, -19, -35 }, { 4.8f, -16, -36 }, { 5, -22.1f, -21 }, { 4.8f, -22.1f, 18 } }) {
        SCOPED_TRACE(testing::Message() << base.y << ", " << base.z);
        bool painted = false, hasSteel = false, hasBrass = false, bed = false;
        bool pump = base.z == -35 && base.y < -20;
        float extent = base.z == 18 ? 4.51f : pump ? 1.71f
                                                   : 2.71f;
        for (const Orion::Vertex& vertex : *surface.mesh) {
            glm::vec3 p = vertex.position - base;
            if (outsideMachine(p, extent, vertex))
                continue;
            glm::vec2 finish = response.at(vertex.detail);
            bool reflective = maps.reflectiveLayers & (1u << (vertex.detail - 1));
            checkMachineBed(vertex, p, bed, reflective, finish);
            if (!reflective || finish.x > .5f)
                continue;
            float metal = finish.y;
            painted |= (vertex.tint == Courageous::grey || vertex.tint == Courageous::teal) && metal < .15f;
            checkMachineMetals(vertex, hasSteel, hasBrass, finish.y, !pump || p.y < 1.4f);
        }
        EXPECT_TRUE(painted);
        EXPECT_TRUE(hasSteel);
        EXPECT_TRUE(hasBrass);
        EXPECT_TRUE(bed);
    }
}

/// @brief Check exposed surfaces for weather-dependent gloss.
/// @details Require a range of smooth and satin texels on the main exterior assemblies.
TEST_F(DeckWalk, ExteriorFinishes)
{
    for (const char* key : { "Flight deck", "Courageous hull", "Island", "Aircraft lift", "North Atlantic" }) {
        SCOPED_TRACE(key);
        Orion::Surface surface = registry.surface(key);
        const Orion::DetailMaps& maps = *surface.details;
        ASSERT_GT(maps.environment, 0u);
        bool varied = false;
        unsigned seen = 0;
        for (const Orion::Vertex& vertex : *surface.mesh) {
            if (!vertex.detail || vertex.detail > 32)
                continue;
            unsigned bit = 1u << (vertex.detail - 1);
            if ((seen & bit) || !(maps.reflectiveLayers & bit))
                continue;
            seen |= bit;
            const Orion::DetailLayer& finish = maps.layers[vertex.detail - 1];
            int smooth = 0, satin = 0;
            for (glm::u8vec4 texel : finish.colour) {
                smooth += texel.a < 105;
                satin += texel.a > 125;
            }
            varied |= smooth > maps.size * maps.size / 20 && satin > maps.size * maps.size / 20;
        }
        EXPECT_NE(seen, 0u);
        if (std::string_view(key) != "North Atlantic") {
            EXPECT_TRUE(varied);
        }
    }
}

/// @brief Find sortie entities.
/// @details Locate the live aircraft, crew and payload before takeoff.
/// @param live Input live.
/// @param body Updated body.
/// @param spray Updated spray.
/// @param store Updated store.
/// @param crew Updated crew.
static void findSortieEntities(const Orion::World& live, Orion::Id& body, Orion::Id& spray, Orion::Id& store, Orion::Id& crew)
{
    for (const auto& [id, e] : live.entities()) {
        if (e.name == "Swordfish body" && e.transform.position.y == 0)
            body = id;
        if (e.name == "Practice splash")
            spray = id;
    }
    ASSERT_NE(body, 0u);
    for (const auto& [id, e] : live.entities()) {
        if (live.parent(id) != body)
            continue;
        if (e.name == "Swordfish torpedo")
            store = id;
        if (e.name == "Swordfish crew")
            crew = id;
    }
    ASSERT_NE(store, 0u);
    ASSERT_NE(crew, 0u);
    ASSERT_NE(spray, 0u);
}

/// @brief Follow a full practice circuit in ship coordinates.
/// @details Sample each leg and check that recovery restores the original assembly and view.
TEST_F(DeckWalk, SwordfishSortieReturns)
{
    const Orion::World& live = session.world();
    Orion::Transform start = live.at(1).transform;
    Orion::Controls launch { .fast = true, .actions = 8 };
    session.step({ }, launch);
    Orion::Id body = 0, store = 0, spray = 0, crew = 0;
    ASSERT_NO_FATAL_FAILURE(findSortieEntities(live, body, spray, store, crew));
    Orion::Transform parked = live.at(body).transform;
    Orion::Transform loaded = live.at(store).transform;
    const Orion::Transform& pose = live.at(body).transform;
    press(62, 8 * 60 - 1);
    // Keep the starboard upper tip within the launch lane.
    EXPECT_LT(pose.position.x + 6.935f, 6.75f);
    press(0, 9 * 60);
    EXPECT_EQ(live.apertures.y, 0);
    EXPECT_EQ(live.apertures.z, 0);
    EXPECT_LT(pose.position.z, -150);
    EXPECT_GT(pose.position.y, 10);
    EXPECT_GT(std::abs(pose.rotation.z), 10);
    EXPECT_TRUE(live.visible(crew));
    EXPECT_TRUE(live.at(body).ambience);
    EXPECT_LT(glm::distance(live.at(1).transform.position, pose.position), 30);
    session.step({ }, launch);
    checkSortieRelease(live, pose, store, spray);
    EXPECT_LT(live.at(1).transform.position.x, 0);
    press(0, 14 * 60);
    EXPECT_LT(pose.position.x, -4);
    EXPECT_FALSE(live.visible(store));
    press(0, 21 * 60);
    EXPECT_EQ(pose, parked);
    EXPECT_FALSE(live.visible(store));
    press(0, 90);
    ASSERT_TRUE(live.visible(store));
    EXPECT_EQ(live.parent(store), body);
    glm::mat4 lifting = live.matrix(store);
    for (const Orion::Vertex& vertex : *live.at(store).surface->mesh)
        ASSERT_GE((lifting * glm::vec4(vertex.position, 1)).y, 0);
    press(0, 210);
    EXPECT_TRUE(live.visible(store));
    EXPECT_EQ(live.at(store).transform, loaded);
    EXPECT_EQ(live.at(1).transform, start);
    session.step({ }, launch);
    press(0, 600);
    EXPECT_LT(pose.position.z, -30);
}

/// @brief Refuse a flight with a folded wing or an open lift.
/// @details A rejected command must neither toggle the wings nor seize the camera.
TEST_F(DeckWalk, SwordfishSortieInterlocks)
{
    Orion::Controls launch { .fast = true, .actions = 8 };
    press(8, 180);
    const Orion::World& live = session.world();
    Orion::Transform start = live.at(1).transform;
    session.step({ }, launch);
    press(0, 600);
    EXPECT_EQ(live.at(1).transform, start);
    press(8, 180);
    press(2, 300);
    session.step({ }, launch);
    press(0, 600);
    EXPECT_EQ(live.at(1).transform, start);
    EXPECT_FLOAT_EQ(live.apertures.y, 1);
}

/// @brief Check parked propellers.
/// @details Check inactive rotors and find the aircraft on deck.
/// @param live Input live.
/// @param prop Updated prop.
static void checkParkedPropellers(const Orion::World& live, Orion::Id& prop)
{
    int parked = 0;
    for (const auto& [id, entity] : live.entities()) {
        if (entity.name != "Swordfish propeller")
            continue;
        const Orion::Entity& body = live.at(live.parent(id));
        EXPECT_EQ(entity.transform.position, glm::vec3(0, 2.05f, -2.8f));
        if (body.transform.position.y == 0)
            prop = id;
        else {
            EXPECT_FLOAT_EQ(entity.transform.rotation.z, 0);
            EXPECT_FALSE(entity.ambience);
            EXPECT_FALSE(body.ambience);
            ++parked;
        }
    }
    ASSERT_NE(prop, 0u);
    EXPECT_EQ(parked, 6);
}

/// @brief Check engine loops.
/// @details Check amplitude bounds and audible signal energy.
/// @param idle Input idle.
/// @param rotor Input rotor.
static void checkEngineLoops(const Orion::AmbientLayer& idle, const Orion::Entity& rotor)
{
    for (const Orion::AmbientLayer& layer : { idle, *rotor.ambience }) {
        ASSERT_TRUE(layer.loop);
        double energy = 0;
        for (float sample : *layer.loop) {
            ASSERT_LE(std::abs(sample), 1);
            energy += sample * sample;
        }
        EXPECT_GT(energy, .001 * layer.loop->size());
    }
}

/// @brief Check the parked aircraft run-up and wind-down.
/// @details Compare both sound layers with the shaft motion, distance and
/// folding state. Hangar propellers stay still throughout.
TEST_F(DeckWalk, SwordfishRunUp)
{
    press(0, 180);
    const Orion::World& live = session.world();
    Orion::Id prop = 0;
    ASSERT_NO_FATAL_FAILURE(checkParkedPropellers(live, prop));
    const Orion::Entity& rotor = live.at(prop);
    const Orion::Entity& engine = live.at(live.parent(prop));
    ASSERT_TRUE(engine.ambience);
    ASSERT_TRUE(rotor.ambience);
    Orion::AmbientLayer idle = *engine.ambience;
    EXPECT_NE(idle.loop, rotor.ambience->loop);
    ASSERT_NO_FATAL_FAILURE(checkEngineLoops(idle, rotor));
    press(0, 300);
    ASSERT_TRUE(engine.ambience);
    ASSERT_TRUE(rotor.ambience);
    EXPECT_GT(engine.ambience->mix.rate, idle.mix.rate * 1.5f);
    EXPECT_GT(engine.ambience->mix.gain, idle.mix.gain);
    EXPECT_EQ(engine.ambience->mix.rate, rotor.ambience->mix.rate);
    EXPECT_EQ(idle.loop, engine.ambience->loop);
    float angle = rotor.transform.rotation.z;
    press(0, 1);
    EXPECT_NEAR(std::abs(std::remainder(rotor.transform.rotation.z - angle, 360.f)), 90 * rotor.ambience->mix.rate, .01f);
    // Compare at the same throttle setting one 18-second cycle later.
    float distant = engine.ambience->mix.gain;
    walk(forward, 720);
    press(0, 360);
    ASSERT_TRUE(engine.ambience);
    EXPECT_GT(engine.ambience->mix.gain, 2 * distant);
    EXPECT_EQ(rotor.surface->key, "Swordfish run-up");
    press(8, 60);
    ASSERT_TRUE(engine.ambience);
    EXPECT_LT(engine.ambience->mix.rate, 1.f);
    press(0, 120);
    EXPECT_EQ(rotor.surface->key, "Swordfish propeller");
    EXPECT_FALSE(engine.ambience);
    EXPECT_FALSE(rotor.ambience);
    angle = rotor.transform.rotation.z;
    press(0, 20);
    EXPECT_EQ(angle, rotor.transform.rotation.z);
    press(8, 300);
    EXPECT_TRUE(engine.ambience);
    EXPECT_TRUE(rotor.ambience);
    EXPECT_NE(angle, rotor.transform.rotation.z);
    EXPECT_FALSE(draft.contains(prop));
}

/// @brief Check all three Swordfish flying helmets and empty hangar seats.
/// @details Probe the authored mesh at head height and check Play binds one
/// crew assembly per fuselage with visibility determined by deck height.
TEST_F(DeckWalk, SwordfishFlightCrew)
{
    press(0, 1);
    const Orion::World& live = session.world();
    int crews = 0;
    for (const auto& [id, entity] : live.entities()) {
        if (!entity.surface || entity.surface->key != "Swordfish body")
            continue;
        glm::vec3 p = entity.transform.position;
        bool onDeck = p.y == 0;
        for (float station : { .76f, 1.86f, 2.78f }) {
            glm::vec3 head(0, 3.06f - .155f * station, station);
            glm::vec3 across(.19f, 0, 0);
            EXPECT_EQ(crosses("Swordfish", p + head - across, p + head + across), onDeck);
        }
        Orion::Id crew = 0;
        for (const auto& [child, part] : live.entities())
            if (live.parent(child) == id && part.surface && part.surface->key == "Swordfish crew")
                crew = child;
        ASSERT_NE(crew, 0u);
        EXPECT_EQ(live.visible(crew), onDeck);
        EXPECT_EQ(live.matrix(crew), live.matrix(id));
        ++crews;
    }
    EXPECT_EQ(crews, 7);
}

/// @brief Check the Mk I outline against the supplied three-view drawing.
/// @details Sample the centre cutout, swept leading edge, rising upper tip
/// and unequal leading and trailing corner radii on both wing levels.
TEST_F(DeckWalk, SwordfishPlanform)
{
    auto skin = [&](float x, float y, float z) {
        glm::vec3 p(5 + x, y, 20 + z);
        return crosses("Swordfish", p, p + glm::vec3(0, .6f, 0));
    };
    EXPECT_FALSE(skin(.15f, 3.4f, .1f));
    for (float side : { -1.f, 1.f }) {
        EXPECT_TRUE(skin(side * 2, 3.4f, -1.64f));
        EXPECT_FALSE(skin(side * 5, 3.4f, -1.64f));
        EXPECT_TRUE(skin(side * 6.78f, 3.78f, -1.27f));
        EXPECT_FALSE(skin(side * 6.78f, 3.4f, .10f));
        EXPECT_TRUE(skin(side * 6.52f, 1.25f, -.85f));
        EXPECT_FALSE(skin(side * 6.52f, 1.25f, .52f));
    }
}

/// @brief Check the silhouette of the rear cockpit Vickers K.
/// @details Probe the wide top pan, pivot post and shallow aft barrel
/// while rejecting the previous steep placeholder barrel.
TEST_F(DeckWalk, SwordfishRearGun)
{
    EXPECT_TRUE(crosses("Swordfish body", { .092f, 2.40f, 3.39f }, { .092f, 2.56f, 3.39f }));
    EXPECT_TRUE(crosses("Swordfish body", { -.15f, 2.23f, 3.39f }, { .15f, 2.23f, 3.39f }));
    EXPECT_TRUE(crosses("Swordfish body", { 0, 2.38f, 3.94f }, { 0, 2.52f, 3.94f }));
    EXPECT_FALSE(crosses("Swordfish body", { -.1f, 2.62f, 3.8f }, { .1f, 2.62f, 3.8f }));
}

/// @brief Check the parked Swordfish wing profile and finish.
/// @details Sample the unobstructed upper starboard bay away from struts and insignia.
TEST_F(DeckWalk, SwordfishAirfoil)
{
    Orion::Surface surface = registry.surface("Swordfish");
    int sloping = 0, reflective = 0;
    for (const Orion::Vertex& v : *surface.mesh) {
        glm::vec3 p = v.position - glm::vec3(5, 0, 20);
        if (p.x < 2 || p.x > 3 || p.y < 3.6f || p.z < -1.35f || p.z > .3f)
            continue;
        sloping += v.normal.y > .7f && std::abs(v.normal.z) > .06f;
        if (v.detail && (surface.details->reflectiveLayers & (1u << (v.detail - 1))))
            ++reflective;
    }
    EXPECT_GT(sloping, 10);
    EXPECT_GT(reflective, 10);
}

/// @brief Verify solid root faces on the Courageous Swordfish.
/// @details Probe both mating faces along the chord in their respective mesh frames.
/// Short transverse segments exclude internal fittings and the opposite rib.
TEST_F(DeckWalk, SwordfishSolidRootRibs)
{
    for (float side : { -1.f, 1.f }) {
        const char* panel = side < 0 ? "Swordfish port" : "Swordfish starboard";
        glm::vec3 hinge(side * 1.08f, 0, .62f);
        glm::vec3 probe(.003f, 0, 0);
        for (glm::vec3 centre : { glm::vec3(0, 3.63f, -.57f), glm::vec3(0, 1.43f, 0) }) {
            for (float z : { -.74f, -.60f, -.46f, -.32f, -.18f, -.04f, .1f, .21f, .32f }) {
                glm::vec3 fixed = centre + glm::vec3(side * 1.071f, .023f, z);
                glm::vec3 moving = centre + glm::vec3(side * 1.089f, .023f, z) - hinge;
                EXPECT_TRUE(crosses("Swordfish body", fixed - probe, fixed + probe));
                EXPECT_TRUE(crosses(panel, moving - probe, moving + probe));
            }
        }
    }
}

/// @brief Verify the supports exposed by folding both Swordfish wings.
/// @details Probe the two legs of each lower V and the upper cabane diagonal
/// on the body, then both crossed stays in the rotating panels' local frames.
TEST_F(DeckWalk, SwordfishRootSupports)
{
    for (float side : { -1.f, 1.f }) {
        for (glm::vec3 p : { glm::vec3(.85f, 1.84f, -.64f), glm::vec3(.87f, 1.84f, -.03f), glm::vec3(.75f, 3.04f, -.56f) }) {
            p.x *= side;
            glm::vec3 probe(.09f, 0, 0);
            EXPECT_TRUE(crosses("Swordfish body", p - probe, p + probe));
        }
        const char* panel = side < 0 ? "Swordfish port" : "Swordfish starboard";
        for (float z : { -.393f, -1.019f })
            EXPECT_TRUE(crosses(panel, { -.02f * side, 2.025f, z }, { .16f * side, 2.025f, z }));
    }
}

/// @brief Check wing pins.
/// @details Compare upper and lower joint rims with the folding panel.
/// @param entity Input entity.
/// @param body Input body.
/// @param panel Input panel.
/// @param checked Updated checked.
static void checkWingPins(const Orion::Entity& entity, const Orion::Surface& body, const Orion::Surface& panel, int& checked)
{
    for (float height : { 1.43f, 3.63f }) {
        glm::vec3 pin = entity.transform.position + glm::vec3(0, height, 0);
        auto rim = [&](const Orion::Surface& surface, glm::mat4 transform, float offset) {
            return std::count_if(surface.mesh->begin(), surface.mesh->end(), [&](const Orion::Vertex& vertex) {
                glm::vec3 d = glm::vec3(transform * glm::vec4(vertex.position, 1)) - pin;
                return std::abs(d.y - offset) < .001f && std::abs(glm::length(glm::vec2(d.x, d.z)) - .05f) < .001f;
            });
        };
        for (float offset : { -.075f, .075f })
            EXPECT_GE(rim(body, glm::mat4(1), offset), 12);
        EXPECT_GE(rim(panel, entity.transform.matrix(), .032f), 12);
        ++checked;
    }
}

/// @brief Check the four Swordfish hinges.
/// @details Find the fixed cheeks and moving knuckles by their circular rims in metres.
/// Verify that the knuckles stay centred on the pins at mid-travel, fully folded and on return.
TEST_F(DeckWalk, SwordfishJoints)
{
    const Orion::World& live = session.world();
    Orion::Surface body = registry.surface("Swordfish body");
    for (float angle : { 45.f, 90.f, 0.f }) {
        press(angle == 90 ? 0 : 8, angle == 0 ? 180 : 90);
        int checked = 0;
        for (const auto& [id, entity] : live.entities()) {
            if (!entity.surface || (entity.surface->key != "Swordfish port" && entity.surface->key != "Swordfish starboard"))
                continue;
            if (live.at(live.parent(id)).transform.position.y != 0)
                continue;
            EXPECT_FLOAT_EQ(entity.transform.rotation.y, entity.surface->key == "Swordfish port" ? angle : -angle);
            Orion::Surface panel = registry.surface(entity.surface->key);
            checkWingPins(entity, body, panel, checked);
        }
        EXPECT_EQ(checked, 4);
    }
}

/// @brief Fold the deck aircraft and transfer it to a clear hangar stand.
/// @details Reject premature towing, lift motion during towing and spreading in the well.
/// Check hinge motion, reversal, aligned travel and isolation from the draft.
TEST_F(DeckWalk, SwordfishTransfer)
{
    press(16, 5);
    const Orion::World& live = session.world();
    Orion::Id body = 0, wing = 0;
    for (const auto& [id, entity] : live.entities()) {
        if (entity.surface && entity.surface->key == "Swordfish body" && entity.transform.position.y == 0)
            body = id;
    }
    ASSERT_NE(body, 0u);
    for (const auto& [id, entity] : live.entities())
        if (live.parent(id) == body && entity.surface && entity.surface->key == "Swordfish starboard")
            wing = id;
    ASSERT_NE(wing, 0u);
    auto position = [&] { return live.at(body).transform.position; };
    auto angle = [&] { return live.at(wing).transform.rotation.y; };
    EXPECT_FLOAT_EQ(position().z, 20);
    press(8, 90);
    EXPECT_NEAR(angle(), -45, .01f);
    press(8, 90);
    EXPECT_FLOAT_EQ(angle(), 0);
    press(8, 180);
    EXPECT_FLOAT_EQ(angle(), -90);
    press(16, 60);
    EXPECT_LT(position().z, 20);
    press(2, 1500);
    EXPECT_FLOAT_EQ(live.apertures.y, 0);
    EXPECT_NEAR(position().z, -20.5f, .01f);
    press(8, 180);
    EXPECT_FLOAT_EQ(angle(), -90);
    press(2, 150);
    EXPECT_FLOAT_EQ(position().y, live.at(4).transform.position.y);
    press(16, 150);
    EXPECT_NEAR(position().y, -5.18f, .001f);
    EXPECT_NEAR(position().z, -20.5f, .01f);
    press(16, 700);
    EXPECT_NEAR(position().z, -38, .01f);
    EXPECT_NEAR(position().y, -5.18f, .001f);
    session.stop();
    EXPECT_EQ(draft.at(15).surface->key, "Swordfish");
    EXPECT_FALSE(draft.contains(body));
}

/// @brief Check folded envelope.
/// @details Require every part to fit on the aft lift.
/// @param assembly Input assembly.
/// @param live Input live.
static void checkFoldedEnvelope(const std::vector<Orion::Id>& assembly, const Orion::World& live)
{
    for (Orion::Id id : assembly) {
        glm::mat4 matrix = live.matrix(id);
        for (const Orion::Vertex& v : *live.at(id).surface->mesh) {
            glm::vec3 p(matrix * glm::vec4(v.position, 1));
            float z = p.z - 84.8f;
            ASSERT_LT(std::abs(z), 7.3152f);
            ASSERT_LT(std::abs(p.x), z < -5.3f ? 2.6f : z > 3.8f ? 4.1f
                                                                 : 6.7f);
        }
    }
}

/// @brief Bring the aft hangar aircraft up with the walker and unfold it.
/// @details Check the stepped lift clearance for every vertex and verify that
/// the walker can ride beside the cargo without blocking unloading.
TEST_F(DeckWalk, AftLiftCarriesFoldedAircraft)
{
    session.stop();
    draft.at(1).transform.position = { 5, 1.65f, 84.8f };
    session.play(draft, registry);
    session.pause(true);
    press(4, 300);
    const Orion::World& live = session.world();
    Orion::Id body = 0;
    for (const auto& [id, entity] : live.entities())
        if (entity.surface && entity.surface->key == "Swordfish body" && entity.transform.position.z == 56.5f)
            body = id;
    ASSERT_NE(body, 0u);
    press(8, 180);
    press(32, 840);
    EXPECT_NEAR(live.at(body).transform.position.z, 82.3f, .001f);
    std::vector<Orion::Id> assembly { body };
    for (const auto& [id, entity] : live.entities())
        if (live.parent(id) == body)
            assembly.push_back(id);
    ASSERT_EQ(assembly.size(), 6u);
    Orion::Id crew = 0;
    for (Orion::Id id : assembly)
        if (live.at(id).surface->key == "Swordfish crew")
            crew = id;
    ASSERT_NE(crew, 0u);
    EXPECT_FALSE(live.visible(crew));
    ASSERT_NO_FATAL_FAILURE(checkFoldedEnvelope(assembly, live));
    press(4, 300, true);
    EXPECT_NEAR(live.at(body).transform.position.y, -10.336f, .001f);
    press(32, 500);
    EXPECT_NEAR(live.at(body).transform.position.z, 68.25f, .001f);
    EXPECT_NEAR(live.at(body).transform.position.y, -10.36f, .001f);
    press(32, 500);
    EXPECT_NEAR(live.at(body).transform.position.z, 82.3f, .001f);
    press(4, 300);
    press(4, 150);
    EXPECT_NEAR(live.at(1).transform.position.y, live.at(body).transform.position.y + 1.65f, .001f);
    press(0, 150);
    EXPECT_TRUE(live.visible(crew));
    EXPECT_FALSE(live.at(body).ambience);
    press(32, 840);
    EXPECT_NEAR(live.at(body).transform.position.z, 65, .001f);
    EXPECT_FLOAT_EQ(live.at(body).transform.position.y, 0);
    press(8, 180);
    EXPECT_TRUE(live.visible(crew));
    EXPECT_EQ(live.matrix(crew), live.matrix(body));
    for (Orion::Id id : assembly)
        EXPECT_FLOAT_EQ(live.at(id).transform.rotation.y, 0);
}

/// @brief Deliver the original flight deck aircraft to the aft hangar stand.
/// @details The tow pauses for the walker, then resumes without another key press.
/// Releasing the lift after unloading must leave the aircraft behind.
TEST_F(DeckWalk, TowWaitsForWalker)
{
    session.stop();
    draft.at(1).transform.position = { 2, 1.65f, 48 };
    session.play(draft, registry);
    session.pause(true);
    press(8, 180);
    const Orion::World& live = session.world();
    Orion::Id body = 0;
    for (const auto& [id, entity] : live.entities())
        if (entity.surface && entity.surface->key == "Swordfish body" && entity.transform.position.y == 0)
            body = id;
    ASSERT_NE(body, 0u);
    auto position = [&] { return live.at(body).transform.position; };
    press(32, 1200);
    EXPECT_NEAR(position().z, 39.5f, .05f);
    walk(port, 320);
    press(0, 1400);
    EXPECT_NEAR(position().z, 82.3f, .001f);
    press(4, 300);
    press(32, 600);
    press(4, 300);
    EXPECT_NEAR(position().z, 68.25f, .001f);
    EXPECT_NEAR(position().y, -5.18f, .001f);
    EXPECT_FLOAT_EQ(live.at(5).transform.position.y, 0);
}

/// @brief Keep lift daylight within the exterior lighting range.
/// @details Probe both stepped wells under fully open skies and verify that
/// the adjacent covered hangar retains a solid ceiling.
TEST_F(DeckWalk, AircraftLiftDaylight)
{
    const std::vector<Orion::Interior>& bays = registry.surface("Upper hangar").details->interiors;
    for (int i : { 0, 1 }) {
        const Orion::Interior& bay = bays[i];
        int n = bay.resolution;
        ASSERT_EQ(bay.ceilingBlend.size(), size_t(n * n));
        float z = i ? 84.8f : -18.f;
        int row = int(n * (z - bay.low.z) / (bay.high.z - bay.low.z));
        int centre = row * n + n / 2;
        EXPECT_GT(bay.ceilingBlend[centre], .5f);
        EXPECT_FLOAT_EQ(bay.ceilingBlend[row * n], 0);
        float sky = bay.daylight[3 * n * n + centre][i + 1];
        EXPECT_GT(sky, .3f);
        EXPECT_LT(sky, 1.5f);
    }
}

/// @brief Switch between eye level and following the rating.
/// @details Holding Q must toggle once and the camera offset must never move the walker.
TEST_F(DeckWalk, SailorView)
{
    glm::vec3 start = walk({ }, 0);
    glm::vec3 toggle { 0, -1, 0 };
    glm::vec3 behind = walk(toggle, 10);
    EXPECT_GT(behind.z, start.z + 1);
    Orion::Frame frame = extract(session.world(), { });
    EXPECT_TRUE(std::ranges::any_of(frame.draws, [](const Orion::Draw& draw) { return draw.surface.key == "Naval rating"; }));
    EXPECT_NEAR(walk(forward, 60).z, behind.z - 1.5f, .002f);
    EXPECT_NEAR(walk(toggle, 1).z, start.z - 1.5f, .002f);
    frame = extract(session.world(), { });
    EXPECT_FALSE(std::ranges::any_of(frame.draws, [](const Orion::Draw& draw) { return draw.surface.key == "Naval rating"; }));
    walk({ }, 1);
    walk(toggle, 1);
    session.stop();
    session.play(draft, registry);
    session.pause(true);
    EXPECT_EQ(walk({ }, 1), start);
}

/// @brief Keep the sailor in view while riding the forward lift.
/// @details The walking interlock must hold the feet without collapsing the camera boom.
TEST_F(DeckWalk, SailorOnLift)
{
    session.stop();
    draft.at(1).transform.position = { 0, 1.65f, -18 };
    session.play(draft, registry);
    session.pause(true);
    session.step({ 0, -1, 0 }, Orion::Controls { .actions = 2 });
    EXPECT_GT(walk(forward, 149).z, -17);
    glm::vec3 eye = walk({ 0, -1, 0 }, 1);
    EXPECT_NEAR(eye.z, -18, .001f);
    EXPECT_NEAR(eye.y, session.world().at(4).transform.position.y + 1.65f, .001f);
}

/// @brief Check the rating against the illustrated uniform silhouette.
/// @details Measure the jumper, white cap, flared hems and shoe soles in metres.
TEST_F(DeckWalk, RatingProportions)
{
    float depth = 0, crown = 0, shoulder = 0, hem = 0, knee = 0;
    std::vector<float> tapeEdges;
    for (const Orion::Vertex& v : *registry.mesh("Naval rating")) {
        glm::vec3 p = v.position;
        if (p.y > 1.15f && p.y < 1.46f) {
            depth = std::max(depth, std::abs(p.z));
            shoulder = std::max(shoulder, std::abs(p.x));
        }
        if (p.z > .1f && std::abs(p.x) < .001f && p.y > 1.2f && p.y < 1.3f && v.tint.r > .8f)
            tapeEdges.push_back(p.y);
        if (p.y > 1.7f && v.tint.b > .75f)
            crown = std::max(crown, std::abs(p.x));
    }
    std::ranges::sort(tapeEdges);
    EXPECT_EQ(std::distance(tapeEdges.begin(), std::unique(tapeEdges.begin(), tapeEdges.end())), 6);
    EXPECT_GT(crown, .1f);
    EXPECT_LT(crown, .143f);
    EXPECT_GT(shoulder, .175f);
    EXPECT_LT(depth, .16f);
    checkTrouserFlare(hem, knee);
    walk({ 0, -1, 0 }, 1);
    checkShoeProportions();
}

/// @brief Find walking limbs.
/// @details Locate both legs and shoes for the stair replay.
/// @param live Input live.
/// @param thighs Updated thighs.
/// @param shoes Updated shoes.
static void findWalkingLimbs(const Orion::World& live, std::vector<Orion::Id>& thighs, std::vector<Orion::Id>& shoes)
{
    for (const auto& [id, entity] : live.entities()) {
        if (entity.surface && entity.surface->key == "Trouser thigh")
            thighs.push_back(id);
        if (entity.surface && entity.surface->key == "Deck shoe")
            shoes.push_back(id);
    }
    ASSERT_EQ(thighs.size(), 2u);
    ASSERT_EQ(shoes.size(), 2u);
}

/// @brief Check stair clearance.
/// @details Compare each shoe vertex against the supporting tread.
/// @param shoes Input shoes.
/// @param live Input live.
/// @param descending Input descending.
/// @param tick Current simulation tick.
static void checkStairClearance(const std::vector<Orion::Id>& shoes, const Orion::World& live, bool descending, int tick)
{
    for (Orion::Id shoe : shoes) {
        glm::mat4 model = live.matrix(shoe);
        for (const Orion::Vertex& vertex : *live.at(shoe).surface->mesh) {
            glm::vec4 point = model * glm::vec4(vertex.position, 1);
            float step = std::floor((-7 - point.z) * 26 / 6);
            float top = -5.18f * std::clamp((step + .5f) / 26, 0.f, 1.f);
            ASSERT_GE(point.y, top - .001f) << descending << " tick " << tick;
        }
    }
}

/// @brief Run onto the companionway without collapsing at either landing.
/// @details Hold Shift through descent and ascent and measure the rendered hips
/// against the ship's incline, including the transition from deck speed.
TEST_F(DeckWalk, FastStairTravel)
{
    for (bool descending : { true, false }) {
        session.stop();
        Orion::Transform& start = draft.at(1).transform;
        start.position = descending ? glm::vec3(10.85f, 1.65f, -3.6f) : glm::vec3(10.85f, -3.53f, -16.4f);
        start.rotation.y = descending ? 0 : 180;
        session.play(draft, registry);
        session.pause(true);
        session.step({ 0, -1, 0 });
        const Orion::World& live = session.world();
        std::vector<Orion::Id> thighs, shoes;
        ASSERT_NO_FATAL_FAILURE(findWalkingLimbs(live, thighs, shoes));
        float z = start.position.z;
        int impacts = 0;
        for (int tick = 0; tick < 240; ++tick) {
            session.step(forward, Orion::Controls { .fast = true });
            float previous = z;
            for (Orion::Id thigh : thighs) {
                glm::vec3 hip(live.matrix(thigh)[3]);
                z = hip.z;
                float floor = -5.18f * std::clamp((-7 - z) / 6, 0.f, 1.f);
                ASSERT_GT(hip.y - floor, .65f) << descending << " tick " << tick;
            }
            if (previous < -7 && previous > -13) {
                ASSERT_NEAR(std::abs(z - previous), .04f, .001f);
                impacts += int(live.sounds.size());
                ASSERT_NO_FATAL_FAILURE(checkStairClearance(shoes, live, descending, tick));
            }
        }
        EXPECT_NEAR(impacts, 13, 1);
        EXPECT_TRUE(descending ? z < -13 : z > -7);
    }
}

/// @brief Check footstep materials.
/// @details Compare running cadence and distinct surface samples.
/// @tparam FirstFn Callable for first.
/// @param first Input first.
/// @param deck Input deck.
/// @param normal Input normal.
/// @param session Input session.
/// @param wood Input wood.
template <typename FirstFn>
static void checkFootstepMaterials(const FirstFn& first, glm::vec3 deck, int normal, const Orion::Simulation& session, const std::shared_ptr<const std::vector<float>>& wood)
{
    int fast = first(deck, true);
    ASSERT_GT(fast, 0);
    EXPECT_LT(fast, normal);
    ASSERT_GT(first({ -10, -3.53f, 21 }), 0);
    std::shared_ptr<const std::vector<float>> steelSamples = session.world().sounds.front().samples;
    ASSERT_GT(first({ 10.85f, 1.65f, -7 }), 0);
    std::shared_ptr<const std::vector<float>> stair = session.world().sounds.front().samples;
    EXPECT_NE(*wood, *steelSamples);
    EXPECT_NE(*wood, *stair);
    EXPECT_NE(*steelSamples, *stair);
    ASSERT_GT(first({ 0, 1.65f, -18 }), 0);
    EXPECT_EQ(session.world().sounds.front().samples, steelSamples);
}

/// @brief Check contact timing, cadence and material selection.
/// @details Compare the left shoe on identical first steps, then sample a
/// stair, steel deck and aircraft lift. Passive lift travel stays silent.
TEST_F(DeckWalk, Footsteps)
{
    auto start = [&](glm::vec3 position) {
        session.stop();
        draft.at(1).transform.position = position;
        session.play(draft, registry);
        session.pause(true);
    };
    auto first = [&](glm::vec3 position, bool fast = false) {
        start(position);
        for (int tick = 1; tick <= 30; ++tick) {
            session.step(forward, Orion::Controls { .fast = fast });
            if (!session.world().sounds.empty())
                return tick;
        }
        return 0;
    };
    glm::vec3 deck(-4, 1.65f, 40);
    int normal = first(deck);
    ASSERT_GT(normal, 0);
    std::shared_ptr<const std::vector<float>> wood = session.world().sounds.front().samples;
    ASSERT_TRUE(wood);
    ASSERT_NO_FATAL_FAILURE(checkFootstepMaterials(first, deck, normal, session, wood));
    start({ 0, 1.65f, -18 });
    for (int tick = 0; tick < 290; ++tick) {
        session.step(forward, Orion::Controls { .actions = tick == 0 ? 2u : 0u });
        ASSERT_TRUE(session.world().sounds.empty());
    }
    ASSERT_NO_FATAL_FAILURE(checkCameraStride(start, deck, normal, wood));
    start({ -4, 1.65f, -74 });
    walk(forward, 120);
    for (int tick = 0; tick < 60; ++tick) {
        session.step(forward);
        EXPECT_TRUE(session.world().sounds.empty());
    }
    start(deck);
    session.pause(false);
    session.advance(8 * Orion::Step::seconds, forward, Orion::Controls { .fast = true });
    EXPECT_EQ(session.world().sounds.size(), 1u);
}

/// @brief Measure real shoe vertices during a starboard sidestep.
/// @details One sole stays on deck while the other clears it and leads laterally.
TEST_F(DeckWalk, PlantedSidestep)
{
    walk({ 0, -1, 0 }, 1);
    walk(-port, 6);
    Orion::Frame frame = extract(session.world(), { });
    int planted = 0, raised = 0;
    for (const Orion::Draw& draw : frame.draws) {
        if (draw.surface.key != "Deck shoe")
            continue;
        float sole = 1;
        for (const Orion::Vertex& v : *draw.surface.mesh)
            sole = std::min(sole, (draw.model * glm::vec4(v.position, 1)).y);
        EXPECT_GE(sole, -.0001f);
        EXPECT_NEAR(draw.model[3].z, 40, .001f);
        if (sole < .001f) {
            ++planted;
            EXPECT_NEAR(draw.model[3].x, -4.088f, .001f);
        } else {
            ++raised;
            EXPECT_GT(draw.model[3].x, -3.8f);
        }
    }
    EXPECT_EQ(planted, 1);
    EXPECT_EQ(raised, 1);
}

/// @brief Check supported soles.
/// @details Record contacted treads and reject penetration.
/// @param shoes Input shoes.
/// @param live Input live.
/// @param tick Current simulation tick.
/// @param contacts Updated contacts.
/// @param supported Updated supported.
static void checkSupportedSoles(const std::vector<Orion::Id>& shoes, const Orion::World& live, int tick, std::array<bool, 26>& contacts, bool& supported)
{
    for (Orion::Id id : shoes) {
        glm::mat4 model = live.matrix(id);
        for (const Orion::Vertex& vertex : *live.at(id).surface->mesh) {
            glm::vec4 point = model * glm::vec4(vertex.position, 1);
            float step = std::floor((-7 - point.z) * 26 / 6);
            float top = -5.18f * std::clamp((step + .5f) / 26, 0.f, 1.f);
            ASSERT_GE(point.y, top - .001f) << tick << " " << point.z;
        }
        int index = int(std::floor((-7 - model[3].z) * 26 / 6));
        float tread = -5.18f * std::clamp((index + .5f) / 26, 0.f, 1.f);
        float sole = model[3].y - .09f;
        ASSERT_GE(sole, tread - .001f) << tick;
        if (std::abs(sole - tread) < .001f) {
            supported = true;
            if (index >= 0 && index < 26)
                contacts[index] = true;
        }
    }
}

/// @brief Check both directions on the island companionway.
/// @details Compare the actual shoe soles with the 26 steel tread tops and both landings.
TEST_F(DeckWalk, CompanionwayFootfalls)
{
    approachIsland();
    walk(forward, 140);
    walk({ 0, -1, 0 }, 1);
    const Orion::World& live = session.world();
    std::vector<Orion::Id> shoes;
    for (const auto& [id, entity] : live.entities())
        if (entity.surface && entity.surface->key == "Deck shoe")
            shoes.push_back(id);
    ASSERT_EQ(shoes.size(), 2u);
    for (int pass = 0; pass < 3; ++pass) {
        if (pass == 1) {
            walk({ }, 24);
            for (int tick = 0; tick < 60; ++tick)
                session.step({ }, { { 3, 0 } });
            walk({ }, 6); // Let the turn settle before traversing the flight.
        }
        glm::vec3 direction = pass == 2 ? -forward : forward;
        std::array<bool, 26> contacts { };
        for (int tick = 0; tick < 280; ++tick) {
            session.step(direction);
            bool supported = false;
            SCOPED_TRACE(pass);
            ASSERT_NO_FATAL_FAILURE(checkSupportedSoles(shoes, live, tick, contacts, supported));
            ASSERT_TRUE(supported) << tick;
        }
        EXPECT_EQ(std::ranges::count(contacts, true), 26);
    }
}

/// @brief Preserve free look on both sides of the flight deck landing.
/// @details Cross both ends of the island stairs in each direction with a downward view.
TEST_F(DeckWalk, ContinuousStairCamera)
{
    approachIsland();
    walk(forward, 80);
    session.step({ 0, -1, 0 }, { { 0, -16 } });
    for (int pass = 0; pass < 2; ++pass) {
        if (pass) {
            for (int tick = 0; tick < 60; ++tick)
                session.step({ }, { { 3, 0 } });
            walk({ }, 6); // Let the turn settle before traversing the flight.
        }
        Orion::Transform previous = session.world().at(1).transform;
        for (int tick = 0; tick < 400; ++tick) {
            float look = 0;
            if (tick >= 190 && tick < 210)
                look = tick < 200 ? -.2f : .2f;
            session.step(forward, { { 0, look } });
            Orion::Transform view = session.world().at(1).transform;
            ASSERT_NEAR(view.rotation.x, previous.rotation.x + look, .001f) << tick;
            ASSERT_LT(glm::distance(view.position, previous.position), .065f) << tick;
            previous = view;
        }
    }
}

/// @brief Keep the camera and its sightline clear of the stairs behind the rating.
/// @details Descend to the upper hangar at default and upward pitch, including both landings.
TEST_F(DeckWalk, DescentSightline)
{
    for (float look : { 0.f, 20.f, 40.f }) {
        session.stop();
        draft.at(1).transform.position = { 10.85f, 1.65f, -5 };
        session.play(draft, registry);
        session.pause(true);
        session.step({ 0, -1, 0 }, { { 0, look } });
        Orion::Transform previous = session.world().at(1).transform;
        for (int tick = 1; tick <= 420; ++tick) {
            session.step(forward);
            Orion::Transform view = session.world().at(1).transform;
            float z = -5 - tick * .025f;
            float floor = -5.18f * std::clamp((-7 - z) / 6, 0.f, 1.f);
            glm::vec3 target(10.85f, floor + 1.12f, z);
            ASSERT_GT(view.position.z, z + .5f);
            for (int i = 1; i <= 20; ++i) {
                glm::vec3 point = glm::mix(target, view.position, i / 20.f);
                float step = std::floor((-7 - point.z) * 26 / 6);
                float top = -5.18f * std::clamp((step + .5f) / 26, 0.f, 1.f);
                ASSERT_GT(point.y, top + .12f) << look << " " << tick;
            }
            ASSERT_LT(glm::distance(view.position, previous.position), .08f) << tick;
            previous = view;
        }
    }
}

/// @brief Keep the sailor and movement heading together through a quick mouse turn.
/// @details Check bounded yaw, immediate reversal, direct pitch and rapid decay after a flick.
TEST_F(DeckWalk, MovingTurn)
{
    session.step({ 0, -1, 0 });
    walk(forward, 16);
    const Orion::World& live = session.world();
    Orion::Id body = 0;
    for (const auto& [id, entity] : live.entities())
        if (entity.surface && entity.surface->key == "Naval rating")
            body = id;
    ASSERT_NE(body, 0u);
    for (int tick = 1; tick <= 30; ++tick) {
        glm::vec3 before = live.at(body).transform.position;
        session.step(forward, { { 3.f, tick == 1 ? 4.f : 0.f } });
        Orion::Transform pose = live.at(body).transform;
        EXPECT_GE(pose.rotation.y, -3.f * tick - .001f);
        EXPECT_LT(pose.rotation.y, -3.f * tick + 1.5f);
        EXPECT_NEAR(live.at(1).transform.rotation.y, pose.rotation.y, .001f);
        EXPECT_NEAR(live.at(1).transform.rotation.x, -16, .001f);
        glm::vec3 step = pose.position - before;
        EXPECT_NEAR(glm::dot(step, Orion::FollowCamera::backward(pose)), -.025f, .0001f);
    }
    session.step(forward, { { 100, 0 } });
    float release = live.at(body).transform.rotation.y;
    float previous = release;
    for (int tick = 0; tick < 12; ++tick) {
        session.step(forward);
        float yaw = live.at(body).transform.rotation.y;
        if (tick == 0) {
            EXPECT_LT(yaw, release);
        }
        if (tick >= 5) {
            EXPECT_EQ(yaw, previous);
        }
        EXPECT_GE(yaw, release - 1.5f);
        EXPECT_NEAR(live.at(1).transform.rotation.y, yaw, .001f);
        previous = yaw;
    }
    session.step(forward, { { -60, 0 } });
    float reversed = live.at(body).transform.rotation.y;
    EXPECT_GT(reversed, previous);
    session.step({ 0, -1, 0 }, { { 30, 0 } });
    EXPECT_NEAR(live.at(1).transform.rotation.y, reversed - 30, .001f);
    session.step({ });
    session.step({ 0, -1, 0 });
    EXPECT_NEAR(live.at(body).transform.rotation.y, reversed - 30, .001f);
}

/// @brief Keep the rating balanced through repeated keyboard direction changes.
/// @details Alternate forward and diagonal movement on deck and measure both shoes and pelvis.
TEST_F(DeckWalk, DiagonalStride)
{
    session.step({ 0, -1, 0 });
    const Orion::World& live = session.world();
    Orion::Id body = 0;
    std::vector<Orion::Id> shoes;
    for (const auto& [id, entity] : live.entities()) {
        if (!entity.surface)
            continue;
        if (entity.surface->key == "Deck shoe")
            shoes.push_back(id);
        if (entity.surface->key == "Naval rating")
            body = id;
    }
    ASSERT_NE(body, 0u);
    ASSERT_EQ(shoes.size(), 2u);
    for (int tick = 0; tick < 180; ++tick) {
        std::array<glm::vec3, 2> before;
        for (int i = 0; i < 2; ++i)
            before[i] = live.matrix(shoes[i])[3];
        int segment = tick / 17 % 4;
        session.step(forward + port * float(segment == 1 ? 1 : segment == 3 ? -1
                                                                            : 0));
        ASSERT_GT(live.at(body).transform.position.y, -.1f);
        bool planted = false;
        for (int i = 0; i < 2; ++i) {
            glm::vec3 footPosition = live.matrix(shoes[i])[3];
            float travel = glm::distance(footPosition, before[i]);
            ASSERT_LT(travel, .12f) << tick;
            planted |= travel < .0001f && std::abs(footPosition.y - .09f) < .0001f;
        }
        ASSERT_TRUE(planted) << tick;
    }
}

/// @brief Turn the rating on the spot in third person.
/// @details Both shoes must lift separately and settle on deck at the original location.
TEST_F(DeckWalk, TurnInPlace)
{
    session.step({ 0, -1, 0 });
    const Orion::World& live = session.world();
    std::vector<Orion::Id> shoes;
    for (const auto& [id, entity] : live.entities())
        if (entity.surface && entity.surface->key == "Deck shoe")
            shoes.push_back(id);
    ASSERT_EQ(shoes.size(), 2u);
    std::array<float, 2> lift { };
    for (int tick = 0; tick < 90; ++tick) {
        session.step({ }, { { tick < 60 ? 2.f : 0.f, 0 } });
        int grounded = 0;
        for (int i = 0; i < 2; ++i) {
            glm::vec3 ankle = live.matrix(shoes[i])[3];
            float height = ankle.y - .09f;
            lift[i] = std::max(lift[i], height);
            EXPECT_NEAR(std::hypot(ankle.x + 4, ankle.z - 40), .088f, .015f);
            if (std::abs(height) < .0001f)
                ++grounded;
        }
        ASSERT_GE(grounded, tick >= 86 ? 2 : 1);
    }
    EXPECT_GT(lift[0], .015f);
    EXPECT_GT(lift[1], .015f);
}

}
