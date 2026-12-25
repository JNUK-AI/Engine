#include "FrameProbe.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <gtest/gtest.h>
#include <limits>
#include <orion/Desktop.h>
#include <orion/Navigation.h>
#include <orion/Renderer.h>
#include <orion/Simulation.h>
#include <orion/UtilityView.h>

/// @file
/// @brief Checks ambient occlusion, linked modules, point shadows and mouse look.

namespace orion::Tests {

/// @brief Isolate ambient contact shading from directional shadowing.
/// @details A wall on the side opposite the sun can block sky fill but cannot cast onto the probe.
/// Check the flat floor, a red point light, unlit paint and picking across target sizes.
TEST(Raster, AmbientOcclusionIsLocalAndOnlyAttenuatesFill)
{
    Desktop desktop("Ambient test", true);
    Renderer renderer;
    Registry registry;
    World world;
    Id floor                          = world.create("Floor");
    world.at(floor).surface           = registry.surface("Plane");
    world.at(floor).surface->color    = glm::vec3(.65f);
    world.at(floor).transform.scale   = { 12, 1, 12 };
    Id wall                           = world.create("Bulkhead");
    world.at(wall).surface            = registry.surface("Cube");
    world.at(wall).transform.position = { -.29f, .4f, 0 };
    world.at(wall).transform.scale    = { .46f, .8f, 4 };
    Id lamp                           = world.create("Lamp");
    world.at(lamp).light              = Light { { 1, 0, 0 }, 25 };
    world.at(lamp).transform.position = { 0, 1, 0 };
    View view;
    view.eye = { 0, 3, 0 };
    view.up  = { 0, 0, -1 };
    for (int size : { 151, 256 }) {
        int c                  = size / 2;
        world.at(wall).enabled = false;
        renderer.render(extract(world, view), size, size);
        glm::u8vec4 open       = renderer.pixel(c, c);
        glm::u8vec4 distant    = renderer.pixel(size - 4, c);
        world.at(wall).enabled = true;
        renderer.render(extract(world, view), size, size);
        glm::u8vec4 contact = renderer.pixel(c, c);
        EXPECT_GT(open.g, contact.g + 4);
        EXPECT_NEAR(open.r, contact.r, 1);
        EXPECT_EQ(renderer.pixel(size - 4, c), distant);
        EXPECT_EQ(renderer.pick(c, c), floor);
    }
    auto vertices = std::make_shared<std::vector<Vertex>>(*registry.mesh("Plane"));
    for (Vertex& v : *vertices)
        v.unlit = 1;
    world.at(floor).surface->mesh = vertices;
    renderer.render(extract(world, view), 151, 151);
    EXPECT_NEAR(renderer.pixel(75, 75).g, .65f * 255, 1);
    EXPECT_EQ(glGetError(), GL_NO_ERROR);
}

/// @brief Exercise linked Move and Spin callbacks.
/// @details Advances one second and checks displacement in metres and rotation in degrees.
TEST(Modules, LinkedProjectModuleCanMoveAndSpin)
{
    Registry registry;
    registerProject(registry);
    World world;
    Id id                = world.create("actor");
    world.at(id).scripts = { registry.script("Spin"), registry.script("Move") };
    Simulation simulation;
    simulation.play(world, registry);
    for (int i = 0; i < 60; ++i)
        simulation.advance(1. / 60, { 1, 0, 0 });
    EXPECT_NEAR(simulation.world().at(id).transform.rotation.y, 60, 0.0001);
    EXPECT_NEAR(simulation.world().at(id).transform.position.x, 3, 0.0001);
}

/// @brief Check the Bob behaviour’s local units.
/// @details Samples the first peak of a half-hertz oscillation from an elevated origin.
TEST(Modules, BobUsesLocalMetresAndCyclesPerSecond)
{
    Registry registry;
    registerProject(registry);
    World world;
    Id id                             = world.create("probe");
    world.at(id).transform.position.y = 4;
    world.at(id).scripts.push_back({ "Bob", { { "Height", 2 }, { "Frequency", .5f } } });
    Simulation simulation;
    simulation.play(world, registry);
    // Tick zero samples the starting height. The first peak follows half a second later.
    for (int i = 0; i <= 30; ++i)
        simulation.advance(1. / 60, { });
    EXPECT_NEAR(simulation.world().at(id).transform.position.y, 6, 0.0001);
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
        Id id                        = world.create("scaled");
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
    EXPECT_NEAR(simulation.world().matrix(child)[3].x, 0.05f, 0.00001);
}

/// @brief Check omnidirectional shadows using a blocker behind the camera.
/// @details Probe asymmetric directions on all six faces and along cube seams. Compare the
/// shadow to switching off the lamp, then remove the blocker to check for self-shadowing.
TEST(Raster, PointShadowsCoverAllDirections)
{
    Desktop desktop("Lamp directions", true);
    Renderer renderer;
    Registry registry;
    Frame frame;
    frame.draws.push_back({ 1, glm::mat4(1), registry.surface("Plane") });
    frame.draws[0].surface.color = glm::vec3(.45f);
    frame.draws.push_back({ 2, glm::mat4(1), registry.surface("Cube") });
    for (glm::vec3 direction :
        { glm::vec3(1, .3f, -.45f), glm::vec3(-1, -.4f, .24f), glm::vec3(.4f, 1, .2f), glm::vec3(.35f, -1, -.2f),
            glm::vec3(-.5f, .23f, 1), glm::vec3(.22f, .42f, -1), glm::vec3(1, 1, .2f), glm::vec3(-1, 1, -1) }) {
        SCOPED_TRACE(testing::Message() << direction.x << ", " << direction.y << ", " << direction.z);
        glm::vec3 n          = glm::normalize(direction);
        glm::vec3 side       = glm::normalize(glm::cross(n, glm::vec3(0, 0, 1)));
        glm::vec3 up         = glm::cross(side, n);
        frame.view           = { n, glm::vec3(0), up };
        frame.draws[0].model = glm::mat4(glm::vec4(side, 0), glm::vec4(n, 0), glm::vec4(up, 0), glm::vec4(0, 0, 0, 1));

        frame.draws[1].model[3] = glm::vec4(n * 2.5f, 1);
        auto sample             = [&] {
            renderer.render(frame, 65, 65);
            EXPECT_EQ(renderer.pick(32, 32), 1u);
            return renderer.pixel(32, 32).r;
        };
        frame.lights.clear();
        int off = sample();
        frame.lights.push_back({ n * 5.f, { { 1, 0, 0 }, 80 } });
        EXPECT_NEAR(sample(), off, 1);
        // Cross the lamp to vacate the original face or seam completely.
        frame.draws[1].model[3] = glm::vec4(n * 7.5f, 1);
        EXPECT_GT(sample(), off + 30);
        frame.draws[1].model[3] = glm::vec4(n * 2.5f, 1);
        EXPECT_NEAR(sample(), off, 1);
        frame.draws[1].model[3] += glm::vec4(side * 3.f, 0);
        EXPECT_GT(sample(), off + 30);
    }
    EXPECT_EQ(glGetError(), GL_NO_ERROR);
}

/// @brief Verify independent visibility for eight point lights.
/// @details Move a lamp and an occluder separately, restore an inactive slot after the geometry
/// changes, and replace solid geometry with glass and unlit faces.
TEST(Raster, PointShadowsTrackLightsAndSolidGeometry)
{
    Desktop desktop("Interior lighting", true);
    Renderer renderer;
    Registry registry;
    Frame frame;
    frame.view.eye = { 0, .8f, 1.3f };
    frame.draws.push_back({ 1, glm::mat4(1), registry.surface("Plane") });
    frame.draws[0].surface.color = glm::vec3(.48f);
    frame.lights.push_back({ { -2, 3, 0 }, { { 1, 0, 0 }, 45 } });
    for (int i = 0; i < 6; ++i)
        frame.lights.push_back({ { 0, 2, -2 }, { { 0, 1, 0 }, 2 } });
    PointLight blue { { 2, 3, 0 }, { { 0, 0, 1 }, 45 } };
    frame.lights.push_back(blue);
    auto sample = [&] {
        renderer.render(frame, 101, 101);
        EXPECT_EQ(renderer.pick(50, 50), 1u);
        return renderer.pixel(50, 50);
    };
    glm::u8vec4 clear = sample();
    // Keep the blocker clear of the independent sunlight ray.
    frame.draws.push_back({ 2, glm::mat4(.5f), registry.surface("Cube") });
    frame.draws.back().model[3] = { -1, 1.5f, 0, 1 };
    glm::u8vec4 left            = sample();
    EXPECT_GT(clear.r, left.r + 35);
    EXPECT_EQ(left.g, clear.g);
    EXPECT_EQ(left.b, clear.b);
    frame.lights.front().position.x = 2;
    EXPECT_EQ(sample(), clear);
    frame.lights.front().position.x = -2;
    EXPECT_EQ(sample(), left);
    frame.lights.pop_back();
    frame.draws.back().model[3].x = 1;
    glm::u8vec4 blueOff           = sample();
    frame.lights.push_back(blue);
    EXPECT_EQ(sample(), blueOff);
    EXPECT_GT(clear.b, blueOff.b + 35);
    for (bool unlit : { false, true }) {
        auto vertices = std::make_shared<std::vector<Vertex>>(*registry.mesh("Cube"));
        for (Vertex& v : *vertices) {
            v.opacity = unlit ? 1.f : .35f;
            v.unlit   = unlit ? 1.f : 0.f;
        }
        frame.draws.back().surface.mesh = vertices;
        EXPECT_EQ(sample(), clear);
    }
    EXPECT_EQ(glGetError(), GL_NO_ERROR);
}

/// @brief Check point-light contribution.
/// @details Compares a rendered material before and after adding a light.
TEST(Raster, AdditionalPointLightChangesTheVisibleMaterial)
{
    Desktop desktop("Lighting test", true);
    Renderer renderer;
    Registry registry;
    World world;
    Id id                = world.create("box");
    world.at(id).surface = registry.surface("Cube");
    View view;
    view.eye = { 0, 0, 4 };
    renderer.render(extract(world, view), 100, 100);
    glm::u8vec4 before                   = renderer.pixel(50, 50);
    Id light                             = world.create("lamp");
    world.at(light).light                = Light { { 1, 0, 0 }, 10 };
    world.at(light).transform.position.z = 2;
    renderer.render(extract(world, view), 100, 100);
    glm::u8vec4 after = renderer.pixel(50, 50);
    EXPECT_GT(after.r, before.r);
    EXPECT_EQ(after.b, before.b);
    EXPECT_EQ(renderer.pick(50, 50), id);
    EXPECT_THROW(renderer.render({ }, 0, 10), std::invalid_argument);
}

/// @brief Check the same pixels across a streamed surface replacement.
/// @details Every pixel stays pickable as a dark material gives way to a bright one.
TEST(Raster, SurfaceReplacement)
{
    Desktop desktop("Surface replacement", true);
    Renderer renderer;
    Registry registry;
    World world;
    Id id               = world.create("Tile");
    Entity& tile        = world.at(id);
    tile.surface        = registry.surface("Cube");
    tile.surface->color = { 0, 0, 0 };
    Surface next        = *tile.surface;
    next.color          = { 1, 1, 1 };
    tile.replaceSurface(next, 1);
    View view;
    view.eye = { 0, 0, 2 };
    for (int stage = 0; stage <= 4; ++stage) {
        renderer.render(extract(world, view), 65, 65);
        int bright = 0;
        for (int y = 24; y < 40; ++y)
            for (int x = 24; x < 40; ++x) {
                ASSERT_EQ(renderer.pick(x, y), id);
                bright += renderer.pixel(x, y).r > 100;
            }
        EXPECT_NEAR(bright, stage * 64, 12);
        tile.advanceSurface(.25f);
    }
}

/// @brief Compare a retroreflector with diffuse paint.
/// @details Move a point source away from the eye while holding the camera fixed.
TEST(Raster, Retroreflection)
{
    Desktop desktop("Retroreflection", true);
    Renderer renderer;
    Registry registry;
    auto mesh = std::make_shared<std::vector<Vertex>>(*registry.mesh("Cube"));
    for (Vertex& vertex : *mesh)
        vertex.retroreflection = 1;
    registry.addMesh("Reflector", mesh);
    World world;
    Id box  = world.create("target");
    Id lamp = world.create("lamp");
    View view;
    view.eye    = { 0, 0, 4 };
    auto sample = [&](const char* name, float offset) {
        world.at(box).surface             = registry.surface(name);
        world.at(box).surface->color      = glm::vec3(.35f);
        world.at(lamp).transform.position = { offset, 0, 3 };
        renderer.render(extract(world, view), 101, 101);
        return int(renderer.pixel(50, 50).r);
    };
    EXPECT_EQ(sample("Cube", 0), sample("Reflector", 0));
    world.at(lamp).light = Light { { 1, 1, 1 }, 2 };
    EXPECT_GT(sample("Reflector", 0), sample("Cube", 0) + 25);
    EXPECT_NEAR(sample("Reflector", 3), sample("Cube", 3), 1);
    world.at(lamp).light->halfAngle     = 20;
    int inside                          = sample("Reflector", 0);
    world.at(lamp).transform.rotation.y = 90;
    EXPECT_LT(sample("Reflector", 0), inside - 25);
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
        v.tint  = v.position.x < 0 ? glm::vec3(1, 0, 0) : glm::vec3(0, 0, 1);
        v.unlit = 1;
    }
    registry.addMesh("Two tone", mesh);
    World world;
    Id id              = world.create("tinted");
    Entity& box        = world.at(id);
    box.surface        = registry.surface("Two tone");
    box.surface->color = { 1, 1, .5f };
    View view;
    view.eye = { 0, 0, 2 };
    renderer.render(extract(world, view), 101, 101);
    glm::u8vec4 middle = renderer.pixel(50, 50);
    EXPECT_NEAR(middle.r, 128, 1);
    EXPECT_EQ(middle.g, 0);
    EXPECT_NEAR(middle.b, 64, 1);
    EXPECT_GT(renderer.pixel(30, 50).r, renderer.pixel(70, 50).r);
    Id lamp                             = world.create("lamp");
    world.at(lamp).light                = Light { };
    world.at(lamp).transform.position.z = 1;
    renderer.render(extract(world, view), 101, 101);
    EXPECT_EQ(renderer.pixel(50, 50), middle);
}

/// @brief Check mouse release.
/// @details Verify pause, focus loss and stop release relative motion.
/// @param session Updated session.
/// @tparam SampleFn Callable for sample.
/// @param sample Input sample.
/// @param desktop Updated desktop.
/// @tparam MoveFn Callable for move.
/// @param move Input move.
/// @tparam FocusFn Callable for focus.
/// @param focus Input focus.
template <typename SampleFn, typename MoveFn, typename FocusFn>
static void checkMouseRelease(
    Simulation& session, const SampleFn& sample, Desktop& desktop, const MoveFn& move, const FocusFn& focus)
{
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

/// @brief Exercise automatic mouse capture.
/// @details Sends motion without a button and checks release on pause, focus loss and stop.
TEST(MouseLook, CapturesMotionWithoutButtonsAndReleasesOnPauseStopAndFocusLoss)
{
    Desktop desktop("Mouse look", true);
    Registry registry;
    registry.addBehaviour(
        "Look", { },
        [](Entity& e, const Parameters&, const Step& tick) {
            e.transform.rotation.y -= tick.controls.look.x;
            e.transform.rotation.x += tick.controls.look.y;
        },
        MouseMode::Relative);
    World world;
    Id id               = world.create("walker");
    world.at(id).camera = Lens { };
    world.at(id).scripts.push_back(registry.script("Look"));
    Simulation session;
    auto sample = [&] { return desktop.controls(Step::seconds, registry, session); };
    auto focus  = [&](bool focused) {
        SDL_Event event { };
        event.type         = SDL_WINDOWEVENT;
        event.window.event = focused ? SDL_WINDOWEVENT_FOCUS_GAINED : SDL_WINDOWEVENT_FOCUS_LOST;
        desktop.handleEvent(event);
    };
    auto move = [&] {
        SDL_Event event { };
        event.type        = SDL_MOUSEMOTION;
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
    checkMouseRelease(session, sample, desktop, move, focus);
}

/// @brief Check camera priority for mouse look.
/// @details Changes camera visibility and ancestry to exercise the first visible camera rule.
TEST(MouseLook, OnlyTheFirstVisibleCameraMayRequestCapture)
{
    Registry registry;
    registry.addBehaviour("Look", { }, [](Entity&, const Parameters&, const Step&) { }, MouseMode::Relative);
    World world;
    const Id freeCamera         = world.create("free camera");
    world.at(freeCamera).camera = Lens { };
    Id walker                   = world.create("walker");
    world.at(walker).scripts.push_back(registry.script("Look"));
    EXPECT_FALSE(registry.wantsMouseLook(world));
    world.at(walker).camera = Lens { };
    EXPECT_FALSE(registry.wantsMouseLook(world));
    world.at(freeCamera).enabled = false;
    EXPECT_TRUE(registry.wantsMouseLook(world));
    ASSERT_TRUE(world.reparent(walker, freeCamera));
    EXPECT_FALSE(registry.wantsMouseLook(world));
}

/// @brief Check wave displacement against the picking buffer.
/// @details Shift a translucent plane above a horizontal sightline while preserving opaque geometry.
TEST(Raster, WaveDisplacement)
{
    Desktop desktop("Waves", true);
    Renderer renderer;
    Registry registry;
    Surface surface = registry.surface("Plane");
    auto mesh       = std::make_shared<std::vector<Vertex>>(*surface.mesh);
    for (Vertex& vertex : *mesh)
        vertex.opacity = .7f;
    surface.mesh = mesh;
    Frame frame { { { 0, .25f, 1 }, { 0, 0, 0 } }, { { 7, glm::mat4(1), surface } }, { } };
    renderer.render(frame, 65, 65);
    EXPECT_EQ(renderer.pick(32, 32), 7u);
    frame.draws.front().surface.amplitudes.x = .5f;
    frame.draws.front().surface.swell.z      = 1.57f;
    renderer.render(frame, 65, 65);
    EXPECT_EQ(renderer.pick(32, 32), 0u);
    frame.draws.front().surface = registry.surface("Plane");
    renderer.render(frame, 65, 65);
    EXPECT_EQ(renderer.pick(32, 32), 7u);
}

/// @brief Check gain smoothing and selective muffling on real callback samples.
/// @details Feed constant and alternating samples through the same player, changing
/// controls between blocks. Check that attenuation does not reset loop phase.
TEST(Standalone, AmbientMixTransitions)
{
    AmbientPlayer player;
    std::vector<float> loop { .5f, -.5f };
    std::vector<float> output(24001);
    player.render(loop, { }, output);
    EXPECT_NEAR(output.back(), .5f, .001f);
    player.render(loop, { .1f, 1 }, output);
    EXPECT_NEAR(output.front(), -.5f, .001f);
    EXPECT_NEAR(output.back(), -.05f, .001f);
    player.render(loop, { .1f, 0 }, output);
    EXPECT_LT(std::abs(output.back()), .003f);
    loop[1] = .5f;
    player.render(loop, { .1f, 0 }, output);
    EXPECT_NEAR(output.back(), .05f, .001f);
}

/// @brief Mix independent sources and keep the global loop running.
/// @details Hide a parent between odd-length blocks and check phase,
/// saturation and the remaining active voice.
TEST(Standalone, LayeredAmbience)
{
    World world;
    Id root  = world.create("Parent");
    Id child = world.create("Source");
    world.reparent(child, root);
    world.ambience           = std::make_shared<const std::vector<float>>(std::initializer_list<float> { .5f, -.5f });
    world.at(child).ambience = AmbientLayer { std::make_shared<const std::vector<float>>(3, .8f), { .5f, 1 } };
    AmbientMixer mixer;
    std::vector<float> block(24001);
    mixer.sync(&world);
    mixer.render(block);
    EXPECT_NEAR(block.back(), .9f, .001f);
    EXPECT_NEAR(block[23999], -.1f, .001f);
    world.at(root).enabled = false;
    mixer.sync(&world);
    mixer.render(block);
    EXPECT_NEAR(block.front(), -.5f, .001f);
    world.at(root).enabled             = true;
    world.at(child).ambience->mix.gain = 1;
    mixer.sync(&world);
    mixer.render(block);
    EXPECT_FLOAT_EQ(block.back(), 1);
    world.ambience.reset();
    mixer.sync(&world);
    mixer.render(block);
    EXPECT_NEAR(block.front(), .8f, .001f);
    mixer.sync(nullptr);
    mixer.render(block);
    EXPECT_EQ(block.back(), 0);
}

}
