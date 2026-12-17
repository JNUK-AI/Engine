#pragma once
#include <engine/Control.h>
#include <nlohmann/json.hpp>

/// Internal implementation of Engine's fixed, discoverable MCP methods.
namespace Engine::Tools {
/// Internal protocol value. Public callers exchange UTF-8 lines.
using Json = nlohmann::json;
/// Tool names, descriptions and schemas reused for both discovery and validation.
const Json& definitions();
/// Validate only the JSON Schema keywords used in definitions().
void check(const Json& schema, const Json& value, const std::string& path = "arguments");
/// Execute a validated tool against the live host.
Json execute(ControlTarget&, const std::string& name, const Json& args, bool canSave);
/// Read current mode and shared state even when no world inspection was requested.
Json summary(const ControlTarget&, bool canSave);
}
