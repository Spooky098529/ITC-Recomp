# Step 4: the post effects drawn by our renderer

Part of step 4 of `docs/archived_docs/shader-rework.md`, done the way step 3 did the course.
The post effects are the glow (bloom) chain, the motion blur, the scene
target's passes (the target filter), the color filter (the attract mode's
filters) and the upscale draw. Step 4 put them behind `--scene_post_draws`;
step 5 (2026-12-18, "Step 5" below) removed the flag: our draws are the only
path. Interpolation isn't kept working with it: every run uses
`--interpolate_draw_state=false --max_fps=30`.

## What moved

Every post effect draw now has a hand-written GLSL shader with typed vertex
inputs and named uniform blocks. Each one is drawn through `draws::` and the
0x44 marker. The draw's program, state, textures and constants are chosen on
the game thread, and the renderer reads nothing of these draws from the
replay.

| Game draw (shader pair) | Recorded by | Our kind |
|---|---|---|
| glow bright pass (10), twice | `GlowRecord` | `kBrightPass` |
| glow history blend (7) | `GlowRecord` | `kTexturedColor` (blended by the quad's alpha) |
| star passes (17), 8 | `GlowRecordStarPass` | `kWeightedBlur` (8 offsets, 8 weights) |
| star merge (18) | `GlowRecordStar` | `kGlowCombine` (4 line textures) |
| star blurs (23, 22) | `GlowRecordStar` | `kGaussian5H`, `kGaussian5V` |
| glow add (21) | `GlowRecord` | `kGlowAdd` (stages 0 and 2) |
| motion blur composite (33) | `MotionBlurRecord` | `kMotionBlur` |
| target filter (22/23, 24/25) | `TargetFilterRecord` | `kGaussian5V/H`, `kGaussian9V/H` |
| color filter (31) | `ColorFilterRecord` | `kFinalColor` (gamma and HSV scale by flags) |
| primitive drawer's rect (VS 1, PS 2): upscale, menus' frame | `TexturedRectRecordFlat` | `kRect`, `kRectSharp`, `kRectBicubic` (`--ui_sprite_filter`) |

These stay in the chunks: the targets, resolves, clears, begin and end
states, sampler states, plus shader pair 32 (the velocity pass, the shadows
and course system's). Since step 5 the render states and blend controls set
only for the game's own draws are gone too ("Step 5" below). Dropped for our
draws:
their texture, constant, bool, shader pair, declaration and drawer commands,
and their quads. Each draw gets one list and one marker. Around the rect's
marker the chunk sets render state 304 to 0 and back to 1, as the drawer's
own draw does, so the pass's viewport is the 8192-pixel host one the shaders
map pixels into.

Rect lists, which have 3 corners, are drawn as 4-vertex triangle strips
(the fourth corner is v1 + v2 - v0). The vertex shader takes pixel
positions; the half-pixel offset comes from the viewport's shift, as for
the game's draws.

Resolved images are kept scaled (resolve exponent bias -3). Their reader
scale reaches the shaders through a block that the render thread fills per
draw from `TextureCache::ReaderScale` (`FamilyProgram::texture_scales_block`).
It is applied as `xe_texture_result` applies it.

Gamma (`--xbox_gamma`) was already our own compute pass, so it had nothing
to move. `--motion_blur=false` skips our composite on the game thread, as
the replay skips the game's.

## Files

- `itc_recomp/src/draws/post/post.h`, `post.cpp`: the contract (kinds,
  vertex layout, vec4 slots of the draw block), per-site blocks updated only
  when their bytes change, the quads, the marker, the state and texture
  helpers. Also a debugging aid, `--scene_post_draws_skip=<kinds|all>`,
  which leaves our draws out and keeps their markers, to see which pixels
  are ours (`--scene_post_draws` itself went in step 5).
- `itc_recomp/src/native/glsl/scene/post/`: `post.vert`, `bright_pass`,
  `textured_color`, `weighted_blur`, `glow_combine`, `gaussian_blur` (TAPS,
  HORIZONTAL), `glow_add`, `motion_blur`, `final_color`, `rect`
  (SHARP_BILINEAR, BICUBIC).
- `itc_recomp/src/native/glsl/scene/systems/post.py`: the programs. Run
  `compile_scene.py post` (HLSL checked with `--check-hlsl`: 16 of 16).
- `itc_recomp/src/native/generated_scene_post.h`, `_hlsl.h`: its output.
- `itc_recomp/src/native/scene/post.cpp`: the family's program descriptions.
- `itc_recomp/src/post_effects/record.cpp`, `scene_target/scene_target.cpp`,
  and `hooks/command_list_lifted.cpp`'s `sub_821356B0` (step 5): the draw
  code, which records our draws.
- Shared, small additions: `native/scene_programs.h` and `native/scene_draws.*`,
  for the reader scales block.

## The check

All runs are attract races with `--merge_draws=true
--interpolate_draw_state=false --max_fps=30 --replay_filters=false`. Each
comparison is the same build with `--scene_post_draws` off against on.

- **One frame**, at race tick 240, `shown.pfm`: no pixel differs by more than
  0.02. The largest difference is 0.0039, a rounding step, and no pixel
  differs by more than 1/255.
- **150 consecutive frames** from tick 300 (`--tick_replay_dump_frames=150`):
  0 of 150 frames have a pixel differing by more than 0.02. The largest
  difference is 0.0042. No flicker.
- **The title screen** (the menus' frame drawn by the rect), 30 s after boot:
  identical (largest difference 0).
- **`--ui_sprite_filter=bicubic`**, at tick 240: no pixel differs by more than
  0.02. The largest difference is 0.0042.
- **The comparison measures our draws.** With `--scene_post_draws_skip=all`,
  99% of the race frame and 11.5% of the title screen differ. Skipping only
  the glow add, or only the bright pass, changes 2.3% of the frame, and
  skipping the color filter changes 98%.

The motion blur adds nothing visible at tick 240, so the single-frame check
can't see it: `--motion_blur=false` matches that frame exactly. The
150-frame sequence does see it, since `--motion_blur=false` changes 79 of
those 150 frames, and with our draws on all 150 frames match.

## Step 5 (2026-12-18)

### What moved

- `--scene_post_draws` is removed: the records draw only through
  `draws::post`. Gone from the chunks with it: the vertex declaration,
  textures, shader pairs (but 32), pixel constants and bools, texel sizes and
  inline quads of every post effect draw and the scene target's rectangle
  (its drawer commands 13, 6, 5 and 15 and vertices). Also the glow's c34
  (read only by the star's merge, which takes it in its own block).
- The render states and blend controls the records set only for the game's
  draws between `RecordBeginStates` and `RecordEndStates` (render state 60,
  308-320, command 3's blend control) aren't recorded:
  `RecordEndStates` puts back the same values before the chunk ends, and our
  draws carry their own state. In the glow, the color filter, the motion
  blur's composite and the star (`GlowRecordStar` now returns its last
  resolve's item; nothing reads it).
- `sub_821356B0` (a post effect's record from a vtable, never seen in play,
  `hooks/command_list_lifted.cpp`): its pair 7 draw over its quad (the
  effect's +8064 render texture times the vertex color, opaque) is ours
  (`kTexturedColor`) with a marker; no declaration, texture, pair, inline
  quad, alpha blend or blend control recorded.
- Front-end paths, read: the menus' frame (`RecordPasses`' bit 8) and every
  other screen rectangle go through `TexturedRectRecordFlat`, which has no
  other path now. The lifted originals of the four records
  (`lifted/originals.cpp`) are unreachable (their entries are always ours
  and stop the program where the plain C++ declines).

### The check

Attract races, `--merge_draws=true --interpolate_draw_state=false
--max_fps=30`, against the baseline before the swarm:

- `draws.txt` at tick 300: none of the post effects' pixel shaders (pairs 7,
  10, 17, 18, 21-25, 28, 29, 31, 33; the drawer's rectangle) is replayed.
  Left of this unit there: the fog (4 draws, below) and the velocity pass's
  pair 32 (19 draws, the course's).
- 150 frames from tick 300: 12 frames differ (at most 272 px, a soft halo
  ~20 px around the small lights on the course's wall; the baseline
  brighter). The same 12 frames, pixel for pixel the same counts, differ
  with the step 4 build (the baseline's code) run with
  `--scene_post_draws=true`: they are step 4's post draws, not step 5's
  removals; this is the "11 frames" step 4's merge didn't pin to a system.
  Not caused by the glow's c34 or the star's 32 pixel constants no longer
  recorded (each put back, no change). Not found.

### What's left

- **The fog** (PS `7436AD1E3A817843`): moved by the course's last draws
  (`docs/archived_docs/shader-rework.md`, "Step 5, the course's last draws"). It wasn't
  the course set's model: a log of every shape `Model::DrawShape` and
  `SceneryModel::DrawShape` still recorded showed these 4 draws are the
  minimap's map (`minimap/draw.cpp`, `Drawer::Map`: four scenery models
  with their own shader pair, VS `0F5D4997`, under the minimap's top
  view-projection, key 104). The course set's model (`course_scenery/draw.cpp`,
  the set's +96) is `Model::DrawShape`'s 4 draws of pair 2000
  (`vertex_color`, PS `92355BEB`) at key 158.
- The chunks still record into the command list what isn't a draw: their
  targets (commands 23, 24, 29), resolves (25), clears (26), the menus'
  tiling (32, 33), the begin and end states (34, 35 and their render
  states), sampler states (command 2: later replayed draws inherit them),
  render state 304 around the rectangle's marker, the motion blur's VS 100
  upload, and the markers. The frame structure unit's passes take the
  targets, clears and resolves; part 2 the rest with the command list.
- The motion blur's velocity chunk (pair 32, Z states, the clear to
  `0x80808000`): moved with the course's velocity draws (step 5, the
  course's last draws): a `draws::frame::Chain` pass (targets, Z states,
  the clear) and a resolve chain, and the VS c100 upload is now the
  shadows system's velocity block.

Older items, from step 4:

- The color filter's sepia and grayscale were checked only off, because
  attract races run with `--replay_filters=false`. The shader takes the
  same constants and flags, but the filters themselves weren't seen with
  our draws.
- The front end's other screen draws through the primitive drawer (quad
  lists, `DrawerDraw`) are the UI system's, not moved here.
- The velocity pass (pair 32): ours since step 5's course's last draws
  (the shadows system's `kVelocity` variant).
- The rect's alpha blend writes the same factors to alpha as to color. The
  game sets only the color factors (render states 72 and 76) and leaves the
  alpha factors as the frame leaves them. The frames match, but alpha
  isn't compared.
