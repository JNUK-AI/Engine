#include <algorithm>
#include <cmath>
#include <orion/Lettering.h>
#include <stdexcept>

namespace orion::lettering {
float Edge::at(float y) const
{
    return std::lerp(low.x, high.x, (y - low.y) / (high.y - low.y));
}

Glyph::Glyph(float extent, std::initializer_list<Knot> outside, std::initializer_list<Knot> inside,
    std::initializer_list<Knot> second)
    : width(extent)
{
    if (!((extent > 0) && std::isfinite(extent)))
        throw std::invalid_argument("Expected a positive glyph width");
    contour(outside);
    contour(inside);
    contour(second);
    std::ranges::sort(m_levels);
}

/// @brief Reject non-finite contour control points.
/// @details When any control or endpoint coordinate is infinite or NaN, throws std::invalid_argument.
/// @param path Input knot sequence.
static void validateKnots(std::initializer_list<Knot> path)
{
    for (Knot knot : path) {
        if (!std::isfinite(knot.x) || !std::isfinite(knot.y) || !std::isfinite(knot.endX) || !std::isfinite(knot.endY))
            throw std::invalid_argument("Nonfinite outline coordinate");
    }
}

void Glyph::contour(std::initializer_list<Knot> path)
{
    if (!static_cast<bool>(path.size()))
        return;
    validateKnots(path);
    glm::vec2 start(path.begin()->x, path.begin()->y);
    glm::vec2 pen = start;
    auto line     = [&](glm::vec2 point) {
        if (!((pen.y <= point.y) && (point.y <= pen.y))) {
            m_edges.push_back(pen.y < point.y ? Edge { pen, point } : Edge { point, pen });
            m_levels.push_back(point.y);
        }
        pen = point;
    };
    for (lettering::Knot knot : std::span(path).subspan(1)) {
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

/// @brief Construct a decimal digit.
/// @details Use the same hundred-unit cap height as the punctuation outlines.
/// @param letter Requested character.
/// @return Glyph contours and advance width.
static Glyph digitGlyph(char letter)
{
    switch (letter) {
    case '0':
        return capital('O');
    case '1':
        return { 48, { { 2, 76 }, { 27, 100 }, { 42, 100 }, { 42, 0 }, { 23, 0 }, { 23, 74 }, { 2, 58 } } };
    case '2':
        return { 68,
            { { 1, 0 }, { 1, 14 }, { 47, 56, 47, 71 }, { 47, 84, 34, 84 }, { 20, 84, 18, 68 }, { 1, 71 },
                { 3, 100, 35, 100 }, { 66, 100, 66, 72 }, { 66, 52, 27, 17 }, { 67, 17 }, { 67, 0 } } };
    case '3':
        return { 68,
            { { 0, 26 }, { 17, 30 }, { 20, 16, 34, 16 }, { 49, 16, 49, 32 }, { 49, 45, 25, 45 }, { 25, 60 },
                { 46, 60, 46, 73 }, { 46, 84, 34, 84 }, { 22, 84, 18, 71 }, { 1, 75 }, { 6, 100, 34, 100 },
                { 65, 100, 65, 74 }, { 65, 60, 52, 53 }, { 68, 47, 68, 31 }, { 68, 0, 34, 0 }, { 5, 0, 0, 26 } } };
    case '4':
        return { 74,
            { { 0, 23 }, { 0, 39 }, { 40, 100 }, { 60, 100 }, { 60, 40 }, { 73, 40 }, { 73, 23 }, { 60, 23 }, { 60, 0 },
                { 42, 0 }, { 42, 23 } },
            { { 19, 40 }, { 42, 76 }, { 42, 40 } } };
    case '5':
        return { 68,
            { { 1, 26 }, { 18, 29 }, { 21, 16, 34, 16 }, { 49, 16, 49, 34 }, { 49, 52, 34, 52 }, { 25, 52, 18, 44 },
                { 3, 46 }, { 9, 100 }, { 63, 100 }, { 63, 83 }, { 24, 83 }, { 22, 65 }, { 29, 68, 37, 68 },
                { 68, 68, 68, 34 }, { 68, 0, 34, 0 }, { 5, 0, 1, 26 } } };
    case '6':
        return { 70,
            { { 68, 76 }, { 51, 73 }, { 48, 84, 36, 84 }, { 20, 84, 18, 58 }, { 26, 67, 40, 67 }, { 69, 67, 69, 34 },
                { 69, 0, 35, 0 }, { 0, 0, 0, 48 }, { 0, 100, 36, 100 }, { 63, 100, 68, 76 } },
            { { 19, 34 }, { 19, 51, 35, 51 }, { 51, 51, 51, 34 }, { 51, 16, 35, 16 }, { 19, 16, 19, 34 } } };
    case '7':
        return { 68,
            { { 0, 100 }, { 68, 100 }, { 68, 84 }, { 34, 38, 34, 0 }, { 14, 0 }, { 15, 40, 46, 83 }, { 0, 83 } } };
    case '8':
        return { 70,
            { { 0, 29 }, { 0, 46, 14, 53 }, { 3, 60, 3, 74 }, { 3, 100, 35, 100 }, { 67, 100, 67, 74 },
                { 67, 60, 56, 53 }, { 70, 46, 70, 29 }, { 70, 0, 35, 0 }, { 0, 0, 0, 29 } },
            { { 18, 30 }, { 18, 45, 35, 45 }, { 52, 45, 52, 30 }, { 52, 15, 35, 15 }, { 18, 15, 18, 30 } },
            { { 21, 73 }, { 21, 85, 35, 85 }, { 49, 85, 49, 73 }, { 49, 60, 35, 60 }, { 21, 60, 21, 73 } } };
    case '9':
        return { 70,
            { { 1, 24 }, { 18, 27 }, { 21, 16, 33, 16 }, { 49, 16, 51, 42 }, { 43, 33, 29, 33 }, { 0, 33, 0, 66 },
                { 0, 100, 34, 100 }, { 69, 100, 69, 52 }, { 69, 0, 33, 0 }, { 6, 0, 1, 24 } },
            { { 18, 66 }, { 18, 84, 34, 84 }, { 50, 84, 50, 66 }, { 50, 49, 34, 49 }, { 18, 49, 18, 66 } } };
    default:
        return { 28 };
    }
}

/// @brief Construct a capital from A through H.
/// @details Use the same hundred-unit cap height as the punctuation outlines.
/// @param letter Requested character.
/// @return Glyph contours and advance width.
static Glyph earlyCapital(char letter)
{
    switch (letter) {
    case 'A':
        return { 78, { { 0, 0 }, { 29, 100 }, { 49, 100 }, { 78, 0 }, { 59, 0 }, { 53, 23 }, { 25, 23 }, { 19, 0 } },
            { { 29, 39 }, { 39, 79 }, { 49, 39 } } };
    case 'B':
        return { 67,
            { { 0, 0 }, { 0, 100 }, { 34, 100 }, { 64, 100, 64, 74 }, { 64, 59, 52, 53 }, { 67, 48, 67, 29 },
                { 67, 0, 35, 0 } },
            { { 18, 58 }, { 32, 58 }, { 46, 58, 46, 72 }, { 46, 85, 32, 85 }, { 18, 85 } },
            { { 18, 15 }, { 33, 15 }, { 49, 15, 49, 29 }, { 49, 44, 33, 44 }, { 18, 44 } } };
    case 'C':
        return { 69,
            { { 69, 71 }, { 65, 100, 36, 100 }, { 0, 100, 0, 50 }, { 0, 0, 36, 0 }, { 65, 0, 69, 30 }, { 51, 33 },
                { 49, 16, 36, 16 }, { 19, 16, 19, 50 }, { 19, 84, 36, 84 }, { 49, 84, 51, 68 } } };
    case 'D':
        return { 69, { { 0, 0 }, { 0, 100 }, { 30, 100 }, { 69, 100, 69, 50 }, { 69, 0, 30, 0 } },
            { { 18, 16 }, { 29, 16 }, { 50, 16, 50, 50 }, { 50, 84, 29, 84 }, { 18, 84 } } };
    case 'E':
        return { 59,
            { { 0, 0 }, { 0, 100 }, { 59, 100 }, { 59, 84 }, { 18, 84 }, { 18, 59 }, { 53, 59 }, { 53, 43 }, { 18, 43 },
                { 18, 16 }, { 59, 16 }, { 59, 0 } } };
    case 'F':
        return { 57,
            { { 0, 0 }, { 0, 100 }, { 57, 100 }, { 57, 84 }, { 18, 84 }, { 18, 57 }, { 52, 57 }, { 52, 41 }, { 18, 41 },
                { 18, 0 } } };
    case 'G':
        return { 71,
            { { 70, 73 }, { 65, 100, 37, 100 }, { 0, 100, 0, 50 }, { 0, 0, 38, 0 }, { 57, 0, 71, 12 }, { 71, 55 },
                { 37, 55 }, { 37, 40 }, { 54, 40 }, { 54, 21 }, { 48, 16, 38, 16 }, { 19, 16, 19, 50 },
                { 19, 84, 37, 84 }, { 49, 84, 52, 69 } } };
    case 'H':
        return { 68,
            { { 0, 0 }, { 0, 100 }, { 18, 100 }, { 18, 60 }, { 50, 60 }, { 50, 100 }, { 68, 100 }, { 68, 0 }, { 50, 0 },
                { 50, 43 }, { 18, 43 }, { 18, 0 } } };
    default:
        return { 28 };
    }
}

/// @brief Construct a capital from I through R.
/// @details Use the same hundred-unit cap height as the punctuation outlines.
/// @param letter Requested character.
/// @return Glyph contours and advance width.
static Glyph middleCapital(char letter)
{
    switch (letter) {
    case 'I':
        return { 18, { { 0, 0 }, { 0, 100 }, { 18, 100 }, { 18, 0 } } };
    case 'J':
        return { 57,
            { { 0, 27 }, { 2, 0, 28, 0 }, { 57, 0, 57, 32 }, { 57, 100 }, { 39, 100 }, { 39, 31 }, { 39, 16, 28, 16 },
                { 18, 16, 17, 30 } } };
    case 'K':
        return { 72,
            { { 0, 0 }, { 0, 100 }, { 18, 100 }, { 18, 55 }, { 49, 100 }, { 70, 100 }, { 40, 58 }, { 72, 0 }, { 51, 0 },
                { 28, 43 }, { 18, 30 }, { 18, 0 } } };
    case 'L':
        return { 56, { { 0, 0 }, { 0, 100 }, { 18, 100 }, { 18, 16 }, { 56, 16 }, { 56, 0 } } };
    case 'M':
        return { 86,
            { { 0, 0 }, { 0, 100 }, { 22, 100 }, { 43, 39 }, { 64, 100 }, { 86, 100 }, { 86, 0 }, { 69, 0 }, { 69, 69 },
                { 50, 15 }, { 36, 15 }, { 17, 69 }, { 17, 0 } } };
    case 'N':
        return { 69,
            { { 0, 0 }, { 0, 100 }, { 18, 100 }, { 52, 34 }, { 52, 100 }, { 69, 100 }, { 69, 0 }, { 51, 0 }, { 17, 66 },
                { 17, 0 } } };
    case 'O':
        return { 74, { { 37, 0 }, { 0, 0, 0, 50 }, { 0, 100, 37, 100 }, { 74, 100, 74, 50 }, { 74, 0, 37, 0 } },
            { { 37, 16 }, { 19, 16, 19, 50 }, { 19, 84, 37, 84 }, { 55, 84, 55, 50 }, { 55, 16, 37, 16 } } };
    case 'P':
        return { 65,
            { { 0, 0 }, { 0, 100 }, { 33, 100 }, { 65, 100, 65, 68 }, { 65, 36, 33, 36 }, { 18, 36 }, { 18, 0 } },
            { { 18, 52 }, { 32, 52 }, { 47, 52, 47, 68 }, { 47, 84, 32, 84 }, { 18, 84 } } };
    case 'Q':
        return { 79,
            { { 37, 0 }, { 0, 0, 0, 50 }, { 0, 100, 37, 100 }, { 74, 100, 74, 50 }, { 74, 26, 65, 14 }, { 79, 0 },
                { 59, 0 }, { 54, 4 }, { 47, 0, 37, 0 } },
            { { 37, 16 }, { 19, 16, 19, 50 }, { 19, 84, 37, 84 }, { 55, 84, 55, 50 }, { 55, 36, 52, 29 }, { 44, 37 },
                { 35, 27 }, { 44, 17 }, { 41, 16, 37, 16 } } };
    case 'R':
        return { 69,
            { { 0, 0 }, { 0, 100 }, { 34, 100 }, { 65, 100, 65, 69 }, { 65, 48, 48, 42 }, { 69, 0 }, { 48, 0 },
                { 30, 39 }, { 18, 39 }, { 18, 0 } },
            { { 18, 54 }, { 32, 54 }, { 47, 54, 47, 69 }, { 47, 84, 32, 84 }, { 18, 84 } } };
    default:
        return { 28 };
    }
}

/// @brief Construct a capital from S through Z.
/// @details Use the same hundred-unit cap height as the punctuation outlines.
/// @param letter Requested character.
/// @return Glyph contours and advance width.
static Glyph lateCapital(char letter)
{
    switch (letter) {
    case 'S':
        return { 66,
            { { 65, 75 }, { 61, 100, 33, 100 }, { 2, 100, 2, 72 }, { 2, 52, 27, 43 }, { 48, 36, 48, 28 },
                { 48, 15, 33, 15 }, { 19, 15, 17, 31 }, { 0, 27 }, { 4, 0, 33, 0 }, { 66, 0, 66, 30 },
                { 66, 50, 40, 59 }, { 20, 66, 20, 74 }, { 20, 85, 33, 85 }, { 45, 85, 48, 71 } } };
    case 'T':
        return { 66, { { 0, 84 }, { 0, 100 }, { 66, 100 }, { 66, 84 }, { 42, 84 }, { 42, 0 }, { 24, 0 }, { 24, 84 } } };
    case 'U':
        return { 68,
            { { 0, 100 }, { 18, 100 }, { 18, 35 }, { 18, 16, 34, 16 }, { 50, 16, 50, 35 }, { 50, 100 }, { 68, 100 },
                { 68, 35 }, { 68, 0, 34, 0 }, { 0, 0, 0, 35 } } };
    case 'V':
        return { 74, { { 0, 100 }, { 20, 100 }, { 37, 26 }, { 54, 100 }, { 74, 100 }, { 47, 0 }, { 27, 0 } } };
    case 'W':
        return { 100,
            { { 0, 100 }, { 19, 100 }, { 30, 31 }, { 42, 100 }, { 58, 100 }, { 70, 31 }, { 81, 100 }, { 100, 100 },
                { 80, 0 }, { 61, 0 }, { 50, 63 }, { 39, 0 }, { 20, 0 } } };
    case 'X':
        return { 72,
            { { 0, 0 }, { 26, 51 }, { 1, 100 }, { 22, 100 }, { 36, 68 }, { 51, 100 }, { 71, 100 }, { 46, 51 },
                { 72, 0 }, { 51, 0 }, { 36, 34 }, { 20, 0 } } };
    case 'Y':
        return { 74,
            { { 0, 100 }, { 20, 100 }, { 37, 60 }, { 54, 100 }, { 74, 100 }, { 46, 42 }, { 46, 0 }, { 28, 0 },
                { 28, 42 } } };
    case 'Z':
        return { 65,
            { { 0, 0 }, { 0, 15 }, { 43, 84 }, { 2, 84 }, { 2, 100 }, { 65, 100 }, { 65, 85 }, { 22, 16 }, { 65, 16 },
                { 65, 0 } } };
    default:
        return { 28 };
    }
}

/// @brief Punctuation glyph.
/// @details Use the blank advance for unsupported characters.
/// @param letter Input letter.
/// @return Punctuation outline or a space.
static Glyph punctuationGlyph(char letter)
{
    switch (letter) {
    case '\'':
        return { 18, { { 0, 100 }, { 18, 100 }, { 11, 72 }, { 0, 72 } } };
    case '&':
        return { 85,
            { { 82, 0 }, { 61, 0 }, { 55, 8 }, { 42, 0, 27, 0 }, { 0, 0, 0, 26 }, { 0, 41, 20, 54 }, { 9, 68, 9, 79 },
                { 9, 100, 33, 100 }, { 57, 100, 57, 79 }, { 57, 64, 40, 52 }, { 55, 32 }, { 62, 45 }, { 80, 45 },
                { 66, 19 } },
            { { 32, 63 }, { 43, 72, 43, 79 }, { 43, 87, 33, 87 }, { 24, 87, 24, 79 }, { 24, 73, 32, 63 } },
            { { 29, 41 }, { 15, 32, 16, 25 }, { 16, 13, 29, 14 }, { 38, 14, 46, 20 } } };
    case '.':
        return { 16, { { 0, 0 }, { 16, 0 }, { 16, 16 }, { 0, 16 } } };
    case '-':
        return { 42, { { 0, 42 }, { 42, 42 }, { 42, 56 }, { 0, 56 } } };
    case '^':
        return { 80,
            { { 0, 61 }, { 40, 100 }, { 80, 61 }, { 68, 49 }, { 49, 68 }, { 49, 0 }, { 31, 0 }, { 31, 68 },
                { 12, 49 } } };

    case '<':
        return { 75,
            { { 0, 50 }, { 39, 90 }, { 51, 78 }, { 31, 58 }, { 75, 58 }, { 75, 42 }, { 31, 42 }, { 51, 22 },
                { 39, 10 } } };
    case '>':
        return { 75,
            { { 75, 50 }, { 36, 90 }, { 24, 78 }, { 44, 58 }, { 0, 58 }, { 0, 42 }, { 44, 42 }, { 24, 22 },
                { 36, 10 } } };
    default:
        return { 28 };
    }
}

Glyph capital(char letter)
{
    if ((letter >= '0') && (letter <= '9'))
        return digitGlyph(letter);
    if ((letter >= 'A') && (letter <= 'Z')) {
        if (letter <= 'H')
            return earlyCapital(letter);
        if (letter <= 'R')
            return middleCapital(letter);
        return lateCapital(letter);
    }
    return punctuationGlyph(letter);
}

/// @brief Validate letter size.
/// @details Require finite positive dimensions before scaling.
/// @param width Width in metres.
/// @param height Height in metres.
static void validateLetterSize(float width, float height)
{
    if (!((width > 0) && (height > 0) && std::isfinite(width) && std::isfinite(height)))
        throw std::invalid_argument("Invalid lettering dimensions");
}

std::vector<std::array<glm::vec2, 3>> fitLine(std::string_view text, float width, float height)
{
    validateLetterSize(width, height);
    if (text.empty())
        return { };
    std::vector<Glyph> glyphs;
    float extent = -12;
    for (char letter : text) {
        glyphs.push_back(capital((letter >= 'a') && (letter <= 'z') ? char(letter - 'a' + 'A') : letter));
        extent += glyphs.back().width + 12;
    }
    const float scale = std::min(height / 100, width / extent);
    float start       = -extent * .5f;
    std::vector<std::array<glm::vec2, 3>> triangles;
    for (const Glyph& glyph : glyphs) {
        glyph.fill([&](glm::vec2 left, glm::vec2 right, float low, float high, bool ink) {
            if (!ink)
                return;
            auto point        = [&](float x, float y) { return glm::vec2(start + x, y - 50) * scale; };
            const glm::vec2 a = point(left.x, low), b = point(right.x, low);
            const glm::vec2 c = point(right.y, high), d = point(left.y, high);
            if (b.x > a.x)
                triangles.push_back({ a, b, c });
            if (c.x > d.x)
                triangles.push_back({ c, d, a });
        });
        start += glyph.width + 12;
    }
    return triangles;
}
}
