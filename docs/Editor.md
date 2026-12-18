# Editor and player

[Build Engine](../README.md#quick-start) and run these commands from the repository root. Both programs open the same saved world.

```sh
./build/release/editor Test.world
./build/release/player Test.world
```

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

## Preview a change

Select a cube and choose **Add component → Spin**. Set the rotation speed in the Inspector. Press **F5** to run a copy of the world, **F6** to pause and **Step** to advance one update. Press **F5** again to discard the preview and return to editing.

## Cameras and antialiasing

The player uses the first enabled camera in ID order. Without a camera, it uses the initial view of the origin. Create a **Camera** to capture the current editor viewpoint. The editor's free camera does not change a saved camera.

The editor and player default to **4× MSAA**. Choose **View → MSAA** in the editor or pass `--msaa 2`, `--msaa 4` or `--msaa 8` before the project path in either host. For example, run `./build/release/player --msaa 8 Test.world`. This setting lasts for the session and is capped by the device's support for colour, depth and picking buffers.

## Linked assets

Drop an OBJ file into the editor or press **Ctrl+I**. Engine reads positions and convex polygon faces and generates flat normals. It ignores UVs, external materials and supplied normals. Asset paths are relative to the world file, so keep the same directory structure when moving a project.

For procedural surfaces, see [material detail](Extensions.md#material-detail).
