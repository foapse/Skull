# Scripting

Behaviour of your own, written in Blood.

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

It runs once a step for every object that names it. Scripts need [Blood](https://github.com/anomalyco/blood) on the PATH; they are built when they change, also while the game runs, and `skull check` reports their mistakes with file and line.

| A script reads | |
|---|---|
| `me.distance`, `me.sees` | to the player, and whether nothing is in between |
| `me.touching` | the player is against it |
| `me.grounded`, `me.swimming` | it stands on something, or is in water deep enough to swim; once the script has told it to walk or jump |
| `me.time`, `me.dt` | seconds the object has been there, and one step |
| `me.x y z`, `me.player_x y z` | places counted from where the map put the object |
| `me.memory[0..16]` | numbers it keeps from step to step |
| `me.heard("alarm")`, `me.value("score")` | signals and values of the map |
| `me.clicked`, `me.click`, `me.click_x y z` | the mouse clicked this object, or anything, and where |
| `me.dragged`, `me.boxed` | a rectangle was dragged, and this object lay under it |
| `me.number` | the number key from 1 to 9 just pressed, 0 for none |
| `me.stick_x`, `me.stick_z`, `me.jump_key`, `me.use_key`, `me.fire_key` | what the first player is steering and pressing, by the keys of the map |
| `me.key("w")`, `me.pressed("space")` | a key of the first player is held, or went down since the step before: `a` to `z`, `0` to `9`, `space`, `shift`, `control`, `alt`, `tab`, `enter`, `backspace`, `delete`, `home`, `left`, `up`, `right`, `down`, `f1` to `f12`; Escape belongs to the menus |
| `me.button("left")`, `me.button_pressed("right")` | a mouse button: `left`, `right`, `middle` |
| `me.mouse_x`, `me.mouse_y`, `me.mouse_dx`, `me.mouse_dy`, `me.wheel` | where the pointer is, from 0 to 1 across and down the picture; how far the mouse moved and the wheel turned since the step before |
| `me.pad("a")`, `me.pad_pressed("start")` | a button of the gamepad: `a`, `b`, `x`, `y`, `up`, `down`, `left`, `right`, `lb`, `rb`, `lstick`, `rstick`, `start`, `back` |
| `me.pad_left_x y`, `me.pad_right_x y`, `me.pad_left_trigger`, `me.pad_right_trigger` | the sticks, from -1 to 1 with up as y, and the triggers |

| A script does | |
|---|---|
| `me.chase()`, `me.flee()`, `me.go_home()` | finding the way around walls |
| `me.go(x, z)`, `me.walk(x, z)`, `me.jump()` | |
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
| `me.camera(x, y, z)`, `me.look_at(x, y, z)` | places the camera and points it; it stays until moved or given back |
| `me.look(yaw, pitch)` | turns the camera, in degrees: `yaw` 0 looks toward -z and grows to the right, `pitch` above 0 looks up |
| `me.fov(70)`, `me.grab_mouse(true)`, `me.camera_back()` | the field of view; hold the mouse in the window; give the camera back to the map |
| `me.say("..")`, `me.send("alarm")`, `me.set("score", 0)`, `me.add("score", 1)` | |
| `me.spawn("crate")`, `me.spawn_at("crate", x, y, z)` | a copy of the `[[spawn]]` with that `id`, here or elsewhere |
| `me.die()` | it is gone, and its signal is on; what has `shatter` leaves rubble |

`me.every(s)` is true once every `s` seconds, `me.after(s)` once after `s` seconds, and `me.random()` gives a number from 0 up to 1 that is the same in every run. Walking starts with the first order to walk, from then on the object has gravity. `maps/hunt.toml` shows four scripts.
