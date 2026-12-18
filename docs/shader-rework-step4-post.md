# Step 4: the post effects drawn by our renderer

Part of step 4 of `docs/shader-rework.md`, done the way step 3 did the course.
The post effects are the glow (bloom) chain, the motion blur, the scene
target's passes (the target filter), the color filter (the attract mode's
filters) and the upscale draw. Behind `--scene_post_draws`, off by default.
Interpolation isn't kept working with it: every run uses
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
states, render and sampler states and blend controls, plus shader pair 32
(the velocity pass, the shadows and course system's). Dropped for our draws:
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
  helpers. Also two debugging aids: `--scene_post_draws` and
  `--scene_post_draws_skip=<kinds|all>`, which leaves our draws out and keeps
  their markers, to see which pixels are ours.
- `itc_recomp/src/native/glsl/scene/post/`: `post.vert`, `bright_pass`,
  `textured_color`, `weighted_blur`, `glow_combine`, `gaussian_blur` (TAPS,
  HORIZONTAL), `glow_add`, `motion_blur`, `final_color`, `rect`
  (SHARP_BILINEAR, BICUBIC).
- `itc_recomp/src/native/glsl/scene/systems/post.py`: the programs. Run
  `compile_scene.py post` (HLSL checked with `--check-hlsl`: 16 of 16).
- `itc_recomp/src/native/generated_scene_post.h`, `_hlsl.h`: its output.
- `itc_recomp/src/native/scene/post.cpp`: the family's program descriptions.
- `itc_recomp/src/post_effects/record.cpp`, `scene_target/scene_target.cpp`:
  the draw code, which records our draws when the flag is on.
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

## What's left

- The color filter's sepia and grayscale were checked only off, because
  attract races run with `--replay_filters=false`. The shader takes the
  same constants and flags, but the filters themselves weren't seen with
  our draws.
- The front end's other screen draws through the primitive drawer (quad
  lists, `DrawerDraw`) are the UI system's, not moved here.
- The velocity pass (pair 32) stays the game's, in the shadows and course
  system.
- The rect's alpha blend writes the same factors to alpha as to color. The
  game sets only the color factors (render states 72 and 76) and leaves the
  alpha factors as the frame leaves them. The frames match, but alpha
  isn't compared.
