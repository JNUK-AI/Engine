# Orion architecture

Orion has two desktop hosts. The **editor** owns an editable document and can run a disposable preview. The **player** runs a saved project using the same simulation, registered extensions and renderer. An optional Model Context Protocol (MCP) client operates the editor's live state. The client supplies the language model.

The [SysML model](model/Orion.sysml) defines requirements and verification objectives. This guide maps them to the running code. See [design decisions](docs/Design.md) for trade-offs and [AGENTS.md](AGENTS.md) for the change workflow.

## Build boundaries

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
| `Orion::Core` | [World and components](include/orion/World.h), [document history](include/orion/Document.h), [simulation](include/orion/Simulation.h), [motion and tracking](include/orion/Motion.h), [project files](include/orion/Project.h) and [frame extraction](include/orion/Frame.h). Uses GLM for maths and yaml-cpp for persistence. |
| `Orion::Graphics` | [Renderer](src/graphics/Renderer.cpp) and [shaders](src/graphics/Shaders.cpp). Converts a frame into OpenGL colour, depth and picking data. |
| `orion_desktop` | [Desktop](src/desktop/Desktop.cpp) owns the SDL window and GL context, samples movement and swaps buffers. |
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

[World.cpp](src/core/World.cpp) implements both the entity hierarchy and document history. Reparenting rejects cycles and preserves the local pose. Ancestors contribute to the world transform and inherited visibility. Duplicate and delete operate on whole branches.

An inspector drag may update the draft over many frames. Committing a changed gesture adds one undo entry, retains up to 64 prior states and clears redo. Dirty state compares the draft with the last saved snapshot. Undoing back to the saved state clears the dirty indicator.

[Project.cpp](src/core/Project.cpp) writes versioned YAML. Loading creates a candidate world, resolves registered components and linked OBJ geometry, then connects parents after all IDs exist. A failed load leaves the active document intact. Linked paths are relative to the project on disk. Repeated references share geometry during load. Saving validates data, writes and synchronises a temporary sibling, then renames it over the destination.

### Simulation and extensions

[MeshBuilder](include/orion/MeshBuilder.h) assembles coloured primitives into immutable meshes. The built-in cube uses the default paint. [Lettering](include/orion/Lettering.h) partitions glyphs into ink and background trapezoids. [Materials](include/orion/Materials.h) generates repeating surface maps and bakes rectangular interiors from project callbacks. These CPU utilities belong to `Orion::Core` and need no graphics context. [Courageous geometry](projects/Courageous/Geometry.cpp) extends the builder with ship fittings and supplies its own material layers and texture coordinates.

[Character helpers](include/orion/Character.h) provide heading-relative walking, a biped with optional elbow, knee and ankle joints and a follow camera. Each project owns the runtime instances, input bindings, surfaces and collision rules. [Courageous](projects/Courageous/Sailor.cpp) restores the eye pose before machinery moves, poses the sailor after walking and limits camera reach using the ship layout.

[Navigation](include/orion/Navigation.h) provides rectangular and convex footprint collision queries, stair flights with optional handrail clearance, sliding and hinged doors and passenger lifts. The world system owns each mechanism for one simulation session. A hinged door manages its own proximity thresholds and drive. A lift route coordinates a drive across successive landings. [Courageous](projects/Courageous/Portals.cpp) binds the drives to ship entities and controls, checks aircraft interlocks and publishes the resulting travel fractions for lighting and walking. Its [layout](projects/Courageous/Layout.h) defines the deck outlines, labelled stair routes and stepped lift wells.

[Simulation.cpp](src/core/Simulation.cpp) copies the authored world on the first Play. Play resumes a paused session with its clock and callbacks intact. A second Play while running fails. Stop releases the copy before a new session starts. Real-time advancement runs at 60 Hz with at most eight ticks per call. Paused sessions can advance one tick explicitly. Each tick has three ordered phases.

1. Run world systems in registration order. Systems may create, remove or reparent entities.
2. Reconcile behaviour instances by entity ID, attachment index and behaviour key. Changing parameters preserves callback state. New attachments can run in this tick.
3. Dispatch visible entities in ID order and their behaviours in attachment order. Each callback receives the entity, parameter snapshot, movement axes, look displacement, fast-travel request and simulation time. The Step also supplies the inverse linear transform of the parent so Move can apply a world displacement to a local position.

The registry is the extension point for reusable meshes, behaviours and systems. The inspector and model tools discover registered names and defaults. Projects persist keys and values. A matching compiled module supplies the implementation. See the [extension guide](docs/Extensions.md) and [Pulse example](examples/Pulse.cpp).

### Rendering and picking

Coordinates are right-handed, with metres, +Y up and cameras looking down local −Z. Local transforms compose as `T × Rz × Ry × Rx × S` with angles in degrees. A child's world matrix is its parent's world matrix multiplied by its local matrix.

[Frame extraction](src/core/Frame.cpp) resolves visibility and transforms without touching OpenGL. Editing uses a separate navigation view. Preview and player choose the first visible camera by ID, falling back to the default view. The renderer uses a studio light and up to eight point lights. Vertex tints multiply the display colour before shading. An interpolated unlit weight blends the shaded result towards this tinted colour.

Registered meshes can share [material detail maps](docs/Extensions.md#material-detail). The registry resolves the maps by mesh key and each frame keeps them alive through its surfaces. The renderer caches one mipmapped texture array per shared library. The material pass derives tangent directions from world positions and UVs, applies relief to lighting and uses the original normals for shadow bias. Foliage layers use colour alpha for cutouts and a shared vertex shader for tip movement. Camera, picking, ambient and shadow passes agree on coverage. Changes to the wind, layer mask or texture invalidate affected shadow views. Culling bounds include the maximum displacement. Other materials keep their original depth and picking geometry.

The OpenGL 3.3 backend separates opaque runs from translucent triangles on upload. Opaque triangles with a lighting contribution supply the shadow and ambient visibility passes. The renderer projects sunlight onto directional depth maps for view depths up to 10, 35, 105 and 350 metres. Each 1536 × 1536 layer uses a light-space grid snapped to whole texels and includes off-camera casters. Filtered depth comparisons blend across the last 15% of each range.

Each of the first eight visible point lights uses a depth cubemap with six 512 × 512 faces. The renderer allocates them on demand and reuses them across camera, colour and intensity changes. Moving a light refreshes its cube. The shader compares depth along the dominant cube axis using the same perspective projection as the depth pass. Filtered comparisons across face boundaries affect only the corresponding lamp.

On upload, the renderer bounds the solid triangles in mesh space. Each cascade and cube face tests these bounds against its own six clip planes, so an off-camera object can still cast a shadow. The renderer matches instances by entity ID before evicting expired uploads. It redraws a view when its projection changes or when the old or new bounds of a changed instance overlap that view. Clearing the affected view before drawing its remaining casters removes shadows left by moved or deleted objects.

The ambient pass records normals, solid vertex tint and linear view depth at viewport resolution. World systems can drive three runtime opening fractions. Frame extraction snapshots these fractions for the shader to weight baked daylight contributions in the surface, reflection and haze calculations. Optional interior boxes combine baked face maps, parallax-corrected reflections and extinction. Short screen-space rays sample the solid tint and estimate hit lighting from the local maps. Shadow views reject invisible runs of up to 256 solid triangles within a mesh. A half-resolution spiral search estimates ambient occlusion within 1.2 metres, using visible surfaces only. Depth-aware upsampling applies it to sky fill. All three effects leave unlit colours unchanged.

Camera passes use reversed 32-bit floating-point depth. The clear value is zero and larger values win. Native zero-to-one clipping on OpenGL 4.5 or ARB_clip_control keeps the depth calculation in the rasterizer. Older contexts use the standard clip volume and write the near distance times reciprocal view depth in the fragment shader. The fallback can cost early depth rejection. Both preserve the 0.03 m and 2000 m camera limits. Grid rays, public view projection and shadow maps keep the conventional transform. The renderer restores conventional depth state after the camera passes.

The scene pass writes colour and integer entity IDs against the same multisample depth buffer. It draws the opaque runs first, then sorts translucent triangles across instances by camera-space centre depth and blends their colours from far to near. Lit translucent surfaces include an approximate sky reflection. Fully transparent fragments leave both attachments and depth unchanged.

With `GL_ARB_gpu_shader5`, the mesh shader skips lighting when the incoming coverage mask fits in one word and is empty. Any covered sample keeps the full shading path. OpenGL 3.3 devices without the extension use the same shader with this check omitted.

The renderer defaults to four samples per pixel. The hosts accept two, four or eight, capped by the common limit of the three attachment formats. If a driver allocates extra samples, a coverage mask and matching resolve indices select the requested count. Shadow and ambient passes keep their original resolutions. A fullscreen pass averages colour into the display texture and copies the ID of the closest covered sample into a separate integer texture. A thin edge remains selectable when it covers only part of a pixel.

Picking reads the nearest visible ID and converts top-left UI coordinates to the GL origin. The editor displays the colour texture and adds manipulation handles. The player blits colour to the window. The geometry cache uses weak mesh ownership so expired entries can be evicted on the next draw.

## LLM control

The normal editor runs without a model connection. With `--mcp`, the editor services requests alongside local input. With `--mcp-headless`, it waits on the pipe while idle and retains an OpenGL context for captures. Both modes run tool operations on the host thread.

1. [ModelChannel](editor/ModelChannel.cpp) reads bounded, newline-delimited messages and queues replies. [Control.cpp](src/control/Control.cpp) negotiates the session and dispatches known tools.
2. [Schema.cpp](src/control/Schema.cpp) defines the schemas used for discovery and validation. The adapter checks whether the editor is busy and compares any supplied revision against the observed authoring state.
3. [Tools.cpp](src/control/Tools.cpp) stages edits and validates every entity in the candidate world, including untouched entities. A successful batch commits once to the shared document. A rejected batch or dry run leaves history untouched. During preview, inspection reads runtime state and authoring operations are blocked.
4. [Capture.cpp](editor/Capture.cpp) renders a clean 640 × 360 PNG for the client. Saving is explicit and limited to the original launch project while it remains current.

The revision tracks observed document changes within a session. It provides no external file locking. Compiled extensions run with host privileges. The [model control guide](docs/ModelControl.md) covers the seven tools, client configuration and limits.

## Offline terrain preparation

[orion_geography.py](tools/orion_geography.py) is an optional Python module outside the runtime dependency graph. Projects supply ordered north-up raster paths, projected EPSG code, west and north coordinates and extent in metres. The mosaic reads intersecting windows at one metre resolution. The project selects roads and supplies local X east, Z south lines, widths in metres and a boolean protection mask. It owns all source licences, classification rules, special structures and output encoding.

[Road sections](tools/orion_roads.py) resolve one carriageway at a time. Supply a project RoadProfile and OSM-style tags to `resolve_section`. For two-way single-lane decks with pedestrian access, `shared_deck_ends` indexes endpoint and highway class. Before resolving unmeasured widths, `shared_profile` applies project walkway allowances to the deck and the class envelope to matching two-way single-lane approaches. This keeps a single traffic lane. Use `crossing_ends` and `road_surface` to end asphalt at the abutments of spans over other roads and combine those cuts with the per-road sets from `junction_ends`. Supply connected ground roads in the same order. At a wider side-road exit, use a flat end only if two transverse arms at a shared vertex cover the entire cut. Each corner must project onto its arm within the segment length and half-width. Keep round ends for dead ends, unsupported bends and forward continuations. A geometric crossing alone does not establish connectivity. Explicit metric width wins over conflicting per-lane widths. Consistent `width:lanes` preserves uneven lanes. Otherwise use the total count or sum directional counts, then fall back to the profile. `RoadSection.boundaries` yields offsets in the east/south frame. Pass the same ordered sections to `grade` as the corresponding (line, width) pairs. Imports without sections retain the original grading behaviour.

For roundabouts, pass the designated road indices to `roundabout_limits`. Merge exact endpoints into simple closed rings. Clip only exterior approaches that share a ring vertex and leave the circulating lane intact. Use the resulting ring and approach masks in `footway_surface`. The ring winding and source direction identify its inner side, which requires explicit footway evidence. Incomplete arcs keep their ordinary junction treatment.

The grader fits the supplied road lines to the shared ground grid. It samples the original terrain by bilinear interpolation at intervals of at most 1 m. Each station takes the median of its own elevation and the means of available symmetric pairs up to eight stations away. This preserves a steady incline while rejecting short outliers. At way ends there are fewer pairs, so sustained errors and errors at endpoints can survive.

For each metre cell, project its centre onto each nearby way and interpolate the filtered profile. Blend junction estimates with weights proportional to 1 / (1 + (distance / half-width)²), tapered linearly from 1.5 to 3 m beyond the road edge. The extra margin supports the four-sample terrain corners. With sections, relax second differences exceeding the curvature target for up to 32 passes, fixing the two endpoints. Constant slopes have zero second difference. Subtract the camber ratio times lateral distance out to the road radius, tapering the 10 cm survey allowance to zero over the inner 1.5 m. A retained-camber profile uses the measured relief allowance of 8 cm instead. Apply the allowance once after blending junctions. To protect cliffs, reduce the correction linearly for differences from 3.5 to 5 m and skip larger differences. Leave protected cells unchanged.

The second pass examines road cells still above the review threshold. The project can supply its clipped carriageway mask. Otherwise the grader uses the centreline buffers. Each metre edge joins two four-sample terrain corners. The common pair cancels, leaving two positive and two negative samples. Within three cells of a violation, the solver shares excess rise between adjustable samples and averages corrections where edges compete. It can undo a profile adjustment and move a reliable sample up to 0.40 m beyond the range between its measured and fitted values. Protected samples and separate levels stay fixed. Consistent inclines over eight metres that agree with the profile within 0.10 m retain the measured heights.

At unresolved road edges the solver reconsiders height discrepancies between 3.5 and 12 m. At least five road samples within 5 m must agree with their profiles within 35 cm, with fitted elevations within 60 cm of the candidate profile. At least two off-road samples within two cells must continue the rise or drop by more than 3.5 m. This lets the solver extend a supported incline across a bank without applying that treatment to isolated holes. A qualifying sample can move between the survey and the fitted profile. It gets no additional movement allowance. Protected samples never qualify.

The first pass through these constraints targets moderate slopes for up to 200 iterations to let corrections propagate along shared edges. Where both surfaces exceed 0.80 m per metre, it starts from the original grade. Later passes prioritise cells within the limit on either surface. The final check uses the exported centimetre precision and the same clamped corner averages as the hosts. If a previously acceptable cell exceeds the limit, restore its original support and repeat until the whole mask passes. The limit is a check on newly introduced steepness. Existing steep roads can remain steep.

## Offline feature preparation

Use the modules in `tools/` with aligned ground and surface elevations in metres. Rows increase south and columns increase east from the outer north-west corner. Run feature extraction before grading changes terrain elevations. The project supplies source interpretation, land classes, architectural styles, filenames and output encoding.

- [Buildings](tools/orion_buildings.py) clips secondary outlines against primary footprints, clears routes using line, radius and covered status, and fits sections using project height and clearance settings. A footprint with no interior samples yields no building. A covered passage retains its upper outline and receives separate lower walls and a soffit. Cap triangles and wall edges exclude degeneracies at millimetre precision.
- [Roofs](tools/orion_roofs.py) accepts flat, gabled or unspecified shape hints. Each fitted section carries a ridge centre, cross-slope axis, half span, slope and eave elevation. The fitter can partition wings and stepped terraces. Pass the groups of fitted parts to `mapped_rows` to reconcile shared walls before writing project records.
- [Vegetation](tools/orion_vegetation.py) samples woodland peaks in eight-metre patches. Additional candidates come from five-metre patches, pass local canopy and project eligibility checks, then compete for space in descending height order. The project supplies eligibility and evidence callbacks on column and row arrays. Hedges use a metre exclusion grid and a half-metre eligibility mask.

### Roadside layout

For junction controls (R45), `approaches` indexes arms at shared vertices, including both directions through interior vertices. Add vertices at true connections before indexing. A geometric crossing alone creates no connection. Sample setbacks along the approach and use `turn` to classify travel from the incoming to the outgoing arm. Use `bands` for equal alternating widths within project bounds. The project selects eligible traffic movements and sign text. Core lettering supports decimal digits and an arrow for oriented panels.

[Roadside layout](tools/orion_roadside.py) takes project-selected dimensions in metres. Pass a line to `dashes` for complete marks along the curve or to `frame` for the travel and left vectors in the east/south grid. A direction of −1 reverses both vectors. Use `stations` to distribute posts between setbacks. Reserve mapped positions first with `PostIndex.accept`. It checks fixed geometry, junctions and earlier reservations, including those on other roads. Use `rail_panels` to clip a mapped alignment against exclusions before subdividing each straight section. The project decides what belongs on a road and supplies the assets, traffic rules and collision dimensions.

### Road profile checks at junctions

At an endpoint, compare four consecutive slopes against the bare-earth survey. Require a consistent direction, a survey peak at least as steep as the fitted end and integrated rise agreement within 10 cm. At a side-road junction, a terminal crossfall can reflect the grade of the through road. Require a shared interior vertex, two opposing surveyed shoulder slopes and three valid through-road stations with matching projected grades in both terrain grids. Keep blocked or contradictory samples under review. These checks classify existing terrain without modifying its elevation.

### Priority junctions

[Orion R59–R60](tools/orion_junctions.py) use exact shared road vertices. A route with rank zero excludes its junctions. First look for opposed arms that permit through travel and are at least as important as the other arms. At tied crossroads require unique continuity by source way or route name. Exclude forks into paired one-way carriageways, protected nodes and outbound-only arms. Send ambiguous choices to review.

When an intersection is skewed, compare the actual arm directions. An arm pointing away from another can be safe even if their projected extensions align. Require a unique higher class or a continuous route at a skewed crossroads. A diagonal side road can also be identified by tracing both through roads to a common nearby vertex. Keep a single incoming one-way split free of inferred priority controls and respect explicit exclusions on incoming arms.

At three-arm junctions, check for two short terminal stubs before assigning priority. Each must end within four road widths without another junction or control. Follow access-only links beyond a short spur and reject the turning-head inference if the links reconnect to another public road. Leave turning space clear. Where a short fork meets the same through way twice, assess the two mouths individually and leave the internal split clear.

If the first pass is ambiguous, look for a continuous source way or a distinct route name corroborated by the branch angles. A project can group comparable local road classes. Only within that group can a lower-ranked continuous road take priority over a side road of equal or lesser width. The report records the geometric evidence for these inferences.

Supply incoming width, driving side and a metric profile. Intersect two offsets of the priority road edge with the incoming lane to fit complete dashes. At a survey edge, keep only complete dashes with matching counts on both rows, at least two per row and at least two thirds of each original row. Limit the approach to the next junction or protected point. A single private driveway ending on a continuous public street does not interrupt its approach. Fit a hollow triangle only inside that envelope. Search the verge for a clear upstream-facing sign. Check the final paint against the lane, the main carriageway and the exported surface. An unavailable position goes to review. Incorrect facing or missing supporting geometry fails import.

### Roundabout controls

[Orion R57–R58](tools/orion_roundabouts.py) enumerate the two ends of each approach separately. Supply the road lines and widths, indices of circulating sections and travel directions (+1 forward, −1 backward, 0 both). Closed rings define the outer envelope and the unpaved island. Only connected incoming arms qualify.

Supply the driving side (+1 left, −1 right), inbound width and dash dimensions. Intersect the offset outer edge with the incoming lane band to centre complete marks on the arc. Test board positions progressively farther around and inside the island. The project supplies the blocked surfaces and reserves space against other posts. Validate the rounded sign position, full board extent, upstream facing and final paint coverage. Missing placements go to review. Invalid exported geometry fails import.

### Traffic calming

[Orion R54–R56](tools/orion_calming.py) take a metric road graph and one mapped narrowing at a time. Use +1 for priority along the source way, −1 against it and zero for unknown. Reversing the source way also reverses the sign. Unknown priority goes to review without invented controls. Require one wider aligned arm at each end, no interior branches and an 8–35 m simple centreline. Ease the half-width with the cubic 3t² − 2t³. Retain the centreline and surveyed elevations.

Supply transverse walking links, context and exclusions independently of the road profile. A transverse link sets the crossing station. Otherwise supported context selects the midpoint. Outside broad land-use polygons, the profile can supply a search distance from each kerb. Cast two rays across the midpoint and look for a walking route on one side and a building on the other. A closer obstruction or carriageway blocks the evidence. Every opening needs continuous clear paving on each side. Check the reserved posts against the opening, validate approach roles and inspect the final flush surface and paint. Blocked travel, obstructing posts and unusable generated openings fail import. Missing controls or uncertain layout produce geolocated review findings.

### Pedestrian crossings

[orion_crossings](tools/orion_crossings.py) resolves stand-alone signal controls on a local metre grid. Supply centreline, width and exclusion flag for each road, explicit crossing positions, signal direction signs, pedestrian lines, competing controls and fixed obstacles. A shared signal vertex can represent both approaches. Two compatible stop positions 4–18 m apart on the same uninterrupted line can also define one site. Ambiguous partners stay separate.

Process explicit sites first. For inference, exclude competing controls and junctions within 10 m. Require two opposed through approaches and pedestrian links approaching both kerbs transversely within 2 m along the road. A parallel footway or an unexplained signal alone is insufficient. Only merge source controls after a complete layout fits.

The project supplies crossing dimensions and stud spacing. Check carriageway continuity, both landings, fixed obstacles, crop limits, earlier crossings and final control counts. Successful inferences and unresolved sites have coordinate records in the geometry audit. Use the returned landing and corridor polygons before populating vegetation or roadside objects.

### Pedestrian underpasses

[The subway fitter](tools/orion_subways.py) accepts a straight covered centreline, outward approach lines, a project profile, surface exclusions and the final metre terrain. It finds the minimum road elevation over the roof using the vertices of the clipped terrain triangles. After reserving the slab and clear height it fits level landings, ramp planes and discrete treads. Detached, obstructed and overlapping approaches reject the layout before any terrain is replaced.

[Underpass](include/orion/Underpass.h) indexes walking triangles by metre cell. Only open approaches replace terrain. The covered section keeps the original upper support for traffic and provides a lower support for walkers entering from the landings. The same triangle records supply the renderer and collision queries. Synthetic tests in `PedestrianSubways` check surface conservation, roof clearance and rejection cases.

The fitter tries the nominal 2.5 m portal setbacks first. It searches each end independently in 0.125 m increments between 1.25 and 4.5 m, keeping at least 4 m of passage covered. It rejects intersections with protected surface geometry and overlapping approaches. Each half of the roof is sampled separately, so the lower of the two ceiling limits controls the common floor. The closest feasible pair meeting the project’s ramp screen wins. If no pair meets it, retain the closest feasible layout for review. Never raise the road or change the survey grid to make a ramp pass.

On short flights the fitter can use up to 0.75 m of the nominal 2 m stair setback, keeping a clear landing centre and the minimum tread run. A shifted ramp stops short of a transverse connecting branch. Where an independent upper path crosses an opening, the fitter carries it around the rail above the lintel, tying back into the original path within three path widths of the conflict on each side. Shared nodes bound the adjustment. Ambiguous connections and blocked continuations go to review. These search limits are reconstruction choices.

The final access surface interpolates to every terrain edge and diagonal crossing at the path join. A stair flight reserves up to a metre for the transition while preserving its minimum tread depth. The fitter clips adjoining path paint (P) to the original terrain triangles and removes duplicate raster fragments along the old alignment.

Upper guards (B) follow both portal tops and exposed retaining edges above the project drop threshold. Handrails (H) follow both sides of each flight with a 60 mm inset to keep them visible against the walls. Both records encode the two base points and the top of the first post. The project supplies heights and renders the rails with collision spans at the appropriate level. Tests check the continuity of both portal guards, clear access corridors and flush joins on sloping ground.

At a ramp head, inspect both continuations of the access way and separate paths sharing its upper node. Where a path runs into a handrail, end that rail and its retaining wall together. Fit the side of the ramp to the original terrain triangles across the opening while retaining the centreline grade. The fitter first reserves the path half-width plus 80 mm and can reduce that clearance to 0.60, 0.45 or 0.36 m to avoid an exposed bank. These are simulation allowances for posts and walker collision. No opening can consume more than half the ramp or reach the project's drop threshold. Stair handrails and paths without a shared node are excluded.

### Parcel boundaries

[orion_boundaries](tools/orion_boundaries.py) uses local metre coordinates, with columns east and rows south. Pass polygons and a crop to `network`. It clips original rings, retains holes, splits intersections and merges shared linework on a millimetre grid. The result contains candidate edges. A parcel alone never creates an obstacle.

- Pass explicit physical alignments to `panels` in priority order. A 0.25 m buffer around supplied obstacles cuts openings before subdivision into panels up to 2 m long. The audit reports removed lengths and conflicting alignments. Projects supply the material type, height and exclusions.
- Pass the metre ground and surface grids and a vector vegetation callback to `evidence`. It requires five consecutive metre stations with independent greenness, away from explicit features. For hedge candidates the surface must rise 0.8–3 m above ground and exceed both flanks at 2.5 m by over 0.55 m. For tree candidates require 4–30 m with both flanks at 4 m below 65% of the centre height. These heuristic cutoffs favour narrow ridges over continuous woodland or roofs.
- Combine mapped `row_sites` and canopy candidates through [supported_crowns](tools/orion_vegetation.py), sharing crown support and 7 m spacing with other trees. Pass retained trunk centres, the metre exclusion mask and half-metre land eligibility to `plantings`. It separates hedge samples from trunks and drops isolated singles and pairs after clipping. Audit metrics count retained and rejected candidates. Invalid parcel outlines and conflicting mapped materials carry review coordinates.

### Contextual dividers and entrances

[orion_plots](tools/orion_plots.py) consumes local polygons, land-use zones paired with project profiles and actual building footprints. Supply original plots before cropping. R51 requires at least 75% coverage by one profile and its specified size range. Built profiles require at least 20 m² of footprint overlap per plot. Only touching plots with the same profile contribute shared runs of at least 3 m. Different or ambiguous uses leave gaps.

R52 orients entrances across the nearest route, falling back to an adjacent surveyed alignment or parcel edge within 1.5 m. Fit each jamb independently in 0.25 m increments, try a folded leaf at either end and fall back to posts if needed. If both jambs are blocked, check whether two building faces already frame a leafless opening within 10 cm of the expected jambs. Otherwise retry along the same route at 25 cm intervals up to 1 m, checking orientation and clearance again. When a gate falls inside a wider crossing road at the end of its access route, search away from the junction by at most one access width. Preserve a clear opening and report the location if neither arrangement fits. A folded leaf points along the left-hand normal in Cartesian coordinates, with length 45% of the span capped at 1.55 m. Blend panel ends toward neighbouring measured heights within 1.6 m, limiting the change to 0.45 m over 1.5 m.

R53 indexes large obstacle polygons in overlapping 80 m squares. Check runs in half-metre pieces, discard short fragments, subdivide and recheck at export precision. Audit duplicate or crossing dividers and open closed inferred loops. The report includes clipped length, panel counts, entrance counts and coordinates for unresolved entrances. Only supplementary geometry is disposable. The inference cannot establish legal access or detect unmapped gates.

## Geometry validation

Wrap an import in `with GeometryAudit(path) as audit` from [orion_validation](tools/orion_validation.py). Pass a JSON path. The context writes a sibling CSV containing errors and review items in descending measurement order within each issue. Exceptions propagate after the report records the failure. Stage project outputs until all checks pass. Each geometry requirement has its own GoogleTest suite and matching [Python test class](tests/test_geometry.py). Run all of them with the geographic dependencies available using `ctest --preset headless -R "^Geometry"`, or select a single suite such as `^GeometryUnderpasses[.]`.

1. Use `outline` before clipping source polygons. GEOS repairs invalid topology and the audit rejects collapsed shapes. After fitting, pass (source label, Building, derived strip flag) triples to `reconcile_buildings`. Use the returned pairs for both mesh export and collision. The fitter retains pitched and compound roofs, then favours mapped footprints over buffered strips and higher flat caps over lower ones. It trims only a single flat section with overlapping wall heights. For ordinary buildings the intersection must cover at most 5% of the smaller outline and vanish under a 30 cm inward buffer. Passage conflicts and cuts leaving under 10% of the original area need review. Disconnected remnants retain the original roof profile. The aggregate discard limit for fragments is 0.01 m² per cut footprint. Pass the resulting labelled lower solids to `buildings` for an independent spatially indexed overlap check. Shared edges and overlaps up to 0.25 m² are ignored by default. Call `routes` on the half-metre obstruction mask after resolving clearance. Remaining blocked route samples stop the import.
2. Filter inferred trunks through `trees` with a boolean metre exclusion mask. The audit remembers accepted positions across batches. A height above 34 m prompts review by default. To corroborate a tall crown, supply an independent vegetation callback `evidence_at(x, z)` returning a boolean per pair of metre indices. Within a 7 × 7 window, require at least 20 unblocked cells reaching 80% of its height and ground relief below 10 m. The central 3 × 3 surface must vary by at least 0.5 m and its median must lie within 3 m of the summit. If that test is inconclusive, search an 11 × 11 window for a connected crown on the same side of a bank. Start at the candidate and follow only four-way neighbours on unblocked ground within 3 m of its base, within 6 m of its top and reaching 80% of its height. Require 20 connected cells, a 2 × 2 group containing the summit within 3 m of its elevation, and at least 1 m between the 10th and 90th percentiles of the connected surface. Independent vegetation evidence is required in either case. Both confirmed and uncertain tall crowns retain their measured heights.
3. For mapped spans call `audit.deck(line, width, ground, surface, source)` and export its local metre points and heights. [Bridge fitting](tools/orion_bridges.py) samples roughly every two metres, filters short outliers and retains steps confirmed by both surveys. On steep spans up to 3 m wide, look for an in-width lower walking surface within 20 cm of a line between surveyed landings up to 18 m apart or a stable continuation at a raised end. Require returns at every fitted station, at least two drops over 55 cm, no drop over 1.6 m and adjusted grades at most 15%. Check the longitudinal grade after rounding to millimetres. For roads crossing the deck centreline, merge deck footprints separated by up to 8 m along the lower road. If a lower way ends before the approach samples, follow one equal-width continuation with direction cosine above 0.96. Stop at branches. If the inner 80% of the surveyed road agrees with the extended fit within 25 cm, retain ordinary grading. Use median ground heights from three metre-spaced samples centred 4 m outside each end. Interpolate the longitudinal rise, apply the supplied camber and reserve the lower carriageway plus 1.5 m of triangle support from upper approach blending. Fade over 2 m at either end. Keep protected samples fixed. Request review for insufficient approach length, runs over 50 m including the margins, less than 2 m of separation, anchor grades over 25% or a local height range above 0.6 m. These are confidence checks for reconstruction, not clearance guarantees. Pass the resulting list as `decks` and the matching surface grid as `surface` to `grade`. Supply all ground roads and protect water and buildings. Orion excludes deck-only cells within flat-ended footprints and retains independently mapped roads beneath them. Road endpoints within 1 cm identify connected approaches. The fitter looks up to 16 m outwards for continuous surface returns reaching bare earth within 20 cm. It blends supported joins across the road and checks the stored centreline step against 30 cm. Unresolved grades and steps appear separately in the report.

   For road crossings with flat asphalt ends, set `Deck.road_lift` to the approach mesh offset in metres. After grading, Orion checks each connected end across its full width and up to three adjoining segments, stopping at half the span. It samples every intersection with the metre grid and its diagonals. At the seam it fits the road surface to deck height. Beneath the deck it only limits the maximum terrain height. A weighted projection distributes corrections over the nine samples contributing to each triangle pair and skips protected samples. The target clearance is 12 mm inside the span. Errors above 25 cm need review. For smaller corrections the stored centimetre grid must improve the worst error, clear the deck by at least 5 mm, meet the approach within 20 mm and avoid creating or worsening steep road edges. These are simulation tolerances. `bridge.abutment` reports the larger of the absolute road step and the shortfall against target clearance.

   For walking decks, call `connect_paths` before exporting the deck or painting paths. Supply the original span and a sequence of (path, clear width) pairs excluding stairs. For a drop over 30 cm, require a unique shared endpoint, width agreement within 25 cm and lateral divergence under 15 cm along the first straight leg. Sample every metre for up to 26 m. Require two consecutive cross sections where the terrain at both edges and the centre agrees with the median surface return within 12 cm and varies by at most 12 cm. The straight extension must follow the measured surface within 15 cm at every station and stay within 12% grade. These are reconstruction tolerances. They do not establish accessibility. Uncertain connected approaches receive a `bridge.path_join` review. Before export, intersect the full width of each new segment with the triangulated terrain. The difference between these planes reaches its minimum at a clipped vertex. Raise both stations of each affected segment by the smallest whole millimetre correction that gives at least 6 mm of clearance. Adjacent segments share the larger correction. Reject an extension if this would move the original span or require over 30 mm of lift. These offsets prevent rendering overlap and leave the survey grid intact. Apply each returned cut only to the matching ground path, use the returned transverse edge to carry the path material under the landing and run `check_joins` on the extended ends after grading.
4. Call `grade` once in place of direct grading. It measures the steepest of four metre edges per selected cell before and after correction, using the rounded centimetre terrain and corner averages. The default threshold is 0.30 m per metre. Each 10 m square can have one repaired group and one review group. Measurements refer to the worst original or remaining cell respectively. For review groups, `touching_protected` counts cells sharing any of their nine terrain samples with the protection mask. This is a review hint, not a diagnosis. With profiles, check the finished terrain triangles along clipped lines at least 6 m long. Sample at roughly 3 m intervals. Measure centreline grade over two intervals, vertical curvature by second differences divided by squared spacing, and crossfall from the centre to 80% of each half-width. Samples outside the carriageway mask are excluded. For isolated excesses, project corrections through the triangle interpolation weights, spreading changes to adjacent free cells and limiting each sample to 20 cm. Pin endpoints and the nine samples supporting each road cell shared with a protected footprint. Preserve survey-backed climbs. Recheck every overlapping stretch and the affected metre edges at stored precision. Roll back changes causing new violations, exceeding the previous peak, or adding over five percentage points to an edge beyond its surveyed slope. An existing grade excess may move toward its surveyed value. For unresolved curvature and crossfall, fit the neighbouring profiles and metre edges together. A one-sided bank can be corrected where consistent crossfalls on opposite sides would indicate a genuinely tilted road. If the joint fit leaves residuals, retry bends and then shoulders separately with an extra ring of free road samples. All fits share the original 20 cm and metre-edge limits. Measure incidental grade changes across the joint and wider fits from the same baseline. Reject incidental grade shifts above one percentage point on steep sections or 2.5 points elsewhere. Check every excessive grade against the original terrain. Both surfaces must sustain at least 65% of the limit in the same direction for three consecutive measurements including the excess. Confirm a direct match within 2.5 percentage points where the survey reaches the limit within half a point. For noisy returns, require the mean surveyed and fitted grades to agree within 1.5 points and each pair within five points. The three-station survey mean must reach the limit, or the full five-station window must sustain the same direction and reach it within half a point on average. A separate check covers runs of at least three consecutive excessive grades where both surfaces reach the limit throughout in the same direction. Require each fitted grade to agree within a third of its surveyed magnitude. Integrate their difference between station centres by the trapezoidal rule and limit the range of accumulated drift to 40 cm, twice the sample budget. Keep blocked stations under review. Record the worst magnitude before and after refinement per measure per clipped stretch. The nearest reference line is a locator and may differ from the contributing way at junctions.
5. To reconcile street edges, supply `building_mask` as a separate boolean grid and `walls` as a sequence of (source, lower footprint, foundation elevation, lowest eaves or soffit elevation) in metres. Keep water and other absolute exclusions in `blocked`. Both masks are fixed during the first fit. For residual slopes within a mapped half-width and outside lower footprints, Orion can move shared samples towards the measured centreline profile by at most 2.5 m. It skips bridge approaches, deep interior samples and targets below the foundation plus 20 cm or at or above the wall top. Upward movement stops 50 cm below the top. The first pass targets 8% or the review limit if lower, with movement bounded by the current and fitted heights so that steeper profiles can remain. The second prioritises the review limit across neighbouring cells. The solver checks adjacent edges at stored precision and rolls back any corrections that create or worsen steep cells. The report counts resolved cells in `wall_cells_resolved`.
6. Call `foundations` on lower walls after grading. It samples boundaries at intervals of at most 0.5 m against the terrain diagonal. The default review tolerance is 0.10 m. Intentional openings and overlapping structures need project interpretation.

## Verification map

| Requirements | Where to look |
|---|---|
| R35 | [Finite deck support for walkers and tyres](include/orion/Navigation.h) and [approach and joint tests](tests/CoreTests.cpp) |
| R34 | [GeometryValidation](tests/test_geometry.py) — Check report contents after route rejection and successful recovery. |
| R36 | [GeometrySections](tests/test_geometry.py) — Check mapped widths, shared approaches, side-road caps and asphalt extents at crossings. |
| R37 | [GeometryProfiles](tests/test_geometry.py) — Check protected hills, bounded corrections, neighbouring edges and steady climbs. |
| R38 | [GeometryGrades](tests/test_geometry.py) — Check climbs, descents, bank support, perimeter rounding and protected cells. |
| R39 | [GeometryWalls](tests/test_geometry.py) — Vary road width, wall height and exclusions beside a sloping road. |
| R40 | [GeometryDecks](tests/test_geometry.py) — Check rail returns, steps, uncertain joins, malformed spans and sustained deck inclines. |
| R41 | [GeometryUnderpasses](tests/test_geometry.py) — Check skew spans, split ways, branches, lower road isolation, insufficient separation and survey edges. |
| R42 | [GeometryBuildings](tests/test_geometry.py) — Check polygon repair, cap coverage, passage protection, overlaps and foundation gaps. |
| R51 | [BoundaryContext](tests/test_geometry.py) — Verify matching plot support and rejection of unsupported edges. |
| R52 | [BoundaryAccess](tests/test_geometry.py) — Check opening direction, fallback posts and end heights. |
| R54 | [TrafficCalming](tests/test_geometry.py) — Taper, direction reversal and ambiguous arms. |
| R55 | [InformalCrossing](tests/test_geometry.py) — Walking evidence and exclusion checks. |
| R56 | [CalmingValidation](tests/test_geometry.py) — Control roles, clear travel, posts and final finishes. |
| R57 | [RoundaboutEntries](tests/test_geometry.py) — Connected arms, travel direction, lane side and curved entry markings. |
| R58 | [RoundaboutBoards](tests/test_geometry.py) — Placement fallback, clearance, facing and paint validation. |
| R59 | [JunctionPriority](tests/test_geometry.py) — Topology, split ways, travel and ambiguous priority. |
| R60 | [JunctionYield](tests/test_geometry.py) — Incoming widths, short approaches, sign and paint validation. |
| R53 | [BoundaryValidation](tests/test_geometry.py) — Exercise clearance, invalid profiles, duplicate removal and recovery. |
| R49 | [CrossingInference](tests/test_geometry.py) — Opposed signals, split alignments, conflicting purposes and walking evidence. |
| R50 | [CrossingLayout](tests/test_geometry.py) — Transverse studs, flush approaches, obstacle rejection and missing controls. |
| R46 | [ParcelNetwork](tests/test_geometry.py) — Shared edges, crop limits, holes and invalid rings. |
| R47 | [BoundaryEvidence](tests/test_geometry.py) — Ridge support, mapped priority, canopy spacing and bare terrain. |
| R48 | [BoundaryClearance](tests/test_geometry.py) — Obstructions, duplicate and conflicting panels, gaps and fragments. |
| R45 | [RoadControls](tests/test_geometry.py) — Check setbacks, approach orientation, turn classification and stripe bounds. |
| R44 | [RoadsideLayout](tests/test_geometry.py) — Check paint dimensions, direction, post spacing, exclusions and rail gaps. |
| R43 | [GeometryTrees](tests/test_geometry.py) — Check independent canopy evidence, blocked, repeated, unsupported and unusually tall crowns. |
| R33 | [Offline feature preparation](#offline-feature-preparation) and [synthetic feature tests](tests/test_features.py) |
| R32 | [Offline terrain preparation](tools/orion_geography.py) and [synthetic survey tests](tests/test_terrain.py) |
| R30–R31 | [Contact impulses and mechanical wear](src/core/Vehicle.cpp), [fixed obstacle normals](src/core/Navigation.cpp) and [vehicle tests](tests/CoreTests.cpp) |
| R29 | [Four-wheel suspension and combined tyre forces](src/core/Vehicle.cpp) and [contact tests](tests/CoreTests.cpp) |
| R28 | [Bicycle steering and vehicle speed](include/orion/Navigation.h) with [fixed-tick tests](tests/CoreTests.cpp) |
| R20–R27 | [Flight, payloads, bipeds, cameras, clearance, walker dynamics and jumping](tests/CoreTests.cpp) and [door and lift components](tests/ComponentTests.cpp) |
| R01–R04 and R11 | [Graph, history, registration, fixed steps and systems](tests/CoreTests.cpp) |
| R05–R07 | [Mesh input, persistence and extraction](tests/DataTests.cpp) |
| R08 and linked module coverage for R03 | [Real OpenGL readback and project behaviours](tests/GraphicsTests.cpp) |
| R09–R10 and R16 | [Editor interaction, independent player processes and launcher arguments](tests/HostTests.cpp) |
| R12–R16 | [Protocol, edits, preview, save scope and launcher](tests/ControlTests.cpp) and [end-to-end stdio](tests/Mcp.cmake) |
| R18 | [Desktop mouse capture](src/desktop/Desktop.cpp) and [focus, camera and motion tests](tests/GraphicsTests.cpp) |
| R19 | [Top-level build checks](cmake/SourceChecks.cmake), [Doxygen and type deduction rules](cmake/CheckSource.py) and [disposable build fixtures](tests/SourceChecks.cmake) |

[Trace.cmake](cmake/Trace.cmake) checks the links between Orion requirements, allocations, verification objectives and active Orion test suites. It also checks the units and limits assumed by the tests. The [verification record](docs/Verification.md) documents tested configurations, results and limits of the evidence.

Demonstrations own their content and regression tests. The [Courageous demonstration](projects/Courageous/README.md) exercises the public extension interfaces. Its [walkthrough tests](projects/Courageous/CourageousTests.cpp) run in a separate executable under the CTest label `demo`. Orion traceability runs independently of that executable.
