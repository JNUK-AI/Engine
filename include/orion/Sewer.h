#pragma once
#include <orion/Generation.h>

namespace orion {
/// @brief Constrain a point on an ordered gravity route.
/// @details All heights are metres on the terrain datum, positive Y up.
struct InvertSample {
    glm::dvec3 terrain; ///< Ground position in world metres.
    std::optional<double> observed = { }; ///< Fixed recorded invert.
    std::optional<double> minimum  = { }; ///< Additional inclusive lower bound.
    std::optional<double> maximum  = { }; ///< Additional inclusive upper bound.
};

/// @brief Return a full profile or one conflict.
/// @details Failure indices are zero-based. Span i runs from sample i to i+1.
struct GravityDesign {
    std::vector<double> inverts; ///< Bottom elevations in metres.
    std::vector<EvidenceClass> bases; ///< Support for each invert alone.
    GeometryPath centreline; ///< Ordered points in world metres.
    std::optional<size_t> failedSample = { }; ///< Local cover or elevation conflict.
    std::optional<size_t> failedSpan   = { }; ///< Impossible downstream fall.
};

/// @brief Fit the highest feasible downstream gravity profile.
/// @details Invalid measurements or zero horizontal spans throw invalid_argument.
/// Arithmetic overflow throws overflow_error. Infeasibility returns empty geometry.
/// @param samples Ordered endpoints and bends with terrain.
/// @param diameter Vertical crown-to-invert distance in metres.
/// @param minimumCover Minimum ground-to-crown depth in metres.
/// @param maximumCover Maximum ground-to-crown depth in metres.
/// @param minimumGrade Nonnegative required fall per horizontal metre.
/// @return Independent solution or the first conflict.
GravityDesign fitGravity(const std::vector<InvertSample>& samples, double diameter, double minimumCover,
    double maximumCover, double minimumGrade);

/// @brief Declare one canonical service demand.
/// @details Identical repeated rows count once.
struct CollectorService {
    std::string key; ///< Canonical service identity.
    std::string access; ///< Starting junction or empty for disconnected.
    double flow; ///< Peak litres per second.
};

/// @brief Declare one directed gravity collector.
/// @details Each junction has at most one outgoing link.
struct CollectorLink {
    std::string key; ///< Unique link identity.
    std::string from; ///< Upstream junction key.
    std::string to; ///< Downstream junction key.
    double capacity; ///< Available litres per second.
};

/// @brief Compare sizing demand with capacity-constrained throughput.
/// @details Rates are litres per second at the common design point.
struct CollectorReach {
    double peak     = 0; ///< Full upstream load ignoring all restrictions.
    double accepted = 0; ///< Admitted rate after upstream and local limits.
    double excess   = 0; ///< Rate rejected here alone.
};

/// @brief Account for collector design flows.
/// @details Only declared destinations receive matched flow.
struct CollectorStudy {
    std::map<std::string, CollectorReach> reaches; ///< Per-link load and grant.
    std::map<std::string, double> received; ///< Litres per second at each destination.
    double total        = 0; ///< Unique service litres per second.
    double disconnected = 0; ///< Flow lacking access or a declared destination.
    double unmatched    = 0; ///< Disconnected and rejected litres per second.
};

/// @brief Accumulate a converging gravity network in topological order.
/// @details Invalid keys, ambiguous assignments, cycles or invalid rates throw invalid_argument.
/// Unrepresentable sums throw overflow_error. Unserved flow remains visible.
/// @param services Canonical service design loads.
/// @param pipes Directed collector links.
/// @param destinations Explicit compatible terminal junction keys.
/// @return Design peaks and capacity balance.
CollectorStudy collectLoads(const std::vector<CollectorService>& services, const std::vector<CollectorLink>& pipes,
    const std::set<std::string>& destinations);

/// @brief Name three distinct project fluid classes.
/// @details Use effective fluid keys rather than guessing from geometry.
struct SewerClasses {
    std::string foul; ///< Sanitary wastewater.
    std::string combined; ///< Combined sewage.
    std::string surface; ///< Separate runoff.

    /// @brief Check the class mapping.
    /// @details Throws invalid_argument on absent or repeated keys.
    void validate() const;
};

/// @brief Configure an optional directed wet-well lift.
/// @details The host supplies pump gain, power binding and pipe resistance through PipeProfile.
struct RisingMain {
    SewerClasses classes; ///< Project fluid keys.
    Microlitres stop; ///< Stop at or below this opening volume.
    Microlitres start; ///< Start at or above this opening volume.
    double designFlow; ///< Positive litres per second.
    double maximumGain; ///< Maximum permitted pump head in metres.
    bool running = false; ///< Retained level command independent of power.
};

/// @brief Identify one pair of conflicting wall clearances.
/// @details Zero-based span indices follow each link's authored direction.
struct ClearanceConflict {
    Id first; ///< Lower pipe ID.
    Id second; ///< Higher pipe ID.
    size_t firstSpan; ///< Span on first pipe.
    size_t secondSpan; ///< Span on second pipe.
    double gap; ///< Wall-to-wall clearance in metres, negative for overlap.
};

/// @brief Find all inter-pipe wall gaps below a project threshold.
/// @details Examines a sewer-only graph without changing topology. Adjoining spans
/// at a common endpoint are exempt. Invalid topology or dimensions throw invalid_argument.
/// @param graph Foul, combined and surface links with ordered centreline bends.
/// @param classes Project fluid identifiers.
/// @param diameters Positive outside diameters in metres by link ID.
/// @param clearance Minimum wall-to-wall gap in metres, inclusive.
/// @return Conflicts in deterministic link and span order.
std::vector<ClearanceConflict> sewerConflicts(
    const UtilityGraph& graph, const SewerClasses& classes, const std::map<Id, double>& diameters, double clearance);
}
