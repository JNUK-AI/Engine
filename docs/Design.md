# Orion design

[Orion.sysml](../model/Orion.sysml) is the design baseline. A project is one editable World and its referenced assets. No world content belongs to an executable. The editor and player are separate consumers of the public C++ libraries.

## Dependencies and ownership

```mermaid
flowchart TD
    Editor --> UI["ImGui / ImGuizmo"]
    ModelClient -->|stdio| Control["MCP adapter"]
    Control --> Core
    Editor --> Control
    Control --> JSON["nlohmann/json"]
    Editor --> Host
    Player --> Host
    Editor --> Extensions
    Player --> Extensions
    Host --> SDL2
    Host --> Graphics
    Graphics --> OpenGL
    Graphics --> Core
    Extensions --> Core
    Core --> GLM
    Core --> yaml-cpp
    Core --> Crypto["OpenSSL Crypto"]
```

1. Construct a registry, install built-ins and link-time modules, then load a candidate world. Reject unknown keys. Treat project data as data only.
2. Keep entities in ID order. The World owns parent links. Zero means no parent or no selection. Never keep pointers across structural changes, history operations or file loads. Meshes are immutable and shared across snapshots.
3. The editor owns the Document. A gesture can mutate its draft over many frames. Commit once on release. Saved state is a value comparison. Undo or redo replaces the draft. Reparenting keeps local coordinates.
4. Starting Play copies the World and makes one callback instance per attached behaviour. Play from pause resumes those instances. On each fixed tick run the registered world systems, reconcile attachments, then dispatch in ID order and attachment order. Give callbacks the current entity, parameters, movement axes, look displacement, fast-travel request, the world-to-parent linear transform and elapsed time. Reserve structural changes for the world systems before dispatch. Stop discards all runtime state.
5. Extract a GPU-independent frame. Resolve parent transforms and visibility together. Pick the first enabled camera by ID at runtime. Editor navigation uses a separate view. Use a studio key light even without lamps.
6. The renderer owns the resizable offscreen colour, integer identity and depth target, the directional shadow array, point-light depth cubemaps and screen-space ambient occlusion buffers. The editor samples colour in its viewport. The player presents colour directly. Release cached GPU buffers on eviction and destroy the renderer before its GL context. All graphics calls belong to the host thread.

## Utility generation and playback

Project tools use [Core routing](../ARCHITECTURE.md#demand-and-routing) to evaluate candidate corridors. The project supplies the geometry, exclusions and eligible destinations. It records the chosen routes as inferred fields with their rules and parents before passing a candidate to the [generation store](../ARCHITECTURE.md#utility-generation). Only the project decides when to activate a validated graph.

[Surface drainage](../ARCHITECTURE.md#surface-drainage) uses stable project cells because a moving weather grid cannot identify stored water after a tile leaves view. Rain remains a separate input. The project assigns intercepted depth to one contributing surface. A typed field preserves combined surcharge independently of runoff, and the network commits both directions of exchange together.

[Continuous operation](../ARCHITECTURE.md#continuous-water-operation) stages a private copy of the network and any persistent flood field per tick. This allows a late accounting failure to roll back earlier hydraulic grants and rainfall. Copy cost grows with the entire field, including inactive cells. Projects should measure their intended network and terrain sizes before selecting a simulation budget.

In Play, the editor and player can share immutable demand weights across sites. Each consumer has a separate budget, slot and carry. Advance a copy of its cycle when preparing a step and retain the copy only when the step commits. Record actual grants separately from requests so an unmet request never appears as a stock withdrawal.

[Supply studies](../ARCHITECTURE.md#supply-design) reuse hydraulic connectivity from the current session without stepping it. Projects pass scenario power and route losses explicitly. Candidate storage, bore and pump designs are independent values. Only the project chooses how to bind them into a validated graph. Bounded supply enters through the existing atomic hydraulic step.

[Sewer design](../ARCHITECTURE.md#sewer-design) keeps offline collector peaks and wall clearances separate from tick volumes. Project extensions supply the service mapping, equipment permissions and evidence. Each hydraulic session owns its wet-well commands. The same transaction updates the pump latch, transfers and diagnostics in either host.

## Model control

The optional [model adapter](ModelControl.md) borrows the editor state. Standard I/O receives bounded lines. The host dispatches requests on the same thread as UI actions and rendering. The adapter compares document snapshots before each operation. The model can supply a revision precondition to reject a stale request. Registered tool schemas also drive input validation.

A batch first changes a candidate World. The project validator then checks every entity in that world, including during a dry run. The editor publishes a successful edit as a single history entry. The renderer draws a separate clean frame for a requested capture before the next UI frame. The hidden host waits on the client pipe while idle and advances the runtime while playing. Client configuration and inference belong outside the core.

## Verification plan

Use the verification definition names as Orion test suite names. Start with core invariants and negative fixtures, then add real GL pixel checks, a headless editor interaction test and a player process test. Keep the model check separate from executable evidence. Run the same graphics tests on Mesa software rendering and the selected desktop device. Use a second compiler and memory instrumentation. Apply WebKit formatting to project C++ and check Doxygen warnings.

The SysML model describes reusable Orion capabilities. Verify those capabilities with independent fixtures. Keep project-specific geometry, content and behaviour checks with the demonstration that owns them. The separate `Demo.SuiteIsolation` check rejects any demonstration suite that shares an Orion verification definition's name.

## Decisions and limits

* OpenGL 3.3 core with SDL2 keeps context creation small and allows software testing. No device index is assumed. Frame extraction is the boundary for a future backend.
* GLM supplies coordinate math. System yaml-cpp provides inspectable project files. OpenSSL Crypto computes SHA-256 for generation manifests and semantic keys. Dear ImGui and ImGuizmo provide docking, controls and transform manipulation. The UI has no dependency path into the player.
* Bounded full snapshots simplify rollback. Track memory before replacing them with incremental commands. A bounded fixed step prevents a long stall from causing an unbounded catch-up loop.
* The first extension contract is source-level C++ built into both hosts. It makes no binary compatibility promise. Next candidates are independent project libraries, typed asset IDs, glTF and texture streaming, then profiling-driven rendering changes. For each change to Orion behaviour, identify the model requirement and write a failing verification case before implementation.
