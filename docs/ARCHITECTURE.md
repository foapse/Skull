# Architecture

## Layout

| Package | Folder | Holds | Host access |
|---|---|---|---|
| `skull.scene` | `engine/scene` | level data as written in a map | none |
| `skull.world` | `engine/world` | the running state: entities, parents, components, fixed time step | none |
| `skull.model` | `engine/model` | reads glTF models into vertex data, skeletons and clips | none |
| `skull.physics` | `engine/physics` | collisions and walking, for the player and everyone else | none |
| `skull.dynamics` | `engine/dynamics` | free boxes and balls: contacts, the solver, sleeping, floating, cars | none |
| `skull.nav` | `engine/nav` | the way around obstacles to one goal, for those who chase | none |
| `skull.script` | `engine/script` | what a script senses and may order, and running a built library of them | loads libraries |
| `skull.compiler` | `engine/compiler` | building the Blood files next to a map into that library | files, processes |
| `skull.rules` | `engine/rules` | play on top of a world: signals, values, rules, doors, spawning, driving, checkpoints, scripted objects | none |
| `skull.map` | `engine/map` | TOML maps, loading, change detection | files |
| `skull.net` | `engine/net` | games shared over the network: handshake and lockstep over TCP | network |
| `skull.input` | `engine/input` | keys, mouse and gamepad as plain data | none |
| `skull.window` | `engine/window` | the `Window` service | none |
| `skull.render` | `engine/render` | meshes, camera math, lighting setup, the `Renderer` service | none |
| `skull.audio` | `engine/audio` | the `Audio` service, WAV files, loudness by distance | none |
| `skull.text` | `engine/text` | pixel font and rectangles for overlays | none |
| `skull.assets` | `engine/assets` | images and models, loaded into the renderer and reloaded when they change | files |
| `skull.ui` | `engine/ui` | texts, buttons and panels of a game: placing, drawing, clicking, the usual menus | none |
| `skull.edit` | `engine/edit` | picking objects with the mouse and changing the map text | files |
| `skull.session` | `engine/session` | a running level: reload, camera control, frames | files, clock |
| `skull.player` | `engine/player` | the main loop, with and without a window | files, output, clock |
| `skull.win32` | `backends/win32` | `Window` on Win32 with XInput | its C library |
| `skull.wgpu` | `backends/wgpu` | `Renderer` on wgpu, shaders | its C library |
| `skull.wasapi` | `backends/wasapi` | `Audio` on WASAPI with its own mixer | its C library |
| `skull.pack` | `engine/pack` | a finished game as a folder of its own | Fs |
| `skull.app` | `app` | command line, picks the backends | all |

```
app  ->  backends  ->  engine
```

## Rules

- Dependencies only point down. An engine package never depends on a backend. A Blood package only sees what its `package.blood` lists, so this is checked by the compiler.
- Only `app` picks a backend, with `provide`.
- Data that crosses a boundary meant to be swapped is plain data. A renderer gets a `Frame` and gives back pixels.
- C is only there to talk to a library. Math and decisions stay in Blood.
- Every package states its host access with `caps`.
- A new subsystem gets its own package instead of growing an existing one.
- Tests live next to the code they test.
- A file has one subject and is named after it, so a name is enough to find things. `app/repo_tests.blood` checks that the table above is complete.

## Several players

`skull.map.load_for` puts more players into a level, and `Game.step_all` takes what each of them presses. The fields of `Game` that belong to one player are those of the one taken up; the others wait as `Pilot`s. Whatever is shared is settled with the first taken up.

Over the network every machine runs the whole game (`skull.net`): only the keys are sent, and a tick runs once the keys of all are there. This works because a step depends on nothing but the state and the keys, so keep it that way: no clock, no unordered containers and no machine-local choice may reach the rules. `Game.mark` is compared between machines to notice when it does.

## World

A level describes a starting state, and `skull.world.build` turns it into a running `World`.

- An `Entity` is a handle with a generation, so a handle to something despawned never reaches the next thing in its slot.
- Components live in `Pool`s, one per kind. A new subsystem keeps its own pool keyed by `Entity` and does not have to change the world.
- Transforms are relative to the parent. Loops are refused, and despawning takes the children along.
- Time moves in steps of 1/60 s. Rendering blends between the last two steps, and the same input gives the same result every run.

With 10,000 turning entities in chains of four, one step takes 0.2 ms and computing all world matrices takes 1.3 ms (`blood bench`).

Not done yet: despawning looks at every entity, and pools of other packages are not told about it.

## Physics

Solids are boxes, balls, upright cylinders and hilly land, which is a function from place to height that drawing and collision share (`skull.scene.Ground`). A `Walker` is an upright box that walks, falls and jumps and gets pushed out of whatever it overlaps. It does not know who steers it: the keyboard steers the player's, a map's script steers any other.

A `Space` is how a walker finds what is near. Bodies are filed in a grid of 4 unit cells: those that never move once, moving ones again at every `refresh`, which the game calls once a step. Wide ones such as floors are looked at each time. So the cost of a step follows what is close by, not the size of the level. What moves more than a unit between two refreshes can be missed until the next.

One step of one walker in a level with 10,000 still solids takes 2 µs (`blood bench`). Ten seconds of play with 100 scripted walkers chasing the player take 1.3 s and with 500, 5 s, finding their way included (`skull sim`). Crates are walkers the rules steer: they go where the player presses them and do not push each other.

Free bodies are the other kind, in `skull.dynamics`: boxes and balls with mass that turn as they are pushed. Contacts between boxes come from testing the axes of both and cutting one face by the other, and are solved one after another with impulses, twice per step and starting from what was needed last time, which is what lets a stack stand. A body that has barely moved for a while sleeps and costs next to nothing until something moving touches it. They collide with the still things of the level, with land and with each other; walkers collide with them, a tipped box as the upright box around it, and push them. Things that move without being free, such as doors and walkers a script moves, do not push them yet.

A car is a free box on four springs (`car.blood`): each wheel looks down for the ground, pushes up by how far it is in and drives, brakes and holds sideways through friction bounded by that push. Land and still boxes carry wheels, other free bodies do not yet. The wheels are not drawn. While the player drives, the rules move their unseen body along, so that the camera and chasers need no notion of a car.

300 crates and balls falling into one heap take 1 ms a step on average and 4.4 ms at worst, 600 take 3.6 ms and 16 ms (`skull perf`).

## Rules

`skull.rules.Game` is the state of play on top of a `World`, without a window and with the same result every run. Objects talk through named signals: some send one, such as a switch or a plate, others wait for it, such as a door. Neither side knows the other, so a new kind of sender or reaction touches one place.

Nothing here knows a genre. The rules have no health, weapons, enemies or winning: a game builds those from signals, values, rules and scripts.

A map extends the rules with data, not code: numbers (`[values]`), and `Does`, a list of changes, a message, music, a checkpoint or another map, attached to an object or to a condition (`[[rule]]`). A new action is a field there and a line in `Game.perform`.

A `[[spawn]]` creates nothing at run time. `skull.map` unfolds the prefab as many times as can be there at once, `skull.rules` keeps those copies absent, and sending one means resetting it to its start. So a broken prefab fails at load time, memory has a fixed bound and collision needs no updates. The price is that the number alive at once is limited (500 per block).

A checkpoint keeps only what play changed, by item position in the level (`skull.rules` `save.blood`). Restoring builds the level fresh and applies that, so the map stays the only description of the world and a save is a few hundred bytes. It does not keep things in motion: walkers and timers start as the map has them.

Chasers do not search one by one. `skull.nav.Field` is a grid of half units around the player, which holds for every floor of every cell, up to four over one another, how far it is to walk from there; each chaser heads for a lower cell, or straight at the player when nothing is in between. It is built from the same colliders walkers bump into, only while someone is near enough to care, at most twice a second or when the player has moved. Stairs and ways down are part of it. For those with a jump height a second grid is built that also leads up ledges, using the lowest jump among them.

Scripts are Blood, compiled to a shared library rather than interpreted, so they run at full speed and the compiler reports mistakes with file and line. The rules stay free of C: `Game.ask` says what one object senses, whoever drives the game runs the script (`skull.session.step`), and `Game.tell` takes back what it wants. A script keeps nothing itself; its 16 numbers live in the game, which is why reloading the library, starting over and checkpoints all work. The library is built with no capabilities, so a script cannot touch files or the network, and a trap inside it returns as an error instead of ending the game. It is not protected against a script that never returns. Building takes about a second and happens when a script changes; `skull pack` ships the built library, so players need no compiler. Loading is written for Windows.

A new behaviour is a field in `skull.scene.Logic`, its key in `skull.map`, and a list in `skull.rules` that runs each step.

## Drawing

`skull.render` turns a `World` and a camera into a `Frame`, and leaves out what the camera cannot see (`Seen`): objects outside the view whose shadow does not reach into it, and lamps that light nothing in it. The backend draws the sun's shadow map, a second and wider one when the level is larger than the first covers, and six views from each lamp that throws shadows, then the scene, then darkens corners and contacts from the depth picture (ambient occlusion, worked out at half size), adds the glow, tone maps and grades the picture as `[look]` asks. A sky, if the map has one, is drawn by direction before everything else, and water after everything solid, as a grid its own shader bends, without writing depth or casting shadows. Where there is water the solid scene is copied first, and the water reads that copy and the depth to see how deep it is.

For large levels, what rests and is out of view is left out before its matrix is worked out, what would be smaller than a pixel is dropped unless it glows, small spheres and pillars are drawn with fewer corners, and the views from a lamp draw only what it reaches. `skull perf` on 45,000 posts and balls with six lamps, 18,500 of them in view, takes 4.5 ms to build a frame and 4.4 ms to draw and read it back.

The sun's shadow is filtered by how far the surface is from what casts on it: the shadow map is first searched for what is in the way, and the blur widens with that distance. Both the search and the blur turn their taps from pixel to pixel and from frame to frame, and gathering frames evens that out.

Light that bounces is worked out in the backend, in a box of 36 by 18 by 36 units around what the camera looks at. `Frame.bounce` says where the box is and what stands in it, seen by the camera or not. Every frame those things are drawn into voxels of a quarter unit, which keep a color and which ways their surfaces face. A grid of 6,912 points, 1.5 units apart, sends 192 rays each through the voxels (`backends/wgpu/bounce.blood`), asks at each hit whether sun and lamps reach it, and adds what the points measured the frame before, which is how light bounces more than once. A point keeps the light from 36 directions and how far the next surface is in 144, and a surface blends the eight points around it, passing over those behind a wall. The rays are the same every frame, so nothing flickers. A picture drawn from nothing runs five rounds first, so that `skull shot` shows the settled light.

Unless a map fixes the exposure, a small compute pass measures every frame how bright the finished scene is (`backends/wgpu/exposure.blood`): the mean of the logarithms at 2,304 spots. A picture between dim and glaring is left at 1. Beyond that the exposure makes up part of the difference, between 0.6 and 2, and moves there over about a second of level time. The number stays on the graphics card, and a picture drawn from nothing takes it at once.

Mist (`backends/wgpu/fog.blood`) is drawn after the scene, at half size: each ray takes 40 steps through the boxes it crosses and asks at every step what of sun and lamps arrives there, against their shadow maps. The result is laid over the scene taking each pixel from where the scene is about as far off, and the smoothing over time evens out the steps. A map without mist pays nothing for it.

With a focus set, what is out of it is blurred next (`backends/wgpu/focus.blood`), at half size and in two layers: what is behind gathers from a disc as wide as its own blur and takes nothing from what is sharper, and what is in front is gathered apart, so that it spreads past its own edges.

Motion blur (`backends/wgpu/motion.blood`) needs to know how far each pixel came. For what rests that follows from its depth and where the camera was. What moves is drawn a second time with where it was a simulation step ago (`engine/render/moved.blood`). The scene is then gathered along the largest movement around each pixel. A level without it draws neither.

Edges are smoothed over time (`backends/wgpu/temporal.blood`). In 3D each frame looks through its pixels at one of eight slightly different spots, and the finished picture is gathered with what the frames before showed, before text and widgets are drawn over it. Where the camera moved, the depth says where each pixel was. What was gathered is dropped where something nearer has since left, and held close to the colors around the pixel, so that moving things leave no trail. A new map or a jump of the camera starts over, and a picture drawn from nothing takes all eight spots at once. 2D maps are drawn as they are.

## Effects

An `Emitter` is plain data in `skull.scene`, with the ready-made ones as presets. The world runs them and holds the particles, the rules throw bursts into it when something happens, and the renderer sorts what is in view into `Frame.specks`. The scatter comes from a seed in the world, so a run looks the same every time. Moving 10,000 particles takes 0.03 ms a step (`blood bench`).

## Animation

The world holds what each character is doing and since when. From that the renderer asks the model's skeleton for one matrix per joint, and the graphics card moves the vertices. A sprite sheet works the same way, with a frame in place of the matrices.

Posing 100 figures of 40 joints takes 0.5 ms (`blood bench`). A change of action fades from the old clip into the new one over 0.18 s, and and a figure is posed only while it or its shadow is in view.

The engine ships no characters, plants, buildings, textures or sounds: models come from glTF files, pictures and sprite sheets from images, and sounds from WAV files that a map lists under `[sounds]`. `[[scatter]]` is unfolded in `skull.map` like `[[use]]`, so the rest of the engine sees ordinary objects.

## Interface

A map describes widgets, `skull.ui` turns the ones of the current screen into triangles, and the session decides which screen is up and what a button does. Nothing in it needs a window, so `skull shot` can picture any screen and tests can press keys. `--no-ui` only hides the engine's own overlay, never a game's interface. The font is built in and covers ASCII.

## Editor

The editor has no format of its own. Each action rewrites the few lines of the map that it concerns, checks that the result still loads, and saves it; the usual reload then shows it. An edit that would break the map is refused, and a file that does not load is never written over. While dragging, only the running world is moved.

## Swapping parts

**Renderer.** Write a package with a `layer` for `skull.render.Renderer` and change one line in `app/main.blood`. Meshes and textures are handed over once and referred to by id; `skull.render.Frame` carries everything else. `Renderer.Blank` is a second implementation that only fills the background; a test uses it to run without a GPU.

**Window.** The same with `skull.window.Window`: open, poll into a `skull.input.Input`, capture the mouse, close. The main loop in `skull.player` knows nothing about the platform. The renderer gets the window handle and presents into it.

**Audio.** The same with `skull.audio.Audio`: load sounds under ids, play, adjust and stop voices. `Audio.Silent` is used where there is nothing to hear.

**Map format.** `skull.map` is the only package that knows about TOML. Prefabs and included files are unfolded there, so the rest of the engine only ever sees plain objects. `skull.world` builds from `skull.scene.Level`, and everything after that works on the `World`.

**GPU API.** wgpu runs on Direct3D 12, Vulkan and Metal. The backend asks for Vulkan first because that starts fastest on Windows, and falls back to whatever else is there.

## Costs of the current setup

- Textures are decoded and their smaller levels computed on the CPU while loading. A changed file is noticed within a quarter of a second.
- Model triangles are uploaded without an index buffer, and changing one model file loads all models again.
- Each shape is uploaded once and drawn instanced, in one draw call per shape and texture, or per model part. All instance data is rebuilt every frame something moves.
- Nothing behind a wall is skipped, only what is outside the view. Culling looks at every object one by one, without a grid or tree, and models and terrain have one level of detail.
- Bouncing light takes about half a millisecond a frame on an RTX 4070 Ti and 75 MB of video memory, whatever the level holds. It is not tried on weaker cards.
- Every pixel loops over all lamps in the frame, which is fine for dozens and not for thousands. The 32 nearest lamps throw shadows, each from six views of what it reaches, drawn anew every frame: 512 pixels wide up to six lamps, and 384 beyond, which then takes 113 MB of video memory. In `maps/lamps.toml` all 32 cost about 2 ms a frame more than six did.
- While a window is being dragged or resized, Windows holds the program inside its own loop and the picture stands still.

## Sound

The mixer has 64 voices at 48 kHz with a 20 ms buffer, and runs in its own thread in C because it must never wait for the game. When all voices are busy, the oldest one-off sound makes room. Mixing 10 ms with all 64 voices busy takes 0.15 ms.

## Size

Measured with Blood 0.0.30 on generated code, which is simpler than real code, so read the numbers as a lower bound.

| Lines | Packages | First check | Check after an edit | First dev build | Dev build after an edit |
|---|---|---|---|---|---|
| 97,000 | 102 | 2.1 s | 0.4 s | 2.8 s | 1.3 s |
| 974,000 | 502 | 17 s | 2.8 s | 28 s | 11 s |

Nothing above a million lines has been measured.

Editing a map never rebuilds anything. Editing code means a rebuild and a restart; a dev build of Skull after a one line edit takes about 3 s. Blood 0.0.30 cannot swap code into a running program on Windows, so in a large project that wait grows as in the table.
