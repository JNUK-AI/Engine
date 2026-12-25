#pragma once
#include <orion/Distribution.h>

namespace orion {
/// @brief Bind a finite boundary to a declared source.
/// @details Evidence describes the port only. The offer carries independent simulation permissions.
struct PotableFeed {
    Id port; ///< Explicit nonzero node ID.
    SupplyOffer offer; ///< Initial offer and per-tick ceiling in microlitres.
    Microlitres budget; ///< Finite session allowance in microlitres.
    EvidenceClass basis; ///< Surveyed, inferred or assumed.
    std::string reference; ///< Direct source identifier or versioned rule or profile.
};
/// @brief Describe one directed candidate reach.
/// @details Proximity and reverse passage never create connections.
struct MainCorridor {
    std::string key; ///< Unique physical reach.
    Id from; ///< Upstream junction.
    Id to; ///< Downstream junction.
    std::string fluid; ///< Permitted class.
    uint64_t cost; ///< Positive integer project cost.
    bool allowed                       = true; ///< False for exclusions.
    std::optional<PipeOption> observed = { }; ///< Independent recorded bore.
};
/// @brief Place a simultaneous design profile at a junction.
/// @details All rows use the same interval grid.
struct MainLoad {
    std::string key; ///< Unique request.
    Id site; ///< Delivery junction.
    std::vector<Microlitres> grants; ///< Whole microlitres per interval.
    std::vector<Microlitres> refill = { }; ///< Concurrent refill, empty means none.
};
/// @brief Supply a single pressure zone for route design.
/// @details Eligible potable imports seed paths. Raw feeds need a separate conversion.
struct MainStudy {
    std::string zone; ///< Zone key.
    MainPolicy policy; ///< Shared sizing limits.
    std::vector<PotableFeed> feeds; ///< Explicit sources.
    std::vector<MainCorridor> edges; ///< Candidate reaches.
    std::vector<MainLoad> loads; ///< All obligations including isolated requests.
    std::string potable = "water"; ///< Required class.
};
/// @brief Explain a withheld connection.
/// @details Capacity holds retain their candidate path.
enum class MainHold {
    None, ///< Sized route.
    NoFeed, ///< No eligible source.
    NoPath, ///< Unreachable junction.
    Capacity ///< At least one inadequate reach.
};
/// @brief Preserve the outcome of routing a single load.
/// @details Only a path with no hold is usable.
struct MainPath {
    std::optional<Id> source; ///< Selected origin.
    std::vector<std::string> edges; ///< Ordered from source to site.
    MainHold hold = MainHold::NoPath; ///< Disposition.
    std::set<std::string> inadequate; ///< Unsized or overloaded reaches.
    /// @brief Compare complete route decisions.
    /// @details Includes every capacity hold.
    /// @param other Second decision.
    /// @return True for identical decisions.
    bool operator==(const MainPath& other) const
    {
        return (source == other.source) && (edges == other.edges) && (hold == other.hold)
            && (inadequate == other.inadequate);
    }
};
/// @brief Inspect all candidate routes and shared sizing.
/// @details Unused edges do not consume capacity.
struct MainDesign {
    std::map<std::string, MainPath> paths; ///< One result per load.
    std::map<std::string, MainSizing> mains; ///< Once per used edge.
    std::map<std::string, size_t> peakSlot; ///< Earliest zero-based maximum.
};
/// @brief Route and size a complete zone from scratch.
/// @details Choose minimum cost, then source ID, then incoming edge key.
/// Invalid inputs throw invalid_argument and excess cost or volume throws overflow_error.
/// @param study Independent topology and design loads.
/// @return Proposed paths including holds.
MainDesign completeMains(const MainStudy& study);

/// @brief Define an immutable operating opening.
/// @details Leave network.offers empty. Feeds supply the entire boundary register.
struct PotablePlan {
    DistributionPlan network; ///< Hydraulic profiles, sites and numerical limits.
    std::vector<PotableFeed> feeds; ///< Separate from internal storage.
    std::map<Id, Microlitres> reserves; ///< Minimum closing stock by potable reservoir.
};
/// @brief Supply one 60 Hz tick of temporary controls.
/// @details Omitted overrides revert to the configured schedule each tick.
struct SupplyInterval {
    DistributionOutage outage                         = { }; ///< Current closures and unavailable equipment.
    std::map<Id, std::optional<Microlitres>> requests = { }; ///< Withdrawals, null means unknown.
    std::map<Id, Microlitres> offers                  = { }; ///< Replacement offers subject to the same ceilings.
    std::map<Id, double> leaks                        = { }; ///< Per-tick leak rate overrides in litres per second.
};
/// @brief Report committed service or a failed numerical trial.
/// @details Volumes are microlitres. A failed solve returns only diagnostics with tick zero.
struct PotableFrame {
    uint64_t tick = 0; ///< One-based committed tick.
    BalanceReport balance; ///< Solver status and residuals.
    HydraulicResult hydraulics; ///< Actual transfers and external grants.
    std::map<Id, DistributionReading> readings; ///< Pressure and delivery by site.
    std::map<Id, Microlitres> remaining; ///< External budgets after admission.
    std::map<Id, Microlitres> stock; ///< Closing stocks.
    std::map<Id, Microlitres> reserveDeficit; ///< Closing shortfall by reservoir.
};
/// @brief Own an independent bounded supply session.
/// @details Copies retain the current stocks, phase and source allowances.
class PotableSession {
public:
    /// @brief Validate an opening before dispatch.
    /// @details Invalid equipment or incomplete boundaries throw invalid_argument.
    /// @param plan Candidate consumed by value.
    explicit PotableSession(PotablePlan plan);
    /// @brief Inspect source declarations.
    /// @details Availability does not confer survey authority.
    /// @return Original declarations borrowed until replacement or destruction.
    const std::map<Id, PotableFeed>& feeds() const
    {
        return m_feeds;
    }
    /// @brief Attempt one atomic hydraulic transaction.
    /// @details Invalid controls throw invalid_argument. A failed solve preserves all session state.
    /// @param input Overrides for this tick only.
    /// @return Detached observations or numerical failure.
    PotableFrame step(const SupplyInterval& input = { });

private:
    /// @brief Record interval.
    /// @details Compute remaining allowances and pressure readings from the solved network.
    /// @param d Distribution network configuration.
    /// @param next Input next.
    /// @param frame Frame for the current operation.
    void recordInterval(const DistributionPlan& d, const HydraulicNetwork& next, PotableFrame& frame) const;

    /// @brief Prepare sources.
    /// @details Apply remaining budgets and track unavailable supply ports.
    /// @param d Distribution network configuration.
    /// @param input Values supplied for the current operation.
    /// @param outage Unavailable network components.
    /// @param commands Control requests for this tick.
    /// @return Isolated supply ports.
    std::set<Id> prepareSources(const DistributionPlan& d, const SupplyInterval& input,
        const DistributionOutage& outage, HydraulicCommands& commands) const;

    friend class WaterWorkers;
    /// @brief Validate bindings and register internal sources.
    /// @details Initialises the remaining budgets once during construction.
    /// @return New hydraulic state.
    HydraulicNetwork open();
    PotablePlan m_plan; ///< Original project data.
    std::map<Id, PotableFeed> m_feeds; ///< Canonical portfolio.
    std::map<Id, Microlitres> m_remaining; ///< Undrawn external volume.
    HydraulicNetwork m_network; ///< Committed hydraulic session.
};
/// @brief Set the opening and capacity of an internal reservoir.
/// @details Units are whole microlitres.
struct PotableStorage {
    Microlitres initial; ///< Opening amount.
    Microlitres capacity; ///< Maximum stored amount.
};
/// @brief Describe one complete alternative relative to the original plan.
/// @details Keys are stable project identities. No choice inherits previous changes.
struct PotableChoice {
    std::string key; ///< Repetition signals a cycle.
    std::map<Id, double> heads           = { }; ///< Base heads in metres.
    std::map<Id, PotableStorage> storage = { }; ///< Internal tank settings.
    std::map<Id, double> openings        = { }; ///< Valve fractions.
    std::map<Id, double> gains           = { }; ///< Existing pump gains in metres.
};
/// @brief Classify a bounded design search.
/// @details Only a feasible outcome publishes a choice.
enum class PotableStatus {
    Feasible, ///< All intervals passed.
    Infeasible, ///< All choices have measured violations.
    Incomplete, ///< A potentially viable choice lacks demand evidence.
    Nonconverged, ///< A solve did not establish a decision.
    Exhausted, ///< Untried alternatives remain.
    Cycle ///< A repeated identity terminated search.
};
/// @brief Retain diagnostics for a tested choice.
/// @details Record the first blocking interval without publishing a partial schedule.
struct PotableAttempt {
    std::string key; ///< Attempted identity.
    size_t interval        = 0; ///< One-based first failure, zero for success.
    BalanceReport balance  = { }; ///< Last numerical status.
    std::set<Id> pressure  = { }; ///< Out-of-band sites.
    std::set<Id> shortfall = { }; ///< Unserved or disconnected positive requests.
    std::set<Id> depleted  = { }; ///< Unmet storage targets.
    std::set<Id> unknown   = { }; ///< Missing requests.
};
/// @brief Keep the winning alternative and completed observations.
/// @details Earlier trials contribute diagnostics only.
struct PotableSearchResult {
    PotableStatus status = PotableStatus::Infeasible; ///< Joint outcome.
    std::vector<PotableAttempt> attempts; ///< In supplied order.
    std::optional<PotableChoice> accepted; ///< First complete pass.
    std::vector<PotableFrame> frames; ///< Winning history only.
};
/// @brief Test ordered alternatives from independent copies of one opening.
/// @details Validate each attempted choice. Empty schedules or budgets throw invalid_argument.
/// @param plan Base network and source constraints.
/// @param choices Candidate revisions in project preference order.
/// @param schedule Complete operating horizon.
/// @param limit Maximum number of distinct attempts.
/// @return Search outcome with diagnostics and no mutation of the caller.
PotableSearchResult balancePotable(const PotablePlan& plan, const std::vector<PotableChoice>& choices,
    const std::vector<SupplyInterval>& schedule, size_t limit);
}
