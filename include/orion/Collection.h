#pragma once
#include <orion/Hydraulics.h>

namespace orion {
/// @brief Declare one directed corridor alternative.
/// @details Costs share a project-defined unit.
struct CollectorArc {
    Id id; ///< Stable reach key.
    Id from; ///< Upstream junction.
    Id to; ///< Downstream junction.
    std::string fluid; ///< Effective class.
    double cost; ///< Finite nonnegative extension cost.
    bool permitted = true; ///< Eligible for routing.
};

/// @brief Identify permitted corridors and admitted terminals.
/// @details Only foul and combined classes can start collection routes.
struct CollectorMap {
    SewerClasses classes; ///< Project classes.
    std::vector<CollectorArc> arcs; ///< Directed alternatives.
    std::map<Id, std::string> terminals; ///< Receiving junction and accepted class.
};

/// @brief Distinguish a completed path from two search failures.
/// @details Unreachable means the frontier was exhausted within budget.
enum class ExtensionStatus {
    Complete, ///< Admitted terminal found.
    Exhausted, ///< Settlement limit reached with candidates pending.
    Unreachable, ///< No permitted continuation.
};

/// @brief Report one bounded search.
/// @details Partial paths never leave the search.
struct CollectorExtension {
    ExtensionStatus status = ExtensionStatus::Unreachable; ///< Search outcome.
    size_t settled         = 0; ///< Distinct settled junctions.
    std::vector<Id> path; ///< Ordered reach IDs.
    std::optional<Id> terminal; ///< Admitted receiver on success.
    std::optional<double> cost; ///< Total cost on success.
};

/// @brief Find a least-cost sanitary extension.
/// @details Equal labels retain the first predecessor under cost, node and link ordering. Invalid declarations throw
/// invalid_argument and cost overflow throws overflow_error.
/// @param network Project alternatives.
/// @param start Disconnected junction.
/// @param fluid Required class.
/// @param limit Positive maximum settled nodes, including the terminal.
/// @param upstream Earlier junctions excluded from the extension.
/// @return Complete path or reason for failure.
CollectorExtension extendCollector(
    const CollectorMap& network, Id start, const std::string& fluid, size_t limit, const std::set<Id>& upstream = { });

/// @brief Define a gravity reach without replacing measured dimensions.
/// @details Sample order follows the intended flow.
struct GravityReach {
    Id id; ///< Reach identity.
    Id from; ///< Upstream joint.
    Id to; ///< Downstream joint.
    std::vector<InvertSample> samples; ///< Terrain and measured bounds in metres.
    std::optional<double> bore; ///< Internal diameter in metres.
    std::optional<double> outside; ///< Outside diameter in metres.
};

/// @brief Specify chain-wide design constraints.
/// @details All limits are inclusive.
struct GravityLimits {
    double minimumCover; ///< Minimum crown cover in metres.
    double maximumCover; ///< Maximum crown cover in metres.
    double grade; ///< Minimum positive fall per horizontal metre.
    double minimumBore; ///< Required internal diameter in metres.
    double clearance; ///< Minimum wall gap in metres.
};

/// @brief Supply an independent nearby utility trace.
/// @details Empty geometry indicates unresolved depth or location.
struct WallTrace {
    Id id; ///< Unique physical identity.
    GeometryPath centreline; ///< XYZ metres.
    std::optional<double> outside; ///< Outside diameter in metres.
};

/// @brief Separate local, joint and clearance findings.
/// @details Absence of a profile signifies missing bore information.
struct GravityReview {
    std::map<Id, GravityDesign> profiles; ///< Reach designs and local failures.
    std::set<Id> joints; ///< Incompatible shared junctions.
    std::set<Id> undersized; ///< Bores below policy.
    std::set<Id> unknown; ///< Unresolved dimensions or obstacle geometry.
    std::vector<ClearanceConflict> crossings; ///< Known wall conflicts involving a reach.
    bool accepted = false; ///< All required checks passed.
};

/// @brief Review a simple directed chain against neighbouring walls.
/// @details Invalid topology or measures throw invalid_argument. Observations remain fixed.
/// @param reaches Consecutive reaches in flow order.
/// @param limits Project dimensions and fall.
/// @param nearby Independent traces to check.
/// @return Fitted profiles and separate findings.
GravityReview reviewGravity(
    const std::vector<GravityReach>& reaches, const GravityLimits& limits, const std::vector<WallTrace>& nearby = { });

/// @brief Declare the first reach as a directed rising main.
/// @details Uses the authored opening stock and a free receiving head at the receiver elevation.
struct TransferStation {
    glm::dvec3 outlet; ///< Receiving position in world metres.
    PipeProfile pipe; ///< Hydraulic controls including power and rising main.
    bool site     = false; ///< Site eligibility.
    bool receiver = false; ///< Downstream admission permission.
};

/// @brief Bind a finite origin store to one complete route.
/// @details Without a station, gravity offers the full opening stock each slot.
struct CollectionOrigin {
    UtilityNode store; ///< Opening well, also the starting junction.
    std::vector<Id> path; ///< Ordered, permitted reach IDs.
    std::optional<TransferStation> lift = { }; ///< Optional exclusive first-reach lift.
    std::optional<Id> relief            = { }; ///< Explicit surcharge device.
};

/// @brief Specify a class-preserving quantity.
/// @details Amounts are nonnegative whole microlitres.
struct CollectionVolume {
    std::string fluid; ///< Effective sewer class.
    Microlitres amount = 0; ///< Incoming volume or slot ceiling.
};

/// @brief Configure a collection session.
/// @details Origin IDs are independent of starting junctions.
struct CollectionPlan {
    CollectorMap network; ///< Permitted paths.
    std::map<Id, CollectionOrigin> origins; ///< Stable allocation priority by origin ID.
    std::map<Id, CollectionVolume> outlets; ///< Shared surcharge ceilings per tick.
};

/// @brief Supply one fixed collection step.
/// @details All used reaches and terminals need explicit limits. Zero represents an outage.
struct CollectionInput {
    std::map<Id, Microlitres> links; ///< Reach capacities in microlitres per tick.
    std::map<Id, Microlitres> terminals; ///< Receiver capacities in microlitres per tick.
    std::map<Id, CollectionVolume> incoming; ///< Arrivals by origin after dispatch.
    std::map<Id, bool> power; ///< Active power signals. Absent signals are off.
    std::set<Id> offDuty; ///< Suspended pump origins.
    std::map<Id, Microlitres> outletRoom = { }; ///< Optional receiving room per relief outlet in microlitres.
};

/// @brief Reconcile one origin in microlitres.
/// @details Blocked and excess amounts remain in closing stock.
struct CollectionBalance {
    std::string fluid; ///< Preserved class.
    Id terminal; ///< Final receiver.
    Microlitres opening           = 0; ///< Available before dispatch.
    Microlitres admitted          = 0; ///< Terminal receipt.
    Microlitres blocked           = 0; ///< Unavailable to equipment.
    Microlitres excess            = 0; ///< Offered but constrained downstream.
    Microlitres incoming          = 0; ///< New returns.
    Microlitres surcharged        = 0; ///< Explicitly routed overflow.
    Microlitres rejected          = 0; ///< Unaccepted returns.
    Microlitres closing           = 0; ///< Pending stock.
    std::optional<bool> levelCall = { }; ///< Retained pump latch.
};

/// @brief Report one committed 60 Hz collection tick.
/// @details All quantities are whole microlitres.
struct CollectionSlot {
    std::uint64_t tick = 0; ///< Completed ticks.
    std::map<Id, CollectionBalance> balances; ///< Per-origin ledger.
    std::map<Id, Microlitres> remainingLinks; ///< Unused reach budgets.
    std::map<Id, Microlitres> remainingTerminals; ///< Unused receiving budgets.
    std::map<Id, Microlitres> received; ///< Terminal receipts.
    std::map<Id, Microlitres> surcharge; ///< Routed volumes by device.
};

/// @brief Replay consecutive collection slots with persistent stock.
/// @details Owns all declarations and the latest committed ledger.
class CollectionSession {
public:
    /// @brief Validate complete paths and lift feasibility.
    /// @details Throws invalid_argument for invalid plans.
    /// @param plan Baseline with authored opening volumes.
    explicit CollectionSession(CollectionPlan plan);
    /// @brief Dispatch and reserve one slot in origin order.
    /// @details Invalid inputs throw invalid_argument without changing stock or latches. Tick overflow throws
    /// overflow_error.
    /// @param input Current budgets, arrivals and equipment permissions.
    /// @return Committed result borrowed until the next successful step or destruction.
    const CollectionSlot& step(const CollectionInput& input);
    /// @brief Inspect the retained ledger.
    /// @details Initially empty at tick zero.
    /// @return Borrowed result valid until replacement or destruction.
    const CollectionSlot& last() const
    {
        return m_last;
    }

private:
    CollectionPlan m_plan; ///< Validated original plan.
    std::map<Id, Id> m_terminals; ///< Terminal by origin.
    std::map<Id, Id> m_receivers; ///< Immediate lift receivers by origin.
    std::set<Id> m_links; ///< Known capacity identities.
    CollectionSlot m_last; ///< Last successful slot.
};
}
