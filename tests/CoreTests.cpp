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
    Id child  = world.create("child");
    EXPECT_NE(parent, 0u);
    EXPECT_THROW(world.create("zero", 0), std::invalid_argument);
    EXPECT_THROW(world.create("duplicate", child), std::invalid_argument);
    EXPECT_EQ(world.at(child).name, "child");
    world.at(parent).transform.position.x = 2;
    world.at(parent).transform.rotation.y = 90;
    world.at(child).transform.position.z  = 3;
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
    Id root  = world.create("A");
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
    EXPECT_NEAR(result.x, 22, 0.0001);
    EXPECT_NEAR(result.y, 26, 0.0001);
    EXPECT_NEAR(result.z, 28, 0.0001);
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
    registry.addBehaviour(
        "Test", { { "gain", 2 } }, [n = 0](Entity& entity, const Parameters& p, const Step& step) mutable {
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
    Id b      = world.duplicate(a);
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
        if (!static_cast<bool>(id)) {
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
    registry.addBehaviour(
        "Accumulate", { { "speed", 1 } }, [n = 0](Entity& e, const Parameters& values, const Step&) mutable {
            e.transform.position.y += ++n * values.at("speed");
        });
    World world;
    Id id = world.create("A");
    world.at(id).scripts.push_back(registry.script("Accumulate"));
    registry.addSystem(
        "Accelerate", [id](World& state, const Step&) { ++state.at(id).scripts[0].parameters.at("speed"); });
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
    auto mesh  = std::make_shared<std::vector<Vertex>>(*registry.mesh("Plane"));
    auto maps  = std::make_shared<DetailMaps>();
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
    mesh->front().uv.x   = std::numeric_limits<float>::infinity();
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
    auto mesh            = std::make_shared<std::vector<Vertex>>(*registry.mesh("Cube"));
    mesh->front().tint.g = -1;
    EXPECT_THROW(registry.addMesh("Bad colour", mesh), std::invalid_argument);
    mesh->front().tint.g = 1;
    mesh->front().unlit  = std::numeric_limits<float>::quiet_NaN();
    EXPECT_THROW(registry.addMesh("Bad light", mesh), std::invalid_argument);
}

/// @brief Combine complete tile triangles into independent storage.
/// @details Preserve nonuniform paint and reject incomplete source meshes.
TEST(Modules, CombinesSurfaceMeshes)
{
    Registry registry;
    auto tile           = std::make_shared<std::vector<Vertex>>(*registry.mesh("Plane"));
    tile->front().tint  = { .5f, .25f, .125f };
    tile->front().unlit = .75f;
    std::array<Surface, 2> parts;
    parts[0].mesh = registry.mesh("Plane");
    EXPECT_THROW(combineMeshes(parts), std::invalid_argument);
    parts[1].mesh = tile;
    Mesh joined   = combineMeshes(parts);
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
    auto mesh  = std::make_shared<std::vector<Vertex>>(*registry.mesh("Plane"));
    Vertex& v  = mesh->at(4);
    auto check = [&](float& channel, const char* name) {
        for (float bad : { std::nextafter(0.f, -1.f), std::nextafter(1.f, 2.f), std::numeric_limits<float>::infinity(),
                 std::numeric_limits<float>::quiet_NaN() }) {
            channel = bad;
            try {
                registry.addMesh("Test tile", mesh);
                FAIL() << "Accepted invalid " << name;
            } catch (const std::invalid_argument& error) {
                std::string message(error.what());
                EXPECT_NE(message.find("Test tile"), std::string::npos) << message;
                EXPECT_NE(message.find("vertex 4"), std::string::npos) << message;
                EXPECT_NE(message.find(std::string(name) + "="), std::string::npos) << message;
                if ((bad > 1) && std::isfinite(bad)) {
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
    mesh->back().opacity  = .25f;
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
    registry.addBehaviour(
        "Watch", { }, [](Entity&, const Parameters&, const Step& tick) { EXPECT_FLOAT_EQ(tick.apertures.x, .75f); });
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
        if (orion::exactEqual(v.position.y, 1)) {
            EXPECT_GT(v.normal.y, 0);
        }
    }
}

}
