#pragma once
#include "Handling.h"
#include "Sailor.h"
#include <array>

namespace Courageous {
/// @brief Drive the paired doors and the two stepped platforms in a Play copy.
/// @details Integral travel ticks avoid endpoint drift. Reversing changes direction
/// without resetting travel. Each new simulation copies the unbound prototype.
struct Portals {
    Engine::Surface leaf; ///< Shared registered shutter geometry.
    Handling handling; ///< Session-local aircraft and tow state.
    Passage path; ///< Static and moving obstacles for this walker.
    Sailor sailor; ///< Session camera and optional rating.
    Engine::Id entrance { 0 }; ///< Authored hinged door in this Play copy.
    Engine::TravelDrive swing { 40 }; ///< Two thirds of a second per full swing.
    bool opening = false; ///< Requested end of the door stroke.
    Engine::Id plant { 0 }; ///< Machinery sound source in the Play copy.
    std::array<Engine::Id, 2> doors { }; ///< Port and starboard leaf IDs in the runtime world.
    std::array<Engine::Id, 2> lifts { }; ///< Forward and aft lift instances.
    static constexpr int doorTicks = 180; ///< Ticks of full shutter travel.
    static constexpr int liftTicks = 300; ///< Ticks of full platform travel.
    std::array<Engine::TravelDrive, 3> drives { Engine::TravelDrive(doorTicks, arrangement() == Arrangement::Original || arrangement() == Arrangement::Bow),
        Engine::TravelDrive(liftTicks, arrangement() == Arrangement::Lifts),
        Engine::TravelDrive(liftTicks, arrangement() == Arrangement::Lifts) }; ///< Bow doors and two lifts at 60 Hz.

    /// @brief Locate the authored ship and add the two sliding leaves.
    /// @details Match registry keys and station positions rather than labels. Leave unrelated projects alone.
    /// @param world Disposable simulation world.
    void bind(Engine::World& world);

    /// @brief Locate a walking camera affected by the mechanism.
    /// @details Ignore hidden and free cameras. The ship uses world-aligned root cameras.
    /// @param world Live session.
    /// @return Camera ID or zero without a walker.
    Engine::Id walker(const Engine::World& world) const;

    /// @brief Advance one mechanism if the occupied space is clear.
    /// @details Carry an embarked walker. Hold a descending platform above a walker underneath.
    /// @param index Zero for doors, one or two for forward or aft lift.
    /// @param world Runtime poses and aperture state.
    /// @param eye Borrowed walker position in metres, or null.
    void advance(int index, Engine::World& world, Point* eye);

    /// @brief Match sound sources to completed motion before the view offset.
    /// @details Each lift has one drive. Both shutters share an end stop.
    /// @param world Runtime ship and audio output.
    /// @param eye Walker eye in metres or null without a listener.
    /// @param travel Signed changes to the three opening fractions this tick.
    /// @param time Simulation seconds at the beginning of the tick.
    void soundDrives(Engine::World& world, const Point* eye, Point travel, double time) const;

    /// @brief Apply key edges before walking and frame extraction.
    /// @details All three drives can run independently in the same tick.
    /// @param world Disposable ship state.
    /// @param tick Current input and simulation time.
    void operator()(Engine::World& world, const Engine::Step& tick);
};
}
