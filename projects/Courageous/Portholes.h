#pragma once
#include "Geometry.h"

namespace Courageous {
/// @brief Align portholes across multiple skins.
/// @details The lining, outer plate and glazed sleeves share one ordered list of stations.
struct Portholes {
    float y; ///< Height of the row centre in metres.
    float aperture; ///< Clear radius in metres.
    std::vector<float> stations; ///< Longitudinal centres in ascending order, in metres.

    /// @brief Cut openings in a tapered vertical plate.
    /// @details Interpolates the side position along the hull and leaves rectangular apertures covered at the
    /// corners by flanges.
    /// @param g Mesh receiving the plate.
    /// @param paint Surface tint.
    /// @param fore Forward lower corner.
    /// @param aft Aft lower corner.
    /// @param top Absolute upper elevation in metres.
    void plate(Geometry& g, Colour paint, Point fore, Point aft, float top) const
    {
        auto at = [&](float z) {
            float t = (z - fore.z) / (aft.z - fore.z);
            return Point(std::lerp(fore.x, aft.x, t), y, z);
        };
        auto strip = [&](Point a, Point b, float low, float high) {
            a.y = b.y = low;
            Point up(0, high - low, 0);
            g.quad({ paint, Finish::Plate }, a, b, b + up, a + up);
        };
        float cut = aperture + .002f;
        strip(fore, aft, fore.y, y - cut);
        strip(fore, aft, y + cut, top);
        Point start = fore;
        for (float z : stations) {
            if (z <= fore.z || z >= aft.z)
                continue;
            strip(start, at(z - cut), y - cut, y + cut);
            start = at(z + cut);
        }
        strip(start, aft, y - cut, y + cut);
    }

    /// @brief Fit a glazed sleeve through an opening.
    /// @details A hollow barrel and two flanges surround one translucent pane, preserving a clear sightline.
    /// @param g Mesh receiving the fitting.
    /// @param side Sign of the X axis used for both face coordinates.
    /// @param z Longitudinal centre in metres.
    /// @param inside First face coordinate before applying the side sign.
    /// @param outside Second face coordinate along the same axis.
    void fit(Geometry& g, float side, float z, float inside, float outside) const
    {
        Point centre(side * inside, y, z);
        Point out(side, 0, 0);
        float depth = outside - inside;
        float rim = aperture * 1.5f;
        // Three facets per bolt interval keep all eight fasteners on each rim.
        constexpr int segments = 24;
        auto radial = [](int i) {
            float angle = (i % segments) * glm::two_pi<float>() / segments;
            return Point(0, std::sin(angle), std::cos(angle));
        };
        for (int i = 0; i < segments; ++i) {
            Point a = radial(i), b = radial(i + 1);
            auto band = [&](Paint paint, float x1, float r1, float x2, float r2) {
                Point p = centre + out * x1, q = centre + out * x2;
                if (x1 == x2)
                    g.quad(paint, p + a * r1, p + b * r1, q + b * r2, q + a * r2);
                else
                    g.curved(paint, { p + a * r1, p + b * r1, q + b * r2, q + a * r2 }, a, b);
            };
            band(dark, .1f, rim, 0, rim);
            band(steel, 0, rim, 0, aperture * 1.19f);
            band(brass, 0, aperture * 1.19f, .012f, aperture * 1.08f);
            band(black, .012f, aperture * 1.08f, .012f, aperture);
            band(dark, .012f, aperture, depth, aperture);
            band(steel, depth, aperture, depth, rim);
            band(dark, depth, rim, depth - .1f, rim);
            if (i % (segments / 8) == 1) {
                Point bolt = centre + a * (aperture * 1.34f);
                g.tube(brass, bolt + out * .002f, bolt - out * .009f, aperture * .055f, 6);
            }
        }
        Point across(0, 0, side * 2 * aperture);
        g.pane(centre + out * .022f - across * .5f - Point(0, aperture, 0), across, 2 * aperture, .12f);
    }
};

/// @brief Lay out the crew accommodation portholes.
/// @details Offsets stations at bulkheads and hull joints to keep the sleeves clear.
/// @return Eye-height row shared by the hull and interior walls.
inline Portholes crewPortholes()
{
    Portholes row { mess + eyes, .12f, { } };
    for (float z = -65; z < 78; z += 2.5f) {
        // Clear the forward bulkhead and the two changes in hull slope.
        bool joint = z == -65 || z == -25 || z == 65;
        row.stations.push_back(joint ? z + .5f : z);
    }
    return row;
}
}
