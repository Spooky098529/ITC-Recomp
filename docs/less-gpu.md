# Less GPU: a survey of the GPU side, Direct3D 11 first

A read-only survey of the GPU costs (2026-12-20), done by five agents, one
per area: the D3D11 backend, passes and targets, shaders, draw submission,
textures. Nothing was changed, built or measured: every impact rating is an
estimate from reading the code. Items marked **(checked)** were confirmed in
the code after the survey; the rest are the agents' reports and need checking
before work starts. The focus is the D3D11 backend (`renderer = "d3d11"`);
items that apply to Vulkan too say so. Paths are relative to
`itc_recomp/src/`.

It overlaps `docs/less-cpu.md` ("CPU: Direct3D 11 backend"), an earlier survey
from 2026-12-19. That survey's GPU items moved here on 2026-12-20: its shader
items into "Shaders" (with their old numbers), its Vulkan backend's GPU side
into "Vulkan backend".

Rules that bound the fixes:

- Find problems with logs first: add a counter, have the user run the game,
  read the log (CLAUDE.md). Several items below start with a counter to add.
- Shaders are fixed by editing the generated headers by hand (HLSL in place,
  the SPIR-V array compiled by hand for Vulkan), never by running the
  generators (`docs/shaders.md`). `generated_scene_cars_hlsl.h`'s `car_ps_0`
  and `car_ps_1` are hand-edited already.
- Rendering math may change rounding; game-state math may not.
- Judge speed as `docs/performance.md` says ("How to measure"). On D3D11:
  `--log_gpu_frame_time`, `--log_frame_costs`, and the backend's 5-second
  counts (`Backend::LogCounts`, `gpu/d3d11/backend.cpp` near line 2450).

One D3D11 log seen during the survey (`itc_151.log` from the Windows cross
build, a race under DXVK at 4K, feature level 11_1, constant buffer
offsets, flip discard) showed about 1,161 draws a frame, about 395 vertex-info
updates a frame, 626 viewport and scissor sets a frame (about 618 of them
unchanged), and two kinds of swizzled view made by copy: format 3
(RGBA8, red and blue exchanged) and format 23 (`kD32Float`, RRRR).

## Best first steps

**Done (2026-12-20, steps 1-5).** In an attract race the Vulkan frame dump
matched the build before exactly, and D3D11's differed only in the light
trails' glow (they differ from run to run anyway). The user raced the
compat build on the Vista PC (feature level 11_0): it looked correct, no
renderer errors, and the depth view was a plain view. Speed not measured
yet. Notes:

- D3D11 1, 2(a): the depth (format 23, RRRR) and RG16F (0 1 5 5) views are
  plain views now; the red/blue copies are left, about 2 a frame (~1M pixels
  at 720p). The other copies' readers: `prjtx0` does sum all four channels
  (`course_lit_projected.frag`), but its sampler takes the ground-shadow
  color targets, never a depth.
- Draws 1: the D3D11 backend already bound no pixel shader for a pipeline
  without one (`id_pixel` is set only on `GetIdPipeline`'s copy); what was
  missing was the draws' side.
- Shaders 1: the shadow and projector reads use level 0 inside `if
  (projected)`; the mask (`plmask00`, an XPR that may have mips) keeps its
  implicit level, moved into the branch. FXC keeps the branch (checked in
  the disassembly). The bump shader's two projector reads moved into its
  branch the same way (level 0); its shadow taps and masks already were.
- Shaders 2: the taps were in four variants, `car_ps_25`, `27`, `28`, `29`.

Small, local, no change to the look:

1. Count D3D11's swizzle copies, then stop copying depth (D3D11 1, D3D11 2).
2. The car depth pre-pass without a pixel shader (Draws 1).
3. The lit course shader's and the car shader's light-space reads behind
   the uniform branch (Shaders 1, Shaders 2).
4. Whole-target clears with `ClearRenderTargetView` (D3D11 3).
5. `D3DCOMPILE_OPTIMIZATION_LEVEL3` (Shaders 6).

Larger, or changing the look:

- Shadow and reflection resolution settings in the launcher, `default`
  keeping today's scale (Targets 1; decided by the user; done).
- No-discard shader variants and a front-to-back course sort (Shaders 3,
  Draws 2).
- The velocity pass replaced by reprojection (Draws 3).
- The end of frame's extra full-screen passes (Targets 2, Targets 3; done).

## A race frame (what's drawn)

From the code, one player, default settings. Every target is its game size
times the resolution scale `s` (`native/passes.cpp:529`; s = 1.5 at 1080p, 2
at 1440p, 3 at 4K).

| Pass | Target (game size) | Notes |
|---|---|---|
| 10 | 1024² D32 | headlight projector depth |
| 11 | 512² RGBA8 + depth | ground shadow; TargetFilter: 2 blur draws, 2 resolves |
| 12 | 1024² RGBA8 + depth | ground shadow; TargetFilter: 2 blur draws, 2 resolves |
| 20 | 1024² D32 | car self-shadow |
| 19 | 256², 4x MSAA | minimap |
| 3 | 512x128, 4x MSAA | rear-view mirror (`hud_mirror`) |
| 4 | 256² RGBA16F, 4x MSAA | car reflections (`car_reflections`); cube faces 5-9 only in camera mode 1 |
| velocity | 640x360 RG16F + D32 | the whole visible scene drawn again (`motion_blur`) |
| scene | 1280x720 RGBA16F + D32, 2x MSAA | the 3D view |
| glow | full-res resolve, 320x180 and 160x90 RGBA16F, then 64/16/4/1 R32F | |
| motion blur | another full-res resolve, a full-screen composite | |
| end | scene resolved to RGBA8, drawn as a quad into the 8-bit frame, HUD, frame copied into the RGBA16F shown image, shown image drawn into the back buffer | |

Every pass is frustum-culled per shape against its own view-projection
(`ShapeVisible`, `scenery_lists/model_draws.cpp:486-624`, called at about
:857, :1480, :1869), cube faces and shadow passes included. There's no
distance culling and no LOD.

## D3D11 backend (`gpu/d3d11/backend.cpp`)

1. **Done (2026-12-20): depth views are plain views, no copy ("Best first steps").**
   **Depth maps are copied into RGBA32F every frame (checked).** High,
   partly a guess on size.
   - Where: `CreateView` (about :3074-3112), `RefreshSwizzle` (:3123-3165),
     called from `RefreshSwizzles` (:2249-2259) in the bind path;
     `TextureCache::State::GetSwizzledView` (`native/textures.cpp:2320-2340`).
   - Now: D3D11 views have no swizzle, so a view with a non-identity
     swizzle gets its own image, filled by a full-screen `swizzle.frag`
     draw (`generated_swizzle_frag_hlsl.h`) at its first bind after each
     write. Every `BeginRendering` into the source bumps its generation
     (`Written()`, about :2509), and targets are drawn every frame, so the
     copy runs every frame. `GetSwizzledView` clamps selects past the
     format's component count to R, so a depth image (one component)
     handed over to its texture gets RRRR. That's non-identity, and
     `CreateView` makes the copy `kR32G32B32A32Float` for depth ("the
     depth, wherever the swizzle puts it"). That's 16 bytes a pixel, and
     every level and layer is redrawn.
   - Hit: the depth maps sampled as textures (projector depth of pass 10,
     self-shadow of pass 20; 1024² times s² each). The shadow loops then
     sample RGBA32F instead of R32F (the `plshd00` 7-tap loop and `t2` in
     `generated_scene_cars_hlsl.h` and `generated_scene_course_hlsl.h`),
     4x the bandwidth. The readers use only `.x` (to check for each reader,
     including whether `prjtx0`/`prjtx1` are ever depth views read past
     `.x`).
   - Vulkan pays nothing here: its views swizzle for free.
   - Fix: first add a counter of swizzle refreshes and their pixels to
     `LogCounts`. Then in `CreateView`, treat a one-component source whose
     swizzle's R select is R as identity (the plain R32F SRV, no copy).
     If some reader does need `.yzw`, copy into R32F at least, not RGBA32F.
   - Look: none.

2. **Partly done (2026-12-20): the RG16F views are plain views; the red/blue copies are left, about 2 a frame.**
   **Other swizzled views are copied every frame on D3D11.** Medium.
   - Where: the same path as 1.
   - Red/blue exchanged (RGBA8, A2B10G10R10): the hand-over
     (`native/passes.cpp:690`, `bool swap = !source.depth && ((fetch[3] >>
     1) & 7) != 0;`) marks the destination `swap_red_blue`, which
     `GetSwizzledView` turns into a swizzle that swaps X and Z. Each such
     handed target written every frame gets a full-size copy every frame
     (about 33 MB read and written at 4K for RGBA8), with its own target
     switches. `BeginOwnPass` also calls `ForgetViews`, so every view and
     sampler is bound again after each copy.
   - RG16F with blue and alpha 1 (probably the 640x360 velocity texture):
     the copy uses the source format (`copy.format = o.desc.format` for
     uncompressed formats), so an RG16F copy stores only R and G. Blue and
     alpha come back as D3D11's defaults (0 and 1), the same as with no
     copy. The copy changes nothing on screen; blue reads 0, not the 1
     asked for, today and without the copy alike (check what the readers
     use).
   - Fix, in order: (a) in `CreateView`, treat a swizzle as identity when
     it differs only in components the format doesn't have (they already
     read as 0/0/1). (b) For red/blue, give the D3D11 readers the swap as a
     per-texture flag in a constant they read (the post family's block 2
     already holds per-texture reader scales: `docs/draws.md`, "Post
     effects"), hand-edited into the HLSL, and drop the copy. Or have the
     renderer draw those targets with the channels already exchanged where
     the hand-over is the only reader.
   - Look: none.

3. **Done (2026-12-20): whole-target clears with `ClearRenderTargetView`.**
   **Color clears always use `ClearView` with a rect (checked).** Medium on
   AMD and NVIDIA, a guess.
   - Where: `BeginPass`, about :2492-2498:
     `context1_->ClearView(color_target_, value, &rect, 1)` whenever
     `context1_` exists (11.1), even when the rect covers the whole view.
   - Why: drivers take their metadata-only fast clear (DCC and the like)
     for a whole-surface `ClearRenderTargetView`; a rect clear can become
     a real fill, large on RGBA16F and MSAA targets at high resolutions.
   - Fix: the "whole" check `ClearPart` already does (about :2522); call
     `ClearRenderTargetView` when the area is the whole view, `ClearView`
     only for true partial clears.
   - Note: the passes agent read the other clear path (:2831-2858, outside
     `BeginPass`), which already uses `ClearRenderTargetView` and
     `ClearDepthStencilView`.

4. **The `RENDER_TARGET` bind flag on every copy destination.** Low to
   medium, a guess.
   - Where: `CreateImage`, about :1563-1566: `kImageCopyDest` with a
     renderable format adds `D3D11_BIND_RENDER_TARGET`. That covers every
     loaded non-BC texture (`native/textures.cpp:1242`), the layer arrays
     (`native/layer_arrays.cpp:167`) and `passes.cpp`'s images (about :418,
     :863).
   - Why: render-target-bindable textures can get a different tiling or
     compression layout and more memory. Only `BlitImage` destinations
     (D3D11's blit is a draw, `generated_blit_frag_hlsl.h`) need it;
     uploads go through `UpdateSubresource`.
   - Fix: a separate usage bit for blit destinations, or the flag only with
     `kImageColorTarget`.

5. **Done (2026-12-20): b4 written only for shaders that read it (0 writes a frame in a race, ~390 before).**
   **The vertex-info constant (b4) updated for shaders that don't read
   it.** Low on the GPU (`docs/less-cpu.md`, D3D11 2).
   - Where: `Draw` (about :2733-2739), `DrawIndexed` (:2815-2822),
     `BeginOwnPass` (:3200-3206): an `UpdateSubresource` of b4 whenever the
     base vertex or first instance changes (~395 a frame in the log; every
     billboard light group, each at its own `first_instance`).
   - No scene shader reads `SPIRV_Cross_BaseVertex`; only
     `generated_resolve_vert_hlsl.h` does (check the billboard shader for
     `SPIRV_Cross_BaseInstance`).
   - Why it might cost GPU time: a small `UpdateSubresource` between draws
     may split DXVK's render pass (not confirmed).
   - Fix: mark the programs whose HLSL uses those values and update b4 only
     for them.

6. **Done (2026-12-20): unchanged viewports and scissors skipped (~635 of 646 a frame).**
   **Viewport and scissor set with unchanged values.** CPU and driver only.
   `SetViewport`, `SetScissor` (about :2549-2563) always call the API; the
   counter there already knows when nothing changed. Skip the call then.

7. **Resolves and copies through a temporary.** Low unless per frame.
   `ResolveImage` (about :2958-2972) resolves into `resolve_temp_` and then
   copies when sizes differ; `CopyImage` (:2866-2878). Add counters before
   working on it. Resolves with no offset, scale, swap or clamp already use
   `ResolveSubresource` (about :2954).

Already fine (no work needed): constant blocks (one `Map` per bind,
DISCARD then NO_OVERWRITE, offsets through `*SetConstantBuffers1`, each stage
given only its blocks); shaders, input layouts, blend, depth, raster states,
vertex and index buffers, views and samplers set only on change (~200 shader
switches per 1,161 draws in the log); no GPU waits in the frame
(`WaitFrame` only for timestamps); frame latency 1 with vsync, else the
frames in flight; flip discard with tearing, no tearing flag while
exclusive; `ClearDepthStencilView` touches stencil only where the format has
it; triangle fans unused in races.

## Vulkan backend (`gpu/vulkan/backend.cpp`)

From `docs/less-cpu.md`'s survey (2026-12-19; its Vulkan 1, 2, 3, 4, 8 and 11,
moved here 2026-12-20). The backend's CPU-side items stay there ("CPU: Vulkan
backend"), with what it does well.

1. **Every image layout change is a full pipeline drain (checked).** GPU
   medium-high, high confidence on the mechanism. `gpu/vulkan/backend.cpp:1939`
   (`Backend::Use`) uses `ALL_COMMANDS` to `ALL_COMMANDS` with memory
   read|write, one `vkCmdPipelineBarrier` per image. It runs at pass begins
   after sampling (`native/passes.cpp:470,475`), clears, resolves
   (`passes.cpp:763-780`), hand-overs and layer copies
   (`native/textures.cpp:1279`, `native/layer_arrays.cpp:182,498`): tens a
   frame. Fix: stage and access masks from the old and new layouts (a table
   beside `vk_types::Layout`), and batch pairs into one call.

2. **Clears are separate transfer clears, and every pass is LOAD/STORE.** GPU
   medium on desktop, high on tiled GPUs (the ARM build). `passes.cpp:605-624`
   to `backend.cpp:1782-1806`: transition to transfer, `vkCmdClearColorImage`,
   transition back, then a LOAD pass. `PassTarget` defaults to kLoad/kStore
   (`gpu/types.h:291-292`) and nothing sets kClear or kDontCare. Fix: keep a
   pending clear on the target and apply it as loadOp CLEAR at the next
   `BeginRendering`; DONT_CARE stores for depth never read again.

3. **The buffer-upload barrier waits for the whole previous frame.** GPU
   low-medium, medium confidence. `backend.cpp:1240-1245`: `ALL_COMMANDS` to
   transfer at the first `UploadBuffer` of a frame. Only in-place updates to
   buffers in flight need it.

4. **MSAA resolves always take the shader path.** GPU medium, medium
   confidence. Hand-over requires one sample (`passes.cpp:709`), so the 2x
   view and the 4x mirror go through `DrawResolve`: the MSAA image goes to
   shader-read (a decompress on AMD and NVIDIA), a descriptor set is
   allocated and written per call (`backend.cpp:2201-2214`), and it goes back
   next frame. Fix: `vkCmdResolveImage` when there's no bias, swap or clamp,
   or a resolve attachment at the pass end with a DONT_CARE MSAA store.

5. **Done (2026-12-20): the frame shown from its own target, the shown image only when needed (`docs/less-gpu.md`, Targets 2).**
   **The frame is copied twice at the end.** GPU low (more at 4K). Front
   target to the shown RGBA16F image (`passes.cpp:1211-1255`), then a blit
   to the swapchain (`backend.cpp:783`). Without gamma or a dump, blit the
   front target straight to the swapchain.

6. **The block arena's memory type is the first host-visible coherent
   match** (`gpu/block_arena.cpp:28`, `backend.cpp:1141`). Usually system
   memory on discrete GPUs; prefer device-local host-visible (ReBAR) when
   there. Low, low-medium confidence.

## Targets, resolves and the frame (`native/passes.cpp`, post effects)

1. **Done (2026-12-20): `shadow_resolution` and `reflection_resolution` settings, `default` keeping the scale (details below).**
   **Offscreen targets are multiplied by the resolution scale (checked).**
   High above 720p.
   - Where: `native/passes.cpp:529`, `t.scale = scale;` for every target in
     `Passes::State::GetTarget`.
   - Now: the 1024² maps of passes 10, 12 and 20 become 1536² at 1080p
     (2.25x the pixels), 2048² at 1440p (4x), 3072² at 4K (9x). The four
     TargetFilter blur passes on the ground shadows grow with them, and so
     do the mirror, reflection and minimap targets. Each is drawn every
     frame.
   - The code already allows a scale per target: the viewport uses the
     target's own scale (about `passes.cpp:1476`), and resolve destinations
     are keyed by scale (`native/textures.cpp:1003`). The readers' filter
     offsets come from the game's sizes (to check per reader).
   - **Done (2026-12-20)**, as below: `native/surface_classes.h`, the
     scale picked in `GetTarget`. Checked in attract races at 2x shadows
     and 0.5x reflections: the targets at those sizes, the blurred ground
     shadow lined up, the frame as at default. Speed not measured.
   - **Decided (the user, 2026-12-20): two player settings, in the
     launcher, each with a `default` that keeps today's behavior.** One for
     the shadow targets, one for the reflection targets. The main view, its
     post chain, the HUD and the minimap (pass 19) always keep the frame's
     scale.
   - The shape (names and choices confirmed by the user, 2026-12-20):
     - `shadow_resolution` and `reflection_resolution` in `itc.toml`
       (`[video]`, beside `car_reflections` and `hud_mirror`), flags of the
       same name (`ITC_FLAG_STRING`, as `texture_quality` at
       `native/textures.cpp:263`).
     - Choices: `"default"` (the frame's resolution scale, as now), or a
       fixed scale of the game's sizes. **Any scale is selectable (the
       user, 2026-12-20)**: not capped at the frame's scale, so `2x` at
       720p sharpens shadows, and below `1x` is allowed too. The launcher
       offers a list (e.g. `0.5x`, `1x`, `1.5x`, `2x`, `3x`, `4x`), and
       `itc.toml` takes any positive number. The only cap is the device's:
       a target's side stays within `MaxImageSize` (8192 at D3D11 feature
       level 10_x), as `ResolutionScale` caps the frame's, logged when it
       caps. Targets are at least 1x1.
     - Shadow targets: the camera passes' depth and ground-shadow targets
       (10-17, 20; the table above) and the TargetFilter surfaces that blur
       the ground shadows (`post_effects/record.cpp:319-334`; they're
       resolved into from the shadow targets, so they must take the same
       scale as their source, or the blur's rectangles won't line up).
       Reflection targets: the mirror (3), pass 4 and the cube faces 5-9.
     - Read at start-up (targets are made at first use and kept), like
       `texture_quality`; the launcher notes it applies at the next start.
   - How: `GetTarget` sets `t.scale = scale` for every target
     (`native/passes.cpp:529`). The camera code knows which pass a surface
     belongs to when it makes it (`gr::CreateSurface`, about
     `cameras/cameras.cpp:709`, `:720`); record each surface's class
     (shadow, reflection, other) where the renderer can read it, and have
     `GetTarget` pick the class's scale. Targets are keyed by surface, so a
     surface's class is known before its target is made. The rest already
     follows a target's own scale: the viewport and the depth bias's slope
     use `color ? color->scale : depth->scale` (`native/passes.cpp:1475`,
     `:1506`, `:1512`), resolve destinations are made at the source
     target's scale and keyed by it (`native/textures.cpp:1003`), and the
     readers get the destination's scale. Check each reader's texel offsets
     (the shadow PCF taps, the TargetFilter blur) come from the game's
     sizes and not from the image's, and that a resolve between targets of
     different scales (if any) still lines up.
   - Launcher: `launcher/settings.h` (a `ChoiceSpec` list each, like
     `kTextureQualityChoices`), `launcher/main_qt.cpp` (near
     `car_reflections`, about :347) and `launcher/main_win32.cpp` (about
     :667). Docs: `docs/settings.md` (the settings table and the Video
     tab's list), `docs/renderer.md` ("Resolution, fullscreen and the
     window", the flags table), the comments in `itc_recomp/itc.toml`.
   - Look: at `default`, none. At `1x`, shadows and reflections as sharp as
     at 720p.

2. **Done (2026-12-20): the frame shown from its own target, the shown image only when needed, D3D11 clearing only the bars.**
   **The shown image is a full extra pass.** Medium.
   - Where: `native/passes.cpp:1229-1234` blits (or resolves) the frame
     into `s.shown`, an RGBA16F image (`kShownWidth` x `kShownHeight` times
     the scale, made near :962-968). On D3D11 that blit is a draw
     (`BlitImage`, about `backend.cpp:2926-2947`). Then `Backend::EndFrame`
     (about `backend.cpp:1222-1238`) clears the whole back buffer and draws
     the shown image into it.
   - That's two full-screen passes and a clear to present; at 4K about
     three times 33 MB a frame.
   - Fix: fit the frame target straight into the back buffer. Keep the
     shown image only when it's needed (`--xbox_gamma`, dumps,
     `--native_renderer_show_resolve`), or make it RGBA8 (the frame it
     holds is 8-bit). When the sizes and formats match, `CopyResource` or
     `ResolveSubresource` straight into the back buffer. Clear only the
     black bars, or nothing when the fit covers the back buffer.
   - Look: none.

3. **Done (2026-12-20): resolved straight into the frame (`kResolveIntoFrame`).**
   **The 3D view is resolved, then drawn over the frame.** Medium.
   - Where: `app_start_up/scene_target.cpp:269-276` (`RecordPasses`, race
     mode 1). The 2x MSAA RGBA16F view is resolved into the RGBA8 scene
     texture (a `DrawResolve` pass, `Texture2DMS.Load` in the HLSL; the
     exponent bias forces a draw), then a 1280x720 quad copies that into
     the 8-bit frame before the HUD.
   - Fix: resolve straight into the frame target and drop the quad.
     `docs/renderer.md` ("What's left") already lists it.
   - Look: none.

4. **The scene target is RGBA16F; R11G11B10F might do.** Medium, a guess.
   - The game's format was 7e3 (2_10_10_10_FLOAT, 32 bits with a 2-bit
     alpha), drawn as `R16G16B16A16Float` (`docs/renderer.md`, "Render
     targets"). That doubles the bandwidth of the biggest target, at 2
     samples, and of its two or three full-resolution resolves.
   - `post/bright_pass.frag` reads only `.rgb`. Check first that no
     material blends with destination alpha and that no reader uses the
     scene's alpha.
   - The glow's quarter and eighth surfaces (`post_effects/create.cpp:209-216`)
     could change too. Keep the glow history at 16-bit
     (`native/textures.cpp:2530-2547` says why).
   - D3D11: R11G11B10_FLOAT render targets work at feature level 10_0;
     MSAA on them needs 10_1 (10_0 has no MSAA here anyway).
   - Look: slightly less precision (6- and 5-bit mantissas against 7),
     probably invisible. Compare frame dumps.

5. **Done (2026-12-20): `kResolveDiscardSource` on the TargetFilter and glow resolves; 0 copy-backs a frame in a race (2-4 before), 3 left at 10_0.**
   **Copy-backs after a hand-over.** Low to medium, a guess.
   - Where: `RestoreContents` (`native/passes.cpp:583-604`, from
     `BeginRendering` at about :456-467) copies the old image back when a
     handed-over target is bound again before a clear.
   - TargetFilter (`post_effects/record.cpp:319-334`) draws into the same
     surface twice, resolving after each; the second bind copies back a
     whole image that an opaque full-screen quad then overwrites. The glow
     chain may do the same.
   - Check: the 5-second log's "copied back" count.
   - Fix: a discard (don't-load) op before a full-target opaque quad, so
     no copy-back is needed.

6. **Two or three full-resolution MSAA resolves of the scene a frame.** Low
   to medium. The glow (`post_effects/record.cpp:832`), the motion blur
   (:419), the color filter (:223, attract replay only) and the final
   resolve each resolve through a shader (the exponent bias forces a draw).
   Targets 3 removes one.

7. **Done for passes 4-9 (2026-12-20): `reflection_rate = "reduced"` (default `"full"`).**
   **Offscreen passes redraw every frame.** Medium at high frame rates, a
   guess. The 360 drew passes 4, 11, 12 and 19 at 30 a second; uncapped
   (`--delta_time`) they're drawn every frame. Drawing reflection pass 4
   (and perhaps the ground shadows) only on logic passes would cut that.
   Look: the reflections lag slightly. Not the minimap: it turns with the
   car and would visibly step.

8. **Cube faces 5-9 may draw for nothing.** Unknown. In camera mode 1,
   passes 5-9 draw the scene five more times, but their resolves have a
   face other than 0, which sets `level_or_slice` (`cameras/cameras.cpp:1315`),
   so they're skipped (`native/passes.cpp:1077`) and the drawing is
   wasted. Check the 5-second log's "skipped" resolves in a race; if it's
   not zero, don't draw passes 5-9 (`cameras/cameras.cpp:890-894`). Mode 0
   (probably the default) draws pass 4 only.

## Shaders (`native/glsl/scene/`, `native/generated_scene_*_hlsl.h`)

The HLSL matches the GLSL in each case below (SPIRV-Cross output).

1. **Done (2026-12-20): the reads at level 0 inside `if (projected)`, the mask in the branch ("Best first steps").**
   **The lit course shader reads 22 textures a pixel when projection is off
   (checked; `docs/less-cpu.md` GPU 1).** High.
   - Where: `course_lit_projected.frag:169-178`: 16 shadow taps, 4 mask
   reads and 2 projector reads outside any branch, "so their levels'
   derivatives are defined"; the HLSL
   `k_hlsl_scene_lit_projected_ps_0..6` (`generated_scene_course_hlsl.h`,
   about lines 3170-3360) is the same.
   - `UseProjTex` (`projected`, `scene_pass[kPassFlags].x`) is false in the
   camera passes keyed before 161: the mirror (3), the reflection pass 4
   and the cube faces 5-9 (`cameras/cameras.cpp:1268`, `:1321`). All 22
   reads are thrown away there.
   - Fix: the bump shader's pattern (`course_lit_projected_bump.frag:141`,
   `:197-201`): the reads inside `if (projected)`, with `textureLod(...,
   0)` / `SampleLevel` so derivatives aren't needed. Edit all seven HLSL
   blocks and their SPIR-V by hand.
   - Look: none.

2. **Done (2026-12-20): behind the uniform branch in `car_ps_25`, `27`, `28` and `29`; the gather or comparison sampler option is still open.**
   **The car shadow's 16 taps run with projection off (`docs/less-cpu.md`
   GPU 2).** Medium.
   - Where: `cars/lit.frag:383-384` computes `shadow_taps` before testing
   `UseProjTex`; the HLSL at about `generated_scene_cars_hlsl.h:5531`,
   `6264`, `6690`, `7111`, with `Sample`, not `SampleLevel`.
   - Fix: the uniform branch plus `SampleLevel`.
   - Optional (softens the look slightly): four `GatherRed`s or a
   comparison sampler (`SampleCmpLevelZero`) in place of 16 point taps,
   for the course too.

3. **Every course and car pixel shader can `discard` (checked;
   `docs/less-cpu.md` GPU 3).** Medium to high.
   - Where: the alpha test takes its function from the material block, and
   function 7 ("always", written when the test is off:
   `draws/course_draws.cpp:196-199`, `draws/cars/cars.cpp:798`) still
   compiles the `discard` in: `course_lit_projected.frag:246`,
   `course_vertex_color.frag:99`, `course_vertex_color_world.frag:213`,
   `course_lit_projected_bump.frag:275`, `cars/lit.frag:419`,
   `cars/unlit.frag:52`. 35 discards in the course HLSL, 31 in the cars'.
   - Why: a shader that can discard and writes depth makes most GPUs test
   and write depth late, so hidden pixels run the whole lit shader. The
   course has no depth pre-pass.
   - Fix: a no-discard variant of each program, picked on the CPU when the
   function is 7 (a variant bit in `draws/course.h` and the cars'
   program table; one more entry each). Hand-made HLSL and SPIR-V.
   - Look: none. Pairs with Draws 2 (front-to-back sort).

4. **The car lights loop over lights that are off.** Medium, a guess
   (depends on how often point lights 0-3 and directional lights 1-2 are
   black).
   - Where: `cars/lit.frag:296-347` runs `DIRECTIONAL_COUNT` 3 and
   `POINT_COUNT` 4 (`glsl/scene/systems/cars.py:116-119`) every pixel,
   each with a `log2`/`exp2` power and about four NaN-safe
   `scale_color`s; the HLSL is the same (e.g. `car_ps_25` around
   `generated_scene_cars_hlsl.h:5575`). The course skips lights that are
   off (`light_color.w <= 0.5`); the cars don't.
   - Fix: a uniform `continue` when a light's color and specular are both
   zero, or a light count the CPU writes in a spare slot.
   - Look: none.

5. **Done (2026-12-20): the test on the CPU, no pixel shader for the depth-only passes.**
   **The shadow depth pass discards on a per-draw value
   (`docs/less-cpu.md` GPU 4).** Low to medium.
   - Where: `shadows/depth.frag` compares two uniforms (`weight.a >=
   alpha_ref`), so a draw passes or fails whole; `draws/shadows/shadows.cpp:520-538`.
   - Fix: make the test on the CPU (skip the draw), drop the `discard`,
   and use no pixel shader for the depth-only passes (projector and
   self-shadow, write mask 0). The ground-shadow channel passes still
   need theirs.
   - Look: none.

6. **Done (2026-12-20): `D3DCOMPILE_OPTIMIZATION_LEVEL3` (`kCompileFlags`).**
   **D3D11 compiles shaders at the default optimization level (checked).**
   Low, nearly free.
   - Where: `gpu/d3d11/backend.cpp:834-835`, `compile_(..., "main",
   profile, 0, 0, ...)`: flags 0, level 1.
   - Fix: `D3DCOMPILE_OPTIMIZATION_LEVEL3`. The compiled shaders are cached
   in `cache/d3d11_shaders/`, so put the flags in the cache key (or bump
   its version) so old ones aren't reused. Each shader compiles once more
   on first use (about a second each on the low-end test PC).

7. **Loops that may become indexable temporaries in FXC.** A guess; check
   with `fxc /Fc` disassembly. The course's light loop (`for i < 4` with a
   data-dependent `continue`, indexing a local array `light_masks[i]`,
   around line 3300 of the course HLSL) and the cars' light loops. If FXC
   keeps a real loop, the array goes to an indexable temp (local memory on
   NVIDIA). Fix: `[unroll]` on those loops in the HLSL. The 16-tap loops
   unroll anyway (they hold gradient samples).

8. **Per-vertex part index into a constant buffer.** Low to medium.
   `cars/part.vert:57-60`: `car_object[in_part*slots]` indexes by a value
   that varies across vertices, which serializes constant reads on some
   D3D11 hardware. A `StructuredBuffer` (or a buffer SRV) avoids it.

9. **The glow's first bright pass is overwritten (checked; less-cpu.md's GPU
   5).** Medium, medium-high confidence. `post_effects/record.cpp:851-868`
   (`GlowRecord`) draws `kBrightPass` twice into the quarter surface with
   blending off (`StateFrom(false, 0x10001)`); only the threshold (c33.x)
   differs and nothing reads the surface between them. The first is 16 taps of
   the full-resolution frame per quarter pixel, wasted. Fix: record only the
   second, after checking what the original does (`generated/`).

10. **`glow_add` re-reads the frame copy.** Low-medium, medium confidence. It
    outputs `scene + glow`; drawing only the glow with additive blending saves
    a full-resolution read per pixel. (less-cpu.md's GPU 7.)

11. **Per-pixel `textureSize` and a divide in every post and UI shader.** Low,
    high confidence. `scene/post/*.frag` (`kTexelRounding / size`) and
    `ui.frag`'s `Sample` compute a per-draw constant per pixel. Fold it into
    the UVs in `post.vert` or the reader scales. `motion_blur.frag` takes its
    3 taps even when `moving` is false. (less-cpu.md's GPU 8.)

12. **ALU in the lit shaders.** Low-medium on old GPUs. The NaN-safe
    multiplies (`scaled`, `product`, `times`, `scale_color`) run about 4 times
    per light per pixel in the course lit shaders and `cars/lit.frag`; keep
    them only where a light can sit on the surface. Per-draw products are
    computed per pixel (`PntLightColor(i).rgb * MatAmbientDiffuse.w`,
    `DLightSpecularColor * MatSpecularColor`,
    `cars/lit.frag:308,311,332,336`); premultiply them on the CPU. Overlaps
    item 4. (less-cpu.md's GPU 9.)

13. **Interpolants and vertex work.** Low. `course_lit_projected` passes 12
    interpolant locations (7 projection spaces) and its vertex shader always
    does 7 matrix products; a non-projected variant would halve them.
    `cars/part.vert` indexes `car_object` by a per-vertex `in_part` (a
    divergent uniform-buffer index, slow on NVIDIA). The part index is item 8.
    (less-cpu.md's GPU 10.)

14. **`gamma.comp`.** Low (`--xbox_gamma` is off by default): an in-place
    RGBA16F storage-image read and write plus 6 SSBO loads per pixel, as its
    own pass. Could fold into the final copy, or use a 256-entry 1D texture.
    (less-cpu.md's GPU 11.)

15. **Maybe:** the 9-tap Gaussian blur could take 5 fetches with bilinear
    offsets, if its sampler is linear (not verified). (less-cpu.md's GPU 12.)

Clean: no shader writes depth; `resolve.frag` is a plain average; `gamma.comp`
is off by default (item 14). From less-cpu.md's survey: `velocity.*`,
`depth.vert`, `movie.frag`, `blit.frag`, `swizzle.frag`, `resolve.vert`,
`final_color.frag`. No fragment shader writes depth. The HLSL matches the
GLSL. Constants are small blocks per system (course pass 12 vec4 slots, lights
89, material 10); nothing uploads the whole constant array per draw. Half
precision isn't worth it (Fermi ignores `min16float`).

## Draws (`native/scene_draws.cpp`, `draws/`, `scenery_lists/`)

1. **Done (2026-12-20): the pre-pass draws without a pixel shader; the optional equal-test color draws are still open.**
   **The car depth pre-pass runs the full lit pixel shader (checked).**
   High (the mechanism is sure; the size is a guess). Both backends.
   - Where: `RecordPartDepth` (`draws/cars/cars.cpp:1269-1297`) gives each
     pre-pass draw the material's own program (`d.program =
     *ProgramFor(...)`); the only differences are Z write on and
     `write_mask = 0` (`cars.cpp:842-852`). `native/scene_draws.cpp:887`
     then sets `desc.pixel = program->pixel`.
   - So every opaque car pixel in the pre-pass runs `cars/lit.frag` in
     full (3 directional and 4 point lights with specular, 16 shadow taps,
     every texture), only to write depth, and its `discard` stops the
     driver from skipping it.
   - The pre-pass takes only materials without the alpha test
     (`m.info.render_state_96 != 0` skipped; their function is 7), so no
     pixel shader is needed.
   - Fix: for `d.depth` draws, no pixel shader. On D3D11 a null pixel
     shader is legal for depth-only draws, but today the backend falls back
     to `id_pixel` when a pipeline has none (about `backend.cpp:2623`;
     `GetIdPipeline` at about :3376 sets `key.pixel = nullptr` for the ID
     pass), so it needs a real depth-only path. On Vulkan, a pipeline with
     no fragment stage.
   - Then (optional): the color draws of pre-passed materials with Z write
     off and an equal or GEQUAL test, with the no-discard variant
     (Shaders 3), so the pre-pass pays off. If profiles show the cars
     aren't fill-bound, dropping the pre-pass is the alternative.
   - Look: none.

2. **The course isn't drawn front to back (checked).** High when fill-bound,
   a guess.
   - Where: `scenery_lists/model_draws.cpp:1515-1540`: group 0's key is
     `-depth`, depth being element 14 of world times view-projection. A
     course shape's world is the identity, so every course shape gets the
     same key, and the stable sort (`draws/draw_order.cpp:89`) leaves them
     in the order added (area model order, then shape index).
   - Fix: key each solid course chunk by the clip-space depth of its
     bounding box's center (the eight corners at shape +96 are already read
     by `ShapeVisible`). Front to back with the GEQUAL test then rejects
     hidden pixels; it compounds with Shaders 3.
   - Look: none, except possibly coplanar faces drawn in another order
     (check decals and road markings in frame dumps).

3. **The velocity pass draws the whole visible course again.** Medium to
   high, a guess.
   - Where: `course_scenery/draw_area.cpp:243-262`,
     `draws/shadows/shadows.cpp:455-540`, `glsl/scene/shadows/velocity.*`;
     its target is set up in `post_effects/record.cpp:393-415`. On main
     pass types 0-2 every visible shape is drawn again into the 640x360
     velocity target, a draw per material run.
   - The shader computes `old_VP * object_position`: camera motion only,
     with no previous world matrix, so for the course it's a reprojection
     of depth.
   - Fix: compute the velocity in the motion blur's full-screen shader from
     the main depth buffer and the inverse view-projection times the old
     one, and drop the pass (its draws, vertex work and clear). Check
     whether cars draw into the velocity pass with their own motion first;
     if they do, keep a pass for them alone.
   - Look: velocities at full resolution instead of 640x360 (slightly
     sharper edges).
   - To size it now: an A/B with `motion_blur=false`.

4. **The car vertex is 160 bytes.** Medium, a guess.
   - Where: `draws/cars/car.h:83-95`, every element widened to four
     floats; `in_offsets01` and `in_offsets23` repeat a per-material value
     at every vertex.
   - Cars are drawn in the main pass, the pre-pass, the shadow passes,
     reflection pass 4 (and faces 5-9 in mode 1) and the mirror. The depth
     passes read only the position, but with a 160-byte stride every vertex
     is its own cache line.
   - Fix: pack to about 48-56 bytes as the course does (half or snorm
     normal and tangent, unorm8 color, half UVs, a byte part number,
     offsets from the material block), plus a position-only stream for the
     depth passes. Needs `cars/part.vert`, the input layouts and the
     conversion in `draws/cars/cars.cpp`.
   - Look: none (check half-precision UVs on large textures).

5. **Done (2026-12-20): skinned shapes converted once a frame per distinct result, their indices kept; frame meshes in a kept ring (D3D11 still copies with `UpdateSubresource` from the staging ring; a DYNAMIC no-overwrite ring would need backend work).**
   **Skinned car shapes and frame meshes are rebuilt and re-sent every
   frame.** Medium on the CPU and driver, low on the GPU.
   - Where: `draws/cars/cars.cpp:1115-1126`: each draw of a skinned shape,
     in every pass, is converted again into a new 160-byte frame mesh, and
     its unchanged indices are sent again. `native/scene_draws.cpp:315-356`:
     on D3D11 a packet's frame meshes become a new `D3D11_USAGE_DEFAULT`
     buffer every frame (`CreateBuffer` near line 274, then
     `UpdateSubresource`, about `backend.cpp:1774`): creation and
     destruction every frame, and a double copy. (`docs/less-cpu.md`,
     Renderer CPU 1.)
   - Fix: skinned indices in a kept mesh; a shape's vertices converted once
     a frame and shared by its passes (keyed by model, shape, frame); frame
     meshes in a kept DYNAMIC ring written with `MAP_WRITE_NO_OVERWRITE`.
     The backend already has one for its stream arena (`WriteStream`, about
     `backend.cpp:1804`).

6. **Per-draw D3D11 rebinds.** Low on the GPU, CPU side.
   - Each mesh has its own vertex and index buffer, so `IASetVertexBuffers`
     and `IASetIndexBuffer` change on nearly every draw (about
     `backend.cpp:2700`, `2715`). Sub-allocating meshes from a few large
     buffers would let neighboring draws skip them.
   - `MakeTextureSet` reuses only the previous draw's set
     (`native/scene_draws.cpp:767-775`); otherwise it builds and hashes one
     each draw.

7. **The scene's passes, for sizing.** The course is drawn in the main
   view, mirror pass 3, reflection pass 4 (and faces 5-9 in mode 1), the
   projector passes 10/13/16 and the velocity pass. A cheap win would be a
   shorter far distance or coarser detail for pass 4 (and 5-9): less
   detail in the car reflections. Size these passes first with A/B runs of
   `car_reflections=false`, `hud_mirror=false` and `motion_blur=false`.

## Textures (`native/textures.cpp`, `layer_arrays.*`)

Mostly fine. What the code does now:

- BC1/2/3/5 stay compressed on both backends. On D3D11 a BC image whose
  base size isn't a multiple of 4 is decoded to RGBA8 on the CPU
  (`gpu/d3d11/backend.cpp:1549-1552`, `1733-1742`): 4-8x its size. Probably
  a few small textures; count them before doing anything (pad to whole
  blocks).
- Only 4_4_4_4 is widened (to 8_8_8_8, `native/textures.cpp:623`, `1481`),
  UI and sprites only. Leave it (D3D11.1's B4G4R4A4 isn't on Windows 7).
- Textures from memory have the game's whole mip chain, uploaded from its
  data; `texture_quality` drops top levels.
- Resolve destinations have one level (`native/textures.cpp:1290`, `t.levels
  = t.resolved ? 1 : ...`). Only worth mips if something resolved is drawn
  much smaller than its size.
- No per-frame re-uploads or hashing: reloads come only from recorded
  writes. Layer-array copies happen only when a texture moves in or an
  array grows or is trimmed (`native/layer_arrays.cpp:441-505`).
- D3D11 uploads are `UpdateSubresource` from the 32 MB staging, plain
  system memory there (`backend.cpp:1722-1758`): CPU time at load, nothing
  per frame.
- Samplers are shared by their description.

One item to measure:

1. **16x anisotropic by default on the course's and cars' textures.**
   Medium, a guess.
   - Where: `native/textures.cpp:2744` (default `"16x"`), `2789-2797`;
     D3D11 at about `backend.cpp:1400-1405`, Vulkan at about
     `gpu/vulkan/backend.cpp:2170`. It applies to the "world" samplers
     (linear, linear, linear with mips) only; the game used 2x on the
     course and trilinear on cars. UI, post, shadows and cubes keep the
     game's sampling.
   - Cost: 16x can raise texture time noticeably on Fermi and integrated
     GPUs at oblique angles (the road).
   - Fix: a lower default (4x or 8x), or one by feature level (10_x: 4x),
     after an A/B of `--texture_filtering=game` against `16x`.
   - Look: a slightly softer distant road.

## Function rows

None were learned in this survey: the functions it met are already in
`docs/functions/` (`Model::IsShapeVisible` sub_825951E0,
`Model::DrawShapeDepth` sub_82596D48, `Scenery::DrawArea` sub_820F3B70).
