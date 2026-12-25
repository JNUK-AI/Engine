#include <algorithm>
#include <cmath>
#include <limits>
#include <orion/Potable.h>
#include <stdexcept>
#include <tuple>

namespace orion {
namespace {
/// @brief Enforce a potable study precondition.
/// @details Invalid input throws before publication.
/// @param valid Required predicate.
/// @param message Reason for rejection.
void require(bool valid, const char* message)
{
    if (!valid)
        throw std::invalid_argument(message);
}

/// @brief Validate evidence.
/// @details Check the provenance required for each kind of supply.
/// @param feed Input feed.
/// @param imported Input imported.
static void validateEvidence(const PotableFeed& feed, bool imported)
{
    size_t slash   = feed.reference.rfind('/');
    bool versioned = (slash != std::string::npos) && static_cast<bool>(slash) && (slash + 1 < feed.reference.size());
    require(feed.basis == EvidenceClass::Surveyed ? !feed.reference.empty()
                                                  : versioned
                && ((feed.basis == EvidenceClass::Inferred) || (imported && (feed.basis == EvidenceClass::Assumed))),
        "Missing feed evidence");
}

/// @brief Index the declared boundary portfolio.
/// @details Only imports can use an assumption. Rules and assumptions need revisions.
/// @param feeds Declared inputs.
/// @param potable Finished fluid.
/// @return Unique sources in identity order.
std::map<Id, PotableFeed> portfolio(const std::vector<PotableFeed>& feeds, const std::string& potable)
{
    std::map<Id, PotableFeed> result;
    for (const PotableFeed& feed : feeds) {
        const SupplyOffer& offer = feed.offer;
        require(static_cast<bool>(feed.port) && result.emplace(feed.port, feed).second, "Invalid feed identity");
        require((feed.budget >= 0) && (offer.limit >= 0) && (offer.offered >= 0), "Negative allowance");
        bool imported = offer.kind == SupplyKind::Import;
        require(!offer.fluid.empty()
                && (imported ? offer.fluid == potable
                             : (offer.kind == SupplyKind::Abstraction) && offer.fluid != potable),
            "Invalid feed class");
        validateEvidence(feed, imported);
    }
    return result;
}
}
/// @brief Rank routes by cost, source and incoming edge.
/// @details Positive costs place each predecessor strictly earlier.
using Rank = std::tuple<uint64_t, Id, std::string>;

/// @brief Index corridors.
/// @details Retain allowed potable corridors in the outgoing adjacency list.
/// @param study Study inputs and evaluation criteria.
/// @param edges Updated edges.
/// @param outgoing Updated outgoing.
static void indexCorridors(const MainStudy& study, std::map<std::string, const MainCorridor*>& edges,
    std::map<Id, std::vector<const MainCorridor*>>& outgoing)
{
    for (const MainCorridor& edge : study.edges) {
        require(static_cast<bool>(edge.from) && static_cast<bool>(edge.to) && (edge.from != edge.to)
                && static_cast<bool>(edge.cost) && !edge.fluid.empty() && !edge.key.empty()
                && edges.emplace(edge.key, &edge).second,
            "Invalid main corridor");
        if (edge.allowed && (edge.fluid == study.potable))
            outgoing[edge.from].push_back(&edge);
    }
}

/// @brief Route mains.
/// @details Expand the cheapest source and incoming edge first.
/// @param study Study inputs and evaluation criteria.
/// @tparam RelaxFn Callable for relax.
/// @param relax Input relax.
/// @param queue Updated queue.
/// @param best Input best.
/// @param outgoing Updated outgoing.
template <typename RelaxFn>
static void routeMains(const MainStudy& study, const RelaxFn& relax, std::set<std::pair<Rank, Id>>& queue,
    const std::map<Id, Rank>& best, std::map<Id, std::vector<const MainCorridor*>>& outgoing)
{
    for (const auto& [id, feed] : portfolio(study.feeds, study.potable)) {
        const SupplyOffer& offer = feed.offer;
        if ((offer.kind == SupplyKind::Import) && offer.available && offer.authorised && static_cast<bool>(offer.limit)
            && static_cast<bool>(offer.offered) && static_cast<bool>(feed.budget))
            relax(id, { 0, id, "" });
    }
    while (!queue.empty()) {
        auto [rank, node] = *queue.begin();
        queue.erase(queue.begin());
        if (rank != best.at(node))
            continue;
        const auto& [cost, source, key] = rank;
        for (const MainCorridor* edge : outgoing[node]) {
            if (edge->cost > std::numeric_limits<uint64_t>::max() - cost)
                throw std::overflow_error("Main cost overflow");
            relax(edge->to, { cost + edge->cost, source, edge->key });
        }
    }
}

/// @brief Load profile.
/// @details Combine demand and refill volumes with checked addition.
/// @param count Updated count.
/// @param load Input load.
/// @return Demand including refill in microlitres per interval.
static std::vector<Microlitres> loadProfile(size_t& count, const MainLoad& load)
{
    if (!static_cast<bool>(count))
        count = load.grants.size();
    require(static_cast<bool>(count) && (count == load.grants.size())
            && (load.refill.empty() || (count == load.refill.size())),
        "Inconsistent profile");
    std::vector<Microlitres> profile = load.grants;
    for (size_t i = 0; i < count; ++i) {
        Microlitres refill = load.refill.empty() ? 0 : load.refill[i];
        require((profile[i] >= 0) && (refill >= 0), "Negative main load");
        if (refill > std::numeric_limits<Microlitres>::max() - profile[i])
            throw std::overflow_error("Main load overflow");
        profile[i] += refill;
    }
    return profile;
}

/// @brief Size paths.
/// @details Propagate unsized main holds to dependent paths.
/// @param shares Input shares.
/// @param design Updated design.
/// @param study Study inputs and evaluation criteria.
static void sizePaths(const std::vector<MainShare>& shares, MainDesign& design, const MainStudy& study)
{
    if (!shares.empty())
        design.mains = sizeMains(shares, study.policy);
    for (const auto& [key, main] : design.mains)
        design.peakSlot[key]
            = static_cast<unsigned long>(std::ranges::max_element(main.volumes) - main.volumes.begin());
    for (auto& [load, path] : design.paths)
        for (const std::string& edge : path.edges)
            if (!design.mains.at(edge).bore.adequate) {
                path.hold = MainHold::Capacity;
                path.inadequate.insert(edge);
            }
}

MainDesign completeMains(const MainStudy& study)
{
    require(!study.zone.empty() && !study.potable.empty() && std::isfinite(study.policy.seconds)
            && (study.policy.seconds > 0),
        "Invalid study");

    std::map<Id, Rank> best;
    std::set<std::pair<Rank, Id>> queue;
    std::map<std::string, const MainCorridor*> edges;
    std::map<Id, std::vector<const MainCorridor*>> outgoing;
    indexCorridors(study, edges, outgoing);
    auto relax = [&](Id node, Rank rank) {
        if (!best.contains(node) || (rank < best.at(node))) {
            best[node] = rank;
            queue.emplace(rank, node);
        }
    };
    routeMains(study, relax, queue, best, outgoing);
    MainDesign design;
    std::vector<MainShare> shares;
    size_t count = 0;
    for (const MainLoad& load : study.loads) {
        require(!load.key.empty() && static_cast<bool>(load.site) && !design.paths.contains(load.key),
            "Invalid load identity");
        std::vector<Microlitres> profile = loadProfile(count, load);
        MainPath& path                   = design.paths[load.key];
        Id node                          = load.site;
        if (!best.contains(node)) {
            path.hold = best.empty() ? MainHold::NoFeed : MainHold::NoPath;
            continue;
        }
        path.source = std::get<1>(best.at(node));
        path.hold   = MainHold::None;
        while (node != *path.source) {
            const std::string& key   = std::get<2>(best.at(node));
            const MainCorridor& edge = *edges.at(key);
            path.edges.push_back(key);
            shares.push_back({ key, study.potable, study.zone, { { load.key, profile } }, edge.observed });
            node = edge.from;
        }
        std::ranges::reverse(path.edges);
    }
    sizePaths(shares, design, study);
    return design;
}
PotableSession::PotableSession(PotablePlan plan)
    : m_plan(std::move(plan))
    , m_network(open())
{
}
HydraulicNetwork PotableSession::open()
{
    DistributionPlan& d = m_plan.network;
    require(d.offers.empty(), "Duplicate boundary register");
    const BalanceProfile& b = d.balance;
    require(static_cast<bool>(b.iterations) && std::isfinite(b.volumeTolerance) && (b.volumeTolerance >= 0)
            && std::isfinite(b.headTolerance) && (b.headTolerance >= 0),
        "Invalid solve limits");
    m_feeds = portfolio(m_plan.feeds, d.potable);
    for (const auto& [id, feed] : m_feeds) {
        m_remaining[id] = feed.budget;
        d.offers[id]    = feed.offer;
    }
    validateDistribution(d);
    for (const auto& [id, floor] : m_plan.reserves)
        require(
            d.heads.contains(id) && !d.sites.contains(id) && !d.offers.contains(id) && (floor >= 0), "Invalid reserve");
    for (const UtilityNode& node : d.graph.nodes)
        if (m_plan.reserves.contains(node.id)) {
            require(node.fluidClass() == d.potable, "Invalid reserve class");
            d.heads.at(node.id).source = true;
        }
    WaterProcesses devices;
    devices.stages = d.stages;
    return HydraulicNetwork(d.graph, d.heads, d.pipes, devices);
}

/// @brief Validate overrides.
/// @details Reject unknown outage and interval override targets.
/// @param outage Unavailable network components.
/// @param d Distribution network configuration.
/// @param input Values supplied for the current operation.
static void validateOverrides(const DistributionOutage& outage, const DistributionPlan& d, const SupplyInterval& input)
{
    for (Id id : outage.sources)
        require(d.offers.contains(id), "Unknown source");
    for (Id id : outage.pumps)
        require(d.pipes.contains(id) && d.pipes.at(id).gain.has_value(), "Unknown pump");
    for (Id id : outage.valves)
        require(d.pipes.contains(id), "Unknown valve");
    for (const auto& [id, value] : input.offers)
        require(d.offers.contains(id) && (value >= 0), "Invalid offer");
    for (const auto& [id, value] : input.requests)
        require(d.sites.contains(id) && (!value || (*value >= 0)), "Invalid demand");
}

std::set<Id> PotableSession::prepareSources(const DistributionPlan& d, const SupplyInterval& input,
    const DistributionOutage& outage, HydraulicCommands& commands) const
{
    std::set<Id> isolated;
    for (const auto& [id, base] : d.offers) {
        SupplyOffer& offer = commands.boundaries[id] = base;
        if (input.offers.contains(id))
            offer.offered = input.offers.at(id);
        offer.limit = std::min(offer.limit, m_remaining.at(id));
        offer.available
            = offer.available && offer.authorised && (*d.heads.at(id).source) && !outage.sources.contains(id);
        if (!offer.available)
            isolated.insert(id);
        commands.sources[id] = offer.available
            && ((static_cast<bool>(offer.offered) && static_cast<bool>(offer.limit)) || (m_network.stock(id) > 0));
    }
    for (const auto& [id, floor] : m_plan.reserves)
        commands.sources[id] = m_network.stock(id) > 0;

    return isolated;
}

/// @brief Prepare links.
/// @details Apply isolation and pump availability before enabling stages.
/// @param d Distribution network configuration.
/// @param input Values supplied for the current operation.
/// @param commands Control requests for this tick.
/// @param isolated Input isolated.
/// @param outage Unavailable network components.
static void prepareLinks(const DistributionPlan& d, const SupplyInterval& input, HydraulicCommands& commands,
    const std::set<Id>& isolated, const DistributionOutage& outage)
{
    for (const UtilityLink& link : d.graph.links) {
        const PipeProfile& pipe = d.pipes.at(link.id);
        PipeCondition condition = pipe.condition;
        if (input.leaks.contains(link.id))
            condition.leakRate = input.leaks.at(link.id);
        commands.conditions[link.id] = condition;
        commands.openings[link.id]
            = isolated.contains(link.from) || isolated.contains(link.to) || outage.valves.contains(link.id)
            ? 0
            : pipe.opening;
        if (pipe.gain) {
            commands.pumps[link.id] = pipe.pump;
            if (outage.pumps.contains(link.id))
                commands.pumps[link.id].available = false;
        }
    }
    for (const auto& [id, stage] : d.stages)
        commands.stages[id] = stage.enabled && !isolated.contains(stage.from) && !isolated.contains(stage.to);
}

void PotableSession::recordInterval(const DistributionPlan& d, const HydraulicNetwork& next, PotableFrame& frame) const
{
    frame.hydraulics = next.last();
    frame.tick       = next.snapshot()->step;
    frame.remaining  = m_remaining;
    for (auto& [id, value] : frame.remaining)
        value -= frame.hydraulics.input.at(id).accepted;
    for (const auto& [id, head] : d.heads)
        frame.stock[id] = next.stock(id);
    for (const auto& [id, floor] : m_plan.reserves)
        frame.reserveDeficit[id] = std::max<Microlitres>(0, floor - next.stock(id));
    for (auto& [id, reading] : frame.readings) {
        const DistributionSite& site = d.sites.at(id);
        reading.reachable            = frame.hydraulics.connected.at(id);
        if (reading.requested) {
            reading.delivered = frame.hydraulics.delivery.at(id).accepted;
            reading.shortfall = *reading.requested - *reading.delivered;
        }
        double pressure  = next.pressure(id);
        reading.pressure = pressure;
        reading.band     = pressure < site.minimum ? PressureBand::Low
            : pressure > site.maximum              ? PressureBand::High
                                                   : PressureBand::Within;
    }
}

PotableFrame PotableSession::step(const SupplyInterval& input)
{
    const DistributionPlan& d        = m_plan.network;
    const DistributionOutage& outage = input.outage;
    validateOverrides(outage, d, input);
    HydraulicCommands commands;
    commands.power = d.power;
    for (const auto& [id, rate] : input.leaks)
        require(d.pipes.contains(id) && std::isfinite(rate) && (rate >= 0), "Invalid leak override");
    std::set<Id> isolated = prepareSources(d, input, outage, commands);
    prepareLinks(d, input, commands, isolated, outage);
    PotableFrame frame;
    for (const auto& [id, site] : d.sites) {
        DistributionReading& reading = frame.readings[id];
        reading.requested            = input.requests.contains(id) ? input.requests.at(id) : site.request;
        if (reading.requested)
            commands.demand[id] = *reading.requested;
    }
    HydraulicNetwork next = m_network;
    if (d.balance.changes.empty()) {
        next.step(commands);
        frame.balance.status = SolveStatus::Converged;
        frame.balance.trials = 1;
    } else {
        frame.balance = balanceStep(next, d.balance, commands);
        if (frame.balance.status != SolveStatus::Converged) {
            frame.readings.clear();
            return frame;
        }
    }
    recordInterval(d, next, frame);
    m_remaining = frame.remaining;
    m_network   = std::move(next);
    return frame;
}
namespace {
/// @brief Apply one candidate to an independent opening.
/// @details Storage edits are confined to declared internal reserves.
/// @param plan Independent base plan.
/// @param choice Named control and design overrides.
/// @return Validated session before any dispatch.
PotableSession candidate(PotablePlan plan, const PotableChoice& choice)
{
    DistributionPlan& d = plan.network;
    for (const auto& [id, value] : choice.heads) {
        require(d.heads.contains(id), "Unknown head");
        d.heads.at(id).base = value;
    }
    for (const auto& [id, value] : choice.storage)
        require(plan.reserves.contains(id), "Unknown storage");
    for (UtilityNode& node : d.graph.nodes)
        if (choice.storage.contains(node.id)) {
            node.initial  = choice.storage.at(node.id).initial;
            node.capacity = choice.storage.at(node.id).capacity;
        }
    for (const auto& [id, value] : choice.openings) {
        require(d.pipes.contains(id), "Unknown valve");
        d.pipes.at(id).opening = value;
    }
    for (const auto& [id, value] : choice.gains) {
        require(d.pipes.contains(id) && d.pipes.at(id).gain.has_value(), "Unknown boost");
        d.pipes.at(id).gain = value;
    }
    return PotableSession(std::move(plan));
}
}

/// @brief Record deficits.
/// @details Collect missing requests, unmet deliveries and reserve deficits.
/// @param frame Frame for the current operation.
/// @param attempt Updated attempt.
static void recordDeficits(const PotableFrame& frame, PotableAttempt& attempt)
{
    for (const auto& [id, reading] : frame.readings) {
        if (!reading.requested) {
            attempt.unknown.insert(id);
        } else if (*reading.requested > 0) {
            if (reading.band != PressureBand::Within)
                attempt.pressure.insert(id);
            if (!reading.reachable || static_cast<bool>((*reading.shortfall)))
                attempt.shortfall.insert(id);
        } else {
            // Zero demand requires no pressure or shortfall check.
        }
    }
    for (const auto& [id, deficit] : frame.reserveDeficit)
        if (static_cast<bool>(deficit))
            attempt.depleted.insert(id);
}

/// @brief Reject deficits.
/// @details Stop at the first incomplete or infeasible interval.
/// @param attempt Updated attempt.
/// @param frames Input frames.
/// @param result Accumulated results for the current operation.
/// @return Whether recording captured the first deficient interval.
static bool rejectDeficits(
    PotableAttempt& attempt, const std::vector<PotableFrame>& frames, PotableSearchResult& result)
{
    if (!attempt.pressure.empty() || !attempt.shortfall.empty() || !attempt.depleted.empty()
        || !attempt.unknown.empty()) {
        attempt.interval = frames.size() + 1;
        if (!attempt.unknown.empty() && attempt.pressure.empty() && attempt.shortfall.empty()
            && attempt.depleted.empty() && (result.status != PotableStatus::Nonconverged))
            result.status = PotableStatus::Incomplete;
        return true;
    }
    return false;
}

PotableSearchResult balancePotable(const PotablePlan& plan, const std::vector<PotableChoice>& choices,
    const std::vector<SupplyInterval>& schedule, size_t limit)
{
    require(static_cast<bool>(limit) && !choices.empty() && !schedule.empty(), "Empty potable search");
    PotableSearchResult result;
    std::set<std::string> seen;
    for (const PotableChoice& choice : choices) {
        if (result.attempts.size() == limit) {
            result.status = PotableStatus::Exhausted;
            break;
        }
        require(!choice.key.empty(), "Unnamed candidate");
        if (!seen.insert(choice.key).second) {
            result.status = PotableStatus::Cycle;
            break;
        }
        PotableSession session = candidate(plan, choice);
        std::vector<PotableFrame> frames;
        PotableAttempt& attempt = result.attempts.emplace_back(choice.key);
        for (const SupplyInterval& interval : schedule) {
            PotableFrame frame = session.step(interval);
            attempt.balance    = frame.balance;
            if (frame.balance.status != SolveStatus::Converged) {
                attempt.interval = frames.size() + 1;
                result.status    = PotableStatus::Nonconverged;
                break;
            }
            recordDeficits(frame, attempt);
            if (rejectDeficits(attempt, frames, result))
                break;
            frames.push_back(std::move(frame));
        }
        if (!static_cast<bool>(attempt.interval)) {
            result.frames   = std::move(frames);
            result.accepted = choice;
            result.status   = PotableStatus::Feasible;
            break;
        }
    }
    return result;
}
}
