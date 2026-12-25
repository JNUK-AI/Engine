#include "CourageousTestFixture.h"

/// @file
/// @brief Check island outline, bridge rails, folded wings and openings.

namespace Courageous {
namespace {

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
    Orion::Id panel          = 0;
    for (const auto& [id, entity] : live.entities())
        if (entity.surface.has_value() && (entity.surface->key == "Swordfish starboard")
            && (orion::exactEqual(live.at(live.parent(id)).transform.position.y, 0)))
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
static void countPortholeHits(
    const std::vector<Orion::Vertex>& mesh, glm::vec3 origin, glm::vec3 ray, int& glass, int& solid)
{
    for (size_t i = 0; i < mesh.size(); i += 3) {
        const Orion::Vertex& a = mesh[i];
        const Orion::Vertex& b = mesh[i + 1];
        const Orion::Vertex& c = mesh[i + 2];
        if ((origin.z < std::min({ a.position.z, b.position.z, c.position.z }))
            || (origin.z > std::max({ a.position.z, b.position.z, c.position.z })))
            continue;
        glm::vec2 uv;
        float distance = 0.0f;
        if (!glm::intersectRayTriangle(origin, ray, a.position, b.position, c.position, uv, distance) || (distance < 0)
            || (distance > 1.25f))
            continue;
        float opacity = a.opacity * (1 - uv.x - uv.y) + b.opacity * uv.x + c.opacity * uv.y;
        if ((opacity > 0) && (opacity < .6f))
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
    auto probe               = [&](float side, float y, float z, bool opening) {
        SCOPED_TRACE(testing::Message() << "Side " << side << ", Y=" << y << ", Z=" << z);
        int glass = 0;
        int solid = 0;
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
    EXPECT_NEAR(walk(-port, 320).x, 0, 0.05);
    walk(-port, 350); // Keep inboard of the island stairs.
    walk(forward, 800);
    EXPECT_NEAR(walk(port, 350).x, 0, 0.06);
    press(2, 300); // Dock the forward platform to cross the upper well.
    glm::vec3 bow = walk(forward, 5600);
    EXPECT_NEAR(bow.z, -119.54, 0.04);
    EXPECT_NEAR(bow.y, 1.65 - 5.18, 0.001);
}

/// @brief Exercise the forward companionways.
/// @details Checks the walking route from the forward stairs into the berth spaces.
TEST_F(DeckWalk, ForwardStairsAndBerthAccess)
{
    portGallery(-40);
    walk(forward, 920); // Forward stair run to the cross-passage at z=-63.
    EXPECT_NEAR(walk({ }, 0).y, 1.65 - 13.16, 0.001);
    walk(-port, 400);
    EXPECT_NEAR(walk(-forward, 360).x, 0, .1);
    EXPECT_NEAR(walk(port, 200).x, -5, .1);
    walk(port, 60);
    glm::vec3 bunks = walk(forward, 120);
    EXPECT_NEAR(bunks.z, -54.76, 0.05);
}

/// @brief Check accommodation sign visibility.
/// @details Traces from the passage to the room boards, including the forward berths and mess.
TEST_F(DeckWalk, BerthAndMessSignsAreVisibleFromThePassage)
{
    const std::vector<Orion::Vertex>& mesh = *registry.mesh("Ship accommodation");
    auto check                             = [&](glm::vec3 eye, glm::vec3 letter) {
        // With the full eye-to-letter vector, a hit at 1 is the sign itself.
        float nearest = 2;
        for (size_t i = 0; i < mesh.size(); i += 3) {
            glm::vec2 uv;
            float distance = 0.0f;
            if (glm::intersectRayTriangle(
                    eye, letter - eye, mesh[i].position, mesh[i + 1].position, mesh[i + 2].position, uv, distance)
                && (distance > 0))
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
        int axis                               = right > 0 ? 2 : 0;
        const std::vector<Orion::Vertex>& mesh = *registry.mesh(name);
        float left                             = 100;
        for (size_t i = 0; i < mesh.size(); i += 3) {
            const Orion::Vertex& first = mesh[i];
            if ((std::abs(first.position[2 - axis] - plane) > .001f) || (first.tint.r < .99f) || (first.unlit < .7f))
                continue;
            for (int j = 0; j < 3; ++j) {
                glm::vec3 a = mesh[i + static_cast<unsigned long>(j)].position,
                          b = mesh[i + static_cast<unsigned long>((j + 1) % 3)].position;
                if ((a.y < y) != (b.y < y))
                    left = std::min(left, right * std::lerp(a[axis], b[axis], (y - a.y) / (b.y - a.y)));
            }
        }
        EXPECT_LT(left, 100) << name;
        return left;
    };
    auto curve    = [&](float h) { return leftEdge("Island", 9.47f, 2.55f + h * .107f, 1); };
    auto diagonal = [&](float h) { return leftEdge("Upper gallery", 101.5f, -3.18f + h * .17f, -1); };
    float low     = curve(.55f);
    float middle  = curve(1.3f);
    float high    = curve(2.05f);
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
        float level  = isUpper ? -5.18f : -10.36f;
        for (float side : { -1.f, 1.f }) {
            float x             = side * 6.85f;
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
    EXPECT_NEAR(stern.x, 0, 0.05);
    EXPECT_NEAR(stern.y, -8.71, 0.01);
    EXPECT_NEAR(stern.z, 101.34, 0.04);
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
            if ((n.x < .1f) || (n.y < .1f))
                continue;
            // Each diagonal tube cap is a fan of equal-radius triangles.
            glm::vec3 p = mesh[i].position;
            float r     = glm::distance(p, mesh[i + 1].position);
            if (((std::abs(r - .075f) < .0001f) || (std::abs(r - .1f) < .0001f))
                && (std::abs(glm::distance(p, mesh[i + 2].position) - r) < .0001f)
                && (std::ranges::find(ends, p) == ends.end())) {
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
    check("Flight deck", static_cast<unsigned long>(2 * 44), 0);
    check("Upper gallery", static_cast<unsigned long>(2 * (42 + 21)), -5.18f);
    check("Lower gallery", static_cast<unsigned long>(2 * (42 + 21)), -10.36f);
}

/// @brief Check stair opening.
/// @details Test the corresponding opening on each gallery.
/// @param key Lookup key for the current record.
/// @param draw Input draw.
static void checkStairOpening(const std::string& key, const Orion::Draw& draw)
{
    bool island     = key == "Upper gallery";
    float aft       = island ? -7.f : key == "Lower gallery" ? 18.f : 8.f;
    float clearance = island ? .749f : 1.149f;
    float x         = island ? 10.85f : -10.f;
    for (const Orion::Vertex& vertex : *draw.surface.mesh) {
        glm::vec3 p = vertex.position;
        for (float entry : { aft, aft - 60 }) {
            if (island && (!orion::exactEqual(entry, aft)))
                continue;
            if ((std::abs(p.x - x) < clearance) && (p.z > entry - 6) && (p.z < entry))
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
        glm::vec3 top    = walk(forward, 480);
        glm::vec3 bottom = walk(forward, 240);
        ASSERT_NEAR(top.y, -8.71, 0.01);
        ASSERT_NEAR(bottom.y, -11.51, 0.01);
        glm::vec3 direction = glm::normalize(bottom - top);
        for (const Orion::Draw& draw : extract(session.world(), { }).draws) {
            const std::vector<Orion::Vertex>& mesh = *draw.surface.mesh;
            auto point = [&](size_t i) { return glm::vec3(draw.model * glm::vec4(mesh[i].position, 1)); };
            for (size_t i = 0; i < mesh.size(); i += 3) {
                glm::vec2 barycentric;
                float distance = 0.0f;
                if (glm::intersectRayTriangle(
                        top, direction, point(i), point(i + 1), point(i + 2), barycentric, distance)
                    && (distance >= 0) && (distance <= glm::distance(top, bottom))) {
                    ADD_FAILURE() << draw.surface.key
                                  << " crosses the mess stair at Z = " << (top + direction * distance).z;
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
        float face        = direction < 0 ? 0.f : -31.f;
        auto brightnessAt = [&](float height) {
            float brightness = 0;
            glm::vec3 origin(12.3f, height, face - direction);
            int hits = 0;
            for (size_t i = 0; i < mesh.size(); i += 3) {
                glm::vec2 barycentric;
                float distance = 0.0f;
                if (glm::intersectRayTriangle(origin, { 0, 0, direction }, mesh[i].position, mesh[i + 1].position,
                        mesh[i + 2].position, barycentric, distance)
                    && (std::abs(distance - 1.f) < .001f)) {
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

}
} // namespace Courageous
