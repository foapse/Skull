# Architecture

## Layout

| Package | Folder | Holds | Host access |
|---|---|---|---|
| `skull.scene` | `engine/scene` | level data as written in a map | none |
| `skull.world` | `engine/world` | the running state: entities, parents, components, fixed time step | none |
| `skull.map` | `engine/map` | TOML maps, loading, change detection | files |
| `skull.render` | `engine/render` | meshes, camera math, lighting setup, the `Renderer` service | none |
| `skull.session` | `engine/session` | a running level: reload, input, frames | files, clock |
| `skull.wgpu` | `backends/wgpu` | `Renderer` on top of wgpu, shaders | its C library |
| `skull.window` | `backends/window` | window, input events, overlay | files, output, clock, UI |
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

## World

A level describes a starting state, and `skull.world.build` turns it into a running `World`.

- An `Entity` is a handle with a generation, so a handle to something despawned never reaches the next thing in its slot.
- Components live in `Pool`s, one per kind. A new subsystem keeps its own pool keyed by `Entity` and does not have to change the world.
- Transforms are relative to the parent. Loops are refused, and despawning takes the children along.
- Time moves in steps of 1/60 s. Rendering blends between the last two steps, and the same input gives the same result every run.

With 10,000 turning entities in chains of four, one step takes 0.2 ms and computing all world matrices takes 1.3 ms (`blood bench`). Building and uploading their meshes would cost far more and is the renderer's job to solve.

Not done yet: despawning looks at every entity, and pools of other packages are not told about it.

## Swapping parts

**Renderer.** Write a package with a `layer` for `skull.render.Renderer` and change one line in `app/main.blood`. `skull.render.Frame` is the whole contract. `Renderer.Blank` is a second implementation that only fills the background; a test uses it to run without a GPU.

**Window.** `skull.window` only turns events into `skull.session.Input` and shows pixels. Another window system is a new package doing the same, and `--headless` already runs the session with no window at all. This boundary is a function call, not a service yet.

**Map format.** `skull.map` is the only package that knows about TOML. `skull.world` builds from `skull.scene.Level`, and everything after that works on the `World`.

**GPU API.** wgpu runs on Direct3D 12, Vulkan and Metal. The backend asks for Vulkan first because that starts fastest on Windows, and falls back to whatever else is there.

## Costs of the current setup

- Every frame is read back from the GPU and handed to the UI library as an image. Rendering straight into the window is the next thing to fix before scenes get heavy.
- The whole mesh is rebuilt and uploaded when something moves.

## Size

Measured with Blood 0.0.30 on generated code, which is simpler than real code, so read the numbers as a lower bound.

| Lines | Packages | First check | Check after an edit | First dev build | Dev build after an edit |
|---|---|---|---|---|---|
| 97,000 | 102 | 2.1 s | 0.4 s | 2.8 s | 1.3 s |
| 974,000 | 502 | 17 s | 2.8 s | 28 s | 11 s |

Nothing above a million lines has been measured.

Editing a map never rebuilds anything. Editing code means a rebuild and a restart; a dev build of Skull after a one line edit takes about 3 s. Blood 0.0.30 cannot swap code into a running program on Windows, so in a large project that wait grows as in the table.
