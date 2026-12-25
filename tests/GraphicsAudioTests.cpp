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
/// @brief Checks audio buffers, cues, playback and interior lighting.

namespace orion::Tests {

/// @brief Compare native device bytes with float output across block boundaries.
/// @details A malformed buffer must be silenced without consuming the pending cue.
/// Offset the valid output by a byte and guard both ends against stray writes.
TEST(Standalone, DeviceBufferAlignmentAndRecovery)
{
    World world;
    constexpr size_t count = 2051;
    auto samples           = std::make_shared<const std::vector<float>>(count - 2, .25f);
    world.sounds           = { { 0, samples } };
    AmbientMixer mixer;
    ASSERT_TRUE(mixer.sync(&world));
    std::array<Uint8, sizeof(float) + 1> invalid;
    invalid.fill(0xff);
    mixer.renderDevice(invalid);
    EXPECT_TRUE(std::ranges::all_of(invalid, [](Uint8 value) { return value == 0; }));

    std::vector<Uint8> bytes(count * sizeof(float) + 2, 0xff);
    mixer.renderDevice(std::span<Uint8>(bytes).subspan(1, count * sizeof(float)));
    EXPECT_EQ(bytes.front(), 0xff);
    EXPECT_EQ(bytes.back(), 0xff);
    std::vector<float> decoded(count);
    std::memcpy(decoded.data(), bytes.data() + 1, count * sizeof(float));
    std::vector<float> expected(*samples);
    expected.resize(count);
    EXPECT_EQ(decoded, expected);
    EXPECT_FALSE(mixer.sync(&world));
}

/// @brief Play batched impacts once and allow tails to overlap.
/// @details One tick is 800 samples. Repeated sync must not retrigger a
/// recording, and stop must discard all pending audio.
TEST(Standalone, SoundCues)
{
    World world;
    auto sample  = std::make_shared<const std::vector<float>>(1000, .25f);
    world.sounds = { { 1, sample }, { 1 + Step::seconds, sample } };
    AmbientMixer mixer;
    ASSERT_TRUE(mixer.sync(&world));
    std::vector<float> block(900);
    mixer.render(block);
    EXPECT_EQ(block[799], .25f);
    EXPECT_EQ(block[800], .5f);
    mixer.sync(&world);
    mixer.render(block);
    EXPECT_EQ(block[99], .5f);
    EXPECT_EQ(block[100], .25f);
    EXPECT_FALSE(mixer.sync(&world));
    mixer.render(block);
    EXPECT_EQ(block.back(), 0);
    world.sounds = { { 2, sample } };
    ASSERT_TRUE(mixer.sync(&world));
    EXPECT_FALSE(mixer.sync(nullptr));
    mixer.render(block);
    EXPECT_EQ(block.front(), 0);
}

/// @brief Check variable motor pitch and distance-scaled impacts.
/// @details Count rising edges after the half-speed transition settles and
/// measure simultaneous samples with independent cue gains.
TEST(Standalone, DrivePlayback)
{
    AmbientPlayer player;
    std::vector<float> loop { -.5f, -.5f, .5f, .5f };
    std::vector<float> block(48000);
    player.render(loop, { 1, 1, .5f }, block);
    int crossings = 0;
    for (size_t i = 24000; i < block.size(); ++i)
        crossings += (block[i - 1] < 0) && (block[i] >= 0);
    EXPECT_NEAR(crossings, 3000, 2);
    World world;
    auto impact  = std::make_shared<const std::vector<float>>(1, .5f);
    world.sounds = { { 0, impact, .1f }, { 0, impact, .5f } };
    AmbientMixer mixer;
    ASSERT_TRUE(mixer.sync(&world));
    mixer.render(block);
    EXPECT_FLOAT_EQ(block[0], .3f);
    EXPECT_EQ(block[1], 0);
}

/// @brief Check ambient playback without speakers.
/// @details The dummy backend starts on demand and pauses with Play.
TEST(Standalone, AmbientLoop)
{
    ASSERT_EQ(SDL_setenv("SDL_AUDIODRIVER", "dummy", 1), 0);
    Desktop desktop("Sound", true);
    Registry registry;
    World world;
    Simulation session;
    world.ambience = std::make_shared<const std::vector<float>>(4096, .01f);
    session.play(world, registry);
    desktop.controls(0, registry, session);
    EXPECT_TRUE(desktop.playingAmbience());
    session.pause(true);
    desktop.controls(0, registry, session);
    EXPECT_FALSE(desktop.playingAmbience());
    session.pause(false);
    desktop.controls(0, registry, session);
    EXPECT_TRUE(desktop.playingAmbience());
    session.stop();
    desktop.controls(0, registry, session);
    EXPECT_FALSE(desktop.playingAmbience());
}

/// @brief Keep held movement keys out of the text input method.
/// @details Check the desktop immediately after startup, before the player polls keyboard input.
TEST(Standalone, MovementDoesNotStartTextEntry)
{
    Desktop desktop("Keyboard movement", true);
    EXPECT_FALSE(SDL_IsTextInputActive());
}

/// @brief Check aperture response.
/// @details Compare partial and full illumination with the closed reference.
/// @param renderer Renderer for the active graphics context.
/// @param frame Frame for the current operation.
/// @param reference Input reference.
static void checkApertureResponse(Renderer& renderer, Frame& frame, const glm::u8vec4& reference)
{
    int dark          = renderer.pixel(32, 32).b;
    frame.apertures.y = .5f;
    renderer.render(frame, 65, 65);
    int halfway = renderer.pixel(32, 32).b;
    EXPECT_GT(halfway, dark);
    frame.apertures.y = 1;
    renderer.render(frame, 65, 65);
    EXPECT_GT(renderer.pixel(32, 32).b, halfway);
    frame.apertures.y = 0;
    renderer.render(frame, 65, 65);
    EXPECT_EQ(renderer.pixel(32, 32).b, dark);
    frame.draws.front().model[3].z = -4;
    renderer.render(frame, 65, 65);
    EXPECT_EQ(renderer.pixel(32, 32), reference);
}

/// @brief Check projected daylight.
/// @details Separate mirrored daylight transfer from diffuse and haze contributions.
/// @param maps Surface texture and lighting data.
/// @param frame Frame for the current operation.
/// @param renderer Renderer for the active graphics context.
static void checkProjectedDaylight(const std::shared_ptr<DetailMaps>& maps, Frame& frame, Renderer& renderer)
{
    // With only +Z illuminated a front-facing mirror can receive the
    // transfer through box projection, but neither diffuse nor haze can.
    auto mirror = std::make_shared<DetailMaps>(*maps);
    mirror->interiors[0].daylight.assign(6, glm::vec3(0));
    mirror->interiors[0].daylight[5].x = 1;
    Draw& draw                         = frame.draws.front();
    draw.model                         = glm::mat4(1);
    draw.surface.details               = mirror;
    draw.surface.metallic              = 1;
    draw.surface.roughness             = .05f;
    frame.apertures.x                  = 1;
    renderer.render(frame, 65, 65);
    EXPECT_GT(renderer.pixel(32, 32).b, 100);
    // A black metal receiver contributes no energy at normal incidence.
    // Opening the second channel can now only brighten the intervening air.
    draw.surface.color   = glm::vec3(0);
    draw.surface.details = maps;
    frame.apertures      = { 0, 1, 0 };
    renderer.render(frame, 65, 65);
    int clear                     = renderer.pixel(32, 32).b;
    auto haze                     = std::make_shared<DetailMaps>(*maps);
    haze->interiors[0].extinction = .1f;
    draw.surface.details          = haze;
    renderer.render(frame, 65, 65);
    EXPECT_GT(renderer.pixel(32, 32).b, clear + 30);
    frame.apertures = { };
    renderer.render(frame, 65, 65);
    EXPECT_EQ(renderer.pixel(32, 32).b, clear);
    EXPECT_EQ(renderer.pick(32, 32), 7u);
}

/// @brief Bound baked illumination to its registered volume.
/// @details Compare a neutral triangle inside and outside a red room and reject inverted bounds.
TEST(Raster, InteriorLighting)
{
    Desktop desktop("Interior", true);
    Renderer renderer;
    Frame frame;
    frame.view.eye = { 0, 0, 2 };
    Surface surface;
    surface.color = glm::vec3(1);
    auto vertices = std::make_shared<std::vector<Vertex>>();
    for (glm::vec3 p : { glm::vec3(-3, -3, 0), glm::vec3(3, -3, 0), glm::vec3(0, 3, 0) })
        vertices->push_back({ p, { 0, 0, 1 } });
    surface.mesh = vertices;
    frame.draws.push_back({ 7, glm::mat4(1), surface });
    renderer.render(frame, 65, 65);
    glm::u8vec4 reference = renderer.pixel(32, 32);
    auto maps             = std::make_shared<DetailMaps>();
    maps->size            = 1;
    maps->layers.push_back({ { glm::u8vec4(128) }, { glm::u8vec4(128) } });
    Interior& room = maps->interiors.emplace_back();
    room.low       = glm::vec3(-3);
    room.high      = glm::vec3(3);
    room.faces.assign(6, glm::vec3(1, 0, 0));
    room.daylight.assign(6, glm::vec3(0, 1, 0));
    frame.draws.front().surface.details = maps;
    renderer.render(frame, 65, 65);
    EXPECT_GT(renderer.pixel(32, 32).r, reference.r);
    EXPECT_EQ(renderer.pick(32, 32), 7u);
    checkApertureResponse(renderer, frame, reference);
    checkProjectedDaylight(maps, frame, renderer);
    Interior invalid  = room;
    invalid.high.x    = -4;
    DetailMaps broken = *maps;
    broken.interiors.front().daylight.pop_back();
    EXPECT_THROW(broken.validate(), std::invalid_argument);
    broken.interiors = { invalid };
    EXPECT_THROW(broken.validate(), std::invalid_argument);
}

/// @brief Pass focused keyboard actions through the common desktop loop.
/// @details Holding a key must not reverse a mechanism, and focus loss must discard queued input.
TEST(MouseLook, NumberKeyEdges)
{
    Desktop desktop("Action input", true);
    Registry registry;
    Simulation session;
    session.play(World { }, registry);
    auto sample = [&] { return desktop.controls(Step::seconds, registry, session).actions; };
    SDL_Event focus { };
    focus.type         = SDL_WINDOWEVENT;
    focus.window.event = SDL_WINDOWEVENT_FOCUS_GAINED;
    desktop.handleEvent(focus);
    SDL_Event key { };
    key.type = SDL_KEYDOWN;
    for (SDL_Scancode code : { SDL_SCANCODE_1, SDL_SCANCODE_2, SDL_SCANCODE_3, SDL_SCANCODE_4, SDL_SCANCODE_5,
             SDL_SCANCODE_6, SDL_SCANCODE_7 }) {
        key.key.keysym.scancode = code;
        desktop.handleEvent(key);
    }
    EXPECT_EQ(sample(), 127u);
    EXPECT_EQ(sample(), 0u);
    key.key.repeat = 1;
    desktop.handleEvent(key);
    EXPECT_EQ(sample(), 0u);
    key.key.repeat = 0;
    session.pause(true);
    desktop.handleEvent(key);
    EXPECT_EQ(sample(), 0u);
    session.pause(false);
    desktop.handleEvent(key);
    focus.window.event = SDL_WINDOWEVENT_FOCUS_LOST;
    desktop.handleEvent(focus);
    EXPECT_EQ(sample(), 0u);
}

/// @brief Reflect a registered panorama only on designated finishes.
/// @details Compare red and blue environments at fixed view and reject a missing panorama.
TEST(Raster, ExteriorReflection)
{
    Desktop desktop("Reflection", true);
    Renderer renderer;
    Frame frame;
    frame.view.eye = { 0, 0, 2 };
    Surface surface;
    surface.color     = glm::vec3(1);
    surface.metallic  = 1;
    surface.roughness = .2f;
    auto mesh         = std::make_shared<std::vector<Vertex>>();
    for (glm::vec3 p : { glm::vec3(-3, -3, 0), glm::vec3(3, -3, 0), glm::vec3(0, 3, 0) })
        mesh->push_back({ p, { 0, 0, 1 }, glm::vec3(1), 0, 1, { }, 1 });
    surface.mesh = mesh;
    frame.draws.push_back({ 8, glm::mat4(1), surface });
    auto sample = [&](unsigned mask, glm::u8vec4 sky) {
        auto maps  = std::make_shared<DetailMaps>();
        maps->size = 1;
        maps->layers
            = { { { { 128, 128, 128, 255 } }, { { 128, 128, 0, 255 } } }, { { sky }, { { 128, 128, 0, 255 } } } };
        maps->environment                   = 2;
        maps->reflectiveLayers              = mask;
        frame.draws.front().surface.details = maps;
        renderer.render(frame, 65, 65);
        EXPECT_EQ(renderer.pick(32, 32), 8u);
        return renderer.pixel(32, 32);
    };
    glm::u8vec4 red(128, 0, 0, 255), blue(0, 0, 128, 255);
    EXPECT_GT(sample(1, red).r, sample(1, blue).r + 50);
    EXPECT_EQ(sample(0, red), sample(0, blue));
    DetailMaps broken  = *frame.draws.front().surface.details;
    broken.environment = 3;
    EXPECT_THROW(broken.validate(), std::invalid_argument);
}

/// @brief Check haze stability while walking out of a sunlit lift well.
/// @details A dark receiver isolates scattered light from the overhead opening.
/// Move the eye in ten-centimetre increments along the same ray.
TEST(Raster, WalkPastDaylightOpening)
{
    Desktop desktop("Moving through haze", true);
    Renderer renderer;
    Frame frame;
    Surface surface;
    surface.color    = glm::vec3(0);
    surface.metallic = 1;
    auto vertices    = std::make_shared<std::vector<Vertex>>();
    for (glm::vec3 p : { glm::vec3(-4, -4, 0), glm::vec3(4, -4, 0), glm::vec3(0, 4, 0) })
        vertices->push_back({ p, { 0, 0, 1 } });
    surface.mesh = vertices;
    auto maps    = std::make_shared<DetailMaps>();
    maps->size   = 1;
    maps->layers.push_back({ { glm::u8vec4(128) }, { glm::u8vec4(128) } });
    Interior& room  = maps->interiors.emplace_back();
    room.low        = { -4, -2, 0 };
    room.high       = { 4, 2, 32 };
    room.extinction = .007f;
    constexpr int n = 256;
    room.resolution = n;
    room.faces.assign(static_cast<unsigned long>(6 * n * n), glm::vec3(0));
    room.daylight = room.faces;
    for (int row = 144; row < 160; ++row)
        for (int x = 0; x < n; ++x)
            room.daylight[static_cast<unsigned long>(3 * n * n + row * n + x)].y = 7;
    surface.details = maps;
    frame.draws.push_back({ 7, glm::mat4(1), surface });
    frame.apertures.y = 1;
    int previous      = 0;
    int largest       = 0;
    for (int step = 0; step <= 80; ++step) {
        frame.view.eye = { 0, 0, 24.f - step * .1f };
        renderer.render(frame, 33, 33);
        int blue = renderer.pixel(16, 16).b;
        if (!static_cast<bool>(step))
            EXPECT_GT(blue, 30);
        else
            largest = std::max(largest, std::abs(blue - previous));
        previous = blue;
        EXPECT_EQ(renderer.pick(16, 16), 7u);
    }
    EXPECT_LT(previous, 3);
    EXPECT_LE(largest, 6);
}

/// @brief Check ceiling mask.
/// @details Reject invalid depth samples before validating the split mask.
/// @param room Updated room.
/// @param maps Surface texture and lighting data.
static void checkCeilingMask(Interior& room, const std::shared_ptr<DetailMaps>& maps)
{
    room.ceilingBlend.assign(31, .5f);
    EXPECT_THROW(maps->validate(), std::invalid_argument);
    room.ceilingBlend.assign(static_cast<unsigned long>(32 * 32), .5f);
    for (float bad : { -.1f, 1.1f, std::numeric_limits<float>::quiet_NaN() }) {
        room.ceilingBlend.front() = bad;
        EXPECT_THROW(maps->validate(), std::invalid_argument);
    }
    for (int i = 0; i < 32 * 32; ++i)
        room.ceilingBlend[static_cast<unsigned long>(i)] = i % 32 < 16 ? .5f : 0.f;
    maps->validate();
}

/// @brief Track a painted surface crossing the top of an interior.
/// @details Compare an opening to the adjacent solid ceiling. Reject missing
/// texels and nonfinite or out-of-range depths before GPU upload.
TEST(Raster, CeilingTransition)
{
    Desktop desktop("Ceiling transition", true);
    Renderer renderer;
    Frame frame;
    frame.view    = View { { 0, 4, 0 }, { 0, 0, 0 }, { 0, 0, -1 } };
    auto vertices = std::make_shared<std::vector<Vertex>>();
    for (glm::vec3 p : { glm::vec3(-5, 0, -5), glm::vec3(0, 0, 5), glm::vec3(5, 0, -5) })
        vertices->push_back({ p, { 0, 1, 0 } });
    Surface surface;
    surface.mesh  = vertices;
    surface.color = glm::vec3(.6f);
    auto maps     = std::make_shared<DetailMaps>();
    maps->size    = 1;
    maps->layers.push_back({ { glm::u8vec4(128) }, { glm::u8vec4(128) } });
    Interior& room  = maps->interiors.emplace_back();
    room.low        = { -2, -2, -2 };
    room.high       = { 2, 0, 2 };
    room.resolution = 32;
    room.faces.assign(static_cast<unsigned long>(6 * 32 * 32), glm::vec3(.02f));
    checkCeilingMask(room, maps);
    surface.details = maps;
    frame.draws.push_back({ 9, glm::mat4(1), surface });
    auto read = [&](float y, float x) {
        frame.view.eye.x = frame.view.target.x = x;
        frame.draws.front().model[3].y         = y;
        renderer.render(frame, 33, 33);
        EXPECT_EQ(renderer.pick(16, 16), 9u);
        return int(renderer.pixel(16, 16).g);
    };
    int outside = read(.01f, -1);
    int inside  = read(-1, -1);
    EXPECT_GT(outside, inside + 40);
    EXPECT_NEAR(read(-.01f, 1), inside, 2);
    int previous = outside;
    int jump     = 0;
    for (int tick = 0; tick <= 60; ++tick) {
        int current = read(-tick / 60.f, -1);
        jump        = std::max(jump, std::abs(current - previous));
        previous    = current;
    }
    EXPECT_LE(jump, 8);
}

/// @brief Cross a gap between two stacked lighting boxes.
/// @details Check continuous indoor shading, unlinked exterior space and invalid destinations.
TEST(Raster, StackedInteriors)
{
    Desktop desktop("Stacked interiors", true);
    Renderer renderer;
    Registry registry;
    Surface surface = registry.surface("Plane");
    surface.color   = glm::vec3(.6f);
    auto maps       = std::make_shared<DetailMaps>();
    maps->size      = 1;
    maps->layers.push_back({ { glm::u8vec4(128) }, { glm::u8vec4(128) } });
    maps->interiors.resize(2);
    Interior& upper = maps->interiors[0];
    Interior& lower = maps->interiors[1];
    upper.low       = { -2, 0, -2 };
    upper.high      = { 2, 2, 2 };
    upper.faces.assign(6, glm::vec3(.15f));
    lower.low  = { -2, -3, -2 };
    lower.high = { 2, -1, 2 };
    lower.faces.assign(6, glm::vec3(.02f));
    surface.details = maps;
    Frame frame { { { 0, 2, 0 }, { 0, 0, 0 }, { 0, 0, -1 } }, { { 42, glm::mat4(1), surface } }, { } };
    auto read = [&](float y) {
        frame.draws.front().model[3].y = y;
        renderer.render(frame, 33, 33);
        EXPECT_EQ(renderer.pick(16, 16), 42u);
        return int(renderer.pixel(16, 16).g);
    };
    int outside      = read(-.5f);
    upper.blendBelow = 2;
    maps->validate();
    int previous = read(0);
    EXPECT_GT(outside, previous + 20);
    EXPECT_GT(previous, read(-1) + 15);
    for (int step = 1; step <= 40; ++step) {
        int current = read(-step / 40.f);
        EXPECT_NEAR(current, previous, 5);
        previous = current;
    }
    upper.blendBelow = 3;
    EXPECT_THROW(maps->validate(), std::invalid_argument);
    upper.blendBelow = 2;
    lower.high.y     = .1f;
    EXPECT_THROW(maps->validate(), std::invalid_argument);
    lower.high.y     = -1;
    lower.blendBelow = 1;
    EXPECT_THROW(maps->validate(), std::invalid_argument);
}

}
