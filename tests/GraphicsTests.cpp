#include <SDL_opengl.h>
#include <engine/Desktop.h>
#include <engine/Renderer.h>
#include <engine/Simulation.h>
#include <gtest/gtest.h>

/** @file Checks real OpenGL buffers. Run hidden with the desktop or SDL offscreen. */
using namespace Engine;

TEST(Raster, NearestPixelSurvivesResizeAndDrawOrder)
{
    Desktop desktop("Raster test", true);
    Renderer renderer;
    Registry registry;
    World world;
    auto near = world.create("near");
    world.at(near).surface = registry.surface("Cube");
    world.at(near).surface->color = { 1, 0, 0 };
    auto far = world.duplicate(near);
    world.at(far).transform.position.z = -2;
    world.at(far).surface->color = { 0, 1, 0 };
    View view;
    view.eye = { 0, 0, 4 };
    for (int size : { 128, 257 }) {
        renderer.render(extract(world, view), size, size);
        EXPECT_EQ(renderer.pick(size / 2, size / 2), near);
        EXPECT_EQ(renderer.pick(2, 2), 0u);
        EXPECT_EQ(renderer.pick(-1, 0), 0u);
        auto rgba = renderer.pixel(size / 2, size / 2);
        EXPECT_GT(rgba.r, rgba.g);
        EXPECT_NE(renderer.texture(), 0u);
        auto reversed = extract(world, view);
        std::swap(reversed.draws.at(0), reversed.draws.at(1));
        renderer.render(reversed, size, size);
        EXPECT_EQ(renderer.pick(size / 2, size / 2), near);
        EXPECT_EQ(renderer.pixel(size / 2, size / 2), rgba);
    }
    world.erase(near);
    renderer.render(extract(world, view), 128, 128);
    EXPECT_EQ(renderer.pick(64, 64), far);
    EXPECT_GT(renderer.pixel(64, 64).g, renderer.pixel(64, 64).r);
    renderer.present(128, 128);
    EXPECT_EQ(glGetError(), GL_NO_ERROR);
}

TEST(Raster, GridHasNoIdentityAndPickingUsesTopLeft)
{
    Desktop desktop("Grid test", true);
    Renderer renderer;
    Registry registry;
    World world;
    auto id = world.create("upper");
    world.at(id).transform.position.y = 1;
    world.at(id).surface = registry.surface("Sphere");
    View view;
    view.eye = { 0, 0, 4 };
    renderer.render(extract(world, view), 128, 128, true, id);
    EXPECT_EQ(renderer.pick(64, 33), id);
    EXPECT_EQ(renderer.pick(64, 95), 0u);
    renderer.render(extract(World(), { }), 128, 128, true);
    EXPECT_EQ(renderer.pick(64, 64), 0u);
    EXPECT_EQ(glGetError(), GL_NO_ERROR);
}

TEST(Modules, LinkedProjectModuleCanMoveAndSpin)
{
    Registry registry;
    registerProject(registry);
    World world;
    auto id = world.create("actor");
    world.at(id).scripts = { registry.script("Spin"), registry.script("Move") };
    Simulation simulation;
    simulation.play(world, registry);
    for (int i = 0; i < 60; ++i)
        simulation.advance(1. / 60, { 1, 0, 0 });
    EXPECT_NEAR(simulation.world().at(id).transform.rotation.y, 60, .0001);
    EXPECT_NEAR(simulation.world().at(id).transform.position.x, 3, .0001);
}

TEST(Modules, BobUsesLocalMetresAndCyclesPerSecond)
{
    Registry registry;
    registerProject(registry);
    World world;
    auto id = world.create("probe");
    world.at(id).transform.position.y = 4;
    world.at(id).scripts.push_back({ "Bob", { { "Height", 2 }, { "Frequency", .5f } } });
    Simulation simulation;
    simulation.play(world, registry);
    // Tick zero samples the starting height. The first peak follows half a second later.
    for (int i = 0; i <= 30; ++i)
        simulation.advance(1. / 60, { });
    EXPECT_NEAR(simulation.world().at(id).transform.position.y, 6, .0001);
}

TEST(Modules, MoveKeepsItsWorldSpeedAcrossNestedScales)
{
    Registry registry;
    registerProject(registry);
    World world;
    Id parent = 0;
    for (int level = 0; level < 4; ++level) {
        auto id = world.create("scaled");
        world.at(id).transform.scale = glm::vec3(.0001f);
        ASSERT_TRUE(world.reparent(id, parent));
        parent = id;
    }
    auto child = world.create("moving");
    ASSERT_TRUE(world.reparent(child, parent));
    world.at(child).scripts.push_back(registry.script("Move"));
    Simulation simulation;
    simulation.play(world, registry);
    simulation.advance(1. / 60, { 1, 0, 0 });
    EXPECT_NEAR(simulation.world().matrix(child)[3].x, .05f, .00001);
}

TEST(Raster, AdditionalPointLightChangesTheVisibleMaterial)
{
    Desktop desktop("Lighting test", true);
    Renderer renderer;
    Registry registry;
    World world;
    auto id = world.create("box");
    world.at(id).surface = registry.surface("Cube");
    View view;
    view.eye = { 0, 0, 4 };
    renderer.render(extract(world, view), 100, 100);
    auto before = renderer.pixel(50, 50);
    auto light = world.create("lamp");
    world.at(light).light = Light { { 1, 0, 0 }, 10 };
    world.at(light).transform.position.z = 2;
    renderer.render(extract(world, view), 100, 100);
    auto after = renderer.pixel(50, 50);
    EXPECT_GT(after.r, before.r);
    EXPECT_EQ(after.b, before.b);
    EXPECT_EQ(renderer.pick(50, 50), id);
    EXPECT_THROW(renderer.render({ }, 0, 10), std::invalid_argument);
}
