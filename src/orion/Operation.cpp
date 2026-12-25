#include <orion/Operation.h>
#include <stdexcept>

namespace orion {
ServiceSettlement settleDelivery(Microlitres delivered, int fraction, Microlitres carry, bool connected)
{
    if ((delivered < 0) || (fraction < 0) || (fraction > 10000) || (carry < 0) || (carry >= 10000))
        throw std::invalid_argument("Invalid service share");
    Microlitres remainder = (delivered % 10000) * fraction + carry;
    Microlitres share     = (delivered / 10000) * fraction + remainder / 10000;
    ServiceSettlement row;
    row.delivered     = delivered;
    row.consumed      = delivered - share;
    row.fractionCarry = remainder % 10000;
    if (connected)
        row.queued = share;
    else
        row.disconnected = share;
    return row;
}

namespace {
/// @brief Increase a ledger quantity.
/// @details Throws before overflow.
/// @param total Running microlitres.
/// @param amount Nonnegative addition.
void addWater(Microlitres& total, Microlitres amount)
{
    if ((amount < 0) || (amount > std::numeric_limits<Microlitres>::max() - total))
        throw std::overflow_error("Operation volume outside ledger range");
    total += amount;
}

/// @brief Check conservation.
/// @details Internal exchanges are absent from both sides.
/// @param ledger Whole volumes for one interval.
void reconcile(const OperationLedger& ledger)
{
    Microlitres left  = ledger.opening;
    Microlitres right = ledger.closing;
    for (Microlitres flux : { ledger.imported, ledger.rainfall, ledger.captured })
        addWater(left, flux);
    for (Microlitres flux : { ledger.consumed, ledger.disconnected, ledger.leaked, ledger.infiltrated, ledger.exported,
             ledger.released, ledger.rejected })
        addWater(right, flux);
    if (left != right)
        throw std::logic_error("Unbalanced water operation");
}

/// @brief Extend a ledger by a tick.
/// @details Reject noncontiguous intervals and overflow.
/// @param sum Interval to extend.
/// @param tick Reconciled tick.
void extendLedger(OperationLedger& sum, const OperationLedger& tick)
{
    if (sum.closing != tick.opening)
        throw std::logic_error("Discontinuous operation");
    sum.closing = tick.closing;
    for (Microlitres OperationLedger::* member : { &OperationLedger::imported, &OperationLedger::rainfall,
             &OperationLedger::captured, &OperationLedger::consumed, &OperationLedger::disconnected,
             &OperationLedger::leaked, &OperationLedger::infiltrated, &OperationLedger::exported,
             &OperationLedger::released, &OperationLedger::rejected })
        addWater(sum.*member, tick.*member);
    reconcile(sum);
}
}

void WaterOperation::validateDuties() const
{
    for (const auto& [id, slots] : m_plan.sources)
        if (slots.empty() || !m_network.m_heads.at(id).source.has_value())
            throw std::invalid_argument("Invalid source duty");
    for (const auto& [id, slots] : m_plan.pumps)
        if (slots.empty() || !m_network.m_pipes.at(id).gain)
            throw std::invalid_argument("Invalid pump duty");
    for (const auto& [id, slots] : m_plan.stages)
        if (slots.empty() || !m_network.m_processes.stages.contains(id))
            throw std::invalid_argument("Invalid stage duty");
}

void WaterOperation::initialiseReturns()
{
    for (const auto& [id, limit] : m_plan.limits)
        if (limit < 0)
            throw std::invalid_argument("Negative receiving allowance");
    for (const auto& [id, boundary] : m_plan.receivers)
        if (!m_network.m_processes.outlets.contains(id) || !m_plan.limits.contains(boundary))
            throw std::invalid_argument("Unassigned outlet");
    for (const auto& [id, route] : m_plan.routes) {
        if (!m_network.m_heads.contains(id) || (route.fraction < 0) || (route.fraction > 10000)
            || m_network.fluidClass(route.receiver) != route.fluid)
            throw std::invalid_argument("Invalid return route");
        m_last.pending[id] = 0;
        m_carry[id]        = 0;
    }
}

WaterOperation::WaterOperation(HydraulicNetwork network, OperationPlan plan, std::optional<FloodField> field)
    : m_network(std::move(network))
    , m_plan(std::move(plan))
    , m_field(std::move(field))
{
    if (!static_cast<bool>(m_plan.period) || static_cast<bool>(m_network.m_completed)
        || (m_plan.receivers.size() != m_network.m_processes.outlets.size()))
        throw std::invalid_argument("Invalid operating plan");
    validateDuties();
    initialiseReturns();
    if (m_plan.works)
        validateWorks();
    const Microlitres initial = stock();
    m_last.tick = m_last.period = m_last.total = { initial, initial };
}

Microlitres WaterOperation::stock() const
{
    Microlitres total = m_field ? m_field->volume() : 0;
    for (const auto& [id, head] : m_network.m_heads)
        addWater(total, m_network.stock(id));
    for (const auto& [id, amount] : m_last.pending)
        addWater(total, amount);
    return total;
}

const OperationReport& WaterOperation::step(const OperationInput& input)
{
    std::shared_ptr<const RainField> rain;
    return step(input, rain);
}

const OperationReport& WaterOperation::step(const OperationInput& input, std::shared_ptr<const RainField>& rain)
{
    WaterOperation candidate                  = *this;
    std::shared_ptr<const RainField> snapshot = rain;
    candidate.advance(input, snapshot);
    static_assert(std::is_nothrow_move_assignable_v<WaterOperation>);
    *this = std::move(candidate);
    rain  = std::move(snapshot);
    return m_last;
}

void WaterOperation::applyRain(const OperationInput& input, OperationLedger& tick)
{
    m_last.received.clear();
    m_last.runoff = { };
    if (input.active.has_value() || !input.depths.empty()) {
        if (!m_field)
            throw std::invalid_argument("Missing flood field");
        if (input.active)
            m_field->remap(*input.active);
        m_last.runoff = m_field->rain(input.depths);
    }
    tick.rainfall    = m_last.runoff.precipitation;
    tick.infiltrated = m_last.runoff.infiltrated;
    for (const auto& [id, amount] : m_last.runoff.exports)
        addWater(tick.exported, amount);
}

HydraulicCommands WaterOperation::applyDuties(HydraulicCommands& commands)
{
    HydraulicCommands manual;
    if (m_plan.works)
        prepareWorks(commands);
    for (const auto& [id, slots] : m_plan.sources)
        if (!slots[m_last.ticks % slots.size()]) {
            manual.sources[id]
                = commands.sources.contains(id) ? commands.sources.at(id) : m_network.m_heads.at(id).source.value();
            commands.sources[id] = false;
        }
    for (const auto& [id, slots] : m_plan.stages)
        if (!slots[m_last.ticks % slots.size()]
            || (m_plan.works.has_value() && !m_plan.works->recipes.at(id).enabled)) {
            manual.stages[id]
                = commands.stages.contains(id) ? commands.stages.at(id) : m_network.m_processes.stages.at(id).enabled;
            commands.stages[id] = false;
        }
    for (const auto& [id, slots] : m_plan.pumps)
        if (!slots[m_last.ticks % slots.size()]) {
            commands.pumps.try_emplace(id, m_network.m_pipes.at(id).pump);
            manual.pumps[id]              = commands.pumps.at(id);
            commands.pumps.at(id).enabled = false;
        }

    return manual;
}

void WaterOperation::settleServices(const HydraulicResult& grants, OperationLedger& tick)
{
    for (const auto& [id, offer] : m_last.offers)
        addWater(tick.rejected, offer.rejected());
    for (auto& [id, amount] : m_last.pending)
        amount = 0;
    for (const auto& [id, delivery] : grants.delivery) {
        ServiceSettlement row;
        row.delivered = delivery.accepted;
        row.consumed  = row.delivered;
        if (m_carry.contains(id)) {
            bool connected = m_plan.routes.contains(id);
            int fraction   = connected ? m_plan.routes.at(id).fraction : m_plan.works->disconnected.at(id);
            row            = settleDelivery(row.delivered, fraction, m_carry.at(id), connected);
            m_carry.at(id) = row.fractionCarry;
            if (connected)
                m_last.pending.at(id) = row.queued;
            else
                addWater(tick.disconnected, row.disconnected);
        }
        addWater(tick.consumed, row.consumed);
        if (m_plan.works)
            m_last.works.services[id] = row;
    }
}

void WaterOperation::postExchanges(const HydraulicResult& grants, OperationLedger& tick)
{
    for (const auto& [id, grant] : grants.input) {
        addWater(tick.imported, grant.accepted);
        addWater(tick.imported, grant.diverted);
    }
    for (const auto& [id, loss] : grants.loss)
        addWater(tick.leaked, loss.accepted);
    for (const auto& [id, grant] : grants.capture)
        if (!m_network.m_processes.inlets.at(id).cell)
            addWater(tick.captured, grant.accepted);
    for (const auto& [id, release] : grants.discharge) {
        addWater(tick.released, release.volume);
        addWater(m_last.received[m_plan.receivers.at(id)][release.fluid], release.volume);
    }
}

void WaterOperation::advance(const OperationInput& input, std::shared_ptr<const RainField>& rain)
{
    OperationLedger& tick = m_last.tick;
    tick                  = { };
    tick.opening          = stock();
    applyRain(input, tick);

    // Save the unmasked operator state for the next tick.
    HydraulicCommands commands    = input.commands;
    HydraulicCommands manual      = applyDuties(commands);
    const HydraulicResult& grants = m_network.dispatch(commands, rain, m_field ? &*m_field : nullptr, &m_plan, &m_last);
    for (const auto& [id, state] : manual.sources)
        m_network.m_heads.at(id).source = state;
    for (const auto& [id, state] : manual.stages)
        m_network.m_processes.stages.at(id).enabled = state;
    for (const auto& [id, state] : manual.pumps)
        m_network.m_pipes.at(id).pump = state;

    settleServices(grants, tick);
    postExchanges(grants, tick);
    if (m_plan.works)
        finishWorks();
    tick.closing = stock();
    reconcile(tick);
    if (m_last.ticks % m_plan.period == 0)
        m_last.period = { tick.opening, tick.opening };
    extendLedger(m_last.period, tick);
    extendLedger(m_last.total, tick);
    ++m_last.ticks;
}

System operationSystem(WaterOperation initial,
    std::function<OperationInput(const WaterOperation&, const Step&)> planner, std::optional<Id> rainEntity,
    std::function<void(const WaterOperation&)> observer)
{
    return [run = std::move(initial), planner = std::move(planner), rainEntity, observer = std::move(observer)](
               World& world, const Step& tick) mutable {
        OperationInput input = planner ? planner(run, tick) : OperationInput { };
        if (rainEntity.has_value() && world.contains(*rainEntity) && world.at(*rainEntity).surface.has_value())
            run.step(input, world.at(*rainEntity).surface->rainField);
        else
            run.step(input);
        if (observer)
            observer(run);
    };
}
}
