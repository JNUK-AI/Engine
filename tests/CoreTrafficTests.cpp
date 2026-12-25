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
/// @brief Verifies lane following, traffic signs and power equipment.

namespace orion::Tests {

/// @brief Exercise opposing routes through one shared lane.
/// @details Observe exclusion, red priority and release on departure.
TEST(LaneFollowing, SharedLane)
{
    std::vector<Orion::LaneNode> nodes { { { 0, 1 }, 1, 8 }, { { 15, 0 }, 2, 6 }, { { 25, 0 }, 3, 6 },
        { { 40, 1 }, 3, 8 }, { { 40, -1 }, 5, 8 }, { { 25, 0 }, 6, 6 }, { { 15, 0 }, 7, 6 }, { { 0, -1 }, 7, 8 } };
    for (size_t i : { 1ul, 2ul, 5ul, 6ul })
        nodes[i].shared = 1;
    Orion::LaneNetwork graph(nodes);
    std::vector<std::shared_ptr<const Orion::LaneNetwork>> trips = graph.sharedRoutes({ 20, 0 }, 15);
    ASSERT_EQ(trips.size(), 2u);
    EXPECT_TRUE(graph.sharedRoutes({ 500, 0 }, 30).empty());
    EXPECT_EQ(trips[0]->shared(1), 1u);
    EXPECT_EQ(trips[0]->shared(0), 0u);
    Orion::SharedTraffic gate;
    std::array<Orion::LaneRequest, 2> cars { };
    cars[0] = { trips[0].get(), { }, 3 };
    cars[1] = { trips[1].get(), { }, 60 };
    gate.admit(cars);
    EXPECT_EQ(cars[0].clear, 3);
    EXPECT_EQ(cars[1].clear, 60);
    cars[0].clear = 60;
    cars[1].at    = { 1 };
    gate.admit(cars);
    EXPECT_LT(cars[0].clear, 10);
    EXPECT_EQ(cars[1].clear, 60);
    cars[1]       = { };
    cars[0].clear = 60;
    gate.admit(cars);
    EXPECT_EQ(cars[0].clear, 60);
}

/// @brief Observe a lower speed ahead on the chosen road.
/// @details Ignore the same board facing away, on the next street or granting a higher limit.
TEST(LaneFollowing, SpeedSigns)
{
    LaneNetwork route({ { { 0, 0 }, 1, 30 }, { { 200, 0 }, 1, 30 } });
    EXPECT_LT(route.signPace({ }, { 40, -2 }, { 40, 3 }, { -1, 0 }, 15), .8f);
    EXPECT_EQ(route.signPace({ }, { 40, -2 }, { 40, 3 }, { 1, 0 }, 15), 1);
    EXPECT_EQ(route.signPace({ }, { 40, 2 }, { 40, 3 }, { -1, 0 }, 15), 1);
    EXPECT_EQ(route.signPace({ }, { 40, -2 }, { 40, 3 }, { -1, 0 }, 40), 1);
    EXPECT_THROW(route.signPace({ }, { 40, -2 }, { 40, 3 }, { -1, 0 }, 0), std::invalid_argument);
}

/// @brief Brake early for a slower segment on a fast approach.
/// @details A 40 m/s vehicle needs 187.5 metres to slow to 10 m/s.
TEST(LaneFollowing, BrakingDistance)
{
    LaneNetwork road({ { { 0, 0 }, 1, 45 }, { { 180, 0 }, 2, 10 }, { { 500, 0 }, 2, 10 } });
    EXPECT_LT(road.targetSpeed({ }, 350), 40);
    EXPECT_LT(road.speed({ }, 40, 350), 40);
    EXPECT_GT(road.speed({ }, 15, 350), 15);
    LaneNetwork open({ { { 0, 0 }, 1, 45 }, { { 500, 0 }, 1, 45 } });
    EXPECT_GT(open.speed({ }, 40, 350), 40);
    EXPECT_LT(open.speed({ 0, 320 }, 40, 350), 40);
}

/// @brief Recover from drift using the simulated tyres and stop at a queue.
/// @details A later crossing cannot steal the current station.
TEST(LaneFollowing, Pursuit)
{
    LaneNetwork route({ { { 0, 0 }, 1, 14 }, { { 0, -100 }, 2, 14 }, { { 10, -50 }, 3, 14 }, { { -10, -50 }, 3, 14 } });
    FourWheelCar car;
    glm::vec2 position(1, 0);
    float yaw = -4;
    LanePosition at { };
    EXPECT_THROW(route.project(at, position, -1), std::invalid_argument);
    EXPECT_THROW(car.pursue(route, at, { position, yaw }, -1, { }), std::invalid_argument);
    for (int i = 0; i < 840; ++i) {
        float target         = route.speed(at, std::max(0.f, car.speed), std::max(0.f, 70 - at.offset));
        CarControls controls = car.pursue(route, at, { position, yaw }, target, { });
        glm::vec2 travel     = car.advance(yaw, controls.throttle, controls.turn, controls.brake, { });
        position += travel;
        at = route.project(at, position, glm::length(travel) * 2);
        ASSERT_EQ(at.node, 0u);
        if (at.offset > 25) {
            ASSERT_LT(std::abs(position.x), .15f);
        }
    }
    EXPECT_NEAR(position.y, -70, .3);
    EXPECT_NEAR(car.speed, 0, 0.04);
    EXPECT_GT(car.pursue(route, at, { position, yaw }, .04f, { }).throttle, 0);
}

/// @brief Settle onto a motorway lane from a sideways disturbance.
/// @details Track a surveyed axis in world coordinates at full cruising speed.
TEST(LaneFollowing, MotorwayRecovery)
{
    LaneNetwork route({ { { 3100, 5000 }, 1, 31.29f }, { { 3100, 4500 }, 1, 31.29f } });
    FourWheelCar car;
    car.speed   = 31;
    car.lateral = .6f;
    glm::vec2 position(3099.2f, 5000);
    float yaw = 0;
    LanePosition at { };
    for (int i = 0; i < 360; ++i) {
        float target         = route.speed(at, car.speed, 150);
        CarControls controls = car.pursue(route, at, { position, yaw }, target, { });
        glm::vec2 travel     = car.advance(yaw, controls.throttle, controls.turn, controls.brake, { });
        position += travel;
        at = route.project(at, position, glm::length(travel) * 2);
        ASSERT_NEAR(position.x, 3100, .85f);
    }
    EXPECT_NEAR(position.x, 3100, .1f);
    EXPECT_NEAR(car.speed, 31.29f, .05f);
    EXPECT_NEAR(at.offset, 188, 1);
}

/// @brief Track a constant radius curve in both directions.
/// @details Run two wet laps using the measured chassis centre and wheel forces.
TEST(LaneFollowing, WetBends)
{
    for (float sign : { -1.f, 1.f }) {
        std::vector<LaneNode> nodes;
        constexpr size_t count = 64;
        for (size_t i = 0; i < count; ++i) {
            float angle = glm::radians(360.f * i / count);
            nodes.push_back({ { sign * 18 * std::cos(angle), -18 * std::sin(angle) }, (i + 1) % count, 8 });
        }
        LaneNetwork route(nodes);
        FourWheelCar car;
        car.speed = 6;
        std::array<TyreContact, 4> road { };
        for (TyreContact& tyre : road)
            tyre.grip = .58f;
        glm::vec2 position = nodes.front().point;
        float yaw          = 0;
        LanePosition at { };
        float error = 0;
        int laps    = 0;
        for (int i = 0; i < 2400; ++i) {
            float target         = route.speed(at, car.speed, 80);
            CarControls controls = car.pursue(route, at, { position, yaw }, target, road);
            glm::vec2 travel     = car.advance(yaw, controls.throttle, controls.turn, controls.brake, road);
            position += travel;
            LanePosition next = route.project(at, position, glm::length(travel) * 2);
            laps += next.node < at.node;
            at    = next;
            error = std::max(error, glm::distance(position, route.point(at)));
        }
        EXPECT_GE(laps, 2);
        EXPECT_LT(error, .45f);
    }
}

/// @brief Verify distance travel around a directed loop and open ends.
/// @details Reject broken topology and stop without crossing blocked space.
TEST(LaneFollowing, Motion)
{
    std::vector<LaneNode> nodes { { { 0, 0 }, 1, 10 }, { { 10, 0 }, 2, 10 }, { { 10, 10 }, 3, 10 },
        { { 0, 10 }, 0, 10 } };
    LaneNetwork network(nodes);
    EXPECT_EQ(network.point(network.ahead({ }, 42)), glm::vec2(2, 0));
    EXPECT_THROW(network.ahead({ }, -1), std::invalid_argument);
    EXPECT_LT(network.speed({ }, 10, 4), 10);
    EXPECT_NEAR(network.speed({ }, 6, .01f), .6f, 1e-5f);
    EXPECT_EQ(network.speed({ }, 0, 0), 0);
    EXPECT_GT(network.speed({ }, 0, 40), 0);
    nodes.back().next = 3;
    LaneNetwork end(nodes);
    EXPECT_EQ(end.point(end.ahead({ }, 50)), glm::vec2(0, 10));
    EXPECT_EQ(end.speed({ 3 }, 5, 80), 0);
    nodes.back().next = 8;
    EXPECT_THROW((LaneNetwork(nodes)), std::invalid_argument);
    nodes.back().next = 0;
    nodes[1].limit    = -1;
    EXPECT_THROW((LaneNetwork(nodes)), std::invalid_argument);
    nodes[1].limit = 12;
    nodes[1].point = nodes.front().point;
    EXPECT_THROW((LaneNetwork(nodes)), std::invalid_argument);
}

/// @brief Check a visible circulating vehicle whose tangent misses the entry.
/// @details A separate planned route lacks the upstream arc. Keep the rim
/// forecast through a possible exit, excluding adjacent and receding cars.
TEST(LaneFollowing, CirculatingPriority)
{
    LaneNetwork roads({ { { 0, -15 }, 1, 10 }, { { 0, -2 }, 2, 10, 4 }, { { 0, 2 }, 3, 10, 0, true },
                          { { 10, 2 }, 3, 10, 0, true }, { { -24, 14 }, 5, 10, 0, true },
                          { { -16, 14 }, 6, 10, 0, true }, { { -8, 6 }, 7, 10, 0, true }, { { -8, -20 }, 7, 10 } },
        { { 6, 2 } });
    const std::shared_ptr<const LaneNetwork> route = roads.route(0, 3);
    ASSERT_TRUE(route);
    std::array<LaneTraffic, 1> seen { LaneTraffic { { }, 9, { -23, 14 }, { 1, 0 } } };
    std::optional<glm::vec2> conflict;
    EXPECT_FLOAT_EQ(route->giveWay({ }, 8, 50, seen, { &conflict, &roads }), 9);
    ASSERT_TRUE(conflict);
    EXPECT_EQ(*conflict, seen[0].origin);
    seen[0].speed = 2;
    EXPECT_FLOAT_EQ(roads.giveWay({ }, 8, 50, seen), 50);
    seen[0].speed       = 9;
    seen[0].direction.x = -1;
    EXPECT_FLOAT_EQ(roads.giveWay({ }, 8, 50, seen), 50);
    seen[0].direction.x = 1;
    seen[0].origin.y += 4;
    EXPECT_FLOAT_EQ(roads.giveWay({ }, 8, 50, seen), 50);
    EXPECT_FLOAT_EQ(roads.giveWay({ }, 8, 50, { }, { &conflict }), 50);
    EXPECT_FALSE(conflict);
}

/// @brief Hold a turning driver upstream of conflicting through lanes.
/// @details Test crossing, merge, a blocked exit, unaffected neighbours and recovery.
TEST(LaneFollowing, GiveWay)
{
    LaneNetwork lanes({ { { 0, -15 }, 1, 10 }, { { 0, -2 }, 2, 10, 4 }, { { 0, 2 }, 3, 10 }, { { 50, 2 }, 3, 10 },
        { { 50, 0 }, 5, 12 }, { { -50, 0 }, 5, 12 }, { { -50, 2 }, 2, 10 }, { { 0, 12 }, 8, 10 },
        { { 50, 12 }, 8, 10 } });
    std::array<LaneTraffic, 1> others { LaneTraffic { { 4, 26 }, 10 } };
    std::optional<glm::vec2> conflict;
    EXPECT_FLOAT_EQ(lanes.giveWay({ }, 8, 50, others, { &conflict }), 9);
    ASSERT_TRUE(conflict);
    EXPECT_EQ(*conflict, glm::vec2(24, 0));
    EXPECT_FLOAT_EQ(lanes.giveWay({ }, 8, 50, { }, { &conflict }), 50);
    EXPECT_FALSE(conflict);
    EXPECT_FLOAT_EQ(lanes.giveWay({ 0, 9 }, 0, 50, others), 0);
    EXPECT_FLOAT_EQ(lanes.giveWay({ 4, 26 }, 10, 50, others), 50);
    others[0] = { { 6, 25 }, 10 };
    EXPECT_FLOAT_EQ(lanes.giveWay({ }, 8, 50, others), 9);
    others[0] = { { 7 }, 8 };
    EXPECT_FLOAT_EQ(lanes.giveWay({ }, 8, 50, others), 50);
    EXPECT_FLOAT_EQ(lanes.giveWay({ }, 8, 15, { }), 9);
    EXPECT_FLOAT_EQ(lanes.giveWay({ 0, 9 }, 0, 50, { }), 50);
    EXPECT_FLOAT_EQ(lanes.giveWay({ 0, 11 }, 5, 50, others), 50);
    others[0] = { { }, 11, { 25, 0 }, { -1, 0 } };
    EXPECT_FLOAT_EQ(lanes.giveWay({ }, 8, 50, others), 9);
    others[0].direction = { 1, 0 };
    EXPECT_FLOAT_EQ(lanes.giveWay({ }, 8, 50, others), 50);
    others[0].speed = -1;
    EXPECT_THROW(lanes.giveWay({ }, 8, 50, others), std::invalid_argument);
}

/// @brief Exercise bounded sight and attention.
/// @details Turn toward the blind side and cast rays over and through obstacles.
TEST(LaneFollowing, DriverSight)
{
    DriverVision driver;
    EXPECT_TRUE(driver.includes({ 0, 0, -30 }));
    EXPECT_FALSE(driver.includes({ 0, 0, 5 }));
    EXPECT_FALSE(driver.includes({ 0, 0, -150 }));
    EXPECT_FALSE(driver.includes({ 0, 5, -1 }));
    EXPECT_FALSE(driver.includes({ 8, 0, 3 }));
    driver.look(100);
    EXPECT_NEAR(driver.yaw, 2.5f, .001f);
    for (int i = 0; i < 60; ++i)
        driver.look(100);
    EXPECT_FLOAT_EQ(driver.yaw, 70);
    EXPECT_TRUE(driver.includes({ 8, 0, 3 }));
    EXPECT_FALSE(driver.includes({ -8, 0, -1 }));
    EXPECT_THROW(driver.look(NAN), std::invalid_argument);
    driver.look(0);
    EXPECT_LT(driver.yaw, 70);
    WalkerBarrier wall { { -2, -3 }, { 2, -3 }, 0, 2, .03f };
    EXPECT_TRUE(driver.blocked({ 0, 1, 0 }, { 0, 1, -8 }, wall));
    EXPECT_FALSE(driver.blocked({ 0, 1, 0 }, { 0, 1, -2 }, wall));
    EXPECT_FALSE(driver.blocked({ 0, 1, 0 }, { 0, 5, -8 }, wall));
    wall.a = wall.b = { .2f, -3 };
    wall.radius     = .4f;
    EXPECT_TRUE(driver.blocked({ 0, 1, 0 }, { 0, 1, -8 }, wall));
}

/// @brief Recall observed motion across a blind interval.
/// @details Check initial uncertainty, prediction, correction, expiry and fresh starts.
TEST(LaneFollowing, VisualMemory)
{
    VisualTrack track;
    EXPECT_FALSE(track.update(std::nullopt));
    ASSERT_TRUE(track.update(glm::vec3(10, 3, 4)));
    EXPECT_EQ(track.velocity(), glm::vec2(0));
    ASSERT_TRUE(track.update(glm::vec3(10.125, 3, 4)));
    EXPECT_NEAR(track.velocity().x, 7.5f, .001f);
    for (int i = 0; i < 59; ++i)
        ASSERT_TRUE(track.update(std::nullopt));
    EXPECT_EQ(*track.update(glm::vec3(14.125, 3, 4)), glm::vec3(14.125, 3, 4));
    EXPECT_NEAR(track.velocity().x, 4.f, .001f);
    for (int i = 0; i < 60; ++i)
        ASSERT_TRUE(track.update(std::nullopt));
    EXPECT_NEAR(track.update(std::nullopt)->x, 18.19167f, .001f);
    for (int i = 61; i < 120; ++i)
        EXPECT_TRUE(track.update(std::nullopt));
    EXPECT_FALSE(track.update(std::nullopt));
    EXPECT_EQ(track.velocity(), glm::vec2(0));
    EXPECT_THROW(track.update(glm::vec3(NAN)), std::invalid_argument);
    EXPECT_EQ(*track.update(glm::vec3(100, 3, 4)), glm::vec3(100, 3, 4));
    EXPECT_EQ(*track.update(std::nullopt), glm::vec3(100, 3, 4));
}

/// @brief Keep giving way while an approaching vehicle leaves the driver's gaze.
/// @details The predicted crossing clears before the observation expires.
TEST(LaneFollowing, RememberCrossing)
{
    LaneNetwork lanes({ { { 0, -15 }, 1, 10 }, { { 0, -2 }, 2, 10, 4 }, { { 0, 2 }, 3, 10 }, { { 50, 2 }, 3, 10 } });
    VisualTrack traffic;
    traffic.update(glm::vec3(10.125, 0, 0));
    traffic.update(glm::vec3(10, 0, 0));
    auto permitted = [&] {
        glm::vec3 p = traffic.update(std::nullopt).value();
        glm::vec2 v = traffic.velocity();
        LaneTraffic other { { }, glm::length(v), { p.x, p.z }, glm::normalize(v) };
        return lanes.giveWay({ 0, 9 }, 0, 50, std::span(&other, 1));
    };
    for (int i = 0; i < 60; ++i)
        EXPECT_FLOAT_EQ(permitted(), 0);
    for (int i = 60; i < 119; ++i)
        permitted();
    EXPECT_FLOAT_EQ(permitted(), 50);
}

/// @brief Give crossing threats priority over routine side checks.
/// @details Check queueing, a moving target, fresh checks, expiry and departure.
TEST(LaneFollowing, Attention)
{
    DriverVision eyes;
    DriverAttention driver;
    for (int i = 0; i < 180; ++i) {
        EXPECT_FALSE(driver.advance(eyes, true, true, std::nullopt));
        EXPECT_EQ(eyes.yaw, 0);
    }
    for (int i = 0; i < 35; ++i)
        EXPECT_FALSE(driver.advance(eyes, true, true, 65));
    EXPECT_GT(eyes.yaw, 40);
    for (int i = 0; i < 20; ++i)
        driver.advance(eyes, true, true, 20);
    EXPECT_NEAR(eyes.yaw, 15, 1);
    // Leave this approach and start a fresh one without a conflicting target.
    for (int i = 0; i < 10; ++i)
        driver.advance(eyes, false, false, std::nullopt);
    bool ready  = false;
    float left  = 0;
    float right = 0;
    for (int i = 0; !ready && (i < 150); ++i) {
        ready = driver.advance(eyes, true, false, std::nullopt);
        left  = std::min(left, eyes.yaw);
        right = std::max(right, eyes.yaw);
    }
    EXPECT_TRUE(ready);
    EXPECT_LT(left, -40);
    EXPECT_GT(right, 40);
    EXPECT_EQ(eyes.yaw, 0);
    for (int i = 0; i < 20; ++i) {
        EXPECT_TRUE(driver.advance(eyes, true, false, std::nullopt));
        EXPECT_EQ(eyes.yaw, 0);
    }
    for (int i = 0; i < 140; ++i)
        driver.advance(eyes, true, true, std::nullopt);
    EXPECT_FALSE(driver.advance(eyes, true, false, std::nullopt));
    EXPECT_GT(eyes.yaw, 0);
    for (int i = 0; i < 30; ++i)
        EXPECT_TRUE(driver.advance(eyes, false, false, std::nullopt));
    EXPECT_EQ(eyes.yaw, 0);
    EXPECT_FALSE(driver.advance(eyes, true, false, std::nullopt));
}

/// @brief Count sustained attention to approaching traffic as a check on that side.
/// @details Once it passes, check the opposite side without looking back at empty space.
TEST(LaneFollowing, TrackedGlance)
{
    DriverVision eyes;
    DriverAttention driver;
    for (int i = 0; i < 60; ++i)
        driver.advance(eyes, true, true, 60);
    bool ready  = false;
    int forward = 0;
    for (int i = 0; (i < 90) && !ready; ++i) {
        ready = driver.advance(eyes, true, false, std::nullopt);
        if (orion::exactEqual(eyes.yaw, 0))
            ++forward;
    }
    EXPECT_GE(forward, 12);
    EXPECT_TRUE(ready);
    EXPECT_EQ(eyes.yaw, 0);
}

/// @brief Plan a private path through a loop with two exits.
/// @details Preserve the default loop, choose the shorter branch and reject an unreachable return.
TEST(LaneFollowing, Route)
{
    LaneNetwork roads({ { { 0, 0 }, 1, 8 }, { { 10, 0 }, 2, 8, 3 }, { { 10, 10 }, 3, 8 }, { { 0, 10 }, 0, 8 },
                          { { 20, 0 }, 4, 8 }, { { 0, 20 }, 5, 8 } },
        { { 1, 4 }, { 3, 5 }, { 3, 4 } });
    std::shared_ptr<const LaneNetwork> first = roads.route(0, 4);
    ASSERT_TRUE(first);
    EXPECT_EQ(first->size(), 3u);
    EXPECT_EQ(first->point(first->ahead({ }, 100)), glm::vec2(20, 0));
    EXPECT_FLOAT_EQ(first->nextHold({ }), 7);
    EXPECT_FLOAT_EQ(first->speed({ 2 }, 4, 50), 0);
    EXPECT_FALSE(roads.route(4, 0));
    EXPECT_THROW(roads.route(0, 7), std::out_of_range);
    std::shared_ptr<const LaneNetwork> second = roads.route(0, 5);
    ASSERT_TRUE(second);
    EXPECT_EQ(second->point(second->ahead({ }, 100)), glm::vec2(0, 20));
    EXPECT_EQ(roads.point(roads.ahead({ }, 40)), glm::vec2(0));
    EXPECT_THROW(LaneNetwork({ { { 0, 0 }, 0, 8 } }, { { 0, 1 } }), std::invalid_argument);
}

/// @brief Preserve motion through a destination with a planned continuation.
/// @details The common endpoint occurs once and the original trip still stops there.
TEST(LaneFollowing, Handoff)
{
    LaneNetwork road({ { { 0, 0 }, 1, 9 }, { { 8, 0 }, 2, 9 }, { { 16, 0 }, 3, 9 }, { { 24, 0 }, 3, 9 } });
    EXPECT_EQ(road.destinations(0, 9, 20), std::vector<size_t> { 2 });
    EXPECT_THROW(road.destinations(0, -1, 20), std::invalid_argument);
    EXPECT_TRUE(road.destinations(3, 1, 20).empty());
    EXPECT_FALSE(road.route(0, 0));
    std::shared_ptr<const LaneNetwork> first  = road.route(0, 1);
    std::shared_ptr<const LaneNetwork> second = road.route(1, 3);
    ASSERT_TRUE((first != nullptr) && (second != nullptr));
    LaneNetwork joined = first->followedBy(*second);
    EXPECT_EQ(joined.size(), 4u);
    EXPECT_EQ(joined.point(joined.ahead({ 0, 7.9f }, .2f)), glm::vec2(8.1f, 0));
    EXPECT_GT(joined.speed({ 0, 7.9f }, 5, 30), 5);
    EXPECT_LT(first->speed({ 0, 7.9f }, 5, 30), 5);
    EXPECT_THROW(second->followedBy(*first), std::invalid_argument);
}

/// @brief Identify an intermediate exit on a clockwise roundabout.
/// @details Ignore unmarked bends and preserve exit order across a route join.
TEST(LaneFollowing, Manoeuvres)
{
    LaneNetwork road({ { { -5, 0 }, 1, 8 }, { { 0, 0 }, 2, 8 }, { { 1, 0 }, 3, 8, 0, true },
        { { 1, -4 }, 4, 8, 0, true, true, true }, { { 5, -4 }, 5, 8, 0, true }, { { 5, 0 }, 6, 8, 0, true, true, true },
        { { 6, 0 }, 7, 8 }, { { 10, 0 }, 7, 8 } });
    LaneNetwork joined               = road.route(0, 4)->followedBy(*road.route(4, 7));
    std::vector<LaneManoeuvre> turns = joined.manoeuvres();
    ASSERT_EQ(turns.size(), 1u);
    EXPECT_TRUE(turns[0].roundabout);
    EXPECT_EQ(turns[0].begin, 1u);
    EXPECT_EQ(turns[0].end, 6u);
    EXPECT_EQ(turns[0].preceding, 3u);
    EXPECT_NEAR(turns[0].degrees, 180, 0.01);
    EXPECT_TRUE(road.route(0, 4)->manoeuvres().empty());
    EXPECT_TRUE(road.route(0, 4)->endsOnRoundabout());
    EXPECT_FALSE(joined.endsOnRoundabout());
    LaneNetwork junction({ { { 0, 6 }, 1, 8 }, { { 0, 3 }, 2, 8, 0, false, true }, { { 1, 2 }, 3, 8 },
        { { 5, 2 }, 4, 8 }, { { 5, 8 }, 4, 8 } });
    turns = junction.manoeuvres();
    ASSERT_EQ(turns.size(), 1u);
    EXPECT_FALSE(turns[0].roundabout);
    EXPECT_NEAR(turns[0].degrees, 90, 0.01);
    EXPECT_THROW(LaneNetwork({ { { 0, 0 }, 1, 8 }, { { 0, 5 }, 0, 8 } }).manoeuvres(), std::invalid_argument);
}

/// @brief Measure remaining lane time and constrain cruising.
/// @details Include partial segments, a cycle and an immediate obstruction.
TEST(LaneFollowing, Timing)
{
    LaneNetwork path({ { { 0, 0 }, 1, 10 }, { { 100, 0 }, 2, 5 }, { { 120, 0 }, 2, 5 } });
    EXPECT_FLOAT_EQ(path.travelTime({ 0, 20 }), 12);
    EXPECT_EQ(path.travelTime({ 2 }), 0);
    EXPECT_FLOAT_EQ(path.speed({ }, 8, 100, .8f), 8);
    EXPECT_EQ(path.speed({ }, 8, 0, 1), 0);
    EXPECT_THROW(path.speed({ }, 8, 100, 1.1f), std::invalid_argument);
    EXPECT_THROW(path.speed({ }, 8, 100, 0), std::invalid_argument);
    EXPECT_THROW(LaneNetwork({ { { 0, 0 }, 1, 8 }, { { 10, 0 }, 0, 8 } }).travelTime({ }), std::invalid_argument);
}

/// @brief Follow the route to the controlled part of a road.
/// @details Include a bend, adjacent branch, opposite flow and a line already passed.
TEST(LaneFollowing, StopLine)
{
    LaneNetwork left({ { { 0, 0 }, 1, 8 }, { { 10, 0 }, 2, 8 }, { { 16, -8 }, 2, 8 } });
    LaneNetwork right({ { { 0, 0 }, 1, 8 }, { { 10, 0 }, 2, 8 }, { { 16, 8 }, 2, 8 } });
    glm::vec2 a(11, -4), b(15, -4), facing(0, 1);
    EXPECT_NEAR(left.stopDistance({ 0, 2 }, a, b, facing), 13, 0.001);
    EXPECT_TRUE(std::isinf(right.stopDistance({ }, a, b, facing)));
    EXPECT_TRUE(std::isinf(left.stopDistance({ }, a, b, -facing)));
    EXPECT_TRUE(std::isinf(left.stopDistance({ 1, 6 }, a, b, facing)));
    EXPECT_THROW(left.stopDistance({ }, a, a, facing), std::invalid_argument);
    EXPECT_EQ(left.stopDistance({ 1, 5 }, a, b, facing), 0);
}

/// @brief Infer which observed signal controls a chosen route.
/// @details A visible red alone cannot supply unseen paint. A fresh observation
/// of one object cannot refresh the other or another driver's memory.
TEST(LaneFollowing, SignalEvidence)
{
    LaneNetwork road({ { { 0, 0 }, 1, 8 }, { { 30, 0 }, 1, 8 } });
    SignalMemory driver;
    SignalMemory other;
    SignalDecision decision { };
    driver.head({ 12, 5 }, { -1, 0 }, true);
    EXPECT_TRUE(std::isinf(driver.stop(road, { }, &decision)));
    EXPECT_EQ(decision, SignalDecision::Uncertain);
    driver.paint({ 12, 2 }, { 12, 4 });
    EXPECT_TRUE(std::isinf(driver.stop(road, { })));
    driver.paint({ 12, -2 }, { 12, 2 });
    EXPECT_TRUE(std::isinf(driver.stop(road, { })));
    driver.head({ 12, -3 }, { -1, 0 }, true);
    EXPECT_EQ(driver.stop(road, { 0, 3 }, &decision), 9);
    EXPECT_EQ(decision, SignalDecision::Stop);
    EXPECT_TRUE(std::isinf(other.stop(road, { })));
    for (unsigned i = 0; i <= VisualTrack::retention; ++i) {
        driver.advance();
        driver.head({ 12, -3 }, { -1, 0 }, true);
    }
    EXPECT_TRUE(std::isinf(driver.stop(road, { })));
    driver.paint({ 12, -2 }, { 12, 2 });
    EXPECT_EQ(driver.stop(road, { }), 12);
    driver.head({ 12, -3 }, { -1, 0 }, false);
    EXPECT_TRUE(std::isinf(driver.stop(road, { })));
    EXPECT_THROW(driver.paint({ 1, 1 }, { 1, 1 }), std::invalid_argument);
}

/// @brief Interpret an observed turn towards the waiting approach.
/// @details Keep through and away travel clear, bridge the unlit interval and release after expiry.
TEST(LaneFollowing, IndicatedConflict)
{
    LaneNetwork road({ { { 0, 20 }, 1, 9 }, { { 0, 2 }, 2, 9, 4 }, { { -3, 2 }, 3, 9 }, { { -40, 2 }, 3, 9 } });
    VisualTrack track;
    track.update(glm::vec3(-12, 0, -2), ObservedTurn::Right);
    for (int i = 0; i < 20; ++i)
        track.update(std::nullopt);
    EXPECT_EQ(track.turn(), ObservedTurn::Right);
    std::array<LaneTraffic, 1> traffic { LaneTraffic { { }, 6, { -10, -2 }, { 1, 0 }, track.turn() } };
    EXPECT_EQ(road.giveWay({ 0, 14 }, 0, 50, traffic), 0);
    traffic[0].turn = ObservedTurn::Left;
    EXPECT_EQ(road.giveWay({ 0, 14 }, 0, 50, traffic), 50);
    traffic[0].turn   = ObservedTurn::Right;
    traffic[0].origin = { 10, -2 };
    EXPECT_EQ(road.giveWay({ 0, 14 }, 0, 50, traffic), 50);
    traffic[0].origin = { -10, -2 };
    for (int i = 0; i < 41; ++i)
        track.update(glm::vec3(-10, 0, -2));
    traffic[0].turn = track.turn();
    EXPECT_EQ(traffic[0].turn, ObservedTurn::None);
    EXPECT_EQ(road.giveWay({ 0, 14 }, 0, 50, traffic), 50);
    traffic[0].origin = { -10, 2 };
    traffic[0].turn   = ObservedTurn::Left;
    EXPECT_EQ(road.giveWay({ 0, 14 }, 0, 50, traffic), 0);
}

/// @brief Advance a remote traveller in route time.
/// @details Start mid-segment, change limits, clamp at arrival and reject invalid time.
TEST(LaneFollowing, Elapsed)
{
    LaneNetwork path({ { { 0, 0 }, 1, 10 }, { { 100, 0 }, 2, 5 }, { { 120, 0 }, 2, 5 } });
    LanePosition at = path.afterSeconds({ 0, 20 }, 10);
    EXPECT_EQ(at.node, 1u);
    EXPECT_FLOAT_EQ(at.offset, 10);
    EXPECT_EQ(path.afterSeconds(at, 99).node, 2u);
    EXPECT_THROW(path.afterSeconds({ }, -1), std::invalid_argument);
    EXPECT_THROW(LaneNetwork({ { { 0, 0 }, 1, 8 }, { { 10, 0 }, 0, 8 } }).afterSeconds({ }, 10), std::invalid_argument);
}

/// @brief Check conductor support, sag and utility barriers.
/// @details Read an unordered network on rising ground after rejecting bad frames.
TEST(PowerDistribution, Equipment)
{
    for (const char* record : { "pole 10 10 1 0 2.4 2 mapped p", "conductor 10 10 40 10 -1 3 mapped w",
             "conductor 10 10 40 10 .75 3 mapped w\nconductor 40 10 10 10 .75 3 mapped q",
             "conductor 10 10 40 10 .75 3 mapped w", "transformer 10 10 1 1 2 1 mapped t",
             "substation 10 10 1 0 0 1 mapped s" }) {
        std::istringstream bad(record);
        EXPECT_THROW(readEnvironment(bad, { 60, 60 }), std::invalid_argument);
    }
    std::istringstream good(
        "conductor 10 10 40 10 .75 3 mapped w\npole 10 10 0 1 2.4 10 mapped p\npole_transformer 40 10 0 -1 2.4 11 "
        "mapped q\ntransformer 20 30 1 0 1.6 1.2 mapped t\nsubstation 40 35 1 0 2.4 1.6 mapped s\npalisade 30 40 1 0 5 "
        ".15 mapped f\nservice_gate 30 45 1 0 3 .15 inferred g\n");
    const std::vector<Facility> items = readEnvironment(good, { 60, 60 });
    ASSERT_EQ(items.size(), 7u);
    auto height = [](glm::vec2 p) { return .1f * p.x; };
    Registry registry;
    for (const Facility& item : items) {
        const Mesh mesh = item.mesh(height);
        registry.addMesh(item.kind, mesh);
        EXPECT_EQ(item.barriers(height).empty(), item.kind == "conductor");
        if (item.kind == "conductor") {
            // At half span the chord is at 13 m, with 0.75 m of sag.
            for (float z : { 9.f, 10.f, 11.f }) {
                EXPECT_TRUE(std::ranges::any_of(*mesh, [z](const Vertex& vertex) {
                    return glm::distance(vertex.position, glm::vec3(25, 12.25f, z)) < .04f;
                }));
            }
        }
    }
}

/// @brief Check lattice detail, sag, clipping and survey rejection.
/// @details Two towers lie inside a flat site and a third anchors an outgoing span.
TEST(TransmissionScenery, LatticeAndBundles)
{
    auto build = [](std::string text, bool detailed) {
        std::istringstream input(text);
        return transmissionMesh(input, { 0, 0, 500, 200 }, [](glm::vec2) { return 3.f; }, detailed);
    };
    std::string towers = "T 1 40 100 48 9\nT 2 340 100 48 9\nT 3 640 180 48 9\n";
    std::string links  = "S 12 1 2 400 4 10\nS 12 2 3 400 4 10\n";
    Mesh far           = build(towers + links, false);
    Mesh near          = build(towers + links, true);
    ASSERT_FALSE(far->empty());
    EXPECT_GT(near->size(), far->size());
    EXPECT_TRUE(std::ranges::any_of(*near, [](const Vertex& v) { return v.position.x > 499.8f; }));
    EXPECT_TRUE(std::ranges::all_of(*near, [](const Vertex& v) { return v.position.x < 500.002f; }));
    EXPECT_TRUE(std::ranges::any_of(*near, [](const Vertex& v) {
        return (std::abs(v.position.x - 190) < .2f) && (std::abs(v.position.z - 100) < .2f) && (v.position.y < 46);
    }));
    EXPECT_THROW(build(towers + "S 1 1 9 400 2 5", true), std::invalid_argument);
    EXPECT_THROW(build(towers + "S 1 1 2 400 0 5", true), std::invalid_argument);
    EXPECT_THROW(build(towers + links + links, true), std::invalid_argument);
    EXPECT_THROW(build("T 3 5 10 -2 1", false), std::invalid_argument);
    EXPECT_TRUE(build("", false)->empty());
}

/// @brief Identify explicit paused steps for deterministic systems.
/// @details Ordinary host updates before and after pause remain interactive.
TEST(SimulationChecks, ManualTick)
{
    Registry registry;
    std::vector<bool> flags, entityFlags;
    registry.addBehaviour(
        "probe", { }, [&](Entity&, const Parameters&, const Step& tick) { entityFlags.push_back(tick.manual); });
    World draft;
    Id id = draft.create("probe");
    draft.at(id).scripts.push_back(registry.script("probe"));
    registry.addSystem("clock", [&](World&, const Step& tick) { flags.push_back(tick.manual); });
    Simulation session;
    session.play(draft, registry);
    session.advance(Step::seconds, { });
    session.pause(true);
    session.step({ });
    session.pause(false);
    session.advance(Step::seconds, { });
    EXPECT_EQ(flags, (std::vector<bool> { false, true, false }));
    EXPECT_EQ(entityFlags, flags);
}

}
