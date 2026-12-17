#pragma once
#include <array>
#include <filesystem>
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <string>

/// Session-local Codex configuration. The launcher does not edit any user settings.
namespace Launcher {
/// Encode literal arguments once, including spaces and quotes, without invoking a shell.
inline std::array<std::string, 2> settings(const std::filesystem::path& executable, const std::filesystem::path& project)
{
    auto editor = executable.parent_path() / "editor";
    auto args = nlohmann::json::array({ "--mcp" });
    if (!project.empty()) {
        if (project.extension() != ".world")
            throw std::invalid_argument("Choose a .world project file");
        args.push_back(std::filesystem::absolute(project).string());
    }
    return { "mcp_servers.engine.command=" + nlohmann::json(editor.string()).dump(),
        "mcp_servers.engine.args=" + args.dump() };
}
}
