# Roadmap

The goal is an engine that gives game makers professional tools and decides nothing about their game.

Items are done from top to bottom, one at a time. Only the owner of the repository reorders, adds or drops them. A box is ticked when its "done when" holds and has been checked as [AGENTS.md](../AGENTS.md) describes. A small test map that shows an item is part of the work, a game is not.

## 1. Light and graphics

- [x] **Indirect light**, computed while the game runs, with no baking step.
  Done when a white floor next to a sunlit red wall turns reddish, a room with one window gets darker away from it, moving a lamp or a wall changes the light at once, and `skull perf maps/village.toml` stays under 8 ms a frame.
- [x] **Temporal anti-aliasing.**
  Done when thin posts and distant edges hold still under a still camera and moving things leave no trails.
- [ ] **Automatic exposure.**
  Done when the picture adapts over about a second on the way from a dark room into sunlight, and `[look]` can fix it to one value.
- [ ] **Soft shadows from many lamps.**
  Done when sun shadows soften with the distance from what casts them and 32 lamps throw shadows within the frame budget.
- [ ] **Materials on shapes.**
  Done when a box takes the same roughness, metallic, occlusion and emission textures as a glTF model.
- [ ] **Volumetric fog.**
  Done when fog can be placed in a level and lamps and the sun draw visible shafts through it.
- [ ] **Depth of field and motion blur**, off unless `[look]` asks.

## 2. Scripts that can run a game

- [ ] Read every key, mouse button, mouse movement and gamepad control.
- [ ] Place and turn the camera and set its field of view.
- [ ] Cast rays and ask what lies within a shape.
- [ ] Set velocities and apply forces to free bodies and walkers.
- [ ] Draw text and shapes on the screen.

Done when a first-person and a third-person character, with camera, walking and jumping, are written entirely as scripts.

## 3. Building blocks instead of finished behaviour

- [ ] **Wheels** that go on any free body and are driven by a script. `car = true` and its built-in controls are gone.
- [ ] **Possession:** camera and input go to whatever object a script names.
- [ ] The walking body moves only when a script steers it.
- [ ] Carrying, throwing, walking to a click, pushing, launch pads, ladders, the pause menu and particle presets leave the engine or become building blocks that do nothing by themselves.

Done when `player = true` does nothing until a script does something with it.

## 4. Large worlds

- [ ] A spatial index for drawing, so that cost follows what is in view.
- [ ] Levels of detail for terrain.
- [ ] Skipping what is hidden behind other things.
- [ ] Loading and unloading parts of a level while playing.

Done when a level of 4 by 4 km with 100,000 objects holds 60 frames a second.

## 5. Animation

- [ ] Blending and state machines that a script controls.
- [ ] Ragdolls.
- [ ] Feet that meet the ground.

## 6. Editor

- [ ] Editing materials and lights with a live preview.
- [ ] Sculpting and painting terrain.
- [ ] A profiler that shows where a frame goes.

## 7. Platforms

- [ ] Linux.
- [ ] macOS.
- [ ] Web browser.

## 8. Templates

Starting points in `templates/` that use only what any game can use: first person, third person, top down, 2D and vehicle.
