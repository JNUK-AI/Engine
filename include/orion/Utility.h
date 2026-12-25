#pragma once
#include <cstdint>
#include <limits>
#include <map>
#include <orion/Simulation.h>
#include <string>
#include <vector>

namespace orion {
/// @brief Store exact fluid quantities.
/// @details One litre equals one million units. Only reversible transfers can be negative.
using Microlitres = std::int64_t;

/// @brief Define one network port with optional opening stock.
/// @details Nodes and links have independent ID spaces, unrelated to scene entities.
struct UtilityNode {
    Id id; ///< Stable node identity.
    glm::dvec3 position; ///< Metres in world coordinates, positive Y up.
    std::string service; ///< Nonempty project-defined connection class.
    Microlitres initial  = 0; ///< Authored stock before the first step.
    Microlitres capacity = std::numeric_limits<Microlitres>::max(); ///< Maximum stock.
    std::string fluid    = { }; ///< Single stored class. Empty inherits the service key.

    /// @brief Read the effective class for storage and ordinary transfers.
    /// @details A legacy service defines its own class unless the project specifies one.
    /// @return Reference valid for this node's lifetime.
    const std::string& fluidClass() const
    {
        return fluid.empty() ? service : fluid;
    }
};

/// @brief Define a directed pipe between compatible ports.
/// @details Endpoints come from node positions. Interior vertices never imply junctions.
struct UtilityLink {
    Id id; ///< Stable link identity.
    Id from; ///< Upstream node.
    Id to; ///< Downstream node.
    std::vector<glm::dvec3> bends; ///< Ordered intermediate world positions in metres.
    bool reversible = false; ///< Permit reverse traversal and signed reverse flow.
};

/// @brief Supply topology and opening balances to a new network.
/// @details The input can include isolated nodes and parallel pipes.
struct UtilityGraph {
    std::vector<UtilityNode> nodes; ///< Project-defined ports.
    std::vector<UtilityLink> links; ///< Explicit directed paths.
};

/// @brief Account for one node's exchange with the outside world.
/// @details All quantities are nonnegative volumes per fixed step.
struct UtilityExchange {
    Microlitres input      = 0; ///< External addition.
    Microlitres delivery   = 0; ///< Consumer withdrawal.
    Microlitres leak       = 0; ///< Lost stock.
    Microlitres discharge  = 0; ///< Other external release.
    std::string inputClass = { }; ///< Required for explicitly classified inflow.
};

/// @brief Specify one atomic set of accepted transfers.
/// @details Combine requests per ID before submission. Missing entries mean zero.
struct UtilityBatch {
    std::map<Id, Microlitres> transfers; ///< Signed volume by link, positive from source to destination.
    std::map<Id, UtilityExchange> external; ///< Boundary volumes by node.
};

/// @brief Hold an explicit pipe graph and one session's available volumes.
/// @details Accessors throw std::out_of_range for missing IDs. Copies own independent balances.
class UtilityNetwork {
public:
    /// @brief Build a validated network.
    /// @details Throw std::invalid_argument for invalid identity, service, stock or geometry.
    /// @param graph Authored topology and opening stock, copied into the network.
    explicit UtilityNetwork(const UtilityGraph& graph);

    /// @brief Replace topology and reset all stock.
    /// @details Invalid input throws std::invalid_argument without invalidating existing state.
    /// @param graph Complete new authored graph.
    void replace(const UtilityGraph& graph);

    /// @brief Look up an authored port.
    /// @details Successful graph replacement invalidates borrowed references.
    /// @param id Node identity.
    /// @return Port owned by this network.
    const UtilityNode& node(Id id) const;

    /// @brief Look up a directed pipe.
    /// @details Successful graph replacement invalidates borrowed references.
    /// @param id Link identity.
    /// @return Pipe owned by this network.
    const UtilityLink& link(Id id) const;

    /// @brief Check directed connectivity through explicit endpoints.
    /// @details An existing node reaches itself even when isolated.
    /// @param from Starting node ID.
    /// @param to Target node ID.
    /// @return Whether a directed path exists.
    bool reachable(Id from, Id to) const;

    /// @brief Read the surveyed pipe length.
    /// @details Includes every ordered three-dimensional span.
    /// @param id Link identity.
    /// @return Total length in metres.
    double length(Id id) const;

    /// @brief Read signed endpoint elevation change.
    /// @details Uphill links have positive rise.
    /// @param id Link identity.
    /// @return Downstream minus upstream elevation in metres.
    double rise(Id id) const;

    /// @brief Read the committed volume at a port.
    /// @details Independent of the authored opening stock.
    /// @param id Node identity.
    /// @return Current microlitres.
    Microlitres stock(Id id) const;

    /// @brief Commit one fixed step of volume exchanges.
    /// @details Debit opening stock before accepting credits. Throw std::invalid_argument for
    /// invalid signs or overdraft, std::overflow_error for excess closing stock or
    /// std::out_of_range for unknown IDs. Any failure preserves all balances.
    /// @param batch Transfers and external volumes for this step.
    void apply(const UtilityBatch& batch);

private:
    friend class WaterWorkers;
    /// @brief Index one node's runtime data.
    /// @details The authored definition remains unchanged across transfers.
    struct Port {
        UtilityNode definition; ///< Authored properties.
        Microlitres available; ///< Current stock.
        std::vector<Id> successors; ///< Destination node IDs.
    };
    /// @brief Cache a validated pipe and its measurement.
    /// @details Each link retains the full source vertex order.
    struct Pipe {
        UtilityLink definition; ///< Endpoints and interior points.
        double metres; ///< Total length.
    };
    std::map<Id, Port> m_nodes; ///< Nodes indexed by stable ID.
    std::map<Id, Pipe> m_links; ///< Links indexed by stable ID.
};

/// @brief Plan a utility step from the opening snapshot.
/// @details References passed to the planner last for this invocation only.
using UtilityPlanner = std::function<UtilityBatch(const UtilityNetwork&, const Step&)>;

/// @brief Create a registry system prototype for fixed-step transfers.
/// @details Each Play copy owns its network and planner. Use value captures for session state.
/// Invalid graphs or empty planners throw std::invalid_argument. Step errors propagate to the caller.
/// @param graph Initial project data copied at registration.
/// @param planner Called once per update, including explicit manual steps.
/// @return System ready for Registry::addSystem.
System utilitySystem(const UtilityGraph& graph, UtilityPlanner planner);
}
