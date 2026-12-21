#pragma once
#include <filesystem>
#include <string>

namespace Orion {
/// @brief Publish complete bytes by atomic sibling rename.
/// @details Synchronises the temporary file and throws runtime_error on failure.
/// @param path Destination, preserved if publication fails.
/// @param data Complete file contents.
void publishFile(const std::filesystem::path& path, const std::string& data);
}
