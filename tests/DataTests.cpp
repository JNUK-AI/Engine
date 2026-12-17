#include <engine/Frame.h>
#include <engine/Project.h>
#include <fstream>
#include <gtest/gtest.h>
#include <sstream>
#include <unistd.h>

/** @file Exercises the data contracts shared by the player and editor. */
using namespace Engine;

TEST(Assets, ReadsConvexObjFacesAndRelativeReferences)
{
    std::istringstream source("v 0 0 0\nv 1 0 0\nv 1 1 0\nv 0 1 0\nf -4/1 -3/2 -2/3 -1/4 # quad\n");
    auto mesh = readObj(source);
    ASSERT_EQ(mesh->size(), 6u);
    EXPECT_FLOAT_EQ(mesh->front().normal.z, 1);
}

TEST(Assets, RejectsEmptyMalformedAndDegenerateMeshes)
{
    for (auto face : { "", "f 1 2", "f 1 2 4", "f 1 2 0", "f 1 1 2", "f 1a 2 3", "v nan 0 0", "f -4 -3 -2" }) {
        std::istringstream source(std::string("v 0 0 0\nv 1 0 0\nv 0 1 0\n") + face);
        EXPECT_THROW(readObj(source), std::runtime_error) << face;
    }
}

TEST(Assets, PrimitivesContainFiniteNonzeroNormals)
{
    Registry registry;
    for (auto key : { "Cube", "Sphere", "Plane", "Cylinder" }) {
        auto mesh = registry.mesh(key);
        ASSERT_GT(mesh->size(), 0u);
        EXPECT_EQ(mesh->size() % 3, 0u);
        for (auto& vertex : *mesh)
            EXPECT_NEAR(glm::length(vertex.normal), 1, .0001);
    }
}

/** Owns an isolated project directory for each test. */
class Persistence : public testing::Test {
protected:
    std::filesystem::path root = std::filesystem::temp_directory_path() / ("engine-tests-" + std::to_string(getpid()));
    std::filesystem::path file = root / "test.world";
    Registry registry;
    void SetUp() override { ASSERT_TRUE(std::filesystem::create_directory(root)); }
    void TearDown() override { std::filesystem::remove_all(root); }
};

TEST_F(Persistence, RoundTripHierarchyComponentsAndLinkedAssets)
{
    registry.addBehaviour("Drive", { { "speed", 3 } }, [](Entity&, const Parameters&, const Step&) { });
    World world;
    world.erase(world.create("removed"));
    auto id = world.create("Box: 1");
    auto& original = world.at(id);
    original.surface = registry.surface("Cube");
    original.surface->roughness = .25f;
    original.transform.rotation.x = 43;
    original.camera = Lens { 77 };
    original.light = Light { { 1, .2f, .1f }, 4 };
    original.scripts.push_back(registry.script("Drive"));
    original.scripts.front().parameters.at("speed") = 19;
    auto child = world.create("asset");
    world.reparent(child, id);
    std::ofstream(root / "part.obj") << "v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3\n";
    world.at(child).surface = importObj(root / "part.obj");
    world.at(child).enabled = false;
    saveProject(file, world);
    auto loaded = loadProject(file, registry);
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

TEST_F(Persistence, InvalidFileCannotReplaceLiveWorld)
{
    World live;
    auto id = live.create("keep");
    for (auto data : { "", "version: 97\nentities: []", "version: 1\nentities: [{}", "version: 1\nentities: [{id: 0}]", "version: 1\nentities: [{id: 1, name: A, parent: 1}]" }) {
        std::ofstream(file) << data;
        EXPECT_THROW(live = loadProject(file, registry), std::exception);
        EXPECT_EQ(live.at(id).name, "keep");
    }
}

TEST_F(Persistence, InvalidSavePreservesExistingFile)
{
    World world;
    auto id = world.create("keep");
    saveProject(file, world);
    world.at(id).transform.scale.x = 0;
    EXPECT_THROW(saveProject(file, world), std::exception);
    EXPECT_EQ(loadProject(file, registry).at(id).transform.scale.x, 1);
}

TEST(Extraction, ChoosesVisibleComponentsAndResolvesParents)
{
    Registry registry;
    World world;
    View fallback;
    fallback.eye.x = 10;
    EXPECT_EQ(extract(world, fallback).view.eye.x, 10);
    auto root = world.create("camera");
    world.at(root).camera.emplace();
    world.at(root).transform.position.z = 6;
    auto box = world.create("box");
    world.reparent(box, root);
    world.at(box).surface = registry.surface("Cube");
    world.at(box).light.emplace();
    auto frame = extract(world, fallback);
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

TEST_F(Persistence, RejectsCyclesMissingModulesAndBrokenLinks)
{
    World world;
    auto id = world.create("root");
    auto child = world.create("child");
    world.reparent(child, id);
    saveProject(file, world);
    std::ifstream saved(file);
    std::string contents(std::istreambuf_iterator<char>(saved), { });
    auto pos = contents.find("parent: 0");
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

TEST_F(Persistence, SaveAndLoadEmptyWorld)
{
    saveProject(file, World());
    EXPECT_TRUE(loadProject(file, registry).entities().empty());
}

TEST_F(Persistence, SharedAssetStaysSharedAfterLoad)
{
    World world;
    auto id = world.create("asset");
    std::ofstream(root / "mesh.obj") << "v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3\n";
    world.at(id).surface = importObj(root / "mesh.obj");
    auto other = world.duplicate(id);
    saveProject(file, world);
    auto loaded = loadProject(file, registry);
    EXPECT_EQ(loaded.at(id).surface->mesh, loaded.at(other).surface->mesh);
}
