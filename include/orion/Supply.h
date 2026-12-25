#pragma once
#include <orion/Generation.h>
#include <orion/Hydraulics.h>

namespace orion {
/// @brief Size a full store for one interval and for repetition.
/// @details Both capacities include protected stock. No repeating capacity means insufficient refill.
struct StorageDesign {
    Microlitres interval; ///< Capacity for one pass.
    std::optional<Microlitres> repeated; ///< Capacity for unlimited repetition, if feasible.
};

/// @brief Size storage from simultaneous withdrawals and refill per slot.
/// @details Negative volumes or unequal or empty series throw invalid_argument.
/// Unrepresentable capacities throw overflow_error. Surplus at capacity spills.
/// @param demand Nonnegative microlitres per slot.
/// @param refill Nonnegative microlitres per corresponding slot.
/// @param reserve Protected microlitres.
/// @return Required capacities including reserve.
StorageDesign sizeStorage(
    const std::vector<Microlitres>& demand, const std::vector<Microlitres>& refill, Microlitres reserve);

/// @brief Describe one circular bore under the `R73` linear resistance law.
/// @details Supply resistance for the complete run at the proposed diameter.
struct PipeOption {
    double diameter; ///< Internal diameter in metres.
    double resistance; ///< Head loss in metres per litre per second.
    double rated; ///< Maximum litres per second.
    bool permitted = true; ///< Project eligibility.
};

/// @brief Define inclusive design constraints.
/// @details All limits are nonnegative, finite project inputs.
struct BoreLimits {
    double flow; ///< Design litres per second.
    double maximumVelocity; ///< Metres per second.
    double maximumLoss; ///< Whole-run head loss in metres.
};

/// @brief Return the chosen or retained bore.
/// @details A failing observation retains its dimensions. Exhaustion yields no option.
struct BoreDesign {
    std::optional<PipeOption> option   = { }; ///< Evaluated option.
    std::optional<EvidenceClass> basis = { }; ///< Evidence for diameter alone.
    bool adequate                      = false; ///< Passes permission, rating, velocity and loss.
    std::optional<double> velocity     = { }; ///< Mean velocity in metres per second.
    std::optional<double> loss         = { }; ///< Design head loss in metres.
};

/// @brief Select the smallest adequate permitted bore or check a fixed observation.
/// @details Malformed inputs and duplicate catalogue diameters throw invalid_argument.
/// Unrepresentable calculations throw overflow_error.
/// @param limits Project design constraints.
/// @param catalogue Unordered diameter options.
/// @param observed Optional fixed measured diameter with project hydraulic parameters.
/// @return Retained observation, calculated selection or explicit exhaustion.
BoreDesign sizeBore(
    BoreLimits limits, const std::vector<PipeOption>& catalogue, std::optional<PipeOption> observed = { });

/// @brief Describe a passive, boosted or unresolved service proposal.
/// @details A feasible result with no link means passive service suffices.
struct BoostDesign {
    bool feasible                      = false; ///< Whether all branches can meet their bands.
    std::optional<UtilityLink> link    = { }; ///< Directed copy only when a booster is needed.
    std::optional<double> gain         = { }; ///< Selected positive gain in metres.
    std::optional<EvidenceClass> basis = { }; ///< Inferred for generated links.
};

/// @brief Select the least gain satisfying every downstream pressure band.
/// @details Throws invalid_argument for empty groups, invalid limits or malformed candidates.
/// The project supplies branches sharing the proposed site and validates installation permissions.
/// @param candidate Upstream to downstream candidate geometry.
/// @param branches Pressure readings on the same proposed boosted route.
/// @param minimum Minimum installed head gain in metres.
/// @param maximum Maximum installed head gain in metres.
/// @return A passive decision, directed pump proposal or unresolved decision.
BoostDesign selectBoost(
    const UtilityLink& candidate, const std::vector<DistrictReading>& branches, double minimum, double maximum);
}
