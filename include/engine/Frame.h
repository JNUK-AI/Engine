#pragma once
#include <engine/World.h>

namespace Engine {
/// Right-handed perspective view. The initial editor orbit looks at the origin.
struct View {
    /// World-space optical centre.
    glm::vec3 eye { 5, 4, 7 };
    /// Point along the viewing direction, distinct from the eye.
    glm::vec3 target { 0 };
    /// Reference vertical, independent of the viewing direction.
    glm::vec3 up { 0, 1, 0 };
    /// Vertical field of view in degrees.
    float verticalFov { 55 };
    /// Transform world coordinates to right-handed eye space.
    glm::mat4 view() const;
    /// OpenGL perspective for a positive width-to-height ratio.
    glm::mat4 projection(float aspect) const;
};

/// A visible material instance paired with its composed transform and picking ID.
struct Draw {
    /// Value written into the picking attachment.
    Id id;
    /// Object-to-world matrix including ancestors.
    glm::mat4 model;
    /// Material snapshot sharing geometry storage.
    Surface surface;
};

/// A light after hierarchy resolution.
struct PointLight {
    /// Resolved world-space origin.
    glm::vec3 position;
    /// Colour and intensity for this frame.
    Light light;
};

/// Self-contained submission. Mesh references outlive mutations of the world.
struct Frame {
    /// Resolved project camera or caller-supplied view.
    View view;
    /// Visible geometry ordered by entity ID.
    std::vector<Draw> draws;
    /// Visible lights in deterministic order. The initial backend uses the first eight.
    std::vector<PointLight> lights;
};

/// Choose the lowest visible camera ID unless the editor requests its own view.
Frame extract(const World&, View fallback, bool useCamera = true);
}
