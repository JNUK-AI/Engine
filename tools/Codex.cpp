#include "Codex.h"
#include <cerrno>
#include <cstring>
#include <iostream>
#include <unistd.h>

/// Start an interactive Codex session or ask the installed CLI to show the resolved server.
int main(int argc, char** argv)
try {
    bool check = argc > 1 && std::string_view(argv[1]) == "--check";
    int index = check ? 2 : 1;
    if (argc > index + 1) {
        std::cerr << "Usage: engine-codex [--check] [project.world]\n";
        return 2;
    }
    auto self = std::filesystem::read_symlink("/proc/self/exe");
    auto flags = Launcher::settings(self, argc > index ? argv[index] : "");
    if (check)
        execlp("codex", "codex", "-c", flags[0].c_str(), "-c", flags[1].c_str(), "mcp", "get", "engine", nullptr);
    else
        execlp("codex", "codex", "-c", flags[0].c_str(), "-c", flags[1].c_str(), nullptr);
    std::cerr << "Cannot launch codex: " << std::strerror(errno) << '\n';
    return 1;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
