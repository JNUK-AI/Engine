#pragma once
#include <orion/Collection.h>
#include <orion/Potable.h>

namespace orion {
/// @brief Declare a directed continuation from a collector frontier.
/// @details A lift replaces the first reach only. Permission is independent of mapped geometry.
struct FoulAlternative {
    std::string key; ///< Stable candidate identity.
    std::vector<GravityReach> gravity; ///< Entire gravity chain after any rising reach.
    std::optional<Id> rising            = { }; ///< Directed first arc for a lift.
    std::optional<TransferStation> lift = { }; ///< Wet well controls and installed profile.
    bool authorised                     = false; ///< Explicit operating permission for the proposed lift.
};
/// @brief Review one incomplete collector.
/// @details Projects supply finite candidate chains and local limits in metres.
struct FoulStudy {
    CollectorMap network; ///< Permitted corridors and terminal classes.
    UtilityNode store; ///< Frontier and potential wet well.
    GravityLimits limits; ///< Gravity design constraints.
    std::vector<WallTrace> walls; ///< Fixed independent obstacles.
    std::vector<FoulAlternative> alternatives; ///< Candidate paths in any order.
};
/// @brief Explain a candidate disposition.
/// @details A feasible candidate can still lose to a cheaper one.
enum class FoulStatus {
    Deferred, ///< A gravity route succeeded.
    Path, ///< Invalid direction, class, permission or terminal.
    Geometry, ///< Gravity profile or clearance failed.
    Equipment, ///< Missing permission or infeasible lift.
    Feasible ///< Passed all checks.
};
/// @brief Keep a single design review.
/// @details The first reach follows flow order.
struct FoulReview {
    FoulStatus status                     = FoulStatus::Deferred; ///< Evaluation outcome.
    std::optional<Id> failedReach         = { }; ///< First identifiable obstruction.
    std::optional<GravityReview> geometry = { }; ///< Profiles and measurement evidence when evaluated.
};
/// @brief Retain the preferred route and alternatives.
/// @details A rejected study supplies no dispatch origin.
struct FoulDecision {
    std::map<std::string, FoulReview> reviews; ///< All submitted identities.
    std::optional<std::string> selected; ///< Lowest cost then stable key within the preferred mode.
    std::optional<CollectionOrigin> origin; ///< Complete path for the project to commission.
};
/// @brief Review all gravity paths before considering any lift.
/// @details Invalid study identities throw invalid_argument. Unrepresentable costs throw overflow_error.
/// @param study Directed alternatives with matching sampled reaches.
/// @return Detached review with no mutation of observations.
FoulDecision completeFoul(const FoulStudy& study);

/// @brief Bind potable deliveries to commissioned sanitary stores.
/// @details The session begins immediately before potable tick one.
struct FoulPlan {
    CollectionPlan collection; ///< Initial stock, links, terminal and relief declarations.
    std::map<Id, ReturnRoute> routes; ///< One per potable site. Receiver zero declares disconnection.
    std::set<Id> authorisedLifts; ///< Exact set of independently permitted pump origins.
    std::map<Id, UtilityNode> surfaces; ///< Separate finite store per relief outlet, keyed by outlet ID.
};
/// @brief Reconcile a full foul interval.
/// @details All amounts are whole microlitres except fractional carry. No live references.
struct FoulFrame {
    CollectionSlot collection; ///< Origin balances including all arrivals.
    std::map<Id, ServiceSettlement> services; ///< Delivery shares and prior offers accepted into origin queues.
    std::map<Id, CollectionVolume> infiltration; ///< Independent arrivals before adding customer returns.
    std::map<Id, Microlitres> held; ///< Unplaced arrivals by origin for retry.
    std::map<Id, Microlitres> surfaceStock; ///< Closing relief inventories.
};
/// @brief Advance sanitary collection against committed potable grants.
/// @details Copy a session to replay from its current opening. No global clocks or external writes.
class FoulSession {
public:
    /// @brief Validate the class and equipment bindings.
    /// @details Invalid declarations throw invalid_argument.
    /// @param plan Independent project opening.
    explicit FoulSession(FoulPlan plan);
    /// @brief Reserve intake on a disposable copy.
    /// @details Invalid frames throw invalid_argument. Volume overflow throws overflow_error.
    /// @param water Next consecutive committed supply frame.
    /// @param input Hydraulic budgets, duty and independent infiltration. Surface room is computed internally.
    /// @return Provisional ledger including required terminal receipts.
    FoulFrame preview(const PotableFrame& water, const CollectionInput& input) const;
    /// @brief Advance only after exact receipt confirmation.
    /// @details Any rejection preserves the opening including latch, queue, stock and residuals.
    /// @param water Next committed supply frame.
    /// @param input Same operating inputs as the reservation.
    /// @param receipts Acknowledged terminal amounts including zeroes in microlitres.
    /// @return Committed ledger. Mismatched receipts throw invalid_argument.
    FoulFrame step(const PotableFrame& water, const CollectionInput& input, const std::map<Id, Microlitres>& receipts);

private:
    friend class WaterWorkers;
    /// @brief Advance prevalidated deliveries on a disposable second trial.
    /// @details In-place updates require the caller to discard the whole trial on failure.
    /// @param deliveries Delivered microlitres in ascending service ID order.
    /// @param input Bounded collection controls with no caller-owned outlet room.
    /// @return Local receipts and closing inventories until the next update.
    const CollectionSlot& integrate(const std::vector<Microlitres>& deliveries, CollectionInput input);
    /// @brief Dispatch against a candidate collection state.
    /// @details The committed session stays unchanged until confirmation.
    /// @param trial Disposable copy of the current collection network.
    /// @param water Supply observations.
    /// @param input Slot allowances and independent infiltration.
    /// @return Predicted closing accounts.
    FoulFrame reserve(CollectionSession& trial, const PotableFrame& water, CollectionInput input) const;
    CollectionSession m_collection; ///< Committed wells and controls.
    std::map<Id, ReturnRoute> m_routes; ///< Fixed service bindings.
    std::map<Id, UtilityNode> m_surfaces; ///< Opening store definitions.
    FoulFrame m_last; ///< Last successful tick or initial inventories.
};
}
