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
/// @brief Compare one complete supply reading.
/// @details No tolerance is applied to deterministic repeated dispatch.
/// @param a First observation.
/// @param b Second observation.
/// @return Whether all fields agree.
bool equalReading(const DistributionReading& a, const DistributionReading& b)
{
    return (a.requested == b.requested) && (a.delivered == b.delivered) && (a.reachable == b.reachable)
        && (a.shortfall == b.shortfall) && (a.pressure == b.pressure) && (a.band == b.band);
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
    return pipe.gain.has_value() && (*pipe.gain > 0) && pipe.power.has_value() && static_cast<bool>((*pipe.power))
        && d.power.contains(*pipe.power) && d.power.at(*pipe.power) && pipe.pump.enabled && pipe.pump.available
        && in.outage.pumps.insert(id).second;
}

/// @brief Raise demand.
/// @details Apply only a valid change to the selected interval.
/// @param d Distribution network configuration.
/// @param id Identity of the item being processed.
/// @param whole Input whole.
/// @param in Supply controls for this interval.
/// @param s Incident or calibration study parameters.
/// @return Whether the intervention changed the interval.
static bool raiseDemand(
    const DistributionPlan& d, const Id& id, const bool& whole, SupplyInterval& in, const IncidentStudy& s)
{
    if (!d.sites.contains(id) || !whole)
        return false;
    std::optional<Microlitres> prior = in.requests.contains(id) ? in.requests.at(id) : d.sites.at(id).request;
    if (!prior || (static_cast<Microlitres>(s.magnitude) <= *prior))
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
    if (!whole || !i.weather.depths.contains(id) || (i.weather.depths.at(id) >= static_cast<int64_t>(s.magnitude)))
        return false;
    i.weather.depths[id] = static_cast<int64_t>(s.magnitude);
    i.weather.basis      = EvidenceClass::Assumed;
    i.weather.source     = "commissioning";
    i.weather.revision   = "storm/1";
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
    return (std::ranges::any_of(plan.supply.feeds, [&](const PotableFeed& feed) {
        return (feed.port == id) && static_cast<bool>(feed.budget) && static_cast<bool>(feed.offer.limit)
            && static_cast<bool>(feed.offer.offered) && feed.offer.authorised && feed.offer.available;
    })) && in.outage.sources.insert(id).second;
}

/// @brief Mark one station off-duty when its power signal is live.
/// @details Inserts the station identity only when the signal exists and is active.
/// @param controls Collection control table for the target subsystem.
/// @param signal Power signal identity guarding the station.
/// @param id Station identity to disable.
/// @return True when the station was newly marked off-duty.
static bool switchStationOff(CollectionInput& controls, const Id& signal, const Id& id)
{
    return controls.power.contains(signal) && controls.power.at(signal) && controls.offDuty.insert(id).second;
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
    bool regional                    = s.kind == IncidentKind::Station;
    const CollectionPlan& collection = regional ? plan.transfer.stations : plan.foul.collection;
    if ((!regional && !plan.foul.authorisedLifts.contains(id)) || !collection.origins.contains(id))
        return false;
    const std::optional<TransferStation>& lift = collection.origins.at(id).lift;
    if (!lift || !lift->pipe.power || !lift->pipe.pump.enabled || !lift->pipe.pump.available)
        return false;
    const Id signal = *lift->pipe.power;
    if (regional)
        return switchStationOff(i.transfer, signal, id);
    return switchStationOff(i.collection, signal, id);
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
    if (pipe.condition.failed || !static_cast<bool>(pipe.opening) || in.outage.valves.contains(id))
        return false;
    if (s.kind == IncidentKind::Leak)
        return std::isfinite(s.magnitude) && (s.magnitude > pipe.condition.leakRate)
            && in.leaks.emplace(id, s.magnitude).second;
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
    const bool whole = std::isfinite(s.magnitude) && (s.magnitude > 0)
        && (orion::exactEqual(std::floor(s.magnitude), s.magnitude)) && (s.magnitude < 0x1p63);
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
    const Id id               = s.target;
    SupplyInterval& in        = i.supply;
    bool whole                = wholeMagnitude(s);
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
    if (store.digest().empty() || store.digest() != study.openingDigest || !static_cast<bool>(study.first)
        || (study.last < study.first) || (study.recoverBy <= study.last) || (study.recoverBy > study.inputs.size())
        || study.affected.empty() || study.controls.empty())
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
    if (a->weather.ledger != b->weather.ledger || a->foul.collection.received != b->foul.collection.received
        || a->treatment.stock != b->treatment.stock)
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
        recovered = (a->transit == base->transit) && (a->treatment.stock == base->treatment.stock);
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
static void checkRestoration(
    const IncidentStudy& study, Id id, const DistributionReading& row, const DistributionReading& ref, bool& recovered)
{
    if (study.affected.contains(id)
        && (!row.reachable || !ref.reachable || (row.delivered < ref.delivered) || (row.requested != ref.requested)))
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
static std::optional<bool> checkReadings(const ContinuousSnapshot& a, const ContinuousSnapshot& base,
    const ContinuousSnapshot& b, const IncidentStudy& study, bool& failure)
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
        if (!recovered) {
            result.recoveredAt.reset();
        } else if (!result.recoveredAt) {
            result.recoveredAt = tick;
        } else {
            // Keep the first recovery tick once already recovered.
        }
    }
}

/// @brief Grade incident.
/// @details Check the final uninterrupted recovery time.
/// @param result Accumulated results for the current operation.
/// @param failure Failure flag retained across intervals.
/// @param study Study inputs and evaluation criteria.
static void gradeIncident(IncidentTrace& result, bool failure, const IncidentStudy& study)
{
    result.status
        = failure || !result.recoveredAt || (*result.recoveredAt > study.recoverBy) ? Verdict::Fail : Verdict::Pass;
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
            uint64_t tick         = index + 1;
            ContinuousInput input = study.inputs[index];
            bool active           = (tick >= study.first) && (tick <= study.last);
            if (active && !intervene(plan, study, input))
                return result;
            ContinuousSnapshot base = normal.step(study.inputs[index]);
            ContinuousSnapshot a    = first.step(input);
            ContinuousSnapshot b    = second.step(input);
            result.reference[tick]  = base->supply.readings;
            result.samples[tick]    = a->supply.readings;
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
    require(!s.revision.empty() && !s.parameter.empty() && !s.units.empty() && !s.observationUnits.empty()
            && ((s.variable == "head") || (s.variable == "pressure") || (s.variable == "flow")),
        "Invalid calibration metadata");
    require(std::isfinite(s.lower) && std::isfinite(s.upper) && (s.lower <= s.upper) && std::isfinite(s.tolerance)
            && (s.tolerance >= 0) && s.candidates.contains(s.baseline),
        "Invalid calibration policy");
}

/// @brief Register observation.
/// @details Reserve the sample key and check site identity.
/// @param sample Input sample.
/// @param keys Registered record identities.
static void registerObservation(const CalibrationSample& sample, std::set<std::string>& keys)
{
    require(!sample.key.empty() && keys.insert(sample.key).second && !sample.provider.empty() && !sample.site.empty()
            && (sample.first < sample.end),
        "Invalid observation");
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
        decltype(windows.begin()) next        = windows.lower_bound(sample.first);
        require(((next == windows.end()) || (next->first >= sample.end))
                && ((next == windows.begin()) || (std::prev(next)->second <= sample.first)),
            "Overlapping source intervals");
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
    size_t fit                = 0;
    size_t validation         = 0;
    long double trainingSum   = 0;
    long double validationSum = 0;

    for (const CalibrationSample& sample : s.samples) {
        require(trial.predictions.contains(sample.key) && std::isfinite(trial.predictions.at(sample.key)),
            "Incomplete predictions");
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
    if (static_cast<bool>(validation))
        score.validation = static_cast<double>(validationSum / validation);
    if (static_cast<bool>(fit))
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
        require(!key.empty() && (trial.setting >= s.lower) && (trial.setting <= s.upper)
                && (trial.predictions.size() == keys.size()),
            "Invalid calibration trial");
        CalibrationScore& score = r.scores[key];

        accumulateResiduals(s, trial, score);
        if (score.fitting) {
            if (!r.selected || (score.fitting < r.scores.at(*r.selected).fitting))
                r.selected = key;
        }
    }
}

CalibrationReport calibrate(const CalibrationStudy& s)
{
    validateCalibration(s);
    CalibrationReport r;
    r.study                    = s;
    std::set<std::string> keys = indexSamples(s, r);
    scoreCandidates(s, keys, r);
    if (r.selected.has_value() && r.missing.empty()) {
        const CalibrationScore& best = r.scores.at(*r.selected);
        if (best.validation)
            r.status = *best.validation <= s.tolerance ? Verdict::Pass : Verdict::Fail;
    }
    return r;
}
}
