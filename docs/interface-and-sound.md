# Interface and sound

What is drawn over the game and what is heard.

## Interface

```toml
[[text]]
text = "Score {score}"
anchor = "top"
offset = [0, 20]

[[button]]
text = "Start"
action = "start"
show = "title"

[[bar]]
value = "fuel"
anchor = "bottom left"
offset = [20, -20]

[values]
score = 0
fuel = 100
```

`[[text]]`, `[[button]]`, `[[panel]]` and `[[bar]]` build the interface of a game. Sizes are in pixels of a 720 pixel high window and scale with it.

| Key | Meaning |
|---|---|
| `text` | what it says; `{time}` and the map's values such as `{score}` are filled in |
| `anchor`, `offset` | `center` (if left out), a side such as `top` or a corner such as `bottom right`, and the distance from there |
| `value`, `max` | what a bar shows, a name from `[values]`, and how much fills it (100) |
| `size` | `[width, height]` of a panel, bar or button; a button without one fits its text |
| `scale`, `color`, `opacity` | size of the letters (3), color, and how solid a panel or text is |
| `show` | `play` (if left out), `title`, `pause` or `always` |
| `action` | of a button: `start`, `resume`, `restart`, `continue`, `quit`, `volume`, `mouse`, `fullscreen`, a map file to load, or `send:name` |
| `when` | only there while this signal is on or this value of `[values]` is not 0 |

A button with `action = "send:buy"` switches the signal `buy` on for a moment, which objects, rules and scripts hear: enough for a shop or a build menu, which `when` opens and closes. In `skull sim`, `press:buy` presses it. `maps/board.toml` has two.

The usual pause menu lets a player set loudness, full screen and, where the mouse turns the view, how fast it does. The choices are kept next to the first map (`arena.options`). A menu of your own does the same with the actions `volume`, `fullscreen` and `mouse`, and shows them with `{volume}` and `{mouse}`.

A level with a button on the title screen starts there. A game gets a pause menu without asking; widgets with `show = "pause"` replace it. Menus work with mouse, keyboard and gamepad.

## Sound

The engine ships no sounds. A game brings its own WAV files and says once what they are for:

```toml
music = "theme.wav"          # loops while the level runs
ambient = "forest.wav"       # a second loop under it: the sound of the place

[sounds]
jump = "sfx/jump.wav"
step = "sfx/step.wav"
thud = "sfx/thud.wav"
bang = "sfx/bang.wav"        # any further name, for objects, rules and scripts
```

The engine plays these names by itself when they are listed, and is silent otherwise:

| Name | Heard when |
|---|---|
| `jump`, `fall` | the player jumps, or falls out of the level |
| `click` | something is clicked |
| `step`, `wade` | the player walks, or walks in water |
| `thud`, `splash`, `engine` | a loose body hits something, something enters water, a car runs |
| `rain` | it rains and the map names no `ambient` |

`sound` on an object takes a listed name or a file and changes what it is heard as; `"none"` keeps it quiet. `footstep` on an object is the step heard on it, for floors of wood or metal. On any other object the sound loops and is heard up to `range` units away, quieter with distance and from the side it is on. `volume` scales a sound, and M mutes.
