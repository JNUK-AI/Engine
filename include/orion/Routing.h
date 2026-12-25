#pragma once
#include <memory>
#include <orion/Generation.h>

namespace orion {
/// @brief Bind a project alias to one canonical request.
/// @details Each row repeats the entire cycle volume. An empty access key means disconnected.
struct ConsumerLoad {
    std::string consumer; ///< Canonical project identity.
    std::string alias; ///< Alternative identity, possibly the canonical key itself.
    std::string access; ///< Corridor junction or empty.
    Microlitres volume; ///< Requested volume per cycle.
};

/// @brief Retain one request per canonical site.
/// @details The owners map includes canonical names and all aliases.
struct DemandInventory {
    std::map<std::string, ConsumerLoad> consumers; ///< Representative row with least supplied alias.
    std::map<std::string, std::string> owners; ///< Identity to canonical key.
    Microlitres total        = 0; ///< All requests.
    Microlitres disconnected = 0; ///< Requests lacking access.
};

/// @brief Resolve repeated project records before aggregation.
/// @details Throws invalid_argument for ambiguity or bad input and overflow_error for excess demand.
/// @param loads Complete alias rows in any order.
/// @return Canonically ordered inventory.
DemandInventory demandInventory(const std::vector<ConsumerLoad>& loads);

/// @brief Distribute a cycle budget across simulation ticks.
/// @details Keep one value per independent session. Copies resume from the copied phase.
class LoadCycle {
public:
    /// @brief Initialise a new cycle at slot zero.
    /// @details Throws invalid_argument for negative inputs or a sum outside 1 to UINT32_MAX.
    /// @param budget Whole microlitres per complete cycle.
    /// @param weights One relative weight per equal interval of 60 Hz ticks.
    /// @param ticksPerWeight Positive repetition count for each weight. The expanded sum must fit UINT32_MAX.
    LoadCycle(Microlitres budget, std::vector<std::int64_t> weights, size_t ticksPerWeight = 1);
    /// @brief Start another consumer on this curve.
    /// @details Shares immutable weights in constant space. Negative budgets throw invalid_argument.
    /// @param budget Whole microlitres per complete cycle.
    /// @return Independent zero-phase playback.
    LoadCycle forBudget(Microlitres budget) const;
    /// @brief Emit the next integer share.
    /// @details Advance only on a committed tick, retaining the exact division remainder.
    /// @param paused Freeze both counters when true.
    /// @return Requested microlitres or zero while paused.
    Microlitres step(bool paused = false);
    /// @brief Restart the profile.
    /// @details Discard both phase and residual without changing the budget.
    void reset();
    /// @brief Inspect playback phase.
    /// @details Zero denotes the first slot.
    /// @return Index of the next weight.
    size_t slot() const
    {
        return m_slot;
    }
    /// @brief Inspect fractional carry.
    /// @details The denominator is the weight sum.
    /// @return Remaining numerator in microlitres times weight.
    std::uint64_t carry() const
    {
        return m_carry;
    }

private:
    std::shared_ptr<const std::vector<std::int64_t>> m_weights; ///< Validated relative shares.
    std::uint64_t m_budget; ///< Nonnegative cycle microlitres.
    std::uint64_t m_sum   = 0; ///< Bounded denominator.
    std::uint64_t m_carry = 0; ///< Remainder below the denominator.
    size_t m_repeat; ///< Committed ticks per stored weight.
    size_t m_slot = 0; ///< Next weight index.
};

/// @brief Declare one permitted junction.
/// @details Only matching keys join segments. Projects validate any generated insertion.
struct CorridorJunction {
    std::string key; ///< Unique junction identity.
    glm::dvec3 position; ///< XYZ metres with Y up.
    int level      = 0; ///< Project level identifier.
    bool generated = false; ///< True for a validated insertion.
};

/// @brief Declare a bidirectional straight segment.
/// @details Split polylines at validated junctions before submission. Each exclusion is independent.
struct CorridorSegment {
    std::string key; ///< Stable tie breaker, unique across segments.
    std::string from; ///< First junction key.
    std::string to; ///< Second junction key.
    int level               = 0; ///< Required endpoint level.
    double penalty          = 0; ///< Additional nonnegative cost in equivalent metres.
    bool barrier            = false; ///< Impassable barrier.
    bool forbiddenFootprint = false; ///< Prohibited area intersection.
    bool prohibitedCrossing = false; ///< Unsupported crossing.
};

/// @brief Configure the same constraints for all candidate paths in a search.
/// @details Both coefficients must be finite and nonnegative.
struct RoutePolicy {
    double gradeWeight  = 0; ///< Cost per metre of absolute rise.
    double maximumGrade = std::numeric_limits<double>::max(); ///< Inclusive absolute rise over run.
};

/// @brief Describe a feasible route from start to finish.
/// @details The segment sequence determines canonical tie order.
struct CorridorPath {
    double cost = 0; ///< Equivalent metres.
    std::vector<std::string> segments; ///< Traversed edges in order.
    std::vector<std::string> junctions; ///< Visited keys including both endpoints.
};

/// @brief Declare a destination for a single service.
/// @details An omitted eligibility set admits all consumers. An empty set admits none.
struct Destination {
    std::string key; ///< Stable destination identity.
    std::string junction; ///< Corridor junction key.
    Microlitres capacity; ///< Available volume per cycle.
    std::optional<std::set<std::string>> eligible = { }; ///< Eligible canonical consumer keys.
};

/// @brief Explain an unmatched request.
/// @details Reasons follow the order of checks before allocation.
enum class Unmatched {
    Disconnected, ///< No access declared.
    Ineligible, ///< No eligible destination.
    Unreachable, ///< No eligible path.
    Capacity, ///< No reachable sink fits the entire request.
};

/// @brief Preserve either a generated assignment or an exclusion.
/// @details Matched sites carry inferred evidence even when both endpoints are surveyed.
struct CatchmentDecision {
    std::string destination; ///< Empty when unmatched.
    std::optional<CorridorPath> path; ///< Complete selected path.
    std::optional<EvidenceClass> basis; ///< Inferred for assignments.
    std::optional<Unmatched> reason; ///< Present only when unmatched.
};

/// @brief Account for a complete service partition.
/// @details Volumes cover one common cycle and include disconnected requests.
struct CatchmentReport {
    std::map<std::string, CatchmentDecision> decisions; ///< One result per canonical identity.
    std::map<std::string, Microlitres> assigned; ///< Per-destination totals including unused sinks.
    Microlitres unmatched = 0; ///< Volume without assignment.
    Microlitres total     = 0; ///< All distinct requests.
};

/// @brief Route over explicit project corridors.
/// @details Construction owns a validated adjacency list. Searches use independent scratch state.
class CorridorNetwork {
public:
    /// @brief Build compatible connections.
    /// @details Throws invalid_argument for invalid geometry, identities or references.
    /// @param points Project junctions including validated insertions.
    /// @param links Straight segments including blocked alternatives.
    CorridorNetwork(const std::vector<CorridorJunction>& points, const std::vector<CorridorSegment>& links);
    /// @brief Inspect generated junctions.
    /// @details The set belongs to this network.
    /// @return Keys of all validated insertions.
    const std::set<std::string>& generated() const
    {
        return m_generated;
    }
    /// @brief Select a minimum cost route.
    /// @details Throws invalid_argument for unknown keys or invalid policy and overflow_error for unrepresentable
    /// costs.
    /// @param start Origin key.
    /// @param finish Destination key.
    /// @param policy Grade and cost settings.
    /// @return Ordered path or absence when isolated.
    std::optional<CorridorPath> route(
        const std::string& start, const std::string& finish, RoutePolicy policy = { }) const;
    /// @brief Assign whole loads in ascending consumer order.
    /// @details Uses the same validation as demandInventory and route. Invalid sinks throw invalid_argument.
    /// @param loads Alias records for a common service and cycle.
    /// @param destinations Eligible sinks and capacities.
    /// @param policy Shared constraints.
    /// @return Independent decisions and reconciled totals.
    CatchmentReport partition(const std::vector<ConsumerLoad>& loads, const std::vector<Destination>& destinations,
        RoutePolicy policy = { }) const;

private:
    /// @brief Store one oriented traversal.
    /// @details Parallel links retain distinct keys.
    struct Edge {
        std::string key; ///< Segment identity.
        std::string target; ///< Neighbour junction.
        double run; ///< Horizontal metres.
        double rise; ///< Absolute elevation difference in metres.
        double penalty; ///< Project cost in equivalent metres.
    };
    /// @brief Search all eligible sinks together.
    /// @details Empty destination keys mark reachable but saturated sinks.
    /// @param start Validated access junction.
    /// @param targets Least available destination key per eligible junction.
    /// @param policy Validated search constraints.
    /// @return Inferred path or unmatched reason.
    CatchmentDecision search(
        const std::string& start, const std::map<std::string, std::string>& targets, RoutePolicy policy) const;
    std::map<std::string, std::vector<Edge>> m_edges; ///< Includes isolated junctions.
    std::set<std::string> m_generated; ///< Validated project insertions.
};
}
