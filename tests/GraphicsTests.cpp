#include <SDL_opengl.h>
#include <engine/Desktop.h>
#include <engine/Renderer.h>
#include <engine/Simulation.h>
#include <gtest/gtest.h>

/// @file
/// @brief Checks real OpenGL buffers. Run hidden with the desktop or SDL offscreen.
using namespace Engine;

/// @brief Check depth and picking after a resize.
/// @details Varies draw order while sampling the nearest visible surface.
TEST(Raster, NearestPixelSurvivesResizeAndDrawOrder)
{
    Desktop desktop("Raster test", true);
    Renderer renderer;
    Registry registry;
    World world;
    Id near = world.create("near");
    world.at(near).surface = registry.surface("Cube");
    world.at(near).surface->color = { 1, 0, 0 };
    Id far = world.duplicate(near);
    world.at(far).transform.position.z = -2;
    world.at(far).surface->color = { 0, 1, 0 };
    View view;
    view.eye = { 0, 0, 4 };
    for (int size : { 128, 257 }) {
        renderer.render(extract(world, view), size, size);
        EXPECT_EQ(renderer.pick(size / 2, size / 2), near);
        EXPECT_EQ(renderer.pick(2, 2), 0u);
        EXPECT_EQ(renderer.pick(-1, 0), 0u);
        glm::u8vec4 rgba = renderer.pixel(size / 2, size / 2);
        EXPECT_GT(rgba.r, rgba.g);
        EXPECT_NE(renderer.texture(), 0u);
        Frame reversed = extract(world, view);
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

/// @brief Check editor grid and picking coordinates.
/// @details Samples the top-left coordinate system and checks that grid pixels have no entity ID.
TEST(Raster, GridHasNoIdentityAndPickingUsesTopLeft)
{
    Desktop desktop("Grid test", true);
    Renderer renderer;
    Registry registry;
    World world;
    Id id = world.create("upper");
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

/// @brief Check transparent colour and identity.
/// @details Draws overlapping layers and compares blended colour with the nearest visible picking result.
TEST(Raster, TranslucentLayersBlendAndPickInDepthOrder)
{
    Desktop desktop("Transparency test", true);
    Renderer renderer;
    Registry registry;
    World world;
    auto layer = [&](const char* name, std::vector<Vertex> vertices) {
        registry.addMesh(name, std::make_shared<const std::vector<Vertex>>(std::move(vertices)));
        Id id = world.create(name);
        world.at(id).surface = registry.surface(name);
        world.at(id).surface->color = glm::vec3(1);
        return id;
    };
    auto triangle = [](float z, glm::vec3 tint, float opacity) {
        std::vector<Vertex> vertices;
        for (glm::vec3 point : { glm::vec3(-1, -1, z), glm::vec3(1, -1, z), glm::vec3(0, 1, z) })
            vertices.push_back({ point, { 0, 0, 1 }, tint, 1, opacity });
        return vertices;
    };
    // The front and back of one mesh straddle a second entity. At the
    // centre, interpolated half red over half green over blue is 2:1:1.
    std::vector<Vertex> red = triangle(0, { 1, 0, 0 }, .5f);
    red[0].opacity = 0;
    red[1].opacity = 1;
    std::vector<Vertex> blue = triangle(-2, { 0, 0, 1 }, 1);
    red.insert(red.end(), blue.begin(), blue.end());
    Id pane = layer("Pane and backing", red);
    Id middle = layer("Middle", triangle(0, { 0, 1, 0 }, .5f));
    world.at(middle).transform.position.z = -1;
    Id invisible = layer("Invisible", triangle(1, { 1, 1, 1 }, 0));

    View view;
    view.eye = { 0, 0, 4 };
    Frame frame = extract(world, view);
    for (int size : { 101, 151 }) {
        int c = size / 2;
        renderer.render(frame, size, size);
        glm::u8vec4 pixel = renderer.pixel(c, c);
        EXPECT_NEAR(pixel.r, 128, 1);
        EXPECT_NEAR(pixel.g, 64, 1);
        EXPECT_NEAR(pixel.b, 64, 1);
        EXPECT_EQ(pixel.a, 255);
        EXPECT_LT(renderer.pixel(c - 6, c).r, renderer.pixel(c + 6, c).r);
        EXPECT_EQ(renderer.pick(c, c), pane);
        std::swap(frame.draws[0], frame.draws[1]);
    }
    frame.view.eye.z = -4;
    renderer.render(frame, 101, 101);
    EXPECT_EQ(renderer.pixel(50, 50), glm::u8vec4(0, 0, 255, 255));
    EXPECT_EQ(renderer.pick(50, 50), pane);
    world.erase(pane);
    world.erase(middle);
    renderer.render(extract(world, view), 101, 101);
    EXPECT_EQ(renderer.pick(50, 50), 0u);
    glm::u8vec4 background = renderer.pixel(50, 50);
    world.erase(invisible);
    renderer.render(extract(world, view), 101, 101);
    EXPECT_EQ(renderer.pixel(50, 50), background);
    EXPECT_EQ(glGetError(), GL_NO_ERROR);
}

/// @brief Check double-sided glass lighting.
/// @details Samples the reflected sky from both sides of a translucent pane.
TEST(Raster, LitPaneReflectsTheSkyFromBothSides)
{
    Desktop desktop("Glass test", true);
    Renderer renderer;
    Registry registry;
    auto mesh = std::make_shared<std::vector<Vertex>>(*registry.mesh("Plane"));
    for (Vertex& v : *mesh)
        v.opacity = .4f;
    registry.addMesh("Glass", mesh);
    World world;
    Id pane = world.create("Glass");
    world.at(pane).surface = registry.surface("Glass");
    world.at(pane).surface->color = glm::vec3(.1f);
    world.at(pane).transform.rotation.x = 90;
    for (float side : { -1.f, 1.f }) {
        auto sample = [&](float height) {
            View view;
            view.eye = { 0, height, side * 2 };
            // Subtract the background contribution at this camera angle.
            renderer.render(extract(World(), view), 101, 101);
            glm::u8vec4 background = renderer.pixel(50, 50);
            renderer.render(extract(world, view), 101, 101);
            EXPECT_EQ(renderer.pick(50, 50), pane);
            return renderer.pixel(50, 50).b - .6f * background.b;
        };
        float sky = sample(-1);
        float ground = sample(1);
        EXPECT_GT(sky, ground + 5);
    }
}

/// @brief Exercise linked Move and Spin callbacks.
/// @details Advances one second and checks displacement in metres and rotation in degrees.
TEST(Modules, LinkedProjectModuleCanMoveAndSpin)
{
    Registry registry;
    registerProject(registry);
    World world;
    Id id = world.create("actor");
    world.at(id).scripts = { registry.script("Spin"), registry.script("Move") };
    Simulation simulation;
    simulation.play(world, registry);
    for (int i = 0; i < 60; ++i)
        simulation.advance(1. / 60, { 1, 0, 0 });
    EXPECT_NEAR(simulation.world().at(id).transform.rotation.y, 60, .0001);
    EXPECT_NEAR(simulation.world().at(id).transform.position.x, 3, .0001);
}

/// @brief Check the Bob behaviour’s local units.
/// @details Samples the first peak of a half-hertz oscillation from an elevated origin.
TEST(Modules, BobUsesLocalMetresAndCyclesPerSecond)
{
    Registry registry;
    registerProject(registry);
    World world;
    Id id = world.create("probe");
    world.at(id).transform.position.y = 4;
    world.at(id).scripts.push_back({ "Bob", { { "Height", 2 }, { "Frequency", .5f } } });
    Simulation simulation;
    simulation.play(world, registry);
    // Tick zero samples the starting height. The first peak follows half a second later.
    for (int i = 0; i <= 30; ++i)
        simulation.advance(1. / 60, { });
    EXPECT_NEAR(simulation.world().at(id).transform.position.y, 6, .0001);
}

/// @brief Check movement under nested scale.
/// @details Verifies that transformed parents preserve the requested world-space speed.
TEST(Modules, MoveKeepsItsWorldSpeedAcrossNestedScales)
{
    Registry registry;
    registerProject(registry);
    World world;
    Id parent = 0;
    for (int level = 0; level < 4; ++level) {
        Id id = world.create("scaled");
        world.at(id).transform.scale = glm::vec3(.0001f);
        ASSERT_TRUE(world.reparent(id, parent));
        parent = id;
    }
    Id child = world.create("moving");
    ASSERT_TRUE(world.reparent(child, parent));
    world.at(child).scripts.push_back(registry.script("Move"));
    Simulation simulation;
    simulation.play(world, registry);
    simulation.advance(1. / 60, { 1, 0, 0 });
    EXPECT_NEAR(simulation.world().matrix(child)[3].x, .05f, .00001);
}

/// @brief Check point-light contribution.
/// @details Compares a rendered material before and after adding a light.
TEST(Raster, AdditionalPointLightChangesTheVisibleMaterial)
{
    Desktop desktop("Lighting test", true);
    Renderer renderer;
    Registry registry;
    World world;
    Id id = world.create("box");
    world.at(id).surface = registry.surface("Cube");
    View view;
    view.eye = { 0, 0, 4 };
    renderer.render(extract(world, view), 100, 100);
    glm::u8vec4 before = renderer.pixel(50, 50);
    Id light = world.create("lamp");
    world.at(light).light = Light { { 1, 0, 0 }, 10 };
    world.at(light).transform.position.z = 2;
    renderer.render(extract(world, view), 100, 100);
    glm::u8vec4 after = renderer.pixel(50, 50);
    EXPECT_GT(after.r, before.r);
    EXPECT_EQ(after.b, before.b);
    EXPECT_EQ(renderer.pick(50, 50), id);
    EXPECT_THROW(renderer.render({ }, 0, 10), std::invalid_argument);
}

/// @brief Check interpolation and lighting bypass.
/// @details Samples registered vertex colours and compares the unlit response under different lights.
TEST(Raster, RegisteredTintsInterpolateAndUnlitIgnoresLight)
{
    Desktop desktop("Tint test", true);
    Renderer renderer;
    Registry registry;
    auto mesh = std::make_shared<std::vector<Vertex>>(*registry.mesh("Cube"));
    for (Vertex& v : *mesh) {
        v.tint = v.position.x < 0 ? glm::vec3(1, 0, 0) : glm::vec3(0, 0, 1);
        v.unlit = 1;
    }
    registry.addMesh("Two tone", mesh);
    World world;
    Id id = world.create("tinted");
    Entity& box = world.at(id);
    box.surface = registry.surface("Two tone");
    box.surface->color = { 1, 1, .5f };
    View view;
    view.eye = { 0, 0, 2 };
    renderer.render(extract(world, view), 101, 101);
    glm::u8vec4 middle = renderer.pixel(50, 50);
    EXPECT_NEAR(middle.r, 128, 1);
    EXPECT_EQ(middle.g, 0);
    EXPECT_NEAR(middle.b, 64, 1);
    EXPECT_GT(renderer.pixel(30, 50).r, renderer.pixel(70, 50).r);
    Id lamp = world.create("lamp");
    world.at(lamp).light = Light { };
    world.at(lamp).transform.position.z = 1;
    renderer.render(extract(world, view), 101, 101);
    EXPECT_EQ(renderer.pixel(50, 50), middle);
}

/// @brief Exercise automatic mouse capture.
/// @details Sends motion without a button and checks release on pause, focus loss and stop.
TEST(MouseLook, CapturesMotionWithoutButtonsAndReleasesOnPauseStopAndFocusLoss)
{
    Desktop desktop("Mouse look", true);
    Registry registry;
    registry.addBehaviour("Look", { }, [](Entity& e, const Parameters&, const Step& tick) {
        e.transform.rotation.y -= tick.controls.look.x;
        e.transform.rotation.x += tick.controls.look.y; }, MouseMode::Relative);
    World world;
    Id id = world.create("walker");
    world.at(id).camera = Lens { };
    world.at(id).scripts.push_back(registry.script("Look"));
    Simulation session;
    auto sample = [&] { return desktop.controls(Step::seconds, registry, session); };
    auto focus = [&](bool focused) {
        SDL_Event event { };
        event.type = SDL_WINDOWEVENT;
        event.window.event = focused ? SDL_WINDOWEVENT_FOCUS_GAINED : SDL_WINDOWEVENT_FOCUS_LOST;
        desktop.handleEvent(event);
    };
    auto move = [&] {
        SDL_Event event { };
        event.type = SDL_MOUSEMOTION;
        event.motion.xrel = 25;
        event.motion.yrel = -50;
        desktop.handleEvent(event);
    };

    focus(true);
    move();
    EXPECT_EQ(sample().look, glm::vec2(0));
    EXPECT_FALSE(desktop.mouseLook());
    session.play(world, registry);
    EXPECT_EQ(sample().look, glm::vec2(0));
    EXPECT_TRUE(desktop.mouseLook());
    EXPECT_TRUE(SDL_GetRelativeMouseMode());
    move();
    move();
    session.advance(Step::seconds, { }, sample());
    EXPECT_EQ(session.world().at(id).transform.rotation, glm::vec3(16, -8, 0));
    EXPECT_EQ(sample().look, glm::vec2(0));

    move();
    session.pause(true);
    EXPECT_EQ(sample().look, glm::vec2(0));
    EXPECT_FALSE(desktop.mouseLook());
    EXPECT_FALSE(SDL_GetRelativeMouseMode());
    move();
    session.pause(false);
    EXPECT_EQ(sample().look, glm::vec2(0));
    EXPECT_TRUE(desktop.mouseLook());
    move();
    focus(false);
    EXPECT_EQ(sample().look, glm::vec2(0));
    EXPECT_FALSE(desktop.mouseLook());
    move();
    focus(true);
    EXPECT_EQ(sample().look, glm::vec2(0));
    EXPECT_TRUE(desktop.mouseLook());
    session.stop();
    sample();
    EXPECT_FALSE(desktop.mouseLook());
    EXPECT_FALSE(SDL_GetRelativeMouseMode());
}

/// @brief Check camera priority for mouse look.
/// @details Changes camera visibility and ancestry to exercise the first visible camera rule.
TEST(MouseLook, OnlyTheFirstVisibleCameraMayRequestCapture)
{
    Registry registry;
    registry.addBehaviour("Look", { }, [](Entity&, const Parameters&, const Step&) { }, MouseMode::Relative);
    World world;
    Id free = world.create("free camera");
    world.at(free).camera = Lens { };
    Id walker = world.create("walker");
    world.at(walker).scripts.push_back(registry.script("Look"));
    EXPECT_FALSE(registry.wantsMouseLook(world));
    world.at(walker).camera = Lens { };
    EXPECT_FALSE(registry.wantsMouseLook(world));
    world.at(free).enabled = false;
    EXPECT_TRUE(registry.wantsMouseLook(world));
    ASSERT_TRUE(world.reparent(walker, free));
    EXPECT_FALSE(registry.wantsMouseLook(world));
}
