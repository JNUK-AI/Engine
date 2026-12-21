#include <algorithm>
#include <cmath>
#include <limits>
#include <orion/Sewer.h>
#include <stdexcept>
#include <tuple>

namespace Orion {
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
        size_t pending = 0; ///< Unprocessed incoming links.
        const CollectorLink* outlet = nullptr; ///< Borrowed for the study call.
        double peak = 0; ///< Design litres per second.
        double flow = 0; ///< Remaining litres per second.
    };
}

GravityDesign fitGravity(const std::vector<InvertSample>& samples, double diameter, double minimumCover, double maximumCover, double minimumGrade)
{
    requireSewer(samples.size() >= 2 && std::isfinite(diameter) && diameter > 0 && minimumCover >= 0 && maximumCover >= minimumCover && std::isfinite(maximumCover) && minimumGrade >= 0 && std::isfinite(minimumGrade), "Invalid gravity profile limits");
    std::vector<double> falls(samples.size());
    for (size_t i = 0; i < samples.size(); ++i) {
        const InvertSample& sample = samples[i];
        const glm::dvec3& point = sample.terrain;
        requireSewer(std::isfinite(point.x) && std::isfinite(point.y) && std::isfinite(point.z) && std::isfinite(sample.observed.value_or(0)) && std::isfinite(sample.minimum.value_or(0)) && std::isfinite(sample.maximum.value_or(0)) && (!sample.minimum || !sample.maximum || *sample.minimum <= *sample.maximum), "Invalid invert sample");
        if (i) {
            const glm::dvec3& previous = samples[i - 1].terrain;
            double run = std::hypot(point.x - previous.x, point.z - previous.z);
            requireSewer(std::isfinite(run) && run > 0, "Invalid horizontal span");
            falls[i] = checked(run * minimumGrade);
        }
    }
    GravityDesign result;
    for (size_t i = 0; i < samples.size(); ++i) {
        const InvertSample& sample = samples[i];
        glm::dvec3 point = sample.terrain;
        double lower = checked(point.y - maximumCover - diameter);
        double upper = checked(point.y - minimumCover - diameter);
        lower = std::max(lower, sample.minimum.value_or(lower));
        upper = std::min(upper, sample.maximum.value_or(upper));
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
        if (i) {
            double upstream = result.inverts.back();
            double limit = checked(upstream - falls[i]);
            // Subtraction can round the highest admissible invert upward.
            // Never accept a fixed survey level that misses the required fall.
            if (static_cast<long double>(upstream) - limit < falls[i] || (minimumGrade > 0 && limit == upstream))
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

CollectorStudy collectLoads(const std::vector<CollectorService>& services, const std::vector<CollectorLink>& pipes, const std::set<std::string>& destinations)
{
    CollectorStudy result;
    std::map<std::string, Junction> nodes;
    for (const std::string& key : destinations) {
        requireSewer(!key.empty(), "Empty collector destination");
        result.received[key] = 0;
    }
    for (const CollectorLink& pipe : pipes) {
        requireSewer(!pipe.key.empty() && !pipe.from.empty() && !pipe.to.empty() && !destinations.contains(pipe.from) && std::isfinite(pipe.capacity) && pipe.capacity >= 0, "Invalid collector");
        Junction& node = nodes[pipe.from];
        requireSewer(!node.outlet && result.reaches.try_emplace(pipe.key).second, "Ambiguous collector");
        node.outlet = &pipe;
        ++nodes[pipe.to].pending;
    }
    std::map<std::string, CollectorService> unique;
    for (const CollectorService& service : services) {
        requireSewer(!service.key.empty() && std::isfinite(service.flow) && service.flow >= 0, "Invalid collector load");
        auto [it, added] = unique.emplace(service.key, service);
        requireSewer(added || (it->second.access == service.access && it->second.flow == service.flow), "Conflicting service load");
    }
    for (const auto& [key, service] : unique) {
        result.total = checked(result.total + service.flow);
        Junction& node = nodes[service.access];
        node.peak = checked(node.peak + service.flow);
        node.flow = node.peak;
    }
    std::set<std::string> ready;
    for (const auto& [key, node] : nodes) {
        if (!node.pending)
            ready.insert(key);
    }
    size_t processed = 0;
    while (!ready.empty()) {
        std::string key = ready.extract(ready.begin()).value();
        const Junction& node = nodes.at(key);
        ++processed;
        if (!node.outlet) {
            if (destinations.contains(key))
                result.received.at(key) = node.flow;
            else
                result.disconnected = checked(result.disconnected + node.flow);
            continue;
        }
        const CollectorLink& link = *node.outlet;
        double accepted = std::min(link.capacity, node.flow);
        double excess = node.flow - accepted;
        result.reaches.at(link.key) = { node.peak, accepted, excess };
        result.unmatched = checked(result.unmatched + excess);
        Junction& target = nodes.at(link.to);
        target.peak = checked(target.peak + node.peak);
        target.flow = checked(target.flow + accepted);
        if (!--target.pending)
            ready.insert(link.to);
    }
    requireSewer(processed == nodes.size(), "Directed gravity collector cycle");
    result.unmatched = checked(result.unmatched + result.disconnected);
    return result;
}

void SewerClasses::validate() const
{
    requireSewer(!foul.empty() && !combined.empty() && !surface.empty() && foul != combined && foul != surface && combined != surface, "Invalid sewer class mapping");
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
        Point axis = span.b - span.a;
        long double lengthSquared = glm::dot(axis, axis);
        long double t = lengthSquared ? std::clamp(glm::dot(point - span.a, axis) / lengthSquared, 0.0L, 1.0L) : 0;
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
        Point u = first.b - first.a;
        Point v = second.b - second.a;
        Point offset = second.a - first.a;
        Point normal = glm::cross(u, v);
        long double denominator = glm::dot(normal, normal);
        if (denominator > 0) {
            long double s = glm::dot(glm::cross(offset, v), normal) / denominator;
            long double t = glm::dot(glm::cross(offset, u), normal) / denominator;
            if (s >= 0 && s <= 1 && t >= 0 && t <= 1)
                return std::abs(glm::dot(offset, normal)) / std::sqrt(denominator);
        }
        return std::min({ pointDistance(first.a, second), pointDistance(first.b, second), pointDistance(second.a, first), pointDistance(second.b, first) });
    }

    /// @brief Identify spans directly meeting at a declared port.
    /// @details A shared coordinate or parent link endpoint elsewhere is insufficient.
    /// @param a First span.
    /// @param b Second span.
    /// @return True for a common endpoint identity.
    bool adjoining(const Span& a, const Span& b)
    {
        return (a.from && (a.from == b.from || a.from == b.to)) || (a.to && (a.to == b.from || a.to == b.to));
    }
}

std::vector<ClearanceConflict> sewerConflicts(const UtilityGraph& graph, const SewerClasses& classes, const std::map<Id, double>& diameters, double clearance)
{
    classes.validate();
    requireSewer(std::isfinite(clearance) && clearance >= 0 && diameters.size() == graph.links.size(), "Invalid clearance policy");
    UtilityNetwork network(graph);
    std::vector<Span> spans;
    for (const UtilityLink& pipe : graph.links) {
        const UtilityNode& from = network.node(pipe.from);
        const std::string& fluid = from.fluidClass();
        requireSewer(fluid == classes.foul || fluid == classes.combined || fluid == classes.surface, "Unknown sewer class");
        requireSewer(diameters.contains(pipe.id) && std::isfinite(diameters.at(pipe.id)) && diameters.at(pipe.id) > 0, "Missing or invalid outside diameter");
        long double radius = diameters.at(pipe.id) / 2.0L;
        Point a(from.position);
        for (size_t i = 0; i <= pipe.bends.size(); ++i) {
            bool last = i == pipe.bends.size();
            Point b(last ? network.node(pipe.to).position : pipe.bends[i]);
            spans.push_back({ pipe.id, i, a, b, i == 0 ? std::optional<Id>(pipe.from) : std::nullopt, last ? std::optional<Id>(pipe.to) : std::nullopt, radius, std::min(a.x, b.x) - radius, std::max(a.x, b.x) + radius });
            a = b;
        }
    }
    std::ranges::sort(spans, { }, &Span::left);
    std::vector<ClearanceConflict> result;
    for (size_t i = 0; i < spans.size(); ++i) {
        const Span& a = spans[i];
        for (size_t j = i + 1; j < spans.size() && spans[j].left <= a.right + clearance; ++j) {
            const Span& b = spans[j];
            if (a.link == b.link || adjoining(a, b))
                continue;
            long double gap = separation(a, b) - (a.radius + b.radius);
            if (gap >= clearance)
                continue;
            const Span& first = a.link < b.link ? a : b;
            const Span& second = a.link < b.link ? b : a;
            result.push_back({ first.link, second.link, first.index, second.index, static_cast<double>(gap) });
        }
    }
    std::ranges::sort(result, { }, [](const ClearanceConflict& conflict) { return std::tie(conflict.first, conflict.second, conflict.firstSpan, conflict.secondSpan); });
    return result;
}
}
