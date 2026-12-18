#pragma once
#include "Layout.h"
#include <array>

namespace Courageous {
/// @brief Animate a Royal Navy rating and position the following camera.
/// @details The Play copy owns both the walking pose and the optional visible figure.
struct Sailor {
    std::array<Engine::Surface, 3> parts; ///< Registered torso, arm and leg surfaces.
    std::array<Engine::Surface, 3> joints { }; ///< Forearm, shin and ankle surfaces.
    Engine::Surface leftSleeve { }; ///< Decorated sleeve carrying the rating insignia.
    Engine::Biped figure { }; ///< Uniformed runtime hierarchy.
    Engine::FollowCamera perspective { }; ///< Requested view and saved eye pose.
    unsigned steps { 0 }; ///< Alternates recorded shoe impacts across camera changes.
    Point start { }; ///< Eye position before walking in metres.

    /// @brief Assemble the jumper, cap, sleeves and bell-bottom trousers.
    /// @details Build in metres facing negative Z with limb origins at their joints.
    /// @param registry Project mesh destination.
    /// @return Unbound session prototype sharing the registered meshes.
    static Sailor build(Engine::Registry& registry);

    /// @brief Restore eye level before machinery and walking use the camera.
    /// @details Detect Q on the negative vertical axis and create runtime limbs on first use.
    /// @param world Play copy.
    /// @param camera Walking camera ID.
    /// @param pressed Current Q state.
    void begin(Engine::World& world, Engine::Id camera, bool pressed);

    /// @brief Advance shoe contacts in either view and position the optional follow camera.
    /// @details Probe the walking corridor in short steps to shorten the boom near obstacles.
    /// @param world Runtime ship.
    /// @param camera Walking camera ID.
    /// @param path Current ship and aircraft collision geometry.
    /// @param time Start of this fixed tick in simulation seconds.
    void update(Engine::World& world, Engine::Id camera, const Passage& path, double time);
};
}
