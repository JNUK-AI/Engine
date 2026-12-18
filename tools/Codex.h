#pragma once
#include <array>
#include <filesystem>
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <string>

/// Session-local Codex configuration. The launcher does not edit any user settings.
namespace Launcher {
/// @brief Build session-local Codex server settings.
/// @details Encodes literal arguments without shell expansion and rejects a nonempty path without a .world
/// extension.
/// @param executable Launcher path used to locate its sibling editor.
/// @param project Optional project to open in the editor.
/// @return Command and argument configuration overrides in that order.
inline std::array<std::string, 2> settings(const std::filesystem::path& executable, const std::filesystem::path& project)
{
    std::filesystem::path editor = executable.parent_path() / "editor";
    nlohmann::json args = nlohmann::json::array({ "--mcp" });
    if (!project.empty()) {
        if (project.extension() != ".world")
            throw std::invalid_argument("Choose a .world project file");
        args.push_back(std::filesystem::absolute(project).string());
    }
    return { "mcp_servers.engine.command=" + nlohmann::json(editor.string()).dump(),
        "mcp_servers.engine.args=" + args.dump() };
}
}
