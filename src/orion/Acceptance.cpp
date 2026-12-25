#include <algorithm>
#include <array>
#include <cerrno>
#include <chrono>
#include <orion/Acceptance.h>
#include <stdexcept>
#include <sys/wait.h>
#include <unistd.h>

namespace orion {
namespace {
/// @brief Validate offline contract inputs.
/// @details Reject malformed declarations before issuing a result.
/// @param condition Required predicate.
/// @param message Failure detail.
void requireAcceptance(bool condition, const char* message)
{
    if (!condition)
        throw std::invalid_argument(message);
}

/// @brief Merge disjoint writes in a single tick.
/// @details A repeated channel and ID is ambiguous even with identical values.
/// @param target Staged tick.
/// @param source Additional batch.
void mergeInput(OperationInput& target, const OperationInput& source)
{
    auto merge = []<typename Map>(Map& into, const Map& from) {
        for (const auto& [id, value] : from)
            requireAcceptance(into.emplace(id, value).second, "Duplicate scenario write");
    };
    if (source.active) {
        requireAcceptance(!target.active, "Conflicting surface remap");
        target.active = source.active;
    }
    merge(target.depths, source.depths);
    HydraulicCommands& a       = target.commands;
    const HydraulicCommands& b = source.commands;
    merge(a.heads, b.heads);
    merge(a.openings, b.openings);
    merge(a.pumps, b.pumps);
    merge(a.input, b.input);
    merge(a.demand, b.demand);
    merge(a.inputClasses, b.inputClasses);
    merge(a.stages, b.stages);
    merge(a.inlets, b.inlets);
    merge(a.outlets, b.outlets);
    merge(a.releases, b.releases);
    merge(a.conditions, b.conditions);
    merge(a.power, b.power);
    merge(a.sources, b.sources);
    merge(a.boundaries, b.boundaries);
    merge(a.returns, b.returns);
}

/// @brief Combine checks without hiding known failures.
/// @details Fail dominates unknown and unknown dominates pass.
/// @param previous Accumulated outcome.
/// @param next Next observation.
/// @return Joint result.
Verdict combine(Verdict previous, Verdict next)
{
    if ((previous == Verdict::Fail) || (next == Verdict::Fail))
        return Verdict::Fail;
    return (previous == Verdict::Pass) && (next == Verdict::Pass) ? Verdict::Pass : Verdict::Unevaluated;
}

/// @brief Accumulate a nonnegative water amount.
/// @details Does not evaluate overflowing signed arithmetic.
/// @param sum Current whole microlitres.
/// @param amount Additional whole microlitres.
/// @return False for invalid or unrepresentable amounts.
bool accumulateVolume(Microlitres& sum, Microlitres amount)
{
    if ((amount < 0) || (amount > std::numeric_limits<Microlitres>::max() - sum))
        return false;
    sum += amount;
    return true;
}

/// @brief Compare exact inventory identities.
/// @details Internal class changes already posted.
/// @param account Whole microlitres.
/// @return True when both sides fit and agree.
bool reconciles(ClassAccount account)
{
    return accumulateVolume(account.opening, account.credits) && accumulateVolume(account.closing, account.debits)
        && (account.opening == account.closing);
}

/// @brief Check trial metadata before timing.
/// @details Empty link sets are allowed for isolated stores.
/// @param spec Expected graph and sample dimensions.
/// @return True for a named, measurable workload.
bool validTrial(const TrialSpec& spec)
{
    return !spec.version.empty() && !spec.build.empty() && !spec.machine.empty() && !spec.renderer.empty()
        && static_cast<bool>(spec.nodes) && static_cast<bool>(spec.samples);
}

/// @brief Transfer an exact count of native bytes through a private pipe.
/// @details Parent and child share the ABI. Short transfers and interrupts are retried.
/// @param fd Pipe descriptor.
/// @param data Local buffer.
/// @param size Byte count.
/// @param send True for the child writer.
/// @return False on early closure or error.
bool transferTrial(int fd, void* data, size_t size, bool send)
{
    size_t offset = 0;
    while (static_cast<bool>(size)) {
        ssize_t count = send ? write(fd, static_cast<char*>(data) + offset, size)
                             : read(fd, static_cast<char*>(data) + offset, size);
        if ((count < 0) && (errno == EINTR))
            continue;
        if (count <= 0)
            return false;
        offset += static_cast<size_t>(count);
        size -= static_cast<size_t>(count);
    }
    return true;
}

/// @brief Validate canonical digest syntax.
/// @details Generation uses lowercase SHA-256 hex.
/// @param value Candidate digest.
/// @return True for exactly 64 lowercase hexadecimal digits.
bool validDigest(const std::string& value)
{
    return (value.size() == 64) && (value.find_first_not_of("0123456789abcdef") == std::string::npos);
}
}

ReplayResult replayScenario(
    const WaterOperation& opening, const ReplayPlan& plan, const std::function<void(const WaterOperation&)>& observe)
{
    requireAcceptance(!plan.name.empty() && static_cast<bool>(plan.ticks) && (opening.last().ticks == 0),
        "Invalid scenario opening or horizon");
    std::map<uint64_t, OperationInput> inputs;
    for (const ReplayEvent& event : plan.events) {
        requireAcceptance(
            static_cast<bool>(event.tick) && (event.tick <= plan.ticks), "Scenario event outside horizon");
        mergeInput(inputs[event.tick], event.input);
    }
    WaterOperation run = opening;
    for (uint64_t index = 0; index < plan.ticks; ++index) {
        uint64_t tick                  = index + 1;
        OperationInput input           = plan.forcing ? plan.forcing(plan.seed, tick) : OperationInput { };
        decltype(inputs.begin()) found = inputs.find(tick);
        if (found != inputs.end())
            mergeInput(input, found->second);
        for (const auto& [id, state] : input.commands.power)
            requireAcceptance(static_cast<bool>(id) && plan.powerSignals.contains(id), "Unknown power signal");
        try {
            run.step(input);
        } catch (const std::out_of_range&) {
            throw std::invalid_argument("Unknown scenario target");
        }
        requireAcceptance(run.last().ticks == tick, "Incomplete scenario step");
        if (observe)
            observe(run);
    }
    return { plan.name, plan.seed, std::move(run) };
}

/// @brief Check possible coverage.
/// @details Count unknown services as potentially covered before declaring failure.
/// @param rows Input rows.
/// @param limits Bounds applied during validation.
/// @param report Observations collected during this operation.
static void checkPossibleCoverage(
    const std::map<Id, SiteSample>& rows, const ScenarioLimits& limits, ScenarioReport& report)
{
    // Even the best possible assignment of unknown sites may fall short.
    if (!report.coverage && limits.coverage.has_value()) {
        size_t possible = rows.size();
        for (const auto& [id, row] : rows)
            if (row.covered == false)
                --possible;
        if (static_cast<double>(possible) / rows.size() < *limits.coverage) {
            for (const auto& [id, row] : rows)
                if (row.covered == false)
                    report.failed[id].insert("coverage");
            report.status = Verdict::Fail;
        }
    }
}

DistrictAudit auditDistricts(
    const DistrictRegister& sites, uint64_t count, const IntervalSamples& samples, const ScenarioLimits& limits)
{
    requireAcceptance(static_cast<bool>(count) && !sites.empty(), "Missing service register or intervals");
    std::map<std::string, std::map<Id, SiteSample>> empty;
    for (const auto& [id, district] : sites) {
        requireAcceptance(static_cast<bool>(id) && !district.empty(), "Missing service or district identity");
        empty[district][id] = { };
    }
    for (const auto& [interval, rows] : samples)
        requireAcceptance(static_cast<bool>(interval) && (interval <= count), "Unknown interval");
    DistrictAudit result;
    result.status = Verdict::Pass;
    for (uint64_t i = 0; i < count; ++i) {
        decltype(empty) grouped         = empty;
        decltype(samples.begin()) found = samples.find(i + 1);
        if (found != samples.end()) {
            for (const auto& [id, row] : found->second) {
                requireAcceptance(sites.contains(id), "Unknown service");
                grouped.at(sites.at(id)).at(id) = row;
            }
        }
        for (const auto& [district, rows] : grouped) {
            ScenarioReport report = assessScenario(district, rows, limits);
            checkPossibleCoverage(rows, limits, report);
            result.status = combine(result.status, report.status);
            result.intervals[i + 1].emplace(district, std::move(report));
        }
    }
    return result;
}

/// @brief Reconcile transfers.
/// @details Post each class transfer once and check the resulting balances.
/// @param tick Current simulation tick.
/// @return True when every class reconciles.
static bool reconcileTransfers(const BalanceTick& tick)
{
    std::map<std::string, ClassAccount> posted = tick.classes;
    std::set<Id> ids;
    for (const ClassTransfer& transfer : tick.transfers) {
        if (!static_cast<bool>(transfer.id) || !ids.insert(transfer.id).second || (transfer.from == transfer.to)
            || !posted.contains(transfer.from) || !posted.contains(transfer.to))
            return false;
        if (!accumulateVolume(posted.at(transfer.from).debits, transfer.volume)
            || !accumulateVolume(posted.at(transfer.to).credits, transfer.volume))
            return false;
    }
    return std::ranges::all_of(
        posted, [](const std::pair<const std::string, ClassAccount>& entry) { return reconciles(entry.second); });
}

bool balancedTick(const BalanceTick& tick)
{
    if (tick.classes.empty())
        return false;
    ClassAccount total { };
    for (const auto& [name, row] : tick.classes) {
        if (name.empty() || !accumulateVolume(total.opening, row.opening)
            || !accumulateVolume(total.closing, row.closing) || !accumulateVolume(total.credits, row.credits)
            || !accumulateVolume(total.debits, row.debits))
            return false;
    }
    if (total != tick.total || !reconciles(total))
        return false;
    return reconcileTransfers(tick);
}

/// @brief Invalid trial balances.
/// @details Reject a stock mismatch in either replay.
/// @param current Input current.
/// @param restarted Input restarted.
/// @return Whether an available result violates conservation.
static bool invalidTrialBalances(const std::optional<BalanceTick>& current, const std::optional<BalanceTick>& restarted)
{
    return (current.has_value() && !balancedTick(*current)) || (restarted.has_value() && !balancedTick(*restarted));
}

/// @brief Check opening balances.
/// @details Compare opening stocks with the previous closing balances.
/// @param current Input current.
/// @param previous State at the preceding step.
/// @return Whether stock is continuous across ticks.
static bool checkOpeningBalances(const std::optional<BalanceTick>& current, const std::optional<BalanceTick>& previous)
{
    if (previous) {
        if (current->classes.size() != previous->classes.size())
            return false;
        for (const auto& [fluid, row] : current->classes) {
            decltype(previous->classes.begin()) prior = previous->classes.find(fluid);
            if ((prior == previous->classes.end()) || (prior->second.closing != row.opening))
                return false;
        }
    }
    return true;
}

EnduranceReport auditEndurance(
    uint64_t period, uint64_t periods, const std::function<std::optional<BalanceTick>(uint64_t, bool)>& read)
{
    requireAcceptance((read != nullptr) && static_cast<bool>(period) && (periods >= 2)
            && (period <= std::numeric_limits<uint64_t>::max() / periods),
        "Invalid endurance horizon");
    std::optional<BalanceTick> previous;
    for (uint64_t index = 0; index < period * periods; ++index) {
        uint64_t tick                        = index + 1;
        std::optional<BalanceTick> current   = read(tick, false);
        std::optional<BalanceTick> restarted = read(tick, true);
        if (invalidTrialBalances(current, restarted))
            return { Verdict::Fail, tick };
        if (!current || !restarted)
            return { Verdict::Unevaluated, tick };
        if (*current != *restarted)
            return { Verdict::Fail, tick };
        if (!checkOpeningBalances(current, previous))
            return { Verdict::Fail, tick };
        previous = std::move(current);
    }
    return { Verdict::Pass, 0 };
}

/// @brief Await measurement.
/// @details Retry interrupted waits and reject incomplete child output.
/// @param pid Input pid.
/// @param complete Input complete.
static void awaitMeasurement(const pid_t& pid, bool complete)
{
    int status = 0;
    pid_t waited;
    do {
        waited = waitpid(pid, &status, 0);
    } while ((waited < 0) && (errno == EINTR));
    if (!complete || (waited != pid) || !WIFEXITED(status) || (WEXITSTATUS(status) != 0))
        throw std::runtime_error("Incomplete measurement process");
}

/// @brief Run the workload inside the child process and write results to the pipe.
/// @details Always exits via _exit to avoid flushing parent stdio buffers.
/// @param writeFd Write end of the result pipe.
/// @param spec Trial specification.
/// @param generate Generation phase callback.
/// @param load Loading phase callback.
/// @param step Per-tick step callback.
static void runChildTrial(int writeFd, const TrialSpec& spec, const std::function<void()>& generate,
    const std::function<void()>& load, const std::function<void()>& step)
{
    std::array<uint64_t, 3> timings { };
    try {
        auto timed = [](const std::function<void()>& action) {
            std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
            action();
            return std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - start)
                .count();
        };
        Workload work { spec.version, spec.machine, spec.warmup, spec.samples };
        Measurements measurement = measureWorkload(
            work,
            [&] {
                timings[0] = static_cast<uint64_t>(timed(generate));
                timings[1] = static_cast<uint64_t>(timed(load));
            },
            step);
        timings[2] = measurement.peakBytes.value_or(0);
        bool ok    = transferTrial(writeFd, timings.data(), sizeof(timings), true)
            && transferTrial(writeFd, measurement.steps.data(), measurement.steps.size() * sizeof(uint64_t), true);
        _exit(ok ? 0 : 1);
    } catch (...) {
        _exit(1);
    }
}

RegionalTrial measureTrial(const TrialSpec& spec, const std::function<void()>& generate,
    const std::function<void()>& load, const std::function<void()>& step)
{
    requireAcceptance(
        validTrial(spec) && (generate != nullptr) && (load != nullptr) && (step != nullptr), "Invalid benchmark");
    RegionalTrial result { spec, 0, 0, 0, 0, std::vector<uint64_t>(spec.samples) };
    std::array<uint64_t, 3> timings { };
    int descriptors[2];
    if (pipe(descriptors) != 0) {
        throw std::runtime_error("Cannot create measurement pipe");
    }
    pid_t pid = fork();
    if (pid == 0) {
        close(descriptors[0]);
        runChildTrial(descriptors[1], spec, generate, load, step);
    }
    close(descriptors[1]);
    if (pid < 0) {
        close(descriptors[0]);
        throw std::runtime_error("Cannot start measurement process");
    }
    bool complete = transferTrial(descriptors[0], timings.data(), sizeof(timings), false)
        && transferTrial(descriptors[0], result.steps.data(), result.steps.size() * sizeof(uint64_t), false);
    close(descriptors[0]);
    awaitMeasurement(pid, complete);
    result.process      = pid;
    result.generationNs = timings[0];
    result.loadingNs    = timings[1];
    result.peakBytes    = timings[2];
    return result;
}

TrialAudit assessTrials(
    const TrialSpec& expected, size_t count, std::vector<RegionalTrial> trials, const PerformanceLimits& limits)
{
    requireAcceptance(validTrial(expected) && static_cast<bool>(count), "Invalid workload series");
    TrialAudit audit;
    audit.raw = std::move(trials);
    if (audit.raw.size() != count)
        return audit;
    std::set<int> processes;
    for (const RegionalTrial& trial : audit.raw)
        if (trial.spec != expected || (trial.process <= 0) || !processes.insert(trial.process).second
            || !trial.generationNs || !trial.loadingNs || !static_cast<bool>(trial.peakBytes)
            || (trial.steps.size() != expected.samples))
            return audit;
    audit.status = Verdict::Pass;
    for (const RegionalTrial& trial : audit.raw) {
        Measurements data { { expected.version, expected.machine, expected.warmup, expected.samples },
            trial.generationNs, trial.peakBytes, trial.steps };
        audit.reports.push_back(assessPerformance(data, limits));
        audit.status = combine(audit.status, audit.reports.back().status);
    }
    return audit;
}

std::string reportDigest(const ReportKey& key, const AcceptanceEvidence& report)
{
    std::string bytes = "ORION-ACCEPTANCE 1\n";
    auto append       = [&](const std::string& value) { bytes += std::to_string(value.size()) + "\n" + value; };
    append(std::to_string(static_cast<int>(key.first)));
    append(key.second);
    append(report.identity.policy);
    append(report.identity.candidate);
    append(report.identity.sources);
    append(std::to_string(static_cast<int>(report.status)));
    append(report.bytes);
    return generationDigest(bytes);
}

/// @brief Pinned verdict.
/// @details Return an unevaluated verdict for stale or incomplete evidence.
/// @param result Accumulated results for the current operation.
/// @param key Lookup key for the current record.
/// @param identity Input identity.
/// @param pin Input pin.
/// @return Verdict for the requested evidence pin.
static Verdict pinnedVerdict(
    const AcceptanceRecord& result, const ReportKey& key, const AcceptanceIdentity& identity, const std::string& pin)
{
    decltype(result.evidence.begin()) found = result.evidence.find(key);
    Verdict status                          = Verdict::Unevaluated;
    if (found != result.evidence.end()) {
        const AcceptanceEvidence& row = found->second;
        if ((row.identity == identity) && !row.bytes.empty() && (reportDigest(key, row) == pin))
            status = row.status;
    }
    return status;
}

AcceptanceRecord decideAcceptance(const AcceptanceIdentity& identity, const ReportPins& mandatory, EvidenceSet evidence)
{
    requireAcceptance(!identity.policy.empty() && validDigest(identity.candidate) && validDigest(identity.sources),
        "Invalid acceptance identity");
    AcceptanceRecord result { identity, mandatory, std::move(evidence), { }, { }, Verdict::Pass };
    std::set<ReportKind> kinds;
    for (const auto& [key, pin] : mandatory) {
        requireAcceptance(!key.second.empty() && validDigest(pin)
                && ((key.first == ReportKind::Scenario) || (key.first == ReportKind::Benchmark)),
            "Invalid report pin");
        kinds.insert(key.first);
        Verdict status = pinnedVerdict(result, key, identity, pin);
        if (status == Verdict::Fail)
            result.failed.insert(key);
        else if (status != Verdict::Pass)
            result.unevaluated.insert(key);
        result.status = combine(result.status, status);
    }
    requireAcceptance(kinds.size() == 2, "Missing mandatory report category");
    return result;
}
}
