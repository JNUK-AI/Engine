#include "CourageousTestFixture.h"

/// @file
/// @brief Check machinery, exterior finishes, aircraft joints and sorties.

namespace Courageous {
namespace {

/// @brief Check machine bed.
/// @details Detect a nonreflective painted base.
/// @param vertex Input vertex.
/// @param p Input p.
/// @param bed Updated bed.
/// @param reflective Input reflective.
/// @param finish Input finish.
static void checkMachineBed(const Orion::Vertex& vertex, glm::vec3 p, bool& bed, bool reflective, glm::vec2 finish)
{
    if ((vertex.tint == Courageous::dark) && (p.y < .4f))
        bed = bed || (!reflective && (finish.x > .6f));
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
    return (std::abs(p.x) > 1.86f) || (p.y < 0) || (p.y > 2.9f) || (std::abs(p.z) > extent)
        || !static_cast<bool>(vertex.detail);
}

/// @brief Check machine metals.
/// @details Collect evidence of paint, steel and brass on glossy surfaces.
/// @param vertex Input vertex.
/// @param hasSteel Updated has steel.
/// @param hasBrass Updated has brass.
/// @param metal Input metal.
/// @param allowBrass Input allow brass.
static void checkMachineMetals(
    const Orion::Vertex& vertex, bool& hasSteel, bool& hasBrass, float metal, bool allowBrass)
{
    hasSteel = hasSteel || ((vertex.tint == Courageous::steel) && (metal > .6f));
    hasBrass = hasBrass || ((vertex.tint == Courageous::brass.tint) && (metal > .8f) && allowBrass);
}

/// @brief Test whether a machinery vertex belongs to painted low-metal casing.
/// @details Recognises grey or teal paint below the metallic threshold.
/// @param vertex Surface vertex under inspection.
/// @param metal Average metalness for the vertex detail layer.
/// @return True when the vertex represents painted machinery casing.
static bool isPaintedCasing(const Orion::Vertex& vertex, float metal)
{
    return (((vertex.tint == Courageous::grey) || (vertex.tint == Courageous::teal)) && (metal < .15f));
}

/// @brief Inspect the finishes on each type of machinery.
/// @details Sample a representative unit on each deck, including the pump end cap.
TEST_F(DeckWalk, MachineryFinishes)
{
    Orion::Surface surface = registry.surface("Machinery spaces");
    ASSERT_NE(surface.details->environment, 0u);
    EXPECT_NE(surface.details, registry.surface("Flight deck").details);
    const Orion::DetailMaps& maps   = *surface.details;
    std::vector<glm::vec2> response = averageLayerResponse(maps);
    for (glm::vec3 base : { glm::vec3(2.4f, -22.1f, -35), { 2.4f, -22.1f, -31 }, { 2.4f, -19, -35 }, { 4.8f, -16, -36 },
             { 5, -22.1f, -21 }, { 4.8f, -22.1f, 18 } }) {
        SCOPED_TRACE(testing::Message() << base.y << ", " << base.z);
        bool painted  = false;
        bool hasSteel = false;
        bool hasBrass = false;
        bool bed      = false;
        bool pump     = (orion::exactEqual(base.z, -35)) && (base.y < -20);
        float extent  = orion::exactEqual(base.z, 18) ? 4.51f : pump ? 1.71f : 2.71f;
        for (const Orion::Vertex& vertex : *surface.mesh) {
            glm::vec3 p = vertex.position - base;
            if (outsideMachine(p, extent, vertex))
                continue;
            glm::vec2 finish = response.at(vertex.detail);
            bool reflective
                = static_cast<bool>(maps.reflectiveLayers & (1u << static_cast<unsigned>(vertex.detail - 1)));
            checkMachineBed(vertex, p, bed, reflective, finish);
            if (!reflective || (finish.x > .5f))
                continue;
            painted = painted || isPaintedCasing(vertex, finish.y);
            checkMachineMetals(vertex, hasSteel, hasBrass, finish.y, !pump || (p.y < 1.4f));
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
        Orion::Surface surface        = registry.surface(key);
        const Orion::DetailMaps& maps = *surface.details;
        ASSERT_GT(maps.environment, 0u);
        bool varied   = false;
        unsigned seen = 0;
        for (const Orion::Vertex& vertex : *surface.mesh) {
            if (!static_cast<bool>(vertex.detail) || (vertex.detail > 32))
                continue;
            unsigned bit = 1u << static_cast<unsigned>(vertex.detail - 1);
            if (static_cast<bool>((seen & bit)) || !static_cast<bool>((maps.reflectiveLayers & bit)))
                continue;
            seen |= bit;
            const Orion::DetailLayer& finish = maps.layers[vertex.detail - 1];
            int smooth                       = 0;
            int satin                        = 0;
            for (glm::u8vec4 texel : finish.colour) {
                smooth += texel.a < 105;
                satin += texel.a > 125;
            }
            varied = varied || ((smooth > maps.size * maps.size / 20) && (satin > maps.size * maps.size / 20));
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
static void findSortieEntities(
    const Orion::World& live, Orion::Id& body, Orion::Id& spray, Orion::Id& store, Orion::Id& crew)
{
    for (const auto& [id, e] : live.entities()) {
        if ((e.name == "Swordfish body") && (orion::exactEqual(e.transform.position.y, 0)))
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
    Orion::Transform start   = live.at(1).transform;

    Orion::Controls launch { .fast = true, .actions = 8 };
    session.step({ }, launch);
    Orion::Id body  = 0;
    Orion::Id store = 0;
    Orion::Id spray = 0;
    Orion::Id crew  = 0;
    ASSERT_NO_FATAL_FAILURE(findSortieEntities(live, body, spray, store, crew));
    Orion::Transform parked      = live.at(body).transform;
    Orion::Transform loaded      = live.at(store).transform;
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
    Orion::Transform start   = live.at(1).transform;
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
        if (orion::exactEqual(body.transform.position.y, 0))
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
        EXPECT_GT(energy, 0.001 * layer.loop->size());
    }
}

/// @brief Check the parked aircraft run-up and wind-down.
/// @details Compare both sound layers with the shaft motion, distance and
/// folding state. Hangar propellers stay still throughout.
TEST_F(DeckWalk, SwordfishRunUp)
{
    press(0, 180);
    const Orion::World& live = session.world();
    Orion::Id prop           = 0;
    ASSERT_NO_FATAL_FAILURE(checkParkedPropellers(live, prop));
    const Orion::Entity& rotor  = live.at(prop);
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
    EXPECT_NEAR(
        std::abs(std::remainder(rotor.transform.rotation.z - angle, 360.f)), 90 * rotor.ambience->mix.rate, .01f);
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
    int crews                = 0;
    for (const auto& [id, entity] : live.entities()) {
        if (!entity.surface || entity.surface->key != "Swordfish body")
            continue;
        glm::vec3 p = entity.transform.position;
        bool onDeck = orion::exactEqual(p.y, 0);
        for (float station : { .76f, 1.86f, 2.78f }) {
            glm::vec3 head(0, 3.06f - .155f * station, station);
            glm::vec3 across(.19f, 0, 0);
            EXPECT_EQ(crosses("Swordfish", p + head - across, p + head + across), onDeck);
        }
        Orion::Id crew = 0;
        for (const auto& [child, part] : live.entities())
            if ((live.parent(child) == id) && part.surface.has_value() && (part.surface->key == "Swordfish crew"))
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
    int sloping            = 0;
    int reflective         = 0;
    for (const Orion::Vertex& v : *surface.mesh) {
        glm::vec3 p = v.position - glm::vec3(5, 0, 20);
        if ((p.x < 2) || (p.x > 3) || (p.y < 3.6f) || (p.z < -1.35f) || (p.z > .3f))
            continue;
        sloping += (v.normal.y > .7f) && (std::abs(v.normal.z) > .06f);
        if (static_cast<bool>(v.detail)
            && static_cast<bool>((surface.details->reflectiveLayers & (1u << static_cast<unsigned>(v.detail - 1)))))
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
                glm::vec3 fixed  = centre + glm::vec3(side * 1.071f, .023f, z);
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
        for (glm::vec3 p :
            { glm::vec3(.85f, 1.84f, -.64f), glm::vec3(.87f, 1.84f, -.03f), glm::vec3(.75f, 3.04f, -.56f) }) {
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
static void checkWingPins(
    const Orion::Entity& entity, const Orion::Surface& body, const Orion::Surface& panel, int& checked)
{
    for (float height : { 1.43f, 3.63f }) {
        glm::vec3 pin = entity.transform.position + glm::vec3(0, height, 0);
        auto rim      = [&](const Orion::Surface& surface, glm::mat4 transform, float offset) {
            return std::count_if(surface.mesh->begin(), surface.mesh->end(), [&](const Orion::Vertex& vertex) {
                glm::vec3 d = glm::vec3(transform * glm::vec4(vertex.position, 1)) - pin;
                return (std::abs(d.y - offset) < .001f) && (std::abs(glm::length(glm::vec2(d.x, d.z)) - .05f) < .001f);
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
    Orion::Surface body      = registry.surface("Swordfish body");
    for (float angle : { 45.f, 90.f, 0.f }) {
        press(static_cast<unsigned int>(orion::exactEqual(angle, 90) ? 0 : 8), orion::exactEqual(angle, 0) ? 180 : 90);
        int checked = 0;
        for (const auto& [id, entity] : live.entities()) {
            if (!entity.surface
                || (entity.surface->key != "Swordfish port" && entity.surface->key != "Swordfish starboard"))
                continue;
            if (!orion::exactEqual(live.at(live.parent(id)).transform.position.y, 0))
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
    Orion::Id body           = 0;
    Orion::Id wing           = 0;
    for (const auto& [id, entity] : live.entities()) {
        if (entity.surface.has_value() && (entity.surface->key == "Swordfish body")
            && (orion::exactEqual(entity.transform.position.y, 0)))
            body = id;
    }
    ASSERT_NE(body, 0u);
    for (const auto& [id, entity] : live.entities())
        if ((live.parent(id) == body) && entity.surface.has_value() && (entity.surface->key == "Swordfish starboard"))
            wing = id;
    ASSERT_NE(wing, 0u);
    auto position = [&] { return live.at(body).transform.position; };
    auto angle    = [&] { return live.at(wing).transform.rotation.y; };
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
            ASSERT_LT(std::abs(p.x), z < -5.3f ? 2.6f : z > 3.8f ? 4.1f : 6.7f);
        }
    }
}

/// @brief Verify aft lift transport, clearance, unfolding and deck delivery.
/// @details Drives the folded aircraft up from the hangar and back down to rest.
/// @tparam PressFn Callable stepping simulation ticks for a key mask.
/// @param live Active simulation world.
/// @param assembly Entity IDs belonging to the Swordfish assembly.
/// @param body Root entity ID of the aircraft body.
/// @param crew Crew entity ID hidden while folded.
/// @param press Key input helper for stepping simulation ticks.
template <typename PressFn>
static void runAftLiftCycle(const Orion::World& live, const std::vector<Orion::Id>& assembly, Orion::Id body,
    Orion::Id crew, const PressFn& press)
{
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
    Orion::Id body           = 0;
    for (const auto& [id, entity] : live.entities())
        if (entity.surface.has_value() && (entity.surface->key == "Swordfish body")
            && (orion::exactEqual(entity.transform.position.z, 56.5f)))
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
    runAftLiftCycle(live, assembly, body, crew,
        [this](unsigned actions, int ticks, bool fast = false) { press(actions, ticks, fast); });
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
    Orion::Id body           = 0;
    for (const auto& [id, entity] : live.entities())
        if (entity.surface.has_value() && (entity.surface->key == "Swordfish body")
            && (orion::exactEqual(entity.transform.position.y, 0)))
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

}
} // namespace Courageous
