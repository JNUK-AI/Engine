#pragma once
#include <orion/Assembly.h>
#include <orion/Routing.h>

namespace orion {
/// @brief Bound a daily service volume.
/// @details All three scenarios use whole microlitres per day.
struct DemandBand {
    Microlitres low     = 0; ///< Lower estimate.
    Microlitres central = 0; ///< Reference estimate.
    Microlitres high    = 0; ///< Upper estimate.
    /// @brief Compare all daily quantities.
    /// @details Includes both endpoints.
    /// @param other Second band.
    /// @return True for identical amounts.
    bool operator==(const DemandBand& other) const
    {
        return (low == other.low) && (central == other.central) && (high == other.high);
    }
};
/// @brief Declare one project assumption.
/// @details Classification is checked against the consumer field before use.
struct DemandProfile {
    std::string revision; ///< Policy name and revision separated by a slash.
    std::string category; ///< Required classification.
    std::string units; ///< Required literal uL/day.
    DemandBand volume; ///< Ordered daily estimates.
};
/// @brief Request a service independently of measured demand.
/// @details A missing profile permits only direct measurements.
struct DemandRequest {
    ServiceKey key; ///< Canonical consumer and service.
    std::optional<DemandProfile> profile = { }; ///< Optional candidate assumption.
};
/// @brief Supply measurement context for a pinned dataset.
/// @details Each observation retains its original field and feature identity.
struct DemandSource {
    std::string datum; ///< Reference frame or measurement basis.
    std::string scope; ///< Scope of direct observation.
};
/// @brief Collect a demand candidate before aggregation.
/// @details Supply classification as text in category units. Direct daily observations
/// use numeric `demand/SERVICE` fields in uL/day on the same consumer.
struct DemandStudy {
    GenerationPlan plan; ///< Source records and supporting field lineage.
    std::map<std::string, DemandSource> sources; ///< Measurement context by dataset.
    std::map<FieldKey, std::set<std::string>>
        alternatives; ///< Considered alternatives per inferred field, possibly empty.
    std::vector<DemandRequest> requests; ///< Includes all unresolved services.
};
/// @brief Retain observations and estimates separately.
/// @details No selection indicates unknown. A measured zero is explicit.
struct ServiceDemand {
    std::optional<Microlitres> measured; ///< Direct daily volume only.
    std::optional<DemandProfile> profile; ///< Original proposal even if ineligible.
    std::optional<DemandBand> selected; ///< Meter repeated across all bands or eligible estimate.
};
/// @brief Account for the complete requested inventory.
/// @details The immutable generation snapshot keeps conflicting observations for review.
struct DemandRegister {
    GenerationSnapshot evidence; ///< Validated original evidence.
    std::map<std::string, DemandSource> sources; ///< Retained measurement contexts.
    std::map<FieldKey, std::set<std::string>> alternatives; ///< Retained inferred choices.
    std::map<ServiceKey, ServiceDemand> entries; ///< All requested services.
    std::map<std::string, DemandBand> totals; ///< Known quantities only, per service.
    size_t positive = 0; ///< Positive reference amounts.
    size_t zero     = 0; ///< Known zero reference amounts.
    size_t unknown  = 0; ///< Unresolved requests.
};
/// @brief Validate and classify a complete register.
/// @details Throws invalid_argument for malformed evidence or duplicate identities and
/// overflow_error for excessive totals. Inputs remain untouched on failure.
/// @param study Candidate consumed by value.
/// @param policy Independent source pins and field rules.
/// @return Canonical service inventory with measurement precedence.
DemandRegister demandCensus(DemandStudy study, const GenerationPolicy& policy);
/// @brief Identify an eligible share of a common load.
/// @details Zero weight retains the key with no entitlement.
struct WeightedService {
    ServiceKey key; ///< Unique consumer within one service.
    std::int64_t weight; ///< Nonnegative relative weight.
};
/// @brief Apportion whole microlitres by largest remainder.
/// @details Reject invalid identities, mixed services or weights exceeding UINT32_MAX
/// in total with invalid_argument. A positive budget requires positive total weight.
/// @param volume Shared daily microlitres.
/// @param eligible One weight per eligible consumer.
/// @return Exact shares in canonical order.
std::map<ServiceKey, Microlitres> allocateDemand(Microlitres volume, const std::vector<WeightedService>& eligible);
/// @brief Select one demand scenario.
/// @details Measured quantities are identical across all cases.
enum class DemandCase {
    Low, ///< Lower bound.
    Central, ///< Reference.
    High ///< Upper bound.
};
/// @brief Start a compact day of independent service pulses.
/// @details Weights cover equal durations at 60 Hz. Their expanded sum must be
/// positive and fit UINT32_MAX. Invalid curves and scenarios throw invalid_argument.
/// @param census Validated service inventory.
/// @param scenario Selected daily band.
/// @param weights Relative per-tick weights for consecutive equal intervals.
/// @return New zero-phase cursors for known services only.
std::map<ServiceKey, LoadCycle> dailyPulses(
    const DemandRegister& census, DemandCase scenario, std::vector<std::int64_t> weights);
}
