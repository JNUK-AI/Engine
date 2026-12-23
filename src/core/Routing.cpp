#include <algorithm>
#include <cmath>
#include <orion/Routing.h>
#include <queue>
#include <stdexcept>

namespace Orion {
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
        requireInput(std::isfinite(policy.gradeWeight) && policy.gradeWeight >= 0 && std::isfinite(policy.maximumGrade) && policy.maximumGrade >= 0, "Invalid corridor policy");
    }

    /// @brief Record the best path to one junction.
    /// @details Strictly positive costs ensure all predecessors settle before this junction.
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
        requireInput(!load.consumer.empty() && !load.alias.empty() && load.volume >= 0, "Invalid consumer load");
        for (const std::string* key : { &load.consumer, &load.alias }) {
            auto [owner, added] = result.owners.emplace(*key, load.consumer);
            requireInput(added || owner->second == load.consumer, "Ambiguous consumer alias");
        }
        auto [it, inserted] = result.consumers.emplace(load.consumer, load);
        if (!inserted) {
            ConsumerLoad& other = it->second;
            requireInput(other.volume == load.volume && other.access == load.access, "Inconsistent consumer request");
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
    , m_budget(budget)
    , m_repeat(ticksPerWeight)
{
    requireInput(m_repeat && m_weights->size() <= std::numeric_limits<size_t>::max() / m_repeat, "Invalid cycle length");
    requireInput(budget >= 0, "Negative cycle budget");
    for (std::int64_t weight : *m_weights) {
        requireInput(weight >= 0 && static_cast<std::uint64_t>(weight) <= std::numeric_limits<std::uint32_t>::max() - m_sum, "Invalid cycle weight");
        m_sum += weight;
    }
    requireInput(m_sum > 0 && m_repeat <= std::numeric_limits<std::uint32_t>::max() / m_sum, "Invalid expanded weight sum");
    m_sum *= m_repeat;
}

LoadCycle LoadCycle::forBudget(Microlitres budget) const
{
    requireInput(budget >= 0, "Negative cycle budget");
    LoadCycle cycle = *this;
    cycle.m_budget = budget;
    cycle.reset();
    return cycle;
}

Microlitres LoadCycle::step(bool paused)
{
    if (paused)
        return 0;
    // Split the budget before multiplying. The bounded denominator keeps
    // (remainder * weight + carry) representable even at maximum volume.
    std::uint64_t weight = (*m_weights)[m_slot / m_repeat];
    std::uint64_t fraction = (m_budget % m_sum) * weight + m_carry;
    m_carry = fraction % m_sum;
    m_slot = (m_slot + 1) % (m_weights->size() * m_repeat);
    return static_cast<Microlitres>((m_budget / m_sum) * weight + fraction / m_sum);
}

void LoadCycle::reset()
{
    m_carry = 0;
    m_slot = 0;
}

CorridorNetwork::CorridorNetwork(const std::vector<CorridorJunction>& points, const std::vector<CorridorSegment>& links)
{
    std::map<std::string, CorridorJunction> nodes;
    for (const CorridorJunction& point : points) {
        const glm::dvec3& p = point.position;
        requireInput(!point.key.empty() && nodes.emplace(point.key, point).second && std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z), "Invalid corridor junction");
        m_edges.try_emplace(point.key);
        if (point.generated)
            m_generated.insert(point.key);
    }
    std::set<std::string> keys;
    for (const CorridorSegment& segment : links) {
        requireInput(!segment.key.empty() && keys.insert(segment.key).second && nodes.contains(segment.from) && nodes.contains(segment.to), "Invalid corridor identity");
        const CorridorJunction& a = nodes.at(segment.from);
        const CorridorJunction& b = nodes.at(segment.to);
        glm::dvec3 delta = b.position - a.position;
        double run = std::hypot(delta.x, delta.z);
        double rise = std::abs(delta.y);
        requireInput(std::isfinite(run) && run > 0 && std::isfinite(rise) && std::isfinite(segment.penalty) && segment.penalty >= 0, "Invalid corridor measures");
        if (a.level != segment.level || b.level != segment.level || segment.barrier || segment.forbiddenFootprint || segment.prohibitedCrossing)
            continue;
        m_edges.at(a.key).push_back({ segment.key, b.key, run, rise, segment.penalty });
        m_edges.at(b.key).push_back({ segment.key, a.key, run, rise, segment.penalty });
    }
}

CatchmentDecision CorridorNetwork::search(const std::string& start, const std::map<std::string, std::string>& targets, RoutePolicy policy) const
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
        if (decision.path && cost > decision.path->cost)
            break;
        if (cost != labels.at(key).cost)
            continue;
        auto sink = targets.find(key);
        if (sink != targets.end()) {
            if (!sink->second.empty() && (!decision.path || sink->second < decision.destination))
                decision = { sink->second, reconstruct(labels, key), EvidenceClass::Inferred, { } };
            else if (!decision.path)
                decision.reason = Unmatched::Capacity;
        }
        if (decision.path)
            continue;
        for (const Edge& edge : m_edges.at(key)) {
            if (edge.rise / edge.run > policy.maximumGrade)
                continue;
            auto known = labels.find(edge.target);
            if (known != labels.end() && known->second.cost <= cost)
                continue;
            double next = cost + (edge.run + edge.rise * policy.gradeWeight + edge.penalty);
            if (!std::isfinite(next) || next <= cost)
                throw std::overflow_error("Unrepresentable corridor cost");
            if (known != labels.end() && known->second.cost < next)
                continue;
            if (known != labels.end() && known->second.cost == next) {
                CorridorPath alternative = reconstruct(labels, key);
                alternative.segments.push_back(edge.key);
                if (alternative.segments < reconstruct(labels, edge.target).segments)
                    known->second = { next, key, edge.key };
                continue;
            }
            labels.insert_or_assign(edge.target, Label { next, key, edge.key });
            queue.emplace(next, edge.target);
        }
    }
    return decision;
}

std::optional<CorridorPath> CorridorNetwork::route(const std::string& start, const std::string& finish, RoutePolicy policy) const
{
    validatePolicy(policy);
    requireInput(m_edges.contains(start) && m_edges.contains(finish), "Unknown corridor endpoint");
    return search(start, { { finish, finish } }, policy).path;
}

CatchmentReport CorridorNetwork::partition(const std::vector<ConsumerLoad>& loads, const std::vector<Destination>& destinations, RoutePolicy policy) const
{
    validatePolicy(policy);
    DemandInventory inventory = demandInventory(loads);
    CatchmentReport report;
    report.total = inventory.total;
    for (const Destination& sink : destinations)
        requireInput(!sink.key.empty() && sink.capacity >= 0 && m_edges.contains(sink.junction) && report.assigned.emplace(sink.key, 0).second, "Invalid catchment destination");
    for (const auto& [key, load] : inventory.consumers) {
        CatchmentDecision& decision = report.decisions[key];
        if (load.access.empty())
            decision.reason = Unmatched::Disconnected;
        else {
            requireInput(m_edges.contains(load.access), "Unknown consumer access");
            std::map<std::string, std::string> targets;
            for (const Destination& sink : destinations) {
                if (sink.eligible && !sink.eligible->contains(key))
                    continue;
                std::string& best = targets[sink.junction];
                if (load.volume <= sink.capacity - report.assigned.at(sink.key) && (best.empty() || sink.key < best))
                    best = sink.key;
            }
            decision = search(load.access, targets, policy);
        }
        if (decision.reason)
            report.unmatched += load.volume;
        else
            report.assigned.at(decision.destination) += load.volume;
    }
    return report;
}
}
