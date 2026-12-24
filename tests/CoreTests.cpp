#include <algorithm>
#include <array>
#include <cmath>
#include <gtest/gtest.h>
#include <limits>
#include <orion/Character.h>
#include <orion/Document.h>
#include <orion/Environment.h>
#include <orion/MeshBuilder.h>
#include <orion/Motion.h>
#include <orion/Navigation.h>
#include <orion/Simulation.h>
#include <orion/Vehicle.h>
#include <sstream>
#include <type_traits>

/// @file
/// @brief Verifies graph identity, edit transactions and extension dispatch.

namespace orion::Tests {

/// @brief Verify the legacy spelling of the engine API.
/// @details A project may pass a registry and a mesh between old and new callers without conversion.
TEST(Modules, PublicNamespaceCompatibility)
{
    static_assert(std::is_same_v<Orion::Registry, orion::Registry>);
    static_assert(std::is_same_v<Orion::Lettering::Glyph, orion::lettering::Glyph>);
    Orion::Registry registry;
    const orion::Registry& view = registry;
    EXPECT_EQ(&registry.meshes(), &view.meshes());
}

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

/// @brief Combine complete tile triangles into independent storage.
/// @details Preserve nonuniform paint and reject incomplete source meshes.
TEST(Modules, CombinesSurfaceMeshes)
{
    Registry registry;
    auto tile = std::make_shared<std::vector<Vertex>>(*registry.mesh("Plane"));
    tile->front().tint = { .5f, .25f, .125f };
    tile->front().unlit = .75f;
    std::array<Surface, 2> parts;
    parts[0].mesh = registry.mesh("Plane");
    EXPECT_THROW(combineMeshes(parts), std::invalid_argument);
    parts[1].mesh = tile;
    Mesh joined = combineMeshes(parts);
    ASSERT_EQ(joined->size(), 2 * tile->size());
    EXPECT_EQ(joined->front().tint, glm::vec3(1));
    EXPECT_EQ(joined->at(tile->size()).tint, tile->front().tint);
    EXPECT_EQ(joined->at(tile->size()).unlit, .75f);
    tile->pop_back();
    EXPECT_THROW(combineMeshes(parts), std::invalid_argument);
    EXPECT_NO_THROW(registry.addMesh("Joined", joined));
}

/// @brief Locate invalid paint in a mesh without consuming its registry key.
/// @details Exercise every channel, both endpoints and the next floats outside.
TEST(Modules, LocatesInvalidVertexPaint)
{
    Registry registry;
    auto mesh = std::make_shared<std::vector<Vertex>>(*registry.mesh("Plane"));
    Vertex& v = mesh->at(4);
    auto check = [&](float& channel, const char* name) {
        for (float bad : { std::nextafter(0.f, -1.f), std::nextafter(1.f, 2.f),
                 std::numeric_limits<float>::infinity(), std::numeric_limits<float>::quiet_NaN() }) {
            channel = bad;
            try {
                registry.addMesh("Test tile", mesh);
                FAIL() << "Accepted invalid " << name;
            } catch (const std::invalid_argument& error) {
                std::string message(error.what());
                EXPECT_NE(message.find("Test tile"), std::string::npos) << message;
                EXPECT_NE(message.find("vertex 4"), std::string::npos) << message;
                EXPECT_NE(message.find(std::string(name) + "="), std::string::npos) << message;
                if (bad > 1 && std::isfinite(bad)) {
                    EXPECT_NE(message.find("1.0000001"), std::string::npos) << message;
                }
            }
        }
        channel = 0;
    };
    check(v.tint.r, "red");
    check(v.tint.g, "green");
    check(v.tint.b, "blue");
    check(v.unlit, "unlit");
    check(v.opacity, "opacity");
    EXPECT_NO_THROW(registry.addMesh("Test tile", mesh));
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
    sim.advance(2 * Step::seconds, { }, Controls { .actions = 126 });
    sim.advance(Step::seconds / 4, { }, Controls { .actions = 2 });
    sim.pause(true);
    sim.step({ });
    EXPECT_EQ(presses, (std::vector<unsigned> { 127, 0, 0 }));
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
    // A clipped tip can be narrower than the spacing of world coordinates.
    assembly.tube(red, { 20000, 2, 20000 }, { 20100, 2, 20000 }, .05f, 3, .001f);
    Mesh distant = assembly.release();
    EXPECT_TRUE(std::ranges::all_of(*distant, [](const Vertex& v) { return std::isfinite(glm::length(v.normal)); }));
}

/// @brief Walk, animate and restore a root camera independently of the project.
/// @details Hold the toggle across ticks, obstruct the view and release before switching back.
TEST(BipedMotion, CharacterMotion)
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
TEST(SurfaceClearance, FloorAndStairClearance)
{
    CollisionMap map;
    map.block(2, 3, 4, 2, 2);
    EXPECT_TRUE(map.blocked(2, 1.8f, 4, .25f));
    EXPECT_FALSE(map.blocked(2, 1.7f, 4, .25f));
    EXPECT_FALSE(map.blocked(0, 3, 4, .25f));
    WalkerShape shape { 1.5f, .25f, .1f, 2 };
    StairFlight stair { { 1, 0, 3 }, { 5, 2, 3 }, 1 };
    EXPECT_EQ(stair.treadCount(), 10);
    EXPECT_TRUE(stair.supports({ .75f, 0, 3 }, .5f));
    EXPECT_TRUE(stair.supports({ 3, 1, 3 }, .5f));
    EXPECT_FALSE(stair.supports({ 3, 0, 3 }, .5f));
    EXPECT_FALSE(stair.supports({ 3, 1, 5 }, .5f));
    EXPECT_FALSE(stair.supports({ 6, 2, 3 }, .5f));
    glm::vec3 from(3, 2.5f, 3);
    EXPECT_EQ(stair.step(from, 3.125f, 3, shape), glm::vec3(3.125f, 2.5625f, 3));
    EXPECT_EQ(stair.step(from, 3, 3.8f, shape), from);
    EXPECT_EQ(stair.step(from, 4, 3, shape), from);
    EXPECT_FALSE(stair.step(from, 7, 3, shape));
}

/// @brief Check rail faces on an X-aligned flight and its approaches.
/// @details The walker can leave both ends at the same offset used on the slope.
TEST(SurfaceClearance, StairRailClearance)
{
    WalkerShape shape { 1.5f, .25f, .1f, 2 };
    StairFlight stair { { 1, 0, 3 }, { 5, 2, 3 }, 1 };
    glm::vec3 low(1, 1.5f, 3.6f), high(5, 3.5f, 2.4f);
    EXPECT_FALSE(stair.step(low, .9f, 4, shape));
    stair.railRadius = .1f;
    EXPECT_EQ(stair.step(low, 1.1f, 3.7f, shape), low);
    EXPECT_EQ(stair.step(low, .9f, 4, shape), low);
    EXPECT_EQ(stair.step(high, 5.1f, 2, shape), high);
    EXPECT_FALSE(stair.step(low, .9f, low.z, shape));
    EXPECT_FALSE(stair.step(high, 5.1f, high.z, shape));
    EXPECT_FALSE(stair.step(low, .6f, 4, shape));
    EXPECT_FALSE(stair.step(high, 5.1f, 1.6f, shape));
}

/// @brief Check a circular walker against a convex obstacle in local coordinates.
/// @details Test both windings, exact contact, a repeated vertex and an empty outline.
TEST(SurfaceClearance, ConvexObstacleClearance)
{
    std::array<glm::vec2, 5> outline { { { 0, 0 }, { 2, 0 }, { 2, 2 }, { 0, 2 }, { 0, 0 } } };
    for (int i = 0; i < 2; ++i) {
        EXPECT_TRUE(intersectsConvexOutline(outline, { 1, 1 }, .1f));
        EXPECT_TRUE(intersectsConvexOutline(outline, { 2.25f, 1 }, .25f));
        EXPECT_TRUE(intersectsConvexOutline(outline, { -.1f, -.1f }, .25f));
        EXPECT_FALSE(intersectsConvexOutline(outline, { -.2f, -.2f }, .25f));
        std::ranges::reverse(outline);
    }
    EXPECT_FALSE(intersectsConvexOutline({ }, { }, 1));
}

/// @brief Stop closing leaves at a walker and resume from the same tick.
/// @details Exercise partial travel, reversal, endpoint clamping and invalid durations.
TEST(DoorAndLift, SlidingDoorDrive)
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
TEST(DoorAndLift, PassengerLift)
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

/// @brief Loft a tapered ellipse with smooth sides and flat ends.
/// @details Invalid profiles must leave the accumulated mesh unchanged.
TEST(Modules, EllipticalLoft)
{
    MeshBuilder<> mesh;
    glm::vec3 tint(1, .5f, 0);
    mesh.loft(tint, { { 0, 2, 1 }, { 1, 1, .5f }, { 2, 1, .5f } }, 12);
    EXPECT_THROW(mesh.loft(tint, { { 0, 1, 1 }, { 0, 1, 1 } }), std::invalid_argument);
    Mesh shape = mesh.release();
    ASSERT_EQ(shape->size(), 216u);
    for (const Vertex& v : *shape) {
        EXPECT_NEAR(glm::length(v.normal), 1, .0001f);
        EXPECT_EQ(v.tint, tint);
        if (v.position.y == 1) {
            EXPECT_GT(v.normal.y, 0);
        }
    }
}

/// @brief Match landing reports to the articulated shoe.
/// @details Count only the first grounded tick following a swing.
TEST(BipedMotion, Footfall)
{
    World world;
    Biped figure;
    figure.create(world, { });
    figure.articulate(world, { });
    Transform eye;
    eye.position.y = 1.65f;
    glm::vec3 move(0, 0, -.025f);
    int reports = 0;
    for (int tick = 0; tick < 60; ++tick) {
        eye.position += move;
        figure.pose(world, eye, 1.65f, move);
        if (!figure.footfall)
            continue;
        glm::vec3 sole(world.matrix(figure.feet[reports % 2])[3]);
        sole.y -= figure.ankleHeight;
        EXPECT_LT(glm::distance(sole, *figure.footfall), .001f);
        ++reports;
    }
    EXPECT_EQ(reports, 3);
    figure.resetStride();
    EXPECT_FALSE(figure.footfall);
}

/// @brief Check running contacts.
/// @details Measure airborne frames and bound drift while a foot is planted.
/// @param world World borrowed for the duration of the call.
/// @param figure Input figure.
/// @param tick Current simulation tick.
/// @param previous State at the preceding step.
/// @param airborne Updated airborne.
static void checkRunningContacts(const World& world, const Biped& figure, int tick, std::array<glm::vec3, 2>& previous, int& airborne)
{
    for (int i = 0; i < 2; ++i) {
        glm::vec3 ankle(world.matrix(figure.feet[i])[3]);
        if (tick > 60 && ankle.y < figure.ankleHeight + .001f && previous[i].y < figure.ankleHeight + .001f) {
            EXPECT_LT(glm::distance(ankle, previous[i]), .001f);
        }
        previous[i] = ankle;
    }
    if (std::min(previous[0].y, previous[1].y) > figure.ankleHeight + .01f)
        ++airborne;
}

/// @brief Check rest pose.
/// @details Allow the running pose to settle before measuring foot height.
/// @param figure Updated figure.
/// @param world World borrowed for the duration of the call.
/// @param eye Input eye.
static void checkRestPose(Biped& figure, World& world, const Transform& eye)
{
    for (int tick = 0; tick < 30; ++tick)
        figure.pose(world, eye, 1.65f, glm::vec3(0));
    EXPECT_NEAR(world.at(figure.body).transform.rotation.x, 0, .001f);
    for (Id foot : figure.feet)
        EXPECT_NEAR(world.matrix(foot)[3].y, figure.ankleHeight, .001f);
}

/// @brief Measure running and stair motion relative to the walking plane.
/// @details Count contacts and airborne frames, then verify recovery after stopping.
TEST(BipedMotion, RunningAndStairBounce)
{
    StairFlight flight { { 0, 0, 0 }, { 0, 5.18f, -6 }, 1 };
    for (int slope : { 0, 1, -1 }) {
        World world;
        Biped figure;
        figure.create(world, { });
        figure.articulate(world, { });
        Transform eye;
        eye.position.z = slope < 0 ? -6 : 0;
        eye.rotation.y = slope < 0 ? 180 : 0;
        glm::vec3 move(0, 0, (slope ? -1.5f * slope : -4.f) * float(Step::seconds));
        int contacts = 0, airborne = 0;
        std::array<glm::vec3, 2> previous { };
        float low = 1, high = -1;
        for (int tick = 0; tick < 120; ++tick) {
            eye.position += move;
            float floor = slope ? flight.height(-eye.position.z / 6) : 0;
            eye.position.y = floor + 1.65f;
            figure.pose(world, eye, 1.65f, move, slope ? &flight : nullptr);
            if (tick < 60)
                continue;
            float offset = world.at(figure.body).transform.position.y - floor;
            low = std::min(low, offset);
            high = std::max(high, offset);
            contacts += figure.footfall.has_value();
            if (!slope) {
                checkRunningContacts(world, figure, tick, previous, airborne);
            }
        }
        EXPECT_LT(high - low, .045f) << slope;
        if (!slope) {
            EXPECT_GE(contacts, 3);
            EXPECT_LE(contacts, 4);
            EXPECT_GT(airborne, 5);
            EXPECT_LT(world.at(figure.body).transform.rotation.x, -5);
            EXPECT_GT(world.at(figure.elbows[0]).transform.rotation.x, 50);
            checkRestPose(figure, world, eye);
        }
    }
}

/// @brief Check limb hierarchy.
/// @details Check joint parents and record initial ankle positions.
/// @param world World borrowed for the duration of the call.
/// @param figure Input figure.
/// @return Ankle positions in world metres.
static std::array<glm::vec3, 2> checkLimbHierarchy(const World& world, const Biped& figure)
{
    std::array<glm::vec3, 2> previous;
    for (int i = 0; i < 2; ++i) {
        EXPECT_EQ(world.parent(figure.elbows[i]), figure.arms[i]);
        EXPECT_EQ(world.parent(figure.knees[i]), figure.legs[i]);
        EXPECT_EQ(world.parent(figure.feet[i]), figure.knees[i]);
        previous[i] = world.matrix(figure.feet[i])[3];
    }
    return previous;
}

/// @brief Check joint hierarchy and direction-dependent foot placement.
/// @details Compare successive sole positions over multiple steps, then stop on a rising platform.
TEST(BipedMotion, BipedFootPlacement)
{
    Registry registry;
    Surface cube = registry.surface("Cube");
    for (glm::vec3 direction : { glm::vec3(0, 0, -1), glm::vec3(0, 0, 1), glm::vec3(1, 0, 0), glm::vec3(-1, 0, 0), glm::normalize(glm::vec3(1, 0, -1)) }) {
        World world;
        Biped figure;
        EXPECT_THROW(figure.articulate(world, { cube, cube, cube }), std::logic_error);
        figure.create(world, { cube, cube, cube });
        figure.articulate(world, { cube, cube, cube });
        EXPECT_THROW(figure.articulate(world, { cube, cube, cube }), std::logic_error);
        Transform eye;
        eye.rotation.y = 90;
        eye.position = { 0, 1.65f, 0 };
        glm::vec3 delta = glm::mat3(eye.matrix()) * direction * .025f;
        figure.pose(world, eye, 1.65f, glm::vec3(0));
        std::array<glm::vec3, 2> previous = checkLimbHierarchy(world, figure);
        float flex = 0, bend = 0;
        for (int step = 0; step < 80; ++step) {
            eye.position += delta;
            figure.pose(world, eye, 1.65f, delta);
            bool contact = false;
            for (int i = 0; i < 2; ++i) {
                glm::mat4 shoe = world.matrix(figure.feet[i]);
                glm::vec3 p(shoe[3]);
                EXPECT_GE(p.y, figure.ankleHeight - .0001f);
                if (p.y < figure.ankleHeight + .0001f && glm::distance(previous[i], p) < .0002f)
                    contact = true;
                EXPECT_NEAR(shoe[1].y, 1, .0001f);
                if (direction.z == 0) {
                    EXPECT_NEAR(p.x, 0, .001f);
                }
                previous[i] = p;
                flex = std::max(flex, std::abs(world.at(figure.knees[i]).transform.rotation.x));
                bend = std::max(bend, std::abs(world.at(figure.elbows[i]).transform.rotation.x));
            }
            EXPECT_TRUE(contact) << step;
            EXPECT_LT(previous[1].z, previous[0].z);
        }
        EXPECT_GT(flex, 20);
        EXPECT_GT(bend, 5);
        for (int i = 0; i < 30; ++i) {
            eye.position.y += .01f;
            figure.pose(world, eye, 1.65f, glm::vec3(0, .01f, 0));
        }
        for (Id foot : figure.feet) {
            EXPECT_NEAR(world.matrix(foot)[3].y, .3f + figure.ankleHeight, .0001f);
        }
    }
}

/// @brief Keep feet ordered and the stance shoe fixed through turns and reversals.
/// @details Track a toe and heel on each sole during short changes of direction.
TEST(BipedMotion, BipedSteering)
{
    World world;
    Registry registry;
    Surface cube = registry.surface("Cube");
    Biped figure;
    figure.create(world, { cube, cube, cube });
    figure.articulate(world, { cube, cube, cube });
    Transform eye;
    eye.position.y = 1.65f;
    figure.pose(world, eye, 1.65f, glm::vec3(0));
    for (int i = 0; i < 90; ++i) {
        std::array<glm::mat4, 2> previous { world.matrix(figure.feet[0]), world.matrix(figure.feet[1]) };
        if (i >= 40)
            eye.rotation.y += 1;
        glm::mat3 axes(eye.matrix());
        glm::vec3 delta = axes * glm::vec3(i < 6 ? .025f : i < 28 ? -.025f
                                                                  : 0,
                              0, i < 28 ? 0 : -.025f);
        eye.position += delta;
        figure.pose(world, eye, 1.65f, delta);
        bool fixed = false;
        for (int side = 0; side < 2; ++side) {
            glm::mat4 foot = world.matrix(figure.feet[side]);
            glm::vec4 toe(0, -figure.ankleHeight, -.17f, 1), heel(0, -figure.ankleHeight, .06f, 1);
            if (std::abs((foot * toe).y) < .0001f && glm::distance(foot * toe, previous[side] * toe) < .0001f && glm::distance(foot * heel, previous[side] * heel) < .0001f)
                fixed = true;
        }
        EXPECT_TRUE(fixed) << i;
        glm::vec3 span(world.matrix(figure.feet[1])[3] - world.matrix(figure.feet[0])[3]);
        EXPECT_GT(glm::dot(span, axes[0]), .12f) << i;
    }
}

/// @brief Count stair contacts.
/// @details Count grounded and stationary soles independently.
/// @param grounded Updated grounded.
/// @param planted Updated planted.
/// @param ankle Input ankle.
/// @param last Input last.
/// @param clearance Input clearance.
static void countStairContacts(int& grounded, int& planted, glm::vec3 ankle, glm::vec3 last, float clearance)
{
    if (std::abs(clearance) < .001f) {
        ++grounded;
        if (glm::distance(last, ankle) < .0002f)
            ++planted;
    }
}

/// @brief Follow discrete steps along a flight oriented across the world X axis.
/// @details Verify stationary support through both directions and at rest between landings.
TEST(BipedMotion, BipedStairContacts)
{
    World world;
    Registry registry;
    Surface cube = registry.surface("Cube");
    Biped figure;
    figure.create(world, { cube, cube, cube });
    figure.articulate(world, { cube, cube, cube });
    StairFlight flight { { 0, 0, 2 }, { 3, 2, 2 }, 1 };
    Transform eye;
    eye.rotation.y = -90;
    eye.position = { -.6f, 1.65f, 2 };
    std::array<glm::vec3, 2> previous { };
    figure.pose(world, eye, 1.65f, glm::vec3(0), &flight);
    for (int i = 0; i < 2; ++i)
        previous[i] = world.matrix(figure.feet[i])[3];
    for (float travel : { .025f, -.025f }) {
        float firstDeckStep = 0;
        for (int tick = 0; tick < 198; ++tick) {
            float dx = tick >= 80 && tick < 110 ? 0 : travel;
            eye.position.x += dx;
            eye.position.y = 1.65f + std::clamp(eye.position.x / 3, 0.f, 1.f) * 2;
            figure.pose(world, eye, 1.65f, glm::vec3(dx, 0, 0), &flight);
            int planted = 0;
            int grounded = 0;
            for (int i = 0; i < 2; ++i) {
                glm::mat4 shoe = world.matrix(figure.feet[i]);
                glm::vec3 ankle(shoe[3]);
                float level = std::clamp((std::floor(ankle.x / .3f) + .5f) * .2f, 0.f, 2.f);
                float sole = ankle.y - figure.ankleHeight;
                ASSERT_GE(sole, level - .001f) << tick;
                EXPECT_NEAR(shoe[1].y, 1, .0001f);
                countStairContacts(grounded, planted, ankle, previous[i], sole - level);
                previous[i] = ankle;
            }
            ASSERT_GE(planted, tick == 109 ? 2 : 1) << tick;
            // The flight remains available for shoe clearance on the landing.
            // The first step beyond it must already use the normal stride.
            float beyond = travel > 0 ? eye.position.x - 3 : -eye.position.x;
            if (beyond > std::abs(travel) && grounded == 2 && firstDeckStep == 0)
                firstDeckStep = beyond;
        }
        EXPECT_NEAR(firstDeckStep, figure.stepLength, std::abs(travel));
    }
}

/// @brief Check double stride.
/// @details Expect two treads per stride before deceleration.
/// @param previous State at the preceding step.
/// @param eye Input eye.
/// @param index Zero-based position.
/// @param rise Input rise.
/// @param doubles Updated doubles.
static void checkDoubleStride(int previous, const Transform& eye, int index, float rise, int& doubles)
{
    if (previous >= 0 && eye.position.z > -3.5f) {
        EXPECT_EQ(index - previous, 2) << rise;
        ++doubles;
    }
}

/// @brief Check stair cadence.
/// @details Compare heel lift and stride counts on stairs and level ground.
/// @param rise Input rise.
/// @param heelLift Input heel lift.
/// @param doubles Input doubles.
/// @param singles Input singles.
static void checkStairCadence(float rise, float heelLift, int doubles, int singles)
{
    if (rise > 0) {
        EXPECT_GT(heelLift, .5f);
    } else {
        EXPECT_LT(heelLift, .01f);
    }
    EXPECT_GE(doubles, 2);
    EXPECT_GE(singles, 2);
}

/// @brief Check fast stair contacts and the return to walking.
/// @details Count tread intervals at steady speed on steep and shallow flights.
/// Change speed mid-flight and verify the next completed strides follow suit.
TEST(BipedMotion, FastStairContacts)
{
    for (float rise : { 5.18f, 2.8f, -5.18f, -2.8f }) {
        StairFlight stairs { { 0, 0, 0 }, { 0, rise, -6 }, 1 };
        World world;
        Biped figure;
        figure.create(world, { });
        figure.articulate(world, { });
        Transform eye;
        int previous = -1;
        int doubles = 0, singles = 0;
        bool slowing = true;
        float heelLift = 0;
        while (eye.position.z > -6) {
            float speed = eye.position.z > -3.5f ? 2.4f : 1.5f;
            glm::vec3 move(0, 0, -speed * float(Step::seconds));
            eye.position += move;
            float floor = stairs.height(std::min(1.f, -eye.position.z / 6));
            eye.position.y = floor + 1.65f;
            figure.pose(world, eye, 1.65f, move, &stairs);
            ASSERT_GT(world.at(figure.body).transform.position.y - floor, -.27f) << rise << " at " << eye.position.z;
            if (speed > 2) {
                for (Id shoe : figure.feet)
                    heelLift = std::max(heelLift, world.matrix(shoe)[2].y);
            }
            if (!figure.footfall)
                continue;
            int index = int(std::floor(-figure.footfall->z * stairs.treadCount() / 6));
            checkDoubleStride(previous, eye, index, rise, doubles);
            if (eye.position.z <= -3.5f && index < stairs.treadCount()) {
                // An airborne shoe completes the stride planned at toe-off.
                if (!slowing || index - previous != 2) {
                    EXPECT_EQ(index - previous, 1) << rise;
                    ++singles;
                }
                slowing = false;
            }
            previous = index;
        }
        checkStairCadence(rise, heelLift, doubles, singles);
    }
}

/// @brief Keep the hips above the landing when a run meets a stair flight.
/// @details Vary the approach by one tick through a full running cycle.
/// Measure both hips against the incline from either end through the exit.
TEST(BipedMotion, RunningStairApproach)
{
    StairFlight stairs { { 0, 0, 0 }, { 0, 5.18f, -6 }, 1 };
    for (float sign : { 1.f, -1.f }) {
        for (int phase = 0; phase < 32; ++phase) {
            World world;
            Biped figure;
            figure.create(world, { });
            figure.articulate(world, { });
            Transform eye;
            eye.rotation.y = sign > 0 ? 0 : 180;
            glm::vec3 floor = sign > 0 ? stairs.start : stairs.end;
            floor.z += sign * (3 + phase * 4 * float(Step::seconds));
            float lowest = figure.hip.y;
            for (int tick = 0; tick < 360; ++tick) {
                float speed = stairs.supports(floor, .6f) ? 2.4f : 4.f;
                glm::vec3 move(0, 0, -sign * speed * float(Step::seconds));
                floor.z += move.z;
                floor.y = stairs.height(std::clamp(-floor.z / 6, 0.f, 1.f));
                eye.position = floor + glm::vec3(0, 1.65f, 0);
                figure.pose(world, eye, 1.65f, move, stairs.supports(floor, 2 * figure.stepLength) ? &stairs : nullptr);
                for (Id leg : figure.legs)
                    lowest = std::min(lowest, world.matrix(leg)[3].y - floor.y);
            }
            EXPECT_GT(lowest, .65f) << sign << " phase " << phase;
        }
    }
}

/// @brief Keep a normal deck stride until the next step reaches a stair.
/// @details Compare identical walks with and without a nearby flight at both ends.
TEST(BipedMotion, StairApproach)
{
    Registry registry;
    Surface cube = registry.surface("Cube");
    StairFlight stairs { { 0, 0, 0 }, { 0, 2, -3 }, 1 };
    for (float sign : { 1.f, -1.f }) {
        World world;
        Biped deck, approach;
        for (Biped* figure : { &deck, &approach }) {
            figure->create(world, { cube, cube, cube });
            figure->articulate(world, { cube, cube, cube });
        }
        Transform eye;
        eye.position = sign > 0 ? stairs.start : stairs.end;
        eye.position.y += 1.65f;
        eye.position.z += sign * 1.05f;
        eye.rotation.y = sign > 0 ? 0 : 180;
        glm::vec3 delta(0, 0, -.025f * sign);
        for (int tick = 0; tick < 11; ++tick) {
            eye.position += delta;
            deck.pose(world, eye, 1.65f, delta);
            approach.pose(world, eye, 1.65f, delta, &stairs);
            for (int i = 0; i < 2; ++i)
                ASSERT_LT(glm::distance(world.matrix(deck.feet[i])[3], world.matrix(approach.feet[i])[3]), .0001f);
        }
    }
}

/// @brief Maintain follow framing in low overhead clearance.
/// @details The camera draws closer along the requested viewing ray.
TEST(CameraFollow, FollowHeadroom)
{
    FollowCamera camera;
    Transform eye;
    eye.rotation.x = -21;
    camera.begin(eye, true);
    ASSERT_TRUE(camera.place(eye, 2.5f, -48, .32f));
    EXPECT_NEAR(eye.rotation.x, -36, .001f);
    EXPECT_NEAR(eye.position.y, .32f, .001f);
    EXPECT_NEAR(eye.position.z, (.32f + camera.targetDrop) / std::tan(glm::radians(36.f)), .001f);
}

/// @brief Shorten a follow boom pointing uphill without affecting unrelated floors.
/// @details Test a rotated flight and ignore stairs behind another deck or ahead of the walker.
TEST(CameraFollow, FollowAboveStairs)
{
    StairFlight stairs { { 0, 0, 0 }, { 4, 3, 0 }, 1 };
    Transform eye;
    eye.position = { 2, 3.15f, 0 };
    eye.rotation.y = 90;
    FollowCamera camera;
    camera.begin(eye, true);
    float reach = camera.stairReach(eye, stairs, 1.65f, 2.5f);
    ASSERT_LT(reach, 2.5f);
    ASSERT_TRUE(camera.place(eye, reach));
    EXPECT_GT(eye.position.y, eye.position.x * .75f + .25f);
    camera.begin(eye, false);
    eye.rotation.y = -90;
    EXPECT_EQ(camera.stairReach(eye, stairs, 1.65f, 2.5f), 2.5f);
    eye.rotation.y = 90;
    eye.position.y += 3;
    EXPECT_EQ(camera.stairReach(eye, stairs, 1.65f, 2.5f), 2.5f);
}

/// @brief Keep planted shoes within a natural angle during continuous steering.
/// @details Turn through the yaw wrap in both directions, with a planted foot on every tick.
TEST(BipedMotion, BipedRapidTurn)
{
    World world;
    Registry registry;
    Surface cube = registry.surface("Cube");
    Biped figure;
    figure.create(world, { cube, cube, cube });
    figure.articulate(world, { cube, cube, cube });
    Transform eye;
    eye.position.y = 1.65f;
    figure.pose(world, eye, 1.65f, glm::vec3(0));
    for (int tick = 0; tick < 200; ++tick) {
        std::array<glm::mat4, 2> previous { world.matrix(figure.feet[0]), world.matrix(figure.feet[1]) };
        if (tick >= 16)
            eye.rotation.y = std::remainder(eye.rotation.y + (tick < 110 ? 3.f : -3.f), 360.f);
        glm::mat3 basis(eye.matrix());
        glm::vec3 delta = -.025f * basis[2];
        eye.position += delta;
        figure.pose(world, eye, 1.65f, delta);
        bool planted = false;
        for (int i = 0; i < 2; ++i) {
            glm::mat4 shoe = world.matrix(figure.feet[i]);
            ASSERT_GT(glm::dot(glm::vec3(shoe[2]), basis[2]), std::cos(glm::radians(50.f))) << tick;
            if (glm::distance(previous[i][3], shoe[3]) < .0001f && glm::distance(previous[i][2], shoe[2]) < .0001f && std::abs(shoe[3].y - figure.ankleHeight) < .0001f)
                planted = true;
        }
        ASSERT_TRUE(planted) << tick;
    }
}

/// @brief Limit each tick independently and stop turning on release.
/// @details Check direct control, saturation, fine correction, reversal and perspective changes.
TEST(CameraFollow, FollowTurn)
{
    FollowCamera camera;
    Transform eye;
    EXPECT_FLOAT_EQ(camera.turn(45, 120), 45);
    camera.begin(eye, true);
    EXPECT_FLOAT_EQ(camera.turn(.5f, 120), .5f);
    EXPECT_FLOAT_EQ(camera.turn(600, 120), 2);
    EXPECT_FLOAT_EQ(camera.turn(0, 120), 0);
    EXPECT_FLOAT_EQ(camera.turn(-600, 120), -2);
    EXPECT_FLOAT_EQ(camera.turn(-.25f, 120), -.25f);
    EXPECT_FLOAT_EQ(camera.turn(0, 120), 0);
    EXPECT_FLOAT_EQ(camera.turn(-30, 120), -2);
    EXPECT_FLOAT_EQ(camera.turn(1, 120), 1);
    EXPECT_FLOAT_EQ(camera.turn(0, 120), 0);
    EXPECT_FLOAT_EQ(camera.turn(20, 120), 2);
    EXPECT_FLOAT_EQ(camera.turn(10, 0), 10);
    EXPECT_FLOAT_EQ(camera.turn(0, 120), 0);
    camera.turn(90, 120);
    camera.begin(eye, false);
    camera.begin(eye, true);
    camera.begin(eye, false);
    camera.begin(eye, true);
    EXPECT_FLOAT_EQ(camera.turn(0, 120), 0);
}

/// @brief Smooth capped follow input with a short exponential release.
/// @details Check decay, reversal, reset and independence from excess input.
TEST(CameraFollow, FollowTurnDecay)
{
    FollowCamera camera;
    Transform eye;
    camera.begin(eye, true);
    camera.turnHalfLife = .01f;
    float initial = camera.turn(600, 180);
    EXPECT_GT(initial, 1.5f);
    EXPECT_LT(initial, 3);
    float previous = initial;
    for (int tick = 0; tick < 30; ++tick)
        previous = camera.turn(600, 180);
    EXPECT_NEAR(previous, 3, .001f);
    float tail = 0;
    for (int tick = 0; tick < 6; ++tick) {
        float next = camera.turn(0, 180);
        EXPECT_GE(next, 0);
        EXPECT_LE(next, previous * .35f);
        tail += next;
        previous = next;
    }
    EXPECT_GT(tail, .5f);
    EXPECT_LT(tail, 1.5f);
    EXPECT_EQ(previous, 0);
    camera.turn(600, 180);
    EXPECT_LT(camera.turn(-.1f, 180), 0);
    camera.begin(eye, false);
    camera.begin(eye, true);
    EXPECT_EQ(camera.turn(45, 180), 45);
    camera.begin(eye, false);
    camera.begin(eye, true);
    EXPECT_EQ(camera.turn(0, 180), 0);
}

/// @brief Bound shoe travel and leg extension as diagonal input changes mid-step.
/// @details Sweep the transition across the stride, checking each side and both directions.
TEST(BipedMotion, BipedDiagonalTransitions)
{
    Registry registry;
    Surface cube = registry.surface("Cube");
    float longest = 0, fastest = 0, drop = 0;
    for (int phase = 0; phase < 22; ++phase) {
        World world;
        Biped figure;
        figure.create(world, { cube, cube, cube });
        figure.articulate(world, { cube, cube, cube });
        Transform eye;
        eye.position.y = 1.65f;
        figure.pose(world, eye, 1.65f, glm::vec3(0));
        for (int tick = 0; tick < 160; ++tick) {
            int segment = std::max(0, tick - phase) / 17;
            float lateral = segment % 2 == 0 ? 0 : segment % 4 == 1 ? 1
                                                                    : -1;
            glm::vec3 delta = .025f * glm::normalize(glm::vec3(lateral, 0, phase % 2 ? 1 : -1));
            std::array<glm::vec3, 2> before;
            for (int i = 0; i < 2; ++i)
                before[i] = world.matrix(figure.feet[i])[3];
            eye.position += delta;
            figure.pose(world, eye, 1.65f, delta);
            drop = std::max(drop, -world.at(figure.body).transform.position.y);
            bool fixed = false;
            for (int i = 0; i < 2; ++i) {
                glm::vec3 foot = world.matrix(figure.feet[i])[3];
                glm::vec3 offset = foot - glm::vec3(world.matrix(figure.legs[i])[3]);
                longest = std::max(longest, std::hypot(offset.x, offset.z));
                float travel = glm::distance(before[i], foot);
                fastest = std::max(fastest, travel);
                fixed |= travel < .0001f && std::abs(foot.y - figure.ankleHeight) < .0001f;
            }
            ASSERT_TRUE(fixed) << phase << " " << tick;
        }
    }
    EXPECT_LT(longest, .39f);
    EXPECT_LT(fastest, .12f);
    EXPECT_LT(drop, .1f);
}

/// @brief Fixed shoe.
/// @details Require both toe and heel to stay planted.
/// @param shoe Input shoe.
/// @param toe Input toe.
/// @param heel Input heel.
/// @param last Input last.
/// @return True when both contacts are stationary.
static bool fixedShoe(const glm::mat4& shoe, glm::vec4 toe, glm::vec4 heel, const glm::mat4& last)
{
    return (shoe * toe).y < .0001f && glm::distance(shoe * toe, last * toe) < .0001f && glm::distance(shoe * heel, last * heel) < .0001f;
}

/// @brief Keep one foot planted while stepping around a stationary pivot.
/// @details Check tiny adjustments, yaw wrap, reversal and the final stance using toe and heel positions.
TEST(BipedMotion, BipedPivot)
{
    World world;
    Registry registry;
    Surface cube = registry.surface("Cube");
    Biped figure;
    figure.create(world, { cube, cube, cube });
    figure.articulate(world, { cube, cube, cube });
    Transform eye;
    eye.position = { 2, 1.65f, -3 };
    eye.rotation.y = 170;
    figure.pose(world, eye, 1.65f, glm::vec3(0));
    std::array<int, 2> steps { };
    int last = -1;
    for (int tick = 0; tick < 120; ++tick) {
        std::array<glm::mat4, 2> before { world.matrix(figure.feet[0]), world.matrix(figure.feet[1]) };
        float turn = tick < 4 ? .5f : tick < 51 ? 3.f
            : tick < 87                         ? -3.f
                                                : 0.f;
        eye.rotation.y = std::remainder(eye.rotation.y + turn, 360.f);
        figure.pose(world, eye, 1.65f, glm::vec3(0));
        glm::vec3 root = world.at(figure.body).transform.position;
        EXPECT_FLOAT_EQ(root.x, eye.position.x);
        EXPECT_FLOAT_EQ(root.z, eye.position.z);
        int fixed = 0;
        for (int i = 0; i < 2; ++i) {
            glm::mat4 shoe = world.matrix(figure.feet[i]);
            glm::vec4 toe(0, -figure.ankleHeight, -.17f, 1), heel(0, -figure.ankleHeight, .06f, 1);
            float lift = (shoe * toe).y;
            ASSERT_GE(lift, -.0001f);
            ASSERT_LT(lift, .05f);
            if (fixedShoe(shoe, toe, heel, before[i]))
                ++fixed;
            if (lift > .01f && last != i) {
                ++steps[i];
                last = i;
            }
            if (tick > 110) {
                EXPECT_LT(glm::distance(glm::vec3(shoe[2]), FollowCamera::backward(eye)), .001f);
            }
        }
        ASSERT_GE(fixed, tick < 4 || tick > 110 ? 2 : 1) << tick;
    }
    EXPECT_GE(steps[0], 3);
    EXPECT_GE(steps[1], 3);
}

/// @brief Verify sequence timing and flight sampling independently of any project.
/// @details Cross a cue between steps, restart, then join a straight leg to a banked left turn.
TEST(FlightMotion, MotionSequence)
{
    Sequence sequence;
    sequence.advance();
    EXPECT_TRUE(sequence.crossed(.01f));
    sequence.advance();
    EXPECT_FALSE(sequence.crossed(.01f));
    EXPECT_NEAR(sequence.ramp(0, .1f), 7.f / 27, .0001f);
    sequence.reset();
    EXPECT_EQ(sequence.seconds(), 0);
    EXPECT_FALSE(sequence.crossed(.01f));
    const FlightLeg path[] = { { 2, 10 }, { 2, 10, 180, 30, .5f }, { 1, 0 } };
    FlightSample entry = sampleFlight({ }, path, 2);
    EXPECT_NEAR(entry.position.z, -10, .001f);
    EXPECT_NEAR(entry.velocity.z, -10, .001f);
    FlightSample middle = sampleFlight({ }, path, 3);
    EXPECT_NEAR(middle.velocity.x, -10, .001f);
    EXPECT_NEAR(middle.pose().matrix()[0].y, .5f, .001f);
    middle.climb(3, 2, 4, 8);
    EXPECT_FLOAT_EQ(middle.position.y, 4);
    EXPECT_FLOAT_EQ(middle.velocity.y, 6);
    middle.pitch = 15;
    EXPECT_NEAR(-middle.pose().matrix()[2].y, std::sin(glm::radians(15.f)), .0001f);
    FlightSample end = sampleFlight({ }, path, 6);
    end.climb(6, 2, 4, 8);
    EXPECT_FLOAT_EQ(end.position.y, 8);
    EXPECT_THROW(end.climb(6, 2, 2, 1), std::invalid_argument);
    EXPECT_NEAR(end.position.z, -5, .001f);
    EXPECT_NEAR(end.position.x, -40 / glm::pi<float>(), .001f);
    EXPECT_NEAR(glm::length(end.velocity), 0, .001f);
    const FlightLeg invalid[] = { { 0, 1 } };
    EXPECT_THROW(sampleFlight({ }, invalid, 1), std::invalid_argument);
    Entity view;
    TrackingShot shot { { 0, 2, 5 }, { 0, 2, 0 } };
    EXPECT_FALSE(shot.apply(view, middle));
    view.camera.emplace();
    ASSERT_TRUE(shot.apply(view, middle));
    EXPECT_NEAR(view.transform.position.x, middle.position.x + 5, .001f);
    EXPECT_NEAR(view.camera->viewRotation[2].x, 1, .001f);
    EXPECT_NEAR(view.camera->viewRotation[1].y, 1, .001f);
    shot.target = shot.eye;
    EXPECT_FALSE(shot.apply(view, middle));
}

/// @brief Release a child under a rotated parent and follow water entry.
/// @details Check failed release, inherited velocity, gravity, a single contact and splash expiry.
TEST(PayloadMotion, MotionRelease)
{
    World world;
    Id parent = world.create("Carrier");
    Id child = world.create("Load");
    world.reparent(child, parent);
    world.at(parent).transform.rotation.y = 90;
    world.at(parent).transform.position.y = 4;
    world.at(child).transform.position.z = 2;
    Payload load;
    world.at(parent).transform.scale.x = 2;
    world.at(child).transform.rotation.y = 45;
    EXPECT_FALSE(load.release(world, child, { }));
    ASSERT_EQ(world.parent(child), parent);
    world.at(child).transform.rotation.y = 0;
    glm::mat4 before = world.matrix(child);
    EXPECT_FALSE(load.release(world, parent, { }));
    ASSERT_TRUE(load.release(world, child, { 3, 0, 0 }));
    EXPECT_FALSE(load.release(world, child, { }));
    EXPECT_EQ(world.parent(child), 0u);
    for (int i = 0; i < 4; ++i)
        EXPECT_LT(glm::distance(before[i], world.matrix(child)[i]), .0001f);
    world.at(parent).transform.position.x = 90;
    Entity spray;
    spray.enabled = false;
    auto height = [](glm::vec3) { return 0.f; };
    EXPECT_FALSE(load.update(world, .5f, height, spray, { 0, 0, 2 }));
    EXPECT_NEAR(world.at(child).transform.position.x, 3.5f, .001f);
    EXPECT_NEAR(world.at(child).transform.position.y, 4 - 9.81f / 8, .001f);
    EXPECT_TRUE(load.update(world, 1, height, spray, { 0, 0, 2 }));
    EXPECT_FALSE(world.visible(child));
    EXPECT_TRUE(spray.enabled);
    EXPECT_EQ(spray.transform.position.y, 0);
    EXPECT_FALSE(load.update(world, 1.5f, height, spray, { 0, 0, 2 }));
    EXPECT_NEAR(spray.transform.position.z, 1, .001f);
    EXPECT_FALSE(load.update(world, 4, height, spray, { 0, 0, 2 }));
    EXPECT_FALSE(spray.enabled);
    Surface waves;
    waves.swell.z = glm::half_pi<float>();
    waves.amplitudes.x = 2;
    Transform sea;
    sea.position.y = 3;
    EXPECT_NEAR(waterHeight(sea.matrix(), waves, { }, -1, .5f), 3, .001f);
    MeshBuilder<> mesh;
    mesh.splash(glm::vec3(1), glm::vec3(1));
    EXPECT_FALSE(mesh.release()->empty());
}

/// @brief Reject invisible deck extensions in either direction.
/// @details Probe a sloped deck, both end planes, lateral clearance and a lower road.
TEST(DeckSupport, FiniteSurface)
{
    std::array spans { DeckSpan { { 0, 0 }, { 6, 8 }, 8, 10, 6 } };
    EXPECT_FALSE(deckSupport(spans, { -.3f, -.4f }, 8, 1, .2f));
    EXPECT_FALSE(deckSupport(spans, { 6.3f, 8.4f }, 10, 1, .2f));
    EXPECT_FALSE(deckSupport(spans, { 3, 4 }, 3, 1, .2f));
    EXPECT_FALSE(deckSupport(spans, { 5.32f, 2.26f }, 9, 1, .2f));
    EXPECT_EQ(deckSupport(spans, { 0, 0 }, 8, 1, .2f), 8);
    EXPECT_EQ(deckSupport(spans, { 3, 4 }, 9, 1, .2f), 9);
    EXPECT_EQ(deckSupport(spans, { 6, 8 }, 10, 1, .2f), 10);
}

/// @brief Support only connected deck joints.
/// @details Check the outside of a bend, then separate the spans vertically and horizontally.
TEST(DeckSupport, SharedBend)
{
    std::array spans { DeckSpan { { 0, 0 }, { 5, 0 }, 4, 5, 4 }, DeckSpan { { 5, 0 }, { 5, 6 }, 5, 6, 4 } };
    EXPECT_EQ(deckSupport(spans, { 5.5f, -.5f }, 5, 1, 0), 5);
    spans[1].startHeight = 6;
    EXPECT_FALSE(deckSupport(spans, { 5.5f, -.5f }, 5, 1, 0));
    spans[1].startHeight = 5;
    spans[1].a.y = .5f;
    EXPECT_FALSE(deckSupport(spans, { 5.5f, -.5f }, 5, 1, 0));
}

/// @brief Sweep through walls and posts and resolve the remaining motion.
/// @details Test high-speed contact, tangent travel, escape, corner constraints
/// and gaps above and below a walker.
TEST(WalkerDynamics, BarrierSweep)
{
    WalkerShape body { 1.65f, .3f, .42f, 1.85f };
    std::array<WalkerBarrier, 2> obstacles { WalkerBarrier { { 2, -5 }, { 2, 5 }, 0, 3, 0 }, WalkerBarrier { { 0, 3 }, { 5, 3 }, 0, 3, 0 } };
    auto move = [&](glm::vec2 start, glm::vec2 travel) { return slideWalker(obstacles, body, start, 0, travel); };
    glm::vec2 p = move({ 0, 0 }, { 20, 1 });
    EXPECT_NEAR(p.x, 1.7, .002);
    EXPECT_NEAR(p.y, 1, .002);
    EXPECT_NEAR(move(p, { -1, 0 }).x, .7, .002);
    p = move({ 0, 0 }, { 10, 10 });
    EXPECT_NEAR(p.x, 1.7, .002);
    EXPECT_NEAR(p.y, 2.7, .002);
    obstacles[0] = { { 2, 0 }, { 2, 0 }, 0, 3, .25 };
    EXPECT_NEAR(move({ 0, 0 }, { 7, 0 }).x, 1.45, .002);
    EXPECT_TRUE(walkerBlocked(obstacles, body, { 2, 0 }, 0));
    EXPECT_FALSE(walkerBlocked(obstacles, body, { 2, 0 }, 3));
    EXPECT_EQ(slideWalker(obstacles, body, { 0, 0 }, -2, { 7, 0 }), glm::vec2(7, 0));
    obstacles[0] = { { 0, 2 }, { 2, 0 }, 0, 3, 0 };
    p = move({ 0, 0 }, { 2, 1 });
    EXPECT_NEAR((2 - p.x - p.y) / std::sqrt(2.f), .3, .002);
    EXPECT_NEAR(p.x - p.y, 1, .002);

    // At kilometre offsets, a tick ending at contact can round into the wall.
    obstacles[0] = { { 1542.296, 1340.025 }, { 1552.279, 1321.431 }, 0, 3, 0 };
    glm::vec2 along = glm::normalize(glm::vec2(9.983, -18.594));
    glm::vec2 normal(along.y, -along.x);
    p = glm::vec2(1547.2875, 1330.728) + 1.6f * normal;
    for (int tick = 0; tick < 60; ++tick) {
        p = move(p, .1f * glm::normalize(.4f * along - normal));
        ASSERT_FALSE(walkerBlocked(obstacles, body, p, 0));
    }
}

/// @brief Integrate a fall until touchdown.
/// @details Check gravity at half a second and recovery after landing or reset.
TEST(WalkerDynamics, WalkerGravity)
{
    WalkerFall fall;
    float y = 3;
    for (int i = 0; i < 30; ++i)
        y = fall.advance(y, 0, .16f);
    EXPECT_NEAR(y, 3 - 9.81 * .125, .001);
    for (int i = 0; i < 30; ++i)
        y = fall.advance(y, 0, .16f);
    EXPECT_EQ(y, 0);
    EXPECT_EQ(fall.advance(.12f, 0, .16f), 0);
    EXPECT_GT(fall.advance(2, 0, .16f), 1.99f);
    fall = { };
    EXPECT_GT(fall.advance(2, 0, .16f), 1.99f);
}

/// @brief Exercise a ballistic jump with an optional overhead limit.
/// @details Reject repeat launches through the apex and recover on touchdown.
TEST(WalkerJump, ArcAndHeadroom)
{
    WalkerFall motion;
    EXPECT_FALSE(motion.jump(-1));
    EXPECT_FALSE(motion.jump(std::numeric_limits<float>::infinity()));
    ASSERT_TRUE(motion.jump(3.6f));
    float feet = 10;
    for (int i = 0; i < 22; ++i)
        feet = motion.advance(feet, 10, .16f);
    EXPECT_NEAR(feet, 10.66055f, .001f);
    EXPECT_TRUE(motion.airborne());
    EXPECT_FALSE(motion.jump(3.6f));
    for (int i = 0; i < 23; ++i)
        feet = motion.advance(feet, 10, .16f);
    EXPECT_EQ(feet, 10);
    EXPECT_FALSE(motion.airborne());
    ASSERT_TRUE(motion.jump(3.6f));
    EXPECT_EQ(motion.advance(10, 10, .16f, 10.02f), 10.02f);
    EXPECT_LT(motion.advance(10.02f, 10, .16f), 10.02f);
    EXPECT_FALSE(motion.jump(3.6f));
    motion = { };
    motion.advance(10, 8, .16f);
    EXPECT_FALSE(motion.jump(3.6f));
}

/// @brief Exercise a car on the ground at fixed tick intervals.
/// @details Check yaw sign in both gears, limited traction and stops.
TEST(VehicleMotion, Bicycle)
{
    VehicleMotion car;
    float yaw = 0;
    auto step = [&](float throttle, float steer = 0, bool brake = false) {
        return car.advance(yaw, throttle, steer, brake, { 1, 0 });
    };
    EXPECT_EQ(step(0, 1), glm::vec2(0));
    EXPECT_EQ(yaw, 0);
    car = { };
    glm::vec2 position(0);
    for (int i = 0; i < 60; ++i)
        position += step(1);
    EXPECT_NEAR(position.x, 0, .001);
    EXPECT_LT(position.y, -1.5f);
    float speed = car.speed;
    step(0);
    EXPECT_LT(car.speed, speed);
    EXPECT_GT(car.speed, 0);
    step(1, 1);
    EXPECT_LT(yaw, 0);
    for (int i = 0; i < 90; ++i)
        step(1, 0, true);
    EXPECT_EQ(car.speed, 0);
    EXPECT_EQ(car.steering, 0);
    float heading = yaw;
    step(-1, 1);
    EXPECT_GT(yaw, heading);
    for (int i = 0; i < 300; ++i)
        step(-1);
    EXPECT_NEAR(car.speed, -6, .01);
    for (int i = 0; i < 120 && car.speed < 0; ++i)
        step(1);
    EXPECT_EQ(car.speed, 0);
    for (int i = 0; i < 600; ++i)
        step(1);
    EXPECT_NEAR(car.speed, 20, .01);
    for (glm::vec2 terrain : { glm::vec2(.4, 0), glm::vec2(1, .12) }) {
        car = { };
        for (int i = 0; i < 60; ++i)
            car.advance(yaw, 1, 0, false, { terrain.x, terrain.y });
        EXPECT_LT(car.speed, speed);
        EXPECT_GT(car.speed, 0);
    }
}

/// @brief Reach motorway speeds under engine power.
/// @details Compare service brake demands from the same moving chassis.
TEST(FourWheelDynamics, Motorway)
{
    FourWheelCar car;
    float yaw = 0;
    for (int i = 0; i < 900; ++i)
        car.advance(yaw, 1, 0, false, { });
    EXPECT_GT(car.speed, 31.3f);
    FourWheelCar hard = car;
    car.advance(yaw, 0, 0, .25f, { });
    hard.advance(yaw, 0, 0, 1, { });
    EXPECT_GT(car.speed, hard.speed);
    EXPECT_THROW(car.advance(yaw, 0, 0, -1, { }), std::invalid_argument);
    EXPECT_THROW(car.advance(yaw, 0, 0, 1.1f, { }), std::invalid_argument);
}

/// @brief Check suspension forces, recovery and invalid survey samples.
/// @details Lift a single front tyre and let the chassis settle on level ground.
TEST(FourWheelDynamics, Kerb)
{
    FourWheelCar car;
    std::array<TyreContact, 4> road { };
    float yaw = 0;
    car.advance(yaw, 0, 0, false, road);
    for (const WheelState& w : car.wheels)
        EXPECT_NEAR(w.load, 1200 * 9.81 / 4, 1);
    road[0].height = .12f;
    car.advance(yaw, 0, 0, false, road);
    EXPECT_GT(car.wheels[0].load, car.wheels[1].load);
    EXPECT_GT(car.pitch, 0);
    EXPECT_LT(car.roll, 0);
    EXPECT_GT(car.height, 0);
    float previous = car.height;
    road[3].grip = -1;
    EXPECT_THROW(car.advance(yaw, 1, 1, false, road), std::invalid_argument);
    EXPECT_EQ(car.height, previous);
    road = { };
    for (int i = 0; i < 180; ++i)
        car.advance(yaw, 0, 0, false, road);
    EXPECT_NEAR(car.height, 0, .001);
    EXPECT_NEAR(car.roll, 0, .001);
    EXPECT_NEAR(car.pitch, 0, .001);
    EXPECT_EQ(car.speed, 0);
}

/// @brief Compare friction-limited braking and load transfer.
/// @details Test a split surface, steering geometry and reset on impact.
TEST(FourWheelDynamics, Grip)
{
    auto distance = [](float grip) {
        FourWheelCar car;
        std::array<TyreContact, 4> road { };
        for (TyreContact& contact : road)
            contact.grip = grip;
        car.speed = 15;
        float yaw = 0, metres = 0;
        for (int i = 0; i < 300; ++i) {
            metres -= car.advance(yaw, 0, 0, true, road).y;
            if (i == 12) {
                EXPECT_LT(car.pitch, 0);
                EXPECT_GT(car.wheels[0].load, car.wheels[2].load);
            }
        }
        EXPECT_EQ(car.speed, 0);
        return metres;
    };
    EXPECT_GT(distance(.55f), 1.25f * distance(1));
    FourWheelCar car;
    std::array<TyreContact, 4> road { };
    float yaw = 0;
    car.speed = 12;
    for (int i = 0; i < 30; ++i)
        car.advance(yaw, 0, 1, false, road);
    EXPECT_LT(yaw, -5);
    EXPECT_GT(car.roll, 0);
    EXPECT_GT(car.wheels[0].load, car.wheels[1].load);
    EXPECT_LT(car.wheels[0].steer, car.wheels[1].steer);
    EXPECT_NE(car.wheels[2].spin, car.wheels[3].spin);
    car.stop();
    EXPECT_EQ(car.speed, 0);
    EXPECT_EQ(car.lateral, 0);
    EXPECT_EQ(car.yawRate, 0);
    car = { };
    car.speed = 12;
    road[0].grip = road[2].grip = .2f;
    yaw = 0;
    for (int i = 0; i < 15; ++i) {
        car.advance(yaw, 0, 0, true, road);
        for (size_t j = 0; j < 4; ++j) {
            EXPECT_GE(car.wheels[j].load, 0);
            EXPECT_LE(glm::length(car.wheels[j].force), car.wheels[j].load * road[j].grip + .01f);
        }
    }
    EXPECT_LT(yaw, 0);
}

/// @brief Check wheel unloading, loose ground resistance and reverse cornering.
/// @details A dropped wheel cannot propel the car until it regains support.
/// A full-lock manoeuvre must remain bounded and reverse its turning sense.
TEST(FourWheelDynamics, ContactRecovery)
{
    FourWheelCar car;
    std::array<TyreContact, 4> road { };
    float yaw = 0;
    car.advance(yaw, 0, 0, false, road);
    road[1].height = -.3f;
    car.advance(yaw, 1, 0, false, road);
    EXPECT_EQ(car.wheels[1].load, 0);
    EXPECT_EQ(car.wheels[1].force, glm::vec2(0));
    road[1].height = 0;
    car.advance(yaw, 1, 0, false, road);
    EXPECT_GT(car.wheels[1].load, 0);
    car = { };
    for (TyreContact& contact : road) {
        contact.grip = .38f;
        contact.resistance = .12f;
    }
    car.speed = 20;
    for (int i = 0; i < 300; ++i)
        car.advance(yaw, 1, 0, false, road);
    EXPECT_LT(car.speed, 15);
    EXPECT_GT(car.speed, 5);
    road = { };
    car = { };
    yaw = 0;
    for (int i = 0; i < 60; ++i)
        car.advance(yaw, -1, 1, false, road);
    EXPECT_GT(yaw, 5);
    for (int i = 0; i < 900; ++i) {
        car.advance(yaw, -1, 1, false, road);
        ASSERT_LT(std::abs(car.yawRate), 4);
        ASSERT_LT(std::abs(car.roll), .4);
    }
}

/// @brief Compare a centred wall strike, an offset glancing blow and release.
/// @details Axes use XZ with yaw zero facing negative Z. Invalid normals
/// must leave the vehicle unchanged.
TEST(VehicleImpact, Wall)
{
    FourWheelCar car;
    car.speed = 10;
    EXPECT_THROW(car.impact(0, { 0, -2 }, { }), std::invalid_argument);
    EXPECT_EQ(car.speed, 10);
    EXPECT_GT(car.impact(0, { 0, -2 }, { 0, 1 }), 0);
    EXPECT_LT(car.speed, -1);
    EXPECT_GT(car.speed, -4);
    EXPECT_EQ(car.yawRate, 0);
    float speed = car.speed;
    EXPECT_EQ(car.impact(0, { 0, -2 }, { 0, 1 }), 0);
    EXPECT_EQ(car.speed, speed);
    car = { };
    car.speed = 12;
    car.lateral = 3;
    car.impact(0, { 1, -1.2 }, { -1, 0 });
    EXPECT_GT(car.speed, 10);
    EXPECT_LT(car.yawRate, 0);
    EXPECT_LT(car.lateral + 1.2f * car.yawRate, 0);
}

/// @brief Exchange momentum at a shared world-space contact.
/// @details Use different vehicle headings. Check angular momentum about
/// the contact and nonincreasing kinetic energy.
TEST(VehicleImpact, Pair)
{
    FourWheelCar a, b;
    a.speed = 12;
    a.impact(0, { .5, -2 }, { 0, 1 }, { &b, 90, { -.5, 2 } });
    EXPECT_LT(a.speed, 12);
    EXPECT_GT(b.lateral, 3);
    EXPECT_NEAR(a.speed + b.lateral, 12, .001);
    EXPECT_NEAR(a.lateral - b.speed, 0, .001);
    float angular = 1680 * (a.yawRate + b.yawRate) + 1200 * (.5f * (a.speed - b.lateral) - 2 * (a.lateral + b.speed));
    EXPECT_NEAR(angular, 7200, .1);
    auto energy = [](const FourWheelCar& car) {
        return 600 * (car.speed * car.speed + car.lateral * car.lateral) + 840 * car.yawRate * car.yawRate;
    };
    EXPECT_LT(energy(a) + energy(b), 600 * 144);
    EXPECT_GT(b.damage.brakes, 0);
}

/// @brief Verify wear accumulation and restored performance.
/// @details Compare identical controls after repeated strikes and repair.
TEST(MechanicalDamage, RepeatedHits)
{
    FourWheelCar car;
    auto hit = [&](float speed) {
        car.stop();
        car.speed = speed;
        car.impact(0, { .4, -2 }, { 0, 1 });
    };
    hit(.5f);
    EXPECT_EQ(car.damage.drive, 0);
    hit(8);
    float first = car.damage.drive;
    EXPECT_GT(first, 0);
    hit(8);
    EXPECT_GT(car.damage.drive, first);
    for (int i = 0; i < 20; ++i)
        hit(10);
    EXPECT_EQ(car.damage.drive, 1);
    EXPECT_EQ(car.damage.steering, 1);
    EXPECT_EQ(car.damage.brakes, 1);
    car.stop();
    FourWheelCar restored = car;
    restored.damage = { };
    std::array<TyreContact, 4> road { };
    float yaw = 0, other = 0;
    for (int i = 0; i < 30; ++i) {
        car.advance(yaw, 1, 1, false, road);
        restored.advance(other, 1, 1, false, road);
    }
    EXPECT_LT(car.speed, restored.speed * .65f);
    EXPECT_LT(car.wheels[0].steer, restored.wheels[0].steer);
    car = { };
    car.damage.brakes = 1;
    restored = { };
    car.speed = restored.speed = 10;
    car.advance(yaw, 0, 0, true, road);
    restored.advance(other, 0, 0, true, road);
    EXPECT_GT(car.speed, restored.speed);
}

/// @brief Resolve normals for vehicle contacts with walls and round posts.
/// @details Ignore overhead geometry. Return no contact after separation.
TEST(VehicleImpact, SurveyNormals)
{
    WalkerShape body { 1, 1, .3, 1.55 };
    std::array<WalkerBarrier, 2> walls { WalkerBarrier { { 0, 0 }, { 3, 0 }, 0, 2, .1 }, WalkerBarrier { { 0, 1 }, { 0, 1 }, 2, 3, .5 } };
    EXPECT_EQ(barrierNormal(walls, body, { 0, 1 }, 0), glm::vec2(0, 1));
    EXPECT_FALSE(barrierNormal(walls, body, { 0, 1.2 }, 0));
    EXPECT_EQ(barrierNormal(walls, body, { 1, 1 }, 2), glm::vec2(1, 0));
}

/// @brief Reject malformed facility input before publishing geometry.
/// @details Check a rotated table and explicitly open access to a shelter.
TEST(AmenityPlacement, Records)
{
    for (const char* text : { "bench 1 1 1", "bench 1 1 0 0 2 1 mapped node/1", "stop 1 1 1 0 1 1 bad node/1", "rubber 2 2 3 3 4 4 inferred way/3", "unknown 1 1 1 0 1 1 mapped node/1" }) {
        std::istringstream bad(text);
        EXPECT_THROW(readEnvironment(bad, { 50, 50 }), std::invalid_argument);
    }
    std::istringstream good("table 10 10 0 1 2 1.8 mapped node/3\nshelter 20 20 1 0 3 1.45 inferred node/6\n");
    std::vector<Facility> items = readEnvironment(good, { 50, 50 });
    ASSERT_EQ(items.size(), 2u);
    Registry registry;
    for (const Facility& item : items) {
        auto ground = [](glm::vec2 p) { return .05f * p.x; };
        registry.addMesh(item.kind, item.mesh(ground));
        EXPECT_FALSE(item.barriers(ground).empty());
    }
}

/// @brief Constrain a shallow shelter to its declared footprint.
/// @details Side rails and roof must clear the path along with the barrier model.
TEST(AmenityPlacement, CompactShelter)
{
    Facility shelter { "shelter", { 10, 10 }, { 1, 0 }, { 3, .85f }, "inferred", "node/1" };
    Mesh mesh = shelter.mesh([](glm::vec2) { return 0.f; });
    ASSERT_FALSE(mesh->empty());
    EXPECT_TRUE(std::ranges::all_of(*mesh, [](const Vertex& v) { return std::abs(v.position.z - 10) <= .426f; }));
}

/// @brief Ease eye elevation in both directions on single and repeated steps.
/// @details Compare walking and running response, peak motion, reversals and settling.
TEST(WalkerDynamics, StepView)
{
    for (float rise : { .12f, -.12f }) {
        float walking = 0;
        for (float speed : { 1.65f, 6.f }) {
            WalkerView view;
            float previous = 0;
            for (int tick = 0; tick < 36; ++tick) {
                float height = rise + view.advance(tick == 0 ? rise : 0, speed);
                EXPECT_GE(height / rise, previous / rise);
                EXPECT_LE(height / rise, 1);
                EXPECT_LT(std::abs(height - previous), .025f);
                if (tick == 5) {
                    if (speed < 2)
                        walking = height / rise;
                    else
                        EXPECT_GT(height / rise, walking + .1f);
                }
                previous = height;
            }
            EXPECT_FLOAT_EQ(previous, rise);
        }
    }
    WalkerView stairs;
    float support = 0, eye = 0;
    for (int tick = 0; tick < 96; ++tick) {
        float rise = tick % 8 == 0 ? (tick < 48 ? .15f : -.15f) : 0;
        support += rise;
        float next = support + stairs.advance(rise, 6);
        EXPECT_LT(std::abs(next - eye), .04f);
        eye = next;
    }
    for (int tick = 0; tick < 36; ++tick)
        stairs.advance(0, 0);
    EXPECT_EQ(stairs.advance(0, 0), 0);
}

/// @brief Exercise opposing routes through one shared lane.
/// @details Observe exclusion, red priority and release on departure.
TEST(LaneFollowing, SharedLane)
{
    std::vector<Orion::LaneNode> nodes {
        { { 0, 1 }, 1, 8 }, { { 15, 0 }, 2, 6 }, { { 25, 0 }, 3, 6 }, { { 40, 1 }, 3, 8 },
        { { 40, -1 }, 5, 8 }, { { 25, 0 }, 6, 6 }, { { 15, 0 }, 7, 6 }, { { 0, -1 }, 7, 8 }
    };
    for (size_t i : { 1, 2, 5, 6 })
        nodes[i].shared = 1;
    Orion::LaneNetwork graph(nodes);
    std::vector<std::shared_ptr<const Orion::LaneNetwork>> trips = graph.sharedRoutes({ 20, 0 }, 15);
    ASSERT_EQ(trips.size(), 2u);
    EXPECT_TRUE(graph.sharedRoutes({ 500, 0 }, 30).empty());
    EXPECT_EQ(trips[0]->shared(1), 1u);
    EXPECT_EQ(trips[0]->shared(0), 0u);
    Orion::SharedTraffic gate;
    std::array<Orion::LaneRequest, 2> cars { };
    cars[0] = { trips[0].get(), { }, 3 };
    cars[1] = { trips[1].get(), { }, 60 };
    gate.admit(cars);
    EXPECT_EQ(cars[0].clear, 3);
    EXPECT_EQ(cars[1].clear, 60);
    cars[0].clear = 60;
    cars[1].at = { 1 };
    gate.admit(cars);
    EXPECT_LT(cars[0].clear, 10);
    EXPECT_EQ(cars[1].clear, 60);
    cars[1] = { };
    cars[0].clear = 60;
    gate.admit(cars);
    EXPECT_EQ(cars[0].clear, 60);
}

/// @brief Observe a lower speed ahead on the chosen road.
/// @details Ignore the same board facing away, on the next street or granting a higher limit.
TEST(LaneFollowing, SpeedSigns)
{
    LaneNetwork route({ { { 0, 0 }, 1, 30 }, { { 200, 0 }, 1, 30 } });
    EXPECT_LT(route.signPace({ }, { 40, -2 }, { 40, 3 }, { -1, 0 }, 15), .8f);
    EXPECT_EQ(route.signPace({ }, { 40, -2 }, { 40, 3 }, { 1, 0 }, 15), 1);
    EXPECT_EQ(route.signPace({ }, { 40, 2 }, { 40, 3 }, { -1, 0 }, 15), 1);
    EXPECT_EQ(route.signPace({ }, { 40, -2 }, { 40, 3 }, { -1, 0 }, 40), 1);
    EXPECT_THROW(route.signPace({ }, { 40, -2 }, { 40, 3 }, { -1, 0 }, 0), std::invalid_argument);
}

/// @brief Brake early for a slower segment on a fast approach.
/// @details A 40 m/s vehicle needs 187.5 metres to slow to 10 m/s.
TEST(LaneFollowing, BrakingDistance)
{
    LaneNetwork road({ { { 0, 0 }, 1, 45 }, { { 180, 0 }, 2, 10 }, { { 500, 0 }, 2, 10 } });
    EXPECT_LT(road.targetSpeed({ }, 350), 40);
    EXPECT_LT(road.speed({ }, 40, 350), 40);
    EXPECT_GT(road.speed({ }, 15, 350), 15);
    LaneNetwork open({ { { 0, 0 }, 1, 45 }, { { 500, 0 }, 1, 45 } });
    EXPECT_GT(open.speed({ }, 40, 350), 40);
    EXPECT_LT(open.speed({ 0, 320 }, 40, 350), 40);
}

/// @brief Recover from drift using the simulated tyres and stop at a queue.
/// @details A later crossing cannot steal the current station.
TEST(LaneFollowing, Pursuit)
{
    LaneNetwork route({ { { 0, 0 }, 1, 14 }, { { 0, -100 }, 2, 14 }, { { 10, -50 }, 3, 14 }, { { -10, -50 }, 3, 14 } });
    FourWheelCar car;
    glm::vec2 position(1, 0);
    float yaw = -4;
    LanePosition at { };
    EXPECT_THROW(route.project(at, position, -1), std::invalid_argument);
    EXPECT_THROW(car.pursue(route, at, { position, yaw }, -1, { }), std::invalid_argument);
    for (int i = 0; i < 840; ++i) {
        float target = route.speed(at, std::max(0.f, car.speed), std::max(0.f, 70 - at.offset));
        CarControls controls = car.pursue(route, at, { position, yaw }, target, { });
        glm::vec2 travel = car.advance(yaw, controls.throttle, controls.turn, controls.brake, { });
        position += travel;
        at = route.project(at, position, glm::length(travel) * 2);
        ASSERT_EQ(at.node, 0u);
        if (at.offset > 25) {
            ASSERT_LT(std::abs(position.x), .15f);
        }
    }
    EXPECT_NEAR(position.y, -70, .3);
    EXPECT_NEAR(car.speed, 0, .04);
    EXPECT_GT(car.pursue(route, at, { position, yaw }, .04f, { }).throttle, 0);
}

/// @brief Settle onto a motorway lane from a sideways disturbance.
/// @details Track a surveyed axis in world coordinates at full cruising speed.
TEST(LaneFollowing, MotorwayRecovery)
{
    LaneNetwork route({ { { 3100, 5000 }, 1, 31.29f }, { { 3100, 4500 }, 1, 31.29f } });
    FourWheelCar car;
    car.speed = 31;
    car.lateral = .6f;
    glm::vec2 position(3099.2f, 5000);
    float yaw = 0;
    LanePosition at { };
    for (int i = 0; i < 360; ++i) {
        float target = route.speed(at, car.speed, 150);
        CarControls controls = car.pursue(route, at, { position, yaw }, target, { });
        glm::vec2 travel = car.advance(yaw, controls.throttle, controls.turn, controls.brake, { });
        position += travel;
        at = route.project(at, position, glm::length(travel) * 2);
        ASSERT_NEAR(position.x, 3100, .85f);
    }
    EXPECT_NEAR(position.x, 3100, .1f);
    EXPECT_NEAR(car.speed, 31.29f, .05f);
    EXPECT_NEAR(at.offset, 188, 1);
}

/// @brief Track a constant radius curve in both directions.
/// @details Run two wet laps using the measured chassis centre and wheel forces.
TEST(LaneFollowing, WetBends)
{
    for (float sign : { -1.f, 1.f }) {
        std::vector<LaneNode> nodes;
        constexpr size_t count = 64;
        for (size_t i = 0; i < count; ++i) {
            float angle = glm::radians(360.f * i / count);
            nodes.push_back({ { sign * 18 * std::cos(angle), -18 * std::sin(angle) }, (i + 1) % count, 8 });
        }
        LaneNetwork route(nodes);
        FourWheelCar car;
        car.speed = 6;
        std::array<TyreContact, 4> road { };
        for (TyreContact& tyre : road)
            tyre.grip = .58f;
        glm::vec2 position = nodes.front().point;
        float yaw = 0;
        LanePosition at { };
        float error = 0;
        int laps = 0;
        for (int i = 0; i < 2400; ++i) {
            float target = route.speed(at, car.speed, 80);
            CarControls controls = car.pursue(route, at, { position, yaw }, target, road);
            glm::vec2 travel = car.advance(yaw, controls.throttle, controls.turn, controls.brake, road);
            position += travel;
            LanePosition next = route.project(at, position, glm::length(travel) * 2);
            laps += next.node < at.node;
            at = next;
            error = std::max(error, glm::distance(position, route.point(at)));
        }
        EXPECT_GE(laps, 2);
        EXPECT_LT(error, .45f);
    }
}

/// @brief Verify distance travel around a directed loop and open ends.
/// @details Reject broken topology and stop without crossing blocked space.
TEST(LaneFollowing, Motion)
{
    std::vector<LaneNode> nodes { { { 0, 0 }, 1, 10 }, { { 10, 0 }, 2, 10 }, { { 10, 10 }, 3, 10 }, { { 0, 10 }, 0, 10 } };
    LaneNetwork network(nodes);
    EXPECT_EQ(network.point(network.ahead({ }, 42)), glm::vec2(2, 0));
    EXPECT_THROW(network.ahead({ }, -1), std::invalid_argument);
    EXPECT_LT(network.speed({ }, 10, 4), 10);
    EXPECT_NEAR(network.speed({ }, 6, .01f), .6f, 1e-5f);
    EXPECT_EQ(network.speed({ }, 0, 0), 0);
    EXPECT_GT(network.speed({ }, 0, 40), 0);
    nodes.back().next = 3;
    LaneNetwork end(nodes);
    EXPECT_EQ(end.point(end.ahead({ }, 50)), glm::vec2(0, 10));
    EXPECT_EQ(end.speed({ 3 }, 5, 80), 0);
    nodes.back().next = 8;
    EXPECT_THROW((LaneNetwork(nodes)), std::invalid_argument);
    nodes.back().next = 0;
    nodes[1].limit = -1;
    EXPECT_THROW((LaneNetwork(nodes)), std::invalid_argument);
    nodes[1].limit = 12;
    nodes[1].point = nodes.front().point;
    EXPECT_THROW((LaneNetwork(nodes)), std::invalid_argument);
}

/// @brief Check a visible circulating vehicle whose tangent misses the entry.
/// @details A separate planned route lacks the upstream arc. Keep the rim
/// forecast through a possible exit, excluding adjacent and receding cars.
TEST(LaneFollowing, CirculatingPriority)
{
    LaneNetwork roads({ { { 0, -15 }, 1, 10 }, { { 0, -2 }, 2, 10, 4 },
                          { { 0, 2 }, 3, 10, 0, true }, { { 10, 2 }, 3, 10, 0, true },
                          { { -24, 14 }, 5, 10, 0, true }, { { -16, 14 }, 6, 10, 0, true },
                          { { -8, 6 }, 7, 10, 0, true }, { { -8, -20 }, 7, 10 } },
        { { 6, 2 } });
    const std::shared_ptr<const LaneNetwork> route = roads.route(0, 3);
    ASSERT_TRUE(route);
    std::array<LaneTraffic, 1> seen { LaneTraffic { { }, 9, { -23, 14 }, { 1, 0 } } };
    std::optional<glm::vec2> conflict;
    EXPECT_FLOAT_EQ(route->giveWay({ }, 8, 50, seen, { &conflict, &roads }), 9);
    ASSERT_TRUE(conflict);
    EXPECT_EQ(*conflict, seen[0].origin);
    seen[0].speed = 2;
    EXPECT_FLOAT_EQ(roads.giveWay({ }, 8, 50, seen), 50);
    seen[0].speed = 9;
    seen[0].direction.x = -1;
    EXPECT_FLOAT_EQ(roads.giveWay({ }, 8, 50, seen), 50);
    seen[0].direction.x = 1;
    seen[0].origin.y += 4;
    EXPECT_FLOAT_EQ(roads.giveWay({ }, 8, 50, seen), 50);
    EXPECT_FLOAT_EQ(roads.giveWay({ }, 8, 50, { }, { &conflict }), 50);
    EXPECT_FALSE(conflict);
}

/// @brief Hold a turning driver upstream of conflicting through lanes.
/// @details Test crossing, merge, a blocked exit, unaffected neighbours and recovery.
TEST(LaneFollowing, GiveWay)
{
    LaneNetwork lanes({ { { 0, -15 }, 1, 10 }, { { 0, -2 }, 2, 10, 4 },
        { { 0, 2 }, 3, 10 }, { { 50, 2 }, 3, 10 },
        { { 50, 0 }, 5, 12 }, { { -50, 0 }, 5, 12 },
        { { -50, 2 }, 2, 10 }, { { 0, 12 }, 8, 10 }, { { 50, 12 }, 8, 10 } });
    std::array<LaneTraffic, 1> others { LaneTraffic { { 4, 26 }, 10 } };
    std::optional<glm::vec2> conflict;
    EXPECT_FLOAT_EQ(lanes.giveWay({ }, 8, 50, others, { &conflict }), 9);
    ASSERT_TRUE(conflict);
    EXPECT_EQ(*conflict, glm::vec2(24, 0));
    EXPECT_FLOAT_EQ(lanes.giveWay({ }, 8, 50, { }, { &conflict }), 50);
    EXPECT_FALSE(conflict);
    EXPECT_FLOAT_EQ(lanes.giveWay({ 0, 9 }, 0, 50, others), 0);
    EXPECT_FLOAT_EQ(lanes.giveWay({ 4, 26 }, 10, 50, others), 50);
    others[0] = { { 6, 25 }, 10 };
    EXPECT_FLOAT_EQ(lanes.giveWay({ }, 8, 50, others), 9);
    others[0] = { { 7 }, 8 };
    EXPECT_FLOAT_EQ(lanes.giveWay({ }, 8, 50, others), 50);
    EXPECT_FLOAT_EQ(lanes.giveWay({ }, 8, 15, { }), 9);
    EXPECT_FLOAT_EQ(lanes.giveWay({ 0, 9 }, 0, 50, { }), 50);
    EXPECT_FLOAT_EQ(lanes.giveWay({ 0, 11 }, 5, 50, others), 50);
    others[0] = { { }, 11, { 25, 0 }, { -1, 0 } };
    EXPECT_FLOAT_EQ(lanes.giveWay({ }, 8, 50, others), 9);
    others[0].direction = { 1, 0 };
    EXPECT_FLOAT_EQ(lanes.giveWay({ }, 8, 50, others), 50);
    others[0].speed = -1;
    EXPECT_THROW(lanes.giveWay({ }, 8, 50, others), std::invalid_argument);
}

/// @brief Exercise bounded sight and attention.
/// @details Turn toward the blind side and cast rays over and through obstacles.
TEST(LaneFollowing, DriverSight)
{
    DriverVision driver;
    EXPECT_TRUE(driver.includes({ 0, 0, -30 }));
    EXPECT_FALSE(driver.includes({ 0, 0, 5 }));
    EXPECT_FALSE(driver.includes({ 0, 0, -150 }));
    EXPECT_FALSE(driver.includes({ 0, 5, -1 }));
    EXPECT_FALSE(driver.includes({ 8, 0, 3 }));
    driver.look(100);
    EXPECT_NEAR(driver.yaw, 2.5f, .001f);
    for (int i = 0; i < 60; ++i)
        driver.look(100);
    EXPECT_FLOAT_EQ(driver.yaw, 70);
    EXPECT_TRUE(driver.includes({ 8, 0, 3 }));
    EXPECT_FALSE(driver.includes({ -8, 0, -1 }));
    EXPECT_THROW(driver.look(NAN), std::invalid_argument);
    driver.look(0);
    EXPECT_LT(driver.yaw, 70);
    WalkerBarrier wall { { -2, -3 }, { 2, -3 }, 0, 2, .03f };
    EXPECT_TRUE(driver.blocked({ 0, 1, 0 }, { 0, 1, -8 }, wall));
    EXPECT_FALSE(driver.blocked({ 0, 1, 0 }, { 0, 1, -2 }, wall));
    EXPECT_FALSE(driver.blocked({ 0, 1, 0 }, { 0, 5, -8 }, wall));
    wall.a = wall.b = { .2f, -3 };
    wall.radius = .4f;
    EXPECT_TRUE(driver.blocked({ 0, 1, 0 }, { 0, 1, -8 }, wall));
}

/// @brief Recall observed motion across a blind interval.
/// @details Check initial uncertainty, prediction, correction, expiry and fresh starts.
TEST(LaneFollowing, VisualMemory)
{
    VisualTrack track;
    EXPECT_FALSE(track.update(std::nullopt));
    ASSERT_TRUE(track.update(glm::vec3(10, 3, 4)));
    EXPECT_EQ(track.velocity(), glm::vec2(0));
    ASSERT_TRUE(track.update(glm::vec3(10.125, 3, 4)));
    EXPECT_NEAR(track.velocity().x, 7.5f, .001f);
    for (int i = 0; i < 59; ++i)
        ASSERT_TRUE(track.update(std::nullopt));
    EXPECT_EQ(*track.update(glm::vec3(14.125, 3, 4)), glm::vec3(14.125, 3, 4));
    EXPECT_NEAR(track.velocity().x, 4.f, .001f);
    for (int i = 0; i < 60; ++i)
        ASSERT_TRUE(track.update(std::nullopt));
    EXPECT_NEAR(track.update(std::nullopt)->x, 18.19167f, .001f);
    for (int i = 61; i < 120; ++i)
        EXPECT_TRUE(track.update(std::nullopt));
    EXPECT_FALSE(track.update(std::nullopt));
    EXPECT_EQ(track.velocity(), glm::vec2(0));
    EXPECT_THROW(track.update(glm::vec3(NAN)), std::invalid_argument);
    EXPECT_EQ(*track.update(glm::vec3(100, 3, 4)), glm::vec3(100, 3, 4));
    EXPECT_EQ(*track.update(std::nullopt), glm::vec3(100, 3, 4));
}

/// @brief Keep giving way while an approaching vehicle leaves the driver's gaze.
/// @details The predicted crossing clears before the observation expires.
TEST(LaneFollowing, RememberCrossing)
{
    LaneNetwork lanes({ { { 0, -15 }, 1, 10 }, { { 0, -2 }, 2, 10, 4 },
        { { 0, 2 }, 3, 10 }, { { 50, 2 }, 3, 10 } });
    VisualTrack traffic;
    traffic.update(glm::vec3(10.125, 0, 0));
    traffic.update(glm::vec3(10, 0, 0));
    auto permitted = [&] {
        glm::vec3 p = traffic.update(std::nullopt).value();
        glm::vec2 v = traffic.velocity();
        LaneTraffic other { { }, glm::length(v), { p.x, p.z }, glm::normalize(v) };
        return lanes.giveWay({ 0, 9 }, 0, 50, std::span(&other, 1));
    };
    for (int i = 0; i < 60; ++i)
        EXPECT_FLOAT_EQ(permitted(), 0);
    for (int i = 60; i < 119; ++i)
        permitted();
    EXPECT_FLOAT_EQ(permitted(), 50);
}

/// @brief Give crossing threats priority over routine side checks.
/// @details Check queueing, a moving target, fresh checks, expiry and departure.
TEST(LaneFollowing, Attention)
{
    DriverVision eyes;
    DriverAttention driver;
    for (int i = 0; i < 180; ++i) {
        EXPECT_FALSE(driver.advance(eyes, true, true, std::nullopt));
        EXPECT_EQ(eyes.yaw, 0);
    }
    for (int i = 0; i < 35; ++i)
        EXPECT_FALSE(driver.advance(eyes, true, true, 65));
    EXPECT_GT(eyes.yaw, 40);
    for (int i = 0; i < 20; ++i)
        driver.advance(eyes, true, true, 20);
    EXPECT_NEAR(eyes.yaw, 15, 1);
    // Leave this approach and start a fresh one without a conflicting target.
    for (int i = 0; i < 10; ++i)
        driver.advance(eyes, false, false, std::nullopt);
    bool ready = false;
    float left = 0, right = 0;
    for (int i = 0; !ready && i < 150; ++i) {
        ready = driver.advance(eyes, true, false, std::nullopt);
        left = std::min(left, eyes.yaw);
        right = std::max(right, eyes.yaw);
    }
    EXPECT_TRUE(ready);
    EXPECT_LT(left, -40);
    EXPECT_GT(right, 40);
    EXPECT_EQ(eyes.yaw, 0);
    for (int i = 0; i < 20; ++i) {
        EXPECT_TRUE(driver.advance(eyes, true, false, std::nullopt));
        EXPECT_EQ(eyes.yaw, 0);
    }
    for (int i = 0; i < 140; ++i)
        driver.advance(eyes, true, true, std::nullopt);
    EXPECT_FALSE(driver.advance(eyes, true, false, std::nullopt));
    EXPECT_GT(eyes.yaw, 0);
    for (int i = 0; i < 30; ++i)
        EXPECT_TRUE(driver.advance(eyes, false, false, std::nullopt));
    EXPECT_EQ(eyes.yaw, 0);
    EXPECT_FALSE(driver.advance(eyes, true, false, std::nullopt));
}

/// @brief Count sustained attention to approaching traffic as a check on that side.
/// @details Once it passes, check the opposite side without looking back at empty space.
TEST(LaneFollowing, TrackedGlance)
{
    DriverVision eyes;
    DriverAttention driver;
    for (int i = 0; i < 60; ++i)
        driver.advance(eyes, true, true, 60);
    bool ready = false;
    int forward = 0;
    for (int i = 0; i < 90 && !ready; ++i) {
        ready = driver.advance(eyes, true, false, std::nullopt);
        if (eyes.yaw == 0)
            ++forward;
    }
    EXPECT_GE(forward, 12);
    EXPECT_TRUE(ready);
    EXPECT_EQ(eyes.yaw, 0);
}

/// @brief Plan a private path through a loop with two exits.
/// @details Preserve the default loop, choose the shorter branch and reject an unreachable return.
TEST(LaneFollowing, Route)
{
    LaneNetwork roads({ { { 0, 0 }, 1, 8 }, { { 10, 0 }, 2, 8, 3 }, { { 10, 10 }, 3, 8 },
                          { { 0, 10 }, 0, 8 }, { { 20, 0 }, 4, 8 }, { { 0, 20 }, 5, 8 } },
        { { 1, 4 }, { 3, 5 }, { 3, 4 } });
    std::shared_ptr<const LaneNetwork> first = roads.route(0, 4);
    ASSERT_TRUE(first);
    EXPECT_EQ(first->size(), 3u);
    EXPECT_EQ(first->point(first->ahead({ }, 100)), glm::vec2(20, 0));
    EXPECT_FLOAT_EQ(first->nextHold({ }), 7);
    EXPECT_FLOAT_EQ(first->speed({ 2 }, 4, 50), 0);
    EXPECT_FALSE(roads.route(4, 0));
    EXPECT_THROW(roads.route(0, 7), std::out_of_range);
    std::shared_ptr<const LaneNetwork> second = roads.route(0, 5);
    ASSERT_TRUE(second);
    EXPECT_EQ(second->point(second->ahead({ }, 100)), glm::vec2(0, 20));
    EXPECT_EQ(roads.point(roads.ahead({ }, 40)), glm::vec2(0));
    EXPECT_THROW(LaneNetwork({ { { 0, 0 }, 0, 8 } }, { { 0, 1 } }), std::invalid_argument);
}

/// @brief Preserve motion through a destination with a planned continuation.
/// @details The common endpoint occurs once and the original trip still stops there.
TEST(LaneFollowing, Handoff)
{
    LaneNetwork road({ { { 0, 0 }, 1, 9 }, { { 8, 0 }, 2, 9 }, { { 16, 0 }, 3, 9 }, { { 24, 0 }, 3, 9 } });
    EXPECT_EQ(road.destinations(0, 9, 20), std::vector<size_t> { 2 });
    EXPECT_THROW(road.destinations(0, -1, 20), std::invalid_argument);
    EXPECT_TRUE(road.destinations(3, 1, 20).empty());
    EXPECT_FALSE(road.route(0, 0));
    std::shared_ptr<const LaneNetwork> first = road.route(0, 1);
    std::shared_ptr<const LaneNetwork> second = road.route(1, 3);
    ASSERT_TRUE(first && second);
    LaneNetwork joined = first->followedBy(*second);
    EXPECT_EQ(joined.size(), 4u);
    EXPECT_EQ(joined.point(joined.ahead({ 0, 7.9f }, .2f)), glm::vec2(8.1f, 0));
    EXPECT_GT(joined.speed({ 0, 7.9f }, 5, 30), 5);
    EXPECT_LT(first->speed({ 0, 7.9f }, 5, 30), 5);
    EXPECT_THROW(second->followedBy(*first), std::invalid_argument);
}

/// @brief Identify an intermediate exit on a clockwise roundabout.
/// @details Ignore unmarked bends and preserve exit order across a route join.
TEST(LaneFollowing, Manoeuvres)
{
    LaneNetwork road({ { { -5, 0 }, 1, 8 }, { { 0, 0 }, 2, 8 },
        { { 1, 0 }, 3, 8, 0, true }, { { 1, -4 }, 4, 8, 0, true, true, true },
        { { 5, -4 }, 5, 8, 0, true }, { { 5, 0 }, 6, 8, 0, true, true, true },
        { { 6, 0 }, 7, 8 }, { { 10, 0 }, 7, 8 } });
    LaneNetwork joined = road.route(0, 4)->followedBy(*road.route(4, 7));
    std::vector<LaneManoeuvre> turns = joined.manoeuvres();
    ASSERT_EQ(turns.size(), 1u);
    EXPECT_TRUE(turns[0].roundabout);
    EXPECT_EQ(turns[0].begin, 1u);
    EXPECT_EQ(turns[0].end, 6u);
    EXPECT_EQ(turns[0].preceding, 3u);
    EXPECT_NEAR(turns[0].degrees, 180, .01);
    EXPECT_TRUE(road.route(0, 4)->manoeuvres().empty());
    EXPECT_TRUE(road.route(0, 4)->endsOnRoundabout());
    EXPECT_FALSE(joined.endsOnRoundabout());
    LaneNetwork junction({ { { 0, 6 }, 1, 8 }, { { 0, 3 }, 2, 8, 0, false, true },
        { { 1, 2 }, 3, 8 }, { { 5, 2 }, 4, 8 }, { { 5, 8 }, 4, 8 } });
    turns = junction.manoeuvres();
    ASSERT_EQ(turns.size(), 1u);
    EXPECT_FALSE(turns[0].roundabout);
    EXPECT_NEAR(turns[0].degrees, 90, .01);
    EXPECT_THROW(LaneNetwork({ { { 0, 0 }, 1, 8 }, { { 0, 5 }, 0, 8 } }).manoeuvres(), std::invalid_argument);
}

/// @brief Measure remaining lane time and constrain cruising.
/// @details Include partial segments, a cycle and an immediate obstruction.
TEST(LaneFollowing, Timing)
{
    LaneNetwork path({ { { 0, 0 }, 1, 10 }, { { 100, 0 }, 2, 5 }, { { 120, 0 }, 2, 5 } });
    EXPECT_FLOAT_EQ(path.travelTime({ 0, 20 }), 12);
    EXPECT_EQ(path.travelTime({ 2 }), 0);
    EXPECT_FLOAT_EQ(path.speed({ }, 8, 100, .8f), 8);
    EXPECT_EQ(path.speed({ }, 8, 0, 1), 0);
    EXPECT_THROW(path.speed({ }, 8, 100, 1.1f), std::invalid_argument);
    EXPECT_THROW(path.speed({ }, 8, 100, 0), std::invalid_argument);
    EXPECT_THROW(LaneNetwork({ { { 0, 0 }, 1, 8 }, { { 10, 0 }, 0, 8 } }).travelTime({ }), std::invalid_argument);
}

/// @brief Follow the route to the controlled part of a road.
/// @details Include a bend, adjacent branch, opposite flow and a line already passed.
TEST(LaneFollowing, StopLine)
{
    LaneNetwork left({ { { 0, 0 }, 1, 8 }, { { 10, 0 }, 2, 8 }, { { 16, -8 }, 2, 8 } });
    LaneNetwork right({ { { 0, 0 }, 1, 8 }, { { 10, 0 }, 2, 8 }, { { 16, 8 }, 2, 8 } });
    glm::vec2 a(11, -4), b(15, -4), facing(0, 1);
    EXPECT_NEAR(left.stopDistance({ 0, 2 }, a, b, facing), 13, .001);
    EXPECT_TRUE(std::isinf(right.stopDistance({ }, a, b, facing)));
    EXPECT_TRUE(std::isinf(left.stopDistance({ }, a, b, -facing)));
    EXPECT_TRUE(std::isinf(left.stopDistance({ 1, 6 }, a, b, facing)));
    EXPECT_THROW(left.stopDistance({ }, a, a, facing), std::invalid_argument);
    EXPECT_EQ(left.stopDistance({ 1, 5 }, a, b, facing), 0);
}

/// @brief Infer which observed signal controls a chosen route.
/// @details A visible red alone cannot supply unseen paint. A fresh observation
/// of one object cannot refresh the other or another driver's memory.
TEST(LaneFollowing, SignalEvidence)
{
    LaneNetwork road({ { { 0, 0 }, 1, 8 }, { { 30, 0 }, 1, 8 } });
    SignalMemory driver, other;
    SignalDecision decision { };
    driver.head({ 12, 5 }, { -1, 0 }, true);
    EXPECT_TRUE(std::isinf(driver.stop(road, { }, &decision)));
    EXPECT_EQ(decision, SignalDecision::Uncertain);
    driver.paint({ 12, 2 }, { 12, 4 });
    EXPECT_TRUE(std::isinf(driver.stop(road, { })));
    driver.paint({ 12, -2 }, { 12, 2 });
    EXPECT_TRUE(std::isinf(driver.stop(road, { })));
    driver.head({ 12, -3 }, { -1, 0 }, true);
    EXPECT_EQ(driver.stop(road, { 0, 3 }, &decision), 9);
    EXPECT_EQ(decision, SignalDecision::Stop);
    EXPECT_TRUE(std::isinf(other.stop(road, { })));
    for (unsigned i = 0; i <= VisualTrack::retention; ++i) {
        driver.advance();
        driver.head({ 12, -3 }, { -1, 0 }, true);
    }
    EXPECT_TRUE(std::isinf(driver.stop(road, { })));
    driver.paint({ 12, -2 }, { 12, 2 });
    EXPECT_EQ(driver.stop(road, { }), 12);
    driver.head({ 12, -3 }, { -1, 0 }, false);
    EXPECT_TRUE(std::isinf(driver.stop(road, { })));
    EXPECT_THROW(driver.paint({ 1, 1 }, { 1, 1 }), std::invalid_argument);
}

/// @brief Interpret an observed turn towards the waiting approach.
/// @details Keep through and away travel clear, bridge the unlit interval and release after expiry.
TEST(LaneFollowing, IndicatedConflict)
{
    LaneNetwork road({ { { 0, 20 }, 1, 9 }, { { 0, 2 }, 2, 9, 4 }, { { -3, 2 }, 3, 9 }, { { -40, 2 }, 3, 9 } });
    VisualTrack track;
    track.update(glm::vec3(-12, 0, -2), ObservedTurn::Right);
    for (int i = 0; i < 20; ++i)
        track.update(std::nullopt);
    EXPECT_EQ(track.turn(), ObservedTurn::Right);
    std::array<LaneTraffic, 1> traffic { LaneTraffic { { }, 6, { -10, -2 }, { 1, 0 }, track.turn() } };
    EXPECT_EQ(road.giveWay({ 0, 14 }, 0, 50, traffic), 0);
    traffic[0].turn = ObservedTurn::Left;
    EXPECT_EQ(road.giveWay({ 0, 14 }, 0, 50, traffic), 50);
    traffic[0].turn = ObservedTurn::Right;
    traffic[0].origin = { 10, -2 };
    EXPECT_EQ(road.giveWay({ 0, 14 }, 0, 50, traffic), 50);
    traffic[0].origin = { -10, -2 };
    for (int i = 0; i < 41; ++i)
        track.update(glm::vec3(-10, 0, -2));
    traffic[0].turn = track.turn();
    EXPECT_EQ(traffic[0].turn, ObservedTurn::None);
    EXPECT_EQ(road.giveWay({ 0, 14 }, 0, 50, traffic), 50);
    traffic[0].origin = { -10, 2 };
    traffic[0].turn = ObservedTurn::Left;
    EXPECT_EQ(road.giveWay({ 0, 14 }, 0, 50, traffic), 0);
}

/// @brief Advance a remote traveller in route time.
/// @details Start mid-segment, change limits, clamp at arrival and reject invalid time.
TEST(LaneFollowing, Elapsed)
{
    LaneNetwork path({ { { 0, 0 }, 1, 10 }, { { 100, 0 }, 2, 5 }, { { 120, 0 }, 2, 5 } });
    LanePosition at = path.afterSeconds({ 0, 20 }, 10);
    EXPECT_EQ(at.node, 1u);
    EXPECT_FLOAT_EQ(at.offset, 10);
    EXPECT_EQ(path.afterSeconds(at, 99).node, 2u);
    EXPECT_THROW(path.afterSeconds({ }, -1), std::invalid_argument);
    EXPECT_THROW(LaneNetwork({ { { 0, 0 }, 1, 8 }, { { 10, 0 }, 0, 8 } }).afterSeconds({ }, 10), std::invalid_argument);
}

/// @brief Check conductor support, sag and utility barriers.
/// @details Read an unordered network on rising ground after rejecting bad frames.
TEST(PowerDistribution, Equipment)
{
    for (const char* record : { "pole 10 10 1 0 2.4 2 mapped p", "conductor 10 10 40 10 -1 3 mapped w", "conductor 10 10 40 10 .75 3 mapped w\nconductor 40 10 10 10 .75 3 mapped q", "conductor 10 10 40 10 .75 3 mapped w", "transformer 10 10 1 1 2 1 mapped t", "substation 10 10 1 0 0 1 mapped s" }) {
        std::istringstream bad(record);
        EXPECT_THROW(readEnvironment(bad, { 60, 60 }), std::invalid_argument);
    }
    std::istringstream good("conductor 10 10 40 10 .75 3 mapped w\npole 10 10 0 1 2.4 10 mapped p\npole_transformer 40 10 0 -1 2.4 11 mapped q\ntransformer 20 30 1 0 1.6 1.2 mapped t\nsubstation 40 35 1 0 2.4 1.6 mapped s\npalisade 30 40 1 0 5 .15 mapped f\nservice_gate 30 45 1 0 3 .15 inferred g\n");
    const std::vector<Facility> items = readEnvironment(good, { 60, 60 });
    ASSERT_EQ(items.size(), 7u);
    auto height = [](glm::vec2 p) { return .1f * p.x; };
    Registry registry;
    for (const Facility& item : items) {
        const Mesh mesh = item.mesh(height);
        registry.addMesh(item.kind, mesh);
        EXPECT_EQ(item.barriers(height).empty(), item.kind == "conductor");
        if (item.kind == "conductor") {
            // At half span the chord is at 13 m, with 0.75 m of sag.
            for (float z : { 9.f, 10.f, 11.f }) {
                EXPECT_TRUE(std::ranges::any_of(*mesh, [z](const Vertex& vertex) {
                    return glm::distance(vertex.position, glm::vec3(25, 12.25f, z)) < .04f;
                }));
            }
        }
    }
}

/// @brief Check lattice detail, sag, clipping and survey rejection.
/// @details Two towers lie inside a flat site and a third anchors an outgoing span.
TEST(TransmissionScenery, LatticeAndBundles)
{
    auto build = [](std::string text, bool detailed) {
        std::istringstream input(text);
        return transmissionMesh(input, { 0, 0, 500, 200 }, [](glm::vec2) { return 3.f; }, detailed);
    };
    std::string towers = "T 1 40 100 48 9\nT 2 340 100 48 9\nT 3 640 180 48 9\n";
    std::string links = "S 12 1 2 400 4 10\nS 12 2 3 400 4 10\n";
    Mesh far = build(towers + links, false);
    Mesh near = build(towers + links, true);
    ASSERT_FALSE(far->empty());
    EXPECT_GT(near->size(), far->size());
    EXPECT_TRUE(std::ranges::any_of(*near, [](const Vertex& v) { return v.position.x > 499.8f; }));
    EXPECT_TRUE(std::ranges::all_of(*near, [](const Vertex& v) { return v.position.x < 500.002f; }));
    EXPECT_TRUE(std::ranges::any_of(*near, [](const Vertex& v) {
        return std::abs(v.position.x - 190) < .2f && std::abs(v.position.z - 100) < .2f && v.position.y < 46;
    }));
    EXPECT_THROW(build(towers + "S 1 1 9 400 2 5", true), std::invalid_argument);
    EXPECT_THROW(build(towers + "S 1 1 2 400 0 5", true), std::invalid_argument);
    EXPECT_THROW(build(towers + links + links, true), std::invalid_argument);
    EXPECT_THROW(build("T 3 5 10 -2 1", false), std::invalid_argument);
    EXPECT_TRUE(build("", false)->empty());
}

/// @brief Identify explicit paused steps for deterministic systems.
/// @details Ordinary host updates before and after pause remain interactive.
TEST(SimulationChecks, ManualTick)
{
    Registry registry;
    std::vector<bool> flags, entityFlags;
    registry.addBehaviour("probe", { }, [&](Entity&, const Parameters&, const Step& tick) { entityFlags.push_back(tick.manual); });
    World draft;
    Id id = draft.create("probe");
    draft.at(id).scripts.push_back(registry.script("probe"));
    registry.addSystem("clock", [&](World&, const Step& tick) { flags.push_back(tick.manual); });
    Simulation session;
    session.play(draft, registry);
    session.advance(Step::seconds, { });
    session.pause(true);
    session.step({ });
    session.pause(false);
    session.advance(Step::seconds, { });
    EXPECT_EQ(flags, (std::vector<bool> { false, true, false }));
    EXPECT_EQ(entityFlags, flags);
}

}
