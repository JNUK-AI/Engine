#pragma once
#include "HydraulicInternal.h"
#include <map>
#include <set>
#include <vector>

namespace orion {
/// @brief Traverse an operating network under a hypothetical outage.
/// @details Borrows topology and controls for one study or dispatch.
struct ServiceGraph {
    const UtilityNetwork& network; ///< Installed topology.
    const std::map<Id, HeadProfile>& heads; ///< Pending source states.
    const std::map<Id, PipeProfile>& pipes; ///< Pending link settings.
    const WaterProcesses& devices; ///< Conversion ports.
    const HydraulicCommands& commands; ///< Current power signals.

    /// @brief Active routes.
    /// @details Follow open pipes and directed conversion stages.
    /// @param closed Input closed.
    /// @return Directed adjacency after applying closures.
    std::map<Id, std::vector<Id>> activeRoutes(const std::optional<Id>& closed) const
    {
        std::map<Id, std::vector<Id>> routes;
        for (const auto& [id, pipe] : pipes) {
            if ((closed == id) || (pipeBlock(pipe, commands) != UtilityBlock::None))
                continue;
            const UtilityLink& link = network.link(id);
            routes[link.from].push_back(link.to);
            if (link.reversible)
                routes[link.to].push_back(link.from);
        }
        for (const auto& [id, stage] : devices.stages) {
            if (activeStage(stage, commands))
                routes[stage.from].push_back(stage.to);
        }
        return routes;
    }

    /// @brief Evaluate consumer service after pending control changes.
    /// @details Traverse each reachable node once, respecting link direction and conversion ports.

    /// @param source Optional single eligible source for a design study.
    /// @param closed Optional removed pipe for a single outage.
    /// @return Connectivity for marked consumers only.
    std::map<Id, bool> connectivity(std::optional<Id> source = { }, std::optional<Id> closed = { }) const
    {
        std::map<Id, bool> result;
        std::vector<Id> pending;
        for (const auto& [id, profile] : heads) {
            if (profile.consumer)
                result[id] = false;
            if (profile.source.value_or(false) && (!source || (*source == id)))
                pending.push_back(id);
        }
        if (result.empty() || pending.empty())
            return result;

        std::map<Id, std::vector<Id>> routes = activeRoutes(closed);
        std::set<Id> reached(pending.begin(), pending.end());
        while (!pending.empty()) {
            Id node = pending.back();
            pending.pop_back();
            for (Id next : routes[node]) {
                if (reached.insert(next).second)
                    pending.push_back(next);
            }
        }
        for (auto& [id, connected] : result)
            connected = reached.contains(id);
        return result;
    }
};
} // namespace orion
