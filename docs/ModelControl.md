# Controlling Engine from an LLM

The engine exposes a local [Model Context Protocol tool server](https://modelcontextprotocol.io/specification/2025-11-25/server/tools). An LLM client interprets the user's prompt. The engine validates and applies explicit operations. The editor and model work on the same in-memory document, history, selection, view and preview.

## Launch with Codex on Fedora

After configuring the release preset, build the launcher and start an interactive session from the repository root.

```sh
cmake --build --preset release --target engine-codex
./build/release/engine-codex Workshop.world
```

The launcher runs the installed Codex CLI with a session-only server configuration. The client starts its own visible editor process. An existing Workshop.world is loaded. A missing file starts empty and is created only on save. The optional project path can contain spaces if quoted. Leave it out for an unsaved session where only the human can choose a save destination.

Enter a prompt **in Codex**. For example, try the following on an empty project.

> Use the engine MCP tools. Inspect my project, add a blue cube with Spin at 45 degrees per second, and frame it. Step the preview for 60 ticks and show me the rendered image. Stop the preview and leave the edit unsaved.

You can continue with **“Change the cube to polished copper, show me the result and save the project.”** Watch the editor status bar for the latest tool. Ctrl+Z and Ctrl+Y work on model edits. A batch appears as a single undo entry.

Use `./build/release/engine-codex --check Workshop.world` to inspect the configuration without starting inference. The launcher resolves the editor beside its own binary and passes paths directly to the installed CLI. It relies on that CLI's session configuration flag. No global server registration is written. The client handles sign-in, model selection, tool approval and any provider costs. The engine needs no API key.

## Connect a different client

Configure a new [stdio server](https://modelcontextprotocol.io/specification/2025-11-25/basic/transports) in an MCP-capable client. A common configuration shape for this machine is shown below. Adjust the executable and project paths on other machines.

```json
{
  "mcpServers": {
    "engine": {
      "command": "/home/jon/Documents/Code/JNUKAi/Engine/build/release/editor",
      "args": ["--mcp", "/home/jon/Documents/Code/JNUKAi/Engine/Workshop.world"]
    }
  }
}
```

* **Visible** uses `--mcp`. A client starts a new editor. It cannot attach to a separately launched instance. The status bar shows the last model operation. A busy inspector, gizmo or dialogue can reject a call. Retry once local input finishes.
* **Hidden** uses `--mcp-headless`. The host still needs an OpenGL context. For a display-free session on this PC, set the client's server environment to `SDL_VIDEODRIVER=offscreen`. The process exits on input EOF and drops unsaved work.
* **Manual** uses `./build/release/editor` without either flag. It reads no MCP commands.

Captures share the editor's MSAA setting, which defaults to 4×. To select 2×, 4× or 8× at launch, put `--msaa` and the sample count before the mode flag, for example `editor --msaa 8 --mcp-headless Workshop.world`. In a visible session, **View → MSAA** changes subsequent captures without editing the document.

Each server process owns one project session. Avoid concurrent writers to the same file. Save before ending a session. On graceful disconnection, the visible editor requests normal close and prompts for unsaved work. A client that kills the process can bypass that prompt.

## Available tools

| Tool | Inputs and effects |
|---|---|
| `engine_inspect` | Returns mode, revision, dirty state, selection, camera, mesh names, behaviour defaults and up to 32 entities. Pass `nextAfter` back as `after` to continue |
| `engine_edit` | Stages 1–64 edits. Set `dryRun` to validate without publishing. Returns the affected IDs in order and the candidate count |
| `engine_history` | Use `action` of `undo` or `redo`. This includes changes made by the user |
| `engine_view` | Set `eye`, `target`, `select` and/or `focus` in edit mode. Selection 0 clears it. Focus aims at the selected origin |
| `engine_preview` | Play starts a preview or resumes a paused one. A second Play while running fails. Step accepts 1–300 ticks at 60 Hz and optional XYZ movement with length at most one. Only step accepts `look` (degrees right and up per tick, each −180 to 180), `fast` (boolean) and `actions` (integer 0–127, a bit mask of number keys 1–7 applied on the first tick only). It leaves the preview paused |
| `engine_capture` | Returns an actual 640 × 360 PNG of the current 3D view without the grid or editor panels. Vision-capable clients can inspect it. Play uses the runtime camera or player fallback |
| `engine_save` | Atomically writes the authored document only to the launch file. Opening or saving as a different path disables model saves until the bound file is current again |

The world is right-handed, with +Y up, distances in metres and angles in degrees. Move uses world metres per second even under a rotated or scaled parent. Spin uses degrees per second. Bob takes a local height in metres and a frequency in hertz. Light intensity is a relative multiplier.

Read the JSON schemas from `tools/list` and registered component names from `engine_inspect`. Read again after local edits. Use the returned `revision` as `expectedRevision` on edits, history and saves. The revision compares the observed authoring state, independent of preview time. It is not an external file lock.

### Example tool arguments

For `engine_edit` after an initial inspection returns revision 0, the following dry run checks one new entity.

```json
{
  "expectedRevision": 0,
  "dryRun": true,
  "edits": [
    {
      "op": "create",
      "name": "Turntable",
      "mesh": "Cylinder",
      "position": [0, 0, 0],
      "scale": [2, 0.25, 2],
      "color": [0.18, 0.44, 0.94],
      "behaviours": [
        {"key": "Spin", "parameters": {"Degrees per second": 45}}
      ]
    }
  ]
}
```

Repeat with `dryRun` false to apply. Create requires a name. Update, duplicate and delete require an ID. Parent 0 moves to the root. Duplicate and delete affect the entire branch. Updates preserve omitted fields. Explicit null removes a mesh, light or camera. A supplied behaviour list replaces all attachments. Mesh names and behaviours must already be registered. Use the editor to link external OBJ assets.

To check one second of movement reproducibly, call `engine_preview` with `{"action":"step","ticks":60,"movement":[1,0,0]}`. Move interprets input in world axes. A first-person behaviour can use heading-relative motion. For example, in the [carrier project](../projects/Courageous/README.md), `{"action":"step","look":[90,0]}` turns right a quarter turn. Then `{"action":"step","ticks":60,"movement":[0,0,-1],"fast":true}` requests four metres forward. In the same carrier preview, `{"action":"step","actions":1,"ticks":90}` moves the bow doors through half a stroke from an endpoint. Use `"actions":2` for the forward lift, `"actions":4` for the aft lift, or `"actions":6` for both. Use 8 for the nearest wing fold, 16 for forward towing or 32 for aft towing. Omit the mask on subsequent steps to continue travel. Inspect and capture, then stop before editing. Play and resume run continuously, so use step from edit mode for repeatable timing.

## Boundaries and failure handling

The transport opens no network port. It accepts one UTF-8 JSON-RPC message per line, with a 256 KiB input limit, a parser depth limit of 32 and a model edit ceiling of 4,096 entities or the existing document size, whichever is larger. No tool accepts arbitrary executable code, shell commands or asset paths. Compiled project extensions are trusted native code and can perform their own operations.

The MCP client receives requested project data and images. A cloud client may forward these to its provider. These restrictions apply to Engine's seven tools. Other client tools, such as a shell, retain their own permissions. Keep client approval settings appropriate to the project.

A malformed protocol message produces a JSON-RPC error. Rejected tool operations return `isError` with a diagnostic. Failed edit batches discard their working copy. A failing preview callback stops the simulation. The engine never saves on a model's behalf unless the save tool is called.

[Public adapter](../include/engine/Control.h) · [Tool definitions](../src/control/Schema.cpp) · [Editor transport](../editor/ModelChannel.cpp) · [Verification](Verification.md)
