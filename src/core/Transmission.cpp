#include <algorithm>
#include <cmath>
#include <map>
#include <orion/Environment.h>
#include <orion/MeshBuilder.h>
#include <set>
#include <sstream>
#include <utility>

namespace Orion {
namespace {
    /// @brief Describe a lattice support in local metres.
    /// @details The horizontal route bisector orients all three arm pairs.
    struct Tower {
        glm::vec2 site; ///< Mapped XZ in metres.
        float height; ///< Peak above the foundation in metres.
        float reach; ///< Maximum arm reach in metres.
        glm::vec2 route { }; ///< Sum of aligned route tangents.
        glm::vec3 base { }; ///< Ground point in metres.
        glm::vec3 arm { }; ///< Horizontal unit crossarm direction.

        /// @brief Locate a phase or the earth wire.
        /// @details Taller crossing pylons retain their upper head rather than scaling the insulators.
        /// @param phase Zero for the peak or signed arm number from bottom to top.
        /// @return End of a suspended string or peak in world metres.
        glm::vec3 attachment(int phase) const
        {
            glm::vec3 peak = base + glm::vec3(0, height, 0);
            if (!phase)
                return peak;
            float level = std::abs(phase);
            float spread = level == 2 ? 1.f : .86f;
            return peak + arm * (std::copysign(spread, float(phase)) * reach)
                - glm::vec3(0, (4 - level) * std::min(height * .16f, reach * .75f) + .32f * reach, 0);
        }
    };

    /// @brief Link two stable map entries.
    /// @details Each span retains its bundle multiplicity and midspan drop in metres.
    struct Span {
        Tower& a; ///< First support in the local tower map.
        Tower& b; ///< Last support in the local tower map.
        int strands; ///< Conductors per phase.
        float sag; ///< Midspan drop in metres.
    };

    /// @brief Build a four-legged tapered tower, arm trusses and suspended strings.
    /// @details The legs extend to individual foundations on the terrain.
    /// @param mesh Destination triangle builder.
    /// @param tower Oriented support in world metres.
    /// @param ground Bounded terrain sampler.
    /// @param detailed Enable diagonal ties and additional bracing.
    void lattice(MeshBuilder<>& mesh, const Tower& tower, const SiteHeight& ground, bool detailed)
    {
        glm::vec3 steel(.43f, .46f, .48f), dark(.23f, .26f, .27f);
        glm::vec3 up(0, 1, 0), along = glm::cross(up, tower.arm);
        float scale = std::clamp(tower.height / 45, .7f, 2.5f);
        int panels = (detailed ? 10 : 5) * int(std::ceil(tower.height / 65));
        auto corner = [&](int row, int face) {
            float t = float(row) / panels;
            float half = tower.reach * (.075f + .35f * std::max(0.f, 1 - t * 1.6f)) * std::sqrt(scale);
            glm::vec3 p = tower.base + up * (t * (tower.height - tower.reach * .38f))
                + half * ((face % 4 < 2 ? along : -along) + ((face + 1) % 4 < 2 ? tower.arm : -tower.arm));
            if (!row)
                p.y = ground({ p.x, p.z }) - .25f;
            return p;
        };
        for (int face = 0; face < 4; ++face) {
            for (int j = 0; j < panels; ++j) {
                glm::vec3 a = corner(j, face), b = corner(j, face + 1);
                glm::vec3 c = corner(j + 1, face), d = corner(j + 1, face + 1);
                mesh.tube(steel, a, c, .14f * scale, 4);
                mesh.tube(dark, a, d, .07f * scale, 3);
                mesh.tube(dark, b, c, .07f * scale, 3);
                if (detailed)
                    mesh.tube(steel, c, d, .06f * scale, 3);
            }
            mesh.tube(steel, corner(panels, face), tower.attachment(0), .11f * scale, 4);
        }
        for (int phase : { -3, -2, -1, 1, 2, 3 }) {
            glm::vec3 end = tower.attachment(phase);
            glm::vec3 tip = end + up * (.32f * tower.reach);
            glm::vec3 root(tower.base.x, tip.y, tower.base.z);
            for (float side : { -1.f, 1.f }) {
                glm::vec3 foot = root + along * (side * .08f * tower.reach);
                mesh.tube(steel, foot, tip, .12f * scale, 4);
                mesh.tube(steel, foot + up * (.21f * tower.reach), tip, .1f * scale, 4);
                if (detailed)
                    for (int i = 0; i < 4; ++i)
                        mesh.tube(dark, glm::mix(foot, tip, i * .25f),
                            glm::mix(foot + up * (.21f * tower.reach), tip, (i + 1) * .25f), .055f * scale, 3);
            }
            mesh.tube(glm::vec3(.18f, .31f, .32f), tip, end, .22f, 6);
        }
    }

    /// @brief Keep conductor endpoints in suspension order.
    /// @details Each position is in world metres before sag or clipping.
    using SuspensionPoints = std::pair<glm::vec3, glm::vec3>;

    /// @brief Trim a suspended conductor to a rectangular scenery boundary.
    /// @details Evaluate the full-span parabola even when a support is outside the scene.
    /// @param mesh Destination triangle builder.
    /// @param ends Suspension points in metres, in span order.
    /// @param bounds Minimum and maximum XZ.
    /// @param sag Midspan drop in metres.
    /// @param detailed Use finer subdivision and individual strands.
    void wire(MeshBuilder<>& mesh, SuspensionPoints ends, glm::vec4 bounds, float sag, bool detailed)
    {
        const auto& [a, b] = ends;
        float start = 0, end = 1;
        for (int i : { 0, 1 }) {
            int axis = i * 2;
            float delta = b[axis] - a[axis];
            if (delta == 0) {
                if (a[axis] < bounds[i] || a[axis] > bounds[i + 2])
                    return;
                continue;
            }
            float u = (bounds[i] - a[axis]) / delta, v = (bounds[i + 2] - a[axis]) / delta;
            start = std::max(start, std::min(u, v));
            end = std::min(end, std::max(u, v));
        }
        if (end <= start)
            return;
        auto point = [&](float t) { return glm::mix(a, b, t) - glm::vec3(0, 4 * sag * t * (1 - t), 0); };
        int steps = 2 * std::clamp(int(std::ceil(glm::distance(a, b) * (end - start) / (detailed ? 40 : 90))), 2, 48);
        // Taper a clipped end over the outer third of the visible span.
        // Keep full thickness where the line actually meets a tower.
        auto radius = [&](int i) {
            float fraction = float(i) / steps;
            float weight = std::min(start > 0 ? 3 * fraction : 1, end < 1 ? 3 * (1 - fraction) : 1);
            return std::lerp(.001f, detailed ? .045f : .105f, weight);
        };
        glm::vec3 last = point(start);
        for (int i = 1; i <= steps; ++i) {
            glm::vec3 next = point(std::lerp(start, end, float(i) / steps));
            if (last != next)
                mesh.tube(glm::vec3(.19f, .21f, .22f), last, next, radius(i - 1), 3, radius(i));
            last = next;
        }
    }

    /// @brief Index towers and their unique connections during import.
    /// @details References in spans remain valid while the map owns the supports.
    struct Network {
        std::map<uint64_t, Tower> towers; ///< Supports keyed by source identifier.
        std::set<std::pair<uint64_t, uint64_t>> pairs; ///< Unordered endpoint pairs.
        std::vector<Span> spans; ///< Validated spans in source order.
    };

    /// @brief Register a support before processing its conductors.
    /// @details Reject duplicate identifiers, implausible dimensions and remote supports.
    /// @param row Fields after the source identifier.
    /// @param id Nonzero source identifier.
    /// @param network Owner of the support.
    /// @param low Minimum scene coordinates in metres.
    /// @param high Maximum scene coordinates in metres.
    void readTower(std::istream& row, uint64_t id, Network& network, glm::vec2 low, glm::vec2 high)
    {
        Tower tower;
        if (!(row >> tower.site.x >> tower.site.y >> tower.height >> tower.reach)
            || !(tower.height >= 12 && tower.height <= 400 && tower.reach >= 2 && tower.reach <= tower.height * .4f)
            || glm::distance(tower.site, glm::clamp(tower.site, low, high)) > 5000 || !network.towers.emplace(id, tower).second)
            throw std::invalid_argument("Invalid lattice tower");
    }

    /// @brief Fit the two support directions for a suspended span.
    /// @details Require enough separation for the arms and a bounded positive drop.
    /// @param from First support, updated in place.
    /// @param to Second support, updated in place.
    /// @param sag Midspan drop in metres.
    void alignSpan(Tower& from, Tower& to, float sag)
    {
        glm::vec2 delta = to.site - from.site;
        float length = glm::length(delta);
        if (!(length > from.reach + to.reach && length <= 5000 && sag > 0 && sag < length * .25f))
            throw std::invalid_argument("Invalid conductor dimensions");
        glm::vec2 direction = delta / length;
        for (Tower* support : { &from, &to })
            support->route += glm::dot(support->route, direction) < 0 ? -direction : direction;
    }

    /// @brief Read the connection between two known supports.
    /// @details Reject invalid bundles and repeated or reversed connections.
    /// @param row Remaining span fields.
    /// @param network Stable tower storage and accepted spans.
    void readSpan(std::istream& row, Network& network)
    {
        uint64_t a, b;
        int voltage, strands;
        float sag;
        if (!(row >> a >> b >> voltage >> strands >> sag) || voltage <= 0
            || strands < 1 || strands > 4 || !network.towers.contains(a) || !network.towers.contains(b) || !network.pairs.insert(std::minmax(a, b)).second)
            throw std::invalid_argument("Invalid transmission span");
        Tower& from = network.towers.at(a);
        Tower& to = network.towers.at(b);
        alignSpan(from, to, sag);
        network.spans.push_back({ from, to, strands, sag });
    }

    /// @brief Parse the ordered transmission source records.
    /// @details Reject unknown record kinds and trailing fields.
    /// @param input Source stream consumed until EOF.
    /// @param network Receives supports and spans.
    /// @param low Minimum scene coordinates in metres.
    /// @param high Maximum scene coordinates in metres.
    void readNetwork(std::istream& input, Network& network, glm::vec2 low, glm::vec2 high)
    {
        std::string line;
        while (std::getline(input, line)) {
            std::istringstream row(line);
            char kind;
            uint64_t id;
            if (!(row >> kind >> id) || !id)
                throw std::invalid_argument("Missing transmission source");
            if (kind == 'T')
                readTower(row, id, network, low, high);
            else if (kind == 'S')
                readSpan(row, network);
            else
                throw std::invalid_argument("Invalid transmission span");
            if (!(row >> std::ws).eof())
                throw std::invalid_argument("Extra transmission fields");
        }
    }

    /// @brief Emit a phase bundle and the overhead earth wire.
    /// @details Align opposite tower arms before generating strand offsets.
    /// @param mesh Receives visible conductor triangles.
    /// @param span Supports and suspension dimensions.
    /// @param bounds Visible minimum and maximum XZ in metres.
    /// @param detailed Draw individual strands at high detail.
    void conductors(MeshBuilder<>& mesh, const Span& span, glm::vec4 bounds, bool detailed)
    {
        int alignment = glm::dot(span.a.arm, span.b.arm) < 0 ? -1 : 1;
        for (int phase = -3; phase <= 3; ++phase) {
            int count = phase && detailed ? span.strands : 1;
            for (int i = 0; i < count; ++i) {
                float angle = glm::two_pi<float>() * i / count;
                float offset = count > 1 ? .25f : 0;
                glm::vec3 lift(0, offset * std::sin(angle), 0);
                glm::vec3 a = span.a.attachment(phase) + lift + span.a.arm * (offset * std::cos(angle));
                glm::vec3 b = span.b.attachment(phase * alignment) + lift + span.b.arm * (alignment * offset * std::cos(angle));
                wire(mesh, { a, b }, bounds, span.sag * (phase ? 1 : .8f), detailed);
            }
        }
    }
}

Mesh transmissionMesh(std::istream& input, glm::vec4 bounds, const SiteHeight& ground, bool detailed)
{
    glm::vec2 low(bounds), high(bounds.z, bounds.w);
    if (!ground || !glm::all(glm::lessThan(low, high)) || !std::isfinite(glm::distance(low, high)))
        throw std::invalid_argument("Invalid transmission extent");
    Network network;
    readNetwork(input, network, low, high);
    MeshBuilder<> mesh;
    auto sample = [&](glm::vec2 p) { return ground(glm::clamp(p, low, high)); };
    for (auto& [id, tower] : network.towers) {
        if (glm::length(tower.route) < .01f)
            throw std::invalid_argument("Isolated transmission support");
        tower.base = { tower.site.x, sample(tower.site), tower.site.y };
        tower.arm = glm::normalize(glm::vec3(-tower.route.y, 0, tower.route.x));
        if (glm::clamp(tower.site, low, high) == tower.site)
            lattice(mesh, tower, sample, detailed);
    }
    for (const Span& span : network.spans)
        conductors(mesh, span, bounds, detailed);
    return mesh.release();
}
}
