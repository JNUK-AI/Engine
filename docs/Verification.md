# Verification record

Run on Fedora 44 x86-64 with GCC 16.2.1, Clang 22.1.8 and CMake 4.3.0. Each run includes 34 executable cases and three design checks. Windows were hidden. The editor test feeds ImGui input events and uses the actual GL viewport, editor commands, file writer and player process. It does not automate the desktop compositor.

| Configuration | Observed renderer | Result and local JUnit record |
|---|---|---|
| GCC Debug, SDL offscreen | Mesa llvmpipe 26.2.8 | [37 passed](../build/model-headless.xml) |
| GCC Release, SDL Wayland | Radeon RX 9060 XT, Mesa 26.2.8, OpenGL 4.6 | [37 passed](../build/model-wayland.xml) |
| GCC Release, SDL offscreen | Quadro K620, NVIDIA 580.196.07, OpenGL 3.3 | [37 passed](../build/model-quadro.xml) |
| Clang Debug, ASan, LSan and UBSan, Mesa kept loaded | Radeon RX 9060 XT, OpenGL 4.6 | [37 passed](../build/model-sanitize.xml) |

WebKit clang-format validation and Doxygen with warnings treated as errors passed. The examples were also tested through a separate CMake consumer and a player built with the optional Pulse module.

## Evidence by requirement

| ID | Suite | Main evidence |
|---|---|---|
| R01 | Hierarchy | Identity, cycle rejection, composition, inherited visibility, subtree copy and deletion |
| R02 | Edits | Gesture grouping, saved state, redo invalidation, 64-entry undo limit |
| R03 | Modules | Real linked behaviours, missing and duplicate key handling |
| R04 | SimulationChecks | Input, independent instances, pause, step, stop, stall cap and 600 ticks over ten seconds at nine frame rates |
| R05 | Assets | Convex face triangulation, negative indices, invalid and degenerate data, primitive normals |
| R06 | Persistence | Empty and populated files, invalid hierarchy and input, failed save, relative paths and shared geometry |
| R07 | Extraction | Camera choice, fallback, hierarchy visibility and point lights |
| R08 | Raster | Actual colour and ID readbacks, depth, grid, resize, light contribution and top-left coordinates |
| R09 | Interaction | Start empty, create, undo, redo, play, pause, stop, pick, drag, undo, redo, save and run the result |
| R10 | Standalone | Three frames in an independent player and nonzero exit for a missing project |
| R11 | WorldSystems | Spawn and removal before same-tick dispatch, parameter changes and fresh state per play session |
| R12 | ModelProtocol | Lifecycle, schema discovery, notification handling, malformed, oversized and deep input recovery |
| R13 | ModelEditing | Dry runs, atomic edits, undo, stale or busy requests, component validation and branch operations |
| R14 | ModelPreview | Camera validation, selection, deterministic movement and isolation from authoring data |
| R15 | ModelHost | Bound save path, real editor process over stdin/stdout, PNG response, save and disconnect |
| R16 | ModelLaunch | Session-only launcher settings, sibling resolution, quoted paths and extension checks |

[Core tests](../tests/CoreTests.cpp), [data tests](../tests/DataTests.cpp), [graphics tests](../tests/GraphicsTests.cpp), [process tests](../tests/HostTests.cpp), [model tests](../tests/ControlTests.cpp) and [stdio integration](../tests/Mcp.cmake) are the executable specifications. The [trace check](../cmake/Trace.cmake) scans the project's textual convention and compares requirement links with compiled GoogleTest suite names. It will fail on a missing link. A matching name alone says nothing about test sufficiency.

## Client interoperability

The official Python MCP SDK 1.30.0 connected to the release editor in both MCP modes under SDL offscreen. Its client listed seven tools and used all seven. Draft 2020-12 validation checked the advertised schemas and the sample arguments. The client created a temporary object, captured a decodable PNG, checked the displacement after 20 fixed steps, stopped, verified the original transform, undid, redid and saved. The release launcher passed `--check` against the installed Codex CLI. This exercised the protocol and CLI configuration without a hosted inference call.

## Reproduce

Run at the project root after building the presets in the [README](../README.md). The two graphics vendors are selected explicitly here for the dual-GPU Fedora installation. The normal editor uses the desktop default.

```sh
ctest --preset headless --output-junit "$PWD/build/model-headless.xml"
SDL_VIDEODRIVER=wayland ctest --preset release --output-junit "$PWD/build/model-wayland.xml"
SDL_VIDEODRIVER=offscreen \
  __EGL_VENDOR_LIBRARY_FILENAMES=/usr/share/glvnd/egl_vendor.d/10_nvidia.json \
  ctest --preset release --output-junit "$PWD/build/model-quadro.xml"
cmake --preset sanitize
cmake --build --preset sanitize
SDL_VIDEODRIVER=offscreen MESA_SHADER_CACHE_DISABLE=true \
  __EGL_VENDOR_LIBRARY_FILENAMES=/usr/share/glvnd/egl_vendor.d/50_mesa.json \
  LD_PRELOAD=/usr/lib64/libgallium-26.2.8.so \
  ctest --preset sanitize --output-junit "$PWD/build/model-sanitize.xml"
```

The Gallium filename is specific to the installed Mesa version. This command keeps the driver loaded through leak analysis. It does not disable leak detection or suppress reports. The EGL loader emitted device-probing warnings before it successfully selected the Radeon.

### Shutdown investigation

With normal offscreen driver unloading, LeakSanitizer reported 128 bytes in one allocation on Mesa and 18,205 bytes in 373 allocations on NVIDIA. The [SDL/OpenGL control](../tools/SdlControl.cpp), which links no engine code, reproduced both totals. The stack traces contained unloaded modules. The observations isolate a driver-stack lifetime effect but cannot establish the ownership of every allocation. No clean NVIDIA leak run is claimed.

```sh
/usr/bin/clang++ -std=c++23 -g -fsanitize=address -I/usr/include/SDL2 \
  tools/SdlControl.cpp -o build/driver-check -lSDL2 -lGL
SDL_VIDEODRIVER=offscreen build/driver-check
SDL_VIDEODRIVER=offscreen \
  __EGL_VENDOR_LIBRARY_FILENAMES=/usr/share/glvnd/egl_vendor.d/50_mesa.json \
  build/driver-check
```

### Model checks

The [SysML v2 model](../model/Engine.sysml) uses requirement usages and verification objectives following the [Systems Modeling release example](https://github.com/Systems-Modeling/SysML-v2-Release/blob/master/sysml/src/training/34.%20Verification/Verification%20Case%20Definition%20Example.sysml). The local [sysml2 CLI](https://github.com/iancleary/sysml2) checks syntax and a bounded requirements profile. If the CLI is absent, CMake still registers traceability and executable tests. To restore the model checks on a clean checkout, install the tool locally and configure again.

```sh
cargo install sysml2 --version 0.3.1 --locked --root "$PWD/build/model-tools"
build/model-tools/bin/sysml check model
build/model-tools/bin/sysml validate --profile sysml-2.0-requirements-structure-v1 model
cmake --preset dev
```

### Remaining verification work

The checks sample specific behaviours. There is no formal proof of implementation correctness. They do not establish performance budgets, long-duration stability, exhaustive file validation, all possible transform decompositions or interactive usability across DPI settings. In particular, a rotated child of a non-uniformly scaled parent can exhibit shear that a local translation, rotation and scale cannot represent exactly. Use the local inspector fields for precise editing in that case.
