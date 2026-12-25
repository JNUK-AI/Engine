#include <fstream>
#include <gtest/gtest.h>
#include <orion/Frame.h>
#include <orion/Project.h>
#include <orion/Terrain.h>
#include <sstream>
#include <unistd.h>

/// @file
/// @brief Exercises the data contracts shared by the player and editor.

namespace orion::Tests {

/// @brief Import a convex OBJ face.
/// @details Checks triangulation and relative vertex indexing in memory.
TEST(Assets, ReadsConvexObjFacesAndRelativeReferences)
{
    std::istringstream source("v 0 0 0\nv 1 0 0\nv 1 1 0\nv 0 1 0\nf -4/1 -3/2 -2/3 -1/4 # quad\n");
    Mesh mesh = readObj(source);
    ASSERT_EQ(mesh->size(), 6u);
    EXPECT_FLOAT_EQ(mesh->front().normal.z, 1);
}

/// @brief Check invalid OBJ input.
/// @details Exercises empty streams, malformed references and degenerate faces.
TEST(Assets, RejectsEmptyMalformedAndDegenerateMeshes)
{
    for (const char* face : { "", "f 1 2", "f 1 2 4", "f 1 2 0", "f 1 1 2", "f 1a 2 3", "v nan 0 0", "f -4 -3 -2" }) {
        std::istringstream source(std::string("v 0 0 0\nv 1 0 0\nv 0 1 0\n") + face);
        EXPECT_THROW(readObj(source), std::runtime_error) << face;
    }
}

/// @brief Reject invalid polygon boundaries.
/// @details Exercises shapes that cannot be safely triangulated as a convex fan.
TEST(Assets, RejectsInvalidPolygonsBeforeTriangulation)
{
    const char* points = "v 0 0 0\nv 3 0 0\nv 3 3 0\nv 0 3 0\nv 1 1 0\nv 0 3 1\n";
    for (const char* indices : { "1 2 5 4", "1 3 2 4", "1 2 3 6", "1 2 3 4 2 3 4" }) {
        SCOPED_TRACE(indices);
        std::istringstream source(std::string(points) + "f " + indices);
        EXPECT_THROW(readObj(source), std::runtime_error);
    }
    std::istringstream malformed("v 0 0 0\nv 1 0 0\nv 0 1 0oops\nf 1 2 3");
    EXPECT_THROW(readObj(malformed), std::runtime_error);
    std::istringstream star("v 0 3 0\nv 3 1 0\nv 2 -2 0\nv -2 -2 0\nv -3 1 0\nf 1 3 5 2 4");
    EXPECT_THROW(readObj(star), std::runtime_error);
    std::istringstream straightEdge("v 0 0 0\nv 1 0 0\nv 2 0 0\nv 2 2 0\nv 0 2 0\nf 1 2 3 4 5");
    EXPECT_EQ(readObj(straightEdge)->size(), 6u);
}

/// @brief Check normal generation at different scales.
/// @details Compares winding and unit length across extreme coordinate magnitudes.
TEST(Assets, PreservesWindingAndUnitNormalsAcrossCoordinateScales)
{
    for (const char* size : { "1e-12", "1", "1e12" }) {
        SCOPED_TRACE(size);
        std::stringstream source;
        source << "v 0 0 0\nv " << size << " 0 0\nv " << size << ' ' << size << " 0\nv 0 " << size << " 0\nf 4 3 2 1";
        Mesh mesh = readObj(source);
        ASSERT_EQ(mesh->size(), 6u);
        for (const Vertex& vertex : *mesh)
            EXPECT_FLOAT_EQ(vertex.normal.z, -1);
    }
}

/// @brief Inspect built-in mesh normals.
/// @details Checks primitive vertices for finite directions with nonzero length.
TEST(Assets, PrimitivesContainFiniteNonzeroNormals)
{
    Registry registry;
    for (const char* key : { "Cube", "Sphere", "Plane", "Cylinder" }) {
        Mesh mesh = registry.mesh(key);
        ASSERT_GT(mesh->size(), 0u);
        EXPECT_EQ(mesh->size() % 3, 0u);
        for (const Vertex& vertex : *mesh)
            EXPECT_NEAR(glm::length(vertex.normal), 1, 0.0001);
    }
}

/// @brief Isolate filesystem persistence checks.
/// @details Each test owns a temporary project directory and an independent registry.
class Persistence : public testing::Test {
protected:
    std::filesystem::path root = std::filesystem::temp_directory_path()
        / ("orion-tests-" + std::to_string(getpid())); ///< Isolated test directory.
    std::filesystem::path file = root / "test.world"; ///< Default project destination.
    Registry registry; ///< Definitions used during reload.

    /// @brief Create the fixture directory.
    /// @details Fails the test if a new isolated directory cannot be created.
    void SetUp() override
    {
        ASSERT_TRUE(std::filesystem::create_directory(root));
    }

    /// @brief Clean up fixture files.
    /// @details Removes the temporary directory and the projects and linked assets created inside it.
    void TearDown() override
    {
        std::filesystem::remove_all(root);
    }
};

/// @brief Round-trip an authored scene.
/// @details Reloads hierarchy, components and a linked asset from a temporary project.
TEST_F(Persistence, RoundTripHierarchyComponentsAndLinkedAssets)
{
    registry.addBehaviour("Drive", { { "speed", 3 } }, [](Entity&, const Parameters&, const Step&) { });
    World world;
    world.erase(world.create("removed"));
    Id id                         = world.create("Box: 1");
    Entity& original              = world.at(id);
    original.surface              = registry.surface("Cube");
    original.surface->roughness   = .25f;
    original.transform.rotation.x = 43;
    original.camera               = Lens { 77 };
    original.light                = Light { { 1, .2f, .1f }, 4, 25 };
    original.scripts.push_back(registry.script("Drive"));
    original.scripts.front().parameters.at("speed") = 19;
    Id child                                        = world.create("asset");
    world.reparent(child, id);
    std::ofstream(root / "part.obj") << "v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3\n";
    world.at(child).surface = importObj(root / "part.obj");
    world.at(child).enabled = false;
    saveProject(file, world);
    World loaded = loadProject(file, registry);
    EXPECT_EQ(loaded.at(id), original);
    EXPECT_FALSE(loaded.at(child).enabled);
    EXPECT_EQ(loaded.parent(child), id);
    EXPECT_EQ(loaded.at(child).surface->mesh->size(), 3u);
    EXPECT_GT(loaded.create("new"), child);
    std::ifstream text(file);
    std::stringstream contents;
    contents << text.rdbuf();
    EXPECT_EQ(contents.str().find(root.string()), std::string::npos);
}

/// @brief Protect a live world on load failure.
/// @details Attempts to replace it with a malformed project and checks the original state.
TEST_F(Persistence, InvalidFileCannotReplaceLiveWorld)
{
    World live;
    Id id = live.create("keep");
    for (const char* data : { "", "version: 97\nentities: []", "version: 1\nentities: [{}",
             "version: 1\nentities: [{id: 0}]", "version: 1\nentities: [{id: 1, name: A, parent: 1}]" }) {
        std::ofstream(file) << data;
        EXPECT_THROW(live = loadProject(file, registry), std::exception);
        EXPECT_EQ(live.at(id).name, "keep");
    }
}

/// @brief Protect the destination on validation failure.
/// @details Attempts an invalid save over an existing file and checks its contents.
TEST_F(Persistence, InvalidSavePreservesExistingFile)
{
    World world;
    Id id = world.create("keep");
    saveProject(file, world);
    world.at(id).light = Light { };
    for (float angle : { 0.f, 90.f, 181.f }) {
        world.at(id).light->halfAngle = angle;
        EXPECT_THROW(saveProject(file, world), std::exception);
        EXPECT_FALSE(loadProject(file, registry).at(id).light);
    }
    world.at(id).light->halfAngle = 180;
    saveProject(file, world);
    EXPECT_EQ(loadProject(file, registry).at(id).light->halfAngle, 180);
    world.at(id).transform.scale.x = 0;
    EXPECT_THROW(saveProject(file, world), std::exception);
    EXPECT_EQ(loadProject(file, registry).at(id).transform.scale.x, 1);
}

/// @brief Verify atomic file replacement.
/// @details A hard link retains the old contents while the destination resolves to the new project.
TEST_F(Persistence, PublishReplacesTheDirectoryEntryAndPreservesTheOldFile)
{
    World world;
    Id id = world.create("original");
    saveProject(file, world);
    std::filesystem::path old = root / "previous.world";
    std::filesystem::create_hard_link(file, old);
    world.at(id).name = "updated";
    saveProject(file, world);
    EXPECT_FALSE(std::filesystem::equivalent(file, old));
    EXPECT_EQ(loadProject(old, registry).at(id).name, "original");
    EXPECT_EQ(loadProject(file, registry).at(id).name, "updated");
}

/// @brief Verify replacement lifetime and time validation.
/// @details Existing frame snapshots retain their content after the live transition.
TEST(Extraction, SurfaceReplacement)
{
    World world;
    Registry registry;
    Id id        = world.create("Tile");
    Entity& tile = world.at(id);
    tile.surface = registry.surface("Plane");
    EXPECT_THROW(tile.replaceSurface({ }, -1), std::invalid_argument);
    ASSERT_TRUE(tile.surface);
    tile.replaceSurface(registry.surface("Cube"), .5f);
    EXPECT_THROW(tile.advanceSurface(-1), std::invalid_argument);
    tile.advanceSurface(.25f);
    Frame halfway = extract(world, { });
    ASSERT_EQ(halfway.draws.size(), 2u);
    EXPECT_EQ(halfway.draws[0].id, halfway.draws[1].id);
    EXPECT_EQ(tile.progress, .5f);
    tile.advanceSurface(.25f);
    EXPECT_FALSE(tile.outgoing);
    EXPECT_EQ(extract(world, { }).draws.size(), 1u);
    EXPECT_EQ(halfway.draws.front().surface.key, "Plane");
    tile.replaceSurface({ }, 0);
    EXPECT_TRUE(extract(world, { }).draws.empty());
}

/// @brief Check frame extraction through a hierarchy.
/// @details Exercises inherited visibility and composed transforms for scene components.
TEST(Extraction, ChoosesVisibleComponentsAndResolvesParents)
{
    Registry registry;
    World world;
    View fallback;
    fallback.eye.x = 10;
    EXPECT_EQ(extract(world, fallback).view.eye.x, 10);
    Id root = world.create("camera");
    world.at(root).camera.emplace();
    world.at(root).transform.position.z = 6;
    Id box                              = world.create("box");
    world.reparent(box, root);
    world.at(box).surface = registry.surface("Cube");
    world.at(box).light.emplace();
    Frame frame = extract(world, fallback);
    ASSERT_EQ(frame.draws.size(), 1u);
    EXPECT_EQ(frame.draws[0].id, box);
    EXPECT_EQ(frame.draws[0].model[3].z, 6);
    EXPECT_EQ(frame.view.eye.z, 6);
    EXPECT_EQ(frame.lights.size(), 1u);
    world.at(root).enabled = false;
    EXPECT_TRUE(extract(world, fallback).draws.empty());
    EXPECT_TRUE(extract(world, fallback).lights.empty());
    EXPECT_EQ(extract(world, fallback).view.eye.x, 10);
}

/// @brief Keep a runtime view correction independent of the walking pose.
/// @details Apply a world-space quarter turn about Z after the camera's yaw.
TEST(Extraction, RotateAboutEye)
{
    World world;
    Entity& camera              = world.at(world.create("Look"));
    camera.transform.position   = { 1, 2, 3 };
    camera.transform.rotation.y = 90;
    camera.camera.emplace();
    camera.camera->viewRotation = glm::mat3(0, 1, 0, -1, 0, 0, 0, 0, 1);
    View view                   = extract(world, { }).view;
    EXPECT_EQ(view.eye, camera.transform.position);
    EXPECT_NEAR(view.target.y, 1, 0.0001);
    EXPECT_NEAR(view.up.x, -1, 0.0001);
    EXPECT_EQ(camera.transform.rotation.z, 0);
    EXPECT_EQ(extract(world, View(), false).view.up, View().up);
}

/// @brief Check frame ownership and camera conventions.
/// @details Examines geometry lifetime, vertical field of view and negative-Z projection.
TEST(Extraction, FrameRetainsGeometryAndUsesVerticalDegreesAndNegativeZ)
{
    World world;
    Id id                             = world.create("camera");
    world.at(id).camera               = Lens { 90 };
    world.at(id).transform.rotation.y = 90;
    Id second                         = world.create("second");
    world.at(second).camera           = Lens { 45 };
    world.at(second).surface          = Registry().surface("Cube");
    Frame frame                       = extract(world, { });
    world.erase(second);
    ASSERT_EQ(frame.draws.size(), 1u);
    ASSERT_TRUE(frame.draws.front().surface.mesh);
    EXPECT_EQ(frame.draws.front().surface.mesh->size(), 36u);
    EXPECT_NEAR(frame.view.target.x, -1, 0.0001);
    EXPECT_NEAR(frame.view.target.z, 0, 0.0001);
    glm::mat4 projection = frame.view.projection(2);
    EXPECT_NEAR(projection[0][0], 0.5f, 0.0001);
    EXPECT_NEAR(projection[1][1], 1, 0.0001);
    EXPECT_EQ(extract(world, View(), false).view.verticalFov, View().verticalFov);
}

/// @brief Reject unresolved project dependencies.
/// @details Exercises cyclic hierarchy data, unavailable modules and broken asset links.
TEST_F(Persistence, RejectsCyclesMissingModulesAndBrokenLinks)
{
    World world;
    Id id    = world.create("root");
    Id child = world.create("child");
    world.reparent(child, id);
    saveProject(file, world);
    std::ifstream saved(file);
    std::string contents(std::istreambuf_iterator<char>(saved), { });
    size_t pos = contents.find("parent: 0");
    ASSERT_NE(pos, std::string::npos);
    contents.replace(pos, 9, "parent: 2");
    std::ofstream(file) << contents;
    EXPECT_THROW(loadProject(file, registry), std::runtime_error);

    world.at(id).scripts.push_back({ "Unknown", { } });
    saveProject(file, world);
    EXPECT_THROW(loadProject(file, registry), std::exception);
    world.at(id).scripts.clear();
    std::ofstream(root / "mesh.obj") << "v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3\n";
    world.at(id).surface = importObj(root / "mesh.obj");
    saveProject(file, world);
    std::filesystem::remove(root / "mesh.obj");
    EXPECT_THROW(loadProject(file, registry), std::runtime_error);
}

/// @brief Round-trip a blank project.
/// @details Checks that loading an empty world leaves the entity table empty.
TEST_F(Persistence, SaveAndLoadEmptyWorld)
{
    saveProject(file, World());
    EXPECT_TRUE(loadProject(file, registry).entities().empty());
}

/// @brief Preserve shared OBJ storage.
/// @details Checks that repeated references resolve to the same mesh after a reload.
TEST_F(Persistence, SharedAssetStaysSharedAfterLoad)
{
    World world;
    Id id = world.create("asset");
    std::ofstream(root / "mesh.obj") << "v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3\n";
    world.at(id).surface = importObj(root / "mesh.obj");
    Id other             = world.duplicate(id);
    saveProject(file, world);
    World loaded = loadProject(file, registry);
    EXPECT_EQ(loaded.at(id).surface->mesh, loaded.at(other).surface->mesh);
}

/// @brief Preserve current runtime openings in the extracted submission.
/// @details Later world changes must leave earlier frames untouched.
TEST(Extraction, Apertures)
{
    World world;
    world.apertures = { .5f, .3f, 1 };
    Frame frame     = extract(world, { });
    world.apertures = { };
    EXPECT_EQ(frame.apertures, glm::vec3(.5f, .3f, 1));
}

/// @brief Shift the runtime eye without changing the player pose or aim.
/// @details Eye lift is vertical in world space even with a pitched camera.
TEST(Extraction, EyeLift)
{
    World world;
    Entity& camera              = world.at(world.create("Walker"));
    camera.transform.rotation.x = 25;
    camera.camera.emplace();
    View before            = extract(world, { }).view;
    camera.camera->eyeLift = .12f;
    View after             = extract(world, { }).view;
    EXPECT_EQ(after.eye, before.eye + glm::vec3(0, .12f, 0));
    EXPECT_EQ(after.target, before.target + glm::vec3(0, .12f, 0));
    EXPECT_EQ(camera.transform.position, before.eye);
}

/// @brief Extend the view only for active distant skies.
/// @details Check default and hidden skies and reject nonfinite ranges.
TEST(TransmissionScenery, SkyRange)
{
    World world;
    Id sky        = world.create("Distant sky");
    auto details  = std::make_shared<DetailMaps>();
    details->size = 1;
    details->layers.push_back({ { { 0, 0, 0, 255 } }, { { 128, 128, 0, 255 } } });
    details->skyLayer = 1;
    details->skyRange = 7500;
    Surface surface;
    surface.details       = details;
    world.at(sky).surface = surface;
    EXPECT_EQ(extract(world, { }).view.clipDistance, 7500);
    world.at(sky).enabled = false;
    EXPECT_EQ(extract(world, { }).view.clipDistance, View::farPlane);
    details->skyRange = std::numeric_limits<float>::infinity();
    EXPECT_THROW(details->validate(), std::invalid_argument);
    details->skyRange = 0;
    EXPECT_NO_THROW(details->validate());
}

/// @brief Isolate synthetic terrain files.
/// @details Reuse the temporary project directory for each check.
class TerrainPaging : public Persistence { };

/// @brief Reject missing files and directories before mapping a raster.
/// @details A later valid mapping and its shared copy must remain readable.
TEST_F(TerrainPaging, FileRecovery)
{
    EXPECT_THROW(Terrain(file, { }, { 1, 1 }, 1), std::invalid_argument);
    EXPECT_THROW(Terrain(root, { }, { 1, 1 }, 1), std::invalid_argument);
    std::ofstream(file, std::ios::binary).write("\x64\0\x07\0\0\0\0\0\0\0\0\0", 12);
    const Terrain grid(file, { }, { 1, 1 }, 1);
    const Terrain copy = grid;
    EXPECT_FLOAT_EQ(copy.height({ 0, 0 }), 1);
    EXPECT_EQ(grid.cover({ 0, 0 }), 7u);
}

/// @brief Exercise projected sampling, tile selection and invalid input.
/// @details A raised southeast vertex identifies the grid diagonal. The first
/// vertex below sea level checks signed decoding and the negative origin.
TEST_F(TerrainPaging, OffsetGrid)
{
    std::ofstream(file, std::ios::binary).write("\x9c\xff\x01\x64\0\x02\0\0\x03\x90\x01\x04", 12);
    Terrain grid(file, { -30, 17 }, { 10, 10 }, 10);
    EXPECT_FLOAT_EQ(grid.height({ -30, 17 }), -1);
    EXPECT_FLOAT_EQ(grid.height({ -25, 22 }), 1.5f);
    EXPECT_FLOAT_EQ(grid.height({ -20, 27 }), 4);
    EXPECT_EQ(grid.cover({ -20, 17 }), 2u);
    EXPECT_EQ(grid.cover({ -30, 27 }), 3u);
    EXPECT_EQ(grid.spacing({ -35, 40 }, { -100, 0 }, 100, { 10, 50 }, 20), 10);
    EXPECT_EQ(grid.spacing({ 25, 40 }, { -100, 0 }, 100, { 10, 50 }, 20), 20);
    EXPECT_EQ(grid.spacing({ 60, 40 }, { -100, 0 }, 100, { 10, 50 }, 20), 0);
    EXPECT_THROW(Terrain(file, { }, { 15, 10 }, 10), std::invalid_argument);
    EXPECT_THROW(Terrain(file, { }, { 20, 10 }, 10), std::invalid_argument);
    EXPECT_THROW(Terrain(file, { }, { 10, 10 }, 0), std::invalid_argument);
    EXPECT_FLOAT_EQ(grid.height({ -20, 17 }), 1);
}

/// @brief Keep foot support on a stitched triangle fan.
/// @details Exercise a raised edge sample, interpolation and the unchanged
/// regular surface beyond the fan. Reverse the edge to check orientation.
TEST_F(TerrainPaging, SharedEdge)
{
    std::array<float, 3> levels { 0, 6, 2 };
    glm::vec3 centre(-4, 2, 8);
    EXPECT_EQ(Terrain::fanHeight({ -4, 6 }, centre, { -5, 6 }, { -3, 6 }, levels), 6);
    EXPECT_EQ(Terrain::fanHeight({ -4, 7 }, centre, { -5, 6 }, { -3, 6 }, levels), 4);
    EXPECT_EQ(Terrain::fanHeight({ -4.5f, 6 }, centre, { -3, 6 }, { -5, 6 }, levels), 4);
    EXPECT_FALSE(Terrain::fanHeight({ -3, 7 }, centre, { -5, 6 }, { -3, 6 }, levels));
    EXPECT_FALSE(Terrain::fanHeight({ -4, 9 }, centre, { -5, 6 }, { -3, 6 }, levels));
}

}
