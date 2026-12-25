#include "../tools/Codex.h"
#include <gtest/gtest.h>
#include <nlohmann/json.hpp>
#include <orion/Control.h>
#include <orion/Project.h>
#include <unistd.h>

/// @file
/// @brief Exercises public wire requests against live engine state, without a driver.

namespace orion::Tests {

/// @brief Represent protocol fixtures as JSON.
/// @details Tests serialize requests and parse replies at the same string boundary as a real client.
using Json = nlohmann::json;

namespace {
/// @brief Exercise model control against live engine objects.
/// @details Owns all state borrowed by the server for the lifetime of one test client.
struct Client {
    Registry registry; ///< Available project definitions.
    Document document; ///< Shared authored state.
    Simulation simulation; ///< Disposable preview.
    Id selected { 0 }; ///< Selected draft entity.
    View view; ///< Editor navigation state.
    std::filesystem::path file; ///< Launch destination exposed to the server.
    ModelControl server; ///< Protocol adapter bound to the fixture.

    /// @brief Construct a fresh model client.
    /// @details Registers the shared project module and leaves graphics capture unbound.
    /// @param path Optional path defining the initial save scope.
    explicit Client(std::filesystem::path path = { })
        : file(std::move(path))
        , server({ registry, document, simulation, selected, view, file, { } })
    {
        registerProject(registry);
    }

    /// @brief Round-trip one JSON-RPC request.
    /// @details Uses a fixed string ID and parses the server’s serialized reply.
    /// @param method Protocol method name.
    /// @param params Request parameters.
    /// @param busy Simulate an editor gesture in progress.
    /// @return Parsed response envelope including any protocol error.
    Json request(std::string method, Json params = Json::object(), bool busy = false)
    {
        Json line = Json { { "jsonrpc", "2.0" }, { "id", "abc" }, { "method", method }, { "params", params } };
        return Json::parse(server.request(line.dump(), busy));
    }

    /// @brief Complete protocol negotiation.
    /// @details Checks the selected version and verifies the initialized notification has no response.
    void connect()
    {
        Json result = request("initialize",
            { { "protocolVersion", "2025-06-18" }, { "clientInfo", { { "name", "test" }, { "version", "1" } } },
                { "capabilities", Json::object() } });
        EXPECT_EQ(result["result"]["protocolVersion"], "2025-06-18");
        EXPECT_EQ(result["result"]["serverInfo"]["name"], "orion");
        EXPECT_TRUE(server.request(R"({"jsonrpc":"2.0","method":"notifications/initialized"})").empty());
    }

    /// @brief Invoke a discovered tool.
    /// @details Unwraps the JSON-RPC result while retaining the MCP error indicator.
    /// @param name Tool name.
    /// @param args Tool arguments.
    /// @param busy Whether the host should simulate busy input.
    /// @return Tool content and error flag.
    Json call(std::string name, Json args = Json::object(), bool busy = false)
    {
        return request("tools/call", { { "name", name }, { "arguments", args } }, busy).at("result");
    }

    /// @brief Require a successful tool call.
    /// @details Asserts the error flag is clear and parses the first text block.
    /// @param name Tool name.
    /// @param args Tool arguments.
    /// @return Decoded result fields.
    Json success(std::string name, Json args = Json::object())
    {
        Json reply = call(name, args);
        EXPECT_EQ(reply.at("isError"), false) << reply;
        return Json::parse(reply.at("content")[0].at("text").get<std::string>());
    }
};

/// @brief Wrap an edit for a single-operation transaction.
/// @details Uses the same array format as multi-operation requests.
/// @param op Edit object.
/// @return Arguments for the edit tool.
Json batch(Json op)
{
    return { { "edits", Json::array({ op }) } };
}

const Json cube { { "op", "create" }, { "name", "Box" },
    { "mesh", "Cube" } }; ///< Reusable create operation for a registered cube.
}

/// @brief Check the MCP session handshake.
/// @details Exercises negotiation, discovery and protocol errors before and after initialization.
TEST(ModelProtocol, NegotiationDiscoveryAndErrors)
{
    Client client;
    EXPECT_TRUE(client.request("tools/list").contains("error"));
    EXPECT_EQ(Json::parse(client.server.request("{"))["error"]["code"], -32700);
    EXPECT_TRUE(client.server.request(R"({"jsonrpc":"2.0","method":"notifications/cancelled"})").empty());
    client.connect();
    Json notification = { { "jsonrpc", "2.0" }, { "method", "tools/call" },
        { "params", { { "name", "orion_edit" }, { "arguments", batch(cube) } } } };
    EXPECT_TRUE(client.server.request(notification.dump()).empty());
    EXPECT_TRUE(client.document.draft().entities().empty());
    EXPECT_EQ(client.request("ping")["id"], "abc");
    Json tools = client.request("tools/list").at("result").at("tools");
    EXPECT_EQ(tools.size(), 7u);
    for (const Json& tool : tools) {
        EXPECT_EQ(tool["inputSchema"]["type"], "object");
        EXPECT_FALSE(tool["inputSchema"]["additionalProperties"].get<bool>());
    }
    EXPECT_EQ(client.request("not/a/method")["error"]["code"], -32601);
    EXPECT_TRUE(client.request("tools/call", { { "name", "run_shell" } }).contains("error"));
    EXPECT_EQ(client.success("orion_inspect")["count"], 0);
}

/// @brief Verify the history boundary of a model batch.
/// @details A dry run preserves the draft and a committed batch can be undone in one action.
TEST(ModelEditing, OneBatchOneUndoAndDryRunIsPure)
{
    Client client;
    client.connect();
    Json args = batch(cube);
    args["edits"].push_back({ { "op", "create" }, { "name", "Lamp" }, { "light", { { "intensity", 20 } } } });
    args["dryRun"] = true;
    EXPECT_EQ(client.success("orion_edit", args)["ids"].size(), 2u);
    EXPECT_FALSE(client.document.dirty());
    EXPECT_FALSE(client.document.undo());
    args["dryRun"] = false;
    Json result    = client.success("orion_edit", args);
    EXPECT_EQ(result["count"], 2);
    EXPECT_EQ(client.document.draft().at(2).light->intensity, 20);
    EXPECT_EQ(client.success("orion_history", { { "action", "undo" } })["count"], 0);
    EXPECT_EQ(client.success("orion_history", { { "action", "redo" } })["count"], 2);
    client.success("orion_edit",
        batch({ { "op", "update" }, { "id", 1 }, { "parent", 2 }, { "position", { 1, 2, 3 } },
            { "color", { 1, 0, 0 } } }));
    Json state = client.success("orion_inspect");
    EXPECT_EQ(state["entities"][0]["parent"], 2);
    EXPECT_EQ(state["entities"][0]["position"], Json::array({ 1, 2, 3 }));
    EXPECT_TRUE(state["behaviours"].contains("Spin"));
    EXPECT_EQ(client.success("orion_edit", batch({ { "op", "duplicate" }, { "id", 2 } }))["count"], 4);
    EXPECT_EQ(client.success("orion_edit", batch({ { "op", "delete" }, { "id", 2 } }))["count"], 2);
}

/// @brief Reject unsafe edit requests.
/// @details Checks that busy, stale, malformed and partially failing requests leave the document unchanged.
TEST(ModelEditing, BusyStaleInvalidOrPartialRequestsNeverPublish)
{
    Client client;
    client.connect();
    Json revision = client.success("orion_inspect")["revision"];
    EXPECT_EQ(client.call("orion_edit", batch(cube), true)["isError"], true);
    client.document.draft().create("Human");
    client.document.commit();
    Json stale                = batch(cube);
    stale["expectedRevision"] = revision;
    EXPECT_EQ(client.call("orion_edit", stale)["isError"], true);
    World before = client.document.draft();
    for (const char* bad : { R"({"scale":[0,1,1]})", R"({"position":[1,2]})", R"({"mesh":"Nope"})",
             R"({"enabled":"false"})", R"({"parent":1})", R"({"parent":-1})", R"({"id":4294967297})",
             R"({"camera":{"verticalFov":190}})", R"({"camera":{"unknown":4}})",
             R"({"behaviours":[{"key":"Spin","parameters":{"unknown":5}}]})", R"({"filepath":"elsewhere"})" }) {
        Json update { { "op", "update" }, { "id", 1 } };
        update.update(Json::parse(bad));
        Json args = batch(cube);
        args["edits"].push_back(update);
        EXPECT_EQ(client.call("orion_edit", args)["isError"], true) << bad;
        EXPECT_EQ(client.document.draft(), before);
    }
    EXPECT_TRUE(client.document.undo());
    EXPECT_TRUE(client.document.draft().entities().empty());
}

/// @brief Check preview isolation through MCP.
/// @details Exercises runtime controls while preserving the authored state.
TEST(ModelPreview, ControlsTheRuntimeAndLeavesDraftUnchanged)
{
    Client client;
    client.connect();
    Json moving          = cube;
    moving["behaviours"] = Json::array({ { { "key", "Move" }, { "parameters", { { "Metres per second", 6 } } } } });
    client.success("orion_edit", batch(moving));
    client.success("orion_view", { { "select", 1 }, { "eye", { 0, 0, 5 } }, { "target", { 0, 0, 0 } } });
    EXPECT_EQ(client.view.eye.z, 5);
    EXPECT_EQ(client.selected, 1u);
    EXPECT_EQ(client.call("orion_view", { { "eye", { 0, 0, 0 } } })["isError"], true);
    EXPECT_EQ(client.call("orion_preview", { { "action", "step" }, { "ticks", 301 } })["isError"], true);
    EXPECT_FALSE(client.simulation.active());
    client.success("orion_preview", { { "action", "step" }, { "ticks", 30 }, { "movement", { 1, 0, 0 } } });
    Json state = client.success("orion_inspect");
    EXPECT_EQ(state["mode"], "paused");
    EXPECT_NEAR(state["entities"][0]["position"][0].get<float>(), 3, 0.0001);
    EXPECT_EQ(client.call("orion_edit", batch(cube))["isError"], true);
    client.success("orion_preview", { { "action", "resume" } });
    EXPECT_FALSE(client.simulation.paused());
    client.success("orion_preview", { { "action", "pause" } });
    client.success("orion_preview", { { "action", "stop" } });
    EXPECT_EQ(client.success("orion_inspect")["entities"][0]["position"][0], 0);
}

/// @brief Resume movement under a transformed parent.
/// @details Checks world-space displacement across a pause and subsequent Play request.
TEST(ModelPreview, WorldMovementSurvivesParentTransformAndPlayResumes)
{
    Client client;
    client.connect();
    World& draft               = client.document.draft();
    Id parent                  = draft.create("parent");
    draft.at(parent).transform = { { 4, 1, 0 }, { 0, 90, 0 }, { 2, 3, 4 } };
    Id child                   = draft.create("child");
    ASSERT_TRUE(draft.reparent(child, parent));
    draft.at(child).scripts.push_back(client.registry.script("Move"));
    client.document.markSaved();
    World original = draft;
    EXPECT_TRUE(client.call("orion_preview", { { "action", "step" }, { "movement", { 1, 1, 0 } } })["isError"]);
    EXPECT_TRUE(client.call("orion_preview", { { "action", "step" }, { "movement", { 1, 0.003, 0 } } })["isError"]);
    EXPECT_FALSE(client.simulation.active());
    client.success("orion_preview", { { "action", "step" }, { "ticks", 60 }, { "movement", { 1, 0, 0 } } });
    Json state    = client.success("orion_inspect");
    Json position = state.at("entities").at(1).at("worldPosition");
    EXPECT_NEAR(position[0].get<float>(), 7, 0.0001);
    EXPECT_NEAR(position[1].get<float>(), 1, 0.0001);
    EXPECT_NEAR(position[2].get<float>(), 0, 0.0001);
    World paused = client.simulation.world();
    Json reply   = client.call("orion_preview", { { "action", "play" } });
    EXPECT_EQ(reply["isError"], false) << reply;
    EXPECT_FALSE(client.simulation.paused());
    EXPECT_EQ(client.simulation.world(), paused);
    EXPECT_EQ(client.call("orion_preview", { { "action", "play" } })["isError"], true);
    client.success("orion_preview", { { "action", "stop" } });
    EXPECT_EQ(draft, original);
    EXPECT_FALSE(client.document.dirty());
}

/// @brief Exercise the batch size limit.
/// @details Checks one undoable 64-edit transaction and rejects a 65th operation in a batch.
TEST(ModelEditing, Accepts64EditsAsOneCommitAndRejects65)
{
    Client client;
    client.connect();
    Json edits = Json::array();
    for (int i = 0; i < 64; ++i)
        edits.push_back(cube);
    Json created = client.success("orion_edit", { { "edits", edits } });
    EXPECT_EQ(created["count"], 64);
    Json page = client.success("orion_inspect");
    EXPECT_EQ(page["entities"].size(), 32u);
    Json next = client.success("orion_inspect", { { "after", page.at("nextAfter") } });
    EXPECT_EQ(next["entities"].size(), 32u);
    EXPECT_EQ(next["entities"].front()["id"], created["ids"][32]);
    EXPECT_FALSE(next.contains("nextAfter"));
    EXPECT_EQ(client.success("orion_history", { { "action", "undo" } })["count"], 0);
    edits.push_back(cube);
    EXPECT_EQ(client.call("orion_edit", { { "edits", edits } })["isError"], true);
    EXPECT_TRUE(client.document.draft().entities().empty());
    EXPECT_EQ(client.success("orion_history", { { "action", "redo" } })["count"], 64);
}

/// @brief Check component units at their limits.
/// @details Inspects the material, light and camera values returned after editing.
TEST(ModelEditing, PreservesMaterialLightAndCameraUnitsAtTheBounds)
{
    Client client;
    client.connect();
    Json edit = cube;
    edit.update({ { "color", { .25, .5, 1 } }, { "metallic", 1 }, { "roughness", 0 },
        { "light", { { "color", { 0, .5, 1 } }, { "intensity", 2.5 } } }, { "camera", { { "verticalFov", 5 } } } });
    client.success("orion_edit", batch(edit));
    Json entity = client.success("orion_inspect").at("entities").at(0);
    for (const char* key : { "color", "metallic", "roughness", "light", "camera" })
        EXPECT_EQ(entity.at(key), edit.at(key));
    client.success("orion_edit", batch({ { "op", "update" }, { "id", 1 }, { "camera", { { "verticalFov", 150 } } } }));
    EXPECT_EQ(client.document.draft().at(1).camera->verticalFov, 150);
    World before = client.document.draft();
    for (const char* fields : { R"({"color":[-0.1,0,1]})", R"({"metallic":1.01})", R"({"roughness":-0.01})",
             R"({"camera":{"verticalFov":4.99}})", R"({"camera":{"verticalFov":150.01}})",
             R"({"light":{"color":[0,0,2]}})" }) {
        Json update { { "op", "update" }, { "id", 1 } };
        update.update(Json::parse(fields));
        EXPECT_EQ(client.call("orion_edit", batch(update))["isError"], true);
        EXPECT_EQ(client.document.draft(), before);
    }
}

/// @brief Check whole-world validation for edit batches.
/// @details Invalid candidate state must fail for both dry runs and publication.
TEST(ModelEditing, ValidateTheEntireCandidateBeforeDryRunOrCommit)
{
    Client client;
    client.connect();
    World& draft                         = client.document.draft();
    Id existing                          = draft.create("existing");
    draft.at(existing).transform.scale.z = 0;
    client.document.commit();
    World before = draft;
    for (bool dry : { true, false }) {
        Json request      = batch(cube);
        request["dryRun"] = dry;
        EXPECT_EQ(client.call("orion_edit", request)["isError"], true);
        EXPECT_EQ(draft, before);
        EXPECT_EQ(client.selected, 0u);
    }
    Json repair = batch({ { "op", "update" }, { "id", existing }, { "scale", { 1, 1, 1 } } });
    client.success("orion_edit", repair);
    EXPECT_EQ(draft.at(existing).transform.scale.z, 1);
    ASSERT_TRUE(client.document.undo());
    EXPECT_EQ(draft, before);
    ASSERT_TRUE(client.document.undo());
    EXPECT_TRUE(draft.entities().empty());
}

/// @brief Constrain remote saves to the launch file.
/// @details Exercises the original destination and checks rejection when the binding changes.
TEST(ModelHost, SaveIsBoundToTheLaunchPath)
{
    Client unauthorised;
    unauthorised.connect();
    EXPECT_EQ(unauthorised.call("orion_save")["isError"], true);
    std::filesystem::path path
        = std::filesystem::temp_directory_path() / ("orion-llm-" + std::to_string(getpid()) + ".world");
    Client client(path);
    client.connect();
    client.success("orion_edit", batch(cube));
    EXPECT_EQ(client.call("orion_save", { { "path", "other" } })["isError"], true);
    EXPECT_FALSE(std::filesystem::exists(path));
    client.success("orion_save");
    EXPECT_FALSE(client.document.dirty());
    EXPECT_EQ(loadProject(path, client.registry).at(1).name, "Box");
    std::filesystem::remove(path);
    client.file = "other.world";
    EXPECT_EQ(client.call("orion_save")["isError"], true);
}

/// @brief Check session-local launcher configuration.
/// @details Verifies the resolved editor and project arguments without starting a client.
TEST(ModelLaunch, BindsOnlyTheSiblingEditorAndRequestedProject)
{
    std::array<std::string, 2> flags = Launcher::settings("/tmp/bin with spaces/orion-codex", "/tmp/Case \"A\".world");
    EXPECT_EQ(flags[0], R"(mcp_servers.orion.command="/tmp/bin with spaces/editor")");
    EXPECT_EQ(flags[1], R"(mcp_servers.orion.args=["--mcp","/tmp/Case \"A\".world"])");
    EXPECT_EQ(Launcher::settings("/tmp/bin/orion-codex", { })[1], R"(mcp_servers.orion.args=["--mcp"])");
    EXPECT_THROW(Launcher::settings("/tmp/bin/orion-codex", "file.txt"), std::invalid_argument);
}

/// @brief Exercise request limits and recovery.
/// @details Sends excessive nesting and message lengths before a valid follow-up request.
TEST(ModelProtocol, RejectsDeepOrOversizedRequestsAndRecovers)
{
    Client client;
    client.connect();
    EXPECT_EQ(Json::parse(client.server.request(std::string(40, '[') + std::string(40, ']')))["error"]["code"], -32700);
    EXPECT_EQ(
        Json::parse(client.server.request(std::string(ModelControl::maxRequest + 1, ' ')))["error"]["code"], -32600);
    EXPECT_EQ(client.request("ping")["result"], Json::object());
}

/// @brief Check stepped preview controls.
/// @details Ensures the speed modifier and look displacement apply to the requested simulation steps.
TEST(ModelPreview, LookAndFastApplyOnlyToSteppedInput)
{
    Client client;
    client.connect();
    for (const char* action : { "play", "pause", "stop" })
        EXPECT_TRUE(client.call("orion_preview", { { "action", action }, { "fast", true } })["isError"]);
    for (Json bad : { Json::array({ 1 }), Json::array({ 0, 181 }), Json::array({ "x", 0 }) })
        EXPECT_TRUE(client.call("orion_preview", { { "action", "step" }, { "look", bad } })["isError"]);
    EXPECT_FALSE(client.simulation.active());
    EXPECT_TRUE(client.call("orion_preview", { { "action", "step" }, { "actions", 128 } })["isError"]);
    EXPECT_TRUE(client.call("orion_preview", { { "action", "play" }, { "actions", 1 } })["isError"]);
    glm::vec2 look { 0 };
    client.registry.addSystem("Observe", [&](World&, const Step& step) {
        EXPECT_TRUE(step.controls.fast);
        EXPECT_EQ(step.controls.actions, orion::exactEqual(step.time, 0) ? 127u : 0u);
        look += step.controls.look;
    });
    client.success("orion_preview",
        { { "action", "step" }, { "ticks", 2 }, { "look", { 3, -4 } }, { "actions", 127 }, { "fast", true } });
    EXPECT_EQ(look, glm::vec2(6, -8));
    EXPECT_TRUE(client.simulation.paused());
}

}
