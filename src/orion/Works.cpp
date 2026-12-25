#include <orion/Operation.h>
#include <stdexcept>

namespace orion {

/// @brief Validate stage recipes.
/// @details Require exactly one compatible recipe per stage.
/// @param policy Rules governing the current study.
/// @param devices Input devices.
/// @param plan Configuration and topology for this operation.
static void validateStageRecipes(const WorksPolicy& policy, const WaterProcesses& devices, const OperationPlan& plan)
{
    if (policy.recipes.size() != devices.stages.size())
        throw std::invalid_argument("Expected one recipe per treatment stage");
    for (const auto& [id, stage] : devices.stages) {
        decltype(policy.recipes.begin()) recipe = policy.recipes.find(id);
        if ((recipe == policy.recipes.end()) || recipe->second.feed != stage.feed
            || recipe->second.product != stage.product || !plan.stages.contains(id) || (stage.rated <= 0))
            throw std::invalid_argument("Invalid treatment recipe, rating or duty");
    }
}

void WaterOperation::validateWorks()
{
    const WorksPolicy& policy     = *m_plan.works;
    const WaterProcesses& devices = m_network.m_processes;
    validateStageRecipes(policy, devices, m_plan);
    for (Id id : policy.authorised)
        if (!devices.outlets.contains(id))
            throw std::invalid_argument("Unknown simulated release route");
    for (const auto& [id, fraction] : policy.disconnected) {
        if (!m_network.m_heads.contains(id) || m_plan.routes.contains(id) || (fraction < 0) || (fraction > 10000))
            throw std::invalid_argument("Invalid disconnected return share");
        m_carry.emplace(id, 0);
    }
}

void WaterOperation::prepareWorks(HydraulicCommands& commands)
{
    const WorksPolicy& policy = *m_plan.works;
    WorksReport& report       = m_last.works;
    report                    = { };
    report.remainingLimits    = m_plan.limits;
    for (const auto& [id, stage] : m_network.m_processes.stages) {
        StageSettlement& row          = report.stages[id];
        row.openingFeed               = m_network.stock(stage.from);
        row.openingProduct            = m_network.stock(stage.to);
        const std::vector<bool>& duty = m_plan.stages.at(id);
        row.onDuty                    = duty[m_last.ticks % duty.size()];

        row.powered       = !stage.power || (commands.power.contains(*stage.power) && commands.power.at(*stage.power));
        row.manualEnabled = commands.stages.contains(id) ? commands.stages.at(id) : stage.enabled;
        row.recipeEnabled = policy.recipes.at(id).enabled;
    }
    for (const auto& [id, outlet] : m_network.m_processes.outlets)
        if (!policy.authorised.contains(id))
            commands.outlets[id] = false;
}

void WaterOperation::finishWorks()
{
    WorksReport& report           = m_last.works;
    const HydraulicResult& grants = m_network.last();
    for (const auto& [id, stage] : m_network.m_processes.stages) {
        StageSettlement& row = report.stages.at(id);
        row.closingFeed      = m_network.stock(stage.from);
        row.closingProduct   = m_network.stock(stage.to);
        row.processed        = grants.treatment.at(id).accepted;
    }
    for (const auto& [id, carry] : m_carry)
        report.services[id].fractionCarry = carry;
    for (const auto& [id, offer] : m_last.offers) {
        ServiceSettlement& row = report.services[id];
        row.offered            = offer.requested;
        row.accepted           = offer.accepted;
        row.rejected           = offer.rejected();
    }
    for (const auto& [id, grant] : grants.discharge) {
        Id receiver            = m_plan.receivers.at(id);
        Microlitres& remaining = report.remainingLimits.at(receiver);
        if (grant.volume > remaining)
            throw std::logic_error("Receiving budget exceeded");
        remaining -= grant.volume;
        report.releases[id] = { receiver, grant.fluid, m_network.m_processes.outlets.at(id).overflow,
            m_plan.works->authorised.contains(id), grant.volume };
    }
}
}
