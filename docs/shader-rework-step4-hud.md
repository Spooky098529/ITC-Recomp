# Step 4: the HUD and UI movies

Notes for `docs/shader-rework.md`'s step 4, the HUD and UI system
(`--scene_ui_draws`, off by default). The plan's own text stays there.

## What moved

- The UI movies' quads (`ui_movies::RecordQuad`'s callers: pictures and
  primitives, the mirror quad, the rival logo), from the quad recorder in
  `hooks/ui_movies.cpp`.
- The font's glyphs (`Font::DrawPass`, `hooks/strings_and_font.cpp`'s
  `DrawPassOurs`, vertices from `strings_and_font/font.cpp`'s
  `FontDrawVertices`).

Each run of them in one render queue bucket becomes one list of ours, its
marker a chunk handed to the render queue at that bucket and key where the
first of them would have gone. The vertices are the game's, built on the
CPU every frame in the 1280x720 screen's pixels: one frame mesh a packet,
one block (the screen's size) as block 0. See `draws/ui/ui.h`.

## The files

- `draws/ui/ui.{h,cpp}`: the game thread side.
- `native/glsl/scene/ui/`, listed by `native/glsl/scene/systems/ui.py`,
  compiled into `native/generated_scene_ui*.h`; `native/scene/ui.cpp`
  describes the programs on the render thread.
- `--scene_ui_draws_black`: our UI draws' colors black (alpha kept), to see
  which are ours.

## The checks (2026-12-18)

The swarm agent was stopped before finishing (it looped on pad-replay
races); its work was committed as it was, its temporary state logging in
the replay's drawer draws removed, and checked by the lead:

- An attract race, 150 frames from tick 300, `--scene_ui_draws` on against
  off: 0 frames differ.
- `--scene_ui_draws_black`: the race's logo is drawn black, so it is ours.
- The menus (UI movies, text) need pad input to reach: not yet checked.

## What's left

- The menus, by the user (pad).
- The drawer draws (`DrawerDraw`, `DrawVerticesUP` in
  `graphics/replay_commands.cpp`): still the replay's.
- The minimap's markers.
- D3D11: the HLSL is generated, not run.
