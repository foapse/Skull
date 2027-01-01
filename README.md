# Skull

A small code-first game engine written in [Blood](https://github.com/anomalyco/blood). Maps are TOML files, and a running engine picks up changes as soon as you save.

This is an early start. It draws static 2D and 3D scenes and runs on Windows only for now. Linux and macOS come later.

## Build

You need Blood 0.0.30, Clang, the MSVC build tools and the Windows SDK.

```
blood build skull.main --opt 2 -o skull.exe
```

## Use

```
skull run maps/yard.toml              open a window, reload on save
skull run maps/yard.toml --headless   same, without a window
skull shot maps/yard.toml out.png     render one frame to a PNG
skull check maps/yard.toml            validate a map
```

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

[[sphere]]
at = [2, 1, 0]
radius = 1
color = "#d9d4c7"
```

With `mode = "2d"` you place `[[rect]]` and `[[circle]]` entries using two coordinates, and the camera takes `at` and `height`. See `maps/ledge.toml`. Y points up in both modes.

Unknown keys are errors, so a typo never fails silently.

## Tests

```
blood test skull
```
