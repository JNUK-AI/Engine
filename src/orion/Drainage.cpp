#include <cmath>
#include <orion/Drainage.h>
#include <queue>
#include <stdexcept>

namespace orion {
namespace {
/// @brief Increase a nonnegative volume safely.
/// @details Throws overflow_error before changing an unrepresentable sum.
/// @param total Running microlitres.
/// @param amount Additional microlitres.
void accumulateWater(Microlitres& total, Microlitres amount)
{
    if (amount > std::numeric_limits<Microlitres>::max() - total)
        throw std::overflow_error("Flood volume overflow");
    total += amount;
}

/// @brief Partition one pulse using fixed point arithmetic.
/// @details The area and depth bounds keep the product and carry within uint64_t.
/// @param volume Whole input microlitres.
/// @param points Fraction in basis points.
/// @param carry Persistent remainder in ten-thousandths of a microlitre.
/// @return Whole microlitres assigned to this partition.
Microlitres shareWater(Microlitres volume, int points, std::uint64_t& carry)
{
    std::uint64_t scaled = static_cast<std::uint64_t>(volume) * static_cast<unsigned long>(points) + carry;
    carry                = scaled % 10000;
    return static_cast<long>(scaled / 10000);
}
}

/// @brief Validate drainage cell.
/// @details Check rates, storage and the permitted runoff targets.
/// @param cell Input cell.
static void validateDrainageCell(const DrainageCell& cell)
{
    if (!std::isfinite(cell.elevation) || (cell.area <= 0) || (cell.area > UINT32_MAX) || (cell.infiltration < 0)
        || (cell.infiltration > 10000) || (cell.retention < 0) || (cell.retention > 10000) || (cell.returnLimit < 0)
        || ((cell.target != DrainTarget::None) && (cell.target != DrainTarget::Inlet)
            && (cell.target != DrainTarget::Exit)))
        throw std::invalid_argument("Invalid drainage cell");
}

FloodField::FloodField(std::map<Id, DrainageCell> cells, const std::vector<std::pair<Id, Id>>& edges, std::string fluid)
    : m_cells(std::move(cells))
    , m_fluid(std::move(fluid))
{
    if (m_fluid.empty())
        throw std::invalid_argument("Missing rain class");
    std::queue<Id> frontier;
    for (const auto& [id, cell] : m_cells) {
        validateDrainageCell(cell);
        m_balances.try_emplace(id);
        m_active.insert(id);
        if (cell.target != DrainTarget::None) {
            m_routes.emplace(id, id);
            frontier.push(id);
        }
    }
    std::map<Id, std::vector<Id>> upstream;
    for (const auto& [a, b] : edges) {
        if (a == b)
            throw std::invalid_argument("Self drainage edge");
        double left  = m_cells.at(a).elevation;
        double right = m_cells.at(b).elevation;
        if (left >= right)
            upstream[b].push_back(a);
        if (right >= left)
            upstream[a].push_back(b);
    }
    // Reverse breadth-first search preserves terminal ID order within each layer.
    while (!frontier.empty()) {
        Id id = frontier.front();
        frontier.pop();
        for (Id source : upstream[id]) {
            if (m_routes.emplace(source, m_routes.at(id)).second)
                frontier.push(source);
        }
    }
}

std::optional<Id> FloodField::destination(Id id) const
{
    m_cells.at(id);
    decltype(m_routes.begin()) found = m_routes.find(id);
    if (found == m_routes.end())
        return { };
    return found->second;
}

void FloodField::remap(const std::vector<Id>& ids)
{
    std::set<Id> next;
    for (Id id : ids) {
        m_cells.at(id);
        next.insert(id);
    }
    m_active.swap(next);
}

FloodField::Balance& FloodField::stage(std::map<Id, Balance>& pending, Id id) const
{
    return pending.try_emplace(id, m_balances.at(id)).first->second;
}

void FloodField::commit(std::map<Id, Balance>& pending) noexcept
{
    for (std::map<Id, Balance>::iterator it = pending.begin(); it != pending.end(); ++it)
        m_balances.at(it->first) = std::move(it->second);
}

RunoffReport FloodField::rain(const std::map<Id, std::int64_t>& depths)
{
    std::map<Id, Balance> pending;
    RunoffReport report = stageRain(depths, pending);
    commit(pending);
    return report;
}

RunoffReport FloodField::stageRain(const std::map<Id, std::int64_t>& depths, std::map<Id, Balance>& pending) const
{
    RunoffReport report;
    for (const auto& [id, depth] : depths) {
        const DrainageCell& cell = m_cells.at(id);
        if (!m_active.contains(id) || (depth < 0) || (depth > UINT32_MAX))
            throw std::invalid_argument("Invalid or inactive rainfall");
        Balance& source = stage(pending, id);
        std::uint64_t scaled
            = static_cast<std::uint64_t>(depth) * static_cast<unsigned long>(cell.area) + source.depthCarry;
        source.depthCarry = scaled % 1000000;
        Microlitres input = static_cast<long>(scaled / 1000000);
        Microlitres loss  = shareWater(input, cell.infiltration, source.infiltrationCarry);
        Microlitres held  = shareWater(input - loss, cell.retention, source.retentionCarry);
        accumulateWater(report.precipitation, input);
        accumulateWater(report.infiltrated, loss);
        accumulateWater(report.retained, held);
        accumulateWater(source.total, held);
        source.held += held;
        Microlitres mobile = input - loss - held;
        if (!static_cast<bool>(mobile))
            continue;
        Id sink = destination(id).value_or(id);
        if (m_cells.at(sink).target == DrainTarget::Exit)
            accumulateWater(report.exports[sink], mobile);
        else {
            Balance& receiver = stage(pending, sink);
            accumulateWater(receiver.total, mobile);
            receiver.mobile[m_fluid] += mobile;
        }
    }
    return report;
}

Microlitres FloodField::stock(Id id, const std::string& fluid) const
{
    const Balance& balance                 = m_balances.at(id);
    decltype(balance.mobile.begin()) found = balance.mobile.find(fluid);
    return found == balance.mobile.end() ? 0 : found->second;
}

Microlitres FloodField::volume() const
{
    Microlitres total = 0;
    for (const auto& [id, balance] : m_balances)
        accumulateWater(total, balance.total);
    return total;
}

std::array<uint64_t, 3> FloodField::fractions(Id id) const
{
    const Balance& b = m_balances.at(id);
    return { b.depthCarry, b.infiltrationCarry, b.retentionCarry };
}
Microlitres FloodField::retained(Id id) const
{
    return m_balances.at(id).held;
}
}
