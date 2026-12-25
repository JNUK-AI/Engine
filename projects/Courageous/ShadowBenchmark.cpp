#include "FrameProbe.h"
#include "Layout.h"
#include <algorithm>
#include <array>
#include <gtest/gtest.h>
#include <iostream>
#include <orion/Desktop.h>
#include <orion/Project.h>

namespace Courageous {

/// @brief Look for local surface detail at walking distance.
/// @details Sample along the boards, between portholes and across a mess table. Isolate each
/// assembly without lamps so shadows or a change of paint at a fitting cannot supply the contrast.
TEST(FlightDeck, DetailAcrossUnbrokenSurfaces)
{
    Orion::Desktop desktop("Surface detail", true);
    Orion::Registry registry;
    extendProject(registry);
    Orion::Renderer renderer;
    auto check = [&](const char* key, Orion::View view) {
        SCOPED_TRACE(key);
        Orion::Surface surface = registry.surface(key);
        surface.color          = glm::vec3(1);
        Orion::Frame frame { view, { { 42, glm::mat4(1), surface } }, { } };
        renderer.render(frame, 128, 128);
        int variation = 0;
        for (int x = 24; x < 104; x += 8) {
            for (int y = 32; y < 96; y += 4) {
                ASSERT_EQ(renderer.pick(x, y), 42u);
                variation += std::abs(renderer.pixel(x, y).g - renderer.pixel(x, y + 4).g);
            }
        }
        EXPECT_GT(variation, 160);
    };
    check("Flight deck", { { -4, 1, 40 }, { -4, 0, 40 }, { 0, 0, -1 } });
    check("Island", { { 8.7f, 1.6f, -5 }, { 9.5f, 1.6f, -5 } });
    check("Ship accommodation", { { 5.1f, -11.55f, 1.5f }, { 5.1f, -12.3f, 1.5f }, { 0, 0, -1 } });
}

/// @brief Bound shadow work for one moving cube aboard the eight-lamp carrier.
/// @details Alternate seven stationary and moving frames after warm-up. Report synchronized
/// median times for comparison on the same device. Only primitive counts determine the budget.
TEST(FlightDeck, MovingCubeShadowBudget)
{
    Orion::Desktop desktop("Moving cube benchmark", true);
    Orion::Registry registry;
    extendProject(registry);
    Orion::Frame frame = extract(loadProject(COURAGEOUS_WORLD, registry), { });
    ASSERT_EQ(frame.lights.size(), 8u);
    glm::mat4 model(1);
    model[3] = { -4, .6f, 36, 1 };
    frame.draws.push_back({ 99999, model, registry.surface("Cube") });
    Orion::Renderer renderer;
    FrameProbe probe;
    auto measure = [&] { return probe.measure(renderer, frame, 640, 360); };
    measure();
    // Before culling, each of 52 shadow views submitted 421,629 solid triangles.
    constexpr GLuint baseline = static_cast<unsigned int>(52 * 421629);
    std::array<double, 7> stationary, moving;
    for (size_t i = 0; i < stationary.size(); ++i) {
        FrameProbe::Sample still = measure();
        frame.draws.back().model[3].x += i % 2 == 0 ? .1f : -.1f;
        FrameProbe::Sample moved = measure();
        EXPECT_GT(moved.triangles, still.triangles);
        EXPECT_LE(moved.triangles - still.triangles, baseline / 4);
        stationary[i] = still.milliseconds;
        moving[i]     = moved.milliseconds;
        std::cout << "Stationary " << still.triangles << " triangles, " << still.milliseconds << " ms. Moving "
                  << moved.triangles << " triangles, " << moved.milliseconds << " ms.\n";
    }
    std::ranges::sort(stationary);
    std::ranges::sort(moving);
    std::cout << "Median stationary " << stationary[3] << " ms, moving " << moving[3] << " ms.\n";
    EXPECT_EQ(glGetError(), GL_NO_ERROR);
}

/// @brief Check the platform stays indoors as it passes through the upper sill.
/// @details Track a patch of plate through the deck thickness with both shafts
/// open. Isolate the platforms so moving shadows cannot mask a lighting jump.
TEST(FlightDeck, LowerLiftLighting)
{
    Orion::Desktop desktop("Lower lift lighting", true);
    Orion::Registry registry;
    extendProject(registry);
    Orion::Renderer renderer;
    Orion::Frame frame = extract(loadProject(COURAGEOUS_WORLD, registry), { });
    std::erase_if(frame.draws, [](const Orion::Draw& draw) { return draw.surface.key != "Aircraft lift"; });
    ASSERT_EQ(frame.draws.size(), 2u);
    frame.lights.clear();
    frame.apertures = glm::vec3(1);
    for (Orion::Draw& lift : frame.draws) {
        float z = lift.model[3].z;
        SCOPED_TRACE(z);
        int previous = -1;
        // Sample every 60 Hz tick through the sill using the five-second stroke.
        Orion::TravelDrive drive(300);
        drive.reverse();
        for (int tick = 0; tick <= 55; ++tick) {
            float y = Courageous::lowerLifts[z < 0 ? 0 : 1].height(drive.fraction());
            drive.advance();
            lift.model[3].y = y;
            frame.view      = Orion::View { { 1, y + 1.65f, z }, { 1, y, z }, { 0, 0, -1 } };
            renderer.render(frame, 65, 65);
            ASSERT_EQ(renderer.pick(32, 32), lift.id);
            int total = 0;
            for (int x = 28; x <= 36; ++x)
                total += renderer.pixel(x, 32).g;
            int current = total / 9;
            if (previous >= 0) {
                EXPECT_NEAR(current, previous, 6) << y;
            }
            previous = current;
        }
    }
}

/// @brief Keep the shaded bow reflection below the outdoor deck brightness.
/// @details Ride the forward lift halfway down and compare the same bow-facing strip before and during descent.
TEST(FlightDeck, BowReflectionDuringDescent)
{
    Orion::Desktop desktop("Bow reflection", true);
    Orion::Registry registry;
    extendProject(registry);
    Orion::World draft             = loadProject(COURAGEOUS_WORLD, registry);
    draft.at(1).transform.position = { 0, 1.65f, -18 };
    Orion::Simulation session;
    session.play(draft, registry);
    session.pause(true);
    session.step({ });
    Orion::Renderer renderer;
    auto brightness = [&] {
        Orion::Frame frame = extract(session.world(), { });
        frame.view.target  = frame.view.eye + glm::vec3(0, -.12f, -1);
        renderer.render(frame, 480, 270);
        int total = 0;
        for (int x = 220; x < 230; ++x)
            total += renderer.pixel(x, 141).g;
        return total / 10;
    };
    int outside = brightness();
    session.step({ }, Orion::Controls { .actions = 2 });
    for (int i = 1; i < 150; ++i)
        session.step({ });
    int shaded = brightness();
    EXPECT_EQ(renderer.pick(225, 141), 6u);
    EXPECT_GT(shaded, 30);
    EXPECT_LT(shaded, outside);
}

/// @brief Keep the shaded lower hangar floor darker than the sky beyond the stern.
/// @details Compare strips of sky and reflected daylight at standing height inside the open bay.
TEST(FlightDeck, OpenSternReflection)
{
    Orion::Desktop desktop("Open stern", true);
    Orion::Registry registry;
    extendProject(registry);
    Orion::Simulation session;
    session.play(loadProject(COURAGEOUS_WORLD, registry), registry);
    session.pause(true);
    session.step({ });
    Orion::Frame frame = extract(session.world(), { });
    frame.view.eye     = { 0, -8.71f, 85 };
    frame.view.target  = frame.view.eye + glm::vec3(0, -.12f, 1);
    Orion::Renderer renderer;
    renderer.render(frame, 480, 270);
    auto brightness = [&](int y) {
        int total = 0;
        for (int x = 220; x < 230; ++x)
            total += renderer.pixel(x, y).g;
        return total / 10;
    };
    ASSERT_EQ(renderer.pick(225, 100), 14u);
    ASSERT_EQ(renderer.pick(225, 145), 8u);
    int reflection = brightness(145);
    EXPECT_GT(reflection, 50);
    EXPECT_LT(reflection, brightness(100) - 30);
}

}
