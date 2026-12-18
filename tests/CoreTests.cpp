#include <engine/Character.h>
#include <engine/Document.h>
#include <engine/MeshBuilder.h>
#include <engine/Navigation.h>
#include <engine/Simulation.h>
#include <gtest/gtest.h>

/// @file
/// @brief Verifies graph identity, edit transactions and extension dispatch.
using namespace Engine;

/// @brief Check the initial world and hierarchy.
/// @details Builds parent links and exercises transform composition from an empty world.
TEST(Hierarchy, StartsEmptyAndComposesLocalTransforms)
{
    World world;
    EXPECT_TRUE(world.entities().empty());
    Id parent = world.create("parent");
    Id child = world.create("child");
    EXPECT_NE(parent, 0u);
    EXPECT_THROW(world.create("zero", 0), std::invalid_argument);
    EXPECT_THROW(world.create("duplicate", child), std::invalid_argument);
    EXPECT_EQ(world.at(child).name, "child");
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

/// @brief Verify subtree operations.
/// @details Clones a branch, removes the original and checks the surviving identities and parent links.
TEST(Hierarchy, DuplicateAndRemoveEntireBranch)
{
    World world;
    Id root = world.create("A");
    Id child = world.create("B");
    world.reparent(child, root);
    world.at(child).light.emplace();
    Id copy = world.duplicate(root);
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

/// @brief Verify local transform order.
/// @details Applies unequal scales and three quarter turns to a point before translation.
TEST(Hierarchy, LocalPoseScalesThenRotatesXYZInDegreesThenTranslates)
{
    Transform pose { { 10, 20, 30 }, { 90, 90, 90 }, { 2, 3, 4 } };
    // (2, 6, 12) -> (2, -12, 6) -> (6, -12, -2) -> (12, 6, -2).
    glm::vec4 result = pose.matrix() * glm::vec4(1, 2, 3, 1);
    EXPECT_NEAR(result.x, 22, .0001);
    EXPECT_NEAR(result.y, 26, .0001);
    EXPECT_NEAR(result.z, 28, .0001);
}

/// @brief Check gesture-level history.
/// @details Groups changes at commit and verifies a new branch clears future snapshots.
TEST(Edits, CommitGroupsChangesAndBranchClearsRedo)
{
    Document document;
    Id id = document.draft().create("box");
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

/// @brief Exercise the history depth limit.
/// @details Commits more gestures than the undo buffer can retain.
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
    for (int i = 0; i < 64; ++i)
        ASSERT_TRUE(document.redo());
    EXPECT_FALSE(document.redo());
    EXPECT_EQ(document.draft().entities().size(), 72u);
}

/// @brief Check registry key errors.
/// @details Exercises duplicate registration and lookup of absent definitions.
TEST(Modules, RejectDuplicateAndMissingKeys)
{
    Registry registry;
    Mesh cube = registry.mesh("Cube");
    ASSERT_TRUE(cube);
    registry.addMesh("External", cube);
    EXPECT_EQ(registry.mesh("External"), cube);
    EXPECT_THROW(registry.addMesh("External", cube), std::invalid_argument);
    EXPECT_THROW(registry.mesh("unknown"), std::out_of_range);
    auto tick = [](Entity&, const Parameters&, const Step&) { };
    registry.addBehaviour("Test", { }, tick);
    EXPECT_THROW(registry.addBehaviour("Test", { }, tick), std::invalid_argument);
}

/// @brief Check callback state across sessions.
/// @details Supplies input to stateful instances and checks their reset after stopping.
TEST(SimulationChecks, StatefulInstancesReceiveInputAndResetOnStop)
{
    Registry registry;
    registry.addBehaviour("Test", { { "gain", 2 } }, [n = 0](Entity& entity, const Parameters& p, const Step& step) mutable {
        entity.transform.position.x += ++n * p.at("gain") * step.input.x;
    });
    World world;
    Id id = world.create("one");
    world.at(id).scripts.push_back(registry.script("Test"));
    Id other = world.duplicate(id);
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

/// @brief Check catch-up and hierarchy filtering.
/// @details Exercises a long frame and verifies disabled branches receive no updates.
TEST(SimulationChecks, BoundsCatchUpAndSkipsDisabledSubtrees)
{
    Registry registry;
    registry.addBehaviour("Counter", { }, [](Entity& e, const Parameters&, const Step&) { ++e.transform.rotation.x; });
    World world;
    Id a = world.create("a");
    world.at(a).scripts.push_back(registry.script("Counter"));
    Id b = world.duplicate(a);
    Id parent = world.create("hidden");
    world.reparent(b, parent);
    world.at(parent).enabled = false;
    Simulation simulation;
    simulation.play(world, registry);
    simulation.advance(-1, { });
    simulation.advance(100, { });
    EXPECT_EQ(simulation.world().at(a).transform.rotation.x, 8);
    EXPECT_EQ(simulation.world().at(b).transform.rotation.x, 0);
}

/// @brief Resume a paused simulation.
/// @details Checks that the runtime world, elapsed time and callback state survive a second Play request.
TEST(SimulationChecks, PlayResumesThePausedWorldClockAndCallbacks)
{
    Registry registry;
    registry.addBehaviour("Clock", { }, [count = 0](Entity& entity, const Parameters&, const Step& step) mutable {
        entity.transform.position = { ++count, step.time, step.input.x };
    });
    World draft;
    Id id = draft.create("probe");
    draft.at(id).scripts.push_back(registry.script("Clock"));
    Simulation session;
    session.play(draft, registry);
    session.advance(1.5 / 60, { 1, 0, 0 });
    session.pause(true);
    session.advance(1, { });
    session.step({ -1, 0, 0 });
    session.play(draft, registry);
    EXPECT_FALSE(session.paused());
    EXPECT_THROW(session.play(draft, registry), std::logic_error);
    EXPECT_EQ(session.world().at(id).transform.position.x, 2);
    session.advance(.5 / 60, { .25f, 0, 0 });
    glm::vec3 position = session.world().at(id).transform.position;
    EXPECT_EQ(position.x, 3);
    EXPECT_NEAR(position.y, 2. / 60, 1e-7);
    EXPECT_EQ(position.z, .25f);
    session.stop();
    EXPECT_EQ(draft.at(id).transform.position, glm::vec3(0));
}

/// @brief Verify fixed update ordering.
/// @details Records system and behaviour execution over successive ticks.
TEST(WorldSystems, SystemsRunInRegistrationOrderBeforeBehavioursOnEveryTick)
{
    Registry registry;
    std::string calls;
    registry.addSystem("Z", [&](World&, const Step&) { calls += 'Z'; });
    registry.addSystem("A", [&](World&, const Step&) { calls += 'A'; });
    registry.addBehaviour("Listen", { }, [&](Entity&, const Parameters&, const Step& step) {
        EXPECT_EQ(step.input, glm::vec3(.5f, 0, 0));
        calls += 'B';
    });
    World world;
    Id id = world.create("probe");
    world.at(id).scripts.push_back(registry.script("Listen"));
    Simulation simulation;
    simulation.play(world, registry);
    simulation.advance(2. / 60, { .5f, 0, 0 });
    EXPECT_EQ(calls, "ZABZAB");
}

/// @brief Check system-driven structural changes.
/// @details Creates and removes entities before the same tick dispatches behaviours.
TEST(WorldSystems, SpawnAndRemoveAreVisibleToTheSameTick)
{
    Registry registry;
    int calls = 0;
    registry.addBehaviour("Count", { }, [&](Entity&, const Parameters&, const Step&) { ++calls; });
    Script script = registry.script("Count");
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
        simulation.stop();
        EXPECT_FALSE(simulation.active());
    }
}

/// @brief Preserve callback state when settings change.
/// @details Edits a script’s numeric input while keeping its entity, key and slot.
TEST(WorldSystems, ParameterChangesPreserveInstanceState)
{
    Registry registry;
    registry.addBehaviour("Accumulate", { { "speed", 1 } }, [n = 0](Entity& e, const Parameters& values, const Step&) mutable {
        e.transform.position.y += ++n * values.at("speed");
    });
    World world;
    Id id = world.create("A");
    world.at(id).scripts.push_back(registry.script("Accumulate"));
    registry.addSystem("Accelerate", [id](World& state, const Step&) { ++state.at(id).scripts[0].parameters.at("speed"); });
    Simulation simulation;
    simulation.play(world, registry);
    simulation.advance(Step::seconds * 2, { });
    EXPECT_EQ(simulation.world().at(id).transform.position.y, 8);
}

/// @brief Compare fixed updates across display rates.
/// @details Advances different frame intervals over the same simulated duration.
TEST(SimulationChecks, EqualElapsedTimeAtDifferentDisplayRates)
{
    Registry registry;
    registry.addBehaviour("Counter", { }, [](Entity& e, const Parameters&, const Step&) { ++e.transform.rotation.x; });
    World world;
    Id id = world.create("counter");
    world.at(id).scripts.push_back(registry.script("Counter"));
    for (int rate : { 24, 30, 50, 60, 72, 90, 120, 144, 165 }) {
        Simulation simulation;
        simulation.play(world, registry);
        for (int frame = 0; frame < rate * 10; ++frame)
            simulation.advance(1.0 / rate, { });
        EXPECT_EQ(simulation.world().at(id).transform.rotation.x, 600) << "Display rate " << rate;
    }
}

/// @brief Validate shared detail maps before publishing a registry key.
/// @details Reject mismatched channels, missing layers and invalid UVs. Switching back to a
/// plain mesh must drop the maps while preserving material edits.
TEST(Modules, ValidatesDetailMapsBeforeRegistration)
{
    Registry registry;
    auto mesh = std::make_shared<std::vector<Vertex>>(*registry.mesh("Plane"));
    auto maps = std::make_shared<DetailMaps>();
    maps->size = 2;
    maps->layers.resize(1);
    maps->layers[0].colour.resize(4);
    for (Vertex& v : *mesh)
        v.detail = 1;
    EXPECT_THROW(registry.addMesh("Mapped", mesh), std::invalid_argument);
    EXPECT_THROW(registry.addMesh("Mapped", mesh, maps), std::invalid_argument);
    maps->layers[0].response.resize(4);
    mesh->front().detail = 2;
    EXPECT_THROW(registry.addMesh("Mapped", mesh, maps), std::invalid_argument);
    mesh->front().detail = 0;
    EXPECT_THROW(registry.addMesh("Mapped", mesh, maps), std::invalid_argument);
    mesh->front().detail = 1;
    mesh->front().uv.x = std::numeric_limits<float>::infinity();
    EXPECT_THROW(registry.addMesh("Mapped", mesh, maps), std::invalid_argument);
    mesh->front().uv.x = -3;
    registry.addMesh("Mapped", mesh, maps);
    Surface material = registry.surface("Mapped");
    EXPECT_EQ(material.details, maps);
    material.roughness = .4f;
    registry.setMesh(material, "Cube");
    EXPECT_FALSE(material.details);
    EXPECT_EQ(material.roughness, .4f);
}

/// @brief Reject malformed vertex colours.
/// @details Exercises invalid tint and lighting inputs at mesh registration.
TEST(Modules, RejectsInvalidVertexPaint)
{
    Registry registry;
    auto mesh = std::make_shared<std::vector<Vertex>>(*registry.mesh("Cube"));
    mesh->front().tint.g = -1;
    EXPECT_THROW(registry.addMesh("Bad colour", mesh), std::invalid_argument);
    mesh->front().tint.g = 1;
    mesh->front().unlit = std::numeric_limits<float>::quiet_NaN();
    EXPECT_THROW(registry.addMesh("Bad light", mesh), std::invalid_argument);
}

/// @brief Check opacity validation and retry.
/// @details Reuses a rejected registration key with valid vertex data.
TEST(Modules, ValidatesVertexOpacityWithoutReservingTheKey)
{
    Registry registry;
    auto mesh = std::make_shared<std::vector<Vertex>>(*registry.mesh("Plane"));
    EXPECT_EQ(mesh->front().opacity, 1.f);
    for (float invalid : { -.01f, 1.01f, std::numeric_limits<float>::quiet_NaN() }) {
        mesh->front().opacity = invalid;
        EXPECT_THROW(registry.addMesh("Pane", mesh), std::invalid_argument);
    }
    mesh->front().opacity = 0;
    mesh->back().opacity = .25f;
    EXPECT_NO_THROW(registry.addMesh("Pane", mesh));
}

/// @brief Check look input across short frames.
/// @details Accumulates deltas until simulation advances and checks they are consumed exactly once.
TEST(SimulationChecks, LookAccumulatesAcrossFramesAndIsConsumedOnce)
{
    Registry registry;
    std::vector<Controls> received;
    registry.addSystem("Record", [&](World&, const Step& tick) { received.push_back(tick.controls); });
    Simulation session;
    session.play({ }, registry);
    session.advance(Step::seconds / 2, { }, { { 4, -2 } });
    EXPECT_TRUE(received.empty());
    session.advance(Step::seconds * 1.5, { }, { { 2, 4 }, true });
    ASSERT_EQ(received.size(), 2u);
    for (Controls sample : received) {
        EXPECT_EQ(sample.look, glm::vec2(3, 1));
        EXPECT_TRUE(sample.fast);
    }
    session.advance(Step::seconds / 2, { }, { { 10, 1 } });
    session.pause(true);
    session.advance(1, { }, { { 100, 2 } });
    session.step({ }, { { -1, 4 } });
    EXPECT_EQ(received.back().look, glm::vec2(-1, 4));
    session.pause(false);
    session.advance(Step::seconds, { });
    EXPECT_EQ(received.back().look, glm::vec2(0));
}

/// @brief Deliver accumulated button edges once per simulation batch.
/// @details Short frames retain presses, pause drops them and behaviours see the current system output.
TEST(WorldSystems, ActionEdges)
{
    Registry registry;
    World world;
    std::vector<unsigned> presses;
    registry.addSystem("Actuator", [&](World& live, const Step& step) {
        presses.push_back(step.controls.actions);
        live.apertures.x = .75f;
    });
    registry.addBehaviour("Watch", { }, [](Entity&, const Parameters&, const Step& tick) { EXPECT_FLOAT_EQ(tick.apertures.x, .75f); });
    world.at(world.create("eye")).scripts.push_back(registry.script("Watch"));
    Simulation sim;
    sim.play(world, registry);
    sim.advance(Step::seconds / 2, { }, Controls { .actions = 1 });
    sim.advance(2 * Step::seconds, { }, Controls { .actions = 62 });
    sim.advance(Step::seconds / 4, { }, Controls { .actions = 2 });
    sim.pause(true);
    sim.step({ });
    EXPECT_EQ(presses, (std::vector<unsigned> { 63, 0, 0 }));
    EXPECT_FLOAT_EQ(world.apertures.x, 0);
}

/// @brief Compose primitives without a project extension.
/// @details Check translation, winding, tint and independent reuse after releasing a mesh.
TEST(Modules, PrimitiveAssemblies)
{
    MeshBuilder<> part, assembly;
    glm::vec3 red(1, 0, 0);
    part.box(red, glm::vec3(0), glm::vec3(2));
    assembly.append(part, { 3, 0, 0 });
    Mesh box = assembly.release();
    ASSERT_EQ(box->size(), 36u);
    for (const Vertex& vertex : *box) {
        EXPECT_EQ(vertex.tint, red);
        EXPECT_FLOAT_EQ(glm::dot(vertex.position - glm::vec3(3, 0, 0), vertex.normal), 1);
    }
    EXPECT_THROW(assembly.tube(red, glm::vec3(0), glm::vec3(0), 1), std::invalid_argument);
    assembly.tube(red, { 0, 0, 0 }, { 0, 2, 0 }, 1, 8, .5f);
    Mesh tube = assembly.release();
    ASSERT_EQ(tube->size(), 96u);
    EXPECT_GT(tube->front().normal.y, 0);
    EXPECT_EQ(part.release()->size(), 36u);
}

/// @brief Walk, animate and restore a root camera independently of the project.
/// @details Hold the toggle across ticks, obstruct the view and release before switching back.
TEST(WorldSystems, CharacterMotion)
{
    Transform eye;
    Step tick { { 0, 0, -1 }, 0, glm::mat3(1), { { 90, 0 }, true } };
    FollowCamera camera;
    camera.begin(eye, true);
    glm::vec3 delta = WalkingMotion { 2, 6 }.displacement(eye, tick);
    EXPECT_NEAR(delta.x, .1f, .0001f);
    eye.position += delta;
    Transform resolved = eye;
    Biped figure;
    World world;
    Registry registry;
    Surface cube = registry.surface("Cube");
    figure.create(world, { cube, cube, cube });
    figure.pose(world, eye, 1.8f, glm::length(delta));
    EXPECT_THROW(figure.create(world, { cube, cube, cube }), std::logic_error);
    EXPECT_NEAR(world.at(figure.body).transform.position.y, -1.8f, .001f);
    EXPECT_LT(world.at(figure.arms[0]).transform.rotation.x * world.at(figure.legs[0]).transform.rotation.x, 0);
    EXPECT_TRUE(camera.place(eye, 2));
    EXPECT_LT(eye.position.x, 0);
    camera.begin(eye, true);
    EXPECT_EQ(eye, resolved);
    EXPECT_TRUE(camera.following());
    EXPECT_FALSE(camera.place(eye, 0));
    EXPECT_EQ(eye, resolved);
    camera.begin(eye, false);
    camera.begin(eye, true);
    EXPECT_FALSE(camera.following());
}

/// @brief Resolve footprint and stair collisions without a project.
/// @details Check clearance, a lateral exit, a different floor and a rotated stair.
TEST(WorldSystems, FloorAndStairClearance)
{
    CollisionMap map;
    map.block(2, 3, 4, 2, 2);
    EXPECT_TRUE(map.blocked(2, 1.8f, 4, .25f));
    EXPECT_FALSE(map.blocked(2, 1.7f, 4, .25f));
    EXPECT_FALSE(map.blocked(0, 3, 4, .25f));
    WalkerShape shape { 1.5f, .25f, .1f, 2 };
    StairFlight stair { { 1, 0, 3 }, { 5, 2, 3 }, 1 };
    glm::vec3 from(3, 2.5f, 3);
    EXPECT_EQ(stair.step(from, 3.125f, 3, shape), glm::vec3(3.125f, 2.5625f, 3));
    EXPECT_EQ(stair.step(from, 3, 3.8f, shape), from);
    EXPECT_EQ(stair.step(from, 4, 3, shape), from);
    EXPECT_FALSE(stair.step(from, 7, 3, shape));
}

/// @brief Stop closing leaves at a walker and resume from the same tick.
/// @details Exercise partial travel, reversal, endpoint clamping and invalid durations.
TEST(WorldSystems, SlidingDoorDrive)
{
    EXPECT_THROW(TravelDrive(0), std::invalid_argument);
    TravelDrive drive(4, true);
    SlidingDoor door { { 3, 2, 5 }, 2, 3, .1f };
    WalkerShape shape { 1.5f, .25f, .1f, 2 };
    glm::vec3 eye(4, 3.5f, 5);
    drive.reverse();
    door.advance(drive, &eye, shape);
    float partial = drive.fraction();
    EXPECT_NEAR(partial, .84375f, .0001f);
    door.advance(drive, &eye, shape);
    EXPECT_EQ(drive.fraction(), partial);
    EXPECT_TRUE(door.blocks(eye, .5f, shape));
    EXPECT_FALSE(door.blocks(eye, partial, shape));
    EXPECT_FALSE(door.blocks({ 10, 3.5f, 5 }, .5f, shape));
    drive.reverse();
    door.advance(drive, &eye, shape);
    EXPECT_TRUE(drive.arrived());
    EXPECT_EQ(door.leaf(1, drive.fraction()), glm::vec3(6, 3.5f, 5));
    door.advance(drive, &eye, shape);
    EXPECT_EQ(drive.fraction(), 1);
}

/// @brief Carry a passenger and protect both lift landings.
/// @details Check open shafts and a blocked descent in translated coordinates.
TEST(WorldSystems, PassengerLift)
{
    constexpr Footprint sections[] = { { -2, 2, -1, 1 } };
    Lift lift { { 5, 4, 6 }, 0, sections };
    WalkerShape shape { 1.5f, .25f, .1f, 2 };
    TravelDrive drive(4);
    drive.reverse();
    glm::vec3 eye(5, 5.5f, 6);
    lift.advance(drive, &eye, shape);
    EXPECT_FLOAT_EQ(eye.y, lift.height(drive.fraction()) + shape.eyes);
    EXPECT_TRUE(lift.riding(eye, drive.fraction(), shape));
    EXPECT_TRUE(lift.blocks({ 5, 5.5f, 6 }, drive.fraction(), shape));
    eye.y = shape.eyes;
    lift.advance(drive, &eye, shape);
    EXPECT_EQ(drive.fraction(), .5f);
    lift.advance(drive, &eye, shape);
    EXPECT_EQ(drive.fraction(), .5f);
    lift.advance(drive, nullptr, shape);
    EXPECT_TRUE(lift.blocks(eye, drive.fraction(), shape));
    lift.advance(drive, nullptr, shape);
    EXPECT_FALSE(lift.blocks(eye, drive.fraction(), shape));
}
