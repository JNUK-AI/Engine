#include <algorithm>
#include <cmath>
#include <limits>
#include <orion/Foul.h>
#include <stdexcept>

namespace orion {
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
/// @return First known implicated reach.
std::optional<Id> obstruction(const std::vector<GravityReach>& reaches, const GravityReview& review)
{
    std::set<Id> crossings;
    for (const ClearanceConflict& conflict : review.crossings) {
        crossings.insert(conflict.first);
        crossings.insert(conflict.second);
    }
    for (const GravityReach& reach : reaches)
        if (review.unknown.contains(reach.id) || review.undersized.contains(reach.id)
            || review.joints.contains(reach.from) || crossings.contains(reach.id)
            || review.profiles.at(reach.id).inverts.empty())
            return reach.id;
    return { };
}

/// @brief Check foul equipment.
/// @details Check permission, power and the proposed collection network.
/// @param review Updated review.
/// @param option Input option.
/// @param origin Reference origin.
/// @param study Study inputs and evaluation criteria.
/// @return Whether the proposed lift can serve this route.
static bool checkFoulEquipment(
    FoulReview& review, const FoulAlternative& option, CollectionOrigin& origin, const FoulStudy& study)
{
    if (option.rising.has_value() || option.lift.has_value()) {
        review.failedReach = option.rising;
        review.status      = FoulStatus::Equipment;
        if (!option.rising || !option.lift || !option.authorised || !option.lift->pipe.power
            || !static_cast<bool>(*option.lift->pipe.power))
            return false;
        origin.lift = option.lift;
        try {
            CollectionPlan plan;
            plan.network = study.network;
            plan.origins.emplace(origin.store.id, origin);
            static_cast<void>(CollectionSession(std::move(plan)));
        } catch (const std::invalid_argument&) {
            return false;
        }
    }
    return true;
}

/// @brief Check gravity reaches.
/// @details Record the first obstruction when the gravity profile fails.
/// @param option Input option.
/// @param review Updated review.
/// @param study Study inputs and evaluation criteria.
/// @return Whether the gravity section is feasible.
static bool checkGravityReaches(const FoulAlternative& option, FoulReview& review, const FoulStudy& study)
{
    if (!option.gravity.empty()) {
        review.geometry = reviewGravity(option.gravity, study.limits, study.walls);
        if (!review.geometry->accepted) {
            review.status      = FoulStatus::Geometry;
            review.failedReach = obstruction(option.gravity, *review.geometry);
            return false;
        }
    }
    return true;
}

/// @brief Append foul reaches.
/// @details Follow the selected rising and gravity reaches in order.
/// @tparam AppendFn Callable for append.
/// @param append Input append.
/// @param option Input option.
/// @param arcs Input arcs.
/// @param node Input node.
/// @return Whether every reach matches its endpoints.
template <typename AppendFn>
static bool appendFoulReaches(const AppendFn& append, const FoulAlternative& option,
    const std::map<Id, const CollectorArc*>& arcs, const Id& node)
{
    if (option.rising && !append(*option.rising))
        return false;
    for (const GravityReach& reach : option.gravity) {
        if (!append(reach.id) || (reach.from != arcs.at(reach.id)->from) || (reach.to != node))
            return false;
    }
    return true;
}

/// @brief Reaches foul terminal.
/// @details Match the endpoint of a nonempty route to the required fluid.
/// @param origin Reference origin.
/// @param study Study inputs and evaluation criteria.
/// @param node Input node.
/// @param fluid Input fluid.
/// @return Whether the route ends in a compatible receiver.
static bool reachesFoulTerminal(
    const CollectionOrigin& origin, const FoulStudy& study, Id node, const std::string& fluid)
{
    return !origin.path.empty() && study.network.terminals.contains(node)
        && (study.network.terminals.at(node) == fluid);
}

/// @brief Evaluate one candidate against the common corridor register.
/// @details Compose existing gravity and lift validation without mutating fixed observations.
/// @param study Operating frontier.
/// @param arcs Borrowed arc index.
/// @param option Project alternative.
/// @param review Output diagnostics.
/// @param origin Output route if feasible.
/// @return Total cost on success.
std::optional<double> evaluate(const FoulStudy& study, const std::map<Id, const CollectorArc*>& arcs,
    const FoulAlternative& option, FoulReview& review, CollectionOrigin& origin)
{
    review.status            = FoulStatus::Path;
    origin.store             = study.store;
    Id node                  = origin.store.id;
    const std::string& fluid = origin.store.fluidClass();
    std::set<Id> visited { node };
    double cost = 0;
    auto append = [&](Id id) {
        review.failedReach = id;
        if (!arcs.contains(id) || study.network.terminals.contains(node))
            return false;
        const CollectorArc& arc = *arcs.at(id);
        if (!arc.permitted || (arc.from != node) || arc.fluid != fluid || !visited.insert(arc.to).second)
            return false;
        cost += arc.cost;
        if (!std::isfinite(cost))
            throw std::overflow_error("Foul route cost overflow");
        origin.path.push_back(id);
        node = arc.to;
        return true;
    };
    if (!appendFoulReaches(append, option, arcs, node))
        return { };
    if (!reachesFoulTerminal(origin, study, node, fluid))
        return { };
    if (!checkFoulEquipment(review, option, origin, study))
        return { };
    if (!checkGravityReaches(option, review, study))
        return { };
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
    auto [it, inserted]   = arrivals.try_emplace(id, fluid, 0);
    CollectionVolume& row = it->second;
    require((row.fluid == fluid) && (row.amount >= 0) && (amount >= 0), "Invalid foul arrival");
    if (amount > std::numeric_limits<Microlitres>::max() - row.amount)
        throw std::overflow_error("Foul arrival overflow");
    row.amount += amount;
}
}

/// @brief Validate foul frontier.
/// @details Validate the collection topology and origin class before comparing alternatives.
/// @param study Study inputs and evaluation criteria.
static void validateFoulFrontier(const FoulStudy& study)
{
    CollectionPlan topology;
    topology.network = study.network;
    static_cast<void>(CollectionSession(std::move(topology)));
    static_cast<void>(UtilityNetwork({ { study.store }, { } }));
    const SewerClasses& classes = study.network.classes;
    require((study.store.fluidClass() == classes.foul) || (study.store.fluidClass() == classes.combined),
        "Invalid foul frontier");
}

/// @brief Register foul alternatives.
/// @details Require distinct nonempty alternative keys.
/// @param study Study inputs and evaluation criteria.
/// @param decision Updated decision.
static void registerFoulAlternatives(const FoulStudy& study, FoulDecision& decision)
{
    for (const FoulAlternative& option : study.alternatives)
        require(!option.key.empty() && decision.reviews.try_emplace(option.key).second, "Invalid alternative identity");
}

FoulDecision completeFoul(const FoulStudy& study)
{
    validateFoulFrontier(study);
    std::map<Id, const CollectorArc*> arcs;
    for (const CollectorArc& arc : study.network.arcs)
        arcs.emplace(arc.id, &arc);
    FoulDecision decision;
    registerFoulAlternatives(study, decision);
    for (bool pumped : { false, true }) {
        double best = 0;
        for (const FoulAlternative& option : study.alternatives) {
            if ((option.rising.has_value() || option.lift.has_value()) != pumped)
                continue;
            CollectionOrigin origin;
            std::optional<double> cost = evaluate(study, arcs, option, decision.reviews.at(option.key), origin);
            if (cost.has_value()
                && (!decision.selected || (*cost < best)
                    || ((orion::exactEqual(*cost, best)) && (option.key < *decision.selected)))) {
                best              = *cost;
                decision.selected = option.key;
                decision.origin   = std::move(origin);
            }
        }
        if (decision.selected)
            break;
    }
    return decision;
}

/// @brief Validate return route.
/// @details Check the return fraction and match connected receivers to the declared class.
/// @param id Identity of the item being processed.
/// @param route Input route.
/// @param classes Input classes.
/// @param c Input c.
static void validateReturnRoute(Id id, const ReturnRoute& route, const SewerClasses& classes, const CollectionPlan& c)
{
    require(static_cast<bool>(id) && (route.fraction >= 0) && (route.fraction <= 10000)
            && ((route.fluid == classes.foul) || (route.fluid == classes.combined)),
        "Invalid foul share");
    if (static_cast<bool>(route.receiver))
        require(c.origins.contains(route.receiver) && (c.origins.at(route.receiver).store.fluidClass() == route.fluid),
            "Invalid return binding");
}

FoulSession::FoulSession(FoulPlan plan)
    : m_collection(plan.collection)
    , m_routes(std::move(plan.routes))
    , m_surfaces(std::move(plan.surfaces))
{
    const CollectionPlan& c     = plan.collection;
    const SewerClasses& classes = c.network.classes;
    for (const auto& [id, origin] : c.origins) {
        require(id != 0, "Invalid foul origin");
        if (origin.lift)
            require(static_cast<bool>(plan.authorisedLifts.erase(id)) && origin.lift->pipe.power.has_value()
                    && static_cast<bool>((*origin.lift->pipe.power)),
                "Unbound lift");
        m_last.held[id] = 0;
    }
    require(plan.authorisedLifts.empty(), "Unknown lift permission");
    for (const auto& [id, route] : m_routes) {
        validateReturnRoute(id, route, classes, c);
        m_last.services[id] = { };
    }
    require(m_surfaces.size() == c.outlets.size(), "Missing receiving store");
    for (const auto& [id, node] : m_surfaces) {
        require(static_cast<bool>(id) && (id == node.id) && c.outlets.contains(id)
                && (node.fluidClass() == c.outlets.at(id).fluid),
            "Invalid receiving store");
        static_cast<void>(UtilityNetwork({ { node }, { } }));
        m_last.surfaceStock[id] = node.initial;
    }
}

/// @brief Validate registered grants.
/// @details Require a registered service reading for every delivery.
/// @param water Input water.
/// @param routes Input routes.
static void validateRegisteredGrants(const PotableFrame& water, const std::map<Id, ReturnRoute>& routes)
{
    for (const auto& [id, delivery] : water.hydraulics.delivery)
        require(routes.contains(id) && water.readings.contains(id) && water.readings.at(id).requested.has_value(),
            "Unregistered delivery");
}

/// @brief Committed delivery.
/// @details Reconcile the demand reading with the committed hydraulic grant.
/// @param water Input water.
/// @param id Identity of the item being processed.
/// @return Delivered volume in microlitres.
static Microlitres committedDelivery(const PotableFrame& water, Id id)
{
    require(water.readings.contains(id), "Missing potable observation");
    const DistributionReading& reading = water.readings.at(id);
    Microlitres delivered              = 0;
    if (reading.requested) {
        require(water.hydraulics.delivery.contains(id), "Missing committed grant");
        const VolumeGrant& grant = water.hydraulics.delivery.at(id);
        require((grant.accepted >= 0) && (grant.accepted <= grant.requested) && (grant.requested == *reading.requested)
                && (reading.delivered == grant.accepted) && (reading.shortfall == grant.requested - grant.accepted)
                && (!static_cast<bool>(grant.accepted) || reading.reachable),
            "Invalid potable grant");
        delivered = grant.accepted;
    } else
        require(!reading.delivered && !reading.shortfall, "Unknown demand with delivery");
    return delivered;
}

FoulFrame FoulSession::reserve(CollectionSession& trial, const PotableFrame& water, CollectionInput input) const
{
    require(static_cast<bool>(water.tick) && (water.tick - 1 == m_last.collection.tick)
            && (water.balance.status == SolveStatus::Converged),
        "Uncommitted or out-of-order potable frame");
    require(input.outletRoom.empty() && (water.readings.size() == m_routes.size()), "Inconsistent foul register");
    FoulFrame frame;
    frame.infiltration = input.incoming;
    for (const auto& [id, amount] : m_last.held)
        if (static_cast<bool>(amount))
            credit(input.incoming, id, m_last.collection.balances.at(id).fluid, amount);
    validateRegisteredGrants(water, m_routes);
    for (const auto& [id, route] : m_routes) {
        Microlitres delivered          = committedDelivery(water, id);
        const ServiceSettlement& prior = m_last.services.at(id);
        ServiceSettlement& row         = frame.services[id]
            = settleDelivery(delivered, route.fraction, prior.fractionCarry, route.receiver != 0);
        row.offered = prior.queued;
        if (static_cast<bool>(row.offered)) {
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
    require(input.outletRoom.empty() && (deliveries.size() == m_routes.size()), "Invalid staged delivery counts");
    m_last.infiltration = input.incoming;
    for (const auto& [id, amount] : m_last.held)
        if (static_cast<bool>(amount))
            credit(input.incoming, id, m_last.collection.balances.at(id).fluid, amount);
    size_t index                              = 0;
    decltype(m_last.services.begin()) service = m_last.services.begin();
    for (const auto& [id, route] : m_routes) {
        ServiceSettlement& row = service++->second;
        Microlitres offered    = row.queued;

        row          = settleDelivery(deliveries[index++], route.fraction, row.fractionCarry, route.receiver != 0);
        row.offered  = offered;
        row.accepted = offered;
        if (static_cast<bool>(offered))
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
FoulFrame FoulSession::step(
    const PotableFrame& water, const CollectionInput& input, const std::map<Id, Microlitres>& receipts)
{
    CollectionSession trial = m_collection;
    FoulFrame frame         = reserve(trial, water, input);
    require(frame.collection.received == receipts, "Unreconciled foul receipts");
    FoulFrame result = frame;
    m_collection     = std::move(trial);
    m_last           = std::move(frame);
    return result;
}
}
