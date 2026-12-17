# Verification record

Run on Fedora 44 x86-64 with GCC 16.2.1, Clang 22.1.8 and CMake 4.3.0. Each run includes 48 executable cases and three design checks. All four runs used SDL offscreen and completed with zero skips. The editor test feeds ImGui input events and uses the actual GL viewport, editor commands, file writer and player process. It does not automate the desktop compositor.

| Configuration | Observed renderer | Result and local JUnit record |
|---|---|---|
| GCC Debug | Mesa llvmpipe 26.2.8 | [51 passed](../build/alignment-headless.xml) |
| GCC Release | Radeon RX 9060 XT, Mesa 26.2.8, OpenGL 4.6 | [51 passed](../build/alignment-mesa.xml) |
| GCC Release | Quadro K620, NVIDIA 580.196.07, OpenGL 3.3 | [51 passed](../build/alignment-quadro.xml) |
| Clang Debug, ASan, LSan and UBSan, Mesa kept loaded | Mesa llvmpipe 26.2.8 | [51 passed](../build/alignment-sanitize.xml) |

WebKit clang-format validation and Doxygen with warnings treated as errors passed. Earlier runs also exercised a separate CMake consumer and a player built with the optional Pulse module.

## Evidence by requirement

| ID | Suite | Main evidence |
|---|---|---|
| R01 | Hierarchy | Nonzero unique IDs, cycle rejection, local scale and XYZ Euler order, inherited visibility, branch copy and deletion |
| R02 | Edits | Gesture grouping, saved state, redo invalidation and 64 steps in both directions |
| R03 | Modules | Duplicate and missing keys, Move under nested scales, Spin in degrees per second and Bob amplitude and frequency |
| R04 | SimulationChecks | Pause, step, resume with retained time and callback state, stop, eight-tick cap and 600 ticks over ten seconds at nine frame rates |
| R05 | Assets | Both windings, relative indices, extreme coordinate scales, unit normals and rejection of malformed, concave, nonplanar and self-crossing faces |
| R06 | Persistence | Project round trips, invalid input, shared assets, relative paths and file replacement verified using a hard link |
| R07 | Extraction | Camera choice, fallback, vertical projection angle, local −Z, mesh lifetime, visibility and point lights |
| R08 | Raster | Actual colour and ID readbacks, depth, grid, resize, light contribution and top-left coordinates |
| R09 | Interaction | Start empty, create, undo, redo, play, pause, stop, pick, drag, undo, redo, save, focus and run the result |
| R10 | Standalone | Three frames in an independent player and nonzero exit for a missing project |
| R11 | WorldSystems | Registration order, spawn and removal before same-tick dispatch, parameter changes and fresh state per play session |
| R12 | ModelProtocol | Lifecycle, schema discovery, notification handling, malformed, oversized and deep input recovery |
| R13 | ModelEditing | 64-edit limit, pagination, dry runs, full candidate validation, material and lens limits, undo and rejection of stale or busy requests |
| R14 | ModelPreview | Camera and input validation, movement in world metres under a transformed parent, resumption and draft isolation |
| R15 | ModelHost | Bound save path and a real editor over stdio returning different PNG captures before and after a mesh edit |
| R16 | ModelLaunch | Session-only settings, sibling resolution, quoted paths, extension checks and rejection of multiple project arguments |

[Core tests](../tests/CoreTests.cpp), [data tests](../tests/DataTests.cpp), [graphics tests](../tests/GraphicsTests.cpp), [process tests](../tests/HostTests.cpp), [model tests](../tests/ControlTests.cpp) and [stdio integration](../tests/Mcp.cmake) are the executable specifications.

The [trace check](../cmake/Trace.cmake) ignores comments and checks the project's one-to-one mapping between requirement usages, allocations, verification objectives and active GoogleTest suites. It also checks the declared quantity types, unit references, history bounds and clock limits against the assumptions exercised above. Changing those assumptions requires reviewing both the declarations and the corresponding behavioural tests. The check is specific to this model's textual conventions.

## Client interoperability

The official Python MCP SDK 1.30.0 connected to the release editor in both MCP modes under SDL offscreen. Its client listed seven tools and used all seven. Draft 2020-12 validation checked the advertised schemas and the sample arguments. The client created a temporary object, captured a decodable PNG, checked the displacement after 20 fixed steps, stopped, verified the original transform, undid, redid and saved. The release launcher passed `--check` against the installed Codex CLI. This exercised the protocol and CLI configuration without a hosted inference call.

## Reproduce

Run at the project root after building the presets in the [README](../README.md). The two graphics vendors are selected explicitly here for the dual-GPU Fedora installation. The normal editor uses the desktop default.

```sh
ctest --preset headless --output-junit "$PWD/build/alignment-headless.xml"
SDL_VIDEODRIVER=offscreen MESA_SHADER_CACHE_DISABLE=true \
  __EGL_VENDOR_LIBRARY_FILENAMES=/usr/share/glvnd/egl_vendor.d/50_mesa.json \
  ctest --preset release --output-junit "$PWD/build/alignment-mesa.xml"
SDL_VIDEODRIVER=offscreen \
  __EGL_VENDOR_LIBRARY_FILENAMES=/usr/share/glvnd/egl_vendor.d/10_nvidia.json \
  ctest --preset release --output-junit "$PWD/build/alignment-quadro.xml"
cmake --preset sanitize
cmake --build --preset sanitize
SDL_VIDEODRIVER=offscreen LIBGL_ALWAYS_SOFTWARE=1 MESA_SHADER_CACHE_DISABLE=true \
  __EGL_VENDOR_LIBRARY_FILENAMES=/usr/share/glvnd/egl_vendor.d/50_mesa.json \
  LD_PRELOAD=/usr/lib64/libgallium-26.2.8.so \
  ctest --preset sanitize --output-junit "$PWD/build/alignment-sanitize.xml"
```

The Gallium filename is specific to the installed Mesa version. This command keeps the driver loaded through leak analysis. It does not disable leak detection or suppress reports. LeakSanitizer required a run outside the process tracer. The renderer string in each JUnit record identifies the selected device.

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
