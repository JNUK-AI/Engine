#include "Tools.h"
#include <algorithm>
#include <cmath>
#include <engine/Project.h>
#include <stdexcept>

namespace Engine::Tools {
namespace {
    void require(bool ok, const std::string& reason)
    {
        if (!ok)
            throw std::invalid_argument(reason);
    }

    Json vector(glm::vec3 v)
    {
        return Json::array({ v.x, v.y, v.z });
    }

    glm::vec3 coordinates(const Json& value)
    {
        return { value.at(0).get<float>(), value.at(1).get<float>(), value.at(2).get<float>() };
    }

    const World& current(const ControlTarget& target)
    {
        return target.simulation.active() ? target.simulation.world() : target.document.draft();
    }

    /// The runtime fallback deliberately matches the standalone player.
    View camera(const ControlTarget& target)
    {
        if (target.simulation.active())
            return extract(target.simulation.world(), View()).view;
        return target.view;
    }

    /// Return model-relevant values without reading linked files or exposing filesystem paths.
    Json describe(const World& world, Id id, const Entity& entity)
    {
        auto& t = entity.transform;
        Json result {
            { "id", id }, { "name", entity.name }, { "parent", world.parent(id) },
            { "enabled", entity.enabled }, { "visible", world.visible(id) },
            { "position", vector(t.position) }, { "rotation", vector(t.rotation) }, { "scale", vector(t.scale) },
            { "worldPosition", vector(glm::vec3(world.matrix(id)[3])) }, { "behaviours", Json::array() }
        };
        if (entity.surface) {
            const auto& s = *entity.surface;
            result["mesh"] = s.key.empty() ? "(linked OBJ)" : s.key;
            result["color"] = vector(s.color);
            result["metallic"] = s.metallic;
            result["roughness"] = s.roughness;
        }
        if (entity.camera)
            result["camera"] = { { "verticalFov", entity.camera->verticalFov } };
        if (entity.light)
            result["light"] = { { "intensity", entity.light->intensity }, { "color", vector(entity.light->color) } };
        for (auto& script : entity.scripts)
            result["behaviours"].push_back({ { "key", script.key }, { "parameters", script.parameters } });
        return result;
    }

    Json inspect(const ControlTarget& target, const Json& args)
    {
        Json result { { "entities", Json::array() }, { "meshes", Json::array() }, { "behaviours", Json::object() } };
        for (auto& [key, mesh] : target.registry.meshes())
            result["meshes"].push_back(key);
        for (auto& [key, entry] : target.registry.behaviours())
            result["behaviours"][key] = entry.first;
        const auto& world = current(target);
        auto& entities = world.entities();
        auto it = entities.upper_bound(args.value("after", Id { 0 }));
        size_t limit = args.value("limit", 32u);
        while (it != entities.end() && result["entities"].size() < limit) {
            result["entities"].push_back(describe(world, it->first, it->second));
            ++it;
        }
        if (it != entities.end())
            result["nextAfter"] = result["entities"].back()["id"];
        auto view = camera(target);
        result["view"] = { { "eye", vector(view.eye) }, { "target", vector(view.target) }, { "verticalFov", view.verticalFov } };
        return result;
    }

    void surface(Entity& entity, const Json& edit, const Registry& registry)
    {
        if (edit.contains("mesh")) {
            if (edit["mesh"].is_null())
                entity.surface.reset();
            else {
                auto key = edit["mesh"].get<std::string>();
                require(registry.meshes().contains(key), "Unregistered mesh: " + key);
                if (!entity.surface)
                    entity.surface.emplace();
                entity.surface->mesh = registry.mesh(key);
                entity.surface->key = key;
                entity.surface->source.clear();
            }
        }
        if (!edit.contains("color") && !edit.contains("metallic") && !edit.contains("roughness"))
            return;
        require(entity.surface.has_value(), "Material fields require a mesh");
        auto& s = *entity.surface;
        if (edit.contains("color"))
            s.color = coordinates(edit["color"]);
        s.metallic = edit.value("metallic", s.metallic);
        s.roughness = edit.value("roughness", s.roughness);
    }

    /// Missing fields preserve components. Explicit null removes an optional component.
    void components(Entity& entity, const Json& edit, const Registry& registry)
    {
        surface(entity, edit, registry);
        if (edit.contains("camera")) {
            auto& lens = edit["camera"];
            if (lens.is_null())
                entity.camera.reset();
            else
                entity.camera = Lens { lens.value("verticalFov", entity.camera.value_or(Lens()).verticalFov) };
        }
        if (edit.contains("light")) {
            auto& lamp = edit["light"];
            if (lamp.is_null())
                entity.light.reset();
            else {
                auto light = entity.light.value_or(Light());
                if (lamp.contains("color"))
                    light.color = coordinates(lamp["color"]);
                light.intensity = lamp.value("intensity", light.intensity);
                entity.light = light;
            }
        }
        if (!edit.contains("behaviours"))
            return;
        entity.scripts.clear();
        for (auto& entry : edit["behaviours"]) {
            auto key = entry.at("key").get<std::string>();
            require(registry.behaviours().contains(key), "Unregistered behaviour: " + key);
            auto script = registry.script(key);
            if (entry.contains("parameters")) {
                for (auto& [name, value] : entry["parameters"].items()) {
                    require(script.parameters.contains(name), "Unknown parameter for " + key + ": " + name);
                    script.parameters.at(name) = value.get<float>();
                }
            }
            entity.scripts.push_back(std::move(script));
        }
    }

    Id applyEdit(World& world, const Registry& registry, const Json& edit)
    {
        auto op = edit.at("op").get<std::string>();
        Id id = edit.value("id", Id { 0 });
        if (op == "create") {
            require(!id && edit.contains("name"), "Create needs a name and no id");
            id = world.create(edit.at("name").get<std::string>());
        } else {
            require(world.contains(id), "Missing or unknown entity id " + std::to_string(id));
            if (op == "duplicate" || op == "delete") {
                require(edit.size() == 2, op + " only accepts op and id");
                if (op == "duplicate")
                    return world.duplicate(id);
                world.erase(id);
                return id;
            }
        }
        if (edit.contains("parent"))
            require(world.reparent(id, edit.at("parent").get<Id>()), "Missing parent or hierarchy cycle");
        auto& entity = world.at(id);
        entity.name = edit.value("name", entity.name);
        entity.enabled = edit.value("enabled", entity.enabled);
        if (edit.contains("position"))
            entity.transform.position = coordinates(edit["position"]);
        if (edit.contains("rotation"))
            entity.transform.rotation = coordinates(edit["rotation"]);
        if (edit.contains("scale"))
            entity.transform.scale = coordinates(edit["scale"]);
        components(entity, edit, registry);
        return id;
    }

    /// A failed edit, including a late failure in a batch, never touches history.
    Json transaction(ControlTarget& target, const Json& args)
    {
        auto& doc = target.document;
        World candidate = doc.draft();
        Json ids = Json::array();
        bool dry = args.value("dryRun", false);
        for (auto& edit : args.at("edits")) {
            try {
                ids.push_back(applyEdit(candidate, target.registry, edit));
                require(candidate.entities().size() <= std::max<size_t>(4096, doc.draft().entities().size()), "Model editing capacity reached");
            } catch (const std::exception& error) {
                throw std::invalid_argument("edits[" + std::to_string(ids.size()) + "]: " + error.what());
            }
        }
        // The candidate includes untouched entities and branches copied by duplicate.
        for (const auto& [id, entity] : candidate.entities())
            validateEntity(entity);
        Json result { { "ids", ids }, { "dryRun", dry }, { "candidateCount", candidate.entities().size() } };
        if (!dry) {
            doc.draft() = std::move(candidate);
            doc.commit();
            auto last = ids.back().get<Id>();
            target.selected = doc.draft().contains(last) ? last : 0;
        }
        return result;
    }

    Json setView(ControlTarget& target, const Json& args)
    {
        auto& world = target.document.draft();
        Id selected = args.value("select", target.selected);
        require(!selected || world.contains(selected), "Selection does not exist");
        auto view = target.view;
        if (args.contains("eye"))
            view.eye = coordinates(args["eye"]);
        if (args.contains("target"))
            view.target = coordinates(args["target"]);
        if (args.value("focus", false)) {
            require(selected && !args.contains("target"), "Focus needs a selection and no explicit target");
            auto center = glm::vec3(world.matrix(selected)[3]);
            if (!args.contains("eye"))
                view.eye += center - view.target;
            view.target = center;
        }
        auto forward = view.target - view.eye;
        require(glm::length(forward) > .001f && glm::length(glm::cross(glm::normalize(forward), view.up)) > .001f, "Eye and target must define a nonvertical view");
        target.view = view;
        target.selected = selected;
        return { { "eye", vector(view.eye) }, { "target", vector(view.target) } };
    }

    void preview(ControlTarget& target, const Json& args)
    {
        auto& session = target.simulation;
        auto action = args.at("action").get<std::string>();
        if (action != "step")
            require(!args.contains("ticks") && !args.contains("movement") && !args.contains("look") && !args.contains("fast"), "Input and ticks apply only to step");
        if (action == "play")
            session.play(target.document.draft(), target.registry);
        else if (action == "step") {
            auto movement = args.contains("movement") ? coordinates(args["movement"]) : glm::vec3(0);
            require(glm::length(movement) <= 1.f, "Movement length must be at most one");
            Controls controls;
            if (args.contains("look"))
                controls.look = { args["look"][0].get<float>(), args["look"][1].get<float>() };
            controls.fast = args.value("fast", false);
            if (!session.active())
                session.play(target.document.draft(), target.registry);
            session.pause(true);
            try {
                int ticks = args.value("ticks", 1);
                for (int i = 0; i < ticks; ++i)
                    session.step(movement, controls);
            } catch (...) {
                session.stop();
                throw;
            }
        } else {
            require(session.active(), "No active preview");
            if (action == "stop")
                session.stop();
            else
                session.pause(action == "pause");
        }
    }
}

Json summary(const ControlTarget& target, bool canSave)
{
    auto& session = target.simulation;
    return {
        { "mode", !session.active() ? "editing" : session.paused() ? "paused"
                                                                   : "playing" },
        { "count", current(target).entities().size() }, { "selected", target.selected },
        { "dirty", target.document.dirty() }, { "canSave", canSave && !session.active() }
    };
}

Json execute(ControlTarget& target, const std::string& name, const Json& args, bool canSave)
{
    if (name == "engine_inspect")
        return inspect(target, args);
    if (name == "engine_capture") {
        require(bool(target.capture), "This host has no renderer");
        auto frame = target.simulation.active() ? extract(current(target), View()) : extract(current(target), target.view, false);
        return { { "image", target.capture(frame) } };
    }
    if (name == "engine_preview") {
        preview(target, args);
        return Json::object();
    }
    require(!target.simulation.active(), "Stop preview before editing, navigating or saving");
    if (name == "engine_edit")
        return transaction(target, args);
    if (name == "engine_view")
        return setView(target, args);
    if (name == "engine_history") {
        bool redo = args.at("action") == "redo";
        require(redo ? target.document.redo() : target.document.undo(), "No available history in that direction");
        if (!target.document.draft().contains(target.selected))
            target.selected = 0;
    } else if (name == "engine_save") {
        require(canSave, "Save requires the original .world path passed at launch");
        saveProject(target.file, target.document.draft());
        target.document.markSaved();
    } else
        throw std::invalid_argument("Unknown tool");
    return Json::object();
}
}
