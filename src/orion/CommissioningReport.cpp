#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>
#include <orion/Commissioning.h>
#include <stdexcept>

/// @file
/// @brief Dispatch balance audits, workload qualification and commissioning reviews.

namespace orion {
namespace {
/// @brief Validate immutable review inputs.
/// @details Invalid declarations throw before publication.
/// @param valid Required predicate.
/// @param reason Explanation on failure.
void require(bool valid, const char* reason)
{
    if (!valid) {
        throw std::invalid_argument(reason);
    }
}
/// @brief Check a canonical SHA-256 identifier.
/// @details Only lowercase hexadecimal is accepted.
/// @param value Candidate identifier.
/// @return Whether syntax is complete.
bool digest(const std::string& value)
{
    return (value.size() == 64) && (value.find_first_not_of("0123456789abcdef") == std::string::npos);
}
}
namespace {
/// @brief Accumulate nonnegative whole volumes.
/// @details Never wrap a regional or class total.
/// @param total Destination account.
/// @param amount Volume in microlitres.
void add(Microlitres& total, Microlitres amount)
{
    require(amount >= 0, "Negative dispatch posting");
    if (amount > std::numeric_limits<Microlitres>::max() - total)
        throw std::overflow_error("Dispatch account overflow");
    total += amount;
}
/// @brief Post an internal change of class.
/// @details Omit empty and same-class transfers.
/// @param ledger Current interval.
/// @param from Original class.
/// @param to New class.
/// @param volume Accepted microlitres.
void convert(BalanceTick& ledger, const std::string& from, const std::string& to, Microlitres volume)
{
    if (static_cast<bool>(volume) && from != to) {
        if (ledger.transfers.size() >= std::numeric_limits<Id>::max())
            throw std::overflow_error("Too many class transfers");
        ledger.transfers.push_back({ static_cast<Id>(ledger.transfers.size() + 1), from, to, volume });
    }
}
/// @brief Reconcile rainfall counters and surface inventories.
/// @details Daily boundaries never reset fractional carry or typed mobile stock.
/// @param point Current audit.
/// @param prior Previous committed storm counters.
/// @param run Current field.
/// @param plan Original topology.
void surfaceAccounts(DispatchPoint& point, const StormLedger& prior, const ContinuousPlay& run, const SurfacePlan& plan)
{
    const StormLedger& storm    = point.storm;
    const SewerClasses& classes = plan.storm.classes;
    ClassAccount& rain          = point.ledger.classes[classes.surface];
    add(rain.credits, storm.precipitation - prior.precipitation);
    add(rain.debits, storm.infiltrated - prior.infiltrated);
    for (const auto& [id, amount] : storm.exports)
        add(rain.debits, amount - (prior.exports.contains(id) ? prior.exports.at(id) : 0));
    convert(point.ledger, classes.surface, classes.combined, storm.combinedCapture - prior.combinedCapture);
    const FloodField& field = run.field();
    Microlitres mobile      = 0;
    Microlitres held        = 0;
    for (const auto& [id, patch] : plan.storm.patches) {
        Microlitres retained = field.retained(id), runoff = field.stock(id, classes.surface),
                    mixed = field.stock(id, classes.combined);
        add(held, retained);
        add(mobile, runoff);
        add(mobile, mixed);
        add(rain.closing, retained);
        add(rain.closing, runoff);
        add(point.ledger.classes[classes.combined].closing, mixed);
        point.surface.insert(point.surface.end(), { retained, runoff, mixed });
        for (uint64_t carry : field.fractions(id))
            point.fractions.push_back(carry);
    }
    require(storm.balanced() && (storm.ticks == point.tick) && (storm.retained == held) && (storm.mobile == mobile),
        "Inconsistent weather ledger");
}
}

/// @brief Validate sequence.
/// @details Check contiguous ticks and a common opening digest.
/// @param frame Frame for the current operation.
/// @param prior Previous state used for comparison.
static void validateSequence(const ContinuousSnapshot& frame, const DispatchPoint* prior)
{
    require((frame != nullptr) && static_cast<bool>(frame->tick)
            && (frame->tick - 1 == (static_cast<bool>(prior) ? prior->tick : 0))
            && (!static_cast<bool>(prior) || (prior->openingDigest == frame->openingDigest)),
        "Invalid audit sequence");
}

/// @brief Visit stores.
/// @details Visit network stores before accounting for transfers.
/// @param d Distribution network configuration.
/// @tparam StoreFn Callable for store.
/// @param store Input store.
/// @param frame Frame for the current operation.
/// @param plan Configuration and topology for this operation.
/// @param point Updated point.
template <typename StoreFn>
static void visitStores(const DistributionPlan& d, const StoreFn& store, const ContinuousSnapshot& frame,
    const ContinuousPlan& plan, DispatchPoint& point)
{
    BalanceTick& ledger = point.ledger;
    for (const UtilityNode& node : d.graph.nodes)
        store(node, frame->supply.stock.at(node.id));
    for (const auto& [id, origin] : plan.foul.collection.origins) {
        const CollectionBalance& balance = frame->foul.collection.balances.at(id);
        store(origin.store, balance.closing);
        point.held[id] = frame->foul.held.at(id);
        add(ledger.classes[balance.fluid].closing, point.held.at(id));
    }
    for (const auto& [id, node] : plan.foul.surfaces)
        store(node, frame->foul.surfaceStock.at(id));
    for (const UtilityNode& node : plan.surface.storm.ports)
        store(node, frame->stormStocks.at(node.id));
    for (const UtilityNode& node : plan.treatment.stores)
        store(node, frame->treatment.stock.at(node.id));
}

/// @brief Record transfers.
/// @details Account for station admissions and imported stock.
/// @param point Updated point.
/// @param frame Frame for the current operation.
/// @tparam StoreFn Callable for store.
/// @param store Input store.
/// @param plan Configuration and topology for this operation.
template <typename StoreFn>
static void recordTransfers(
    DispatchPoint& point, const ContinuousSnapshot& frame, const StoreFn& store, const ContinuousPlan& plan)
{
    BalanceTick& ledger = point.ledger;
    point.transit       = frame->transit;
    point.imports       = frame->imports;
    for (const auto& [id, row] : frame->stations.balances) {
        store(plan.transfer.stations.origins.at(id).store, row.closing);
        point.grants[id] = row.admitted;
        point.calls[id]  = row.levelCall;
        if (point.imports.contains(id))
            add(ledger.classes[row.fluid].credits, point.imports.at(id));
    }
    for (const auto& [id, volume] : frame->stock) {
        point.stocks[id] = volume;
        add(ledger.classes[plan.transfer.stations.network.terminals.at(id)].closing, volume);
    }
}

/// @brief Record treatment.
/// @details Record service carry, treatment conversions and releases.
/// @param frame Frame for the current operation.
/// @param plan Configuration and topology for this operation.
/// @param fluids Input fluids.
/// @param point Updated point.
/// @param prior Previous state used for comparison.
static void recordTreatment(const ContinuousSnapshot& frame, const ContinuousPlan& plan,
    const std::map<Id, std::string>& fluids, DispatchPoint& point, const DispatchPoint* prior)
{
    BalanceTick& ledger = point.ledger;
    for (const auto& [id, row] : frame->foul.services) {
        const std::string& fluid = plan.foul.routes.at(id).fluid;
        ClassAccount& source     = ledger.classes[fluids.at(id)];
        add(source.debits, row.consumed);
        add(source.debits, row.disconnected);
        convert(ledger, fluids.at(id), fluid, row.queued);
        point.queued[id] = row.queued;
        point.fractions.push_back(static_cast<unsigned long>(row.fractionCarry));
        add(ledger.classes[fluid].closing, row.queued);
        require(row.offered == (static_cast<bool>(prior) ? prior->queued.at(id) : 0), "Discontinuous service queue");
    }
    for (const auto& [id, inflow] : frame->foul.infiltration)
        add(ledger.classes[inflow.fluid].credits, inflow.amount);
    for (const auto& [id, grant] : frame->treatment.stages) {
        const TreatmentRecipe& recipe = plan.treatment.stages.at(id).recipe;
        add(ledger.classes[recipe.type.feed].debits, grant.loss);
        convert(ledger, recipe.type.feed, recipe.type.product, grant.product);
        convert(ledger, recipe.type.feed, recipe.secondary, grant.secondary);
        point.fractions.insert(point.fractions.end(),
            { static_cast<uint64_t>(grant.lossCarry), static_cast<uint64_t>(grant.secondaryCarry) });
    }
    for (const auto& [id, amount] : frame->treatment.released)
        add(ledger.classes[fluids.at(id)].debits, amount);
}

/// @brief Total dispatch.
/// @details Combine fluid balances and closing inventories.
/// @param ledger Updated ledger.
/// @param point Updated point.
/// @param run Input run.
static void totalDispatch(BalanceTick& ledger, const DispatchPoint& point, const ContinuousPlay& run)
{
    for (const auto& [fluid, row] : ledger.classes) {
        add(ledger.total.opening, row.opening);
        add(ledger.total.credits, row.credits);
        add(ledger.total.debits, row.debits);
    }
    for (const auto& [id, stock] : point.stocks)
        add(ledger.total.closing, stock);
    for (const auto& [id, amount] : point.queued)
        add(ledger.total.closing, amount);
    for (const auto& [id, amount] : point.held)
        add(ledger.total.closing, amount);
    add(ledger.total.closing, run.field().volume());
}

DispatchPoint dispatchPoint(const ContinuousPlay& run, const DispatchPoint* prior)
{
    ContinuousSnapshot frame = run.current();
    validateSequence(frame, prior);
    const ContinuousPlan& plan = run.plan();
    const DistributionPlan& d  = plan.supply.network;
    DispatchPoint point;
    point.tick          = frame->tick;
    point.openingDigest = frame->openingDigest;
    point.storm         = frame->weather.ledger;
    point.budgets       = frame->supply.remaining;
    point.quotas        = frame->treatment.remaining;
    BalanceTick& ledger = point.ledger;
    if (static_cast<bool>(prior))
        for (const auto& [fluid, row] : prior->ledger.classes)
            ledger.classes[fluid].opening = row.closing;
    std::map<Id, std::string> fluids;
    const auto store = [&](const UtilityNode& node, Microlitres closing) {
        const std::string& fluid = node.fluidClass();
        fluids[node.id]          = fluid;
        point.stocks[node.id]    = closing;
        ClassAccount& row        = ledger.classes[fluid];
        if (!static_cast<bool>(prior))
            add(row.opening, node.initial);
        add(row.closing, closing);
    };
    visitStores(d, store, frame, plan, point);
    recordTransfers(point, frame, store, plan);
    const HydraulicResult& water = frame->supply.hydraulics;
    for (const auto& [id, grant] : water.input)
        add(ledger.classes[fluids.at(id)].credits, grant.accepted);
    for (const UtilityLink& link : d.graph.links)
        add(ledger.classes[fluids.at(link.from)].debits, water.loss.at(link.id).accepted);
    for (const auto& [id, grant] : water.treatment) {
        const TreatmentStage& stage = d.stages.at(id);
        convert(ledger, stage.feed, stage.product, grant.accepted);
    }
    recordTreatment(frame, plan, fluids, point, prior);
    surfaceAccounts(point, static_cast<bool>(prior) ? prior->storm : StormLedger { }, run, plan.surface);
    totalDispatch(ledger, point, run);
    return point;
}

/// @brief Same inventory.
/// @details Compare stocks, carry and remaining allowances.
/// @param a First operand.
/// @param b Second operand.
/// @return Whether the inventories and carry values agree.
static bool sameInventory(const DispatchPoint& a, const DispatchPoint& b)
{
    return (a.stocks == b.stocks) && (a.queued == b.queued) && (a.held == b.held) && (a.surface == b.surface)
        && (a.fractions == b.fractions) && (a.budgets == b.budgets) && (a.quotas == b.quotas) && (a.storm == b.storm);
}

bool matchesDispatch(const DispatchPoint& a, const DispatchPoint& b)
{
    return (a.imports == b.imports) && (a.transit == b.transit) && (a.grants == b.grants) && (a.calls == b.calls)
        && (a.tick == b.tick) && (a.openingDigest == b.openingDigest) && (a.ledger == b.ledger)
        && balancedTick(a.ledger) && sameInventory(a, b);
}
bool fullHorizon(uint64_t ticks)
{
    return ticks >= 2ULL * 86400 * 60;
}
DispatchAudit auditContinuous(const ContinuousStore& store, uint64_t ticks, const DispatchForcing& forcing)
{
    require((forcing != nullptr) && (ticks < std::numeric_limits<uint64_t>::max()), "Invalid audit horizon");
    ContinuousPlay a = store.start(), b = store.start();
    DispatchAudit r;
    r.openingDigest = store.digest();
    for (uint64_t tick = 1; tick <= ticks; ++tick) {
        r.firstIssue                        = tick;
        std::optional<ContinuousInput> left = forcing(tick, false), right = forcing(tick, true);
        if (!left || !right)
            return r;
        try {
            a.step(*left);
            b.step(*right);
            const DispatchPoint* prior = r.last ? &*r.last : nullptr;
            DispatchPoint one = dispatchPoint(a, prior), two = dispatchPoint(b, prior);
            if (!matchesDispatch(one, two)) {
                r.status = Verdict::Fail;
                return r;
            }
            r.last  = std::move(one);
            r.ticks = tick;
        } catch (const std::logic_error&) {
            r.status = Verdict::Fail;
            return r;
        } catch (const std::overflow_error&) {
            r.status = Verdict::Fail;
            return r;
        }
    }
    if (fullHorizon(r.ticks)) {
        r.status     = Verdict::Pass;
        r.firstIssue = 0;
    } else
        r.firstIssue = ticks + 1;
    return r;
}

namespace {
/// @brief Own a non-copyable playback session during workload measurement.
/// @details Construct playback in place during the timed load phase. Reject an
/// opening with different graph dimensions before running any simulation steps.
struct TrialSession {
    ContinuousPlay play; ///< Session retaining the validated opening after the store expires.

    /// @brief Start the verified opening and check the declared workload size.
    /// @details Throws for a missing installation or mismatched node or link counts.
    /// @param store Installed workload with the requested digest.
    /// @param spec Expected graph dimensions for this trial.
    TrialSession(const ContinuousStore& store, const TrialSpec& spec)
        : play(store.start())
    {
        const ContinuousPlan& p   = play.plan();
        const UtilityGraph& graph = p.supply.network.graph;
        size_t nodes              = graph.nodes.size() + p.foul.collection.origins.size() + p.foul.surfaces.size()
            + p.surface.storm.ports.size() + p.surface.storm.patches.size() + p.treatment.stores.size();
        size_t links = graph.links.size() + p.foul.collection.network.arcs.size() + p.surface.storm.edges.size()
            + p.treatment.stages.size();
        nodes += p.transfer.stations.origins.size() + p.transfer.mains.size();
        links += p.transfer.stations.network.arcs.size() + p.transfer.mains.size();
        require((spec.nodes == nodes) && (spec.links == links), "Incorrect workload dimensions");
    }
};
}

RegionalTrial measureContinuous(const TrialSpec& spec, const std::function<void()>& generate,
    const std::function<ContinuousStore()>& load, const std::function<ContinuousInput(uint64_t)>& forcing)
{
    require((generate != nullptr) && (load != nullptr) && (forcing != nullptr) && digest(spec.version),
        "Incomplete workload");
    std::optional<TrialSession> session;
    uint64_t tick      = 0;
    const auto install = [&] {
        ContinuousStore store = load();
        require(store.digest() == spec.version, "Incorrect workload opening");
        session.emplace(store, spec);
    };
    return measureTrial(spec, generate, install, [&] { session->play.step(forcing(++tick)); });
}

/// @brief Missing limits.
/// @details Check generation, memory and latency bounds.
/// @param policy Rules governing the current study.
/// @return Whether any resource budget is missing.
static bool missingLimits(const WorkloadPolicy& policy)
{
    return !policy.limits.generationNs || !policy.limits.peakBytes || !policy.limits.p95;
}

/// @brief Comparable runs.
/// @details Require distinct versions and matching execution settings.
/// @param policy Rules governing the current study.
/// @param a First operand.
/// @param b Second operand.
/// @return Whether both runs use the same conditions and distinct versions.
static bool comparableRuns(const WorkloadPolicy& policy, const TrialSpec& a, const TrialSpec& b)
{
    if ((policy.processes < 2) || !digest(a.version) || !digest(b.version) || (a.version == b.version)
        || a.machine != b.machine || a.renderer != b.renderer || a.build != b.build || (a.samples != b.samples)
        || (a.warmup != b.warmup) || missingLimits(policy))
        return false;
    return true;
}

WorkloadPair qualifyWorkloads(
    const WorkloadPolicy& policy, std::vector<RegionalTrial> candidate, std::vector<RegionalTrial> stress)
{
    const TrialSpec& a = policy.candidate;
    const TrialSpec& b = policy.stress;
    WorkloadPair pair;
    pair.candidate = assessTrials(a, policy.processes, std::move(candidate), policy.limits);
    pair.stress    = assessTrials(b, policy.processes, std::move(stress), policy.limits);
    if (!comparableRuns(policy, a, b))
        return pair;
    std::set<int> processes;
    bool failed = false;
    for (const TrialAudit* audit : { &pair.candidate, &pair.stress }) {
        if (audit->status == Verdict::Unevaluated)
            return pair;
        failed = failed || (audit->status == Verdict::Fail);
        for (const RegionalTrial& trial : audit->raw) {
            if (!processes.insert(trial.process).second)
                return pair;
            failed = failed || (*trial.loadingNs > policy.loadingNs);
        }
    }
    pair.status = failed ? Verdict::Fail : Verdict::Pass;
    return pair;
}
/// @brief Check that every distribution site in the store appears in the reported register.
/// @details Compares site count and verifies presence of each site identifier.
/// @param network Distribution plan defining the expected sites.
/// @param reported District register submitted for commissioning.
/// @return True when every expected site is present.
static bool coversAllSites(const DistributionPlan& network, const DistrictRegister& reported)
{
    bool complete = network.sites.size() == reported.size();
    for (const auto& [id, site] : network.sites) {
        complete = complete && reported.contains(id);
    }
    return complete;
}

CommissionReview commission(const ContinuousStore& store, const CommissionPolicy& policy, DistrictRegister reported,
    EvidenceSet evidence, std::set<std::string> risks)
{
    require(digest(policy.identity.policy) && !policy.services.empty(), "Missing policy or services");
    for (const auto& [id, district] : policy.services)
        require(static_cast<bool>(id) && !district.empty(), "Invalid service identity");
    for (const std::string name : { "incidents", "districts", "endurance" })
        require(policy.mandatory.contains({ ReportKind::Scenario, name }), "Missing commissioning category");
    require(policy.mandatory.contains({ ReportKind::Benchmark, "workload" }), "Missing workload requirement");
    AcceptanceRecord record = decideAcceptance(policy.identity, policy.mandatory, std::move(evidence));
    bool complete           = (reported == policy.services) && (store.digest() == policy.identity.candidate);
    if (complete) {
        ContinuousPlay run = store.start();
        complete           = coversAllSites(run.plan().supply.network, reported);
    }
    std::set<ReportKey> optional;
    for (const auto& [key, row] : record.evidence)
        if (!policy.mandatory.contains(key))
            optional.insert(key);
    Verdict status = record.status;
    if (!complete && (status == Verdict::Pass))
        status = Verdict::Unevaluated;
    return { status, std::move(record), std::move(optional), std::move(risks), policy.services, std::move(reported),
        complete };
}
}
