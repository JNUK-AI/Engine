#include <engine/Document.h>
#include <engine/Simulation.h>
#include <gtest/gtest.h>

/** @file Verifies graph identity, edit transactions and extension dispatch. */
using namespace Engine;

TEST(Hierarchy, StartsEmptyAndComposesLocalTransforms)
{
    World world;
    EXPECT_TRUE(world.entities().empty());
    auto parent = world.create("parent");
    auto child = world.create("child");
    EXPECT_NE(parent, 0u);
    world.at(parent).transform.position.x = 2;
    world.at(parent).transform.rotation.y = 90;
    world.at(child).transform.position.z = 3;
    ASSERT_TRUE(world.reparent(child, parent));
    EXPECT_NEAR(world.matrix(child)[3].x, 5, 0.0001);
    EXPECT_FALSE(world.reparent(parent, child));
    EXPECT_FALSE(world.reparent(parent, parent));
    EXPECT_FALSE(world.reparent(child, 1234));
    EXPECT_EQ(world.parent(child), parent);
    world.at(parent).enabled = false;
    EXPECT_FALSE(world.visible(child));
    EXPECT_TRUE(world.reparent(child, 0));
    EXPECT_TRUE(world.visible(child));
}

TEST(Hierarchy, DuplicateAndRemoveEntireBranch)
{
    World world;
    auto root = world.create("A");
    auto child = world.create("B");
    world.reparent(child, root);
    world.at(child).light.emplace();
    auto copy = world.duplicate(root);
    EXPECT_EQ(world.entities().size(), 4u);
    world.erase(root);
    ASSERT_EQ(world.entities().size(), 2u);
    ASSERT_TRUE(world.contains(copy));
    for (auto& [id, entity] : world.entities()) {
        if (id != copy) {
            EXPECT_EQ(world.parent(id), copy);
            EXPECT_TRUE(entity.light);
        }
    }
    EXPECT_GT(world.create("C"), copy);
}

TEST(Edits, CommitGroupsChangesAndBranchClearsRedo)
{
    Document document;
    auto id = document.draft().create("box");
    document.commit();
    document.markSaved();
    document.draft().at(id).transform.position.x = 2;
    document.draft().at(id).transform.position.x = 4;
    document.commit();
    document.commit();
    EXPECT_TRUE(document.dirty());
    ASSERT_TRUE(document.undo());
    EXPECT_FALSE(document.dirty());
    EXPECT_EQ(document.draft().at(id).transform.position.x, 0);
    ASSERT_TRUE(document.redo());
    EXPECT_EQ(document.draft().at(id).transform.position.x, 4);
    document.undo();
    document.draft().at(id).name = "other";
    document.commit();
    EXPECT_FALSE(document.redo());
}

TEST(Edits, HistoryHasFiniteDepth)
{
    Document document;
    for (int i = 0; i < 72; ++i) {
        document.draft().create("node");
        document.commit();
    }
    for (int i = 0; i < 64; ++i)
        EXPECT_TRUE(document.undo());
    EXPECT_FALSE(document.undo());
    EXPECT_EQ(document.draft().entities().size(), 8u);
}

TEST(Modules, RejectDuplicateAndMissingKeys)
{
    Registry registry;
    auto cube = registry.mesh("Cube");
    ASSERT_TRUE(cube);
    registry.addMesh("External", cube);
    EXPECT_EQ(registry.mesh("External"), cube);
    EXPECT_THROW(registry.addMesh("External", cube), std::invalid_argument);
    EXPECT_THROW(registry.mesh("unknown"), std::out_of_range);
    auto tick = [](Entity&, const Parameters&, const Step&) { };
    registry.addBehaviour("Test", { }, tick);
    EXPECT_THROW(registry.addBehaviour("Test", { }, tick), std::invalid_argument);
}

TEST(SimulationChecks, StatefulInstancesReceiveInputAndResetOnStop)
{
    Registry registry;
    registry.addBehaviour("Test", { { "gain", 2 } }, [n = 0](Entity& entity, const Parameters& p, const Step& step) mutable {
        entity.transform.position.x += ++n * p.at("gain") * step.input.x;
    });
    World world;
    auto id = world.create("one");
    world.at(id).scripts.push_back(registry.script("Test"));
    auto other = world.duplicate(id);
    Simulation simulation;
    simulation.play(world, registry);
    simulation.advance(1.0 / 120, { 1, 0, 0 });
    EXPECT_EQ(simulation.world().at(id).transform.position.x, 0);
    simulation.advance(1.0 / 120, { 1, 0, 0 });
    EXPECT_EQ(simulation.world().at(id).transform.position.x, 2);
    EXPECT_EQ(simulation.world().at(other).transform.position.x, 2);
    simulation.pause(true);
    simulation.advance(1, { 1, 0, 0 });
    EXPECT_EQ(simulation.world().at(id).transform.position.x, 2);
    simulation.step({ 1, 0, 0 });
    EXPECT_EQ(simulation.world().at(id).transform.position.x, 6);
    simulation.stop();
    EXPECT_FALSE(simulation.active());
    EXPECT_EQ(world.at(id).transform.position.x, 0);
    simulation.play(world, registry);
    simulation.advance(1.0 / 60, { 1, 0, 0 });
    EXPECT_EQ(simulation.world().at(id).transform.position.x, 2);
}

TEST(SimulationChecks, BoundsCatchUpAndSkipsDisabledSubtrees)
{
    Registry registry;
    registry.addBehaviour("Counter", { }, [](Entity& e, const Parameters&, const Step&) { ++e.transform.rotation.x; });
    World world;
    auto a = world.create("a");
    world.at(a).scripts.push_back(registry.script("Counter"));
    auto b = world.duplicate(a);
    auto parent = world.create("hidden");
    world.reparent(b, parent);
    world.at(parent).enabled = false;
    Simulation simulation;
    simulation.play(world, registry);
    simulation.advance(-1, { });
    simulation.advance(100, { });
    EXPECT_EQ(simulation.world().at(a).transform.rotation.x, 8);
    EXPECT_EQ(simulation.world().at(b).transform.rotation.x, 0);
}

TEST(WorldSystems, SpawnAndRemoveAreVisibleToTheSameTick)
{
    Registry registry;
    int calls = 0;
    registry.addBehaviour("Count", { }, [&](Entity&, const Parameters&, const Step&) { ++calls; });
    auto script = registry.script("Count");
    registry.addSystem("Lifecycle", [id = Id { 0 }, script](World& world, const Step&) mutable {
        if (!id) {
            id = world.create("new");
            world.at(id).scripts.push_back(script);
        } else
            world.erase(id);
    });
    EXPECT_THROW(registry.addSystem("Lifecycle", [](World&, const Step&) { }), std::invalid_argument);
    Simulation simulation;
    for (int pass = 1; pass <= 2; ++pass) {
        simulation.play(World(), registry);
        simulation.advance(Step::seconds, { });
        EXPECT_EQ(calls, pass);
        EXPECT_EQ(simulation.world().entities().size(), 1u);
        simulation.advance(Step::seconds, { });
        EXPECT_EQ(calls, pass);
        EXPECT_TRUE(simulation.world().entities().empty());
    }
}

TEST(WorldSystems, ParameterChangesPreserveInstanceState)
{
    Registry registry;
    registry.addBehaviour("Accumulate", { { "speed", 1 } }, [n = 0](Entity& e, const Parameters& values, const Step&) mutable {
        e.transform.position.y += ++n * values.at("speed");
    });
    World world;
    auto id = world.create("A");
    world.at(id).scripts.push_back(registry.script("Accumulate"));
    registry.addSystem("Accelerate", [id](World& state, const Step&) { ++state.at(id).scripts[0].parameters.at("speed"); });
    Simulation simulation;
    simulation.play(world, registry);
    simulation.advance(Step::seconds * 2, { });
    EXPECT_EQ(simulation.world().at(id).transform.position.y, 8);
}

TEST(SimulationChecks, EqualElapsedTimeAtDifferentDisplayRates)
{
    Registry registry;
    registry.addBehaviour("Counter", { }, [](Entity& e, const Parameters&, const Step&) { ++e.transform.rotation.x; });
    World world;
    auto id = world.create("counter");
    world.at(id).scripts.push_back(registry.script("Counter"));
    for (int rate : { 24, 30, 50, 60, 72, 90, 120, 144, 165 }) {
        Simulation simulation;
        simulation.play(world, registry);
        for (int frame = 0; frame < rate * 10; ++frame)
            simulation.advance(1.0 / rate, { });
        EXPECT_EQ(simulation.world().at(id).transform.rotation.x, 600) << "Display rate " << rate;
    }
}
