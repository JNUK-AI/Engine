#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <orion/Environment.h>
#include <set>
#include <sstream>
#include <stdexcept>

/// @file
/// @brief Parses and connects survey environment records.

namespace orion {
namespace {
/// @brief Represent a point in plan.
/// @details Units are local metres.
using P = glm::vec2;
/// @brief Represent a world coordinate or tint.
/// @details Use Y up and normalised RGB.
using V = glm::vec3;

/// @brief Identify painted playing areas.
/// @details These frames carry markings without physical barriers.
/// @param kind Model selector.
/// @return Whether the record describes a pitch.
bool pitch(const std::string& kind)
{
    return (kind == "court") || (kind == "field") || (kind == "rugby_field") || (kind == "basketball");
}
}
bool Facility::floor() const
{
    return (kind == "platform") || (kind == "concrete") || (kind == "rubber") || (kind == "asphalt")
        || (kind == "turf");
}

namespace {
/// @brief Index a support by its exported location.
/// @details Both wire endpoints reuse the exact XZ fields in metres.
using Key = std::pair<float, float>;

/// @brief Track electrical connections while validating survey rows.
/// @details Indices remain valid across vector reallocations until the final linking pass.
struct Survey {
    P extent; ///< Exclusive upper map bounds in metres.
    std::map<Key, size_t> supports { }; ///< Row indices by pole location.
    std::set<std::pair<Key, Key>> spans { }; ///< Undirected endpoint pairs.

    /// @brief Check a plan position.
    /// @details The minimum corner is inclusive.
    /// @param v Local position in metres.
    /// @return Whether the point lies inside the survey.
    bool inside(P v) const
    {
        return (v.x >= 0) && (v.y >= 0) && (v.x < extent.x) && (v.y < extent.y);
    }

    /// @brief Validate conductor endpoints and sag before recording a unique span.
    /// @details Throw std::invalid_argument on malformed survey data.
    /// @param f Parsed facility record.
    void span(const Facility& f)
    {
        const auto& [kind, p, a, s, origin, source, firstArm, lastArm] = f;
        const float length                                             = glm::distance(p, a);
        if (!inside(p) || !inside(a)
            || !((length >= 2) && (length <= 300) && (s.x > 0) && (s.x <= 3) && (orion::exactEqual(s.y, 3))))
            throw std::invalid_argument("Invalid overhead span: " + source);
        const Key start { p.x, p.y }, end { a.x, a.y };
        if (!spans.emplace(std::min(start, end), std::max(start, end)).second)
            throw std::invalid_argument("Duplicate overhead span: " + source);
    }

    /// @brief Validate crossarm dimensions and clearance before indexing a pole.
    /// @details Throw std::invalid_argument on malformed survey data.
    /// @param f Parsed facility record.
    /// @param index Destination row index.
    void pole(const Facility& f, size_t index)
    {
        const auto& [kind, p, a, s, origin, source, firstArm, lastArm] = f;
        if (!((std::abs(glm::length(a) - 1) < .0001f) && (orion::exactEqual(s.x, 2.4f)) && (s.y >= 6) && (s.y <= 18))
            || !inside(p - P(1.2f)) || !inside(p + P(1.2f)) || !supports.emplace(Key { p.x, p.y }, index).second)
            throw std::invalid_argument("Invalid pole: " + source);
    }

    /// @brief Validate triangle bounds and area.
    /// @details Throw std::invalid_argument on malformed survey data.
    /// @param f Parsed facility record.
    void surface(const Facility& f) const
    {
        const auto& [kind, p, a, s, origin, source, firstArm, lastArm] = f;
        P u                                                            = a - p;
        P v                                                            = s - p;
        if (!inside(p) || !inside(a) || !inside(s) || (std::abs(u.x * v.y - u.y * v.x) < .00001f))
            throw std::invalid_argument("Invalid surface: " + source);
    }

    /// @brief Check fixed electrical footprints.
    /// @details Reject incompatible cabinet and fence dimensions.
    /// @param f Parsed facility record.
    void checkElectricalSize(const Facility& f) const
    {
        const auto& [kind, p, a, s, origin, source, firstArm, lastArm] = f;
        if (((kind == "transformer") && (s != P(1.6f, 1.2f))) || ((kind == "substation") && (s != P(2.4f, 1.6f)))
            || (((kind == "service_gate") || (kind == "palisade"))
                && ((!orion::exactEqual(s.y, .15f)) || (s.x < .29f))))
            throw std::invalid_argument("Invalid electrical equipment: " + source);
    }

    /// @brief Validate fixture dimensions, orientation and all four footprint corners.
    /// @details Throw std::invalid_argument on malformed survey data.
    /// @param f Parsed facility record.
    void fixture(const Facility& f) const
    {
        const auto& [kind, p, a, s, origin, source, firstArm, lastArm] = f;
        checkElectricalSize(f);
        constexpr std::array names = { "transformer", "substation", "palisade", "service_gate", "coping", "stop",
            "shelter", "bench", "bin", "table", "rack", "swing", "slide", "spinner", "climber", "ramp", "rail", "box",
            "net", "goal", "rugby", "basket" };
        if ((!pitch(kind) && (std::ranges::find(names, kind) == names.end()))
            || !((std::abs(glm::length(a) - 1) < .0001f) && (s.x > (kind == "coping" ? .009f : .1f)) && (s.y > .1f)))
            throw std::invalid_argument("Invalid facility: " + source);
        for (float i : { -.5f, .5f })
            for (float j : { -.5f, .5f })
                if (!inside(p + a * (s.x * i) + P(-a.y, a.x) * (s.y * j)))
                    throw std::invalid_argument("Outside map: " + source);
    }

    /// @brief Resolve overhead supports.
    /// @details Align arm directions and reject missing supports after reading every row.
    /// @param result Survey rows updated with crossarm directions and heights.
    void connect(std::vector<Facility>& result) const
    {
        for (Facility& span : result) {
            if (span.kind != "conductor")
                continue;
            auto arm = [&](P point) {
                decltype(supports.begin()) it = supports.find({ point.x, point.y });
                if (it == supports.end())
                    throw std::invalid_argument("Unmatched overhead support: " + span.source);
                const Facility& pole = result[it->second];
                return V(pole.axis, pole.size.y);
            };
            span.firstArm = arm(span.centre);
            span.lastArm  = arm(span.axis);
            if (glm::dot(P(span.firstArm), P(span.lastArm)) < 0)
                span.lastArm = V(-P(span.lastArm), span.lastArm.z);
        }
    }
};

/// @brief Decode a single environment row.
/// @details Reject missing fields, trailing data and unknown provenance.
/// @param line One complete survey record.
/// @return Parsed facility before geometric validation.
Facility decodeFacility(const std::string& line)
{
    std::istringstream row(line);
    Facility f;
    auto& [kind, p, a, s, origin, source, firstArm, lastArm] = f;
    if ((!(row >> kind >> p.x >> p.y >> a.x >> a.y >> s.x >> s.y >> origin >> source)) || !(row >> std::ws).eof()
        || (origin != "mapped" && origin != "adjusted" && origin != "inferred"))
        throw std::invalid_argument("Invalid facility record");
    return f;
}
}

std::vector<Facility> readEnvironment(std::istream& input, glm::vec2 extent)
{
    std::vector<Facility> result;
    Survey survey { extent };
    std::string line;
    while (std::getline(input, line)) {
        Facility f              = decodeFacility(line);
        const std::string& kind = f.kind;
        if (kind == "conductor")
            survey.span(f);
        else if ((kind == "pole") || (kind == "pole_transformer"))
            survey.pole(f, result.size());
        else if (f.floor())
            survey.surface(f);
        else
            survey.fixture(f);
        result.push_back(std::move(f));
    }
    if (input.bad() || !input.eof())
        throw std::invalid_argument("Unreadable environment");
    survey.connect(result);
    return result;
}
}
