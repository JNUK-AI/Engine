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
    void plate(Geometry& g, Colour paint, Point fore, Point aft, float top) const;

    /// @brief Fit a glazed sleeve through an opening.
    /// @details A hollow barrel and two flanges surround one translucent pane, preserving a clear sightline.
    /// @param g Mesh receiving the fitting.
    /// @param side Sign of the X axis used for both face coordinates.
    /// @param z Longitudinal centre in metres.
    /// @param inside First face coordinate before applying the side sign.
    /// @param outside Second face coordinate along the same axis.
    void fit(Geometry& g, float side, float z, float inside, float outside) const;
};

/// @brief Lay out the crew accommodation portholes.
/// @details Offsets stations at bulkheads and hull joints to keep the sleeves clear.
/// @return Eye-height row shared by the hull and interior walls.
Portholes crewPortholes();
}
