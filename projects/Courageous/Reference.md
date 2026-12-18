# HMS Courageous reference

[Start the walkthrough](README.md#quick-start) · [Controls](README.md#controls) · [Routes](#find-your-way) · [Historical limits](#dimensions-and-historical-limits) · [Development](#development) · [Checks](#demonstration-checks)

## Open in the editor

After [configuring the ship preset](README.md#quick-start), run these commands from the Engine root.

```sh
cmake --build --preset courageous --target editor
./build/courageous/editor projects/Courageous/Courageous.world
```

Select **Courageous hull**, press **F** and scroll in. Hold Alt and drag with the left mouse button to orbit. Press **F5** to walk and **F5** again to return to editing.

## Walking, sound and deck operations

### Sea state

Before Play, select **Officer of the watch** in the editor. Under **Deck walk**, set **Sea state** to 0 for a level deck, 1 for the default gentle swell or 2 for twice the wave height. Fractional values work. Play limits the setting to 0–2. It is a relative scale.

The default swell passes about every ten seconds. The ship pitches up to 0.26° and rolls up to 0.62°, with roll following slightly later. The camera partially follows the horizon in both walking views. The deck remains your reference for walking, stairs and lifts. Setting the swell to zero leaves the ship underway with a wake and sound.

Rougher seas make the wash louder and bring out the hiss of spray. Walk towards a rail or out onto the flying-off deck to hear it more clearly. The bridge muffles the surf. Below decks it fades to a low rumble, with more sound near the open bow doors, the open stern and lowered lifts. The sound follows the sailor in both camera modes.

### Engine sound

Listen for a low rumble under the surf on the flight deck. It grows stronger as you descend. On the machinery floor, walk aft from the pumps through the boiler rooms. The gear whine and steam become clearer as you approach the four turbines in the two engine rooms. The synthesized engines run at a steady cruising speed regardless of sea state. Switching camera modes keeps the listener with the sailor.

### Swordfish run-up

In Play, a Swordfish on the flight deck with its wings spread starts automatically. It stays parked as the propeller accelerates to idle, runs up and eases back every 18 seconds. Walk towards the nose to hear the radial exhaust and the three blades beating the air. Both sounds follow shaft speed and fade with distance.

Press **4** to fold the wings and let the propeller coast to a stop. Spreading the wings fully on the flight deck restarts it. Aircraft on the lift or in the hangar stay silent.

### Swordfish practice flight

Press **Shift+4** in Play to follow a 102-second automatic flight. The starting Swordfish must be at its original stand with wings spread, both lifts up, no other aircraft on deck and all deck machinery stopped. The default starting arrangement is ready.

The camera follows the takeoff and port circuit, then pans down as the practice torpedo falls into open water. The Swordfish returns over the stern, lands and taxis back to its stand. Watch the replacement torpedo lift onto the rack. Walking and deck controls resume in your previous view once rearming finishes. Press **Shift+4** again to repeat.

### Aircraft lifts and bow doors

Press **1** near the upper hangar’s forward opening to hear the paired shutters roll and latch. **2** and **3** operate the forward and aft lifts. Each hoist winds up and slows with its platform, then settles with a low clunk. Reversing travel changes the motor pitch. A blocked mechanism goes quiet until it can move again. The sound fades with distance from each moving part and follows the sailor in both views.

### Footsteps

In both views, the sailor’s shoe contacts set the pace of the footsteps. Listen for a short thud on the wooden flight and mess decks, a metallic impact on steel plating and aircraft lifts, and a brighter clack on the stairs. Hold Shift to speed up. Standing still, pushing against a wall or riding a lift without walking produces no new footsteps.

### Walking controls

The focused window captures the mouse automatically during Play. Pause, stop or switch windows to release the pointer. Resuming Play in the focused window captures it again.

The flight deck uses 4× multisample anti-aliasing by default. Compare the distant centre line, railings and aircraft rigging from the starting position with `./build/courageous/player --msaa 8 projects/Courageous/Courageous.world`. The editor's **View → MSAA** menu lists the same 2×, 4× and 8× settings and disables unsupported choices.

| Control | Effect |
|---|---|
| W / S | Walk forwards or backwards at 1.5 m/s |
| A / D | Sidestep left or right |
| Mouse movement or arrow keys | Look around without holding a button. Looking up or down leaves your feet on the deck |
| Hold Shift | Run at 4 m/s on deck. Take stairs two treads at a time at 2.4 m/s. |
| Q | Switch between first person (default) and following a sailor in Royal Navy uniform |
| 1 | Open or close the paired bow doors |
| 2 | Lower or raise the forward aircraft lift |
| 3 | Lower or raise the aft aircraft lift |
| Shift+2 or Shift+3 | Descend from the upper hangar to the lower hangar on the forward or aft lift |
| 4 | Fold or spread the nearest Swordfish on your deck. Press again to reverse |
| Shift+4 | Follow the Swordfish practice flight through rearming |
| 5 | Tow a folded Swordfish onto the forward lift, or unload its cargo |
| 6 | Tow a folded Swordfish onto the aft lift, or unload its cargo |
| Space in the player, F6 in the editor | Pause or resume |
| Esc | Exit the player or stop the editor preview |

The [sailor](Sailor.cpp) wears a dark blue jumper and bell-bottom trousers, a blue collar with three rows of white tape, a black neckerchief and a white-covered cap. The left sleeve carries an anchor and chevron.

The sailor bends his knees and elbows as he walks, keeping the supporting shoe planted on the deck. When moving sideways he steps out with the leading foot and brings the other foot in. When turning on the spot, he keeps both shoes planted for small adjustments, then takes short alternating steps once the turn reaches 8 degrees. Both feet follow the lift together. On stairs the camera follows the smooth incline. Walk one tread at a time or hold Shift to take two at a time in either direction. The sailor shortens his stride near the landings. The camera draws closer to clear the deckhead and the treads behind you on descent. It keeps your chosen viewing angle through the landings.

In third person the sailor turns at up to 180 degrees per second and takes shorter steps through tight turns. After release the turn rate halves every 10 milliseconds and settles within a tenth of a second. Even at full speed the extra turn is less than 1.5 degrees. Reversing direction cancels the remaining motion. First-person look and vertical aim respond directly.

In third person the camera pulls closer near obstacles and returns to eye level when space is too tight. It follows the sailor again once clear. The same walking and aircraft controls work in either view. See the [walkthrough requirements](Courageous.sysml).

## Transfer a Swordfish

From the normal flight-deck start, face the parked aircraft and use the top-row keys.

You can walk beside the folded wings. If a lower wing reaches you while folding or spreading, both wings pause. Step away from the moving edge to resume, or press **4** to reverse.

1. Press **4** and allow three seconds for both wing pairs and their bracing to swing aft.
2. Press **5**. The aircraft travels to the forward lift at 2 m/s, taking about 20 seconds. Walk alongside it on the port side. Stay about five metres left of the centre line to keep the tow path clear.
3. When the aircraft stops, stand on the wide part of the lift beside it. Press **2** and ride down for five seconds.
4. For the lower hangar, press **Shift+2** at the upper stop and ride down for another five seconds. For the upper hangar, stay at the first stop.
5. Press **5** to unload. Once the aircraft stops at the forward stand, press **4** to spread the wings. Keep clear of the wing sweep.

To return, fold the wings, press **5** to load and press **2** once per deck to rise. On the flight deck press **5** to unload and **4** to spread the wings. Wait for each movement to finish. Use **6**, **3** and **Shift+3** for the aft route. The nearest aircraft is selected by distance on your deck. An occupied lift always unloads first.

The [handling system](Handling.cpp) runs one automatic tow at a time. The platform must be stationary at the aircraft's deck. A blocked route or occupied destination prevents towing. Move other aircraft out of the way first. The lift stays locked during loading and unloading. Wings stay folded aboard. If you obstruct a tow or wing sweep, step clear and it will resume. Stop Play to restore the original formation.

## Start inside the hangar

Choose a starting view and initial positions when launching the dedicated player. Each opens on the upper hangar deck. The same options apply to the dedicated editor during Play. Omit the variable for the original flight-deck start and open stern.

```sh
COURAGEOUS_HANGAR=closed ./build/courageous/player projects/Courageous/Courageous.world
COURAGEOUS_HANGAR=bow ./build/courageous/player projects/Courageous/Courageous.world
COURAGEOUS_HANGAR=lifts ./build/courageous/player projects/Courageous/Courageous.world
```

* **closed** faces the Swordfish with both end shutters and gallery deadlights shut.
* **bow** faces the opening onto the flying-off deck. The lower stern stays closed.
* **lifts** faces the forward well with both platforms at upper hangar level. The flight-deck walker stops at the open wells.

Press 1, 2 or 3 once to start travel and again to reverse it. The doors take three simulation seconds for a full stroke and each lift takes five per deck. These are illustrative timings. The [mechanisms](Portals.cpp) operate independently in the player and editor Play mode. Pause freezes travel. Stop discards all motion and restores the initial configuration.

Stand on a stationary platform to ride between the flight deck and both hangars. At the upper hangar, press the lift key alone to rise or hold Shift while pressing it to descend. You can look around during travel and walk off at any landing. Open wells block entry from the flight deck and upper hangar. Closing doors wait for the walker to clear the gap. A descending lift waits if you are underneath. Step clear to let it finish or press the same key to reverse.

The choice is local to the process and leaves the saved world unchanged. The access stairs stay open. The [workshop fittings](Hangar.cpp) include lathes, chain blocks and trolleys in the port passages. The handwheels and door fittings are scenery.

## Find your way

* **Island entrance** — Walk forward past the parked Swordfish and the **COURAGEOUS** nameplate. The single ovalised steel door faces the flight deck below the bridge windows, about 6 m from the forward end of the island. Approach from either side and the door swings inward. It closes when you move away. If you stand in its path, step back to let it finish opening.
* **Bridge** — Enter and turn right, towards the stern. Follow the inboard passage alongside the bridge stairs to the clear landing between the two stairways. Turn left across the landing and left again to climb towards the bow. The wheelhouse floor is 3.2 m above the flight deck. Nine panes follow the rounded front and eight line each side. Pass the chart table on your right to reach the helm.
* **Upper hangar** — From the same landing, continue aft along the outboard wall past the descending stairs. Turn back towards the bow at the end of the rails and descend at **HANGARS**. Follow the starboard gallery forward for about 17 m. Turn left through the first **UPPER** opening and cross the hangar to the port gallery.
* **Lower hangar and mess** — For the forward route, turn towards the bow in the port gallery and walk about 12 m to **LOWER**. Continue down **MESS**. For the aft route, turn towards the stern instead. Keep close to the port portholes to pass the workshop and stair rails. About 50 m aft of the crossing, turn back towards the bow and descend **LOWER** and **MESS**. To return to the flight deck, retrace your route to the island stairs marked **FLIGHT**.
* **Portholes** — Both hangar galleries and the outer passages on the crew deck have glazed openings on both sides of the ship. The smaller crew-deck portholes run through the lining and the hull, so stand close and look straight out. Some views include the boats or gun platforms.
* **Aircraft and bow** — From the island stair landing follow the starboard gallery forward past the uptake casings. Turn left through the next opening marked **UPPER**. Head forward through the hangar to reach the former flying-off deck.
* **Open stern** — At the aft lower hangar landing, turn right and cross through both **LOWER** doorways into the starboard gallery. Turn right again and follow the passage aft. Go through the last doorway on the left and turn right to see the sea over the quarterdeck. The walking route ends at the rail. The exterior ladders are static fittings.
* **Crew spaces** — From the aft **MESS** landing keep going forward about 11 metres, then turn right into the first cross-passage. Follow it to the centre aisle. Turn aft for the smith’s shop on port and the uptake casings on starboard. Continue aft to the baths, officers’ cabins and central store. Head forward instead to find the auxiliary motors and the forward berth and mess rooms.
* **Machinery spaces** — Stay in the port passage after the aft **MESS** stairs. Walk forward about 14 m to **MAIN** and continue down **DYNAMOS**. On this landing, turn aft and follow the gallery for a view over the boiler and engine rooms. To reach the machinery floor, continue forward from **DYNAMOS** down **PLANT**. At the foot of the steps, move about 2 m to starboard and turn aft. Follow the port aisle past the fuel pumps, through four boiler rooms and into the two engine rooms. To return, go forward past the pumps, turn towards the port side and climb the same stairs.

Both port stair runs begin below the flight deck in the upper gallery, 60 m apart. Both lead to the crew deck. The aft route continues below it. For a repeatable walk with the [model tools](../../docs/ModelControl.md), start in the default view and keep facing the bow. Split each movement into batches of at most 300 ticks.

| Destination | Movement | Ticks |
|---|---|---:|
| Level with the forward door | `[0,0,-1]` | 2,600 |
| Inside the island | `[1,0,0]` | 594 |
| Landing between the stairs | `[0,0,1]` | 420 |
| Foot of the bridge approach | `[1,0,0]` | 66 |

From there, walk forward 340 ticks to reach the bridge. For the upper hangar instead, go aft 460 ticks, to port 66 ticks and forward 424 ticks. The camera reaches the starboard landing at approximately (10.85, −3.53, −13.60) metres.

## Dimensions and historical limits

The [layout](Layout.h) uses the converted hull dimensions. Tests measure the generated meshes independently. The precision below records the model inputs and unit conversions. It does not establish the precision of the historical drawings.

| Feature | Model | Basis |
|---|---|---|
| Length overall and beam at the waterline | 239.8014 m × 27.5844 m | 786 ft 9 in × 90 ft 6 in in the [converted class particulars](https://en.wikipedia.org/wiki/Courageous-class_aircraft_carrier#Description) |
| Main flight deck | 183.0648 m × 28.0416 m | The supplied 1935 profile and plan show the deck spanning about 1,200 of the hull’s 1,570 image pixels. The model retains the 576 × 92 ft rectangular section and adds a 7.5 m rounded projection. |
| Two hangar floors | 167.64 m × 15.24 m each | [550 ft length](https://uboat.net/allies/warships/class.html?ID=98&navy=HMS) and [approximately 15.2 m width](https://www.navypedia.org/ships/uk/brit_cv1_courageous.htm). Modelled with 4.88 m under the slab, less beneath beams and fittings, based on the [16 ft account](https://en.wikipedia.org/wiki/Courageous-class_aircraft_carrier#Conversions) |
| Two aircraft lifts | 13.4 m maximum width × 14.6304 m length | The 1935 drawing gives about 88 × 96 pixels at 6.55 pixels per metre. The model uses the drawn width and the [48 ft length](https://uboat.net/allies/warships/class.html?ID=98&navy=HMS). Both lifts start flush on the centreline in the original walkthrough. |
| Swordfish | 13.87 m upper wingspan | [Swordfish dimensions](https://www.aviatorsdatabase.com/wp-content/uploads/2013/07/Fairey-Swordfish-Biplane.pdf#page=3). Seven aircraft share the same geometry. The [September air group](https://en.wikipedia.org/wiki/HMS_Courageous_(50)#Second_World_War_and_sinking) carried 24 |

The carrier has a starboard island, transverse arresting wires, two catapult tracks and an inactive forward flying-off deck, consistent with [the class refit history](https://uboat.net/allies/warships/class.html?ID=98&navy=HMS). The outline, freeboard, flat flight deck, fittings, colours, lighting, well locations, gallery doors and rooms are interpretations. The pale bow crescent, landing circle, stepped lift markings, starboard gallery, funnel and mast follow the supplied 1935 drawing and interwar aerial photos. The flight deck remains level with a straight aft edge. The stern photos guide the shape of the open lower hangar, the braced overhang and the lower quarterdeck. The 14 m bay width, 2.8 m drop to the quarterdeck and truss dimensions are estimates. The 1935 plan places the lift centres about 18 m forward and 84.8 m aft of midships, measured from the ends of the hull. Both platforms and wells step down to a 5.2 m wide bow end and an 8.2 m wide stern end. The 1939 fit may have differed. The bridge and crew spaces are representative. The rounded island ends, forward door, glazing and internal stairs are reconstructions based on the supplied views. Automatic door operation is a walkthrough convenience. The supplied deck views show no exposed stairwells leading down and do not establish the interior route. No complete 1939 as-fitted interior plan was available for this build. The [Greenwich plan catalogue](https://www.rmg.co.uk/collections/objects/rmgc-object-47732) is a lead for future measurement. The magazines, tanks and double bottom remain outside the walking route.

The supplied panoramic section of *Courageous* (`2M3T492.jpg`) guides the order of the crew spaces and shows six uptake positions below the hangars. The aft lift shaft spans both hangars in the section. The model uses this arrangement for both lifts. Its inset looking forward shows the uptakes bending to starboard beside both hangars, an outer lobby and a wing store under the flight deck. In the model, follow the starboard lobby forward from the lower landing to see the casings. Look up just aft of the forward lift in the upper hangar for the wing rack. The raised fire curtains are aft of midships.

The illustration is a cutaway through several parts of the ship. It does not give a floor plan. The model fits rooms to the existing passage and stair layout. The paired rooms, furnishings, casing widths, common collector, three upper risers and curtain on the lower level are interpretations. The [machinery spaces](Machinery.cpp) follow the section’s arrangement of forward auxiliaries, boiler banks amidships and engine rooms aft. The three boilers abreast and the turn of the uptakes towards starboard come from the transverse inset. The four banks feed the six branches above them. The port stairs, open gallery, bulkhead openings, pump positions and turbine details are reconstructed for the walkthrough.

| Walkable level | Metres below flight deck | Features |
|---|---:|---|
| Main deck | 16.0 | Generators and uptake casings below the crew spaces |
| Lower deck | 19.0 | Dynamo sets forward and guarded side galleries |
| Machinery floor | 22.1 | Fuel pumps, twelve boilers and four turbine sets |

The levels fit inside the existing hull, with the machinery floor above the keel. The machinery is static. The *Furious* photographs inform the hangar steelwork only.

The supplied *Courageous* sectional illustration shows raised galleries in both hangars and a shallow peaked girder above the stern opening. The model leaves gaps in the raised galleries for the parked Swordfish with their wings spread. These galleries are scenery. Use the floor-level passages to walk around the aircraft. The perforated beams and overhead rails take their appearance from the supplied *Furious* hangar photograph. Their spacing and hole pattern are illustrative.

The seven [Swordfish](Aircraft.cpp) share a parked airframe with open crew stations, a nine-cylinder radial engine and a red-nosed practice torpedo. At flight-deck height each aircraft carries a seated [pilot, observer and rear gunner](Aircrew.cpp). The crew disappear when the lift leaves the flight deck and reappear when it returns. The swept upper wing, rounded tips and rear cockpit follow the supplied Mk I drawing. The Vickers K is a static model with a pan magazine and raised sights. The camouflage, roundels and fin flash combine details from the supplied photographs. They are illustrative and do not identify a particular aircraft aboard *Courageous* in 1939.

## Development

The [ship finishes](Finishes.cpp) are generated once per process and shared by the assemblies. The flight deck uses staggered boards with grain, plugs and wear along the landing path. Painted steel has plate joints, rivets and streaks. Furniture, brass fittings and fabric have separate finishes. The cloud cover is static. In Play the ship makes 8 m/s towards the bow. Coordinates stay relative to the deck, so the water runs aft under two independent wave trains. Translucent water reveals the hull below the waterline. Look over the bow for breaking wash or aft for the wake. A generated surf loop follows Play and Pause when an audio device is available. These details are illustrative. They use the engine's [material maps](../../docs/Extensions.md#material-detail) and require no external texture files.

Exterior paint, plate and flight-deck boards have separate rain and wear patterns. Damp patches darken and smooth the underlying finish. The exterior and near water reflect a panorama generated from the Atlantic sky colours and cloud pattern. Smooth patches also pick up nearby visible geometry through short screen-space rays. These reflections use approximate lighting and revert to the panorama off screen.

The shared renderer casts sunlight shadows from the Swordfish, island and hull onto the deck and nearby waves. The [Atlantic mesh](Exterior.cpp) fades the water back to its authored colour offshore and keeps the sky unlit. A solar disc and halo follow the same direction as the shadow maps, about 55° above the horizon towards +X and +Z. The ship’s material library retains 55% of the default diffuse sky fill. Glass in the bridge and portholes admits sunlight. Below decks, screen-space ambient occlusion shades visible corners around the beams, bunks and stairs. Each of the eight local lamps casts its own shadows, so bulkheads block light between rooms and furniture shades the deck. The shadow maps stay cached while you walk.

The eight working light sources sit at the mouths of [ceiling fittings](Geometry.cpp), 10 cm below the supporting deck or beam. A steel housing blocks upward light and the warm white diffuser faces the room. The hangar pendants contribute to the bake. The remaining fittings are decorative. When moving a working lamp, keep its position in [Courageous.world](Courageous.world) aligned with the fitting in [Decks.h](Decks.cpp) or [Exterior.h](Exterior.cpp).

The [interior bake](Illumination.cpp) generates four fire bays and four gallery volumes once per process. It estimates three diffuse bounces between the deck, overhead and side walls at each longitudinal station. Lamp rows and daylight apertures are approximations. The bow opening reflects the shaded flying-off deck beneath the overhang, with less diffuse daylight than an open lift shaft. The model uses warm and cool RGB values and extinction of 0.0015 inverse metres in the upper fire bays and 0.007 elsewhere. Three additional lightmap channels store independent daylight contributions for the doors and two lifts. A ceiling map follows the stepped lift outlines and blends sunlight and reflections into hangar lighting over the first four metres below each opening. As a lift passes through the 30 cm upper deck, the renderer blends the light and reflections from the two hangars. Each frame mixes the daylight channels by current travel for diffuse fill, box reflections, screen-space hit lighting and haze. This approximates intermediate openings without rebaking geometry. Other moving objects do not alter the baked bounce. Screen-space reflections use visible solid tints with the local box as fallback. The oil films, tread wear, corrosion, recessed padeyes and haze are visual approximations.

The [ship layout](Layout.h) supplies landing heights, platform footprints and the island entrance dimensions to Engine’s [lift routes and hinged door](../../include/engine/Navigation.h). [Portals](Portals.cpp) handles controls, aircraft restrictions and sound. [Finishes](Finishes.cpp) supplies surface recipes and [Illumination](Illumination.cpp) supplies lamp and daylight fields to Engine’s [material and lightmap bakers](../../include/engine/Materials.h).

The [sign lettering](../../include/engine/Lettering.h) uses original, proportionally spaced capitals and arrows. The outlines, including the curved strokes, share a single plane with the background of each board. The type is illustrative and needs no installed fonts.

The [world file](Courageous.world) assembles the camera, registered meshes and eight lights. The [geometry helpers](Geometry.cpp) group triangles by assembly. [Decks](Decks.cpp), [exterior](Exterior.cpp) and [aircraft](Aircraft.cpp) supply the shapes and collision footprints. The [porthole rows](Portholes.cpp) align the glazing with openings in the walls and hull. The ship uses +X to starboard, −Z forward, Y = 0 at flight deck level. The walker has a 1.65 m eye height and a nominal 0.30 m radius. The [ship layout](Layout.h) uses [Engine navigation](../../include/engine/Navigation.h) for stair slopes, door clearance, lift travel and obstacle checks. Each stair uses a continuous walking slope over individual visible treads. Large obstacles have simplified footprints. Small fittings are decorative.

Navigation uses the fixed ship layout in the extension. Moving or hiding a mesh in the editor does not move its collision boundary. Keep the root camera and ship assemblies aligned and change the layout in source when moving structures. Rebuild the courageous preset after changes.

## Demonstration checks

The [DeckWalk tests](CourageousTests.cpp) cover this demonstration's dimensions, walking routes, fittings, glazing, lighting and sightlines. They run in the separate `courageous_tests` executable. Keep ship-specific checks here and use the Engine SysML model for reusable capabilities. From the Engine root with the default dev configuration, run

```sh
cmake --build --preset dev --target courageous_tests
ctest --preset headless -L demo
```

With desktop hosts enabled, the [moving-cube benchmark](ShadowBenchmark.cpp) adds a cube to an in-memory frame and moves it 10 cm between renders. It reports median frame times at 640 × 360 and checks for at least 75% fewer shadow triangles than the original full redraw of 52 views. For comparable timings, run the release build on the same device without other tests running.

```sh
cmake --preset courageous
cmake --build --preset courageous --target courageous_tests
SDL_VIDEODRIVER=offscreen LIBGL_ALWAYS_SOFTWARE=1 MESA_SHADER_CACHE_DISABLE=true \
  __EGL_VENDOR_LIBRARY_FILENAMES=/usr/share/glvnd/egl_vendor.d/50_mesa.json \
  ctest --test-dir build/courageous -V -R '^FlightDeck[.]MovingCubeShadowBudget$'
```
