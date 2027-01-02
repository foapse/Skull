# Command line

Everything `skull` does from a terminal.

## Use

```
skull new mygame [--2d]                    a small game to start from, with GUIDE.md for you or an AI
skull run maps/courtyard.toml              open a window, reload on save
skull edit maps/courtyard.toml             change the map with the mouse
skull run maps/courtyard.toml --no-ui      same, without the overlay
skull run maps/courtyard.toml --headless   no window, just load and report
skull shot maps/courtyard.toml out.png 2   render the frame at 2 seconds to a PNG
skull shot maps/trail.toml out.png 0 title the same with the title or pause screen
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
