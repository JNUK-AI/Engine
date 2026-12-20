#include <algorithm>
#include <array>
#include <cmath>
#include <orion/Environment.h>
#include <orion/MeshBuilder.h>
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
    std::string line;
    while (std::getline(input, line)) {
        std::istringstream row(line);
        Facility f;
        auto& [kind, p, a, s, origin, source] = f;
        if (!(row >> kind >> p.x >> p.y >> a.x >> a.y >> s.x >> s.y >> origin >> source) || !(row >> std::ws).eof() || (origin != "mapped" && origin != "adjusted" && origin != "inferred"))
            throw std::invalid_argument("Invalid facility record");
        auto inside = [&](P v) { return v.x >= 0 && v.y >= 0 && v.x < extent.x && v.y < extent.y; };
        if (f.floor()) {
            P u = a - p, v = s - p;
            if (!inside(p) || !inside(a) || !inside(s) || std::abs(u.x * v.y - u.y * v.x) < .00001f)
                throw std::invalid_argument("Invalid surface: " + source);
        } else {
            constexpr std::array names = { "coping", "stop", "shelter", "bench", "bin", "table", "rack", "swing", "slide", "spinner", "climber", "ramp", "rail", "box", "net", "goal", "rugby", "basket" };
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
    return result;
}

std::vector<WalkerBarrier> Facility::barriers(const SiteHeight& ground) const
{
    std::vector<WalkerBarrier> result;
    if (floor() || pitch(kind) || kind == "coping")
        return result;
    P front(-axis.y, axis.x);
    float w = size.x * .5f, d = size.y * .5f;
    auto add = [&](P a, P b, float radius, float height) {
        float low = std::min(ground(a), ground(b)), high = std::max(ground(a), ground(b));
        result.push_back({ a, b, low - .1f, high + height, radius });
    };
    if (kind == "goal" || kind == "rugby" || kind == "shelter" || kind == "basket") {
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
    P front(-axis.y, axis.x);
    float w = size.x * .5f, d = size.y * .5f;
    auto point = [&](float x, float y, float z) {
        P q = centre + axis * x + front * z;
        return V(q.x, ground(q) + y, q.y);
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
    if (pitch(kind)) {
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
