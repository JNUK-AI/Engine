#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <glm/vec2.hpp>
#include <initializer_list>
#include <orion/Namespace.h>
#include <span>
#include <string_view>
#include <vector>

namespace orion::lettering {
/// @brief Describe a point on a sign outline.
/// @details The first point anchors the path. Later control points encode straight or quadratic segments in a 100-unit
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
    float at(float y) const;
};

/// @brief Store the outline and advance width of a painted capital.
/// @details Curves become line segments so the renderer tiles each horizontal strip once.
class Glyph {
public:
    /// @brief Prepare a glyph for scan conversion.
    /// @details Closes each supplied contour and orders the sweep heights. Throws invalid_argument for invalid widths
    /// or nonfinite coordinates.
    /// @param extent Width in glyph units.
    /// @param outside Outer silhouette, empty for a space.
    /// @param inside Optional first interior contour.
    /// @param second Optional second interior contour.
    Glyph(float extent, std::initializer_list<Knot> outside = { }, std::initializer_list<Knot> inside = { },
        std::initializer_list<Knot> second = { });

    /// @brief Tile the glyph and its background.
    /// @details An even-odd sweep alternates ink and background at each crossing, preserving the holes in
    /// letters such as B.
    /// @tparam Paint Callable that emits a trapezoid.
    /// @param paint Receives left and right pairs of bottom and top X coordinates, lower and upper heights
    ///     and an ink flag.
    template <typename Paint> void fill(Paint paint) const
    {
        std::vector<glm::vec2> cuts;
        float bottom = 0;
        for (float top : m_levels) {
            if ((top <= bottom) && (bottom <= top))
                continue;
            cuts.clear();
            for (const lettering::Edge& edge : m_edges) {
                if ((edge.low.y <= bottom) && (edge.high.y >= top))
                    cuts.emplace_back(edge.at(bottom), edge.at(top));
            }
            std::ranges::sort(cuts, { }, [](glm::vec2 cut) { return cut.x + cut.y; });
            glm::vec2 left(0);
            bool ink = false;
            for (glm::vec2 right : cuts) {
                paint(left, right, bottom, top, ink);
                left = right;
                ink  = !ink;
            }
            paint(left, glm::vec2(width), bottom, top, false);
            bottom = top;
        }
    }

    const float width; ///< Horizontal advance in glyph units.

private:
    /// @brief Flatten and close an outline.
    /// @details Subdivides each quadratic into eight chords and records nonhorizontal edges for the sweep.
    /// @param path Outline beginning at its first knot. Empty contours are ignored.
    void contour(std::initializer_list<Knot> path);

    std::vector<Edge> m_edges; ///< Nonhorizontal edges used for intersections.
    std::vector<float> m_levels { 100 }; ///< Strip boundaries including the cap height.
};

/// @brief Construct a condensed character.
/// @details The outlines use a cap height of 100 units. Unsupported characters reserve a blank advance.
/// @param letter Capital letter, decimal digit or direction symbol.
/// @return Glyph ready to tile with a paint callback.
Glyph capital(char letter);

/// @brief Fit centred vector ink to a rectangular panel.
/// @details Uniformly scales ASCII capitals and folds lowercase to uppercase.
/// Unsupported characters keep a blank advance. Throws invalid_argument for
/// nonpositive or nonfinite dimensions. The origin is the panel centre.
/// @param text Single line of lettering.
/// @param width Available horizontal metres.
/// @param height Maximum capital height in metres.
/// @return Counterclockwise ink triangles in right/up metres, empty without ink.
std::vector<std::array<glm::vec2, 3>> fitLine(std::string_view text, float width, float height);
}
