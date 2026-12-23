#include <algorithm>
#include <cmath>
#include <limits>
#include <orion/Foul.h>
#include <stdexcept>

namespace Orion {
namespace {
    /// @brief Check a binding or tick precondition.
    /// @details Throws invalid_argument before publication.
    /// @param valid Required predicate.
    /// @param reason Failure description.
    void require(bool valid, const char* reason)
    {
        if (!valid)
            throw std::invalid_argument(reason);
    }
    /// @brief Locate a gravity fault in flow order.
    /// @details An unknown independent obstacle can prevent review without a local fault.
    /// @param reaches Directed samples.
    /// @param review Reconciled profiles and conflicts.
    /// @return First implicated reach if known.
    std::optional<Id> obstruction(const std::vector<GravityReach>& reaches, const GravityReview& review)
    {
        std::set<Id> crossings;
        for (const ClearanceConflict& conflict : review.crossings) {
            crossings.insert(conflict.first);
            crossings.insert(conflict.second);
        }
        for (const GravityReach& reach : reaches)
            if (review.unknown.contains(reach.id) || review.undersized.contains(reach.id) || review.joints.contains(reach.from) || crossings.contains(reach.id) || review.profiles.at(reach.id).inverts.empty())
                return reach.id;
        return { };
    }
    /// @brief Evaluate one candidate against the common corridor register.
    /// @details Compose existing gravity and lift validation without mutating fixed observations.
    /// @param study Operating frontier.
    /// @param arcs Borrowed arc index.
    /// @param option Project alternative.
    /// @param review Output diagnostics.
    /// @param origin Output route if feasible.
    /// @return Total cost on success.
    std::optional<double> evaluate(const FoulStudy& study, const std::map<Id, const CollectorArc*>& arcs, const FoulAlternative& option, FoulReview& review, CollectionOrigin& origin)
    {
        review.status = FoulStatus::Path;
        origin.store = study.store;
        Id node = origin.store.id;
        const std::string& fluid = origin.store.fluidClass();
        std::set<Id> visited { node };
        double cost = 0;
        auto append = [&](Id id) {
            review.failedReach = id;
            if (!arcs.contains(id) || study.network.terminals.contains(node))
                return false;
            const CollectorArc& arc = *arcs.at(id);
            if (!arc.permitted || arc.from != node || arc.fluid != fluid || !visited.insert(arc.to).second)
                return false;
            cost += arc.cost;
            if (!std::isfinite(cost))
                throw std::overflow_error("Foul route cost overflow");
            origin.path.push_back(id);
            node = arc.to;
            return true;
        };
        if (option.rising && !append(*option.rising))
            return { };
        for (const GravityReach& reach : option.gravity) {
            if (!append(reach.id) || reach.from != arcs.at(reach.id)->from || reach.to != node)
                return { };
        }
        if (origin.path.empty() || !study.network.terminals.contains(node) || study.network.terminals.at(node) != fluid)
            return { };
        if (option.rising || option.lift) {
            review.failedReach = option.rising;
            review.status = FoulStatus::Equipment;
            if (!option.rising || !option.lift || !option.authorised || !option.lift->pipe.power || !*option.lift->pipe.power)
                return { };
            origin.lift = option.lift;
            try {
                CollectionPlan plan;
                plan.network = study.network;
                plan.origins.emplace(origin.store.id, origin);
                static_cast<void>(CollectionSession(std::move(plan)));
            } catch (const std::invalid_argument&) {
                return { };
            }
        }
        if (!option.gravity.empty()) {
            review.geometry = reviewGravity(option.gravity, study.limits, study.walls);
            if (!review.geometry->accepted) {
                review.status = FoulStatus::Geometry;
                review.failedReach = obstruction(option.gravity, *review.geometry);
                return { };
            }
        }
        review.failedReach.reset();
        review.status = FoulStatus::Feasible;
        return cost;
    }
    /// @brief Add incoming inventory with checked arithmetic.
    /// @details Reject negative or incompatible arrivals before credits.
    /// @param arrivals Origin accounts.
    /// @param id Receiving origin.
    /// @param fluid Effective class.
    /// @param amount Additional whole microlitres.
    void credit(std::map<Id, CollectionVolume>& arrivals, Id id, const std::string& fluid, Microlitres amount)
    {
        auto [it, inserted] = arrivals.try_emplace(id, fluid, 0);
        CollectionVolume& row = it->second;
        require(row.fluid == fluid && row.amount >= 0 && amount >= 0, "Invalid foul arrival");
        if (amount > std::numeric_limits<Microlitres>::max() - row.amount)
            throw std::overflow_error("Foul arrival overflow");
        row.amount += amount;
    }
}
FoulDecision completeFoul(const FoulStudy& study)
{
    CollectionPlan topology;
    topology.network = study.network;
    static_cast<void>(CollectionSession(std::move(topology)));
    static_cast<void>(UtilityNetwork({ { study.store }, { } }));
    const SewerClasses& classes = study.network.classes;
    require(study.store.fluidClass() == classes.foul || study.store.fluidClass() == classes.combined, "Invalid foul frontier");
    std::map<Id, const CollectorArc*> arcs;
    for (const CollectorArc& arc : study.network.arcs)
        arcs.emplace(arc.id, &arc);
    FoulDecision decision;
    for (const FoulAlternative& option : study.alternatives)
        require(!option.key.empty() && decision.reviews.try_emplace(option.key).second, "Invalid alternative identity");
    for (bool pumped : { false, true }) {
        double best = 0;
        for (const FoulAlternative& option : study.alternatives) {
            if ((option.rising || option.lift) != pumped)
                continue;
            CollectionOrigin origin;
            std::optional<double> cost = evaluate(study, arcs, option, decision.reviews.at(option.key), origin);
            if (cost && (!decision.selected || *cost < best || (*cost == best && option.key < *decision.selected))) {
                best = *cost;
                decision.selected = option.key;
                decision.origin = std::move(origin);
            }
        }
        if (decision.selected)
            break;
    }
    return decision;
}

FoulSession::FoulSession(FoulPlan plan)
    : m_collection(plan.collection)
    , m_routes(std::move(plan.routes))
    , m_surfaces(std::move(plan.surfaces))
{
    const CollectionPlan& c = plan.collection;
    const SewerClasses& classes = c.network.classes;
    for (const auto& [id, origin] : c.origins) {
        require(id != 0, "Invalid foul origin");
        if (origin.lift)
            require(plan.authorisedLifts.erase(id) && origin.lift->pipe.power && *origin.lift->pipe.power, "Unbound lift");
        m_last.held[id] = 0;
    }
    require(plan.authorisedLifts.empty(), "Unknown lift permission");
    for (const auto& [id, route] : m_routes) {
        require(id && route.fraction >= 0 && route.fraction <= 10000 && (route.fluid == classes.foul || route.fluid == classes.combined), "Invalid foul share");
        if (route.receiver)
            require(c.origins.contains(route.receiver) && c.origins.at(route.receiver).store.fluidClass() == route.fluid, "Invalid return binding");
        m_last.services[id] = { };
    }
    require(m_surfaces.size() == c.outlets.size(), "Missing receiving store");
    for (const auto& [id, node] : m_surfaces) {
        require(id && id == node.id && c.outlets.contains(id) && node.fluidClass() == c.outlets.at(id).fluid, "Invalid receiving store");
        static_cast<void>(UtilityNetwork({ { node }, { } }));
        m_last.surfaceStock[id] = node.initial;
    }
}

FoulFrame FoulSession::reserve(CollectionSession& trial, const PotableFrame& water, CollectionInput input) const
{
    require(water.tick && water.tick - 1 == m_last.collection.tick && water.balance.status == SolveStatus::Converged, "Uncommitted or out-of-order potable frame");
    require(input.outletRoom.empty() && water.readings.size() == m_routes.size(), "Inconsistent foul register");
    FoulFrame frame;
    frame.infiltration = input.incoming;
    for (const auto& [id, amount] : m_last.held)
        if (amount)
            credit(input.incoming, id, m_last.collection.balances.at(id).fluid, amount);
    for (const auto& [id, delivery] : water.hydraulics.delivery)
        require(m_routes.contains(id) && water.readings.contains(id) && water.readings.at(id).requested, "Unregistered delivery");
    for (const auto& [id, route] : m_routes) {
        require(water.readings.contains(id), "Missing potable observation");
        const DistributionReading& reading = water.readings.at(id);
        Microlitres delivered = 0;
        if (reading.requested) {
            require(water.hydraulics.delivery.contains(id), "Missing committed grant");
            const VolumeGrant& grant = water.hydraulics.delivery.at(id);
            require(grant.accepted >= 0 && grant.accepted <= grant.requested && grant.requested == *reading.requested && reading.delivered == grant.accepted && reading.shortfall == grant.requested - grant.accepted && (!grant.accepted || reading.reachable), "Invalid potable grant");
            delivered = grant.accepted;
        } else
            require(!reading.delivered && !reading.shortfall, "Unknown demand with delivery");
        const ServiceSettlement& prior = m_last.services.at(id);
        ServiceSettlement& row = frame.services[id] = settleDelivery(delivered, route.fraction, prior.fractionCarry, route.receiver != 0);
        row.offered = prior.queued;
        if (row.offered) {
            credit(input.incoming, route.receiver, route.fluid, row.offered);
            row.accepted = row.offered;
        }
    }
    for (const auto& [id, node] : m_surfaces)
        input.outletRoom[id] = node.capacity - m_last.surfaceStock.at(id);
    frame.collection = trial.step(input);
    for (const auto& [id, balance] : frame.collection.balances)
        frame.held[id] = balance.rejected;
    for (const auto& [id, amount] : frame.collection.surcharge)
        frame.surfaceStock[id] = m_last.surfaceStock.at(id) + amount;
    return frame;
}
const CollectionSlot& FoulSession::integrate(const std::vector<Microlitres>& deliveries, CollectionInput input)
{
    require(input.outletRoom.empty() && deliveries.size() == m_routes.size(), "Invalid staged delivery counts");
    m_last.infiltration = input.incoming;
    for (const auto& [id, amount] : m_last.held)
        if (amount)
            credit(input.incoming, id, m_last.collection.balances.at(id).fluid, amount);
    size_t index = 0;
    auto service = m_last.services.begin();
    for (const auto& [id, route] : m_routes) {
        ServiceSettlement& row = service++->second;
        Microlitres offered = row.queued;
        row = settleDelivery(deliveries[index++], route.fraction, row.fractionCarry, route.receiver != 0);
        row.offered = row.accepted = offered;
        if (offered)
            credit(input.incoming, route.receiver, route.fluid, offered);
    }
    for (const auto& [id, node] : m_surfaces)
        input.outletRoom[id] = node.capacity - m_last.surfaceStock.at(id);
    m_last.collection = m_collection.step(input);
    for (const auto& [id, balance] : m_last.collection.balances)
        m_last.held[id] = balance.rejected;
    for (const auto& [id, amount] : m_last.collection.surcharge)
        m_last.surfaceStock.at(id) += amount;
    return m_last.collection;
}
FoulFrame FoulSession::preview(const PotableFrame& water, const CollectionInput& input) const
{
    CollectionSession trial = m_collection;
    return reserve(trial, water, input);
}
FoulFrame FoulSession::step(const PotableFrame& water, const CollectionInput& input, const std::map<Id, Microlitres>& receipts)
{
    CollectionSession trial = m_collection;
    FoulFrame frame = reserve(trial, water, input);
    require(frame.collection.received == receipts, "Unreconciled foul receipts");
    FoulFrame result = frame;
    m_collection = std::move(trial);
    m_last = std::move(frame);
    return result;
}
}
