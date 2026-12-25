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
/// @brief Checks multisample picking, detail maps, translucency and shadows.

namespace orion::Tests {

/// @brief Check multisample identity.
/// @details Reverse draw order while checking nearest sample selection.
/// @param renderer Renderer for the active graphics context.
/// @param frame Frame for the current operation.
/// @param front Input front.
/// @param back Input back.
static void checkMultisampleIdentity(Renderer& renderer, Frame& frame, const Id& front, const Id& back)
{
    for (int size : { 65, 93 }) {
        int c = size / 2;
        renderer.render(frame, size, size);
        glm::u8vec4 edge = renderer.pixel(c, c);
        if (renderer.samples() > 1) {
            EXPECT_GT(edge.r, 0);
            EXPECT_GT(edge.b, 0);
        }
        EXPECT_NEAR(edge.r + edge.b, 255, 1);
        EXPECT_EQ(renderer.pick(c, c), static_cast<bool>(edge.r) ? front : back);
        EXPECT_EQ(renderer.pick(c + 1, c), back);
        std::swap(frame.draws[0], frame.draws[1]);
    }
}

/// @brief Check edge fractions.
/// @details Compare the resolved colour with actual sample coverage.
/// @param frame Frame for the current operation.
/// @param renderer Renderer for the active graphics context.
/// @param front Input front.
/// @param back Input back.
static void checkEdgeFractions(Frame& frame, Renderer& renderer, const Id& front, const Id& back)
{
    // Move a straight edge through one pixel. Its red fraction must be an
    // integral number of samples, even when the driver rounds storage up.
    Mesh unlit = frame.draws.front().surface.mesh;
    auto lit   = std::make_shared<std::vector<Vertex>>(*unlit);
    for (Vertex& vertex : *lit)
        vertex.unlit = 0;
    for (int requested : { 2, 8, 4 }) {
        SCOPED_TRACE(requested);
        renderer.setSamples(requested);
        int count = renderer.samples();
        EXPECT_EQ(count, std::min(requested, renderer.maxSamples()));
        EXPECT_THROW(renderer.setSamples(3), std::invalid_argument);
        EXPECT_EQ(renderer.samples(), count);
        bool partial = false;
        for (int offset = -8; offset <= 8; ++offset) {
            frame.draws.front().model[3].x = 4.f * offset / (16 * 65);
            renderer.render(frame, 65, 65);
            glm::u8vec4 edge = renderer.pixel(32, 32);
            int covered      = int(std::round(edge.r * count / 255.f));
            EXPECT_NEAR(edge.r, 255.f * covered / count, 1);
            EXPECT_NEAR(edge.r + edge.b, 255, 1);
            EXPECT_EQ(renderer.pick(32, 32), static_cast<bool>(covered) ? front : back);
            if ((covered > 0) && (covered < count) && !partial) {
                // Lighting must preserve the first thin hit and the blue
                // backing visible through the remaining samples.
                frame.draws.front().surface.mesh = lit;
                renderer.render(frame, 65, 65);
                glm::u8vec4 shaded = renderer.pixel(32, 32);
                EXPECT_GT(shaded.r, 0);
                EXPECT_GE(shaded.b, edge.b);
                EXPECT_EQ(renderer.pick(32, 32), front);
                EXPECT_EQ(renderer.pick(33, 32), back);
                frame.draws.front().surface.mesh = unlit;
                partial                          = true;
            }
        }
        if (count > 1) {
            EXPECT_TRUE(partial);
        }
    }
}

/// @brief Resolve partial colour coverage and the nearest integer ID independently.
/// @details A red triangle ends at the centre of a pixel above a blue triangle.
/// Reversing the submission order and removing the backing must preserve the edge hit.
TEST(Raster, MultisampleEdgesPreserveNearestIdentity)
{
    Desktop desktop("Multisample edges", true);
    Renderer renderer;
    EXPECT_EQ(renderer.samples(), std::min(4, renderer.maxSamples()));
    Frame frame;
    frame.view.eye         = { 0, 0, 2 };
    frame.view.verticalFov = 90;
    constexpr Id front     = 0xf0012345u;
    constexpr Id back      = 0x80000003u;
    auto triangle          = [](std::initializer_list<glm::vec3> points, glm::vec3 colour) {
        auto vertices = std::make_shared<std::vector<Vertex>>();
        for (glm::vec3 p : points)
            vertices->push_back({ p, { 0, 0, 1 }, colour, 1 });
        Surface surface;
        surface.mesh  = vertices;
        surface.color = glm::vec3(1);
        return surface;
    };
    frame.draws.push_back({ front, glm::mat4(1), triangle({ { -3, -3, 0 }, { 0, -3, 0 }, { 0, 3, 0 } }, { 1, 0, 0 }) });
    frame.draws.push_back(
        { back, glm::mat4(1), triangle({ { -6, -6, -1 }, { 6, -6, -1 }, { 0, 6, -1 } }, { 0, 0, 1 }) });
    checkMultisampleIdentity(renderer, frame, front, back);
    checkEdgeFractions(frame, renderer, front, back);
    frame.draws.front().model[3].x = 0;
    frame.draws.pop_back();
    renderer.render(frame, 65, 65, true);
    if (renderer.samples() > 1) {
        EXPECT_EQ(renderer.pick(32, 32), front);
        // Opacity reaches zero at the pixel centre. Covered samples to the
        // left are still visible, so interpolation must stay inside the face.
        auto fade                = std::make_shared<std::vector<Vertex>>(*frame.draws.front().surface.mesh);
        fade->front().position.x = -.08f;
        (*fade)[1].opacity = (*fade)[2].opacity = 0;
        frame.draws.front().surface.mesh        = fade;
        for (int requested : { 2, 4, 8 }) {
            renderer.setSamples(requested);
            renderer.render(frame, 65, 65, true);
            EXPECT_EQ(renderer.pick(32, 32), front) << requested;
        }
    }
    EXPECT_EQ(renderer.pick(33, 32), 0u);
    EXPECT_EQ(glGetError(), GL_NO_ERROR);
}

/// @brief Check repeating detail, layer selection, filtering and picking.
/// @details Two halves of a square use different maps. Move the mesh and shrink the
/// alternating stripes below pixel size, then switch to the original plain triangle list.
TEST(Raster, DetailFollowsGeometryAndFiltersAtDistance)
{
    Desktop desktop("Detail", true);
    Renderer renderer;
    Registry registry;
    auto maps  = std::make_shared<DetailMaps>();
    maps->size = 4;
    maps->layers.resize(2);
    for (int i = 0; i < 16; ++i) {
        maps->layers[0].colour.push_back(i % 4 < 2 ? glm::u8vec4(128, 16, 16, 255) : glm::u8vec4(16, 128, 16, 255));
        maps->layers[1].colour.push_back({ 16, 16, 128, 255 });
        for (DetailLayer& layer : maps->layers)
            layer.response.push_back({ 128, 128, 0, 255 });
    }
    auto mesh = std::make_shared<std::vector<Vertex>>(*registry.mesh("Plane"));
    for (size_t i = 0; i < mesh->size(); ++i) {
        Vertex& v = mesh->at(i);
        v.detail  = static_cast<unsigned int>(i < 3 ? 1 : 2);
        v.uv      = { 2 * v.position.x, v.position.z };
    }
    registry.addMesh("Detail", mesh, maps);
    Frame frame { { { 0, .5f, 0 }, { }, { 0, 0, -1 }, 90 }, { { 23, glm::mat4(1), registry.surface("Detail") } }, { } };
    Draw& draw         = frame.draws.front();
    draw.surface.color = glm::vec3(.6f);
    renderer.render(frame, 128, 128);
    EXPECT_GT(renderer.pixel(16, 100).r, renderer.pixel(16, 100).g + 60);
    EXPECT_GT(renderer.pixel(48, 100).g, renderer.pixel(48, 100).r + 60);
    EXPECT_GT(renderer.pixel(100, 20).b, renderer.pixel(100, 20).r + 60);
    draw.model[3].x = .25f;
    renderer.render(frame, 128, 128);
    EXPECT_GT(renderer.pixel(48, 100).r, renderer.pixel(48, 100).g + 60);
    EXPECT_EQ(renderer.pick(48, 100), 23u);
    EXPECT_EQ(renderer.pick(16, 100), 0u);
    draw.model = glm::mat4(1);
    auto fine  = std::make_shared<std::vector<Vertex>>(*mesh);
    for (Vertex& v : *fine)
        v.uv *= 256;
    draw.surface.mesh = fine;
    renderer.render(frame, 128, 128);
    glm::u8vec4 average = renderer.pixel(16, 100);
    EXPECT_NEAR(average.r, average.g, 2);
    EXPECT_GT(average.r, average.b + 30);
    registry.setMesh(draw.surface, "Plane");
    renderer.render(frame, 128, 128);
    glm::u8vec4 plain = renderer.pixel(16, 100);
    EXPECT_EQ(plain.r, plain.b);
    EXPECT_GT(plain.r, average.r);
    EXPECT_EQ(glGetError(), GL_NO_ERROR);
}

/// @brief Measure relief and reflectance independently of colour.
/// @details Tilt the sampled normal towards and away from a point light. Compare a
/// polished conductor and a matte dielectric under the same light with identical tint.
TEST(Raster, DetailChangesHighlightsWithoutMovingTheSurface)
{
    Desktop desktop("Mapped lighting", true);
    Renderer renderer;
    Registry registry;
    auto mesh = std::make_shared<std::vector<Vertex>>(*registry.mesh("Plane"));
    for (Vertex& v : *mesh) {
        v.detail = 1;
        v.uv     = { v.position.x, v.position.z };
    }
    Frame frame { { { 0, 1, 0 }, { }, { 0, 0, -1 } }, { }, { { { 1, .5f, 0 }, { glm::vec3(1), 2 } } } };
    auto sample = [&](int slope, int roughness, int metallic) {
        auto maps  = std::make_shared<DetailMaps>();
        maps->size = 1;
        maps->layers.push_back({ { { 128, 128, 128, roughness } }, { { slope, 128, metallic, 255 } } });
        Surface surface;
        surface.mesh      = mesh;
        surface.details   = maps;
        surface.color     = glm::vec3(.5f);
        surface.roughness = 1;
        frame.draws       = { { 17, glm::mat4(1), surface } };
        renderer.render(frame, 65, 65);
        EXPECT_EQ(renderer.pick(32, 32), 17u);
        return int(renderer.pixel(32, 32).g);
    };
    EXPECT_GT(sample(205, 255, 0), sample(51, 255, 0) + 35);
    int polished = sample(207, 64, 255);
    EXPECT_GT(polished, sample(207, 255, 255) + 15);
    EXPECT_GT(polished, sample(207, 64, 0) + 5);
}

/// @brief Check depth and picking after a resize.
/// @details Varies draw order while sampling the nearest visible surface.
TEST(Raster, NearestPixelSurvivesResizeAndDrawOrder)
{
    Desktop desktop("Raster test", true);
    Renderer renderer;
    Registry registry;
    World world;
    Id near                            = world.create("near");
    world.at(near).surface             = registry.surface("Cube");
    world.at(near).surface->color      = { 1, 0, 0 };
    Id far                             = world.duplicate(near);
    world.at(far).transform.position.z = -2;
    world.at(far).surface->color       = { 0, 1, 0 };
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
    Id id                             = world.create("upper");
    world.at(id).transform.position.y = 1;
    world.at(id).surface              = registry.surface("Sphere");
    View view;
    view.eye = { 0, 0, 4 };
    renderer.render(extract(world, view), 128, 128, true, id);
    EXPECT_EQ(renderer.pick(64, 33), id);
    EXPECT_EQ(renderer.pick(64, 95), 0u);
    renderer.render(extract(World(), { }), 128, 128, true);
    EXPECT_EQ(renderer.pick(64, 64), 0u);
    EXPECT_EQ(glGetError(), GL_NO_ERROR);
}

/// @brief Stress a single dense translucent surface across successive frames.
/// @details Small peripheral triangles exercise submission without heavy overdraw.
/// A near red and far green triangle over opaque blue check sorting and picking.
TEST(Raster, DenseTranslucentSurface)
{
    Desktop desktop("Dense transparency", true);
    Renderer renderer;
    Frame frame;
    frame.view.eye = { 0, 0, 4 };
    auto vertices  = std::make_shared<std::vector<Vertex>>();
    auto triangle  = [&](float x, float z, float radius, glm::vec3 tint, float opacity) {
        for (glm::vec2 offset : { glm::vec2(-1, -1), glm::vec2(1, -1), glm::vec2(0, 1) })
            vertices->push_back({ { x + offset.x * radius, offset.y * radius, z }, { 0, 0, 1 }, tint, 1, opacity });
    };
    triangle(0, 0, 1, { 1, 0, 0 }, .5f);
    triangle(0, -2, 1, { 0, 0, 1 }, 1);
    for (int i = 0; i < 65536; ++i)
        triangle(1, -float(i) / 65536, .01f, { 1, 1, 1 }, .5f);
    triangle(0, -1, 1, { 0, 1, 0 }, .5f);
    Surface surface;
    surface.mesh  = vertices;
    surface.color = glm::vec3(1);
    frame.draws.push_back({ 7, glm::mat4(1), surface });
    // Interleave another surface at varying depths to exercise unequal runs.
    vertices = std::make_shared<std::vector<Vertex>>();
    for (int i = 1; i < 65536; i += 769)
        triangle(-1, -float(i) / 65536, .01f, { 1, 1, 1 }, .5f);
    size_t separators = vertices->size() / 3;
    surface.mesh      = vertices;
    frame.draws.push_back({ 8, glm::mat4(1), surface });
    for (int size : { 65, 97, 129 }) {
        renderer.render(frame, size, size);
        EXPECT_EQ(renderer.translucentDraws(), 2 * separators + 1);
        glm::u8vec4 pixel = renderer.pixel(size / 2, size / 2);
        EXPECT_NEAR(pixel.r, 128, 1);
        EXPECT_NEAR(pixel.g, 64, 1);
        EXPECT_NEAR(pixel.b, 64, 1);
        EXPECT_EQ(renderer.pick(size / 2, size / 2), 7u);
    }
    frame.draws.clear();
    renderer.render(frame, 65, 65);
    EXPECT_EQ(renderer.translucentDraws(), 0u);
}

/// @brief Check layer ordering.
/// @details Check blended colour and picking at both resolutions.
/// @param renderer Renderer for the active graphics context.
/// @param frame Frame for the current operation.
/// @param pane Input pane.
static void checkLayerOrdering(Renderer& renderer, Frame& frame, Id pane)
{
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
        Id id                       = world.create(name);
        world.at(id).surface        = registry.surface(name);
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
    std::vector<Vertex> red  = triangle(0, { 1, 0, 0 }, .5f);
    red[0].opacity           = 0;
    red[1].opacity           = 1;
    std::vector<Vertex> blue = triangle(-2, { 0, 0, 1 }, 1);
    red.insert(red.end(), blue.begin(), blue.end());
    Id pane                               = layer("Pane and backing", red);
    Id middle                             = layer("Middle", triangle(0, { 0, 1, 0 }, .5f));
    world.at(middle).transform.position.z = -1;
    Id invisible                          = layer("Invisible", triangle(1, { 1, 1, 1 }, 0));

    View view;
    view.eye    = { 0, 0, 4 };
    Frame frame = extract(world, view);
    checkLayerOrdering(renderer, frame, pane);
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
    Id pane                             = world.create("Glass");
    world.at(pane).surface              = registry.surface("Glass");
    world.at(pane).surface->color       = glm::vec3(.1f);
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
        float sky    = sample(-1);
        float ground = sample(1);
        EXPECT_GT(sky, ground + 5);
    }
}

/// @brief Check shadow upload.
/// @details Replace caster geometry and verify resource invalidation.
/// @param frame Frame for the current operation.
/// @tparam ShadowTrianglesFn Callable for shadow triangles.
/// @param shadowTriangles Input shadow triangles.
/// @param cube Input cube.
/// @param registry Input registry.
template <typename ShadowTrianglesFn>
static void checkShadowUpload(
    Frame& frame, const ShadowTrianglesFn& shadowTriangles, const GLuint& cube, const Registry& registry)
{
    // Replace the upload at a fixed pose. Only its solid part at +200 m counts.
    auto mixed = std::make_shared<std::vector<Vertex>>();
    for (int part = 0; part < 3; ++part) {
        for (Vertex vertex : *frame.draws.back().surface.mesh) {
            vertex.position.x -= static_cast<bool>(part) ? 5200 : 4800;
            vertex.opacity = part == 1 ? .5f : 1.f;
            vertex.unlit   = part == 2 ? 1.f : 0.f;
            mixed->push_back(vertex);
        }
    }
    frame.draws.back().surface.mesh = std::move(mixed);
    EXPECT_EQ(shadowTriangles(), (7u + 8u * 2u) * cube);
    // Release the last reference. Its previous bounds must survive until invalidation.
    frame.draws.back().surface = registry.surface("Cube");
    EXPECT_EQ(shadowTriangles(), (6u + 8u) * cube);
    EXPECT_EQ(glGetError(), GL_NO_ERROR);
}

/// @brief Count shadow triangles independently of driver speed.
/// @details Six nearby cubes occupy distinct faces of each lamp and all cascades. A distant
/// cube touches just the far cascade and one face per lamp. Subtract an unchanged frame to
/// exclude the colour and ambient passes from the query.
TEST(Raster, ShadowViewsCullAndReuseIndependentCasters)
{
    Desktop desktop("Shadow submissions", true);
    Renderer renderer;
    Registry registry;
    Frame frame;
    frame.view.eye = { 0, 0, 5 };
    for (int i = 0; i < 8; ++i)
        frame.lights.push_back({ { 0, .05f * i, 0 }, { } });
    for (int axis = 0; axis < 3; ++axis) {
        for (float sign : { -1.f, 1.f }) {
            glm::mat4 model(1);
            model[3][axis] = sign * 3;
            frame.draws.push_back({ Id(frame.draws.size() + 1), model, registry.surface("Cube") });
        }
    }
    frame.draws.push_back({ 7, glm::mat4(1), registry.surface("Cube") });
    frame.draws.back().model[3].x = 200;
    FrameProbe probe;
    auto shadowTriangles = [&] {
        GLuint first  = probe.measure(renderer, frame, 65, 65).triangles;
        GLuint stable = probe.measure(renderer, frame, 65, 65).triangles;
        return first - stable;
    };
    constexpr GLuint cube = 12;
    EXPECT_EQ(shadowTriangles(), (4u * 6u + 1u + 8u * 7u) * cube);
    std::swap(frame.draws[0], frame.draws[1]);
    std::swap(frame.lights[1], frame.lights[2]);
    EXPECT_EQ(shadowTriangles(), 0u);
    frame.lights.front().light.intensity *= 2;
    EXPECT_EQ(shadowTriangles(), 0u);
    frame.lights.front().position.x = .1f;
    EXPECT_EQ(shadowTriangles(), 7 * cube);
    frame.draws.back().model[3].x = 201;
    EXPECT_EQ(shadowTriangles(), (7u + 8u * 2u) * cube);
    // Crossing to -X also refreshes the vacated +X faces, each with one static cube.
    frame.draws.back().model[3].x = -201;
    EXPECT_EQ(shadowTriangles(), (7u + 8u * 3u) * cube);
    frame.draws.pop_back();
    EXPECT_EQ(shadowTriangles(), (6u + 8u) * cube);
    frame.draws.push_back({ 7, glm::mat4(1), registry.surface("Cube") });
    frame.draws.back().model[3].x = 5000;
    EXPECT_EQ(shadowTriangles(), 0u);

    checkShadowUpload(frame, shadowTriangles, cube, registry);
}

/// @brief Check split shading.
/// @details Move the caster across cascade boundaries.
/// @param world World borrowed for the duration of the call.
/// @param box Input box.
/// @param renderer Renderer for the active graphics context.
/// @param floor Input floor.
/// @param nearShade Updated near shade.
static void checkSplitShading(World& world, Id box, Renderer& renderer, Id floor, int& nearShade)
{
    for (float distance : { 3.f, 9.9f, 10.1f, 34.9f, 35.1f, 104.9f, 105.1f, 220.f }) {
        SCOPED_TRACE(distance);
        View view;
        view.eye    = glm::vec3(0, .6f, .8f) * distance;
        auto sample = [&](float x) {
            world.at(box).transform.position = { x, 3.6f, 1.6f };
            renderer.render(extract(world, view), 201, 151);
            EXPECT_EQ(renderer.pick(100, 75), floor);
            return renderer.pixel(100, 75).g;
        };
        int sunlight = sample(-9);
        int shade    = sample(2);
        EXPECT_GT(sunlight, shade + 22);
        if (orion::exactEqual(distance, 3))
            nearShade = shade;
        else
            EXPECT_NEAR(shade, nearShade, 3);
        EXPECT_NEAR(sample(-9), sunlight, 1);
    }
}

/// @brief Check sunlight visibility across the cascade range.
/// @details Move an opaque caster along and away from the light ray at several view depths.
/// The nearest view places the caster outside the camera frustum.
/// Hold the central pixel's footprint fixed when comparing shadow intensity across resizes.
TEST(Raster, CascadesTrackMovingCastersAcrossSplits)
{
    Desktop desktop("Shadow test", true);
    Renderer renderer;
    Registry registry;
    World world;
    Id floor                        = world.create("Receiver");
    world.at(floor).surface         = registry.surface("Plane");
    world.at(floor).transform.scale = { 240, 1, 40 };
    Id box                          = world.create("Caster");
    world.at(box).surface           = registry.surface("Cube");
    world.at(box).transform.scale   = { 2.6f, 2.6f, 2.6f };
    int nearShade                   = 0;
    checkSplitShading(world, box, renderer, floor, nearShade);

    // Keep the world fixed. Only camera motion can bring this caster into the near map.
    world.at(box).transform.position.x = 82;
    View view;
    view.eye = { 0, 1.8f, 2.4f };
    renderer.render(extract(world, view), 201, 151);
    EXPECT_GT(renderer.pixel(100, 75).g, nearShade + 22);
    view.eye.x = view.target.x = 80;
    renderer.render(extract(world, view), 201, 151);
    EXPECT_NEAR(renderer.pixel(100, 75).g, nearShade, 1);
    // At full field of view the single pixel spans both shade and sunlight.
    // Compare against the same footprint with the caster moved clear.
    renderer.render(extract(world, view), 1, 1);
    EXPECT_EQ(renderer.pick(0, 0), floor);
    int wideShade                      = renderer.pixel(0, 0).g;
    world.at(box).transform.position.x = view.target.x - 9;
    renderer.render(extract(world, view), 1, 1);
    EXPECT_EQ(renderer.pick(0, 0), floor);
    EXPECT_GT(renderer.pixel(0, 0).g, wideShade);
    world.at(box).transform.position.x = view.target.x + 2;

    // Match the central pixel of the 151-row reference. At unit depth the
    // half-height of one pixel is tan(verticalFov / 2) divided by row count.
    float halfPixel = std::tan(glm::radians(view.verticalFov) * .5f) / 151;
    for (int size : { 151, 7, 3, 1, 151 }) {
        SCOPED_TRACE(size);
        view.verticalFov = glm::degrees(2.f * std::atan(halfPixel * size));
        renderer.render(extract(world, view), size, size);
        EXPECT_NEAR(renderer.pixel(size / 2, size / 2).g, nearShade, 1);
        EXPECT_EQ(renderer.pick(size / 2, size / 2), floor);
    }
    EXPECT_EQ(glGetError(), GL_NO_ERROR);
}

/// @brief Keep glazing and unlit sky geometry out of the directional shadow maps.
/// @details Swap geometry at a fixed transform to check both the shadow cache and material exclusions.
TEST(Raster, GlassAndUnlitSkyAdmitDaylight)
{
    Desktop desktop("Skylight test", true);
    Renderer renderer;
    Registry registry;
    World world;
    Id floor                            = world.create("Receiver");
    world.at(floor).surface             = registry.surface("Plane");
    Id roof                             = world.create("Roof");
    world.at(roof).transform.position.y = 4;
    world.at(roof).transform.scale      = { 16, 1, 16 };
    View view;
    view.eye    = { 0, 1.65f, 3 };
    auto sample = [&] {
        renderer.render(extract(world, view), 101, 101);
        EXPECT_EQ(renderer.pick(50, 50), floor);
        return renderer.pixel(50, 50).g;
    };
    int clearSky           = sample();
    world.at(roof).surface = registry.surface("Plane");
    EXPECT_LT(sample(), clearSky - 22);
    for (bool sky : { false, true }) {
        auto vertices = std::make_shared<std::vector<Vertex>>(*registry.mesh("Plane"));
        for (Vertex& v : *vertices) {
            v.unlit   = sky ? 1.f : 0.f;
            v.opacity = sky ? 1.f : .4f;
        }
        world.at(roof).surface->mesh = vertices;
        EXPECT_NEAR(sample(), clearSky, 1);
    }
}

}
