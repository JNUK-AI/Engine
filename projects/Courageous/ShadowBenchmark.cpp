#include "FrameProbe.h"
#include <algorithm>
#include <array>
#include <engine/Desktop.h>
#include <engine/Project.h>
#include <gtest/gtest.h>
#include <iostream>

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
