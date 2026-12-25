#include <algorithm>
#include <limits>
#include <orion/Surface.h>
#include <stdexcept>
#include <tuple>

namespace orion {
namespace {
/// @brief Validate a tiled surface input.
/// @details Throws invalid_argument before publication.
/// @param valid Required predicate.
/// @param message Reason for rejection.
void require(bool valid, const char* message)
{
    if (!valid)
        throw std::invalid_argument(message);
}

/// @brief Validate sample grid.
/// @details Check square identities and pitch before computing area.
/// @param plan Configuration and topology for this operation.
static void validateSampleGrid(const SurfacePlan& plan)
{
    uint64_t pitch = plan.grid.pitch;
    require(static_cast<bool>(pitch) && (pitch <= 65535) && !plan.mask.empty(), "Invalid grid or mask");
    if (plan.mask.size() > std::numeric_limits<uint64_t>::max() / (pitch * pitch))
        throw std::overflow_error("Surface area overflow");
    for (const auto& [id, grid] : plan.tiles)
        require(grid == plan.grid, "Mismatched tile registration");
    std::set<std::pair<int32_t, int32_t>> addresses;
    for (const auto& [id, square] : plan.mask)
        require(plan.tiles.contains(square.tile) && addresses.emplace(square.column, square.row).second,
            "Duplicate or unregistered square");
    std::set<Id> footprints;
    for (const auto& [id, patch] : plan.storm.patches)
        require(plan.mask.contains(id) && (patch.terrain.area == static_cast<int64_t>(pitch * pitch))
                && footprints.insert(patch.footprint).second,
            "Invalid sampled square");
}

/// @brief Validate seams.
/// @details Require shared edges between adjacent squares with consistent barrier flags.
/// @param plan Configuration and topology for this operation.
static void validateSeams(const SurfacePlan& plan)
{
    std::map<std::pair<Id, Id>, bool> edges;
    for (const StormEdge& edge : plan.storm.edges) {
        require(plan.mask.contains(edge.first) && plan.mask.contains(edge.second), "Unknown seam endpoint");
        const SurfaceSquare& a = plan.mask.at(edge.first);
        const SurfaceSquare& b = plan.mask.at(edge.second);
        auto [it, added]       = edges.emplace(std::minmax(edge.first, edge.second), edge.blocked);
        require((added || (it->second == edge.blocked))
                && (std::abs(int64_t(a.column) - b.column) + std::abs(int64_t(a.row) - b.row) == 1),
            "Contradictory or non-adjacent seam");
    }
}

/// @brief Check registration, topology and capture authority.
/// @details Missing mask samples remain eligible for later surveys but never route water.
/// @param plan Immutable declarations.
/// @return Initial storm field before mounting the declared seams.
StormSession initialise(const SurfacePlan& plan)
{
    validateSampleGrid(plan);
    validateSeams(plan);
    std::set<Id> combined, ports, targets;
    for (const UtilityNode& port : plan.storm.ports) {
        ports.insert(port.id);
        if (port.fluidClass() == plan.storm.classes.combined)
            combined.insert(port.id);
    }
    require(combined == plan.combined, "Combined port permission mismatch");
    for (const auto& [id, device] : plan.storm.inlets)
        if (device.commissioned)
            require(ports.contains(device.port) && plan.storm.patches.contains(device.cell)
                    && targets.insert(device.cell).second,
                "Missing or duplicate inlet binding");
    for (const auto& [id, route] : plan.storm.returns)
        require(ports.contains(route.port) && plan.storm.patches.contains(route.cell), "Missing surcharge binding");
    StormPlan base = plan.storm;
    base.edges.clear();
    return StormSession(base);
}
/// @brief Count the exact union of overlapping claims in one square.
/// @details Align fragment boundaries with every clipped edge. Priority is class then identity.
/// @param x Local left edge in millimetres.
/// @param z Local top edge in millimetres.
/// @param pitch Square side in millimetres.
/// @param claims Intersecting claims in priority order.
/// @param report Running partition.
void overlay(int64_t x, int64_t z, int64_t pitch, const std::vector<const CoverClaim*>& claims, SurfaceReport& report)
{
    std::set<int64_t> xs { x, x + pitch }, zs { z, z + pitch };
    for (const CoverClaim* claim : claims) {
        xs.insert(std::max(x, claim->x0));
        xs.insert(std::min(x + pitch, claim->x1));
        zs.insert(std::max(z, claim->z0));
        zs.insert(std::min(z + pitch, claim->z1));
    }
    for (decltype(xs.begin()) a = xs.begin(); std::next(a) != xs.end(); ++a)
        for (decltype(zs.begin()) b = zs.begin(); std::next(b) != zs.end(); ++b) {
            for (const CoverClaim* claim : claims) {
                if ((*a < claim->x0) || (*a >= claim->x1) || (*b < claim->z0) || (*b >= claim->z1))
                    continue;
                uint64_t area = static_cast<unsigned long>((*std::next(a) - *a) * (*std::next(b) - *b));
                report.owned.at(claim->key) += area;
                report.unresolved -= area;
                switch (claim->kind) {
                case CoverKind::Roof:
                    report.roof += area;
                    break;
                case CoverKind::Hard:
                    report.hard += area;
                    break;
                case CoverKind::Permeable:
                    report.permeable += area;
                    break;
                default:
                    throw std::invalid_argument("Unknown surface class");
                }
                break;
            }
        }
}

/// @brief Order claims.
/// @details Validate claim geometry and put roofs first in deterministic key order.
/// @param plan Configuration and topology for this operation.
/// @param report Observations collected during this operation.
/// @return Ordered pointers into the supplied plan.
static std::vector<const CoverClaim*> orderClaims(const SurfacePlan& plan, SurfaceReport& report)
{
    std::vector<const CoverClaim*> order;
    for (const CoverClaim& claim : plan.claims) {
        require(!claim.key.empty() && report.owned.emplace(claim.key, 0).second && (claim.x0 < claim.x1)
                && (claim.z0 < claim.z1),
            "Invalid surface claim");
        require(
            (claim.kind == CoverKind::Roof) || (claim.kind == CoverKind::Hard) || (claim.kind == CoverKind::Permeable),
            "Unknown surface class");
        order.push_back(&claim);
    }
    std::ranges::sort(order,
        [](const CoverClaim* a, const CoverClaim* b) { return std::tie(a->kind, a->key) < std::tie(b->kind, b->key); });
    return order;
}

/// @brief Partition active samples and report excluded area.
/// @details A row index limits clipping to squares intersecting each supplied rectangle.
/// @param plan Common grid and claims.
/// @param active Mounted sampled cell keys.
/// @return Disjoint square millimetre totals.
SurfaceReport partition(const SurfacePlan& plan, const std::vector<Id>& active)
{
    SurfaceReport report;
    int64_t pitch     = plan.grid.pitch;
    report.total      = plan.mask.size() * static_cast<unsigned long>(pitch) * static_cast<unsigned long>(pitch);
    report.unresolved = active.size() * static_cast<unsigned long>(pitch) * static_cast<unsigned long>(pitch);
    report.unsampled  = report.total - report.unresolved;
    std::map<int64_t, std::map<int64_t, Id>> rows;
    for (Id id : active) {
        const SurfaceSquare& square                     = plan.mask.at(id);
        rows[square.row * pitch][square.column * pitch] = id;
    }
    std::vector<const CoverClaim*> order = orderClaims(plan, report);
    std::map<Id, std::vector<const CoverClaim*>> hits;
    auto start = [pitch](int64_t low) { return std::max(low, std::numeric_limits<int64_t>::min() + pitch) - pitch; };
    for (const CoverClaim* claim : order) {
        std::map<int64_t, std::map<int64_t, Id>>::iterator row = rows.upper_bound(start(claim->z0));
        while ((row != rows.end()) && (row->first < claim->z1)) {
            const std::map<int64_t, Id>& columns      = row->second;
            std::map<int64_t, Id>::const_iterator col = columns.upper_bound(start(claim->x0));
            while ((col != columns.end()) && (col->first < claim->x1)) {
                hits[col->second].push_back(claim);
                ++col;
            }
            ++row;
        }
    }
    for (const auto& [id, claims] : hits) {
        const SurfaceSquare& square = plan.mask.at(id);
        overlay(square.column * pitch, square.row * pitch, pitch, claims, report);
    }
    return report;
}
}

SurfaceSession::SurfaceSession(SurfacePlan plan, uint64_t elapsed)
    : m_plan(std::move(plan))
    , m_storm(initialise(m_plan))
    , m_elapsed(elapsed)
{
    std::set<Id> tiles;
    for (const auto& [id, grid] : m_plan.tiles)
        tiles.insert(id);
    mount(tiles);
}

/// @brief Active seams.
/// @details Separate missing and blocked edges from links between active cells.
/// @param storm Input storm.
/// @param active Input active.
/// @param report Observations collected during this operation.
/// @return Unique active links.
static std::set<std::pair<Id, Id>> activeSeams(
    const StormPlan& storm, const std::vector<Id>& active, SurfaceReport& report)
{
    std::set<std::pair<Id, Id>> links;
    for (const StormEdge& edge : storm.edges) {
        std::pair<Id, Id> key = std::minmax(edge.first, edge.second);
        if (!std::ranges::binary_search(active, edge.first) || !std::ranges::binary_search(active, edge.second))
            report.missing.insert(key);
        else if (edge.blocked || (storm.patches.at(edge.first).level != storm.patches.at(edge.second).level))
            report.blocked.insert(key);
        else
            links.insert(key);
    }
    return links;
}

void SurfaceSession::mount(const std::set<Id>& tiles, const std::set<Id>& closedExits)
{
    const StormPlan& storm = m_plan.storm;
    for (Id tile : tiles)
        require(m_plan.tiles.contains(tile), "Unknown surface tile");
    for (Id id : closedExits)
        require(storm.exits.contains(id), "Unknown boundary closure");
    std::map<Id, DrainageCell> cells;
    std::map<Id, std::vector<Id>> sources;
    std::vector<Id> active;
    for (const auto& [id, patch] : storm.patches) {
        DrainageCell& cell = cells[id] = patch.terrain;
        Id tile                        = m_plan.mask.at(id).tile;
        if (tiles.contains(tile)) {
            active.push_back(id);
            sources[tile].push_back(id);
        }
        if (closedExits.contains(id))
            cell.target = DrainTarget::None;
    }
    SurfaceReport report              = partition(m_plan, active);
    std::set<std::pair<Id, Id>> links = activeSeams(storm, active, report);
    FloodField field(std::move(cells), { links.begin(), links.end() }, storm.classes.surface);
    field.remap(active);
    std::map<Id, Id> devices;
    for (const auto& [id, device] : storm.inlets)
        if (device.commissioned)
            devices[device.cell] = id;
    for (Id id : active) {
        std::optional<Id> sink = field.destination(id);
        if (!sink) {
            report.ponds.insert(id);
            continue;
        }
        report.destinations[id] = *sink;
        if (devices.contains(*sink))
            report.capture[id] = devices.at(*sink);
        else if (!storm.exits.contains(*sink))
            report.ponds.insert(id);
    }
    m_storm.reconnect(std::move(field));
    m_report  = std::move(report);
    m_sources = std::move(sources);
}

/// @brief Check weather sequence.
/// @details Require one complete weather frame with a declared source.
/// @param pulse Input pulse.
/// @param elapsed Input elapsed.
/// @param sources Input sources.
static void checkWeatherSequence(
    const WeatherPulse& pulse, uint64_t elapsed, const std::map<Id, std::vector<Id>>& sources)
{
    require(static_cast<bool>(pulse.tick) && (pulse.tick - 1 == elapsed) && !pulse.source.empty()
            && !pulse.revision.empty(),
        "Invalid weather sequence or source");
    require(
        (pulse.basis == EvidenceClass::Surveyed) || (pulse.basis == EvidenceClass::Assumed), "Invalid weather basis");
    require(pulse.depths.size() == sources.size(), "Incomplete tile weather");
}

const WeatherFrame& SurfaceSession::step(const WeatherPulse& pulse)
{
    checkWeatherSequence(pulse, m_elapsed, m_sources);
    bool quiet = m_storm.m_quiet && (pulse.closed == m_last.weather.closed) && pulse.returns.empty();
    for (const auto& [tile, depth] : pulse.depths) {
        require(m_sources.contains(tile) && (depth >= 0) && (depth <= UINT32_MAX), "Invalid tile rain");
        quiet = quiet && !static_cast<bool>(depth);
    }
    WeatherFrame frame { pulse, (pulse.tick - 1) % 5184000, { } };
    if (quiet && static_cast<bool>(m_storm.m_ledger.ticks)) {
        frame.ledger = m_storm.m_ledger;
        ++frame.ledger.ticks;
        ++m_storm.m_ledger.ticks;
        ++m_elapsed;
        m_last = std::move(frame);
        return m_last;
    }
    StormInput input;
    input.closed                = pulse.closed;
    input.returns               = pulse.returns;
    std::map<Id, int64_t>& rain = pulse.basis == EvidenceClass::Surveyed ? input.live : input.scenario;
    for (const auto& [tile, depth] : pulse.depths) {
        for (Id id : m_sources.at(tile))
            rain.emplace(id, depth);
    }
    frame.ledger = m_storm.dispatch(input, true);
    m_elapsed    = pulse.tick;
    m_last       = std::move(frame);
    return m_last;
}
}
