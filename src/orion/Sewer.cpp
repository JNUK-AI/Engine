#include <algorithm>
#include <cmath>
#include <limits>
#include <orion/Collection.h>
#include <stdexcept>
#include <tuple>

namespace orion {
namespace {
/// @brief Enforce declared sewer design inputs.
/// @details Malformed input throws invalid_argument before any result escapes.
/// @param valid Required predicate.
/// @param message Reason for rejection.
void requireSewer(bool valid, const char* message)
{
    if (!valid)
        throw std::invalid_argument(message);
}

/// @brief Reject nonrepresentable calculated values.
/// @details Throws overflow_error instead of using infinity as a design measurement.
/// @param value Computed rate or level.
/// @return Validated value.
double checked(double value)
{
    if (!std::isfinite(value))
        throw std::overflow_error("Sewer calculation exceeds numeric range");
    return value;
}

/// @brief Collect incoming peak and admitted flow at a junction.
/// @details A single outgoing link prevents implicit diversion.
struct Junction {
    size_t pending              = 0; ///< Unprocessed incoming links.
    const CollectorLink* outlet = nullptr; ///< Borrowed for the study call.
    double peak                 = 0; ///< Design litres per second.
    double flow                 = 0; ///< Remaining litres per second.
};
}

/// @brief Validate gravity limits.
/// @details Require a complete profile and physically ordered cover and grade limits.
/// @param samples Input samples.
/// @param diameter Input diameter.
/// @param minimumCover Input minimum cover.
/// @param maximumCover Input maximum cover.
/// @param minimumGrade Input minimum grade.
static void validateGravityLimits(const std::vector<InvertSample>& samples, double diameter, double minimumCover,
    double maximumCover, double minimumGrade)
{
    requireSewer((samples.size() >= 2) && std::isfinite(diameter) && (diameter > 0) && (minimumCover >= 0)
            && (maximumCover >= minimumCover) && std::isfinite(maximumCover) && (minimumGrade >= 0)
            && std::isfinite(minimumGrade),
        "Invalid gravity profile limits");
}

/// @brief Check invert sample.
/// @details Check finite coordinates and the ordering of surveyed bounds.
/// @param point Input point.
/// @param sample Input sample.
static void checkInvertSample(const glm::dvec3& point, const InvertSample& sample)
{
    requireSewer(std::isfinite(point.x) && std::isfinite(point.y) && std::isfinite(point.z)
            && std::isfinite(sample.observed.value_or(0)) && std::isfinite(sample.minimum.value_or(0))
            && std::isfinite(sample.maximum.value_or(0))
            && (!sample.minimum || !sample.maximum || (*sample.minimum <= *sample.maximum)),
        "Invalid invert sample");
}

/// @brief Minimum falls.
/// @details Validate terrain samples before computing required invert differences.
/// @param samples Input samples.
/// @param minimumGrade Input minimum grade.
/// @return Minimum fall in metres at each sample.
static std::vector<double> minimumFalls(const std::vector<InvertSample>& samples, double minimumGrade)
{
    std::vector<double> falls(samples.size());
    for (size_t i = 0; i < samples.size(); ++i) {
        const InvertSample& sample = samples[i];
        const glm::dvec3& point    = sample.terrain;
        checkInvertSample(point, sample);
        if (static_cast<bool>(i)) {
            const glm::dvec3& previous = samples[i - 1].terrain;
            double run                 = std::hypot(point.x - previous.x, point.z - previous.z);
            requireSewer(std::isfinite(run) && (run > 0), "Invalid horizontal span");
            falls[i] = checked(run * minimumGrade);
        }
    }
    return falls;
}

GravityDesign fitGravity(const std::vector<InvertSample>& samples, double diameter, double minimumCover,
    double maximumCover, double minimumGrade)
{
    validateGravityLimits(samples, diameter, minimumCover, maximumCover, minimumGrade);
    std::vector<double> falls = minimumFalls(samples, minimumGrade);
    GravityDesign result;
    for (size_t i = 0; i < samples.size(); ++i) {
        const InvertSample& sample = samples[i];
        glm::dvec3 point           = sample.terrain;
        double lower               = checked(point.y - maximumCover - diameter);
        double upper               = checked(point.y - minimumCover - diameter);
        lower                      = std::max(lower, sample.minimum.value_or(lower));
        upper                      = std::min(upper, sample.maximum.value_or(upper));
        if (sample.observed) {
            lower = std::max(lower, *sample.observed);
            upper = std::min(upper, *sample.observed);
        }
        if (lower > upper) {
            GravityDesign failure;
            failure.failedSample = i;
            return failure;
        }
        // The highest admissible level leaves the widest interval downstream.
        if (static_cast<bool>(i)) {
            double upstream = result.inverts.back();
            double limit    = checked(upstream - falls[i]);
            // Subtraction can round the highest admissible invert upward.
            // Never accept a fixed survey level that misses the required fall.
            if ((static_cast<long double>(upstream) - limit < falls[i])
                || ((minimumGrade > 0) && (orion::exactEqual(limit, upstream))))
                limit = std::nextafter(limit, -std::numeric_limits<double>::infinity());
            upper = std::min(upper, limit);
            if (lower > upper) {
                GravityDesign failure;
                failure.failedSpan = i - 1;
                return failure;
            }
        }
        result.inverts.push_back(upper);
        result.bases.push_back(sample.observed ? EvidenceClass::Surveyed : EvidenceClass::Derived);
        point.y = checked(upper + diameter / 2);
        result.centreline.push_back(point);
    }
    return result;
}

/// @brief Index collector pipes.
/// @details Reject ambiguous downstream links and count upstream dependencies.
/// @param pipes Pipe profiles indexed by link.
/// @param destinations Input destinations.
/// @param nodes Updated nodes.
/// @param result Accumulated results for the current operation.
static void indexCollectorPipes(const std::vector<CollectorLink>& pipes, const std::set<std::string>& destinations,
    std::map<std::string, Junction>& nodes, CollectorStudy& result)
{
    for (const CollectorLink& pipe : pipes) {
        requireSewer(!pipe.key.empty() && !pipe.from.empty() && !pipe.to.empty() && !destinations.contains(pipe.from)
                && std::isfinite(pipe.capacity) && (pipe.capacity >= 0),
            "Invalid collector");
        Junction& node = nodes[pipe.from];
        requireSewer(
            !static_cast<bool>(node.outlet) && result.reaches.try_emplace(pipe.key).second, "Ambiguous collector");
        node.outlet = &pipe;
        ++nodes[pipe.to].pending;
    }
}

/// @brief Aggregate services.
/// @details Count matching service records once at the access node.
/// @param services Input services.
/// @param result Accumulated results for the current operation.
/// @param nodes Updated nodes.
static void aggregateServices(
    const std::vector<CollectorService>& services, CollectorStudy& result, std::map<std::string, Junction>& nodes)
{
    std::map<std::string, CollectorService> unique;
    for (const CollectorService& service : services) {
        requireSewer(
            !service.key.empty() && std::isfinite(service.flow) && (service.flow >= 0), "Invalid collector load");
        auto [it, added] = unique.emplace(service.key, service);
        requireSewer(
            added || ((it->second.access == service.access) && (orion::exactEqual(it->second.flow, service.flow))),
            "Conflicting service load");
    }
    for (const auto& [key, service] : unique) {
        result.total   = checked(result.total + service.flow);
        Junction& node = nodes[service.access];
        node.peak      = checked(node.peak + service.flow);
        node.flow      = node.peak;
    }
}

CollectorStudy collectLoads(const std::vector<CollectorService>& services, const std::vector<CollectorLink>& pipes,
    const std::set<std::string>& destinations)
{
    CollectorStudy result;
    std::map<std::string, Junction> nodes;
    for (const std::string& key : destinations) {
        requireSewer(!key.empty(), "Empty collector destination");
        result.received[key] = 0;
    }
    indexCollectorPipes(pipes, destinations, nodes, result);
    aggregateServices(services, result, nodes);
    std::set<std::string> ready;
    for (const auto& [key, node] : nodes) {
        if (!static_cast<bool>(node.pending))
            ready.insert(key);
    }
    size_t processed = 0;
    while (!ready.empty()) {
        std::string key      = ready.extract(ready.begin()).value();
        const Junction& node = nodes.at(key);
        ++processed;
        if (!static_cast<bool>(node.outlet)) {
            if (destinations.contains(key))
                result.received.at(key) = node.flow;
            else
                result.disconnected = checked(result.disconnected + node.flow);
            continue;
        }
        const CollectorLink& link   = *node.outlet;
        double accepted             = std::min(link.capacity, node.flow);
        double excess               = node.flow - accepted;
        result.reaches.at(link.key) = { node.peak, accepted, excess };
        result.unmatched            = checked(result.unmatched + excess);
        Junction& target            = nodes.at(link.to);
        target.peak                 = checked(target.peak + node.peak);
        target.flow                 = checked(target.flow + accepted);
        if (!static_cast<bool>(--target.pending))
            ready.insert(link.to);
    }
    requireSewer(processed == nodes.size(), "Directed gravity collector cycle");
    result.unmatched = checked(result.unmatched + result.disconnected);
    return result;
}

void SewerClasses::validate() const
{
    requireSewer(!foul.empty() && !combined.empty() && !surface.empty() && foul != combined && foul != surface
            && combined != surface,
        "Invalid sewer class mapping");
}

namespace {
/// @brief Use extended precision for closest-point calculations.
/// @details Inputs are world XYZ coordinates in metres.
using Point = glm::vec<3, long double>;

/// @brief Index one straight span for the X-axis sweep.
/// @details Only terminal spans carry node identities. Bends are never junctions.
struct Span {
    Id link; ///< Parent link.
    size_t index; ///< Zero-based span.
    Point a; ///< Start point in metres.
    Point b; ///< End point in metres.
    std::optional<Id> from; ///< Start junction if present.
    std::optional<Id> to; ///< End junction if present.
    long double radius; ///< Outside radius in metres.
    long double left; ///< Expanded lower X bound.
    long double right; ///< Expanded upper X bound.
};

/// @brief Measure the distance from a point to a finite segment.
/// @details Clamp the projection to the segment and handle a repeated point.
/// @param point Query position.
/// @param span Target span.
/// @return Centreline distance in metres.
long double pointDistance(const Point& point, const Span& span)
{
    Point axis                = span.b - span.a;
    long double lengthSquared = glm::dot(axis, axis);

    long double t
        = static_cast<bool>(lengthSquared) ? std::clamp(glm::dot(point - span.a, axis) / lengthSquared, 0.0L, 1.0L) : 0;
    return glm::length((point - span.a) - t * axis);
}

/// @brief Find the minimum distance between two finite segments.
/// @details The perpendicular between skew lines is eligible only when both
/// parameters are inside the segments. Endpoint projections cover parallel cases.
/// @param first First centreline span.
/// @param second Second centreline span.
/// @return Minimum distance in metres.
long double separation(const Span& first, const Span& second)
{
    Point u                 = first.b - first.a;
    Point v                 = second.b - second.a;
    Point offset            = second.a - first.a;
    Point normal            = glm::cross(u, v);
    long double denominator = glm::dot(normal, normal);
    if (denominator > 0) {
        long double s = glm::dot(glm::cross(offset, v), normal) / denominator;
        long double t = glm::dot(glm::cross(offset, u), normal) / denominator;
        if ((s >= 0) && (s <= 1) && (t >= 0) && (t <= 1))
            return std::abs(glm::dot(offset, normal)) / std::sqrt(denominator);
    }
    return std::min({ pointDistance(first.a, second), pointDistance(first.b, second), pointDistance(second.a, first),
        pointDistance(second.b, first) });
}

/// @brief Identify spans directly meeting at a declared port.
/// @details A shared coordinate or parent link endpoint elsewhere is insufficient.
/// @param a First span.
/// @param b Second span.
/// @return True for a common endpoint identity.
bool adjoining(const Span& a, const Span& b)
{
    return (a.from.has_value() && ((a.from == b.from) || (a.from == b.to)))
        || (a.to.has_value() && ((a.to == b.from) || (a.to == b.to)));
}
/// @brief Sweep wall spans for independent conflicts.
/// @details A known conflict involving only neighbouring assets is outside a chain review.
/// @param spans Validated spans sorted in place.
/// @param clearance Minimum gap in metres.
/// @param independent Non-chain trace IDs.
/// @return Ordered wall violations.
std::vector<ClearanceConflict> wallConflicts(
    std::vector<Span>& spans, double clearance, const std::set<Id>& independent)
{
    std::ranges::sort(spans, { }, &Span::left);
    std::vector<ClearanceConflict> result;
    for (size_t i = 0; i < spans.size(); ++i) {
        const Span& a = spans[i];
        for (size_t j = i + 1; (j < spans.size()) && (spans[j].left <= a.right + clearance); ++j) {
            const Span& b = spans[j];
            if ((a.link == b.link) || adjoining(a, b) || (independent.contains(a.link) && independent.contains(b.link)))
                continue;
            long double gap = separation(a, b) - (a.radius + b.radius);
            if (gap >= clearance)
                continue;
            const Span& first  = a.link < b.link ? a : b;
            const Span& second = a.link < b.link ? b : a;
            result.push_back({ first.link, second.link, first.index, second.index, static_cast<double>(gap) });
        }
    }
    std::ranges::sort(result, { }, [](const ClearanceConflict& conflict) {
        return std::tie(conflict.first, conflict.second, conflict.firstSpan, conflict.secondSpan);
    });
    return result;
}

}

std::vector<ClearanceConflict> sewerConflicts(
    const UtilityGraph& graph, const SewerClasses& classes, const std::map<Id, double>& diameters, double clearance)
{
    classes.validate();
    requireSewer(std::isfinite(clearance) && (clearance >= 0) && (diameters.size() == graph.links.size()),
        "Invalid clearance policy");
    UtilityNetwork network(graph);
    std::vector<Span> spans;
    for (const UtilityLink& pipe : graph.links) {
        const UtilityNode& from  = network.node(pipe.from);
        const std::string& fluid = from.fluidClass();
        requireSewer((fluid == classes.foul) || (fluid == classes.combined) || (fluid == classes.surface),
            "Unknown sewer class");
        requireSewer(diameters.contains(pipe.id) && std::isfinite(diameters.at(pipe.id)) && (diameters.at(pipe.id) > 0),
            "Missing or invalid outside diameter");
        long double radius = diameters.at(pipe.id) / 2.0L;
        Point a(from.position);
        for (size_t i = 0; i <= pipe.bends.size(); ++i) {
            bool last = i == pipe.bends.size();
            Point b(last ? network.node(pipe.to).position : pipe.bends[i]);
            spans.push_back({ pipe.id, i, a, b, i == 0 ? std::optional<Id>(pipe.from) : std::nullopt,
                last ? std::optional<Id>(pipe.to) : std::nullopt, radius, std::min(a.x, b.x) - radius,
                std::max(a.x, b.x) + radius });
            a = b;
        }
    }
    return wallConflicts(spans, clearance, { });
}

namespace {

/// @brief Describe a pipe wall for clearance checks.
/// @details The centreline must remain alive through the sweep input call.
struct WallGeometry {
    Id id; ///< Physical reach.
    const GeometryPath& path; ///< World positions in metres.
    std::optional<double> outside; ///< Outside diameter in metres.
    std::optional<Id> from { }; ///< Start junction when connected.
    std::optional<Id> to { }; ///< End junction when connected.
};
/// @brief Add a fitted centreline or independent trace to a common sweep.
/// @details Missing data remains unresolved. Only actual terminal spans share joints.
/// @param spans Sweep input.
/// @param unknown Identities with incomplete geometry.
/// @param wall Borrowed centreline and optional terminal connections.
void addWall(std::vector<Span>& spans, std::set<Id>& unknown, const WallGeometry& wall)
{
    const auto& [id, path, outside, from, to] = wall;
    requireSewer(!outside || (std::isfinite(*outside) && (*outside > 0)), "Invalid outside diameter");
    requireSewer(path.empty() || (path.size() >= 2), "Incomplete centreline");
    for (const glm::dvec3& point : path)
        requireSewer(
            std::isfinite(point.x) && std::isfinite(point.y) && std::isfinite(point.z), "Nonfinite wall position");
    if (!outside || path.empty()) {
        unknown.insert(id);
        return;
    }
    long double radius = *outside / 2.L;
    for (size_t i = 1; i < path.size(); ++i) {
        Point a(path[i - 1]), b(path[i]);
        spans.push_back({ id, i - 1, a, b, i == 1 ? from : std::nullopt, i + 1 == path.size() ? to : std::nullopt,
            radius, std::min(a.x, b.x) - radius, std::max(a.x, b.x) + radius });
    }
}

/// @brief Impose a shared joint without inventing a survey measurement.
/// @details Keep existing bounds and reject a conflicting measured endpoint.
/// @param sample Local copy of the endpoint.
/// @param level Proposed common invert in metres.
/// @return Whether the joint fits the explicit endpoint constraints.
bool constrain(InvertSample& sample, double level)
{
    if ((sample.minimum.has_value() && (level < *sample.minimum))
        || (sample.maximum.has_value() && (level > *sample.maximum))
        || (sample.observed.has_value() && (!orion::exactEqual(*sample.observed, level))))
        return false;
    sample.minimum = level;
    sample.maximum = level;
    return true;
}
}

/// @brief Validate chain limits.
/// @details Check that cover, bore, clearance and grade admit a physical solution.
/// @param reaches Input reaches.
/// @param limits Bounds applied during validation.
static void validateChainLimits(const std::vector<GravityReach>& reaches, const GravityLimits& limits)
{
    requireSewer(!reaches.empty() && (limits.grade > 0) && std::isfinite(limits.grade) && (limits.minimumBore > 0)
            && std::isfinite(limits.minimumBore) && (limits.minimumCover >= 0)
            && (limits.minimumCover <= limits.maximumCover) && std::isfinite(limits.maximumCover)
            && (limits.clearance >= 0) && std::isfinite(limits.clearance),
        "Invalid chain limits");
}

/// @brief Validate gravity reach.
/// @details Reject repeated junctions, discontinuities and invalid wall dimensions.
/// @param ids Updated ids.
/// @param reach Input reach.
/// @param visited Updated visited.
/// @param i Current index.
/// @param chain Input chain.
static void validateGravityReach(std::set<Id>& ids, const GravityReach& reach, std::set<Id>& visited, size_t i,
    const std::vector<GravityReach>& chain)
{
    requireSewer(ids.insert(reach.id).second && visited.insert(reach.to).second
            && (!static_cast<bool>(i) || (chain[i - 1].to == reach.from)) && (reach.samples.size() >= 2),
        "Invalid gravity chain");
    requireSewer(!reach.outside
            || (std::isfinite(*reach.outside) && (*reach.outside > 0)
                && (!reach.bore || (*reach.outside >= *reach.bore))),
        "Invalid gravity wall");
}

/// @brief Fit gravity joint.
/// @details Refit neighbouring profiles at their common admissible invert.
/// @param chain Updated chain.
/// @param i Current index.
/// @param result Accumulated results for the current operation.
/// @tparam FitFn Callable for fit.
/// @param fit Input fit.
template <typename FitFn>
static void fitGravityJoint(std::vector<GravityReach>& chain, size_t i, GravityReview& result, const FitFn& fit)
{
    GravityReach& reach    = chain[i];
    GravityDesign& current = result.profiles.at(reach.id);
    GravityReach& prior    = chain[i - 1];
    if (!prior.bore)
        return;
    GravityDesign& previous = result.profiles.at(prior.id);
    if (previous.inverts.empty())
        return;
    const glm::dvec3& a = prior.samples.back().terrain;
    const glm::dvec3& b = reach.samples.front().terrain;
    // Both independent fits use the highest possible invert. Lowering the
    // upstream end preserves its fall. Refit downstream with the joint fixed.
    double joint = std::min(previous.inverts.back(), current.inverts.front());
    if ((!orion::exactEqual(a.x, b.x)) || (!orion::exactEqual(a.z, b.z)) || !constrain(prior.samples.back(), joint)
        || !constrain(reach.samples.front(), joint)) {
        result.joints.insert(reach.from);
        return;
    }
    GravityDesign left = fit(prior), right = fit(reach);
    if (left.inverts.empty() || right.inverts.empty()) {
        result.joints.insert(reach.from);
        return;
    }
    previous = std::move(left);
    current  = std::move(right);
}

/// @brief Check gravity clearance.
/// @details Compare fitted centreline envelopes with nearby independent traces.
/// @param chain Input chain.
/// @param result Accumulated results for the current operation.
/// @param nearby Input nearby.
/// @param ids Updated ids.
/// @param limits Bounds applied during validation.
static void checkGravityClearance(const std::vector<GravityReach>& chain, GravityReview& result,
    const std::vector<WallTrace>& nearby, std::set<Id>& ids, const GravityLimits& limits)
{
    std::set<Id> independent;
    std::vector<Span> spans;
    for (const GravityReach& reach : chain) {
        if (!reach.bore)
            continue;
        const GravityDesign& profile = result.profiles.at(reach.id);
        if (!profile.centreline.empty())
            addWall(spans, result.unknown, { reach.id, profile.centreline, reach.outside, reach.from, reach.to });
    }
    for (const WallTrace& wall : nearby) {
        requireSewer(ids.insert(wall.id).second, "Duplicate wall reference");
        independent.insert(wall.id);
        addWall(spans, result.unknown, { wall.id, wall.centreline, wall.outside });
    }
    result.crossings = wallConflicts(spans, limits.clearance, independent);
}

GravityReview reviewGravity(
    const std::vector<GravityReach>& reaches, const GravityLimits& limits, const std::vector<WallTrace>& nearby)
{
    validateChainLimits(reaches, limits);
    GravityReview result;
    std::vector<GravityReach> chain = reaches;
    std::set<Id> ids, visited { chain.front().from };
    auto fit = [&](const GravityReach& reach) {
        return fitGravity(reach.samples, *reach.bore, limits.minimumCover, limits.maximumCover, limits.grade);
    };
    bool failed = false;
    for (size_t i = 0; i < chain.size(); ++i) {
        GravityReach& reach = chain[i];
        validateGravityReach(ids, reach, visited, i, chain);
        if (!reach.bore) {
            result.unknown.insert(reach.id);
            continue;
        }
        if (*reach.bore < limits.minimumBore)
            result.undersized.insert(reach.id);
        GravityDesign& current = result.profiles[reach.id];
        current                = fit(reach);
        if (current.inverts.empty()) {
            failed = true;
            continue;
        }
        if (!static_cast<bool>(i))
            continue;
        fitGravityJoint(chain, i, result, fit);
    }
    checkGravityClearance(chain, result, nearby, ids, limits);
    result.accepted = !failed && result.unknown.empty() && result.joints.empty() && result.undersized.empty()
        && result.crossings.empty();
    return result;
}
}
