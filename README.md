<p align="center">
  <img src="docs/images/Orion.webp" width="360" alt="Illustration of a battleship underway in a blue and silver frame">
</p>

# Orion

Orion is a C++23 engine for building and exploring 3D worlds on Linux. Edit a scene, try it in Play, then open the same `.world` file in the standalone player. Both hosts use the same 60 Hz simulation, OpenGL renderer and compiled project behaviours.

[Quick start](#quick-start) · [HMS Courageous](#explore-hms-courageous) · [C++ extensions](docs/Extensions.md) · [Geography](docs/Geography.md) · [Water networks](docs/Water.md) · [MCP](docs/ModelControl.md)

[![Orion editor showing HMS Courageous with sailors and a Swordfish aircraft](docs/images/editor.png)](projects/Courageous/README.md)

## Quick start

Install the [dependencies](#dependencies) and initialise the `tools/vanguard` submodule (`git submodule update --init --recursive`). Run the commands below from the Orion repository root.

```sh
cmake --preset release
cmake --build --preset release --target editor player
./build/release/editor
```

The default editor opens an empty world. Try it with a spinning cube.

1. Choose **Create → Cube** and press **F** to frame it.
2. Choose **Add component → Spin** and press **F5**. Play runs a copy of the scene. Press **F6** to pause and **Step** to advance one simulation tick.
3. Press **F5** again to return to the original scene. Save it as `Test.world` with **Ctrl+S**.
4. Run `./build/release/player Test.world`. Press **Space** to pause and **Esc** to exit.

See the [editor and player guide](docs/Editor.md) for camera controls, transforms, linked OBJ meshes and preview controls.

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
| Add behaviour to both hosts | [Register a module](docs/Extensions.md#add-a-module-to-the-standard-hosts). The [Pulse example](examples/Pulse.cpp) adds an animated scale component with editable parameters. |
| Construct objects and interiors | [Compose a mesh](docs/Extensions.md#compose-a-mesh), add [material detail](docs/Extensions.md#material-detail) and define [walkable structures](docs/Extensions.md#compose-a-walkable-structure) with stairs, doors and lifts. |
| Animate people and vehicles | [Build a walking character](docs/Extensions.md#compose-a-walking-character), [animate a flight path](docs/Extensions.md#animate-a-route-and-a-release) or use [lane following and shared road controls](include/orion/Vehicle.h). |
| Light and render a scene | The [renderer](include/orion/Renderer.h) supports dynamic shadows, reflections, baked interior lighting and [translucent meshes](docs/Extensions.md#translucent-meshes). |
| Add sound | Supply [ambient audio](docs/Extensions.md#tick-order-and-lifetime) for the whole world or attach loops to individual entities. |
| Automate the editor | Connect a client to the [local Model Context Protocol server](docs/ModelControl.md) to inspect the scene, edit entities, step a preview or capture an image. |
| Embed Orion | Link [`Orion::Core` and `Orion::Graphics`](docs/Extensions.md#embed-the-libraries) from CMake and supply your own host loop. |

A world stores entities, component settings and asset references. A project extension registers meshes, behaviours and systems in C++. Build the editor and player with the same extension so both recognise the keys in the file. See [tick order and object lifetime](docs/Extensions.md#tick-order-and-lifetime) before sharing state between sessions.

## Optional offline geography tools

The [geography guide](docs/Geography.md) covers elevation mosaics, road grading, junction markings, building frontages, roofs and vegetation. [Environment tools](docs/Environment.md) fit facilities and electricity infrastructure to surveyed ground. Geometry reports separate automatic repairs from unresolved features that need review. The Python geospatial packages are only needed for offline processing and its tests.

## Optional utility networks

Start with a [two-node water network](docs/Water.md#register-a-network) or [generate a candidate](docs/Water.md#evidence-and-network-generation) from project data. Orion tracks source observations and inferred routes separately from simulated readings. Projects supply the data, permissions and operating assumptions.

An [integrated session](docs/Water.md#continuous-publication) connects potable supply, delayed foul returns, storm drainage, pumping, regional transfers and treatment. Use individual ticks for inspection or publish at 1 Hz with up to eight workers. Each second preserves all 60 internal steps. The host controls when to publish. When a calculation fails, the previous snapshot stays available. [Commissioning checks](docs/Water.md#regional-commissioning) assess coverage and performance separately.

## Dependencies

For a standalone build, initialise the **Vanguard** submodule with `git submodule update --init --recursive` or pass `-DVANGUARD_DIR=/path/to/Vanguard` when configuring. [Embedded library builds](docs/Extensions.md#embed-the-libraries) skip the top-level verification gates.

- **Tools** — C++23 compiler, CMake 3.25+, Ninja, Python 3.11+ and Doxygen. The release preset uses `/usr/bin/g++`.
- **Development libraries** — OpenGL 3.3+, SDL2, yaml-cpp, OpenSSL Crypto, zlib and GoogleTest. To skip GoogleTest, add `-DBUILD_TESTING=OFF` to the configure command.

The first configure downloads and verifies pinned versions of GLM, Dear ImGui, ImGuizmo and nlohmann/json.

## Testing and verification

[Build and test instructions](CONTRIBUTING.md) cover development builds, Mesa software rendering, sanitisers and the pinned formal tools. After [setting up the verification tools](CONTRIBUTING.md#formal-verification), run the development checks from the repository root.

```sh
cmake --preset dev
cmake --build --preset dev
ctest --preset headless
cmake --build --preset dev --target verify_all
```

The [SysML model](model/Orion.sysml) links 317 active requirements to GoogleTest suites and individual Z3 obligations. `R02` also checks edit history transitions. See the [verification record](docs/Verification.md) and [proof assumptions](verification/TCB.md) for what those checks establish.

[Architecture](ARCHITECTURE.md) · [Design decisions](docs/Design.md) · [Contributing](CONTRIBUTING.md) · [MIT licence](LICENSE)

## Why Orion?

Orion takes its name from [HMS *Orion*](https://www.rmg.co.uk/collections/objects/rmgc-object-12836), the Royal Navy battleship launched in 1910. Look up at Orion’s Belt and you see three stars as part of a human figure. That act of perception inspired the name. Orion gives shape to data as a virtual world people can see, hear, move through and change.
