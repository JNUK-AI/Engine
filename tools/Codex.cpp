#include "Codex.h"
#include <cerrno>
#include <cstring>
#include <iostream>
#include <unistd.h>

/// @brief Launch Codex with the sibling editor as an MCP server.
/// @details Replaces the launcher process with the CLI. Check mode requests the resolved server
/// configuration.
/// @param argc Argument count including the executable.
/// @param argv Command line with optional check flag and project path.
/// @return One on launch failure or two on invalid usage. Successful execution replaces the process.
int main(int argc, char** argv)
try {
    bool check = (argc > 1) && (std::string_view(argv[1]) == "--check");
    int index  = check ? 2 : 1;
    if (argc > index + 1) {
        std::cerr << "Usage: orion-codex [--check] [project.world]\n";
        return 2;
    }
    std::filesystem::path self       = std::filesystem::read_symlink("/proc/self/exe");
    std::array<std::string, 2> flags = Launcher::settings(self, argc > index ? argv[index] : "");
    if (check)
        execlp("codex", "codex", "-c", flags[0].c_str(), "-c", flags[1].c_str(), "mcp", "get", "orion", nullptr);
    else
        execlp("codex", "codex", "-c", flags[0].c_str(), "-c", flags[1].c_str(), nullptr);
    std::cerr << "Cannot launch codex: " << std::strerror(errno) << '\n';
    return 1;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
