#pragma once
#include <orion/Acceptance.h>
#include <orion/Continuity.h>

namespace orion {
/// @brief Name the actual intervention.
/// @details Each case modifies only the selected target and interval.
enum class IncidentKind {
    Normal, ///< Unchanged reference.
    Peak, ///< Increased demand in microlitres.
    Drought, ///< Remove an import.
    Storm, ///< Rain depth in nanometres.
    Valve, ///< Close a pipe.
    Leak, ///< Pipe leakage in litres per second.
    Pump, ///< Disable a powered booster.
    Station, ///< Regional pumping outage.
    Lift ///< Suspend a powered collector lift.
};
/// @brief Configure a bounded replay from an installed opening.
/// @details All bounds are inclusive one-based ticks. Controls must stay unchanged.
struct IncidentStudy {
    std::string openingDigest; ///< Exact installation.
    IncidentKind kind; ///< Intervention.
    Id target; ///< Site, feed, tile, pipe or station.
    uint64_t first; ///< Start tick.
    uint64_t last; ///< Last challenged tick.
    uint64_t recoverBy; ///< Inclusive recovery deadline.
    std::set<Id> affected; ///< Services checked for recovery.
    std::set<Id> controls; ///< Independent unaffected services.
    std::vector<ContinuousInput> inputs; ///< Consecutive baseline forcing.
    double magnitude = 0; ///< Value for peak, storm or leakage.
};
/// @brief Index all service readings by tick.
/// @details Each interval uses actual hydraulic grants.
using IncidentSamples = std::map<uint64_t, std::map<Id, DistributionReading>>;
/// @brief Inspect baseline and repeated challenged behaviour.
/// @details Unknown targets and incomplete measurements remain unevaluated.
struct IncidentTrace {
    Verdict status = Verdict::Unevaluated; ///< Combined outcome.
    IncidentSamples reference; ///< Undisturbed observations.
    std::map<uint64_t, std::map<Id, Microlitres>>
        intake; ///< Treatment receipts by tick and feed after any transfer delay.
    IncidentSamples samples; ///< Challenged observations.
    std::optional<uint64_t> recoveredAt; ///< Start of sustained recovery.
};
/// @brief Exercise a real installed control with two independent runs.
/// @details Recovery requires restored reachability and delivery relative to baseline.
/// Station outages also require matching wells, pipeline batches and treatment stocks.
/// @param store Verified opening.
/// @param study Incident and control schedule.
/// @return Interval evidence and verdict.
IncidentTrace replayIncident(const ContinuousStore& store, const IncidentStudy& study);

/// @brief Identify one measured hydraulic interval.
/// @details All samples use the study variable and units. Aliases do not define independence.
struct CalibrationSample {
    std::string key; ///< Prediction lookup.
    std::string provider; ///< Canonical source.
    std::string site; ///< Canonical station.
    uint64_t first; ///< Inclusive start.
    uint64_t end; ///< Exclusive end.
    std::optional<double> measured; ///< Missing observation remains unknown.
    bool holdout; ///< Independent validation.
};
/// @brief Supply one bounded parameter trial.
/// @details Predictions are simulated, including the baseline.
struct CalibrationTrial {
    double setting; ///< Parameter value.
    std::map<std::string, double> predictions; ///< By sample key.
};
/// @brief Pin a single-variable mean absolute error study.
/// @details Supply actual head, pressure or flow data only. Distinct inputs share one unit.
struct CalibrationStudy {
    std::string revision; ///< Profile and objective revision.
    std::string parameter; ///< Parameter name.
    std::string units; ///< Parameter units.
    std::string variable; ///< Hydraulic variable.
    std::string observationUnits; ///< Measurement and residual units.
    double lower; ///< Inclusive bound.
    double upper; ///< Inclusive bound.
    std::string baseline; ///< Original trial key.
    double tolerance; ///< Maximum validation mean absolute error.
    std::vector<CalibrationSample> samples; ///< Immutable observations.
    std::map<std::string, CalibrationTrial> candidates; ///< Baseline and alternatives.
};
/// @brief Preserve signed residuals and partitioned scores.
/// @details Missing partitions have no score.
struct CalibrationScore {
    std::map<std::string, double> residuals; ///< Prediction less observation.
    std::optional<double> fitting; ///< Fitting mean absolute error.
    std::optional<double> validation; ///< Validation mean absolute error.
};
/// @brief Retain a detached calibration decision.
/// @details A sensitivity comparison alone cannot pass validation.
struct CalibrationReport {
    CalibrationStudy study; ///< Unmodified request.
    std::map<std::string, CalibrationScore> scores; ///< All trials.
    std::set<std::string> missing; ///< Absent observation keys.
    std::optional<std::string> selected; ///< Best fit before validation.
    Verdict status = Verdict::Unevaluated; ///< Independent check.
};
/// @brief Compare fixed candidate predictions without fitting the holdout.
/// @details Rejects invalid intervals, aliases crossing partitions and unbounded inputs.
/// @param study Pinned data and parameter settings.
/// @return Residuals and independent validation outcome.
CalibrationReport calibrate(const CalibrationStudy& study);

/// @brief Capture the rolling evidence required for a paired dispatch audit.
/// @details Volumes use microlitres. Fractions retain the subsystem's integer units.
struct DispatchPoint {
    TransferQueue transit; ///< Batch deadlines and quantities.
    std::map<Id, Microlitres> imports; ///< Known external observations.
    std::map<Id, Microlitres> grants; ///< Pump discharges.
    std::map<Id, std::optional<bool>> calls; ///< Level latches.
    std::string openingDigest; ///< Candidate identity.
    uint64_t tick      = 0; ///< Absolute committed tick.
    BalanceTick ledger = { }; ///< Class and regional accounts.
    std::map<Id, Microlitres> stocks; ///< Every named physical store.
    std::map<Id, Microlitres> queued; ///< New service returns.
    std::map<Id, Microlitres> held; ///< Unplaced arrivals.
    std::vector<uint64_t> fractions; ///< Service, conversion and rainfall carries in stable order.
    std::vector<Microlitres> surface; ///< Retained and mobile volumes per cell.
    StormLedger storm; ///< Cumulative weather counters.
    std::map<Id, Microlitres> budgets; ///< Remaining supply budgets.
    std::map<Id, Microlitres> quotas; ///< Remaining release allowances.
};
/// @brief Reconcile an actual full-dispatch step.
/// @details Requires the previous point except at tick one. Invalid sequences throw.
/// @param run Committed execution.
/// @param prior Previous sample or null at opening.
/// @return Detached audit point.
DispatchPoint dispatchPoint(const ContinuousPlay& run, const DispatchPoint* prior);
/// @brief Compare paired inventories including carries.
/// @details Class and regional balances must both close.
/// @param first Primary execution.
/// @param second Independent execution.
/// @return True on complete agreement.
bool matchesDispatch(const DispatchPoint& first, const DispatchPoint& second);
/// @brief Check the minimum commissioning duration.
/// @details Two 86400-second days at 60 Hz.
/// @param ticks Successful paired ticks.
/// @return Whether the duration suffices.
bool fullHorizon(uint64_t ticks);
/// @brief Stream one forcing interval per independent replay.
/// @details Null marks missing input. Arguments are tick and second-run flag.
using DispatchForcing = std::function<std::optional<ContinuousInput>(uint64_t, bool)>;
/// @brief Preserve the first discrepancy and last matched opening.
/// @details A reduced study is never sufficient for a pass.
struct DispatchAudit {
    Verdict status = Verdict::Unevaluated; ///< Endurance outcome.
    std::string openingDigest; ///< Installed manifest identity.
    uint64_t ticks      = 0; ///< Completed matching pairs.
    uint64_t firstIssue = 0; ///< One-based discrepancy or missing interval.
    std::optional<DispatchPoint> last; ///< Last reconciled closing.
};
/// @brief Check two simultaneous fresh sessions without retaining a time series.
/// @details Missing inputs remain unevaluated. Invalid dispatch or divergence fails.
/// @param store Verified installation.
/// @param ticks Requested duration.
/// @param forcing Independent per-run forcing.
/// @return First issue and last matching evidence.
DispatchAudit auditContinuous(const ContinuousStore& store, uint64_t ticks, const DispatchForcing& forcing);

/// @brief Pin two distinct installed workloads.
/// @details Trial versions are exact manifest digests. Budgets apply separately to each child.
struct WorkloadPolicy {
    TrialSpec candidate; ///< Integrated candidate.
    TrialSpec stress; ///< Independent stress case.
    size_t processes; ///< At least two per series.
    PerformanceLimits limits; ///< Generation, memory and step ceilings.
    uint64_t loadingNs; ///< Inclusive loading ceiling.
};
/// @brief Preserve workload evidence for both populations.
/// @details A common process invalidates independence.
struct WorkloadPair {
    TrialAudit candidate; ///< Raw integrated trials.
    TrialAudit stress; ///< Raw stress trials.
    Verdict status = Verdict::Unevaluated; ///< Joint qualification.
};
/// @brief Time generation, verified loading and full 60 Hz dispatch in a child.
/// @details Invoke from a single-threaded parent. Child failures throw runtime_error.
/// @param spec Pinned digest, environment and dimensions.
/// @param generate Project reconstruction in the child.
/// @param load Install the generated opening.
/// @param forcing Tick-indexed controls including warm-ups.
/// @return Raw measurements and process identity.
RegionalTrial measureContinuous(const TrialSpec& spec, const std::function<void()>& generate,
    const std::function<ContinuousStore()>& load, const std::function<ContinuousInput(uint64_t)>& forcing);
/// @brief Evaluate both series against one pinned environment.
/// @details Missing, proxy and malformed populations cannot qualify.
/// @param policy Expected identities and ceilings.
/// @param candidate Candidate measurements.
/// @param stress Independent control measurements.
/// @return Joint result with original series.
WorkloadPair qualifyWorkloads(
    const WorkloadPolicy& policy, std::vector<RegionalTrial> candidate, std::vector<RegionalTrial> stress);

/// @brief Pin the commissioning register and required report identities.
/// @details All three identity fields must be lowercase SHA-256 digests.
struct CommissionPolicy {
    AcceptanceIdentity identity; ///< Policy, installed manifest and sources.
    DistrictRegister services; ///< Expected service-to-district mapping.
    ReportPins mandatory; ///< Independently approved report digests.
};
/// @brief Retain commissioning evidence without publishing an installation.
/// @details Optional reports and residual risks remain visible independently of acceptance.
struct CommissionReview {
    Verdict status; ///< Combined decision.
    AcceptanceRecord record; ///< Verified report dispositions and raw inputs.
    std::set<ReportKey> optional; ///< Non-mandatory evidence.
    std::set<std::string> risks; ///< Declared residual risks.
    DistrictRegister required; ///< Expected register.
    DistrictRegister reported; ///< Submitted inventory.
    bool complete; ///< Exact agreement with the installed opening and register.
};
/// @brief Require full service accounting and verified mandatory reports.
/// @details Malformed policies throw. Known failures outrank missing inputs.
/// @param store Installation under review.
/// @param policy Required identities and evidence.
/// @param reported Complete service inventory.
/// @param evidence Mandatory and optional submissions.
/// @param risks Explicit residual uncertainties.
/// @return Detached decision with no operational side effects.
CommissionReview commission(const ContinuousStore& store, const CommissionPolicy& policy, DistrictRegister reported,
    EvidenceSet evidence, std::set<std::string> risks);
}
