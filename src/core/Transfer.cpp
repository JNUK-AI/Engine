#include <algorithm>
#include <limits>
#include <orion/Transfer.h>
#include <stdexcept>
namespace Orion {
namespace {
    /// @brief Enforce a transfer invariant.
    /// @details Invalid input aborts the transaction.
    /// @param valid Required condition.
    /// @param reason Diagnostic.
    void require(bool valid, const char* reason)
    {
        if (!valid)
            throw std::invalid_argument(reason);
    }
}
TransferSession::TransferSession(TransferPlan plan, TreatmentPlan treatment)
    : m_plan(std::move(plan))
    , m_plant(treatment)
{
    const CollectionPlan& s = m_plan.stations;
    if (!s.origins.empty())
        m_pumps.emplace(s);
    for (const UtilityNode& node : treatment.stores)
        m_limits[node.id] = node.capacity;
    m_last.treatment = m_plant.last();
    std::map<Id, std::string> feeds;
    for (const auto& [id, stage] : treatment.stages) {
        require(stage.recipe.type.kind == ProcessKind::Wastewater, "Expected wastewater receiver");
        feeds[stage.feed] = stage.recipe.type.feed;
    }
    require(s.outlets.empty() && m_plan.mains.size() == s.network.terminals.size() && m_plan.evidence.size() == s.origins.size() + m_plan.mains.size(), "Incomplete transfer register");
    const auto asset = [&](Id id) {
        require(id && !m_limits.contains(id) && m_plan.evidence.contains(id) && !m_plan.evidence.at(id).rule.empty(), "Missing or conflicting transfer basis");
    };
    std::map<Id, Id> ends, paths;
    std::set<Id> used, inlets;
    for (const CollectorArc& arc : s.network.arcs)
        ends[arc.id] = arc.to;
    for (const auto& [id, origin] : s.origins) {
        asset(id);
        require(origin.store.id == id && origin.lift && origin.lift->pipe.power && !origin.relief, "Expected powered transfer well");
        paths[id] = ends.at(origin.path.back());
        used.insert(paths.at(id));
    }
    require(used.size() == m_plan.mains.size() && (!used.empty() || ends.empty()), "Unused transfer route");
    for (Id id : m_plan.external)
        require(paths.contains(id) && inlets.insert(id).second, "Invalid external inlet");
    for (const auto& [key, id] : m_plan.handoffs)
        require(key && paths.contains(id) && inlets.insert(id).second, "Invalid local inlet");
    if (paths.empty())
        return;
    for (const auto& [id, main] : m_plan.mains) {
        asset(id);
        require(used.contains(id) && !paths.contains(id) && main.delay && main.capacity > 0, "Invalid transfer trunk");
        const std::string& fluid = s.network.terminals.at(id);
        Id dest = main.receiver;
        if (paths.contains(dest))
            require(inlets.insert(dest).second && s.origins.at(dest).store.fluidClass() == fluid, "Invalid relay inlet");
        else {
            require(feeds.contains(dest) && feeds.at(dest) == fluid, "Invalid plant inlet");
            feeds.erase(dest);
        }
        m_last.stock[id] = 0;
    }
    require(feeds.empty() && inlets.size() == paths.size(), "Missing transfer connection");
    for (const auto& [id, end] : paths) {
        std::set<Id> seen;
        for (Id node = id; paths.contains(node); node = m_plan.mains.at(paths.at(node)).receiver)
            require(seen.insert(node).second, "Transfer cycle");
    }
}
Microlitres TransferSession::room(Id id) const
{
    const UtilityNode& node = m_plan.stations.origins.at(id).store;
    return node.capacity - (m_last.stations.tick ? m_last.stations.balances.at(id).closing : node.initial);
}
CollectionInput TransferSession::bound(CollectionInput local) const
{
    for (const auto& [key, id] : m_plan.handoffs) {
        require(local.terminals.contains(key), "Missing local terminal");
        local.terminals.at(key) = std::min(local.terminals.at(key), room(id));
    }
    return local;
}
const TransferFrame& TransferSession::step(const CollectionSlot& local, CollectionInput controls, TreatmentInput treatment)
{
    require(treatment.tick == local.tick && treatment.receipts.empty(), "Conflicting transfer tick or writer");
    std::vector<TreatmentReceipt> rows = terminalReceipts(local);
    TransferFrame next;
    next.stock = m_last.stock;
    next.transit = m_last.transit;
    std::optional<CollectionSession> pumps = m_pumps;
    const CollectionPlan& s = m_plan.stations;
    require(controls.links.size() == s.network.arcs.size() && controls.terminals.size() == m_plan.mains.size(), "Missing transfer budgets");
    for (const auto& [key, on] : controls.power)
        require(std::ranges::any_of(s.origins, [&](const std::pair<const Id, CollectionOrigin>& entry) { return entry.second.lift->pipe.power == key; }), "Unknown regional power");
    for (const auto& [id, v] : controls.incoming) {
        require(m_plan.external.contains(id) && v.amount <= room(id), "Invalid external handoff");
        next.imports[id] = v.amount;
    }
    if (m_plan.mains.empty())
        treatment.receipts = std::move(rows);
    else {
        require(rows.size() == m_plan.handoffs.size(), "Missing local handoff");
        for (const TreatmentReceipt& row : rows) {
            require(m_plan.handoffs.contains(row.terminal), "Unknown handoff");
            Id id = m_plan.handoffs.at(row.terminal);
            require(row.volume <= room(id), "Local handoff exceeds room");
            controls.incoming[id] = { row.fluid, row.volume };
        }
    }
    for (const auto& [id, main] : m_plan.mains) {
        require(controls.terminals.contains(id) && controls.terminals.at(id) >= 0, "Missing main budget");
        Id dest = main.receiver;
        bool relay = s.origins.contains(dest);
        Microlitres available = relay ? room(dest) : m_limits.at(dest) - m_plant.last().stock.at(dest);
        Microlitres& budget = controls.terminals.at(id);
        Microlitres limit = std::min(available, budget), delivered = 0;
        std::map<uint64_t, Microlitres>& queue = next.transit[id];
        while (!queue.empty() && queue.begin()->first <= local.tick && delivered < limit) {
            Microlitres& batch = queue.begin()->second;
            Microlitres amount = std::min(batch, limit - delivered);
            batch -= amount;
            delivered += amount;
            if (!batch)
                queue.erase(queue.begin());
        }
        next.stock.at(id) -= delivered;
        budget = std::min(budget, main.capacity - next.stock.at(id));
        const std::string& fluid = s.network.terminals.at(id);
        if (relay)
            controls.incoming[dest] = { fluid, delivered };
        else
            treatment.receipts.push_back({ dest, local.tick, fluid, delivered });
    }
    if (pumps)
        next.stations = pumps->step(controls);
    else {
        require(controls.offDuty.empty() && controls.outletRoom.empty(), "Unexpected station controls");
        next.stations.tick = local.tick;
    }
    require(next.stations.tick == local.tick, "Stale transfer tick");
    for (const auto& [id, b] : next.stations.balances)
        require(!b.rejected && !b.surcharged, "Transfer loss");
    for (const auto& [id, volume] : next.stations.received) {
        if (!volume)
            continue;
        uint64_t delay = m_plan.mains.at(id).delay;
        if (delay > std::numeric_limits<uint64_t>::max() - local.tick)
            throw std::overflow_error("Transfer deadline overflow");
        next.transit.at(id)[local.tick + delay] = volume;
        next.stock.at(id) += volume;
    }
    next.treatment = m_plant.step(treatment);
    m_pumps = std::move(pumps);
    m_last = std::move(next);
    return m_last;
}
}
