#include "Tools.h"
#include <algorithm>
#include <cmath>
#include <orion/Project.h>
#include <stdexcept>

namespace orion::control {
namespace {
    /// @brief Require a valid operation precondition.
    /// @details Throws std::invalid_argument with a client-facing diagnostic if the check fails.
    /// @param ok Condition required for the operation.
    /// @param reason Rejection message.
    void require(bool ok, const std::string& reason)
    {
        if (!ok)
            throw std::invalid_argument(reason);
    }

    /// @brief Encode a three-component value.
    /// @details Preserves the component order used for positions, angles and colours.
    /// @param v Vector to serialize.
    /// @return JSON array in X, Y, Z order.
    Json vector(glm::vec3 v)
    {
        return Json::array({ v.x, v.y, v.z });
    }

    /// @brief Decode a validated coordinate triple.
    /// @details Reads three numeric entries in display order and converts to single precision.
    /// @param value Three-element JSON array.
    /// @return Vector with matching X, Y and Z components.
    glm::vec3 coordinates(const Json& value)
    {
        return { value.at(0).get<float>(), value.at(1).get<float>(), value.at(2).get<float>() };
    }

    /// @brief Select the world visible to model tools.
    /// @details An active preview takes precedence over the authored draft even while paused.
    /// @param target Host state to inspect.
    /// @return Borrowed world valid until the session or document changes.
    const World& current(const ControlTarget& target)
    {
        return target.simulation.active() ? target.simulation.world() : target.document.draft();
    }

    /// @brief Resolve the model inspection view.
    /// @details During Play, camera extraction uses the same fallback as the standalone player.
    /// @param target Host containing the editor and runtime views.
    /// @return Current camera snapshot.
    View camera(const ControlTarget& target)
    {
        if (target.simulation.active())
            return extract(target.simulation.world(), View()).view;
        return target.view;
    }

    /// @brief Describe a single entity for model inspection.
    /// @details Reports component and hierarchy data without reading linked files or exposing their paths.
    /// @param world World used to resolve transforms and visibility.
    /// @param id Live entity identity.
    /// @param entity Component bundle associated with the identity.
    /// @return Entity description for a page of results.
    Json describe(const World& world, Id id, const Entity& entity)
    {
        const Transform& t = entity.transform;
        Json result {
            { "id", id }, { "name", entity.name }, { "parent", world.parent(id) },
            { "enabled", entity.enabled }, { "visible", world.visible(id) },
            { "position", vector(t.position) }, { "rotation", vector(t.rotation) }, { "scale", vector(t.scale) },
            { "worldPosition", vector(glm::vec3(world.matrix(id)[3])) }, { "behaviours", Json::array() }
        };
        if (entity.surface) {
            const Surface& s = *entity.surface;
            result["mesh"] = s.key.empty() ? "(linked OBJ)" : s.key;
            result["color"] = vector(s.color);
            result["metallic"] = s.metallic;
            result["roughness"] = s.roughness;
        }
        if (entity.camera)
            result["camera"] = { { "verticalFov", entity.camera->verticalFov } };
        if (entity.light)
            result["light"] = { { "intensity", entity.light->intensity }, { "color", vector(entity.light->color) } };
        for (const Script& script : entity.scripts)
            result["behaviours"].push_back({ { "key", script.key }, { "parameters", script.parameters } });
        return result;
    }

    /// @brief Inspect a page of the current world.
    /// @details Walks in increasing ID order and includes the active view and available project definitions.
    /// @param target Editor bindings to inspect.
    /// @param args Optional exclusive cursor and page limit.
    /// @return Inspection payload with a continuation cursor when more entities remain.
    Json inspect(const ControlTarget& target, const Json& args)
    {
        Json result { { "entities", Json::array() }, { "meshes", Json::array() }, { "behaviours", Json::object() } };
        for (auto& [key, mesh] : target.registry.meshes())
            result["meshes"].push_back(key);
        for (auto& [key, entry] : target.registry.behaviours())
            result["behaviours"][key] = entry.first;
        const World& world = current(target);
        const std::map<Id, Entity>& entities = world.entities();
        decltype(entities.begin()) it = entities.upper_bound(args.value("after", Id { 0 }));
        size_t limit = args.value("limit", 32u);
        while (it != entities.end() && result["entities"].size() < limit) {
            result["entities"].push_back(describe(world, it->first, it->second));
            ++it;
        }
        if (it != entities.end())
            result["nextAfter"] = result["entities"].back()["id"];
        View view = camera(target);
        result["view"] = { { "eye", vector(view.eye) }, { "target", vector(view.target) }, { "verticalFov", view.verticalFov } };
        return result;
    }

    /// @brief Apply geometry and material edits.
    /// @details Resolves registered meshes and permits explicit removal of the surface.
    /// @param entity Candidate entity to update.
    /// @param edit Validated component fields.
    /// @param registry Available mesh definitions.
    void surface(Entity& entity, const Json& edit, const Registry& registry)
    {
        if (edit.contains("mesh")) {
            if (edit["mesh"].is_null())
                entity.surface.reset();
            else {
                const std::string key = edit["mesh"].get<std::string>();
                require(registry.meshes().contains(key), "Unregistered mesh: " + key);
                if (!entity.surface)
                    entity.surface.emplace();
                registry.setMesh(*entity.surface, key);
            }
        }
        if (!edit.contains("color") && !edit.contains("metallic") && !edit.contains("roughness"))
            return;
        require(entity.surface.has_value(), "Material fields require a mesh");
        Surface& s = *entity.surface;
        if (edit.contains("color"))
            s.color = coordinates(edit["color"]);
        s.metallic = edit.value("metallic", s.metallic);
        s.roughness = edit.value("roughness", s.roughness);
    }

    /// @brief Update optional components and behaviours.
    /// @details Omitted fields are preserved. Explicit null removes an optional component where allowed.
    /// @param entity Candidate entity to update.
    /// @param edit Validated component changes.
    /// @param registry Mesh and behaviour definitions.
    void components(Entity& entity, const Json& edit, const Registry& registry)
    {
        surface(entity, edit, registry);
        if (edit.contains("camera")) {
            const Json& lens = edit["camera"];
            if (lens.is_null())
                entity.camera.reset();
            else
                entity.camera = Lens { lens.value("verticalFov", entity.camera.value_or(Lens()).verticalFov) };
        }
        if (edit.contains("light")) {
            const Json& lamp = edit["light"];
            if (lamp.is_null())
                entity.light.reset();
            else {
                Light light = entity.light.value_or(Light());
                if (lamp.contains("color"))
                    light.color = coordinates(lamp["color"]);
                light.intensity = lamp.value("intensity", light.intensity);
                entity.light = light;
            }
        }
        if (!edit.contains("behaviours"))
            return;
        entity.scripts.clear();
        for (const Json& entry : edit["behaviours"]) {
            const std::string key = entry.at("key").get<std::string>();
            require(registry.behaviours().contains(key), "Unregistered behaviour: " + key);
            Script script = registry.script(key);
            if (entry.contains("parameters")) {
                for (auto& [name, value] : entry["parameters"].items()) {
                    require(script.parameters.contains(name), "Unknown parameter for " + key + ": " + name);
                    script.parameters.at(name) = value.get<float>();
                }
            }
            entity.scripts.push_back(std::move(script));
        }
    }

    /// @brief Apply one operation to a candidate world.
    /// @details Handles creation, subtree operations and component changes. Invalid identities or parent
    /// links throw before publication.
    /// @param world Scratch world to modify.
    /// @param registry Available project definitions.
    /// @param edit One validated operation.
    /// @return Affected identity, including the former ID on deletion.
    Id applyEdit(World& world, const Registry& registry, const Json& edit)
    {
        const std::string op = edit.at("op").get<std::string>();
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
        Entity& entity = world.at(id);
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

    /// @brief Process an atomic batch of edits.
    /// @details Validates the complete candidate before a single commit. Failed operations and dry runs leave
    /// history and selection unchanged.
    /// @param target Editor state to publish into on success.
    /// @param args Ordered edits and optional dry-run flag.
    /// @return Affected IDs, candidate count and dry-run status.
    Json transaction(ControlTarget& target, const Json& args)
    {
        Document& doc = target.document;
        World candidate = doc.draft();
        Json ids = Json::array();
        bool dry = args.value("dryRun", false);
        for (const Json& edit : args.at("edits")) {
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
            const Id last = ids.back().get<Id>();
            target.selected = doc.draft().contains(last) ? last : 0;
        }
        return result;
    }

    /// @brief Change selection and editor framing.
    /// @details Checks the entity and the view direction before publishing either change.
    /// @param target Editor selection and view to update.
    /// @param args Optional selection, eye, target and focus controls.
    /// @return Resolved eye and target coordinates.
    Json setView(ControlTarget& target, const Json& args)
    {
        World& world = target.document.draft();
        Id selected = args.value("select", target.selected);
        require(!selected || world.contains(selected), "Selection does not exist");
        View view = target.view;
        if (args.contains("eye"))
            view.eye = coordinates(args["eye"]);
        if (args.contains("target"))
            view.target = coordinates(args["target"]);
        if (args.value("focus", false)) {
            require(selected && !args.contains("target"), "Focus needs a selection and no explicit target");
            glm::vec3 center(world.matrix(selected)[3]);
            if (!args.contains("eye"))
                view.eye += center - view.target;
            view.target = center;
        }
        glm::vec3 forward = view.target - view.eye;
        require(glm::length(forward) > .001f && glm::length(glm::cross(glm::normalize(forward), view.up)) > .001f, "Eye and target must define a nonvertical view");
        target.view = view;
        target.selected = selected;
        return { { "eye", vector(view.eye) }, { "target", vector(view.target) } };
    }

    /// @brief Advance a paused preview with explicit controls.
    /// @details Apply actions only on the first tick and discard the session on failure.
    /// @param target Editor state supplying the draft and preview.
    /// @param args Validated tick count and controls.
    void stepPreview(ControlTarget& target, const Json& args)
    {
        Simulation& session = target.simulation;
        glm::vec3 movement = args.contains("movement") ? coordinates(args["movement"]) : glm::vec3(0);
        require(glm::length(movement) <= 1.f, "Movement length must be at most one");
        Controls controls;
        if (args.contains("look"))
            controls.look = { args["look"][0].get<float>(), args["look"][1].get<float>() };
        controls.fast = args.value("fast", false);
        controls.actions = args.value("actions", 0u);
        if (!session.active())
            session.play(target.document.draft(), target.registry);
        session.pause(true);
        try {
            int ticks = args.value("ticks", 1);
            for (int i = 0; i < ticks; ++i) {
                session.step(movement, controls);
                controls.actions = 0;
            }
        } catch (...) {
            session.stop();
            throw;
        }
    }

    /// @brief Drive the disposable simulation.
    /// @details Explicit steps use a paused session. If a step throws, the failed preview is stopped before
    /// propagation.
    /// @param target Editor state containing the authored world and preview.
    /// @param args Requested action and optional tick inputs.
    void preview(ControlTarget& target, const Json& args)
    {
        Simulation& session = target.simulation;
        const std::string action = args.at("action").get<std::string>();
        if (action != "step")
            require(!args.contains("ticks") && !args.contains("movement") && !args.contains("look") && !args.contains("fast") && !args.contains("actions"), "Input and ticks apply only to step");
        if (action == "play")
            session.play(target.document.draft(), target.registry);
        else if (action == "step")
            stepPreview(target, args);
        else {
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
    Simulation& session = target.simulation;
    return {
        { "mode", !session.active() ? "editing" : session.paused() ? "paused"
                                                                   : "playing" },
        { "count", current(target).entities().size() }, { "selected", target.selected },
        { "dirty", target.document.dirty() }, { "canSave", canSave && !session.active() }
    };
}

Json execute(ControlTarget& target, const std::string& name, const Json& args, bool canSave)
{
    if (name == "orion_inspect")
        return inspect(target, args);
    if (name == "orion_capture") {
        require(bool(target.capture), "This host has no renderer");
        Frame frame = target.simulation.active() ? extract(current(target), View()) : extract(current(target), target.view, false);
        return { { "image", target.capture(frame) } };
    }
    if (name == "orion_preview") {
        preview(target, args);
        return Json::object();
    }
    require(!target.simulation.active(), "Stop preview before editing, navigating or saving");
    if (name == "orion_edit")
        return transaction(target, args);
    if (name == "orion_view")
        return setView(target, args);
    if (name == "orion_history") {
        bool redo = args.at("action") == "redo";
        require(redo ? target.document.redo() : target.document.undo(), "No available history in that direction");
        if (!target.document.draft().contains(target.selected))
            target.selected = 0;
    } else if (name == "orion_save") {
        require(canSave, "Save requires the original .world path passed at launch");
        saveProject(target.file, target.document.draft());
        target.document.markSaved();
    } else
        throw std::invalid_argument("Unknown tool");
    return Json::object();
}
}
