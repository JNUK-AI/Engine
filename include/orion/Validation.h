#pragma once
#include <orion/Generation.h>
#include <orion/Operation.h>

namespace orion {
/// @brief Select free junctions and numerical limits.
/// @details All other nodes are prescribed boundaries. Changes are per 60 Hz step.
struct BalanceProfile {
    std::map<Id, Microlitres> changes; ///< Signed closing less opening targets.
    double volumeTolerance = 1; ///< Absolute junction tolerance in microlitres.
    double headTolerance   = 0.0001; ///< Absolute link tolerance in metres.
    unsigned iterations    = 200; ///< Maximum trial dispatches.
};

/// @brief Describe the result of an optional solve.
/// @details Only convergence publishes a tick.
enum class SolveStatus {
    Converged, ///< All residuals met their limits.
    Invalid, ///< Invalid profile, commands or identity.
    Singular, ///< Free component without an operating path to a boundary.
    Numerical, ///< Unrepresentable arithmetic.
    Exhausted, ///< Residuals still exceed tolerance at the trial limit or with unchanged heads.
};

/// @brief Return detached diagnostics for the last attempted solution.
/// @details Residuals are present when dispatch produced a candidate.
struct BalanceReport {
    SolveStatus status = SolveStatus::Invalid; ///< Commit outcome.
    unsigned trials    = 0; ///< Number of attempted dispatches.
    std::map<Id, long double> volume; ///< Signed excess over target in microlitres.
    std::map<Id, long double> head; ///< Signed rate mismatch times resistance in metres.
    std::set<Id> nodes; ///< Invalid, unanchored or out-of-tolerance junctions.
    std::set<Id> links; ///< Links outside tolerance.
};

/// @brief Solve and conditionally advance a hydraulic session.
/// @details Trials start at the same opening stock. Failure preserves the session.
/// @param network Session to advance once on convergence.
/// @param profile Storage targets and residual limits.
/// @param commands One tick of controls with optional starting head estimates.
/// @return Outcome and latest residuals.
BalanceReport balanceStep(
    HydraulicNetwork& network, const BalanceProfile& profile, const HydraulicCommands& commands = { });

/// @brief Solve a scheduled operating tick.
/// @details Trials include remapping, effective rain and accounting. Legacy `R08`
/// snapshots are external to this overload.
/// @param operation Session committed only on convergence.
/// @param profile Storage targets and residual limits.
/// @param input Current controls and persistent field weather.
/// @return Outcome and latest residuals.
BalanceReport balanceStep(WaterOperation& operation, const BalanceProfile& profile, const OperationInput& input = { });

/// @brief Classify evidence against inclusive limits.
/// @details A known breach takes precedence over incomplete data.
enum class Verdict {
    Pass, ///< Complete and within limits.
    Fail, ///< At least one measured breach.
    Unevaluated, ///< Insufficient evidence.
};

/// @brief Describe one site in a scenario.
/// @details Missing values are independent of measured zeros.
struct SiteSample {
    std::optional<bool> covered; ///< Assigned to service.
    std::optional<bool> reachable; ///< Accessible over the operating network.
    std::optional<Microlitres> requested; ///< Demand.
    std::optional<Microlitres> served; ///< Delivery within demand.
    std::optional<Microlitres> excess; ///< Nonnegative capacity excess.
    std::optional<double> pressure; ///< Pressure head in metres.
    std::optional<Microlitres> residual; ///< Signed conservation error.
};

/// @brief Configure scenario acceptance.
/// @details Coverage and unreachable count apply across the scenario. Other limits apply per site.
struct ScenarioLimits {
    std::optional<double> coverage; ///< Minimum fraction covered.
    std::optional<size_t> unreachable; ///< Maximum unreachable count across the scenario.
    std::optional<Microlitres> excess; ///< Maximum overload.
    std::optional<Microlitres> unserved; ///< Maximum shortfall.
    std::optional<double> minimum; ///< Minimum pressure in metres.
    std::optional<double> maximum; ///< Maximum pressure in metres.
    std::optional<Microlitres> residual; ///< Maximum absolute error.
};

/// @brief Preserve the identities and evidence behind a decision.
/// @details Sums cover measured sites only. Missing checks remain listed.
struct ScenarioReport {
    std::string name; ///< Scenario identifier.
    Verdict status = Verdict::Unevaluated; ///< Joint assessment.
    std::map<Id, SiteSample> samples; ///< Original measurements.
    std::optional<double> coverage; ///< Covered fraction when all assignments are known.
    std::set<Id> unreachable; ///< Known disconnected sites.
    std::set<Id> overloaded; ///< Sites with positive excess.
    Microlitres unserved = 0; ///< Total measured shortfall.
    std::optional<double> low; ///< Lowest pressure head in metres.
    std::optional<double> high; ///< Highest pressure head in metres.
    std::map<Id, std::set<std::string>> failed; ///< Violated limits by site.
    std::map<Id, std::set<std::string>> missing; ///< Unmeasured checks by site.
};

/// @brief Assess scenario evidence independently of dispatch.
/// @details Invalid inputs throw invalid_argument. Total overflow throws overflow_error.
/// @param name Stable scenario label.
/// @param sites Declared population, including unmeasured rows.
/// @param limits Explicit inclusive thresholds.
/// @return Measurements and attributed findings.
ScenarioReport assessScenario(std::string name, const std::map<Id, SiteSample>& sites, const ScenarioLimits& limits);

/// @brief Identify a reproducible performance run.
/// @details Version and machine must be nonempty.
struct Workload {
    std::string version; ///< Versioned workload key.
    std::string hardware; ///< Machine description.
    size_t warmup  = 0; ///< Untimed steps.
    size_t samples = 0; ///< Timed steps.
};

/// @brief Retain raw measurements.
/// @details Peak memory covers the process lifetime.
struct Measurements {
    Workload work; ///< Workload provenance.
    std::optional<std::uint64_t> generationNs; ///< Elapsed generation nanoseconds.
    std::optional<std::uint64_t> peakBytes; ///< Peak resident bytes.
    std::vector<std::uint64_t> steps; ///< Per-step nanoseconds after warm-up.
};

/// @brief Set three independent ceilings.
/// @details Missing thresholds cannot establish a pass.
struct PerformanceLimits {
    std::optional<std::uint64_t> generationNs; ///< Generation ceiling in nanoseconds.
    std::optional<std::uint64_t> peakBytes; ///< Peak resident byte ceiling.
    std::optional<std::uint64_t> p95; ///< Step latency ceiling in nanoseconds.
};

/// @brief Record nearest-rank step costs.
/// @details Incomplete series have no published percentiles.
struct PerformanceReport {
    Verdict status = Verdict::Unevaluated; ///< Joint assessment.
    std::optional<std::uint64_t> median; ///< Median nanoseconds.
    std::optional<std::uint64_t> p95; ///< 95th percentile nanoseconds.
    std::optional<std::uint64_t> maximum; ///< Maximum nanoseconds.
    std::map<std::string, Verdict> checks; ///< Per-metric outcomes.
};

/// @brief Execute generation, warm-up and fixed steps.
/// @details Callback effects persist and exceptions propagate. Invalid metadata
/// or empty callbacks throw invalid_argument.
/// @param work Version and counts.
/// @param generate Invoked once.
/// @param tick Invoked per step.
/// @param enabled Collect timing and resident memory when true.
/// @return Raw measurements or empty metrics when disabled.
Measurements measureWorkload(const Workload& work, const std::function<void()>& generate,
    const std::function<void()>& tick, bool enabled = true);

/// @brief Compare a recorded run with its budget.
/// @details Leaves raw sample order unchanged. Invalid metadata throws invalid_argument.
/// @param data Measured workload.
/// @param limits Inclusive maxima.
/// @return Distribution and outcomes.
PerformanceReport assessPerformance(const Measurements& data, const PerformanceLimits& limits);

/// @brief Bind a pick to a semantic feature.
/// @details Disconnected observations need no network node.
struct FeaturePick {
    std::string asset; ///< Stable asset key.
    std::string service; ///< Service key.
};

/// @brief Restrict one attribute by independent categories.
/// @details Empty sets allow all. A null basis selects unknowns.
struct EvidenceFilter {
    std::set<std::string> services; ///< Permitted service keys.
    std::set<std::optional<EvidenceClass>> classes; ///< Selected bases including unknown.
};

/// @brief Couple completed diagnostics to their producing run.
/// @details The host provides a unique session key and retains the latest snapshot.
struct InspectionFrame {
    GenerationSnapshot run; ///< Generation identity.
    std::string session; ///< Play identity.
    HydraulicSnapshot snapshot; ///< Immutable completed tick.
};

/// @brief Describe a simulation measurement separately from evidence.
/// @details Link values are signed delivered litres and port values are pressure metres.
struct SimulatedValue {
    double value; ///< Signed measurement.
    std::string units; ///< Explicit units.
};

/// @brief Retain a selected field and its provenance.
/// @details The run owns the original parent records and manifest.
struct EvidenceTrace {
    GenerationSnapshot run; ///< Immutable source run.
    FieldKey key; ///< Semantic asset and selected attribute.
    std::string service; ///< Service filter key.
    AttributeEvidence field; ///< Unknown for absent or disputed values.
    std::set<FieldKey> parents; ///< Transitive dependencies.
    std::vector<SourceObservation> observations; ///< Direct and ancestral observations.
    bool review = false; ///< Field or ancestor needs review.
    InspectionFrame frame; ///< Reading origin if bound.
    std::optional<SimulatedValue> reading; ///< Simulation output only.
    /// @brief Compare a retained reading with the active snapshot.
    /// @details A replacement run, step or session makes the reading historical.
    /// @param active Latest active frame.
    /// @return True only for this exact completed snapshot and session.
    bool current(const InspectionFrame& active) const;
};

/// @brief Resolve a read-only field selection by stable pick ID.
/// @details Reject empty identities or unknown assets with invalid_argument.
/// A missing attribute on a known feature remains selectable as unknown.
/// @param run Validated generation snapshot.
/// @param picks Project pick bindings.
/// @param field Selected attribute.
/// @param filter Service and evidence restrictions.
/// @param frame Optional simulation data for this run.
/// @return Detached trace records keyed by original pick ID.
std::map<Id, EvidenceTrace> selectEvidence(GenerationSnapshot run, const std::map<Id, FeaturePick>& picks,
    const std::string& field, const EvidenceFilter& filter = { }, const InspectionFrame& frame = { });
}
