package CourageousDesign {
    doc /* Project allocation of EngineDesign::worldSystems (R11). */
    part def Walkthrough;
    part editor : Walkthrough;
    part player : Walkthrough;
    requirement <R01> sailorView {
        subject system : Walkthrough;
        doc /* Start each Play session in first person. Each Q press switches
               between eye level and following a sailor in 1939 Royal Navy
               uniform with adult proportions, a white cap, a striped blue collar
               and flared trousers. Bend knees and elbows while walking, plant
               shoes on the deck and step sideways when strafing. Run on deck
               and climb or descend companionways at 2.4 m/s with Shift held,
               taking two treads per step between landings.
               Route the only descending flight-deck companionway through
               the starboard island, leaving the exposed deck clear of stairwells.
               Give the island rounded ends with no aft extension. Use one
               inboard door from the flight deck for both the internal bridge
               stairs and the descent to the hangars.
               Place the glazed bridge at the rounded forward end about three
               metres above deck without a projecting inboard wing. Fit a
               rounded steel door near the bow end of the inboard wall.
               Swing it open on approach from either side and close it once
               clear. Keep the moving leaf solid and stop before hitting the walker.
               Match planted soles to individual treads in both directions. Maintain
               user-controlled follow pitch and continuous camera travel
               across stair landings. Keep the camera above the treads on descent. Limit third-person
               yaw to 180 degrees per second with a rapidly decaying release
               of less than 1.5 degrees over at most 100 ms. Keep the sailor
               balanced when alternating diagonal and straight travel. Step
               in place when rotating without walking. Preserve direct first-person look,
               walking and deck interactions. In both views sound each moving
               footfall on contact with a distinct wooden flight deck thud,
               steel deck or lift clang, or stair tread clack. Stay silent at
               rest, against an obstruction and during passive lift travel. */
    }
    assert satisfy sailorView by editor;
    assert satisfy sailorView by player;
    requirement <R02> underway {
        subject system : Walkthrough;
        doc /* In Play, carry the walker with the ship at 8 m/s through
               independently travelling translucent swells. Show bow wash and
               a trailing wake. Continue textured waves past the flight circuit
               into a hazy horizon with no flat offshore band. Scale swell height, gentle pitch and roll together
               with sea state. Follow the swell slope with partial camera
               stabilization while keeping walking and deck contact ship-relative.
               Calm water shall leave the deck level. When audio is available, increase surf
               level and brightness with sea state. Follow the walker's exposure,
               strongly attenuating and muffling surf below decks while admitting
               sound near open hangar ends and on the flying-off deck.
               Mix a faint engine rumble on the flight deck with the surf.
               Increase engine presence with depth and proximity to the turbines
               independently of sea state and camera mode. */
    }
    assert satisfy underway by editor;
    assert satisfy underway by player;
    requirement <R03> driveSound {
        subject system : Walkthrough;
        doc /* Sound each lift and the paired bow doors during actual travel.
               Match motor pitch and intensity to speed in both directions.
               Attenuate with distance to the walker. Stop on obstruction
               and sound a single impact only at a reached endpoint. */
    }
    assert satisfy driveSound by editor;
    assert satisfy driveSound by player;
    requirement <R04> wingFold {
        subject system : Walkthrough;
        doc /* Each Swordfish shall expose upper and lower pinned joints on
               both sides. Fixed struts shall brace both centre sections to the
               fuselage while crossed wires stay with each folding root bay.
               The outer wings and their bracing shall swing aft together
               around the fixed pins and return along the same arc.
               The exposed fixed and folding root ribs shall have solid faces.
               Walking clearance shall follow the lower wings through both strokes.
               Pause before touching the walker and resume when clear. */
    }
    assert satisfy wingFold by editor;
    assert satisfy wingFold by player;
    requirement <R05> flightCrew {
        subject system : Walkthrough;
        doc /* Each Swordfish at flight-deck height shall carry a seated pilot,
               observer and aft-facing gunner. Hangar aircraft shall be empty. */
    }
    assert satisfy flightCrew by editor;
    assert satisfy flightCrew by player;
    requirement <R06> swordfishProfile {
        subject system : Walkthrough;
        doc /* The Swordfish shall show a swept upper wing with a relieved
               centre section, rising panels and tips rounded more deeply
               on the trailing edge. The wings shall clear hangar services
               when parked and towed. The rear cockpit shall carry a visual
               Vickers K with a top pan, sights and pivot mount. */
    }
    assert satisfy swordfishProfile by editor;
    assert satisfy swordfishProfile by player;
    requirement <R07> swordfishRunUp {
        subject system : Walkthrough;
        doc /* In Play a flight-deck Swordfish with spread wings shall start,
               idle and run up its propeller while parked. Radial engine and
               blade sounds shall track shaft speed and fade with distance.
               Folding shall wind down the propeller. Aircraft below deck
               and on the lift shall remain stopped and silent. */
    }
    assert satisfy swordfishRunUp by editor;
    assert satisfy swordfishRunUp by player;
    requirement <R08> swordfishSortie {
        subject system : Walkthrough;
        doc /* Shift and action four shall launch the spread Swordfish from its
               original stand with a clear deck and both lifts up. Follow the
               crewed aircraft through takeoff, a banked circuit, a practice
               torpedo drop and splash at sea, landing and taxi. Reserve the
               deck until rearmed at the stand and restore the walking view. */
    }
    assert satisfy swordfishSortie by editor;
    assert satisfy swordfishSortie by player;
    requirement <R09> machineryFinishes {
        subject system : Walkthrough;
        doc /* Give pumps, motor drives, dynamos, generators, boilers and turbines
               reflective enamel casings, machined steel and polished brass fittings.
               Reflect the room and its lamps below decks.
               Retain the rough finish of the supporting beds. */
    }
    assert satisfy machineryFinishes by editor;
    assert satisfy machineryFinishes by player;
    requirement <R10> aircraftLiftStops {
        subject system : Walkthrough;
        doc /* Both aircraft lifts shall serve the flight deck and both hangars.
               Stop flush at the upper hangar. From there Shift with the lift key
               shall descend to the lower hangar and the plain key shall rise.
               Carry a walker and folded aircraft on either leg, allow reversal,
               guard open wells and stop above a walker on the lower deck.
               Keep the platform under continuous interior lighting while
               crossing the upper hangar floor into the lower hangar. */
    }
    assert satisfy aircraftLiftStops by editor;
    assert satisfy aircraftLiftStops by player;
    verification def FlightDeck {
        subject sut : Walkthrough;
        objective { verify aircraftLiftStops; }
        doc /* Compare consecutive surface brightness samples and picking
               across the upper sill of both lift shafts. */
    }
    verification def DeckWalk {
        subject sut : Walkthrough;
        objective { verify sailorView; verify underway; verify driveSound; verify wingFold; verify flightCrew; verify swordfishProfile; verify swordfishRunUp; verify swordfishSortie; verify machineryFinishes; verify aircraftLiftStops; }
        doc /* Probe the shafts, ride both lifts through three stops, reverse,
               check clearance and tow a folded Swordfish in the lower hangar. */
        doc /* Sample each machine for reflective paint and metal response,
               including the concentric pump hub and rough foundations. */
        doc /* Cross both former port wells on level planking and walk through
               the single side door to the upper hangar and bridge and back.
               Check the bridge outline and glazing, the closed aft wall,
               forward aperture, hinge travel, obstructions and restart. */
        doc /* Check flight poses, sound, independent release, water entry, reattachment, recovery,
               repeat launch, folded wings and lift interlocks. */
        doc /* Check hub placement, rotation and both sound layers through
               startup, acceleration, folding, restart and lift transfer.
               Compare near and distant gains and verify bounded samples. */
        doc /* Probe both wing outlines, tip rise, cockpit cutout, magazine,
               mount and barrel. Check the folded envelope on the lift and below hangar fittings. */
        doc /* Probe all three seats in the authored formation and Play.
               Check crew visibility through folding, towing and lift transfers. */
        doc /* Check continuous fixed and moving rib faces on both sides at both wing levels. */
        doc /* Check fixed root struts, moving cross wires and hinge barrels on both wing levels,
               alignment during partial and full travel, reversal, passage beside
               folded wings and escape from an obstructed stroke. */
        doc /* Compare simultaneous sources at different ranges, speed changes,
               reversal, end stops, blocked movement and automatic resumption. */
        doc /* Check water coverage through the flight circuit to the horizon, aft drift, independent swell phase,
               pitch and roll over a swell cycle, calm and bounded high sea states,
               walking with stable deck footing, camera compensation, bounded surf samples and restart.
               Compare calm and rough surf, stairs, sheltered spaces, camera
               changes, open and closed bow doors and the stern rail.
               Check engine levels on descent, through the boiler rooms and
               beside both turbine sets, and silence without machinery. */
        doc /* Compare shoe contacts with wooden, steel and stair sounds,
               fast stair speed, hip height and shoe clearance, walking and fast cadence, camera changes and stationary travel. */
        doc /* Check alternating steps on the spot, rapid turning and decay while walking, diagonal transitions, perspective changes, held input, figure dimensions, cap and collar, shoe contact on deck and on ascending and descending stairs, camera clearance on descent and continuity at both landings, sidesteps, return and restart. */
    }
}
