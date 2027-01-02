# Maps

A level is a TOML file. A running engine picks up every save.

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

In 3D, shapes also take `roughness` from 0 (glossy) to 1 (dull, 0.6 if left out) and `metallic` from 0 to 1. Images can say both for every spot, and where a surface is shaded or gives off light; see [graphics](graphics.md#textures). Glossy floors and metal mirror what is on screen around them. In 2D and 3D, `glow` makes a surface shine by itself and bloom.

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
exposure = 0      # 0 adapts to what is seen, in 3D; up to 4 fixes the brightness, 1 as it is
bloom = 1.0       # how strongly bright things glow, 0 to 4
saturation = 1.0  # 0 for grey, up to 2
contrast = 1.0    # up to 2
tint = "#ffffff"  # colors are multiplied by this
vignette = 0.0    # darker corners, 0 to 1
outline = 0.0     # lines along the edges of things as in a comic, 0 to 1; 3D
dark = 0.0        # how dark a 2D map is away from its lamps, 0 to 1
indirect = 1.0    # light that bounces off things, 0 for none; 3D
rays = 0.0        # shafts of light from the sun of a [sky], 0 to 1; 3D
focus = 0.0       # this far from the camera is sharp and the rest blurs, 0 for all sharp; 3D
aperture = 1.0    # how strongly what is out of focus blurs, up to 4; 3D
motion_blur = 0.0 # what moves is smeared along its way, 0 to 1; 3D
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

With `mode = "2d"` you place `[[rect]]` and `[[circle]]` entries using two coordinates, and the camera takes `at` and `height`. See `maps/ledge.toml`. Y points up in both modes.

Unknown keys are errors, so a typo never fails silently.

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
