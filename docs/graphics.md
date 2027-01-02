# Graphics

Lights, particles, textures, animation and models.

## Lights

A `[[light]]` shines in all directions up to `range` and can move and attach like any object. Of the lamps that light something in view the 64 nearest are used, and the first 32 of those throw shadows, as the sun does. What glows lets a lamp's light through, so a lamp can sit inside a bulb or a flame. See `maps/gallery.toml`.

`cone = 40` makes it a spot with a beam that many degrees across, for torches, headlights and stage lights. It shines down unless `direction = [x, y, z]` says otherwise, and `rotate`, `spin` and whatever it is attached to turn the beam with it.

A `[[group]]` is not drawn. It is a pivot that carries whatever is attached to it, as in `maps/orrery.toml`, where a moon circles a planet that circles a sun.

In a 2D map `[[light]]` works too, for torches and caves. A map with a lamp is dim wherever none shines; `dark` under `[look]` says how dim, from 0 to 1 (0.7), and what glows stays bright. 2D lamps throw no shadows. Spots work there too, with `direction = [x, y]`.

## Shadows

A shadow of the sun is sharp where the thing that casts it touches the ground and grows softer the farther it falls, so that the foot of a post is crisp and its tip is blurred. Lamp shadows have a soft edge that widens with the distance from the lamp. There is nothing to set. `maps/shadows.toml` shows the sun, `maps/lamps.toml` thirty-two lamps.

## Indirect light

In 3D, light bounces. A sunlit red wall tints the floor beside it, a room gets its light through the window, and what glows lights what stands around it. Nothing is prepared beforehand: it is worked out while the game runs, so moving a wall or a lamp changes it at once. `maps/bounce.toml` shows both.

`indirect` under `[look]` says how much of it counts: 1 as it is, more to brighten dim rooms, up to 4, and 0 to switch it off, which lights every surface from the open sky as if nothing stood around it.

It reaches about 18 units to each side of what the camera looks at, and beyond that surfaces are lit from the sky. Animated figures receive it but do not block or reflect it, and walls thinner than a quarter of a unit can let some of it through.

## Fog

```toml
[[fog]]
at = [0, 2, 0]
size = [12, 4, 8]
density = 0.2
color = "#c8d4ff"
```

A `[[fog]]` is a box of mist in a 3D map. Sun, lamps and the light from all around show in it, so there are shafts where light falls through a window or between posts, halos around lamps and the cones of spots. It thins out toward its sides and does not turn, but moves and attaches like any object.

`size` is how large the box is (8 by 3 by 8 if left out), `density` how much of what lies behind it is lost with each unit (0.15, up to 4), and `color` what it throws back, white unless said otherwise. Boxes may overlap. Of those in view the 8 nearest are drawn. `maps/fog.toml` shows it.

## Brightness

In 3D the picture adapts like an eye. In a dark room it slowly opens up, and stepping out into the sun it closes down again, both within about a second. A picture of ordinary brightness is left exactly as it is, and the correction only goes part of the way, so a night still looks like one.

`exposure` under `[look]` fixes the brightness instead: 1 is the picture as it is, up to 4. Left out, or at 0, it adapts. 2D maps do not adapt.

## Edges

In 3D, edges are smoothed over several frames, so thin posts and distant outlines hold still. There is nothing to set. What has just come out from behind something is a little rougher for a few frames.

## Depth of field

```toml
[look]
focus = 9
aperture = 1.5
```

`focus` is the distance from the camera that is sharp, in units. What is nearer or farther blurs, the more the farther it is from there, and small bright things in the distance turn into discs. `aperture` says how strongly (1, up to 4). Left out, or with `focus = 0`, everything is sharp. It is for 3D maps. `maps/focus.toml` shows it.

Glass, water and particles blur as much as what lies behind them.

## Motion blur

`motion_blur` under `[look]` smears what moves along its way, and everything when the camera moves: 0.5 looks like film, 1 smears over the whole way since the picture before, and 0, the default, keeps everything crisp. It is for 3D maps. `maps/blur.toml` shows it.

A walking figure is smeared as a whole, not limb by limb. Water, glass and particles are not smeared on their own.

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

Dust after a hard landing and splashes happen by themselves. Particles are decoration and pass through everything.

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

Further maps say how a surface takes light, each laid like the texture and each usable without one. They are the ones glTF has, so what a modelling or painting tool exports for a model also fits a box. `maps/materials.toml` shows them.

| Key | What the image holds |
|---|---|
| `metal_rough` | roughness in green and metal in blue, multiplied with `roughness` and `metallic`, so set those to 1 to take the image as it is; 3D |
| `occlusion` | in red, how much of the light from all around gets in: dark in grooves; 3D |
| `emission` | the light the surface gives off; `glow` says how strongly, 1 if left out |

## Animation

```toml
[[rect]]
player = true
texture = "textures/skull_moves.png"
frames = [7, 1]
fps = 9
clips = { idle = [0, 1], walk = [2, 5], jump = [6, 6] }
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

An animated model plays its first clip, or the one named by `animation = "Wave"`. The player plays the clip whose name fits what they do: `idle`, `walk` or `run`, `jump`. A model that is the player needs a `hitbox` and should face +z. `maps/trail.toml` has one.

`hitbox = "mesh"` is for the things of a level that do not move: a house one can walk into, a cave, a bridge, a flight of stairs. Walkers, loose things, wheels and path finding then meet its triangles instead of a box around it. Skinned and morphed models are taken as they rest, and a map may hold 200 000 such triangles, so a simpler model for walls and floors pays off.
