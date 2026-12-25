#include <algorithm>
#include <cmath>
#include <orion/Storm.h>
#include <stdexcept>

namespace orion {
namespace {
/// @brief Combine nonnegative volumes safely.
/// @details Throws overflow_error for a sum outside the volume domain.
/// @param a First volume in microlitres.
/// @param b Second volume in microlitres.
/// @return Exact total.
Microlitres sumWater(Microlitres a, Microlitres b)
{
    if ((a < 0) || (b < 0) || (b > std::numeric_limits<Microlitres>::max() - a))
        throw std::overflow_error("Storm volume out of range");
    return a + b;
}

/// @brief Storm links.
/// @details Connect unblocked seams at equal levels and reject contradictory entries.
/// @param plan Configuration and topology for this operation.
/// @return Links between compatible runoff patches.
static std::vector<std::pair<Id, Id>> stormLinks(const StormPlan& plan)
{
    std::map<std::pair<Id, Id>, bool> seams;
    std::vector<std::pair<Id, Id>> edges;
    for (const StormEdge& edge : plan.edges) {
        const StormPatch& a = plan.patches.at(edge.first);
        const StormPatch& b = plan.patches.at(edge.second);
        auto [it, added]    = seams.emplace(std::minmax(edge.first, edge.second), edge.blocked);
        if ((edge.first == edge.second) || (it->second != edge.blocked))
            throw std::invalid_argument("Invalid storm seam");
        if (added && !edge.blocked && (a.level == b.level))
            edges.push_back(it->first);
    }
    return edges;
}

/// @brief Compile exposed patch identities and admissible flow paths.
/// @details Projected pieces must already be disjoint. Reject ambiguous ownership,
/// mismatched areas and contradictory barrier declarations.
/// @param plan Immutable project inputs.
/// @param owners Empty set populated with the highest patch of each footprint.
/// @return Dry routed field.
FloodField stormField(const StormPlan& plan, std::set<Id>& owners)
{
    plan.classes.validate();
    if (plan.patches.empty())
        throw std::invalid_argument("Missing storm patches");
    std::map<Id, DrainageCell> cells;
    std::map<Id, Id> highest;
    std::set<Id> ties;
    std::set<Id> exits;
    for (const auto& [id, patch] : plan.patches) {
        const DrainageCell& cell = patch.terrain;
        cells.emplace(id, cell);
        if (cell.target == DrainTarget::Exit)
            exits.insert(id);
        auto [entry, inserted] = highest.emplace(patch.footprint, id);
        if (inserted)
            continue;
        const DrainageCell& top = cells.at(entry->second);
        if (top.area != cell.area)
            throw std::invalid_argument("Inconsistent storm footprint area");
        if (cell.elevation > top.elevation) {
            entry->second = id;
            ties.erase(patch.footprint);
        } else if (orion::exactEqual(cell.elevation, top.elevation)) {
            ties.insert(patch.footprint);
        } else {
            // Lower overlapping patches remain beneath the current owner.
        }
    }
    if (!ties.empty() || exits != plan.exits)
        throw std::invalid_argument("Ambiguous rain ownership or exit mask");
    for (const auto& [footprint, id] : highest)
        owners.insert(id);
    std::vector<std::pair<Id, Id>> edges = stormLinks(plan);
    return FloodField(std::move(cells), edges, plan.classes.surface);
}
}

StormSession::StormSession(const StormPlan& plan)
    : m_field(stormField(plan, m_owners))
    , m_network({ plan.ports, { } })
    , m_classes(plan.classes)
    , m_returns(plan.returns)
{
    for (const UtilityNode& port : plan.ports) {
        if (port.fluidClass() != m_classes.surface && port.fluidClass() != m_classes.combined)
            throw std::invalid_argument("Invalid storm port class");
        m_ledger.openingPorts = sumWater(m_ledger.openingPorts, port.initial);
    }
    m_ledger.closingPorts = m_ledger.openingPorts;
    for (const auto& [id, inlet] : plan.inlets) {
        if (!inlet.commissioned)
            continue;
        m_network.node(inlet.port);
        if ((plan.patches.at(inlet.cell).terrain.target != DrainTarget::Inlet) || (inlet.rating <= 0)
            || ((inlet.basis != EvidenceClass::Surveyed) && (inlet.basis != EvidenceClass::Inferred)))
            throw std::invalid_argument("Invalid commissioned inlet");
        m_inlets.emplace(id, inlet);
    }
    for (const auto& [id, route] : m_returns) {
        m_network.node(route.port);
        if (plan.patches.at(route.cell).terrain.target == DrainTarget::Exit)
            throw std::invalid_argument("Cannot return to storm exit");
    }
}

bool StormLedger::balanced() const
{
    if (std::min({ openingSurface, openingPorts, precipitation, infiltrated, retained, mobile, closingPorts,
            combinedCapture })
        < 0)
        return false;
    Microlitres sources  = sumWater(openingSurface, precipitation);
    Microlitres sinks    = sumWater(sumWater(retained, mobile), infiltrated);
    Microlitres receipts = openingPorts;
    Microlitres releases = closingPorts;
    for (const auto& [id, amount] : captures) {
        if (amount < 0)
            return false;
        sinks    = sumWater(sinks, amount);
        receipts = sumWater(receipts, amount);
    }
    for (const auto& [id, amount] : returned) {
        if (amount < 0)
            return false;
        sources  = sumWater(sources, amount);
        releases = sumWater(releases, amount);
    }
    for (const auto& [id, amount] : exports) {
        if (amount < 0)
            return false;
        sinks = sumWater(sinks, amount);
    }
    return (sources == sinks) && (receipts == releases) && (combinedCapture <= receipts - openingPorts);
}

StormLedger StormSession::close()
{
    StormLedger next;
    next.openingSurface = sumWater(m_ledger.retained, m_ledger.mobile);
    next.openingPorts   = m_ledger.closingPorts;
    next.closingPorts   = m_ledger.closingPorts;
    next.retained       = m_ledger.retained;
    next.mobile         = m_ledger.mobile;
    std::swap(next, m_ledger);
    return next;
}

void StormSession::reconnect(FloodField field)
{
    m_quiet = false;
    field.m_balances.swap(m_field.m_balances);
    m_field = std::move(field);
}

const StormLedger& StormSession::step(const StormInput& input)
{
    return dispatch(input, false);
}

std::map<Id, std::int64_t> StormSession::rainDepths(const StormInput& input) const
{
    std::map<Id, std::int64_t> depths;
    size_t expected = 0;
    for (Id id : m_field.m_active) {
        if (!m_owners.contains(id))
            continue;
        ++expected;
        decltype(input.live.begin()) live         = input.live.find(id);
        decltype(input.scenario.begin()) scenario = input.scenario.find(id);
        if ((live == input.live.end()) == (scenario == input.scenario.end()))
            throw std::invalid_argument("Expected one rain source");
        std::int64_t depth = live != input.live.end() ? live->second : scenario->second;
        if (static_cast<bool>(depth))
            depths.emplace(id, depth);
    }
    if (expected != input.live.size() + input.scenario.size())
        throw std::invalid_argument("Inactive or covered rain source");

    return depths;
}

void StormSession::routeRecession(std::map<Id, FloodField::Balance>& pending, StormLedger& next, bool& quiet)
{
    for (Id id : m_field.m_active) {
        std::optional<Id> sink = m_field.destination(id);
        if (!sink)
            continue;
        bool exporting = m_field.m_cells.at(*sink).target == DrainTarget::Exit;
        if (!exporting && (id == *sink))
            continue;
        Microlitres amount = m_field.stock(id, m_classes.surface);
        if (!static_cast<bool>(amount))
            continue;
        quiet                       = false;
        FloodField::Balance& source = m_field.stage(pending, id);
        source.mobile.at(m_classes.surface) -= amount;
        source.total -= amount;
        if (exporting)
            next.exports[*sink] = sumWater(next.exports[*sink], amount);
        else {
            FloodField::Balance& target = m_field.stage(pending, *sink);
            target.total                = sumWater(target.total, amount);
            target.mobile[m_classes.surface] += amount;
        }
    }
}

void StormSession::captureRunoff(const StormInput& input, UtilityBatch& batch,
    std::map<Id, FloodField::Balance>& pending, StormLedger& next, bool& quiet)
{
    for (const auto& [id, inlet] : m_inlets) {
        if (input.closed.contains(id) || !m_field.m_active.contains(inlet.cell))
            continue;
        const UtilityNode& port   = m_network.node(inlet.port);
        UtilityExchange& exchange = batch.external[inlet.port];
        FloodField::Balance& cell = m_field.stage(pending, inlet.cell);
        Microlitres limit         = std::min(inlet.rating, port.capacity - stock(inlet.port) - exchange.input);
        Microlitres& runoff       = cell.mobile[m_classes.surface];
        Microlitres amount        = std::min(limit, runoff);
        runoff -= amount;
        if (port.fluidClass() == m_classes.combined) {
            next.combinedCapture = sumWater(next.combinedCapture, amount);
            Microlitres& mixed   = cell.mobile[m_classes.combined];
            Microlitres extra    = std::min(limit - amount, mixed);
            mixed -= extra;
            amount += extra;
        }
        quiet = quiet && !static_cast<bool>(amount);
        cell.total -= amount;
        exchange.input += amount;
        exchange.inputClass = port.fluidClass();
        next.captures[id]   = sumWater(next.captures[id], amount);
    }
}

void StormSession::returnSurcharge(
    const StormInput& input, UtilityBatch& batch, std::map<Id, FloodField::Balance>& pending, StormLedger& next)
{
    // Restrict returns to opening stock. Pending captures cannot fund a return.
    for (const auto& [id, request] : input.returns) {
        const StormReturn& route = m_returns.at(id);
        if (request < 0)
            throw std::invalid_argument("Negative storm return");
        Microlitres& accepted = next.returned[id];
        if (!m_field.m_active.contains(route.cell))
            continue;
        FloodField::Balance& cell = m_field.stage(pending, route.cell);
        UtilityExchange& exchange = batch.external[route.port];
        Microlitres room          = std::max<Microlitres>(0, m_field.m_cells.at(route.cell).returnLimit - cell.total);
        Microlitres amount        = std::min({ request, stock(route.port) - exchange.discharge, room });
        cell.mobile[m_network.node(route.port).fluidClass()] += amount;
        cell.total += amount;
        exchange.discharge += amount;
        accepted = sumWater(accepted, amount);
    }
}

const StormLedger& StormSession::dispatch(const StormInput& input, bool recession)
{
    if (m_ledger.ticks == std::numeric_limits<std::uint64_t>::max())
        throw std::overflow_error("Storm tick overflow");
    for (Id id : input.closed)
        m_inlets.at(id);
    std::map<Id, std::int64_t> depths = rainDepths(input);

    StormLedger next = m_ledger;
    ++next.ticks;
    std::map<Id, FloodField::Balance> pending;
    RunoffReport rain  = m_field.stageRain(depths, pending);
    next.precipitation = sumWater(next.precipitation, rain.precipitation);
    next.infiltrated   = sumWater(next.infiltrated, rain.infiltrated);
    next.retained      = sumWater(next.retained, rain.retained);
    for (const auto& [id, amount] : rain.exports)
        next.exports[id] = sumWater(next.exports[id], amount);

    bool quiet = recession && depths.empty() && input.returns.empty();
    if (recession)
        routeRecession(pending, next, quiet);

    UtilityBatch batch;
    captureRunoff(input, batch, pending, next, quiet);

    returnSurcharge(input, batch, pending, next);

    // Reconcile changes to actual cell balances, including previously unloaded sinks.
    for (const auto& [id, cell] : pending) {
        const FloodField::Balance& before = m_field.m_balances.at(id);
        next.mobile -= before.total - before.held;
    }
    for (const auto& [id, cell] : pending)
        next.mobile = sumWater(next.mobile, cell.total - cell.held);
    for (const auto& [id, exchange] : batch.external)
        next.closingPorts -= exchange.discharge;
    for (const auto& [id, exchange] : batch.external)
        next.closingPorts = sumWater(next.closingPorts, exchange.input);
    if (!next.balanced())
        throw std::logic_error("Unbalanced storm interval");

    m_network.apply(batch);
    m_field.commit(pending);
    m_quiet  = quiet;
    m_ledger = std::move(next);
    return m_ledger;
}
}
