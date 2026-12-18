#pragma once
#include <algorithm>
#include <cmath>
#include <glm/vec2.hpp>
#include <initializer_list>
#include <span>
#include <vector>

namespace Courageous::Lettering {
/// @brief Describe a point on a sign outline.
/// @details The first knot anchors the path. Later knots encode straight or quadratic segments in a 100-unit
/// cap height.
struct Knot {
    float x; ///< Horizontal position or control coordinate.
    float y; ///< Vertical position or control coordinate.
    float endX = -1; ///< Curve endpoint X, negative for a straight segment.
    float endY = 0; ///< Curve endpoint Y.
};

/// @brief Represent a nonhorizontal contour segment.
/// @details Endpoints are ordered by height for the even-odd fill sweep.
struct Edge {
    glm::vec2 low; ///< Lower intersection endpoint.
    glm::vec2 high; ///< Upper intersection endpoint.

    /// @brief Intersect the edge with a horizontal line.
    /// @details Linearly interpolates between the lower and upper endpoints.
    /// @param y Height in glyph units within the edge span.
    /// @return Horizontal coordinate in glyph units.
    float at(float y) const
    {
        return std::lerp(low.x, high.x, (y - low.y) / (high.y - low.y));
    }
};

/// @brief Store the outline and advance width of a painted capital.
/// @details Curves become line segments so each horizontal strip can be tiled exactly once.
class Glyph {
public:
    /// @brief Prepare a glyph for scan conversion.
    /// @details Closes each supplied contour and orders the heights at which the sweep changes.
    /// @param extent Width in glyph units.
    /// @param outside Outer silhouette, empty for a space.
    /// @param inside Optional first interior contour.
    /// @param second Optional second interior contour.
    Glyph(float extent, std::initializer_list<Knot> outside = { }, std::initializer_list<Knot> inside = { }, std::initializer_list<Knot> second = { })
        : width(extent)
    {
        for (std::initializer_list<Lettering::Knot> path : { outside, inside, second }) {
            if (path.size())
                contour(path);
        }
        std::ranges::sort(m_levels);
    }

    /// @brief Tile the glyph and its background.
    /// @details An even-odd sweep alternates ink and background at each crossing, preserving the holes in
    /// letters such as B.
    /// @tparam Paint Callable that emits a trapezoid.
    /// @param paint Receives left and right pairs of bottom and top X coordinates, lower and upper heights
    ///     and an ink flag.
    template <typename Paint>
    void fill(Paint paint) const
    {
        std::vector<glm::vec2> cuts;
        float bottom = 0;
        for (float top : m_levels) {
            if (top == bottom)
                continue;
            cuts.clear();
            for (const Lettering::Edge& edge : m_edges) {
                if (edge.low.y <= bottom && edge.high.y >= top)
                    cuts.emplace_back(edge.at(bottom), edge.at(top));
            }
            std::ranges::sort(cuts, { }, [](glm::vec2 cut) { return cut.x + cut.y; });
            glm::vec2 left(0);
            bool ink = false;
            for (glm::vec2 right : cuts) {
                paint(left, right, bottom, top, ink);
                left = right;
                ink = !ink;
            }
            paint(left, glm::vec2(width), bottom, top, false);
            bottom = top;
        }
    }

    const float width; ///< Horizontal advance in glyph units.

private:
    /// @brief Flatten and close an outline.
    /// @details Subdivides each quadratic into eight chords and records nonhorizontal edges for the sweep.
    /// @param path Nonempty path beginning with the starting point.
    void contour(std::initializer_list<Knot> path)
    {
        glm::vec2 start(path.begin()->x, path.begin()->y);
        glm::vec2 pen = start;
        auto line = [&](glm::vec2 point) {
            if (pen.y != point.y) {
                m_edges.push_back(pen.y < point.y ? Edge { pen, point } : Edge { point, pen });
                m_levels.push_back(point.y);
            }
            pen = point;
        };
        for (Lettering::Knot knot : std::span(path).subspan(1)) {
            glm::vec2 point(knot.x, knot.y);
            if (knot.endX < 0) {
                line(point);
                continue;
            }
            glm::vec2 from = pen;
            glm::vec2 to(knot.endX, knot.endY);
            for (int i = 1; i <= 8; ++i) {
                float t = i / 8.f;
                line((1 - t) * (1 - t) * from + 2 * t * (1 - t) * point + t * t * to);
            }
        }
        line(start);
    }

    std::vector<Edge> m_edges; ///< Nonhorizontal edges used for intersections.
    std::vector<float> m_levels { 100 }; ///< Strip boundaries including the cap height.
};

/// @brief Construct a condensed shipboard character.
/// @details The outlines use a cap height of 100 units. Unsupported characters reserve a blank advance.
/// @param letter Capital letter or direction symbol.
/// @return Glyph ready to tile with a paint callback.
inline Glyph capital(char letter)
{
    switch (letter) {
    case 'A':
        return { 78, { { 0, 0 }, { 29, 100 }, { 49, 100 }, { 78, 0 }, { 59, 0 }, { 53, 23 }, { 25, 23 }, { 19, 0 } },
            { { 29, 39 }, { 39, 79 }, { 49, 39 } } };
    case 'B':
        return { 67, { { 0, 0 }, { 0, 100 }, { 34, 100 }, { 64, 100, 64, 74 }, { 64, 59, 52, 53 }, { 67, 48, 67, 29 }, { 67, 0, 35, 0 } },
            { { 18, 58 }, { 32, 58 }, { 46, 58, 46, 72 }, { 46, 85, 32, 85 }, { 18, 85 } },
            { { 18, 15 }, { 33, 15 }, { 49, 15, 49, 29 }, { 49, 44, 33, 44 }, { 18, 44 } } };
    case 'C':
        return { 69, { { 69, 71 }, { 65, 100, 36, 100 }, { 0, 100, 0, 50 }, { 0, 0, 36, 0 }, { 65, 0, 69, 30 }, { 51, 33 }, { 49, 16, 36, 16 }, { 19, 16, 19, 50 }, { 19, 84, 36, 84 }, { 49, 84, 51, 68 } } };
    case 'D':
        return { 69, { { 0, 0 }, { 0, 100 }, { 30, 100 }, { 69, 100, 69, 50 }, { 69, 0, 30, 0 } },
            { { 18, 16 }, { 29, 16 }, { 50, 16, 50, 50 }, { 50, 84, 29, 84 }, { 18, 84 } } };
    case 'E':
        return { 59, { { 0, 0 }, { 0, 100 }, { 59, 100 }, { 59, 84 }, { 18, 84 }, { 18, 59 }, { 53, 59 }, { 53, 43 }, { 18, 43 }, { 18, 16 }, { 59, 16 }, { 59, 0 } } };
    case 'F':
        return { 57, { { 0, 0 }, { 0, 100 }, { 57, 100 }, { 57, 84 }, { 18, 84 }, { 18, 57 }, { 52, 57 }, { 52, 41 }, { 18, 41 }, { 18, 0 } } };
    case 'G':
        return { 71, { { 70, 73 }, { 65, 100, 37, 100 }, { 0, 100, 0, 50 }, { 0, 0, 38, 0 }, { 57, 0, 71, 12 }, { 71, 55 }, { 37, 55 }, { 37, 40 }, { 54, 40 }, { 54, 21 }, { 48, 16, 38, 16 }, { 19, 16, 19, 50 }, { 19, 84, 37, 84 }, { 49, 84, 52, 69 } } };
    case 'H':
        return { 68, { { 0, 0 }, { 0, 100 }, { 18, 100 }, { 18, 60 }, { 50, 60 }, { 50, 100 }, { 68, 100 }, { 68, 0 }, { 50, 0 }, { 50, 43 }, { 18, 43 }, { 18, 0 } } };
    case 'I':
        return { 18, { { 0, 0 }, { 0, 100 }, { 18, 100 }, { 18, 0 } } };
    case 'J':
        return { 57, { { 0, 27 }, { 2, 0, 28, 0 }, { 57, 0, 57, 32 }, { 57, 100 }, { 39, 100 }, { 39, 31 }, { 39, 16, 28, 16 }, { 18, 16, 17, 30 } } };
    case 'K':
        return { 72, { { 0, 0 }, { 0, 100 }, { 18, 100 }, { 18, 55 }, { 49, 100 }, { 70, 100 }, { 40, 58 }, { 72, 0 }, { 51, 0 }, { 28, 43 }, { 18, 30 }, { 18, 0 } } };
    case 'L':
        return { 56, { { 0, 0 }, { 0, 100 }, { 18, 100 }, { 18, 16 }, { 56, 16 }, { 56, 0 } } };
    case 'M':
        return { 86, { { 0, 0 }, { 0, 100 }, { 22, 100 }, { 43, 39 }, { 64, 100 }, { 86, 100 }, { 86, 0 }, { 69, 0 }, { 69, 69 }, { 50, 15 }, { 36, 15 }, { 17, 69 }, { 17, 0 } } };
    case 'N':
        return { 69, { { 0, 0 }, { 0, 100 }, { 18, 100 }, { 52, 34 }, { 52, 100 }, { 69, 100 }, { 69, 0 }, { 51, 0 }, { 17, 66 }, { 17, 0 } } };
    case 'O':
        return { 74, { { 37, 0 }, { 0, 0, 0, 50 }, { 0, 100, 37, 100 }, { 74, 100, 74, 50 }, { 74, 0, 37, 0 } },
            { { 37, 16 }, { 19, 16, 19, 50 }, { 19, 84, 37, 84 }, { 55, 84, 55, 50 }, { 55, 16, 37, 16 } } };
    case 'P':
        return { 65, { { 0, 0 }, { 0, 100 }, { 33, 100 }, { 65, 100, 65, 68 }, { 65, 36, 33, 36 }, { 18, 36 }, { 18, 0 } },
            { { 18, 52 }, { 32, 52 }, { 47, 52, 47, 68 }, { 47, 84, 32, 84 }, { 18, 84 } } };
    case 'Q':
        return { 79, { { 37, 0 }, { 0, 0, 0, 50 }, { 0, 100, 37, 100 }, { 74, 100, 74, 50 }, { 74, 26, 65, 14 }, { 79, 0 }, { 59, 0 }, { 54, 4 }, { 47, 0, 37, 0 } },
            { { 37, 16 }, { 19, 16, 19, 50 }, { 19, 84, 37, 84 }, { 55, 84, 55, 50 }, { 55, 36, 52, 29 }, { 44, 37 }, { 35, 27 }, { 44, 17 }, { 41, 16, 37, 16 } } };
    case 'R':
        return { 69, { { 0, 0 }, { 0, 100 }, { 34, 100 }, { 65, 100, 65, 69 }, { 65, 48, 48, 42 }, { 69, 0 }, { 48, 0 }, { 30, 39 }, { 18, 39 }, { 18, 0 } },
            { { 18, 54 }, { 32, 54 }, { 47, 54, 47, 69 }, { 47, 84, 32, 84 }, { 18, 84 } } };
    case 'S':
        return { 66, { { 65, 75 }, { 61, 100, 33, 100 }, { 2, 100, 2, 72 }, { 2, 52, 27, 43 }, { 48, 36, 48, 28 }, { 48, 15, 33, 15 }, { 19, 15, 17, 31 }, { 0, 27 }, { 4, 0, 33, 0 }, { 66, 0, 66, 30 }, { 66, 50, 40, 59 }, { 20, 66, 20, 74 }, { 20, 85, 33, 85 }, { 45, 85, 48, 71 } } };
    case 'T':
        return { 66, { { 0, 84 }, { 0, 100 }, { 66, 100 }, { 66, 84 }, { 42, 84 }, { 42, 0 }, { 24, 0 }, { 24, 84 } } };
    case 'U':
        return { 68, { { 0, 100 }, { 18, 100 }, { 18, 35 }, { 18, 16, 34, 16 }, { 50, 16, 50, 35 }, { 50, 100 }, { 68, 100 }, { 68, 35 }, { 68, 0, 34, 0 }, { 0, 0, 0, 35 } } };
    case 'V':
        return { 74, { { 0, 100 }, { 20, 100 }, { 37, 26 }, { 54, 100 }, { 74, 100 }, { 47, 0 }, { 27, 0 } } };
    case 'W':
        return { 100, { { 0, 100 }, { 19, 100 }, { 30, 31 }, { 42, 100 }, { 58, 100 }, { 70, 31 }, { 81, 100 }, { 100, 100 }, { 80, 0 }, { 61, 0 }, { 50, 63 }, { 39, 0 }, { 20, 0 } } };
    case 'X':
        return { 72, { { 0, 0 }, { 26, 51 }, { 1, 100 }, { 22, 100 }, { 36, 68 }, { 51, 100 }, { 71, 100 }, { 46, 51 }, { 72, 0 }, { 51, 0 }, { 36, 34 }, { 20, 0 } } };
    case 'Y':
        return { 74, { { 0, 100 }, { 20, 100 }, { 37, 60 }, { 54, 100 }, { 74, 100 }, { 46, 42 }, { 46, 0 }, { 28, 0 }, { 28, 42 } } };
    case 'Z':
        return { 65, { { 0, 0 }, { 0, 15 }, { 43, 84 }, { 2, 84 }, { 2, 100 }, { 65, 100 }, { 65, 85 }, { 22, 16 }, { 65, 16 }, { 65, 0 } } };
    case '<':
        return { 75, { { 0, 50 }, { 39, 90 }, { 51, 78 }, { 31, 58 }, { 75, 58 }, { 75, 42 }, { 31, 42 }, { 51, 22 }, { 39, 10 } } };
    case '>':
        return { 75, { { 75, 50 }, { 36, 90 }, { 24, 78 }, { 44, 58 }, { 0, 58 }, { 0, 42 }, { 44, 42 }, { 24, 22 }, { 36, 10 } } };
    default:
        return { 28 };
    }
}
}
