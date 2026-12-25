#include "CourageousTestFixture.h"

/// @file
/// @brief Check sailor views, proportions, stair clearance and soles.

namespace Courageous {
namespace {

/// @brief Keep lift daylight within the exterior lighting range.
/// @details Probe both stepped wells under fully open skies and verify that
/// the adjacent covered hangar retains a solid ceiling.
TEST_F(DeckWalk, AircraftLiftDaylight)
{
    const std::vector<Orion::Interior>& bays = registry.surface("Upper hangar").details->interiors;
    for (int i : { 0, 1 }) {
        const Orion::Interior& bay = bays[static_cast<unsigned long>(i)];
        int n                      = bay.resolution;
        ASSERT_EQ(bay.ceilingBlend.size(), size_t(n * n));
        float z    = static_cast<bool>(i) ? 84.8f : -18.f;
        int row    = int(n * (z - bay.low.z) / (bay.high.z - bay.low.z));
        int centre = row * n + n / 2;
        EXPECT_GT(bay.ceilingBlend[static_cast<unsigned long>(centre)], .5f);
        EXPECT_FLOAT_EQ(bay.ceilingBlend[static_cast<unsigned long>(row * n)], 0);
        float sky = bay.daylight[static_cast<unsigned long>(3 * n * n + centre)][i + 1];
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
    EXPECT_TRUE(
        std::ranges::any_of(frame.draws, [](const Orion::Draw& draw) { return draw.surface.key == "Naval rating"; }));
    EXPECT_NEAR(walk(forward, 60).z, behind.z - 1.5f, .002f);
    EXPECT_NEAR(walk(toggle, 1).z, start.z - 1.5f, .002f);
    frame = extract(session.world(), { });
    EXPECT_FALSE(
        std::ranges::any_of(frame.draws, [](const Orion::Draw& draw) { return draw.surface.key == "Naval rating"; }));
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
    float depth    = 0;
    float crown    = 0;
    float shoulder = 0;
    float hem      = 0;
    float knee     = 0;
    std::vector<float> tapeEdges;
    for (const Orion::Vertex& v : *registry.mesh("Naval rating")) {
        glm::vec3 p = v.position;
        if ((p.y > 1.15f) && (p.y < 1.46f)) {
            depth    = std::max(depth, std::abs(p.z));
            shoulder = std::max(shoulder, std::abs(p.x));
        }
        if ((p.z > .1f) && (std::abs(p.x) < .001f) && (p.y > 1.2f) && (p.y < 1.3f) && (v.tint.r > .8f))
            tapeEdges.push_back(p.y);
        if ((p.y > 1.7f) && (v.tint.b > .75f))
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
        if (entity.surface.has_value() && (entity.surface->key == "Trouser thigh"))
            thighs.push_back(id);
        if (entity.surface.has_value() && (entity.surface->key == "Deck shoe"))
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
static void checkStairClearance(
    const std::vector<Orion::Id>& shoes, const Orion::World& live, bool descending, int tick)
{
    for (Orion::Id shoe : shoes) {
        glm::mat4 model = live.matrix(shoe);
        for (const Orion::Vertex& vertex : *live.at(shoe).surface->mesh) {
            glm::vec4 point = model * glm::vec4(vertex.position, 1);
            float step      = std::floor((-7 - point.z) * 26 / 6);
            float top       = -5.18f * std::clamp((step + .5f) / 26, 0.f, 1.f);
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
        start.position          = descending ? glm::vec3(10.85f, 1.65f, -3.6f) : glm::vec3(10.85f, -3.53f, -16.4f);
        start.rotation.y        = descending ? 0 : 180;
        session.play(draft, registry);
        session.pause(true);
        session.step({ 0, -1, 0 });
        const Orion::World& live = session.world();
        std::vector<Orion::Id> thighs, shoes;
        ASSERT_NO_FATAL_FAILURE(findWalkingLimbs(live, thighs, shoes));
        float z     = start.position.z;
        int impacts = 0;
        for (int tick = 0; tick < 240; ++tick) {
            session.step(forward, Orion::Controls { .fast = true });
            float previous = z;
            for (Orion::Id thigh : thighs) {
                glm::vec3 hip(live.matrix(thigh)[3]);
                z           = hip.z;
                float floor = -5.18f * std::clamp((-7 - z) / 6, 0.f, 1.f);
                ASSERT_GT(hip.y - floor, .65f) << descending << " tick " << tick;
            }
            if ((previous < -7) && (previous > -13)) {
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
static void checkFootstepMaterials(const FirstFn& first, glm::vec3 deck, int normal, const Orion::Simulation& session,
    const std::shared_ptr<const std::vector<float>>& wood)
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
    int planted        = 0;
    int raised         = 0;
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
static void checkSupportedSoles(const std::vector<Orion::Id>& shoes, const Orion::World& live, int tick,
    std::array<bool, 26>& contacts, bool& supported)
{
    for (Orion::Id id : shoes) {
        glm::mat4 model = live.matrix(id);
        for (const Orion::Vertex& vertex : *live.at(id).surface->mesh) {
            glm::vec4 point = model * glm::vec4(vertex.position, 1);
            float step      = std::floor((-7 - point.z) * 26 / 6);
            float top       = -5.18f * std::clamp((step + .5f) / 26, 0.f, 1.f);
            ASSERT_GE(point.y, top - .001f) << tick << " " << point.z;
        }
        int index   = int(std::floor((-7 - model[3].z) * 26 / 6));
        float tread = -5.18f * std::clamp((index + .5f) / 26, 0.f, 1.f);
        float sole  = model[3].y - .09f;
        ASSERT_GE(sole, tread - .001f) << tick;
        if (std::abs(sole - tread) < .001f) {
            supported = true;
            if ((index >= 0) && (index < 26))
                contacts[static_cast<unsigned long>(index)] = true;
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
        if (entity.surface.has_value() && (entity.surface->key == "Deck shoe"))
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
        if (static_cast<bool>(pass)) {
            for (int tick = 0; tick < 60; ++tick)
                session.step({ }, { { 3, 0 } });
            walk({ }, 6); // Let the turn settle before traversing the flight.
        }
        Orion::Transform previous = session.world().at(1).transform;
        for (int tick = 0; tick < 400; ++tick) {
            float look = 0;
            if ((tick >= 190) && (tick < 210))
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
            float z               = -5 - tick * .025f;
            float floor           = -5.18f * std::clamp((-7 - z) / 6, 0.f, 1.f);
            glm::vec3 target(10.85f, floor + 1.12f, z);
            ASSERT_GT(view.position.z, z + .5f);
            for (int i = 1; i <= 20; ++i) {
                glm::vec3 point = glm::mix(target, view.position, i / 20.f);
                float step      = std::floor((-7 - point.z) * 26 / 6);
                float top       = -5.18f * std::clamp((step + .5f) / 26, 0.f, 1.f);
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
    Orion::Id body           = 0;
    for (const auto& [id, entity] : live.entities())
        if (entity.surface.has_value() && (entity.surface->key == "Naval rating"))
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
    float release  = live.at(body).transform.rotation.y;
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
    Orion::Id body           = 0;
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
            before[static_cast<unsigned long>(i)] = live.matrix(shoes[static_cast<unsigned long>(i)])[3];
        int segment = tick / 17 % 4;
        session.step(forward + port * float(segment == 1 ? 1 : segment == 3 ? -1 : 0));
        ASSERT_GT(live.at(body).transform.position.y, -.1f);
        bool planted = false;
        for (int i = 0; i < 2; ++i) {
            glm::vec3 footPosition = live.matrix(shoes[static_cast<unsigned long>(i)])[3];
            float travel           = glm::distance(footPosition, before[static_cast<unsigned long>(i)]);
            ASSERT_LT(travel, .12f) << tick;
            planted = planted || ((travel < .0001f) && (std::abs(footPosition.y - .09f) < .0001f));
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
        if (entity.surface.has_value() && (entity.surface->key == "Deck shoe"))
            shoes.push_back(id);
    ASSERT_EQ(shoes.size(), 2u);
    std::array<float, 2> lift { };
    for (int tick = 0; tick < 90; ++tick) {
        session.step({ }, { { tick < 60 ? 2.f : 0.f, 0 } });
        int grounded = 0;
        for (int i = 0; i < 2; ++i) {
            glm::vec3 ankle                     = live.matrix(shoes[static_cast<unsigned long>(i)])[3];
            float height                        = ankle.y - .09f;
            lift[static_cast<unsigned long>(i)] = std::max(lift[static_cast<unsigned long>(i)], height);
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
} // namespace Courageous
