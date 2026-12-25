#include <algorithm>
#include <cmath>
#include <orion/Routing.h>
#include <queue>
#include <stdexcept>

namespace orion {
namespace {
/// @brief Reject invalid project declarations.
/// @details Throws before any caller-owned state is changed.
/// @param condition Required invariant.
/// @param message Description of invalid input.
void requireInput(bool condition, const char* message)
{
    if (!condition)
        throw std::invalid_argument(message);
}

/// @brief Validate nonnegative cost policy.
/// @details Reject invalid settings even for an empty partition.
/// @param policy Grade settings in equivalent metres and rise over run.
void validatePolicy(RoutePolicy policy)
{
    requireInput(std::isfinite(policy.gradeWeight) && (policy.gradeWeight >= 0) && std::isfinite(policy.maximumGrade)
            && (policy.maximumGrade >= 0),
        "Invalid corridor policy");
}

/// @brief Record the best path to one junction.
/// @details Strictly positive costs guarantee all predecessors settle before this junction.
struct Label {
    double cost; ///< Best known equivalent metres.
    std::string previous; ///< Predecessor or empty for the start.
    std::string edge; ///< Incoming segment or empty for the start.
};

/// @brief Recover an ordered route from predecessor labels.
/// @details Materialise only selected paths and exact cost ties.
/// @param labels Best labels from one search.
/// @param end Final junction key.
/// @return Independent forward path including both endpoints.
CorridorPath reconstruct(const std::map<std::string, Label>& labels, std::string end)
{
    CorridorPath path;
    path.cost = labels.at(end).cost;
    while (!end.empty()) {
        const Label& label = labels.at(end);
        path.junctions.push_back(end);
        if (!label.edge.empty())
            path.segments.push_back(label.edge);
        end = label.previous;
    }
    std::ranges::reverse(path.junctions);
    std::ranges::reverse(path.segments);
    return path;
}
}

DemandInventory demandInventory(const std::vector<ConsumerLoad>& loads)
{
    DemandInventory result;
    for (const ConsumerLoad& load : loads) {
        requireInput(!load.consumer.empty() && !load.alias.empty() && (load.volume >= 0), "Invalid consumer load");
        for (const std::string* key : { &load.consumer, &load.alias }) {
            auto [owner, added] = result.owners.emplace(*key, load.consumer);
            requireInput(added || (owner->second == load.consumer), "Ambiguous consumer alias");
        }
        auto [it, inserted] = result.consumers.emplace(load.consumer, load);
        if (!inserted) {
            ConsumerLoad& other = it->second;
            requireInput(
                (other.volume == load.volume) && (other.access == load.access), "Inconsistent consumer request");
            other.alias = std::min(other.alias, load.alias);
        }
    }
    for (const auto& [key, load] : result.consumers) {
        if (load.volume > std::numeric_limits<Microlitres>::max() - result.total)
            throw std::overflow_error("Demand exceeds supported volume");
        result.total += load.volume;
        if (load.access.empty())
            result.disconnected += load.volume;
    }
    return result;
}

LoadCycle::LoadCycle(Microlitres budget, std::vector<std::int64_t> weights, size_t ticksPerWeight)
    : m_weights(std::make_shared<const std::vector<std::int64_t>>(std::move(weights)))
    , m_budget(static_cast<unsigned long>(budget))
    , m_repeat(ticksPerWeight)
{
    requireInput(static_cast<bool>(m_repeat) && (m_weights->size() <= std::numeric_limits<size_t>::max() / m_repeat),
        "Invalid cycle length");
    requireInput(budget >= 0, "Negative cycle budget");
    for (std::int64_t weight : *m_weights) {
        requireInput(
            (weight >= 0) && (static_cast<std::uint64_t>(weight) <= std::numeric_limits<std::uint32_t>::max() - m_sum),
            "Invalid cycle weight");
        m_sum += static_cast<unsigned long>(weight);
    }
    requireInput(
        (m_sum > 0) && (m_repeat <= std::numeric_limits<std::uint32_t>::max() / m_sum), "Invalid expanded weight sum");
    m_sum *= m_repeat;
}

LoadCycle LoadCycle::forBudget(Microlitres budget) const
{
    requireInput(budget >= 0, "Negative cycle budget");
    LoadCycle cycle = *this;
    cycle.m_budget  = static_cast<unsigned long>(budget);
    cycle.reset();
    return cycle;
}

Microlitres LoadCycle::step(bool paused)
{
    if (paused)
        return 0;
    // Split the budget before multiplying. The bounded denominator keeps
    // (remainder * weight + carry) representable even at maximum volume.
    std::uint64_t weight   = static_cast<unsigned long>((*m_weights)[m_slot / m_repeat]);
    std::uint64_t fraction = (m_budget % m_sum) * weight + m_carry;
    m_carry                = fraction % m_sum;
    m_slot                 = (m_slot + 1) % (m_weights->size() * m_repeat);
    return static_cast<Microlitres>((m_budget / m_sum) * weight + fraction / m_sum);
}

void LoadCycle::reset()
{
    m_carry = 0;
    m_slot  = 0;
}

/// @brief Register junction.
/// @details Index only named junctions with finite coordinates.
/// @param point Input point.
/// @param nodes Updated nodes.
static void registerJunction(const CorridorJunction& point, std::map<std::string, CorridorJunction>& nodes)
{
    const glm::dvec3& p = point.position;
    requireInput(!point.key.empty() && nodes.emplace(point.key, point).second && std::isfinite(p.x)
            && std::isfinite(p.y) && std::isfinite(p.z),
        "Invalid corridor junction");
}

/// @brief Validate corridor key.
/// @details Require unique segments with two known junctions.
/// @param segment Input segment.
/// @param keys Registered record identities.
/// @param nodes Input nodes.
static void validateCorridorKey(
    const CorridorSegment& segment, std::set<std::string>& keys, const std::map<std::string, CorridorJunction>& nodes)
{
    requireInput(!segment.key.empty() && keys.insert(segment.key).second && nodes.contains(segment.from)
            && nodes.contains(segment.to),
        "Invalid corridor identity");
}

/// @brief Validate corridor measures.
/// @details Reject zero horizontal runs and invalid cost penalties.
/// @param run Input run.
/// @param rise Input rise.
/// @param segment Input segment.
static void validateCorridorMeasures(double run, double rise, const CorridorSegment& segment)
{
    requireInput(std::isfinite(run) && (run > 0) && std::isfinite(rise) && std::isfinite(segment.penalty)
            && (segment.penalty >= 0),
        "Invalid corridor measures");
}

CorridorNetwork::CorridorNetwork(const std::vector<CorridorJunction>& points, const std::vector<CorridorSegment>& links)
{
    std::map<std::string, CorridorJunction> nodes;
    for (const CorridorJunction& point : points) {
        registerJunction(point, nodes);
        m_edges.try_emplace(point.key);
        if (point.generated)
            m_generated.insert(point.key);
    }
    std::set<std::string> keys;
    for (const CorridorSegment& segment : links) {
        validateCorridorKey(segment, keys, nodes);
        const CorridorJunction& a = nodes.at(segment.from);
        const CorridorJunction& b = nodes.at(segment.to);
        glm::dvec3 delta          = b.position - a.position;
        double run                = std::hypot(delta.x, delta.z);
        double rise               = std::abs(delta.y);
        validateCorridorMeasures(run, rise, segment);
        if ((a.level != segment.level) || (b.level != segment.level) || segment.barrier || segment.forbiddenFootprint
            || segment.prohibitedCrossing)
            continue;
        m_edges.at(a.key).push_back({ segment.key, b.key, run, rise, segment.penalty });
        m_edges.at(b.key).push_back({ segment.key, a.key, run, rise, segment.penalty });
    }
}

/// @brief Consider destination.
/// @details Resolve cost ties by destination key and retain capacity failures.
/// @param targets Input targets.
/// @param key Lookup key for the current record.
/// @param decision Updated decision.
/// @param labels Input labels.
static void considerDestination(const std::map<std::string, std::string>& targets, const std::string& key,
    CatchmentDecision& decision, const std::map<std::string, Label>& labels)
{
    decltype(targets.begin()) sink = targets.find(key);
    if (sink != targets.end()) {
        if (!sink->second.empty() && (!decision.path || (sink->second < decision.destination))) {
            decision = { sink->second, reconstruct(labels, key), EvidenceClass::Inferred, { } };
        } else if (!decision.path) {
            decision.reason = Unmatched::Capacity;
        } else {
            // Keep the existing path when the candidate does not improve it.
        }
    }
}

/// @brief Corridor cost.
/// @details Require strictly increasing finite path costs.
/// @param cost Input cost.
/// @param policy Rules governing the current study.
/// @param run Input run.
/// @param rise Input rise.
/// @param penalty Input penalty.
/// @return Accumulated cost to the neighbouring junction.
static double corridorCost(double cost, const RoutePolicy& policy, double run, double rise, double penalty)
{
    double next = cost + (run + rise * policy.gradeWeight + penalty);
    if (!std::isfinite(next) || (next <= cost))
        throw std::overflow_error("Unrepresentable corridor cost");
    return next;
}

/// @brief Keep corridor label.
/// @details Resolve equal cost alternatives by their segment order.
/// @param labels Updated labels.
/// @param key Lookup key for the current record.
/// @param next Input next.
/// @param target Input target.
/// @param segment Input segment.
/// @return Whether to skip scheduling another frontier entry.
static bool keepCorridorLabel(std::map<std::string, Label>& labels, const std::string& key, double next,
    const std::string& target, const std::string& segment)
{
    decltype(labels.begin()) known = labels.find(target);
    if (known != labels.end() && (known->second.cost < next))
        return true;
    if (known != labels.end() && (orion::exactEqual(known->second.cost, next))) {
        CorridorPath alternative = reconstruct(labels, key);
        alternative.segments.push_back(segment);
        if (alternative.segments < reconstruct(labels, target).segments)
            known->second = { next, key, segment };
        return true;
    }
    return false;
}

CatchmentDecision CorridorNetwork::search(
    const std::string& start, const std::map<std::string, std::string>& targets, RoutePolicy policy) const
{
    CatchmentDecision decision;
    if (targets.empty()) {
        decision.reason = Unmatched::Ineligible;
        return decision;
    }
    decision.reason = Unmatched::Unreachable;
    /// @brief Order frontier entries by cost and junction key.
    /// @details Segment ties are resolved independently in the predecessor map.
    using Visit = std::pair<double, std::string>;
    std::priority_queue<Visit, std::vector<Visit>, std::greater<>> queue;
    std::map<std::string, Label> labels;
    labels.emplace(start, Label { 0, { }, { } });
    queue.emplace(0, start);
    while (!queue.empty()) {
        auto [cost, key] = queue.top();
        queue.pop();
        if (decision.path.has_value() && (cost > decision.path->cost))
            break;
        if (!orion::exactEqual(cost, labels.at(key).cost))
            continue;
        considerDestination(targets, key, decision, labels);
        if (decision.path)
            continue;
        for (const Edge& edge : m_edges.at(key)) {
            if (edge.rise / edge.run > policy.maximumGrade)
                continue;
            decltype(labels.begin()) known = labels.find(edge.target);
            if (known != labels.end() && (known->second.cost <= cost))
                continue;
            double next = corridorCost(cost, policy, edge.run, edge.rise, edge.penalty);
            if (keepCorridorLabel(labels, key, next, edge.target, edge.key))
                continue;
            labels.insert_or_assign(edge.target, Label { next, key, edge.key });
            queue.emplace(next, edge.target);
        }
    }
    return decision;
}

std::optional<CorridorPath> CorridorNetwork::route(
    const std::string& start, const std::string& finish, RoutePolicy policy) const
{
    validatePolicy(policy);
    requireInput(m_edges.contains(start) && m_edges.contains(finish), "Unknown corridor endpoint");
    return search(start, { { finish, finish } }, policy).path;
}

/// @brief Eligible destinations.
/// @details Identify the first eligible destination with capacity at each junction.
/// @param destinations Input destinations.
/// @param key Lookup key for the current record.
/// @param load Input load.
/// @param report Observations collected during this operation.
/// @return Destination by junction or an empty capacity marker.
static std::map<std::string, std::string> eligibleDestinations(const std::vector<Destination>& destinations,
    const std::string& key, const ConsumerLoad& load, const CatchmentReport& report)
{
    std::map<std::string, std::string> targets;
    for (const Destination& sink : destinations) {
        if (sink.eligible.has_value() && !sink.eligible->contains(key))
            continue;
        std::string& best = targets[sink.junction];
        if ((load.volume <= sink.capacity - report.assigned.at(sink.key)) && (best.empty() || (sink.key < best)))
            best = sink.key;
    }
    return targets;
}

CatchmentReport CorridorNetwork::partition(
    const std::vector<ConsumerLoad>& loads, const std::vector<Destination>& destinations, RoutePolicy policy) const
{
    validatePolicy(policy);
    DemandInventory inventory = demandInventory(loads);
    CatchmentReport report;
    report.total = inventory.total;
    for (const Destination& sink : destinations)
        requireInput(!sink.key.empty() && (sink.capacity >= 0) && m_edges.contains(sink.junction)
                && report.assigned.emplace(sink.key, 0).second,
            "Invalid catchment destination");
    for (const auto& [key, load] : inventory.consumers) {
        CatchmentDecision& decision = report.decisions[key];
        if (load.access.empty())
            decision.reason = Unmatched::Disconnected;
        else {
            requireInput(m_edges.contains(load.access), "Unknown consumer access");
            std::map<std::string, std::string> targets = eligibleDestinations(destinations, key, load, report);
            decision                                   = search(load.access, targets, policy);
        }
        if (decision.reason)
            report.unmatched += load.volume;
        else
            report.assigned.at(decision.destination) += load.volume;
    }
    return report;
}
}
