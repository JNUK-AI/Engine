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
/// @brief Checks directional sky, runoff, canopy, rain, foliage and buried geometry.

namespace orion::Tests {

/// @brief Check sky directions.
/// @details Compare directional lighting at night and under cloud.
/// @param frame Frame for the current operation.
/// @param renderer Renderer for the active graphics context.
static void checkSkyDirections(Frame& frame, Renderer& renderer)
{
    for (float x : { -.1f, .1f }) {
        frame.view.eye    = { x, -.2f, 0 };
        frame.view.target = frame.view.eye + glm::vec3(.5f, .9f, .4f);
        renderer.render(frame, 201, 201);
        EXPECT_GT(renderer.pixel(100, 100).r, 245);
        EXPECT_LT(renderer.pixel(155, 100).r, 120);
        EXPECT_EQ(renderer.pick(100, 100), 42u);
    }
    frame.draws.front().surface.weather = Weather { .night = 1 };
    renderer.render(frame, 201, 201);
    EXPECT_LT(renderer.pixel(100, 100).r, 45);
    EXPECT_LT(renderer.pixel(155, 100).b, 80);
    frame.draws.front().surface.weather.reset();
}

/// @brief Check sky fill.
/// @details Compare plain and shaded receivers with reduced diffuse fill.
/// @param maps Surface texture and lighting data.
/// @param frame Frame for the current operation.
/// @param renderer Renderer for the active graphics context.
/// @param mesh Geometry used for this operation.
static void checkSkyFill(const std::shared_ptr<DetailMaps>& maps, Frame& frame, Renderer& renderer,
    const std::shared_ptr<std::vector<Vertex>>& mesh)
{
    auto covered                        = std::make_shared<DetailMaps>(*maps);
    covered->cloudCover                 = 1;
    frame.draws.front().surface.details = covered;
    renderer.render(frame, 201, 201);
    EXPECT_LT(renderer.pixel(100, 100).r, 245);
    EXPECT_GT(renderer.pixel(155, 100).r, 120);
    EXPECT_EQ(renderer.pick(100, 100), 42u);
    frame.draws.front().surface.details = maps;
    auto plain                          = std::make_shared<std::vector<Vertex>>(*mesh);
    for (Vertex& vertex : *plain)
        vertex.detail = 2;
    frame.draws.front().surface.mesh = plain;
    renderer.render(frame, 201, 201);
    EXPECT_NEAR(renderer.pixel(100, 100).r, 102, 1);

    auto shaded = std::make_shared<std::vector<Vertex>>(*plain);
    for (Vertex& vertex : *shaded)
        vertex.unlit = 0;
    frame.draws.front().surface.mesh = shaded;
    renderer.render(frame, 201, 201);
    int studio                          = renderer.pixel(100, 100).r;
    auto dim                            = std::make_shared<DetailMaps>(*maps);
    frame.draws.front().surface.details = covered;
    renderer.render(frame, 201, 201);
    EXPECT_GT(renderer.pixel(100, 100).r, studio);
    dim->diffuseFill                    = .55f;
    frame.draws.front().surface.details = dim;
    renderer.render(frame, 201, 201);
    EXPECT_LT(renderer.pixel(100, 100).r, studio - 5);
}

/// @brief Check shadow reassignment.
/// @details Follow a receiver past successive groups of lamps.
/// @param frame Frame for the current operation.
/// @param renderer Renderer for the active graphics context.
static void checkShadowReassignment(Frame& frame, Renderer& renderer)
{
    auto group    = std::make_shared<Downlights>();
    group->energy = { 30, 5, 0 };
    for (int i = 1; i <= 12; ++i)
        group->positions.push_back({ 0, 3, i * 4 });
    group->positions.push_back({ 0, 3, 0 });
    frame.draws.front().surface.downlights = group;
    frame.draws.front().surface.weather    = Weather { .night = 1 };
    renderer.render(frame, 201, 201);
    int dark                                       = renderer.pixel(100, 100).r;
    frame.draws.front().surface.weather->lampPower = 1;
    renderer.render(frame, 201, 201);
    int nearby = renderer.pixel(100, 100).r;
    EXPECT_GT(nearby, dark + 60);
    // Track the same receiver through repeated shadow-slot reassignments.
    int previous = nearby;
    for (int z = 0; z <= 50; z += 2) {
        frame.view.eye = { 0, 12, z };
        renderer.render(frame, 201, 201);
        int current = renderer.pixel(100, 100).r;
        EXPECT_GT(current, dark + 60);
        EXPECT_NEAR(current, previous, 5);
        previous = current;
    }
}

/// @brief Check sky haze.
/// @details Track a receiver from direct light into distant haze.
/// @param frame Frame for the current operation.
/// @param maps Surface texture and lighting data.
/// @param renderer Renderer for the active graphics context.
static void checkSkyHaze(Frame& frame, const std::shared_ptr<DetailMaps>& maps, Renderer& renderer)
{
    // Isolate direct light, then move the same surface into the haze.
    frame.view.eye                      = { 0, 1, 0 };
    frame.view.target                   = { 0, 0, 0 };
    frame.view.up                       = { 0, 0, -1 };
    auto direct                         = std::make_shared<DetailMaps>(*maps);
    direct->diffuseFill                 = 0;
    frame.draws.front().surface.details = direct;
    renderer.render(frame, 201, 201);
    int sunny = renderer.pixel(100, 100).r;
    checkShadowReassignment(frame, renderer);
    frame.view.eye = { 0, 1, 0 };
    frame.draws.front().surface.downlights.reset();
    frame.draws.front().surface.weather.reset();
    auto muted                          = std::make_shared<DetailMaps>(*direct);
    muted->cloudCover                   = 1;
    frame.draws.front().surface.details = muted;
    renderer.render(frame, 201, 201);
    EXPECT_LT(renderer.pixel(100, 100).r, sunny - 5);
    frame.view.eye.y                = 1000;
    frame.draws.front().model[0][0] = frame.draws.front().model[2][2] = 1000;
    renderer.render(frame, 201, 201);
    EXPECT_GT(renderer.pixel(100, 100).r, 150);
    EXPECT_EQ(renderer.pick(100, 100), 42u);
    muted->hazeDistance = 2400;
    renderer.render(frame, 201, 201);
    EXPECT_LT(renderer.pixel(100, 100).r, 120);
    EXPECT_EQ(renderer.pick(100, 100), 42u);
    muted->hazeDistance = 0;
    EXPECT_THROW(muted->validate(), std::invalid_argument);
}

/// @brief Keep the sky disc aligned with directional shadows.
/// @details Translate the eye under a plane and check the sky layer, ordinary paint and shaded fill.
TEST(Raster, DirectionalSky)
{
    Desktop desktop("Directional sky", true);
    Renderer renderer;
    Registry registry;
    auto maps  = std::make_shared<DetailMaps>();
    maps->size = 4;
    maps->layers.resize(2);
    for (DetailLayer& layer : maps->layers) {
        layer.colour.resize(16, { 128, 128, 128, 255 });
        layer.response.resize(16, { 128, 128, 0, 255 });
    }
    maps->skyLayer = 3;
    EXPECT_THROW(maps->validate(), std::invalid_argument);
    maps->skyLayer = 1;
    for (float cover : { -.1f, 1.1f, std::numeric_limits<float>::quiet_NaN() }) {
        maps->cloudCover = cover;
        EXPECT_THROW(maps->validate(), std::invalid_argument);
    }
    maps->cloudCover = 1;
    maps->skyLayer   = 0;
    EXPECT_THROW(maps->validate(), std::invalid_argument);
    maps->cloudCover  = 0;
    maps->skyLayer    = 1;
    maps->diffuseFill = -1;
    EXPECT_THROW(maps->validate(), std::invalid_argument);
    maps->diffuseFill = 1;
    auto mesh         = std::make_shared<std::vector<Vertex>>(*registry.mesh("Plane"));
    for (Vertex& vertex : *mesh) {
        vertex.detail = 1;
        vertex.unlit  = std::nextafter(1.f, 0.f); // Allow for interpolation rounding on the dome.
    }
    Frame frame;
    Surface surface;
    surface.mesh    = mesh;
    surface.details = maps;
    surface.color   = glm::vec3(.4f);
    frame.draws.push_back({ 42, glm::mat4(1), surface });
    frame.view.verticalFov = 30;
    checkSkyDirections(frame, renderer);
    checkSkyFill(maps, frame, renderer, mesh);

    checkSkyHaze(frame, maps, renderer);
}

/// @brief Check local drainage and overhead cover.
/// @details Use equal-area columns with one lower neighbour and a raised kerb.
TEST(Raster, Runoff)
{
    RainField field;
    for (RainCell& cell : field.cells)
        cell.elevation = 10.12f;
    RainCell& road   = field.cells[0];
    RainCell& gutter = field.cells[1];
    road             = { 10, 12, 3, 0 };
    gutter.elevation = 9.99f;
    EXPECT_TRUE(field.sheltered({ .25f, 11, .25f }));
    EXPECT_FALSE(field.sheltered({ .25f, 12, .25f }));
    EXPECT_FALSE(field.sheltered({ -.01f, 11, .25f }));
    EXPECT_THROW(field.advance(-1, 0), std::invalid_argument);
    EXPECT_EQ(road.water, 3);
    field.advance(0, 0);
    EXPECT_GT(gutter.water, 0);
    EXPECT_NEAR(road.water + gutter.water, 3, .0001f);
    EXPECT_EQ(field.cells[static_cast<unsigned long>(RainField::side)].water, 0);
    for (int i = 0; i < 60; ++i)
        field.advance(0, 0);
    EXPECT_NEAR(gutter.water, 3, .001f);
    gutter.loss = 20;
    field.advance(0, 0);
    EXPECT_NEAR(gutter.water, 0, .00001f);
    EXPECT_GE(road.water, 0);
    field.cells.fill({ });
    field.advance(2, .5f);
    EXPECT_FLOAT_EQ(road.water, .375f);
    EXPECT_THROW(field.advance(0, std::numeric_limits<float>::quiet_NaN()), std::invalid_argument);
    EXPECT_FLOAT_EQ(road.water, .375f);
    field.advance(0, 2);
    EXPECT_EQ(road.water, 0);
}

/// @brief Check interception, saturation and throughfall.
/// @details A uniform canopy on level ground has no lateral flux or soil losses.
TEST(Raster, Canopy)
{
    RainField field;
    RainCell& cell = field.cells.front();
    for (RainCell& column : field.cells)
        column.canopy = 8;
    EXPECT_FLOAT_EQ(field.exposure({ .25f, 2, .25f }), .4f);
    EXPECT_FLOAT_EQ(field.exposure({ .25f, 9, .25f }), 1);
    EXPECT_FLOAT_EQ(field.exposure({ -1, 2, .25f }), 1);
    cell.cover = 3;
    EXPECT_FLOAT_EQ(field.exposure({ .25f, 2, .25f }), 0);
    cell.cover = -10000;
    field.advance(1, 0);
    EXPECT_NEAR(cell.water, .1f, 1e-5f);
    EXPECT_NEAR(cell.storage, .15f, 1e-5f);
    for (int i = 0; i < 7; ++i)
        field.advance(1, 0);
    EXPECT_NEAR(cell.storage, .6f, 1e-5f);
    EXPECT_NEAR(cell.water, 1.4f, 1e-5f);
    field.advance(0, 0);
    EXPECT_GT(cell.water, 1.4f);
    EXPECT_LT(cell.water, 2);
    for (int i = 0; i < 80; ++i)
        field.advance(0, 0);
    EXPECT_NEAR(cell.water, 2, 1e-5f);
    EXPECT_NEAR(cell.storage, 0, 1e-5f);
}

/// @brief Check wet ground.
/// @details Compare reflections and shelter on the same ground patch.
/// @param maps Surface texture and lighting data.
/// @param frame Frame for the current operation.
/// @param item Updated item.
/// @param renderer Renderer for the active graphics context.
/// @param excluded Input excluded.
static void checkWetGround(const std::shared_ptr<DetailMaps>& maps, Frame& frame, Surface& item, Renderer& renderer,
    const std::shared_ptr<DetailMaps>& excluded)
{
    // Keep the patch between the airborne rain planes at X and Z = ±2 m.
    auto pooled                     = std::make_shared<DetailMaps>(*maps);
    pooled->puddleLayers            = 2;
    frame.draws.front().model[0][0] = 4;
    frame.draws.front().model[2][2] = 4;
    frame.view.eye.y                = .85f;
    frame.view.verticalFov          = 94;
    auto ground                     = [&](float rain, float water, float phase) {
        item.weather = Weather { 1, rain, water, phase };
        renderer.render(frame, 101, 101);
        EXPECT_EQ(renderer.pick(50, 50), 42u);
        std::vector<int> pixels;
        for (int y = 6; y < 96; y += 3)
            for (int x = 6; x < 96; x += 3)
                pixels.push_back(renderer.pixel(x, y).r);
        return pixels;
    };
    item.details          = maps;
    std::vector<int> film = ground(0, 1, 0);
    std::vector<int> bare = ground(0, 0, 0);
    EXPECT_EQ(ground(1, 1, 0), ground(1, 1, .23f));
    item.details = pooled;
    EXPECT_EQ(bare, ground(0, 0, 0));
    EXPECT_NE(film, ground(0, 1, 0));
    EXPECT_EQ(ground(0, 1, 0), ground(0, 1, .23f));
    EXPECT_NE(ground(1, 1, 0), ground(1, 1, .23f));
    auto field    = std::make_shared<RainField>();
    field->origin = { -32, -32 };
    for (RainCell& cell : field->cells) {
        cell.cover = 15; // Cover the full rain sampling distance even on upward rays.
        cell.water = 2;
    }
    item.rainField = field;
    EXPECT_EQ(bare, ground(0, 1, .23f));
    EXPECT_EQ(ground(1, 1, 0), ground(1, 1, .23f));
    frame.draws.front().model = glm::mat4(1);
    item.details              = excluded;
}

/// @brief Check rain sky.
/// @details Compare rain visibility with different cover and foreground depth.
/// @param mesh Geometry used for this operation.
/// @param item Updated item.
/// @param frame Frame for the current operation.
/// @param renderer Renderer for the active graphics context.
static void checkRainSky(
    const std::shared_ptr<std::vector<Vertex>>& mesh, Surface& item, Frame& frame, Renderer& renderer)
{
    auto sky = std::make_shared<std::vector<Vertex>>(*mesh);
    for (Vertex& vertex : *sky) {
        vertex.detail   = 1;
        vertex.unlit    = 1;
        vertex.position = { vertex.position.x * 60, vertex.position.z * 60, -20 };
    }
    item.mesh   = sky;
    item.color  = glm::vec3(.15f);
    frame.view  = { { 0, 0, 0 }, { 0, 0, -1 }, { 0, 1, 0 }, 60 };
    auto sample = [&](float phase) {
        item.weather = Weather { 0, 1, 0, phase };
        renderer.render(frame, 101, 101);
        EXPECT_EQ(renderer.pick(50, 50), 42u);
        std::vector<int> pixels;
        for (int y = 5; y < 96; y += 3)
            for (int x = 5; x < 96; x += 3)
                pixels.push_back(renderer.pixel(x, y).r);
        return pixels;
    };
    EXPECT_EQ(sample(0), sample(.17f));
    item.rainField.reset();
    std::vector<int> first = sample(0);
    auto canopy            = std::make_shared<RainField>();
    canopy->origin         = { -32, -32 };
    for (RainCell& cell : canopy->cells)
        cell.canopy = 15;
    item.rainField           = canopy;
    std::vector<int> partial = sample(0);
    EXPECT_NE(partial, first);
    EXPECT_NE(partial, sample(.17f));
    item.rainField.reset();
    EXPECT_NE(first, sample(.17f));
    EXPECT_EQ(first, sample(0));
    // A surface closer than the near rain fade must occlude every streak.
    frame.view.eye.z    = -19.8f;
    frame.view.target.z = -20;
    EXPECT_EQ(sample(0), sample(.17f));
}

/// @brief Check opt-in wet shading and animated precipitation.
/// @details Compare the same material in dry and wet weather, then sample falling rain on an unlit sky.
TEST(Raster, RainAndWetness)
{
    Desktop desktop("Rain", true);
    Renderer renderer;
    Registry registry;
    auto maps      = std::make_shared<DetailMaps>();
    maps->size     = 1;
    maps->skyLayer = 1;
    maps->layers.resize(2);
    for (DetailLayer& layer : maps->layers) {
        layer.colour.push_back({ 128, 128, 128, 255 });
        layer.response.push_back({ 128, 128, 0, 255 });
    }
    maps->wetLayers = 4;
    EXPECT_THROW(maps->validate(), std::invalid_argument);
    maps->wetLayers    = 2;
    maps->puddleLayers = 1;
    EXPECT_THROW(maps->validate(), std::invalid_argument);
    maps->puddleLayers = 0;
    maps->validate();
    auto mesh = std::make_shared<std::vector<Vertex>>(*registry.mesh("Plane"));
    for (Vertex& vertex : *mesh)
        vertex.detail = 2;
    Frame frame;
    frame.view.eye    = { 0, 1, 0 };
    frame.view.target = { 0, 0, 0 };
    frame.view.up     = { 0, 0, -1 };
    Surface surface;
    surface.mesh      = mesh;
    surface.details   = maps;
    surface.color     = glm::vec3(.85f);
    surface.roughness = 1;
    frame.draws.push_back({ 42, glm::mat4(1), surface });
    Surface& item = frame.draws.front().surface;
    item.weather  = Weather { 1 };
    renderer.render(frame, 101, 101);
    int dry               = renderer.pixel(50, 50).r;
    item.weather->wetness = 1;
    renderer.render(frame, 101, 101);
    EXPECT_LT(renderer.pixel(50, 50).r, dry - 5);
    auto excluded       = std::make_shared<DetailMaps>(*maps);
    excluded->wetLayers = 0;
    item.details        = excluded;
    renderer.render(frame, 101, 101);
    EXPECT_EQ(renderer.pixel(50, 50).r, dry);

    checkWetGround(maps, frame, item, renderer, excluded);

    checkRainSky(mesh, item, frame, renderer);
}

/// @brief Fade water detail without tinting the distant haze.
/// @details A dark tile must disappear at the unlit horizon only on the designated layer.
TEST(Raster, WaterHorizon)
{
    Desktop desktop("Water horizon", true);
    Renderer renderer;
    Frame frame;
    frame.view.eye = { 0, 0, 2 };
    Surface surface;
    surface.color = glm::vec3(1);
    auto mesh     = std::make_shared<std::vector<Vertex>>();
    for (glm::vec3 p : { glm::vec3(-3, -3, 0), glm::vec3(3, -3, 0), glm::vec3(0, 3, 0) })
        mesh->push_back({ p, { 0, 0, 1 }, glm::vec3(.8f), 1, .999f, glm::vec2(p), 1 });
    surface.mesh = mesh;
    frame.draws.push_back({ 8, glm::mat4(1), surface });
    auto read = [&](unsigned water) {
        auto maps        = std::make_shared<DetailMaps>();
        maps->size       = 1;
        maps->layers     = { { { { 32, 32, 32, 255 } }, { { 128, 128, 0, 255 } } } };
        maps->waterLayer = water;
        maps->validate();
        frame.draws.front().surface.details = maps;
        renderer.render(frame, 65, 65);
        EXPECT_EQ(renderer.pick(32, 32), 8u);
        return renderer.pixel(32, 32).r;
    };
    EXPECT_THROW(read(2), std::invalid_argument);
    EXPECT_NEAR(read(0), 51, 2);
    EXPECT_NEAR(read(1), 204, 2);
}

/// @brief Check that distant detail stays visible over its supporting surface.
/// @details Two unlit sheets at survey-scale offsets differ by 8 mm.
/// Check pixels across the overlap after reversing draw order and moving
/// the eye across all supported multisample settings.
TEST(Raster, DistantDepth)
{
    Desktop desktop("Distant depth", true);
    Renderer renderer;
    Frame frame;
    auto sheet = [](float y, glm::vec3 colour) {
        auto vertices = std::make_shared<std::vector<Vertex>>();
        for (glm::vec2 p : { glm::vec2(-400, -400), glm::vec2(0, 400), glm::vec2(400, -400) })
            vertices->push_back({ { 2600 + p.x, y, 2150 + p.y }, { 0, 1, 0 }, colour, 1 });
        Surface surface;
        surface.mesh  = vertices;
        surface.color = glm::vec3(1);
        return surface;
    };
    frame.draws.push_back({ 1, glm::mat4(1), sheet(40, { 1, 0, 0 }) });
    frame.draws.push_back({ 2, glm::mat4(1), sheet(40.008f, { 0, 1, 0 }) });
    frame.view.up = { 0, 0, -1 };
    for (int samples : { 2, 4, 8 }) {
        renderer.setSamples(samples);
        for (float distance : { 120.f, 350.f }) {
            frame.view.eye    = { 2600.3f, 40 + distance, 2150.2f };
            frame.view.target = { 2600.3f, 40, 2150.2f };
            for (int order = 0; order < 2; ++order) {
                renderer.render(frame, 64, 64);
                for (int x : { 23, 32, 41 }) {
                    EXPECT_EQ(renderer.pick(x, 32), 2u) << distance << " m";
                    EXPECT_EQ(renderer.pixel(x, 32).g, 255);
                }
                std::swap(frame.draws[0], frame.draws[1]);
            }
        }
    }
    EXPECT_EQ(glGetError(), GL_NO_ERROR);
}

/// @brief Check foliage coverage.
/// @details Measure leaf coverage over distance and wind changes.
/// @param leaf Updated leaf.
/// @param renderer Renderer for the active graphics context.
/// @param frame Frame for the current operation.
/// @tparam PickFn Callable for pick.
/// @param pick Input pick.
/// @param maps Surface texture and lighting data.
template <typename PickFn>
static void checkFoliageCoverage(
    Surface& leaf, Renderer& renderer, Frame& frame, const PickFn& pick, std::shared_ptr<DetailMaps>& maps)
{
    // Measure the same opaque leaf across a horizontal distance ramp.
    auto covered = [&](float range) {
        leaf.foliageFade = { 0, range, 2, 6 };
        renderer.render(frame, 65, 65);
        int count = 0;
        for (int y = 30; y < 46; ++y)
            for (int x = 29; x < 35; ++x)
                count += renderer.pick(x, y) == 7;
        return count;
    };
    int nearCount = covered(1);
    ASSERT_GT(nearCount, 75);
    EXPECT_NEAR(covered(4), nearCount * .5, 8);
    EXPECT_EQ(covered(7), 0);
    EXPECT_EQ(covered(1), nearCount);
    leaf.foliageFade = { 0, 7, 2, 6 };
    leaf.wind        = { 1, 0, 1.57f };
    EXPECT_EQ(pick(), 0u);
    leaf.wind        = { };
    leaf.foliageFade = { };
    EXPECT_EQ(pick(), 7u);
    leaf.foliageFade                      = { 0, 7, 2, 6 };
    maps                                  = std::make_shared<DetailMaps>(*maps);
    maps->foliageLayers                   = 0;
    maps->layers.front().colour.front().a = 0;
    leaf.details                          = maps;
    leaf.wind                             = { 1, 0, 1.57f };
    EXPECT_EQ(pick(), 7u);
}

/// @brief Exercise cutout leaves and wind in the shared renderer.
/// @details A hole must expose the background and bending must change the picked silhouette.
TEST(Raster, Foliage)
{
    Desktop desktop("Leaves", true);
    Renderer renderer;
    Frame frame;
    frame.view.eye = { 0, 0, 3 };
    auto maps      = std::make_shared<DetailMaps>();
    maps->size     = 1;
    maps->layers.push_back({ { glm::u8vec4(128, 128, 128, 0) }, { glm::u8vec4(128) } });
    maps->foliageLayers = 2;
    EXPECT_THROW(maps->validate(), std::invalid_argument);
    maps->foliageLayers = 1;
    EXPECT_NO_THROW(maps->validate());
    Surface surface;
    auto vertices = std::make_shared<std::vector<Vertex>>();
    for (glm::vec3 p : { glm::vec3(-.5f, -1, 0), glm::vec3(.5f, -1, 0), glm::vec3(0, 1, 0) })
        vertices->push_back({ p, { 0, 0, 1 }, glm::vec3(1), 0, 1, { .5f, (p.y + 1) * .5f }, 1 });
    surface.mesh    = vertices;
    surface.details = maps;
    frame.draws.push_back({ 7, glm::mat4(1), surface });
    auto pick = [&] {
        renderer.render(frame, 65, 65);
        return renderer.pick(32, 32);
    };
    EXPECT_EQ(pick(), 0u);
    maps                                  = std::make_shared<DetailMaps>(*maps);
    maps->layers.front().colour.front().a = 255;
    Surface& leaf                         = frame.draws.front().surface;
    leaf.details                          = maps;
    EXPECT_EQ(pick(), 7u);
    ASSERT_NO_FATAL_FAILURE(checkFoliageCoverage(leaf, renderer, frame, pick, maps));
}

/// @brief Test cutout shadow depth and wind invalidation independently of picking.
/// @details A stationary red lamp shines through a single leaf onto a horizontal receiver.
TEST(Raster, LeafShadow)
{
    Desktop desktop("Leaf shadow", true);
    Renderer renderer;
    Registry registry;
    Frame frame;
    frame.view.eye = { 0, .8f, 1.3f };
    frame.draws.push_back({ 1, glm::mat4(1), registry.surface("Plane") });
    frame.draws.front().surface.color = glm::vec3(.48f);
    frame.lights.push_back({ { -2, 3, 0 }, { { 1, 0, 0 }, 45 } });
    auto sample = [&] {
        renderer.render(frame, 101, 101);
        EXPECT_EQ(renderer.pick(50, 50), 1u);
        return renderer.pixel(50, 50).r;
    };
    int clear           = sample();
    auto maps           = std::make_shared<DetailMaps>();
    maps->size          = 1;
    maps->foliageLayers = 1;
    maps->layers.push_back({ { glm::u8vec4(128, 128, 128, 0) }, { glm::u8vec4(128) } });
    auto vertices = std::make_shared<std::vector<Vertex>>();
    for (glm::vec3 p : { glm::vec3(-.5f, 0, -.5f), glm::vec3(.5f, 0, -.5f), glm::vec3(0, 0, .5f) })
        vertices->push_back({ p, { 0, 1, 0 }, glm::vec3(1), 0, 1, { .5f, 1 }, 1 });
    frame.draws.push_back({ 2, glm::mat4(1), { } });
    frame.draws.back().model[3] = { -1, 1.5f, 0, 1 };
    Surface& leaf               = frame.draws.back().surface;
    leaf.mesh                   = vertices;
    leaf.details                = maps;
    EXPECT_EQ(sample(), clear);
    maps                        = std::make_shared<DetailMaps>(*maps);
    maps->layers[0].colour[0].a = 255;
    leaf.details                = maps;
    EXPECT_LT(sample(), clear - 35);
    leaf.foliageFade = { 0, 7, 2, 6 };
    EXPECT_EQ(sample(), clear);
    leaf.foliageFade = { };
    EXPECT_LT(sample(), clear - 35);
    leaf.wind = { -1, 0, 1.57f };
    EXPECT_EQ(sample(), clear);
    leaf.wind = { };
    EXPECT_LT(sample(), clear - 35);
}

/// @brief Check shore foam.
/// @details Check whitewater response to shore depth and velocity.
/// @param frame Frame for the current operation.
/// @param maps Surface texture and lighting data.
/// @tparam SampleFn Callable for sample.
/// @param sample Input sample.
/// @param renderer Renderer for the active graphics context.
template <typename SampleFn>
static void checkShoreFoam(
    Frame& frame, const std::shared_ptr<DetailMaps>& maps, const SampleFn& sample, Renderer& renderer)
{
    Surface& water = frame.draws[1].surface;
    water.details  = maps;
    auto green     = [&](float gap) {
        sample(gap);
        return renderer.pixel(32, 32).g;
    };
    int still        = green(.55f);
    Whitewater& flow = water.whitewater.emplace();
    flow.velocity    = { 1, 0 };
    EXPECT_GT(green(.55f), still + 4);
    EXPECT_LT(green(2), 5);
    flow.obstacles[0] = { -4, 0, 2 };
    int wake          = green(2);
    EXPECT_GT(wake, 6);
    flow.velocity.x = -1;
    EXPECT_LT(green(2), wake);
    flow.velocity.x = 0;
    EXPECT_LT(green(2), 5);
}

/// @brief Test shallow contact against a solid bed in camera depth.
/// @details Red water fades into a blue bed. Deep and disabled cases retain the original coverage.
TEST(Raster, ShoreDepth)
{
    Desktop desktop("Shore", true);
    Renderer renderer;
    Frame frame;
    frame.view.eye = { 0, 0, 4 };
    auto maps      = std::make_shared<DetailMaps>();
    maps->size     = 1;
    maps->layers.push_back({ { glm::u8vec4(128, 128, 128, 255) }, { glm::u8vec4(128, 128, 0, 255) } });
    maps->shoreDepth = 1;
    EXPECT_THROW(maps->validate(), std::invalid_argument);
    maps->waterLayer = 1;
    maps->shoreDepth = -1;
    EXPECT_THROW(maps->validate(), std::invalid_argument);
    maps->shoreDepth = 1;
    EXPECT_NO_THROW(maps->validate());
    for (int i = 0; i < 2; ++i) {
        Surface surface;
        surface.color = static_cast<bool>(i) ? glm::vec3(1, 0, 0) : glm::vec3(0, 0, 1);
        auto mesh     = std::make_shared<std::vector<Vertex>>();
        for (glm::vec3 p : { glm::vec3(-4, -4, 0), glm::vec3(4, -4, 0), glm::vec3(0, 4, 0) })
            mesh->push_back({ p, { 0, 0, 1 }, glm::vec3(1), static_cast<bool>(i) ? 1.f : .95f,
                static_cast<bool>(i) ? .98f : 1.f, { }, unsigned(i) });
        surface.mesh = mesh;
        if (static_cast<bool>(i))
            surface.details = maps;
        frame.draws.push_back({ Id(1 + i), glm::mat4(1), surface });
    }
    auto sample = [&](float gap) {
        frame.draws[0].model[3].z = -gap;
        renderer.render(frame, 65, 65);
        return renderer.pixel(32, 32).r;
    };
    int deep = sample(2);
    EXPECT_GT(deep, 230);
    EXPECT_LT(sample(.04f), 25);
    EXPECT_NEAR(sample(.5f), deep * .5f, 8);
    maps                           = std::make_shared<DetailMaps>(*maps);
    maps->shoreDepth               = 0;
    frame.draws[1].surface.details = maps;
    EXPECT_EQ(sample(.04f), deep);
    maps             = std::make_shared<DetailMaps>(*maps);
    maps->shoreDepth = 1;
    checkShoreFoam(frame, maps, sample, renderer);
}

/// @brief Inspect buried crossings independently of the ordinary depth buffer.
/// @details Check the nearest pipe, true bend depth, anchored equipment and unchanged collision query.
TEST(BuriedGeometry, InspectAndHide)
{
    Desktop desktop("Buried geometry", true);
    Renderer renderer;
    Registry registry;
    World world;
    Id floor                        = world.create("Terrain");
    world.at(floor).surface         = registry.surface("Plane");
    world.at(floor).transform.scale = { 20, 1, 20 };
    const World before              = world;
    View view;
    view.eye    = { 0, 5, 0 };
    view.up     = { 0, 0, -1 };
    Frame frame = extract(world, view);
    UtilityGraph graph { { { 1, { -2, -1, 0 }, "a" }, { 2, { 2, -1, 0 }, "a" }, { 3, { 0, -2, -2 }, "b" },
                             { 4, { 0, -2, 2 }, "b" } },
        { { 10, 1, 2, { { 0, -.75, 0 } } }, { 11, 3, 4, { } } } };
    UtilityNetwork network(graph);
    const WalkerBarrier wall[] = { { { 1, -1 }, { 1, 1 }, 0, 2, .1f } };
    auto walk                  = [&] { return slideWalker(wall, { 1.6f, .2f, .2f, 1.8f }, { 0, 0 }, 0, { 2, 0 }); };
    glm::vec2 stop             = walk();
    renderer.render(frame, 129, 129);
    EXPECT_EQ(renderer.pick(64, 64), floor);
    glm::u8vec4 ground = renderer.pixel(64, 64);
    InspectionLayer layer
        = utilityView(network, { { 10, { 100, .3f } }, { 11, { 101, .3f } } }, { { 1, { 102, { .5f, .5f, .5f } } } });
    frame.inspection = layer;
    ASSERT_EQ(layer->size(), 3u);
    EXPECT_EQ(glm::vec3(layer->back().model[3]), glm::vec3(-2, -1, 0));
    float highest = -100;
    for (const Vertex& v : *layer->front().surface.mesh)
        highest = std::max(highest, (layer->front().model * glm::vec4(v.position, 1)).y);
    EXPECT_NEAR(highest, -.60f, .003f);
    renderer.render(frame, 129, 129);
    EXPECT_EQ(renderer.pick(64, 64), 100u);
    EXPECT_EQ(renderer.pick(64, 80), 101u);
    EXPECT_EQ(renderer.pick(24, 24), floor);
    EXPECT_NE(renderer.pixel(64, 64), ground);
    EXPECT_EQ(walk(), stop);
    frame.inspection.reset();
    renderer.render(frame, 129, 129);
    EXPECT_EQ(renderer.pick(64, 64), floor);
    EXPECT_EQ(renderer.pixel(64, 64), ground);
    EXPECT_EQ(world, before);
    EXPECT_EQ(network.node(1).position, glm::dvec3(-2, -1, 0));
    EXPECT_EQ(walk(), stop);
}

/// @brief Reject ambiguous picks and malformed dimensions.
/// @details Reuse the validated topology after each failed construction.
TEST(BuriedGeometry, InvalidProfiles)
{
    UtilityNetwork network({ { { 1, { 0, 0, 0 }, "a" }, { 2, { 0, -1, 0 }, "a" } }, { { 1, 1, 2, { } } } });
    EXPECT_THROW(utilityView(network, { { 1, { 2, 0 } } }, { }), std::invalid_argument);
    EXPECT_THROW(utilityView(network, { { 1, { 2, .1f } } }, { { 2, { 2, { 1, 1, 1 } } } }), std::invalid_argument);
    EXPECT_THROW(utilityView(network, { { 9, { 1, .1f } } }, { }), std::out_of_range);
    EXPECT_EQ(utilityView(network, { { 1, { 1, .1f } } }, { })->size(), 1u);
}

}
