<div align="center">

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/images/logo-dark.svg">
  <img src="docs/images/logo-light.svg" alt="Skull" width="360">
</picture>

**A code-first 2D and 3D game engine written in Blood.**

[Documentation](#documentation) · [Roadmap](docs/ROADMAP.md) · [Architecture](docs/ARCHITECTURE.md)

</div>

![Four scenes rendered by Skull: a village at dusk, hills under a cloudy sky, lamps on metal spheres and a pool of water](docs/images/showcase.jpg)

Levels are text files and behaviour is code. Save either one and the running game shows the change. There is an editor for when a mouse is quicker, and everything also works without a window, so a script, a build server or an AI agent can make a level, play it and look at the result.

> [!NOTE]
> Skull is at an early stage. It runs on Windows only, and the map format and script API change without notice. Some behaviour that belongs in games is still built into the engine. The [roadmap](docs/ROADMAP.md) says what comes next.

## Features

- **Live reload.** Maps, scripts, textures and models are picked up while the game runs.
- **Rendering.** Soft shadows from the sun and from lamps, bounced light, volumetric fog, depth of field, motion blur, ambient occlusion, screen-space reflections, bloom, sky with clouds and a day cycle, rain, snow, water and particles, on [wgpu](https://github.com/gfx-rs/wgpu-native).
- **Models and animation.** glTF 2.0 with skins, clips and morph targets. Detailed models get coarser copies for the distance.
- **Physics.** Rigid bodies that stack, hinge and float, walking on triangle meshes, and path finding.
- **Scripts.** Written in Blood and compiled to native code, not interpreted.
- **2D.** The same maps and tools, with sprites, sprite sheets, lamps and parallax.
- **Editor.** Place, move and inspect objects. It writes straight into the map file and keeps no format of its own.
- **Multiplayer.** Up to eight players in lockstep over TCP.
- **Headless tools.** Render a picture, play a sequence of keys, check a map for mistakes or measure frame times from the command line.

## Quick start

You need Windows, [Blood](https://github.com/anomalyco/blood) 0.0.30, Clang, the MSVC build tools and the Windows SDK. Run this from PowerShell; the first build downloads wgpu.

```powershell
git clone https://github.com/tometosauce/Skull
cd Skull
blood build skull.app.main --opt 2 -o skull.exe
.\skull.exe new ..\mygame
.\skull.exe run ..\mygame\main.toml
```

Keep the window open and edit `main.toml`.

## A level and a script

```toml
[[box]]
at = [0, -0.5, 0]
size = [30, 1, 30]

[[box]]
player = true
at = [0, 0.9, 0]
size = [0.6, 1.8, 0.6]

[[box]]
at = [2, 0.5, -2]
size = [1, 1, 1]
dynamic = true

[[light]]
at = [0, 2.5, -7]
color = "#ffb45e"
script = "porch"
```

```blood
// scripts/porch.blood
namespace scripts

// The lamp comes on when the player gets near.
pub fn porch(mut me: Me) {
    me.visible(me.distance < 4.0)
}
```

## Documentation

| Page | Covers |
|---|---|
| [Maps](docs/maps.md) | the level format, sky and look, prefabs, grids, terrain |
| [Gameplay](docs/gameplay.md) | cameras, signals, physics, rules, checkpoints, cutscenes, multiplayer |
| [Scripting](docs/scripting.md) | what a script can sense and do |
| [Graphics](docs/graphics.md) | lights, particles, textures, animation, models |
| [Interface and sound](docs/interface-and-sound.md) | menus, HUD, music and effects |
| [Editor](docs/editor.md) | controls and workflow |
| [Command line](docs/command-line.md) | every `skull` command |
| [Architecture](docs/ARCHITECTURE.md) | packages, dependencies, how to swap a backend |

The example levels in [maps/](maps) each show a part of the engine.

## Contributing

Read [AGENTS.md](AGENTS.md) first. It holds the rules for people and coding agents alike, and the [roadmap](docs/ROADMAP.md) says which work is open. Before a commit:

```
blood check
blood test
blood lint
```
