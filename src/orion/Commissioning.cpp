#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>
#include <orion/Commissioning.h>
#include <stdexcept>

namespace orion {
namespace {
    /// @brief Validate immutable review inputs.
    /// @details Invalid declarations throw before publication.
    /// @param valid Required predicate.
    /// @param reason Explanation on failure.
    void require(bool valid, const char* reason)
    {
        if (!valid)
            throw std::invalid_argument(reason);
    }
    /// @brief Check a canonical SHA-256 identifier.
    /// @details Only lowercase hexadecimal is accepted.
    /// @param value Candidate identifier.
    /// @return Whether syntax is complete.
    bool digest(const std::string& value)
    {
        return value.size() == 64 && value.find_first_not_of("0123456789abcdef") == std::string::npos;
    }
    /// @brief Compare one complete supply reading.
    /// @details No tolerance is applied to deterministic repeated dispatch.
    /// @param a First observation.
    /// @param b Second observation.
    /// @return Whether all fields agree.
    bool equalReading(const DistributionReading& a, const DistributionReading& b)
    {
        return a.requested == b.requested && a.delivered == b.delivered && a.reachable == b.reachable && a.shortfall == b.shortfall && a.pressure == b.pressure && a.band == b.band;
    }

    /// @brief Disable pump.
    /// @details Require a powered and available pump.
    /// @param pipe Input pipe.
    /// @param d Distribution network configuration.
    /// @param in Supply controls for this interval.
    /// @param id Identity of the item being processed.
    /// @return Whether an available pump was taken offline.
    static bool disablePump(const PipeProfile& pipe, const DistributionPlan& d, SupplyInterval& in, const Id& id)
    {
        return pipe.gain && *pipe.gain > 0 && pipe.power && *pipe.power && d.power.contains(*pipe.power) && d.power.at(*pipe.power) && pipe.pump.enabled && pipe.pump.available && in.outage.pumps.insert(id).second;
    }

    /// @brief Raise demand.
    /// @details Apply only a valid change to the selected interval.
    /// @param d Distribution network configuration.
    /// @param id Identity of the item being processed.
    /// @param whole Input whole.
    /// @param in Supply controls for this interval.
    /// @param s Incident or calibration study parameters.
    /// @return Whether the intervention changed the interval.
    static bool raiseDemand(const DistributionPlan& d, const Id& id, const bool& whole, SupplyInterval& in, const IncidentStudy& s)
    {
        if (!d.sites.contains(id) || !whole)
            return false;
        std::optional<Microlitres> prior = in.requests.contains(id) ? in.requests.at(id) : d.sites.at(id).request;
        if (!prior || static_cast<Microlitres>(s.magnitude) <= *prior)
            return false;
        in.requests[id] = static_cast<Microlitres>(s.magnitude);
        return true;
    }

    /// @brief Raise storm depth.
    /// @details Apply only a valid change to the selected interval.
    /// @param whole Input whole.
    /// @param i Interval controls receiving the intervention.
    /// @param id Identity of the item being processed.
    /// @param s Incident or calibration study parameters.
    /// @return Whether the intervention changed the interval.
    static bool raiseStormDepth(const bool& whole, ContinuousInput& i, const Id& id, const IncidentStudy& s)
    {
        if (!whole || !i.weather.depths.contains(id) || i.weather.depths.at(id) >= static_cast<int64_t>(s.magnitude))
            return false;
        i.weather.depths[id] = static_cast<int64_t>(s.magnitude);
        i.weather.basis = EvidenceClass::Assumed;
        i.weather.source = "commissioning";
        i.weather.revision = "storm/1";
        return true;
    }

    /// @brief Withdraw feed.
    /// @details Apply only a valid change to the selected interval.
    /// @param plan Configuration and topology for this operation.
    /// @param id Identity of the item being processed.
    /// @param in Supply controls for this interval.
    /// @return Whether the intervention changed the interval.
    static bool withdrawFeed(const ContinuousPlan& plan, const Id& id, SupplyInterval& in)
    {
        return std::ranges::any_of(plan.supply.feeds, [&](const PotableFeed& feed) { return feed.port == id && feed.budget && feed.offer.limit && feed.offer.offered && feed.offer.authorised && feed.offer.available; }) && in.outage.sources.insert(id).second;
    }

    /// @brief Disable station.
    /// @details Apply only a valid change to the selected interval.
    /// @param s Incident or calibration study parameters.
    /// @param i Interval controls receiving the intervention.
    /// @param plan Configuration and topology for this operation.
    /// @param id Identity of the item being processed.
    /// @return Whether the intervention changed the interval.
    static bool disableStation(const IncidentStudy& s, ContinuousInput& i, const ContinuousPlan& plan, const Id& id)
    {
        bool regional = s.kind == IncidentKind::Station;
        CollectionInput& controls = regional ? i.transfer : i.collection;
        const CollectionPlan& collection = regional ? plan.transfer.stations : plan.foul.collection;
        if ((!regional && !plan.foul.authorisedLifts.contains(id)) || !collection.origins.contains(id))
            return false;
        const std::optional<TransferStation>& lift = collection.origins.at(id).lift;
        if (!lift || !lift->pipe.power || !lift->pipe.pump.enabled || !lift->pipe.pump.available)
            return false;
        const Id signal = *lift->pipe.power;
        return controls.power.contains(signal) && controls.power.at(signal) && controls.offDuty.insert(id).second;
    }

    /// @brief Interrupt pipe.
    /// @details Apply only a valid change to the selected interval.
    /// @param d Distribution network configuration.
    /// @param id Identity of the item being processed.
    /// @param in Supply controls for this interval.
    /// @param s Incident or calibration study parameters.
    /// @return Whether the intervention changed the interval.
    static bool interruptPipe(const DistributionPlan& d, const Id& id, SupplyInterval& in, const IncidentStudy& s)
    {
        if (!d.pipes.contains(id))
            return false;
        const PipeProfile& pipe = d.pipes.at(id);
        if (pipe.condition.failed || !pipe.opening || in.outage.valves.contains(id))
            return false;
        if (s.kind == IncidentKind::Leak)
            return std::isfinite(s.magnitude) && s.magnitude > pipe.condition.leakRate && in.leaks.emplace(id, s.magnitude).second;
        if (s.kind == IncidentKind::Valve)
            return in.outage.valves.insert(id).second;
        return disablePump(pipe, d, in, id);
    }

    /// @brief Whole magnitude.
    /// @details Check the positive integer range before converting volumes.
    /// @param s Incident or calibration study parameters.
    /// @return Whether the magnitude is a positive integer representable as a signed volume.
    static bool wholeMagnitude(const IncidentStudy& s)
    {
        const bool whole = std::isfinite(s.magnitude) && s.magnitude > 0 && std::floor(s.magnitude) == s.magnitude && s.magnitude < 0x1p63;
        return whole;
    }

    /// @brief Inject a direct challenge on the installed object.
    /// @details Inactive and conflicting targets cannot stand in for a device.
    /// @param plan Immutable opening.
    /// @param s Challenge specification.
    /// @param i Disposable input to modify.
    /// @return Whether the requested control was applicable.
    bool intervene(const ContinuousPlan& plan, const IncidentStudy& s, ContinuousInput& i)
    {
        const DistributionPlan& d = plan.supply.network;
        const Id id = s.target;
        SupplyInterval& in = i.supply;
        bool whole = wholeMagnitude(s);
        switch (s.kind) {
        case IncidentKind::Normal:
            return true;
        case IncidentKind::Peak: {
            return raiseDemand(d, id, whole, in, s);
        }
        case IncidentKind::Storm:
            return raiseStormDepth(whole, i, id, s);
        case IncidentKind::Drought:
            return withdrawFeed(plan, id, in);
        case IncidentKind::Station:
        case IncidentKind::Lift: {
            return disableStation(s, i, plan, id);
        }
        case IncidentKind::Valve:
        case IncidentKind::Leak:
        case IncidentKind::Pump:
            break;
        default:
            return false;
        }
        return interruptPipe(d, id, in, s);
    }
}

/// @brief Valid incident window.
/// @details Match the opening digest and check all interval bounds.
/// @param store Input store.
/// @param study Study inputs and evaluation criteria.
/// @return Whether the incident and recovery intervals fit the recorded run.
static bool validIncidentWindow(const ContinuousStore& store, const IncidentStudy& study)
{
    if (store.digest().empty() || store.digest() != study.openingDigest || !study.first || study.last < study.first || study.recoverBy <= study.last || study.recoverBy > study.inputs.size() || study.affected.empty() || study.controls.empty())
        return false;
    return true;
}

/// @brief Valid cohorts.
/// @details Verify disjoint affected and control sites.
/// @param study Study inputs and evaluation criteria.
/// @param plan Configuration and topology for this operation.
/// @return Whether the control and affected sites are known and disjoint.
static bool validCohorts(const IncidentStudy& study, const ContinuousPlan& plan)
{
    for (Id id : study.affected)
        if (!plan.supply.network.sites.contains(id) || study.controls.contains(id))
            return false;
    for (Id id : study.controls)
        if (!plan.supply.network.sites.contains(id))
            return false;
    return true;
}

/// @brief Compare replays.
/// @details Record diverging transfer and treatment balances.
/// @param a First operand.
/// @param b Second operand.
/// @param failure Failure flag retained across intervals.
static void compareReplays(const ContinuousSnapshot& a, const ContinuousSnapshot& b, bool& failure)
{
    if (a->transit != b->transit || a->stations.received != b->stations.received)
        failure = true;
    if (a->weather.ledger != b->weather.ledger || a->foul.collection.received != b->foul.collection.received || a->treatment.stock != b->treatment.stock)
        failure = true;
}

/// @brief Station recovery.
/// @details Compare station stocks with the uninterrupted run.
/// @param study Study inputs and evaluation criteria.
/// @param a First operand.
/// @param base Input base.
/// @return Whether the station balances match the reference run.
static bool stationRecovery(const IncidentStudy& study, const ContinuousSnapshot& a, const ContinuousSnapshot& base)
{
    bool recovered = true;
    if (study.kind == IncidentKind::Station) {
        recovered = a->transit == base->transit && a->treatment.stock == base->treatment.stock;
        for (const auto& [key, row] : a->stations.balances)
            if (row.closing != base->stations.balances.at(key).closing)
                recovered = false;
    }
    return recovered;
}

/// @brief Check restoration.
/// @details Check service restoration only at affected sites.
/// @param study Study inputs and evaluation criteria.
/// @param id Identity of the item being processed.
/// @param row Input row.
/// @param ref Input ref.
/// @param recovered Restoration status for this interval.
static void checkRestoration(const IncidentStudy& study, Id id, const DistributionReading& row, const DistributionReading& ref, bool& recovered)
{
    if (study.affected.contains(id) && (!row.reachable || !ref.reachable || row.delivered < ref.delivered || row.requested != ref.requested))
        recovered = false;
}

/// @brief Check readings.
/// @details Compare complete readings across both replays.
/// @param a First operand.
/// @param base Input base.
/// @param b Second operand.
/// @param study Study inputs and evaluation criteria.
/// @param failure Failure flag retained across intervals.
/// @return Restoration status or no value for missing measurements.
static std::optional<bool> checkReadings(const ContinuousSnapshot& a, const ContinuousSnapshot& base, const ContinuousSnapshot& b, const IncidentStudy& study, bool& failure)
{
    bool recovered = stationRecovery(study, a, base);
    for (const auto& [id, row] : a->supply.readings) {
        const DistributionReading& ref = base->supply.readings.at(id);
        if (!row.requested || !row.delivered || !ref.requested || !ref.delivered)
            return std::nullopt;
        if (!equalReading(row, b->supply.readings.at(id)) || (study.controls.contains(id) && !equalReading(row, ref)))
            failure = true;
        checkRestoration(study, id, row, ref, recovered);
    }
    return recovered;
}

/// @brief Track recovery.
/// @details Clear the recovery time on a later relapse.
/// @param tick Current simulation tick.
/// @param study Study inputs and evaluation criteria.
/// @param recovered Restoration status for this interval.
/// @param result Accumulated results for the current operation.
static void trackRecovery(uint64_t tick, const IncidentStudy& study, bool recovered, IncidentTrace& result)
{
    if (tick > study.last) {
        if (!recovered)
            result.recoveredAt.reset();
        else if (!result.recoveredAt)
            result.recoveredAt = tick;
    }
}

/// @brief Grade incident.
/// @details Check the final uninterrupted recovery time.
/// @param result Accumulated results for the current operation.
/// @param failure Failure flag retained across intervals.
/// @param study Study inputs and evaluation criteria.
static void gradeIncident(IncidentTrace& result, bool failure, const IncidentStudy& study)
{
    result.status = failure || !result.recoveredAt || *result.recoveredAt > study.recoverBy ? Verdict::Fail : Verdict::Pass;
}

IncidentTrace replayIncident(const ContinuousStore& store, const IncidentStudy& study)
{
    IncidentTrace result;
    if (!validIncidentWindow(store, study))
        return result;
    ContinuousPlay normal = store.start(), first = store.start(), second = store.start();
    const ContinuousPlan& plan = normal.plan();
    if (!validCohorts(study, plan))
        return result;
    bool failure = false;
    try {
        for (size_t index = 0; index < study.inputs.size(); ++index) {
            uint64_t tick = index + 1;
            ContinuousInput input = study.inputs[index];
            bool active = tick >= study.first && tick <= study.last;
            if (active && !intervene(plan, study, input))
                return result;
            ContinuousSnapshot base = normal.step(study.inputs[index]), a = first.step(input), b = second.step(input);
            result.reference[tick] = base->supply.readings;
            result.samples[tick] = a->supply.readings;
            for (const TreatmentReceipt& receipt : a->treatment.receipts)
                result.intake[tick][receipt.terminal] = receipt.volume;
            compareReplays(a, b, failure);

            const std::optional<bool> recovered = checkReadings(a, base, b, study, failure);
            if (!recovered)
                return result;
            trackRecovery(tick, study, *recovered, result);
        }
    } catch (const std::invalid_argument&) {
        return result;
    }
    gradeIncident(result, failure, study);
    return result;
}

/// @brief Validate calibration.
/// @details Check measurement metadata and fitting bounds.
/// @param s Incident or calibration study parameters.
static void validateCalibration(const CalibrationStudy& s)
{
    require(!s.revision.empty() && !s.parameter.empty() && !s.units.empty() && !s.observationUnits.empty() && (s.variable == "head" || s.variable == "pressure" || s.variable == "flow"), "Invalid calibration metadata");
    require(std::isfinite(s.lower) && std::isfinite(s.upper) && s.lower <= s.upper && std::isfinite(s.tolerance) && s.tolerance >= 0 && s.candidates.contains(s.baseline), "Invalid calibration policy");
}

/// @brief Register observation.
/// @details Reserve the sample key and check site identity.
/// @param sample Input sample.
/// @param keys Registered record identities.
static void registerObservation(const CalibrationSample& sample, std::set<std::string>& keys)
{
    require(!sample.key.empty() && keys.insert(sample.key).second && !sample.provider.empty() && !sample.site.empty() && sample.first < sample.end, "Invalid observation");
}

/// @brief Index samples.
/// @details Reject overlapping windows and record unavailable measurements.
/// @param s Incident or calibration study parameters.
/// @param r Calibration report.
/// @return Unique observation keys.
static std::set<std::string> indexSamples(const CalibrationStudy& s, CalibrationReport& r)
{
    std::set<std::string> keys;
    std::map<std::pair<std::string, std::string>, std::map<uint64_t, uint64_t>> intervals;
    for (const CalibrationSample& sample : s.samples) {
        registerObservation(sample, keys);
        std::map<uint64_t, uint64_t>& windows = intervals[{ sample.provider, sample.site }];
        decltype(windows.begin()) next = windows.lower_bound(sample.first);
        require((next == windows.end() || next->first >= sample.end) && (next == windows.begin() || std::prev(next)->second <= sample.first), "Overlapping source intervals");
        windows.emplace(sample.first, sample.end);
        if (!sample.measured)
            r.missing.insert(sample.key);
        else
            require(std::isfinite(*sample.measured), "Invalid measurement");
    }
    return keys;
}

/// @brief Accumulate residuals.
/// @details Split absolute errors between training and validation.
/// @param s Incident or calibration study parameters.
/// @param trial Candidate under evaluation.
/// @param score Errors accumulated for this candidate.
static void accumulateResiduals(const CalibrationStudy& s, const CalibrationTrial& trial, CalibrationScore& score)
{
    size_t fit = 0, validation = 0;
    long double trainingSum = 0, validationSum = 0;

    for (const CalibrationSample& sample : s.samples) {
        require(trial.predictions.contains(sample.key) && std::isfinite(trial.predictions.at(sample.key)), "Incomplete predictions");
        if (!sample.measured)
            continue;
        double residual = trial.predictions.at(sample.key) - *sample.measured;
        require(std::isfinite(residual), "Unrepresentable residual");
        score.residuals[sample.key] = residual;
        if (sample.holdout) {
            ++validation;
            validationSum += std::abs(residual);
        } else {
            ++fit;
            trainingSum += std::abs(residual);
        }
    }
    if (validation)
        score.validation = static_cast<double>(validationSum / validation);
    if (fit)
        score.fitting = static_cast<double>(trainingSum / fit);
}

/// @brief Score candidates.
/// @details Select the lowest mean absolute training error.
/// @param s Incident or calibration study parameters.
/// @param keys Registered record identities.
/// @param r Calibration report.
static void scoreCandidates(const CalibrationStudy& s, const std::set<std::string>& keys, CalibrationReport& r)
{
    for (const auto& [key, trial] : s.candidates) {
        require(!key.empty() && trial.setting >= s.lower && trial.setting <= s.upper && trial.predictions.size() == keys.size(), "Invalid calibration trial");
        CalibrationScore& score = r.scores[key];

        accumulateResiduals(s, trial, score);
        if (score.fitting) {
            if (!r.selected || score.fitting < r.scores.at(*r.selected).fitting)
                r.selected = key;
        }
    }
}

CalibrationReport calibrate(const CalibrationStudy& s)
{
    validateCalibration(s);
    CalibrationReport r;
    r.study = s;
    std::set<std::string> keys = indexSamples(s, r);
    scoreCandidates(s, keys, r);
    if (r.selected && r.missing.empty()) {
        const CalibrationScore& best = r.scores.at(*r.selected);
        if (best.validation)
            r.status = *best.validation <= s.tolerance ? Verdict::Pass : Verdict::Fail;
    }
    return r;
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
        if (volume && from != to) {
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
        const StormLedger& storm = point.storm;
        const SewerClasses& classes = plan.storm.classes;
        ClassAccount& rain = point.ledger.classes[classes.surface];
        add(rain.credits, storm.precipitation - prior.precipitation);
        add(rain.debits, storm.infiltrated - prior.infiltrated);
        for (const auto& [id, amount] : storm.exports)
            add(rain.debits, amount - (prior.exports.contains(id) ? prior.exports.at(id) : 0));
        convert(point.ledger, classes.surface, classes.combined, storm.combinedCapture - prior.combinedCapture);
        const FloodField& field = run.field();
        Microlitres mobile = 0, held = 0;
        for (const auto& [id, patch] : plan.storm.patches) {
            Microlitres retained = field.retained(id), runoff = field.stock(id, classes.surface), mixed = field.stock(id, classes.combined);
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
        require(storm.balanced() && storm.ticks == point.tick && storm.retained == held && storm.mobile == mobile, "Inconsistent weather ledger");
    }
}

/// @brief Validate sequence.
/// @details Check contiguous ticks and a common opening digest.
/// @param frame Frame for the current operation.
/// @param prior Previous state used for comparison.
static void validateSequence(const ContinuousSnapshot& frame, const DispatchPoint* prior)
{
    require(frame && frame->tick && frame->tick - 1 == (prior ? prior->tick : 0) && (!prior || prior->openingDigest == frame->openingDigest), "Invalid audit sequence");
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
static void visitStores(const DistributionPlan& d, const StoreFn& store, const ContinuousSnapshot& frame, const ContinuousPlan& plan, DispatchPoint& point)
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
static void recordTransfers(DispatchPoint& point, const ContinuousSnapshot& frame, const StoreFn& store, const ContinuousPlan& plan)
{
    BalanceTick& ledger = point.ledger;
    point.transit = frame->transit;
    point.imports = frame->imports;
    for (const auto& [id, row] : frame->stations.balances) {
        store(plan.transfer.stations.origins.at(id).store, row.closing);
        point.grants[id] = row.admitted;
        point.calls[id] = row.levelCall;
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
static void recordTreatment(const ContinuousSnapshot& frame, const ContinuousPlan& plan, const std::map<Id, std::string>& fluids, DispatchPoint& point, const DispatchPoint* prior)
{
    BalanceTick& ledger = point.ledger;
    for (const auto& [id, row] : frame->foul.services) {
        const std::string& fluid = plan.foul.routes.at(id).fluid;
        ClassAccount& source = ledger.classes[fluids.at(id)];
        add(source.debits, row.consumed);
        add(source.debits, row.disconnected);
        convert(ledger, fluids.at(id), fluid, row.queued);
        point.queued[id] = row.queued;
        point.fractions.push_back(row.fractionCarry);
        add(ledger.classes[fluid].closing, row.queued);
        require(row.offered == (prior ? prior->queued.at(id) : 0), "Discontinuous service queue");
    }
    for (const auto& [id, inflow] : frame->foul.infiltration)
        add(ledger.classes[inflow.fluid].credits, inflow.amount);
    for (const auto& [id, grant] : frame->treatment.stages) {
        const TreatmentRecipe& recipe = plan.treatment.stages.at(id).recipe;
        add(ledger.classes[recipe.type.feed].debits, grant.loss);
        convert(ledger, recipe.type.feed, recipe.type.product, grant.product);
        convert(ledger, recipe.type.feed, recipe.secondary, grant.secondary);
        point.fractions.insert(point.fractions.end(), { static_cast<uint64_t>(grant.lossCarry), static_cast<uint64_t>(grant.secondaryCarry) });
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
    const DistributionPlan& d = plan.supply.network;
    DispatchPoint point;
    point.tick = frame->tick;
    point.openingDigest = frame->openingDigest;
    point.storm = frame->weather.ledger;
    point.budgets = frame->supply.remaining;
    point.quotas = frame->treatment.remaining;
    BalanceTick& ledger = point.ledger;
    if (prior)
        for (const auto& [fluid, row] : prior->ledger.classes)
            ledger.classes[fluid].opening = row.closing;
    std::map<Id, std::string> fluids;
    const auto store = [&](const UtilityNode& node, Microlitres closing) {
        const std::string& fluid = node.fluidClass();
        fluids[node.id] = fluid;
        point.stocks[node.id] = closing;
        ClassAccount& row = ledger.classes[fluid];
        if (!prior)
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
    surfaceAccounts(point, prior ? prior->storm : StormLedger { }, run, plan.surface);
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
    return a.stocks == b.stocks && a.queued == b.queued && a.held == b.held && a.surface == b.surface && a.fractions == b.fractions && a.budgets == b.budgets && a.quotas == b.quotas && a.storm == b.storm;
}

bool matchesDispatch(const DispatchPoint& a, const DispatchPoint& b)
{
    return a.imports == b.imports && a.transit == b.transit && a.grants == b.grants && a.calls == b.calls && a.tick == b.tick && a.openingDigest == b.openingDigest && a.ledger == b.ledger && balancedTick(a.ledger) && sameInventory(a, b);
}
bool fullHorizon(uint64_t ticks) { return ticks >= 2ULL * 86400 * 60; }
DispatchAudit auditContinuous(const ContinuousStore& store, uint64_t ticks, const DispatchForcing& forcing)
{
    require(forcing && ticks < std::numeric_limits<uint64_t>::max(), "Invalid audit horizon");
    ContinuousPlay a = store.start(), b = store.start();
    DispatchAudit r;
    r.openingDigest = store.digest();
    for (uint64_t tick = 1; tick <= ticks; ++tick) {
        r.firstIssue = tick;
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
            r.last = std::move(one);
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
        r.status = Verdict::Pass;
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
            const ContinuousPlan& p = play.plan();
            const UtilityGraph& graph = p.supply.network.graph;
            size_t nodes = graph.nodes.size() + p.foul.collection.origins.size() + p.foul.surfaces.size() + p.surface.storm.ports.size() + p.surface.storm.patches.size() + p.treatment.stores.size();
            size_t links = graph.links.size() + p.foul.collection.network.arcs.size() + p.surface.storm.edges.size() + p.treatment.stages.size();
            nodes += p.transfer.stations.origins.size() + p.transfer.mains.size();
            links += p.transfer.stations.network.arcs.size() + p.transfer.mains.size();
            require(spec.nodes == nodes && spec.links == links, "Incorrect workload dimensions");
        }
    };
}

RegionalTrial measureContinuous(const TrialSpec& spec, const std::function<void()>& generate, const std::function<ContinuousStore()>& load, const std::function<ContinuousInput(uint64_t)>& forcing)
{
    require(generate && load && forcing && digest(spec.version), "Incomplete workload");
    std::optional<TrialSession> session;
    uint64_t tick = 0;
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
    if (policy.processes < 2 || !digest(a.version) || !digest(b.version) || a.version == b.version || a.machine != b.machine || a.renderer != b.renderer || a.build != b.build || a.samples != b.samples || a.warmup != b.warmup || missingLimits(policy))
        return false;
    return true;
}

WorkloadPair qualifyWorkloads(const WorkloadPolicy& policy, std::vector<RegionalTrial> candidate, std::vector<RegionalTrial> stress)
{
    const TrialSpec& a = policy.candidate;
    const TrialSpec& b = policy.stress;
    WorkloadPair pair;
    pair.candidate = assessTrials(a, policy.processes, std::move(candidate), policy.limits);
    pair.stress = assessTrials(b, policy.processes, std::move(stress), policy.limits);
    if (!comparableRuns(policy, a, b))
        return pair;
    std::set<int> processes;
    bool failed = false;
    for (const TrialAudit* audit : { &pair.candidate, &pair.stress }) {
        if (audit->status == Verdict::Unevaluated)
            return pair;
        failed |= audit->status == Verdict::Fail;
        for (const RegionalTrial& trial : audit->raw) {
            if (!processes.insert(trial.process).second)
                return pair;
            failed |= *trial.loadingNs > policy.loadingNs;
        }
    }
    pair.status = failed ? Verdict::Fail : Verdict::Pass;
    return pair;
}
CommissionReview commission(const ContinuousStore& store, const CommissionPolicy& policy, DistrictRegister reported, EvidenceSet evidence, std::set<std::string> risks)
{
    require(digest(policy.identity.policy) && !policy.services.empty(), "Missing policy or services");
    for (const auto& [id, district] : policy.services)
        require(id && !district.empty(), "Invalid service identity");
    for (const std::string name : { "incidents", "districts", "endurance" })
        require(policy.mandatory.contains({ ReportKind::Scenario, name }), "Missing commissioning category");
    require(policy.mandatory.contains({ ReportKind::Benchmark, "workload" }), "Missing workload requirement");
    AcceptanceRecord record = decideAcceptance(policy.identity, policy.mandatory, std::move(evidence));
    bool complete = reported == policy.services && store.digest() == policy.identity.candidate;
    if (complete) {
        ContinuousPlay run = store.start();
        const DistributionPlan& network = run.plan().supply.network;
        complete = network.sites.size() == reported.size();
        for (const auto& [id, site] : network.sites)
            complete &= reported.contains(id);
    }
    std::set<ReportKey> optional;
    for (const auto& [key, row] : record.evidence)
        if (!policy.mandatory.contains(key))
            optional.insert(key);
    Verdict status = record.status;
    if (!complete && status == Verdict::Pass)
        status = Verdict::Unevaluated;
    return { status, std::move(record), std::move(optional), std::move(risks), policy.services, std::move(reported), complete };
}
}
