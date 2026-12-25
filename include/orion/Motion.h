#pragma once
#include <functional>
#include <orion/World.h>
#include <span>

namespace orion {
/// @brief Coordinate timed actions in a fixed-step world system.
/// @details Store one clock per playback. Pause by omitting advances.
class Sequence {
public:
    /// @brief Start the next animation interval.
    /// @details Advance exactly one simulation tick.
    void advance();
    /// @brief Rewind the sequence.
    /// @details Allow every cue to run again.
    void reset();
    /// @brief Read the playhead.
    /// @details Convert integral ticks without cumulative floating-point drift.
    /// @return Time in seconds.
    float seconds() const;
    /// @brief Test a one-shot action.
    /// @details Includes the end of the latest interval and excludes its start.
    /// @param cue Positive time in seconds.
    /// @return True only on the tick crossing the cue.
    bool crossed(float cue) const;
    /// @brief Ease a transition.
    /// @details Use a clamped cubic with zero endpoint slopes.
    /// @param start First time in seconds.
    /// @param end Later time in seconds.
    /// @return Fraction from zero to one.
    float ramp(float start, float end) const;

private:
    uint64_t m_ticks = 0; ///< Completed simulation steps.
};

/// @brief Specify a straight segment or constant-speed horizontal turn.
/// @details Initial speed and heading come from the preceding leg. Straight legs
/// accelerate uniformly and can shift sideways along a cubic transition.
struct FlightLeg {
    float duration; ///< Positive seconds.
    float speed; ///< Final forward speed in metres per second.
    float turn     = 0; ///< Signed heading change in degrees, positive to the left.
    float bank     = 0; ///< Signed peak roll in degrees.
    float ease     = 0; ///< Seconds easing into and out of bank.
    float shift    = 0; ///< Lateral metres towards the right on a straight.
    float distance = 0; ///< Forward metres over which to complete the shift.
};

/// @brief Describe motion in a common reference frame.
/// @details The heading and velocity describe the horizontal path. Supply vertical
/// displacement, climb rate and pitch independently for a climbing or diving path.
struct FlightSample {
    glm::vec3 position { 0 }; ///< Location in metres.
    glm::vec3 velocity { 0 }; ///< Velocity in metres per second.
    float heading = 0; ///< Degrees left from negative Z.
    float pitch   = 0; ///< Nose elevation in degrees.
    float bank    = 0; ///< Degrees about the local positive Z axis.

    /// @brief Add a smooth altitude change and its vertical velocity.
    /// @details Accumulate each interval once on a fresh sample. Throws
    /// invalid_argument if the interval has no positive duration.
    /// @param time Sample time in seconds.
    /// @param start Start time in seconds.
    /// @param end Completion time in seconds.
    /// @param metres Signed change in altitude, positive upwards.
    void climb(float time, float start, float end, float metres);

    /// @brief Convert aircraft attitude to entity axes.
    /// @details Apply bank locally, then pitch and heading.
    /// @return Unit-scale pose in the path frame.
    Transform pose() const;
};

/// @brief Evaluate joined straight and circular legs.
/// @details Start at rest facing negative Z and clamp time to the route. Throws
/// invalid_argument for invalid durations, speeds, turns or lateral transitions.
/// @param origin Initial position in metres.
/// @param legs Borrowed path in traversal order.
/// @param seconds Time from the start of the first leg.
/// @return Position, velocity, heading and bank at the requested instant.
FlightSample sampleFlight(glm::vec3 origin, std::span<const FlightLeg> legs, float seconds);

/// @brief Frame a moving subject with a level horizon.
/// @details Offsets use the subject's heading, independent of pitch and roll.
struct TrackingShot {
    glm::vec3 eye; ///< Eye offset in metres.
    glm::vec3 target; ///< Aim offset in metres.
    glm::vec3 fixedEye { 0 }; ///< Alternate eye offset in world axes in metres.
    float blend = 0; ///< Fraction towards the alternate eye.

    /// @brief Place a root camera.
    /// @details Replace the pose and runtime view rotation while retaining lens settings.
    /// @param camera Camera entity to update.
    /// @param subject World-space tracking subject.
    /// @return False without mutation for a missing lens or undefined horizontal direction.
    bool apply(Entity& camera, const FlightSample& subject) const;
};

/// @brief Sample the animated wave plane in world coordinates.
/// @details Intersect the vertical through the point with a near-horizontal
/// local XZ surface, including both sinusoidal displacements.
/// @param model Surface to world transformation.
/// @param waves Current phase and amplitude settings.
/// @param point World location in metres. Its height is ignored.
/// @param level Undisplaced local height in metres.
/// @param weight Wave multiplier after material attenuation.
/// @return Surface elevation in world metres.
float waterHeight(const glm::mat4& model, const Surface& waves, glm::vec3 point, float level, float weight = 1);

/// @brief Animate a detached object and its water impact.
/// @details Keep one instance per falling object. Releasing a newly attached
/// object resets the flight. The caller controls reattachment and appearance.
class Payload {
public:
    /// @brief Detach an enabled child into world space.
    /// @details Preserve position, orientation and scale. Reject shear or missing
    /// attachments without changing the world or the current motion.
    /// @param world Live simulation world.
    /// @param child Attached object ID.
    /// @param velocity Inherited world velocity in metres per second.
    /// @return True on successful release.
    bool release(World& world, Id child, glm::vec3 velocity);
    /// @brief Advance free fall and a single expanding splash.
    /// @details Sample in increasing time order. Hide the object on contact,
    /// then drift the effect along the supplied surface until it expires.
    /// @param world Live simulation world.
    /// @param time Seconds since release.
    /// @param height Borrowed surface height function in world metres.
    /// @param splash Root effect entity with a unit spray mesh.
    /// @param drift Surface velocity in metres per second.
    /// @return True on the first sample at or below the surface.
    bool update(
        World& world, float time, const std::function<float(glm::vec3)>& height, Entity& splash, glm::vec3 drift);

private:
    Id m_id = 0; ///< Released entity.
    Transform m_origin; ///< World pose on release.
    glm::vec3 m_velocity { 0 }; ///< Initial velocity in metres per second.
    std::optional<float> m_impact; ///< Contact time since release.
    glm::vec3 m_contact { 0 }; ///< Water entry point in world metres.
};
}
