#include "FrameProbe.h"
#include <algorithm>
#include <array>
#include <engine/Desktop.h>
#include <engine/Project.h>
#include <gtest/gtest.h>
#include <iostream>

/// @brief Look for local surface detail at walking distance.
/// @details Sample along the boards, between portholes and across a mess table. Isolate each
/// assembly without lamps so shadows or a change of paint at a fitting cannot supply the contrast.
TEST(FlightDeck, DetailAcrossUnbrokenSurfaces)
{
    using namespace Engine;
    Desktop desktop("Surface detail", true);
    Registry registry;
    extendProject(registry);
    Renderer renderer;
    auto check = [&](const char* key, View view) {
        SCOPED_TRACE(key);
        Surface surface = registry.surface(key);
        surface.color = glm::vec3(1);
        Frame frame { view, { { 42, glm::mat4(1), surface } }, { } };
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
    using namespace Engine;
    Desktop desktop("Moving cube benchmark", true);
    Registry registry;
    extendProject(registry);
    Frame frame = extract(loadProject(COURAGEOUS_WORLD, registry), { });
    ASSERT_EQ(frame.lights.size(), 8u);
    glm::mat4 model(1);
    model[3] = { -4, .6f, 36, 1 };
    frame.draws.push_back({ 99999, model, registry.surface("Cube") });
    Renderer renderer;
    FrameProbe probe;
    auto measure = [&] { return probe.measure(renderer, frame, 640, 360); };
    measure();
    // Before culling, each of 52 shadow views submitted 421,629 solid triangles.
    constexpr GLuint baseline = 52 * 421629;
    std::array<double, 7> stationary, moving;
    for (size_t i = 0; i < stationary.size(); ++i) {
        FrameProbe::Sample still = measure();
        frame.draws.back().model[3].x += i % 2 == 0 ? .1f : -.1f;
        FrameProbe::Sample moved = measure();
        EXPECT_GT(moved.triangles, still.triangles);
        EXPECT_LE(moved.triangles - still.triangles, baseline / 4);
        stationary[i] = still.milliseconds;
        moving[i] = moved.milliseconds;
        std::cout << "Stationary " << still.triangles << " triangles, " << still.milliseconds
                  << " ms. Moving " << moved.triangles << " triangles, " << moved.milliseconds << " ms.\n";
    }
    std::ranges::sort(stationary);
    std::ranges::sort(moving);
    std::cout << "Median stationary " << stationary[3] << " ms, moving " << moving[3] << " ms.\n";
    EXPECT_EQ(glGetError(), GL_NO_ERROR);
}
