#pragma once
#include "Handling.h"
#include "Sailor.h"
#include <array>

namespace Courageous {
/// @brief Drive the paired doors and the two stepped platforms in a Play copy.
/// @details Integral travel ticks avoid endpoint drift. Reversing changes direction
/// without resetting travel. Each new simulation copies the unbound prototype.
struct Portals {
    Orion::Surface leaf; ///< Shared registered shutter geometry.
    Handling handling; ///< Session-local aircraft and tow state.
    Passage path; ///< Static and moving obstacles for this walker.
    Sailor sailor; ///< Session camera and optional rating.
    Orion::Id entrance { 0 }; ///< Authored hinged door in this Play copy.
    Orion::Id plant { 0 }; ///< Machinery sound source in the Play copy.
    std::array<Orion::Id, 2> doors { }; ///< Port and starboard leaf IDs in the runtime world.
    std::array<Orion::Id, 2> lifts { }; ///< Forward and aft lift instances.
    static constexpr int doorTicks = 180; ///< Ticks of full shutter travel.
    Orion::TravelDrive shutters { doorTicks,
        (arrangement() == Arrangement::Original) || (arrangement() == Arrangement::Bow) }; ///< Paired bow leaves.

    /// @brief Locate the authored ship and add the two sliding leaves.
    /// @details Match registry keys and station positions rather than labels. Leave unrelated projects alone.
    /// @param world Disposable simulation world.
    void bind(Orion::World& world);

    /// @brief Locate a walking camera affected by the mechanism.
    /// @details Ignore hidden and free cameras. The ship uses world-aligned root cameras.
    /// @param world Live session.
    /// @return Camera ID or zero without a walker.
    Orion::Id walker(const Orion::World& world) const;

    /// @brief Match sound sources to completed motion before the view offset.
    /// @details Each lift has one drive. Both shutters share an end stop.
    /// @param world Runtime ship and audio output.
    /// @param eye Walker eye in metres or null without a listener.
    /// @param travel Signed changes to the three opening fractions this tick.
    /// @param time Simulation seconds at the beginning of the tick.
    void soundDrives(Orion::World& world, const Point* eye, Point travel, double time) const;

    /// @brief Apply key edges before walking and frame extraction.
    /// @details All three drives can run independently in the same tick.
    /// @param world Disposable ship state.
    /// @param tick Current input and simulation time.
    void operator()(Orion::World& world, const Orion::Step& tick);

private:
    /// @brief Locate fixtures.
    /// @details Locate the hangar, aircraft and moving fixtures in the loaded world.
    /// @param world World borrowed for the duration of the call.
    /// @param hangar Updated hangar.
    /// @param formation Updated formation.
    void locateFixtures(Orion::World& world, Orion::Id& hangar, Orion::Id& formation);

    /// @brief Sound motor.
    /// @details Update the motor sources and find the nearest audible component.
    /// @param world World borrowed for the duration of the call.
    /// @param eye Walker position or null when the camera is inactive.
    /// @param travel Input travel.
    /// @param index Zero-based position.
    /// @param arrived Input arrived.
    /// @return Largest proximity gain.
    float soundMotor(Orion::World& world, const Point*& eye, const Point& travel, int index, bool arrived) const;

    /// @brief Update sortie.
    /// @details Transfer control to the aircraft when a launch is active.
    /// @param world World borrowed for the duration of the call.
    /// @param camera Current camera.
    /// @param launch Input launch.
    /// @return Whether the sortie owns the camera.
    bool updateSortie(Orion::World& world, const Orion::Id& camera, bool launch);

    /// @brief Advance doors.
    /// @details Update entrance, shutters and lift poses before resolving movement.
    /// @param world World borrowed for the duration of the call.
    /// @param tick Current simulation tick.
    /// @param eye Walker position or null when the camera is inactive.
    /// @param bound Input bound.
    /// @return Signed travel fractions.
    Point advanceDoors(Orion::World& world, const Orion::Step& tick, Point* eye, bool bound);

    /// @brief Handle aircraft.
    /// @details Interlock aircraft actions with the active lift and launch controls.
    /// @param world World borrowed for the duration of the call.
    /// @param tick Current simulation tick.
    /// @param eye Walker position or null when the camera is inactive.
    /// @param launch Input launch.
    void handleAircraft(Orion::World& world, const Orion::Step& tick, Point* eye, bool launch);

    /// @brief Move walker.
    /// @details Resolve walking and sea exposure at the current apertures.
    /// @param world World borrowed for the duration of the call.
    /// @param tick Current simulation tick.
    /// @param eye Walker position or null when the camera is inactive.
    /// @param camera Current camera.
    void moveWalker(Orion::World& world, const Orion::Step& tick, Point* eye, const Orion::Id& camera);

    /// @brief Update plant.
    /// @details Update engine ambience relative to the listener.
    /// @param world World borrowed for the duration of the call.
    /// @param eye Walker position or null when the camera is inactive.
    void updatePlant(Orion::World& world, Point* eye);
};
}
