#pragma once

namespace orion {
/// @brief Check whether a commit exceeds the history limit.
/// @details The caller appends one snapshot before checking the new depth.
/// @param depth Number of retained snapshots including the latest commit.
/// @return True when the caller must remove the oldest snapshot.
constexpr bool evictOldest(unsigned long long depth)
{
    return depth > 64;
}
}
