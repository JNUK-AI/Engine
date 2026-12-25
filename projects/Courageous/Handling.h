#pragma once
#include "Layout.h"
#include <array>
#include <orion/Motion.h>

namespace Courageous {
/// @brief Track one aircraft in a disposable Play session.
/// @details The body translates in ship metres. Both wing pairs rotate in its local frame.
struct Aircraft {
    Orion::Id body; ///< Runtime fuselage ID.
    Orion::Id panels[2]; ///< Port and starboard hinge IDs.
    Orion::Id crew; ///< Seated crew attached to the fuselage, visible on the flight deck.
    Orion::Id propeller; ///< Rotor child centred on the shaft.
    Orion::Id store; ///< Detachable practice torpedo.
    double running                = 0; ///< Seconds since starting the deck run-up.
    float rate                    = 0; ///< Shaft speed relative to the 900 rpm audio loops.
    int fold                      = 0; ///< Elapsed hinge ticks from fully spread.
    bool closing                  = false; ///< Requested folded state.
    int aboard                    = -1; ///< Lift index, or -1 while off the lift.
    static constexpr int duration = 180; ///< Ticks for a three-second stroke.

    /// @brief Register the current footprint for the walker.
    /// @details Use the rendered fold angle for the moving lower panels and fixed footprints for the body.
    /// @param path Current tick's walking constraints.
    /// @param p Body origin in ship metres.
    void block(Passage& path, Point p) const;
};

/// @brief Coordinate wing hinges, towing and lift cargo.
/// @details One tow runs at a time. Only folded aircraft may cross a docked lift sill.
struct Handling {
    std::array<Orion::Surface, 9>
        parts; ///< Body, port and starboard panels, crew and rotor exposures, store and spray.
    std::vector<Aircraft> planes { }; ///< Live aircraft in authored stand order.
    Orion::Id spray = 0; ///< Water entry effect in ship coordinates.
    Orion::Id ocean = 0; ///< Moving water surface.
    Orion::Sequence sequence { }; ///< Fixed sortie clock, rewound while parked.
    Orion::Payload payload { }; ///< Released practice store and water entry.
    Orion::Transform walking { }; ///< Original camera pose during the tracking shot.

    /// @brief Fly one practice circuit with the first aircraft.
    /// @details Reserve deck operations until the aircraft has returned and rearmed.
    /// @param world Live carrier.
    /// @param camera Walker camera receiving the tracking view.
    /// @param launch Request with both platforms docked.
    /// @return True while the flight owns the camera and deck.
    bool sortie(Orion::World& world, Orion::Id camera, bool launch);

    glm::vec2 liftHeights { 0 }; ///< Current platform elevations in ship metres.
    int towing      = -1; ///< Aircraft index in transit or -1 when idle.
    int destination = -1; ///< Locked lift index during loading or unloading, otherwise -1.
    Point target { 0 }; ///< Tow endpoint in ship metres.

    /// @brief Replace the authored formation with independent assemblies in Play.
    /// @details Preserve the formation parent and paint. Store IDs across all structural changes.
    /// @param world Disposable ship world.
    /// @param group Original formation with the project material.
    void bind(Orion::World& world, Orion::Id group);

    /// @brief Identify the closest airframe on the walker's deck.
    /// @details An aircraft on a lift is operated by its lift key until unloaded.
    /// @param world Live aircraft poses.
    /// @param eye Walker eye in metres.
    /// @return Index in planes or -1 if no aircraft is available.
    int nearest(const Orion::World& world, Point eye) const;

    /// @brief Request loading or unloading along the clear centre lane.
    /// @details Refuse travel across other parked aircraft, between decks or into an occupied stand.
    /// @param world Live ship poses and platform fractions.
    /// @param selected Nearest aircraft index or -1.
    /// @param lift Forward or aft platform index.
    void request(const Orion::World& world, int selected, int lift);

    /// @brief Advance the aircraft shaft and mix its two sound sources.
    /// @details Run automatically on deck, coasting to rest as the wings fold.
    /// @param world Live ship receiving the shaft angle and audio.
    /// @param plane Runtime aircraft retaining the throttle cycle.
    /// @param eye Walker in ship metres, or null when absent.
    /// @param throttle Requested shaft rate during flight, zero for normal deck operation.
    void runEngine(Orion::World& world, Aircraft& plane, const Point* eye, float throttle = 0) const;

    /// @brief Advance one fixed step of the deck crew's work.
    /// @details Keep the paired wings and bracing rigid and stop the tow if the walker enters its path.
    /// @param world Live ship receiving body and panel poses.
    /// @param eye Walker eye in metres, or null when absent.
    /// @param actions One-shot number key mask.
    void update(Orion::World& world, const Point* eye, unsigned actions);

private:
    /// @brief Select lift occupant.
    /// @details Prefer an aircraft already aboard the lift.
    /// @param selected Updated selected.
    /// @param lift Lift index.
    void selectLiftOccupant(int& selected, int lift) const;

    /// @brief Clear tow path.
    /// @details Reject paths crossing the other lift or an occupied stand.
    /// @param world World borrowed for the duration of the call.
    /// @param lift Lift index.
    /// @param p Position in local coordinates.
    /// @param plane Aircraft under control.
    /// @return Whether the route is clear.
    bool clearTowPath(const Orion::World& world, int lift, const Point& p, const Aircraft& plane) const;

    /// @brief Request handling.
    /// @details Route the folding and towing controls to the selected aircraft.
    /// @param world World borrowed for the duration of the call.
    /// @param eye Observer position in world metres.
    /// @param actions Input actions.
    void requestHandling(Orion::World& world, const Point* eye, unsigned int actions);

    /// @brief Update aircraft.
    /// @details Follow the lift and check proposed wing positions against the walker.
    /// @param world World borrowed for the duration of the call.
    /// @param eye Observer position in world metres.
    void updateAircraft(Orion::World& world, const Point* eye);
    /// @brief Launch ready.
    /// @details Check deck and lift availability before taking control.
    /// @param world World borrowed for the duration of the call.
    /// @param launch Input launch.
    /// @return Whether the deck is available.
    bool launchReady(const Orion::World& world, bool launch) const;

    /// @brief Aircraft ready.
    /// @details Require a clear flight deck and an unfolded aircraft at the launch station.
    /// @param world World borrowed for the duration of the call.
    /// @return Whether the aircraft can depart.
    bool aircraftReady(const Orion::World& world) const;
};
}
