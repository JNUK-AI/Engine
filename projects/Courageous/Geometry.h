#pragma once
#include "Layout.h"
#include "Lettering.h"
#include <array>
#include <glm/gtc/constants.hpp>
#include <initializer_list>
#include <string_view>

namespace Courageous {
using Colour = glm::vec3;
constexpr Colour rgb(unsigned value)
{
    return Colour((value >> 16) & 255, (value >> 8) & 255, value & 255) / 255.f;
}
constexpr auto grey = rgb(0x94a1a5);
constexpr auto pale = rgb(0xd2d6cd);
constexpr auto steel = rgb(0x526470);
constexpr auto dark = rgb(0x283845);
constexpr auto black = rgb(0x151e27);
constexpr auto brass = rgb(0xe4ac53);
constexpr auto signal = rgb(0xd54a35);
constexpr auto white = rgb(0xfff5d6);
constexpr auto timber = rgb(0x9f6640);
constexpr auto teal = rgb(0x386568);

// Omit horizontal faces buried in another part of the same assembly.
enum class Caps {
    Both,
    Top,
    Bottom,
    None
};

// Batch hundreds of details into one immutable draw per assembly.
class Geometry {
public:
    void publish(Engine::Registry& registry, std::string key)
    {
        registry.addMesh(std::move(key), std::make_shared<const std::vector<Engine::Vertex>>(std::move(m_vertices)));
        m_vertices.clear();
    }

    void append(const Geometry& source, Point offset)
    {
        for (auto vertex : source.m_vertices) {
            vertex.position += offset;
            m_vertices.push_back(vertex);
        }
    }

    void triangle(Colour colour, Point a, Point b, Point c, float unlit = 0)
    {
        auto n = glm::normalize(glm::cross(b - a, c - a));
        for (auto p : { a, b, c })
            m_vertices.push_back({ p, n, colour, unlit });
    }

    void quad(Colour colour, Point a, Point b, Point c, Point d, float unlit = 0)
    {
        triangle(colour, a, b, c, unlit);
        triangle(colour, c, d, a, unlit);
    }

    void gradient(Colour base, Colour top, Point a, Point b, Point c, Point d)
    {
        patch({ a, b, c, d }, { base, base, top, top });
    }

    void patch(std::array<Point, 4> points, std::array<Colour, 4> colours)
    {
        for (auto i : { 0, 1, 2, 2, 3, 0 })
            m_vertices.push_back({ points[i], { 0, 1, 0 }, colours[i], 1 });
    }

    // Vary the sheen within a single pane, without overlapping decals.
    void pane(Point corner, Point across, float height, float offset)
    {
        Point up(0, height, 0);
        auto normal = glm::normalize(glm::cross(across, up));
        auto edge = [&](float bottom, float top, float shine) {
            auto highlight = rgb(0xeafaff);
            float opacity = .26f + shine * .18f;
            return std::array<Engine::Vertex, 2> { {
                { corner + across * bottom, normal, glm::mix(rgb(0x38677a), highlight, shine), shine, opacity },
                { corner + across * top + up, normal, glm::mix(rgb(0x6495aa), highlight, shine), shine, opacity + .08f },
            } };
        };
        auto left = edge(0, 0, 0);
        auto strip = [&](float bottom, float top, float shine) {
            auto right = edge(bottom, top, shine);
            m_vertices.insert(m_vertices.end(), { left[0], right[0], right[1], right[1], left[1], left[0] });
            left = right;
        };
        strip(offset, offset + .35f, 0);
        strip(offset + .04f, offset + .39f, .34f);
        strip(offset + .24f, offset + .59f, 0);
        strip(1, 1, 0);
    }

    void box(Colour colour, Point centre, Point size, float unlit = 0, Caps caps = Caps::Both)
    {
        for (int i = 0; i < 3; ++i) {
            Point n(0), a(0), b(0);
            n[i] = size[i] * .5f;
            a[(i + 1) % 3] = size[(i + 1) % 3] * .5f;
            b[(i + 2) % 3] = size[(i + 2) % 3] * .5f;
            auto draw = [&](Point face) {
                quad(colour, face - a - b, face + a - b, face + a + b, face - a + b, unlit);
            };
            if (i != 1 || caps == Caps::Both || caps == Caps::Top)
                draw(centre + n);
            if (i != 1 || caps == Caps::Both || caps == Caps::Bottom)
                draw(centre - n);
        }
    }

    // A marking or fitting resting on a surface that closes its underside.
    void raised(Colour colour, Point base, Point size)
    {
        box(colour, base + Point(0, size.y / 2, 0), size, 0, Caps::Top);
    }

    // Circular markings and scuttles use concentric bands on the end faces.
    // Supply the inset radii in descending order, from rim to centre.
    using Inset = std::pair<float, Colour>;
    void disc(Colour rim, Point a, Point b, float outer, int sides, std::initializer_list<Inset> insets)
    {
        tube(rim, a, b, outer, sides, outer, insets);
    }

    void tube(Colour colour, Point a, Point b, float radiusA, int sides = 8, float radiusB = -1, std::initializer_list<Inset> insets = { })
    {
        auto dir = glm::normalize(b - a);
        auto u = glm::normalize(glm::cross(dir, std::abs(dir.y) > .9f ? Point(1, 0, 0) : Point(0, 1, 0)));
        auto v = glm::cross(dir, u);
        auto last = u;
        if (radiusB < 0)
            radiusB = radiusA;
        for (int i = 1; i <= sides; ++i) {
            float theta = (i % sides) * glm::two_pi<float>() / sides;
            auto next = u * std::cos(theta) + v * std::sin(theta);
            quad(colour, a + last * radiusA, b + last * radiusB, b + next * radiusB, a + next * radiusA);
            auto cap = [&](Point centre, float outer) {
                Colour paint = colour;
                for (auto [inner, tint] : insets) {
                    quad(paint, centre + last * outer, centre + next * outer, centre + next * inner, centre + last * inner);
                    outer = inner;
                    paint = tint;
                }
                triangle(paint, centre, centre + last * outer, centre + next * outer);
            };
            cap(a, radiusA);
            cap(b, radiusB);
            last = next;
        }
    }

    void rail(Point a, Point b, Colour cap = pale)
    {
        int count = int(std::ceil(glm::distance(a, b) / 2.5f));
        for (int i = 0; i <= count; ++i) {
            auto post = glm::mix(a, b, float(i) / count);
            box(steel, post + Point(0, .51f, 0), { .06f, 1.02f, .06f });
        }
        for (float h : { .48f, 1.f })
            tube(h == 1 ? cap : steel, a + Point(0, h, 0), b + Point(0, h, 0), h == 1 ? .037f : .018f, 6);
    }

    // Retain the board dimensions and fit the proportional lettering to
    // its inner margins. Signs face aft unless a different baseline is given.
    void sign(std::string_view text, Point centre, float unit, Point right = { 1, 0, 0 })
    {
        float half = (4 * text.size() + 1) * unit * .5f;
        float height = unit * 3.5f;
        auto point = [&](float x, float y) { return centre + right * x + Point(0, y, 0); };
        auto tile = [&](Colour col, float left, float bottom, float r, float top) {
            quad(col, point(left, bottom), point(r, bottom), point(r, top), point(left, top), .8f);
        };
        constexpr float rim = .02f;
        tile(brass, -half - rim, -height - rim, half + rim, -height);
        tile(brass, -half - rim, height, half + rim, height + rim);
        tile(brass, -half - rim, -height, -half, height);
        tile(brass, half, -height, half + rim, height);
        float cap = 2.5f * unit;
        tile(dark, -half, -height, half, -cap);
        tile(dark, -half, cap, half, height);

        constexpr float gap = 15;
        std::vector<Lettering::Glyph> letters;
        letters.reserve(text.size());
        float width = 0;
        for (char c : text) {
            letters.push_back(Lettering::capital(c));
            width += letters.back().width + gap;
        }
        float scale = 2 * (half - unit) / (width - gap);
        float x = unit - half;
        float start = -half;
        for (const auto& letter : letters) {
            tile(dark, start, -cap, x, cap);
            letter.fill([&](glm::vec2 left, glm::vec2 end, float bottom, float top, bool ink) {
                float low = (bottom - 50) * cap / 50, high = (top - 50) * cap / 50;
                auto a = point(x + scale * left.x, low), b = point(x + scale * end.x, low);
                auto c = point(x + scale * end.y, high), d = point(x + scale * left.y, high);
                // At a curved extremum or pointed tip one edge can collapse.
                if (a != b)
                    triangle(ink ? white : dark, a, b, c, .8f);
                if (c != d)
                    triangle(ink ? white : dark, c, d, a, .8f);
            });
            start = x + scale * letter.width;
            x = start + scale * gap;
        }
        tile(dark, start, -cap, half, cap);
    }

private:
    std::vector<Engine::Vertex> m_vertices;
};
}
