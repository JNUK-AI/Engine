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
/// @brief Checks real OpenGL buffers. Run hidden with the desktop or SDL offscreen.

namespace Orion::Tests {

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
        EXPECT_EQ(renderer.pick(c, c), edge.r ? front : back);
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
    auto lit = std::make_shared<std::vector<Vertex>>(*unlit);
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
            int covered = int(std::round(edge.r * count / 255.f));
            EXPECT_NEAR(edge.r, 255.f * covered / count, 1);
            EXPECT_NEAR(edge.r + edge.b, 255, 1);
            EXPECT_EQ(renderer.pick(32, 32), covered ? front : back);
            if (covered > 0 && covered < count && !partial) {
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
                partial = true;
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
    frame.view.eye = { 0, 0, 2 };
    frame.view.verticalFov = 90;
    constexpr Id front = 0xf0012345u;
    constexpr Id back = 0x80000003u;
    auto triangle = [](std::initializer_list<glm::vec3> points, glm::vec3 colour) {
        auto vertices = std::make_shared<std::vector<Vertex>>();
        for (glm::vec3 p : points)
            vertices->push_back({ p, { 0, 0, 1 }, colour, 1 });
        Surface surface;
        surface.mesh = vertices;
        surface.color = glm::vec3(1);
        return surface;
    };
    frame.draws.push_back({ front, glm::mat4(1), triangle({ { -3, -3, 0 }, { 0, -3, 0 }, { 0, 3, 0 } }, { 1, 0, 0 }) });
    frame.draws.push_back({ back, glm::mat4(1), triangle({ { -6, -6, -1 }, { 6, -6, -1 }, { 0, 6, -1 } }, { 0, 0, 1 }) });
    checkMultisampleIdentity(renderer, frame, front, back);
    checkEdgeFractions(frame, renderer, front, back);
    frame.draws.front().model[3].x = 0;
    frame.draws.pop_back();
    renderer.render(frame, 65, 65, true);
    if (renderer.samples() > 1) {
        EXPECT_EQ(renderer.pick(32, 32), front);
        // Opacity reaches zero at the pixel centre. Covered samples to the
        // left are still visible, so interpolation must stay inside the face.
        auto fade = std::make_shared<std::vector<Vertex>>(*frame.draws.front().surface.mesh);
        fade->front().position.x = -.08f;
        (*fade)[1].opacity = (*fade)[2].opacity = 0;
        frame.draws.front().surface.mesh = fade;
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
    auto maps = std::make_shared<DetailMaps>();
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
        v.detail = i < 3 ? 1 : 2;
        v.uv = { 2 * v.position.x, v.position.z };
    }
    registry.addMesh("Detail", mesh, maps);
    Frame frame { { { 0, .5f, 0 }, { }, { 0, 0, -1 }, 90 }, { { 23, glm::mat4(1), registry.surface("Detail") } }, { } };
    Draw& draw = frame.draws.front();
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
    auto fine = std::make_shared<std::vector<Vertex>>(*mesh);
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
        v.uv = { v.position.x, v.position.z };
    }
    Frame frame { { { 0, 1, 0 }, { }, { 0, 0, -1 } }, { }, { { { 1, .5f, 0 }, { glm::vec3(1), 2 } } } };
    auto sample = [&](int slope, int roughness, int metallic) {
        auto maps = std::make_shared<DetailMaps>();
        maps->size = 1;
        maps->layers.push_back({ { { 128, 128, 128, roughness } }, { { slope, 128, metallic, 255 } } });
        Surface surface;
        surface.mesh = mesh;
        surface.details = maps;
        surface.color = glm::vec3(.5f);
        surface.roughness = 1;
        frame.draws = { { 17, glm::mat4(1), surface } };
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

/// @brief Stress a single dense translucent surface across successive frames.
/// @details Small peripheral triangles exercise submission without heavy overdraw.
/// A near red and far green triangle over opaque blue check sorting and picking.
TEST(Raster, DenseTranslucentSurface)
{
    Desktop desktop("Dense transparency", true);
    Renderer renderer;
    Frame frame;
    frame.view.eye = { 0, 0, 4 };
    auto vertices = std::make_shared<std::vector<Vertex>>();
    auto triangle = [&](float x, float z, float radius, glm::vec3 tint, float opacity) {
        for (glm::vec2 offset : { glm::vec2(-1, -1), glm::vec2(1, -1), glm::vec2(0, 1) })
            vertices->push_back({ { x + offset.x * radius, offset.y * radius, z }, { 0, 0, 1 }, tint, 1, opacity });
    };
    triangle(0, 0, 1, { 1, 0, 0 }, .5f);
    triangle(0, -2, 1, { 0, 0, 1 }, 1);
    for (int i = 0; i < 65536; ++i)
        triangle(1, -float(i) / 65536, .01f, { 1, 1, 1 }, .5f);
    triangle(0, -1, 1, { 0, 1, 0 }, .5f);
    Surface surface;
    surface.mesh = vertices;
    surface.color = glm::vec3(1);
    frame.draws.push_back({ 7, glm::mat4(1), surface });
    // Interleave another surface at varying depths to exercise unequal runs.
    vertices = std::make_shared<std::vector<Vertex>>();
    for (int i = 1; i < 65536; i += 769)
        triangle(-1, -float(i) / 65536, .01f, { 1, 1, 1 }, .5f);
    size_t separators = vertices->size() / 3;
    surface.mesh = vertices;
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

/// @brief Check shadow upload.
/// @details Replace caster geometry and verify resource invalidation.
/// @param frame Frame for the current operation.
/// @tparam ShadowTrianglesFn Callable for shadow triangles.
/// @param shadowTriangles Input shadow triangles.
/// @param cube Input cube.
/// @param registry Input registry.
template <typename ShadowTrianglesFn>
static void checkShadowUpload(Frame& frame, const ShadowTrianglesFn& shadowTriangles, const GLuint& cube, const Registry& registry)
{
    // Replace the upload at a fixed pose. Only its solid part at +200 m counts.
    auto mixed = std::make_shared<std::vector<Vertex>>();
    for (int part = 0; part < 3; ++part) {
        for (Vertex vertex : *frame.draws.back().surface.mesh) {
            vertex.position.x -= part ? 5200 : 4800;
            vertex.opacity = part == 1 ? .5f : 1.f;
            vertex.unlit = part == 2 ? 1.f : 0.f;
            mixed->push_back(vertex);
        }
    }
    frame.draws.back().surface.mesh = std::move(mixed);
    EXPECT_EQ(shadowTriangles(), (7 + 8 * 2) * cube);
    // Release the last reference. Its previous bounds must survive until invalidation.
    frame.draws.back().surface = registry.surface("Cube");
    EXPECT_EQ(shadowTriangles(), (6 + 8) * cube);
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
        GLuint first = probe.measure(renderer, frame, 65, 65).triangles;
        GLuint stable = probe.measure(renderer, frame, 65, 65).triangles;
        return first - stable;
    };
    constexpr GLuint cube = 12;
    EXPECT_EQ(shadowTriangles(), (4 * 6 + 1 + 8 * 7) * cube);
    std::swap(frame.draws[0], frame.draws[1]);
    std::swap(frame.lights[1], frame.lights[2]);
    EXPECT_EQ(shadowTriangles(), 0u);
    frame.lights.front().light.intensity *= 2;
    EXPECT_EQ(shadowTriangles(), 0u);
    frame.lights.front().position.x = .1f;
    EXPECT_EQ(shadowTriangles(), 7 * cube);
    frame.draws.back().model[3].x = 201;
    EXPECT_EQ(shadowTriangles(), (7 + 8 * 2) * cube);
    // Crossing to -X also refreshes the vacated +X faces, each with one static cube.
    frame.draws.back().model[3].x = -201;
    EXPECT_EQ(shadowTriangles(), (7 + 8 * 3) * cube);
    frame.draws.pop_back();
    EXPECT_EQ(shadowTriangles(), (6 + 8) * cube);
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
        view.eye = glm::vec3(0, .6f, .8f) * distance;
        auto sample = [&](float x) {
            world.at(box).transform.position = { x, 3.6f, 1.6f };
            renderer.render(extract(world, view), 201, 151);
            EXPECT_EQ(renderer.pick(100, 75), floor);
            return renderer.pixel(100, 75).g;
        };
        int sunlight = sample(-9);
        int shade = sample(2);
        EXPECT_GT(sunlight, shade + 22);
        if (distance == 3)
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
    Id floor = world.create("Receiver");
    world.at(floor).surface = registry.surface("Plane");
    world.at(floor).transform.scale = { 240, 1, 40 };
    Id box = world.create("Caster");
    world.at(box).surface = registry.surface("Cube");
    world.at(box).transform.scale = { 2.6f, 2.6f, 2.6f };
    int nearShade = 0;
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
    int wideShade = renderer.pixel(0, 0).g;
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
    Id floor = world.create("Receiver");
    world.at(floor).surface = registry.surface("Plane");
    Id roof = world.create("Roof");
    world.at(roof).transform.position.y = 4;
    world.at(roof).transform.scale = { 16, 1, 16 };
    View view;
    view.eye = { 0, 1.65f, 3 };
    auto sample = [&] {
        renderer.render(extract(world, view), 101, 101);
        EXPECT_EQ(renderer.pick(50, 50), floor);
        return renderer.pixel(50, 50).g;
    };
    int clearSky = sample();
    world.at(roof).surface = registry.surface("Plane");
    EXPECT_LT(sample(), clearSky - 22);
    for (bool sky : { false, true }) {
        auto vertices = std::make_shared<std::vector<Vertex>>(*registry.mesh("Plane"));
        for (Vertex& v : *vertices) {
            v.unlit = sky ? 1.f : 0.f;
            v.opacity = sky ? 1.f : .4f;
        }
        world.at(roof).surface->mesh = vertices;
        EXPECT_NEAR(sample(), clearSky, 1);
    }
}

/// @brief Isolate ambient contact shading from directional shadowing.
/// @details A wall on the side opposite the sun can block sky fill but cannot cast onto the probe.
/// Check the flat floor, a red point light, unlit paint and picking across target sizes.
TEST(Raster, AmbientOcclusionIsLocalAndOnlyAttenuatesFill)
{
    Desktop desktop("Ambient test", true);
    Renderer renderer;
    Registry registry;
    World world;
    Id floor = world.create("Floor");
    world.at(floor).surface = registry.surface("Plane");
    world.at(floor).surface->color = glm::vec3(.65f);
    world.at(floor).transform.scale = { 12, 1, 12 };
    Id wall = world.create("Bulkhead");
    world.at(wall).surface = registry.surface("Cube");
    world.at(wall).transform.position = { -.29f, .4f, 0 };
    world.at(wall).transform.scale = { .46f, .8f, 4 };
    Id lamp = world.create("Lamp");
    world.at(lamp).light = Light { { 1, 0, 0 }, 25 };
    world.at(lamp).transform.position = { 0, 1, 0 };
    View view;
    view.eye = { 0, 3, 0 };
    view.up = { 0, 0, -1 };
    for (int size : { 151, 256 }) {
        int c = size / 2;
        world.at(wall).enabled = false;
        renderer.render(extract(world, view), size, size);
        glm::u8vec4 open = renderer.pixel(c, c);
        glm::u8vec4 distant = renderer.pixel(size - 4, c);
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
    for (glm::vec3 direction : { glm::vec3(1, .3f, -.45f), glm::vec3(-1, -.4f, .24f),
             glm::vec3(.4f, 1, .2f), glm::vec3(.35f, -1, -.2f), glm::vec3(-.5f, .23f, 1),
             glm::vec3(.22f, .42f, -1), glm::vec3(1, 1, .2f), glm::vec3(-1, 1, -1) }) {
        SCOPED_TRACE(testing::Message() << direction.x << ", " << direction.y << ", " << direction.z);
        glm::vec3 n = glm::normalize(direction);
        glm::vec3 side = glm::normalize(glm::cross(n, glm::vec3(0, 0, 1)));
        glm::vec3 up = glm::cross(side, n);
        frame.view = { n, glm::vec3(0), up };
        frame.draws[0].model = glm::mat4(glm::vec4(side, 0), glm::vec4(n, 0), glm::vec4(up, 0), glm::vec4(0, 0, 0, 1));
        frame.draws[1].model[3] = glm::vec4(n * 2.5f, 1);
        auto sample = [&] {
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
    glm::u8vec4 left = sample();
    EXPECT_GT(clear.r, left.r + 35);
    EXPECT_EQ(left.g, clear.g);
    EXPECT_EQ(left.b, clear.b);
    frame.lights.front().position.x = 2;
    EXPECT_EQ(sample(), clear);
    frame.lights.front().position.x = -2;
    EXPECT_EQ(sample(), left);
    frame.lights.pop_back();
    frame.draws.back().model[3].x = 1;
    glm::u8vec4 blueOff = sample();
    frame.lights.push_back(blue);
    EXPECT_EQ(sample(), blueOff);
    EXPECT_GT(clear.b, blueOff.b + 35);
    for (bool unlit : { false, true }) {
        auto vertices = std::make_shared<std::vector<Vertex>>(*registry.mesh("Cube"));
        for (Vertex& v : *vertices) {
            v.opacity = unlit ? 1.f : .35f;
            v.unlit = unlit ? 1.f : 0.f;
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

/// @brief Check the same pixels across a streamed surface replacement.
/// @details Every pixel stays pickable as a dark material gives way to a bright one.
TEST(Raster, SurfaceReplacement)
{
    Desktop desktop("Surface replacement", true);
    Renderer renderer;
    Registry registry;
    World world;
    Id id = world.create("Tile");
    Entity& tile = world.at(id);
    tile.surface = registry.surface("Cube");
    tile.surface->color = { 0, 0, 0 };
    Surface next = *tile.surface;
    next.color = { 1, 1, 1 };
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
    Id box = world.create("target");
    Id lamp = world.create("lamp");
    View view;
    view.eye = { 0, 0, 4 };
    auto sample = [&](const char* name, float offset) {
        world.at(box).surface = registry.surface(name);
        world.at(box).surface->color = glm::vec3(.35f);
        world.at(lamp).transform.position = { offset, 0, 3 };
        renderer.render(extract(world, view), 101, 101);
        return int(renderer.pixel(50, 50).r);
    };
    EXPECT_EQ(sample("Cube", 0), sample("Reflector", 0));
    world.at(lamp).light = Light { { 1, 1, 1 }, 2 };
    EXPECT_GT(sample("Reflector", 0), sample("Cube", 0) + 25);
    EXPECT_NEAR(sample("Reflector", 3), sample("Cube", 3), 1);
    world.at(lamp).light->halfAngle = 20;
    int inside = sample("Reflector", 0);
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
static void checkMouseRelease(Simulation& session, const SampleFn& sample, Desktop& desktop, const MoveFn& move, const FocusFn& focus)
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
    checkMouseRelease(session, sample, desktop, move, focus);
}

/// @brief Check camera priority for mouse look.
/// @details Changes camera visibility and ancestry to exercise the first visible camera rule.
TEST(MouseLook, OnlyTheFirstVisibleCameraMayRequestCapture)
{
    Registry registry;
    registry.addBehaviour("Look", { }, [](Entity&, const Parameters&, const Step&) { }, MouseMode::Relative);
    World world;
    const Id freeCamera = world.create("free camera");
    world.at(freeCamera).camera = Lens { };
    Id walker = world.create("walker");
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
    auto mesh = std::make_shared<std::vector<Vertex>>(*surface.mesh);
    for (Vertex& vertex : *mesh)
        vertex.opacity = .7f;
    surface.mesh = mesh;
    Frame frame { { { 0, .25f, 1 }, { 0, 0, 0 } }, { { 7, glm::mat4(1), surface } }, { } };
    renderer.render(frame, 65, 65);
    EXPECT_EQ(renderer.pick(32, 32), 7u);
    frame.draws.front().surface.amplitudes.x = .5f;
    frame.draws.front().surface.swell.z = 1.57f;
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
    Id root = world.create("Parent");
    Id child = world.create("Source");
    world.reparent(child, root);
    world.ambience = std::make_shared<const std::vector<float>>(std::initializer_list<float> { .5f, -.5f });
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
    world.at(root).enabled = true;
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

/// @brief Compare native device bytes with float output across block boundaries.
/// @details A malformed buffer must be silenced without consuming the pending cue.
/// Offset the valid output by a byte and guard both ends against stray writes.
TEST(Standalone, DeviceBufferAlignmentAndRecovery)
{
    World world;
    constexpr size_t count = 2051;
    auto samples = std::make_shared<const std::vector<float>>(count - 2, .25f);
    world.sounds = { { 0, samples } };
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
    auto sample = std::make_shared<const std::vector<float>>(1000, .25f);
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
        crossings += block[i - 1] < 0 && block[i] >= 0;
    EXPECT_NEAR(crossings, 3000, 2);
    World world;
    auto impact = std::make_shared<const std::vector<float>>(1, .5f);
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
    int dark = renderer.pixel(32, 32).b;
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
    Draw& draw = frame.draws.front();
    draw.model = glm::mat4(1);
    draw.surface.details = mirror;
    draw.surface.metallic = 1;
    draw.surface.roughness = .05f;
    frame.apertures.x = 1;
    renderer.render(frame, 65, 65);
    EXPECT_GT(renderer.pixel(32, 32).b, 100);
    // A black metal receiver contributes no energy at normal incidence.
    // Opening the second channel can now only brighten the intervening air.
    draw.surface.color = glm::vec3(0);
    draw.surface.details = maps;
    frame.apertures = { 0, 1, 0 };
    renderer.render(frame, 65, 65);
    int clear = renderer.pixel(32, 32).b;
    auto haze = std::make_shared<DetailMaps>(*maps);
    haze->interiors[0].extinction = .1f;
    draw.surface.details = haze;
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
    auto maps = std::make_shared<DetailMaps>();
    maps->size = 1;
    maps->layers.push_back({ { glm::u8vec4(128) }, { glm::u8vec4(128) } });
    Interior& room = maps->interiors.emplace_back();
    room.low = glm::vec3(-3);
    room.high = glm::vec3(3);
    room.faces.assign(6, glm::vec3(1, 0, 0));
    room.daylight.assign(6, glm::vec3(0, 1, 0));
    frame.draws.front().surface.details = maps;
    renderer.render(frame, 65, 65);
    EXPECT_GT(renderer.pixel(32, 32).r, reference.r);
    EXPECT_EQ(renderer.pick(32, 32), 7u);
    checkApertureResponse(renderer, frame, reference);
    checkProjectedDaylight(maps, frame, renderer);
    Interior invalid = room;
    invalid.high.x = -4;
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
    focus.type = SDL_WINDOWEVENT;
    focus.window.event = SDL_WINDOWEVENT_FOCUS_GAINED;
    desktop.handleEvent(focus);
    SDL_Event key { };
    key.type = SDL_KEYDOWN;
    for (SDL_Scancode code : { SDL_SCANCODE_1, SDL_SCANCODE_2, SDL_SCANCODE_3, SDL_SCANCODE_4, SDL_SCANCODE_5, SDL_SCANCODE_6, SDL_SCANCODE_7 }) {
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
    surface.color = glm::vec3(1);
    surface.metallic = 1;
    surface.roughness = .2f;
    auto mesh = std::make_shared<std::vector<Vertex>>();
    for (glm::vec3 p : { glm::vec3(-3, -3, 0), glm::vec3(3, -3, 0), glm::vec3(0, 3, 0) })
        mesh->push_back({ p, { 0, 0, 1 }, glm::vec3(1), 0, 1, { }, 1 });
    surface.mesh = mesh;
    frame.draws.push_back({ 8, glm::mat4(1), surface });
    auto sample = [&](unsigned mask, glm::u8vec4 sky) {
        auto maps = std::make_shared<DetailMaps>();
        maps->size = 1;
        maps->layers = { { { { 128, 128, 128, 255 } }, { { 128, 128, 0, 255 } } }, { { sky }, { { 128, 128, 0, 255 } } } };
        maps->environment = 2;
        maps->reflectiveLayers = mask;
        frame.draws.front().surface.details = maps;
        renderer.render(frame, 65, 65);
        EXPECT_EQ(renderer.pick(32, 32), 8u);
        return renderer.pixel(32, 32);
    };
    glm::u8vec4 red(128, 0, 0, 255), blue(0, 0, 128, 255);
    EXPECT_GT(sample(1, red).r, sample(1, blue).r + 50);
    EXPECT_EQ(sample(0, red), sample(0, blue));
    DetailMaps broken = *frame.draws.front().surface.details;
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
    surface.color = glm::vec3(0);
    surface.metallic = 1;
    auto vertices = std::make_shared<std::vector<Vertex>>();
    for (glm::vec3 p : { glm::vec3(-4, -4, 0), glm::vec3(4, -4, 0), glm::vec3(0, 4, 0) })
        vertices->push_back({ p, { 0, 0, 1 } });
    surface.mesh = vertices;
    auto maps = std::make_shared<DetailMaps>();
    maps->size = 1;
    maps->layers.push_back({ { glm::u8vec4(128) }, { glm::u8vec4(128) } });
    Interior& room = maps->interiors.emplace_back();
    room.low = { -4, -2, 0 };
    room.high = { 4, 2, 32 };
    room.extinction = .007f;
    constexpr int n = 256;
    room.resolution = n;
    room.faces.assign(6 * n * n, glm::vec3(0));
    room.daylight = room.faces;
    for (int row = 144; row < 160; ++row)
        for (int x = 0; x < n; ++x)
            room.daylight[3 * n * n + row * n + x].y = 7;
    surface.details = maps;
    frame.draws.push_back({ 7, glm::mat4(1), surface });
    frame.apertures.y = 1;
    int previous = 0, largest = 0;
    for (int step = 0; step <= 80; ++step) {
        frame.view.eye = { 0, 0, 24.f - step * .1f };
        renderer.render(frame, 33, 33);
        int blue = renderer.pixel(16, 16).b;
        if (!step)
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
    room.ceilingBlend.assign(32 * 32, .5f);
    for (float bad : { -.1f, 1.1f, std::numeric_limits<float>::quiet_NaN() }) {
        room.ceilingBlend.front() = bad;
        EXPECT_THROW(maps->validate(), std::invalid_argument);
    }
    for (int i = 0; i < 32 * 32; ++i)
        room.ceilingBlend[i] = i % 32 < 16 ? .5f : 0.f;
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
    frame.view = View { { 0, 4, 0 }, { 0, 0, 0 }, { 0, 0, -1 } };
    auto vertices = std::make_shared<std::vector<Vertex>>();
    for (glm::vec3 p : { glm::vec3(-5, 0, -5), glm::vec3(0, 0, 5), glm::vec3(5, 0, -5) })
        vertices->push_back({ p, { 0, 1, 0 } });
    Surface surface;
    surface.mesh = vertices;
    surface.color = glm::vec3(.6f);
    auto maps = std::make_shared<DetailMaps>();
    maps->size = 1;
    maps->layers.push_back({ { glm::u8vec4(128) }, { glm::u8vec4(128) } });
    Interior& room = maps->interiors.emplace_back();
    room.low = { -2, -2, -2 };
    room.high = { 2, 0, 2 };
    room.resolution = 32;
    room.faces.assign(6 * 32 * 32, glm::vec3(.02f));
    checkCeilingMask(room, maps);
    surface.details = maps;
    frame.draws.push_back({ 9, glm::mat4(1), surface });
    auto read = [&](float y, float x) {
        frame.view.eye.x = frame.view.target.x = x;
        frame.draws.front().model[3].y = y;
        renderer.render(frame, 33, 33);
        EXPECT_EQ(renderer.pick(16, 16), 9u);
        return int(renderer.pixel(16, 16).g);
    };
    int outside = read(.01f, -1);
    int inside = read(-1, -1);
    EXPECT_GT(outside, inside + 40);
    EXPECT_NEAR(read(-.01f, 1), inside, 2);
    int previous = outside, jump = 0;
    for (int tick = 0; tick <= 60; ++tick) {
        int current = read(-tick / 60.f, -1);
        jump = std::max(jump, std::abs(current - previous));
        previous = current;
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
    surface.color = glm::vec3(.6f);
    auto maps = std::make_shared<DetailMaps>();
    maps->size = 1;
    maps->layers.push_back({ { glm::u8vec4(128) }, { glm::u8vec4(128) } });
    maps->interiors.resize(2);
    Interior& upper = maps->interiors[0];
    Interior& lower = maps->interiors[1];
    upper.low = { -2, 0, -2 };
    upper.high = { 2, 2, 2 };
    upper.faces.assign(6, glm::vec3(.15f));
    lower.low = { -2, -3, -2 };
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
    int outside = read(-.5f);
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
    lower.high.y = .1f;
    EXPECT_THROW(maps->validate(), std::invalid_argument);
    lower.high.y = -1;
    lower.blendBelow = 1;
    EXPECT_THROW(maps->validate(), std::invalid_argument);
}

/// @brief Check sky directions.
/// @details Compare directional lighting at night and under cloud.
/// @param frame Frame for the current operation.
/// @param renderer Renderer for the active graphics context.
static void checkSkyDirections(Frame& frame, Renderer& renderer)
{
    for (float x : { -.1f, .1f }) {
        frame.view.eye = { x, -.2f, 0 };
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
static void checkSkyFill(const std::shared_ptr<DetailMaps>& maps, Frame& frame, Renderer& renderer, const std::shared_ptr<std::vector<Vertex>>& mesh)
{
    auto covered = std::make_shared<DetailMaps>(*maps);
    covered->cloudCover = 1;
    frame.draws.front().surface.details = covered;
    renderer.render(frame, 201, 201);
    EXPECT_LT(renderer.pixel(100, 100).r, 245);
    EXPECT_GT(renderer.pixel(155, 100).r, 120);
    EXPECT_EQ(renderer.pick(100, 100), 42u);
    frame.draws.front().surface.details = maps;
    auto plain = std::make_shared<std::vector<Vertex>>(*mesh);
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
    int studio = renderer.pixel(100, 100).r;
    auto dim = std::make_shared<DetailMaps>(*maps);
    frame.draws.front().surface.details = covered;
    renderer.render(frame, 201, 201);
    EXPECT_GT(renderer.pixel(100, 100).r, studio);
    dim->diffuseFill = .55f;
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
    auto group = std::make_shared<Downlights>();
    group->energy = { 30, 5, 0 };
    for (int i = 1; i <= 12; ++i)
        group->positions.push_back({ 0, 3, i * 4 });
    group->positions.push_back({ 0, 3, 0 });
    frame.draws.front().surface.downlights = group;
    frame.draws.front().surface.weather = Weather { .night = 1 };
    renderer.render(frame, 201, 201);
    int dark = renderer.pixel(100, 100).r;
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
    frame.view.eye = { 0, 1, 0 };
    frame.view.target = { 0, 0, 0 };
    frame.view.up = { 0, 0, -1 };
    auto direct = std::make_shared<DetailMaps>(*maps);
    direct->diffuseFill = 0;
    frame.draws.front().surface.details = direct;
    renderer.render(frame, 201, 201);
    int sunny = renderer.pixel(100, 100).r;
    checkShadowReassignment(frame, renderer);
    frame.view.eye = { 0, 1, 0 };
    frame.draws.front().surface.downlights.reset();
    frame.draws.front().surface.weather.reset();
    auto muted = std::make_shared<DetailMaps>(*direct);
    muted->cloudCover = 1;
    frame.draws.front().surface.details = muted;
    renderer.render(frame, 201, 201);
    EXPECT_LT(renderer.pixel(100, 100).r, sunny - 5);
    frame.view.eye.y = 1000;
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
    auto maps = std::make_shared<DetailMaps>();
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
    maps->skyLayer = 0;
    EXPECT_THROW(maps->validate(), std::invalid_argument);
    maps->cloudCover = 0;
    maps->skyLayer = 1;
    maps->diffuseFill = -1;
    EXPECT_THROW(maps->validate(), std::invalid_argument);
    maps->diffuseFill = 1;
    auto mesh = std::make_shared<std::vector<Vertex>>(*registry.mesh("Plane"));
    for (Vertex& vertex : *mesh) {
        vertex.detail = 1;
        vertex.unlit = std::nextafter(1.f, 0.f); // Allow for interpolation rounding on the dome.
    }
    Frame frame;
    Surface surface;
    surface.mesh = mesh;
    surface.details = maps;
    surface.color = glm::vec3(.4f);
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
    RainCell& road = field.cells[0];
    RainCell& gutter = field.cells[1];
    road = { 10, 12, 3, 0 };
    gutter.elevation = 9.99f;
    EXPECT_TRUE(field.sheltered({ .25f, 11, .25f }));
    EXPECT_FALSE(field.sheltered({ .25f, 12, .25f }));
    EXPECT_FALSE(field.sheltered({ -.01f, 11, .25f }));
    EXPECT_THROW(field.advance(-1, 0), std::invalid_argument);
    EXPECT_EQ(road.water, 3);
    field.advance(0, 0);
    EXPECT_GT(gutter.water, 0);
    EXPECT_NEAR(road.water + gutter.water, 3, .0001f);
    EXPECT_EQ(field.cells[RainField::side].water, 0);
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
static void checkWetGround(const std::shared_ptr<DetailMaps>& maps, Frame& frame, Surface& item, Renderer& renderer, const std::shared_ptr<DetailMaps>& excluded)
{
    // Keep the patch between the airborne rain planes at X and Z = ±2 m.
    auto pooled = std::make_shared<DetailMaps>(*maps);
    pooled->puddleLayers = 2;
    frame.draws.front().model[0][0] = frame.draws.front().model[2][2] = 4;
    frame.view.eye.y = .85f;
    frame.view.verticalFov = 94;
    auto ground = [&](float rain, float water, float phase) {
        item.weather = Weather { 1, rain, water, phase };
        renderer.render(frame, 101, 101);
        EXPECT_EQ(renderer.pick(50, 50), 42u);
        std::vector<int> pixels;
        for (int y = 6; y < 96; y += 3)
            for (int x = 6; x < 96; x += 3)
                pixels.push_back(renderer.pixel(x, y).r);
        return pixels;
    };
    item.details = maps;
    std::vector<int> film = ground(0, 1, 0);
    std::vector<int> bare = ground(0, 0, 0);
    EXPECT_EQ(ground(1, 1, 0), ground(1, 1, .23f));
    item.details = pooled;
    EXPECT_EQ(bare, ground(0, 0, 0));
    EXPECT_NE(film, ground(0, 1, 0));
    EXPECT_EQ(ground(0, 1, 0), ground(0, 1, .23f));
    EXPECT_NE(ground(1, 1, 0), ground(1, 1, .23f));
    auto field = std::make_shared<RainField>();
    field->origin = { -32, -32 };
    for (RainCell& cell : field->cells) {
        cell.cover = 15; // Cover the full rain sampling distance even on upward rays.
        cell.water = 2;
    }
    item.rainField = field;
    EXPECT_EQ(bare, ground(0, 1, .23f));
    EXPECT_EQ(ground(1, 1, 0), ground(1, 1, .23f));
    frame.draws.front().model = glm::mat4(1);
    item.details = excluded;
}

/// @brief Check rain sky.
/// @details Compare rain visibility with different cover and foreground depth.
/// @param mesh Geometry used for this operation.
/// @param item Updated item.
/// @param frame Frame for the current operation.
/// @param renderer Renderer for the active graphics context.
static void checkRainSky(const std::shared_ptr<std::vector<Vertex>>& mesh, Surface& item, Frame& frame, Renderer& renderer)
{
    auto sky = std::make_shared<std::vector<Vertex>>(*mesh);
    for (Vertex& vertex : *sky) {
        vertex.detail = 1;
        vertex.unlit = 1;
        vertex.position = { vertex.position.x * 60, vertex.position.z * 60, -20 };
    }
    item.mesh = sky;
    item.color = glm::vec3(.15f);
    frame.view = { { 0, 0, 0 }, { 0, 0, -1 }, { 0, 1, 0 }, 60 };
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
    auto canopy = std::make_shared<RainField>();
    canopy->origin = { -32, -32 };
    for (RainCell& cell : canopy->cells)
        cell.canopy = 15;
    item.rainField = canopy;
    std::vector<int> partial = sample(0);
    EXPECT_NE(partial, first);
    EXPECT_NE(partial, sample(.17f));
    item.rainField.reset();
    EXPECT_NE(first, sample(.17f));
    EXPECT_EQ(first, sample(0));
    // A surface closer than the near rain fade must occlude every streak.
    frame.view.eye.z = -19.8f;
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
    auto maps = std::make_shared<DetailMaps>();
    maps->size = 1;
    maps->skyLayer = 1;
    maps->layers.resize(2);
    for (DetailLayer& layer : maps->layers) {
        layer.colour.push_back({ 128, 128, 128, 255 });
        layer.response.push_back({ 128, 128, 0, 255 });
    }
    maps->wetLayers = 4;
    EXPECT_THROW(maps->validate(), std::invalid_argument);
    maps->wetLayers = 2;
    maps->puddleLayers = 1;
    EXPECT_THROW(maps->validate(), std::invalid_argument);
    maps->puddleLayers = 0;
    maps->validate();
    auto mesh = std::make_shared<std::vector<Vertex>>(*registry.mesh("Plane"));
    for (Vertex& vertex : *mesh)
        vertex.detail = 2;
    Frame frame;
    frame.view.eye = { 0, 1, 0 };
    frame.view.target = { 0, 0, 0 };
    frame.view.up = { 0, 0, -1 };
    Surface surface;
    surface.mesh = mesh;
    surface.details = maps;
    surface.color = glm::vec3(.85f);
    surface.roughness = 1;
    frame.draws.push_back({ 42, glm::mat4(1), surface });
    Surface& item = frame.draws.front().surface;
    item.weather = Weather { 1 };
    renderer.render(frame, 101, 101);
    int dry = renderer.pixel(50, 50).r;
    item.weather->wetness = 1;
    renderer.render(frame, 101, 101);
    EXPECT_LT(renderer.pixel(50, 50).r, dry - 5);
    auto excluded = std::make_shared<DetailMaps>(*maps);
    excluded->wetLayers = 0;
    item.details = excluded;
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
    auto mesh = std::make_shared<std::vector<Vertex>>();
    for (glm::vec3 p : { glm::vec3(-3, -3, 0), glm::vec3(3, -3, 0), glm::vec3(0, 3, 0) })
        mesh->push_back({ p, { 0, 0, 1 }, glm::vec3(.8f), 1, .999f, glm::vec2(p), 1 });
    surface.mesh = mesh;
    frame.draws.push_back({ 8, glm::mat4(1), surface });
    auto read = [&](unsigned water) {
        auto maps = std::make_shared<DetailMaps>();
        maps->size = 1;
        maps->layers = { { { { 32, 32, 32, 255 } }, { { 128, 128, 0, 255 } } } };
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
        surface.mesh = vertices;
        surface.color = glm::vec3(1);
        return surface;
    };
    frame.draws.push_back({ 1, glm::mat4(1), sheet(40, { 1, 0, 0 }) });
    frame.draws.push_back({ 2, glm::mat4(1), sheet(40.008f, { 0, 1, 0 }) });
    frame.view.up = { 0, 0, -1 };
    for (int samples : { 2, 4, 8 }) {
        renderer.setSamples(samples);
        for (float distance : { 120.f, 350.f }) {
            frame.view.eye = { 2600.3f, 40 + distance, 2150.2f };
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
static void checkFoliageCoverage(Surface& leaf, Renderer& renderer, Frame& frame, const PickFn& pick, std::shared_ptr<DetailMaps>& maps)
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
    leaf.wind = { 1, 0, 1.57f };
    EXPECT_EQ(pick(), 0u);
    leaf.wind = { };
    leaf.foliageFade = { };
    EXPECT_EQ(pick(), 7u);
    leaf.foliageFade = { 0, 7, 2, 6 };
    maps = std::make_shared<DetailMaps>(*maps);
    maps->foliageLayers = 0;
    maps->layers.front().colour.front().a = 0;
    leaf.details = maps;
    leaf.wind = { 1, 0, 1.57f };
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
    auto maps = std::make_shared<DetailMaps>();
    maps->size = 1;
    maps->layers.push_back({ { glm::u8vec4(128, 128, 128, 0) }, { glm::u8vec4(128) } });
    maps->foliageLayers = 2;
    EXPECT_THROW(maps->validate(), std::invalid_argument);
    maps->foliageLayers = 1;
    EXPECT_NO_THROW(maps->validate());
    Surface surface;
    auto vertices = std::make_shared<std::vector<Vertex>>();
    for (glm::vec3 p : { glm::vec3(-.5f, -1, 0), glm::vec3(.5f, -1, 0), glm::vec3(0, 1, 0) })
        vertices->push_back({ p, { 0, 0, 1 }, glm::vec3(1), 0, 1, { .5f, (p.y + 1) * .5f }, 1 });
    surface.mesh = vertices;
    surface.details = maps;
    frame.draws.push_back({ 7, glm::mat4(1), surface });
    auto pick = [&] {
        renderer.render(frame, 65, 65);
        return renderer.pick(32, 32);
    };
    EXPECT_EQ(pick(), 0u);
    maps = std::make_shared<DetailMaps>(*maps);
    maps->layers.front().colour.front().a = 255;
    Surface& leaf = frame.draws.front().surface;
    leaf.details = maps;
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
    int clear = sample();
    auto maps = std::make_shared<DetailMaps>();
    maps->size = 1;
    maps->foliageLayers = 1;
    maps->layers.push_back({ { glm::u8vec4(128, 128, 128, 0) }, { glm::u8vec4(128) } });
    auto vertices = std::make_shared<std::vector<Vertex>>();
    for (glm::vec3 p : { glm::vec3(-.5f, 0, -.5f), glm::vec3(.5f, 0, -.5f), glm::vec3(0, 0, .5f) })
        vertices->push_back({ p, { 0, 1, 0 }, glm::vec3(1), 0, 1, { .5f, 1 }, 1 });
    frame.draws.push_back({ 2, glm::mat4(1), { } });
    frame.draws.back().model[3] = { -1, 1.5f, 0, 1 };
    Surface& leaf = frame.draws.back().surface;
    leaf.mesh = vertices;
    leaf.details = maps;
    EXPECT_EQ(sample(), clear);
    maps = std::make_shared<DetailMaps>(*maps);
    maps->layers[0].colour[0].a = 255;
    leaf.details = maps;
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
static void checkShoreFoam(Frame& frame, const std::shared_ptr<DetailMaps>& maps, const SampleFn& sample, Renderer& renderer)
{
    Surface& water = frame.draws[1].surface;
    water.details = maps;
    auto green = [&](float gap) {
        sample(gap);
        return renderer.pixel(32, 32).g;
    };
    int still = green(.55f);
    Whitewater& flow = water.whitewater.emplace();
    flow.velocity = { 1, 0 };
    EXPECT_GT(green(.55f), still + 4);
    EXPECT_LT(green(2), 5);
    flow.obstacles[0] = { -4, 0, 2 };
    int wake = green(2);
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
    auto maps = std::make_shared<DetailMaps>();
    maps->size = 1;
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
        surface.color = i ? glm::vec3(1, 0, 0) : glm::vec3(0, 0, 1);
        auto mesh = std::make_shared<std::vector<Vertex>>();
        for (glm::vec3 p : { glm::vec3(-4, -4, 0), glm::vec3(4, -4, 0), glm::vec3(0, 4, 0) })
            mesh->push_back({ p, { 0, 0, 1 }, glm::vec3(1), i ? 1.f : .95f, i ? .98f : 1.f, { }, unsigned(i) });
        surface.mesh = mesh;
        if (i)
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
    maps = std::make_shared<DetailMaps>(*maps);
    maps->shoreDepth = 0;
    frame.draws[1].surface.details = maps;
    EXPECT_EQ(sample(.04f), deep);
    maps = std::make_shared<DetailMaps>(*maps);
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
    Id floor = world.create("Terrain");
    world.at(floor).surface = registry.surface("Plane");
    world.at(floor).transform.scale = { 20, 1, 20 };
    const World before = world;
    View view;
    view.eye = { 0, 5, 0 };
    view.up = { 0, 0, -1 };
    Frame frame = extract(world, view);
    UtilityGraph graph { { { 1, { -2, -1, 0 }, "a" }, { 2, { 2, -1, 0 }, "a" }, { 3, { 0, -2, -2 }, "b" }, { 4, { 0, -2, 2 }, "b" } },
        { { 10, 1, 2, { { 0, -.75, 0 } } }, { 11, 3, 4, { } } } };
    UtilityNetwork network(graph);
    const WalkerBarrier wall[] = { { { 1, -1 }, { 1, 1 }, 0, 2, .1f } };
    auto walk = [&] { return slideWalker(wall, { 1.6f, .2f, .2f, 1.8f }, { 0, 0 }, 0, { 2, 0 }); };
    glm::vec2 stop = walk();
    renderer.render(frame, 129, 129);
    EXPECT_EQ(renderer.pick(64, 64), floor);
    glm::u8vec4 ground = renderer.pixel(64, 64);
    InspectionLayer layer = utilityView(network, { { 10, { 100, .3f } }, { 11, { 101, .3f } } }, { { 1, { 102, { .5f, .5f, .5f } } } });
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
