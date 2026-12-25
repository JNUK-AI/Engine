#include <algorithm>
#include <chrono>
#include <cmath>
#include <orion/Validation.h>
#include <stdexcept>
#include <sys/resource.h>

namespace orion {
/// @brief Iterate junction heads using incident conductance.
/// @details Each trial uses the actual hydraulic allocator from unchanged opening stock.
struct BalanceSolver {

    /// @brief Measure volume errors.
    /// @details Seed fixed boundaries and record volume residuals at adjustable junctions.
    /// @param trial Candidate under evaluation.
    /// @param opening Input opening.
    /// @param profile Input profile.
    /// @param report Observations collected during this operation.
    /// @param anchored Updated anchored.
    static void measureVolumeErrors(const HydraulicNetwork& trial, const HydraulicNetwork& opening,
        const BalanceProfile& profile, BalanceReport& report, std::set<Id>& anchored)
    {
        for (const auto& [id, node] : trial.m_heads) {
            if (!profile.changes.contains(id)) {
                anchored.insert(id);

            } else {
                long double error
                    = static_cast<long double>(trial.stock(id)) - opening.stock(id) - profile.changes.at(id);
                report.volume[id] = error;
                if (std::abs(error) > profile.volumeTolerance)
                    report.nodes.insert(id);
            }
        }
    }

    /// @brief Measure head errors.
    /// @details Connect only operating links when accumulating conductance.
    /// @param trial Candidate under evaluation.
    /// @param report Observations collected during this operation.
    /// @param profile Input profile.
    /// @param edges Updated edges.
    /// @param conductance Updated conductance.
    static void measureHeadErrors(const HydraulicNetwork& trial, BalanceReport& report, const BalanceProfile& profile,
        std::map<Id, std::vector<Id>>& edges, std::map<Id, long double>& conductance)
    {
        for (const auto& [id, pipe] : trial.m_pipes) {
            const UtilityLink& link = trial.m_network.link(id);
            const VolumeGrant& flow = trial.last().flow.at(id);
            long double actual      = (static_cast<long double>(flow.accepted) + flow.diverted) * 60 / 1000000;
            long double residual    = (trial.last().rates.at(id) - actual) * pipe.resistance;
            report.head[id]         = residual;
            if (std::abs(residual) > profile.headTolerance)
                report.links.insert(id);
            if (!static_cast<bool>(pipe.rated) || !static_cast<bool>(pipe.opening)
                || (flow.block == UtilityBlock::Disabled) || (flow.block == UtilityBlock::Closed)
                || (flow.block == UtilityBlock::Failed) || (flow.block == UtilityBlock::Power))
                continue;
            edges[link.from].push_back(link.to);
            edges[link.to].push_back(link.from);
            conductance[link.from] += 1.L / pipe.resistance;
            conductance[link.to] += 1.L / pipe.resistance;
        }
    }

    /// @brief Correct heads.
    /// @details Respect the inclusive delivery threshold when adjusting base heads.
    /// @param report Observations collected during this operation.
    /// @param trial Candidate under evaluation.
    /// @param conductance Input conductance.
    /// @param opening Input opening.
    /// @param heads Head profiles indexed by node.
    static void correctHeads(BalanceReport& report, const HydraulicNetwork& trial,
        const std::map<Id, long double>& conductance, const HydraulicNetwork& opening, std::map<Id, double>& heads)
    {
        for (const auto& [id, error] : report.volume) {
            long double next = trial.m_heads.at(id).base + error * 60 / 1000000 / conductance.at(id);
            // Try the inclusive delivery threshold before jumping across a
            // discontinuity in demand. An infeasible target must still fail.
            const HeadProfile& node = trial.m_heads.at(id);
            if (trial.last().delivery.contains(id) && (trial.last().delivery.at(id).requested > 0)) {
                double depth     = node.area ? opening.stock(id) / 1e9 / *node.area : 0;
                double threshold = node.minimum + trial.m_network.node(id).position.y - depth;
                if (((node.base > threshold) && (next < threshold)) || ((node.base < threshold) && (next > threshold)))
                    next = threshold;
            }
            if (!std::isfinite(next) || (std::abs(next) > std::numeric_limits<double>::max())) {
                report.nodes.insert(id);
                report.status = SolveStatus::Numerical;
                return;
            }
            heads[id] = static_cast<double>(next);
        }
    }

    /// @brief Compute signed residuals and check anchor reachability.
    /// @details Ignore disabled paths. A non-operating link carries no correction.
    /// @param opening Original session.
    /// @param trial Candidate after dispatch.
    /// @param profile Junction targets.
    /// @param report Output for this trial.
    /// @param heads Base head guesses adjusted for the next iteration.
    static void evaluate(const HydraulicNetwork& opening, const HydraulicNetwork& trial, const BalanceProfile& profile,
        BalanceReport& report, std::map<Id, double>& heads)
    {
        std::map<Id, long double> conductance;
        std::map<Id, std::vector<Id>> edges;
        std::set<Id> anchored;
        std::vector<Id> frontier;
        measureVolumeErrors(trial, opening, profile, report, anchored);
        frontier.assign(anchored.begin(), anchored.end());
        measureHeadErrors(trial, report, profile, edges, conductance);
        while (!frontier.empty()) {
            Id id = frontier.back();
            frontier.pop_back();
            for (Id other : edges[id])
                if (anchored.insert(other).second)
                    frontier.push_back(other);
        }
        report.status = SolveStatus::Exhausted;
        for (const auto& [id, error] : report.volume) {
            if (!anchored.contains(id)) {
                report.nodes.insert(id);
                report.status = SolveStatus::Singular;
            }
        }
        if (report.status == SolveStatus::Singular)
            return;
        if (report.nodes.empty() && report.links.empty()) {
            report.status = SolveStatus::Converged;
            return;
        }
        correctHeads(report, trial, conductance, opening, heads);
    }

    /// @brief Valid balance limits.
    /// @details Require finite tolerances and at least one adjustable target.
    /// @param profile Input profile.
    /// @return True when iteration can begin.
    static bool validBalanceLimits(const BalanceProfile& profile)
    {
        return !(!static_cast<bool>(profile.iterations) || profile.changes.empty()
            || !std::isfinite(profile.headTolerance) || !std::isfinite(profile.volumeTolerance)
            || (profile.headTolerance < 0) || (profile.volumeTolerance < 0));
    }

    /// @brief Check balance targets.
    /// @details Collect unknown nodes and nonfinite opening guesses.
    /// @param profile Input profile.
    /// @param opening Input opening.
    /// @param report Observations collected during this operation.
    /// @param heads Head profiles indexed by node.
    static void checkBalanceTargets(const BalanceProfile& profile, const HydraulicNetwork& opening,
        BalanceReport& report, const std::map<Id, double>& heads)
    {
        for (const auto& [id, target] : profile.changes)
            if (!opening.m_heads.contains(id))
                report.nodes.insert(id);
        for (const auto& [id, value] : heads)
            if (!std::isfinite(value) || !opening.m_heads.contains(id))
                report.nodes.insert(id);
    }

    /// @brief Record numerical failure.
    /// @details Flag every adjusted node when arithmetic overflows.
    /// @param profile Input profile.
    /// @param report Observations collected during this operation.
    static void recordNumericalFailure(const BalanceProfile& profile, BalanceReport& report)
    {
        report.status = SolveStatus::Numerical;
        for (const auto& [id, target] : profile.changes)
            report.nodes.insert(id);
    }

    /// @brief Advance a copy of either supported session type.
    /// @details Invalid requests and numerical failures leave the source unchanged.
    /// @tparam Session Hydraulic or operating session.
    /// @tparam Input Corresponding tick input.
    /// @param session Original session.
    /// @param profile Required residual bounds.
    /// @param input Opening controls copied for iteration.
    /// @return Detached last trial.
    template <class Session, class Input>
    static BalanceReport solve(Session& session, const BalanceProfile& profile, Input input)
    {
        BalanceReport report;
        if (!validBalanceLimits(profile))
            return report;
        auto network = [](const Session& state) -> const HydraulicNetwork& {
            if constexpr (std::is_same_v<Session, HydraulicNetwork>)
                return state;
            else
                return state.network();
        };
        std::map<Id, double>& heads = [&]() -> std::map<Id, double>& {
            if constexpr (std::is_same_v<Session, HydraulicNetwork>)
                return input.heads;
            else
                return input.commands.heads;
        }();
        checkBalanceTargets(profile, network(session), report, heads);
        if (!report.nodes.empty())
            return report;
        for (unsigned i = 0; i < profile.iterations; ++i) {
            report        = { };
            report.trials = i + 1;
            try {
                Session trial = session;
                trial.step(input);
                evaluate(network(session), network(trial), profile, report, heads);
                if (report.status == SolveStatus::Converged)
                    session = std::move(trial);
                if (report.status != SolveStatus::Exhausted)
                    break;
                // The same opening, controls and effective heads reproduce this exact trial.
                if (std::ranges::all_of(profile.changes, [&](const std::pair<const Id, Microlitres>& entry) {
                        return orion::exactEqual(heads.at(entry.first), network(trial).m_heads.at(entry.first).base);
                    }))
                    break;
            } catch (const std::overflow_error&) {
                recordNumericalFailure(profile, report);
                break;
            } catch (const std::invalid_argument&) {
                break;
            } catch (const std::out_of_range&) {
                break;
            }
        }
        return report;
    }
};

BalanceReport balanceStep(HydraulicNetwork& network, const BalanceProfile& profile, const HydraulicCommands& commands)
{
    return BalanceSolver::solve(network, profile, commands);
}
BalanceReport balanceStep(WaterOperation& operation, const BalanceProfile& profile, const OperationInput& input)
{
    return BalanceSolver::solve(operation, profile, input);
}

namespace {
/// @brief Reject invalid evaluation data.
/// @details Throws invalid_argument before producing an assessment.
/// @param valid Required predicate.
void requireSample(bool valid)
{
    if (!valid)
        throw std::invalid_argument("Invalid validation sample or metadata");
}
}

/// @brief Validate scenario limits.
/// @details Check coverage, delivery and pressure ranges before aggregation.
/// @param name Input name.
/// @param limits Bounds applied during validation.
static void validateScenarioLimits(const std::string& name, const ScenarioLimits& limits)
{
    requireSample(!name.empty() && (limits.coverage.value_or(0) >= 0) && (limits.coverage.value_or(0) <= 1)
        && (limits.excess.value_or(0) >= 0) && (limits.unserved.value_or(0) >= 0) && (limits.residual.value_or(0) >= 0)
        && std::isfinite(limits.minimum.value_or(0)) && std::isfinite(limits.maximum.value_or(0))
        && (!limits.minimum || !limits.maximum || (*limits.minimum <= *limits.maximum)));
}

/// @brief Collect scenario extremes.
/// @details Measure coverage only when every observation is known.
/// @param sites Input sites.
/// @param result Accumulated results for the current operation.
static void collectScenarioExtremes(const std::map<Id, SiteSample>& sites, ScenarioReport& result)
{
    size_t assigned = 0;
    size_t known    = 0;
    for (const auto& [id, row] : sites) {
        requireSample((row.requested.value_or(0) >= 0) && (row.served.value_or(0) >= 0) && (row.excess.value_or(0) >= 0)
            && std::isfinite(row.pressure.value_or(0)));
        if (row.covered) {
            ++known;
            assigned += *row.covered;
        }
        if (row.reachable.has_value() && !*row.reachable)
            result.unreachable.insert(id);
        if (row.excess.value_or(0) > 0)
            result.overloaded.insert(id);
        if (row.pressure) {
            double h    = *row.pressure;
            result.low  = std::min(h, result.low.value_or(h));
            result.high = std::max(h, result.high.value_or(h));
        }
    }
    if (static_cast<bool>(known) && (known == sites.size()))
        result.coverage = static_cast<double>(assigned) / known;
}

/// @brief Assess service coverage.
/// @details Report service, access and capacity independently.
/// @tparam CheckFn Callable for check.
/// @param check Input check.
/// @param row Input row.
/// @param result Accumulated results for the current operation.
/// @param limits Bounds applied during validation.
/// @param id Identity of the item being processed.
template <typename CheckFn>
static void assessServiceCoverage(
    const CheckFn& check, const SiteSample& row, const ScenarioReport& result, const ScenarioLimits& limits, Id id)
{
    check("coverage", row.covered.has_value() && limits.coverage.has_value(),
        !row.covered.value_or(false) && result.coverage.has_value() && (result.coverage < limits.coverage));
    check("reachability", row.reachable.has_value() && limits.unreachable.has_value(),
        result.unreachable.contains(id) && (result.unreachable.size() > limits.unreachable.value_or(0)));
    check("capacity", row.excess.has_value() && limits.excess.has_value(), row.excess > limits.excess);
}

/// @brief Assess unserved demand.
/// @details Accumulate unmet requests with checked volume arithmetic.
/// @param row Input row.
/// @param result Accumulated results for the current operation.
/// @tparam CheckFn Callable for check.
/// @param check Input check.
/// @param limits Bounds applied during validation.
template <typename CheckFn>
static void assessUnservedDemand(
    const SiteSample& row, ScenarioReport& result, const CheckFn& check, const ScenarioLimits& limits)
{
    Microlitres unmet = 0;
    if (row.requested.has_value() && row.served.has_value()) {
        requireSample(*row.requested >= *row.served);
        unmet = *row.requested - *row.served;
        if (unmet > std::numeric_limits<Microlitres>::max() - result.unserved)
            throw std::overflow_error("Scenario shortfall overflow");
        result.unserved += unmet;
    }
    check("shortfall", row.requested.has_value() && row.served.has_value() && limits.unserved.has_value(),
        unmet > limits.unserved.value_or(0));
}

/// @brief Assess pressure limits.
/// @details Keep missing pressure and conservation measurements distinct from failures.
/// @tparam CheckFn Callable for check.
/// @param check Input check.
/// @param row Input row.
/// @param limits Bounds applied during validation.
template <typename CheckFn>
static void assessPressureLimits(const CheckFn& check, const SiteSample& row, const ScenarioLimits& limits)
{
    check("lowPressure", row.pressure.has_value() && limits.minimum.has_value(), row.pressure < limits.minimum);
    check("highPressure", row.pressure.has_value() && limits.maximum.has_value(), row.pressure > limits.maximum);
    check("conservation", row.residual.has_value() && limits.residual.has_value(),
        std::abs(static_cast<long double>(row.residual.value_or(0))) > limits.residual.value_or(0));
}

ScenarioReport assessScenario(std::string name, const std::map<Id, SiteSample>& sites, const ScenarioLimits& limits)
{
    validateScenarioLimits(name, limits);
    ScenarioReport result;
    result.name    = std::move(name);
    result.samples = sites;
    collectScenarioExtremes(sites, result);
    for (const auto& [id, row] : sites) {
        auto check = [&](const char* metric, bool measured, bool violated) {
            if (!measured)
                result.missing[id].insert(metric);
            else if (violated)
                result.failed[id].insert(metric);
        };
        assessServiceCoverage(check, row, result, limits, id);
        assessUnservedDemand(row, result, check, limits);
        assessPressureLimits(check, row, limits);
    }
    if (!result.failed.empty()) {
        result.status = Verdict::Fail;
    } else if (!sites.empty() && result.missing.empty()) {
        result.status = Verdict::Pass;
    } else {
        // Incomplete or empty evaluations stay pending.
    }
    return result;
}

Measurements measureWorkload(
    const Workload& work, const std::function<void()>& generate, const std::function<void()>& tick, bool enabled)
{
    requireSample(!work.version.empty() && !work.hardware.empty() && (generate != nullptr) && (tick != nullptr));
    Measurements data { work, { }, { }, { } };
    auto timed = [](const std::function<void()>& action) {
        std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
        action();
        return std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - start).count();
    };
    if (enabled)
        data.generationNs = timed(generate);
    else
        generate();
    for (size_t i = 0; i < work.warmup; ++i)
        tick();
    if (enabled)
        data.steps.reserve(work.samples);
    for (size_t i = 0; i < work.samples; ++i) {
        if (enabled)
            data.steps.push_back(static_cast<unsigned long>(timed(tick)));
        else
            tick();
    }
    rusage usage { };
    if (enabled && !static_cast<bool>(getrusage(RUSAGE_SELF, &usage)) && (usage.ru_maxrss > 0))
        data.peakBytes = static_cast<std::uint64_t>(usage.ru_maxrss) * 1024;
    return data;
}

PerformanceReport assessPerformance(const Measurements& data, const PerformanceLimits& limits)
{
    requireSample(!data.work.version.empty() && !data.work.hardware.empty());
    PerformanceReport result;
    if (static_cast<bool>(data.work.samples) && (data.steps.size() == data.work.samples)) {
        std::vector<std::uint64_t> sorted = data.steps;
        std::ranges::sort(sorted);
        size_t n       = sorted.size();
        result.median  = sorted[(n - 1) / 2];
        result.p95     = sorted[n - 1 - n / 20];
        result.maximum = sorted.back();
    }
    result.status = Verdict::Pass;
    auto check    = [&](const char* key, std::optional<std::uint64_t> measured, std::optional<std::uint64_t> limit) {
        Verdict status     = !measured || !limit ? Verdict::Unevaluated
            : *measured > *limit                 ? Verdict::Fail
                                                 : Verdict::Pass;
        result.checks[key] = status;
        if ((status == Verdict::Fail) || (result.status == Verdict::Pass))
            result.status = status;
    };
    check("generation", data.generationNs, limits.generationNs);
    check("memory", data.peakBytes, limits.peakBytes);
    check("latency", result.p95, limits.p95);
    return result;
}

bool EvidenceTrace::current(const InspectionFrame& active) const
{
    return reading.has_value() && (frame.run == active.run) && (frame.session == active.session)
        && (frame.snapshot == active.snapshot);
}

/// @brief Trace sources.
/// @details Include review status and observations for every ancestor.
/// @param trace Updated trace.
/// @param run Input run.
static void traceSources(EvidenceTrace& trace, const GenerationSnapshot& run)
{
    trace.review = run->review.contains(trace.key);
    for (const FieldKey& key : trace.parents)
        trace.review = trace.review || run->review.contains(key);
    for (const SourceObservation& source : run->plan.observations)
        if ((source.key == trace.key) || trace.parents.contains(source.key))
            trace.observations.push_back(source);
}

/// @brief Attach frame reading.
/// @details Attach a reading only for a matching session and snapshot.
/// @param frame Frame for the current operation.
/// @param run Input run.
/// @param pick Input pick.
/// @param trace Updated trace.
static void attachFrameReading(
    const InspectionFrame& frame, const GenerationSnapshot& run, const FeaturePick& pick, EvidenceTrace& trace)
{
    if ((frame.run == run) && !frame.session.empty() && (frame.snapshot != nullptr)
        && static_cast<bool>(frame.snapshot->step) && run->ids.contains(pick.asset)) {
        Id asset    = run->ids.at(pick.asset);
        trace.frame = frame;
        if (run->plan.pipes.contains(pick.asset) && frame.snapshot->links.contains(asset))
            trace.reading = SimulatedValue { frame.snapshot->links.at(asset).delivered, "L" };
        if (run->plan.ports.contains(pick.asset) && frame.snapshot->nodes.contains(asset))
            trace.reading = SimulatedValue { frame.snapshot->nodes.at(asset).pressure, "m" };
    }
}

std::map<Id, EvidenceTrace> selectEvidence(GenerationSnapshot run, const std::map<Id, FeaturePick>& picks,
    const std::string& field, const EvidenceFilter& filter, const InspectionFrame& frame)
{
    requireSample((run != nullptr) && !field.empty());
    std::map<Id, EvidenceTrace> result;
    for (const auto& [id, pick] : picks) {
        requireSample(!pick.asset.empty() && !pick.service.empty());
        const std::map<FieldKey, AttributeEvidence>& fields = run->plan.fields;
        decltype(fields.begin()) first                      = fields.lower_bound({ pick.asset, { } });
        requireSample(run->ids.contains(pick.asset) || (first != fields.end() && (first->first.asset == pick.asset)));
        if (!filter.services.empty() && !filter.services.contains(pick.service))
            continue;
        EvidenceTrace trace;
        trace.run                      = run;
        trace.service                  = pick.service;
        trace.key                      = { pick.asset, field };
        decltype(fields.begin()) found = fields.find(trace.key);
        if (found != fields.end())
            trace.field = found->second;
        if (!filter.classes.empty() && !filter.classes.contains(trace.field.basis))
            continue;
        if (found != fields.end())
            trace.parents = run->ancestors(trace.key);
        traceSources(trace, run);
        attachFrameReading(frame, run, pick, trace);
        result.emplace(id, std::move(trace));
    }
    return result;
}
}
