#include "../tools/Codex.h"
#include <engine/Control.h>
#include <engine/Project.h>
#include <gtest/gtest.h>
#include <nlohmann/json.hpp>
#include <unistd.h>

/** @file Exercises public wire requests against live engine state, without a driver. */
using namespace Engine;
using Json = nlohmann::json;

namespace {
/// A client with a real document, registry and fixed-step simulation.
struct Client {
    Registry registry;
    Document document;
    Simulation simulation;
    Id selected { 0 };
    View view;
    std::filesystem::path file;
    ModelControl server;

    explicit Client(std::filesystem::path path = { })
        : file(std::move(path))
        , server({ registry, document, simulation, selected, view, file, { } })
    {
        registerProject(registry);
    }

    Json request(std::string method, Json params = Json::object(), bool busy = false)
    {
        auto line = Json { { "jsonrpc", "2.0" }, { "id", "abc" }, { "method", method }, { "params", params } };
        return Json::parse(server.request(line.dump(), busy));
    }

    void connect()
    {
        auto result = request("initialize", { { "protocolVersion", "2025-06-18" }, { "clientInfo", { { "name", "test" }, { "version", "1" } } }, { "capabilities", Json::object() } });
        EXPECT_EQ(result["result"]["protocolVersion"], "2025-06-18");
        EXPECT_TRUE(server.request(R"({"jsonrpc":"2.0","method":"notifications/initialized"})").empty());
    }

    Json call(std::string name, Json args = Json::object(), bool busy = false)
    {
        return request("tools/call", { { "name", name }, { "arguments", args } }, busy).at("result");
    }

    Json success(std::string name, Json args = Json::object())
    {
        auto reply = call(name, args);
        EXPECT_EQ(reply.at("isError"), false) << reply;
        return Json::parse(reply.at("content")[0].at("text").get<std::string>());
    }
};

Json batch(Json op)
{
    return { { "edits", Json::array({ op }) } };
}

const Json cube { { "op", "create" }, { "name", "Box" }, { "mesh", "Cube" } };
}

TEST(ModelProtocol, NegotiationDiscoveryAndErrors)
{
    Client client;
    EXPECT_TRUE(client.request("tools/list").contains("error"));
    EXPECT_EQ(Json::parse(client.server.request("{"))["error"]["code"], -32700);
    EXPECT_TRUE(client.server.request(R"({"jsonrpc":"2.0","method":"notifications/cancelled"})").empty());
    client.connect();
    Json notification = { { "jsonrpc", "2.0" }, { "method", "tools/call" },
        { "params", { { "name", "engine_edit" }, { "arguments", batch(cube) } } } };
    EXPECT_TRUE(client.server.request(notification.dump()).empty());
    EXPECT_TRUE(client.document.draft().entities().empty());
    EXPECT_EQ(client.request("ping")["id"], "abc");
    auto tools = client.request("tools/list").at("result").at("tools");
    EXPECT_EQ(tools.size(), 7u);
    for (const auto& tool : tools) {
        EXPECT_EQ(tool["inputSchema"]["type"], "object");
        EXPECT_FALSE(tool["inputSchema"]["additionalProperties"].get<bool>());
    }
    EXPECT_EQ(client.request("not/a/method")["error"]["code"], -32601);
    EXPECT_TRUE(client.request("tools/call", { { "name", "run_shell" } }).contains("error"));
    EXPECT_EQ(client.success("engine_inspect")["count"], 0);
}

TEST(ModelEditing, OneBatchOneUndoAndDryRunIsPure)
{
    Client client;
    client.connect();
    auto args = batch(cube);
    args["edits"].push_back({ { "op", "create" }, { "name", "Lamp" }, { "light", { { "intensity", 20 } } } });
    args["dryRun"] = true;
    EXPECT_EQ(client.success("engine_edit", args)["ids"].size(), 2u);
    EXPECT_FALSE(client.document.dirty());
    EXPECT_FALSE(client.document.undo());
    args["dryRun"] = false;
    auto result = client.success("engine_edit", args);
    EXPECT_EQ(result["count"], 2);
    EXPECT_EQ(client.document.draft().at(2).light->intensity, 20);
    EXPECT_EQ(client.success("engine_history", { { "action", "undo" } })["count"], 0);
    EXPECT_EQ(client.success("engine_history", { { "action", "redo" } })["count"], 2);
    client.success("engine_edit", batch({ { "op", "update" }, { "id", 1 }, { "parent", 2 }, { "position", { 1, 2, 3 } }, { "color", { 1, 0, 0 } } }));
    auto state = client.success("engine_inspect");
    EXPECT_EQ(state["entities"][0]["parent"], 2);
    EXPECT_EQ(state["entities"][0]["position"], Json::array({ 1, 2, 3 }));
    EXPECT_TRUE(state["behaviours"].contains("Spin"));
    EXPECT_EQ(client.success("engine_edit", batch({ { "op", "duplicate" }, { "id", 2 } }))["count"], 4);
    EXPECT_EQ(client.success("engine_edit", batch({ { "op", "delete" }, { "id", 2 } }))["count"], 2);
}

TEST(ModelEditing, BusyStaleInvalidOrPartialRequestsNeverPublish)
{
    Client client;
    client.connect();
    auto revision = client.success("engine_inspect")["revision"];
    EXPECT_EQ(client.call("engine_edit", batch(cube), true)["isError"], true);
    client.document.draft().create("Human");
    client.document.commit();
    auto stale = batch(cube);
    stale["expectedRevision"] = revision;
    EXPECT_EQ(client.call("engine_edit", stale)["isError"], true);
    auto before = client.document.draft();
    for (auto bad : { R"({"scale":[0,1,1]})", R"({"position":[1,2]})", R"({"mesh":"Nope"})", R"({"enabled":"false"})", R"({"parent":1})", R"({"parent":-1})", R"({"id":4294967297})", R"({"camera":{"verticalFov":190}})", R"({"camera":{"unknown":4}})", R"({"behaviours":[{"key":"Spin","parameters":{"unknown":5}}]})", R"({"filepath":"elsewhere"})" }) {
        Json update { { "op", "update" }, { "id", 1 } };
        update.update(Json::parse(bad));
        auto args = batch(cube);
        args["edits"].push_back(update);
        EXPECT_EQ(client.call("engine_edit", args)["isError"], true) << bad;
        EXPECT_EQ(client.document.draft(), before);
    }
    EXPECT_TRUE(client.document.undo());
    EXPECT_TRUE(client.document.draft().entities().empty());
}

TEST(ModelPreview, ControlsTheRuntimeAndLeavesDraftUnchanged)
{
    Client client;
    client.connect();
    auto moving = cube;
    moving["behaviours"] = Json::array({ { { "key", "Move" }, { "parameters", { { "Metres per second", 6 } } } } });
    client.success("engine_edit", batch(moving));
    client.success("engine_view", { { "select", 1 }, { "eye", { 0, 0, 5 } }, { "target", { 0, 0, 0 } } });
    EXPECT_EQ(client.view.eye.z, 5);
    EXPECT_EQ(client.selected, 1u);
    EXPECT_EQ(client.call("engine_view", { { "eye", { 0, 0, 0 } } })["isError"], true);
    EXPECT_EQ(client.call("engine_preview", { { "action", "step" }, { "ticks", 301 } })["isError"], true);
    EXPECT_FALSE(client.simulation.active());
    client.success("engine_preview", { { "action", "step" }, { "ticks", 30 }, { "movement", { 1, 0, 0 } } });
    auto state = client.success("engine_inspect");
    EXPECT_EQ(state["mode"], "paused");
    EXPECT_NEAR(state["entities"][0]["position"][0].get<float>(), 3, .0001);
    EXPECT_EQ(client.call("engine_edit", batch(cube))["isError"], true);
    client.success("engine_preview", { { "action", "resume" } });
    EXPECT_FALSE(client.simulation.paused());
    client.success("engine_preview", { { "action", "pause" } });
    client.success("engine_preview", { { "action", "stop" } });
    EXPECT_EQ(client.success("engine_inspect")["entities"][0]["position"][0], 0);
}

TEST(ModelPreview, WorldMovementSurvivesParentTransformAndPlayResumes)
{
    Client client;
    client.connect();
    auto& draft = client.document.draft();
    auto parent = draft.create("parent");
    draft.at(parent).transform = { { 4, 1, 0 }, { 0, 90, 0 }, { 2, 3, 4 } };
    auto child = draft.create("child");
    ASSERT_TRUE(draft.reparent(child, parent));
    draft.at(child).scripts.push_back(client.registry.script("Move"));
    client.document.markSaved();
    auto original = draft;
    EXPECT_TRUE(client.call("engine_preview", { { "action", "step" }, { "movement", { 1, 1, 0 } } })["isError"]);
    EXPECT_TRUE(client.call("engine_preview", { { "action", "step" }, { "movement", { 1, .003, 0 } } })["isError"]);
    EXPECT_FALSE(client.simulation.active());
    client.success("engine_preview", { { "action", "step" }, { "ticks", 60 }, { "movement", { 1, 0, 0 } } });
    auto state = client.success("engine_inspect");
    auto position = state.at("entities").at(1).at("worldPosition");
    EXPECT_NEAR(position[0].get<float>(), 7, .0001);
    EXPECT_NEAR(position[1].get<float>(), 1, .0001);
    EXPECT_NEAR(position[2].get<float>(), 0, .0001);
    auto paused = client.simulation.world();
    auto reply = client.call("engine_preview", { { "action", "play" } });
    EXPECT_EQ(reply["isError"], false) << reply;
    EXPECT_FALSE(client.simulation.paused());
    EXPECT_EQ(client.simulation.world(), paused);
    EXPECT_EQ(client.call("engine_preview", { { "action", "play" } })["isError"], true);
    client.success("engine_preview", { { "action", "stop" } });
    EXPECT_EQ(draft, original);
    EXPECT_FALSE(client.document.dirty());
}

TEST(ModelEditing, Accepts64EditsAsOneCommitAndRejects65)
{
    Client client;
    client.connect();
    Json edits = Json::array();
    for (int i = 0; i < 64; ++i)
        edits.push_back(cube);
    auto created = client.success("engine_edit", { { "edits", edits } });
    EXPECT_EQ(created["count"], 64);
    auto page = client.success("engine_inspect");
    EXPECT_EQ(page["entities"].size(), 32u);
    auto next = client.success("engine_inspect", { { "after", page.at("nextAfter") } });
    EXPECT_EQ(next["entities"].size(), 32u);
    EXPECT_EQ(next["entities"].front()["id"], created["ids"][32]);
    EXPECT_FALSE(next.contains("nextAfter"));
    EXPECT_EQ(client.success("engine_history", { { "action", "undo" } })["count"], 0);
    edits.push_back(cube);
    EXPECT_EQ(client.call("engine_edit", { { "edits", edits } })["isError"], true);
    EXPECT_TRUE(client.document.draft().entities().empty());
    EXPECT_EQ(client.success("engine_history", { { "action", "redo" } })["count"], 64);
}

TEST(ModelEditing, PreservesMaterialLightAndCameraUnitsAtTheBounds)
{
    Client client;
    client.connect();
    Json edit = cube;
    edit.update({ { "color", { .25, .5, 1 } }, { "metallic", 1 }, { "roughness", 0 },
        { "light", { { "color", { 0, .5, 1 } }, { "intensity", 2.5 } } }, { "camera", { { "verticalFov", 5 } } } });
    client.success("engine_edit", batch(edit));
    auto entity = client.success("engine_inspect").at("entities").at(0);
    for (auto key : { "color", "metallic", "roughness", "light", "camera" })
        EXPECT_EQ(entity.at(key), edit.at(key));
    client.success("engine_edit", batch({ { "op", "update" }, { "id", 1 }, { "camera", { { "verticalFov", 150 } } } }));
    EXPECT_EQ(client.document.draft().at(1).camera->verticalFov, 150);
    auto before = client.document.draft();
    for (auto fields : { R"({"color":[-0.1,0,1]})", R"({"metallic":1.01})", R"({"roughness":-0.01})",
             R"({"camera":{"verticalFov":4.99}})", R"({"camera":{"verticalFov":150.01}})", R"({"light":{"color":[0,0,2]}})" }) {
        Json update { { "op", "update" }, { "id", 1 } };
        update.update(Json::parse(fields));
        EXPECT_EQ(client.call("engine_edit", batch(update))["isError"], true);
        EXPECT_EQ(client.document.draft(), before);
    }
}

TEST(ModelEditing, ValidateTheEntireCandidateBeforeDryRunOrCommit)
{
    Client client;
    client.connect();
    auto& draft = client.document.draft();
    auto existing = draft.create("existing");
    draft.at(existing).transform.scale.z = 0;
    client.document.commit();
    auto before = draft;
    for (bool dry : { true, false }) {
        auto request = batch(cube);
        request["dryRun"] = dry;
        EXPECT_EQ(client.call("engine_edit", request)["isError"], true);
        EXPECT_EQ(draft, before);
        EXPECT_EQ(client.selected, 0u);
    }
    auto repair = batch({ { "op", "update" }, { "id", existing }, { "scale", { 1, 1, 1 } } });
    client.success("engine_edit", repair);
    EXPECT_EQ(draft.at(existing).transform.scale.z, 1);
    ASSERT_TRUE(client.document.undo());
    EXPECT_EQ(draft, before);
    ASSERT_TRUE(client.document.undo());
    EXPECT_TRUE(draft.entities().empty());
}

TEST(ModelHost, SaveIsBoundToTheLaunchPath)
{
    Client unauthorised;
    unauthorised.connect();
    EXPECT_EQ(unauthorised.call("engine_save")["isError"], true);
    auto path = std::filesystem::temp_directory_path() / ("engine-llm-" + std::to_string(getpid()) + ".world");
    Client client(path);
    client.connect();
    client.success("engine_edit", batch(cube));
    EXPECT_EQ(client.call("engine_save", { { "path", "other" } })["isError"], true);
    EXPECT_FALSE(std::filesystem::exists(path));
    client.success("engine_save");
    EXPECT_FALSE(client.document.dirty());
    EXPECT_EQ(loadProject(path, client.registry).at(1).name, "Box");
    std::filesystem::remove(path);
    client.file = "other.world";
    EXPECT_EQ(client.call("engine_save")["isError"], true);
}

TEST(ModelLaunch, BindsOnlyTheSiblingEditorAndRequestedProject)
{
    auto flags = Launcher::settings("/tmp/bin with spaces/engine-codex", "/tmp/Case \"A\".world");
    EXPECT_EQ(flags[0], R"(mcp_servers.engine.command="/tmp/bin with spaces/editor")");
    EXPECT_EQ(flags[1], R"(mcp_servers.engine.args=["--mcp","/tmp/Case \"A\".world"])");
    EXPECT_EQ(Launcher::settings("/tmp/bin/engine-codex", { })[1], R"(mcp_servers.engine.args=["--mcp"])");
    EXPECT_THROW(Launcher::settings("/tmp/bin/engine-codex", "file.txt"), std::invalid_argument);
}

TEST(ModelProtocol, RejectsDeepOrOversizedRequestsAndRecovers)
{
    Client client;
    client.connect();
    EXPECT_EQ(Json::parse(client.server.request(std::string(40, '[') + std::string(40, ']')))["error"]["code"], -32700);
    EXPECT_EQ(Json::parse(client.server.request(std::string(ModelControl::maxRequest + 1, ' ')))["error"]["code"], -32600);
    EXPECT_EQ(client.request("ping")["result"], Json::object());
}

TEST(ModelPreview, LookAndFastApplyOnlyToSteppedInput)
{
    Client client;
    client.connect();
    for (auto action : { "play", "pause", "stop" })
        EXPECT_TRUE(client.call("engine_preview", { { "action", action }, { "fast", true } })["isError"]);
    for (auto bad : { Json::array({ 1 }), Json::array({ 0, 181 }), Json::array({ "x", 0 }) })
        EXPECT_TRUE(client.call("engine_preview", { { "action", "step" }, { "look", bad } })["isError"]);
    EXPECT_FALSE(client.simulation.active());
    glm::vec2 look { 0 };
    client.registry.addSystem("Observe", [&](World&, const Step& step) {
        EXPECT_TRUE(step.controls.fast);
        look += step.controls.look;
    });
    client.success("engine_preview", { { "action", "step" }, { "ticks", 2 }, { "look", { 3, -4 } }, { "fast", true } });
    EXPECT_EQ(look, glm::vec2(6, -8));
    EXPECT_TRUE(client.simulation.paused());
}
