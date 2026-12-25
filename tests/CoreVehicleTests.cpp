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
/// @brief Verifies deck support, walker dynamics and vehicle physics.

namespace orion::Tests {

/// @brief Reject invisible deck extensions in either direction.
/// @details Probe a sloped deck, both end planes, lateral clearance and a lower road.
TEST(DeckSupport, FiniteSurface)
{
    std::array spans { DeckSpan { { 0, 0 }, { 6, 8 }, 8, 10, 6 } };
    EXPECT_FALSE(deckSupport(spans, { -.3f, -.4f }, 8, 1, .2f));
    EXPECT_FALSE(deckSupport(spans, { 6.3f, 8.4f }, 10, 1, .2f));
    EXPECT_FALSE(deckSupport(spans, { 3, 4 }, 3, 1, .2f));
    EXPECT_FALSE(deckSupport(spans, { 5.32f, 2.26f }, 9, 1, .2f));
    EXPECT_EQ(deckSupport(spans, { 0, 0 }, 8, 1, .2f), 8);
    EXPECT_EQ(deckSupport(spans, { 3, 4 }, 9, 1, .2f), 9);
    EXPECT_EQ(deckSupport(spans, { 6, 8 }, 10, 1, .2f), 10);
}

/// @brief Support only connected deck joints.
/// @details Check the outside of a bend, then separate the spans vertically and horizontally.
TEST(DeckSupport, SharedBend)
{
    std::array spans { DeckSpan { { 0, 0 }, { 5, 0 }, 4, 5, 4 }, DeckSpan { { 5, 0 }, { 5, 6 }, 5, 6, 4 } };
    EXPECT_EQ(deckSupport(spans, { 5.5f, -.5f }, 5, 1, 0), 5);
    spans[1].startHeight = 6;
    EXPECT_FALSE(deckSupport(spans, { 5.5f, -.5f }, 5, 1, 0));
    spans[1].startHeight = 5;
    spans[1].a.y         = .5f;
    EXPECT_FALSE(deckSupport(spans, { 5.5f, -.5f }, 5, 1, 0));
}

/// @brief Sweep through walls and posts and resolve the remaining motion.
/// @details Test high-speed contact, tangent travel, escape, corner constraints
/// and gaps above and below a walker.
TEST(WalkerDynamics, BarrierSweep)
{
    WalkerShape body { 1.65f, .3f, .42f, 1.85f };
    std::array<WalkerBarrier, 2> obstacles { WalkerBarrier { { 2, -5 }, { 2, 5 }, 0, 3, 0 },
        WalkerBarrier { { 0, 3 }, { 5, 3 }, 0, 3, 0 } };
    auto move   = [&](glm::vec2 start, glm::vec2 travel) { return slideWalker(obstacles, body, start, 0, travel); };
    glm::vec2 p = move({ 0, 0 }, { 20, 1 });
    EXPECT_NEAR(p.x, 1.7, 0.002);
    EXPECT_NEAR(p.y, 1, 0.002);
    EXPECT_NEAR(move(p, { -1, 0 }).x, 0.7, 0.002);
    p = move({ 0, 0 }, { 10, 10 });
    EXPECT_NEAR(p.x, 1.7, 0.002);
    EXPECT_NEAR(p.y, 2.7, 0.002);
    obstacles[0] = { { 2, 0 }, { 2, 0 }, 0, 3, .25 };
    EXPECT_NEAR(move({ 0, 0 }, { 7, 0 }).x, 1.45, 0.002);
    EXPECT_TRUE(walkerBlocked(obstacles, body, { 2, 0 }, 0));
    EXPECT_FALSE(walkerBlocked(obstacles, body, { 2, 0 }, 3));
    EXPECT_EQ(slideWalker(obstacles, body, { 0, 0 }, -2, { 7, 0 }), glm::vec2(7, 0));
    obstacles[0] = { { 0, 2 }, { 2, 0 }, 0, 3, 0 };
    p            = move({ 0, 0 }, { 2, 1 });
    EXPECT_NEAR((2 - p.x - p.y) / std::sqrt(2.f), 0.3, 0.002);
    EXPECT_NEAR(p.x - p.y, 1, 0.002);

    // At kilometre offsets, a tick ending at contact can round into the wall.
    obstacles[0]    = { { 1542.296, 1.340025e3 }, { 1552.279, 1321.431 }, 0, 3, 0 };
    glm::vec2 along = glm::normalize(glm::vec2(9.983, -18.594));
    glm::vec2 normal(along.y, -along.x);
    p = glm::vec2(1547.2875, 1330.728) + 1.6f * normal;
    for (int tick = 0; tick < 60; ++tick) {
        p = move(p, .1f * glm::normalize(.4f * along - normal));
        ASSERT_FALSE(walkerBlocked(obstacles, body, p, 0));
    }
}

/// @brief Integrate a fall until touchdown.
/// @details Check gravity at half a second and recovery after landing or reset.
TEST(WalkerDynamics, WalkerGravity)
{
    WalkerFall fall;
    float y = 3;
    for (int i = 0; i < 30; ++i)
        y = fall.advance(y, 0, .16f);
    EXPECT_NEAR(y, 3 - 9.81 * 0.125, 0.001);
    for (int i = 0; i < 30; ++i)
        y = fall.advance(y, 0, .16f);
    EXPECT_EQ(y, 0);
    EXPECT_EQ(fall.advance(.12f, 0, .16f), 0);
    EXPECT_GT(fall.advance(2, 0, .16f), 1.99f);
    fall = { };
    EXPECT_GT(fall.advance(2, 0, .16f), 1.99f);
}

/// @brief Exercise a ballistic jump with an optional overhead limit.
/// @details Reject repeat launches through the apex and recover on touchdown.
TEST(WalkerJump, ArcAndHeadroom)
{
    WalkerFall motion;
    EXPECT_FALSE(motion.jump(-1));
    EXPECT_FALSE(motion.jump(std::numeric_limits<float>::infinity()));
    ASSERT_TRUE(motion.jump(3.6f));
    float feet = 10;
    for (int i = 0; i < 22; ++i)
        feet = motion.advance(feet, 10, .16f);
    EXPECT_NEAR(feet, 10.66055f, .001f);
    EXPECT_TRUE(motion.airborne());
    EXPECT_FALSE(motion.jump(3.6f));
    for (int i = 0; i < 23; ++i)
        feet = motion.advance(feet, 10, .16f);
    EXPECT_EQ(feet, 10);
    EXPECT_FALSE(motion.airborne());
    ASSERT_TRUE(motion.jump(3.6f));
    EXPECT_EQ(motion.advance(10, 10, .16f, 10.02f), 10.02f);
    EXPECT_LT(motion.advance(10.02f, 10, .16f), 10.02f);
    EXPECT_FALSE(motion.jump(3.6f));
    motion = { };
    motion.advance(10, 8, .16f);
    EXPECT_FALSE(motion.jump(3.6f));
}

/// @brief Exercise a car on the ground at fixed tick intervals.
/// @details Check yaw sign in both gears, limited traction and stops.
TEST(VehicleMotion, Bicycle)
{
    VehicleMotion car;
    float yaw = 0;
    auto step = [&](float throttle, float steer = 0, bool brake = false) {
        return car.advance(yaw, throttle, steer, brake, { 1, 0 });
    };
    EXPECT_EQ(step(0, 1), glm::vec2(0));
    EXPECT_EQ(yaw, 0);
    car = { };
    glm::vec2 position(0);
    for (int i = 0; i < 60; ++i)
        position += step(1);
    EXPECT_NEAR(position.x, 0, 0.001);
    EXPECT_LT(position.y, -1.5f);
    float speed = car.speed;
    step(0);
    EXPECT_LT(car.speed, speed);
    EXPECT_GT(car.speed, 0);
    step(1, 1);
    EXPECT_LT(yaw, 0);
    for (int i = 0; i < 90; ++i)
        step(1, 0, true);
    EXPECT_EQ(car.speed, 0);
    EXPECT_EQ(car.steering, 0);
    float heading = yaw;
    step(-1, 1);
    EXPECT_GT(yaw, heading);
    for (int i = 0; i < 300; ++i)
        step(-1);
    EXPECT_NEAR(car.speed, -6, 0.01);
    for (int i = 0; (i < 120) && (car.speed < 0); ++i)
        step(1);
    EXPECT_EQ(car.speed, 0);
    for (int i = 0; i < 600; ++i)
        step(1);
    EXPECT_NEAR(car.speed, 20, 0.01);
    for (glm::vec2 terrain : { glm::vec2(.4, 0), glm::vec2(1, .12) }) {
        car = { };
        for (int i = 0; i < 60; ++i)
            car.advance(yaw, 1, 0, false, { terrain.x, terrain.y });
        EXPECT_LT(car.speed, speed);
        EXPECT_GT(car.speed, 0);
    }
}

/// @brief Reach motorway speeds under engine power.
/// @details Compare service brake demands from the same moving chassis.
TEST(FourWheelDynamics, Motorway)
{
    FourWheelCar car;
    float yaw = 0;
    for (int i = 0; i < 900; ++i)
        car.advance(yaw, 1, 0, false, { });
    EXPECT_GT(car.speed, 31.3f);
    FourWheelCar hard = car;
    car.advance(yaw, 0, 0, .25f, { });
    hard.advance(yaw, 0, 0, 1, { });
    EXPECT_GT(car.speed, hard.speed);
    EXPECT_THROW(car.advance(yaw, 0, 0, -1, { }), std::invalid_argument);
    EXPECT_THROW(car.advance(yaw, 0, 0, 1.1f, { }), std::invalid_argument);
}

/// @brief Check suspension forces, recovery and invalid survey samples.
/// @details Lift a single front tyre and let the chassis settle on level ground.
TEST(FourWheelDynamics, Kerb)
{
    FourWheelCar car;
    std::array<TyreContact, 4> road { };
    float yaw = 0;
    car.advance(yaw, 0, 0, false, road);
    for (const WheelState& w : car.wheels)
        EXPECT_NEAR(w.load, 1200 * 9.81 / 4, 1);
    road[0].height = .12f;
    car.advance(yaw, 0, 0, false, road);
    EXPECT_GT(car.wheels[0].load, car.wheels[1].load);
    EXPECT_GT(car.pitch, 0);
    EXPECT_LT(car.roll, 0);
    EXPECT_GT(car.height, 0);
    float previous = car.height;
    road[3].grip   = -1;
    EXPECT_THROW(car.advance(yaw, 1, 1, false, road), std::invalid_argument);
    EXPECT_EQ(car.height, previous);
    road = { };
    for (int i = 0; i < 180; ++i)
        car.advance(yaw, 0, 0, false, road);
    EXPECT_NEAR(car.height, 0, 0.001);
    EXPECT_NEAR(car.roll, 0, 0.001);
    EXPECT_NEAR(car.pitch, 0, 0.001);
    EXPECT_EQ(car.speed, 0);
}

/// @brief Compare friction-limited braking and load transfer.
/// @details Test a split surface, steering geometry and reset on impact.
TEST(FourWheelDynamics, Grip)
{
    auto distance = [](float grip) {
        FourWheelCar car;
        std::array<TyreContact, 4> road { };
        for (TyreContact& contact : road)
            contact.grip = grip;
        car.speed    = 15;
        float yaw    = 0;
        float metres = 0;
        for (int i = 0; i < 300; ++i) {
            metres -= car.advance(yaw, 0, 0, true, road).y;
            if (i == 12) {
                EXPECT_LT(car.pitch, 0);
                EXPECT_GT(car.wheels[0].load, car.wheels[2].load);
            }
        }
        EXPECT_EQ(car.speed, 0);
        return metres;
    };
    EXPECT_GT(distance(.55f), 1.25f * distance(1));
    FourWheelCar car;
    std::array<TyreContact, 4> road { };
    float yaw = 0;
    car.speed = 12;
    for (int i = 0; i < 30; ++i)
        car.advance(yaw, 0, 1, false, road);
    EXPECT_LT(yaw, -5);
    EXPECT_GT(car.roll, 0);
    EXPECT_GT(car.wheels[0].load, car.wheels[1].load);
    EXPECT_LT(car.wheels[0].steer, car.wheels[1].steer);
    EXPECT_NE(car.wheels[2].spin, car.wheels[3].spin);
    car.stop();
    EXPECT_EQ(car.speed, 0);
    EXPECT_EQ(car.lateral, 0);
    EXPECT_EQ(car.yawRate, 0);
    car          = { };
    car.speed    = 12;
    road[0].grip = .2f;
    road[2].grip = .2f;
    yaw          = 0;
    for (int i = 0; i < 15; ++i) {
        car.advance(yaw, 0, 0, true, road);
        for (size_t j = 0; j < 4; ++j) {
            EXPECT_GE(car.wheels[j].load, 0);
            EXPECT_LE(glm::length(car.wheels[j].force), car.wheels[j].load * road[j].grip + .01f);
        }
    }
    EXPECT_LT(yaw, 0);
}

/// @brief Check wheel unloading, loose ground resistance and reverse cornering.
/// @details A dropped wheel cannot propel the car until it regains support.
/// A full-lock manoeuvre must remain bounded and reverse its turning sense.
TEST(FourWheelDynamics, ContactRecovery)
{
    FourWheelCar car;
    std::array<TyreContact, 4> road { };
    float yaw = 0;
    car.advance(yaw, 0, 0, false, road);
    road[1].height = -.3f;
    car.advance(yaw, 1, 0, false, road);
    EXPECT_EQ(car.wheels[1].load, 0);
    EXPECT_EQ(car.wheels[1].force, glm::vec2(0));
    road[1].height = 0;
    car.advance(yaw, 1, 0, false, road);
    EXPECT_GT(car.wheels[1].load, 0);
    car = { };
    for (TyreContact& contact : road) {
        contact.grip       = .38f;
        contact.resistance = .12f;
    }
    car.speed = 20;
    for (int i = 0; i < 300; ++i)
        car.advance(yaw, 1, 0, false, road);
    EXPECT_LT(car.speed, 15);
    EXPECT_GT(car.speed, 5);
    road = { };
    car  = { };
    yaw  = 0;
    for (int i = 0; i < 60; ++i)
        car.advance(yaw, -1, 1, false, road);
    EXPECT_GT(yaw, 5);
    for (int i = 0; i < 900; ++i) {
        car.advance(yaw, -1, 1, false, road);
        ASSERT_LT(std::abs(car.yawRate), 4);
        ASSERT_LT(std::abs(car.roll), .4);
    }
}

/// @brief Compare a centred wall strike, an offset glancing blow and release.
/// @details Axes use XZ with yaw zero facing negative Z. Invalid normals
/// must leave the vehicle unchanged.
TEST(VehicleImpact, Wall)
{
    FourWheelCar car;
    car.speed = 10;
    EXPECT_THROW(car.impact(0, { 0, -2 }, { }), std::invalid_argument);
    EXPECT_EQ(car.speed, 10);
    EXPECT_GT(car.impact(0, { 0, -2 }, { 0, 1 }), 0);
    EXPECT_LT(car.speed, -1);
    EXPECT_GT(car.speed, -4);
    EXPECT_EQ(car.yawRate, 0);
    float speed = car.speed;
    EXPECT_EQ(car.impact(0, { 0, -2 }, { 0, 1 }), 0);
    EXPECT_EQ(car.speed, speed);
    car         = { };
    car.speed   = 12;
    car.lateral = 3;
    car.impact(0, { 1, -1.2 }, { -1, 0 });
    EXPECT_GT(car.speed, 10);
    EXPECT_LT(car.yawRate, 0);
    EXPECT_LT(car.lateral + 1.2f * car.yawRate, 0);
}

/// @brief Exchange momentum at a shared world-space contact.
/// @details Use different vehicle headings. Check angular momentum about
/// the contact and nonincreasing kinetic energy.
TEST(VehicleImpact, Pair)
{
    FourWheelCar a;
    FourWheelCar b;
    a.speed = 12;
    a.impact(0, { .5, -2 }, { 0, 1 }, { &b, 90, { -.5, 2 } });
    EXPECT_LT(a.speed, 12);
    EXPECT_GT(b.lateral, 3);
    EXPECT_NEAR(a.speed + b.lateral, 12, 0.001);
    EXPECT_NEAR(a.lateral - b.speed, 0, 0.001);
    float angular = 1680 * (a.yawRate + b.yawRate) + 1200 * (.5f * (a.speed - b.lateral) - 2 * (a.lateral + b.speed));
    EXPECT_NEAR(angular, 7200, .1);
    auto energy = [](const FourWheelCar& car) {
        return 600 * (car.speed * car.speed + car.lateral * car.lateral) + 840 * car.yawRate * car.yawRate;
    };
    EXPECT_LT(energy(a) + energy(b), 600 * 144);
    EXPECT_GT(b.damage.brakes, 0);
}

/// @brief Verify wear accumulation and restored performance.
/// @details Compare identical controls after repeated strikes and repair.
TEST(MechanicalDamage, RepeatedHits)
{
    FourWheelCar car;
    auto hit = [&](float speed) {
        car.stop();
        car.speed = speed;
        car.impact(0, { .4, -2 }, { 0, 1 });
    };
    hit(.5f);
    EXPECT_EQ(car.damage.drive, 0);
    hit(8);
    float first = car.damage.drive;
    EXPECT_GT(first, 0);
    hit(8);
    EXPECT_GT(car.damage.drive, first);
    for (int i = 0; i < 20; ++i)
        hit(10);
    EXPECT_EQ(car.damage.drive, 1);
    EXPECT_EQ(car.damage.steering, 1);
    EXPECT_EQ(car.damage.brakes, 1);
    car.stop();
    FourWheelCar restored = car;
    restored.damage       = { };
    std::array<TyreContact, 4> road { };
    float yaw   = 0;
    float other = 0;
    for (int i = 0; i < 30; ++i) {
        car.advance(yaw, 1, 1, false, road);
        restored.advance(other, 1, 1, false, road);
    }
    EXPECT_LT(car.speed, restored.speed * .65f);
    EXPECT_LT(car.wheels[0].steer, restored.wheels[0].steer);
    car               = { };
    car.damage.brakes = 1;
    restored          = { };
    car.speed         = 10;
    restored.speed    = 10;
    car.advance(yaw, 0, 0, true, road);
    restored.advance(other, 0, 0, true, road);
    EXPECT_GT(car.speed, restored.speed);
}

/// @brief Resolve normals for vehicle contacts with walls and round posts.
/// @details Ignore overhead geometry. Return no contact after separation.
TEST(VehicleImpact, SurveyNormals)
{
    WalkerShape body { 1, 1, .3, 1.55 };
    std::array<WalkerBarrier, 2> walls { WalkerBarrier { { 0, 0 }, { 3, 0 }, 0, 2, .1 },
        WalkerBarrier { { 0, 1 }, { 0, 1 }, 2, 3, .5 } };
    EXPECT_EQ(barrierNormal(walls, body, { 0, 1 }, 0), glm::vec2(0, 1));
    EXPECT_FALSE(barrierNormal(walls, body, { 0, 1.2 }, 0));
    EXPECT_EQ(barrierNormal(walls, body, { 1, 1 }, 2), glm::vec2(1, 0));
}

/// @brief Reject malformed facility input before publishing geometry.
/// @details Check a rotated table and explicitly open access to a shelter.
TEST(AmenityPlacement, Records)
{
    for (const char* text : { "bench 1 1 1", "bench 1 1 0 0 2 1 mapped node/1", "stop 1 1 1 0 1 1 bad node/1",
             "rubber 2 2 3 3 4 4 inferred way/3", "unknown 1 1 1 0 1 1 mapped node/1" }) {
        std::istringstream bad(text);
        EXPECT_THROW(readEnvironment(bad, { 50, 50 }), std::invalid_argument);
    }
    std::istringstream good("table 10 10 0 1 2 1.8 mapped node/3\nshelter 20 20 1 0 3 1.45 inferred node/6\n");
    std::vector<Facility> items = readEnvironment(good, { 50, 50 });
    ASSERT_EQ(items.size(), 2u);
    Registry registry;
    for (const Facility& item : items) {
        auto ground = [](glm::vec2 p) { return .05f * p.x; };
        registry.addMesh(item.kind, item.mesh(ground));
        EXPECT_FALSE(item.barriers(ground).empty());
    }
}

/// @brief Constrain a shallow shelter to its declared footprint.
/// @details Side rails and roof must clear the path along with the barrier model.
TEST(AmenityPlacement, CompactShelter)
{
    Facility shelter { "shelter", { 10, 10 }, { 1, 0 }, { 3, .85f }, "inferred", "node/1" };
    Mesh mesh = shelter.mesh([](glm::vec2) { return 0.f; });
    ASSERT_FALSE(mesh->empty());
    EXPECT_TRUE(std::ranges::all_of(*mesh, [](const Vertex& v) { return std::abs(v.position.z - 10) <= .426f; }));
}

/// @brief Ease eye elevation in both directions on single and repeated steps.
/// @details Compare walking and running response, peak motion, reversals and settling.
TEST(WalkerDynamics, StepView)
{
    for (float rise : { .12f, -.12f }) {
        float walking = 0;
        for (float speed : { 1.65f, 6.f }) {
            WalkerView view;
            float previous = 0;
            for (int tick = 0; tick < 36; ++tick) {
                float height = rise + view.advance(tick == 0 ? rise : 0, speed);
                EXPECT_GE(height / rise, previous / rise);
                EXPECT_LE(height / rise, 1);
                EXPECT_LT(std::abs(height - previous), .025f);
                if (tick == 5) {
                    if (speed < 2)
                        walking = height / rise;
                    else
                        EXPECT_GT(height / rise, walking + .1f);
                }
                previous = height;
            }
            EXPECT_FLOAT_EQ(previous, rise);
        }
    }
    WalkerView stairs;
    float support = 0;
    float eye     = 0;
    for (int tick = 0; tick < 96; ++tick) {
        float rise = tick % 8 == 0 ? (tick < 48 ? .15f : -.15f) : 0;
        support += rise;
        float next = support + stairs.advance(rise, 6);
        EXPECT_LT(std::abs(next - eye), .04f);
        eye = next;
    }
    for (int tick = 0; tick < 36; ++tick)
        stairs.advance(0, 0);
    EXPECT_EQ(stairs.advance(0, 0), 0);
}

}
