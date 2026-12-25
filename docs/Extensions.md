# Extending Orion

## Add a module to the standard hosts

Define the entry point inside `namespace orion`. Existing calls and type names
can still use `Orion::`, but callers cannot reopen a namespace alias. Rebuild
extensions and hosts together because the namespace changes C++ symbol names.

[Pulse.cpp](../examples/Pulse.cpp) implements the optional `Orion::extendProject(Registry&)` entry point. It adds a scale behaviour with two editable parameters. The default build includes [Spin, Move and Bob](../extensions/Project.cpp). A separate build directory keeps these binaries independent.

```sh
cmake --preset dev -B build/pulse -DORION_EXTENSION="$PWD/examples/Pulse.cpp"
cmake --build build/pulse --parallel 4 --target editor player
./build/pulse/editor
```

Select an object, choose **Add component → Pulse**, then play. A project that uses Pulse needs the extended player. Only compiled code registers callbacks. Loading a file never loads a shared library or evaluates source.

| Extension point | Contract |
|---|---|
| `addMesh(key, mesh, details)` | Supply a shared immutable triangle list with finite object-space positions and nonzero normals. Optional vertex RGB tint, unlit weight and opacity must be in [0, 1]. The defaults give an opaque, lit surface with white tint. Detail maps are optional. The key appears in the creation palette and geometry selector |
| `addBehaviour(key, defaults, callback, mouseMode)` | Each attachment gets its own copy of the callback. Named floats become inspector fields and are persisted in the project |
| `addSystem(key, callback)` | Each session gets one copy of the callback. Registration order defines execution order. A system receives the whole runtime world before entity dispatch |

Choose unique, stable keys and avoid the editor creation labels Empty, Camera and Point light. Persisted parameter names are part of the file contract. The loader supplies defaults for newly added settings and rejects unknown keys. A module must capture owned state by value. A shared pointer or reference captured in a callback shares its target across copies.

## Register a utility network

Choose one [utility system](../README.md#optional-utility-networks) per network. Register `utilitySystem` for explicit volume transfers or `hydraulicSystem` for automatic allocation from heads, device settings and external requests. When inlets share its surface, register rainfall before the hydraulic system. Both standard hosts run the same callbacks. Project code supplies the graph and profiles when registering the system. Saving a world does not persist those callback objects.

The planner reads the previous successful report. An optional observer receives a new [immutable snapshot](../include/orion/Hydraulics.h) after commit. Keep the observer’s destination specific to the intended session and clear stale displays when Play stops. A host that owns the rendering loop can attach an [inspection layer](../include/orion/UtilityView.h) to an extracted frame. Reserve pick keys outside the scene ID range and map them back to project records before looking up readings.

## Compose a mesh

Include [MeshBuilder.h](../include/orion/MeshBuilder.h) and build a mesh in metres inside `extendProject`. This example makes a stool with a round seat and four legs.

```cpp
Orion::MeshBuilder<> stool, leg;
glm::vec3 wood(.6f, .4f, .2f);
leg.box(wood, { 0, .2f, 0 }, { .04f, .4f, .04f });
for (float x : { -.12f, .12f })
    for (float z : { -.12f, .12f })
        stool.append(leg, { x, 0, z });
stool.tube(wood, { 0, .4f, 0 }, { 0, .44f, 0 }, .22f, 32);
registry.addMesh("Stool", stool.release());
```

`append` copies the source. `release` transfers the assembled vertices and empties the builder. The default builder accepts RGB vectors directly. Construct a standalone paint explicitly with `Orion::MeshPaint(colour)`. To project textures onto primitives, supply a paint type with the same constructor and vertex method as `MeshPaint`.

For planar text, [Lettering.h](../include/orion/Lettering.h) supplies `Orion::Lettering::capital` for uppercase letters and arrows. A custom `Glyph` takes an advance width and straight or quadratic contours with a cap height of 100 units. Call `fill` to receive each trapezoid’s left and right X coordinates at the bottom and top, its two heights and an ink flag. Emit only ink for cutouts or both colours for a single flat sign. [Courageous geometry](../projects/Courageous/Geometry.cpp) shows how to extend the builder with project-specific fittings.

## Animate a route and a release

Keep an [Orion::Sequence](../include/orion/Motion.h) in the world system and call `advance()` once per active fixed step. Use `crossed(seconds)` for a one-time cue and `ramp(start, end)` for a smooth transition. Call `reset()` to replay from the start.

Pass a span of `FlightLeg` values to `sampleFlight`. The path starts at rest facing −Z. Each straight leg reaches its requested speed with constant acceleration. A turn keeps the entry speed and takes a signed angle in degrees. Add altitude changes with `FlightSample::climb` before calling `pose()` so the velocity includes the climb rate.

Set pitch independently. Apply a `TrackingShot` to a root camera using a world-space sample. When the project needs to restore them, save the camera pose and lens before the shot.

At the release cue, pass the attached entity and its world velocity to `Payload::release`. A successful release makes the object a root. Reacquire entity references after changing parents. Call `Payload::update` with seconds since release, a water elevation callback, an initially disabled root effect and the water velocity. It reports contact once, hides the object and animates the effect.

Use `MeshBuilder::splash` to build the spray and `waterHeight` to sample a wave plane. The project supplies material attenuation and decides when to reattach the object.

The [Courageous flight](../projects/Courageous/Sortie.cpp) uses a deck-relative world, so the route and inherited velocity share the same frame. It sets the camera offsets, flight timings and rearming cues in the project.

## Compose a walking character

Keep one [FollowCamera and Biped](../include/orion/Character.h) per walker in a world system. Create the figure once with body, arm and leg surfaces. Model the body relative to the soles and each limb relative to its joint. For articulated motion, pass upper arms and thighs as the limbs to `create`, then call `articulate` with forearm, shin and shoe surfaces. Place their origins at the elbow, knee and ankle respectively.

Match the segment lengths to the meshes and place the sole at local Y equal to `-ankleHeight`. For stairs, pass the active `StairFlight` to `pose` while approaching, crossing and leaving the flight. Use `supports` with enough approach distance for the next footfall. Each foot then follows its own tread while the eye follows the incline. Keep the level stride until the step onto the first tread.

Normal strides resume at the exit landing even while the trailing shoe still needs stair clearance. Without a flight, both shoes share a horizontal support plane. Reacquire the camera by ID after creating entities.

1. Call `FollowCamera::begin` with the root transform and current toggle state to restore eye level.
2. For rate-limited steering, pass horizontal look through `FollowCamera::turn` once per fixed tick. Supply the maximum degrees per second. Each tick discards input beyond the limit. Set `turnHalfLife` in seconds for exponential smoothing of the capped turn rate.

   The default of zero keeps direct control. Use `WalkingMotion::displacement` to apply look and compute a step. Resolve collisions and apply the resulting translation.
3. Call `Biped::pose` with the physical eye pose, eye height and world-space displacement after collisions. The vector determines the direction of each step. Continue calling `pose` with zero displacement while stationary.

   Articulated figures then step through heading changes and settle both shoes. The distance overload assumes forward travel for articulated figures. Call `resetStride` after teleporting to discard old foot positions.
4. Check clearance along `FollowCamera::backward`. For each nearby flight, limit the available distance with `stairReach` before calling `place`. Use the same minimum pitch for both calls. The boom retracts along the viewing ray to respect headroom while preserving pitch.

   Use its return value to enable or hide the body. The [sailor](../projects/Courageous/Sailor.cpp) shows how project rules can account for moving platforms and low ceilings.

## Compose a walkable structure

[Navigation.h](../include/orion/Navigation.h) uses metres, Y up and eye positions in world coordinates. Define a `WalkerShape` for eye height, horizontal radius, maximum step and required headroom. The collision queries assume short steps. Subdivide long moves to avoid skipping obstacles.

- For independent suspension, keep a [FourWheelCar](../include/orion/Vehicle.h) per vehicle. Sample ground elevation, friction and rolling resistance at front left, front right, rear left and rear right, in that order. Call `advance` once at 60 Hz. The first call fits the body to the samples. World yaw is in degrees.

   Wheel angles, roll and pitch are in radians. Check the proposed translation and yaw before committing a pose. Use `stop()` for unsupported travel. Reset by value on relocation. When wear must persist, copy the `damage` field across.
- For autonomous steering, call `LaneNetwork::speed` with the current forward speed and observed clearance. Pass the resulting next-tick speed, measured pose, station and tyre samples to `FourWheelCar::pursue`. Apply the returned throttle, steering and service brake fractions through `advance`. After collision resolution call `LaneNetwork::project` with the accepted centre and a short forward search distance based on actual displacement. This keeps the driver on its chosen route at crossings. Full throttle on level ground approaches the balance of engine force, rolling resistance and aerodynamic drag.
- For an impact, pass `FourWheelCar::impact` the heading and the world XZ offset to the contact. Also pass the unit contact normal towards the first car. A second car needs its own heading and offset to the same contact.

   Both cars receive impulses in that call. Fixed barriers have infinite effective mass. Use `barrierNormal` to find a normal for overlapping circular probes. Handle coincident axes separately because they have no unique normal.
- Normal closing speeds above 1.2 m/s cause wear. Impact energy and contact location set the increase in each component. At full wear the model retains 25% propulsion, 38% steering lock and 45% service braking force. Assign `car.damage = { }` to repair without altering suspension or motion.
- The four-wheel model uses a 1200 kg chassis with a 2.5 m wheelbase, 1.56 m track and 0.314 m rolling radius. Four substeps integrate vertical and angular velocities, tyre slip forces and planar travel. Positive pitch raises the nose and positive roll raises the right side. Keep the shell and wheels as siblings under a yaw-only frame so chassis motion does not move the contact patches. Wheel rotation follows contact speed. The model has no drivetrain, unsprung mass, deformation or vertical collision response.
- For kinematic steering, keep one `VehicleMotion` per car. Call `advance` once per 60 Hz tick with Y rotation in degrees, signed throttle and steering. Also pass a brake flag, grip and longitudinal slope sine.

   The returned horizontal step uses the midpoint heading of a 2.5 m wheelbase bicycle model. Resolve surface contact and obstacles in the project. Restore yaw for any rejected rotation and clear speed on impact. Reset state after relocation.
- For swept motion, collect `WalkerBarrier` segments covering the entire proposed path plus the combined radii. Equal endpoints describe a post. Pass the foot elevation and horizontal displacement in metres to `slideWalker`. Check floor support and call `walkerBlocked` at the destination elevation before accepting a step or teleport.
- Keep one `WalkerFall` per walker. Call `advance` once per fixed tick with foot elevation, support elevation and the maximum downward snap in metres. For jumping, confirm support and call `jump` on the input edge with launch speed in m/s. Pass ceiling elevation minus body height as the optional fourth argument to `advance`. Check `airborne()` for landing and check upward step limits separately. Reset the state on teleport or restart.
- Keep a `WalkerView` beside each walker. Each fixed tick, pass the signed change in supported height and actual horizontal speed to `advance` and assign the result to `Lens::eyeLift`. Pass zero rise during jumps and falls. Clear both state and lift on relocation or camera mode changes. The critically damped response uses a rate of 20 plus twice the speed capped at 6 m/s.

   These are simulation choices. From rest, the view covers 90% of an isolated step in about 0.17 s at 1.65 m/s. At 6 m/s it takes 0.12 s.
- Use `CollisionMap::block` to add an axis-aligned rectangular obstacle to a floor. Pass the floor’s exact elevation to `blocked` after resolving which floor supports the walker.
- For a convex obstacle, pass ordered vertices, the walker centre and radius to `intersectsConvexOutline`. Express both the centre and the vertices in the same coordinate frame. For a rotating object, transform the walker into local coordinates to reuse the outline.
- Give `StairFlight` two landing centres and the distance from the stair centreline to each rail centre. Set `railRadius` to include the rail thickness along the flight and around both ends. The default of zero leaves the approaches open. Use `treadCount()` and sample `height((i + 0.5f) / count)` for each zero-based tread index. The default maximum rise is 0.2 m.

   When `step` returns an empty optional, continue testing other surfaces. An unchanged eye position means the stair blocked the step.
- Pair each `SlidingDoor` or `Lift` with a separate `TravelDrive` in the world system. Reverse on a control edge. Call the mechanism’s `advance` once per tick with the physical eye position before applying any camera offset. Read the drive fraction to position the door leaves or platform. Use that same fraction for passage and shaft checks.
- Keep lift footprint storage alive for the lifetime of every lift copy. The [carrier layout](../projects/Courageous/Layout.h) uses static rectangles shared by rendering, walking and lighting. Each moving lift can carry one walker. The project handles other cargo and traffic.
- Use `HingedDoor` for a proximity-operated leaf. Set its hinge at floor height. Zero yaw points along +Z and a positive swing turns towards +X. Call `advance` with the walker’s eye position each tick, use `yaw()` in degrees for the mesh and query `blocks` before accepting a step. A larger closing radius keeps the door open while the walker crosses the threshold.
- For multiple landings, give `LiftRoute` a persistent array of connected `Lift` legs from highest to lowest, all sharing the same footprint storage. Only the last leg can have a bottom offset. The starting landing defaults to zero at the top. At an intermediate stop, `request(true)` goes down one floor and `request(false)` goes up one. Either request reverses motion in transit.

   At an endpoint either request heads back towards the other stops. Call `advance` once per tick, then use `height()` to place the platform and `fraction(i)` to animate each opening.

## Material detail

Use [Materials.h](../include/orion/Materials.h) to generate a tile from a function of normalized UV coordinates. For example, this produces a seamless rough surface with fine relief.

```cpp
Orion::DetailLayer plaster = Orion::Texture::bake(256, [](float u, float v) {
    float grain = Orion::Texture::noise(u, v, 32, 32);
    Orion::Texture::Sample finish;
    finish.colour = glm::vec3(1.f + .08f * grain);
    finish.height = .4f * grain;
    return finish;
});
```

The baker samples texel centres, computes slopes from neighbouring heights in texels across the seams and packs both images. Pass a shared immutable [`DetailMaps`](../include/orion/World.h) as the third argument of `addMesh`. Each `DetailLayer` contains two square images of `size × size` RGBA bytes in row order starting at UV (0, 0). The renderer repeats each image, filters its mipmaps independently and uses up to 4× anisotropic filtering where available.

| Image | RGB | Alpha |
|---|---|---|
| `colour` | Multiply the tinted display colour by RGB / 128 before lighting and clamp to 1 | Multiply the surface roughness by A / 255 |
| `response` | R and G encode tangent and bitangent slopes as (channel − 128) / 128. B / 255 blends the surface metallic setting towards 1 | Multiply ambient visibility by A / 255 |

Set `Vertex::uv` in repeats and give all three corners of a triangle the same `Vertex::detail`. Zero uses the original material. One selects the first layer. Degenerate UVs leave the lighting normal unchanged. Unlit surfaces use only the mapped colour. Vertex opacity controls blending.

Set bit N−1 in `DetailMaps::foliageLayers` for a two-sided leaf on layer N (1–32). On that layer the colour alpha is a cutout mask. Values below 0.5 after filtering leave a hole in the colour, picking, ambient and shadow passes. Use vertex opacity 1, a lit material and the surface roughness setting. Keep enough opaque pixels in coarse mip levels to retain distant silhouettes.

Set `Surface::wind` on the runtime surface. The first two components are maximum local displacements in X and Z in metres. The third is a phase in radians. Advance it on the simulation clock and wrap at 2π. Texture V, clamped to [0,1], controls flexibility from a fixed base at zero to full bending at one.

Keep the default zero amplitudes for a static preview. The mesh remains immutable.

Set `DetailMaps::skyLayer` to a one-based, fully unlit sky layer to show a solar disc and halo in the shadow caster’s light direction. Zero disables the disc. `diffuseFill` scales exterior diffuse ambient light across the library from zero to one (default). Direct light and reflections keep their strength.

Set `DetailMaps::cloudCover` on a sky library from 0 (clear, the default) to 1 (overcast). Animate clouds with the sky surface’s `drift`. Set `Surface::weather` on the runtime sky to override the library. Its four unit fractions are cloud cover, rain intensity, retained wetness and rain animation phase. Advance the phase from zero to one every simulation second and wrap.

The submitted sky with highest cover controls the frame. The last sky wins ties.

Set bit N−1 in `DetailMaps::wetLayers` for each layer N that darkens and turns glossy with retained water. A zero mask preserves the dry finish. Wetness is independent of rain so the project can control drying. Rain streaks are procedural and stop at the visible fragment. Wet reflections sample nearby on-screen geometry with a sky fallback.

Set matching bits in `DetailMaps::puddleLayers` to enable pools and impacts on selected wet layers. Registration rejects bits outside `wetLayers`. Retained water fills procedural depressions on gently sloping surfaces. Rain phase animates brief surface splashes and expanding rings. Puddles do not alter collision geometry.

For local runoff, attach an immutable `RainField` snapshot to the active sky’s `Surface::rainField`. Set `origin` to the minimum XZ corner and populate the 128 × 128 half-metre cells in row-major order. Each cell stores receiving elevation and optional overhead cover in metres, water in millimetres and a nonnegative loss in millimetres per second. Leave cover at its default on open ground. `sheltered(point)` uses a 5 cm tolerance below the cover height, shared with the rain shader.

Set `RainCell::canopy` to the foliage top in metres above the world datum. Keep it unset for open sky. `RainField::exposure(point)` returns 1 in the open, 0.4 below foliage and 0 below solid cover. Only solid cover counts as `sheltered`. Leaves above the receiving surface capture 60% of incident rain until `storage` reaches 0.6 mm.

Each step releases up to 0.01 mm of previously stored water to the surface. Excess rain falls through immediately. Preserve storage alongside water when shifting a grid.

Call `advance(rain, evaporation)` on a writable copy every quarter second, with both rates in millimetres per second. It balances water between four neighbours and leaves the boundary closed. Use loss values to represent infiltration and outlets. Publish a new shared pointer after changes so cached GPU data and previous frames stay consistent. Without a grid the renderer retains procedural wetness and rain.

For outdoor reflections, set `DetailMaps::environment` to a one-based equirectangular colour layer. Encode linear radiance as RGB divided by 128. Longitude starts at −X and increases through −Z to +X at the centre, with +Y at the top (V = 1). Set bit `n − 1` of `reflectiveLayers` to opt in finish `n` among the first 32 layers. A zero mask preserves studio reflections.

Surface roughness filters the panorama and fades screen-space reflections. Local interior boxes take precedence.

Optionally supply up to eight world-space `Interior` boxes in `DetailMaps::interiors`. The first containing box replaces the studio environment for the library’s lit surfaces. Supply six square linear RGB faces per box, ordered −X, +X, −Y, +Y, −Z, +Z. Their increasing horizontal and vertical axes are ZY, XZ and XY respectively. Use the same resolution from 1 to 4096 for every box and nonnegative extinction in inverse metres.

For moving openings, optionally populate `Interior::daylight` with one vector per face texel in the same order. Each component stores the gain for a separate source of cool daylight. World systems set `World::apertures` to three normalized opening fractions. Behaviours receive the result in `Step::apertures` and frame extraction snapshots it. These runtime values are excluded from project files.

The boxes stay fixed as meshes move. For overhead openings, supply an optional `Interior::ceilingBlend` array with one value per +Y face texel, in the same XZ order. Each value from zero to one specifies the fraction of room height over which exterior lighting fades into the interior as a surface descends. Zero or an empty map retains a hard boundary. For vertically stacked rooms, set the upper box’s `blendBelow` to the one-based index of a lower box. The shader interpolates across the gap in their shared footprint.

Use `Orion::LightBake` to build these faces. Supply the XZ bounds, ceiling height above the floor, face resolution, wall and floor reflectance and bounce count. Call `bake` with a function of X, height above the floor, Z and the zero-based face index. Return linear RGB for `faces` or three independent gains for `daylight`. Zero bounces samples only the direct field.

Each additional pass approximates diffuse exchange between the side walls, ceiling and floor at each Z position. The [Courageous bake](../projects/Courageous/Illumination.cpp) illustrates the layout.

The registry rejects nonfinite coordinates, inconsistent or missing layer indices and incomplete images. Use `Registry::surface` to resolve the mesh and its maps or `Registry::setMesh` to change geometry while keeping the material controls. A saved project needs only the existing mesh key. The [carrier extension](../projects/Courageous/Finishes.cpp) builds its tiles in memory.

## Translucent meshes

Set `Vertex::opacity` in the registered triangle list. A mesh can mix opaque frames with translucent panes. The renderer interpolates opacity and blends colour over the scene. Lit translucent surfaces have a view-dependent studio sky reflection. Use `unlit = 1` for the tinted colour alone.

Zero opacity leaves the scene and picking unchanged. Otherwise the nearest visible surface receives the pick.

Use one sheet for thin glass. Triangles render from both sides. Overlapping transparent triangles are sorted by centre depth, so split large or intersecting faces where their depth order changes. See the [bridge panes](../projects/Courageous/Geometry.cpp) for an example.

For open water, set `DetailMaps::waterLayer` to a one-based tile distinct from the sky layer. The renderer combines three scales of the tile’s normal slopes, animates the fine ripples with wave phase and filters reflections at shallow viewing angles. Increase the vertex unlit weight towards one at the horizon to fade waves and surface detail into the vertex tint. Leave the layer at zero for ordinary material shading.

Set `DetailMaps::shoreDepth` to a positive distance in metres to fade translucent water into nearby solid geometry. The renderer estimates the gap along the surface normal from the visible solid depth and extends reflection rays to reach the opposite bank. This approximation needs a visible solid behind the water. Open sky preserves the original opacity. Zero disables both changes. Registration rejects negative or nonfinite values and requires a water layer for positive distances.

Set `Surface::whitewater` during simulation for foam and eddies on translucent water. Supply world XZ velocity in metres per second and a periodic phase in radians. Up to eight `obstacles` hold world X, world Z and radius in metres. Zero or negative radii leave slots unused. Positive shore depth also enables turbulence near solid contacts.

Advance phase slowly and scroll the water UVs with the current. Foam uses a nominal 24 m tile and fades between 95 and 180 m from the eye. Zero velocity suppresses turbulence. This shading effect leaves collision and mesh geometry unchanged.

For a moving water surface, set the runtime surface’s `drift` in UV repeats. Set `swell` and `chop` to triples containing X and Z wave numbers in radians per metre and a phase in radians. Set `amplitudes` to the two vertical amplitudes in metres. The renderer displaces vertices with opacity below one, fading displacement to zero at full unlit weight. Sorting and CPU geometry queries use the original mesh. The [Courageous system](../projects/Courageous/Courageous.cpp) advances these values on fixed ticks.

An opaque triangle casts shadows and contributes to ambient occlusion when all three vertices have `opacity = 1`. At least one vertex also requires `unlit < 1`. Give every corner of a sky enclosure or a glowing bulb `unlit = 1` to let light through. Glass can receive shadows while leaving the lighting of objects behind it intact.

## Tick order and lifetime

1. The host samples movement. An advance runs zero to eight fixed updates. Each update represents 1/60 s.
2. Systems can spawn, erase, reparent or change components. Attach scripts from a registered definition with the matching fields. Copy a prepared `Script` or `Surface` into a system when it needs to create content.
3. The simulation reconciles callbacks by entity ID, attachment index and key. Parameter changes preserve callback state. Replacing a key creates a fresh callback. Editing the list during a behaviour takes effect on the next tick.
4. Visible entities dispatch in ID order, then attachment order. A behaviour receives its own entity, a parameter snapshot and the step. Use systems for changes that span entities.
5. Host code extracts a frame. Stop releases the runtime world, systems and callbacks. The editor's document and undo history survive.

`Step::controls.look` gives angular displacement in degrees right and up. The desktop samples arrow keys and mouse movement. The optional fourth argument to `addBehaviour` defaults to `MouseMode::Free` for right-button drag. Pass `MouseMode::Relative` to capture the mouse automatically when the behaviour is attached to the first visible camera. Both hosts release the pointer on pause, stop or loss of focus.

Custom desktop loops must forward SDL events to `Desktop::handleEvent` before calling `Desktop::controls` once per frame. `advance` accumulates rotation across frames shorter than a tick and splits it across the ticks it executes. Pause clears any pending rotation. `step` takes the rotation for one tick. Shift sets `Step::controls.fast`.

The top-row number keys 1 through 7 set bits 0 through 6 of `Step::controls.actions`. Presses accumulate until the first fixed tick. Repeated presses of the same key before that tick coalesce. Holding a key does not repeat actions. Pausing clears pending presses.

The [carrier project](../projects/Courageous/README.md) uses those controls and treats X and Z as relative to the walker's heading.

To stabilize the view on a moving platform, set the runtime camera’s `Lens::viewRotation` to a world-space rotation matrix. Frame extraction rotates the resolved forward and up vectors about the eye. The camera transform, walking direction and fallback view stay unchanged. The offset defaults to identity and is excluded from project files.

For a single impact, append `{ tick.time, samples }` to `World::sounds` in a fixed update. An optional third field sets the cue’s linear gain from zero to one, defaulting to one. Supply shared immutable mono samples at 48 kHz. `Simulation` collects the ticks in each advance or manual step into one batch. The desktop mixer plays each cue once and preserves spacing within the batch.

Both hosts call `Desktop::updateAmbience` after sound-producing frames. A jointed `Biped` exposes the planted sole’s position in `footfall` on the tick a shoe lands. [Courageous](../projects/Courageous/Sailor.cpp) uses this to select a footstep sound.

A system can supply `World::ambience` as a shared immutable loop of mono 48 kHz float samples in the range −1 to 1. Both desktop hosts start playback when they sample controls, pause with the simulation and close the device when the last loop is removed. Playback is optional and independent of the simulation clock.

For additional sounds, assign an `AmbientLayer` to a runtime entity’s `ambience`. Set its `loop` to a shared recording in the same format and update its `mix` in a world system. The system determines how position affects the sound. The desktop mixes visible sources with global ambience and limits the sum to the normalized range. Each entity keeps its own playback position until hidden, removed or given a different recording. These runtime layers are excluded from project files.

Keep the loop shared and update `World::ambientMix` each tick to change its sound. `gain` scales the amplitude linearly from zero to one. `brightness` blends from a 280 Hz low-pass filter at zero to the original signal at one. `rate` adjusts playback speed and pitch together, clamped to 0.25–2 times the original speed. All three default to one. The desktop smooths changes with a 40 ms time constant and preserves the playback position.

`Step::input` is dimensionless. Move uses world axes. To move at a speed in metres per second, multiply input by speed and `Step::seconds`. Then apply `step.worldToParent` to the displacement before adding it locally. The matrix is the identity for root entities and world systems. [Move](../extensions/Project.cpp) shows this conversion.

`Simulation::play` resumes a paused session. Calling it while already running throws `std::logic_error`. Call `stop()` before starting again from a fresh copy. Do not retain references into a world across edits, session restarts or history operations. Throwing from a normal preview tick stops preview and surfaces the error in the editor. Native extensions run in the same process as the host.

## Embed the libraries

From another CMake project, add Orion as a subdirectory. The host applications default to off in this configuration.

```cmake
add_subdirectory(path/to/Orion orion)
target_link_libraries(my_application PRIVATE Orion::Graphics)
```

Link `Orion::Core` for data and simulation alone. `Orion::Graphics` brings in the core and OpenGL. The application supplies a current OpenGL 3.3 core context and owns its event loop. Construct `Orion::Renderer` after creating the context and destroy it before tearing that context down. Call `render(extract(world, view), width, height)`, then call `present(width, height)` and swap the host window. The renderer changes GL state, so a host with other passes must set the state for each pass.

The [standalone player](../player/Main.cpp) demonstrates the full loop. An alternative renderer can consume the same [Frame](../include/orion/Frame.h) without including SDL, editor UI or GL headers.
