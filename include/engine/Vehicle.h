#pragma once
#include <array>
#include <glm/glm.hpp>

namespace Engine {
/// @brief Describe the ground directly below one tyre.
/// @details Samples share a world height datum. Zero grip gives no tyre force.
struct TyreContact {
    float height = 0; ///< Support elevation in metres.
    float grip = 1; ///< Nonnegative coefficient of friction.
    float resistance = .025f; ///< Nonnegative low-speed rolling resistance coefficient.
};

/// @brief Report one corner of the vehicle after integration.
/// @details Forces refer to the final physics substep in body coordinates.
struct WheelState {
    float load = 0; ///< Nonnegative normal reaction in newtons.
    glm::vec2 force { }; ///< Forward and right tyre force in newtons.
    float steer = 0; ///< Steering angle in radians, positive right.
    float spin = 0; ///< Rolling angle in radians, positive forward.
    float compression = 0; ///< Spring deflection relative to level rest in metres.
};

/// @brief Record cumulative mechanical wear as fractions from zero to one.
/// @details Reset by value to repair all components without altering motion.
struct MechanicalWear {
    float drive = 0; ///< Loss of propulsion.
    float steering = 0; ///< Reduction in available steering lock.
    float brakes = 0; ///< Reduction in service brake force.
};

/// @brief Simulate a 1200 kg compact car with four independent contacts.
/// @details Order is front left, front right, rear left, rear right. Keep
/// one instance per car. Reset by value after relocating. The first tick
/// fits the chassis to the road. The caller supplies contact geometry.
class FourWheelCar {
public:
    static constexpr float mass = 1200; ///< Chassis mass in kg.
    static constexpr float yawInertia = 1680; ///< Polar inertia in kg m².
    MechanicalWear damage; ///< Accumulated component wear.
    static constexpr float halfBase = 1.25f; ///< Distance from centre to axle in metres.
    static constexpr float halfTrack = .78f; ///< Lateral tyre offset in metres.
    static constexpr float radius = .314f; ///< Rolling radius in metres.
    std::array<WheelState, 4> wheels { }; ///< Last resolved wheel forces and angles.
    float speed = 0; ///< Forward speed in metres per second.
    float lateral = 0; ///< Rightward speed in metres per second.
    float yawRate = 0; ///< Clockwise angular velocity in radians per second.
    float height = 0; ///< Sprung reference elevation in world metres.
    float pitch = 0; ///< Nose-up inclination in radians.
    float roll = 0; ///< Right-side-up inclination in radians.

    /// @brief Advance the chassis and tyres by one fixed tick.
    /// @details Uses four substeps. Throws invalid_argument before mutation
    /// on nonfinite inputs or negative contact coefficients.
    /// @param yaw In/out Engine heading in degrees, zero facing negative Z.
    /// @param throttle Signed drive request from -1 to 1.
    /// @param turn Steering request from -1 to 1, positive right.
    /// @param brake Apply the service brake instead of driving.
    /// @param road Four support samples valid during this call.
    /// @return Horizontal world displacement in metres before collision.
    glm::vec2 advance(float& yaw, float throttle, float turn, bool brake, const std::array<TyreContact, 4>& road);

    /// @brief Resolve a planar contact, returning the normal impulse.
    /// @details Apply equal and opposite impulses at a common point. A null
    /// second car represents a fixed obstacle. Throws invalid_argument for
    /// nonfinite geometry, a nonunit normal or self-contact before mutation.
    /// @param yaw This car's heading in degrees.
    /// @param offset Contact minus this centre in world XZ metres.
    /// @param normal Unit world XZ normal pointing towards this car.
    /// @param other Optional second car, borrowed and updated during the call.
    /// @param otherYaw Second heading in degrees.
    /// @param otherOffset Contact minus the second centre in world XZ metres.
    /// @return Normal impulse in N s, zero for separating contacts.
    float impact(float yaw, glm::vec2 offset, glm::vec2 normal, FourWheelCar* other = nullptr, float otherYaw = 0, glm::vec2 otherOffset = { });

    /// @brief Arrest planar motion at a blocking collision.
    /// @details Preserve steering, wheel angles and sprung body response.
    void stop();

private:
    bool fitted = false; ///< Whether the previous ground samples are valid.
    std::array<float, 4> previous { }; ///< Last support elevations in metres.
    float steering = 0; ///< Centre steer in radians.
    float rise = 0; ///< Vertical velocity in metres per second.
    float pitchRate = 0; ///< Pitch velocity in radians per second.
    float rollRate = 0; ///< Roll velocity in radians per second.
};
}
