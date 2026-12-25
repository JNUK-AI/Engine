#pragma once
#include <orion/World.h>

namespace orion {
/// @brief Describe a right-handed perspective view.
/// @details The default editor camera looks at the origin with positive Y up.
struct View {
    static constexpr float nearPlane = .03f; ///< Camera near clip distance in metres.
    static constexpr float farPlane  = 2000.f; ///< Camera far clip distance in metres.

    /// World-space optical centre.
    glm::vec3 eye { 5, 4, 7 };
    /// Point along the viewing direction, distinct from the eye.
    glm::vec3 target { 0 };
    /// Reference vertical, independent of the viewing direction.
    glm::vec3 up { 0, 1, 0 };
    /// Vertical field of view in degrees.
    float verticalFov { 55 };
    float clipDistance { farPlane }; ///< Effective far plane in metres including distant sky.

    /// @brief Build the viewing transform.
    /// @details Eye and target must differ and the up vector must be independent of the viewing direction.
    /// @return World-to-eye matrix.
    glm::mat4 view() const;

    /// @brief Build the OpenGL perspective transform.
    /// @details The near plane is 0.03 metres. Visible skies can extend the default 2000 metre range.
    /// @param aspect Positive drawable width divided by height.
    /// @return Eye-to-clip matrix.
    glm::mat4 projection(float aspect) const;
};

/// @brief Submit one visible surface.
/// @details The model transform includes ancestors and the ID enables picking.
struct Draw {
    /// Value written into the picking attachment.
    Id id;
    /// Object-to-world matrix including ancestors.
    glm::mat4 model;
    /// Material snapshot sharing geometry storage.
    Surface surface;
    glm::vec2 coverageBand { 0, 1 }; ///< Half-open interval of stable pixel thresholds.
};

/// @brief Share inspection geometry across frames.
/// @details The renderer uses separate depth ordering without contributing scene shadows.
using InspectionLayer = std::shared_ptr<const std::vector<Draw>>;

/// @brief Place a light in world space.
/// @details Extraction resolves the owning entity’s origin before submission.
struct PointLight {
    /// Resolved world-space origin.
    glm::vec3 position;
    /// Colour and intensity for this frame.
    Light light;
    glm::vec3 direction { 0, 0, -1 }; ///< Unit beam direction after parent transforms.
};

/// @brief Capture a self-contained rendering submission.
/// @details Material copies retain their shared meshes even when the source world changes.
struct Frame {
    /// Resolved project camera or caller-supplied view.
    View view;
    /// Visible geometry ordered by entity ID.
    std::vector<Draw> draws;
    /// Visible lights in deterministic order. The initial backend uses the first eight.
    std::vector<PointLight> lights;
    glm::vec3 apertures { 0 }; ///< Current opening fractions for interior lighting.
    InspectionLayer inspection = { }; ///< Optional through-scene draws, hidden by default.
};

/// @brief Extract visible geometry, lights and a view.
/// @details Traversal uses ascending entity IDs. The first eligible camera supplies the runtime view.
/// @param world Source hierarchy, borrowed for this call.
/// @param fallback View used when no camera is selected.
/// @param useCamera Allow visible project cameras to override the fallback.
/// @return Independent frame sharing immutable geometry.
Frame extract(const World& world, View fallback, bool useCamera = true);
}
