#include "HydraulicInternal.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <orion/Operation.h>
#include <set>
#include <stdexcept>
#include <tuple>
#include <utility>
#include <vector>

namespace orion {
namespace {
    /// @brief Validate the whole operating range of a prescribed head.
    /// @details A valid tank can fill to capacity without producing nonfinite head or pressure.
    /// @param node Authored port with its maximum volume.
    /// @param profile Candidate boundary conditions.
    void validateHead(const UtilityNode& node, const HeadProfile& profile)
    {
        if (!std::isfinite(profile.base) || !std::isfinite(profile.minimum) || profile.minimum < 0
            || (profile.area && (!std::isfinite(*profile.area) || *profile.area <= 0)))
            throw std::invalid_argument("Invalid head profile at node " + std::to_string(node.id));
        double full = profile.base + (profile.area ? node.capacity / 1e9 / *profile.area : 0);
        if (!std::isfinite(full) || !std::isfinite(full - node.position.y) || !std::isfinite(profile.base - node.position.y))
            throw std::invalid_argument("Unrepresentable head at node " + std::to_string(node.id));
    }

    /// @brief Convert litres per second to the maximum integral step volume.
    /// @details Discard fractional microlitres so a grant cannot exceed the step rating.
    /// @param rate Finite signed flow in litres per second.
    /// @return Signed microlitres for one tick, throwing std::overflow_error outside the symmetric range.
    Microlitres stepVolume(double rate)
    {
        constexpr long double ticksPerSecond = 1.0 / Step::seconds;
        long double volume = static_cast<long double>(rate) * 1000000 / ticksPerSecond;
        // Recover integral grants whose rate rounded down in the double input.
        // A genuinely lower representable rate must still truncate.
        long double nearest = std::round(volume);
        if (static_cast<double>(nearest * ticksPerSecond / 1000000) == rate)
            volume = nearest;
        if (std::abs(volume) >= 0x1p63L)
            throw std::overflow_error("Hydraulic flow exceeds the step volume range");
        return static_cast<Microlitres>(volume);
    }

    /// @brief Check the range of a valve command.
    /// @details Nonfinite and out-of-range fractions throw std::invalid_argument.
    /// @param opening Fraction of rated capacity.
    void validateOpening(double opening)
    {
        if (!std::isfinite(opening) || opening < 0 || opening > 1)
            throw std::invalid_argument("Invalid valve opening");
    }

    /// @brief Resolve a device supply for one tick.
    /// @details An undeclared dependency needs no signal.
    /// @param signal Optional project supply key.
    /// @param commands Current step inputs.
    /// @return Whether power permits operation.
    bool supplied(std::optional<Id> signal, const HydraulicCommands& commands)
    {
        return !signal || (commands.power.contains(*signal) && commands.power.at(*signal));
    }

    /// @brief Sample the opening stock of an automatic lift.
    /// @details Permission changes suspend actual flow without clearing this latch.
    /// @param lift Session-local level command.
    /// @param stock Opening wet-well microlitres.
    void updateLift(RisingMain& lift, Microlitres stock)
    {
        if (stock >= lift.start)
            lift.running = true;
        else if (stock <= lift.stop)
            lift.running = false;
    }

    /// @brief Valid lift duty.
    /// @details Check compatible wastewater classes, operating levels and design flow.
    /// @param well Input well.
    /// @param lift Lift index.
    /// @param pipe Input pipe.
    /// @return Whether the fluid, wet well and design flow are compatible.
    static bool validLiftDuty(const UtilityNode& well, const RisingMain& lift, const PipeProfile& pipe)
    {
        return !((well.fluidClass() != lift.classes.foul && well.fluidClass() != lift.classes.combined)
            || lift.stop < 0 || lift.stop >= lift.start || lift.start > well.capacity
            || !std::isfinite(lift.designFlow) || lift.designFlow <= 0 || lift.designFlow > pipe.rated);
    }

    /// @brief Validate an opt-in rising main.
    /// @details The ordinary utility graph already requires equal service and fluid at each end.
    /// Invalid classes, limits or insufficient installed gain throw invalid_argument.
    /// @param network Validated topology.
    /// @param link Directed pump connection.
    /// @param pipe Hydraulic equipment and level settings.
    void validateLift(const UtilityNetwork& network, const UtilityLink& link, const PipeProfile& pipe)
    {
        const RisingMain& lift = *pipe.rising;
        lift.classes.validate();
        const UtilityNode& well = network.node(link.from);
        double rise = std::max(0.0, network.rise(link.id));
        if (!validLiftDuty(well, lift, pipe)
            || !std::isfinite(lift.maximumGain) || !pipe.gain || !pipe.power || link.reversible
            || *pipe.gain <= 0 || *pipe.gain > lift.maximumGain || *pipe.gain < rise + pipe.resistance * lift.designFlow)
            throw std::invalid_argument("Invalid rising main " + std::to_string(link.id));
    }

    /// @brief Resolve link permissions shared by dispatch and routing.
    /// @details Head and port stock affect the grant independently.
    /// @param pipe Current link settings.
    /// @param commands Current step inputs.
    /// @return First condition preventing operation, or None.
    UtilityBlock pipeBlock(const PipeProfile& pipe, const HydraulicCommands& commands)
    {
        if (pipe.condition.failed)
            return UtilityBlock::Failed;
        if (!pipe.opening)
            return UtilityBlock::Closed;
        if (!supplied(pipe.power, commands))
            return UtilityBlock::Power;
        if (pipe.gain && (!pipe.pump.enabled || !pipe.pump.available || (pipe.rising && !pipe.rising->running)))
            return UtilityBlock::Disabled;
        return pipe.opening * pipe.rated > 0 ? UtilityBlock::None : UtilityBlock::Capacity;
    }

    /// @brief Traverse an operating network under a hypothetical outage.
    /// @details Borrows topology and controls for one study or dispatch.
    struct ServiceGraph {
        const UtilityNetwork& network; ///< Installed topology.
        const std::map<Id, HeadProfile>& heads; ///< Pending source states.
        const std::map<Id, PipeProfile>& pipes; ///< Pending link settings.
        const WaterProcesses& devices; ///< Conversion ports.
        const HydraulicCommands& commands; ///< Current power signals.

        /// @brief Active routes.
        /// @details Follow open pipes and directed conversion stages.
        /// @param closed Input closed.
        /// @return Directed adjacency after applying closures.
        std::map<Id, std::vector<Id>> activeRoutes(const std::optional<Id>& closed)
        {
            std::map<Id, std::vector<Id>> routes;
            for (const auto& [id, pipe] : pipes) {
                if (closed == id || pipeBlock(pipe, commands) != UtilityBlock::None)
                    continue;
                const UtilityLink& link = network.link(id);
                routes[link.from].push_back(link.to);
                if (link.reversible)
                    routes[link.to].push_back(link.from);
            }
            for (const auto& [id, stage] : devices.stages) {
                if (activeStage(stage, commands))
                    routes[stage.from].push_back(stage.to);
            }
            return routes;
        }

        /// @brief Evaluate consumer service after pending control changes.
        /// @details Traverse each reachable node once, respecting link direction and conversion ports.

        /// @param source Optional single eligible source for a design study.
        /// @param closed Optional removed pipe for a single outage.
        /// @return Connectivity for marked consumers only.
        std::map<Id, bool> connectivity(std::optional<Id> source = { }, std::optional<Id> closed = { })
        {
            std::map<Id, bool> result;
            std::vector<Id> pending;
            for (const auto& [id, profile] : heads) {
                if (profile.consumer)
                    result[id] = false;
                if (profile.source.value_or(false) && (!source || *source == id))
                    pending.push_back(id);
            }
            if (result.empty() || pending.empty())
                return result;

            std::map<Id, std::vector<Id>> routes = activeRoutes(closed);
            std::set<Id> reached(pending.begin(), pending.end());
            while (!pending.empty()) {
                Id node = pending.back();
                pending.pop_back();
                for (Id next : routes[node]) {
                    if (reached.insert(next).second)
                        pending.push_back(next);
                }
            }
            for (auto& [id, connected] : result)
                connected = reached.contains(id);
            return result;
        }
    };

    /// @brief Calculate a constrained request using signed linear head loss.
    /// @details Only passive reversible pipes can pass a negative flow.
    /// @param pipe Device settings for this tick.
    /// @param reversible Whether reverse flow is permitted.
    /// @param from Source hydraulic head in metres.
    /// @param to Destination hydraulic head in metres.
    /// @param rise Elevation change in metres, used only by declared rising mains.
    /// @return Requested litres per second after device and rating limits.
    double flowRate(const PipeProfile& pipe, bool reversible, double from, double to, double rise)
    {
        double limit = pipe.rated * pipe.opening;
        long double difference = static_cast<long double>(from) - to + pipe.gain.value_or(0);
        if (pipe.rising)
            difference = *pipe.gain - std::max({ 0.0L, static_cast<long double>(rise), static_cast<long double>(to) - from });
        return static_cast<double>(std::clamp<long double>(difference / pipe.resistance, reversible ? -limit : 0, limit));
    }

    /// @brief Evaluate the surface level before any grants.
    /// @details Convert microlitres to cubic metres before dividing by tank area.
    /// @param profile Boundary or tank parameters.
    /// @param stock Opening volume in microlitres.
    /// @return Hydraulic head in metres.
    double head(const HeadProfile& profile, Microlitres stock)
    {
        return profile.base + (profile.area ? stock / 1e9 / *profile.area : 0);
    }
    /// @brief Validate a device capacity before any volume can be reserved.
    /// @details Also check that the maximum fixed-step grant is representable.
    /// @param rated Nonnegative litres per second.
    void validateRating(double rated)
    {
        if (!std::isfinite(rated) || rated < 0)
            throw std::invalid_argument("Invalid utility rate");
        stepVolume(rated);
    }

    /// @brief Validate explicit connections against the graph.
    /// @details Unknown or mismatched ports and impossible ratings reject construction.
    /// @param network Validated storage and pipe topology.
    /// @param devices Authored process settings.
    void validateProcesses(const UtilityNetwork& network, const WaterProcesses& devices)
    {
        auto requireClass = [&](Id id, const std::string& fluid) {
            if (network.node(id).fluidClass() != fluid)
                throw std::invalid_argument("Incompatible device class at node " + std::to_string(id));
        };
        for (const auto& [id, stage] : devices.stages) {
            if (stage.from == stage.to)
                throw std::invalid_argument("Treatment requires separate ports");
            requireClass(stage.from, stage.feed);
            requireClass(stage.to, stage.product);
            validateRating(stage.rated);
        }
        for (const auto& [id, device] : devices.returns)
            requireClass(device.from, device.fluid);
        for (const auto& [id, inlet] : devices.inlets) {
            if (!std::isfinite(inlet.site.x) || !std::isfinite(inlet.site.y))
                throw std::invalid_argument("Invalid surface inlet position");
            requireClass(inlet.to, inlet.fluid);
            validateRating(inlet.rated);
        }
        for (const auto& [id, outlet] : devices.outlets) {
            requireClass(outlet.node, outlet.fluid);
            validateRating(outlet.rated);
        }
    }

}

Microlitres activePipeRating(const PipeProfile& pipe, const HydraulicCommands& commands)
{
    return pipeBlock(pipe, commands) == UtilityBlock::None ? stepVolume(pipe.opening * pipe.rated) : 0;
}

bool activeStage(const TreatmentStage& stage, const HydraulicCommands& commands)
{
    return stage.enabled && stage.rated > 0 && supplied(stage.power, commands);
}

/// @brief Stage process grants against the hydraulic step's remaining budgets.
/// @details All references belong to the calling step. Nothing is published until R71 succeeds.
struct HydraulicNetwork::ProcessStep {
    const UtilityNetwork& network; ///< Opening stock and immutable geometry.
    const HydraulicCommands& commands; ///< Current step supplies and requests.
    const WaterProcesses& devices; ///< Proposed device states.
    std::map<Id, Microlitres>& available; ///< Unreserved opening stock.
    std::map<Id, Microlitres>& space; ///< Unreserved opening capacity.
    UtilityBatch& batch; ///< Pending debits and credits.
    HydraulicResult& report; ///< Pending observations.

    const OperationPlan* plan; ///< Optional boundary assignments.
    std::map<Id, Microlitres> budgets; ///< Residual shared allowance.

    /// @brief Open balances.
    /// @details Reserve only stock and space available at the start of this tick.
    /// @param heads Head profiles indexed by node.
    void openBalances(const std::map<Id, HeadProfile>& heads)
    {
        for (const auto& [id, profile] : heads) {
            available[id] = network.stock(id);
            space[id] = network.node(id).capacity - network.stock(id);
        }
    }

    /// @brief Apply leaks.
    /// @details Accumulate losses before allocating demand.
    /// @param pipes Pipe profiles indexed by link.
    void applyLeaks(const std::map<Id, PipeProfile>& pipes)
    {
        for (const auto& [id, pipe] : pipes) {
            Id port = network.link(id).from;
            Microlitres requested = stepVolume(pipe.condition.leakRate);
            Microlitres amount = std::min(requested, available.at(port));
            Microlitres& total = report.totalLoss[id];
            if (amount > std::numeric_limits<Microlitres>::max() - total)
                throw std::overflow_error("Cumulative leakage exceeds volume range");
            total += amount;
            report.loss[id] = { requested, amount };
            available.at(port) -= amount;
            if (amount)
                batch.external[port].leak += amount;
        }
    }

    /// @brief Serve demand.
    /// @details Limit requested deliveries by connectivity, pressure and stock.
    /// @param heads Head profiles indexed by node.
    void serveDemand(const std::map<Id, HeadProfile>& heads)
    {
        for (const auto& [id, amount] : commands.demand) {
            if (amount < 0)
                throw std::invalid_argument("Negative service request");
            const HeadProfile& profile = heads.at(id);
            double pressureHead = head(profile, network.stock(id)) - network.node(id).position.y;
            bool connected = !profile.consumer || report.connected.at(id);
            Microlitres accepted = connected && pressureHead >= profile.minimum ? std::min(amount, available.at(id)) : 0;
            available.at(id) -= accepted;
            batch.external[id].delivery = accepted;
            VolumeGrant& grant = report.delivery[id];
            grant = { amount, accepted };
            if (!connected)
                grant.block = UtilityBlock::Isolated;
            else if (pressureHead < profile.minimum)
                grant.block = UtilityBlock::Pressure;
            else if (accepted < amount)
                grant.block = UtilityBlock::Stock;
        }
    }

    /// @brief Validate boundary.
    /// @details Reject duplicate or incompatible external offers.
    /// @param id Identity of the item being processed.
    /// @param offer Input offer.
    void validateBoundary(Id id, const SupplyOffer& offer)
    {
        if (commands.input.contains(id) || offer.fluid != network.node(id).fluidClass() || offer.offered < 0 || offer.limit < 0
            || (offer.kind != SupplyKind::Import && offer.kind != SupplyKind::Abstraction))
            throw std::invalid_argument("Invalid supply boundary");
    }

    /// @brief Admit offers.
    /// @details Respect authorisation, source controls and free capacity.
    /// @param heads Head profiles indexed by node.
    void admitOffers(const std::map<Id, HeadProfile>& heads)
    {
        for (const auto& [id, offer] : commands.boundaries) {
            validateBoundary(id, offer);
            bool enabled = offer.authorised && offer.available && (!plan || !plan->sources.contains(id) || heads.at(id).source.value());
            Microlitres admitted = enabled ? std::min({ offer.offered, offer.limit, space.at(id) }) : 0;
            space.at(id) -= admitted;
            batch.external[id].input = admitted;
            UtilityBlock block = enabled ? UtilityBlock::Capacity : UtilityBlock::Disabled;
            report.origins.emplace(id, offer.kind);
            report.input[id] = { offer.offered, admitted, 0, admitted == offer.offered ? UtilityBlock::None : block };
        }
    }

    /// @brief Admit inputs.
    /// @details Respect source isolation and available capacity.
    /// @param heads Head profiles indexed by node.
    void admitInputs(const std::map<Id, HeadProfile>& heads)
    {
        for (const auto& [id, amount] : commands.input) {
            if (amount < 0 || (!network.node(id).fluid.empty() && !commands.inputClasses.contains(id)))
                throw std::invalid_argument("Invalid hydraulic input or missing fluid class");
            if (plan && plan->sources.contains(id) && !heads.at(id).source.value()) {
                report.input[id] = { amount, 0, 0, UtilityBlock::Disabled };
                continue;
            }
            Microlitres accepted = std::min(amount, space.at(id));
            space.at(id) -= accepted;
            batch.external[id].input = accepted;
            report.input[id] = { amount, accepted };
        }
    }

    /// @brief Admit returns.
    /// @details Route pending operational returns to assigned ports.
    /// @param operation Input operation.
    void admitReturns(OperationReport* operation)
    {
        if (operation) {
            for (const auto& [id, amount] : operation->pending) {
                Id port = plan->routes.at(id).receiver;
                Microlitres accepted = std::min(amount, space.at(port));
                operation->offers[id] = { amount, accepted, 0, accepted == amount ? UtilityBlock::None : UtilityBlock::Capacity };
                space.at(port) -= accepted;
                batch.external[port].input += accepted;
            }
        }
    }

    /// @brief Transfer pipes.
    /// @details Reserve signed flows against the remaining stock and space.
    /// @param pipes Pipe profiles indexed by link.
    /// @param heads Head profiles indexed by node.
    void transferPipes(const std::map<Id, PipeProfile>& pipes, const std::map<Id, HeadProfile>& heads)
    {
        for (const auto& [id, profile] : pipes) {
            const UtilityLink& link = network.link(id);
            UtilityBlock block = pipeBlock(profile, commands);
            double rate = block == UtilityBlock::None ? flowRate(profile, link.reversible, head(heads.at(link.from), network.stock(link.from)), head(heads.at(link.to), network.stock(link.to)), profile.rising ? network.rise(id) : 0) : 0;
            Microlitres requested = stepVolume(rate);
            Microlitres& source = available.at(requested < 0 ? link.to : link.from);
            Microlitres& sink = space.at(requested < 0 ? link.from : link.to);
            Microlitres accepted = std::min({ std::abs(requested), source, sink });
            if (block == UtilityBlock::None && !requested)
                block = rate == 0 ? UtilityBlock::Pressure : UtilityBlock::Capacity;
            if (accepted < std::abs(requested))
                block = accepted == source ? UtilityBlock::Stock : UtilityBlock::Capacity;
            source -= accepted;
            sink -= accepted;
            Microlitres signedAmount = requested < 0 ? -accepted : accepted;
            report.rates[id] = rate;
            report.flow[id] = { requested, signedAmount, 0, block };
            batch.transfers[id] = signedAmount;
        }
    }

    /// @brief Return to surface.
    /// @details Stage mobile fluid credits within each active cell limit.
    /// @param field Input field.
    /// @param pending Updated pending.
    void returnToSurface(FloodField* field, std::map<Id, FloodField::Balance>& pending)
    {
        for (const auto& [id, amount] : commands.returns) {
            const SurfaceReturn& device = devices.returns.at(id);
            if (!field || amount < 0)
                throw std::invalid_argument("Invalid surface return request");
            const DrainageCell& cell = field->m_cells.at(device.cell);
            if (cell.target == DrainTarget::Exit)
                throw std::invalid_argument("Cannot return to boundary exit");
            VolumeGrant& grant = report.returns[id];
            grant.requested = amount;
            if (!field->m_active.contains(device.cell))
                continue;
            FloodField::Balance& balance = field->stage(pending, device.cell);
            Microlitres spaceLeft = std::max<Microlitres>(0, cell.returnLimit - balance.total);
            Microlitres& opening = available.at(device.from);
            grant.accepted = std::min({ amount, opening, spaceLeft });
            opening -= grant.accepted;
            balance.total += grant.accepted;
            balance.mobile[device.fluid] += grant.accepted;
            batch.external[device.from].discharge += grant.accepted;
        }
    }

    /// @brief Classify inputs.
    /// @details Attach the receiving fluid class to all positive credits.
    void classifyInputs()
    {
        for (auto& [id, exchange] : batch.external) {
            if (exchange.input)
                exchange.inputClass = network.node(id).fluidClass();
        }
    }

    /// @brief Reserve a release at a receiving boundary.
    /// @details Without a plan the outlet rating alone applies.
    /// @param id Outlet identity.
    /// @param amount Eligible microlitres.
    /// @return Accepted volume.
    Microlitres reserve(Id id, Microlitres amount)
    {
        if (!plan)
            return amount;
        Microlitres& left = budgets.at(plan->receivers.at(id));
        amount = std::min(amount, left);
        left -= amount;
        return amount;
    }

    /// @brief Convert only the volume granted to each stage.
    /// @details Devices debit the input class and credit exactly as much product.
    void treat()
    {
        for (const auto& [id, stage] : devices.stages) {
            Microlitres requested = stage.enabled && supplied(stage.power, commands) ? stepVolume(stage.rated) : 0;
            Microlitres amount = std::min({ requested, available.at(stage.from), space.at(stage.to) });
            available.at(stage.from) -= amount;
            space.at(stage.to) -= amount;
            batch.external[stage.from].discharge += amount;
            batch.external[stage.to].input += amount;
            report.treatment[id] = { requested, amount };
        }
    }

    /// @brief Capture rain.
    /// @details Reserve available microlitres at the inlet grid cell.
    /// @param rain Input rain.
    /// @param taken Updated taken.
    /// @param grant Updated grant.
    /// @param inlet Input inlet.
    void captureRain(const std::shared_ptr<const RainField>& rain, std::map<size_t, Microlitres>& taken, VolumeGrant& grant, const SurfaceInlet& inlet)
    {
        constexpr double units = RainField::spacing * RainField::spacing * 1000000.;

        glm::dvec2 offset = (inlet.site - glm::dvec2(rain->origin)) / double(RainField::spacing);
        if (!(offset.x >= 0 && offset.y >= 0 && offset.x < RainField::side && offset.y < RainField::side))
            return;
        size_t cell = static_cast<size_t>(offset.y) * RainField::side + static_cast<size_t>(offset.x);
        double volume = rain->cells[cell].water * units;
        if (!std::isfinite(volume) || volume < 0 || volume >= 0x1p63)
            throw std::invalid_argument("Invalid inlet water depth");
        Microlitres& reserved = taken[cell];
        grant.requested = std::min(stepVolume(inlet.rated), static_cast<Microlitres>(volume) - reserved);
        grant.accepted = std::min(grant.requested, space.at(inlet.to));
        reserved += grant.accepted;
        space.at(inlet.to) -= grant.accepted;
        batch.external[inlet.to].input += grant.accepted;
    }

    /// @brief Remove captured rain.
    /// @details Update only cells with a nonzero withdrawal.
    /// @param rain Input rain.
    /// @param taken Input taken.
    /// @return Updated snapshot or the original field when no water was removed.
    std::shared_ptr<const RainField> removeCapturedRain(const std::shared_ptr<const RainField>& rain, const std::map<size_t, Microlitres>& taken)
    {
        constexpr double units = RainField::spacing * RainField::spacing * 1000000.;

        std::shared_ptr<RainField> next;
        for (const auto& [cell, amount] : taken) {
            if (!amount)
                continue;
            if (!next)
                next = std::make_shared<RainField>(*rain);
            double remaining = rain->cells[cell].water * units - amount;
            float depth = static_cast<float>(remaining / units);
            if (std::abs(depth * units - remaining) > .5)
                throw std::overflow_error("Rain depth cannot represent the captured volume");
            next->cells[cell].water = depth;
        }
        return next ? next : rain;
    }

    /// @brief Reserve capture against each distinct world cell once.
    /// @details Resolve moving origins every tick. Keep sub-microlitre water in the cell.
    /// @param rain Published opening grid or null when outside a rain session.
    /// @param field Optional persistent typed field.
    /// @param pending Uncommitted cell balances.
    /// @return Replacement snapshot on capture, otherwise the original pointer.
    std::shared_ptr<const RainField> capture(const std::shared_ptr<const RainField>& rain, FloodField* field, std::map<Id, FloodField::Balance>& pending)
    {

        std::map<size_t, Microlitres> taken;
        for (const auto& [id, inlet] : devices.inlets) {
            VolumeGrant& grant = report.capture[id];
            if (inlet.cell && field && field->m_cells.at(*inlet.cell).target != DrainTarget::Inlet)
                throw std::invalid_argument("Surface capture requires an inlet terminal");
            if (!inlet.enabled || !supplied(inlet.power, commands))
                continue;
            if (inlet.cell) {
                if (!field || !field->m_active.contains(*inlet.cell))
                    continue;
                FloodField::Balance& balance = field->stage(pending, *inlet.cell);
                Microlitres& mobile = balance.mobile[inlet.fluid];
                grant.requested = std::min(stepVolume(inlet.rated), mobile);
                grant.accepted = std::min(grant.requested, space.at(inlet.to));
                mobile -= grant.accepted;
                balance.total -= grant.accepted;
                space.at(inlet.to) -= grant.accepted;
                batch.external[inlet.to].input += grant.accepted;
                continue;
            }
            if (!rain)
                continue;
            captureRain(rain, taken, grant, inlet);
        }
        return removeCapturedRain(rain, taken);
    }

    /// @brief Share excess between eligible outlets in stable order.
    /// @details Retain all excess if the receiver can still store water after normal debits.
    /// @param receiver Node offered more than it can admit.
    /// @param excess Positive unaccepted microlitres still at the sender.
    /// @return Total microlitres diverted from this offer.
    Microlitres divert(Id receiver, Microlitres excess)
    {
        if (!excess || space.at(receiver) || available.at(receiver) != network.stock(receiver))
            return 0;
        Microlitres remaining = excess;
        for (const auto& [id, outlet] : devices.outlets) {
            if (!outlet.enabled || !supplied(outlet.power, commands) || !outlet.overflow || outlet.node != receiver)
                continue;
            Microlitres& released = report.discharge.at(id).volume;
            Microlitres amount = reserve(id, std::min(remaining, stepVolume(outlet.rated) - released));
            remaining -= amount;
            released += amount;
            if (!remaining)
                break;
        }
        return excess - remaining;
    }

    /// @brief Release outlets.
    /// @details Check release requests and reserve receiving capacity.
    /// @param releases Input releases.
    void releaseOutlets(const std::map<Id, Microlitres>& releases)
    {
        for (const auto& [id, outlet] : devices.outlets) {
            OutletRelease& release = report.discharge[id];
            release.fluid = outlet.fluid;
            if (!outlet.enabled)
                release.block = UtilityBlock::Disabled;
            else if (!supplied(outlet.power, commands))
                release.block = UtilityBlock::Power;
            else if (!stepVolume(outlet.rated))
                release.block = UtilityBlock::Capacity;
        }
        for (const auto& [id, amount] : releases) {
            const DischargeOutlet& outlet = devices.outlets.at(id);
            if (outlet.overflow || amount < 0)
                throw std::invalid_argument("Invalid ordinary release request");
            Microlitres& stock = available.at(outlet.node);
            OutletRelease& release = report.discharge.at(id);
            release.requested = amount;
            if (release.block != UtilityBlock::None)
                continue;
            Microlitres granted = reserve(id, std::min({ stock, amount, stepVolume(outlet.rated) }));
            if (granted < amount)
                release.block = granted == stock ? UtilityBlock::Stock : UtilityBlock::Capacity;
            stock -= granted;
            batch.external[outlet.node].discharge += granted;
            release.volume = granted;
        }
    }

    /// @brief Process scheduled releases before exceptional overflow.
    /// @details External offers precede link offers. Only the latter require a network debit.
    /// @param releases Requested ordinary outlet volumes in microlitres.
    void discharge(const std::map<Id, Microlitres>& releases)
    {
        releaseOutlets(releases);
        if (devices.outlets.empty())
            return;
        for (auto& [id, offer] : report.input)
            if (!report.origins.contains(id) && offer.block != UtilityBlock::Disabled)
                offer.diverted = divert(id, offer.rejected());
        for (auto& [id, offer] : report.flow) {
            // A lift can only pump into reserved receiver space.
            if (report.liftRunning.contains(id))
                continue;
            const UtilityLink& link = network.link(id);
            bool reverse = offer.requested < 0;
            Id sender = reverse ? link.to : link.from;
            Id receiver = reverse ? link.from : link.to;
            Microlitres& stock = available.at(sender);
            Microlitres amount = divert(receiver, std::min(stock, std::abs(offer.rejected())));
            stock -= amount;
            batch.external[sender].discharge += amount;
            offer.diverted = reverse ? -amount : amount;
        }
    }
};

/// @brief Validate pipe.
/// @details Check resistance, pump orientation, opening and flow limits.
/// @param pipe Input pipe.
/// @param link Input link.
static void validatePipe(const PipeProfile& pipe, const UtilityLink& link)
{
    if (!std::isfinite(pipe.resistance) || pipe.resistance <= 0 || !std::isfinite(pipe.rated) || pipe.rated < 0
        || (pipe.gain && (link.reversible || !std::isfinite(*pipe.gain) || *pipe.gain < 0)))
        throw std::invalid_argument("Invalid hydraulic profile on link " + std::to_string(link.id));
    validateOpening(pipe.opening);
    validateRating(pipe.condition.leakRate);
    stepVolume(pipe.rated);
}

HydraulicNetwork::HydraulicNetwork(const UtilityGraph& graph, std::map<Id, HeadProfile> heads, std::map<Id, PipeProfile> pipes, WaterProcesses processes)
    : m_processes(std::move(processes))
    , m_network(graph)
    , m_heads(std::move(heads))
    , m_pipes(std::move(pipes))
{
    validateProcesses(m_network, m_processes);
    if (m_heads.size() != graph.nodes.size() || m_pipes.size() != graph.links.size())
        throw std::invalid_argument("Incomplete hydraulic profiles");
    for (const UtilityNode& node : graph.nodes) {
        if (!m_heads.contains(node.id))
            throw std::invalid_argument("Missing hydraulic node profile");
        validateHead(node, m_heads.at(node.id));
    }
    for (const UtilityLink& link : graph.links) {
        if (!m_pipes.contains(link.id))
            throw std::invalid_argument("Missing pipe profile");
        PipeProfile& pipe = m_pipes.at(link.id);
        validatePipe(pipe, link);
        if (pipe.rising) {
            validateLift(m_network, link, pipe);
            updateLift(*pipe.rising, stock(link.from));
        }
    }
}

/// @brief Validate site.
/// @details Require bounded service pressure at a consumer.
/// @param heads Head profiles indexed by node.
/// @param id Identity of the item being processed.
/// @param site Input site.
static void validateSite(const std::map<Id, HeadProfile>& heads, Id id, const PressureSite& site)
{
    if (!heads.at(id).consumer || !std::isfinite(site.minimum) || !std::isfinite(site.maximum) || site.minimum < 0 || site.minimum > site.maximum || (site.elevation && !std::isfinite(*site.elevation)))
        throw std::invalid_argument("Invalid pressure site");
}

/// @brief Index supply losses.
/// @details Index eligible sources with known elevation.
/// @param site Input site.
/// @param heads Head profiles indexed by node.
/// @param bySource Updated by source.
/// @param id Identity of the item being processed.
static void indexSupplyLosses(const PressureSite& site, const std::map<Id, HeadProfile>& heads, std::map<Id, std::vector<Id>>& bySource, Id id)
{
    for (const auto& [source, loss] : site.losses) {
        if (!heads.at(source).source.has_value() || !std::isfinite(loss) || loss < 0)
            throw std::invalid_argument("Invalid supply route");
        if (site.elevation && *heads.at(source).source)
            bySource[source].push_back(id);
    }
}

std::map<Id, DistrictReading> HydraulicNetwork::districts(const std::map<Id, PressureSite>& sites, const std::map<Id, bool>& power) const
{
    HydraulicCommands signals;
    signals.power = power;
    std::map<Id, DistrictReading> result;
    std::map<Id, std::vector<Id>> bySource;
    for (const auto& [id, site] : sites) {
        validateSite(m_heads, id, site);
        result[id] = { site.elevation ? PressureBand::Isolated : PressureBand::UnknownElevation, site.minimum, site.maximum };
        indexSupplyLosses(site, m_heads, bySource, id);
    }
    for (const auto& [source, consumers] : bySource) {
        std::map<Id, bool> reachable = ServiceGraph { m_network, m_heads, m_pipes, m_processes, signals }.connectivity(source);
        double supply = head(m_heads.at(source), stock(source));
        for (Id id : consumers) {
            if (!reachable.at(id))
                continue;
            const PressureSite& site = sites.at(id);
            double loss = site.losses.at(source);
            double residual = supply - *site.elevation - loss;
            if (!std::isfinite(residual))
                throw std::overflow_error("Unrepresentable residual head");
            DistrictReading& best = result.at(id);
            auto rank = [&](double pressureHead, double routeLoss, Id key) {
                long double violation = std::abs(static_cast<long double>(pressureHead) - std::clamp(pressureHead, site.minimum, site.maximum));
                return std::tuple { violation, routeLoss, key };
            };
            if (best.source && rank(*best.residual, *best.loss, *best.source) <= rank(residual, loss, source))
                continue;
            best.source = source;
            best.loss = loss;
            best.residual = residual;
            best.band = residual < site.minimum ? PressureBand::Low : residual > site.maximum ? PressureBand::High
                                                                                              : PressureBand::Within;
        }
    }
    return result;
}

IsolationReport HydraulicNetwork::isolation(const std::set<Id>& closures, const std::map<Id, bool>& power) const
{
    HydraulicCommands signals;
    signals.power = power;
    IsolationReport report;
    std::map<Id, bool> baseline = ServiceGraph { m_network, m_heads, m_pipes, m_processes, signals }.connectivity();
    for (const auto& [id, served] : baseline) {
        if (!served)
            report.initial.insert(id);
    }
    for (Id link : closures) {
        m_network.link(link);
        std::set<Id>& lost = report.affected[link];
        for (const auto& [id, served] : ServiceGraph { m_network, m_heads, m_pipes, m_processes, signals }.connectivity({ }, link)) {
            if (!served && baseline.at(id))
                lost.insert(id);
        }
    }
    return report;
}

double HydraulicNetwork::pressure(Id id) const
{
    return head(m_heads.at(id), stock(id)) - m_network.node(id).position.y;
}

const HydraulicResult& HydraulicNetwork::step(const HydraulicCommands& commands)
{
    std::shared_ptr<const RainField> dry;
    return step(commands, dry);
}

const HydraulicResult& HydraulicNetwork::step(const HydraulicCommands& commands, std::shared_ptr<const RainField>& rain)
{
    return step(commands, rain, nullptr);
}

const HydraulicResult& HydraulicNetwork::step(const HydraulicCommands& commands, FloodField& field)
{
    std::shared_ptr<const RainField> rain;
    return step(commands, rain, &field);
}

const HydraulicResult& HydraulicNetwork::step(const HydraulicCommands& commands, std::shared_ptr<const RainField>& rain, FloodField* field)
{
    return dispatch(commands, rain, field, nullptr, nullptr);
}

/// @brief Apply device controls.
/// @details Set enabled states and verify incoming fluid classes.
/// @param devices Updated devices.
/// @param commands Control requests for this tick.
/// @param network Network under evaluation.
static void applyDeviceControls(WaterProcesses& devices, const HydraulicCommands& commands, const UtilityNetwork& network)
{
    for (const auto& [id, enabled] : commands.stages)
        devices.stages.at(id).enabled = enabled;
    for (const auto& [id, enabled] : commands.inlets)
        devices.inlets.at(id).enabled = enabled;
    for (const auto& [id, enabled] : commands.outlets)
        devices.outlets.at(id).enabled = enabled;
    for (const auto& [id, fluid] : commands.inputClasses) {
        if (!commands.input.contains(id) || fluid != network.node(id).fluidClass())
            throw std::invalid_argument("Incompatible external fluid");
    }
}

/// @brief Apply profiles.
/// @details Validate changes on staged head and pipe profiles.
/// @param commands Control requests for this tick.
/// @param heads Head profiles indexed by node.
/// @param network Network under evaluation.
/// @param pipes Pipe profiles indexed by link.
static void applyProfiles(const HydraulicCommands& commands, std::map<Id, HeadProfile>& heads, const UtilityNetwork& network, std::map<Id, PipeProfile>& pipes)
{
    for (const auto& [id, value] : commands.heads) {
        HeadProfile& profile = heads.at(id);
        profile.base = value;
        validateHead(network.node(id), profile);
    }
    for (const auto& [id, value] : commands.openings) {
        validateOpening(value);
        pipes.at(id).opening = value;
    }
    for (const auto& [id, state] : commands.pumps) {
        PipeProfile& pipe = pipes.at(id);
        if (!pipe.gain)
            throw std::invalid_argument("No pump on link " + std::to_string(id));
        pipe.pump = state;
    }

    for (const auto& [id, condition] : commands.conditions) {
        validateRating(condition.leakRate);
        pipes.at(id).condition = condition;
    }
    for (const auto& [id, enabled] : commands.sources) {
        HeadProfile& profile = heads.at(id);
        if (!profile.source.has_value())
            throw std::invalid_argument("Not a declared service source");
        profile.source = enabled;
    }
}

const HydraulicResult& HydraulicNetwork::dispatch(const HydraulicCommands& commands, std::shared_ptr<const RainField>& rain, FloodField* field, const OperationPlan* plan, OperationReport* operation)
{
    if (m_completed == std::numeric_limits<std::uint64_t>::max())
        throw std::overflow_error("Hydraulic step counter exhausted");
    WaterProcesses devices = m_processes;
    applyDeviceControls(devices, commands, m_network);
    std::map<Id, HeadProfile> heads = m_heads;
    std::map<Id, PipeProfile> pipes = m_pipes;
    applyProfiles(commands, heads, m_network, pipes);
    HydraulicResult report;
    for (auto& [id, pipe] : pipes) {
        if (pipe.rising) {
            updateLift(*pipe.rising, stock(m_network.link(id).from));
            report.liftRunning[id] = pipe.rising->running;
        }
    }
    report.connected = ServiceGraph { m_network, heads, pipes, devices, commands }.connectivity();
    report.totalLoss = m_last.totalLoss;
    UtilityBatch batch;
    std::map<Id, Microlitres> available, space;
    ProcessStep processes { m_network, commands, devices, available, space, batch, report, plan, { } };

    processes.openBalances(heads);
    processes.applyLeaks(pipes);
    processes.serveDemand(heads);
    processes.admitOffers(heads);
    processes.admitInputs(heads);
    processes.admitReturns(operation);
    processes.transferPipes(pipes, heads);

    if (plan)
        processes.budgets = plan->limits;
    processes.treat();
    std::map<Id, FloodField::Balance> pending;
    std::shared_ptr<const RainField> next = processes.capture(rain, field, pending);
    processes.returnToSurface(field, pending);
    processes.discharge(commands.releases);
    processes.classifyInputs();
    m_network.apply(batch);
    if (field)
        field->commit(pending);
    rain = std::move(next);
    m_processes = std::move(devices);
    m_heads.swap(heads);
    m_pipes.swap(pipes);
    m_last = std::move(report);
    ++m_completed;
    return m_last;
}

HydraulicSnapshot HydraulicNetwork::snapshot() const
{
    if (!m_completed)
        throw std::logic_error("No completed hydraulic step");
    auto readings = std::make_shared<HydraulicDiagnostics>();
    readings->step = m_completed;
    constexpr double units = 1000000;
    for (const auto& [id, profile] : m_heads) {
        VolumeGrant demand { };
        if (m_last.delivery.contains(id))
            demand = m_last.delivery.at(id);
        std::optional<bool> connected;
        if (profile.consumer) {
            connected = m_last.connected.at(id);
            if (!*connected)
                demand.block = UtilityBlock::Isolated;
        }
        readings->nodes[id] = { fluidClass(id), pressure(id), demand.requested / units, demand.accepted / units, demand.block, connected };
    }
    for (const auto& [id, flow] : m_last.flow) {
        readings->links[id] = { fluidClass(m_network.link(id).from), flow.requested / units, flow.accepted / units, flow.diverted / units,
            m_last.loss.at(id).accepted / units, m_last.totalLoss.at(id) / units, flow.block };
    }
    for (const auto& [id, release] : m_last.discharge)
        readings->outlets[id] = { release.fluid, release.requested / units, release.volume / units, release.block };
    return readings;
}

System hydraulicSystem(HydraulicNetwork initial, HydraulicPlanner planner, std::optional<Id> rainEntity, std::function<void(HydraulicSnapshot)> observer)
{
    return [water = std::move(initial), planner = std::move(planner), rainEntity, observer = std::move(observer)](World& world, const Step& tick) mutable {
        HydraulicCommands commands = planner ? planner(water, tick) : HydraulicCommands { };
        if (rainEntity && world.contains(*rainEntity) && world.at(*rainEntity).surface)
            water.step(commands, world.at(*rainEntity).surface->rainField);
        else
            water.step(commands);
        if (observer)
            observer(water.snapshot());
    };
}
}
