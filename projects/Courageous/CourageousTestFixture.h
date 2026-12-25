#pragma once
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
/// @brief Shared DeckWalk test fixture for HMS Courageous checks.

namespace Courageous {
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
            glm::vec3 low(static_cast<float>(1e6));
            glm::vec3 high = -low;
            for (Orion::Vertex vertex : *draw.surface.mesh) {
                glm::vec3 p(draw.model * glm::vec4(vertex.position, 1));
                low  = glm::min(low, p);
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
            float distance = 0.0f;
            if (glm::intersectRayTriangle(
                    from, to - from, mesh[i].position, mesh[i + 1].position, mesh[i + 2].position, uv, distance)
                && (distance > 0) && (distance < 1))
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
    void expectIslandPanes(glm::vec3 from, glm::vec3 to, int expected) const
    {
        SCOPED_TRACE(testing::Message() << "Island at X=" << to.x << ", Y=" << to.y << ", Z=" << to.z);
        const std::vector<Orion::Vertex>& mesh = *registry.mesh("Island");
        int hits                               = 0;
        for (size_t i = 0; i < mesh.size(); i += 3) {
            glm::vec2 uv;
            float distance = 0.0f;
            if (!glm::intersectRayTriangle(
                    from, to - from, mesh[i].position, mesh[i + 1].position, mesh[i + 2].position, uv, distance)
                || (distance < 0) || (distance > 1))
                continue;
            ++hits;
            float opacity
                = mesh[i].opacity * (1 - uv.x - uv.y) + mesh[i + 1].opacity * uv.x + mesh[i + 2].opacity * uv.y;
            EXPECT_GT(opacity, 0.f);
            EXPECT_LT(opacity, .6f);
        }
        EXPECT_EQ(hits, expected);
    }

    /// @brief Check tyre clearance.
    /// @details Limit the area of horizontal faces at deck height.
    void checkTyreClearance() const
    {
        // Allow the narrow tyre treads, but no broad horizontal faces at deck level.
        const std::vector<Orion::Vertex>& aircraft = *registry.mesh("Swordfish");
        int patches                                = 0;
        for (size_t i = 0; i < aircraft.size(); i += 3) {
            glm::vec3 a = aircraft[i].position;
            glm::vec3 b = aircraft[i + 1].position;
            glm::vec3 c = aircraft[i + 2].position;
            if ((std::abs(a.y) < .03f) && (orion::exactEqual(b.y, a.y)) && (orion::exactEqual(c.y, a.y))
                && (std::max({ glm::distance(a, b), glm::distance(b, c), glm::distance(c, a) }) > .4f))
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
    static void checkBraceSeats(const std::vector<Orion::Vertex>& mesh, const std::vector<size_t>& faces,
        const std::vector<glm::vec3>& ends, float level)
    {
        // The post, beam or mounting plate must enclose the probe, with
        // a face just forward and just aft of it.
        auto enclosed = [&](glm::vec3 p) {
            bool fore = false;
            bool aft  = false;
            for (size_t i : faces) {
                glm::vec3 a = mesh[i].position;
                if (std::abs(a.z - p.z) > .25f)
                    continue;
                glm::vec2 uv;
                float distance = 0.0f;
                if (!glm::intersectRayTriangle(p, forward, a, mesh[i + 1].position, mesh[i + 2].position, uv, distance))
                    continue;
                fore = fore || (distance > 0);
                aft  = aft || (distance < 0);
            }
            return fore && aft;
        };
        for (glm::vec3 p : ends) {
            EXPECT_TRUE(enclosed(p)) << "Unseated brace at " << p.x << ", " << p.y << ", " << p.z;
            if ((level < 0) && (p.y < level + 4.4f)) {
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
    void checkSortieRelease(
        const Orion::World& live, const Orion::Transform& pose, const Orion::Id& store, const Orion::Id& spray)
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
    void checkTrouserFlare(float& hem, float& knee) const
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
    void checkShoeProportions() const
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
    void checkCameraStride(
        const StartFn& start, glm::vec3 deck, int normal, const std::shared_ptr<const std::vector<float>>& wood)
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
} // namespace Courageous
