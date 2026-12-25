#pragma once
#include <orion/Supply.h>
#include <orion/Validation.h>

namespace orion {
/// @brief Describe one district use of a main.
/// @details Only equal physical keys refer to the same pipe.
struct MainShare {
    std::string edge; ///< Physical edge identity.
    std::string service; ///< Connection family.
    std::string zone; ///< Compatible pressure zone.
    std::map<std::string, std::vector<Microlitres>> loads; ///< Ordered volumes per consumer key.
    std::optional<PipeOption> observed = { }; ///< Surveyed bore with applicable hydraulic limits.
};

/// @brief Specify common sizing inputs.
/// @details The same slot duration applies to every submitted profile.
struct MainPolicy {
    double seconds; ///< Positive seconds per slot.
    double maximumVelocity; ///< Metres per second.
    double maximumLoss; ///< Metres of head.
    std::vector<PipeOption> catalogue; ///< Allowed design options.
};

/// @brief Report a single physical main.
/// @details The bore carries its own evidence class independently of the load estimates.
struct MainSizing {
    std::string service; ///< Connection family.
    std::string zone; ///< Pressure zone.
    std::set<std::string> consumers; ///< Unique downstream identities.
    std::vector<Microlitres> volumes; ///< Total microlitres per slot.
    double peak = 0; ///< Simultaneous litres per second.
    BoreDesign bore; ///< Measured or selected diameter and adequacy.
};

/// @brief Size shared mains from coincident demand.
/// @details Reject inconsistent identities, intervals or measurements with invalid_argument and overflow with
/// overflow_error.
/// @param shares District submissions.
/// @param policy Common design limits.
/// @return Designs keyed by physical identity.
std::map<std::string, MainSizing> sizeMains(const std::vector<MainShare>& shares, const MainPolicy& policy);

/// @brief Specify one storage period.
/// @details All amounts are nonnegative microlitres.
struct ReserveDemand {
    Microlitres demand; ///< Requested withdrawal.
    Microlitres refill; ///< Offered inflow.
    Microlitres reserve; ///< Protected stock after withdrawal.
};

/// @brief Account for one storage period in microlitres.
/// @details Opening stock determines both withdrawal and refill space.
struct ReserveSlot {
    Microlitres opening; ///< Stock before transfers.
    Microlitres admitted; ///< Refill accepted.
    Microlitres delivered; ///< Demand served.
    Microlitres shortfall; ///< Demand left unmet.
    Microlitres closing; ///< Stock after transfers.
    bool reserveMet; ///< Protected stock present before crediting refill.
};

/// @brief Find minimum capacities starting full.
/// @details Negative or empty profiles throw invalid_argument. Unrepresentable sizes throw overflow_error.
/// @param slots Ordered cycle.
/// @return One-pass capacity and optional sustainable capacity in microlitres.
StorageDesign sizeReserve(const std::vector<ReserveDemand>& slots);

/// @brief Carry closing stock through successive cycles.
/// @details Reject invalid stock bounds, empty cycles and negative amounts with invalid_argument.
/// @param slots Ordered cycle.
/// @param capacity Maximum microlitres.
/// @param opening Initial microlitres.
/// @param cycles Positive repetition count.
/// @return One record per slot including reserve breaches.
std::vector<ReserveSlot> replayReserve(
    const std::vector<ReserveDemand>& slots, Microlitres capacity, Microlitres opening, size_t cycles);

/// @brief Specify a terminal consumer.
/// @details Reporting bounds are independent of the hydraulic withdrawal threshold.
struct DistributionSite {
    std::optional<Microlitres> request; ///< Known demand per tick, absent when unquantified.
    double minimum; ///< Inclusive lower pressure head in metres.
    double maximum; ///< Inclusive upper pressure head in metres.
};

/// @brief Describe an independent distribution simulation.
/// @details Offers and requests repeat at 60 Hz. Stored water is distinct from new admission.
struct DistributionPlan {
    UtilityGraph graph; ///< Authored ports, initial stock and links.
    std::map<Id, HeadProfile> heads; ///< Eligibility, consumers and initial heads.
    std::map<Id, PipeProfile> pipes; ///< Ratings, valves and directed boosters.
    std::map<Id, SupplyOffer> offers; ///< One bounded boundary per declared source.
    std::map<Id, TreatmentStage> stages; ///< Explicit raw to potable devices.
    std::map<Id, DistributionSite> sites; ///< All consumers.
    std::map<Id, bool> power; ///< Available signals.
    BalanceProfile balance; ///< Optional free nodes and solver tolerances.
    std::string potable = "water"; ///< Project potable class.
    std::string raw     = "raw"; ///< Distinct untreated class.
};

/// @brief Override controls for one independent trial.
/// @details Unlisted controls retain their baseline state.
struct DistributionOutage {
    std::set<Id> valves; ///< Shut link IDs.
    std::set<Id> sources; ///< Disabled boundary IDs.
    std::set<Id> pumps; ///< Unavailable booster link IDs.
};

/// @brief Report one consumer at the final tick.
/// @details Unsolved components omit pressure and delivery.
struct DistributionReading {
    bool reachable                       = false; ///< Active directed supply path.
    std::optional<Microlitres> requested = { }; ///< Demand per tick.
    std::optional<Microlitres> delivered = { }; ///< Actual withdrawal per tick.
    std::optional<Microlitres> shortfall = { }; ///< Known unmet demand per tick.
    std::optional<double> pressure       = { }; ///< Closing pressure head in metres.
    std::optional<PressureBand> band     = { }; ///< Independent pressure check.
};

/// @brief Report final-tick service and exceptional outcomes.
/// @details The trial owns all observations. Spare rating alone does not guarantee additional delivery.
struct DistributionTrial {
    std::map<Id, DistributionReading> readings; ///< Consumer results.
    std::map<Id, SolveStatus> unsolved; ///< Failed components by node.
    std::map<Id, VolumeGrant> input; ///< Bounded source grants.
    std::map<Id, Microlitres> treated; ///< Accepted microlitres by converter.
    std::map<Id, Microlitres> spare; ///< Unused active rating per link in microlitres per tick.
    std::map<Id, Microlitres> stock; ///< Closing microlitres by solved node.
    std::set<Id> disconnected; ///< No source path.
    std::set<Id> unserved; ///< Reachable with positive demand and no delivery.
    std::set<Id> partial; ///< Positive delivery below demand.
};

/// @brief Rebuild and run one scenario from its baseline.
/// @details Reject malformed plans or outages with invalid_argument. No caller state changes.
/// @param plan Supply graph and boundary settings.
/// @param outage Independent control overrides.
/// @param ticks Positive number of fixed steps.
/// @return Final grants and component failures.
DistributionTrial reviewDistribution(DistributionPlan plan, const DistributionOutage& outage = { }, size_t ticks = 1);

/// @brief Check a distribution opening without dispatch.
/// @details Apply the same topology and boundary checks as reviewDistribution.
/// @param plan Independent configuration copy. Invalid declarations throw invalid_argument.
void validateDistribution(DistributionPlan plan);
}
