#include "Geometry.h"
#include <array>
#include <cmath>
#include <glm/gtc/constants.hpp>
#include <initializer_list>
#include <orion/Lettering.h>

namespace Courageous {
const Paint enamel { rgb(0xeae5dc), Finish::Enamel };
const Paint brass { rgb(0xe4ac53), Finish::Brass };
const Paint timber { rgb(0x9f6640), Finish::Timber };

Paint::Paint(Colour colour, Finish material)
    : tint(colour)
    , finish(material)
{
}

Orion::Vertex Paint::vertex(glm::vec3 position, glm::vec3 normal, glm::vec3 projection, float unlit) const
{
    return { position, normal, tint, unlit, 1, coordinates(finish, position, projection),
        unlit > 0 ? 0u : unsigned(finish) };
}

void Geometry::publish(Orion::Registry& registry, std::string key)
{
    registry.addMesh(std::move(key), release(), detail::library());
}

void Geometry::publishExterior(Orion::Registry& registry, std::string key)
{
    for (Orion::Vertex& vertex : m_vertices) {
        if (vertex.detail == unsigned(Finish::Paint)) {
            vertex.detail = unsigned(Finish::OutsidePaint);
        } else if (vertex.detail == unsigned(Finish::Plate)) {
            vertex.detail = unsigned(Finish::OutsidePlate);
        } else if (vertex.detail == unsigned(Finish::Deck)) {
            vertex.detail = unsigned(Finish::FlightBoards);
        } else {
            // Other finishes keep their existing detail layer.
        }
    }
    publish(registry, std::move(key));
}

void Geometry::pane(Point corner, Point across, float height, float offset)
{
    Point up(0, height, 0);
    Point normal = glm::normalize(glm::cross(across, up));
    auto edge    = [&](float bottom, float top, float shine) {
        Colour highlight = rgb(0xeafaff);
        float opacity    = .26f + shine * .18f;
        return std::array<Orion::Vertex, 2> { {
            { corner + across * bottom, normal, glm::mix(rgb(0x38677a), highlight, shine), shine, opacity },
            { corner + across * top + up, normal, glm::mix(rgb(0x6495aa), highlight, shine), shine, opacity + .08f },
        } };
    };
    std::array<Orion::Vertex, 2> left = edge(0, 0, 0);
    auto strip                        = [&](float bottom, float top, float shine) {
        std::array<Orion::Vertex, 2> right = edge(bottom, top, shine);
        m_vertices.insert(m_vertices.end(), { left[0], right[0], right[1], right[1], left[1], left[0] });
        left = right;
    };
    strip(offset, offset + .35f, 0);
    strip(offset + .04f, offset + .39f, .34f);
    strip(offset + .24f, offset + .59f, 0);
    strip(1, 1, 0);
}

void Geometry::ceilingLamp(Point mount, float width, float depth)
{
    Point centre = mount - Point(0, .05f, 0);
    Point across(width / 2, 0, 0), along(0, 0, depth / 2);
    box(steel, centre, { width, .1f, depth }, 0, Caps::None);
    quad(steel, centre - across - along, centre + across - along, centre + across + along, centre - across + along);
    box(white, mount - Point(0, .13f, 0), { width, .06f, depth }, 1, Caps::Bottom);
}

void Geometry::rail(Point a, Point b, Paint cap)
{
    int count = int(std::ceil(glm::distance(a, b) / 2.5f));
    for (int i = 0; i <= count; ++i) {
        Point post = glm::mix(a, b, float(i) / count);
        box(steel, post + Point(0, .51f, 0), { .06f, 1.02f, .06f });
    }
    for (float h : { .48f, 1.f })
        tube(orion::exactEqual(h, 1) ? cap : steel, a + Point(0, h, 0), b + Point(0, h, 0),
            orion::exactEqual(h, 1) ? handrailRadius : .018f, 6);
}

void Geometry::sign(std::string_view text, Point centre, float unit, Point right)
{
    float half   = (4 * text.size() + 1) * unit * .5f;
    float height = unit * 3.5f;
    auto point   = [&](float x, float y) { return centre + right * x + Point(0, y, 0); };
    auto tile    = [&](Paint col, float left, float bottom, float r, float top) {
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
    std::vector<Orion::Lettering::Glyph> letters;
    letters.reserve(text.size());
    float width = 0;
    for (char c : text) {
        letters.push_back(Orion::Lettering::capital(c));
        width += letters.back().width + gap;
    }
    float scale = 2 * (half - unit) / (width - gap);
    float x     = unit - half;
    float start = -half;
    for (const Orion::Lettering::Glyph& letter : letters) {
        tile(dark, start, -cap, x, cap);
        letter.fill([&](glm::vec2 left, glm::vec2 end, float bottom, float top, bool ink) {
            float low  = (bottom - 50) * cap / 50;
            float high = (top - 50) * cap / 50;
            Point a    = point(x + scale * left.x, low);
            Point b    = point(x + scale * end.x, low);
            Point c    = point(x + scale * end.y, high);
            Point d    = point(x + scale * left.y, high);
            // At a curved extremum or pointed tip one edge can collapse.
            if (a != b)
                triangle(ink ? white : dark, a, b, c, .8f);
            if (c != d)
                triangle(ink ? white : dark, c, d, a, .8f);
        });
        start = x + scale * letter.width;
        x     = start + scale * gap;
    }
    tile(dark, start, -cap, half, cap);
}
}
