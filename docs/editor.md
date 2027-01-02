# Editor

Changing a map with the mouse.

`skull edit` shows the level as it starts and writes every change straight into the map file. Only the lines that change are touched, so comments and layout stay, and you can keep the file open in a text editor or let an AI work on it at the same time. Nothing else is stored.

The viewport sits between Scene on the left and the Inspector on the right. Hiding Scene with Tab gives the viewport more room. The toolbar places boxes, balls, cylinders, lights and groups. In 2D it places rects, circles, lights and groups. The docks fit to the window and the playtest fills it.

| Input | Does |
|---|---|
| click, drag | select an object, move it along the ground (in 2D: anywhere); Shift moves off the 0.25 grid |
| Ctrl+click | add or remove objects in the viewport or the Scene list |
| drag X/Y/Z handle | move the selection along one world axis. Esc cancels an active drag and Shift bypasses snapping |
| Move, Rotate, Scale or X/C/V | choose a transform tool. Drag the ring to turn, or drag a square handle to scale |
| click an Inspector value | type an exact position, rotation, size, or light setting. Enter saves and Esc cancels |
| click in Scene | select an object, or click the arrow to open or close its children. The wheel scrolls the list |
| Tab | show or hide Scene when the window is wide enough |
| Play or F5 | start a playtest in the editor window. Press F5 again to return to editing |
| arrows, Q, E | nudge it, lower it, raise it |
| R, Shift+R | turn it by 15 degrees |
| Ctrl+D, Delete | copy it, remove it |
| 1-5 | put a box, sphere, cylinder, light or group under the mouse (2D: rect, circle, group) |
| toolbar shape or group button | choose an object, then click the viewport to place it. Esc cancels |
| G | toggle grid snapping for placement and dragging |
| F, Home | frame the selected object, or reset the editor camera |
| Persp, Top, Front, Right or Alt+1-4 | choose the perspective or a 3D orthographic view |
| Ctrl+Space | hide or restore both docks |
| Assets or B | open or close the browser for local textures, models, and prefabs |
| Ctrl+Z, Ctrl+Y | undo, redo |
| drag empty space, WASD, wheel | look around, slide, zoom |

Enter vector values as comma-separated coordinates and colors as hex, such as `#ffd9a8`. The Inspector edits a placed prefab's position, rotation, and scale in `[[use]]`. Objects from an included file are read-only in the current map.

Below how an object looks, the Inspector holds what it does: its label, the signals it sends and waits for, its tag and script, and yes-or-no fields for solid, physics and clickable that a click turns around. A change the map cannot take is refused and says why.

With nothing selected the Inspector holds the mood of the level: background, sun, sky and everything of `[look]`, written to the map as you enter it.

Give objects a `Name` and enter an object's name in another object's `Parent` field to attach it. Clear `Parent` to detach it. The position and rotation values stay as written and become relative to the new parent.

Assets lists PNG textures and GLB models in the map folder and its visible subfolders, along with prefab definitions from the map and its includes. Choose an entry and click the viewport to place a model or prefab, or click a shape to apply a texture. Shift-click an editable model to replace its GLB. In 2D, click empty space or Shift-click in the viewport to add a sprite. The Inspector also accepts relative texture and model paths. **Refresh** picks up new files.

Scene shows objects under their parents. Each `[[use]]` in the current map has one row, including when it places several copies. Selecting any of those copies in the viewport highlights that row.

Drag a selected object or its move handle to move the selection together. The arrow keys nudge the selection, F frames it, and Delete removes it as one undoable edit. If you select both a parent and its child, the child moves with the parent. Select a single object in Scene to edit its properties, rotate it, scale it, or duplicate it.

A playtest starts at the map's usual start, with the game's camera, controls, menus, and sound. F5 or the game's Quit action brings back the editor camera, selection, and undo history. Checkpoints work during that playtest and reset when it ends.

In the orthographic views, dragging the background pans along the two visible axes. Front and Right place new objects on their view plane through the world origin. The move handles use world axes even when an object is attached to a rotated parent.

Rotate turns 2D objects in their plane and 3D objects around their vertical axis. The square scale handles follow an object's own axes. Boxes and cylinders support axis scaling, and the neutral handle scales the whole shape. Models and prefab placements scale uniformly. The viewport previews the transform while you drag. Release to save it as one undoable edit, or press Esc to cancel. With snapping enabled, rotation uses 15-degree steps and scaling uses 10% steps. Hold Shift to drag freely.
