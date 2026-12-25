#include <algorithm>
#include <limits>
#include <orion/Transfer.h>
#include <stdexcept>
namespace orion {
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

/// @brief Validate transfer register.
/// @details Require one terminal per main and one evidence record per asset.
/// @param s Collection system serving the transfer network.
/// @param plan Configuration and topology for this operation.
static void validateTransferRegister(const CollectionPlan& s, const TransferPlan& plan)
{
    require(s.outlets.empty() && (plan.mains.size() == s.network.terminals.size())
            && (plan.evidence.size() == s.origins.size() + plan.mains.size()),
        "Incomplete transfer register");
}

/// @brief Index transfer paths.
/// @details Resolve each powered well to an active transfer main.
/// @param s Collection system serving the transfer network.
/// @tparam AssetFn Callable for asset.
/// @param asset Input asset.
/// @param plan Configuration and topology for this operation.
/// @param paths Input paths.
/// @param used Input used.
template <typename AssetFn>
static void indexTransferPaths(const CollectionPlan& s, const AssetFn& asset, const TransferPlan& plan,
    std::map<Id, Id>& paths, std::set<Id>& used)
{
    std::map<Id, Id> ends;

    for (const CollectorArc& arc : s.network.arcs)
        ends[arc.id] = arc.to;
    for (const auto& [id, origin] : s.origins) {
        asset(id);
        require(
            (origin.store.id == id) && origin.lift.has_value() && origin.lift->pipe.power.has_value() && !origin.relief,
            "Expected powered transfer well");
        paths[id] = ends.at(origin.path.back());
        used.insert(paths.at(id));
    }
    require((used.size() == plan.mains.size()) && (!used.empty() || ends.empty()), "Unused transfer route");
}

/// @brief Check transfer inlets.
/// @details Keep external and local supply identities unique.
/// @param plan Configuration and topology for this operation.
/// @param paths Input paths.
/// @param inlets Updated inlets.
static void checkTransferInlets(const TransferPlan& plan, const std::map<Id, Id>& paths, std::set<Id>& inlets)
{
    for (Id id : plan.external)
        require(paths.contains(id) && inlets.insert(id).second, "Invalid external inlet");
    for (const auto& [key, id] : plan.handoffs)
        require(static_cast<bool>(key) && paths.contains(id) && inlets.insert(id).second, "Invalid local inlet");
}

/// @brief Check transfer trunk.
/// @details Require a used main with distinct identity and positive capacity and delay.
/// @param used Input used.
/// @param id Identity of the item being processed.
/// @param paths Input paths.
/// @param main Input main.
static void checkTransferTrunk(const std::set<Id>& used, Id id, const std::map<Id, Id>& paths, const TransferMain& main)
{
    require(used.contains(id) && !paths.contains(id) && static_cast<bool>(main.delay) && (main.capacity > 0),
        "Invalid transfer trunk");
}

/// @brief Check transfer coverage.
/// @details Require every plant and station to have an inlet.
/// @param feeds Input feeds.
/// @param inlets Input inlets.
/// @param paths Input paths.
static void checkTransferCoverage(
    const std::map<Id, std::string>& feeds, const std::set<Id>& inlets, const std::map<Id, Id>& paths)
{
    require(feeds.empty() && (inlets.size() == paths.size()), "Missing transfer connection");
}

/// @brief Reject transfer cycles.
/// @details Follow each station chain until it leaves the transfer network.
/// @param paths Input paths.
/// @param plan Configuration and topology for this operation.
static void rejectTransferCycles(const std::map<Id, Id>& paths, const TransferPlan& plan)
{
    for (const auto& [id, end] : paths) {
        std::set<Id> seen;
        for (Id node = id; paths.contains(node); node = plan.mains.at(paths.at(node)).receiver)
            require(seen.insert(node).second, "Transfer cycle");
    }
}

/// @brief Identify plant feeds.
/// @details Require wastewater recipes on each treatment feed.
/// @param treatment Input treatment.
/// @return Feed classes by receiver.
static std::map<Id, std::string> identifyPlantFeeds(const TreatmentPlan& treatment)
{
    std::map<Id, std::string> feeds;
    for (const auto& [id, stage] : treatment.stages) {
        require(stage.recipe.type.kind == ProcessKind::Wastewater, "Expected wastewater receiver");
        feeds[stage.feed] = stage.recipe.type.feed;
    }
    return feeds;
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
    m_last.treatment                = m_plant.last();
    std::map<Id, std::string> feeds = identifyPlantFeeds(treatment);
    validateTransferRegister(s, m_plan);
    const auto asset = [&](Id id) {
        require(static_cast<bool>(id) && !m_limits.contains(id) && m_plan.evidence.contains(id)
                && !m_plan.evidence.at(id).rule.empty(),
            "Missing or conflicting transfer basis");
    };
    std::map<Id, Id> paths;
    std::set<Id> used, inlets;
    indexTransferPaths(s, asset, m_plan, paths, used);
    checkTransferInlets(m_plan, paths, inlets);
    if (paths.empty())
        return;
    for (const auto& [id, main] : m_plan.mains) {
        asset(id);
        checkTransferTrunk(used, id, paths, main);
        const std::string& fluid = s.network.terminals.at(id);
        Id dest                  = main.receiver;
        if (paths.contains(dest))
            require(
                inlets.insert(dest).second && (s.origins.at(dest).store.fluidClass() == fluid), "Invalid relay inlet");
        else {
            require(feeds.contains(dest) && (feeds.at(dest) == fluid), "Invalid plant inlet");
            feeds.erase(dest);
        }
        m_last.stock[id] = 0;
    }
    checkTransferCoverage(feeds, inlets, paths);
    rejectTransferCycles(paths, m_plan);
}
Microlitres TransferSession::room(Id id) const
{
    const UtilityNode& node = m_plan.stations.origins.at(id).store;
    return node.capacity
        - (static_cast<bool>(m_last.stations.tick) ? m_last.stations.balances.at(id).closing : node.initial);
}
CollectionInput TransferSession::bound(CollectionInput local) const
{
    for (const auto& [key, id] : m_plan.handoffs) {
        require(local.terminals.contains(key), "Missing local terminal");
        local.terminals.at(key) = std::min(local.terminals.at(key), room(id));
    }
    return local;
}

/// @brief Release due batches.
/// @details Consume due batches in order up to the receiving limit.
/// @param next Updated next.
/// @param id Identity of the item being processed.
/// @param local Input local.
/// @param delivered Updated delivered.
/// @param limit Input limit.
static void releaseDueBatches(
    TransferFrame& next, Id id, const CollectionSlot& local, Microlitres& delivered, const Microlitres& limit)
{
    std::map<uint64_t, Microlitres>& queue = next.transit[id];
    while (!queue.empty() && (queue.begin()->first <= local.tick) && (delivered < limit)) {
        Microlitres& batch = queue.begin()->second;
        Microlitres amount = std::min(batch, limit - delivered);
        batch -= amount;
        delivered += amount;
        if (!static_cast<bool>(batch))
            queue.erase(queue.begin());
    }
}

/// @brief Advance transfer pumps.
/// @details Check station conservation before placing new volumes in transit.
/// @param next Updated next.
/// @param pumps Updated pumps.
/// @param controls Updated controls.
/// @param local Input local.
/// @param plan Configuration and topology for this operation.
static void advanceTransferPumps(TransferFrame& next, std::optional<CollectionSession>& pumps,
    CollectionInput& controls, const CollectionSlot& local, const TransferPlan& plan)
{
    if (pumps)
        next.stations = pumps->step(controls);
    else {
        require(controls.offDuty.empty() && controls.outletRoom.empty(), "Unexpected station controls");
        next.stations.tick = local.tick;
    }
    require(next.stations.tick == local.tick, "Stale transfer tick");
    for (const auto& [id, b] : next.stations.balances)
        require(!static_cast<bool>(b.rejected) && !static_cast<bool>(b.surcharged), "Transfer loss");
    for (const auto& [id, volume] : next.stations.received) {
        if (!static_cast<bool>(volume))
            continue;
        uint64_t delay = plan.mains.at(id).delay;
        if (delay > std::numeric_limits<uint64_t>::max() - local.tick)
            throw std::overflow_error("Transfer deadline overflow");
        next.transit.at(id)[local.tick + delay] = volume;
        next.stock.at(id) += volume;
    }
}

/// @brief Bundle state needed while staging transfer handoffs.
/// @details Keeps helper parameter counts within Clean Code limits.
struct TransferHandoffContext {
    TransferFrame& next; ///< Candidate transfer frame receiving imports.
    std::vector<TreatmentReceipt>& rows; ///< Receipts produced by local terminal stations.
    const TransferPlan& plan; ///< Immutable regional transfer plan.
    const std::function<Microlitres(Id)>& roomFn; ///< Remaining-room query callback.
};

/// @brief Validate power keys and handoff volumes before advancing a transfer tick.
/// @details Populates external imports and local handoff arrivals in the candidate frame.
/// @param controls Incoming transfer controls to update with local handoffs.
/// @param treatment Treatment input receiving direct receipts when mains are empty.
/// @param ctx Borrowed transfer handoff state and callbacks.
static void stageTransferHandoffs(
    CollectionInput& controls, TreatmentInput& treatment, const TransferHandoffContext& ctx)
{
    const CollectionPlan& s = ctx.plan.stations;
    require((controls.links.size() == s.network.arcs.size()) && (controls.terminals.size() == ctx.plan.mains.size()),
        "Missing transfer budgets");
    for (const auto& [key, on] : controls.power) {
        require(std::ranges::any_of(s.origins,
                    [&](const std::pair<const Id, CollectionOrigin>& entry) {
                        return entry.second.lift->pipe.power == key;
                    }),
            "Unknown regional power");
    }
    for (const auto& [id, v] : controls.incoming) {
        require(ctx.plan.external.contains(id) && (v.amount <= ctx.roomFn(id)), "Invalid external handoff");
        ctx.next.imports[id] = v.amount;
    }
    if (ctx.plan.mains.empty()) {
        treatment.receipts = std::move(ctx.rows);
    } else {
        require(ctx.rows.size() == ctx.plan.handoffs.size(), "Missing local handoff");
        for (const TreatmentReceipt& row : ctx.rows) {
            require(ctx.plan.handoffs.contains(row.terminal), "Unknown handoff");
            Id id = ctx.plan.handoffs.at(row.terminal);
            require(row.volume <= ctx.roomFn(id), "Local handoff exceeds room");
            controls.incoming[id] = { row.fluid, row.volume };
        }
    }
}

const TransferFrame& TransferSession::step(
    const CollectionSlot& local, CollectionInput controls, TreatmentInput treatment)
{
    require((treatment.tick == local.tick) && treatment.receipts.empty(), "Conflicting transfer tick or writer");
    std::vector<TreatmentReceipt> rows = terminalReceipts(local);
    TransferFrame next;
    next.stock                             = m_last.stock;
    next.transit                           = m_last.transit;
    std::optional<CollectionSession> pumps = m_pumps;
    const CollectionPlan& s                = m_plan.stations;
    std::function<Microlitres(Id)> roomFn  = [this](Id id) { return room(id); };
    stageTransferHandoffs(controls, treatment, TransferHandoffContext { next, rows, m_plan, roomFn });
    for (const auto& [id, main] : m_plan.mains) {
        require(controls.terminals.contains(id) && (controls.terminals.at(id) >= 0), "Missing main budget");
        Id dest               = main.receiver;
        bool relay            = s.origins.contains(dest);
        Microlitres available = relay ? room(dest) : (m_limits.at(dest) - m_plant.last().stock.at(dest));
        Microlitres& budget   = controls.terminals.at(id);
        Microlitres limit     = std::min(available, budget);
        Microlitres delivered = 0;
        releaseDueBatches(next, id, local, delivered, limit);
        next.stock.at(id) -= delivered;
        budget                   = std::min(budget, main.capacity - next.stock.at(id));
        const std::string& fluid = s.network.terminals.at(id);
        if (relay) {
            controls.incoming[dest] = { fluid, delivered };
        } else {
            treatment.receipts.push_back({ dest, local.tick, fluid, delivered });
        }
    }
    advanceTransferPumps(next, pumps, controls, local, m_plan);
    next.treatment = m_plant.step(treatment);
    m_pumps        = std::move(pumps);
    m_last         = std::move(next);
    return m_last;
}
}
