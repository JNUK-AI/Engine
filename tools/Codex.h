#pragma once
#include <array>
#include <filesystem>
#include <string>

/// Session-local Codex configuration. The launcher does not edit any user settings.
namespace Launcher {
/// @brief Build session-local Codex server settings.
/// @details Encodes literal arguments without shell expansion and rejects a nonempty path without a .world
/// extension.
/// @param executable Launcher path used to locate its sibling editor.
/// @param project Optional project to open in the editor.
/// @return Command and argument configuration overrides in that order.
std::array<std::string, 2> settings(const std::filesystem::path& executable, const std::filesystem::path& project);
}
