#define GLM_ENABLE_EXPERIMENTAL
#include <algorithm>
#include <engine/Frame.h>
#include <engine/Project.h>
#include <glm/gtx/intersect.hpp>
#include <gtest/gtest.h>

using namespace Engine;

namespace {
class DeckWalk : public testing::Test {
protected:
    void SetUp() override
    {
        extendProject(registry);
        draft = loadProject(COURAGEOUS_WORLD, registry);
        session.play(draft, registry);
        session.pause(true);
    }

    glm::vec3 walk(glm::vec3 input, int ticks)
    {
        for (int i = 0; i < ticks; ++i)
            session.step(input);
        return extract(session.world(), { }).view.eye;
    }

    glm::vec3 extent(std::string name) const
    {
        for (const auto& draw : extract(draft, { }).draws) {
            if (draw.surface.key != name)
                continue;
            auto low = glm::vec3(1e6);
            auto high = -low;
            for (auto vertex : *draw.surface.mesh) {
                auto p = glm::vec3(draw.model * glm::vec4(vertex.position, 1));
                low = glm::min(low, p);
                high = glm::max(high, p);
            }
            return high - low;
        }
        ADD_FAILURE() << "Missing mesh " << name;
        return { };
    }

    void expectIslandPanes(glm::vec3 from, glm::vec3 to, int expected)
    {
        SCOPED_TRACE(testing::Message() << "Island at X=" << to.x << ", Y=" << to.y << ", Z=" << to.z);
        const auto& mesh = *registry.mesh("Island");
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

    Registry registry;
    World draft;
    Simulation session;
    static constexpr glm::vec3 forward { 0, 0, -1 };
    static constexpr glm::vec3 port { -1, 0, 0 };
};
}

TEST_F(DeckWalk, DimensionsInMetres)
{
    auto hull = extent("Courageous hull");
    EXPECT_NEAR(hull.z, 239.8014, .01);
    EXPECT_NEAR(hull.x, 27.5844, .01);
    auto deck = extent("Flight deck");
    EXPECT_NEAR(deck.x, 28.0416, .01);
    EXPECT_NEAR(deck.z, 175.5648, .01);
    for (auto name : { "Upper hangar", "Lower hangar" }) {
        auto floor = extent(name);
        EXPECT_NEAR(floor.z, 167.64, .01);
        EXPECT_NEAR(floor.x, 15.24, .01);
    }
    auto lift = extent("Aircraft lift");
    EXPECT_NEAR(lift.x, 14.0208, .01);
    EXPECT_NEAR(lift.z, 14.6304, .01);
}

TEST_F(DeckWalk, WalkAllTheWayDownAndBack)
{
    auto spawn = walk({ }, 0);
    EXPECT_NEAR(spawn.y, 1.65, .001);
    walk(port, 240); // Six metres to the port companionway.
    auto midway = walk(forward, 600);
    EXPECT_NEAR(midway.y, 1.65 - 2.59, .02);
    auto blocked = walk(port, 120);
    EXPECT_NEAR(blocked.x, midway.x, 1);
    EXPECT_NEAR(blocked.y, midway.y, .01);
    EXPECT_NEAR(walk(forward, 200).y, 1.65 - 5.18, .01);
    EXPECT_NEAR(walk(forward, 400).y, 1.65 - 10.36, .01);
    EXPECT_NEAR(walk(forward, 400).y, 1.65 - 13.16, .01);
    EXPECT_NEAR(walk(-forward, 1600).y, spawn.y, .01);
    session.stop();
    EXPECT_EQ(extract(draft, { }).view.eye, spawn);
}

TEST_F(DeckWalk, CannotFlyOrWalkOffTheEdge)
{
    auto spawn = walk({ }, 0);
    EXPECT_EQ(walk({ 0, 1, 0 }, 120), spawn);
    auto edge = walk(port, 600);
    EXPECT_LT(edge.x, -13);
    EXPECT_GT(edge.x, -14);
    EXPECT_NEAR(walk(-port, 1800).x, 13.7, .15);
    auto aft = walk(-forward, 3200);
    EXPECT_GT(aft.z, 80);
    EXPECT_LT(aft.z, 108);
}

TEST_F(DeckWalk, HeadingFastTravelAndLookLimits)
{
    auto start = walk({ }, 0);
    session.step({ }, { { 90, 120 } });
    for (int i = 0; i < 60; ++i)
        session.step(forward, { { }, true });
    auto view = extract(session.world(), { }).view;
    EXPECT_NEAR(view.eye.x, start.x + 4, .001);
    EXPECT_NEAR(view.eye.z, start.z, .001);
    EXPECT_NEAR(view.eye.y, start.y, .001);
    EXPECT_NEAR(view.target.y - view.eye.y, std::sin(glm::radians(85.f)), .001);
    session.step({ }, { { 0, -180 } });
    view = extract(session.world(), { }).view;
    EXPECT_NEAR(view.target.y - view.eye.y, -std::sin(glm::radians(85.f)), .001);
}

TEST_F(DeckWalk, IslandIsSolidAndBridgeIsAccessible)
{
    walk(forward, 2080); // Alongside the island, two metres aft of the bridge stairs.
    EXPECT_NEAR(walk(-port, 600).x, 9.2, .04);
    walk(port, 48);
    EXPECT_NEAR(walk(forward, 400).y, 4.85, .001);
    EXPECT_NEAR(walk(-forward, 400).y, 1.65, .001);
}

TEST_F(DeckWalk, AircraftStopsWalkerAtStarboardWing)
{
    walk(-port, 200);
    auto wing = walk(forward, 1000);
    EXPECT_GT(wing.z, 19);
    EXPECT_LT(wing.z, 24);
}

TEST_F(DeckWalk, BridgeWindowsHaveSingleSeeThroughPanesAndAnOpenEntrance)
{
    auto probe = [&](glm::vec3 point, glm::vec3 direction, int expected) {
        expectIslandPanes(point - direction * .12f, point + direction * .12f, expected);
    };
    for (int i = 0; i < 8; ++i) {
        probe({ 7.57f + i, 4.85f, -32 }, forward, 1);
        probe({ 6.85f, 4.85f, -31.17f + i * 1.5f }, port, 1);
        probe({ 15, 4.85f, -31.17f + i * 1.5f }, -port, 1);
    }
    probe({ 8, 4.85f, -20 }, -forward, 0);
}

TEST_F(DeckWalk, IslandPortholesGiveAClearViewThroughEachSide)
{
    for (float z = -30; z <= 4; z += 2) {
        for (float x : { 9.3f, 14.7f }) {
            // The two halves of a level sightline must each cross one pane.
            expectIslandPanes({ 12, 1.65f, z + .037f }, { x, 1.65f, z + .037f }, 1);
            // An oblique view must open into the room, clear of any long sleeve.
            expectIslandPanes({ 12, 1.82f, z + .7f }, { x, 1.82f, z }, 1);
        }
    }
}

TEST_F(DeckWalk, PortholesLookThroughBothWallsAndHull)
{
    // A translucent disc over an intact wall still hides the sea. Trace
    // through the assembled ship to just outside the shell on either side.
    const auto frame = extract(draft, { });
    auto probe = [&](float side, float y, float z, bool opening) {
        SCOPED_TRACE(testing::Message() << "Side " << side << ", Y=" << y << ", Z=" << z);
        int glass = 0, solid = 0;
        for (const auto& draw : frame.draws) {
            auto inverse = glm::inverse(draw.model);
            glm::vec3 origin(inverse * glm::vec4(side * 11.3f, y, z, 1));
            glm::vec3 ray(inverse * glm::vec4(side, 0, 0, 0));
            const auto& mesh = *draw.surface.mesh;
            for (size_t i = 0; i < mesh.size(); i += 3) {
                const auto& a = mesh[i];
                const auto& b = mesh[i + 1];
                const auto& c = mesh[i + 2];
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

TEST_F(DeckWalk, PortholeWallsStillStopTheWalker)
{
    for (int ticks : { 760, 1240, 1600 }) {
        session.stop();
        session.play(draft, registry);
        session.pause(true);
        walk(port, 240);
        walk(forward, ticks);
        auto wall = walk(port, 200);
        EXPECT_NEAR(wall.x, ticks == 1600 ? -11.42f : -11.61f, .03f);
        EXPECT_EQ(walk(port, 60), wall);
    }
}

TEST_F(DeckWalk, GalleryDoorsLeadToHangarAndForecastle)
{
    walk(port, 240);
    walk(forward, 760); // z=21, jamb
    EXPECT_LT(walk(-port, 120).x, -7.9);
    walk(forward, 40);
    EXPECT_NEAR(walk(-port, 320).x, 0, .05);
    walk(-port, 400);
    walk(forward, 800);
    EXPECT_NEAR(walk(port, 400).x, 0, .06);
    auto bow = walk(forward, 5600);
    EXPECT_NEAR(bow.z, -109.7, .04);
    EXPECT_NEAR(bow.y, 1.65 - 5.18, .001);
}

TEST_F(DeckWalk, ForwardStairsAndBerthAccess)
{
    walk(forward, 2800);
    walk(port, 240);
    walk(forward, 1320); // Forward stair run to the cross-passage at z=-63.
    EXPECT_NEAR(walk({ }, 0).y, 1.65 - 13.16, .001);
    walk(-port, 400);
    EXPECT_NEAR(walk(-forward, 360).x, 0, .1);
    EXPECT_NEAR(walk(port, 200).x, -5, .1);
    walk(port, 60);
    auto bunks = walk(forward, 120);
    EXPECT_NEAR(bunks.z, -54.76, .05);
}

TEST_F(DeckWalk, BerthAndMessSignsAreVisibleFromThePassage)
{
    const auto& mesh = *registry.mesh("Ship accommodation");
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

TEST_F(DeckWalk, SignsHaveCurvedAndDiagonalLetterEdges)
{
    // Measure the leftmost painted stroke at successive heights on the C
    // of COURAGEOUS and the A of the hangar's AFT sign.
    auto leftEdge = [&](const char* name, float z, float y, float right) {
        const auto& mesh = *registry.mesh(name);
        float left = 100;
        for (size_t i = 0; i < mesh.size(); i += 3) {
            const auto& first = mesh[i];
            if (std::abs(first.position.z - z) > .001f || first.tint.r < .99f || first.unlit < .7f)
                continue;
            for (int j = 0; j < 3; ++j) {
                auto a = mesh[i + j].position, b = mesh[i + (j + 1) % 3].position;
                if ((a.y < y) != (b.y < y))
                    left = std::min(left, right * std::lerp(a.x, b.x, (y - a.y) / (b.y - a.y)));
            }
        }
        EXPECT_LT(left, 100) << name;
        return left;
    };
    auto curve = [&](float h) { return leftEdge("Island", 5.025f, 2.24f + h * .107f, 1); };
    auto diagonal = [&](float h) { return leftEdge("Upper gallery", 101.5f, -3.18f + h * .17f, -1); };
    float low = curve(.55f), middle = curve(1.3f), high = curve(2.05f);
    EXPECT_GT(middle - low, .002f);
    EXPECT_GT(high - middle, middle - low);
    float step = diagonal(.35f) - diagonal(-.65f);
    EXPECT_GT(step, .02f);
    EXPECT_NEAR(diagonal(1.35f) - diagonal(.35f), step, .001f);
}

TEST_F(DeckWalk, DiagonalBracesSeatInStructureAtBothEnds)
{
    auto check = [&](const char* name, size_t braces, float level) {
        SCOPED_TRACE(name);
        const auto& mesh = *registry.mesh(name);
        std::vector<glm::vec3> ends;
        std::vector<size_t> faces;
        for (size_t i = 0; i < mesh.size(); i += 3) {
            auto n = glm::abs(mesh[i].normal);
            if (n.z > .9999f)
                faces.push_back(i);
            if (n.x < .1f || n.y < .1f)
                continue;
            // Each diagonal tube cap is a fan of equal-radius triangles.
            auto p = mesh[i].position;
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
        // The post, beam or mounting plate must enclose the probe, with
        // a face just forward and just aft of it.
        auto enclosed = [&](glm::vec3 p) {
            bool fore = false, aft = false;
            for (auto i : faces) {
                auto a = mesh[i].position;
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
        for (auto p : ends) {
            EXPECT_TRUE(enclosed(p)) << "Unseated brace at " << p.x << ", " << p.y << ", " << p.z;
            if (level < 0 && p.y < level + 4) {
                EXPECT_TRUE(enclosed({ p.x, level + .001f, p.z })) << "Post above deck at " << p.x << ", " << p.z;
            }
        }
    };
    check("Flight deck", 2 * 44, 0);
    check("Upper gallery", 2 * (42 + 21), -5.18f);
    check("Lower gallery", 2 * (42 + 21), -10.36f);
}

TEST_F(DeckWalk, NoOverheadFixturesInTheStairOpenings)
{
    // Keep lamps, beams and braces out of the full 2.30 m stair opening.
    for (const auto& draw : extract(draft, { }).draws) {
        auto key = draw.surface.key;
        if (key != "Upper gallery" && key != "Lower gallery" && key != "Ship accommodation")
            continue;
        auto aft = key == "Upper gallery" ? 28.f : key == "Lower gallery" ? 18.f
                                                                          : 8.f;
        constexpr float clearance = 1.15f - .001f;
        for (auto& vertex : *draw.surface.mesh) {
            auto p = vertex.position;
            for (float entry : { aft, aft - 60 }) {
                if (std::abs(p.x + 10) < clearance && p.z > entry - 6 && p.z < entry)
                    FAIL() << key << " intrudes into the stair well at X=" << p.x << ", Z=" << p.z;
            }
        }
    }
}

TEST_F(DeckWalk, WalkingCameraRequestsMouseLook)
{
    EXPECT_TRUE(registry.wantsMouseLook(session.world()));
}

TEST_F(DeckWalk, BothMessStairsHaveAnUnobstructedEyePath)
{
    // A face can span the well even when every vertex lies outside it.
    for (int approach : { 0, 2400 }) {
        session.stop();
        session.play(draft, registry);
        session.pause(true);
        walk(forward, approach);
        walk(port, 240);
        auto top = walk(forward, 1280);
        auto bottom = walk(forward, 240);
        ASSERT_NEAR(top.y, -8.71, .01);
        ASSERT_NEAR(bottom.y, -11.51, .01);
        auto direction = glm::normalize(bottom - top);
        for (const auto& draw : extract(session.world(), { }).draws) {
            const auto& mesh = *draw.surface.mesh;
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

TEST_F(DeckWalk, IslandPaintHasOneSurfaceAtEachEnd)
{
    // Probe between the uprights, off the face diagonal. Two hits at the same
    // depth make the colour depend on rounding as the camera moves.
    const auto& mesh = *registry.mesh("Island");
    for (float direction : { -1.f, 1.f }) {
        float face = direction < 0 ? 5.f : -31.f;
        auto brightnessAt = [&](float height) {
            float brightness = 0;
            glm::vec3 origin(11.3f, height, face - direction);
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

TEST_F(DeckWalk, ExposedSurfacesDoNotCompeteForDepth)
{
    const auto frame = extract(draft, { });
    // Cast short rays into the finished ship, including contacts between
    // assemblies. Skip buried joints and sample away from triangle diagonals.
    auto check = [&](const char* detail, glm::vec3 point, glm::vec3 outward, float clearance = .001f) {
        SCOPED_TRACE(detail);
        glm::vec3 eye = point + outward * .5f;
        std::vector<float> hits;
        for (const auto& draw : frame.draws) {
            const auto& mesh = *draw.surface.mesh;
            auto inverse = glm::inverse(draw.model);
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
        ASSERT_FALSE(hits.empty());
        EXPECT_NEAR(hits.front(), .5f, .03f);
        if (hits.size() > 1) {
            EXPECT_GT(hits[1] - hits[0], clearance);
        }
    };
    constexpr glm::vec3 up { 0, 1, 0 }, starboard { 1, 0, 0 }, aft { 0, 0, 1 };
    check("Wheelhouse floor", { 12.1f, 3.2f, -25 }, up);
    check("Bridge stair landing", { 8.2f, 3.2f, -20.02f }, up);
    check("Flight deck stair landing", { -10.14f, 0, 28.02f }, up);
    check("Stair side panel", { -8.85f, -2.566f, 25.08f }, starboard);
    check("Catapult track end", { 4.56f, .026f, -34.5f }, aft);
    check("Centreline under wing shadow", { .04f, .022f, 20.15f }, up);
    check("Swordfish fuselage roundel", { 5.53f, 1.429f, 23.945f }, starboard, .03f);
    check("Swordfish wing roundel", { 10.15f, 3.75f, 19.48f }, up, .03f);
    check("Lower bunk frame", { -4.115f, -12.65f, -1.1f }, aft);
    for (float level : { -5.18f, -10.36f }) {
        check("Hangar door jamb", { 7.76f, level + 2.55f, 21.21f }, starboard);
        check("Gallery paint", { 7.72f, level + .75f, 3 }, starboard, .015f);
        check("Gallery scuttle", { 11.83f, level + 1.73f, 1.05f }, -starboard, .03f);
    }
    check("Island scuttle", { 9.4f, 1.87f, -5.96f }, -starboard, .03f);
    check("Island lettering", { 9.82f, 2.26f, 5.035f }, aft, .015f);
    for (float x : { 10.2f, 13.8f })
        check("Nameplate clear of pipes", { x, 2.26f, 5.025f }, aft, .015f);
    check("Sea at the edge of the waves", { 229, -17, 190.54f }, up, .16f);
}
