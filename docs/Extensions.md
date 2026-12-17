# Extending Engine

## Add a module to the standard hosts

[Pulse.cpp](../examples/Pulse.cpp) implements the optional `Engine::extendProject(Registry&)` entry point. It adds a scale behaviour with two editable parameters. The default build includes [Spin, Move and Bob](../extensions/Project.cpp). A separate build directory keeps these binaries independent.

```sh
cmake --preset dev -B build/pulse -DENGINE_EXTENSION="$PWD/examples/Pulse.cpp"
cmake --build build/pulse --parallel 4 --target editor player
./build/pulse/editor
```

Select an object, choose **Add component → Pulse**, then play. A project that uses Pulse needs the extended player. Only compiled code registers callbacks. Loading a file never loads a shared library or evaluates source.

| Extension point | Contract |
|---|---|
| `addMesh(key, mesh)` | Supply a shared immutable triangle list with finite object-space positions and nonzero normals. The key appears in the creation palette and geometry selector |
| `addBehaviour(key, defaults, callback)` | Each attachment gets its own copy of the callback. Named floats become inspector fields and are persisted in the project |
| `addSystem(key, callback)` | Each session gets one copy of the callback. Registration order defines execution order. A system receives the whole runtime world before entity dispatch |

Choose unique, stable keys and avoid the editor creation labels Empty, Camera and Point light. Persisted parameter names are part of the file contract. The loader supplies defaults for newly added settings and rejects unknown keys. A module should capture owned state by value. A shared pointer or reference captured in a callback shares its target across copies.

## Tick order and lifetime

1. The host samples movement. An advance runs zero to eight fixed updates. Each update represents 1/60 s.
2. Systems may spawn, erase, reparent or change components. Attach scripts from a registered definition with the matching fields. Copy a prepared `Script` or `Surface` into a system when it needs to create content.
3. The simulation reconciles callbacks by entity ID, attachment index and key. Parameter changes preserve callback state. Replacing a key creates a fresh callback. Editing the list during a behaviour takes effect on the next tick.
4. Visible entities dispatch in ID order, then attachment order. A behaviour receives its own entity, a parameter snapshot and the step. Use systems for changes that span entities.
5. Host code extracts a frame. Stop releases the runtime world, systems and callbacks. The editor's document and undo history survive.

`Step::input` is dimensionless and uses world axes. To move at a speed in metres per second, multiply input by speed and `Step::seconds`, then apply `step.worldToParent` to the resulting displacement before adding it to the local position. The matrix is the identity for root entities and world systems. [Move](../extensions/Project.cpp) shows this conversion.

`Simulation::play` resumes a paused session. Calling it while already running throws `std::logic_error`. Call `stop()` before starting again from a fresh copy. Do not retain references into a world across edits, session restarts or history operations. Throwing from a normal preview tick stops preview and surfaces the error in the editor. Native extensions run in the same process as the host.

## Embed the libraries

From another CMake project, add Engine as a subdirectory. The host applications default to off in this configuration.

```cmake
add_subdirectory(path/to/Engine engine)
target_link_libraries(my_application PRIVATE Engine::Graphics)
```

Link `Engine::Core` for data and simulation alone. `Engine::Graphics` brings in the core and OpenGL. The application supplies a current OpenGL 3.3 core context and owns its event loop. Construct `Engine::Renderer` after creating the context and destroy it before tearing that context down. Call `render(extract(world, view), width, height)`, then call `present(width, height)` and swap the host window. The renderer changes GL state, so a host with other passes must set the state for each pass.

The [standalone player](../player/Main.cpp) demonstrates the full loop. An alternative renderer can consume the same [Frame](../include/engine/Frame.h) without including SDL, editor UI or GL headers.
