#include <algorithm>
#include <array>
#include <cmath>
#include <gtest/gtest.h>
#include <limits>
#include <orion/Character.h>
#include <orion/Document.h>
#include <orion/Environment.h>
#include <orion/MeshBuilder.h>
#include <orion/Motion.h>
#include <orion/Navigation.h>
#include <orion/Simulation.h>
#include <orion/Vehicle.h>
#include <sstream>
#include <type_traits>

/// @file
/// @brief Verifies biped motion, flight sequences and payload release.

namespace orion::Tests {

/// @brief Match landing reports to the articulated shoe.
/// @details Count only the first grounded tick following a swing.
TEST(BipedMotion, Footfall)
{
    World world;
    Biped figure;
    figure.create(world, { });
    figure.articulate(world, { });
    Transform eye;
    eye.position.y = 1.65f;
    glm::vec3 move(0, 0, -.025f);
    int reports = 0;
    for (int tick = 0; tick < 60; ++tick) {
        eye.position += move;
        figure.pose(world, eye, 1.65f, move);
        if (!figure.footfall)
            continue;
        glm::vec3 sole(world.matrix(figure.feet[static_cast<unsigned long>(reports % 2)])[3]);
        sole.y -= figure.ankleHeight;
        EXPECT_LT(glm::distance(sole, *figure.footfall), .001f);
        ++reports;
    }
    EXPECT_EQ(reports, 3);
    figure.resetStride();
    EXPECT_FALSE(figure.footfall);
}

/// @brief Check running contacts.
/// @details Measure airborne frames and bound drift while a foot is planted.
/// @param world World borrowed for the duration of the call.
/// @param figure Input figure.
/// @param tick Current simulation tick.
/// @param previous State at the preceding step.
/// @param airborne Updated airborne.
static void checkRunningContacts(
    const World& world, const Biped& figure, int tick, std::array<glm::vec3, 2>& previous, int& airborne)
{
    for (int i = 0; i < 2; ++i) {
        glm::vec3 ankle(world.matrix(figure.feet[static_cast<unsigned long>(i)])[3]);
        if ((tick > 60) && (ankle.y < figure.ankleHeight + .001f)
            && (previous[static_cast<unsigned long>(i)].y < figure.ankleHeight + .001f)) {
            EXPECT_LT(glm::distance(ankle, previous[static_cast<unsigned long>(i)]), .001f);
        }
        previous[static_cast<unsigned long>(i)] = ankle;
    }
    if (std::min(previous[0].y, previous[1].y) > figure.ankleHeight + .01f)
        ++airborne;
}

/// @brief Check rest pose.
/// @details Allow the running pose to settle before measuring foot height.
/// @param figure Updated figure.
/// @param world World borrowed for the duration of the call.
/// @param eye Input eye.
static void checkRestPose(Biped& figure, World& world, const Transform& eye)
{
    for (int tick = 0; tick < 30; ++tick)
        figure.pose(world, eye, 1.65f, glm::vec3(0));
    EXPECT_NEAR(world.at(figure.body).transform.rotation.x, 0, .001f);
    for (Id foot : figure.feet)
        EXPECT_NEAR(world.matrix(foot)[3].y, figure.ankleHeight, .001f);
}

/// @brief Measure running and stair motion relative to the walking plane.
/// @details Count contacts and airborne frames, then verify recovery after stopping.
TEST(BipedMotion, RunningAndStairBounce)
{
    StairFlight flight { { 0, 0, 0 }, { 0, 5.18f, -6 }, 1 };
    for (int slope : { 0, 1, -1 }) {
        World world;
        Biped figure;
        figure.create(world, { });
        figure.articulate(world, { });
        Transform eye;
        eye.position.z = slope < 0 ? -6 : 0;
        eye.rotation.y = slope < 0 ? 180 : 0;
        glm::vec3 move(0, 0, (static_cast<bool>(slope) ? -1.5f * slope : -4.f) * float(Step::seconds));
        int contacts = 0;
        int airborne = 0;
        std::array<glm::vec3, 2> previous { };
        float low  = 1;
        float high = -1;
        for (int tick = 0; tick < 120; ++tick) {
            eye.position += move;
            float floor    = static_cast<bool>(slope) ? flight.height(-eye.position.z / 6) : 0;
            eye.position.y = floor + 1.65f;
            figure.pose(world, eye, 1.65f, move, static_cast<bool>(slope) ? &flight : nullptr);
            if (tick < 60)
                continue;
            float offset = world.at(figure.body).transform.position.y - floor;
            low          = std::min(low, offset);
            high         = std::max(high, offset);
            contacts += figure.footfall.has_value();
            if (!static_cast<bool>(slope)) {
                checkRunningContacts(world, figure, tick, previous, airborne);
            }
        }
        EXPECT_LT(high - low, .045f) << slope;
        if (!static_cast<bool>(slope)) {
            EXPECT_GE(contacts, 3);
            EXPECT_LE(contacts, 4);
            EXPECT_GT(airborne, 5);
            EXPECT_LT(world.at(figure.body).transform.rotation.x, -5);
            EXPECT_GT(world.at(figure.elbows[0]).transform.rotation.x, 50);
            checkRestPose(figure, world, eye);
        }
    }
}

/// @brief Check limb hierarchy.
/// @details Check joint parents and record initial ankle positions.
/// @param world World borrowed for the duration of the call.
/// @param figure Input figure.
/// @return Ankle positions in world metres.
static std::array<glm::vec3, 2> checkLimbHierarchy(const World& world, const Biped& figure)
{
    std::array<glm::vec3, 2> previous;
    for (int i = 0; i < 2; ++i) {
        EXPECT_EQ(
            world.parent(figure.elbows[static_cast<unsigned long>(i)]), figure.arms[static_cast<unsigned long>(i)]);
        EXPECT_EQ(
            world.parent(figure.knees[static_cast<unsigned long>(i)]), figure.legs[static_cast<unsigned long>(i)]);
        EXPECT_EQ(
            world.parent(figure.feet[static_cast<unsigned long>(i)]), figure.knees[static_cast<unsigned long>(i)]);
        previous[static_cast<unsigned long>(i)] = world.matrix(figure.feet[static_cast<unsigned long>(i)])[3];
    }
    return previous;
}

/// @brief Step a biped along one direction and check sole contacts and joint bounds.
/// @details Advances 80 steps, verifying ground contact and limb flexion limits.
/// @param world World containing the biped hierarchy.
/// @param figure Articulated biped under test.
/// @param direction Unit walking direction in local space.
/// @param eye Mutable camera transform updated each step.
static void walkBipedDirection(World& world, Biped& figure, glm::vec3 direction, Transform& eye)
{
    glm::vec3 delta = glm::mat3(eye.matrix()) * direction * 0.025f;
    figure.pose(world, eye, 1.65f, glm::vec3(0));
    std::array<glm::vec3, 2> previous = checkLimbHierarchy(world, figure);
    float flex                        = 0.0f;
    float bend                        = 0.0f;
    for (int step = 0; step < 80; ++step) {
        eye.position += delta;
        figure.pose(world, eye, 1.65f, delta);
        bool contact = false;
        for (int i = 0; i < 2; ++i) {
            glm::mat4 shoe = world.matrix(figure.feet[static_cast<unsigned long>(i)]);
            glm::vec3 p(shoe[3]);
            EXPECT_GE(p.y, figure.ankleHeight - 0.0001f);
            if ((p.y < figure.ankleHeight + 0.0001f)
                && (glm::distance(previous[static_cast<unsigned long>(i)], p) < 0.0002f)) {
                contact = true;
            }
            EXPECT_NEAR(shoe[1].y, 1.0f, 0.0001f);
            if (orion::exactEqual(direction.z, 0.0f)) {
                EXPECT_NEAR(p.x, 0.0f, 0.001f);
            }
            previous[static_cast<unsigned long>(i)] = p;
            flex = std::max(flex, std::abs(world.at(figure.knees[static_cast<unsigned long>(i)]).transform.rotation.x));
            bend
                = std::max(bend, std::abs(world.at(figure.elbows[static_cast<unsigned long>(i)]).transform.rotation.x));
        }
        EXPECT_TRUE(contact) << step;
        EXPECT_LT(previous[1].z, previous[0].z);
    }
    EXPECT_GT(flex, 20.0f);
    EXPECT_GT(bend, 5.0f);
}

/// @brief Check joint hierarchy and direction-dependent foot placement.
/// @details Compare successive sole positions over multiple steps, then stop on a rising platform.
TEST(BipedMotion, BipedFootPlacement)
{
    Registry registry;
    Surface cube = registry.surface("Cube");
    for (glm::vec3 direction : { glm::vec3(0, 0, -1), glm::vec3(0, 0, 1), glm::vec3(1, 0, 0), glm::vec3(-1, 0, 0),
             glm::normalize(glm::vec3(1, 0, -1)) }) {
        World world;
        Biped figure;
        EXPECT_THROW(figure.articulate(world, { cube, cube, cube }), std::logic_error);
        figure.create(world, { cube, cube, cube });
        figure.articulate(world, { cube, cube, cube });
        EXPECT_THROW(figure.articulate(world, { cube, cube, cube }), std::logic_error);
        Transform eye;
        eye.rotation.y = 90.0f;
        eye.position   = { 0.0f, 1.65f, 0.0f };
        walkBipedDirection(world, figure, direction, eye);
        for (int i = 0; i < 30; ++i) {
            eye.position.y += 0.01f;
            figure.pose(world, eye, 1.65f, glm::vec3(0.0f, 0.01f, 0.0f));
        }
        for (Id foot : figure.feet) {
            EXPECT_NEAR(world.matrix(foot)[3].y, 0.3f + figure.ankleHeight, 0.0001f);
        }
    }
}

/// @brief Keep feet ordered and the stance shoe fixed through turns and reversals.
/// @details Track a toe and heel on each sole during short changes of direction.
TEST(BipedMotion, BipedSteering)
{
    World world;
    Registry registry;
    Surface cube = registry.surface("Cube");
    Biped figure;
    figure.create(world, { cube, cube, cube });
    figure.articulate(world, { cube, cube, cube });
    Transform eye;
    eye.position.y = 1.65f;
    figure.pose(world, eye, 1.65f, glm::vec3(0));
    for (int i = 0; i < 90; ++i) {
        std::array<glm::mat4, 2> previous { world.matrix(figure.feet[0]), world.matrix(figure.feet[1]) };
        if (i >= 40)
            eye.rotation.y += 1;
        glm::mat3 axes(eye.matrix());
        glm::vec3 delta = axes * glm::vec3(i < 6 ? .025f : i < 28 ? -.025f : 0, 0, i < 28 ? 0 : -.025f);
        eye.position += delta;
        figure.pose(world, eye, 1.65f, delta);
        bool fixed = false;
        for (int side = 0; side < 2; ++side) {
            glm::mat4 foot = world.matrix(figure.feet[static_cast<unsigned long>(side)]);
            glm::vec4 toe(0, -figure.ankleHeight, -.17f, 1), heel(0, -figure.ankleHeight, .06f, 1);
            if ((std::abs((foot * toe).y) < .0001f)
                && (glm::distance(foot * toe, previous[static_cast<unsigned long>(side)] * toe) < .0001f)
                && (glm::distance(foot * heel, previous[static_cast<unsigned long>(side)] * heel) < .0001f))
                fixed = true;
        }
        EXPECT_TRUE(fixed) << i;
        glm::vec3 span(world.matrix(figure.feet[1])[3] - world.matrix(figure.feet[0])[3]);
        EXPECT_GT(glm::dot(span, axes[0]), .12f) << i;
    }
}

/// @brief Count stair contacts.
/// @details Count grounded and stationary soles independently.
/// @param grounded Updated grounded.
/// @param planted Updated planted.
/// @param ankle Input ankle.
/// @param last Input last.
/// @param clearance Input clearance.
static void countStairContacts(int& grounded, int& planted, glm::vec3 ankle, glm::vec3 last, float clearance)
{
    if (std::abs(clearance) < .001f) {
        ++grounded;
        if (glm::distance(last, ankle) < .0002f)
            ++planted;
    }
}

/// @brief Follow discrete steps along a flight oriented across the world X axis.
/// @details Verify stationary support through both directions and at rest between landings.
TEST(BipedMotion, BipedStairContacts)
{
    World world;
    Registry registry;
    Surface cube = registry.surface("Cube");
    Biped figure;
    figure.create(world, { cube, cube, cube });
    figure.articulate(world, { cube, cube, cube });
    StairFlight flight { { 0, 0, 2 }, { 3, 2, 2 }, 1 };
    Transform eye;
    eye.rotation.y = -90;
    eye.position   = { -.6f, 1.65f, 2 };
    std::array<glm::vec3, 2> previous { };
    figure.pose(world, eye, 1.65f, glm::vec3(0), &flight);
    for (int i = 0; i < 2; ++i)
        previous[static_cast<unsigned long>(i)] = world.matrix(figure.feet[static_cast<unsigned long>(i)])[3];
    for (float travel : { .025f, -.025f }) {
        float firstDeckStep = 0;
        for (int tick = 0; tick < 198; ++tick) {
            float dx = (tick >= 80) && (tick < 110) ? 0 : travel;
            eye.position.x += dx;
            eye.position.y = 1.65f + std::clamp(eye.position.x / 3, 0.f, 1.f) * 2;
            figure.pose(world, eye, 1.65f, glm::vec3(dx, 0, 0), &flight);
            int planted  = 0;
            int grounded = 0;
            for (int i = 0; i < 2; ++i) {
                glm::mat4 shoe = world.matrix(figure.feet[static_cast<unsigned long>(i)]);
                glm::vec3 ankle(shoe[3]);
                float level = std::clamp((std::floor(ankle.x / .3f) + .5f) * .2f, 0.f, 2.f);
                float sole  = ankle.y - figure.ankleHeight;
                ASSERT_GE(sole, level - .001f) << tick;
                EXPECT_NEAR(shoe[1].y, 1, .0001f);
                countStairContacts(grounded, planted, ankle, previous[static_cast<unsigned long>(i)], sole - level);
                previous[static_cast<unsigned long>(i)] = ankle;
            }
            ASSERT_GE(planted, tick == 109 ? 2 : 1) << tick;
            // The flight remains available for shoe clearance on the landing.
            // The first step beyond it must already use the normal stride.
            float beyond = travel > 0 ? eye.position.x - 3 : -eye.position.x;
            if ((beyond > std::abs(travel)) && (grounded == 2) && (orion::exactEqual(firstDeckStep, 0)))
                firstDeckStep = beyond;
        }
        EXPECT_NEAR(firstDeckStep, figure.stepLength, std::abs(travel));
    }
}

/// @brief Check double stride.
/// @details Expect two treads per stride before deceleration.
/// @param previous State at the preceding step.
/// @param eye Input eye.
/// @param index Zero-based position.
/// @param rise Input rise.
/// @param doubles Updated doubles.
static void checkDoubleStride(int previous, const Transform& eye, int index, float rise, int& doubles)
{
    if ((previous >= 0) && (eye.position.z > -3.5f)) {
        EXPECT_EQ(index - previous, 2) << rise;
        ++doubles;
    }
}

/// @brief Check stair cadence.
/// @details Compare heel lift and stride counts on stairs and level ground.
/// @param rise Input rise.
/// @param heelLift Input heel lift.
/// @param doubles Input doubles.
/// @param singles Input singles.
static void checkStairCadence(float rise, float heelLift, int doubles, int singles)
{
    if (rise > 0) {
        EXPECT_GT(heelLift, .5f);
    } else {
        EXPECT_LT(heelLift, .01f);
    }
    EXPECT_GE(doubles, 2);
    EXPECT_GE(singles, 2);
}

/// @brief Check fast stair contacts and the return to walking.
/// @details Count tread intervals at steady speed on steep and shallow flights.
/// Change speed mid-flight and verify the next completed strides follow suit.
TEST(BipedMotion, FastStairContacts)
{
    for (float rise : { 5.18f, 2.8f, -5.18f, -2.8f }) {
        StairFlight stairs { { 0, 0, 0 }, { 0, rise, -6 }, 1 };
        World world;
        Biped figure;
        figure.create(world, { });
        figure.articulate(world, { });
        Transform eye;
        int previous   = -1;
        int doubles    = 0;
        int singles    = 0;
        bool slowing   = true;
        float heelLift = 0;
        while (eye.position.z > -6) {
            float speed = eye.position.z > -3.5f ? 2.4f : 1.5f;
            glm::vec3 move(0, 0, -speed * float(Step::seconds));
            eye.position += move;
            float floor    = stairs.height(std::min(1.f, -eye.position.z / 6));
            eye.position.y = floor + 1.65f;
            figure.pose(world, eye, 1.65f, move, &stairs);
            ASSERT_GT(world.at(figure.body).transform.position.y - floor, -.27f) << rise << " at " << eye.position.z;
            if (speed > 2) {
                for (Id shoe : figure.feet)
                    heelLift = std::max(heelLift, world.matrix(shoe)[2].y);
            }
            if (!figure.footfall)
                continue;
            int index = int(std::floor(-figure.footfall->z * stairs.treadCount() / 6));
            checkDoubleStride(previous, eye, index, rise, doubles);
            if ((eye.position.z <= -3.5f) && (index < stairs.treadCount())) {
                // An airborne shoe completes the stride planned at toe-off.
                if (!slowing || (index - previous != 2)) {
                    EXPECT_EQ(index - previous, 1) << rise;
                    ++singles;
                }
                slowing = false;
            }
            previous = index;
        }
        checkStairCadence(rise, heelLift, doubles, singles);
    }
}

/// @brief Keep the hips above the landing when a run meets a stair flight.
/// @details Vary the approach by one tick through a full running cycle.
/// Measure both hips against the incline from either end through the exit.
TEST(BipedMotion, RunningStairApproach)
{
    StairFlight stairs { { 0, 0, 0 }, { 0, 5.18f, -6 }, 1 };
    for (float sign : { 1.f, -1.f }) {
        for (int phase = 0; phase < 32; ++phase) {
            World world;
            Biped figure;
            figure.create(world, { });
            figure.articulate(world, { });
            Transform eye;
            eye.rotation.y  = sign > 0 ? 0 : 180;
            glm::vec3 floor = sign > 0 ? stairs.start : stairs.end;
            floor.z += sign * (3 + phase * 4 * float(Step::seconds));
            float lowest = figure.hip.y;
            for (int tick = 0; tick < 360; ++tick) {
                float speed = stairs.supports(floor, .6f) ? 2.4f : 4.f;
                glm::vec3 move(0, 0, -sign * speed * float(Step::seconds));
                floor.z += move.z;
                floor.y      = stairs.height(std::clamp(-floor.z / 6, 0.f, 1.f));
                eye.position = floor + glm::vec3(0, 1.65f, 0);
                figure.pose(world, eye, 1.65f, move, stairs.supports(floor, 2 * figure.stepLength) ? &stairs : nullptr);
                for (Id leg : figure.legs)
                    lowest = std::min(lowest, world.matrix(leg)[3].y - floor.y);
            }
            EXPECT_GT(lowest, .65f) << sign << " phase " << phase;
        }
    }
}

/// @brief Keep a normal deck stride until the next step reaches a stair.
/// @details Compare identical walks with and without a nearby flight at both ends.
TEST(BipedMotion, StairApproach)
{
    Registry registry;
    Surface cube = registry.surface("Cube");
    StairFlight stairs { { 0, 0, 0 }, { 0, 2, -3 }, 1 };
    for (float sign : { 1.f, -1.f }) {
        World world;
        Biped deck;
        Biped approach;
        for (Biped* figure : { &deck, &approach }) {
            figure->create(world, { cube, cube, cube });
            figure->articulate(world, { cube, cube, cube });
        }
        Transform eye;
        eye.position = sign > 0 ? stairs.start : stairs.end;
        eye.position.y += 1.65f;
        eye.position.z += sign * 1.05f;
        eye.rotation.y = sign > 0 ? 0 : 180;
        glm::vec3 delta(0, 0, -.025f * sign);
        for (int tick = 0; tick < 11; ++tick) {
            eye.position += delta;
            deck.pose(world, eye, 1.65f, delta);
            approach.pose(world, eye, 1.65f, delta, &stairs);
            for (int i = 0; i < 2; ++i)
                ASSERT_LT(glm::distance(world.matrix(deck.feet[static_cast<unsigned long>(i)])[3],
                              world.matrix(approach.feet[static_cast<unsigned long>(i)])[3]),
                    .0001f);
        }
    }
}

/// @brief Maintain follow framing in low overhead clearance.
/// @details The camera draws closer along the requested viewing ray.
TEST(CameraFollow, FollowHeadroom)
{
    FollowCamera camera;
    Transform eye;
    eye.rotation.x = -21;
    camera.begin(eye, true);
    ASSERT_TRUE(camera.place(eye, 2.5f, -48, .32f));
    EXPECT_NEAR(eye.rotation.x, -36, .001f);
    EXPECT_NEAR(eye.position.y, .32f, .001f);
    EXPECT_NEAR(eye.position.z, (.32f + camera.targetDrop) / std::tan(glm::radians(36.f)), .001f);
}

/// @brief Shorten a follow boom pointing uphill without affecting unrelated floors.
/// @details Test a rotated flight and ignore stairs behind another deck or ahead of the walker.
TEST(CameraFollow, FollowAboveStairs)
{
    StairFlight stairs { { 0, 0, 0 }, { 4, 3, 0 }, 1 };
    Transform eye;
    eye.position   = { 2, 3.15f, 0 };
    eye.rotation.y = 90;
    FollowCamera camera;
    camera.begin(eye, true);
    float reach = camera.stairReach(eye, stairs, 1.65f, 2.5f);
    ASSERT_LT(reach, 2.5f);
    ASSERT_TRUE(camera.place(eye, reach));
    EXPECT_GT(eye.position.y, eye.position.x * .75f + .25f);
    camera.begin(eye, false);
    eye.rotation.y = -90;
    EXPECT_EQ(camera.stairReach(eye, stairs, 1.65f, 2.5f), 2.5f);
    eye.rotation.y = 90;
    eye.position.y += 3;
    EXPECT_EQ(camera.stairReach(eye, stairs, 1.65f, 2.5f), 2.5f);
}

/// @brief Keep planted shoes within a natural angle during continuous steering.
/// @details Turn through the yaw wrap in both directions, with a planted foot on every tick.
TEST(BipedMotion, BipedRapidTurn)
{
    World world;
    Registry registry;
    Surface cube = registry.surface("Cube");
    Biped figure;
    figure.create(world, { cube, cube, cube });
    figure.articulate(world, { cube, cube, cube });
    Transform eye;
    eye.position.y = 1.65f;
    figure.pose(world, eye, 1.65f, glm::vec3(0));
    for (int tick = 0; tick < 200; ++tick) {
        std::array<glm::mat4, 2> previous { world.matrix(figure.feet[0]), world.matrix(figure.feet[1]) };
        if (tick >= 16)
            eye.rotation.y = std::remainder(eye.rotation.y + (tick < 110 ? 3.f : -3.f), 360.f);
        glm::mat3 basis(eye.matrix());
        glm::vec3 delta = -.025f * basis[2];
        eye.position += delta;
        figure.pose(world, eye, 1.65f, delta);
        bool planted = false;
        for (int i = 0; i < 2; ++i) {
            glm::mat4 shoe = world.matrix(figure.feet[static_cast<unsigned long>(i)]);
            ASSERT_GT(glm::dot(glm::vec3(shoe[2]), basis[2]), std::cos(glm::radians(50.f))) << tick;
            if ((glm::distance(previous[static_cast<unsigned long>(i)][3], shoe[3]) < .0001f)
                && (glm::distance(previous[static_cast<unsigned long>(i)][2], shoe[2]) < .0001f)
                && (std::abs(shoe[3].y - figure.ankleHeight) < .0001f))
                planted = true;
        }
        ASSERT_TRUE(planted) << tick;
    }
}

/// @brief Limit each tick independently and stop turning on release.
/// @details Check direct control, saturation, fine correction, reversal and perspective changes.
TEST(CameraFollow, FollowTurn)
{
    FollowCamera camera;
    Transform eye;
    EXPECT_FLOAT_EQ(camera.turn(45, 120), 45);
    camera.begin(eye, true);
    EXPECT_FLOAT_EQ(camera.turn(.5f, 120), .5f);
    EXPECT_FLOAT_EQ(camera.turn(600, 120), 2);
    EXPECT_FLOAT_EQ(camera.turn(0, 120), 0);
    EXPECT_FLOAT_EQ(camera.turn(-600, 120), -2);
    EXPECT_FLOAT_EQ(camera.turn(-.25f, 120), -.25f);
    EXPECT_FLOAT_EQ(camera.turn(0, 120), 0);
    EXPECT_FLOAT_EQ(camera.turn(-30, 120), -2);
    EXPECT_FLOAT_EQ(camera.turn(1, 120), 1);
    EXPECT_FLOAT_EQ(camera.turn(0, 120), 0);
    EXPECT_FLOAT_EQ(camera.turn(20, 120), 2);
    EXPECT_FLOAT_EQ(camera.turn(10, 0), 10);
    EXPECT_FLOAT_EQ(camera.turn(0, 120), 0);
    camera.turn(90, 120);
    camera.begin(eye, false);
    camera.begin(eye, true);
    camera.begin(eye, false);
    camera.begin(eye, true);
    EXPECT_FLOAT_EQ(camera.turn(0, 120), 0);
}

/// @brief Smooth capped follow input with a short exponential release.
/// @details Check decay, reversal, reset and independence from excess input.
TEST(CameraFollow, FollowTurnDecay)
{
    FollowCamera camera;
    Transform eye;
    camera.begin(eye, true);
    camera.turnHalfLife = .01f;
    float initial       = camera.turn(600, 180);
    EXPECT_GT(initial, 1.5f);
    EXPECT_LT(initial, 3);
    float previous = initial;
    for (int tick = 0; tick < 30; ++tick)
        previous = camera.turn(600, 180);
    EXPECT_NEAR(previous, 3, .001f);
    float tail = 0;
    for (int tick = 0; tick < 6; ++tick) {
        float next = camera.turn(0, 180);
        EXPECT_GE(next, 0);
        EXPECT_LE(next, previous * .35f);
        tail += next;
        previous = next;
    }
    EXPECT_GT(tail, .5f);
    EXPECT_LT(tail, 1.5f);
    EXPECT_EQ(previous, 0);
    camera.turn(600, 180);
    EXPECT_LT(camera.turn(-.1f, 180), 0);
    camera.begin(eye, false);
    camera.begin(eye, true);
    EXPECT_EQ(camera.turn(45, 180), 45);
    camera.begin(eye, false);
    camera.begin(eye, true);
    EXPECT_EQ(camera.turn(0, 180), 0);
}

/// @brief Bound shoe travel and leg extension as diagonal input changes mid-step.
/// @details Sweep the transition across the stride, checking each side and both directions.
TEST(BipedMotion, BipedDiagonalTransitions)
{
    Registry registry;
    Surface cube  = registry.surface("Cube");
    float longest = 0;
    float fastest = 0;
    float drop    = 0;
    for (int phase = 0; phase < 22; ++phase) {
        World world;
        Biped figure;
        figure.create(world, { cube, cube, cube });
        figure.articulate(world, { cube, cube, cube });
        Transform eye;
        eye.position.y = 1.65f;
        figure.pose(world, eye, 1.65f, glm::vec3(0));
        for (int tick = 0; tick < 160; ++tick) {
            int segment     = std::max(0, tick - phase) / 17;
            float lateral   = segment % 2 == 0 ? 0 : segment % 4 == 1 ? 1 : -1;
            glm::vec3 delta = .025f * glm::normalize(glm::vec3(lateral, 0, static_cast<bool>(phase % 2) ? 1 : -1));
            std::array<glm::vec3, 2> before;
            for (int i = 0; i < 2; ++i)
                before[static_cast<unsigned long>(i)] = world.matrix(figure.feet[static_cast<unsigned long>(i)])[3];
            eye.position += delta;
            figure.pose(world, eye, 1.65f, delta);
            drop       = std::max(drop, -world.at(figure.body).transform.position.y);
            bool fixed = false;
            for (int i = 0; i < 2; ++i) {
                glm::vec3 foot   = world.matrix(figure.feet[static_cast<unsigned long>(i)])[3];
                glm::vec3 offset = foot - glm::vec3(world.matrix(figure.legs[static_cast<unsigned long>(i)])[3]);
                longest          = std::max(longest, std::hypot(offset.x, offset.z));
                float travel     = glm::distance(before[static_cast<unsigned long>(i)], foot);
                fastest          = std::max(fastest, travel);
                fixed            = fixed || ((travel < .0001f) && (std::abs(foot.y - figure.ankleHeight) < .0001f));
            }
            ASSERT_TRUE(fixed) << phase << " " << tick;
        }
    }
    EXPECT_LT(longest, .39f);
    EXPECT_LT(fastest, .12f);
    EXPECT_LT(drop, .1f);
}

/// @brief Fixed shoe.
/// @details Require both toe and heel to stay planted.
/// @param shoe Input shoe.
/// @param toe Input toe.
/// @param heel Input heel.
/// @param last Input last.
/// @return True when both contacts are stationary.
static bool fixedShoe(const glm::mat4& shoe, glm::vec4 toe, glm::vec4 heel, const glm::mat4& last)
{
    return ((shoe * toe).y < .0001f) && (glm::distance(shoe * toe, last * toe) < .0001f)
        && (glm::distance(shoe * heel, last * heel) < .0001f);
}

/// @brief Keep one foot planted while stepping around a stationary pivot.
/// @details Check tiny adjustments, yaw wrap, reversal and the final stance using toe and heel positions.
TEST(BipedMotion, BipedPivot)
{
    World world;
    Registry registry;
    Surface cube = registry.surface("Cube");
    Biped figure;
    figure.create(world, { cube, cube, cube });
    figure.articulate(world, { cube, cube, cube });
    Transform eye;
    eye.position   = { 2, 1.65f, -3 };
    eye.rotation.y = 170;
    figure.pose(world, eye, 1.65f, glm::vec3(0));
    std::array<int, 2> steps { };
    int last = -1;
    for (int tick = 0; tick < 120; ++tick) {
        std::array<glm::mat4, 2> before { world.matrix(figure.feet[0]), world.matrix(figure.feet[1]) };
        float turn     = tick < 4 ? .5f : tick < 51 ? 3.f : tick < 87 ? -3.f : 0.f;
        eye.rotation.y = std::remainder(eye.rotation.y + turn, 360.f);
        figure.pose(world, eye, 1.65f, glm::vec3(0));
        glm::vec3 root = world.at(figure.body).transform.position;
        EXPECT_FLOAT_EQ(root.x, eye.position.x);
        EXPECT_FLOAT_EQ(root.z, eye.position.z);
        int fixed = 0;
        for (int i = 0; i < 2; ++i) {
            glm::mat4 shoe = world.matrix(figure.feet[static_cast<unsigned long>(i)]);
            glm::vec4 toe(0, -figure.ankleHeight, -.17f, 1), heel(0, -figure.ankleHeight, .06f, 1);
            float lift = (shoe * toe).y;
            ASSERT_GE(lift, -.0001f);
            ASSERT_LT(lift, .05f);
            if (fixedShoe(shoe, toe, heel, before[static_cast<unsigned long>(i)]))
                ++fixed;
            if ((lift > .01f) && (last != i)) {
                ++steps[static_cast<unsigned long>(i)];
                last = i;
            }
            if (tick > 110) {
                EXPECT_LT(glm::distance(glm::vec3(shoe[2]), FollowCamera::backward(eye)), .001f);
            }
        }
        ASSERT_GE(fixed, ((tick < 4) || (tick > 110)) ? 2 : 1) << tick;
    }
    EXPECT_GE(steps[0], 3);
    EXPECT_GE(steps[1], 3);
}

/// @brief Verify sequence timing and flight sampling independently of any project.
/// @details Cross a cue between steps, restart, then join a straight leg to a banked left turn.
TEST(FlightMotion, MotionSequence)
{
    Sequence sequence;
    sequence.advance();
    EXPECT_TRUE(sequence.crossed(.01f));
    sequence.advance();
    EXPECT_FALSE(sequence.crossed(.01f));
    EXPECT_NEAR(sequence.ramp(0, .1f), 7.f / 27, .0001f);
    sequence.reset();
    EXPECT_EQ(sequence.seconds(), 0);
    EXPECT_FALSE(sequence.crossed(.01f));
    const FlightLeg path[] = { { 2, 10 }, { 2, 10, 180, 30, .5f }, { 1, 0 } };
    FlightSample entry     = sampleFlight({ }, path, 2);
    EXPECT_NEAR(entry.position.z, -10, .001f);
    EXPECT_NEAR(entry.velocity.z, -10, .001f);
    FlightSample middle = sampleFlight({ }, path, 3);
    EXPECT_NEAR(middle.velocity.x, -10, .001f);
    EXPECT_NEAR(middle.pose().matrix()[0].y, .5f, .001f);
    middle.climb(3, 2, 4, 8);
    EXPECT_FLOAT_EQ(middle.position.y, 4);
    EXPECT_FLOAT_EQ(middle.velocity.y, 6);
    middle.pitch = 15;
    EXPECT_NEAR(-middle.pose().matrix()[2].y, std::sin(glm::radians(15.f)), .0001f);
    FlightSample end = sampleFlight({ }, path, 6);
    end.climb(6, 2, 4, 8);
    EXPECT_FLOAT_EQ(end.position.y, 8);
    EXPECT_THROW(end.climb(6, 2, 2, 1), std::invalid_argument);
    EXPECT_NEAR(end.position.z, -5, .001f);
    EXPECT_NEAR(end.position.x, -40 / glm::pi<float>(), .001f);
    EXPECT_NEAR(glm::length(end.velocity), 0, .001f);
    const FlightLeg invalid[] = { { 0, 1 } };
    EXPECT_THROW(sampleFlight({ }, invalid, 1), std::invalid_argument);
    Entity view;
    TrackingShot shot { { 0, 2, 5 }, { 0, 2, 0 } };
    EXPECT_FALSE(shot.apply(view, middle));
    view.camera.emplace();
    ASSERT_TRUE(shot.apply(view, middle));
    EXPECT_NEAR(view.transform.position.x, middle.position.x + 5, .001f);
    EXPECT_NEAR(view.camera->viewRotation[2].x, 1, .001f);
    EXPECT_NEAR(view.camera->viewRotation[1].y, 1, .001f);
    shot.target = shot.eye;
    EXPECT_FALSE(shot.apply(view, middle));
}

/// @brief Release a child under a rotated parent and follow water entry.
/// @details Check failed release, inherited velocity, gravity, a single contact and splash expiry.
TEST(PayloadMotion, MotionRelease)
{
    World world;
    Id parent = world.create("Carrier");
    Id child  = world.create("Load");
    world.reparent(child, parent);
    world.at(parent).transform.rotation.y = 90;
    world.at(parent).transform.position.y = 4;
    world.at(child).transform.position.z  = 2;
    Payload load;
    world.at(parent).transform.scale.x   = 2;
    world.at(child).transform.rotation.y = 45;
    EXPECT_FALSE(load.release(world, child, { }));
    ASSERT_EQ(world.parent(child), parent);
    world.at(child).transform.rotation.y = 0;
    glm::mat4 before                     = world.matrix(child);
    EXPECT_FALSE(load.release(world, parent, { }));
    ASSERT_TRUE(load.release(world, child, { 3, 0, 0 }));
    EXPECT_FALSE(load.release(world, child, { }));
    EXPECT_EQ(world.parent(child), 0u);
    for (int i = 0; i < 4; ++i)
        EXPECT_LT(glm::distance(before[i], world.matrix(child)[i]), .0001f);
    world.at(parent).transform.position.x = 90;
    Entity spray;
    spray.enabled = false;
    auto height   = [](glm::vec3) { return 0.f; };
    EXPECT_FALSE(load.update(world, .5f, height, spray, { 0, 0, 2 }));
    EXPECT_NEAR(world.at(child).transform.position.x, 3.5f, .001f);
    EXPECT_NEAR(world.at(child).transform.position.y, 4 - 9.81f / 8, .001f);
    EXPECT_TRUE(load.update(world, 1, height, spray, { 0, 0, 2 }));
    EXPECT_FALSE(world.visible(child));
    EXPECT_TRUE(spray.enabled);
    EXPECT_EQ(spray.transform.position.y, 0);
    EXPECT_FALSE(load.update(world, 1.5f, height, spray, { 0, 0, 2 }));
    EXPECT_NEAR(spray.transform.position.z, 1, .001f);
    EXPECT_FALSE(load.update(world, 4, height, spray, { 0, 0, 2 }));
    EXPECT_FALSE(spray.enabled);
    Surface waves;
    waves.swell.z      = glm::half_pi<float>();
    waves.amplitudes.x = 2;
    Transform sea;
    sea.position.y = 3;
    EXPECT_NEAR(waterHeight(sea.matrix(), waves, { }, -1, .5f), 3, .001f);
    MeshBuilder<> mesh;
    mesh.splash(glm::vec3(1), glm::vec3(1));
    EXPECT_FALSE(mesh.release()->empty());
}

}
