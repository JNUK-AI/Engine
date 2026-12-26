<p align="center">
  <img src="docs/images/Orion.webp" width="360" alt="Illustration of a battleship underway in a blue and silver frame">
</p>

# Orion

Orion is an LLM-first C++23 graphics and simulation engine for Linux. Build and refine worlds through the local MCP tool server, C++ extensions and offline data pipelines. Open the resulting `.world` file in the standalone player. Both hosts share the same 60 Hz simulation, OpenGL renderer and compiled project behaviours. Manual editing in the graphical interface is optional and not a priority.

[Motivation](#motivation) · [Capabilities](#what-orion-can-currently-do) · [Quick start](#quick-start) · [MCP](docs/ModelControl.md) · [HMS Courageous](#explore-hms-courageous) · [C++ extensions](docs/Extensions.md) · [Geography](docs/Geography.md) · [Water networks](docs/Water.md)

[![Orion editor showing HMS Courageous with sailors and a Swordfish aircraft](docs/images/editor.png)](projects/Courageous/README.md)

## Motivation

Orion aims to become a sovereign graphics and simulation engine for [VictoriOS](https://github.com/JNUK-AI/VictoriOS). It removes dependence on proprietary engines, opaque runtimes and closed asset formats.

The engine grounds physics, objects, geometry, domain rules and infrastructure models in publicly available datasets, records, specifications, documentation and standards. Orion keeps direct survey observations, derivations, inferred structures and assumptions distinct from simulated readings.

Reusable code lives in Orion. Project-specific assets, regional profiles, permissions and authored rules stay outside the core in projects or extensions. Orion prioritises structured MCP tooling, C++ composition and reproducible data pipelines over manual point-and-click authoring. That keeps the engine straightforward for an LLM to inspect, modify, verify and run.

## What Orion can currently do

| Area | Current capabilities |
| --- | --- |
| LLM authoring and MCP automation | Stdio MCP server (`--mcp` and `--mcp-headless`) exposing `orion_inspect`, `orion_edit`, `orion_history`, `orion_view`, `orion_preview`, `orion_capture` and `orion_save`. Includes schema discovery, atomic revision-checked edit batches, dry runs, preview stepping, 640 × 360 PNG capture and the `orion-codex` launcher. See [Model control](docs/ModelControl.md). |
| Simulation, persistence and playback | Standalone player, headless or windowed MCP host, 60 Hz fixed-tick simulation, stable entity IDs, 64-step undo and redo, atomic `.world` saves, linked OBJ meshes and a disposable Play copy. The desktop graphical interface remains optional for viewing or quick inspection. See [World.h](include/orion/World.h) and [Editor guide](docs/Editor.md). |
| Rendering and audio | OpenGL 3.3+ renderer with frame extraction, metallic and roughness materials, procedural detail maps and vector lettering. Supports directional shadows, point-light cubemaps, downlights, ambient occlusion, retroreflection, reflections, translucent layers, sky, weather, rain, identity picking and world or entity audio. See [Renderer.h](include/orion/Renderer.h) and [Materials.h](include/orion/Materials.h). |
| Navigation, pathfinding and vision | Dijkstra shortest-path lane routing (`LaneNetwork::route`, `destinations`, `sharedRoutes`, `manoeuvres`), give-way checks, shared single-lane admission (`SharedTraffic`), stop-line and speed-sign pacing, and minimum-cost corridor routing (`CorridorNetwork`) with grade and barrier limits. Includes vision-based perception (`DriverVision`, `DriverAttention`, `VisualTrack`, `SignalMemory`) feeding pure pursuit steering (`FourWheelCar::pursue`). See [Vehicle.h](include/orion/Vehicle.h), [Routing.h](include/orion/Routing.h), [Navigation.h](include/orion/Navigation.h) and [Underpass.h](include/orion/Underpass.h). |
| Walkable worlds, characters and vehicles | Swept walking collision, stairs, sliding and hinged doors, multi-landing lifts, articulated biped stride and headroom-aware camera booms. Includes four-wheel suspension and impact models, kinematic steering, and spline or flight routes. See [Navigation.h](include/orion/Navigation.h), [Character.h](include/orion/Character.h) and [Vehicle.h](include/orion/Vehicle.h). |
| Offline geography and environment | Python pipelines for elevation mosaics, NW–SE terrain paging, road grading and crossfall repair, bridge decks and pedestrian underpasses. Fits priority junctions, roundabouts, traffic calming, crossings, parcel boundaries, buildings, roofs, vegetation, civic facilities and electricity infrastructure with geometry audits. See [Geography](docs/Geography.md) and [Environment](docs/Environment.md). |
| Evidence-tracked utility and water networks | Generation records, demand census and daily pulses, potable supply and balancing, gravity and pumped foul collection, storm drainage, treatment works and regional transfers. Supports single-tick inspection, 1 Hz continuous publication with up to eight workers, and regional commissioning checks. See [Water networks](docs/Water.md) and [Continuity.h](include/orion/Continuity.h). |
| Verification and engineering gates | 327 `SysML` requirements traced to GoogleTest suites and individual Z3 proofs, plus `TLA+` and `ESBMC` history checks. Enforces `ASD-STE100`, WebKit formatting, module directed acyclic graph (DAG) isolation, Clean Code, `MISRA` C++:2023 rules, Doxygen `AST` coverage, `gcov` coverage, `libFuzzer`, `ASan`/`UBSan` and an 11-category testing matrix via the pinned Vanguard revision. See [Verification](docs/Verification.md) and [TCB](verification/TCB.md). |

## Quick start

Install the [dependencies](#dependencies) and initialise the `tools/vanguard` submodule (`git submodule update --init --recursive`). Run the commands below from the Orion repository root.

```sh
cmake --preset release
cmake --build --preset release --target editor player orion-codex
./build/release/orion-codex Workshop.world
```

The launcher starts an LLM session connected to Orion's local MCP server with a session-only configuration. Any other MCP client can run `./build/release/editor --mcp-headless Workshop.world` (with `SDL_VIDEODRIVER=offscreen`) or `--mcp` directly.

1. Prompt the LLM to inspect the world, create or edit entities, and step the 60 Hz preview.
2. Ask the LLM to capture a PNG of the 3D view and inspect the result.
3. Ask the LLM to save the authored state to `Workshop.world`.
4. Run `./build/release/player Workshop.world`. Press **Space** to pause and **Esc** to exit.

See [Model control](docs/ModelControl.md) for the MCP protocol, client setup and tool schemas. For optional desktop inspection, see the [editor guide](docs/Editor.md).

## Explore HMS Courageous

The [carrier walkthrough](projects/Courageous/README.md) combines walkable decks, working aircraft lifts, animated crew and a Fairey Swordfish practice flight. Its C++ extension has a separate build preset.

```sh
cmake --preset courageous
cmake --build --preset courageous --target player
./build/courageous/player projects/Courageous/Courageous.world
```

Start on the flight deck, ride a lift to the hangars or press **Shift+4** to follow the aircraft through takeoff and landing. The [ship guide](projects/Courageous/Reference.md) covers routes and controls.

## Build a project

| Task | Where to start |
| --- | --- |
| Drive Orion from an LLM | Connect a client to the [local Model Context Protocol server](docs/ModelControl.md) to inspect the scene, edit entities, step a preview, capture an image or save. |
| Add behaviour to both hosts | [Register a module](docs/Extensions.md#add-a-module-to-the-standard-hosts). The [Pulse example](examples/Pulse.cpp) adds an animated scale component with editable parameters. |
| Construct objects and interiors | [Compose a mesh](docs/Extensions.md#compose-a-mesh), add [material detail](docs/Extensions.md#material-detail) and define [walkable structures](docs/Extensions.md#compose-a-walkable-structure) with stairs, doors and lifts. |
| Animate people, vehicles and navigation | [Build a walking character](docs/Extensions.md#compose-a-walking-character), [animate a flight path](docs/Extensions.md#animate-a-route-and-a-release), or add [pure pursuit steering, vision-based driving and Dijkstra lane pathfinding](include/orion/Vehicle.h) and [corridor routing](include/orion/Routing.h). |
| Light and render a scene | The [renderer](include/orion/Renderer.h) supports dynamic shadows, reflections, baked interior lighting and [translucent meshes](docs/Extensions.md#translucent-meshes). |
| Add sound | Supply [ambient audio](docs/Extensions.md#tick-order-and-lifetime) for the whole world or attach loops to individual entities. |
| Embed Orion | Link [`Orion::Core` and `Orion::Graphics`](docs/Extensions.md#embed-the-libraries) from CMake and supply your own host loop. |

A world stores entities, component settings and asset references. A project extension registers meshes, behaviours and systems in C++. Build the editor and player with the same extension so both recognise the keys in the file. See [tick order and object lifetime](docs/Extensions.md#tick-order-and-lifetime) before sharing state between sessions.

## Optional offline geography tools

The [geography guide](docs/Geography.md) covers elevation mosaics, road grading, junction markings, building frontages, roofs and vegetation. [Environment tools](docs/Environment.md) fit facilities and electricity infrastructure to surveyed ground.

Geometry reports separate automatic repairs from unresolved features that need review. The Python geospatial packages are only needed for offline processing and its tests.

## Physical quantities and Play

Use [Quantity.h](include/orion/Quantity.h) for scalar calculations. The exponent order is metre, kilogram, second, ampere, kelvin, mole and candela.
For example, divide a `Length` by a `Duration` twice to get an `Acceleration`.
Convert a Celsius reading with `quantityTemperatureOffsets`. A change of one degree Celsius is `TemperatureDifference{1}`.

Use [Registry](include/orion/Simulation.h) to select local conditions before Play. Both hosts copy these values at the start of each session.

```cpp
orion::Registry registry;
registry.selectEnvironment({
    { "gravity", 9.81, "m/s^2" },
    { "temperature", 288.15, "K" },
    { "pressure", 101325, "Pa" },
    { "humidity", 0.5, "1" }
});
```

These are the Earth defaults. Each selection starts from them. Gravity is a non-negative magnitude along negative Y.
Use finite, non-negative readings. Humidity is a fraction from zero to one.

Unknown fields, duplicate fields, fixed constants and incorrect units raise `std::invalid_argument`. The previous selection stays valid.

Inspect `Simulation::physics()` or `Step::physics`. Pause preserves the snapshot. Stop releases it.
The registry keeps its selection for future sessions. Use `selectEnvironment({})` to restore Earth defaults.
No selection changes the saved project or the existing motion rules.

The [catalogue](src/orion/PhysicalConstants.cpp) uses the [seven SI definitions](https://www.bipm.org/en/measurement-units/si-defining-constants)
and the [2022 gravitational constant and standard uncertainty](https://physics.nist.gov/cuu/Constants/Table/allascii.txt).
The exact definitions use the ninth edition of the SI Brochure. Binary storage can round their values.

Use `step.clock.physicalClockSubtick(0.25)` for an event one quarter of the way into this tick.
The result keeps the integer tick and fraction separate. Position one gives the next boundary.
Each solver can advance its own copy. The simulation advances the shared boundary once per completed tick at 60 Hz.

## Optional utility networks

Start with a [two-node water network](docs/Water.md#register-a-network) or [generate a candidate](docs/Water.md#evidence-and-network-generation) from project data. Orion tracks source observations and inferred routes separately from simulated readings. Projects supply the data, permissions and operating assumptions.

An [integrated session](docs/Water.md#continuous-publication) connects potable supply, delayed foul returns, storm drainage, pumping, regional transfers and treatment. Use individual ticks for inspection or publish at 1 Hz with up to eight workers. Each second preserves all 60 internal steps.

The host controls when to publish. When a calculation fails, the previous snapshot stays available. [Commissioning checks](docs/Water.md#regional-commissioning) assess coverage and performance separately.

## Dependencies

For a standalone build, initialise the **Vanguard** submodule with `git submodule update --init --recursive` or pass `-DVANGUARD_DIR=/path/to/Vanguard` when configuring. [Embedded library builds](docs/Extensions.md#embed-the-libraries) skip the top-level verification gates.

- **Tools** — C++23 compiler, CMake 3.25+, Ninja, Python 3.11+ and Doxygen. The release preset uses `/usr/bin/g++`.
- **Development libraries** — OpenGL 3.3+, SDL2, yaml-cpp, OpenSSL Crypto, zlib and GoogleTest. To skip GoogleTest, add `-DBUILD_TESTING=OFF` to the configure command.

The first configure downloads and verifies pinned versions of GLM, Dear ImGui, ImGuizmo and nlohmann/json.

## Testing and verification

[Contributing](CONTRIBUTING.md) covers development builds, Mesa software rendering, sanitisers and the pinned formal tools. After [setting up the verification tools](CONTRIBUTING.md#formal-verification), run the development checks from the repository root.

```sh
cmake --preset dev
cmake --build --preset dev
ctest --preset headless
cmake --build --preset dev --target verify_all
```

Vanguard checks formatting, module DAG isolation, `ASD-STE100`, Clean Code, `MISRA` C++:2023 rules, Doxygen `AST` coverage, `gcov` coverage, `libFuzzer`, `ASan`/`UBSan` and the 11-category testing matrix. The [`SysML` model](model/Orion.sysml) links 327 active requirements to GoogleTest suites and individual Z3 obligations. `R02` also checks edit history transitions. See the [verification record](docs/Verification.md) and [proof assumptions](verification/TCB.md) for what those checks establish.

[Architecture](ARCHITECTURE.md) · [Design decisions](docs/Design.md) · [Contributing](CONTRIBUTING.md) · [MIT licence](LICENSE)

## Why Orion?

Orion takes its name from [HMS *Orion*](https://www.rmg.co.uk/collections/objects/rmgc-object-12836), the Royal Navy battleship launched in 1910. Look up at Orion’s Belt and you see three stars as part of a human figure. That act of perception inspired the name. Orion gives shape to data as a virtual world people can see, hear, move through and change.
