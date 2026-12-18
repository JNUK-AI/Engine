# Engine

A C++23 3D engine for Linux with a native editor, a standalone player and reusable CMake targets. Start with an empty project. The grid, navigation camera and manipulation handles are editor tools. Nothing is added to a project until you create it.

[![Engine editor paused on the flight deck of HMS Courageous, with a Fairey Swordfish in the viewport and the Officer of the watch camera selected in the Hierarchy and Inspector](docs/images/editor.png)](docs/images/editor.png)

*The [HMS Courageous project](projects/Courageous/README.md) in the editor’s Play mode. Walk the flight deck, fold the Swordfish’s wings and ride the aircraft lift into the upper hangar.*

## Run on this PC

From the Engine directory, run the release build.

```sh
./build/release/editor
```

1. Click **Cube** in **Create**, then press **F** to frame the selection. Drag the arrows or type values in **Inspector**.
2. Choose **Add component → Spin**. Set the rotation speed. **Play** or **F5** starts a disposable copy. Use **F6** to pause, **Step** for one update, then **F5** to return to editing.
3. Press **Ctrl+S**, enter a path such as `Test.world` and save. Open the same project in either executable.

```sh
./build/release/editor Test.world
./build/release/player Test.world
```

The player uses the first enabled camera in ID order. Without a camera, it uses the initial view of the origin. Create a **Camera** to capture the current editor viewpoint. The editor's free camera does not change a saved camera.

The editor and player default to **4× MSAA**. Choose **View → MSAA** in the editor or pass `--msaa 2`, `--msaa 4` or `--msaa 8` before the project path in either host. For example, run `./build/release/player --msaa 8 Test.world`. This setting lasts for the session and is capped by the device's support for colour, depth and picking buffers.

## Walk aboard HMS Courageous

The optional [1939 carrier demonstration](projects/Courageous/README.md) has a walkable flight deck, bridge, two hangars and crew spaces. Use its dedicated player or editor. The walking camera captures the mouse automatically. Move it to look around, use WASD to walk and hold Shift to travel faster. Pause with Space in the player or F6 in the editor to release the pointer.

```sh
cmake --preset courageous
cmake --build --preset courageous --target player editor
./build/courageous/player projects/Courageous/Courageous.world
```

Press **Q** to switch between first person and following a sailor in period uniform. Use the top-row number keys in the player or in the editor’s Play mode.

| Key | Action |
|---|---|
| **1** | Open or close the bow doors |
| **2** | Raise or lower the forward lift |
| **3** | Raise or lower the aft lift |
| **4** | Fold or unfold the wings of the nearest Swordfish on your deck |
| **5** | Load or unload the forward lift |
| **6** | Load or unload the aft lift |

Press **1–4** again to reverse the movement. With the lift stopped at your deck, press **5** or **6** to tow the nearest Swordfish aboard with its wings fully folded. Press the same key at the destination to tow it off.

To [transfer a Swordfish](projects/Courageous/README.md#transfer-a-swordfish) from the flight deck to the upper hangar, press **4 → 5 → 2 → 5 → 4**. Wait for each movement to finish. Ride beside the aircraft and stay clear of the wings and tow path. For the aft lift, use **4 → 6 → 3 → 6 → 4**.

## Control the editor with an LLM

Start a Codex terminal session with an editor attached.

```sh
./build/release/engine-codex Workshop.world
```

Try asking Codex to use the engine tools to inspect the project, edit an object, step the preview and show the rendered image. The editor shares its undo history with the model. Saving requires an explicit tool call and is limited to the launch project. The normal editor runs without model control.

See [LLM control](docs/ModelControl.md) for other MCP clients, hidden mode, exact operations, privacy and session limits.

## Controls

| Action | Control |
|---|---|
| Orbit, pan, zoom | Alt + left drag, middle drag, wheel |
| Fly | Hold right mouse and use WASD with Q/E for down/up. Shift speeds up |
| Select or focus | Click a mesh or hierarchy row. Double-click or press F to focus |
| Move, rotate, scale | W, E, R. Use Local for object axes and Snap for increments |
| Set precise values | Drag inspector numbers or Ctrl+click to type |
| Parent an entity | Choose Parent in Inspector. The local pose stays the same |
| Create a cube, duplicate a branch, delete a branch | Ctrl+1, Ctrl+D, Delete |
| Undo, redo | Ctrl+Z, Ctrl+Y or Ctrl+Shift+Z |
| New, open, save, save as | Ctrl+N, Ctrl+O, Ctrl+S, Ctrl+Shift+S |
| Link an asset | Drop an OBJ or press Ctrl+I. A dropped project opens it |
| Move in Play | Attach Move to an entity, then use WASD and Q/E on world axes |
| Stop | Esc or F5 in the editor. Esc exits the player and Space pauses it |

The panels dock and resize. **View → Reset layout** restores their initial arrangement.

## Build and check

Fedora dependencies on this machine include GCC, Clang, CMake, Ninja, OpenGL headers, SDL2 compatibility headers, yaml-cpp, zlib, GoogleTest, Python 3.9 or later, Doxygen and clang-format.

```sh
cmake --preset dev
cmake --build --preset dev
ctest --preset headless
cmake --build --preset dev --target check-format api
cmake --preset release
cmake --build --preset release
ctest --preset release
```

The full test run includes optional demonstrations. Use `ctest --preset headless -LE demo` for Engine checks alone or `ctest --preset headless -L demo` for demonstration checks. Set `-DENGINE_BUILD_DEMO_TESTS=OFF` at configure time to omit the demonstration test targets. Engine's SysML checks run in either configuration.

Top-level builds run `check-source` automatically. To check the [C++ conventions](AGENTS.md#code-and-ownership) on their own, run `cmake --build --preset dev --target check-source`. The check reads Doxygen XML and reports incomplete documentation and ambiguous `auto` declarations by file and line. It covers first-party projects, examples and tests even when they are disabled. The separate `api` target generates HTML.

The [checker](cmake/CheckSource.py) recognizes direct typed initializers such as `new T()`, `T{}`, `get<T>()` and `std::make_unique<T>()`, as well as lambdas, structured bindings and common iterator expressions such as `items.begin()` and `std::find_if(...)`. It checks syntax, so use an explicit type for a custom iterator factory it cannot recognize. Embedding Engine with `add_subdirectory` adds no Python or Doxygen dependency.

The presets target Fedora's `/usr/bin/g++` and `/usr/bin/clang++`. On a fresh machine the first configure downloads pinned GLM, Dear ImGui, ImGuizmo and nlohmann/json source archives. [Dependency checksums](cmake/Dependencies.cmake) are verified across presets. Cached archives in `build/downloads` allow offline rebuilds. The optional SysML CLI enables two additional model checks. See [verification](docs/Verification.md) for the exact commands.

## Extend

* [Contributing](CONTRIBUTING.md) covers the commit convention and local Git setup.
* [Public headers](include/engine) expose the data model, update loop, file format, frame extraction and renderer. [Generated Doxygen reference](build/api/html/index.html) is local to the build.
* [Extension guide](docs/Extensions.md) covers linking a C++ project into the hosts or embedding the libraries in an application.
* [SysML model](model/Engine.sysml) and [architecture](docs/Design.md) describe ownership, lifecycle, requirements and decisions.
* [Test evidence](docs/Verification.md) distinguishes executable checks from design claims.

## Scope of this first release

The OpenGL renderer supports opaque and translucent triangles, material colour, registered vertex tints and unlit weights, metallic and roughness controls, a directional light and up to eight point lights. Four cascaded shadow maps cover the first 350 metres of view depth for sunlight. Each point light casts its own shadows in all directions. Screen-space ambient occlusion darkens corners and contacts. These effects run automatically in the editor, player and model captures.

[Registered meshes](docs/Extensions.md#material-detail) can supply repeating colour, normal, roughness, metallic and ambient visibility maps. They can also vary opacity across a surface. The OBJ reader uses positions and convex polygon faces, generates flat normals and ignores UVs, external materials and supplied normals. Linked assets stay on disk and resolve relative to the project. Move them with the project.

The initial engine has no material texture import, skeletal animation, physics, networking, live code reload or large-world streaming. Its source-level module contract requires a rebuild. Performance and memory budgets for large projects have yet to be established.

## License

Engine is available under the [MIT License](LICENSE). Third-party dependencies retain their own licenses.
