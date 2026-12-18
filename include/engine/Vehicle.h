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

/// @brief Simulate a 1200 kg compact car with four independent contacts.
/// @details Order is front left, front right, rear left, rear right. Keep
/// one instance per car. Reset by value after relocating. The first tick
/// fits the chassis to the road. Collisions remain the caller's responsibility.
class FourWheelCar {
public:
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
