#pragma once
#include <orion/Frame.h>
#include <orion/Utility.h>

namespace orion {
/// @brief Style one inspected link.
/// @details Diameter is measured perpendicular to each three-dimensional segment.
struct PipeView {
    Id pick; ///< Nonzero host picking key.
    float diameter; ///< Outside diameter in metres.
    glm::vec3 colour { .15f, .8f, 1 }; ///< Display RGB.
};

/// @brief Mark equipment at an authored node.
/// @details The node is the centre of the axis-aligned equipment envelope.
struct EquipmentView {
    Id pick; ///< Nonzero host picking key.
    glm::vec3 size; ///< Positive XYZ dimensions in metres.
    glm::vec3 colour { 1, .7f, .15f }; ///< Display RGB.
};

/// @brief Build a reusable through-terrain inspection layer.
/// @details Throws out_of_range on missing IDs and invalid_argument for repeated or zero picks,
/// invalid dimensions, colours or unrepresentable geometry. Keep picks distinct from scene IDs.
/// @param network Validated topology borrowed during construction.
/// @param pipes Selected diameters and styling by link ID.
/// @param equipment Selected envelopes by node ID.
/// @return Immutable draws ordered by link then node ID for Frame::inspection.
InspectionLayer utilityView(
    const UtilityNetwork& network, const std::map<Id, PipeView>& pipes, const std::map<Id, EquipmentView>& equipment);
}
