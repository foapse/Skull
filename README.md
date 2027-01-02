# Skull

A small code-first game engine written in [Blood](https://github.com/anomalyco/blood). Maps are TOML files, and a running engine picks up changes as soon as you save.

This is an early start. It draws 2D and 3D scenes with animated sprites and models, and runs on Windows only for now. Linux and macOS come later.

## Build

You need Blood 0.0.30, Clang, the MSVC build tools and the Windows SDK. Rendering uses [wgpu](https://github.com/gfx-rs/wgpu-native), which Blood downloads on the first build.

```
blood build skull.app.main --opt 2 -o skull.exe
```

Run the first build from PowerShell or cmd. In Git Bash the download fails to unpack, because its `tar` cannot read zip files.

## Use

```
skull new mygame [--2d]                    a small game to start from, with GUIDE.md for you or an AI
skull run maps/courtyard.toml              open a window, reload on save
skull edit maps/courtyard.toml             change the map with the mouse
skull run maps/courtyard.toml --no-ui      same, without the overlay
skull run maps/courtyard.toml --headless   no window, just load and report
skull shot maps/courtyard.toml out.png 2   render the frame at 2 seconds to a PNG
skull shot maps/trail.toml out.png 0 title the same with the title, pause or won screen
skull shot maps/valley.toml out.png 0 map  the whole level from above
skull shot maps/village.toml out.png around
                                           four views of the level; add at=name to circle one thing
skull shot maps/village.toml out.png "from=4,3,8" "at=0,1,0" names
                                           any viewpoint, with the names of things written on them
skull check maps/courtyard.toml            validate a map and point out likely mistakes
skull perf maps/arena.toml                 time the steps and frames without a window
skull pack maps/arena.toml out/Arena       put a game into a folder of its own
skull sim maps/hop.toml "right 1, right+jump 0.5"
                                           play without a window, report where the player is
skull sim map.toml "wait 2" watch=crate,gate
                                           also report where named things are
```

In the window, drag with the left button to look around, use the wheel to zoom, press R to start over, H to hide the overlay, M to mute, F11 to fill the screen and Esc to pause a game or close anything else.

`skull pack` copies the program, named after the folder, together with the first map and everything it leads to: further maps, included files, textures, models and sounds. Starting that program plays the game, without a console or the overlay. The files have to lie in the folder of the first map or below.

## Editor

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

Below how an object looks, the Inspector holds what it does: its label, health, the signals it sends and waits for, its tag and script, and yes-or-no fields for solid, physics and clickable that a click turns around. A change the map cannot take is refused and says why.

With nothing selected the Inspector holds the mood of the level: background, sun, sky and everything of `[look]`, written to the map as you enter it.

Give objects a `Name` and enter an object's name in another object's `Parent` field to attach it. Clear `Parent` to detach it. The position and rotation values stay as written and become relative to the new parent.

Assets lists PNG textures and GLB models in the map folder and its visible subfolders, along with prefab definitions from the map and its includes. Choose an entry and click the viewport to place a model or prefab, or click a shape to apply a texture. Shift-click an editable model to replace its GLB. In 2D, click empty space or Shift-click in the viewport to add a sprite. The Inspector also accepts relative texture and model paths. **Refresh** picks up new files.

Scene shows objects under their parents. Each `[[use]]` in the current map has one row, including when it places several copies. Selecting any of those copies in the viewport highlights that row.

Drag a selected object or its move handle to move the selection together. The arrow keys nudge the selection, F frames it, and Delete removes it as one undoable edit. If you select both a parent and its child, the child moves with the parent. Select a single object in Scene to edit its properties, rotate it, scale it, or duplicate it.

A playtest starts at the map's usual start, with the game's camera, controls, menus, and sound. F5 or the game's Quit action brings back the editor camera, selection, and undo history. Checkpoints work during that playtest and reset when it ends.

In the orthographic views, dragging the background pans along the two visible axes. Front and Right place new objects on their view plane through the world origin. The move handles use world axes even when an object is attached to a rotated parent.

Rotate turns 2D objects in their plane and 3D objects around their vertical axis. The square scale handles follow an object's own axes. Boxes and cylinders support axis scaling, and the neutral handle scales the whole shape. Models and prefab placements scale uniformly. The viewport previews the transform while you drag. Release to save it as one undoable edit, or press Esc to cancel. With snapping enabled, rotation uses 15-degree steps and scaling uses 10% steps. Hold Shift to drag freely.

## Maps

```toml
mode = "3d"
background = "#9cc3e0"

[camera]
position = [7, 5, 9]
target = [0, 0.6, 0]
fov = 45

[[box]]
at = [0, 0.5, 0]
size = [1, 1, 1]
color = "#b5653b"
spin = 45

[[sphere]]
at = [2, 1, 0]
radius = 1
color = "#d9d4c7"
move = [0, 1.5, 0]
period = 3

[[cylinder]]
at = [-2, 1, 0]
radius = 0.4
height = 2
color = "#cfc8b8"
```

| Key | Meaning |
|---|---|
| `at` | center of the object |
| `rotate` | angle in degrees |
| `tilt` | `[x, z]`: degrees a box or model in 3D leans about its own sides, for slopes and roofs. It then stands still, and a solid model needs `hitbox = "mesh"` |
| `spin` | degrees per second |
| `opacity` | below 1, what is behind shows through: glass, ghosts, force fields |
| `move` | offset the object travels to and back |
| `path` | places it goes round by instead, counted from `at`, as `[[4, 0, 0], [4, 3, 0]]`: at an even pace and back to the start |
| `period` | seconds for one round; 4 with `move`, and with `path` what 2 units a second takes |
| `name` | lets other objects attach to this one |
| `parent` | name of the object to hang on; `at`, `rotate` and `move` are then relative to it |

In 3D, shapes also take `roughness` from 0 (glossy) to 1 (dull, 0.6 if left out) and `metallic` from 0 to 1. Glossy floors and metal mirror what is on screen around them. In 2D and 3D, `glow` makes a surface shine by itself and bloom.

In 2D, `parallax` gives depth: 0.5 moves half as much as the level when the camera does, 1 stays with the camera like a far moon, and a value below 0 passes by in front. Such things are scenery that nothing bumps into.

```toml
[[circle]]
at = [4, -2]
radius = 3
color = "#323d60"
parallax = 0.4
```

```toml
[sun]
from = [-0.4, 0.5, 0.6]
color = "#9db4ff"
intensity = 0.35

[[light]]
at = [1.8, 2.0, 1.6]
color = "#ffb45e"
intensity = 5
range = 9
```

`gravity = 0.3` at the top of a map is how hard things fall there, 1 being as on earth: jumps go higher and last longer, and free bodies drift down.

`image = "sky/dusk.jpg"` under `[sky]` puts your own picture all around, an equirectangular panorama as wide as twice its height (PNG or JPEG, up to 4096 across). It is the sky, metal and smooth surfaces mirror it, and it lights what the sun does not reach; set `[sun]` to where the sun stands in it.

Without more, the `background` color fades a little from top to bottom. A 3D map with a `[sky]` gets a sky to look around in, with the sun where its light comes from and `background` at the horizon (a pale day blue if it is left out and there are no stars):

```toml
[sky]
clouds = 0.5    # how much of it they cover, 0 to 1
stars = 0.8     # for nights, 0 to 1
wind = 1        # how fast the clouds move
haze = 0.35     # how much the distance fades into the horizon, 0 for none
day = 600       # seconds for a day and a night, 0 for a sun that stands still
hour = 12       # when the level starts, if days pass
rain = 0.0      # up to 1; darkens and polishes the ground and is heard
snow = 0.0      # up to 1; lies on everything that faces the sky
```

`[look]` sets the mood of the finished picture, in 2D and 3D alike. The interface on top stays as it is.

```toml
[look]
exposure = 1.0    # brightness of the scene, up to 4
bloom = 1.0       # how strongly bright things glow, 0 to 4
saturation = 1.0  # 0 for grey, up to 2
contrast = 1.0    # up to 2
tint = "#ffffff"  # colors are multiplied by this
vignette = 0.0    # darker corners, 0 to 1
outline = 0.0     # lines along the edges of things as in a comic, 0 to 1; 3D
dark = 0.0        # how dark a 2D map is away from its lamps, 0 to 1
rays = 0.0        # shafts of light from the sun of a [sky], 0 to 1; 3D
```

`ramp = true` cuts a box into a slope that rises towards its +x side; `rotate` turns it. It can be walked up while it is no higher than it is long, free bodies roll down it, and everything that finds its way round the level uses it. In 2D, turn a `rect` instead.

```toml
[[box]]
at = [2, 1, 0]
size = [4, 2, 2]
ramp = true
```

`flow = [x, y, z]` carries along whatever stands on an object or moves through it, at that speed in the directions of the world: a conveyor belt on a solid box, wind or a current with `solid = false` (add `hidden = true` to leave it unseen), and with a `y` an updraft that lifts. It takes players, walkers, crates and free bodies. In 2D it is `[x, y]`.

```toml
[[box]]
at = [0, 0.25, 0]
size = [8, 0.5, 2]
flow = [3, 0, 0]
```

`water = true` makes a box water: its top is drawn as a waving surface that mirrors the sky and what is on screen around it, darkens with depth, bends what lies under it and foams where it meets something, and anything that walks into it wades or floats. Holding jump swims up, and pressing it near the surface jumps out. `maps/pool.toml` shows it.

## Playing

Give one object `player = true` and the level can be played: WASD or the arrows walk, space or the gamepad's A button jumps, R restarts, E or the X button gets into a car. In 2D, up jumps too. `maps/hop.toml` is a 2D example and `maps/trail.toml` a 3D one. A map without a player is a scene: scripts, rules, signals and physics still run in it, and what the camera looks at counts as where the player is.

| Key | Meaning |
|---|---|
| `player` | the object you control, one per map |
| `speed`, `jump` | of the player: units per second (6) and jump height (2.2) |
| `jumps` | how often the player can jump before landing again: 2 for a double jump (1) |
| `dash` | how far the player dashes with Shift or the gamepad's B button, once per flight (0, none) |
| `wall_jump` | `true` lets the player slide down a wall they push against and jump off it, to climb between two walls |
| `pickup` | disappears and is counted when touched |
| `hazard` | sends the player back to the start, as does falling out of the level |
| `goal` | wins the level when touched; without a goal, collecting every pickup wins |
| `solid` | `false` lets the player pass through |
| `slippery` | `true` makes a box or rect icy: whoever walks on it is slow to get going and to stop |
| `hitbox` | size used for collisions instead of the shape's own; a model is solid only if it has one. `"mesh"` takes the shape of a model that stands still |

In 2D, a `rect` with `rotate` is a ramp; up to about 45 degrees it can be walked up and stood on.

`follow = true` under `[camera]` keeps the player in view, and `watch = "name"` follows the object of that name instead. Saving the map while playing keeps the player where they are, unless their start was moved.

`skull sim` walks along the world's axes, whatever the view. It takes commands separated by commas: `left`, `right`, `forward`, `back`, `jump`, `dash`, `fire`, `use` and `wait`, joined with `+`, each followed by seconds. A third argument saves a picture of where it ended up.

## Together

Up to eight can play a level over the network. One hosts, the others join; each needs the same map files.

```
skull host maps/valley.toml --players 3
skull join maps/valley.toml 192.168.0.4
```

The host listens on port 27315 (`--port` changes it); over the internet that port has to be forwarded. Everyone gets their own color and health, and whoever loses starts again without setting the others back. Nothing in a map has to be written for it.

Only key presses travel: each machine computes the whole game. With `--script "right 1, jump 0.2"` both commands run without a window and print where everyone ended up, which is how to test it. Saving, restarting and reloading a changed map are off while playing together.

## Views

By default a map is seen by its own camera, which can be dragged around and with `follow = true` keeps the player in view. `view = "third"` under `[camera]` looks over the player's shoulder and `view = "first"` through their eyes. In both the mouse turns the view, walking goes where you look, and Esc gives the mouse back. `position` and `target` set the first direction, and in third person the distance, where the camera comes closer rather than going through walls. `maps/village.toml` and `maps/halls.toml` show them.

## Pointing and clicking

`cursor = true` under `[camera]` makes the mouse point at things instead of dragging the view, for puzzles, board and building games. A level with a cursor needs no player; what the camera looks at then counts as where the player is, and WASD or the arrows move the camera; `pan = false` keeps it still, for a level whose scripts use those keys. `maps/board.toml` is one.

```toml
[camera]
position = [0, 14, 10]
cursor = true

[[box]]
sends = "lever"
click = true
toggle = true
```

A player with `click_walk = true` walks to wherever is clicked and finds the way around walls; any movement key takes over.

With `click = true` the mouse does what touching does: once by default, back and forth with `toggle`, and with `hold` every click counts anew, which makes a button. Dragging draws a rectangle, and scripts of what lies under it hear that, which picks out several units at once. In `skull sim`, `box:-3:2:3:5` drags one from above. Scripts hear where was clicked and which number keys are pressed, enough for choosing what to build or use. In `skull sim`, `1` to `9` press those keys and `click:2:-4` clicks the ground at x 2, z -4, in 2D at x 2, y -4.

## Doors, switches, crates and enemies

```toml
[[box]]
at = [-5, 0.05, 1]
size = [1.4, 0.1, 1.4]
sends = "gate"

[[box]]
at = [0, 1.25, -3]
size = [3, 2.5, 0.4]
on = "gate"
slide = [0, -2.6, 0]

[[sphere]]
at = [-3, 0.45, -1]
hazard = true
stomp = true
patrol = [[3, 0.45, -1]]
speed = 2.5
```

Objects talk through signals with names you choose. A signal is on when everything that sends it is, so two plates with the same name both have to be pressed.

| Key | Meaning |
|---|---|
| `sends` | the signal this object switches on: when touched, and for a pickup or stompable enemy when it is taken or defeated |
| `hold`, `toggle` | on only while touched, or switched over by each touch; otherwise it stays on |
| `on` | the signal this object waits for, together with one of the next three |
| `slide`, `time` | moves by this offset while the signal is on, in `time` seconds (0.6) |
| `appear`, `vanish` | is only there, or is gone, while the signal is on |
| `hidden` | never drawn: trigger zones (with `solid = false`) and invisible walls |
| `after`, `every` | the signal is switched by time instead of touch: on after so many seconds, or on and off in turns |
| `push` | can be shoved by walking into it, at `speed` (2.5), and falls; it presses switches too |
| `chase` | runs after the player who comes this close |
| `patrol` | list of points to walk to, from `at` and back again |
| `fly` | `true` lets it chase and patrol straight through the air, up and down too: ghosts, drones, birds |
| `stomp` | a hazard that is defeated by landing on it |

Chasers find their way around walls, doors and crates, up stairs and down from low ledges, and keep away from holes. Give one `jump = 1.5` and it also jumps up after the player and drops from higher places. Anything with `chase` or `patrol` walks like the player, with `speed` and gravity, and needs a `hitbox` if it is a model. With `on` and `appear` it joins only once a signal comes, which makes waves: a `[[rule]]` can send one after a time or a score. Dying puts enemies and crates back where they began. `maps/vault.toml` puts it together.

## Scatter

```toml
[prefab.post]
[[prefab.post.cylinder]]
at = [0, 1.5, 0]
radius = 0.25
height = 3

[[scatter]]
prefab = "post"
area = [60, 60]
count = 200
```

`[[scatter]]` spreads many copies of a prefab over an area. It skips water and steep ground, and the same map looks the same every time. With `clouds` in `[sky]` their shadows pass over the land. `maps/valley.toml` uses it.

| Key | Meaning |
|---|---|
| `prefab` | what to scatter |
| `at`, `area` | the middle, and width and depth (40, 40) |
| `count`, `seed` | how many at most (50), and another number for other places |
| `spacing` | least distance between two (1.5) |
| `scale` | a number, or `[smallest, largest]` |
| `ground` | stand on the land, by default if the map has some |
| `steep` | `true` to put them on steep ground too |

A box with `lid = true` is not drawn while what the camera follows is under it, so a third-person or following camera looks into a room: a roof, the ceiling of a cave or the next floor of a tower.

## Cars

```toml
[[box]]
car = true
at = [4, 0.85, 6]
size = [1.8, 0.9, 3.8]
color = "#d04838"
```

A box or model with `car = true` stands on four sprung wheels, which are felt but not drawn. Walk up to it and press E to get in, E again to get out; W and S give gas and brake or reverse, A and D steer and space pulls the handbrake. It drives over hills, jumps off edges, shoves free bodies, runs over enemies when it is fast and gets back on its wheels if it lands on its roof. In third person the view follows where it goes. A model that is a car needs a `hitbox`.

A car with a `patrol` drives it by itself while nobody sits in it: it finds its way round the scenery, waits for whoever stands in front of it and backs out when it gets caught.

| Key | Meaning |
|---|---|
| `patrol` | points to drive round, `[[18, 0, 22], [18, 0, -18]]` |
| `speed` | top speed, units per second (22) |
| `power` | how fast it gets there (12) |
| `grip` | how much the tyres hold, low values drift (1.8) |
| `mass` | what it weighs against other bodies (60) |

## Keys

```toml
[keys]
jump = ["space", "k"]
use = "f"
fire = "control"
```

A map can put `left`, `right`, `forward`, `back`, `jump`, `fire`, `use` and `dash` on up to two keys each: letters other than M and R, `space`, `shift`, `control`, `alt`, `tab`, `enter`, `left`, `up`, `right` and `down`. Actions not named keep their usual keys, and the gamepad stays as it is.

## Cutscenes

```toml
[[cutscene]]
path = [[30, 12, 30], [0, 9, 26], [0, 3, 12]]
look = [0, 1, 0]
seconds = 7
say = "The valley"
```

The camera flies through `path`, looking at `look`, which is one point or a list of them to pass along as well. Meanwhile the game waits, the screen gets black bars and `say` is written under the picture. `on` is `"start"` (the default) or a signal; each plays once, and E, space or fire cut it short. 3D only.

## Talking

```toml
[[box]]
name = "Mara"
at = [3, 0.9, 2]
size = [0.6, 1.8, 0.6]
talk = ["You found it!", "The gate is open now."]
wants = "key"
waiting = ["I lost my key somewhere by the pond."]
sends = "gate"
```

E next to someone with `talk` shows one line per press; they turn to the player. When the last line is through, `sends` switches on and `add`, `set`, `say` and the like happen. With `wants`, they say `waiting` until that signal is on.

`answers` lets the player say something back: they are listed with the last line; a number key picks one, or jump goes through them and use takes the one marked. Each may `sends`, `add`, `set`, `say`, `goto` and the like; with answers, those of the object itself are left out.

```toml
talk = "Will you find my key?"
answers = [
  { text = "Of course", sends = "quest" },
  { text = "What do I get?", say = "My thanks" },
]
```

## Physics

```toml
[[box]]
at = [2, 0.45, 0]
size = [0.9, 0.9, 0.9]
dynamic = true

[[sphere]]
at = [4, 3, 0]
radius = 0.4
dynamic = true
bounce = 0.6
```

`dynamic = true` makes a box or sphere a free body: it falls, tumbles, stacks, rolls, floats in water and can be stood on. Walking into it pushes it, the lighter the faster, and shots knock it about. E picks up what weighs 60 or less and lets it go again; fire throws it. What falls out of the level starts over, and so does everything when the player does.

| Key | Meaning |
|---|---|
| `mass` | weight; without it, by size (a box of one unit weighs 5) |
| `bounce` | how much of a hard fall comes back, 0 to 1 (0.1) |
| `friction` | how much it grips, 0 for ice (0.6) |

In 2D, `rect` and `circle` do the same and stay in their plane (`maps/stack.toml`). Not together with anything else that moves the object, such as `move`, `spin`, `parent` or `chase`. Stacks placed in a map should sit flush. `maps/tumble.toml` has a pyramid, a wall, balls and logs in a pool.

`pin` holds points of a free body, counted from its `at`, with two numbers each in 2D. Bodies that name the same place hang on each other; a place only one body names stays where it is.

```toml
[[sphere]]
at = [0, 2, 0]
radius = 0.8
dynamic = true
pin = [[0, 4, 0]]
```

| What | Pins |
|---|---|
| pendulum, hanging lamp | one above the body; straight above or below shows a rod |
| door, swinging sign | two along one edge, which makes a hinge |
| chain | each link its two ends, which are the ends of its neighbours |
| rope bridge | planks with two pins at each end, shared with the next |

The player's weight presses on what they stand on. Very heavy things on very light links stretch a chain; give the links some `mass`. `maps/pins.toml` shows all of these.

`launch = 5` makes a box or rect a jump pad: a player who lands on it is thrown that many units up. `climb = true` turns one into a ladder or a climbable wall, walked into like water: holding jump climbs, letting go slides down.

```toml
[[box]]
at = [4, 0.1, 0]
size = [1.5, 0.2, 1.5]
launch = 5

[[box]]
at = [8, 3, -1]
size = [1, 6, 0.4]
climb = true
```

## Health and shooting

```toml
[[box]]
player = true
at = [0, 0.9, 0]
health = 6
shoot = true

[[sphere]]
at = [4, 1, -6]
health = 3
shoot = { wait = 1.4, speed = 13, color = "#ff4a3a" }
sends = "guards"
```

| Key | Meaning |
|---|---|
| `health` | damage it takes before it is destroyed, or before the player starts over (1); destroyed things switch their `sends` signal on |
| `harm` | what touching it takes from the player; without it a `hazard` takes everything |
| `shoot` | `true`, or a table with `damage` (1), `speed` (24), `wait` between shots (0.3), `range` (30), `size` and `color`; `drop` pulls the shot down for arrows and grenades (try 10), and `blast` makes it explode that far around where it ends |
| `shatter` | a box that breaks into rubble when destroyed; needs `health` |
| `drops` | the `id` of a `[[spawn]]` that brings something out where this is destroyed: a coin, ammunition, what is left of a crate |
| `blast` | how far it blows up around itself when destroyed: free bodies fly, things and players lose health, and other such things go off in turn; needs `health` |

Whatever has been hurt shows a bar of the health it has left above itself. `label = "Mara"` writes a name above anything, and is the name that talking shows.

The player shoots with the left mouse button in first and third person, with F or Ctrl, or the right trigger: where the view points, or with the map's own camera the way they last walked. A player with `strike = true` instead hits what is right in front: things with `health` lose some, enemies that can be stomped are defeated, walking ones are thrown back and free bodies fly. The same keys do it. A table sets `damage` (1), `reach` (1.2), `wait` between blows (0.4) and the `color` of the swing.

```toml
[[rect]]
player = true
at = [0, 0.5]
strike = { damage = 2, reach = 1.5 }
```

Everything else that can shoot fires at the player when in range and in sight. After being hurt the player cannot be hurt for a second. `maps/arena.toml` puts it together.

## Values and rules

A map keeps numbers of its own and says what happens when something comes about, so a score, ammunition or keys need no code.

```toml
[values]
score = 0
ammo = 30

[[sphere]]
at = [4, 0.5, 0]
pickup = true
add = { ammo = 20 }
say = "Ammunition"

[[rule]]
when = "score >= 500"
sends = "bridge"
say = "The bridge is down"
```

| Key | Meaning |
|---|---|
| `add`, `set` | change values; `health` can be changed too, up to what the player started with |
| `say` | shows a line of text for a few seconds |
| `music` | changes the music, one tune fading into the other: `"boss.wav"` when the boss appears, or `"none"` |
| `win`, `lose` | wins the level, or starts the player over |
| `over` | ends the run with the screen for a lost game, as after `when = "falls >= 3"` or when time is up |
| `shake` | shakes the view, 0.1 for a nudge to 0.5 for a heavy blow; blasts do so by themselves |
| `sends` | switches a signal on |
| `goto` | takes the player to another map, as `"cave.toml"`, or `"cave.toml#door"` to start at the object named `door` there |
| `when` | of a `[[rule]]`: `"start"`, the name of a signal, a comparison such as `"ammo <= 0"`, or a time: `"every 1"`, `"after 30"` |

On an object these happen each time it is switched on: touched, taken or destroyed. A `[[rule]]` acts each time its `when` comes true. Through `goto` and `next`, values that both maps have keep their numbers and texts, so a score or a key goes along. A door also keeps the health, and a map one comes back to through a door is as it was left. A door one arrives in does nothing until it has been left.

`goto = "#name"` jumps to the object of that name within the same map, which makes a teleporter: two doors that name each other lead there and back. Whoever stands in it goes; a `[[rule]]` moves everyone.

Comparisons can read the map's values and `health`, `collected`, `defeated`, `falls` and `seconds` since the player last started. Texts show a value as `{score}`. With `shoot = { uses = "ammo" }` every shot takes one and none are left at 0.

## Scripts

An object with `script = "hunter"` is steered by a function of that name, written in Blood, in any `.blood` file in the folder `scripts` next to the map:

```blood
namespace scripts

// Chases for four seconds, then catches its breath.
pub fn hunter(mut me: Me) {
    if me.every(6.0) { me.say("The hunter has noticed you") }
    if me.time % 5.0 < 4.0 { me.chase() }
}
```

It runs once a step for every object that names it. Scripts need [Blood](https://github.com/Blood-lang/blood) on the PATH; they are built when they change, also while the game runs, and `skull check` reports their mistakes with file and line.

| A script reads | |
|---|---|
| `me.distance`, `me.sees` | to the player, and whether nothing is in between |
| `me.health`, `me.hurt`, `me.player_health` | |
| `me.touching` | the player is against it |
| `me.grounded`, `me.swimming` | it stands on something, or is in water deep enough to swim; once the script has told it to walk or jump |
| `me.time`, `me.dt` | seconds the object has been there, and one step |
| `me.x y z`, `me.player_x y z` | places counted from where the map put the object |
| `me.memory[0..16]` | numbers it keeps from step to step |
| `me.heard("alarm")`, `me.value("score")` | signals and values of the map |
| `me.clicked`, `me.click`, `me.click_x y z` | the mouse clicked this object, or anything, and where |
| `me.dragged`, `me.boxed` | a rectangle was dragged, and this object lay under it |
| `me.number` | the number key from 1 to 9 just pressed, 0 for none |
| `me.stick_x`, `me.stick_z`, `me.jump_key`, `me.use_key`, `me.fire_key` | what the first player is steering and pressing |

| A script does | |
|---|---|
| `me.chase()`, `me.flee()`, `me.go_home()` | finding the way around walls |
| `me.go(x, z)`, `me.walk(x, z)`, `me.jump()` | |
| `me.shoot()` | at the player, with the object's `shoot` gun or the usual one |
| `me.shoot_at(x, y, z)` | at a place, hurting what has health there |
| `me.harm(x, y, z, 2)` | takes health at a place at once, from anything or the player |
| `me.nearest("enemy")` | where the nearest thing with `tag = "enemy"` is, if there is one |
| `me.count("enemy")` | how many things have that tag |
| `me.find("gate")` | where the thing with that `name` is, none once it is gone |
| `me.tell_named("gate", "open")` | a word to the script of that one thing |
| `me.tell("door", "open")`, `me.tell_at(x, y, z, "open")` | a word to every script with that tag, or to the one at a place; it gets it with `me.heard("open")` in the next step |
| `me.move_to(x, y, z)`, `me.turn(degrees)` | for platforms, doors and turrets |
| `me.push(x, y, z)` | adds speed to an object with `dynamic = true`, which only this and physics move |
| `me.label("..")` | write above the object |
| `me.color("#ff4030")`, `me.glow(2)`, `me.visible(false)` | paint the object, let it shine, hide it; for a lamp, its color, brightness and switch |
| `me.opacity(0.3)` | how solid the object looks |
| `me.write("title", "..")`, `me.text("title")` | a text of `[values]`, such as `title = "Wave 1"`, which widgets show as `{title}` |
| `me.sound("boom")`, `me.burst("sparkle", 20)`, `me.burst_at("puff", 12, x, y, z)` | a name from `[sounds]`; particles of a ready-made effect |
| `me.shake(0.3)` | shakes the view |
| `me.say("..")`, `me.send("alarm")`, `me.set("score", 0)`, `me.add("score", 1)` | |
| `me.spawn("crate")`, `me.spawn_at("crate", x, y, z)` | a copy of the `[[spawn]]` with that `id`, here or elsewhere |
| `me.die()` | counts as defeated |

`me.every(s)` is true once every `s` seconds, `me.after(s)` once after `s` seconds, and `me.random()` gives a number from 0 up to 1 that is the same in every run. Walking starts with the first order to walk, from then on the object has gravity. `maps/hunt.toml` shows four scripts.

## Spawning

`[[spawn]]` places a prefab while the game runs, for waves, supplies that come back or hazards that keep falling:

```toml
[[spawn]]
prefab = "sentry"
at = [9, 0, 3]
on = "alarm"    # wait for this signal; without it, from the start
every = 4       # another one 4 seconds after there is room
most = 3        # at once
count = 10      # in all, 0 for no end
```

The first one appears at once. Without `every`, one appears each time the signal comes on. With `id = "rock"` a script can bring one out wherever it likes; without `on` it then appears only when asked. `lasts = 5` takes one away again after five seconds. A copy is gone once everything in it that can be taken or destroyed is, and the rest of it goes with it. It takes the other keys of `[[use]]` except `repeat` and `step`.

All copies that can be there at once are made while the map loads, so mistakes show up before playing. Spawned things can `add`, `set` and `say` but not `sends`; to react to them, watch a value such as `defeated >= 10` with a `[[rule]]`. Spawned pickups do not count towards collecting everything.

## Checkpoints

`save = true` works like `say` or `add`, on an object or in a `[[rule]]`:

```toml
[[box]]
at = [12, 1, -30]
size = [4, 2, 1]
solid = false
hidden = true
save = true
say = "Checkpoint"
```

From then on the player starts over there, and the progress is written next to the first map (`arena.toml` writes `arena.save`): what was collected, defeated and switched on, crates, health and the values. The pause menu gets a "Last checkpoint" button, and a `[[button]]` with `action = "continue"` can put the same on a title screen. A save is ignored if objects were added to or removed from the map since.

## Records

```toml
[values]
score = 0

[records]
best_time = { least = "seconds" }
top = { most = "score" }

[[text]]
text = "Score {score}   Top {top}"
anchor = "top"
```

A record is kept between starts of the game, one per level, in a file next to the first map (`arena.records`). `most` is the highest the value ever was. `least` is the lowest with which the level was won. It reads a value of `[values]` or `health`, `collected`, `defeated`, `falls` or `seconds`, and texts show it by its name, with a dash until there is one. A `least` time also appears on the usual screen for winning; a run taken up from a checkpoint does not count for it. Playing together keeps no records.

## Hills

```toml
[[terrain]]
size = [160, 14, 160]
seed = 4
spread = 34
texture = "textures/grass.png"

[[model]]
file = "models/pine.glb"
at = [12, 0, -8]
ground = true
```

| Key | Meaning |
|---|---|
| `size` | width, highest hill and depth; `at` is the middle of its base |
| `seed` | another number, other hills |
| `spread` | about how far apart the hills are (22) |
| `color`, `rock` | of gentle and of steep ground |
| `texture`, `normal`, `tile` | an image, its normal map, and how far one repeat reaches (4) |
| `ground` | on any object or `[[use]]`: lifts it by the height of the land below, so `at = [x, 0, z]` stands on it |

The land is solid: walkers climb it, shots and the camera stop at it. `maps/hills.toml` is one.

## Prefabs and several files

```toml
include = ["parts/village.toml"]

[[use]]
prefab = "house"
at = [7.5, 0, -4]
rotate = -35
scale = 1.2
with = { wall = "#e0b49a" }

[[use]]
prefab = "fence"
at = [-9, 0, 7]
repeat = [19, 1, 1]
step = [1, 0, 0]
```

A prefab is written once as `[prefab.name]` with the usual tables inside it, such as `[[prefab.name.box]]`, positioned around its own zero point. It may place other prefabs with `[[prefab.name.use]]`.

| Key | Meaning |
|---|---|
| `at`, `rotate`, `scale` | where a copy goes |
| `repeat`, `step` | copies in a row or grid: how many along each axis, and how far apart |
| `with` | values for the `$name`s inside; the prefab declares them with their defaults in its own `with` |
| `name`, `parent` | name of the copy, and what it is attached to |

A signal starting with `self.` belongs to one copy, so each placed door can have its own switch. Files listed in `include` add prefabs, objects and uses, and saving one of them reloads the level. In the editor a copy moves as a whole. `maps/village.toml` shows all of it.

## Levels in rows

```toml
[[grid]]
at = [0, 0]
legend = { "#" = "wall", "o" = "coin", "P" = "hero" }
rows = [
  "#..........#",
  "#..P..oo...#",
  "############",
]
```

A `[[grid]]` draws a level with letters: each stands for a prefab of the `legend`, placed in the middle of its cell. A dot or a space stays empty. `at` is the middle of the first cell, at the top left in 2D, where rows go down, and at the far left in 3D, where the rows make a floor plan. `cell` is the size of one, 1 or `[width, height]`, and `ground = true` stands each on the land. `maps/maze.toml` is one.

## Effects

```toml
[[emitter]]
at = [0, 0.3, 0]
effect = "fire"

[[emitter]]
at = [0, 9, 0]
effect = "rain"
area = [24, 0, 24]
```

Ready-made: `fire`, `smoke`, `sparks`, `magic`, `fountain`, `rain`, `snow` and `fireflies`. Anything about them can be changed: `rate` per second, `life` in seconds, `speed`, `spread` in degrees, `direction`, `area` they start in, `gravity`, `drag`, `size` at birth and death, `color` and `fade_to`, `alpha`, and `glow` (0 covers, more adds light). An emitter attaches and moves like any object and can wait for a signal.

`texture = "fx/smoke.png"` draws each particle with your own picture, transparency and all, and `frames = [4, 4]` plays a sheet of columns and rows once over the particle's life, for explosions and flames. The picture keeps its colors unless `color` tints it.

Some happen by themselves: a sparkle when something is collected, a puff when an enemy goes or the player dies, dust after a hard landing and confetti on winning. Particles are decoration and pass through everything.

## Interface

```toml
next = "level2.toml"

[[text]]
text = "Gold {collected}/{total}"
anchor = "top"
offset = [0, 20]

[[button]]
text = "Start"
action = "start"
show = "title"

[[bar]]
value = "health"
anchor = "bottom left"
offset = [20, -20]

[[radar]]
anchor = "top right"
offset = [-20, 20]
```

`[[text]]`, `[[button]]`, `[[panel]]`, `[[bar]]` and `[[radar]]` build the interface of a game. Sizes are in pixels of a 720 pixel high window and scale with it.

| Key | Meaning |
|---|---|
| `text` | what it says; `{collected}`, `{total}`, `{falls}`, `{health}` and `{time}` are filled in |
| `anchor`, `offset` | `center` (if left out), a side such as `top` or a corner such as `bottom right`, and the distance from there |
| `value`, `max` | what a bar shows, `health` or a name from `[values]`, and how much fills it (100, health fills with the player's own) |
| `range` | how far a radar sees (30): pickups, the goal, enemies that move, other players and people to talk to, with what lies ahead up |
| `size` | `[width, height]` of a panel, bar, radar or button; a button without one fits its text |
| `scale`, `color`, `opacity` | size of the letters (3), color, and how solid a panel or text is |
| `show` | `play` (if left out), `title`, `pause`, `won`, `over` or `always` |
| `action` | of a button: `start`, `resume`, `restart`, `next`, `quit`, `volume`, `mouse`, `fullscreen`, a map file to load, or `send:name` |
| `when` | only there while this signal is on or this value of `[values]` is not 0 |

A button with `action = "send:buy"` switches the signal `buy` on for a moment, which objects, rules and scripts hear: enough for a shop or a build menu, which `when` opens and closes. In `skull sim`, `press:buy` presses it. `maps/board.toml` has two.

The usual pause menu lets a player set loudness, full screen and, where the mouse turns the view, how fast it does. The choices are kept next to the first map (`arena.options`). A menu of your own does the same with the actions `volume`, `fullscreen` and `mouse`, and shows them with `{volume}` and `{mouse}`.

A level with a button on the title screen starts there. A game gets a pause menu and a screen for winning without asking, and one for a lost run where the map has an `over`; widgets with `show = "pause"`, `"won"` or `"over"` replace them. `next` names the map that follows, and `skull check` makes sure it loads. Menus work with mouse, keyboard and gamepad.

## Sound

The engine ships no sounds. A game brings its own WAV files and says once what they are for:

```toml
music = "theme.wav"          # loops while the level runs
ambient = "forest.wav"       # a second loop under it: the sound of the place

[sounds]
jump = "sfx/jump.wav"
coin = "sfx/coin.wav"
step = "sfx/step.wav"
boom = "sfx/explosion.wav"
bang = "sfx/bang.wav"        # any further name, for objects, rules and scripts
```

The engine plays these names by itself when they are listed, and is silent otherwise:

| Name | Heard when |
|---|---|
| `jump`, `coin`, `hurt` | the player jumps, takes a pickup, touches a hazard or falls |
| `land`, `win`, `click` | an enemy is beaten, the level is won, something is clicked |
| `step`, `wade` | the player walks, or walks in water |
| `shot`, `swing`, `boom` | a gun fires, a blow swings, something explodes |
| `thud`, `splash`, `engine` | a loose body hits something, something enters water, a car runs |
| `rain` | it rains and the map names no `ambient` |

`sound` on an object takes a listed name or a file and changes what it is heard as; `"none"` keeps it quiet. `footstep` on an object is the step heard on it, for floors of wood or metal. On any other object the sound loops and is heard up to `range` units away, quieter with distance and from the side it is on. `volume` scales a sound, and M mutes.

## Textures

```toml
[[box]]
at = [0, -0.5, 0]
size = [60, 1, 60]
texture = "textures/grass.png"
tile = 3
```

`texture` names an image file relative to the map. Without `tile` every face shows it once; with `tile` it repeats every so many units. `color` tints it, `pixelated = true` keeps hard pixel edges, and transparent pixels are cut out, which is all a 2D sprite needs. Changed image files are reloaded like the map. See `maps/keep.toml` and `maps/meadow.toml`.

`normal = "textures/brick_n.png"` adds a normal map that lies where the texture does, so that light catches bumps and joints. It works with or without a texture, and expects the usual OpenGL kind, green pointing up.

## Animation

```toml
[[rect]]
player = true
texture = "textures/skull_moves.png"
frames = [7, 1]
fps = 9
clips = { idle = [0, 1], walk = [2, 5], jump = [6, 6] }   # also attack, for a strike
```

`frames` cuts a texture into columns and rows, numbered left to right and top to bottom, and `fps` sets the speed. Anything with frames loops through all of them. The player instead plays the clip for what they are doing, and in 2D turns to face the way they walk.

## Models

```toml
[[model]]
file = "models/pine.glb"
at = [2, 0, -1]
scale = 1.5
```

Models are glTF 2.0 files, as Blender and most tools export them: a single `.glb`, or a `.gltf` with its `.bin` and images next to it or written into it. `color` tints a copy and `glow` makes it shine. Node transforms, materials, vertex colors, skins, animations and the color, normal, metallic-roughness, occlusion and emissive textures are read, as are two-sided materials, see-through blending, the alpha cutoff and texture transforms. Morph targets work too, sparse ones included, with their weights animated by the clips, so faces can smile and talk. A detailed model without them gets two coarser copies while it loads, drawn when it is small on the screen, so that a crowd or a forest of them stays fast. See `maps/grove.toml`.

An animated model plays its first clip, or the one named by `animation = "Wave"`. The player plays the clip whose name fits what they do: `idle`, `walk` or `run`, `jump`, and `attack` while striking. A model that is the player needs a `hitbox` and should face +z. `maps/trail.toml` has one.

`hitbox = "mesh"` is for the things of a level that do not move: a house one can walk into, a cave, a bridge, a flight of stairs. Walkers, shots, loose things, wheels and path finding then meet its triangles instead of a box around it. Skinned and morphed models are taken as they rest, and a map may hold 200 000 such triangles, so a simpler model for walls and floors pays off.

## Lights

A `[[light]]` shines in all directions up to `range` and can move and attach like any object. Of the lamps that light something in view the 64 nearest are used, and the first 6 of those throw shadows, as the sun does. What glows lets a lamp's light through, so a lamp can sit inside a bulb or a flame. See `maps/gallery.toml`.

`cone = 40` makes it a spot with a beam that many degrees across, for torches, headlights and stage lights. It shines down unless `direction = [x, y, z]` says otherwise, and `rotate`, `spin` and whatever it is attached to turn the beam with it.

A `[[group]]` is not drawn. It is a pivot that carries whatever is attached to it, as in `maps/orrery.toml`, where a moon circles a planet that circles a sun.

In a 2D map `[[light]]` works too, for torches and caves. A map with a lamp is dim wherever none shines; `dark` under `[look]` says how dim, from 0 to 1 (0.7), and what glows stays bright. 2D lamps throw no shadows. Spots work there too, with `direction = [x, y]`.

With `mode = "2d"` you place `[[rect]]` and `[[circle]]` entries using two coordinates, and the camera takes `at` and `height`. See `maps/ledge.toml`. Y points up in both modes.

Unknown keys are errors, so a typo never fails silently.

## Code

The engine is split into packages, and the renderer and window can be replaced without touching the rest. See [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md), and [AGENTS.md](AGENTS.md) before changing something.

## Tests

```
blood test
blood bench
```
