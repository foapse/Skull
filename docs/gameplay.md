# Gameplay

What makes a map playable: the player, signals, values, rules, physics and play over the network.

## Playing

Give one object `player = true` and the level can be played: WASD or the arrows walk, space or the gamepad's A button jumps, R restarts, E or the X button gets into a car. In 2D, up jumps too. `maps/hop.toml` is a 2D example and `maps/trail.toml` a 3D one. A map without a player is a scene: scripts, rules, signals and physics still run in it, and what the camera looks at counts as where the player is.

| Key | Meaning |
|---|---|
| `player` | the object you control, one per map |
| `speed`, `jump` | of the player: units per second (6) and jump height (2.2) |
| `jumps` | how often the player can jump before landing again: 2 for a double jump (1) |
| `dash` | how far the player dashes with Shift or the gamepad's B button, once per flight (0, none) |
| `wall_jump` | `true` lets the player slide down a wall they push against and jump off it, to climb between two walls |
| `solid` | `false` lets the player pass through |
| `slippery` | `true` makes a box or rect icy: whoever walks on it is slow to get going and to stop |
| `hitbox` | size used for collisions instead of the shape's own; a model is solid only if it has one. `"mesh"` takes the shape of a model that stands still |

In 2D, a `rect` with `rotate` is a ramp; up to about 45 degrees it can be walked up and stood on.

`follow = true` under `[camera]` keeps the player in view, and `watch = "name"` follows the object of that name instead. Saving the map while playing keeps the player where they are, unless their start was moved.

Whoever falls out of the level is put back at the start. The engine has no built-in health, weapons, enemies or winning: a game says what happens with signals, values, rules and scripts.

`skull sim` walks along the world's axes, whatever the view. It takes commands separated by commas: `left`, `right`, `forward`, `back`, `jump`, `dash`, `fire`, `use` and `wait`, joined with `+`, each followed by seconds. A third argument saves a picture of where it ended up.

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

## Doors, switches and crates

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

[[box]]
at = [-3, 0.5, -1]
push = true
```

Objects talk through signals with names you choose. A signal is on when everything that sends it is, so two plates with the same name both have to be pressed.

| Key | Meaning |
|---|---|
| `sends` | the signal this object switches on when touched |
| `hold`, `toggle` | on only while touched, or switched over by each touch; otherwise it stays on |
| `on` | the signal this object waits for, together with one of the next three |
| `slide`, `time` | moves by this offset while the signal is on, in `time` seconds (0.6) |
| `appear`, `vanish` | is only there, or is gone, while the signal is on |
| `shatter` | `true` on a box: it breaks into rubble when the signal comes, or without `on` when its script says `me.die()` |
| `hidden` | never drawn: trigger zones (with `solid = false`) and invisible walls |
| `after`, `every` | the signal is switched by time instead of touch: on after so many seconds, or on and off in turns |
| `push` | can be shoved by walking into it, at `speed` (2.5), and falls; it presses switches too |
| `fly` | `true` lets its script move it straight through the air, up and down too |

`label = "Mara"` writes a name above anything. `maps/vault.toml` has a crate, a plate and a gate.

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

`dynamic = true` makes a box or sphere a free body: it falls, tumbles, stacks, rolls, floats in water and can be stood on. Walking into it pushes it, the lighter the faster. E picks up what weighs 60 or less and lets it go again; fire throws it. What falls out of the level starts over.

| Key | Meaning |
|---|---|
| `mass` | weight; without it, by size (a box of one unit weighs 5) |
| `bounce` | how much of a hard fall comes back, 0 to 1 (0.1) |
| `friction` | how much it grips, 0 for ice (0.6) |

In 2D, `rect` and `circle` do the same and stay in their plane (`maps/stack.toml`). Not together with anything else that moves the object, such as `move`, `spin` or `parent`. Stacks placed in a map should sit flush. `maps/tumble.toml` has a pyramid, a wall, balls and logs in a pool.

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

## Cars

```toml
[[box]]
car = true
at = [4, 0.85, 6]
size = [1.8, 0.9, 3.8]
color = "#d04838"
```

A box or model with `car = true` stands on four sprung wheels, which are felt but not drawn. Walk up to it and press E to get in, E again to get out; W and S give gas and brake or reverse, A and D steer and space pulls the handbrake. It drives over hills, jumps off edges, shoves free bodies and gets back on its wheels if it lands on its roof. In third person the view follows where it goes. A model that is a car needs a `hitbox`.

| Key | Meaning |
|---|---|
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

## Values and rules

A map keeps numbers of its own and says what happens when something comes about, so a counter or a key needs no code.

```toml
[values]
score = 0

[[sphere]]
at = [4, 0.5, 0]
solid = false
add = { score = 100 }
say = "Found it"

[[rule]]
when = "score >= 500"
sends = "bridge"
say = "The bridge is down"
```

| Key | Meaning |
|---|---|
| `add`, `set` | change values |
| `say` | shows a line of text for a few seconds |
| `music` | changes the music, one tune fading into the other: `"cave.wav"` on entering a cave, or `"none"` |
| `shake` | shakes the view, 0.1 for a nudge to 0.5 for a heavy blow |
| `sends` | switches a signal on |
| `goto` | takes the player to another map, as `"cave.toml"`, or `"cave.toml#door"` to start at the object named `door` there |
| `when` | of a `[[rule]]`: `"start"`, the name of a signal, a comparison such as `"score <= 0"`, or a time: `"every 1"`, `"after 30"` |

On an object these happen each time it is switched on: touched or clicked. A `[[rule]]` acts each time its `when` comes true. Through `goto`, values that both maps have keep their numbers and texts, so a score or a key goes along, and a map one comes back to through a door is as it was left. A door one arrives in does nothing until it has been left.

`goto = "#name"` jumps to the object of that name within the same map, which makes a teleporter: two doors that name each other lead there and back. Whoever stands in it goes; a `[[rule]]` moves everyone.

Comparisons can read the map's values and `seconds`, the time played. Texts show a value as `{score}`.

## Spawning

`[[spawn]]` places a prefab while the game runs, for waves, things that come back or rocks that keep falling:

```toml
[[spawn]]
prefab = "rock"
at = [9, 0, 3]
on = "alarm"    # wait for this signal; without it, from the start
every = 4       # another one 4 seconds after there is room
most = 3        # at once
count = 10      # in all, 0 for no end
```

The first one appears at once. Without `every`, one appears each time the signal comes on. With `id = "rock"` a script can bring one out wherever it likes; without `on` it then appears only when asked. `lasts = 5` takes one away again after five seconds. A copy is gone once everything in it that has a script or `shatter` is, and the rest of it goes with it. It takes the other keys of `[[use]]` except `repeat` and `step`.

All copies that can be there at once are made while the map loads, so mistakes show up before playing. Spawned things can `add`, `set` and `say` but not `sends`; to react to them, watch a value with a `[[rule]]`.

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

From then on the player starts over there, and the progress is written next to the first map (`arena.toml` writes `arena.save`): what is gone and switched on, crates and the values. The pause menu gets a "Last checkpoint" button, and a `[[button]]` with `action = "continue"` can put the same on a title screen. A save is ignored if objects were added to or removed from the map since.

## Cutscenes

```toml
[[cutscene]]
path = [[30, 12, 30], [0, 9, 26], [0, 3, 12]]
look = [0, 1, 0]
seconds = 7
say = "The valley"
```

The camera flies through `path`, looking at `look`, which is one point or a list of them to pass along as well. Meanwhile the game waits, the screen gets black bars and `say` is written under the picture. `on` is `"start"` (the default) or a signal; each plays once, and E, space or fire cut it short. 3D only.

## Together

Up to eight can play a level over the network. One hosts, the others join; each needs the same map files.

```
skull host maps/valley.toml --players 3
skull join maps/valley.toml 192.168.0.4
```

The host listens on port 27315 (`--port` changes it); over the internet that port has to be forwarded. Everyone gets their own color, and whoever falls out of the level starts again without setting the others back. Nothing in a map has to be written for it.

Only key presses travel: each machine computes the whole game. With `--script "right 1, jump 0.2"` both commands run without a window and print where everyone ended up, which is how to test it. Saving, restarting and reloading a changed map are off while playing together.
