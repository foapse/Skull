# Working on Skull

Rules for everyone who changes this repository, people and coding agents alike. They are not suggestions. What the owner of the repository asks for comes first. Otherwise, if you cannot follow a rule, stop and say which one and why.

## The one test

Skull gives game makers tools. The engine does the hard technical work and decides nothing about the game. Before you add anything, ask: **does the engine decide something a game should decide?** If it does, it does not go into the engine.

- **In the engine:** rendering and light, physics and collision, animation, sound, input, path finding, interface drawing, saving, networking, the editor, and general building blocks such as a walking body or a wheel. A building block does nothing until a map or script uses it.
- **Not in the engine:** finished behaviour, keys that act by themselves, and content.
- **Templates:** a finished setup such as a car or a character lives in `templates/` and uses only what any game can use. Templates come last and stay few.

Some finished behaviour is still built in: the player walks, jumps and throws things without a script, `car = true` is a ready car, and there are jump pads, ladders, a pause menu and particle presets. It leaves when scripts can do the same. Never add to it or extend it.

## What to work on

- Work on the first unticked item of [docs/ROADMAP.md](docs/ROADMAP.md). If the owner asks for something else, do that and only that.
- One item at a time. Finish it, or say why you could not.
- Never add features nobody asked for, not even small ones. Put ideas into your report.
- Never build demo games, showcase levels, characters, props or other content. A small test map for the item at hand is fine.
- Never rewrite or restyle code your task does not touch.
- Write no new tests for now. Keep the existing ones passing, and change one only when you changed the behaviour it checks on purpose.
- Ask before you add a dependency, break existing maps or scripts, or leave the roadmap.

## Before you change anything

1. Read [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md), which lists every package with its folder and job. Open only the packages your change touches.
2. Run `git status`. Others may be working in the same folder. Never discard, overwrite, stash or commit changes that are not yours.
3. Run `blood check`, so that you know the state you start from.

`blood map engine/rules --sig` prints every signature in a package. `blood show skull.rules.Game.step --callers` prints one symbol and who calls it. `*_tests.blood` next to the code shows how a package is used. `blood guide` explains the language.

## Where a change goes

| Change | Places |
|---|---|
| a new key in maps | `skull.scene` (the data), `skull.map` (reading it), `skull.world` `load.blood` (turning it into components), the page in `docs/` that covers it |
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

## Code

- Dependencies only point down. An engine package never depends on a backend.
- C is there to talk to libraries. Math and decisions stay in Blood.
- The rules give the same result on every machine and every run: no clock, no unordered containers, nothing that differs between computers. Network play depends on it.
- A file has one subject and is named after it. There is no line limit; split a file when a second subject moves in.
- Comments are rare and say why rather than what.
- Everything in the repository is in English.

## Done means checked

Build with `blood build skull.app.main --opt 2 -o skull.exe` from PowerShell or cmd. Progress comes first: check what the change can break and leave the slow checks to the end of the roadmap stage. A change is done only when every line that applies is true.

| When | Check |
|---|---|
| after every edit | `blood check` |
| always, before a commit | `blood test` passes, `blood lint` reports nothing new, the program builds |
| something can be seen | `skull shot <map> out.png`, and you looked at the picture. Add a time and `title` or `pause` for menus, `map` for the level from above |
| something moves or collides | `skull sim <map> "right 1, right+jump 0.5"` |
| the rules changed | `skull host` and `skull join` with `--script` print the same mark on every machine |
| keys, commands or behaviour changed | the page in `docs/` says so |
| a roadmap item is complete | its "done when" holds, then tick it |
| a roadmap stage is complete | every map passes `skull check` and `skull shot`, and `skull perf` on the larger maps is no slower than the new features explain |

Check without windows. Never capture the screen, take over mouse or keyboard, or stop programs you did not start.

## Git

- Commit and push in small steps, one change each, with a plain message saying what changed.
- Use a GitHub noreply address. Add no tool or AI model as author, co-author or trailer.
- Never force-push, rewrite history, or delete branches or tags. Never commit build output or large assets.

## Report

End every task with what changed, how you checked it, with numbers, and what does not work or was left out. Never say that something works if you have not run it.
