#pragma once
#include <engine/Control.h>
#include <nlohmann/json.hpp>

/// Internal implementation of Engine's fixed, discoverable MCP methods.
namespace Engine::Tools {
/// @brief Represent an internal JSON message.
/// @details The adapter keeps the JSON library private by exchanging UTF-8 lines with the host.
using Json = nlohmann::json;

/// @brief Expose the MCP tool catalogue.
/// @details Discovery and argument validation share a single immutable set of definitions.
/// @return Process-lifetime reference to the tool array.
const Json& definitions();

/// @brief Validate a value against a tool schema.
/// @details Recursively checks the schema keywords used by definitions() and throws std::invalid_argument at
/// the offending path.
/// @param schema Schema of the current field.
/// @param value Incoming value to check.
/// @param path Location used to qualify error messages.
void check(const Json& schema, const Json& value, const std::string& path = "arguments");

/// @brief Dispatch a validated model operation.
/// @details Requires editing mode for authoring, navigation and saving. Operation failures propagate to the
/// protocol handler.
/// @param target Live host bindings.
/// @param name Discovered tool name.
/// @param args Validated tool arguments.
/// @param canSave Whether the current project matches the launch destination.
/// @return Tool-specific fields before session metadata is added.
Json execute(ControlTarget& target, const std::string& name, const Json& args, bool canSave);

/// @brief Summarize the shared editor state.
/// @details Reports the visible world’s count and mode alongside authored selection and dirty state.
/// @param target Live host bindings to inspect.
/// @param canSave Whether the file matches the initial save scope.
/// @return State fields including effective save availability.
Json summary(const ControlTarget& target, bool canSave);
}
