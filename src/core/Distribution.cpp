#include "HydraulicInternal.h"
#include <algorithm>
#include <cmath>
#include <orion/Distribution.h>
#include <stdexcept>

namespace Orion {
namespace {
    /// @brief Check a distribution precondition.
    /// @details Throws invalid_argument before any result is returned.
    /// @param valid Required condition.
    /// @param message Failure explanation.
    void require(bool valid, const char* message)
    {
        if (!valid)
            throw std::invalid_argument(message);
    }
    /// @brief Add nonnegative volumes.
    /// @details Reject signed overflow before evaluating the sum.
    /// @param a First microlitres.
    /// @param b Additional microlitres.
    /// @return Total microlitres.
    Microlitres add(Microlitres a, Microlitres b)
    {
        if (b > std::numeric_limits<Microlitres>::max() - a)
            throw std::overflow_error("Distribution volume overflow");
        return a + b;
    }
    /// @brief Check one ordered storage profile.
    /// @details Negative inputs and empty profiles are invalid.
    /// @param slots One cycle.
    void validateSlots(const std::vector<ReserveDemand>& slots)
    {
        require(!slots.empty(), "Empty reserve profile");
        for (const ReserveDemand& slot : slots)
            require(slot.demand >= 0 && slot.refill >= 0 && slot.reserve >= 0, "Negative reserve profile");
    }
    /// @brief Compare all supplied bore constraints.
    /// @details Equal diameters with conflicting ratings cannot silently merge.
    /// @param a First option.
    /// @param b Second option.
    /// @return True for identical declarations.
    bool agree(const PipeOption& a, const PipeOption& b)
    {
        return a.diameter == b.diameter && a.resistance == b.resistance && a.rated == b.rated && a.permitted == b.permitted;
    }
}

std::map<std::string, MainSizing> sizeMains(const std::vector<MainShare>& shares, const MainPolicy& policy)
{
    require(!shares.empty() && std::isfinite(policy.seconds) && policy.seconds > 0, "Invalid main interval");
    std::map<std::string, MainSizing> mains;
    std::map<std::string, PipeOption> measured;
    std::map<std::pair<std::string, std::string>, std::vector<Microlitres>> profiles;
    size_t count = 0;
    for (const MainShare& share : shares) {
        require(!share.edge.empty() && !share.service.empty() && !share.zone.empty() && !share.loads.empty(), "Incomplete main submission");
        MainSizing& main = mains[share.edge];
        if (main.service.empty()) {
            main.service = share.service;
            main.zone = share.zone;
        }
        require(main.service == share.service && main.zone == share.zone, "Incompatible physical main");
        if (share.observed) {
            auto [it, inserted] = measured.emplace(share.edge, *share.observed);
            require(inserted || agree(it->second, *share.observed), "Conflicting bore constraints");
        }
        for (const auto& [key, loads] : share.loads) {
            if (!count)
                count = loads.size();
            require(!key.empty() && count && loads.size() == count, "Invalid consumer profile");
            auto [it, inserted] = profiles.try_emplace(std::pair { share.service, key }, loads);
            require(inserted || it->second == loads, "Conflicting consumer loads");
            if (!main.consumers.insert(key).second)
                continue;
            main.volumes.resize(count);
            for (size_t i = 0; i < count; ++i) {
                require(loads[i] >= 0, "Negative consumer demand");
                main.volumes[i] = add(main.volumes[i], loads[i]);
            }
        }
    }
    for (auto& [edge, main] : mains) {
        Microlitres peak = std::ranges::max(main.volumes);
        main.peak = static_cast<double>(peak) / 1000000 / policy.seconds;
        if (!std::isfinite(main.peak) || (peak && !main.peak))
            throw std::overflow_error("Unrepresentable main flow");
        std::optional<PipeOption> observed;
        if (measured.contains(edge))
            observed = measured.at(edge);
        main.bore = sizeBore({ main.peak, policy.maximumVelocity, policy.maximumLoss }, policy.catalogue, observed);
    }
    return mains;
}

StorageDesign sizeReserve(const std::vector<ReserveDemand>& slots)
{
    validateSlots(slots);
    std::vector<Microlitres> demand, refill;
    for (const ReserveDemand& slot : slots) {
        demand.push_back(slot.demand);
        refill.push_back(slot.refill);
    }
    bool sustainable = sizeStorage(demand, refill, 0).repeated.has_value();
    Microlitres deficit = 0, capacity = 0;
    // Relative to a full opening, refill can erase only an existing deficit.
    // With nonpositive net draw a second pass covers every wrapping deficit.
    auto pass = [&] {
        for (const ReserveDemand& slot : slots) {
            capacity = std::max(capacity, add(add(deficit, slot.demand), slot.reserve));
            deficit = add(std::max<Microlitres>(0, deficit - slot.refill), slot.demand);
        }
        return capacity;
    };
    StorageDesign design { pass(), { } };
    if (sustainable)
        design.repeated = pass();
    return design;
}

std::vector<ReserveSlot> replayReserve(const std::vector<ReserveDemand>& slots, Microlitres capacity, Microlitres opening, size_t cycles)
{
    validateSlots(slots);
    require(cycles && opening >= 0 && opening <= capacity, "Invalid reserve replay");
    std::vector<ReserveSlot> rows;
    if (cycles > rows.max_size() / slots.size())
        throw std::overflow_error("Reserve ledger too large");
    rows.reserve(slots.size() * cycles);
    for (size_t pass = 0; pass < cycles; ++pass) {
        for (const ReserveDemand& slot : slots) {
            Microlitres delivered = std::min(slot.demand, std::max<Microlitres>(0, opening - slot.reserve));
            Microlitres admitted = std::min(slot.refill, capacity - opening);
            Microlitres closing = opening - delivered + admitted;
            rows.push_back({ opening, admitted, delivered, slot.demand - delivered, closing, opening - delivered >= slot.reserve });
            opening = closing;
        }
    }
    return rows;
}

namespace {
    /// @brief Validate the full graph before removing disabled connections.
    /// @details Check source and sink roles even when an outage would mask a bad profile.
    /// @param plan Local copy receiving effective controls.
    /// @param outage Requested isolation.
    void configure(DistributionPlan& plan, const DistributionOutage& outage)
    {
        require(!plan.graph.nodes.empty() && !plan.raw.empty() && !plan.potable.empty() && plan.raw != plan.potable, "Invalid distribution classes");
        WaterProcesses processes;
        processes.stages = plan.stages;
        for (const auto& [id, stage] : plan.stages)
            require(plan.heads.contains(stage.from) && plan.heads.contains(stage.to) && stage.feed == plan.raw && stage.product == plan.potable, "Invalid potable treatment");
        HydraulicNetwork validation(plan.graph, plan.heads, plan.pipes, processes);
        for (Id id : outage.valves) {
            require(plan.pipes.contains(id), "Unknown isolation valve");
            plan.pipes.at(id).opening = 0;
        }
        for (Id id : outage.pumps) {
            require(plan.pipes.contains(id) && plan.pipes.at(id).gain, "Unknown distribution pump");
            plan.pipes.at(id).pump.available = false;
        }
        for (Id id : outage.sources)
            require(plan.offers.contains(id), "Unknown supply outage");
        for (const auto& [id, change] : plan.balance.changes)
            require(plan.heads.contains(id), "Unknown free junction");
        for (const auto& [id, site] : plan.sites) {
            require(plan.heads.contains(id) && plan.heads.at(id).consumer && validation.fluidClass(id) == plan.potable, "Invalid consumer");
            require((!site.request || *site.request >= 0) && std::isfinite(site.minimum) && std::isfinite(site.maximum) && site.minimum >= 0 && site.minimum <= site.maximum, "Invalid consumer limits");
        }
        for (auto& [id, offer] : plan.offers) {
            require(plan.heads.contains(id) && plan.heads.at(id).source.has_value() && !plan.heads.at(id).consumer, "Invalid supply source");
            require(offer.offered >= 0 && offer.limit >= 0 && offer.fluid == validation.fluidClass(id) && ((offer.kind == SupplyKind::Import && offer.fluid == plan.potable) || (offer.kind == SupplyKind::Abstraction && offer.fluid == plan.raw)), "Incompatible supply offer");
            HeadProfile& head = plan.heads.at(id);
            offer.available = offer.available && offer.authorised && *head.source && offer.offered > 0 && offer.limit > 0 && !outage.sources.contains(id);
            head.source = offer.available;
        }
        for (const auto& [id, head] : plan.heads) {
            require(head.source.has_value() == plan.offers.contains(id) && head.consumer == plan.sites.contains(id), "Incomplete distribution register");
            require(validation.fluidClass(id) == plan.potable || validation.fluidClass(id) == plan.raw, "Unexpected distribution fluid");
        }
        for (const UtilityLink& link : plan.graph.links) {
            require(!plan.sites.contains(link.from) && (!link.reversible || !plan.sites.contains(link.to)), "Consumer cannot feed network");
            require(!plan.pipes.at(link.id).rising, "Wastewater lift on supply network");
        }
    }

    /// @brief Store one independent hydraulic component.
    /// @details Each component receives only local commands and balance targets.
    struct Component {
        UtilityGraph graph; ///< Operating graph.
        std::map<Id, HeadProfile> heads; ///< Local heads.
        std::map<Id, PipeProfile> pipes; ///< Active links.
        WaterProcesses devices; ///< Active treatment.
        HydraulicCommands commands; ///< Repeating inputs.
        BalanceProfile balance; ///< Local free junctions.
    };

    /// @brief Split the active graph by weak connectivity.
    /// @details Traverse directed links separately to retain source reachability even if the solver fails.
    /// @param plan Configured study.
    /// @param result Initial readings and fixed ratings.
    /// @return Independently solvable components.
    std::map<Id, Component> partition(const DistributionPlan& plan, DistributionTrial& result)
    {
        std::map<Id, std::vector<Id>> weak, directed;
        auto connect = [&](Id a, Id b, bool reversible) {
            weak[a].push_back(b);
            weak[b].push_back(a);
            directed[a].push_back(b);
            if (reversible)
                directed[b].push_back(a);
        };
        HydraulicCommands signals;
        signals.power = plan.power;
        auto disabled = [&](Id id) { return !plan.heads.at(id).source.value_or(true); };
        for (const UtilityLink& link : plan.graph.links) {
            Microlitres rating = disabled(link.from) || disabled(link.to) ? 0 : activePipeRating(plan.pipes.at(link.id), signals);
            result.spare[link.id] = rating;
            if (rating)
                connect(link.from, link.to, link.reversible);
        }
        std::set<Id> stages;
        for (const auto& [id, stage] : plan.stages) {
            if (!disabled(stage.from) && !disabled(stage.to) && activeStage(stage, signals)) {
                connect(stage.from, stage.to, false);
                stages.insert(id);
            } else
                result.treated[id] = 0;
        }
        std::set<Id> reached;
        std::vector<Id> pending;
        for (const auto& [id, offer] : plan.offers)
            if (offer.available) {
                pending.push_back(id);
                reached.insert(id);
            }
        while (!pending.empty()) {
            Id id = pending.back();
            pending.pop_back();
            for (Id next : directed[id])
                if (reached.insert(next).second)
                    pending.push_back(next);
        }
        for (const auto& [id, site] : plan.sites) {
            result.readings[id] = { reached.contains(id), site.request };
            if (!reached.contains(id))
                result.disconnected.insert(id);
        }
        std::map<Id, Id> root;
        std::map<Id, Component> parts;
        for (const UtilityNode& node : plan.graph.nodes) {
            if (!root.contains(node.id)) {
                root[node.id] = node.id;
                pending.push_back(node.id);
                while (!pending.empty()) {
                    Id id = pending.back();
                    pending.pop_back();
                    for (Id next : weak[id])
                        if (root.emplace(next, node.id).second)
                            pending.push_back(next);
                }
            }
            Component& part = parts[root.at(node.id)];
            part.graph.nodes.push_back(node);
            part.heads.emplace(node.id, plan.heads.at(node.id));
            if (plan.offers.contains(node.id))
                part.commands.boundaries.emplace(node.id, plan.offers.at(node.id));
            if (plan.sites.contains(node.id) && plan.sites.at(node.id).request)
                part.commands.demand[node.id] = *plan.sites.at(node.id).request;
            if (plan.balance.changes.contains(node.id))
                part.balance.changes[node.id] = plan.balance.changes.at(node.id);
        }
        for (const UtilityLink& link : plan.graph.links) {
            if (!result.spare.at(link.id))
                continue;
            Component& part = parts.at(root.at(link.from));
            part.graph.links.push_back(link);
            part.pipes.emplace(link.id, plan.pipes.at(link.id));
        }
        for (Id id : stages) {
            const TreatmentStage& stage = plan.stages.at(id);
            parts.at(root.at(stage.from)).devices.stages.emplace(id, stage);
        }
        return parts;
    }

    /// @brief Commit a component only after every requested step succeeds.
    /// @details Report final-tick withdrawals independently of closing pressure bands.
    /// @param plan Common policy and limits.
    /// @param part Local component.
    /// @param ticks Requested duration.
    /// @param result Accumulated independent outcomes.
    void runComponent(const DistributionPlan& plan, Component& part, size_t ticks, DistributionTrial& result)
    {
        HydraulicNetwork network(part.graph, part.heads, part.pipes, part.devices);
        part.commands.power = plan.power;
        part.balance.iterations = plan.balance.iterations;
        part.balance.headTolerance = plan.balance.headTolerance;
        part.balance.volumeTolerance = plan.balance.volumeTolerance;
        for (size_t tick = 0; tick < ticks; ++tick) {
            if (part.balance.changes.empty())
                network.step(part.commands);
            else {
                BalanceReport report = balanceStep(network, part.balance, part.commands);
                if (report.status != SolveStatus::Converged) {
                    for (const UtilityNode& node : part.graph.nodes)
                        result.unsolved[node.id] = report.status;
                    for (const UtilityLink& link : part.graph.links)
                        result.spare.erase(link.id);
                    return;
                }
            }
        }
        const HydraulicResult& last = network.last();
        result.input.insert(last.input.begin(), last.input.end());
        for (const auto& [id, grant] : last.treatment)
            result.treated[id] = grant.accepted;
        for (const auto& [id, grant] : last.flow)
            result.spare.at(id) -= std::abs(grant.accepted);
        for (const UtilityNode& node : part.graph.nodes) {
            Id id = node.id;
            result.stock[id] = network.stock(id);
            if (!plan.sites.contains(id))
                continue;
            DistributionReading& reading = result.readings.at(id);
            const DistributionSite& site = plan.sites.at(id);
            double pressure = network.pressure(id);
            reading.pressure = pressure;
            reading.band = pressure < site.minimum ? PressureBand::Low : pressure > site.maximum ? PressureBand::High
                                                                                                 : PressureBand::Within;
            if (!site.request)
                continue;
            Microlitres actual = last.delivery.at(id).accepted;
            reading.delivered = actual;
            reading.shortfall = *site.request - actual;
            if (reading.reachable && actual < *site.request) {
                if (actual)
                    result.partial.insert(id);
                else
                    result.unserved.insert(id);
            }
        }
    }
}

DistributionTrial reviewDistribution(DistributionPlan plan, const DistributionOutage& outage, size_t ticks)
{
    require(ticks > 0, "Empty distribution trial");
    configure(plan, outage);
    DistributionTrial result;
    std::map<Id, Component> parts = partition(plan, result);
    for (auto& [root, part] : parts)
        runComponent(plan, part, ticks, result);
    return result;
}
void validateDistribution(DistributionPlan plan)
{
    configure(plan, { });
}
}
