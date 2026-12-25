#pragma once
#include <orion/Validation.h>

namespace orion {
/// @brief Schedule one batch of writes.
/// @details Volume and weather units follow OperationInput.
struct ReplayEvent {
    uint64_t tick; ///< One-based committed tick.
    OperationInput input; ///< Changes and requests for this tick.
};

/// @brief Specify an offline scenario.
/// @details The project supplies external power identities and optional deterministic forcing.
struct ReplayPlan {
    std::string name; ///< Versioned scenario key.
    uint64_t seed; ///< Input to the forcing generator.
    uint64_t ticks; ///< Required horizon.
    std::vector<ReplayEvent> events                           = { }; ///< Sparse changes.
    std::set<Id> powerSignals                                 = { }; ///< Declared external power inputs.
    std::function<OperationInput(uint64_t, uint64_t)> forcing = { }; ///< Seed and one-based tick to inputs.
};

/// @brief Return only a complete scenario.
/// @details The final operation owns its independent state.
struct ReplayResult {
    std::string name; ///< Scenario key.
    uint64_t seed; ///< Forcing seed.
    WaterOperation final; ///< Final committed session.
};

/// @brief Execute ordered events against an untouched opening.
/// @details Throws on conflicts, invalid inputs or callback failure. Observations before a failure are provisional.
/// @param opening Initial operation at tick zero.
/// @param plan Explicit replay schedule.
/// @param observe Synchronous observer borrowing each committed tick.
/// @return Complete session and replay identity.
ReplayResult replayScenario(const WaterOperation& opening, const ReplayPlan& plan,
    const std::function<void(const WaterOperation&)>& observe = { });

/// @brief Group service IDs by district.
/// @details Each registered service has one independent identity.
using DistrictRegister = std::map<Id, std::string>;
/// @brief Index service measurements by one-based interval.
/// @details Missing entries represent unknowns.
using IntervalSamples = std::map<uint64_t, std::map<Id, SiteSample>>;

/// @brief Preserve all per-interval outcomes.
/// @details Missing observations remain visible beside measured breaches.
struct DistrictAudit {
    Verdict status = Verdict::Unevaluated; ///< Combined outcome.
    std::map<uint64_t, std::map<std::string, ScenarioReport>> intervals; ///< District reports in interval order.
};

/// @brief Assess the full service register.
/// @details Rejects invalid register, extra measurements and invalid site values.
/// @param sites Required service IDs and districts.
/// @param count Required consecutive intervals from one.
/// @param samples Observations by interval and service.
/// @param limits Inclusive district limits in metres and microlitres.
/// @return Joint assessment with all measurements.
DistrictAudit auditDistricts(
    const DistrictRegister& sites, uint64_t count, const IntervalSamples& samples, const ScenarioLimits& limits);

/// @brief Describe stock and external flows.
/// @details Whole microlitres include stored water and pending queues.
struct ClassAccount {
    Microlitres opening; ///< Initial stock.
    Microlitres credits; ///< External additions.
    Microlitres debits; ///< External removals.
    Microlitres closing; ///< Final stock.
    /// @brief Compare all volumes.
    /// @details Exact integer comparison.
    /// @param other Restarted observation.
    /// @return True for equal accounts.
    bool operator==(const ClassAccount& other) const
    {
        return (opening == other.opening) && (credits == other.credits) && (debits == other.debits)
            && (closing == other.closing);
    }
};
/// @brief Record an internal class change.
/// @details Both postings derive from a single event.
struct ClassTransfer {
    Id id; ///< Unique per tick.
    std::string from; ///< Debited fluid.
    std::string to; ///< Credited fluid.
    Microlitres volume; ///< Nonnegative conversion.
    /// @brief Compare conversion evidence.
    /// @details Includes the transfer ID.
    /// @param other Restarted transfer.
    /// @return Exact match.
    bool operator==(const ClassTransfer& other) const
    {
        return (id == other.id) && (from == other.from) && (to == other.to) && (volume == other.volume);
    }
};
/// @brief Reconcile independent inventories.
/// @details Callers provide deterministic transfer order on replay.
struct BalanceTick {
    std::map<std::string, ClassAccount> classes; ///< All fluids including idle classes.
    std::vector<ClassTransfer> transfers; ///< Internal changes.
    ClassAccount total; ///< Independently observed regional totals.
    /// @brief Compare all inventory evidence.
    /// @details Includes ordered transfer identities.
    /// @param other Restarted record.
    /// @return Exact match.
    bool operator==(const BalanceTick& other) const
    {
        return (classes == other.classes) && (transfers == other.transfers) && (total == other.total);
    }
};
/// @brief Validate class and combined balances.
/// @details Rejects negative quantities, duplicate IDs and unrepresentable sums.
/// @param tick Observed stocks and postings.
/// @return True only for exact conservation.
bool balancedTick(const BalanceTick& tick);

/// @brief Retain the first unsuccessful observation.
/// @details A missing observation is unevaluated.
struct EnduranceReport {
    Verdict status; ///< Outcome over the requested horizon.
    uint64_t firstIssue; ///< One-based tick or zero on success.
};
/// @brief Stream independent continuous and restarted records.
/// @details Throws on invalid duration or callback errors. Uses bounded history.
/// @param period Ticks per complete period.
/// @param periods Number of periods, at least two.
/// @param read One-based tick and restart flag to observation, empty for missing data.
/// @return First detected discrepancy or complete pass.
EnduranceReport auditEndurance(
    uint64_t period, uint64_t periods, const std::function<std::optional<BalanceTick>(uint64_t, bool)>& read);

/// @brief Label a repeatable workload.
/// @details Renderer identifies headless, software or the actual hardware configuration.
struct TrialSpec {
    std::string version; ///< Versioned workload key.
    std::string build; ///< Build identity.
    std::string machine; ///< Hardware identity.
    std::string renderer; ///< Rendering configuration.
    size_t nodes; ///< Graph nodes.
    size_t links; ///< Graph links.
    size_t warmup; ///< Untimed ticks.
    size_t samples; ///< Required measured ticks.
    /// @brief Compare complete workload metadata.
    /// @details Includes warm-up and measured counts.
    /// @param other Observed workload.
    /// @return Exact match.
    bool operator==(const TrialSpec& other) const
    {
        return (version == other.version) && (build == other.build) && (machine == other.machine)
            && (renderer == other.renderer) && (nodes == other.nodes) && (links == other.links)
            && (warmup == other.warmup) && (samples == other.samples);
    }
};
/// @brief Store one isolated measurement series.
/// @details No timing samples are discarded.
struct RegionalTrial {
    TrialSpec spec; ///< Execution metadata.
    int process; ///< Linux child PID.
    std::optional<uint64_t> generationNs; ///< Generation nanoseconds.
    std::optional<uint64_t> loadingNs; ///< Loading nanoseconds.
    uint64_t peakBytes; ///< Peak resident bytes.
    std::vector<uint64_t> steps; ///< Coupled tick nanoseconds after warm-up.
};
/// @brief Measure a fresh Linux child from a single-threaded offline harness.
/// @details Call before creating threads or graphics contexts. Throws on incomplete child output or failure.
/// @param spec Required workload metadata.
/// @param generate Build project inputs in the child.
/// @param load Load the generated candidate in the child.
/// @param step Execute one coupled tick.
/// @return Child timings and memory.
RegionalTrial measureTrial(const TrialSpec& spec, const std::function<void()>& generate,
    const std::function<void()>& load, const std::function<void()>& step);

/// @brief Keep raw series and derived percentiles.
/// @details Incomparable evidence has no accepted timing report.
struct TrialAudit {
    Verdict status = Verdict::Unevaluated; ///< Joint result.
    std::vector<RegionalTrial> raw; ///< All supplied evidence.
    std::vector<PerformanceReport> reports; ///< Valid per-process statistics.
};
/// @brief Compare complete trials with inclusive budgets.
/// @details Rejects empty targets and withholds results on incompatible samples.
/// @param expected Required workload.
/// @param count Exact independent process count.
/// @param trials Collected trial evidence.
/// @param limits Generation and latency nanoseconds and memory bytes.
/// @return Assessment and owned evidence.
TrialAudit assessTrials(
    const TrialSpec& expected, size_t count, std::vector<RegionalTrial> trials, const PerformanceLimits& limits);

/// @brief Pin a release context.
/// @details Candidate and source manifest identities are SHA-256 digests.
struct AcceptanceIdentity {
    std::string policy; ///< Versioned policy key.
    std::string candidate; ///< Exact candidate digest.
    std::string sources; ///< Exact source manifest digest.
    /// @brief Compare release contexts.
    /// @details Including the policy revision.
    /// @param other Supplied context.
    /// @return Exact match.
    bool operator==(const AcceptanceIdentity& other) const
    {
        return (policy == other.policy) && (candidate == other.candidate) && (sources == other.sources);
    }
};
/// @brief Separate workload and scenario evidence.
/// @details A release requires both categories.
enum class ReportKind {
    Scenario, ///< Scenario or service result.
    Benchmark ///< Isolated workload result.
};
/// @brief Name an evidence requirement.
/// @details Keys are unique within each report kind.
using ReportKey = std::pair<ReportKind, std::string>;
/// @brief Retain exact report content.
/// @details The project owns the reproducible report format.
struct AcceptanceEvidence {
    AcceptanceIdentity identity; ///< Observed context.
    Verdict status; ///< Observed assessment.
    std::string bytes; ///< Full project report.
};
/// @brief Index observed reports.
/// @details Optional reports are retained.
using EvidenceSet = std::map<ReportKey, AcceptanceEvidence>;
/// @brief Require trusted report digests.
/// @details The project supplies pins independently of submitted evidence.
using ReportPins = std::map<ReportKey, std::string>;
/// @brief Bind exact content to its purpose.
/// @details Length framing preserves binary data.
/// @param key Report kind and name.
/// @param report Observed context, outcome and bytes.
/// @return SHA-256 of the versioned record.
std::string reportDigest(const ReportKey& key, const AcceptanceEvidence& report);
/// @brief Preserve the complete acceptance decision.
/// @details Reviewers can reproduce decisions with the same pins.
struct AcceptanceRecord {
    AcceptanceIdentity identity; ///< Required context.
    ReportPins mandatory; ///< Expected reports.
    EvidenceSet evidence; ///< Submitted evidence including optional rows.
    std::set<ReportKey> failed; ///< Matching measured breaches.
    std::set<ReportKey> unevaluated; ///< Missing, stale or incomplete checks.
    Verdict status; ///< Only Pass authorizes release.
};
/// @brief Decide eligibility against independent pins.
/// @details Throws for an invalid mandatory register or context.
/// @param identity Required version and digests.
/// @param mandatory Exact scenario and workload pins.
/// @param evidence Reports for review.
/// @return Combined verdict and original evidence.
AcceptanceRecord decideAcceptance(
    const AcceptanceIdentity& identity, const ReportPins& mandatory, EvidenceSet evidence);
}
