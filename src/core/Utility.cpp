#include <cmath>
#include <cstdlib>
#include <limits>
#include <orion/Utility.h>
#include <set>
#include <stdexcept>
#include <utility>

namespace Orion {
UtilityNetwork::UtilityNetwork(const UtilityGraph& graph)
{
    for (const UtilityNode& port : graph.nodes) {
        const glm::dvec3 p = port.position;
        if (!std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z) || port.service.empty() || port.initial < 0 || port.initial > port.capacity)
            throw std::invalid_argument("Invalid utility node " + std::to_string(port.id));
        if (!m_nodes.emplace(port.id, Port { port, port.initial, { } }).second)
            throw std::invalid_argument("Duplicate utility node " + std::to_string(port.id));
    }
    for (const UtilityLink& pipe : graph.links) {
        auto start = m_nodes.find(pipe.from);
        auto end = m_nodes.find(pipe.to);
        if (start == m_nodes.end() || end == m_nodes.end())
            throw std::invalid_argument("Missing endpoint on utility link " + std::to_string(pipe.id));
        if (start->second.definition.service != end->second.definition.service)
            throw std::invalid_argument("Incompatible utility ports on link " + std::to_string(pipe.id));

        if (start->second.definition.fluidClass() != end->second.definition.fluidClass())
            throw std::invalid_argument("Incompatible fluid classes on link " + std::to_string(pipe.id));
        glm::dvec3 previous = start->second.definition.position;
        double metres = 0;
        auto extend = [&](glm::dvec3 position) {
            glm::dvec3 delta = position - previous;
            metres += std::hypot(delta.x, delta.y, delta.z);
            previous = position;
        };
        for (glm::dvec3 bend : pipe.bends)
            extend(bend);
        extend(end->second.definition.position);
        if (!(metres > 0) || !std::isfinite(metres))
            throw std::invalid_argument("Invalid geometry on utility link " + std::to_string(pipe.id));
        if (!m_links.emplace(pipe.id, Pipe { pipe, metres }).second)
            throw std::invalid_argument("Duplicate utility link " + std::to_string(pipe.id));
        start->second.successors.push_back(pipe.to);
        if (pipe.reversible)
            end->second.successors.push_back(pipe.from);
    }
}

void UtilityNetwork::replace(const UtilityGraph& graph)
{
    *this = UtilityNetwork(graph);
}

const UtilityNode& UtilityNetwork::node(Id id) const { return m_nodes.at(id).definition; }
const UtilityLink& UtilityNetwork::link(Id id) const { return m_links.at(id).definition; }
double UtilityNetwork::length(Id id) const { return m_links.at(id).metres; }
Microlitres UtilityNetwork::stock(Id id) const { return m_nodes.at(id).available; }

double UtilityNetwork::rise(Id id) const
{
    const UtilityLink& pipe = link(id);
    return node(pipe.to).position.y - node(pipe.from).position.y;
}

bool UtilityNetwork::reachable(Id from, Id to) const
{
    node(from);
    node(to);
    std::set<Id> visited { from };
    std::vector<Id> pending { from };
    while (!pending.empty()) {
        Id current = pending.back();
        pending.pop_back();
        if (current == to)
            return true;
        for (Id next : m_nodes.at(current).successors) {
            if (visited.insert(next).second)
                pending.push_back(next);
        }
    }
    return false;
}

void UtilityNetwork::apply(const UtilityBatch& batch)
{
    std::map<Id, Microlitres> pending;
    auto debit = [&](Id id, Microlitres amount) {
        Microlitres& balance = pending.try_emplace(id, stock(id)).first->second;
        if (amount < 0 || amount > balance)
            throw std::invalid_argument("Invalid utility withdrawal at node " + std::to_string(id));
        balance -= amount;
    };
    auto credit = [&](Id id, Microlitres amount) {
        Microlitres& balance = pending.try_emplace(id, stock(id)).first->second;
        if (amount < 0)
            throw std::invalid_argument("Negative utility input at node " + std::to_string(id));
        if (amount > node(id).capacity - balance)
            throw std::overflow_error("Utility stock overflow at node " + std::to_string(id));
        balance += amount;
    };

    // No incoming transfer can finance an outgoing transfer in this tick.
    for (const auto& [id, amount] : batch.transfers) {
        const UtilityLink& pipe = link(id);
        if (amount < 0 && (!pipe.reversible || amount == std::numeric_limits<Microlitres>::min()))
            throw std::invalid_argument("Invalid reverse transfer on link " + std::to_string(id));
        debit(amount < 0 ? pipe.to : pipe.from, std::abs(amount));
    }
    for (const auto& [id, exchange] : batch.external) {
        const UtilityNode& target = node(id);
        if (exchange.input && (!target.fluid.empty() || !exchange.inputClass.empty()) && target.fluidClass() != exchange.inputClass)
            throw std::invalid_argument("Invalid input class at node " + std::to_string(id));
        debit(id, exchange.delivery);
        debit(id, exchange.leak);
        debit(id, exchange.discharge);
    }
    for (const auto& [id, amount] : batch.transfers)
        credit(amount < 0 ? link(id).from : link(id).to, std::abs(amount));
    for (const auto& [id, exchange] : batch.external)
        credit(id, exchange.input);

    for (const auto& [id, balance] : pending)
        m_nodes.at(id).available = balance;
}

System utilitySystem(const UtilityGraph& graph, UtilityPlanner planner)
{
    if (!planner)
        throw std::invalid_argument("Missing utility planner");
    return [network = UtilityNetwork(graph), planner = std::move(planner)](World&, const Step& step) mutable {
        network.apply(planner(network, step));
    };
}
}
