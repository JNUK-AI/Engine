# Orion architecture

Orion has two desktop hosts. The **editor** owns an editable document and can run a disposable preview. The **player** runs a saved project using the same simulation, registered extensions and renderer. An optional Model Context Protocol (MCP) client operates the editor's live state. The client supplies the language model.

The [SysML model](model/Orion.sysml) defines requirements and verification objectives. This guide maps them to the running code. See [design decisions](docs/Design.md) for trade-offs and [AGENTS.md](AGENTS.md) for the change workflow.

## Build boundaries

The public headers under `include/orion` and implementations under `src/orion` share
the `orion` namespace. Subdirectories correspond to nested namespaces. The original
headers re-export the desktop, graphics and control types, and `Orion` aliases
`orion` for existing callers.

Arrows show the main dependencies between targets. The launcher starts a client process that communicates with the editor over standard I/O.

```mermaid
flowchart TD
    Launcher["orion-codex"] -.->|starts| Client["MCP client"]
    Client -.->|stdio| Editor["editor"]
    Editor --> UI["orion_ui"]
    Editor --> Control["orion_control"]
    Editor --> Desktop["orion_desktop"]
    Editor --> Module["project_module"]
    Player["player"] --> Desktop
    Player --> Module
    Desktop --> Graphics["orion_graphics"]
    Graphics --> Core["orion_core"]
    Control --> Core
    Module --> Core
```

| Boundary | Responsibility and entry points |
|---|---|
| `Orion::Core` | [World and components](include/orion/World.h), [document history](include/orion/Document.h), [simulation](include/orion/Simulation.h), [motion and tracking](include/orion/Motion.h), [project files](include/orion/Project.h) and [frame extraction](include/orion/Frame.h). Uses GLM for maths, yaml-cpp for persistence and OpenSSL Crypto for generation digests. |
| `Orion::Graphics` | [Renderer](src/orion/graphics/Renderer.cpp) and [shaders](src/orion/graphics/Shaders.cpp). Converts a frame into OpenGL colour, depth and picking data. |
| `orion_desktop` | [Desktop](src/orion/desktop/Desktop.cpp) owns the SDL window and GL context, samples movement and swaps buffers. |
| `project_module` | [Project registration](extensions/Project.cpp) installs the same compiled behaviours and optional extension in both hosts. |
| `editor` and `orion_ui` | [Editor host](editor/Main.cpp), [commands and document](editor/Editor.cpp), [inspector](editor/Inspector.cpp) and [viewport](editor/Viewport.cpp). Dear ImGui and ImGuizmo provide panels and transform handles. |
| `player` | [Player loop](player/Main.cpp) loads a project, advances the simulation and presents frames directly. |
| `Orion::Control` | [ModelControl](include/orion/Control.h) accepts JSON-RPC messages and borrows host state. The editor supplies transport and image capture. |

[CMake](CMakeLists.txt) builds the core and graphics libraries in both standalone and embedded builds. `ORION_BUILD_HOSTS` defaults on for a top-level build and off when embedded. The host option also controls the MCP adapter, project module and launcher.

Keep public declarations and their contracts in headers. Put implementation in the corresponding `.cpp` files. Templates and functions used in constant expressions remain visible to callers. The [Courageous library](projects/Courageous/Library.cmake) compiles the ship once for its dedicated hosts and walkthrough tests.

## State ownership

| Owner | State | Lifetime |
|---|---|---|
| `Registry` | Mesh definitions, behaviour defaults, callback prototypes and ordered systems | Populated before loading project data. Both hosts register the same project module. |
| `World` | Entities and their parent links | One authored or simulated world. IDs are local to that world. Zero means no parent, selection or pixel hit. |
| `Document` | Draft, last committed state, saved state and bounded undo/redo history | One editor project. Replacing a snapshot invalidates references into the previous world. |
| `Simulation` | Runtime world, system copies, per-attachment callbacks and clock | One Play session. Stop releases the copy and its callback state. |
| `Frame` | View, draw records and point lights | One extracted submission. Shared immutable mesh references keep vertices alive. |
| `Renderer` | GL programs, framebuffer attachments and geometry cache | One current GL context. Destroy the renderer before the context on the host thread. |

### Authoring and persistence

[World.cpp](src/orion/World.cpp) implements both the entity hierarchy and document history. Reparenting rejects cycles and preserves the local pose. Ancestors contribute to the world transform and inherited visibility. Duplicate and delete operate on whole branches.

An inspector drag can update the draft over many frames. Committing a changed gesture adds one undo entry, retains up to 64 prior states and clears redo. Dirty state compares the draft with the last saved snapshot. Undoing back to the saved state clears the dirty indicator.

[Project.cpp](src/orion/Project.cpp) writes versioned YAML. Loading creates a candidate world, resolves registered components and linked OBJ geometry, then connects parents after all IDs exist. A failed load leaves the active document intact. Linked paths are relative to the project on disk. Repeated references share geometry during load. Saving validates data, writes and synchronises a temporary sibling, then renames it over the destination.

### Simulation and extensions

Both hosts use [AmbientMixer](include/orion/Desktop.h). The device callback renders into aligned float storage and copies complete samples into SDL’s byte buffer. If the byte count ends partway through a sample, the mixer silences the buffer. It resumes at the same position on the next valid request.

[MeshBuilder](include/orion/MeshBuilder.h) assembles coloured primitives into immutable meshes. The built-in cube uses the default paint. [Lettering](include/orion/Lettering.h) partitions glyphs into ink and background trapezoids. [Materials](include/orion/Materials.h) generates repeating surface maps and bakes rectangular interiors from project callbacks. These CPU utilities belong to `Orion::Core` and need no graphics context. [Courageous geometry](projects/Courageous/Geometry.cpp) extends the builder with ship fittings and supplies its own material layers and texture coordinates.

[Character helpers](include/orion/Character.h) provide heading-relative walking, a biped with optional elbow, knee and ankle joints and a follow camera. Each project owns the runtime instances, input bindings, surfaces and collision rules. [Courageous](projects/Courageous/Sailor.cpp) restores the eye pose before machinery moves, poses the sailor after walking and limits camera reach using the ship layout.

[Navigation](include/orion/Navigation.h) provides rectangular and convex footprint collision queries, stair flights with optional handrail clearance, sliding and hinged doors and passenger lifts. The world system owns each mechanism for one simulation session. A hinged door manages its own proximity thresholds and drive. A lift route coordinates a drive across successive landings. [Courageous](projects/Courageous/Portals.cpp) binds the drives to ship entities and controls, checks aircraft interlocks and publishes the resulting travel fractions for lighting and walking. Its [layout](projects/Courageous/Layout.h) defines the deck outlines, labelled stair routes and stepped lift wells.

[Simulation.cpp](src/orion/Simulation.cpp) copies the authored world on the first Play. Play resumes a paused session with its clock and callbacks intact. A second Play while running fails. Stop releases the copy before a new session starts. Real-time advancement runs at 60 Hz with at most eight ticks per call.

Paused sessions can advance one tick explicitly. Only that update sets [Step::manual](include/orion/Simulation.h) for all systems and enabled entity callbacks. Each tick has three ordered phases.

1. Run world systems in registration order. Systems can create, remove or reparent entities.
2. Reconcile behaviour instances by entity ID, attachment index and behaviour key. Changing parameters preserves callback state. New attachments can run in this tick.
3. Dispatch visible entities in ID order and their behaviours in attachment order. Each callback receives the entity, parameter snapshot, movement axes, look displacement, fast-travel request and simulation time. Step also supplies the parent inverse transform for local displacement.

The registry is the extension point for reusable meshes, behaviours and systems. The inspector and model tools discover registered names and defaults. Projects persist keys and values. A matching compiled module supplies the implementation. See the [extension guide](docs/Extensions.md) and [Pulse example](examples/Pulse.cpp).

### Rendering and picking

Coordinates are right-handed, with metres, +Y up and cameras looking down local −Z. Local transforms compose as `T × Rz × Ry × Rx × S` with angles in degrees. A child's world matrix is its parent's world matrix multiplied by its local matrix.

[Frame extraction](src/orion/Frame.cpp) resolves visibility and transforms without touching OpenGL. For streamed geometry, call `Entity::replaceSurface` and advance it with `advanceSurface` each simulation tick. During a transition both surfaces share the entity ID and use complementary pixel masks in the material, visibility and shadow passes. A zero duration swaps immediately. For foliage, the optional runtime `Surface::foliageFade` gives a world XZ centre and two radii in metres.

Coverage falls smoothly between the radii in every pass. Equal radii disable the effect. Editing uses a separate navigation view. Preview and player choose the first visible camera by ID, falling back to the default view. The renderer uses a studio light and up to eight point lights.

Vertex tints multiply the display colour before shading. An interpolated unlit weight blends the shaded result towards this tinted colour.

Registered meshes can share [material detail maps](docs/Extensions.md#material-detail). The registry resolves the maps by mesh key and each frame keeps them alive through its surfaces. The renderer caches one mipmapped texture array per shared library. The material pass derives tangent directions from world positions and UVs, applies relief to lighting and uses the original normals for shadow bias. Foliage layers use colour alpha for cutouts and a shared vertex shader for tip movement.

Camera, picking, ambient and shadow passes agree on coverage. Changes to the wind, layer mask or texture invalidate affected shadow views. Culling bounds include the maximum displacement. Other materials keep their original depth and picking geometry.

The OpenGL 3.3 backend separates opaque runs from translucent triangles on upload. Opaque triangles with a lighting contribution supply the shadow and ambient visibility passes. The renderer projects sunlight onto directional depth maps for view depths up to 10, 35, 105 and 350 metres. Each 1536 × 1536 layer uses a light-space grid snapped to whole texels and includes off-camera casters. Filtered depth comparisons blend across the last 15% of each range.

Each of the first eight visible point lights uses a depth cubemap with six 512 × 512 faces. The renderer allocates them on demand and reuses them across camera, colour and intensity changes. Moving a light refreshes its cube. The shader compares depth along the dominant cube axis using the same perspective projection as the depth pass. Filtered comparisons across face boundaries affect only the corresponding lamp.

On upload, the renderer bounds the solid triangles in mesh space. Each cascade and cube face tests these bounds against its own six clip planes, so an off-camera object can still cast a shadow. The renderer matches instances by entity ID before evicting expired uploads. It redraws a view when its projection changes or when the old or new bounds of a changed instance overlap that view. Clearing the affected view before drawing its remaining casters removes shadows left by moved or deleted objects.

The ambient pass records normals, solid vertex tint and linear view depth at viewport resolution. World systems can drive three runtime opening fractions. Frame extraction snapshots these fractions for the shader to weight baked daylight contributions in the surface, reflection and haze calculations. Optional interior boxes combine baked face maps, parallax-corrected reflections and extinction. Short screen-space rays sample the solid tint and estimate hit lighting from the local maps.

Shadow views reject invisible runs of up to 256 solid triangles within a mesh. A half-resolution spiral search estimates ambient occlusion within 1.2 metres, using visible surfaces only. Depth-aware upsampling applies it to sky fill. All three effects leave unlit colours unchanged.

Camera passes use reversed 32-bit floating-point depth. The clear value is zero and larger values win. Native zero-to-one clipping on OpenGL 4.5 or ARB_clip_control keeps the depth calculation in the rasterizer. Older contexts use the standard clip volume and write the near distance times reciprocal view depth in the fragment shader. The fallback can cost early depth rejection.

Both preserve the 0.03 m near plane. Visible sky materials can extend the default 2000 m far plane through `DetailMaps::skyRange`. The active sky controls the dry overcast haze distance separately from rain. Grid rays, public view projection and shadow maps keep the conventional transform. The renderer restores conventional depth state after the camera passes.

The scene pass writes colour and integer entity IDs against the same multisample depth buffer. It draws the opaque runs first, then sorts translucent triangles across instances by camera-space centre depth and blends their colours from far to near. A shared index buffer preserves that order with one indexed draw per consecutive run of the same instance. This avoids issuing a separate draw for every triangle on dense surfaces. Lit translucent surfaces include an approximate sky reflection. Fully transparent fragments leave both attachments and depth unchanged.

With `GL_ARB_gpu_shader5`, the mesh shader skips lighting when the incoming coverage mask fits in one word and is empty. Any covered sample keeps the full shading path. OpenGL 3.3 devices without the extension use the same shader with this check omitted.

The renderer defaults to four samples per pixel. The hosts accept two, four or eight, capped by the common limit of the three attachment formats. If a driver allocates extra samples, a coverage mask and matching resolve indices select the requested count. Shadow and ambient passes keep their original resolutions. A fullscreen pass averages colour into the display texture and copies the ID of the closest covered sample into a separate integer texture. A thin edge remains selectable when it covers only part of a pixel.

Picking reads the nearest visible ID and converts top-left UI coordinates to the GL origin. The editor displays the colour texture and adds manipulation handles. The player blits colour to the window. The geometry cache uses weak mesh ownership so the next draw evicts expired entries.

## LLM control

The normal editor runs without a model connection. With `--mcp`, the editor services requests alongside local input. With `--mcp-headless`, it waits on the pipe while idle and retains an OpenGL context for captures. Both modes run tool operations on the host thread.

1. [ModelChannel](editor/ModelChannel.cpp) reads bounded, newline-delimited messages and queues replies. [Control.cpp](src/orion/control/Control.cpp) negotiates the session and dispatches known tools.
2. [Schema.cpp](src/orion/control/Schema.cpp) defines the schemas used for discovery and validation. The adapter checks whether the editor is busy and compares any supplied revision against the observed authoring state.
3. [Tools.cpp](src/orion/control/Tools.cpp) stages edits and validates every entity in the candidate world, including untouched entities. A successful batch commits once to the shared document. A rejected batch or dry run leaves history untouched. During preview, inspection reads runtime state and authoring operations are blocked.
4. [Capture.cpp](editor/Capture.cpp) renders a clean 640 × 360 PNG for the client. Saving is explicit and limited to the original launch project while it remains current.

The revision tracks observed document changes within a session. It provides no external file locking. Compiled extensions run with host privileges. The [model control guide](docs/ModelControl.md) covers the seven tools, client configuration and limits.

## Offline terrain preparation

[MosaicGrid](tools/orion_geography.py) defines the projected extent and CRS. GridSampling pairs a vertex grid’s local origin and spacing with the measurement step, baseline, limits and optional tyre offsets. Use the same sampling parameters for grading and auditing. VertexConstraints holds the slope and optional ceiling, curvature and crossfall bounds. [BridgeSurvey](tools/orion_bridges.py) and [SubwaySite](tools/orion_subways.py) keep aligned elevations and nearby routes together.

Pass [BuildingOptions](tools/orion_buildings.py) to roof fitting and pair each set of sample points with its heights. [EntranceSurvey](tools/orion_plots.py) records mapped and inferred dividers separately. [FacilityContext](tools/orion_environment.py) supplies the transport surfaces, pedestrian reservations and local sport names. The facility planner reserves surveyed objects before adding inferred equipment.

Projects supply survey inputs separately from placement rules. [GradingContext](tools/orion_validation.py) groups optional sections, building masks and deck constraints. Elevations pairs the ground and surface arrays in Z, X order. [RoadTerrain](tools/orion_roads.py) borrows the editable ground, road mask and any protected or original cells. ProfileFit retains the shared edge budgets across passes.

For street imports, pass the mutable [LaneGraph](tools/orion_roundabouts.py) to departure fitting. Supply [SignSearch and ApproachPaint](tools/orion_junctions.py) for junction placements. [CrossingMap and Signals](tools/orion_crossings.py) carry survey evidence, while Markers and RefugeSize carry project dimensions in metres. [AccessEvidence](tools/orion_calming.py) keeps walking links and mapped restrictions separate from bollard spacing. [PowerSurvey and CrownClearance](tools/orion_power.py) supply equipment constraints and the project’s crown radius function. These Python records do not change the runtime file formats.

[orion_geography.py](tools/orion_geography.py) is an optional Python module outside the runtime dependency graph. Projects supply ordered north-up raster paths, projected EPSG code, west and north coordinates and extent in metres. The mosaic reads intersecting windows at one metre resolution. The project selects roads and supplies local X east, Z south lines, widths in metres and a boolean protection mask. It owns all source licences, classification rules, special structures and output encoding.

`VisualTrack` retains an observed direction flash for 60 ticks across unlit intervals. At a give-way, project the junction onto the approaching vehicle’s measured heading. If it can reach the junction during the gap check and the signalled side leads towards the waiting approach, account for a turn conflict. A flash never cancels a straight-path conflict. For roundabout entries, pass the public lane network to `LaneNetwork::giveWay` when the planned route omits the upstream rim.

A moving observation within 1.75 m of a circulating segment aligned within 30° follows that continuation. The gap check uses this forecast. This forecast uses no other driver’s route.

`SignalMemory` receives independently observed faces and markings from one driver. After 120 unseen ticks each expires independently. Associate a face with the nearest stripe end within one stripe length, allowing 1 m longitudinal offset and 15 degrees of skew from perpendicular. The host supplies visible samples, the intended path and the meaning of the aspect. No survey keys are used to link observations.

`LaneNetwork::stopDistance` intersects successive segments with the supplied finite stop line from its controlled side within 70 m. On ordered routes, `LaneNetwork::travelTime` sums remaining metres divided by each segment limit. `afterSeconds` advances an ordered route by elapsed free-flow time across speed changes and clamps at arrival. The optional cruise fraction in `speed` only lowers the preferred speed. Host projects supply driver preferences and scheduling policy.

[Junction alignment](tools/orion_roadside.py) indexes shared axis vertices. Pass surveyed widths, lane counts and flow to `junction_forks`. Near-straight continuations with differing counts or a half-width change above 0.5 m need review. For left-hand traffic, matched one-plus-one and two-plus-one forks yield a surface, separator and running curves. The caller checks protected features before applying them.

Use `align_fork_lanes` on directed sections and `check_lane_links` after all station adjustments. It reports a transverse step above 0.75 m and 20% of link length. This requires adjacent headings with dot product at least 0.9.

[Island paths](tools/orion_roads.py) group closed ring sections from `roundabout_limits`, subtract their full carriageway surfaces and test independent path axes for an interior intersection. Pass only paths at the same level to `island_paths`. The returned section indices identify islands with path evidence across survey seams. The project decides which sidewalk tags need that evidence.

[Roundabout exits](tools/orion_roundabouts.py) use `exit_arms` to trace clockwise rings in the east/south coordinate frame. Supply axis, width in metres and traversal sign, plus the indices of circulating ways. Each departure provides the available arc back to the previous arm, including across way seams. A two-way arm also supplies the following arc. The host chooses candidate radii and protected features for `arm_corner`, which fits paired returns together within half of each adjacent arc on two-way arms.

After building lane links, `ease_departures` preserves the rim, link indices and setbacks. When a later exit reduces heading change on both paths inside the pavement, parallel feeders can share it.

`lane_features` groups matching opposing centreline edges through degree-two vertices. Supply the same nonzero `LaneNode::shared` identifier to both directions. `LaneNetwork::sharedRoutes` builds local exercise journeys by tracing the straightest incoming connections and the default departure. `SharedTraffic::admit` takes a snapshot of stable fleet slots after signals and local hazards have limited their clear distances. Occupants have priority, followed by the existing grant and the nearest clear approach.

Other cars slow to hold 11 m before the first shared station. Empty slots relinquish grants. Use one coordinator per fleet and survey.

[Lane following](include/orion/Vehicle.h) uses directed stations from [lane_links](tools/orion_roads.py). Supply lane widths from left to right along the mapped axis in east/south coordinates. `lane_centres(widths, reverse=True)` reverses that order and returns signed offsets relative to reverse travel. The first offset is the leftmost lane centre in either direction. Use `deck_lane` to follow a straight constructed span across a curved survey alignment.

Use `approach_dashes` to exclude approach paint overlapping same-level circulating lanes. In [roundabout geometry](tools/orion_roundabouts.py), `exit_corner` intersects parallel offsets of two directed road axes to locate a tangent circle at a supplied radius. Union the returned paving with the original surface. Use `departure` on a dedicated branch to reduce changes in heading while retaining endpoint positions and the supplied clearance. Supply ordered axis endpoints, a signed normal offset and a positive speed in m/s per lane segment.

Links require exact shared endpoints. Through travel and similar offsets rank first. Crossings without shared nodes stay disconnected. A terminal station links to itself. Supply a branches list to `lane_links` to collect additional indexed successors, one compatible lane per outgoing arm.

Pass these pairs to `LaneNetwork`. Supply a sections list to collect the station ranges for `lane_features`. Directed ring axes separate circulating stations from ordinary roads. An outgoing non-ring arm marks an exit. Count physical arms once regardless of lane count.

Use `manoeuvres` on the extracted route to obtain signed junction turns and accumulated rim angles, including the last unused exit before departure. Positive angles run clockwise on an east/south map. The project selects regional signalling rules. The `destinations` method lists reachable stations by shortest directed distance. The `route` method uses Dijkstra’s algorithm to extract a finite ordered network between two stations without modifying the shared graph.

Use `followedBy` to look across two trips with a common endpoint. Each output row gives X, Z, speed, successor index and upstream holding distance in metres. Use `yield_setbacks` with incoming arms, priority polygons and vehicle clearance to mark only the incoming direction. At a positive setback, `LaneNetwork::giveWay` samples crossing and merging paths over 4–6 s. It follows lane links or free vehicle velocity. Pass a common snapshot of nearby vehicles on the same level.

Drivers wait for space beyond the turn and a clear gap. Once past the hold they continue subject to ordinary obstacle checks. For sight-limited drivers, advance `DriverVision::look` once per tick directly or through `DriverAttention::advance`. Process the current view before choosing the next head angle. Use the optional conflict position from `giveWay` to compute a cabin-relative bearing, positive right.

Queueing suspends routine glances. Sustained tracking counts toward the corresponding side check. Hold until the driver faces forward with both checks current. Supply cabin-relative offsets to `includes` and world sight segments to `blocked` for height-bounded barriers. Maintain one `VisualTrack` per observer and target.

Pass an observed world position or `std::nullopt` once per fixed tick. Motion is measured between real sightings. Missing samples project the last horizontal velocity at the observed height for up to 120 ticks. Clear the track on confirmed absence or identity change. Pass the resulting estimates as free velocities to avoid exposing private routes.

The simulation samples distance across links and plans a fixed-tick speed with 2.5 m/s² acceleration and 4 m/s² braking. Look ahead at least 50 m on clear roads, extending through the braking distance from the preferred speed plus 5 m. Use `signPace` to anticipate a visible lower speed across a directed span at 2 m/s². Use `targetSpeed` for rolling arrivals and `speed` for successive ticks. The caller supplies available travel after obstacle and vehicle clearances.

The speed planner limits the requested displacement to the available clearance. Physical stopping distance also depends on grip and vehicle condition.

For active cars, `FourWheelCar::pursue` uses pure pursuit. It samples the route 2.5 m ahead plus 0.48 s of travel. It then fits a circle from the rear axle. It converts curvature to a steering request using the current steering lock. The longitudinal controller compensates for road slope and resistance. `FourWheelCar::advance` applies the requested controls through four tyre contacts and accepts a service brake fraction from zero to one.

Forward speed depends on available force and drag. After resolving collisions, use `LaneNetwork::project` to find the nearest forward station within a local search window. The project chooses that window from the displacement it accepted.

[Road sections](tools/orion_roads.py) resolve one carriageway at a time. Supply a project RoadProfile and OSM-style tags to `resolve_section`. For two-way single-lane decks with pedestrian access, `shared_deck_ends` indexes endpoint and highway class. Before resolving unmeasured widths, `shared_profile` applies project walkway allowances to the deck and the class envelope to matching two-way single-lane approaches. This keeps a single traffic lane.

Use `crossing_ends` and `road_surface` to end asphalt at the abutments of spans over other roads and combine those cuts with the per-road sets from `junction_ends`. Supply connected ground roads in the same order. At a wider side-road exit, require two transverse arms at a shared vertex covering the cut. Then use a flat end. Each corner must project onto its arm within the segment length and half-width. Keep round ends for dead ends, unsupported bends and forward continuations.

A geometric crossing alone does not establish connectivity. Explicit metric width wins over conflicting per-lane widths. Consistent `width:lanes` preserves uneven lanes. Otherwise use the total count or sum directional counts, then fall back to the profile. `RoadSection.boundaries` yields offsets in the east/south frame.

Pass the same ordered sections to `grade` as the corresponding (line, width) pairs. Imports without sections retain the original grading behaviour.

[Kerb returns](tools/orion_returns.py) fit a project-supplied radius between distinct carriageway edges turning through 45 to 135 degrees. Add the returned area to the road and subtract it from raised paving before deriving the concrete strip. Short edges, single-surface bends and corners without a full paved tangent triangle retain their source outline.

Use `path_finishes` to partition the available ground-level walking surface after clipping roads, raised walks, obstacles and separate structures. Supply material preferences and explicit surface evidence independently of width. Preserve non-asphalt evidence and unmatched landing areas. Ignore isolated lines and points at touching boundaries, and check that both finishes together preserve the available area at survey precision.

For missing pavement data, `frontage_walks` accepts candidate centrelines, their carriageway widths, built-up polygons, footprints and independent path surfaces. Require the supplied minimum fraction of the line inside those polygons and at least two footprints within the search distance. Limit both verges to the vicinity of the supported section, with flat ends. Subtract mapped paths before merging the result with the other street finishes.

For a divided road meeting a single two-way carriageway, `split_edges` fits both outer edges together. Require three distinct endpoints, opposing one-way flows, matching summed widths within 1 mm and branches on opposite sides. Extend each outer edge only as far as its intersection with the first branch segment offset by half the branch width. Reject near-parallel or transverse branches, bends before the intersection and incomplete pairs. The returned triangles extend the carriageway. Each directed edge keeps the source side convention for the adjacent walk.

For roundabouts, pass the designated road indices to `roundabout_limits`. Merge exact endpoints into simple closed rings. Clip only exterior approaches that share a ring vertex and leave the circulating lane intact. Use the resulting ring and approach masks in `footway_surface`. The ring winding and source direction identify its inner side, which requires explicit footway evidence. Incomplete arcs keep their ordinary junction treatment.

The grader fits the supplied road lines to the shared ground grid. It samples the original terrain by bilinear interpolation at intervals of at most 1 m. Each station takes the median of its own elevation and the means of available symmetric pairs up to eight stations away. This preserves a steady incline while rejecting short outliers. At way ends there are fewer pairs, so sustained errors and errors at endpoints can survive.

For each metre cell, project its centre onto each nearby way and interpolate the filtered profile. Blend junction estimates with weights 1 / (1 + (distance / half-width)²). Taper linearly from 1.5 to 3 m beyond the edge. The extra margin supports the four-sample terrain corners. With sections, relax second differences exceeding the curvature target for up to 32 passes, fixing the two endpoints. Constant slopes have zero second difference.

Subtract camber ratio times lateral distance to the road radius. Taper the 10 cm survey allowance to zero over 1.5 m. A retained-camber profile uses the measured relief allowance of 8 cm instead. Apply the allowance once after blending junctions. To protect cliffs, reduce the correction linearly for differences from 3.5 to 5 m and skip larger differences. Leave protected cells unchanged.

The second pass examines road cells still above the review threshold. The project can supply its clipped carriageway mask. Otherwise the grader uses the centreline buffers. Each metre edge joins two four-sample terrain corners. The common pair cancels, leaving two positive and two negative samples.

Within three cells of a violation, the solver shares excess rise between adjustable samples and averages corrections where edges compete. It can undo a profile adjustment and move a reliable sample up to 0.40 m beyond the range between its measured and fitted values. Protected samples and separate levels stay fixed. Consistent inclines over eight metres that agree with the profile within 0.10 m retain the measured heights.

At unresolved road edges the solver reconsiders height discrepancies between 3.5 and 12 m. Require five road samples within 5 m matching their profiles within 35 cm. Fitted elevations must lie within 60 cm of the candidate. At least two off-road samples within two cells must continue the rise or drop by more than 3.5 m. This lets the solver extend a supported incline across a bank without applying that treatment to isolated holes. A qualifying sample can move between the survey and the fitted profile.

It gets no additional movement allowance. Protected samples never qualify.

The first pass through these constraints targets moderate slopes for up to 200 iterations to let corrections propagate along shared edges. Where both surfaces exceed 0.80 m per metre, it starts from the original grade. Later passes prioritise cells within the limit on either surface. The final check uses the exported centimetre precision and the same clamped corner averages as the hosts. If a previously acceptable cell exceeds the limit, restore its original support and repeat until the whole mask passes.

The limit is a check on newly introduced steepness. Existing steep roads can remain steep.

## Offline feature preparation

Use the modules in `tools/` with aligned ground and surface elevations in metres. Rows increase south and columns increase east from the outer north-west corner. Run feature extraction before grading changes terrain elevations. The project supplies source interpretation, land classes, architectural styles, filenames and output encoding.

- [Buildings](tools/orion_buildings.py) clips secondary outlines against primary footprints, clears routes using line, radius and covered status, and fits sections using project height and clearance settings. A footprint with no interior samples yields no building. A covered passage retains its upper outline and receives separate lower walls and a soffit. Cap triangles and wall edges exclude degeneracies at millimetre precision.
- `R42` `WalkingClearance` accepts projected ground routes, coverage flags and walking polygons. Call `resolve` for each outline after centreline clearance. Use the returned `joins` in pavement construction. An approach must share the portal endpoint with less than 30 degrees of deflection. The default reach is 15 m.

   Optional ground carriageways supply axes and full widths. Where three or more arms share a vertex, clear a reachable connected wall patch. It must overlap its lane and another walk by over 0.1 m². Elsewhere require at least two metre-grid samples and over 75% within 1.5 m of the ground. Report uncertain overlaps from 0.1 m², splits of open footprints and losses over 30% of ordinary ground solids or 75% of passage supports. Call `connect` after all resolutions to retain overhead links at shared walls with over 75% of at least two samples above 3 m.

   Links are confined to the covered cut. `retained_station` reprojects a fractional wall anchor onto a directed majority segment that still contains it.
- `R42` `facade_plan` takes owner-keyed solids and eligible wall runs, labelled points or building polygons, access lines and a minimum bay width per class. A point needs one covering owner. An area must cover more than half of both polygons. Conflicting classes stay unresolved. Supply every solid for obstruction tests, including owners without usable walls.

   Wall interiors lie on the right in east/south map view. For each run the result gives a whole bay count and a zero-based door index or −1. A zero count leaves the run plain. Choose the closest clear outward ray within the supplied reach (default 35 m) from a middle bay on runs with at least two bays. Residential frontage selection shares this ray test.
- `facade_names` accepts classified owners and tuples of geometry, class, name and priority. Points need a unique covering owner. Areas need containment or mutual majority overlap. Only names compatible with the existing class compete. Highest priority wins and distinct tied names produce review records. Projects decide the ranking and supported vocabulary.
- `R03` [Lettering::fitLine](include/orion/Lettering.h) returns centred ink triangles in metres with a uniform cap scale. [MeshBuilder::lettering](include/orion/MeshBuilder.h) maps those triangles to an upright face with a supplied reading direction. It derives the common shading normal from the panel axes to avoid precision loss on small glyphs far from the origin.
- `R42` `tenant_frontages` matches tenant points by unique coverage and unit polygons by majority area. It ranks wall candidates by the distance from the representative point to the proposed entrance plus clear outward distance to an approach. Scores within 5 cm of the best are ambiguous. Order the accepted projections along each wall, bound each half span by its nearest end and half of each neighbouring gap, and reject undersized units. Return intervals in wall metres plus review findings.
- `R03` `Elevation` builds a wall-local assembly. Positive depth follows the reading axis crossed with world up. A grid places individual panes behind its bars. A bow maps the vertices of fitted capitals to an elliptical arc with outward normals. A cover connects the wall to an outer edge of independent height.

   These parts add geometry only. The project supplies wall attachment, any structure behind the assembly, materials, height limits and ground support.
- `R03` `storefront` builds a 2.85 m high named assembly, facing the cross product of the supplied reading axis and world up. Projects choose colours, maximum pane widths, sill heights, awnings and optional display details. The salon, pharmacy, parcel, garment and flower treatments use layered coloured geometry scaled to the clear height and width of each pane. Projects map their own trade categories to these options. A sign-only assembly omits the door, posts, display and awning.

   The caller supplies the wall and checks terrain and clearance. For protected walls, pass the vertical extents of overlapping openings to `clearBand` before placing a fascia. The search skips the union of obstructed intervals, regardless of input order.

- [Roofs](tools/orion_roofs.py) accepts flat, gabled or unspecified shape hints. Each fitted section carries a ridge centre, cross-slope axis, half span, slope and eave elevation. The fitter can partition wings and stepped terraces. Pass the groups of fitted parts to `mapped_rows` to reconcile shared walls before writing project records.
- For a remaining simple pitched outline, `property_sections` accepts interior sites and an index of plot polygons. Each site needs its own unambiguous plot. A common boundary must cover at least 85% of the roof depth with at most 0.75 m of drift along the ridge.

   Project its midrange onto the ridge. Require each section to cover 20 m² and lie 85% in its plot, then pair internal edges at millimetre precision. An empty result keeps the original building. These geometric thresholds are fitting estimates.
- Estimate a common pitch from inner and outer surface bands. Every half-roof must improve its median absolute deviation. Test steps after removing the pitch, requiring consistent changes of 0.85–4 m on both slopes. Shift each section centre along the ridge for local fittings. The optional `frontage` helper selects one exterior eave at least 3.5 m long facing a supplied route within the project reach, excluding intervening structures.
- [Vegetation](tools/orion_vegetation.py) samples woodland peaks in eight-metre patches. Additional candidates come from five-metre patches, pass local canopy and project eligibility checks, then compete for space in descending height order. The project supplies eligibility and evidence callbacks on column and row arrays. Hedges use a metre exclusion grid and a half-metre eligibility mask.

### Roadside layout

For junction controls (`R45`), `approaches` indexes arms at shared vertices, including both directions through interior vertices. Add vertices at true connections before indexing. A geometric crossing alone creates no connection. Sample setbacks along the approach and use `turn` to classify travel from the incoming to the outgoing arm. Use `bands` for equal alternating widths within project bounds.

The project selects eligible traffic movements and sign text. Core lettering supports decimal digits and an arrow for oriented panels.

[Roadside layout](tools/orion_roadside.py) takes project-selected dimensions in metres. Pass a line to `dashes` for complete marks along the curve or to `frame` for the travel and left vectors in the east/south grid. A direction of −1 reverses both vectors. Use `stations` to distribute posts between setbacks. Reserve mapped positions first with `PostIndex.accept`.

It checks fixed geometry, junctions and earlier reservations, including those on other roads. Use `rail_panels` to clip a mapped alignment against exclusions before subdividing each straight section. The project decides what belongs on a road and supplies the assets, traffic rules and collision dimensions.

### Road profile checks at junctions

At an endpoint, compare four consecutive slopes against the bare-earth survey. Require a consistent direction, a survey peak at least as steep as the fitted end and integrated rise agreement within 10 cm. At a side-road junction, a terminal crossfall can reflect the grade of the through road. Require a shared interior vertex, two opposing surveyed shoulder slopes and three valid through-road stations with matching projected grades in both terrain grids. Keep blocked or contradictory samples under review. These checks classify existing terrain without modifying its elevation.

`shared_stop` traces an incoming junction arm upstream across bidirectional single lanes. Supply a graph of exact shared vertices, the shared and directionally separated road indices and any conflicting controls. It returns the first separated approach and the shared travel distance in metres, limiting placement to the next branch or control. Branches inside the shared section, loops and unsupported exits require review. Ordinary arms keep their original stations.

`FootwayPosts` measures the first pavement along the outward normal from the kerb. Fit the post centre at the supplied inset from its rear edge. Reject a clipped base, insufficient walking width or a pavement extending beyond the search limit. A bare verge can use the supplied fallback distance. Use `reserve` to check the rounded footprint, walking clearance and rear inset before the caller checks obstacles and reserves a site.

Supply a unit normal and project-specific post dimensions, search limit and verge offsets. An invalid trial leaves the site free for alternatives. Explicit validation reports `furniture.footway` on failure. The audit counts accepted posts on footways and verges separately. Keep surveyed positions independent of these estimates.

Protective bollards at narrowing crossings follow the kerb instead. Supply a maximum road-edge distance to check all four corners and flag missing protection while preserving the opening. Junction signs can retry between preferred upstream stations at a caller-supplied interval within the approach limit.

For alternating passing lanes, supply signed offsets and a half-taper length to `passing_lanes`. Include ineligible branches with a null offset to identify junctions. The solver follows connected sections through reversed digitisation, joins the separator at shared nodes and trims the broken divider at allocation changes. At a fork, pass the fitted split edges and any existing solid axes to `fork_separators`. The distance from the separator to each outer edge must match that branch’s width within 1 mm.

Extend the axis to the unique intersection of the two inner offsets on the immediate branch segments. Leave incomplete or conflicting forks unchanged. Use `deck_strokes` to split paint at bridge stations and interpolate deck elevations.

Use `paired_strokes` for parallel paint axes with a clear gap. `marker_row` merges connected sections before fitting a uniform pitch. `edge_markers` steps along the left side of the supplied travel direction, halving the pitch below a supplied bend radius. Projects choose placement rules and lens colours.

Use `Weather::night` to fade the sky, ambient light and sunlight while preserving local lights. A light’s optional `halfAngle` in degrees controls its soft cone around local negative Z. Values from 1 up to but excluding 90 select a beam. The default 180 retains omnidirectional illumination and is omitted on save.

Attach immutable `Downlights` to the active sky. `Weather::lampPower` controls the light field and lenses with `Vertex::switched` set to one. A GPU buffer indexes the fixed emitters in world XZ cells one light range wide. The shader rejects out-of-range candidates, including aliases in the wrapping index. After dynamic lights have reserved their cubemaps, up to four nearby fixed lights use remaining slots for shadows.

Shadow strength falls away before reassignment. Unshadowed fixtures continue to illuminate surfaces.

Set `Vertex::retroreflection` to one on front-facing reflector lenses. The material pass adds a narrow, tinted return from visible point lights, attenuated by distance, incidence and source-to-eye angle. The default zero leaves ordinary shaded surfaces unchanged. Rebuild consumers after the vertex layout change.

### Priority junctions

Each `Entry` also carries both priority arms and their available lengths. Use `priority_returns` with the project radius in metres and protected features to fit each side of a two-way approach. The same [tangent geometry](tools/orion_returns.py) serves roundabouts. Intersect road offsets to locate a circle centre, require both tangencies inside the available lengths and reject ambiguous intersections. Use `conflicting_returns` before applying the batch so overlapping neighbours are rejected independently of processing order.

`return_walks` checks both ends for pavement support. Supply the resulting road polygons to `FootwayPosts` to locate the revised kerb.

[Orion `R59`–`R60`](tools/orion_junctions.py) use exact shared road vertices. A route with rank zero excludes its junctions. First look for opposed arms that permit through travel and are at least as important as the other arms. At tied crossroads require unique continuity by source way or route name. Exclude forks into paired one-way carriageways, protected nodes and outbound-only arms. Send ambiguous choices to review.

When an intersection is skewed, compare the actual arm directions. Even when projected extensions align, an arm pointing away can remain safe. Require a unique higher class or a continuous route at a skewed crossroads. Callers can also identify a diagonal side road by tracing both through roads to a nearby vertex. Keep a single incoming one-way split free of inferred priority controls and respect explicit exclusions on incoming arms.

At three-arm junctions, check for two short terminal stubs before assigning priority. Each must end within four road widths without another junction or control. Follow access-only links beyond a short spur. When they reconnect to another public road, reject the turning-head inference. Leave turning space clear. Where a short fork meets the same through way twice, assess the two mouths individually and leave the internal split clear.

If the first pass is ambiguous, look for a continuous source way or a distinct route name corroborated by the branch angles. A project can group comparable local road classes. Only within that group can a lower-ranked continuous road take priority over a side road of equal or lesser width. The report records the geometric evidence for these inferences.

Supply incoming width, driving side and a metric profile. Intersect two offsets of the priority road edge with the incoming lane to fit complete dashes. At a survey edge, keep complete dashes with matching row counts. Require at least two dashes per row and two thirds of each row. Limit the approach to the next junction or protected point. A single private driveway ending on a continuous public street does not interrupt its approach.

Fit a hollow triangle only inside that envelope. Search the verge for a clear upstream-facing sign. Check the final paint against the lane, the main carriageway and the exported surface. An unavailable position goes to review. Incorrect facing or missing supporting geometry fails import.

After reserving the primary controls, use `approach_marks` to fit the project’s single row on the outgoing side. Follow the same major-road offset as the forward row. Start longitudinal warning strokes where that offset intersects the lane divider and follow the divider upstream. Stop at the first incomplete or conflicting stroke. Keep full-width and cropped layouts unchanged.

Check the incoming markings against their lane and all paint against the final road and export. Supplementary markings do not request an upright sign.

### Roundabout controls

`circulating_marks` takes a simple closed axis and metric stroke length, gap and width. It normalises winding and start point, then fits whole marks at uniform pitch with a half gap on each side of the seam. A positive metre tolerance enables tangent quadratic joins with bounded displacement before spacing the marks. Supply the merged ring from `roundabout_limits` once per junction. The project decides which mapped lanes qualify.

[Orion `R57`–`R58`](tools/orion_roundabouts.py) enumerate the two ends of each approach separately. Supply the road lines and widths, indices of circulating sections and travel directions (+1 forward, −1 backward, 0 both). Closed rings define the outer envelope and the unpaved island. Only connected incoming arms qualify.

Supply the driving side (+1 left, −1 right), inbound width and dash dimensions. Intersect the offset outer edge with the incoming lane band to centre complete marks on the arc. Test board positions progressively farther around and inside the island. The project supplies the blocked surfaces and reserves space against other posts. Validate the rounded sign position, full board extent, upstream facing and final paint coverage.

Missing placements go to review. Invalid exported geometry fails import.

### Traffic calming

[Orion `R54`–`R56`](tools/orion_calming.py) take a metric road graph and one mapped narrowing at a time. Use +1 for priority along the source way, −1 against it and zero for unknown. Reversing the source way also reverses the sign. Unknown priority goes to review without invented controls. Require one wider aligned arm at each end, no interior branches and an 8–35 m simple centreline.

Ease the half-width with the cubic 3t² − 2t³. Retain the centreline and surveyed elevations.

Supply transverse walking links, context and exclusions independently of the road profile. A transverse link sets the crossing station. Otherwise supported context selects the midpoint. Outside broad land-use polygons, the profile can supply a search distance from each kerb. Cast two rays across the midpoint and look for a walking route on one side and a building on the other.

A closer obstruction or carriageway blocks the evidence. Every opening needs continuous clear paving on each side. Check the reserved posts against the opening, validate approach roles and inspect the final landing and paint. For a dropped kerb, supply the run, warning depth and kerb margin to `dropped_kerbs`. It returns opposing lip endpoints, full-height rear midpoints, planar subdivisions and optional warning footprints.

Preserve the original pavement and split its triangles at panel edges. Use the greater of distance inward and distance past either lip endpoint, clamped to the run, as the rise fraction after dividing by the run. Blocked travel, obstructing posts and unusable generated openings fail import. Missing controls or uncertain layout produce geolocated review findings.

### Pedestrian crossings

For unmarked refuges, pass the road eligibility, path links, mapped sites, reserved geometry and project dimensions to [orion_crossings](tools/orion_crossings.py). Require a shared node, transverse access on both sides and uninterrupted lane clearance across the proposed footprint. Never infer through existing paint. A project can explicitly identify an unmarked island where the generated centre line needs interrupting. For split carriageways, require opposing one-way links sharing an endpoint and a path crossing an enclosed gap between them.

Clip raised ends to the gap, preserve the flush passage and keep both carriageways intact. Record unresolved mapped cases for review.

[orion_crossings](tools/orion_crossings.py) resolves stand-alone signal controls on a local metre grid. Supply centreline, width and exclusion flag for each road, explicit crossing positions, signal direction signs, pedestrian lines, competing controls and fixed obstacles. A shared signal vertex can represent both approaches. Two compatible stop positions 4–18 m apart on the same uninterrupted line can also define one site. Ambiguous partners stay separate.

Process explicit sites first. For inference, exclude competing controls and junctions within 10 m. Require two opposed through approaches and pedestrian links approaching both kerbs transversely within 2 m along the road. A parallel footway or an unexplained signal alone is insufficient. Only merge source controls after a complete layout fits.

The project supplies crossing dimensions and stud spacing. Check carriageway continuity, both landings, fixed obstacles, crop limits, earlier crossings and final control counts. Successful inferences and unresolved sites have coordinate records in the geometry audit. Use the returned landing and corridor polygons before populating vegetation or roadside objects.

### Pedestrian underpasses

[The subway fitter](tools/orion_subways.py) accepts a straight covered centreline, outward approach lines, a project profile, surface exclusions and the final metre terrain. It finds the minimum road elevation over the roof using the vertices of the clipped terrain triangles. After reserving the slab and clear height it fits level landings, ramp planes and discrete treads. Detached, obstructed and overlapping approaches reject the layout before any terrain is replaced.

[Underpass](include/orion/Underpass.h) indexes walking triangles by metre cell. Only open approaches replace terrain. The covered section keeps the original upper support for traffic and provides a lower support for walkers entering from the landings. The same triangle records supply the renderer and collision queries. Synthetic tests in `PedestrianSubways` check surface conservation, roof clearance and rejection cases.

The fitter tries the nominal 2.5 m portal setbacks first. It searches each end independently in 0.125 m increments between 1.25 and 4.5 m, keeping at least 4 m of passage covered. It rejects intersections with protected surface geometry and overlapping approaches. Each half of the roof is sampled separately, so the lower of the two ceiling limits controls the common floor. The closest feasible pair meeting the project’s ramp screen wins.

If no pair meets it, retain the closest feasible layout for review. Never raise the road or change the survey grid to make a ramp pass.

On short flights, the fitter uses up to 0.75 m of the 2 m setback. It keeps a clear landing centre and minimum tread run. A shifted ramp stops short of a transverse connecting branch.

Where an upper path crosses an opening, the fitter routes it around the rail above the lintel. It rejoins within three path widths on each side. Shared nodes bound the adjustment. Ambiguous connections and blocked continuations go to review. These search limits are reconstruction choices.

The final access surface interpolates to every terrain edge and diagonal crossing at the path join. A stair flight reserves up to a metre for the transition while preserving its minimum tread depth. The fitter clips adjoining path paint (P) to the original terrain triangles and removes duplicate raster fragments along the old alignment.

Upper guards (B) follow both portal tops and exposed retaining edges above the project drop threshold. Handrails (H) follow both sides of each flight with a 60 mm inset to keep them visible against the walls. Both records encode the two base points and the top of the first post. The project supplies heights and renders the rails with collision spans at the appropriate level. Tests check the continuity of both portal guards, clear access corridors and flush joins on sloping ground.

At a ramp head, inspect both continuations of the access way and separate paths sharing its upper node. Where a path runs into a handrail, end that rail and its retaining wall together. Fit the side of the ramp to the original terrain triangles across the opening while retaining the centreline grade. The fitter first reserves path half-width plus 80 mm. To avoid an exposed bank, it reduces clearance to 0.60, 0.45 or 0.36 m. These are simulation allowances for posts and walker collision.

No opening can consume more than half the ramp or reach the project's drop threshold. Stair handrails and paths without a shared node are excluded.

### Parcel boundaries

[orion_boundaries](tools/orion_boundaries.py) uses local metre coordinates, with columns east and rows south. Pass polygons and a crop to `network`. It clips original rings, retains holes, splits intersections and merges shared linework on a millimetre grid. The result contains candidate edges. A parcel alone never creates an obstacle.

- Pass explicit physical alignments to `panels` in priority order. A 0.25 m buffer around supplied obstacles cuts openings before subdivision into panels up to 2 m long. The audit reports removed lengths and conflicting alignments. Projects supply the material type, height and exclusions.
- Pass the metre ground and surface grids and a vector vegetation callback to `evidence`. It requires five consecutive metre stations with independent greenness, away from explicit features. Hedge candidates must rise 0.8–3 m above ground. They must exceed both flanks at 2.5 m by over 0.55 m. For tree candidates require 4–30 m with both flanks at 4 m below 65% of the centre height. These heuristic cutoffs favour narrow ridges over continuous woodland or roofs.
- Combine mapped `row_sites` and canopy candidates through [supported_crowns](tools/orion_vegetation.py), sharing crown support and 7 m spacing with other trees. Pass retained trunk centres, the metre exclusion mask and half-metre land eligibility to `plantings`. It separates hedge samples from trunks and drops isolated singles and pairs after clipping. Audit metrics count retained and rejected candidates. Invalid parcel outlines and conflicting mapped materials carry review coordinates.

### Contextual dividers and entrances

[orion_plots](tools/orion_plots.py) consumes local polygons, land-use zones paired with project profiles and actual building footprints. Supply original plots before cropping. `R51` requires at least 75% coverage by one profile and its specified size range. Built profiles require at least 20 m² of footprint overlap per plot. Only touching plots with the same profile contribute shared runs of at least 3 m. Different or ambiguous uses leave gaps.

`R52` orients entrances across the nearest route, falling back to an adjacent surveyed alignment or parcel edge within 1.5 m. Fit each jamb in 0.25 m steps and try a folded leaf. When needed, fall back to posts. If both jambs are blocked, check whether two building faces already frame a leafless opening within 10 cm of the expected jambs.

Otherwise retry along the same route at 25 cm intervals up to 1 m, checking orientation and clearance again. When a gate lies inside a wider crossing road, search away from the junction. Limit the search to one access width.

When neither arrangement fits, preserve a clear opening and report the location. A folded leaf points along the left-hand normal in Cartesian coordinates, with length 45% of the span capped at 1.55 m. Blend panel ends toward neighbouring measured heights within 1.6 m, limiting the change to 0.45 m over 1.5 m.

`R53` indexes large obstacle polygons in overlapping 80 m squares. Check runs in half-metre pieces, discard short fragments, subdivide and recheck at export precision. Audit duplicate or crossing dividers and open closed inferred loops. The report includes clipped length, panel counts, entrance counts and coordinates for unresolved entrances. Only supplementary geometry is disposable. The inference cannot establish legal access or detect unmapped gates.

### Terrain paging

For independent checks of rounded vertex grids, pass a GeometryAudit to `audit_grid_edges` and `audit_grid_roads`. The first checks the four axial edges of each selected cell. The second accepts local axes and widths, an origin and spacing, a sampling interval, a grade baseline, vehicle dimensions and review limits. It uses the same triangle weights as the crossfall solver, groups adjacent breaches per road and records the worst location for each run. Neither check modifies terrain.

For narrow pedestrian surfaces, use `grade_paths` with a signed centimetre grid and fixed mask, then `audit_grid_roads` with `tyres=None`. Supply route widths, grade, crossfall and grade-change limits. Optional tighter targets guide the fit. The solver combines coincident triangle corners before distributing corrections. Each free height stays within the initial range of its surrounding 3 × 3 samples.

After rounding, the solver reduces movements wherever they would introduce a new breach or worsen an existing one. Protected or conflicting cases remain in the audit.

`R32` provides `fit_deck_seats` to match centimetre terrain to supplied deck planes. Each approach strip is clipped against the same diagonal triangles as the runtime grid. Where adjacent seats share a vertex, the greatest interpolation weight selects the candidate. The difference between planes reaches its extrema at the clipped polygon vertices, so `deck_errors` checks those vertices. Incompatible protected or shared heights reject the fit before either grid changes.

Use `deck_ceiling` with `grade_vertices` to constrain free vertices under straight spans. With `apron=None`, `deck_errors` measures only terrain protrusion over the span.

`R32` also provides `repair_grid_roads` for signed centimetre grids. Each grade, grade change, crossfall and tyre displacement is a weighted difference of heights on the stored triangles. Use these weights to find the free vertices supporting failed measurements and two additional rings where shared measurements consume at least 85% of the limit. Solve connected groups independently. Each projection targets 4% inside the threshold with a further rounding allowance.

When a bounded centimetre change clears a violation without worsening any edge, commit it. The return value records the changed positions and before/after elevations in metres.

For road surfaces sampled at mesh vertices, `R32` provides `fit_road_grid` and `grade_vertices` in [orion_geography.py](tools/orion_geography.py). First fit measured station profiles to free vertices with a full cell diagonal of support around each road. For grading, supply elevations in metres, a mask of occupied cells, protected vertices, grid spacing in metres and a rise/run limit.

Optional transverse sections sample the same NW–SE triangles as playback. The solver alternates crossfall and curvature adjustments on supported runs before enforcing the edge limit. The solver bounds each cell’s horizontal and vertical edges. When fixed elevations prevent convergence, it leaves input unchanged.

[Terrain](include/orion/Terrain.h) maps a read-only, north-first grid of three-byte vertices. Each stores a little-endian signed centimetre height and a cover byte. The caller supplies the signed origin, metric extent and vertex spacing. Height follows the northwest–southeast triangle diagonal. Cover uses the nearest vertex.

For stitched tiles, fanHeight interpolates a subdivided edge and its opposite vertex, returning no override outside that fan. Distance to a tile rectangle selects the sample spacing or eviction. Projects own the band radii, geometry and scene lifetime.

### Transmission scenery

`R66` uses [survey topology](tools/orion_power.py) to select linked supports and [transmission geometry](src/orion/Transmission.cpp) to form two detail levels. The [file contract](docs/Environment.md#transmission-scenery) keeps regional dimensions and visibility bounds in the project.

### Electricity distribution

`R65` fits [distribution equipment](tools/orion_power.py) to explicit support topology, projected station sites and metre elevation grids. The shared [environment contract](docs/Environment.md#electricity-distribution) covers the import, rendering and collision rules.

## Geometry validation

Wrap an import in `with GeometryAudit(path) as audit` from [orion_validation](tools/orion_validation.py). Pass a JSON path. The context writes a sibling CSV containing errors and review items in descending measurement order within each issue. Exceptions propagate after the report records the failure. Stage project outputs until all checks pass.

Each geometry requirement has its own GoogleTest suite and matching [Python test class](tests/test_geometry.py). Run all of them with the geographic dependencies available using `ctest --preset headless -R "^Geometry"`, or select a single suite such as `^GeometryUnderpasses[.]`.

1. Use `outline` before clipping source polygons. GEOS repairs invalid topology and the audit rejects collapsed shapes. After fitting, pass (source label, Building, derived strip flag) triples to `reconcile_buildings`. Use the returned pairs for both mesh export and collision.

   The fitter retains pitched and compound roofs, then favours mapped footprints over buffered strips and higher flat caps over lower ones. It trims only a single flat section with overlapping wall heights. For ordinary buildings the intersection must cover at most 5% of the smaller outline and vanish under a 30 cm inward buffer. Passage conflicts and cuts leaving under 10% of the original area need review. Disconnected remnants retain the original roof profile.

   The aggregate discard limit for fragments is 0.01 m² per cut footprint. Pass the resulting labelled lower solids to `buildings` for an independent spatially indexed overlap check. Shared edges and overlaps up to 0.25 m² are ignored by default. Call `routes` on the half-metre obstruction mask after resolving clearance. Remaining blocked route samples stop the import.
2. Filter inferred trunks through `trees` with a boolean metre exclusion mask. The audit remembers accepted positions across batches. A height above 34 m prompts review by default. To corroborate a tall crown, supply an independent vegetation callback `evidence_at(x, z)` returning a boolean per pair of metre indices.

   Within a 7 × 7 window, require at least 20 unblocked cells reaching 80% of its height and ground relief below 10 m. The central 3 × 3 surface must vary by at least 0.5 m and its median must lie within 3 m of the summit.

   If that test is inconclusive, search an 11 × 11 window for a connected crown on the same side of a bank. Start at the candidate and follow four-way unblocked neighbours. Stay within 3 m of its base, 6 m of its top and 80% height. Require 20 connected cells and a 2 × 2 summit group within 3 m. Require 1 m between the 10th and 90th height percentiles.

   Independent vegetation evidence is required in either case. Both confirmed and uncertain tall crowns retain their measured heights.
3. For mapped spans call `audit.deck(line, width, ground, surface, source)` and export its local metre points and heights. [Bridge fitting](tools/orion_bridges.py) samples roughly every two metres, filters short outliers and retains steps confirmed by both surveys. On steep spans up to 3 m wide, find a lower surface between landings.

   Keep it within 20 cm of the line across 18 m. Require returns per station and two drops over 55 cm. Limit drops to 1.6 m and grades to 15%.

   Check the longitudinal grade after rounding to millimetres. For roads crossing the deck centreline, merge deck footprints separated by up to 8 m along the lower road. If a lower way ends before the approach samples, follow one equal-width continuation with direction cosine above 0.96. Stop at branches. If the inner 80% of the surveyed road agrees with the extended fit within 25 cm, retain ordinary grading.

   Use median ground heights from three metre-spaced samples centred 4 m outside each end. Interpolate the longitudinal rise, apply the supplied camber and reserve the lower carriageway plus 1.5 m of triangle support from upper approach blending. Fade over 2 m at either end. Keep protected samples fixed. Request review for short approaches, runs over 50 m or separation under 2 m. Also flag anchor grades over 25% or height ranges above 0.6 m.

   These are confidence checks for reconstruction, not clearance guarantees. Pass the resulting list as `decks` and the matching surface grid as `surface` to `grade`. Supply all ground roads and protect water and buildings. Orion excludes deck-only cells within flat-ended footprints and retains independently mapped roads beneath them. Road endpoints within 1 cm identify connected approaches.

   The fitter looks up to 16 m outwards for continuous surface returns reaching bare earth within 20 cm. It blends supported joins across the road and checks the stored centreline step against 30 cm. Unresolved grades and steps appear separately in the report.

For road crossings with flat asphalt ends, set `Deck.road_lift` to the approach mesh offset in metres. After grading, Orion checks each connected end across its full width and up to three adjoining segments, stopping at half the span. It samples every intersection with the metre grid and its diagonals. At the seam it fits the road surface to deck height. Beneath the deck it only limits the maximum terrain height.

A weighted projection distributes corrections over the nine samples contributing to each triangle pair and skips protected samples. The target clearance is 12 mm inside the span. Errors above 25 cm need review. Smaller corrections on the centimetre grid must improve worst error and clear the deck by 5 mm. They must meet approaches within 20 mm without steepening edges. These are simulation tolerances.

`bridge.abutment` reports the larger of the absolute road step and the shortfall against target clearance.

For walking decks, call `connect_paths` before exporting the deck or painting paths. Supply the original span and a sequence of (path, clear width) pairs excluding stairs. For a drop over 30 cm, require a unique shared endpoint and width agreement within 25 cm. First try a straight continuation with under 15 cm lateral divergence. Sample every metre for up to 26 m.

Require two consecutive cross sections matching median surface return within 12 cm. Terrain variation across edges and centre must stay within 12 cm. The straight extension must follow the measured surface within 15 cm at every station and stay within 12% grade. These are reconstruction tolerances. They do not establish accessibility. Uncertain connected approaches receive a `bridge.path_join` review.

Before export, intersect the full width of each new segment with the triangulated terrain. The difference between these planes reaches its minimum at a clipped vertex. Raise both stations of each affected segment by the smallest whole millimetre correction that gives at least 6 mm of clearance. Adjacent segments share the larger correction. When an extension moves the original span or needs over 30 mm of lift, reject it.

These offsets prevent rendering overlap and leave the survey grid intact. Apply each cut to its matching ground path and extend material under the landing. Run `check_joins` on extended ends after grading.

If the first leg ends too soon, follow the connected path at metre intervals through gentle bends. For a wider parallel road deck, search up to 150 m. Bound the search by road length plus 6 m. Each station needs independent surface evidence outside the road footprint within 22 cm of the companion profile. Allow at most four consecutive obscured stations with plausible railing returns 0.65–1.35 m above it. Require two consecutive bank sections within 16 cm of the profile with under 14 cm of cross-section relief.

Check every fitted segment against terrain and keep rise within 12 cm per sampled metre. Protect the landing samples from verge grading while allowing lower carriageways to retain their own profiles.

A footway ending entirely on a wider deck can reach land on that deck. Require a parallel overlap within 18 cm vertically and a unique supported exit. Probe the walking corridor every 25 cm until finding two metres of stable bank. Stop once the centreline leaves the wider deck. Suppress only generated rails inside a co-level deck or at a supported exit. Export each segment’s `open_sides` mask to both rendering and collision.

For inferred wall strips, `clear_bridge_wall` trims thickness for 60 cm clearance. The surveyed axis must retain at least 10 cm. Conflicts with the axis or a disconnected result require review. These numerical thresholds are reconstruction assumptions.

4. Call `grade` once in place of direct grading. It measures the steepest of four metre edges per cell. It compares rounded centimetre terrain before and after correction. The default threshold is 0.30 m per metre. Each 10 m square can have one repaired group and one review group.

   Measurements refer to the worst original or remaining cell respectively. For review groups, `touching_protected` counts cells sharing any of their nine terrain samples with the protection mask. This is a review hint, not a diagnosis. With profiles, check the finished terrain triangles along clipped lines at least 6 m long. Sample at roughly 3 m intervals.

   Measure centreline grade over two intervals, vertical curvature by second differences divided by squared spacing, and crossfall from the centre to 80% of each half-width. Samples outside the carriageway mask are excluded. For isolated excesses, project corrections through the triangle interpolation weights, spreading changes to adjacent free cells and limiting each sample to 20 cm. Pin endpoints and the nine samples supporting each road cell shared with a protected footprint. Preserve survey-backed climbs.

   Recheck every overlapping stretch and the affected metre edges at stored precision. Roll back changes causing new violations, exceeding the previous peak, or adding over five percentage points to an edge beyond its surveyed slope. An existing grade excess can move toward its surveyed value. For unresolved curvature and crossfall, fit the neighbouring profiles and metre edges together. Correct a one-sided bank only where opposite crossfalls do not indicate a tilted road.

   If the joint fit leaves residuals, retry bends and then shoulders separately with an extra ring of free road samples. For a remaining crossfall, retry only when interpolation uses reserved road samples beside a building. Keep the building mask fixed. Exclude contacts shared with hard exclusions or within the deck half-width plus two metres of its centreline. Keep the endpoint anchors and the support ring around other protected road cells fixed.

   All fits share the original 20 cm and metre-edge limits. Measure incidental grade changes across the joint and wider fits from the same baseline. Reject incidental grade shifts above one percentage point on steep sections or 2.5 points elsewhere. Check every excessive grade against the original terrain. Both surfaces must sustain at least 65% of the limit in the same direction for three consecutive measurements including the excess.

   Confirm a direct match within 2.5 percentage points where the survey reaches the limit within half a point. For noisy returns, require the mean surveyed and fitted grades to agree within 1.5 points and each pair within five points. The three-station mean must reach the limit. Otherwise the five-station window must hold direction within half a point on average. A separate check covers runs of at least three consecutive excessive grades where both surfaces reach the limit throughout in the same direction. Require each fitted grade to agree within a third of its surveyed magnitude.

   Integrate their difference between station centres by the trapezoidal rule and limit the range of accumulated drift to 40 cm, twice the sample budget. Keep blocked stations under review. Record the worst magnitude before and after refinement per measure per clipped stretch. The nearest reference line is a locator and can differ from the contributing way at junctions.
5. Supply `building_mask` as a boolean grid. Supply `walls` with source, footprint, foundation and lowest eaves elevations in metres. Keep water and other absolute exclusions in `blocked`.

   Both masks are fixed during the first fit. For residual slopes outside lower footprints, Orion moves shared samples towards the centreline. Limit movement to 2.5 m.

   It skips bridge approaches, deep interior samples and targets below the foundation plus 20 cm or at or above the wall top. Upward movement stops 50 cm below the top. The first pass targets 8% or a lower review limit. Movement stays between current and fitted heights, preserving steeper profiles. The second prioritises the review limit across neighbouring cells. The solver checks adjacent edges at stored precision and rolls back any corrections that create or worsen steep cells.

   The report counts resolved cells in `wall_cells_resolved`.
6. Call `foundations` on lower walls after grading. It samples boundaries at intervals of at most 0.5 m against the terrain diagonal. The default review tolerance is 0.10 m. Intentional openings and overlapping structures need project interpretation.

## Verification map

Each requirement below has a scoped [symbolic proof](verification/smt/) and a runtime suite. The [verification boundary](verification/TCB.md) describes assumptions and remaining test responsibilities. The generated matrix records the exact property proved for each ID.

| Requirements | Where to look |
|---|---|
| `R35` | [Finite deck support for walkers and tyres](include/orion/Navigation.h) and [approach and joint tests](tests/CoreTests.cpp) |
| `R34` | [GeometryValidation](tests/test_geometry.py) — Check report contents after route rejection and successful recovery. |
| `R36` | [GeometrySections](tests/test_geometry.py) — Check mapped widths, shared approaches, side-road caps and asphalt extents at crossings. |
| `R37` | [GeometryProfiles](tests/test_geometry.py) — Check protected hills, bounded corrections, neighbouring edges and steady climbs. |
| `R38` | [GeometryGrades](tests/test_geometry.py) — Check climbs, descents, bank support, perimeter rounding and protected cells. |
| `R39` | [GeometryWalls](tests/test_geometry.py) — Vary road width, wall height and exclusions beside a sloping road. |
| `R40` | [GeometryDecks](tests/test_geometry.py) — Check rail returns, steps, uncertain joins, malformed spans and sustained deck inclines. |
| `R41` | [GeometryUnderpasses](tests/test_geometry.py) — Check skew spans, split ways, branches, lower road isolation, insufficient separation and survey edges. |
| `R42` | [GeometryBuildings](tests/test_geometry.py) — Check polygon repair, cap coverage, passage and pavement clearance, foundation gaps, tenant placement and façade matching. |
| `R51` | [BoundaryContext](tests/test_geometry.py) — Verify matching plot support and rejection of unsupported edges. |
| `R52` | [BoundaryAccess](tests/test_geometry.py) — Check opening direction, fallback posts and end heights. |
| `R54` | [TrafficCalming](tests/test_geometry.py) — Taper, direction reversal and ambiguous arms. |
| `R55` | [InformalCrossing](tests/test_geometry.py) — Walking evidence and exclusion checks. |
| `R56` | [CalmingValidation](tests/test_geometry.py) — Control roles, clear travel, posts and final finishes. |
| `R57` | [RoundaboutEntries](tests/test_geometry.py) — Connected arms, travel direction, lane side and curved entry markings. |
| `R58` | [RoundaboutBoards](tests/test_geometry.py) — Placement fallback, clearance, facing and paint validation. |
| `R59` | [JunctionPriority](tests/test_geometry.py) — Topology, split ways, travel and ambiguous priority. |
| `R60` | [JunctionYield](tests/test_geometry.py) — Incoming widths, short approaches, sign and paint validation. |
| `R61` | [FacilityLayout](tests/test_geometry.py) — Classification, placement and provenance of mapped equipment. |
| `R62` | [RecreationGeometry](tests/test_geometry.py) — Ground profiles, pitches, playgrounds and skate bowls. |
| `R63` | [AmenityPlacement](tests/test_geometry.py) — Furniture alignment and pedestrian clearance. |
| `R53` | [BoundaryValidation](tests/test_geometry.py) — Exercise clearance, invalid profiles, duplicate removal and recovery. |
| `R49` | [CrossingInference](tests/test_geometry.py) — Opposed signals, split alignments, conflicting purposes and walking evidence. |
| `R50` | [CrossingLayout](tests/test_geometry.py) — Transverse studs, flush approaches, obstacle rejection, missing controls and unmarked refuges. |
| `R46` | [ParcelNetwork](tests/test_geometry.py) — Shared edges, crop limits, holes and invalid rings. |
| `R47` | [BoundaryEvidence](tests/test_geometry.py) — Ridge support, mapped priority, canopy spacing and bare terrain. |
| `R48` | [BoundaryClearance](tests/test_geometry.py) — Obstructions, duplicate and conflicting panels, gaps and fragments. |
| `R45` | [RoadControls](tests/test_geometry.py) — Check setbacks, approach orientation, turn classification and stripe bounds. |
| `R44` | [RoadsideLayout](tests/test_geometry.py) — Check paint dimensions, direction, shared approaches, section grouping, post spacing, exclusions and rail gaps. |
| `R43` | [GeometryTrees](tests/test_geometry.py) — Check independent canopy evidence, blocked, repeated, unsupported and unusually tall crowns. |
| `R33` | [Offline feature preparation](#offline-feature-preparation) and [synthetic feature tests](tests/test_features.py) |
| `R32` | [Offline terrain preparation](tools/orion_geography.py) and [synthetic survey tests](tests/test_terrain.py) |
| `R30`–`R31` | [Contact impulses and mechanical wear](src/orion/Vehicle.cpp), [fixed obstacle normals](src/orion/Navigation.cpp) and [vehicle tests](tests/CoreTests.cpp) |
| `R64` | [LaneFollowing](tests/CoreTests.cpp) and [directed lane links](tests/test_geometry.py) — Check shared-lane admission, release and exercise routes. |
| `R29` | [Four-wheel suspension and combined tyre forces](src/orion/Vehicle.cpp) and [contact tests](tests/CoreTests.cpp) |
| `R28` | [Bicycle steering and vehicle speed](include/orion/Navigation.h) with [fixed-tick tests](tests/CoreTests.cpp) |
| `R20`–`R27` | [Flight, payloads, bipeds, cameras, clearance, walker dynamics and jumping](tests/CoreTests.cpp) and [door and lift components](tests/ComponentTests.cpp) |
| `R01`–`R04` and `R11` | [Graph, history, registration, fixed steps and systems](tests/CoreTests.cpp) |
| `R05`–`R07` | [Mesh input, persistence and extraction](tests/DataTests.cpp) |
| `R08` and linked module coverage for `R03` | [Real OpenGL readback and project behaviours](tests/GraphicsTests.cpp) |
| `R09`–`R10` and `R16` | [Editor interaction, independent player processes and launcher arguments](tests/HostTests.cpp) plus [device playback and recovery](tests/GraphicsTests.cpp) |
| `R12`–`R16` | [Protocol, edits, preview, save scope and launcher](tests/ControlTests.cpp) and [end-to-end stdio](tests/Mcp.cmake) |
| `R18` | [Desktop mouse capture](src/orion/desktop/Desktop.cpp) and [focus, camera and motion tests](tests/GraphicsTests.cpp) |
| `R65` | [Support topology and terrain clearance](tests/test_geometry.py) and [record validation, wires and solids](tests/CoreTests.cpp) |
| `R66` | [Transmission topology](tests/test_geometry.py), [tower and wire geometry](tests/CoreTests.cpp) and [sky range](tests/DataTests.cpp) |
| `R67` | [Terrain paging, interpolation and distance bands](tests/DataTests.cpp) |
| `R68`–`R71` | [Utility topology, validation, pipe profiles and balance](src/orion/Utility.cpp) and [synthetic network tests](tests/UtilityTests.cpp) |
| `R72`–`R77` | [Head, pipe resistance, gravity, storage, pump and valve controls](src/orion/Hydraulics.cpp) and [hydraulic tests](tests/HydraulicTests.cpp) |
| `R78`–`R81` | [Treatment, class boundaries, rain capture and releases](src/orion/Hydraulics.cpp) and [process tests](tests/ProcessTests.cpp) |
| `R82`–`R84` | [Pipe damage, device power and service isolation](src/orion/Hydraulics.cpp) and [incident tests](tests/IncidentTests.cpp) |
| `R85` | [Inspection meshes](src/orion/UtilityView.cpp), [depth layers](src/orion/graphics/Renderer.cpp) and [rendering checks](tests/GraphicsTests.cpp) |
| `R86` | [Completed-step diagnostics](src/orion/Hydraulics.cpp) and [snapshot tests](tests/IncidentTests.cpp) |
| `R87` | [Session-owned utility systems](include/orion/Utility.h) and [restart and pause checks](tests/UtilityTests.cpp) |
| `R88` | `U01` field evidence and direct support, [AttributeBasis](tests/GenerationTests.cpp) |
| `R89` | `U02` acyclic parent closure, [LineageClosure](tests/GenerationTests.cpp) |
| `R90` | `U03` original observations and conflicts, [ObservationRetention](tests/GenerationTests.cpp) |
| `R91` | `U01` types, units and bounds, [GenerationMeasures](tests/GenerationTests.cpp) |
| `R92` | `U04` stable semantic IDs and collision checks, [GenerationIdentity](tests/GenerationTests.cpp) |
| `R93` | `U04` canonical output, [StableGeneration](tests/GenerationTests.cpp) |
| `R94` | `U05` input manifest and payload integrity, [GenerationManifest](tests/GenerationTests.cpp) |
| `R95` | `U05` evidence to validated graph, [GeneratedTopology](tests/GenerationTests.cpp) |
| `R96` | `U05` publication and recovery, [CandidatePublication](tests/GenerationTests.cpp) |
| `R97` | `U06` [UniqueConsumers](tests/RoutingTests.cpp) |
| `R98` | `U06` [DemandInventory](tests/RoutingTests.cpp) |
| `R99` | `U07` [PeriodicLoads](tests/RoutingTests.cpp) |
| `R100` | `U07` [LoadPlayback](tests/RoutingTests.cpp) |
| `R101` | `U08` [CorridorTopology](tests/RoutingTests.cpp) |
| `R102` | `U08` [CorridorExclusions](tests/RoutingTests.cpp) |
| `R103` | `U09` [ConstrainedPaths](tests/RoutingTests.cpp) |
| `R104` | `U09` [RouteOrdering](tests/RoutingTests.cpp) |
| `R105` | `U10` [CatchmentPartition](tests/RoutingTests.cpp) |
| `R106` | `U10` [CatchmentBalance](tests/RoutingTests.cpp) |
| `R107` | `U11` [SupplyBoundaries](tests/SupplyTests.cpp) |
| `R108` | `U11` [SupplyAdmission](tests/SupplyTests.cpp) |
| `R109` | `U12` [PressureDistricts](tests/SupplyTests.cpp) |
| `R110` | `U12` [PressureBands](tests/SupplyTests.cpp) |
| `R111` | `U13` [StorageSizing](tests/SupplyTests.cpp) |
| `R112` | `U13` [StorageCycles](tests/SupplyTests.cpp) |
| `R113` | `U14` [CatalogueSizing](tests/SupplyTests.cpp) |
| `R114` | `U14` [ObservedBores](tests/SupplyTests.cpp) |
| `R115` | `U15` [BoostSelection](tests/SupplyTests.cpp) |
| `R116` | `U15` [DirectedBoost](tests/SupplyTests.cpp) |
| `R117` | `U16` [IsolationDesign](tests/SupplyTests.cpp) |
| `R118` | `U16` [IsolationImpact](tests/SupplyTests.cpp) |
| `R119` | `U17` [GravityProfiles](tests/SewerTests.cpp) |
| `R120` | `U17` [GravitySpans](tests/SewerTests.cpp) |
| `R121` | `U18` [CollectorLoads](tests/SewerTests.cpp) |
| `R122` | `U18` [CollectorBalance](tests/SewerTests.cpp) |
| `R123` | `U19` [LiftControl](tests/SewerTests.cpp) |
| `R124` | `U19` [LiftPermissions](tests/SewerTests.cpp) |
| `R125` | `U20` [RisingMains](tests/SewerTests.cpp) |
| `R126` | `U20` [LiftGrants](tests/SewerTests.cpp) |
| `R127` | `U21` [SewerSeparation](tests/SewerTests.cpp) |
| `R128` | `U21` [SewerClearance](tests/SewerTests.cpp) |
| `R129` | `U22` [SurfacePartition](tests/DrainageTests.cpp) |
| `R130` | `U22` [SurfaceFlats](tests/DrainageTests.cpp) |
| `R131` | `U23` [RunoffYield](tests/DrainageTests.cpp) |
| `R132` | `U23` [RunoffCarry](tests/DrainageTests.cpp) |
| `R133` | `U24` [InletAllocation](tests/DrainageTests.cpp) |
| `R134` | `U24` [InletIdentity](tests/DrainageTests.cpp) |
| `R135` | `U25` [SurchargeExchange](tests/DrainageTests.cpp) |
| `R136` | `U25` [SurchargeTiming](tests/DrainageTests.cpp) |
| `R137` | `U26` [FloodContinuity](tests/DrainageTests.cpp) |
| `R138` | `U26` [SurfaceExits](tests/DrainageTests.cpp) |
| `R139` | `U27` [ProcessChains](tests/OperationTests.cpp) |
| `R140` | `U27` [ProcessBuffers](tests/OperationTests.cpp) |
| `R141` | `U28` [OutletBudgets](tests/OperationTests.cpp) |
| `R142` | `U28` [OutletAccounting](tests/OperationTests.cpp) |
| `R143` | `U29` [DutySchedules](tests/OperationTests.cpp) |
| `R144` | `U29` [DutyPermissions](tests/OperationTests.cpp) |
| `R145` | `U30` [DelayedReturns](tests/OperationTests.cpp) |
| `R146` | `U30` [ReturnExpiry](tests/OperationTests.cpp) |
| `R147` | `U31` [SystemLedger](tests/OperationTests.cpp) |
| `R148` | `U31` [LedgerLimits](tests/OperationTests.cpp) |
| `R149` | `U32` [RestartContinuity](tests/OperationTests.cpp) |
| `R150` | `U32` [OperationIsolation](tests/OperationTests.cpp) |
| `R151` | `U33` [NetworkBalance](tests/ValidationTests.cpp) |
| `R152` | `U33` [BalanceResiduals](tests/ValidationTests.cpp) |
| `R153` | `U34` [SolverLimits](tests/ValidationTests.cpp) |
| `R154` | `U34` [SolverRollback](tests/ValidationTests.cpp) |
| `R155` | `U35` [ScenarioValidation](tests/ValidationTests.cpp) |
| `R156` | `U35` [ScenarioLimits](tests/ValidationTests.cpp) |
| `R157` | `U36` [GenerationBudgets](tests/ValidationTests.cpp) |
| `R158` | `U36` [LatencyDistribution](tests/ValidationTests.cpp) |
| `R159` | `U37` [EvidenceSelection](tests/ValidationTests.cpp) |
| `R160` | `U37` [InspectionIsolation](tests/ValidationTests.cpp) |
| `R161` | `U38` [DiagnosticTrace](tests/ValidationTests.cpp) |
| `R162` | `U38` [ReadingLifetime](tests/ValidationTests.cpp) |
| `R163` | `U39` [StudyClosure](tests/AssemblyTests.cpp) |
| `R164` | `U39` [StudyCompatibility](tests/AssemblyTests.cpp) |
| `R165` | `U40` [SemanticBindings](tests/AssemblyTests.cpp) |
| `R166` | `U40` [AssemblyReplay](tests/AssemblyTests.cpp) |
| `R167` | `U41` [FieldComposition](tests/AssemblyTests.cpp) |
| `R168` | `U41` [AssemblyLineage](tests/AssemblyTests.cpp) |
| `R169` | `U42` [InterfaceJoins](tests/AssemblyTests.cpp) |
| `R170` | `U42` [ConversionInterfaces](tests/AssemblyTests.cpp) |
| `R171` | `U43` [AssemblyInventory](tests/AssemblyTests.cpp) |
| `R172` | `U43` [AssemblyQuantities](tests/AssemblyTests.cpp) |
| `R173` | `U44` [SupplyFrontiers](tests/DistributionTests.cpp) |
| `R174` | `U44` [PotableInterfaces](tests/DistributionTests.cpp) |
| `R175` | `U45` [SharedTrunks](tests/DistributionTests.cpp) |
| `R176` | `U45` [CoincidentSizing](tests/DistributionTests.cpp) |
| `R177` | `U46` [StorageContinuity](tests/DistributionTests.cpp) |
| `R178` | `U46` [ReserveSizing](tests/DistributionTests.cpp) |
| `R179` | `U47` [JointPressure](tests/DistributionTests.cpp) |
| `R180` | `U47` [DistributionBands](tests/DistributionTests.cpp) |
| `R181` | `U48` [SupplyContingency](tests/DistributionTests.cpp) |
| `R182` | `U48` [DistributionReplay](tests/DistributionTests.cpp) |
| `R183` | `U49` [CollectorContinuation](tests/CollectionTests.cpp) |
| `R184` | `U49` [ExtensionBounds](tests/CollectionTests.cpp) |
| `R185` | `U50` [ProfileCompatibility](tests/CollectionTests.cpp) |
| `R186` | `U50` [CollectionClearance](tests/CollectionTests.cpp) |
| `R187` | `U51` [TransferStations](tests/CollectionTests.cpp) |
| `R188` | `U51` [TransferDuty](tests/CollectionTests.cpp) |
| `R189` | `U52` [TerminalReservations](tests/CollectionTests.cpp) |
| `R190` | `U52` [CollectionReceipts](tests/CollectionTests.cpp) |
| `R191` | `U53` [CollectionPersistence](tests/CollectionTests.cpp) |
| `R192` | `U53` [CollectionSurcharge](tests/CollectionTests.cpp) |
| `R193` | `U54` [StormOwnership](tests/StormTests.cpp) |
| `R194` | `U54` [StormConnectivity](tests/StormTests.cpp) |
| `R195` | `U55` [StormSources](tests/StormTests.cpp) |
| `R196` | `U55` [StormCarry](tests/StormTests.cpp) |
| `R197` | `U56` [StormBindings](tests/StormTests.cpp) |
| `R198` | `U56` [StormCapture](tests/StormTests.cpp) |
| `R199` | `U57` [StormReturns](tests/StormTests.cpp) |
| `R200` | `U57` [StormBackpressure](tests/StormTests.cpp) |
| `R201` | `U58` [StormBalance](tests/StormTests.cpp) |
| `R202` | `U58` [StormRollover](tests/StormTests.cpp) |
| `R203` | `U59` [WorksRecipes](tests/WorksTests.cpp) |
| `R204` | `U59` [WorksInterlocks](tests/WorksTests.cpp) |
| `R205` | `U60` [WorksHeadroom](tests/WorksTests.cpp) |
| `R206` | `U60` [WorksBuffers](tests/WorksTests.cpp) |
| `R207` | `U61` [ServiceFractions](tests/WorksTests.cpp) |
| `R208` | `U61` [ServiceExpiry](tests/WorksTests.cpp) |
| `R209` | `U62` [WorksAuthority](tests/WorksTests.cpp) |
| `R210` | `U62` [WorksReceipts](tests/WorksTests.cpp) |
| `R211` | `U63` [WorksBalance](tests/WorksTests.cpp) |
| `R212` | `U63` [WorksRollback](tests/WorksTests.cpp) |
| `R213` | `U64` [BundleEncoding](tests/OperatingBundleTests.cpp) |
| `R214` | `U64` [BundleClosure](tests/OperatingBundleTests.cpp) |
| `R215` | `U65` [InstallationConflicts](tests/OperatingBundleTests.cpp) |
| `R216` | `U65` [InstallationReaders](tests/OperatingBundleTests.cpp) |
| `R217` | `U66` [PlayCopies](tests/OperatingBundleTests.cpp) |
| `R218` | `U66` [PlayRestart](tests/OperatingBundleTests.cpp) |
| `R219` | `U67` [PublicationPicks](tests/OperatingBundleTests.cpp) |
| `R220` | `U67` [PublicationReadings](tests/OperatingBundleTests.cpp) |
| `R221` | `U68` [ExportAncestry](tests/OperatingBundleTests.cpp) |
| `R222` | `U68` [SourceRecovery](tests/OperatingBundleTests.cpp) |
| `R223` | `U69` [ReplayEvents](tests/AcceptanceTests.cpp) |
| `R224` | `U69` [ReplayCompletion](tests/AcceptanceTests.cpp) |
| `R225` | `U70` [DistrictRegister](tests/AcceptanceTests.cpp) |
| `R226` | `U70` [DistrictVerdicts](tests/AcceptanceTests.cpp) |
| `R227` | `U71` [ClassConservation](tests/AcceptanceTests.cpp) |
| `R228` | `U71` [EnduranceContinuity](tests/AcceptanceTests.cpp) |
| `R229` | `U72` [WorkloadProcesses](tests/AcceptanceTests.cpp) |
| `R230` | `U72` [WorkloadSeries](tests/AcceptanceTests.cpp) |
| `R231` | `U73` [AcceptanceIdentity](tests/AcceptanceTests.cpp) |
| `R232` | `U73` [AcceptanceDecision](tests/AcceptanceTests.cpp) |
| `R233` | `U74` [ServiceCensus](tests/DemandTests.cpp) |
| `R234` | `U74` [CensusTotals](tests/DemandTests.cpp) |
| `R235` | `U75` [DemandObservations](tests/DemandTests.cpp) |
| `R236` | `U75` [DemandLineage](tests/DemandTests.cpp) |
| `R237` | `U76` [EnvelopeBounds](tests/DemandTests.cpp) |
| `R238` | `U76` [ProfileEligibility](tests/DemandTests.cpp) |
| `R239` | `U77` [WeightedShares](tests/DemandTests.cpp) |
| `R240` | `U77` [ShareValidation](tests/DemandTests.cpp) |
| `R241` | `U78` [DailyPulses](tests/DemandTests.cpp) |
| `R242` | `U78` [PulseContinuity](tests/DemandTests.cpp) |
| `R243` | `U79` [FeedPortfolio](tests/PotableTests.cpp) |
| `R244` | `U79` [FeedBudget](tests/PotableTests.cpp) |
| `R245` | `U80` [MainFrontiers](tests/PotableTests.cpp) |
| `R246` | `U80` [MainPaths](tests/PotableTests.cpp) |
| `R247` | `U81` [JointMainLoads](tests/PotableTests.cpp) |
| `R248` | `U81` [MainHolds](tests/PotableTests.cpp) |
| `R249` | `U82` [PotableSearch](tests/PotableTests.cpp) |
| `R250` | `U82` [PotableDecision](tests/PotableTests.cpp) |
| `R251` | `U83` [PotableDispatch](tests/PotableTests.cpp) |
| `R252` | `U83` [PotableRecovery](tests/PotableTests.cpp) |
| `R253` | `U84` [FoulGrants](tests/FoulTests.cpp) |
| `R254` | `U84` [FoulCarry](tests/FoulTests.cpp) |
| `R255` | `U85` [FoulPaths](tests/FoulTests.cpp) |
| `R256` | `U85` [FoulGeometry](tests/FoulTests.cpp) |
| `R257` | `U86` [FoulLiftOrder](tests/FoulTests.cpp) |
| `R258` | `U86` [FoulLiftDuty](tests/FoulTests.cpp) |
| `R259` | `U87` [FoulReservations](tests/FoulTests.cpp) |
| `R260` | `U87` [FoulReceipts](tests/FoulTests.cpp) |
| `R261` | `U88` [FoulRecovery](tests/FoulTests.cpp) |
| `R262` | `U88` [FoulSurface](tests/FoulTests.cpp) |
| `R263` | `U89` [SurfaceMask](tests/SurfaceTests.cpp) |
| `R264` | `U89` [SurfaceOwnership](tests/SurfaceTests.cpp) |
| `R265` | `U90` [TileRegistration](tests/SurfaceTests.cpp) |
| `R266` | `U90` [SeamRouting](tests/SurfaceTests.cpp) |
| `R267` | `U91` [CaptureOwnership](tests/SurfaceTests.cpp) |
| `R268` | `U91` [CaptureClasses](tests/SurfaceTests.cpp) |
| `R269` | `U92` [StormReservations](tests/SurfaceTests.cpp) |
| `R270` | `U92` [StormRecession](tests/SurfaceTests.cpp) |
| `R271` | `U93` [WeatherSeries](tests/SurfaceTests.cpp) |
| `R272` | `U93` [WeatherContinuity](tests/SurfaceTests.cpp) |
| `R273` | `U94` [FacilityScreen](tests/TreatmentTests.cpp) |
| `R274` | `U94` [FacilityRanking](tests/TreatmentTests.cpp) |
| `R275` | `U95` [DutySizing](tests/TreatmentTests.cpp) |
| `R276` | `U95` [ProcessCatalogue](tests/TreatmentTests.cpp) |
| `R277` | `U96` [BufferEnvelope](tests/TreatmentTests.cpp) |
| `R278` | `U96` [BufferDrift](tests/TreatmentTests.cpp) |
| `R279` | `U97` [ReleasePolicy](tests/TreatmentTests.cpp) |
| `R280` | `U97` [ReleaseQuota](tests/TreatmentTests.cpp) |
| `R281` | `U98` [ProcessSettlement](tests/TreatmentTests.cpp) |
| `R282` | `U98` [TreatmentReceipts](tests/TreatmentTests.cpp) |
| `R283` | `U99` [RevisionJoin](tests/ContinuityTests.cpp) |
| `R284` | `U99` [StockOwnership](tests/ContinuityTests.cpp) |
| `R285` | `U100` [RebuildClosure](tests/ContinuityTests.cpp) |
| `R286` | `U100` [RebuildIdentity](tests/ContinuityTests.cpp) |
| `R287` | `U101` [JointRollback](tests/ContinuityTests.cpp) |
| `R288` | `U101` [JointDispatch](tests/ContinuityTests.cpp) |
| `R289` | `U102` [ReadingScope](tests/ContinuityTests.cpp) |
| `R290` | `U102` [EvidenceView](tests/ContinuityTests.cpp) |
| `R291` | `U103` [VerifiedOpening](tests/ContinuityTests.cpp) |
| `R292` | `U103` [IndependentPlay](tests/ContinuityTests.cpp) |
| `R293` | `U104` [DirectIncident](tests/CommissioningTests.cpp) |
| `R294` | `U104` [RecoveryTrace](tests/CommissioningTests.cpp) |
| `R295` | `U105` [ObservationSplit](tests/CommissioningTests.cpp) |
| `R296` | `U105` [BoundedCalibration](tests/CommissioningTests.cpp) |
| `R297` | `U106` [DispatchHorizon](tests/CommissioningTests.cpp) |
| `R298` | `U106` [DispatchBalance](tests/CommissioningTests.cpp) |
| `R299` | `U107` [WorkloadIdentity](tests/CommissioningTests.cpp) |
| `R300` | `U107` [WorkloadLimits](tests/CommissioningTests.cpp) |
| `R301` | `U108` [CommissionPins](tests/CommissioningTests.cpp) |
| `R302` | `U108` [CommissionOutcome](tests/CommissioningTests.cpp) |
| `R303` | `U109` [TransferBindings](tests/TransferTests.cpp) |
| `R304` | `U109` [TransferProvenance](tests/TransferTests.cpp) |
| `R305` | `U110` [TransferCascade](tests/TransferTests.cpp) |
| `R306` | `U110` [RegionalPumps](tests/TransferTests.cpp) |
| `R307` | `U111` [TransferTransit](tests/TransferTests.cpp) |
| `R308` | `U111` [TransferPressure](tests/TransferTests.cpp) |
| `R309` | `U112` [TransferImports](tests/TransferTests.cpp) |
| `R310` | `U112` [TransferSettlement](tests/TransferTests.cpp) |
| `R311` | `U113` [TransferOpening](tests/TransferTests.cpp) |
| `R312` | `U113` [TransferCommit](tests/TransferTests.cpp) |
| `R313` | `U114` [TransferAudit](tests/TransferTests.cpp) |
| `R314` | `U114` [TransferIncident](tests/TransferTests.cpp) |
| `R315` | `U115` [WaterSecond](tests/ContinuityTests.cpp) |
| `R316` | `U115` [WaterWorkers](tests/ContinuityTests.cpp) |
| `R317` | `U116` [WaterRollback](tests/ContinuityTests.cpp) |
| `R318` | `U116` [DryRecession](tests/ContinuityTests.cpp) |
| `R19` | [Top-level build checks](cmake/SourceChecks.cmake), [Doxygen and type deduction rules](cmake/CheckSource.py) and [disposable build fixtures](tests/SourceChecks.cmake) |

Vanguard’s [GoogleTest profile](vanguard.toml) checks the links between Orion requirements, allocations, verification objectives and active Orion test suites. It also checks the units and limits assumed by the tests. The [verification record](docs/Verification.md) documents tested configurations, results and limits of the evidence.

Demonstrations own their content and regression tests. The [Courageous demonstration](projects/Courageous/README.md) exercises the public extension interfaces. Its [walkthrough tests](projects/Courageous/CourageousTests.cpp) run in a separate executable under the CTest label `demo`. Orion traceability runs independently of that executable.

## Utility networks

[UtilityNetwork](include/orion/Utility.h) is optional shared Core code. `R68` uses separate node and directed link ID spaces. Node IDs alone define connectivity. `R69` validates the complete graph before replacement. It checks unique identities, service strings, fluid classes, endpoints and nonnegative stocks. Isolated nodes, cycles and parallel links are legal.

`R70` measures ordered interior vertices between the declared endpoints in metres. A zero-length span contributes nothing. The total must be positive and finite.

`R71` uses signed 64-bit integer microlitres, with 1,000,000 per litre. Submit nonnegative external volumes and signed pipe transfers by ID. A batch stages all withdrawals, including deliveries, leaks and discharges, against opening stock before adding internal receipts and external input. Only links explicitly marked reversible allow reverse traversal and negative transfers. Stock must stay within each node’s capacity.

A failed batch leaves every balance intact. No transfer can spend an incoming credit until the next step. Only touched balances are staged. Projects can author batches directly or use the hydraulic planner below.

`R87` uses the `R04` system prototype copy for both hosts. Registration validates the graph. Each fresh Play receives its own copy of the network and planner. A paused manual step dispatches once. Use value captures for mutable planner state.

A failed manual batch preserves balances. A rejected hydraulic step also preserves controls, reports and the rain snapshot. Exceptions propagate to the host. Neither transaction rolls back external callback effects. Author network definitions in project code.

There are no new world-file fields or default editor objects.

### Hydraulic steps

[HydraulicNetwork](include/orion/Hydraulics.h) wraps `R71` with a profile for every node and pipe. Both hosts use the same `R87` system copy. The simulation estimates flow from supplied heads. It does not solve simultaneous nodal pressure equations or calibrate a real network.

- `R72` uses metres relative to the same vertical datum throughout. A fixed boundary has head H equal to its configured base. A tank adds stock in microlitres divided by 10⁹ and surface area in square metres. Pressure head equals H minus port elevation. At or above the minimum pressure, an eligible demand can consume up to the opening stock left after leakage.
- `R73` divides upstream minus downstream head by resistance in metres per litre per second. The rating times the valve opening caps the absolute rate. `R74` clips negative requests to zero for directed pipes. A reversible passive link can carry flow either way. The grant uses the magnitude rounded down to whole microlitres per 60 Hz step.

   There is no fractional carry. A constant rate below 0.00006 L/s therefore transfers zero.
- `R75` budgets stock and unused capacity from the opening snapshot independently. After `R82` leakage, external demand and input reserve their respective budgets. Pipes then reserve both in ascending link ID order. Report signed requested and accepted volumes. A rejected amount stays at its source. A node cannot relay a credit or reuse newly vacated space until the next step.
- `R76` adds pump gain to upstream head before calculating forward rate. A disabled or unavailable pump closes its link even downhill. Availability is an explicit input. `R83` also checks the current supply signal for dependent pumps.
- `R77` applies valve fractions, pump permissions and base heads to the current step and retains them until changed. A malformed batch preserves settings, stock and the last report. Demand and external input expire after one step. Reports describe the opening-head requests and committed transfers. The pressure accessor reads the current stock.

### Treatment, drainage and discharge

Attach optional [WaterProcesses](include/orion/Hydraulics.h) to a hydraulic network. Capacities are in litres per second. The `R73` conversion to whole microlitres per fixed step also applies to each device. Settings persist until changed. The order within each group follows ascending device ID. Leakage, external demand, external input and normal pipe grants reserve opening budgets first.

1. `R78` moves the minimum of enabled throughput, unreserved feed and remaining product space between distinct stores. Stopping a stage leaves its feed in place. Unused capacity expires. A treatment grant is a paired withdrawal and deposit. Only an explicit stage can change the class of a transferred volume.
2. `R79` assigns one project fluid class per store. With no explicit class the service key supplies it, preserving legacy batches. Ordinary links require matching service and fluid keys. External offers to explicitly typed nodes require matching input classes.

   A project needing separate qualities at one site must use separate stores. Simulated classes make no claim about real water quality.
3. `R80` samples each enabled inlet at a world XZ position inside the current `R08` field. A half-metre cell holds 250,000 microlitres per millimetre. Share the opening cell volume between its inlets. Credit only remaining destination space.

   Subtract the combined grant once per cell in a new immutable snapshot. Keep sub-microlitre depth in the cell. Reject nonfinite or negative depths. When floating-point depth misstates a debit by over half a microlitre, fail the transaction. The independent quarter-second runoff update owns evaporation and infiltration. Do not also include explicitly modelled drains in the cell loss rate.
4. `R81` first serves requested ordinary releases from unreserved opening stock. Only a receiver with exhausted space and no outgoing debit qualifies for overflow. Connected overflows share capacity across rejected external offers first. They then serve rejected link offers in ID order. A pipe sender loses only the amount actually stored or diverted.

   No automatic release of stored stock, rejected treatment or residual surface runoff occurs. Each release record gives the outlet ID, original fluid class and total volume. The signed offer balance is requested = accepted + diverted + rejected.

The `R71` commit publishes the new report, settings and rain snapshot only after all checks succeed. A missing sky, surface or field leaves runoff capture inactive. Systems must publish rainfall before dispatching the hydraulic system for the same tick.

### Failures, power and isolation

- `R82` reserves each configured leak in link ID order from the opening stock at the declared from-port, even on a reversible pipe. Use the same whole-microlitre conversion as `R73`. Failure blocks both directions. Leakage continues independently of the valve, power and failure state until the project changes the rate. Repair clears the damage without refunding stock.

   The report separates requested and actual leakage from delivery and tracks cumulative actual loss per link. Counter overflow rejects the entire tick.
- `R83` resolves optional project supply keys every tick. A false or missing signal disables through-flow or processing, including ordinary and overflow outlets. Independent paths keep working. A true signal leaves manual controls, pump availability and failures in force. No allowance carries forward. The project supplies signals independently of `R65` and `R66` scenery.
- `R84` starts at eligible sources each tick. It follows open positive-capacity links and enabled treatment stages from feed to product. Marked consumers require a path for external delivery. Unmarked withdrawals retain `R72` behaviour. A source switch changes eligibility only. Closing a valve or stopping a pump also stops flow on that link.

   Connectivity measures service routes independently of gradient, pressure, stock and whole-microlitre rounding. A connected consumer can still receive zero.

### Utility inspection

`R85` builds [inspection geometry](include/orion/UtilityView.h) from validated links and nodes. The project supplies world-space centreline elevations, including burial depth, before construction. Each tube follows successive distinct 3D points with a circular section at the supplied diameter. Equipment uses a centred box at the node. Supply dimensions in metres and a unique nonzero pick key for each feature outside the scene ID set.

The host keeps the key-to-feature mapping. Use local project coordinates within float rendering precision.

The frame holds an optional immutable layer. Neither the world nor its terrain, physics or shadows receive these draws. When present, reversed depth uses the lower 1/1024 of the range for the scene and the remainder for inspection. This preserves scene picks outside inspection silhouettes, including multisample edges. Within the layer, nearer geometry wins. Clearing the layer restores normal rendering.

`R86` provides [immutable diagnostics](include/orion/Hydraulics.h) on demand or via a post-commit observer. Each successful hydraulic dispatch increments a local count starting at one. A rejected command leaves the previous count and readings intact. A new Play copy starts from the registered state. A retained snapshot owns its records.

Reading before the first completion throws logic_error. Use each map's at() for checked lookup. Observer exceptions propagate after hydraulic commit.

Node records pair the opening demand decision with closing pressure head in metres. Route status is available only for marked consumers. Link records distinguish signed requests, receipts and diversion from positive actual and cumulative leakage. Outlet records pair ordinary requests with actual release, including overflow at overflow outlets. All snapshot volumes are litres.

Count each release at its outlet only. Use the integer step report for exact microlitre accounting.

A link reports the first constraint: break, valve, supply, pump permission or rating. It then checks head, rounding, stock and space. Node demand checks isolation, minimum head and stock. Outlet limits describe permissions and ordinary requests. An idle overflow outlet need not indicate a fault. Projects own legends, evidence, service rules and controls.

## Utility generation

Phase 6 promotes `U01`–`U05` to `R88`–`R96` in [OrionDesign](model/Orion.sysml). [Generation.h](include/orion/Generation.h) is available to offline tools and extensions in either host. As elsewhere, the verification map names one representative host per shared contract. Projects supply the generation algorithm, asset identities, field declarations, survey observations, rules and profile values. Orion validates their structure and assembles the graph. The default editor has no generated network.

### Field evidence

[Generation.cpp](src/orion/Generation.cpp) keys a field by asset and attribute. Declare its kind, units and inclusive numeric limits separately in the project policy. Points and paths use finite XYZ metres. Keep nonempty text labels distinct from numbers. Use `m` for geometry and a nonempty unit token for every populated field.

A missing value has no basis, units, method or parents. Zero is a value.

| Basis | Required support |
| --- | --- |
| Surveyed | Exact direct observation for the same field, units and value from a named input dataset and feature |
| Derived | Calculation name/version and one or more known parent fields |
| Inferred | Hypothesis name/version and one or more known parent fields |
| Assumed | Nonempty profile entry key, with the profile digest pinned in the manifest |

Store a rule as `name/version` in `AttributeEvidence::method`, or use the profile key for an assumption. Leave the method empty for a surveyed field.

An observation describes one field. A mapped boundary gives no direct evidence for a pipe connection or a rate. Preserve ordered geometry and every observation even after selecting an alternative. Equal observations select one value. Different observations remain unknown in the review set until the project supplies an explicit surveyed choice matching one of them.

Unresolved fields cannot support other values or required graph geometry. Traverse `ancestors(key)` to expose all parent fields, including estimates behind a derived result. The engine checks references and cycles iteratively. It cannot verify the truth of observations or execute a project's derivation rules.

### Reproducible graph

Use a single namespace of semantic port and pipe names. Each ID is the first eight lowercase SHA-256 hex digits of its exact name bytes interpreted as an unsigned hexadecimal integer. Reject zero, shared IDs and collisions with the project's reserved set. The seed controls project generation, never enumeration or ID assignment.

A port requires one `position` point. A pipe requires an ordered `route` with endpoint positions and optional bends. Preserve the declared direction of a directed pipe. For reversible links order endpoints by semantic name. Orient the generated path accordingly, using lexicographic XYZ order to break ties on co-located endpoints.

Keep surveyed source order intact. Validate service and fluid compatibility, opening stock, references and length through `R68`–`R70` before installation.

### Generation file

[GenerationFile.cpp](src/orion/GenerationFile.cpp) serialises schema 1 with a classic locale, round-trip double precision, quoted strings and sorted input, source, field, parent and graph keys. The header contains `ORION-GENERATION`, a space and the SHA-256 hex digest of the remaining bytes. The payload records schema, versioned generator, seed and profile digest followed by input digests, observations, selected fields, ports, pipes and an end marker. Values use explicit type tags. Field class codes are −1 for unknown and 0–3 in the table order. The loader recomputes graph identities and review findings and requires exact canonical re-encoding.

Pin the expected manifest independently, including input digests computed from the actual input bytes. Projects own source permissions, attribution, rule semantics and trust decisions. A checksum alone cannot establish provenance. File publication shares the project writer in [Project.cpp](src/orion/Project.cpp) and replaces the destination by synchronising a complete sibling and renaming it. A single owner thread controls the store.

Readers retain immutable snapshots. Failures leave prior handles and the live graph unchanged.

## Demand and routing

Phase 7 promotes `U06`–`U10` to `R97`–`R106`. [Routing.h](include/orion/Routing.h) exposes independent Core values for offline tools and both hosts. [Routing.cpp](src/orion/Routing.cpp) operates on project declarations. The engine never reads a street map or edits the active utility graph during routing.

### Consumer requests

Submit one `ConsumerLoad` per alias with the same canonical key, access junction and full cycle volume. Use the canonical key as its own alias when needed. The inventory resolves ownership across both namespaces before summing nonnegative volumes in signed 64-bit microlitres. Look up an alias or canonical name in `owners`. The `consumers` map keeps the row with the lexicographically least supplied alias for each canonical key.

Conflicting owners, volumes or access keys invalidate the batch. Empty access means disconnected. A nonempty key must identify a declared junction during partitioning. A connected site requesting zero still participates.

Give each disposable Play session its own `LoadCycle`. Use `forBudget` to start additional sites on the same immutable curve with independent budgets, slots and remainders. Supply one integer weight per 60 Hz tick with a positive sum at most 4,294,967,295. For each committed tick the emitted amount is the increase in the floor of cumulative weight times budget divided by total weight. Splitting the budget into quotient and remainder avoids overflowing the product.

Pause retains the remainder. Reset at restart. When a simulation step can fail, advance a copy and keep it only on success. This computes requests. Utility grants and stock changes remain separate.

### Corridor search

Supply junctions in XYZ metres and straight bidirectional segments between them. Split curves at bends and insert shared keys only after validating a connection. Record generated junctions separately from input junctions with the `generated` flag. Retain their rule and parents in the project evidence. The project determines level, barriers, forbidden footprints and unsupported crossings.

Coincident points with distinct keys remain independent. Endpoints and segment must have matching levels. A vertical connection needs a different model because this cost requires positive horizontal run.

For each traversable edge use horizontal run plus absolute rise times grade weight plus penalty, all in equivalent metres. Exclude grades above the inclusive absolute rise/run limit. Dijkstra search uses positive finite double costs and breaks exact ties by the entire segment key sequence. Overflow or a positive increment lost to rounding raises an error. `route` returns no path for isolated endpoints. Reconstruct ordered points from the returned junction keys and retain the segment references when supplying inferred geometry to [Phase 6](#utility-generation).

### Capacity and coverage

Partition each service independently. For each canonical consumer in key order, search once across eligible sinks and choose the lowest cost that can accept the full volume. Equal costs prefer the smallest destination key. This deterministic greedy allocation can leave demand unmatched even where a different global allocation would fit. An omitted eligibility set allows all consumers. An empty set allows none.

Look up the canonical consumer key in `CatchmentReport::decisions`. A match carries an inferred destination and an ordered path. Otherwise the first applicable reason explains why the request was unmatched.

| Reason | Condition |
| --- | --- |
| `Disconnected` | The consumer has no access key. |
| `Ineligible` | No destination admits this consumer. |
| `Unreachable` | No eligible destination has a feasible path. |
| `Capacity` | Every reachable eligible destination lacks room for the whole request. |

The `assigned` map includes unused destinations at zero. Its sum plus `unmatched` equals `total`. Keep the inventory, destination declarations and policy alongside the report to audit a decision. The report does not establish physical service or hydraulic feasibility. See [routing tests](tests/RoutingTests.cpp) for examples.

## Supply design

Phase 8 promotes `U11`–`U16` to `R107`–`R118`. Both hosts can use [HydraulicNetwork](include/orion/Hydraulics.h) for admission and read-only studies. Offline tools can use [Supply.h](include/orion/Supply.h) for storage, diameter and pump selection. [SupplyTests.cpp](tests/SupplyTests.cpp) uses synthetic inputs. The project owns source permissions, equipment catalogues, site suitability and evidence.

### Bounded supply

A `HydraulicCommands::boundaries` entry offers an import or abstraction for a single 60 Hz step. Supply its receiving fluid, offered microlitres, per-step limit, authorisation and availability. An authorised available offer admits the minimum of offer, limit and opening space. A withdrawal in the same step creates no extra admission space. Disabled offers admit zero.

Omit the entry to stop offering. No backlog accumulates.

Read the origin from `HydraulicResult::origins` and count the corresponding `input` grant once. To reconstruct a `SupplyAdmissionRecord`, retain the submitted offer and pair it with the grant by receiver ID and tick. The grant records the requested and accepted volumes. Keep the original command for the permission, availability and step limit. Rejected boundary water stays outside storage and cannot reach an overflow.

Ordinary inputs retain their existing overflow rules. Mixing both input types on one port, conflicting fluid classes or negative quantities reject the whole step. Keep feed permission separate from source eligibility because a store can supply its remaining stock after refill stops. A project must explicitly connect raw water to a suitable treatment stage.

### Pressure and isolation

For each marked consumer, supply `districts` with ground elevation, an inclusive pressure band and design losses in metres by eligible source ID. Use a common vertical datum. The engine checks current connectivity from each source separately and subtracts consumer elevation and route loss from current source head, including tank level. It minimises distance to the band, then loss, then source ID. Inspect low and high results separately.

Missing terrain and isolation yield no residual. Group readings by selected source to form districts.

Supply losses for the actual scenario being evaluated. Recalculate losses when routes change. Connectivity alone cannot validate an individual path loss or solve a coupled network. Both `districts` and `isolation` use current committed controls and explicit power signals for the study. A missing required signal means off.

Both reuse `R84` traversal through enabled stages and usable pipes. Each requested pipe closure is evaluated independently. `initial` lists consumers already isolated. Each `affected` entry lists newly disconnected consumer IDs. Neither query advances time or changes the network.

### Equipment sizing

- `sizeStorage` starts full. For each slot, add demand minus refill to the running deficit and clamp at zero to discard surplus. The largest deficit plus reserve gives the interval capacity in microlitres. When total refill covers demand a second pass captures peaks across the wrap. A missing repeated capacity indicates chronic shortage.
- `sizeBore` uses internal diameter in metres. Divide design litres per second by 1,000 and then by circular area to obtain metres per second. Multiply litres per second by the whole-run `R73` resistance to obtain metres of loss. The smallest permitted bore meeting the inclusive flow rating, velocity and loss limits wins. Every catalogue diameter must be unique, even for prohibited entries.

   A fixed observation can lie outside the catalogue. Retain an observed option regardless of failure. An empty option indicates exhaustion. The evidence class applies only to diameter.
- `selectBoost` takes readings for branches sharing one feasible equipment site. A positive deficit requires at least the largest branch shortfall and the equipment minimum. The selector checks the equipment maximum and recalculates every downstream pressure using the representable gain before accepting a directed copy of the link. Feasible with no link means passive supply. An unresolved result leaves the graph untouched. Bind the selected gain to a directed `PipeProfile` and validate geometry, power and operating controls when installing the proposal.

Design outputs do not alter a survey or install equipment. Keep the supporting scenario, rule versions and parent fields with each derived value or inferred link for [bundle validation](#utility-generation).

## Sewer design

Phase 9 promotes `U17`–`U21` to `R119`–`R128`. [Sewer.h](include/orion/Sewer.h) provides offline design functions and the optional rising-main profile. [HydraulicNetwork](include/orion/Hydraulics.h) applies the profile in the shared 60 Hz simulation. Projects choose the survey, terrain, fluid keys, operating limits and permission to connect equipment. The [tests](tests/SewerTests.cpp) use synthetic data.

### Gravity profiles

Call `fitGravity` with ordered XYZ terrain samples including the endpoints and every bend. For a constant crown-to-invert distance D, each invert lies between ground minus maximum cover minus D and ground minus minimum cover minus D. Intersect that interval with local bounds and any observed invert. Keep each recorded level fixed. For every subsequent sample, lower the upper bound by requiring the preceding invert minus the minimum grade times the horizontal XZ run.

Choose the highest remaining value. If rounding would leave too little fall, lower the limit to the next representable value and check the bounds again. A conflicting observed level fails the span and stays fixed. It leaves the most room for downstream fall because there is no upper grade constraint.

A local conflict returns `failedSample`. A fall conflict returns `failedSpan` identifying the upstream sample of the span. Both use zero-based indices and return no partial route. Invalid declarations, nonfinite inputs and zero horizontal runs throw. Centreline Y equals invert plus D/2.

Only a directly supplied observation has surveyed status. Record the parents of derived levels separately. Neither the fitting operation nor the use of surveyed terrain establishes where a sewer was laid.

### Collector loads

Pass `collectLoads` a single service scenario in litres per second. Repeated canonical keys must agree on access and flow. Declare the eligible works as terminal junction keys. The engine traverses the directed graph in topological order and rejects splits, duplicate pipe keys and cycles, including disconnected cycles.

For sizing, `peak` includes all upstream design loads before any capacity limit. For accounting, each reach accepts up to its capacity from the flow still available. Only that accepted amount continues downstream. Local excess plus flow missing an access or destination makes up `unmatched`. The sum of receipts plus unmatched flow reconciles to the unique total subject to floating-point precision.

Convert design loads to tick requests separately. This calculation does not dispatch fluid.

### Wet wells and rising mains

Set `PipeProfile::rising` only on a directed pumped link. The sending and receiving stores must have compatible services and the same effective foul or combined fluid. Supply three fluid keys and a power binding. Keep positive gain within project rating and design flow within pipe rating. The gain in metres must cover positive endpoint rise plus `R73` resistance times design litres per second.

Supply thresholds in whole microlitres with zero ≤ stop < start ≤ wet-well capacity. At each opening, start at or above the upper volume and stop at or below the lower volume. Between them retain the previous level command. Read `HydraulicResult::liftRunning` for that command and `flow` for the actual grant. Power loss, damage, a closed valve or a disabled pump can block dispatch without resetting the latch. Rejected steps preserve both command and stock.

Subtract the greater of zero, static rise and downstream minus upstream hydraulic head from pump gain. Divide the remainder by resistance and clamp to zero through the valve-adjusted rating. Existing reservations, opening stock and receiver space bound the grant. The downstream overflow cannot take the rejected part of a lift request. Uncontrolled gravity pipes and ordinary pumps retain their existing rules.

### Sewer separation

Run `sewerConflicts` on the sewer graph with one outside diameter per pipe and a minimum wall gap in metres. The [implementation](src/orion/Sewer.cpp) sweeps expanded X intervals, then measures three-dimensional distances between finite spans. It checks interior perpendiculars and endpoint projections. Subtract both outside radii from centreline distance. Equality passes.

Each violation identifies both link IDs, their zero-based span indices and the gap. Negative gaps mean overlap. Check for an empty conflict list before accepting a design.

The check compares distinct pipes and exempts spans directly incident at the same node. A later bend is still checked. Coordinates never create a junction. Distinct effective fluid classes require explicit compatible conversion devices for transfer. Projects retain the original geometry and review conflicts without editing the survey.

## Surface drainage

Phase 10 promotes `U22`–`U26` to `R129`–`R138`. The [field](include/orion/Drainage.h) and [hydraulic devices](include/orion/Hydraulics.h) are optional Core services. Projects supply stable IDs, source evidence, barriers, effective rainfall, fluid keys and operating permissions. [Synthetic cases](tests/DrainageTests.cpp) cover offline partitioning and session accounting.

### Catchments and streaming

Supply a complete catalogue of cells and undirected neighbour pairs. Omit edges across kerbs, walls and disconnected levels. Set each terminal to an inlet or an explicit boundary exit. The [partition](src/orion/Drainage.cpp) searches backwards from all terminals in ascending ID order, visiting equal or higher neighbours. Each cell reaches the nearest terminal in edge count along a level or descending path.

The lowest terminal ID breaks ties. An unreachable cell keeps its own water. This is a static routing approximation with instantaneous delivery. It does not simulate travel time, changes of water level across a flat or overtopping.

All cells start active. Pass the stable IDs of the new window to `remap`. Duplicate seam IDs share one balance. A bad ID leaves the previous window intact. Inactive cells can receive routed water, but cannot receive direct rain pulses or exchange with devices.

Balances and carry persist in memory for the session. Construct a fresh field for a dry restart.

### Effective precipitation

Submit each patch once to `FloodField::rain` after interception. Use whole nanometres of effective depth and square millimetres of area, each at most 4,294,967,295. The product divided by one million gives microlitres. Apply infiltration in basis points to whole input, then immobile retention in basis points to the remainder. Both fractions range from zero to 10,000.

The three divisions carry remainders at the source between pulses. Subtract infiltration, retention and explicit exports from whole input to obtain the mobile increase. Read exports by terminal in the pulse report. The return ceiling limits surcharge only. Rain can exceed that ceiling.

### Capture and surcharge

Bind `SurfaceInlet::cell` to an inlet terminal and pass the field to `HydraulicNetwork::step`. Unbound inlets still sample `R08` by world position. The three-argument overload accepts both sources for separate contributions. A project must avoid supplying the same rain twice. The existing `hydraulicSystem` helper supplies `R08` only.

For a persistent field, own both sessions in a project system and call the overload once per tick. Rain and remapping are separate operations.

After treatment, capture in ascending device ID order using remaining receiver space, mobile stock of the declared class, rating, enable and power. Then process eligible returns in ascending device ID order through `HydraulicCommands::returns` by declared `WaterProcesses::returns` device ID. The project determines eligibility from its operating policy. Each return uses unreserved opening node stock and the positive difference between the cell ceiling and all remaining water, including immobile storage. An inactive destination receives zero.

A return request targeting a boundary exit rejects the step. Returns precede ordinary releases. Read `HydraulicResult::returns` separately from outlet discharge. No new arrival can fund a transfer back in the same tick. A failed dispatch leaves both surface sources and the network unchanged.

## Continuous water operation

Phase 11 promotes `U27`–`U32` to `R139`–`R150`. Construct a [WaterOperation](include/orion/Operation.h) with a fresh hydraulic network, a project plan and optionally a persistent flood field. Register `operationSystem` once per network in either host. The registry copies the initial session for Play. Pause holds the clock and stepping advances it once. [Tests](tests/OperationTests.cpp) cover independent copies, restart and failed ticks.

Each [update](src/orion/Operation.cpp) stages a copy of the session and legacy rain snapshot. Remap before effective rainfall. Use distinct rain contributions for the persistent field and `R08`. Index each repeating permission vector by successful ticks modulo its length. Off slots mask source connectivity and external admission, pump permission or stage enablement.

Existing stored water remains available to ordinary pipes. Manual settings survive schedule changes. Power, damage and availability still apply.

[Hydraulic dispatch](src/orion/Hydraulics.cpp) reserves opening stock and space. After external admission, offer the previous delivery queues in ascending delivery node ID order before pipe dispatch. Rejected returns expire separately from overflow. Stages run in ID order using remaining feed, power, rated throughput and remaining product space. New product and newly freed space become available next tick.

Assign every outlet to a boundary with a shared per-tick microlitre limit. Ordinary releases precede overflow. Read individual outlet grants from the network and totals by boundary and fluid from `received`.

Multiply actual delivery by the return share in basis points. Carry the fractional remainder by delivery node and queue whole microlitres for the next successful tick. The balance counts the rest as consumption. The project declares compatible return destinations and conversion policies. Delivery without a route counts entirely as consumption unless the project declares a disconnected return fraction under the [works policy](#treatment-and-return-flows).

For example, take a 5,000 basis-point share on two one-microlitre deliveries. Tick one leaves a half-unit remainder and tick two queues one microlitre. The third tick offers that microlitre. If the receiver is full, the ledger records one rejected microlitre and the offer expires. A failed third tick instead preserves the pending offer for retry.

Opening stocks, surface water, pending returns, supply, diverted offers, rain and `R08` capture balance. They equal closing stocks, consumption, leakage, infiltration, exports, releases and expiries. Internal transfers cancel. Check the tick, reporting period and session totals before publication. Each sum must fit signed 64-bit microlitres. The period defaults to 5,184,000 ticks at 60 Hz.

A failed tick preserves the previous clock, balances, diagnostics and rain. The observer runs after commit.

## Water validation and inspection

Phase 12 promotes `U33`–`U38` to `R151`–`R162`. [Validation.h](include/orion/Validation.h) exposes optional Core functions to offline tools and both Play hosts. Projects supply topology, boundaries, service keys, acceptance policies, workloads and display conventions. [Synthetic tests](tests/ValidationTests.cpp) use independent analytic solutions and explicit failure cases.

### Coupled hydraulic step

Call `balanceStep` instead of the ordinary step for a tick that requires joint head adjustment. List free junction IDs and their signed storage changes in whole microlitres. All other nodes prescribe opening heads, including tank depth where present. Head commands at free nodes provide initial base guesses. An operating connection to at least one prescribed node is necessary in each component.

The anchor check uses physical adjacency in either direction. Actual dispatch still enforces check valves, power, pump permissions, damage and ratings.

The [solver](src/orion/Validation.cpp) dispatches each trial from the unchanged opening session. At a free junction the signed volume residual is closing stock less opening stock less the target change. It includes actual admissions, leaks, grants and withdrawals. Divide the excess rate in litres per second by summed incident conductance to correct the head. Each active pipe contributes the reciprocal of its linear resistance.

Test the inclusive pressure threshold when a correction crosses a delivery cutoff. For every link compare the constrained requested rate with accepted plus diverted signed volume converted to litres per second. Multiply that difference by resistance to report a residual in metres.

Both absolute tolerances must hold. If a failed trial would repeat the same effective junction heads, the solver returns exhausted immediately with the measured residuals. Whole-volume rounding, stock limits, valves and nonlinear controls can prevent convergence. A connected graph alone cannot guarantee a solution. Inspect status, trial count, affected IDs and available residuals before using the result.

Only convergence advances the caller. The operating overload includes persistent field weather, duty cycles, queues and ledgers. It does not sample the external `R08` snapshot. Existing prescribed-head calls remain unchanged. Convergence reflects actual grants and does not guarantee that requests were served.

### Scenario and performance checks

Pass a stable site map including missing rows to `assessScenario`. Coverage is the fraction of all declared sites assigned to a service. An empty register or any unknown assignment leaves coverage unevaluated. Reachability is independent of assignment. The unreachable count applies across the scenario.

Capacity excess, unserved volume, pressure bounds and absolute conservation error are assessed per site. Shortfall totals and pressure extrema describe measured values. Missing measurements or thresholds leave the corresponding checks unevaluated. A known violation takes precedence. A missing population cannot pass.

Use `measureWorkload` with a versioned workload and machine description. It runs generation once and the same warm-up and measured steps whether timed or untimed. A monotonic clock measures elapsed nanoseconds. Linux reports peak resident bytes for the whole process lifetime, so compare isolated runs in fresh processes. Retain raw samples with build and workload details.

`assessPerformance` reports nearest-rank median, 95th percentile and maximum for complete nonempty series. Generation time, peak memory and 95th percentile have independent inclusive ceilings.

### Field inspection

Pass stable pick bindings, a generation snapshot and a field key to `selectEvidence`. Restrict service and evidence independently. Empty filter sets permit all values. A null evidence category selects absent or unresolved fields. Each pick retains its own feature identity, field, transitive parents, source observations and review state.

The immutable run provides the manifest, output digest and ancestor values. Restrict visibility using the returned IDs without changing terrain, other picks or simulation state.

For optional readings, bind the originating generation snapshot, a unique Play session key and the latest completed hydraulic snapshot. Reuse the same snapshot object for the current frame. Link readings are signed delivered litres per step and port readings are closing pressure head in metres. A zero is a measurement. Missing readings stay absent.

Call `current` against the active frame before labelling a value live. Restart, a new snapshot or replacement generation invalidates that label.

## Unified generation

Phase 13 promotes `U39`–`U43` to `R163`–`R172`. [AssemblyStore](include/orion/Assembly.h) builds one immutable candidate from trusted project adapters. Supply exact payloads, direct parent hashes, schema, units including the request interval, coordinate frame and policy revision. Pin the expected manifest and roles independently. Every private input requires local permission and marks the entire result private.

Only approved survey adapters can introduce direct observations. Field conflicts remain unknown with all original records available for review. Missing mandatory geometry blocks assembly. A measured endpoint confers no survey status on an inferred route or an assumed depth. Inspect each field through the candidate’s evidence and ancestor queries.

Use globally unique semantic asset names. In lexical order, hash the kind, service and key and probe nonzero IDs past reservations. Ordinary joins require explicit direction, compatible ports and validated routes. Directed recipes bind fluid changes separately and leave equipment inactive. A conversion needs a named, permitted recipe matching the input and output fluid classes. It has its own binding and never enters the ordinary pipe graph.

Each consumer and service pair has one decision. A commissioned request names a matching port. Unresolved and excluded requests each need a reason and leave the port empty. Commissioning records an assignment only. For every service and disposition, the register counts requests and unknown quantities separately and sums known microlitres over the project’s common interval.

Known zero contributes to the request count. A negative amount or a signed overflow across any service’s dispositions rejects the candidate.

A failed publication retains the last snapshot. Compare full candidate bytes or their digest for replay. Nested generation bytes omit assembly IDs and cannot restore the assembly. Standalone generation retains strict collision rejection. Network sizing, operation and project publication remain separate steps.

## Potable distribution

Phase 14 promotes `U44`–`U48` to `R173`–`R182`. [Distribution.h](include/orion/Distribution.h) provides independent design and replay functions. Projects map assembly identities to hydraulic profiles, select allowed devices, supply permissions and define demand schedules.

- `sizeMains` groups explicit physical keys within a service and pressure zone. One consumer profile contributes once per edge. The largest simultaneous slot total determines the design rate. A conflicting observation blocks sizing. An inadequate observed bore stays surveyed and flagged. A catalogue selection is derived.
- `sizeReserve` starts full. For each slot the required capacity covers the opening deficit, demand and protected reserve. Refill can fill only the opening deficit. A second pass checks wraparound when total refill covers demand. Otherwise the repeated capacity is absent. `replayReserve` accepts a chosen opening stock and reports reserve breaches and shortfall even for undersized stores.
- `reviewDistribution` accepts a baseline graph, bounded offers, terminal consumers, optional directed raw treatment and free junction targets. Repeat the same inputs for a positive number of 60 Hz ticks. Every call starts from authored controls and stock. Disabled sources are isolated. New inflow becomes usable on a later tick. Only the final tick is reported.
- Each active component uses prescribed heads or the `R151` balance solver. Failed components retain reachability and solver status without pressure or delivery results. Compare closing pressure with the inclusive site band independently of the hydraulic minimum for withdrawal. Remaining link rating is local capacity in microlitres per tick. Network delivery depends on head, stock and downstream space.
- Close valves, disable sources or interrupt boosters with `DistributionOutage`. A consumer can lack connectivity, receive zero delivery, receive partial supply or receive full service. Unknown demand carries no delivery or shortfall value. Run the same plan with an empty outage to restore baseline conditions.

### Interpreting a distribution trial

Use the same baseline plan and tick count for each comparison. Report the trial duration separately. A trial repeats fixed requests and offers. The storage replay accepts an ordered profile with a separate reserve for each slot.

| Result | Interpretation |
| --- | --- |
| `input` and `treated` | Boundary grants and accepted treatment volume for the final tick, in microlitres. Opening stock may supply demand independently of new admissions. |
| `stock` and `spare` | Closing stock by solved port and unused active capacity by link for the final tick. A closed link has zero spare capacity. |
| `readings` | A known request of zero remains zero. An unknown request leaves delivery and shortfall absent. Solved pressure is available in either case. |
| `unsolved` | Solver status by affected node. Reachability is still available. Missing measurements must stay absent. |
| `disconnected`, `unserved` and `partial` | Disconnected consumers have no active source path. For reachable consumers with positive demand, unserved means zero delivery and partial means delivery below the request but above zero. |

A trial describes simulated conditions. Keep its measurements separate from direct observations, inferred routes and assumed source settings. See the [branched and standby supply fixtures](tests/DistributionTests.cpp) for examples.

## Sewer collection and transfer

Phase 15 promotes `U49`–`U53` to `R183`–`R192`. [Collection.h](include/orion/Collection.h) separates route proposals, gravity checks and 60 Hz collection trials. Projects provide eligible sites and terminals, class keys, costs, dimensions and capacities.

Route permission and receiving capacity come from the project. A permitted extension remains an inferred path even when its endpoints are surveyed. Keep measured geometry, inferred connections and simulated flows separate when exporting a trial.

### Route and profile review

`extendCollector` searches permitted directed reaches for a matching foul or combined terminal. Exclude all earlier upstream junctions. Nonnegative costs, ascending node and link IDs and strict improvements give deterministic paths. The settlement budget includes the start and terminal. A remaining frontier at the limit means exhausted.

An empty frontier means unreachable. Neither outcome supplies a partial route.

`reviewGravity` fits a simple ordered chain. Each pair must meet at the same horizontal position and invert. The highest mutually feasible joint leaves the most downstream fall. Measured inverts remain fixed and calculated inverts remain derived. A missing bore prevents fitting.

A missing outside diameter or an empty nearby trace leaves clearance unknown. Provide the actual wall diameter even when the bore is known. Known conflicts, undersized bores, joint failures and unknowns each block acceptance. Only spans meeting at an explicit joint are exempt across reaches. The sweep ignores unrelated pairs of neighbouring assets.

### Slot accounting

Use one `CollectionSession` per scenario. Each origin has a finite store and a complete permitted path. A lift owns its first reach exclusively. The trial uses receiving elevation as outlet head and checks gain against rise and loss. It preserves the level call across interruptions. Collection trials require leak-free rising mains.

Gravity offers the full opening balance. Allocate in ascending origin ID order against all remaining path and terminal limits, deducting only the final grant. A zero budget closes a reach or terminal for that tick. Callers must supply every used budget again each tick.

Key arrivals and duty interruptions by origin ID, reach limits by link ID, terminal limits by junction ID and power signals by supply ID. A missing power signal means off. A second path can join downstream of a lift. It cannot share the pumped reach and bypass the station controls.

For each origin, opening stock equals admitted plus equipment-blocked plus capacity excess. Only admitted volume reaches the terminal. New typed arrivals fill remaining space after dispatch and become available next tick. Only configured compatible devices can receive surcharge, up to their shared limit. Any further arrivals are rejected.

Opening plus arrivals equals receipts plus closing stock, surcharge and rejection. Blocked and excess stock stays in the well. Before the first step, `last()` reports tick zero with empty balances. If a step throws, correct the input and retry. The tick, ledger, stock and pump latches remain unchanged.

The session accounts for end-to-end reservations within a slot. It does not model travel time through individual reaches or automatically send surcharge into a surface simulation. [Collection tests](tests/CollectionTests.cpp) show the offline and session APIs.

## Surface drainage trials

Phase 16 promotes `U54`–`U58` to `R193`–`R202`. [StormSession](include/orion/Storm.h) owns one catchment, a persistent [FloodField](include/orion/Drainage.h) and a [UtilityNetwork](include/orion/Utility.h) of receiving stores. The project owns the survey, clipping, live weather sampling, eligibility decisions and permission to export. A trial does not install infrastructure or operate treatment works.

### Rain ownership

Split overlapping polygons into disjoint horizontal pieces before creating a plan. Give the layers above each piece one footprint ID and the same projected area in mm². The unique highest patch owns rain. Lower layers can still convey water. A barrier or a change of level blocks a seam.

Repeating the same seam in reverse leaves the route unchanged. Conflicting barrier declarations reject the plan. The exit mask must equal the declared exit terminals. Within a connected flat, the nearest terminal wins, with lower terminal ID breaking ties. Water without a reachable terminal stays local.

For every mounted owner supply one incremental depth in nanometres in either `live` or `scenario`. A dry tick needs an explicit zero. Never reuse accumulated standing water as a new pulse. Remapping changes which patches can receive rain and operate devices. Routing can still reach a stored off-window sink. The window preserves exposure, retained water, class-specific mobile water and fractional carries.

### Device order and conservation

An observed feature can stay passive indefinitely. Commissioning requires a surveyed or inferred inlet, an explicit positive rating in µL per tick, a unique inlet cell and a runoff or combined store. Keep evidence for location separate from assumptions about rating and permission. Explicitly bound routes alone allow surcharge. Untreated releases and inter-catchment transfers remain outside this trial.

1. Stage rain, infiltration, retention and named boundary exports.
2. Reserve capture by ascending device ID against mobile water and opening port space. Combined ports take runoff first and can then take combined water. A separate runoff port cannot collect combined water.
3. Reserve returns by ascending route ID against opening port stock and remaining surface room, including held water. Refusals stay in the store. Returned water retains its class until a later capture.
4. Check opening surface plus rain and returns against closing mobile and retained water, infiltration, capture and exports. Check opening ports plus capture against closing ports and returns. Apply the utility batch before publishing staged cells and the ledger. Any failure leaves the previous tick intact.

The session starts with a dry surface and the plan’s initial port stocks. `owners()` includes unloaded patches. Intersect those keys with the mounted window when preparing the next input. Depth increments range from zero through UINT32_MAX nanometres. A closure applies to one tick and must name a commissioned inlet.

`step` and `ledger` return references to the current cumulative ledger. Copy it to retain a snapshot. `close` returns a detached interval, resets the tick and transfer counters and carries all physical stock into the next opening. Retained and mobile volumes are closing stocks. The following equalities use accepted transfers and whole microlitres summed over the interval.

| Account | Opening stock and inputs | Closing stock and outputs |
| --- | --- | --- |
| Surface | Opening surface + precipitation + returns | Mobile + retained + infiltration + capture + exports |
| Ports | Opening ports + capture | Closing ports + returns |

`balanced()` checks both equalities independently. Capture and returns cancel when combining the accounts. The [storm tests](tests/StormTests.cpp) include partial roof coverage, conflicting barriers, competition, delayed recapture, rollover and rollback.

## Treatment and return flows

Phase 17 promotes `U59`–`U63` to `R203`–`R212` and extends the accounting in `R145` and `R147`. Set `OperationPlan::works` to a [WorksPolicy](include/orion/Operation.h) before constructing `WaterOperation`. This opts the existing hydraulic session into commissioning and detailed reports. An absent policy preserves existing manual operation. An empty works policy denies all releases and cannot commission a stage without its recipe.

### Commissioning and storage

Projects select sites, retain surveyed geometry, identify inferred equipment and own assumed rates and simulated permissions. The engine checks one matching feed and product recipe per stage, distinct typed ports, a positive L/s rating and a nonempty repeating duty. A mapped facility supplies no operating permission. Explicit permission, operator enablement, duty and assigned power must all hold to process water.

On each 60 Hz tick, stages reserve remaining opening feed and product space in ascending ID order. The rating is converted to whole microlitres. Withdrawing from a full buffer frees space for the following tick. A later stage cannot process new product on the same tick. Maintenance leaves unused feed in its store, available to other permitted withdrawals.

Stage rows report opening and closing snapshots of both stores. Sum the processed amounts for throughput. Shared store snapshots can appear on several rows.

### Service settlement and outlets

Use a distinct delivery node for each independently settled service. Set a typed route in `OperationPlan::routes` or a fraction in `WorksPolicy::disconnected` for that node. Declaring both is invalid. Unconfigured services consume their entire delivery. For a configured service, multiply accepted delivery by the return fraction in basis points, add its saved remainder and divide by 10,000. Save the new remainder across ticks and reporting periods.

| Account | Partition in whole microlitres |
| --- | --- |
| Actual delivery | Consumption + newly queued water + disconnected share |
| Previous queue | Admitted offer + expired offer |

Connected returns enter inventory until offered once on the next successful tick. Disconnected shares leave the model immediately. A rejected offer expires once. Each service row separates these two generations of water even when the new demand is zero.

Every outlet needs an explicit receiver ID and a nonnegative limit in microlitres per tick. Include the outlet ID in `WorksPolicy::authorised` to permit simulated discharge. Operator controls and power can still prevent discharge. Ordinary requests draw from opening stock first. Overflow devices can then divert eligible excess inflow under the same remaining boundary limit.

The outlet row records the original class, ordinary or overflow route, policy permission, receiver and volume. Neither permission nor the fluid name verifies real-world treatment quality or release authority.

### Publication and recovery

`OperationReport::works` describes one completed tick. Its service rows explain the consumption, disconnection and expiry totals. The existing tick, period and session ledgers count stores, persistent surface water and queues once. Conversion, persistent capture and admitted offers stay internal. A capture from an external rain snapshot enters the ledger as an import through `captured`.

Read `OperationReport::works` together with `WaterOperation::network().last()`. Stage snapshots show the four operating gates and actual conversion. Hydraulic grants record the requested and accepted quantities. For each boundary, the sum of the outlet volumes and `remainingLimits` equals its configured tick limit. `received` groups the same volumes by boundary and class.

Count those volumes once. Copy a report to keep it across a successful step.

The dispatcher stages controls, weather, stock, carries and receipts on a private copy. Only successful reconciliation publishes the candidate and caller rain snapshot. Callers can correct and retry a rejected tick without advancing duty. The [works tests](tests/WorksTests.cpp) cover overflow after a surface debit, recovery, shared limits and legacy operation. This API uses the operation’s own flood field. Independent storm and collection trials still require explicit project bindings and must not debit the same stock twice.

## Operational publication

Phase 18 promotes `U64`–`U68` to `R213`–`R222`. [OperatingBundle.h](include/orion/OperatingBundle.h) supplies the shared Core API. The [publication tests](tests/OperatingBundleTests.cpp) show a synthetic project adapter with surveyed endpoints and an inferred conversion route.

1. Rebuild a trusted AssemblyStore reader from project pins. Encode `ORION-OPERATING 1`, key byte count and exact key. End each line with LF.

   Append the binary settings then the complete canonical assembly. Its independently known size fixes the payload boundary. The assembly retains units, topology, evidence, bindings, policy, seed and parent hashes.
2. Supply the expected adapter key, settings SHA-256 and deterministic decoder independently. Installation checks the header, assembly suffix and settings before decoding. The project owns the settings schema and source permissions. Core validates equipment endpoints, flood cells, schedules and hydraulic profiles. Converters and discharge outlets require a works policy.
3. Pass both sets of reserved identities for the base graph and scene. Assembly bindings and profile inlets, surface returns and outlets share one nonzero ID space. A single host thread stages the overlay before replacing its shared reader. Failed installs leave existing keys intact.

   Detach drops the overlay. Readers retain their original opening state.
4. Create one `OperatingPlay` per session from the accepted reader. Pause ignores commands, stop discards the copy, and restart creates a new session. Original picks return measurements by dataset, feature, asset key and field. Generated picks resolve semantic key, kind and field with transitive evidence.

   Display simulated pressure or delivered litres only through `reading` against the active session. A retained trace keeps its evidence, but its reading expires on the next successful step, stop, restart, detach or replacement. Reinstalling identical bytes creates a new installation.
5. Declare every source and derived product with its complete direct parents and exact digest. Grants default to denied. Use public identifiers. Even when denying the payload, export a nonempty `publicInstructions` value with its key.

   Leave it empty unless both are cleared for sharing. `shareOperatingData` filters the complete local graph. Rebuild locally with project tools and use `recoverOperatingData` against independent pins for the intended subset. These functions perform no downloads and cannot infer missing legal or provenance information.

## Regional acceptance

Phase 19 promotes `U69`–`U73` to `R223`–`R232`. Core supplies reusable acceptance checks. Projects own regional registers, scenarios, measurement adapters, source permissions and budgets.

Keep direct survey observations immutable. A surveyed footprint does not establish the presence, position or rating of equipment. Derivations retain their inputs, inferred topology retains its rule and alternatives, and assumptions identify their policy. Unknowns have no evidence class. Simulated readings belong to a completed session step. Generation, acceptance and publication must preserve these distinctions.

Use [Acceptance.h](include/orion/Acceptance.h) from a project harness. The [acceptance tests](tests/AcceptanceTests.cpp) include a two-period closure, rainfall and recovery run.

1. **Replay.** Pass the same tick-zero operation to each `replayScenario` call. The optional forcing function receives the seed and one-based tick. Use deterministic inputs and declare external power IDs. Disjoint writes commute.

   Duplicate writes to a channel and ID or two remaps on one tick invalidate the run. Orion applies the merged input through the existing operation schedule, including surface weather before hydraulic dispatch. Buffer observer output until the call returns successfully.
2. **Districts.** Give `auditDistricts` one ID per requested service, including unresolved assignments. Supply interval measurements independently of the register. A missing observation leaves that check unevaluated. If coverage cannot meet the minimum even when all unknowns are assumed assigned, retain the known failure. Apply the existing inclusive scenario limits to each district and interval.
3. **Conservation.** Provide independent continuous and restart streams to `auditEndurance`. Each callback returns one tick of stocks, external additions and losses, class transfers and an independent combined account. Include persistent surface storage and pending queues. Represent each class change once with a unique transfer ID in stable order.

   Opening plus credits plus incoming transfers must equal closing plus debits plus outgoing transfers for every fluid. The audit stops at the first issue. A missing tick leaves the result unevaluated. A measured imbalance, discontinuity, arithmetic overflow or replay mismatch fails the audit. The report records the one-based tick, or zero on success.

   Only the previous tick is retained.
4. **Measurements.** Launch `measureTrial` from a single-threaded Linux harness before initialising graphics or worker threads. Each invocation forks a child. Allocate the measured graph and initialise the selected renderer inside that child. Peak RSS includes inherited resident pages.

   Record the build, machine, renderer, graph counts and workload revision accurately. Use separate series for different configurations. Loading is timed separately. Generation, peak bytes and nearest-rank p95 must each meet their inclusive limits in every trial. Missing times, repeated PIDs or a truncated series leave the assessment unevaluated.
5. **Decision.** Supply policy revision, bundle SHA-256, manifest digest and mandatory report pins. Include schedules, seeds, measured outcomes and raw trial data in deterministic project reports. `reportDigest` frames the report kind, name, context, verdict and binary report under schema 1. Obtain pins from independently validated results.

   Never derive expectations from an untrusted submission. `decideAcceptance` requires both scenario and benchmark evidence. Stale or missing reports stay unevaluated. A matching mandatory failure takes precedence. Optional evidence remains available for review.

A report pin covers the ASCII header `ORION-ACCEPTANCE 1` followed by LF, then seven fields in order. These are the numeric report kind, report name, policy revision, candidate digest, source manifest digest, numeric verdict and report bytes. Each field starts with its decimal byte length and LF. Schema 1 uses 0 for a scenario and 1 for a benchmark. Verdicts are 0 for pass, 1 for fail and 2 for unevaluated.

The complete record is hashed with SHA-256. The project supplies the report contents and validates their meaning.

## Demand completion

Phase 20 promotes `U74`–`U78` to `R233`–`R242`. [Demand.h](include/orion/Demand.h) adds service-level demand completion on top of the existing generation and routing contracts. Projects supply the canonical roster, classification rules, source declarations, profiles and eligible sharing groups. Both hosts can use the resulting independent playback cursors.

**`R233`–`R234`** require one request per canonical consumer and service. Resolve aliases before calling `demandCensus`. The result retains every pair, counts positive, zero and unknown central volumes and totals the low, central and high scenarios separately by service. An entirely unknown service has no total. Duplicate pairs, empty identifiers and signed volume overflow abort the calculation.

**`R235`–`R236`** validate a copy of the input plan against independent generation pins. Each observed field retains its original dataset and feature. Supply a datum and scope per dataset. Use separate dataset keys for different contexts. Each inferred field requires an alternatives entry, which can be explicitly empty.

Derived and inferred fields retain their versioned methods and parents. An unsupported field has no evidence class. A surveyed footprint never establishes consumption.

**`R237`–`R238`** reserve `demand/SERVICE` for direct numeric observations on the matching consumer, with `SERVICE` replaced by the exact service name. Use whole `uL/day` from zero through 2⁵³ − 1 for an unambiguous binary64 integer. Do not preselect a meter value. Conflicts remain in the review set and prevent fallback. A measured zero is authoritative.

Without a meter, an eligible estimate requires the consumer’s `classification` text in `category` units to match the supplied profile. Profiles use a name/revision key and ordered nonnegative signed 64-bit daily quantities. Inspect the retained profile separately from the meter and selected band.

**`R239`–`R240`** apportion one shared integer volume at a time with `allocateDemand`. Supply a unique eligible set for one service. The nonnegative integer weights must sum to at most UINT32_MAX. Zero total weight is valid only for a zero budget. Divide before multiplying and rank exact remaining fractions in descending order, breaking ties by ascending service key.

No extra unit goes to a zero-weight key. When apportioning multiple scenarios independently, check band ordering again.

**`R241`–`R242`** start `dailyPulses` at midnight. Equal-duration weights must divide 5,184,000 ticks exactly, and their expanded sum must be in 1…UINT32_MAX. One immutable curve supports all known service cursors. Unknowns have no cursor. A 24-entry curve uses 216,000 consecutive ticks per weight.

Each [LoadCycle](include/orion/Routing.h) retains its own next tick and remainder. Step a disposable copy and keep it only after successful dispatch. Pause emits zero without advancing. Reset explicitly for a new session. Ordinary one-tick curves retain their previous interpretation.

## Potable network balancing

Phase 21 promotes `U79`–`U83` to `R243`–`R252`. [Potable.h](include/orion/Potable.h) exposes three independent operations. The project supplies corridor eligibility, source declarations, a hydraulic graph and candidate settings. No route is automatically commissioned.

**`R243`–`R244`** bind each feed to an explicit source port. Surveyed ports require a source reference. Inferred feeds and assumed imports require a name and revision separated by a slash. Source evidence grants no simulation permission. Raw abstraction requires a matching raw port and explicit treatment to reach potable consumers.

Admission spends the lesser of the available offer, tick ceiling, remaining allowance and receiving room. Stored water remains finite after the allowance runs out.

**`R245`–`R248`** use one pressure zone per `completeMains` study. A multi-source shortest path traversal starts at eligible imports. Positive integer costs guarantee progress. Equal costs prefer the smaller source ID, then the incoming edge key. Each directed reach receives the coincident sum of granted demand and refill.

The earliest maximum identifies the peak slot. [Main sizing](include/orion/Distribution.h) preserves a supplied observed option and checks its rating, velocity and loss. Every affected path lists inadequate reaches. Only paths with `MainHold::None` pass this design stage. Rerun after changing corridors or grants.

**`R249`–`R250`** replay each named alternative from the original stocks with a bounded number of candidates and solver trials. The first blocking interval records unknown requests, shortfalls, pressure breaches for positive requests, closing reserve deficits or solver diagnostics. Repeated keys stop the search. A failed choice contributes no live state or published history. Infeasibility covers only the supplied alternatives.

A repeated key returns `Cycle` and a trial limit reached with candidates left returns `Exhausted`. If no choice passes after all attempts, a solver failure yields `Nonconverged`. Otherwise a choice held solely for missing requests yields `Incomplete`. Only a measured failure for every choice yields `Infeasible`.

**`R251`–`R252`** advance one 60 Hz tick per successful call. Reserve stores can supply consumers while they hold stock. Floors measure deficits and do not prevent emergency drawdown. Source outages isolate incident pipes and treatment, valve closure blocks both directions and pump outages restore the configured setting on the next unaffected tick. State commits atomically across the network.

Invalid commands throw and a failed balance returns tick zero. Neither advances the session.

## Foul network completion

Phase 22 promotes `U84`–`U88` to `R253`–`R262`. [Foul.h](include/orion/Foul.h) joins committed potable deliveries to [collection](include/orion/Collection.h). Projects supply candidate routes, limits, equipment permissions and current receiving allowances. The engine does not derive operating rights from mapped features.

**`R253`–`R254`** require one return rule per site. Each delivery generates consumed volume and either a disconnected share or a connected share due next tick. The [shared calculation](src/orion/Operation.cpp) carries the remainder in ten-thousandths of a microlitre. An unknown request contributes no new volume. The previous queue still matures. An origin key identifies the allocation independently of the physical junction.

**`R255`–`R256`** check project alternatives from a frontier to a matching foul or combined terminal. Callers must permit every directed reach. The gravity review fits the entire chain, retains observed invert values and records missing dimensions, conflicts and failed joints. A selected route remains inferred. The preferred feasible route has the least summed corridor cost, with stable candidate key as the tie breaker.

The review retains the first identifiable failing reach. An unresolved independent obstacle can block clearance without identifying a local reach.

**`R257`–`R258`** defer every lift while any submitted gravity route passes. A lift requires explicit permission, eligible site and receiver, a power binding, a directed first arc and a valid wet well. The installed head must cover rise and design loss within the allowed ceiling. Gravity checks still apply downstream. A feasible design supplies a proposed collection origin. The project separately commissions the operating plan.

**`R259`–`R260`** reserve opening stock in origin key order against pump duty, shared links and terminal intake. The project supplies intake limits after accounting for downstream storage and processing. Preview runs on a copy. Commit repeats the reservation and requires an exact receipt map including zeroes. A mismatch leaves the entire session available for retry.

Receipt confirmation concerns intake only. Treatment and discharge require separate evidence.

**`R261`–`R262`** carry well stock and level commands across trips. After dispatch, each origin receives its held backlog, due returns and separately recorded infiltration. The service ledger records acceptance into the origin queue. The collection ledger separates stored volume, surcharge and unplaced arrivals. Remaining surface room and rated relief capacity jointly limit deposits.

Unplaced arrivals remain held for the next tick. A surface store accumulates inventory until the end of this session. This phase does not route that inventory over terrain.

## Surface integration

Phase 23 promotes `U89`–`U93` to `R263`–`R272`. [Surface.h](include/orion/Surface.h) adds registered tile coverage, dynamic routing and versioned weather to the [storm session](include/orion/Storm.h). Projects supply a finite catalogue of sampled squares, a mask, projected rectangles and explicit drainage links. The API models volume transfers to terminals. It does not calculate flood velocities or survey underground connections.

**`R263`–`R264`** use one signed column and row per mask square. Every square has a tile ID. A missing storm patch or unmounted tile counts as unsampled. For active squares the coverage calculation clips half-open rectangles at exact integer millimetre boundaries. Priority is roof, hard surface, permeable ground, then lexical key within each class.

Unclaimed sampled area is unresolved. These four sampled totals and unsampled area sum to the mask area. The classification describes projected cover. The project separately supplies each sampled square’s infiltration and retention policy.

**`R265`–`R266`** require common origin, pitch and axis directions on every tile. They also require unique footprints and matching exit registers. Only declared cardinal neighbours can exchange runoff. A missing endpoint, barrier or level change prevents a join. Reverse breadth-first routing across equal or descending heights favours the fewest links and then the smallest terminal ID. Unreachable water ponds.

Closing an exit temporarily treats it as ground. Remounting replaces routes and preserves balances, including dormant cells.

**`R267`–`R268`** allow one commissioned device per inlet target. The feature’s surveyed or inferred basis describes that feature alone. The capture map associates each contributing square with its downstream device, independent of temporary suspension.

Ports accept runoff or an explicitly declared combined class. Separate foul ports cannot participate. A combined return keeps its class on the surface. Only a combined inlet captures it.

**`R269`–`R270`** route opening mobile runoff when an active destination becomes available, including during a dry tick. Retained water and combined stock stay out of that movement. Capture reserves the device rating and remaining opening port room in stable ID order. Surcharge then uses remaining opening port stock and free surface room. Pending capture cannot fund a return.

Inlets cannot recapture a return in the same tick. Earlier direct `StormSession` callers retain their original routing behaviour.

**`R271`–`R272`** require source, revision, surveyed or assumed basis and one depth increment in nanometres per active sampled tile at each consecutive 60 Hz tick. Dry weather uses explicit zero. The first tick of the day has slot zero. Closing a ledger preserves the absolute tick, rain and loss remainders, ponding, held water and port stocks. Only registered open exits contribute boundary exports.

The session retains the latest successful frame. For replay, projects record the initial plan and clock offset, pulses, tile and exit changes, and ledger closures. The clock offset alone does not restore physical inventories.

## Treatment and outlet sizing

Phase 24 promotes `U94`–`U98` to `R273`–`R282`. The [Core API](include/orion/Treatment.h) supports offline comparisons and a separate, disposable treatment session. Projects own the evidence, commissioning decisions, outlet policy and clock. A treatment session does not also run Phase 17 on the same stock.

**`R273`–`R274`** preserve all candidate footprints and reasons for rejection. Supply the survey reference or an inferred rule/revision, usable area in m², access and exclusions. Match service and both fluid classes. Rank eligible sites by cost then key. A surveyed site can host an inferred process. Its equipment, capacity and connections need independent evidence.

**`R275`–`R276`** sum simultaneous terminal profiles on one uniform grid and add reserve once per cycle. Divide by the number of scheduled slots outside outages, rounding up. Report idle load, no available duty or no eligible rating separately. Among permitted compatible entries choose the smallest sufficient rating, breaking ties by key.

**`R277`–`R278`** replay opening feed processing and opening product withdrawals before new arrivals and product credits. Proposed limits flag overflow without truncating the replay. Compare peaks, first exceedance and signed drift per cycle. The offline envelope assumes secondary output can be taken away. A live stage must have actual space for it. Positive drift can exhaust a larger tank later.

**`R279`–`R280`** allow simulated releases only through a typed binding with a revision and explicit inclusive tick windows. In ascending output store ID order grant at most the request, opening inventory and unused receiver budget. Suspension preserves unused quota within a window. Gaps deny release and the next window starts its own allowance. A watercourse or mapped outfall confers no permission.

**`R281`–`R282`** process enabled stages in ID order after releases. Bound the feed debit by rating, duty, outages, remaining opening feed and free space for both outputs. Split declared loss first and secondary output second, carrying each fractional remainder independently. Reconcile collection admissions by terminal and fluid. Post one current receipt per feed last, making it available next tick.

Failure preserves the previous frame including fractions and quotas. Atomicity covers one treatment step only. The caller must coordinate collection and other sessions.

## Regional wastewater transfers

Phase 24 also covers `U109`–`U114` in [Transfer.h](include/orion/Transfer.h). The [synthetic tests](tests/TransferTests.cpp) exercise a shared trunk and a cascade.

**`R303`–`R306`** bind one inlet per well from local collection, an external observation or an upstream main. Validate an acyclic route to compatible treatment. Preserve optional documentary role keys and require separate simulation rules for every well and main. Apply powered opening dispatch in station ID order with shared reach budgets.

**`R307`–`R310`** admit whole microlitres to finite pipelines. The terminal budget bounds each end per tick. Release oldest mature batches into opening receiver room, then grant new space. Late arrivals cannot pump or convert immediately. Missing external observations stay absent. Reject duplicate writers or excess imports and retry without advancing.

**`R311`–`R314`** pin the regional payload, allocate distinct inventory IDs, confirm local handoffs and publish all stages atomically. Commissioning counts credits and stocks in wells and transit, checking deadlines, grants and latches. It verifies outage recovery against baseline stocks.

## Continuous publication

Phase 25 promotes `U99`–`U103` to `R283`–`R292` and `U115`–`U116` to `R315`–`R318`. [Continuity.h](include/orion/Continuity.h) coordinates surface, supply, foul collection and transfer sessions. The transfer session owns treatment. Projects own their data formats, acceptance decisions, UI and the deterministic decoder. The optional installation is in memory. It does not modify a world or start either host.

**`R283`–`R284`** require core payload keys named `supply`, `foul`, `surface` and `treatment` on a common declared coordinate frame. The decoder supplies their exact digests, the 60 Hz clock, the plans and field evidence. The `policy` payload pins the generation profile. All evidence inputs must agree with the reconstruction. Use a single namespace for stock IDs.

Each supply site needs a return decision, including explicit disconnections. Match sewer classes and bind each served terminal directly by feed ID or via a pinned `transfer` payload. Potable treatment stays inside the supply network. Surface ports and foul relief stores have separate owners. Spatial coincidence creates no transfer.

**`R285`–`R286`** identify a reconstruction by the SHA-256 of an ordered, length-prefixed manifest. Pin exact bytes, parent digests, provider, retrieval method, date, licence, credit, coordinates, transformations and policy revisions. Verify the complete payload set and acyclic ancestry before decoding. The approved digest must come from an independent review. Pin the decoder version with the transformation.

When any ancestor lacks permission, the [operating data filter](include/orion/OperatingBundle.h) withholds the payload. Only separately cleared keys and instructions can describe withheld payloads in the public subset.

**`R287`–`R288`** stage the clock, [weather](include/orion/Surface.h), [supply](include/orion/Potable.h), [delayed returns](include/orion/Foul.h), [regional transfers](include/orion/Transfer.h) and [treatment](include/orion/Treatment.h) on private copies. Limit local intake by opening well room. Single ticks preview collection and confirm local totals after transfer settlement. A one-second submission runs collection once per tick on the disposable state and checks each settlement before publishing. Treatment receives only direct admissions or mature deliveries.

Optional external confirmations must match the entire terminal register, including zero admissions. Passing an empty map checks that there are no terminals. A failed solve, excessive intake or final mismatch discards the entire trial. A successful call publishes all ledgers in one immutable frame. Weather totals accumulate from opening.

Other readings retain their subsystem units and reporting periods. Plan intake room before dispatch. The coordinator does not silently discard excess or retry with a smaller budget.

**`R289`–`R290`** select fields by asset and attribute. Preserve original observations, ancestry, rule alternatives and profile identity separately from simulated closing volumes in microlitres. Compare retained frame identity and installation identity. Equal digests or tick numbers alone are insufficient. Old frames remain historical records.

Inspection results retain private source pins. Export only the filtered payloads and instructions from `shareRebuild` with the required attribution.

**`R291`–`R292`** replace the installed opening only after successful local verification, decoding and construction. One owner serialises publication and access to a store. Each session has one writer and independent pause and restart controls. Existing sessions retain their opening across replacement. Each submission copies simulation state once for rollback.

An interactive owner can submit one detached interval and poll for completion. The worker uses immutable opening and state references. Only an unpaused owner poll publishes a successful frame. A failed poll rethrows the worker exception once and permits retry. The owner retains at most one superseded state and frame for the next worker to release before allocating another trial.

Readers can retain older snapshots independently. Restart and destruction join outstanding work and discard its result. For an explicit paused host step, a system can use `Step::manual` to select `poll(true)` for pending work. The water session has a separate pause switch that prevents publication even on a waiting poll. Synchronous studies continue to use `step`.

Regional performance and endurance checks remain in Phase 26.

### One-second water publication

**`R315`–`R316`** retain the 60 Hz engineering clock. [WaterWorkers](src/orion/WaterInterval.cpp) consumes a second of ordered samples per transaction. A session reuses one to eight computation threads and a separate asynchronous coordinator. Each second starts with one copy of the last committed state for rollback. Surface dispatch can run alongside disjoint supply components.

The first and last supply ticks use ordinary dispatch. For fixed heads and unchanged equipment, reuse the first tick’s quantised pipe requests for the 58 interior ticks. Recompute connectivity, opening stock and room, source allowances and demand at each tick. Allocate pipes in ascending ID order within each connected component. Dynamic head, equipment or balance controls use the scalar path.

Delivery columns retain ascending service ID order.

**`R317`–`R318`** settle returns, collector limits, pumping, transit and treatment in order. A failed job drains all others before the trial is discarded. Repeated dry weather with unchanged closures skips routing only after a dry tick with no movement, returns or capture. Remount invalidates this shortcut. The closing snapshot carries the last tick’s grants and cumulative storm ledger.

Use single ticks for per-tick audits. One-second publication does not certify a commissioning workload.

## Regional commissioning

Phase 26 promotes `U104`–`U108` to `R293`–`R302`.

[Commissioning.h](include/orion/Commissioning.h) exposes project-run studies in Core. Projects choose scenarios, independent observations, performance budgets and report pins. A repeated result cannot establish the accuracy of an inferred asset.

**`R293`–`R294`** replay a reference and two challenged sessions from one approved opening. Peak demand uses microlitres per tick, storm depth uses nanometres per sampled tile and leak rate uses litres per second on an open pipe. Drought disables a feed. Valve, booster, collector lift and regional station outages require installed controls. Record actual treatment receipts by feed, including delayed arrivals.

A temporary leak override expires after one interval. Keep affected and control sites disjoint. Compare control readings with the reference at every tick. Recovery starts at the first tick where affected sites stay reachable and match reference requests. They must meet reference delivery until study end. A regional station challenge also requires the same closing well volumes, pipeline batches and treatment stocks as the reference.

**`R295`–`R296`** group head, pressure and flow observations by provider, variable, site and half-open interval. Sample aliases cannot hide overlaps. Keep predictions and signed residuals keyed by sample. Choose the lowest fitting mean absolute error, breaking ties by candidate key. Only the selected trial’s holdout error determines whether it meets the tolerance. Without independent validation, retain sensitivity results only.

**`R297`–`R298`** compare two dispatch sessions against the prior closing at every tick. Include delayed and unplaced returns, external credits, wells, in-flight batches, process transfers, storage, outlets and surface fractions. Compare batch deadlines and pump state even when total volumes agree. Separate combined capture from other runoff. Retain the last matching state.

A divergent tick fails the audit. Missing input or a short matching run leaves it unevaluated. The first issue is the divergent or missing tick, or zero on success. Qualification requires at least 10,368,000 consecutive ticks per session at 60 Hz.

**`R299`–`R300`** time generation, loading and full dispatch in fresh child processes from a single-threaded parent. Count supply nodes, collection origins, relief stores, storm ports, sampled patches and treatment stores as nodes. Count pipes, collection arcs, storm edges and treatment stages as links. A regional plan adds one node per well and main inventory, one link per station arc and one delivery link per main. Count shared arcs once across all station paths.

The [regional dimension test](tests/TransferTests.cpp) rejects direct-only counts for a pumped network. Require distinct candidate and stress manifests, matching environments and disjoint process IDs. Apply inclusive generation, load, peak memory and nearest-rank p95 limits to each series.

**`R301`–`R302`** require independent pins for the candidate, sources, policy and report bytes. Compare reported site and district pairs with the original register and match the site set to the installed supply network. Required scenario keys are `incidents`, `districts` and `endurance`, plus benchmark `workload`. Missing coverage prevents a pass. Mandatory failure takes precedence.

Keep optional results and risks visible. Review never installs a world, changes source rights or promotes inferred infrastructure to surveyed evidence.

## Physical quantities and session profiles

Both hosts use the same core simulation. Each row has one accountable host in the trace. The editor owns Play and the player consumes the same snapshot.

**`R319`** Quantities shall represent all seven SI base dimensions with signed integer exponents. See [`quantityDimensions`](include/orion/Quantity.h).

**`R320`** Arithmetic shall reject addition or subtraction across incompatible dimensions at compile time. See [`quantityAddition`](include/orion/Quantity.h).

**`R321`** Multiplication and division shall derive result dimensions by adding or subtracting corresponding exponents. See [`quantityProducts`](include/orion/Quantity.h).

**`R322`** Temperature conversions shall distinguish absolute temperatures from temperature differences. See [`quantityTemperatureOffsets`](include/orion/Quantity.h).

**`R323`** The constants catalogue shall record each value, SI unit, source edition and uncertainty or exact status. See [`physicalConstantsCatalogue`](src/orion/PhysicalConstants.cpp).

**`R324`** Each Play session shall use one immutable set of universal constants and one validated environment profile. See [`physicalProfileSessionConstants`](src/orion/PhysicalProfile.cpp).

**`R325`** The Earth profile shall default to gravitational acceleration of 9.81 m/s² along negative Y. See [`physicalProfileDefaultGravity`](src/orion/PhysicalProfile.cpp).

**`R326`** Profile validation shall reject non-finite values, incompatible units and invalid physical ranges before replacing session state. See [`physicalProfileProfileValidation`](src/orion/PhysicalProfile.cpp).

**`R327`** Solvers shall synchronise internal time with each 60 Hz tick boundary without rounding event times to whole ticks. See [`physicalClockSubtick`](src/orion/PhysicalClock.cpp).

**`R328`** Orion shall apply Earth defaults to worlds that lack profiles without changing saved data. See [`physicalProfileLegacyLoad`](src/orion/PhysicalProfile.cpp).
