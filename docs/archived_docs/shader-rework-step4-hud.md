# Steps 4 and 5: the HUD and UI movies

Notes for `docs/archived_docs/shader-rework.md`'s steps 4 and 5, the HUD and UI system
(the UI movies and the font). The plan's own text stays there.

## What moved

- The UI movies' quads (the quad recorders `sub_8259DAD0` and
  `sub_8259E098` in `hooks/ui_movies.cpp`, for all their callers: pictures
  and primitives, the mirror quad, the rival logo).
- The font's glyphs (`Font::DrawPass`, `hooks/strings_and_font.cpp`'s
  `DrawPass`, vertices from `strings_and_font/font.cpp`'s
  `FontDrawVertices`).
- Step 5 (2026-12-18): the screen fades' color rectangles
  (`ColorRect::RecordFlat`, `sub_8217A370`, `hooks/mode_tick.cpp`'s
  `RecordColorRect` and its direct entry; `draws::ui::AddColorRect`): the
  drawer's untextured strip of four corners, blended by its alpha.

Each run of them in one render queue bucket becomes one list of ours, its
marker a chunk handed to the render queue at that bucket and key where the
first of them would have gone. The vertices are the game's, built on the
CPU every frame in the 1280x720 screen's pixels: one frame mesh a packet,
one block (the screen's size) as block 0. See `draws/ui/ui.h`.

Step 5 made it the only path:

- `--scene_ui_draws` is gone, and so are the recordings it switched between:
  `ui_movies::RecordQuad`, `Font`'s `FontDrawPass` chunk, and
  `mode_tick::ColorRectRecordFlat`. Only `ui_movies::ChunksFit` is left in
  `ui_movies/recording.cpp`, for the markers' room check.
- The clip and state resets (`sub_8259D7B0`, after a clipped quad and after
  every movie) record nothing now. Their two chunks only put the replay's
  scissor back to the whole screen and turned the scissor test off. Our
  draws carry their own scissor.
- `--log_movie_blinks`' quad log reads the quad itself instead of the
  vertices in the command list.

Nothing of the unit records into the command list but our lists' markers,
in races and the front end alike. The menus, the loading screens and the
garage draw through the same recorders. Their originals (with
`--native_ui_movies` or `--native_strings_and_font` off, the slot
diagnostics on, the font's pass 1, rotated text) already stopped the program
rather than record.

## The files

- `draws/ui/ui.{h,cpp}`: the game thread side.
- `native/glsl/scene/ui/`, listed by `native/glsl/scene/systems/ui.py`,
  compiled into `native/generated_scene_ui*.h`; `native/scene/ui.cpp`
  describes the programs on the render thread.
- `--scene_ui_draws_black`: our UI draws' colors black (alpha kept), to see
  which are ours.

## The checks

Step 4 (2026-12-18): the swarm agent was stopped before finishing (it looped
on pad-replay races). Its work was committed as it was, its temporary state
logging in the replay's drawer draws removed, and checked by the lead:

- An attract race, 150 frames from tick 300, `--scene_ui_draws` on against
  off: 0 frames differ.
- `--scene_ui_draws_black`: the race's logo is drawn black, so it is ours.
- The menus, by the user with every step 4 system on: they look fine.

Step 5 (2026-12-18), attract races with `--merge_draws=true
--interpolate_draw_state=false --max_fps=30`:

- 150 frames from tick 300 against the baseline: 12 frames differ, at most
  272 px of scattered dots (the known noise).
- The single dump's `draws.txt` (the replay's remaining draws) has no font
  shader and no UI quad. The drawer's draws left in it are other systems':
  the minimap's markers (VS 0, PS 0, triangle lists), the race overlays
  (VS 0, PS 2, in the main view), the billboards, and the final copy
  (VS 1, PS 2, the scene target's).
- The race start's fade-in (`ColorRect::RecordFlat`, seen running) dumped
  from tick 1. The frames brighten smoothly, with the HUD over the fade. It
  wasn't compared with a baseline, which covers only tick 300 on.
- The menus aren't checked yet: that's for the user.

## The font's programs (2026-12-18)

The text drew as solid boxes (the menus, the loading screens): the four font
programs were compiled as the colored one, with no texture. Their define,
`FONT_CHANNEL=0`, went into the shader as `#define FONT_CHANNEL=0`, which
glslang doesn't take as `FONT_CHANNEL`. `compile_scene.py` now writes
`NAME=VALUE` defines as `#define NAME VALUE`; the generated table's font
programs have their texture. Checked on an attract race's loading screen
(its tip text and "NOW LOADING" draw).

## What's left

- The other drawer draws (`DrawerDraw`, `DrawVerticesUP` in
  `graphics/replay_commands.cpp`) belong to other units' recorders:
  - `ScreenRect::Record` (`sprites/sprites.cpp`, `hooks/sprites.cpp`): the
    sprites unit's.
  - The minimap's markers: the sprites unit's.
  - The scene target's rectangles: the post unit's.
  - The billboards' and `sub_821356B0`'s `DrawVerticesUP`: the sprites and
    post units'.
- `ScreenFades::RecordScissor` (`hooks/mode_tick.cpp`, the scissor chunks
  around the fade) still records. It only sets scissor state (the whole
  screen, then the test off), so it's left for the frame's structure unit
  with the other scissors and viewports.
- Not ported, since they never run (each stops the program, or is never
  reached):
  - DebugText's draw (`sub_8258C3A8`) and its lifted helpers `sub_8258BFA0`
    and `sub_8258C0B8`.
  - `ColorRect::Record`'s kind 1 (`sub_8217A758`): the screen fades always
    use kind 0.
- The drawer's pixel shader 4 (the hue gradient, probably the vinyl color
  picker): no recorder of it was found among the native recorders.
- The color rectangle's cull mode (6) isn't carried: drawn without culling,
  since the strip faces the screen. Neither are the render states that the
  quads' and rectangle's chunks left set for the replay's later chunks.
  The step 4 check showed nothing depends on the quads' states.
- D3D11: the HLSL is generated, not run.
