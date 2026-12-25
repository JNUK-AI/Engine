#include "Tools.h"
#include <cmath>
#include <cstddef>
#include <stdexcept>

namespace orion::control {
namespace {
/// @brief Describe a closed JSON object.
/// @details Rejects keys outside the supplied property map.
/// @param properties Field names mapped to schemas.
/// @param required Array of mandatory field names.
/// @return Object schema with additional properties disabled.
Json object(Json properties, Json required = Json::array())
{
    return { { "type", "object" }, { "properties", std::move(properties) }, { "required", std::move(required) },
        { "additionalProperties", false } };
}

/// @brief Describe a bounded JSON array.
/// @details Applies the same schema to every element.
/// @param item Element schema.
/// @param min Inclusive minimum length.
/// @param max Inclusive maximum length.
/// @return Array schema.
Json array(Json item, int min, int max)
{
    return { { "type", "array" }, { "items", std::move(item) }, { "minItems", min }, { "maxItems", max } };
}

/// @brief Describe a numeric interval.
/// @details Both endpoints are included in validation.
/// @param min Lower bound.
/// @param max Upper bound.
/// @param type Numeric JSON type, normally number or integer.
/// @return Schema with minimum and maximum constraints.
Json range(double min, double max, const char* type = "number")
{
    return { { "type", type }, { "minimum", min }, { "maximum", max } };
}

/// @brief Restrict a field to named choices.
/// @details All accepted alternatives are strings.
/// @param values Array of allowed strings.
/// @return Enumeration schema.
Json choice(Json values)
{
    return { { "type", "string" }, { "enum", std::move(values) } };
}

/// @brief Allow an explicit null value.
/// @details Adds null to the accepted field types while preserving the original non-null constraints.
/// @param field Single-type field schema to extend.
/// @return Nullable copy of the field schema.
Json nullable(Json field)
{
    field["type"] = Json::array({ field.at("type"), "null" });
    return field;
}

/// @brief Describe a discoverable MCP operation.
/// @details Adds the input schema and annotations limiting the tool to the local project.
/// @param name Protocol method name.
/// @param description Client-facing usage guidance.
/// @param params Argument schema.
/// @param readOnly Whether the operation only inspects state.
/// @return Complete tool descriptor.
Json tool(const char* name, const char* description, Json params, bool readOnly = false)
{
    return { { "name", name }, { "description", description }, { "inputSchema", std::move(params) },
        { "annotations", { { "readOnlyHint", readOnly }, { "openWorldHint", false } } } };
}

/// @brief Build the edit-operation schema shared by orion_edit.
/// @details Constrains transform, material, camera, light and behaviour fields.
/// @param key Non-empty string key schema.
/// @param boolean Boolean schema.
/// @param number Bounded numeric schema.
/// @param unit Closed unit-interval schema.
/// @return JSON schema object describing one edit entry.
static Json makeEditSchema(const Json& key, const Json& boolean, const Json& number, const Json& unit)
{
    Json id        = range(1.0, 4294967294.0, "integer");
    Json reference = range(0.0, 4294967294.0, "integer");
    Json vec       = array(number, 3, 3);
    Json rgb       = array(unit, 3, 3);
    Json lens      = object({ { "verticalFov", range(5.0, 150.0) } });
    Json lamp      = object({ { "color", rgb }, { "intensity", range(0.0, 1e6) } });
    Json script    = object(
        { { "key", key }, { "parameters", { { "type", "object" }, { "additionalProperties", number } } } }, { "key" });
    return object({ { "op", choice({ "create", "update", "delete", "duplicate" }) }, { "id", id }, { "name", key },
                      { "parent", reference }, { "enabled", boolean }, { "position", vec }, { "rotation", vec },
                      { "scale", array(range(0.0001, 1e5), 3, 3) }, { "mesh", nullable(key) }, { "color", rgb },
                      { "metallic", unit }, { "roughness", unit }, { "camera", nullable(lens) },
                      { "light", nullable(lamp) }, { "behaviours", array(script, 0, 32) } },
        { "op" });
}

/// @brief Assemble the tool catalogue.
/// @details Shares field constraints between operations so discovery and runtime checks use the same
/// limits.
/// @return Array of supported tool descriptors.
Json makeDefinitions()
{
    const Json key { { "type", "string" }, { "minLength", 1 }, { "maxLength", 128 } };
    const Json boolean { { "type", "boolean" } };
    Json number    = range(-1e7, 1e7);
    Json reference = range(0.0, 4294967294.0, "integer");
    Json revision  = range(0.0, 9007199254740991.0, "integer");
    Json vec       = array(number, 3, 3);
    Json unit      = range(0.0, 1.0);
    Json edit      = makeEditSchema(key, boolean, number, unit);
    return Json::array({ tool("orion_inspect",
                             "Read the live world, selection, view, revision, registered mesh keys and behaviour "
                             "defaults. Returns up to 32 entities after the given ID. Inspect before editing.",
                             object({ { "after", reference }, { "limit", range(1.0, 32.0, "integer") } }), true),
        tool("orion_edit",
            "Stage one undoable batch. Create needs name. Other ops need id. Delete/duplicate affect entire subtrees "
            "and take only op and id. Parent 0 unparents. XYZ local metres, Euler rotation and vertical FOV in "
            "degrees, +Y up. RGB, metallic and roughness 0..1. Light intensity is relative. Set mesh, camera or light "
            "to null to remove. Behaviours replace the list. Use dryRun to validate and expectedRevision to guard "
            "concurrent edits.",
            object({ { "edits", array(edit, 1, 64) }, { "dryRun", boolean }, { "expectedRevision", revision } },
                { "edits" })),
        tool("orion_history", "Undo or redo a whole authoring gesture. History is shared with the user.",
            object({ { "action", choice({ "undo", "redo" }) }, { "expectedRevision", revision } }, { "action" })),
        tool("orion_view",
            "Set the editor camera eye and/or target in world metres, or select an ID (0 clears). Use focus with a "
            "selection to aim at its world origin.",
            object({ { "eye", vec }, { "target", vec }, { "select", reference }, { "focus", boolean } })),
        tool("orion_preview",
            "Play starts a new preview or resumes a paused one. Stop discards it. Step starts or pauses preview and "
            "advances exactly 1..300 ticks at 60 Hz. Only step accepts ticks, movement (XYZ length at most one), look "
            "(degrees right and up per tick) fast (accelerated travel) and actions (one-shot bit mask of keys 1 "
            "through 7 on the first tick). Behaviours interpret input. Inspect to read the result.",
            object({ { "action", choice({ "play", "pause", "resume", "step", "stop" }) },
                       { "ticks", range(1.0, 300.0, "integer") }, { "movement", array(range(-1.0, 1.0), 3, 3) },
                       { "look", array(range(-180.0, 180.0), 2, 2) }, { "fast", boolean },
                       { "actions", range(0.0, 127.0, "integer") } },
                { "action" })),
        tool("orion_capture", "Render the active view as a PNG without editor UI. Uses the runtime camera during Play.",
            object(Json::object()), true),
        tool("orion_save",
            "Save the authored document to the project explicitly bound at launch. Only use when the user wants to "
            "persist the changes.",
            object({ { "expectedRevision", revision } })) });
}
}

const Json& definitions()
{
    static const Json tools = makeDefinitions();
    return tools;
}

namespace {
/// @brief Report a failed schema constraint.
/// @details Prefix the diagnostic with the full argument path.
/// @param path Location of the offending value.
/// @param valid Whether the constraint holds.
/// @param message Explanation for a rejected value.
void require(const std::string& path, bool valid, const std::string& message)
{
    if (!valid)
        throw std::invalid_argument(path + " " + message);
}

/// @brief Validate a JSON object argument.
/// @details Check required fields and recursively validate each member.
/// @param schema Constraints for this argument.
/// @param value Incoming JSON value.
/// @param path Argument path for diagnostics.
void checkObject(const Json& schema, const Json& value, const std::string& path)
{
    require(path, value.is_object(), "must be an object");
    if (schema.contains("required")) {
        for (const Json& key : schema.at("required"))
            require(path, value.contains(key.get<std::string>()), "requires " + key.dump());
    }
    for (const auto& [key, member] : value.items()) {
        if (schema.contains("properties") && schema.at("properties").contains(key))
            check(schema.at("properties").at(key), member, path + "." + key);
        else {
            const Json& extra = schema.at("additionalProperties");
            require(path, extra.is_object(), "has unknown field " + key);
            check(extra, member, path + "." + key);
        }
    }
}

/// @brief Validate a JSON string argument.
/// @details Check allowed values or count UTF-8 code points and reject embedded null bytes.
/// @param schema Constraints for this argument.
/// @param value Incoming JSON value.
/// @param path Argument path for diagnostics.
void checkString(const Json& schema, const Json& value, const std::string& path)
{
    require(path, value.is_string(), "must be a string");
    const std::string& text = value.get_ref<const std::string&>();
    if (schema.contains("enum")) {
        const Json& choices = schema.at("enum");
        require(path, std::find(choices.begin(), choices.end(), value) != choices.end(),
            "must be one of " + choices.dump());
    } else {
        std::ptrdiff_t count = std::count_if(
            text.begin(), text.end(), [](unsigned char c) { return (static_cast<unsigned>(c) & 0xc0u) != 0x80u; });
        require(path,
            (count >= schema.at("minLength").get<int>()) && (count <= schema.at("maxLength").get<int>())
                && (text.find('\0') == std::string::npos),
            "has invalid length or embedded NUL");
    }
}

/// @brief Validate a JSON array argument.
/// @details Check length before applying the item schema at each indexed path.
/// @param schema Constraints for this argument.
/// @param value Incoming JSON value.
/// @param path Argument path for diagnostics.
void checkArray(const Json& schema, const Json& value, const std::string& path)
{
    require(path,
        value.is_array() && (value.size() >= schema.at("minItems").get<size_t>())
            && (value.size() <= schema.at("maxItems").get<size_t>()),
        "has invalid length or type");
    for (size_t i = 0; i < value.size(); ++i)
        check(schema.at("items"), value[i], path + "[" + std::to_string(i) + "]");
}
}

void check(const Json& schema, const Json& value, const std::string& path)
{
    const Json& type = schema.at("type");
    if (type.is_array() && value.is_null())
        return;
    const std::string kind = (type.is_array() ? type[0] : type).get<std::string>();
    if (kind == "object")
        checkObject(schema, value, path);
    else if (kind == "array")
        checkArray(schema, value, path);
    else if (kind == "string")
        checkString(schema, value, path);
    else if (kind == "boolean")
        require(path, value.is_boolean(), "must be boolean");
    else {
        require(path, kind == "integer" ? value.is_number_integer() : value.is_number(), "must be a " + kind);
        auto number = value.get<double>();
        require(path,
            std::isfinite(number) && (number >= schema.at("minimum").get<double>())
                && (number <= schema.at("maximum").get<double>()),
            "outside the allowed range");
    }
}
}
