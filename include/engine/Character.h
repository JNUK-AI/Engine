#pragma once
#include <array>
#include <engine/Simulation.h>

namespace Engine {
/// @brief Convert look and movement into horizontal walking motion.
/// @details The caller resolves the proposed step against project terrain.
struct WalkingMotion {
    float speed; ///< Normal speed in metres per second.
    float fastSpeed; ///< Accelerated speed in metres per second.
    float pitchLimit = 85; ///< Maximum absolute pitch in degrees.

    /// @brief Apply look and propose one fixed step.
    /// @details Pitch affects sight only. Translation remains in the XZ plane.
    /// @param pose Root pose whose yaw and pitch are updated in degrees.
    /// @param tick Input for the current simulation step.
    /// @return World displacement in metres before collision handling.
    glm::vec3 displacement(Transform& pose, const Step& tick) const;
};

/// @brief Switch a root camera between eye and follow poses.
/// @details Keep one instance per walker per session. Projects supply unobstructed reach.
class FollowCamera {
public:
    float minimumReach = .55f; ///< Minimum clearance in metres for third person.
    float targetDrop = .53f; ///< Aim distance below eye level in metres.
    float downwardBias = 15; ///< Downward pitch adjustment in degrees.
    float maximumPitch = 14; ///< Maximum upward pitch in degrees.

    /// @brief Restore the physical eye pose before resolving movement.
    /// @details A rising input edge toggles perspective once.
    /// @param eye Root camera updated in place.
    /// @param pressed Current toggle button state.
    void begin(Transform& eye, bool pressed);

    /// @brief Read the requested perspective.
    /// @details Temporary obstructions leave the requested mode unchanged.
    /// @return True when third person is selected.
    bool following() const;

    /// @brief Compute the horizontal direction behind the walker.
    /// @details Ignores pitch and roll.
    /// @param eye Resolved root pose.
    /// @return Unit direction in world space.
    static glm::vec3 backward(const Transform& eye);

    /// @brief Offset the view after resolving movement.
    /// @details Call once after begin. Insufficient clearance preserves first person.
    /// @param eye Physical camera replaced by the display pose until next begin.
    /// @param reach Available boom length in metres.
    /// @param minimumPitch Lower pitch bound in degrees.
    /// @param headroom Maximum height above eye level in metres.
    /// @return Whether the figure should be shown.
    bool place(Transform& eye, float reach, float minimumPitch = -48, float headroom = 2);

private:
    Transform m_eye; ///< Physical pose saved before display offset.
    bool m_offset = false; ///< Restore the physical pose next tick.
    bool m_following = false; ///< Requested perspective.
    bool m_held = false; ///< Previous toggle sample.
};

/// @brief Assemble a jointed figure from project surfaces.
/// @details Body origin is at the feet. Paired limbs pivot at shoulders and hips.
/// Each instance belongs to one runtime world.
struct Biped {
    Id body = 0; ///< Root entity or zero before creation.
    std::array<Id, 2> arms { }; ///< Left and right shoulder joints.
    std::array<Id, 2> legs { }; ///< Left and right hip joints.
    glm::vec3 shoulder { .2f, 1.4f, 0 }; ///< Right shoulder offset in metres.
    glm::vec3 hip { .1f, .9f, 0 }; ///< Right hip offset in metres.
    float armSpread = 0; ///< Rest angle from vertical in degrees.
    float swingAngle = 22; ///< Peak limb rotation in degrees.
    float cadence = 4.5f; ///< Radians per metre travelled.
    float phase = 0; ///< Current gait phase in radians.

    /// @brief Create the hierarchy once in a runtime world.
    /// @details Retains IDs and copies surfaces. Repeated creation throws.
    /// @param world Destination for the five entities.
    /// @param parts Body, arm and leg surfaces in order.
    void create(World& world, const std::array<Surface, 3>& parts);

    /// @brief Align the root to a walker and advance opposing limbs.
    /// @details Stationary limbs rest without advancing the cycle. Requires a live hierarchy.
    /// @param world Runtime world owning the figure.
    /// @param eye Resolved physical pose before camera offset.
    /// @param height Eye height above the feet in metres.
    /// @param distance Horizontal travel in metres this tick.
    void pose(World& world, const Transform& eye, float height, float distance);
};
}
