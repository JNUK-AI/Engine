#include <algorithm>
#include <cmath>
#include <orion/Collection.h>
#include <stdexcept>

namespace orion {
namespace {
/// @brief Check one declaration before publication.
/// @details Throws invalid_argument on violation.
/// @param valid Required condition.
/// @param message Diagnostic.
void require(bool valid, const char* message)
{
    if (!valid)
        throw std::invalid_argument(message);
}
/// @brief Test a sanitary class.
/// @details Surface-only routes cannot receive sewage.
/// @param classes Project keys.
/// @param fluid Requested class.
/// @return Whether the class is sanitary.
bool sanitary(const SewerClasses& classes, const std::string& fluid)
{
    return (fluid == classes.foul) || (fluid == classes.combined);
}
/// @brief Check and index all alternatives.
/// @details Reject bad costs even on disabled reaches.
/// @param network Source map, which must outlive the index.
/// @return Stable link order with borrowed records.
std::map<Id, const CollectorArc*> indexArcs(const CollectorMap& network)
{
    network.classes.validate();
    std::map<Id, const CollectorArc*> arcs;
    for (const CollectorArc& arc : network.arcs) {
        require((arc.from != arc.to) && std::isfinite(arc.cost) && (arc.cost >= 0) && arcs.emplace(arc.id, &arc).second,
            "Invalid collector arc");
        require(
            sanitary(network.classes, arc.fluid) || (arc.fluid == network.classes.surface), "Unknown corridor class");
    }
    for (const auto& [id, fluid] : network.terminals)
        require(sanitary(network.classes, fluid) || (fluid == network.classes.surface), "Unknown terminal class");
    return arcs;
}
}

/// @brief Eligible arcs.
/// @details Keep permitted downstream links of the requested class.
/// @param network Network under evaluation.
/// @param fluid Input fluid.
/// @param upstream Input upstream.
/// @return Outgoing arcs borrowing the collector network.
static std::map<Id, std::vector<const CollectorArc*>> eligibleArcs(
    const CollectorMap& network, const std::string& fluid, const std::set<Id>& upstream)
{
    std::map<Id, std::vector<const CollectorArc*>> outgoing;
    for (const auto& [id, arc] : indexArcs(network))
        if (arc->permitted && (arc->fluid == fluid) && !upstream.contains(arc->to))
            outgoing[arc->from].push_back(arc);
    return outgoing;
}

CollectorExtension extendCollector(
    const CollectorMap& network, Id start, const std::string& fluid, size_t limit, const std::set<Id>& upstream)
{
    require(static_cast<bool>(limit) && sanitary(network.classes, fluid) && !upstream.contains(start),
        "Invalid collector search");
    std::map<Id, std::vector<const CollectorArc*>> outgoing = eligibleArcs(network, fluid, upstream);
    CollectorExtension result;
    std::set<std::pair<double, Id>> frontier { { 0, start } };
    std::map<Id, double> best { { start, 0 } };
    std::map<Id, const CollectorArc*> previous;
    while (!frontier.empty()) {
        if (result.settled == limit) {
            result.status = ExtensionStatus::Exhausted;
            return result;
        }
        auto [cost, node] = *frontier.begin();
        frontier.erase(frontier.begin());
        ++result.settled;
        if (network.terminals.contains(node)) {
            if (network.terminals.at(node) != fluid)
                continue;
            result.status   = ExtensionStatus::Complete;
            result.terminal = node;
            result.cost     = cost;
            while (node != start) {
                const CollectorArc& arc = *previous.at(node);
                result.path.push_back(arc.id);
                node = arc.from;
            }
            std::ranges::reverse(result.path);
            return result;
        }
        for (const CollectorArc* arc : outgoing[node]) {
            double candidate = cost + arc->cost;
            if (!std::isfinite(candidate))
                throw std::overflow_error("Collector cost overflow");
            decltype(best.begin()) it = best.find(arc->to);
            if (it != best.end()) {
                if (it->second <= candidate)
                    continue;
                frontier.erase({ it->second, arc->to });
            }
            best[arc->to]     = candidate;
            previous[arc->to] = arc;
            frontier.emplace(candidate, arc->to);
        }
    }
    return result;
}

namespace {
/// @brief Construct an isolated rising-main trial.
/// @details Hydraulic validation enforces level, design head, rating, class and power constraints. Only committed
/// admissions later debit the real well.
/// @param origin Validated path with a proposed station.
/// @param receiver Immediate downstream junction.
/// @param opening Current stock in microlitres.
/// @param latch Previously dispatched level command, when present.
/// @param duty Permit operation this tick.
/// @return Disposable two-port hydraulic network.
HydraulicNetwork liftTrial(
    const CollectionOrigin& origin, Id receiver, Microlitres opening, std::optional<bool> latch, bool duty)
{
    const TransferStation& lift = *origin.lift;
    UtilityNode well            = origin.store;
    well.initial                = opening;
    UtilityNode sink { receiver, lift.outlet, well.service, 0, std::numeric_limits<Microlitres>::max(), well.fluid };
    Id link          = origin.path.front();
    PipeProfile pipe = lift.pipe;
    if (latch)
        pipe.rising->running = *latch;
    pipe.pump.enabled = pipe.pump.enabled && duty;
    return HydraulicNetwork({ { well, sink }, { { link, well.id, receiver, { } } } },
        { { well.id, { well.position.y } }, { receiver, { sink.position.y } } }, { { link, pipe } });
}

/// @brief Validate collector lift.
/// @details Exercise the configured station against the receiving network.
/// @param origin Reference origin.
/// @param network Network under evaluation.
/// @param arcs Input arcs.
static void validateCollectorLift(
    const CollectionOrigin& origin, const CollectorMap& network, const std::map<Id, const CollectorArc*>& arcs)
{
    if (origin.lift) {
        const TransferStation& lift = *origin.lift;
        require(lift.site && lift.receiver && !origin.path.empty() && lift.pipe.rising.has_value()
                && (orion::exactEqual(lift.pipe.condition.leakRate, 0)),
            "Ineligible transfer station");
        const SewerClasses& classes = lift.pipe.rising->classes;
        require((classes.foul == network.classes.foul) && (classes.combined == network.classes.combined)
                && (classes.surface == network.classes.surface),
            "Inconsistent transfer classes");
        static_cast<void>(liftTrial(origin, arcs.at(origin.path.front())->to, origin.store.initial, { }, true));
    }
}

/// @brief Resolve a complete path in the declared class.
/// @details Intermediate terminals, cycles and unpermitted links are invalid.
/// @param plan Shared graph and equipment.
/// @param origin One store with a fixed route.
/// @param arcs Index borrowed from the plan.
/// @return Admitted terminal identity.
Id destination(
    const CollectionPlan& plan, const CollectionOrigin& origin, const std::map<Id, const CollectorArc*>& arcs)
{
    const CollectorMap& network = plan.network;
    const std::string& fluid    = origin.store.fluidClass();
    require(sanitary(network.classes, fluid), "Non-sanitary collection origin");
    static_cast<void>(UtilityNetwork({ { origin.store }, { } }));
    Id node = origin.store.id;
    std::set<Id> visited { node };
    for (Id link : origin.path) {
        require(arcs.contains(link) && !network.terminals.contains(node), "Incomplete collector route");
        const CollectorArc& arc = *arcs.at(link);
        require(arc.permitted && (arc.from == node) && (arc.fluid == fluid) && visited.insert(arc.to).second,
            "Invalid collector route");
        node = arc.to;
    }
    require(network.terminals.contains(node) && (network.terminals.at(node) == fluid), "Ineligible collector terminal");
    if (origin.relief)
        require(plan.outlets.contains(*origin.relief) && (plan.outlets.at(*origin.relief).fluid == fluid),
            "Incompatible sewer surcharge");
    validateCollectorLift(origin, network, arcs);
    return node;
}
}

CollectionSession::CollectionSession(CollectionPlan plan)
    : m_plan(std::move(plan))
{
    std::map<Id, const CollectorArc*> arcs = indexArcs(m_plan.network);
    for (const auto& [id, outlet] : m_plan.outlets)
        require(sanitary(m_plan.network.classes, outlet.fluid) && (outlet.amount >= 0), "Invalid collection relief");
    std::map<Id, size_t> uses;
    for (const auto& [id, origin] : m_plan.origins) {
        for (Id link : origin.path)
            ++uses[link];
    }
    for (const auto& [id, origin] : m_plan.origins) {
        m_terminals[id] = destination(m_plan, origin, arcs);
        if (origin.lift) {
            require(uses.at(origin.path.front()) == 1, "Shared path bypasses rising main controls");
            m_receivers[id] = arcs.at(origin.path.front())->to;
        }
    }
    for (const auto& [id, arc] : arcs)
        m_links.insert(id);
}

/// @brief Check collection budgets.
/// @details Reject unknown or negative allowances and initialise receiver totals.
/// @param input Values supplied for the current operation.
/// @param links Input links.
/// @param plan Configuration and topology for this operation.
/// @param next Updated next.
static void checkCollectionBudgets(
    const CollectionInput& input, const std::set<Id>& links, const CollectionPlan& plan, CollectionSlot& next)
{
    for (const auto& [id, amount] : input.links)
        require(links.contains(id) && (amount >= 0), "Invalid collector link budget");
    for (const auto& [id, amount] : input.terminals) {
        require(plan.network.terminals.contains(id) && (amount >= 0), "Invalid collection receiver budget");
        next.received[id] = 0;
    }
}

/// @brief Check collection inflows.
/// @details Validate fluid classes, overflow space and duty identifiers.
/// @param input Values supplied for the current operation.
/// @param plan Configuration and topology for this operation.
/// @param receivers Input receivers.
/// @param next Updated next.
static void checkCollectionInflows(
    const CollectionInput& input, const CollectionPlan& plan, const std::map<Id, Id>& receivers, CollectionSlot& next)
{
    for (const auto& [id, volume] : input.incoming)
        require(plan.origins.contains(id) && (volume.amount >= 0)
                && (volume.fluid == plan.origins.at(id).store.fluidClass()),
            "Invalid incoming sewage");
    for (const auto& [id, room] : input.outletRoom)
        require(plan.outlets.contains(id) && (room >= 0), "Invalid relief room");
    for (Id id : input.offDuty)
        require(receivers.contains(id), "Unknown transfer duty");
    for (const auto& [id, outlet] : plan.outlets)
        next.surcharge[id] = 0;
}

/// @brief Reserve collection path.
/// @details Only deduct the volume admitted at every link and terminal.
/// @param input Values supplied for the current operation.
/// @param b Second operand.
/// @param next Updated next.
/// @param offer Input offer.
/// @param origin Reference origin.
static void reserveCollectionPath(const CollectionInput& input, CollectionBalance& b, CollectionSlot& next,
    const Microlitres& offer, const CollectionOrigin& origin)
{
    require(input.terminals.contains(b.terminal), "Missing receiver limit");
    Microlitres& remaining = next.remainingTerminals.at(b.terminal);
    b.admitted             = std::min(offer, remaining);
    for (Id link : origin.path) {
        require(input.links.contains(link), "Missing collector limit");
        b.admitted = std::min(b.admitted, next.remainingLinks.at(link));
    }
    // Reserve only the end-to-end grant. A later bottleneck cannot consume earlier capacity.
    for (Id link : origin.path)
        next.remainingLinks.at(link) -= b.admitted;
    remaining -= b.admitted;
    next.received.at(b.terminal) += b.admitted;
    b.excess = offer - b.admitted;
}

const CollectionSlot& CollectionSession::step(const CollectionInput& input)
{
    if (m_last.tick == std::numeric_limits<std::uint64_t>::max())
        throw std::overflow_error("Collection tick overflow");
    CollectionSlot next;
    next.tick               = m_last.tick + 1;
    next.remainingLinks     = input.links;
    next.remainingTerminals = input.terminals;
    checkCollectionBudgets(input, m_links, m_plan, next);
    checkCollectionInflows(input, m_plan, m_receivers, next);
    for (const auto& [id, origin] : m_plan.origins) {
        CollectionBalance& b = next.balances[id];
        b.fluid              = origin.store.fluidClass();
        b.terminal           = m_terminals.at(id);
        b.opening            = static_cast<bool>(m_last.tick) ? m_last.balances.at(id).closing : origin.store.initial;
        Microlitres offer    = b.opening;
        if (origin.lift) {
            std::optional<bool> latch
                = static_cast<bool>(m_last.tick) ? m_last.balances.at(id).levelCall : std::nullopt;
            HydraulicNetwork trial
                = liftTrial(origin, m_receivers.at(id), b.opening, latch, !input.offDuty.contains(id));
            HydraulicCommands commands;
            commands.power                = input.power;
            const HydraulicResult& result = trial.step(commands);
            Id link                       = origin.path.front();
            b.levelCall                   = result.liftRunning.at(link);
            offer                         = result.flow.at(link).accepted;
        }
        b.blocked = b.opening - offer;
        reserveCollectionPath(input, b, next, offer, origin);
        b.closing = b.opening - b.admitted;
        if (input.incoming.contains(id))
            b.incoming = input.incoming.at(id).amount;
        Microlitres stored = std::min(b.incoming, origin.store.capacity - b.closing);
        b.closing += stored;
        b.rejected = b.incoming - stored;
        if (origin.relief) {
            Microlitres& routed = next.surcharge.at(*origin.relief);
            Microlitres limit   = m_plan.outlets.at(*origin.relief).amount;
            if (input.outletRoom.contains(*origin.relief))
                limit = std::min(limit, input.outletRoom.at(*origin.relief));
            b.surcharged = std::min(b.rejected, limit - routed);
            routed += b.surcharged;
            b.rejected -= b.surcharged;
        }
    }
    m_last = std::move(next);
    return m_last;
}
}
