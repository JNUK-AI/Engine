#include "Tools.h"
#include <cmath>
#include <stdexcept>

namespace Engine::Tools {
namespace {
    Json object(Json properties, Json required = Json::array())
    {
        return { { "type", "object" }, { "properties", std::move(properties) }, { "required", std::move(required) }, { "additionalProperties", false } };
    }

    Json array(Json item, int min, int max)
    {
        return { { "type", "array" }, { "items", std::move(item) }, { "minItems", min }, { "maxItems", max } };
    }

    Json range(double min, double max, const char* type = "number")
    {
        return { { "type", type }, { "minimum", min }, { "maximum", max } };
    }

    Json choice(Json values)
    {
        return { { "type", "string" }, { "enum", std::move(values) } };
    }

    Json nullable(Json field)
    {
        field["type"] = Json::array({ field.at("type"), "null" });
        return field;
    }

    Json tool(const char* name, const char* description, Json params, bool readOnly = false)
    {
        return { { "name", name }, { "description", description }, { "inputSchema", std::move(params) },
            { "annotations", { { "readOnlyHint", readOnly }, { "openWorldHint", false } } } };
    }

    Json makeDefinitions()
    {
        const Json key { { "type", "string" }, { "minLength", 1 }, { "maxLength", 128 } };
        const Json boolean { { "type", "boolean" } };
        auto number = range(-1e7, 1e7);
        auto id = range(1, 4294967294., "integer");
        auto reference = range(0, 4294967294., "integer");
        auto revision = range(0, 9007199254740991., "integer");
        auto vec = array(number, 3, 3);
        auto unit = range(0, 1);
        auto rgb = array(unit, 3, 3);
        auto lens = object({ { "verticalFov", range(5, 150) } });
        auto lamp = object({ { "color", rgb }, { "intensity", range(0, 1e6) } });
        auto script = object({ { "key", key }, { "parameters", { { "type", "object" }, { "additionalProperties", number } } } }, { "key" });
        auto edit = object({ { "op", choice({ "create", "update", "delete", "duplicate" }) }, { "id", id }, { "name", key }, { "parent", reference },
                               { "enabled", boolean }, { "position", vec }, { "rotation", vec }, { "scale", array(range(.0001, 1e5), 3, 3) },
                               { "mesh", nullable(key) }, { "color", rgb }, { "metallic", unit }, { "roughness", unit },
                               { "camera", nullable(lens) }, { "light", nullable(lamp) }, { "behaviours", array(script, 0, 32) } },
            { "op" });
        return Json::array({ tool("engine_inspect", "Read the live world, selection, view, revision, registered mesh keys and behaviour defaults. Returns up to 32 entities after the given ID. Inspect before editing.",
                                 object({ { "after", reference }, { "limit", range(1, 32, "integer") } }), true),
            tool("engine_edit", "Stage one undoable batch. Create needs name. Other ops need id. Delete/duplicate affect entire subtrees and take only op and id. Parent 0 unparents. XYZ local metres, Euler rotation and vertical FOV in degrees, +Y up. RGB, metallic and roughness 0..1. Light intensity is relative. Set mesh, camera or light to null to remove. Behaviours replace the list. Use dryRun to validate and expectedRevision to guard concurrent edits.",
                object({ { "edits", array(edit, 1, 64) }, { "dryRun", boolean }, { "expectedRevision", revision } }, { "edits" })),
            tool("engine_history", "Undo or redo a whole authoring gesture. History is shared with the user.",
                object({ { "action", choice({ "undo", "redo" }) }, { "expectedRevision", revision } }, { "action" })),
            tool("engine_view", "Set the editor camera eye and/or target in world metres, or select an ID (0 clears). Use focus with a selection to aim at its world origin.",
                object({ { "eye", vec }, { "target", vec }, { "select", reference }, { "focus", boolean } })),
            tool("engine_preview", "Play starts a new preview or resumes a paused one. Stop discards it. Step starts or pauses preview and advances exactly 1..300 ticks at 60 Hz. Only step accepts ticks, movement (XYZ length at most one), look (degrees right and up per tick) and fast (accelerated travel). Behaviours interpret input. Inspect to read the result.",
                object({ { "action", choice({ "play", "pause", "resume", "step", "stop" }) }, { "ticks", range(1, 300, "integer") }, { "movement", array(range(-1, 1), 3, 3) }, { "look", array(range(-180, 180), 2, 2) }, { "fast", boolean } }, { "action" })),
            tool("engine_capture", "Render the active view as a PNG without editor UI. Uses the runtime camera during Play.", object(Json::object()), true),
            tool("engine_save", "Save the authored document to the project explicitly bound at launch. Only use when the user wants to persist the changes.",
                object({ { "expectedRevision", revision } })) });
    }
}

const Json& definitions()
{
    static const Json tools = makeDefinitions();
    return tools;
}

void check(const Json& schema, const Json& value, const std::string& path)
{
    auto& type = schema.at("type");
    if (type.is_array() && value.is_null())
        return;
    auto kind = (type.is_array() ? type[0] : type).get<std::string>();
    auto require = [&](bool valid, const std::string& message) {
        if (!valid)
            throw std::invalid_argument(path + " " + message);
    };
    if (kind == "object") {
        require(value.is_object(), "must be an object");
        if (schema.contains("required")) {
            for (auto& key : schema.at("required"))
                require(value.contains(key.get<std::string>()), "requires " + key.dump());
        }
        for (const auto& [key, member] : value.items()) {
            if (schema.contains("properties") && schema.at("properties").contains(key))
                check(schema.at("properties").at(key), member, path + "." + key);
            else {
                auto& extra = schema.at("additionalProperties");
                require(extra.is_object(), "has unknown field " + key);
                check(extra, member, path + "." + key);
            }
        }
    } else if (kind == "array") {
        require(value.is_array() && value.size() >= schema.at("minItems").get<size_t>() && value.size() <= schema.at("maxItems").get<size_t>(), "has invalid length or type");
        for (size_t i = 0; i < value.size(); ++i)
            check(schema.at("items"), value[i], path + "[" + std::to_string(i) + "]");
    } else if (kind == "string") {
        require(value.is_string(), "must be a string");
        auto& text = value.get_ref<const std::string&>();
        if (schema.contains("enum")) {
            auto& choices = schema.at("enum");
            require(std::find(choices.begin(), choices.end(), value) != choices.end(), "must be one of " + choices.dump());
        } else {
            auto count = std::count_if(text.begin(), text.end(), [](unsigned char c) { return (c & 0xc0) != 0x80; });
            require(count >= schema.at("minLength").get<int>() && count <= schema.at("maxLength").get<int>() && text.find('\0') == std::string::npos, "has invalid length or embedded NUL");
        }
    } else if (kind == "boolean")
        require(value.is_boolean(), "must be boolean");
    else {
        require(kind == "integer" ? value.is_number_integer() : value.is_number(), "must be a " + kind);
        auto number = value.get<double>();
        require(std::isfinite(number) && number >= schema.at("minimum").get<double>() && number <= schema.at("maximum").get<double>(), "outside the allowed range");
    }
}
}
