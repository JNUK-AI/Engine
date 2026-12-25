#include "Codex.h"
#include <nlohmann/json.hpp>
#include <stdexcept>

namespace Launcher {
std::array<std::string, 2> settings(const std::filesystem::path& executable, const std::filesystem::path& project)
{
    std::filesystem::path editor = executable.parent_path() / "editor";
    nlohmann::json args          = nlohmann::json::array({ "--mcp" });
    if (!project.empty()) {
        if (project.extension() != ".world")
            throw std::invalid_argument("Choose a .world project file");
        args.push_back(std::filesystem::absolute(project).string());
    }
    return { "mcp_servers.orion.command=" + nlohmann::json(editor.string()).dump(),
        "mcp_servers.orion.args=" + args.dump() };
}
}
