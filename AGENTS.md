# Working on Skull

For people and coding agents who change this repository.

## Direction

Skull gives game makers tools, as Unreal does. The engine does the hard technical work and decides nothing about the game. The test for any change: does the engine decide something a game should decide? Then it does not belong in the engine.

- **In the engine:** rendering and light, physics and collision, animation, sound, input, path finding, interface drawing, saving, networking, the editor, and general building blocks such as a walking body or a wheel. A building block does nothing until a map or script uses it.
- **Not in the engine:** finished behaviour, keys that act by themselves, and content.
- **Templates:** a finished setup such as a car or a character lives in `templates/` and uses only what any game can use. Templates come after the engine and stay few.

Much finished behaviour is still built in: the player walks, jumps and throws things without a script, `drive` is a ready car, and there are jump pads, ladders, a pause menu and particle presets. It moves out once scripts can do the same. Do not add more of it.

## Order of work

1. Light and graphics toward photorealism, indirect (bounced) light first.
2. Scripts that can do what games need: read every key, move the camera, apply forces, cast rays.
3. Take the finished behaviour out, the car first: wheels stay as a building block.
4. Large worlds: streaming and terrain detail.

Work on the first open item only. Tell the user about other ideas instead of building them. Do not make demo games. Write no new tests for now; keep the existing ones passing.

## Find your way

- [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) lists every package with its folder and job. Start there and open only the packages your change touches.
- `blood map engine/rules --sig` prints every signature in a package, so you need not read its files to use it.
- `blood show skull.rules.Game.step --callers` prints one symbol and who calls it.
- `*_tests.blood` next to the code shows how each package is used.

## Check your work

| Command | When |
|---|---|
| `blood check` | after every edit, it takes a fraction of a second |
| `blood test` and `blood lint` | before a commit |
| `skull shot <map> out.png` | for anything visible, then look at the picture; add a time and `title` or `pause` for menus, `map` for the whole level from above |
| `skull sim <map> "right 1, right+jump 0.5"` | for anything that moves or collides |
| `skull perf <map>` | for anything that costs time per step or frame |

Build with `blood build skull.app.main --opt 2 -o skull.exe` from PowerShell or cmd. `blood guide` explains the language.

## Where a change goes

| Change | Places |
|---|---|
| a new key in maps | `skull.scene` (the data), `skull.map` (reading it), `skull.world` `load.blood` (turning it into components), the table in the README |
| something about particles | `skull.scene` `emitter.blood` and `skull.world` `effects.blood`; no new presets |
| a way to reuse things across maps | `skull.map` `prefab.blood` and `include.blood` |
| something the editor should do | `skull.edit`; it changes the map text and never keeps its own state of the level |
| a new kind of component | a `Pool` in the package that owns the behaviour |
| a new action maps can take | `skull.scene` `rule.blood`, `skull.map` `rules.blood`, `perform` in `skull.rules` `custom.blood` |
| something only one game needs | a script in `scripts` next to its map, not the engine |
| a finished setup such as a car | `templates/`, never the engine |
| something more scripts can sense or do | `skull.script` `sdk.blood` and `host.blood`, then `skull.rules` `minds.blood` |
| a new building block maps and scripts use | `skull.scene` `logic.blood` (the data), `skull.map` `logic.blood` (the key), a list in `skull.rules` that runs each step |
| another renderer or window | a new package under `backends/`, one line in `app/main.blood` |
| a new subsystem | a new package under `engine/`, a row in the architecture document |

## Rules

- Dependencies only point down. Engine packages never depend on a backend.
- C is there to talk to libraries. Math and decisions stay in Blood.
- The engine ships no ready-made behaviour, characters, plants or buildings. Games bring their own models and pictures.
- Everything in the repository is in English.
- Comments are rare, in English, and say why rather than what.
- A file has one subject and is named after it. There is no line limit; split a file when a second subject moves in. A test checks that every package is listed in the architecture document.
