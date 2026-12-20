#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <orion/Environment.h>
#include <orion/MeshBuilder.h>
#include <set>
#include <sstream>
#include <stdexcept>

namespace Orion {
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
        return kind == "court" || kind == "field" || kind == "rugby_field" || kind == "basketball";
    }
}
bool Facility::floor() const
{
    return kind == "platform" || kind == "concrete" || kind == "rubber" || kind == "asphalt" || kind == "turf";
}

std::vector<Facility> readEnvironment(std::istream& input, glm::vec2 extent)
{
    std::vector<Facility> result;
    /// @brief Index a support by its exported location.
    /// @details Both wire endpoints reuse the exact XZ fields in metres.
    using Key = std::pair<float, float>;
    std::map<Key, size_t> supports;
    std::set<std::pair<Key, Key>> spans;
    std::string line;
    while (std::getline(input, line)) {
        std::istringstream row(line);
        Facility f;
        auto& [kind, p, a, s, origin, source, firstArm, lastArm] = f;
        if (!(row >> kind >> p.x >> p.y >> a.x >> a.y >> s.x >> s.y >> origin >> source) || !(row >> std::ws).eof() || (origin != "mapped" && origin != "adjusted" && origin != "inferred"))
            throw std::invalid_argument("Invalid facility record");
        auto inside = [&](P v) { return v.x >= 0 && v.y >= 0 && v.x < extent.x && v.y < extent.y; };
        if (kind == "conductor") {
            const float length = glm::distance(p, a);
            if (!inside(p) || !inside(a) || !(length >= 2 && length <= 300 && s.x > 0 && s.x <= 3 && s.y == 3))
                throw std::invalid_argument("Invalid overhead span: " + source);
            const Key start { p.x, p.y }, end { a.x, a.y };
            if (!spans.emplace(std::min(start, end), std::max(start, end)).second)
                throw std::invalid_argument("Duplicate overhead span: " + source);
        } else if (kind == "pole" || kind == "pole_transformer") {
            if (!(std::abs(glm::length(a) - 1) < .0001f && s.x == 2.4f && s.y >= 6 && s.y <= 18)
                || !inside(p - P(1.2f)) || !inside(p + P(1.2f)) || !supports.emplace(Key { p.x, p.y }, result.size()).second)
                throw std::invalid_argument("Invalid pole: " + source);
        } else if (f.floor()) {
            P u = a - p, v = s - p;
            if (!inside(p) || !inside(a) || !inside(s) || std::abs(u.x * v.y - u.y * v.x) < .00001f)
                throw std::invalid_argument("Invalid surface: " + source);
        } else {
            if ((kind == "transformer" && s != P(1.6f, 1.2f)) || (kind == "substation" && s != P(2.4f, 1.6f))
                || ((kind == "service_gate" || kind == "palisade") && (s.y != .15f || s.x < .29f)))
                throw std::invalid_argument("Invalid electrical equipment: " + source);
            constexpr std::array names = { "transformer", "substation", "palisade", "service_gate", "coping", "stop", "shelter", "bench", "bin", "table", "rack", "swing", "slide", "spinner", "climber", "ramp", "rail", "box", "net", "goal", "rugby", "basket" };
            if ((!pitch(kind) && std::ranges::find(names, kind) == names.end()) || !(std::abs(glm::length(a) - 1) < .0001f && s.x > (kind == "coping" ? .009f : .1f) && s.y > .1f))
                throw std::invalid_argument("Invalid facility: " + source);
            for (float i : { -.5f, .5f })
                for (float j : { -.5f, .5f })
                    if (!inside(p + a * (s.x * i) + P(-a.y, a.x) * (s.y * j)))
                        throw std::invalid_argument("Outside map: " + source);
        }
        result.push_back(std::move(f));
    }
    if (input.bad() || !input.eof())
        throw std::invalid_argument("Unreadable environment");
    for (Facility& span : result) {
        if (span.kind != "conductor")
            continue;
        auto arm = [&](P point) {
            auto it = supports.find({ point.x, point.y });
            if (it == supports.end())
                throw std::invalid_argument("Unmatched overhead support: " + span.source);
            const Facility& pole = result[it->second];
            return V(pole.axis, pole.size.y);
        };
        span.firstArm = arm(span.centre);
        span.lastArm = arm(span.axis);
        if (glm::dot(P(span.firstArm), P(span.lastArm)) < 0)
            span.lastArm = V(-P(span.lastArm), span.lastArm.z);
    }
    return result;
}

std::vector<WalkerBarrier> Facility::barriers(const SiteHeight& ground) const
{
    std::vector<WalkerBarrier> result;
    if (floor() || pitch(kind) || kind == "coping" || kind == "conductor")
        return result;
    P front(-axis.y, axis.x);
    float w = size.x * .5f, d = size.y * .5f;
    auto add = [&](P a, P b, float radius, float height) {
        float low = std::min(ground(a), ground(b)), high = std::max(ground(a), ground(b));
        result.push_back({ a, b, low - .1f, high + height, radius });
    };
    if (kind == "pole" || kind == "pole_transformer") {
        add(centre, centre, .14f, size.y);
    } else if (kind == "palisade" || kind == "service_gate") {
        add(centre - w * axis, centre + w * axis, .075f, 2);
    } else if (kind == "transformer" || kind == "substation") {
        for (float sign : { -1.f, 1.f }) {
            const P edge = centre + sign * (d - .05f) * front;
            add(edge - (w - .05f) * axis, edge + (w - .05f) * axis, .05f, 2);
        }
        add(centre - axis * (w - d), centre + axis * (w - d), d, 2);
    } else if (kind == "goal" || kind == "rugby" || kind == "shelter" || kind == "basket") {
        for (float s : { -1.f, 1.f }) {
            P post = centre + s * (w - .08f) * axis;
            if (kind == "shelter" || kind == "goal")
                add(post - front * (d - .06f), post + front * (d - .06f), .06f, 2.3f);
            else if (kind == "rugby")
                add(post, post, .08f, 5);
        }
        if (kind == "basket")
            add(centre + .4f * front, centre + .4f * front, .08f, 3.4f);
        if (kind == "shelter" || kind == "goal") {
            P back = centre + front * (kind == "shelter" ? -d + .06f : d - .06f);
            add(back - (w - .08f) * axis, back + (w - .08f) * axis, .06f, 2.3f);
        }
    } else {
        P reach = w > d ? axis * (w - d) : front * (d - w);
        add(centre - reach, centre + reach, kind == "stop" ? .07f : std::min(w, d), kind == "bench" || kind == "bin" || kind == "net" || kind == "table" || kind == "rack" || kind == "spinner" ? 1.f : 2.4f);
    }
    return result;
}

Mesh Facility::mesh(const SiteHeight& ground) const
{
    constexpr V steel { .24, .29, .32 }, iron { .09, .16, .16 }, wood { .63, .39, .19 }, red { .84, .21, .1 }, yellow { .98, .7, .12 }, blue { .09, .4, .65 }, white { .95, .95, .88 }, stone { .64, .63, .59 };
    MeshBuilder<> m;
    if (floor())
        return m.release();
    if (kind == "conductor") {
        const float span = glm::distance(centre, axis);
        const int steps = 2 * std::max(3, int(std::ceil(span / 10)));
        const float sag = size.x;
        for (float offset : { -1.f, 0.f, 1.f }) {
            const P start = centre + offset * P(firstArm), end = axis + offset * P(lastArm);
            const V a(start.x, ground(centre) + firstArm.z, start.y);
            const V b(end.x, ground(axis) + lastArm.z, end.y);
            V last = a;
            for (int i = 1; i <= steps; ++i) {
                const float t = float(i) / steps;
                const V next = glm::mix(a, b, t) - V(0, 4 * sag * t * (1 - t), 0);
                m.tube(V(.065f, .064f, .06f), last, next, .018f, 5);
                last = next;
            }
        }
        return m.release();
    }
    const bool pole = kind == "pole" || kind == "pole_transformer";
    const bool equipment = pole || kind == "transformer" || kind == "substation";
    const float datum = equipment ? ground(centre) : 0;
    P front(-axis.y, axis.x);
    float w = size.x * .5f, d = size.y * .5f;
    auto point = [&](float x, float y, float z) {
        P q = centre + axis * x + front * z;
        return V(q.x, (equipment ? datum : ground(q)) + y, q.y);
    };
    auto bar = [&](V colour, V a, V b, float r = .035f) { m.tube(colour, a, b, r, 8); };
    auto post = [&](V colour, float x, float z, float top, float r = .045f) { bar(colour, point(x, -.06f, z), point(x, top, z), r); };
    auto slab = [&](V colour, float x, float z, float bottom, float length, float depth, float height) {
        float l = x - length / 2, r = x + length / 2, f = z + depth / 2, b = z - depth / 2;
        V a = point(l, bottom, b), u = point(l, bottom, f), v = point(r, bottom, f), e = point(r, bottom, b), h(0, height, 0);
        m.quad(colour, a + h, u + h, v + h, e + h);
        m.quad(colour, a, e, v, u);
        for (auto [i, j] : { std::pair { a, u }, std::pair { u, v }, std::pair { v, e }, std::pair { e, a } })
            m.quad(colour, i, j, j + h, i + h);
    };
    if (equipment) {
        constexpr V enamel { .18f, .29f, .24f }, timber { .32f, .22f, .14f };
        auto insulator = [&](float x, float y, float z) {
            bar(steel, point(x, y, z), point(x, y + .34f, z), .028f);
            for (float lift : { .09f, .17f, .25f })
                bar(white, point(x, y + lift, z), point(x, y + lift + .045f, z), .085f);
        };
        auto warning = [&](float y, float z) {
            slab(yellow, 0, z, y, .24f, .014f, .29f);
            bar(iron, point(.05f, y + .25f, z + .012f), point(-.045f, y + .14f, z + .012f), .013f);
            bar(iron, point(-.045f, y + .14f, z + .012f), point(.045f, y + .14f, z + .012f), .013f);
            bar(iron, point(.045f, y + .14f, z + .012f), point(-.04f, y + .035f, z + .012f), .013f);
        };
        if (pole) {
            m.tube(timber, point(0, -.18f, 0), point(0, size.y - .37f, 0), .14f, 10, .089f);
            slab(steel, 0, 0, size.y - .46f, size.x, .14f, .12f);
            for (float side : { -1.f, 1.f })
                bar(steel, point(0, size.y - 1.18f, 0), point(side * .85f, size.y - .46f, 0), .026f);
            for (float x : { -1.f, 0.f, 1.f })
                insulator(x, size.y - .34f, 0);
            warning(2.25f, .14f);
        }
        if (kind == "transformer" || kind == "pole_transformer") {
            const float base = pole ? size.y - 3.2f : .18f;
            const float z = pole ? .54f : 0;
            slab(pole ? steel : stone, 0, z, base - (pole ? .1f : .4f), 1.6f, pole ? 1.15f : 1.2f, pole ? .1f : .4f);
            slab(enamel, 0, z, base, 1.12f, .74f, .95f);
            slab(steel, 0, z, base + .95f, 1.23f, .86f, .07f);
            for (float side : { -1.f, 1.f }) {
                for (int i = -3; i <= 3; ++i)
                    slab(iron, side * .65f, z + .1f * i, base + .1f, .22f, .035f, .75f);
                if (pole)
                    bar(steel, point(0, base - .78f, 0), point(side * .6f, base - .1f, z + .3f));
            }
            for (float x : { -.38f, 0.f, .38f }) {
                insulator(x, base + 1.02f, z);
                if (pole)
                    bar(iron, point(x, base + 1.36f, z), point(x / .38f, size.y, 0), .016f);
            }
            warning(base + .32f, z + .38f);
        } else if (kind == "substation") {
            slab(stone, 0, 0, -.28f, size.x, size.y, .48f);
            slab(enamel, 0, 0, .2f, size.x - .14f, size.y - .18f, 1.64f);
            slab(iron, 0, 0, 1.84f, size.x, size.y, .1f);
            for (float side : { -1.f, 1.f }) {
                slab(steel, side * .55f, d - .06f, .28f, 1.06f, .06f, 1.48f);
                for (int i = 0; i < 6; ++i)
                    slab(iron, side * .55f, d - .02f, .42f + i * .055f, .75f, .024f, .025f);
                bar(iron, point(side * .13f, .86f, d), point(side * .13f, 1.07f, d), .018f);
            }
            warning(1.24f, d - .018f);
        }
    } else if (kind == "palisade" || kind == "service_gate") {
        const int bars = int(std::ceil(size.x / .15f));
        for (int i = 0; i < bars; ++i) {
            const float x = -w + (i + .5f) * size.x / bars;
            post(steel, x, 0, 2, i % 14 ? .023f : .054f);
        }
        for (float height : { .24f, 1.73f })
            bar(iron, point(-w, height, 0), point(w, height, 0), .042f);
        if (kind == "service_gate") {
            for (float side : { -1.f, 1.f }) {
                post(iron, side * (w - .065f), 0, 2.08f, .065f);
                bar(iron, point(side * w, .24f, 0), point(0, 1.73f, 0), .04f);
            }
            post(iron, 0, 0, 2, .046f);
        }
    } else if (pitch(kind)) {
        auto stripe = [&](P a, P b) {
            P v = glm::normalize(b - a);
            P n = P(-v.y, v.x) * .046f;
            auto on = [&](P p) { return point(p.x, .035f, p.y); };
            int count = int(std::ceil(glm::distance(a, b) * 2));
            for (int i = 0; i < count; ++i) {
                P u = glm::mix(a, b, float(i) / count), t = glm::mix(a, b, float(i + 1) / count);
                m.quad(white, on(u - n), on(u + n), on(t + n), on(t - n));
            }
        };
        w -= .06f;
        d -= .06f;
        for (float side : { -1.f, 1.f }) {
            stripe({ -w, d * side }, { w, d * side });
            stripe({ w * side, -d }, { w * side, d });
            if (kind == "court") {
                stripe({ .77f * w * side, -d }, { .77f * w * side, d });
                stripe({ -.77f * w, .55f * d * side }, { .77f * w, .55f * d * side });
            } else if (kind == "rugby_field")
                stripe({ -w, d * .6f * side }, { w, d * .6f * side });
            else {
                float r = side * d * .68f;
                stripe({ -w * .54f, r }, { w * .54f, r });
                for (float s : { -1.f, 1.f })
                    stripe({ s * w * .54f, r }, { s * w * .54f, side * d });
            }
        }
        if (kind == "court")
            stripe({ 0, -d * .55f }, { 0, d * .55f });
        else {
            stripe({ -w, 0 }, { w, 0 });
            if (kind != "rugby_field") {
                auto circle = [&](int i) {float t=glm::two_pi<float>()*i/48;return P(std::cos(t),std::sin(t))*w*.28f; };
                for (int i = 0; i < 48; ++i)
                    stripe(circle(i), circle(i + 1));
            }
        }
    } else if (kind == "bench" || kind == "table") {
        for (float s : { -1.f, 1.f }) {
            post(iron, .7f * s, 0, kind == "table" ? .76f : .45f);
            if (kind == "table") {
                bar(iron, point(.7f * s, .38f, -.78f), point(.7f * s, .38f, .78f), .055f);
                slab(wood, 0, .72f * s, .41f, 1.86f, .31f, .06f);
            } else
                post(iron, .7f * s, -.23f, .88f);
        }
        if (kind == "table")
            slab(wood, 0, 0, .72f, 1.95f, .9f, .08f);
        else
            for (int i = 0; i < 3; ++i) {
                slab(wood, 0, -.13f + .17f * i, .43f, 1.82f, .15f, .06f);
                slab(wood, 0, -.19f, .56f + .12f * i, 1.82f, .055f, .1f);
            }
    } else if (kind == "bin") {
        post(iron, 0, 0, .86f, .255f);
        bar(steel, point(0, .84f, 0), point(0, .9f, 0), .27f);
        bar(iron, point(0, .9f, 0), point(0, .91f, 0), .17f);
    } else if (kind == "rack") {
        for (float x : { -.83f, 0.f, .83f }) {
            for (float z : { -.39f, .39f })
                post(steel, x, z, .77f, .03f);
            bar(steel, point(x, .77f, -.39f), point(x, .77f, .39f), .03f);
        }
    } else if (kind == "stop") {
        post(steel, 0, 0, 2.8f);
        slab(blue, 0, 0, 2.2f, .41f, .08f, .58f);
        slab(white, 0, 0, 2.36f, .36f, .09f, .27f);
        slab(white, 0, 0, 1.12f, .29f, .12f, .54f);
        for (float s : { -1.f, 1.f }) {
            slab(blue, 0, .06f * s, 1.51f, .27f, .015f, .11f);
            slab(blue, 0, .05f * s, 2.44f, .27f, .014f, .12f);
            for (float x : { -.09f, .09f })
                bar(iron, point(x, 2.44f, .05f * s), point(x, 2.44f, .07f * s), .036f);
        }
    } else if (kind == "shelter") {
        float postX = w - .08f, postZ = d - .065f;
        for (float x : { -postX, postX })
            for (float z : { -postZ, postZ })
                post(iron, x, z, 2.35f);
        slab(iron, 0, 0, 2.31f, size.x, size.y, .13f);
        for (float h : { .24f, 1.11f, 2.19f }) {
            slab(steel, 0, .075f - d, h, size.x - .15f, .06f, .07f);
            for (float s : { -1.f, 1.f })
                slab(steel, postX * s, 0, h, .06f, 2 * postZ, .07f);
        }
    } else if (kind == "swing") {
        for (float s : { -1.f, 1.f }) {
            for (float z : { -1.f, 1.f })
                bar(blue, point(s * 1.64f, -.05f, z), point(s * 1.48f, 2.53f, 0), .067f);
            slab(red, s * .69f, 0, .46f, .56f, .36f, .08f);
            for (float x : { -.245f, .245f })
                bar(steel, point(s * .69f + x, .5f, 0), point(s * .69f + x, 2.53f, 0), .016f);
        }
        bar(yellow, point(-1.65f, 2.53f, 0), point(1.65f, 2.53f, 0), .07f);
    } else if (kind == "slide") {
        for (float s : { -1.f, 1.f }) {
            post(blue, s * .48f, -1.34f, 2.18f);
            post(blue, s * .48f, -.65f, 2.18f);
            bar(yellow, point(s * .48f, 2.17f, -1.34f), point(s * .48f, 2.17f, -.65f));
            bar(red, point(s * .45f, 1.59f, -.65f), point(s * .45f, .24f, 1.67f), .09f);
        }
        for (int i = 1; i <= 5; ++i)
            bar(yellow, point(-.48f, i * .26f, -1.34f), point(.48f, i * .26f, -1.34f));
        slab(red, 0, -1, 1.4f, 1, .76f, .1f);
        V a = point(-.45f, 1.5f, -.65f), b = point(-.45f, .15f, 1.67f), c = point(.45f, .15f, 1.67f), e = point(.45f, 1.5f, -.65f);
        m.quad(yellow, a, b, c, e);
        m.quad(red, e, c, b, a);
    } else if (kind == "climber") {
        for (float s : { -.86f, .86f }) {
            for (float z : { -.86f, .86f })
                post(red, s, z, 1.98f);
            for (int i = 1; i < 7; ++i) {
                bar(blue, point(s, .32f * i, -.86f), point(s, .32f * i, .86f));
                bar(yellow, point(-.86f, .32f * i, s), point(.86f, .32f * i, s));
            }
        }
    } else if (kind == "spinner") {
        post(steel, 0, 0, .21f, .14f);
        bar(red, point(0, .19f, 0), point(0, .27f, 0), .93f);
        for (float s : { -.55f, .55f }) {
            for (float z : { -.42f, .42f })
                bar(yellow, point(s, .25f, z), point(s, .91f, z));
            bar(yellow, point(s, .91f, -.42f), point(s, .91f, .42f));
        }
    } else if (kind == "coping") {
        bar(steel, point(-w, .033f, 0), point(w, .033f, 0), .046f);
    } else if (kind == "rail") {
        for (float x : { -1.28f, 1.28f })
            post(steel, x, 0, .56f);
        bar(steel, point(-1.46f, .56f, 0), point(1.46f, .56f, 0), .05f);
    } else if (kind == "ramp" || kind == "box") {
        auto profile = [&](int i) {
            float t = float(i) / 10;
            return P((t - .5f) * size.y, kind == "ramp" ? 1.35f * (1 - std::sqrt(1 - t * t)) + .03f : std::min({ .55f, t * 2, 2 - t * 2 }) + .03f);
        };
        for (int i = 0; i < 10; ++i) {
            P u = profile(i), v = profile(i + 1);
            auto a = [&](float x) { return point(x, u.y, u.x); };
            auto b = [&](float x) { return point(x, v.y, v.x); };
            m.quad(stone, a(-w), b(-w), b(w), a(w));
            for (float x : { -w, w }) {
                V l = point(x, -.06f, u.x), r = point(x, -.06f, v.x);
                if (x > 0)
                    m.quad(steel, l, a(x), b(x), r);
                else
                    m.quad(steel, r, b(x), a(x), l);
            }
            if (i == 9) {
                m.quad(steel, b(-w), point(-w, -.06f, d), point(w, -.06f, d), b(w));
                bar(iron, b(-w), b(w), .035f);
            }
        }
    } else if (kind == "basket") {
        post(steel, 0, .4f, 3.5f, .075f);
        slab(white, 0, .28f, 2.89f, 1.76f, .13f, 1.02f);
        auto rim = [&](int i) {float a=glm::two_pi<float>()*i/16;return point(.22f*std::cos(a),3.05f,-.02f+.22f*std::sin(a)); };
        for (int i = 0; i < 16; ++i)
            bar(red, rim(i), rim(i + 1), .02f);
    } else {
        float h = kind == "net" ? 1.f : kind == "rugby" ? 5.f
                                                        : 2.35f;
        float z = kind == "goal" ? -d + .06f : 0;
        for (float x : { -w + .08f, w - .08f }) {
            post(white, x, z, h, .055f);
            if (kind == "goal") {
                bar(steel, point(x, 0, d - .06f), point(x, h, z));
                bar(steel, point(x, 0, d - .06f), point(x, 0, z));
            }
        }
        bar(white, point(-w + .08f, kind == "rugby" ? 3 : h, z), point(w - .08f, kind == "rugby" ? 3 : h, z), .05f);
        if (kind == "net") {
            for (int i = 1; i <= 6; ++i)
                bar(iron, point(-w + .08f, .14f * i, 0), point(w - .08f, .14f * i, 0), .012f);
            for (float x = -w + .25f; x < w - .1f; x += .23f)
                bar(iron, point(x, .06f, 0), point(x, h, 0), .009f);
        }
    }
    return m.release();
}
}
