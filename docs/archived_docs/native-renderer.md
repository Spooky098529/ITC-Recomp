# Native renderer

**History (2026-12-19):** this renderer drew the game's 360 render
commands. Since the PC renderer (`docs/archived_docs/pc-renderer.md`) and the shader
rework's step 5 (2026-12-18, `docs/archived_docs/shader-rework.md`), the command list,
its replay, the translated shaders, the guest memory mirrors and the
vertex arena are deleted: the game hands our renderer lists of draws
(`src/draws/`), drawn with hand-written shaders
(`src/native/glsl/scene/`) through `gpu::Backend` (`src/gpu/`: Vulkan, or
D3D11 on Windows). Most of the design, code map and flags below are
history; what still holds is noted where it's used (the textures, the
gamma pass, the frame dumps, the window and resolution code in
`native/renderer.cpp`).

A renderer that draws the game's render commands with Vulkan directly,
replacing the emulated GPU (`librexgpu-xenos.so`) and moving the project
away from the ReXGlue SDK. Why: the emulated GPU limits the frame rate
(see "Historical: what limited the frame rate under the emulated GPU" at
the end), and the game's command list is a
narrow boundary to draw from (see `gpu-functions.md`, which holds what's
known about it; this file is the plan and its progress, and its last
section, "Performance: the render thread", the work on the renderer's
speed).

## Decisions

- **Our own window and swapchain**, in `itc_recomp/src/native/`, not the
  SDK's presenter. SDL is used for the window: it's third-party, and the
  process has one copy of it (in `librexruntime.so`), whose event loop the
  SDK runs on the main thread. Window calls go to the main thread through
  `SDL_RunOnMainThread`; events for our window are ignored by the SDK's
  loop (it dispatches by window id).
- **Vulkan loaded at runtime** through SDL (`VK_NO_PROTOTYPES`, our own
  function table), so the build needs no Vulkan library. Headers come from
  the SDK's third-party copy of the Khronos headers.
- **Shaders: reuse the SDK's Xenos-to-SPIR-V translator**, to stay (the
  user's call, 2026-10-14: it works well). It's SDK source compiled into
  our own library and doesn't need the emulated GPU. The plugin builds it with hidden symbols, so
  `itc_recomp/CMakeLists.txt` compiles its sources into a static library of
  ours (`itc_xenos_shaders`: the shader, translator and SPIR-V sources,
  `format/ucode.cpp`, `util/draw.cpp`, `registers.cpp`). The translator
  reads the `dump_shaders` setting, which only the plugin defines; we
  supply an empty one in `src/native/shaders.cpp`. `util/draw.cpp` defines
  two GPU settings of its own (`half_pixel_offset`,
  `resolve_resolution_scale_fill_half_pixel_offset`), which are then
  registered twice; setting them on the command line may reach only one
  copy.
- **Guest memory is mirrored, not imported** (a mirror per frame in flight
  since milestone 4). The translated shaders read
  vertices (and the index buffer is read) from one storage buffer laid out
  like guest physical memory. Importing guest memory itself
  (`VK_EXT_external_memory_host`) was the plan, but RADV refuses it:
  `vkAllocateMemory` returns `VK_ERROR_INVALID_EXTERNAL_HANDLE` both for
  the whole 512 MB and for a single 64 KB range in use (shader microcode),
  so it's the kind of memory (a shared mapping of the emulator's memory
  file), not unallocated pages (2026-10-13). Instead, a 512 MB host-visible
  buffer mirrors it at the same offsets, and before each draw its index
  range and the vertex buffers its vertex shader fetches from (the shader's
  vertex fetch constants: address in word 0, size in words in word 1 bits
  2-25) are copied in, each range once a frame. This copies static meshes
  every frame; tracking which ranges changed is for later. (Later: only
  ranges memcpy wrote since, see "Buffers"; since v0.3.8, with
  `--native_renderer_mirror_by_tick` and `--native_renderer_mirror_to_both`,
  on by default, the mirrors take memcpy's writes at frame starts and
  draws don't copy at all, see "Hypothesis to test: the mirrors updated
  once a tick".)
- **Development mode first**: with `--native_renderer`, the replay hooks
  draw natively *and* still call the graphics library, so the emulated GPU
  keeps rendering the game's own window and the two can be compared side by
  side; the game stays playable throughout. Input goes to the game's
  window, not ours. An exclusive mode, which stops calling the library,
  comes at milestone 6.

## Milestones

| # | Milestone | Done when | Status |
|---|---|---|---|
| 1 | **Skeleton**: `--native_renderer` creates our own Vulkan device, window and swapchain; the replay hooks pass each frame's commands to it. | A window clears and presents every frame. | Done (2026-10-13): presents every frame in menus (30 fps) and races (113-128 fps, ~26,800 commands and ~2,900 draws a frame), the game unaffected. |
| 2 | **Main view geometry**: vertex and index buffers read from guest memory, shaders translated, render states mapped to pipelines. | Race geometry is visible in our window, untextured. | Done (2026-10-13): the cockpit view's geometry, the right way up, solid, with the game's colored lighting on white placeholder textures (screenshot checked). |
| 3 | **Textures**: untile and upload (mostly BC1-BC3), samplers from the fetch constants. | The main view looks right without effects. | Done (2026-10-13): signs, gauges, fences, buildings and road textured correctly (screenshot checked); what comes from resolves is still missing. |
| 4 | **The other passes**: each pass renders into a Vulkan image of its resolve's size and format; resolves become copies. | Shadows, reflections and the mirror work. | Done (2026-10-14): every pass draws, inline vertex draws included; clears and resolves work; the user saw the car's shadow, the mirror and the reflections right in our window (cockpit and third person), and the resolves match the emulated GPU's (`--readback_resolve=full`), except its blocky bloom. Menus not checked. |
| 5 | **The final frame and the menus** (still in development mode): post-processing, HUD, the frame's end, then every menu screen. | Races and menus look as in the game's window, side by side. | Done (marked 2026-10-19): the final frame with the HUD shows (checked by the user in a race); menus' tiled 3D views fixed; the renderer has drawn races and menus on its own since exclusive mode (milestone 6) and shipped as the only renderer. Not done: a screen-by-screen comparison of every menu against the emulated GPU. |
| 6 | **Exclusive mode**: the emulated GPU gets no work and then isn't loaded at all; the graphics library is kept for what our renderer needs from it (see "Plan for milestone 6"); then measure. | The GPU plugin isn't loaded; frame rate measured against the emulated GPU. | Done (2026-10-14): the plugin isn't loaded (exclusive mode is on by default); measured: 135 fps mean uncapped against the emulated GPU's 155, then ~235 after the speed work (step 5; holds the 144 cap in an attract race). The library's remaining packet writers moved to milestone 7 (the user's call); the frame's end (step 6) measured at ~0.2% of the render thread and left as it is. |
| 7 | **Known issues cleanup**: what's under Known issues below (the boot movie, an in-game movie locking up the game, the bloom's ghosting (fixed 2026-10-15), motion blur at the tick's length, gamma (done: `--xbox_gamma`, off by default), textures replaced in memory (fixed 2026-10-15), textures never freed (fixed 2026-10-19), the library's remaining packet writers, further speed work on our renderer, the freezes while driving to re-examine). | The known issues are fixed or accepted. | In progress (2026-10-19): done are the bloom's ghosting, gamma, textures replaced in memory, textures never freed, and the speed work's big known costs (~135 to ~486 fps uncapped); the in-game movie lock-up and the freeze while driving no longer happen (not seen in extensive testing since, the user's call); open are the boot movie, motion blur at the tick's length, the remaining packet writers. The missing window's error was dropped (not worth it, the user's call). |

## Progress on milestone 2

- After each draw's library call (`Renderer_AfterCommand`), the bound vertex
  and pixel shaders are read from the device (+12436, +12432), their
  microcode read through physical memory, and translated to SPIR-V
  (`src/native/shaders.cpp`, cached by hash and register count). In a run
  through the menus and attract mode: 76 shaders translated, none failed,
  every draw had its shaders. Their hashes match the plugin's dumps (whose
  `.bin` files hold the words byte-swapped to little-endian).
- `src/native/main_view.cpp` draws the main view (the render target with
  pitch 1040, 2x MSAA, format 12), command 18 with one item only, into a
  1280x720 RGBA16F target of ours, copied to the window at the end of the
  frame. Per draw: the register file is rebuilt from the device's shadow
  (`src/native/state.cpp`), the shaders translated, the constants written
  to a per-frame ring (system constants as the plugin computes them for
  what these draws use, the shader's float constants packed, bool/loop and
  fetch constants as is), a pipeline made from the registers (topology,
  primitive restart, cull, depth, blend of target 0, color mask), and the
  draw recorded with the base vertex as a system constant (the shader adds
  it after byte-swapping the index). Textures are white 1x1 placeholders
  of the declared type. The scissor comes from the device (render state 200 at
  +11600, rectangle at +12416), not the registers: the window scissor
  registers aren't in the shadow's flushed blocks and read as zero (which
  first skipped every draw as invisible).
- First result (attract-mode race, 2026-10-13): ~950 main view draws a
  frame drawn, ~80 not yet supported (other draw commands, several items),
  41 pipelines, 39 shaders, no failures; ~15 MB a frame copied into the
  mirror; the game at 100-125 fps instead of 130-150 with the renderer on.
  The viewport comes out as 0,0 1024x576, as expected. Seen in the window: the
  dashboard, gauges, pillars, walls, overpass, lamps, buildings and road all
  in place and solid; the game's colored light (magenta, green, blue) on
  the buildings and the opponent's red tail lights. The target was then cut
  to the view's 1024x576.

## Progress on milestone 3

- `src/native/textures.cpp` loads textures itself (not the SDK's texture
  cache): the fetch constant's layout (as the SDK reads it: mip range, base
  and mip addresses), the 360's tiled addressing, mips padded as levels of
  a power-of-two texture, the packed mip tail, rows and row counts padded
  to 32 blocks, layers to 4 KB; byte swaps per the fetch constant;
  `4_4_4_4` converted to RGBA8, DXT1/2_3/4_5 as BC1-BC3. 2D (and stacked)
  and cube only. Images are keyed by the fetch constant's data fields (not
  swizzle or sampling); a view per swizzle (the translator expects the
  swizzle in the view, with missing components repeating the last one).
  Uploads go through a 64 MB staging buffer per frame in flight, into a
  command buffer submitted before the frame's; a texture whose staging
  doesn't fit waits for the next frame. Loaded textures are reloaded when
  the library's memcpy writes their memory (since 2026-10-15; before, they
  were hashed again now and then: see `texture-handling-optimization.md`).
- Samplers from the fetch constant (filters, clamp modes, border, mip
  range, anisotropy) with the shader's fetch instruction overriding the
  filters. The texture's post-swizzle signs go into the system constants;
  signed bindings get the unsigned view (no signed textures expected).
- Texture descriptor sets are allocated per draw from a per-frame pool,
  shared between draws with the same views and samplers.
- First result (race, 2026-10-13): 408 textures, 50.7 MB, loaded in the
  race's first frame without deferring, none reloaded; 18 samplers; ~101
  fps. Unsupported: `24_8_FLOAT` (the shadow depth map). About 2,200
  lookups a second find a texture of another dimension than the shader
  declares (now logged with an example). Still wrong, all for milestone 4:
  the mirror is black, and some buildings show the rainbow effect (not
  resolve targets, as guessed then: see "The rainbow effect").

## Plan for milestone 4

What's known is in `gpu-functions.md`: the passes of a race frame ("A race
frame's passes"), the command items ("Pass command items") and surface and
texture objects ("Resources"). The approach:

1. **Track the bound targets**: handle commands 23, 24, 29, 34/35 (or
   read device +12184.. and +12200 per draw, as the main view check does
   now) and draw every pass, not only the main view: a render target per
   distinct surface setup (EDRAM base, pitch, format, MSAA), with its
   depth. Begin and end dynamic rendering when the targets change.
   Pipelines then need the target's format and sample count in their key.
2. **Clears** (command 26) as attachment clears or load ops (decode the
   flags first).
3. **Resolves** (command 25): copy (or resolve, for MSAA) the source rect
   of the bound target into a Vulkan image of the destination texture's
   size and format, and register that image in the texture cache under the
   destination's base address, so later draws sampling that fetch constant
   get it instead of loading guest memory (which holds garbage: the
   emulated GPU doesn't write resolves back). Depth resolves
   (`24_8_FLOAT`) need a depth-to-color copy (a small shader) into a
   format the shaders sample (R32_SFLOAT, as the translator expects for
   depth textures: check). Format conversions on resolve (7e3 to
   16_16_16_16, the `0xF4000000` flags' likely exponent bias) need
   checking against the emulated GPU's output.
4. The black mirror went once resolves fed the texture cache; the rainbow
   effect didn't (it was the vertex shader patching, see above).
5. The textures logged as "of another dimension than declared": car
   paint shaders (see "Progress on milestone 4").

## Progress on milestone 4

- `src/native/passes.cpp` (was `main_view.cpp`) draws every pass. A target
  per bound surface, keyed by color or depth, EDRAM base, pitch, MSAA and
  the format drawn in (7e3 and its blending variant share RGBA16F; the
  fixed-point -32..32 formats are drawn as floats); sized to the pitch and
  as many rows as the EDRAM holds from its base. Bound surfaces are read
  from the surface objects (device +12184.., +12200; +24 surface info, +28
  color or depth info). Render target slots 1-3 hold target 0's surface
  in the menus (not extra targets).
- **Clears** (command 26): flags decoded from the library (`sub_8229FC40`):
  bits 0-3 render targets 0-3, `0x10` Z, `0x20` stencil; color is a
  D3DCOLOR (ARGB). The library clips the clear to the viewport and scissor;
  we clear the whole target (see "Clears' rectangles" below). Rects at +12
  (16 bytes each), not used.
- **Resolves** (command 25): the handler calls `Resolve(flags, src rect
  (+8, field bit 0), dest texture (+24, bit 1), dest point (+28, bit 2),
  level +36, slice +40, clear color bytes +44 (bit 3), Z +48, stencil +52,
  parameters +56 (bit 4))`, the XDK's argument order. Flags as the XDK's
  D3DRESOLVE: bits 0-1 render target, `0x4` depth, `0x100` clear the
  target after, `0x200` clear depth and stencil, bits 26-31 a signed
  exponent bias (`0xF4000000` = -3). No other bits seen in a race. Drawn
  with our shaders (`src/native/glsl/`, compiled to checked-in headers by
  `compile.sh`): samples averaged, depth as R32_SFLOAT, scaled by the
  bias, into an image per destination texture (keyed by base address),
  which the texture cache hands out instead of guest memory.
- What the resolves are, from dumps (2026-10-13): 0-2 the 512x512
  projected texture (empty: its draws aren't drawn, see below); 3 the
  1024x1024 cleared one (zero); 4 a depth map seen from low on the car,
  looking down the road (the headlights' shadow map, likely); 5 a second
  depth map; 6 the mirror (rear view, right); 7 the paint's reflection map
  (a road view, right); 8 **the minimap's road outline** (not "processing
  7" as guessed in `gpu-functions.md`); 9 the 16_16 pass; 10-23 the HDR
  copy and bloom chain (bloom empty: drawn with inline vertices); 24 the
  1280x720 frame. The post-processing destinations sit at different heap
  addresses each race.
- Shaders are now translated per vertex/pixel pair with the interpolators
  the pair connects and PsParamGen, as the plugin's pipeline cache does;
  with all 16 on, a pixel shader reading one its vertex shader doesn't
  write got undefined values. Depth bias (render states 204/208: registers
  `0x2380`-`0x2383` at device +10704, now read) is set per draw as the
  plugin sets it (~110-130 draws a frame use it).
- **Inline vertex draws** (commands 15 and 19, 2026-10-14; see "Inline
  vertex draws" in `gpu-functions.md`): BeginVertices and End are wrapped
  (`replay_hooks.cpp`), and each draw is drawn at End
  (`Passes::InlineDraw`), when the vertices are in place and the shadow
  holds its state (command 15 changes render state 304 between items, so
  after the command would be too late). The vertices are copied into the
  mirror past guest memory (each mirror is 512 MB plus built-in index
  buffers plus 4 MB of inline vertices), and vertex fetch constant 95 is
  pointed there (the translator doesn't mask the address), with 93-94 and
  VGT_INDX_OFFSET as BeginVertices writes them. Rectangle lists use the
  translator's vertex shader expansion (`kRectangleListAsTriangleStrip`:
  each invocation runs the guest shader for the rectangle's 3 vertices and
  makes the 4th) drawn as two-triangle strips with a built-in index
  buffer, as the plugin's primitive processor does without a geometry
  shader; quad lists use a built-in index buffer as triangle lists
  (v0 v1 v2, v0 v2 v3). ~100-140 inline draws a frame in a race; no draws
  unsupported any more. Compared with the emulated GPU's resolves
  (`--readback_resolve=full`, see Tools): the projected texture (resolves
  0-2, the underglow), the 1024x1024 one (3), the paint reflection map
  and the 16_16 pass match; the bloom chain (11-22) is smooth in ours and
  blocky in the emulated GPU's, and the user judged ours (and our motion
  blur) the more correct.
- The minimap's player triangle comes from the second command table (see
  "Single commands" in `gpu-functions.md`): its helper draw
  (`sub_8258F5C0`) is wrapped as command 15, and drawn since.
- **Red and blue swapped in resolves** (fixed 2026-10-14): the mirror,
  the paint reflections and the minimap triangle showed red and blue
  exchanged (an orange lane line blue in the mirror; seen by the user side
  by side with the game's window). The library's Resolve (`sub_822AFA58`)
  writes RB_COPY_DEST_INFO straight into the ring, not the shadow
  (endian | format << 7 | number << 13 | exponent bias << 16 | swap <<
  24), and sets copy_dest_swap when the destination texture's swizzle
  takes X from another component than the first (fetch word 3 bits 1-3):
  memory holds the texture as BGRA and its swizzle swaps it back when
  sampled. Our resolve shader now swaps red and blue then too. (Earlier
  this was put down to the read-back copy, wrongly: the read-back data is
  stored swapped, as the GPU stores it, and ours now matches it.) The
  resolve's format remap, for reference: destination 54 → color format 7,
  55 → 16, 56 → 17, 27 → 30, 28 → 31, 29 → 32, 22 and 23 → 6.
- **Clears' rectangles** (2026-10-14): in a race no clear has rects, and
  every clear's viewport starts at 0,0 and covers the pass's drawn area
  (1280x720, 1024x576, 512x512, 1024x1024, 256x256, 512x288; the bloom
  target's 8192x8192, i.e. unbounded) with the scissor off. So clipping
  to them would clear only what's drawn anyway, and clearing the whole
  target is kept. Menus not checked.
- **Textures of another dimension than declared** (2026-10-14): the
  ~800-1,800 lookups per 5 s are car paint pixel shaders
  (`919CB09ADFA6FA77`, `7ECFFC514C780F01`, main view, one to eight draws
  a frame) declaring a cube map at fetch constant 6 while it holds the 2D
  256x256 paint reflection map (resolve destination `1EC39000`). (The
  earlier example, a DXT1 cube in a 2D slot, wasn't seen again.) The
  plugin binds a null descriptor for a dimension it can't use (a 2D fetch
  takes 1D, 2D or 3D, a cube fetch only a cube), which reads as zero; we
  now bind zero (transparent black) placeholders for these too, instead of
  the white ones kept for textures that can't be loaded. Hardly visible:
  in 14 snapshots of an attract race those draws wrote 37 pixels in one
  and 2 in another. The log names each shader and texture once
  ("dimension mismatch").
  Fixed 2026-12-11 (`texture-issues`): only resolve destinations were
  counted in `mismatched_total`, which `BuildTextureSet` watches to pick
  the zero placeholder, so a texture from game memory of another
  dimension got the white one. In the front end the cube-mapped trim
  (`ps_08`, `919CB09ADFA6FA77`: the spoiler's uprights, the door's trim
  line) gets asset 141's first texture there (`[0x8296B8F0]`, 2D DXT1
  1024x1024, `functions/car-scene-draw.md`) and drew white; both paths
  count now (as SBX-Recomp's `894d586`). The game binds a 2D texture to
  this cube slot in races and the front end alike; 360 footage shows no
  reflection on the trim (the user, 2026-12-11), so black matches. The counter is a workaround
  (the lookup could return why it failed instead).
- Render targets 1-3 and resolves to a level or slice other than 0: none
  in a race (the per-5 s log shows 0 draws with targets 1-3 bound to
  another surface than 0, and 0 resolves skipped; 2026-10-14), so nothing
  to do for races. Menus not checked.

### The rainbow effect (fixed)

Buildings, pillars and overpasses showed smooth rainbow gradients (and
green or red tints) instead of their own colors, on and off; the game's own
window showed them right. **Fixed 2026-10-14 (`88f2c28`)**: those draws ran
a vertex shader patched for another vertex declaration.

- The library patches a vertex shader's vertex fetch instructions for the
  bound declaration (see "Vertex declaration" in `gpu-functions.md`). When
  the GPU may still be using the shader's microcode, it can't patch it in
  place: `sub_822AEBF0` copies the microcode into the command buffer
  (IM_LOAD_IMMEDIATE) and patches the copy. The object's own microcode
  (+48) stays patched for the previous declaration, and +24 still names
  that one. We translated the object's microcode, so ~100-400 draws a
  frame fetched vertices with another declaration's layout: in the case
  looked at, the color and texture coordinate stream (12 bytes a vertex)
  read with an 8-byte stride, giving garbage vertex colors and texture
  coordinates.
- Now `sub_822AE340` (the patcher) is wrapped: when it patches a copy, the
  patched bytes are kept with the shader object and the declaration id, and
  a draw whose object is patched for another declaration than the bound
  one uses them (`g_loaded_vertex_shader`, `replay_hooks.cpp`). The log
  counts these draws, and logs draws still mismatched (none since).
- Why it depended on timing: the copy is made only while the emulated GPU
  hasn't finished with the shader, so frames recorded slowly (dumps,
  `--native_renderer_serialize`) mostly patched in place, and looked right.
- The same fix ended the draws reading vertices past their fetch
  constant's size (25-70 a frame): those were wrong strides too.
- Misleading leads, for the record: leaving out pixel shader `F3C0D413`
  (the cockpit's gauges) with `--native_renderer_cycle` seemed to remove
  the effect, but that was a single frame of an effect that comes and goes;
  attract races (no cockpit) showed it all the same. The color write mask
  (now normalized as the plugin does it), PsParamGen (no draw uses it), the
  base vertex and index range, mirror copies overwriting each other
  (`--native_renderer_check_clobbers`: none) and stale textures
  (`--native_renderer_verify_textures`: no change) were all ruled out on
  the way. What found it: periodic dumps at full speed
  (`--native_renderer_dump_every`) with the draw IDs naming the draws;
  `--native_renderer_base_level_only` showing the gradients didn't come from
  the texture; then the shader dumps showing the same program with
  different vertex fetch strides on one vertex buffer.

## Progress on milestone 5

Restructured on 2026-10-14 at the user's request: the menus moved into
milestone 5, and milestone 6 is now the full disconnect from the emulated
GPU (exclusive mode) and the frame rate measurement.

- **The final frame is shown** (2026-10-14): `sub_8258D998` (the front
  buffer resolve at the frame's end, outside the command list) is wrapped
  (`replay_hooks.cpp`) and the window shows what render target 0 holds
  then (`Passes::FrontBufferResolve`), instead of the main view. Logged
  in a race: `Resolve(device, flags 0, no rect, front buffer, no point,
  level 0, slice 0)` from render target 0 = the pitch 1280, no-MSAA,
  8_8_8_8 surface at EDRAM base 0, into a 1280x720 8_8_8_8 (format 6)
  front buffer. The device is the video output's (+140, `40021B00`);
  the device pointer at `0x8296BD90` reads 0 there, so it seems to be set
  only during the replay. Frames without a front buffer resolve still
  show the main view.
- The last pass (saved targets, viewport 1280x720) in an attract race is
  two inline strips: the upscale (sampling the 1280x720 format 54
  resolve destination, the view in its top-left 1024x576) and the
  "Import Tuner Challenge" logo (a 208x128 texture). Attract races have
  no HUD; the grayscale in some attract shots is the attract mode's own
  effect (the user confirmed).
- **Checked by the user in a free run race (2026-10-14, cockpit view,
  side by side):** the whole HUD shows in our window as in the game's
  (minimap with its triangle and place name, mirror, gauges, gear, speed,
  ASSIST bar); the only difference seen is the known gamma (ours lighter).
  81-98 fps in the race with the renderer in development mode.
- **Predicated tiling** (2026-10-14; see "Predicated tiling" in
  `gpu-functions.md`): the menus' 3D views were missing (black) because
  they're drawn with predicated tiling, whose resolves (command 33) we
  didn't make, into a surface too tall for its EDRAM-sized target. Found
  by logging the library's draws and resolves made outside the commands
  that usually make them (`replay_hooks.cpp`, once per caller): Resolve
  from command 33. Now targets made while tiling (between commands 32 and
  33) are keyed apart and as large as the tiles together (1280x720), are
  cleared at command 32 with its clear values, and the library's Resolve
  is wrapped: in command 33 each tile's resolve is made from its
  arguments, with the clears after it only on the last tile (we draw the
  whole surface at once). The user saw the menus right after this. Races
  unaffected (same snapshots).
- **The boot movie isn't drawn** (left for later, the user's call,
  2026-10-14): see Known issues.
- Seen on the way (fixed above): in the menus our window drew the 2D
  interface right but not the 3D car on the Free Run screen (car, floor
  reflection, light beams) nor the Course In screen's night city picture
  (black in ours). The menus also log ~6,000 lookups per 5 s of a texture
  of another dimension than declared.

## Plan for milestone 6

Agreed with the user on 2026-10-14. **Kept**: the game's graphics library
(the Xbox 360's Direct3D, recompiled guest code, not the SDK): its shadow
is what we translate, and it does work we'd otherwise rewrite (combining
SQ_PROGRAM_CNTL, patching vertex shaders for their declaration, inline
vertex space). The SDK's shader translator and runtime also stay.
**Dropped**: the emulated GPU (`librexgpu-xenos.so`), not loaded at all by
the milestone's end.

What's known of how the library reaches the GPU (2026-10-14, from the
generated code):

- **The kick**: `sub_8229E3F0(device, pairs, count)` writes an
  INDIRECT_BUFFER packet (`0xC0013F00`, address, size) per (address,
  size) pair into the primary ring (base device +13496, size mask +13500,
  write position +10820, waiting for room with `sub_8229DCC0`), then
  writes CP_RB_WPTR (`0x7FC80714`). That write is the only place the
  emulated GPU is handed work. (With +10809 bit 1 set it calls an object
  at +19980 instead: not looked at.)
- **The GPU's progress** is a block the GPU writes, pointed to by device
  +10768, read by every wait: +0 against the command buffer position
  +10780 (`sub_8229E908`, the ring space wait, 46% of the render thread);
  +4, a counter in `sub_8229DC28` (likely swaps); +60 the primary ring's
  read pointer (`sub_8229DCC0`).
- **VdSwap** (the SDK's kernel, `xboxkrnl_video.cpp`) only writes a fetch
  constant and an XE_SWAP packet into the ring; the swap happens when the
  GPU processes it.

Steps (reordered 2026-10-14, the user's call: dropping the plugin and
measuring come before the speed work):

1. **Log first, with the GPU running**: at each kick, walk the indirect
   buffers and log the packets with effects outside the GPU (MEM_WRITE,
   EVENT_WRITE*, COND_WRITE, REG_TO_MEM, WAIT_REG_MEM, INTERRUPT,
   XE_SWAP, VIZ_QUERY), and how the progress block changes over a frame.
   Find what clears device +10868 (the per-frame full wait
   `sub_8229F1B0` spins on it; likely an interrupt callback), where vblank
   interrupts come from, and whether the game waits on query results.
2. **Exclusive mode, step 1** (`--native_renderer_exclusive`): replace the
   kick. CP_RB_WPTR isn't written; the effects step 1 finds are made by us,
   and the progress block is set so the library sees everything consumed
   at once. Everything else the library does stays, so the renderer is
   unchanged; with every fence passed, vertex shaders get patched in place
   (the patched-copy path should go quiet). Measure.
3. **No GPU plugin**: supply what it still provides (likely vblank
   interrupts and swap completion) from a timer and our present, and run
   without loading it (find out whether the SDK runs with no plugin or
   needs a stub).
4. **Check** the menus and predicated tiling, then measure with
   `--log_fps` and `perf` at the same moments of an attract race: the
   emulated GPU alone, development mode, exclusive mode.
5. **Step 2**: from a profile of the render thread, skip the library's
   work that only writes packets (the draws' state flush `sub_822ADE30`
   and friends, Resolve's and Clear's packets, the swap), keeping what
   fills the shadow and the four things above (SQ_PROGRAM_CNTL, shader
   patching, inline vertex space, fences).
6. **The frame's end**: the front buffer resolve stays (it's what's shown);
   the full GPU wait and the swap become no-ops, once it's checked that
   nothing waits on the swap counter (+4). **Not done**: measured at
   ~0.2% of the render thread, so left as it is (see "The frame's end,
   measured" below).

Risks: interrupts the game relies on, and occlusion queries it reads back;
step 1's logs are there to find them before anything is stubbed.

## Progress on milestone 6

- **What the GPU does outside itself** (step 1, 2026-10-14,
  `--native_renderer_log_gpu`, `src/native/gpu_link.cpp`; boot and an
  attract race):
  - The library kicks ~45,000 times a second (one buffer each, ~500 words
    on average). Every segment ends with two EVENT_WRITE_SHD packets
    (initiator 3): the fence (the command position before the kick) to
    progress block +0, and the command buffer address the GPU reached
    (`BFxxxxxx`, a virtual alias) to +4. The block is at `FFC93000`
    (physical `1FC94000`); +60 is the ring's read pointer write-back
    (`VdEnableRingBufferRPtrWriteBack`, in `sub_8229F280`; first put in
    `sub_822AD190`, wrongly: see B3 in `docs/archived_docs/rexglue-removal.md`).
  - Every other kick is 11 words: COHER_STATUS/SIZE/BASE (`0A31`, `0A2F`,
    `0A30`) for the command buffer range `1FB90000` (1 MB) and a
    WAIT_REG_MEM on COHER_STATUS_HOST: making the GPU see the CPU's
    writes. Also in the stream: WAIT_UNTIL (`05C8`), cache flush events
    (EVENT_WRITE 6 and 15), `0D00`, the binning packets (`60`-`63`),
    XE_SWAP with display registers (`1844`, `0F01`). None writes memory.
  - At boot only: the scratch registers' set-up (SCRATCH_ADDR `1FC93000`,
    which is the interrupt callback's block, device +10772 → `FFC92000`;
    SCRATCH_UMSK `0x33`), the display's gamma table (COND_WRITE on `1925`,
    registers `19xx`), and one inserted callback: scratch 4 and 5 =
    `82481B68`, `400D1DA0`, scratch 0 = 2, WAIT_REG_MEM on its write-back,
    INTERRUPT (CPU mask 2), wait for 0, scratch 4 = `0BADF00D`. The
    library's interrupt callback (`sub_8229DEA0`, source 1) calls the
    function in callback block +16 with +20 and clears its CPU's bit in
    +0.
  - Vblank interrupts (source 0, 60 a second) come from the SDK's vsync
    thread, not the command stream: `sub_8229DEA0` counts them (+15148),
    counts down +15156 (zeroing callback block +4 at 0) and calls a
    callback at +15144 (the display set-up's `sub_8258D4D8`, given by
    `sub_8229DA20`; corrected 2026-10-20: the movie code's +15144 is its
    own object's, see B3 in `docs/archived_docs/rexglue-removal.md`). Since B3 there
    are no vblanks and `sub_8229DEA0` is never called.
  - No MEM_WRITE, REG_TO_MEM, queries (EVENT_WRITE_ZPD, VIZ_QUERY) or
    screen extents in a race. Device +10868 (the full wait's flag) stayed
    0: it counts deferred kicks (`sub_8229E848`). `sub_822ACAA8` is the
    library's "GPU hung" handler (after a wait times out: sets +10809 bit
    1, progress = position − 2).
- **Exclusive mode, step 1** (`--native_renderer_exclusive`, 2026-10-14):
  the kick (`sub_8229E3F0`) no longer calls the library's: it walks the
  buffers and makes their effects itself, as the SDK's command processor
  would (EVENT_WRITE_SHD, MEM_WRITE, REG_TO_MEM, COND_WRITE, REG_RMW, the
  scratch registers' write-back, INTERRUPT by calling the callback block's
  function), and counts what it doesn't handle (logged every 5 s).
  CP_RB_WPTR is never written, so the emulated GPU gets nothing (its
  window stays black); the primary ring stays empty, so +60 needs no
  update. First run: no hang, the boot callback made, nothing unhandled,
  every draw drawn; attract race frames look right (the sepia and
  grayscale shots are the attract mode's, the user confirmed).
- **Measured** (2026-10-14, the same 46 s of an attract race,
  `--max_fps=144`, no dumps or extra logging; fps per second of the
  race):

  | Setup | Mean | 10th percentile | Median | Max |
  |---|---|---|---|---|
  | Emulated GPU alone (no `--native_renderer`) | 141 | 123 | 147 | 151 |
  | Development mode | 87 | 73 | 90 | 112 |
  | Exclusive mode, step 1 | 127 | 104 | 128 | 149 |

  So exclusive mode is still **slower than the emulated GPU alone** (which
  sits at the cap much of the time; an uncapped comparison is still to be
  made). With the waits gone, the render thread does two jobs: the game's
  Direct3D still writes every GPU packet (~45,000 kicks a second, now
  read by nothing but our kick's walk), and our renderer's own work per
  draw (e.g. ~15 MB of vertex data copied into the mirror every frame).
  Neither is profiled yet. (An uncapped try failed: `--max_fps` given
  twice, and the log then said "no GPU emulation loaded (gpu_plugin not
  set)" despite `--gpu_plugin=xenos`; the game sat at boot with a window
  open. Likely the repeated flag broke the command line; not checked.)
- **What still depends on the SDK's GPU plugin** in exclusive mode: its
  window (the SDK app's window, black now, and the one that gets input:
  the user found two windows confusing, rightly) and the vblank
  interrupts from its vsync thread (`GraphicsSystem::MarkVblank`). Also
  the MMIO registers at `0x7FC80000` (CP_RB_WPTR `0x714`, interrupt
  status `0x6544` read by the callback, `0x6110` written by Swap, others
  read by `sub_822A0688`) are mapped by the plugin's GraphicsSystem
  (`AddVirtualMappedRange`). Without the plugin the kernel ignores
  `VdSetGraphicsInterruptCallback`, `VdInitializeRingBuffer` and
  `VdEnableRingBufferRPtrWriteBack`.
- **The SDK's "detached" mode** (`rexglue-sdk/src/ui/rex_app.cpp`,
  around line 360): with no graphics system, ReXApp still makes its window
  (`rex::ui::Window`, an SDL window: `WindowSDL::sdl_window_`) and calls
  `OnCreateImmediateDrawer()`, leaving the surface and the present cadence
  to the app. Plan (agreed direction, 2026-10-14): our renderer draws into
  that window instead of opening its own, so there's one window and input
  works as it does now.

- **One window, ours** (2026-10-14, `src/native/app_window.cpp`; the
  user's call: our renderer's window stays, the SDK's goes, rather than
  drawing into the SDK's "detached" window). ReXApp always opens its
  window, and the SDK's input (the keyboard driver of `--mnk_mode`, the
  binds) and its close path hang off that window object. In exclusive mode
  `ItcApp::SetupPresentation` hides it (`SDL_GetWindows`: it's the only
  window then), and when our window is made it's registered in the SDK's
  event table (`SDLWindowedAppContext::RegisterWindow`) against the SDK's
  window object, so our window's keyboard, focus and close events reach the
  SDK as before. Mouse capture would act on the SDK's own window, but the
  game has no mouse controls (`--mnk_mouse` is off); gamepads come from
  SDL events whatever the window. No SDK patch. Checked by the user:
  keyboard, gamepad, one window. (2026-10-19: keyboard input dropped,
  `--mnk_mode` no longer passed; see A0 in
  `docs/archived_docs/rexglue-removal.md`. The forwarding stays for focus and close.)
- **Interrupts are made at the library's level, not the GPU's.** Running
  the command stream's INTERRUPT callbacks inside the kick hung loading
  screens. EndTiling (`sub_825BF200`) ends with `sub_822B6BF8`, which
  inserts the callback `sub_822B6A78`: it wakes the worker thread of the
  CPU it runs on (`sub_822B69A8`, event at device +11244 + 56 × CPU, CPU
  from PCR +268), which submits the library's **deferred kicks**:
  `sub_8229E848(device, r4, address, size, interrupts, list)` queues a
  buffer on the list at device +13036 while device +10868 (interrupts
  still to come from the GPU) isn't 0, and otherwise adds to +10868 and
  kicks. Calling the callback on the render thread first woke the wrong
  CPU's worker (the PCR's CPU is now set to the packet's for the call);
  with that fixed, the worker kicked at once and raced the render thread:
  fences went backwards and +10868 dropped below 0, so the full wait spun
  forever. Our GPU never lags, so in exclusive mode `sub_8229E848` now
  kicks at once and leaves +10868 at 0, and the worker's wake is skipped
  (counted as "deferred kick worker wakes skipped"). The user went through
  loading screens and raced (2026-10-14) and found the rendering closer to the original overall. `--native_renderer_log_gpu` also
  logs the tiling worker's calls and kicks from threads other than the
  render thread. The approach (the user's direction): remove what makes
  the library need a GPU, rather than imitate the GPU's timing.
- **The boot stall without the plugin comes from `--skip_intro`**, not
  from the plugin's absence (2026-10-14). It happened in about 1 boot in 6
  to 1 in 25, always right after the first front buffer resolve. A stalled
  run's game threads all sleep, so it's a wait, not a spin. gdb showed:
  - the render thread inside the boot movie's start (the replay handler
    `sub_8258E9B8` → `sub_820AE958`, which starts the 1280x720 movie
    through `sub_82481A70`), asleep in the movie player's loop
    `sub_82491C50`. That loop waits with no timeout on a kernel event at
    player +84 or +132 (`sub_824909A0`, `sub_824909E8`), set by
    `sub_82490A60` and `sub_82490A90`;
  - the movie's decoder threads asleep (`sub_824908A0`, `sub_824908D0`);
  - the main thread already in `Boot::EndMovie` (`sub_82107BF8` →
    `sub_820AE528` → `sub_8258D8C8`), waiting on the render thread
    (`VideoOutput::LockDevice`, the device lock; native over a host
    `std::binary_semaphore` since 2026-10-24, `functions/video-output.md`).

  `--skip_intro` makes the movie step report the movie finished at once,
  so the movie is stopped while it's still starting. The user's call: it's
  fine without `--skip_intro`, so players aren't affected and nothing is
  changed. For automated runs, a boot that never shows "called from
  8248466C" in the log has stalled; restart it. (The vblank interrupts
  and the MMIO range at `0x7FC80000`, the earlier candidates, weren't
  needed to explain it.)

- **No GPU plugin** (step 3, 2026-10-14): `--native_renderer` and
  `--native_renderer_exclusive` are on by default, with no
  `--gpu_plugin`, and the zips (CI's and the local ones) leave out
  `librexgpu-xenos.so`; the game doesn't link it, it was only loaded by
  `--gpu_plugin`. Nothing had to stand in for the plugin: no vblank
  interrupts and no GPU registers at `0x7FC80000` are needed for boot,
  menus or races. A packaged zip run without `--skip_intro` played the
  boot movie, the menus and an attract race.
- **Measured without the plugin** (step 4, 2026-10-14): the same 45 s of
  an attract race (from the second after the race starts), fps per
  second, `--skip_intro --attract_after_s=1`, no extra logging:

  | Setup | Cap | Mean | 10th percentile | Median | Min | Max |
  |---|---|---|---|---|---|---|
  | Emulated GPU alone (`--gpu_plugin=xenos`) | 144 | 143 | 127 | 149 | 122 | 151 |
  | Exclusive mode, no plugin | 144 | 129 | 104 | 133 | 100 | 149 |
  | Emulated GPU alone | none | 155 | 126 | 159 | 121 | 191 |
  | Exclusive mode, no plugin | none | 135 | 106 | 134 | 101 | 184 |

  Our renderer is about 13% slower on average, and about 18% slower in the
  busy seconds (the 10th percentile, 106 against 126 uncapped). It matches
  the earlier measurement with the plugin loaded (127 against 141), so
  loading the plugin wasn't costing anything. Step 5 is the speed work.
  The user then went through menus, loading screens (predicated tiling)
  and a race from the packaged zip with no plugin: all fine, no errors in
  the log. Steps 3 and 4 are done.

- **Speed, first changes** (step 5, 2026-10-14; uncapped attract race, mean
  and 10th percentile of fps per second; one run each). A profile of the
  render thread (`perf record -e cycles:u --call-graph dwarf`) showed our
  renderer's per-draw work, not the library, as most of it (`AfterDraw`
  71%):

  | Change | Mean | 10th pct |
  |---|---|---|
  | Before (emulated GPU alone: 155 / 126) | 135 | 106 |
  | Index range scan as one vectorized loop per format (was ~20%; checked equal on 10 million draws) | 167 | 130 |
  | Register file cleared once, not 80 KB a draw (was ~10%) | 182 | 144 |
  | Texture set layouts cached per shader; texture set key and infos reuse their buffers | 190 | 149 |
  | Shader caches as hash maps instead of ordered maps of tuples | 198 | 156 |
  | Mirror copies only ranges memcpy wrote since (see "Buffers") | 215 | 170 |

  At `--max_fps=144` the last holds the cap through the race (mean 150,
  slowest second 145).

  What's left (second profile): the mirror copies ~12%, texture sets ~9%
  (string keys), our blending ~8%, `Draw` itself ~8%, shader lookups ~4%
  (see Known issues), the guest's global lock in the library ~3.5%.
- **What the mirror copies** (step 5, 2026-10-14,
  `--native_renderer_check_mirror`, an uncapped attract race, 55 s): of the
  13-19 MB copied a frame (vertex buffers 11-17 MB, the rest indices),
  **nothing changed between frames**: 0 bytes a frame copied with contents
  different from that range's previous copy, in every 5 s window, and
  under 0.01 MB a frame of ranges never seen before (ranges grew from
  1,301 to 2,643 as the race went on: track sections streamed in at new
  addresses or sizes). Dynamic geometry goes through inline vertex draws
  (BeginVertices), which are copied separately, not through these ranges.
  Copying only each draw's vertices (lowest to highest) instead of the
  whole buffer would save only 1-8%. So almost all of the mirror's copying
  (~12% of the render thread) is redundant; what's missing is a cheap way
  to know when a range's memory is rewritten (streaming reuses memory).
  Only an attract race was measured.
- **The library's share of the render thread** (step 5, 2026-10-14, after
  the mirror change; uncapped attract race, 4 s profiled 20 s in, ~230
  fps). Each sample is given to the innermost frame that is guest code or
  ours (libc and driver time goes to its caller): **our renderer 72%**,
  the replay handlers (`0x8258xxxx`-`0x8259xxxx`) 9%, **the game's
  Direct3D 19%**. The library's part, by what the replay calls:

  | Library call | Share | What it is |
  |---|---|---|
  | `sub_825BE708` (DrawIndexedVertices) | 10.4% | Constants into packets (`sub_822AE1D0`, 3.1%: copies the dirty constants' 64-byte blocks), state flush (`sub_822ADE30`, 1.9%), the DRAW_INDX packet itself (1.9%), shader loads (`sub_822AED18`, 1.3%), `sub_8229EF48` 0.8%, `sub_822ADC08` 0.4%, fetch constants (`sub_822AE070`, 0.4%) |
  | `sub_822A8808` (SetVertexShader) | 6.0% | Almost all the shader's AddRef `sub_822A6738` (4.6%) and Release `sub_822A67B0` (1.2%): an atomic add on the reference count (+4), which the recompiler wraps in a process-wide mutex (its `mfmsr`/`mtmsrd` become `REX_ENTER/LEAVE_GLOBAL_LOCK`). Not packet writing. |
  | Pixel shader constants, SetIndices, SetTexture, SetPixelShader | ~2% together | |
  | Inline draws (`sub_825A17A0`) | 0.5% | (1.8% with our `Renderer_InlineDraw` inside End) |
  | The kick, the ring space wait | ~0.2% | |

  So skipping the packet writing could save at most ~10%, nearly all of it
  inside the indexed draw; the AddRef/Release mutex is a separate ~6%.
- **The indexed draw without its packets** (step 5, 2026-10-14,
  `draw_packets.cpp`). DrawIndexedVertices (`sub_825BE708`) works through
  five 64-bit dirty masks at device +0 (vertex constants), +8 (pixel
  constants), +16 (shaders, fetch constants, some registers), +24 and +32
  (register blocks), calling a helper per set bit, clears them, then writes
  DRAW_INDX. From the code, only the shader load `sub_822AED18` writes
  more than packets: the shadow (SQ_PROGRAM_CNTL and +10404 at +10400,
  +10408, +10432, +10452, +12440), vertex shader patching, the shaders'
  fences (+8), and it returns more dirty bits. The draw itself also sets
  device +11584 when +24 bit 1 is dirty, and in predicated tiling records
  each DRAW_INDX's address in a list at +12976 for EndTiling.
  `--native_renderer_check_draw_writes` confirmed it (a 45 s attract race,
  device snapshot around each call): `sub_822AE1D0`, `sub_822ADE30`,
  `sub_822ADEF0`, `sub_822AE070` and `sub_822ADC08` change no device field
  but the command pointer (+40); the draw without a shader load changes
  only the masks; no predicated draws in a race. (+13564-+13572 changed
  under every helper a few times in 5 s, of a million calls: another
  thread.)

  So in exclusive mode the draw now calls only the shader load and clears
  the masks (predicated draws keep the library's draw). First result: the
  same draws, 8 times fewer kicks, but **draws using the library's patched
  shader copy rose from 9 to 136 a frame**: a shader's fence is the command
  position it was loaded at, and the library patches in place only once
  the GPU has passed it; with so few kicks the position stays unkicked
  longer. Nothing reads the shaders behind the library, so the bound
  shaders' fences are cleared before the shader load, and copies went to
  0. Uncapped attract race, same build:

  | Setup | Mean | 10th pct | Median | Min |
  |---|---|---|---|---|
  | Library's packets (`--native_renderer_library_packets`) | 209 | 165 | 209 | 159 |
  | Draw without packets | 219 | 172 | 222 | 167 |
  | ... and shader fences cleared | 232 | 181 | 233 | 176 |

  At `--max_fps=144`: mean 150, slowest second 147. Kicks went from ~100,000
  to ~9,000 a second. Frames dumped at the same moments
  (`--native_renderer_dump_every`) had identical `draws.txt` (shaders,
  render state, fetch constants of every draw); the pixels differ only by
  the interpolated camera's position (edges everywhere, from frame
  timing).
- **The shader reference count** (step 5, 2026-10-14, `refcount.cpp`).
  The library's AddRef `sub_822A6738` and Release `sub_822A67B0` are a
  lwarx/stwcx loop on the object's count at +4; the recompiler turns the
  `mfmsr`/`mtmsrd` around it into the process-wide global lock, taken
  twice per pass (`REX_CHECK_GLOBAL_LOCK` locks it as well as
  `REX_ENTER_GLOBAL_LOCK`). Profile before (shares of the render thread's
  samples with a usable stack, about half of them; same method as above):
  AddRef 5.5% (two thirds waiting on the mutex), Release 1.0%. AddRef has
  7 callers, SetVertexShader's `sub_822A8808` the hot one; Release ~40,
  many in game code on other threads. Release at 0 releases +24 (type 4
  objects with +0 bit `0x40000000`, as AddRef does at 1), calls
  `sub_822A6210` on the object (likely its destroy) and returns 0.

  Safe without the lock, from the code: the stwcx is already a
  compare-and-swap on the guest word, and no global-lock region anywhere
  in `generated/` does a plain store (the only regions without lwarx are
  two 64-bit range trackers on other data, `sub_8229DE48` and
  `sub_8229DDD8`); the SDK's own users of the lock (filesystem, kernel
  objects, memory) don't touch the library's objects; the library's other
  atomics on these objects (`sub_822A63F8`, `sub_822A6630`, +-256) are on
  +0. So both are overridden with the same loop as a native
  compare-and-swap, behavior otherwise kept.

  That took the mutex out of the profile but gained only ~2%: the locked
  instruction itself costs a few hundred cycles on the render thread
  (perf puts almost all of Release's samples right after `lock cmpxchg`).
  SetVertexShader AddRefs the new shader and Releases the bound one
  (device +12436) even when they're the same, which **52% of its ~300,000
  calls a second** are (logged every 5 s); the pair then changes nothing,
  and the device's own reference keeps the count above 0, so both are
  skipped (a thread-local "unchanged shader" the two overrides check;
  the rest of SetVertexShader runs as before; since the B7 loop,
  2026-11-01, SetVertexShader is native, `src/graphics/device_shaders.cpp`,
  and skips the pair itself, the thread-local kept for its fallback;
  `docs/functions/device-shaders.md`). A first version counted
  those calls with shared atomic counters, which alone cost 5%: counters
  on this thread are kept per thread now.

  Uncapped attract race, alternating runs of the same build:

  | Setup | Mean | 10th pct | Median | Min |
  |---|---|---|---|---|
  | Global lock (`--refcount_global_lock=true`), run 1 | 222 | 172 | 223 | 168 |
  | Global lock, run 2 | 233 | 185 | 234 | 180 |
  | Lock-free, same shader skipped, run 1 | 234 | 184 | 227 | 179 |
  | Lock-free, same shader skipped, run 2 | 241 | 191 | 242 | 185 |

  About +4%, within run-to-run noise of ~5 fps. AddRef, Release and
  SetVertexShader together went from ~6.5% of the render thread to ~1%;
  the library's share from 12% to 9%. Not measured at 144 (already held).
  Frames dumped every 10 s (`--native_renderer_dump_every`) with the lock
  and without: `draws.txt` identical once the addresses of dynamically
  allocated textures and vertex buffers (`0x1Bxxxxxx`) are masked; two
  runs of the same build differ more (they differ in those addresses
  too). The user saw no visual errors.
- **The frame's end, measured** (step 6, 2026-10-14, on `e6d1d50`;
  uncapped attract race, 4 s of the render thread profiled 20 s in, ~210
  fps; inclusive shares, nearly all samples had a usable stack): the
  front buffer listener `sub_82091BC0` 0.06% (the full GPU wait
  `sub_8229F1B0` 0.04%, the front buffer resolve 0.03%), Present
  `sub_82091A60` 0.13% (`sub_822A8A60` 0.05%, Swap `sub_822A08A0` 0.06%
  with `VdSwap` too small to show, the unbinding `sub_8258D9F8` 0.01%).
  `--log_frame_times` puts Present under 0.01 ms a frame on average (the
  frame takes ~4.5 ms), so nothing there blocks either: in exclusive mode
  the full wait passes at once (our kick shows everything consumed and
  +10868 stays 0). Making them no-ops would save ~8 µs a frame, below
  run-to-run noise, while Swap does more than `VdSwap`: it records fences
  at device +13540 and +13544 (the position at the swap and the previous
  one) and calls `sub_822B5C58` (with the front buffer), `sub_822B2388`,
  `sub_8229EC00` (with +13512), `sub_822B20D8` and `sub_822A3B90`, none
  identified, so stubbing it would need what reads those worked out first.
  Left as it is (agreed with the user, 2026-10-14); the "swap counter"
  question (progress block +4) wasn't pursued. That ends milestone 6.

## Buffers (where vertex and index data comes from)

Found 2026-10-14 with `--native_renderer_log_buffers` (`buffers.cpp`), in
uncapped attract races of 70 s, to replace the per-frame mirror copies
with uploads when the game fills its buffers (the user's direction: draw
from buffers made like a regular program's, not from a copy of guest
memory).

- **Buffer objects** are Xbox 360 Direct3D resource headers in the game's
  heap (`0x04xxxxxx`-`0x0Axxxxxx`): +0 type (`00000001` vertex,
  `20000002` index: 16-bit, 8-in-16), +24 and +28 the GPU's own words:
  for a vertex buffer the vertex fetch constant's two words (address with
  type 3 in the low bits, then `0x10000000 | size in words << 2 | endian`),
  for an index buffer the address and the size in bytes. Data addresses
  are in the physical views (`F7xxxxxx`-`FCxxxxxx`). Draws bind them with
  SetStreamSource (command 11) and SetIndices (command 12).
- **They appear as track sections stream in**: 1,301 objects (934 index)
  bound in the first 5 s, 2,810 after 70 s. Some objects' headers change
  later (205 in a 50 s race), in groups, data address moved by the same
  amount and size unchanged. Those aren't moves: the section's memory is
  freed and allocated again (the kernel's `NtAllocateVirtualMemory`,
  called from the game's `sub_82295398` in its streaming code
  `sub_820D07C8`, zeroes the headers; caught with a gdb watchpoint) and
  the same section is loaded again at the same header addresses, its data
  elsewhere.
- **Everything is written by the library's memcpy (`sub_825A7410`)**:
  - Headers: copied in whole blocks (25-315 KB) from a read buffer at
    `002B0000` by the resource loader `sub_825963F0` (`Mesh::Parse`, `functions/models.md`; call at
    `0x82596448`), a few by `sub_8258B678` (`0x8258B6B4`) from the heap.
    The final data addresses must then be written into the headers by
    plain stores (not seen by the memcpy wrapper).
  - Data: 1-3 MB copies from read buffers (`002B5500`, `003EBFBC`) into
    the physical views by `sub_825963F0` (`0x8259676C`, ~90% of the
    ranges) and `sub_82596F68` (`0x82597014`); 2-4 ranges at a time by
    game code not yet looked at (`sub_820E7598`, `sub_820E7CA0`,
    `sub_820E8028`).
  - **Every vertex and index range a draw used was written whole by
    memcpy before its first use** (2,900 ranges, none partly or not at
    all). Ranges written again after first use (30-70 per 5 s, ~0.2 MB)
    were rewritten by the same loaders: a section loaded again into the
    same memory (with the same contents, as the mirror check shows: no
    range's contents changed between frames).
- What this doesn't see: writes by plain stores rather than memcpy, and
  data read from disc straight into place. Neither showed up (no range
  was used before memcpy wrote it, and the mirror check saw no contents
  change), but a race the user drives may differ.
- So a range only needs copying when memcpy has written it since its
  last copy. **Done** (2026-10-14): the memcpy wrapper (`buffers.cpp`)
  records each copy into the physical views once it's finished (a pending
  list, taken by the render thread into a map of the newest write per
  segment), and each mirror keeps, per range, the write sequence when it
  last got it; a draw copies a range only if a newer write overlaps it
  (`Buffers_NewestWrite`). Copies fell from 15-21 MB a frame to about
  0.1 MB; `--native_renderer_verify_mirror` (every skipped range compared
  with guest memory, every frame) found none different in a 70 s attract
  race. In that race even ignoring memcpy's writes altogether gave no
  differences (sections are loaded again with the same contents). The
  user then drove two races with the check on, the second at another time
  of day (the game has one world map that all races use; the time of day
  changes the lighting): 4.8 million ranges checked, none different, and
  nothing wrong on screen. So the tracking hasn't been seen catching a
  real change, but nothing in the game was found that changes vertex or
  index data after loading it. With that, the data could live in VRAM
  (see "What the mirror copies"). Since the B7 loop (2026-10-25) native code that copies
  into the physical views (the models' microcode, vertex and XPR data)
  goes through the same recording, `native::Buffers_Memcpy` (split out
  of the wrapper; it declines what the wrapper hands to the original:
  `--native_memcpy` off, ranges that may share memory).
- **Since v0.3.8** (2026-10-15, on by default): with
  `--native_renderer_mirror_by_tick` and `--native_renderer_mirror_to_both`
  the mirrors are given memcpy's writes at each frame's start instead, and
  draws skip the index range, the vertex sizes and `Mirror`: -14.7% of the
  render thread's cycles a frame. Why that's safe (no write lands in data a
  frame in flight reads) and how it was checked: "Hypothesis to test: the
  mirrors updated once a tick" and what follows it.

## Tools (all debugging aids)

- `--native_renderer_show_resolve=<n>`: the window shows the frame's nth
  resolve destination instead of the main view; the log lists the frame's
  resolves by index every 1,200 frames.
- `--native_renderer_dump=<dir>`: dumps 10 s into a race and whenever a
  file named `now` appears in `<dir>`, into `<dir>/<n>`: the frame as PFM
  files (what's shown and each resolve destination) with `draws.txt`
  (each draw's target, shader hashes and textures), then a frame per
  pixel shader the main view uses with its draws left out, then one with
  textures from memory hidden and one with resolve destinations hidden.
  `draws.txt` also records each draw's render state and the vertex fetch
  constants it reads, and `draw_ids.pfm` holds which draw wrote each
  pixel of the main view. `tools/pfm_to_png.py <dir>` makes PNGs;
  `tools/rainbow_draws.py <dump>` names the draws covering most of the
  rainbow-colored pixels (its saturation test also counts real color,
  e.g. orange signs: look at the pictures). The game pauses while it
  writes; the frame itself is recorded at full speed.
- With `--readback_resolve=full` (an SDK setting: the emulated GPU writes
  each resolve back to guest memory), a dump with resolves also writes
  `guest_resolve_<n>_<address>_format<f>.pfm`: each resolve destination as
  guest memory holds it at the end of the frame (the last resolve to that
  address), i.e. the emulated GPU's result, decoded from memory
  (uncompressed formats, first level). Pair them with ours
  (`resolve_<n>_...`) to compare. Run such comparisons with
  `--glow=true`, so the emulated GPU draws the light bloom that
  `patches/rexglue-sdk/0001` otherwise leaves out (ours always draws it).
  Both draw the motion blur (SDK patch `0002`, which let the emulated GPU
  leave it out, was removed on 2026-10-19). The emulated GPU isn't
  always the right one: its bloom chain comes out blocky.
- `--native_renderer_dump_every=<s>` (with `--native_renderer_dump`): dump
  only the frame (shown image, draw IDs, `draws.txt`; no resolves or
  left-out steps) every that many seconds of a race. Attract races are
  deterministic, so two runs' dumps show the same moments and can be
  compared with a flag on and off.
- `--native_renderer_cycle=<dir>`: when a file named `now` appears in
  `<dir>`, leaves out the main view's draws of each pixel shader in turn
  for 3 s, saving a frame of each; unlike the dump, frames are recorded at
  their usual speed.
- `--native_renderer_skip_pixel_shader=<hash>`: leave out the draws of one
  pixel shader (hex).
- `--native_renderer_log_glow`: once a second, by logic and render-only
  frames: the glow history's cross-fades (pixel shader
  `E0D070FB58A4EA03`), the texture they read, the 256x144 resolves without
  a clear and which of them write that texture back, and the cross-fade's
  pixel constants and vertex color (see the bloom under Known issues).
- (`--native_renderer_log_shader_ucode` went with the translator on
  `pc-renderer`, 2026-11-26.)
- `--native_renderer_watch_draws`: log what changes in the main view's
  draws' inputs between frames (with the camera still, only flickering
  draws should change). Ignores float changes under 0.1% and compares only
  the fetch constants a draw's shaders read.
  `--native_renderer_watch_pixel_shader=<hash>` limits it to one pixel
  shader.
- `--native_renderer_check_late_writes`: log vertex and index ranges
  written after we copied them, by the end of the frame.
- `--native_renderer_base_level_only`: sample only each texture's first
  level.
- `--native_renderer_check_clobbers`: log copies into the mirror that change
  bytes an earlier draw's copy put there in the same frame.
- `--native_renderer_verify_textures`: hash every texture used again each
  frame, reloading the changed ones.
- `--native_renderer_hide_cubes`: give cube maps the white placeholder.
- `--native_renderer_no_index_clamp`: don't clamp indices to
  `VGT_MIN/MAX_VTX_INDX`.
- Logged every 5 s: draws a frame with PsParamGen and each pixel shader's
  interpolator mask; draws reading vertices past their fetch constant's
  size; and, when there are any, draws whose base vertex differs from
  their item's and draws with indices outside `VGT_MIN/MAX_VTX_INDX`.
- `--native_renderer_serialize`: wait for the GPU before recording each
  frame.
- `--native_renderer_log_gpu`: every 5 s, the packets in the library's
  kicks with effects outside the GPU (with an example of each), register
  writes below the context registers, the interrupts the library's
  callback got, and the progress block; a trace of the first 60 kicks,
  40 every 10 s, and those holding rare packets (scratch registers,
  INTERRUPT, COND_WRITE, queries...). Works with the emulated GPU too.
- `--native_renderer_check_draw_writes`: keep the library's indexed draw,
  and log every 5 s the device fields its packet-writing helpers and the
  draw itself change besides the command pointer (calls ending a command
  segment aren't compared), and how many draws were predicated or loaded
  shaders.
- `--native_renderer_library_packets`: in exclusive mode, let the
  library's indexed draw write its packets as before.
- `--refcount_global_lock`: let the library's AddRef and Release take the
  recompiler's global lock as before, and SetVertexShader take and drop a
  reference when binding the shader already bound.
- `--native_renderer_skip_repeated_state=false`: record every draw's
  viewport, scissor, depth bias, blend constants, pipeline and index
  buffer binding, as before they were skipped when repeated (see
  "Performance: repeated state calls").
- `--native_renderer_reuse_constants=false`: write every draw's constant
  blocks into the ring and bind its descriptor sets, as before blocks the
  same as the last written were reused (see "Performance: constants
  written every draw").
- `--native_renderer_log_constant_changes`: in the 5 s stats, why the
  fetch block differs from the last written (texture or vertex fetch
  constants the draw reads, or only unread ones), and, for draws repeating
  the last draw's descriptor sets with other offsets, which blocks'
  offsets differ. Off by default (a memcmp of the block per draw).
- `--native_renderer_copy_all`: copy every vertex and index range into the
  mirror every frame, as before memcpy's writes were tracked.
- `--native_renderer_verify_mirror`: compare every range not copied with
  guest memory, every frame, logging how many were checked and those that
  differ (slow: ~20 fps in a race, since the mirror is uncached memory).
  With `--native_renderer_mirror_by_tick` it instead looks each drawn range
  up in the writes the mirror draws read hasn't had (fast, exact as long as
  memcpy is the only writer), logging the ranges missing one.
- `--native_renderer_mirror_by_tick`: draws read a mirror swapped as a
  logic pass's list starts replaying, memcpy's writes applied at frame
  starts to the other; draws do no mirror work. With
  `--native_renderer_mirror_to_both` the writes go into the mirror draws
  read as well (both on by default; the first alone leaves new
  data out for the rest of a tick). Fixed at start.
- `--native_renderer_log_physical_writes`: each memcpy into the physical
  views by thread, pass (logic or render-only) and caller, checked against
  the vertex and index ranges drawn from two frames before it to one after,
  the list being replayed and the texture cache; a summary every 5 s, and
  each write changing drawn data on a render-only pass or under the replay
  on its own line.
- `--native_renderer_log_buffers`: log the vertex and index buffer objects
  draws bind (header, data, later changes), the library's memcpy into
  their headers, and for each range copied into the mirror whether memcpy
  wrote it before its first use and again afterwards (see "Buffers").
- `--native_renderer_check_mirror`: log the vertex and index ranges whose
  contents change between frames; and per frame, the bytes copied whose
  contents differ from that range's last copy, the bytes of ranges new,
  and how much of the vertex buffers' copies lies within the draws'
  vertices (lowest to highest).
- `--native_renderer_log_index_ranges`: per frame, how often draws' index
  ranges are scanned, how many are distinct and how many memcpy wrote
  since their last scan, and how the mirror's checks go (see "Profile of
  2026-10-15, after `read-registers`").
- `--native_renderer_cache_index_ranges=false`: scan every draw's indices
  again instead of keeping each range's lowest and highest index until
  memcpy writes it (on by default; see "Done: the index range cache").
- `--native_renderer_log_texture_bindings`: every 5 s, how often draws'
  texture bindings repeat: views and samplers asked of the texture cache
  and how many repeat their fetch constant's last call or an earlier one,
  draws repeating the last draw's shaders and the fetch constants they
  read, descriptor sets found already made, and what bumps the texture
  cache's generation (see "Texture binding").
- `--native_renderer_log_shader_lookups`: every 5 s, how often draws'
  shader lookups repeat the last draw's or an earlier one, keyed by what
  the draw reads from the shader objects, and how often such a key met
  before came with microcode that hashes differently (stale: a cache by
  the key would give the wrong shader), with a sample (see "Shader
  lookup").
- `--native_renderer_cache_shader_lookups=false`: hash every draw's
  shader microcode and look the interface and translations up in full,
  instead of answering from the table by what the draw reads from the
  shader objects (on by default; see "Shader lookup").
- `--native_renderer_cache_texture_bindings=false`: look every texture view
  and sampler up in full instead of answering from the table by the fetch
  constant's words (on by default; see "Texture binding").
- `--native_renderer_reuse_texture_sets=false`: build every draw's texture
  sets instead of reusing a stage's last one when nothing it was built
  from changed (on by default; see "Texture binding").
- (`--native_renderer_log_register_reads` went with `ReadRegisters` on
  `pc-renderer`, 2026-11-26: the draw reads the shadow directly,
  `src/native/draw_registers.h`.)
- `--native_renderer_log_texture_writes`: which code writes textures'
  memory: on first load, and when a texture is found changed, what the
  library's memcpy wrote there (with `--native_renderer_verify_textures`
  every change is found; see `texture-handling-optimization.md`).
- `--native_renderer_disk_cache=false`: don't keep translated shaders and
  pipelines in `cache/` next to the executable (see "Hitches from
  first-seen shaders" in Known issues).
- `--native_renderer_validation`: turn on the Vulkan validation layer, if
  installed (it isn't on this PC yet; see Known issues).
- Texture loads of uncompressed formats are logged (format, size,
  endianness, tiling).

## Code map (`itc_recomp/src/native/`)

- `replay_hooks.cpp`: wraps each replay handler; calls
  `Renderer_OnCommand` before and `Renderer_AfterCommand` after the
  library call (command 7 is wrapped in `interpolation/blend_state.cpp`).
- `renderer.cpp`: window, device (`DeviceContext` in `device_context.h`),
  swapchain, per-frame command buffers and fences, submit (texture uploads
  first) and present (blits what `Passes` shows to the window), stats
  every 5 s, the dump's sequence. Draws, clears (26) and resolves (25)
  reach `Passes`.
- `passes.cpp`: everything per draw: register file from the shadow
  (`state.cpp`), shaders (`shaders.cpp`), constants ring, guest memory
  mirrors, pipelines, texture descriptor sets, shader lookups kept by
  the shader objects' fields (`ShaderLookupTable`, "Shader lookup");
  targets, clears and
  resolves; what's shown (the main view, pitch 1040 and 2x MSAA, resolved
  to 1024x576) and the dumps.
- `gpu_link.cpp`: the kick (`sub_8229E3F0`), the deferred kick
  (`sub_8229E848`) and the library's interrupt callback:
  `--native_renderer_log_gpu`, and exclusive mode's kick.
- `buffers.cpp`: `--native_renderer_log_buffers` (buffer objects, and the
  library's memcpy `sub_825A7410` wrapped to record what it writes).
- `draw_packets.cpp`: exclusive mode's indexed draw without packets (the
  library's `sub_825BE708` is wrapped in `replay_hooks.cpp` and calls
  it), and `--native_renderer_check_draw_writes`.
- `refcount.cpp`: the library's AddRef (`sub_822A6738`) and Release
  (`sub_822A67B0`) without the global lock, and SetVertexShader
  (`sub_822A8808`) skipping both when the shader is already bound.
- `app_window.cpp`: exclusive mode's one window (hides the SDK's, routes
  our window's events to it).
- `glsl/`: our own shaders (resolves), compiled into `generated_*.h`.
- `textures.cpp`: the texture cache (milestone 3), and the table of views
  and samplers by fetch constant words (`BindingTable`, "Texture
  binding").
- `disk_cache.cpp`: the disk caches' directory (`cache/` next to the
  executable); `shaders.cpp` keeps translations there, `passes.cpp` the
  pipeline cache.
- `frame_costs.h`: what a frame spent on texture loads, shader
  translations and pipeline creation, for the long frame log.
- `base::InfoLogEnabled` (`src/base/log.h`; `log_enabled.h` before
  A2): whether info logging is on. With it off (`--log_level=off`, as
  released), the 5 s stats, the frame cost timing and the dimension
  mismatch descriptions do no work.
- Testing: build, run the game in the background with
  `--native_renderer=true --skip_intro --attract_after_s=1`. With no input,
  an attract race starts about 1 s after launch (where `fps` goes above 30 in the
  log; see `title-screen.md`), so a run can be fully
  automatic: launch under `timeout`, delete the `/dev/shm/xenia_memory_*`
  files afterwards, and read the `native renderer:` lines in the log and
  any dump. Never screenshot the user's desktop: look at frames with the
  renderer's own dump (`--native_renderer_dump`, 10 s into a race or when
  `<dir>/now` appears; `--native_renderer_dump_every` for periodic ones).
  To compare with the emulated GPU, add `--glow=true
  --readback_resolve=full` and a full dump (`--native_renderer_dump`
  without `_every`, 10 s into the race), and put each `guest_resolve_*`
  next to the `resolve_*` of the same name (a small PIL script).

## Known issues

To be fixed (or accepted) in milestone 7.

- **The bloom's ghosting (fixed 2026-10-15)**: not interpolated, it
  ghosted with frame interpolation (seen by the user, 2026-10-14). Fixed
  on `glow-interpolation-fix` (merged): the user drove a race uncapped
  and saw no ghosting. The bloom is the glow chain whose combine is
  pixel shader `9750599DF5ED3B39` (see `--glow` in `frame-interpolation.md`). What
  the logs show (2026-10-15, attract races):
  - **The glow keeps a history, written back at tick rate.** In the
    256x144 target, two draws shrink the HDR copy, then the cross-fade
    (pixel shader `E0D070FB58A4EA03`, blendcontrol `00010706`: color =
    src x src alpha + dst x (1 - src alpha)) blends in the history texture
    (`1B0E3000` in these races), and then the blur steps and the combine
    run. `--native_renderer_log_glow`: every frame cross-fades with the
    history, but only logic frames resolve into it (30 a second; 4
    non-clearing 256x144 resolves on a logic frame, 3 on a render-only
    one).
  - Why: the post-processing objects' draw (`sub_821379D8`, recorded for
    each object by `sub_82133960` from the race draw step) records the
    history resolve (`sub_82133F58` into `*(+8408)`) only when `+48` is
    set and `+44` isn't, and `sub_82133960` clears `+48` after each draw
    (and toggles `+8060`). `+48` and `+44` are written by `sub_821351F0`
    (not yet checked: presumably once a tick, which render-only passes
    don't run).
  - So between ticks every frame blends in the history as the last logic
    frame left it, while the scene moves smoothly: the glow's trail
    likely moves in 30 Hz steps (the ghosting, not yet confirmed).
  - **The glow's strength steps at 30 Hz too**: `--log_stepping_constants`
    lists pixel c33 recorded by `82133D28` (`sub_82133D00`, from
    `sub_821379D8`, twice a frame) changing ~30 times a second. c33 is
    {`+8440` (0.7) or `+8436` (~0.8-0.86, every tick), `+8452` (the glow
    strength, ~2.7-3.2), `+8456` (0.75), `+8476` (0)} of the object;
    `+8452` is written by `sub_82136F18`. Nothing else stepping looks like
    the glow's (the rest are the known c14, c70, c74 and c100; c100, the
    motion blur's previous view-projection, is blended since
    `--motion_blur_by_tick`).
  - **The cross-fade's weight is its quad's vertex color alpha**: the
    shader (`--native_renderer_log_shader_ucode=E0D070FB58A4EA03`) is
    `tfetch2D r0.xyz, tf0; oC0.w = r1.w; oC0.xyz = r0 * r1`, no
    constants. `sub_821379D8` builds the quad (`sub_82133E30`) with color
    (8, 8, 8, `+8460`), or a fixed alpha when `+40` (a reset) is set; the
    8 undoes the history's 1/8 (its resolve's exponent bias). `+8460` was
    ~0.55 in attract races (0.545-0.58, changing every tick): each tick,
    history = 0.55 x history + 0.45 x this frame's glow.
  - **The fix** (`src/interpolation/glow.cpp`, wrapping `sub_821379D8`, in
    races with interpolation on): c33's fields and `+8460` are blended
    between the last two ticks by the tick progress (as world-space
    sprites); on render-only passes `+48` is set as the last logic pass
    had it, so the game records the history resolve every frame; and the
    weight is raised to the pass's share of a tick (time since the
    object's last pass over 1/30 s), so the history fades as fast in time
    as at 30 Hz. Checked in an attract race at the 144 cap: the history
    written on all 120 render-only frames a second, per-frame weights
    0.85-0.91 for shares of 0.16-0.29, c33 no longer listed by
    `--log_stepping_constants`, 150 fps as before. The user then drove
    uncapped and judged it fixed.
    `--blend_glow=false` and `--glow_history_every_frame=false` turn the
    two parts off.
- **The glow's smear at high frame rates (fixed 2026-12-04, on
  `d3d11-driver-calls`)**: uncapped (~900-1,300 fps, 30-44 frames a tick),
  glowing objects left a glow of their own color where they had been,
  fading only as the frame rate dropped (seen by the user under Wine, D3D11
  and the tick replay; not at the 144 cap). The cause was the history's
  format, not the weights (`--log_glow_recorder`: tick weight 0.60-0.65,
  per frame 0.981-0.991, as intended). The history (format 26,
  `k_16_16_16_16`, resolved with exponent bias -3) was an RGBA16 unorm
  image: each frame's cross-fade is computed in the RGBA16F target, then
  its resolve rounds it to a multiple of 1/65535, and where the light had
  gone a frame's step, `history x (1 - w)`, under half of that was lost.
  The history froze below `0.5 / 65535 / (1 - w)`: 1 step at 30 fps (the
  game's own), ~6 at 144 fps, ~38 uncapped. Read from dumps at race tick
  600 (the history, `resolve_11_*`; D3D11's Windows 7 path): two thirds of
  its pixels sat on that floor (median 24 steps uncapped, 4 at 144, 1 at
  30), the shown frame 9% brighter uncapped than at 30 fps.
  **The fix**: resolve destinations of `k_16_16_16_16` are kept as RGBA16F
  images (`TextureCache::GetResolveDestination`), which hold ~11 bits at
  any size, and the resolve clamps to 0-1 as the normalized format did
  (`ResolveDraw::clamp_unit`, `resolve.frag`, both backends; the
  hand-over's reader clamp now follows the guest format, `normalized`).
  After: 6-8% of the history's pixels are lit, its mean 0.000037-0.000040
  uncapped, at 144 and at 30 fps alike (D3D11 under Wine, and Vulkan on
  Linux uncapped); the shown frame within 0.4% of the 30 fps one at every
  rate (the 30 fps one-step floor gone too). No error lines, every tick
  kept.
- **Motion blur reads the 30 Hz tick.** The game's velocity-based motion
  blur (pixel shader `7EB16456AAD56CBA`) gets its velocities from the
  tick, so at interpolated frame rates each frame smears a whole tick of
  motion, more than intended. It was turned off with the emulated GPU
  (`--motion_blur=false`); ours draws it too unless `--motion_blur=false`
  (added 2026-10-19: leaves its one draw out). Scaling the velocities to
  the frame's share of a tick would fix it.
  The previous position also pulsed at 30 Hz, fixed on `beam-stepping`
  (2026-10-19, `--motion_blur_by_tick`, on). The previous view-projection
  is vertex c100 x4, which `sub_821363F0` copies (return `8213653C`) from
  the view at +8080 (this tick's view-projection) when view+48 is set
  (only passes that ran the game logic) and view+44 is 0, or from +8144
  (the previous tick's) otherwise. The view moves the pair on right after
  the logic pass, so the game copies the same matrix all tick (the logic
  pass from +8080, render-only passes from +8144), the previous tick's.
  But copies are paired by address, so only the logic pass's was blended;
  render-only frames uploaded it as recorded, a tick nearer to the frame's
  camera than on the logic frame: the blur's length jumped once a tick.
  Now a render-only copy of the matrix the logic pass copied is noted
  under the logic pass's address, and the replay blends it on every frame
  (`--log_motion_blur_velocity`: all c100 uploads substituted, moved back
  1.51, 1.21, 0.88, 0.56, 0.23 m through a tick at ~46 m/s, against 1 in
  5 before). Zeroing c100 (`--debug_zero_owners=821364D0`) changes the
  velocity resolve (`1B053000`, 16_16 512x288) from flat to large
  everywhere, so c100 drives it. This was the headlight beam on the road
  that sometimes looked like it updated at 30 Hz (the blur covers it at
  speed): the user drove with the fix, fullscreen at 4K, and judged it fixed (2026-10-19).
- **An in-game movie locked up the whole game** (closed 2026-10-19: no
  longer happens, not seen in extensive testing since, the user's call;
  never investigated, so the cause isn't known. Seen by the user in
  v0.3.0, 2026-10-14; not the Ubisoft logo; the user knows where it plays).
  Not investigated yet (milestone 7, the user's call). Plan: launch the
  game, have the user trigger the movie, and if it hangs take every
  thread's stack with gdb to see what it waits on. One lead to check, not
  a finding: with no GPU plugin there are no vblank interrupts. (An
  earlier lead here, that the movie code sets a vblank callback on the
  device, was wrong: its +15144 is its own object's; see B3 in
  `docs/archived_docs/rexglue-removal.md`.) The game
  ships 12 movies in `DATA/TXR/MOVIE` (`OPENING`, `STAGE1-3_OPENING`,
  `SHIBUYA_OPEN`, `SHINJUKU_OPEN`, endings, staff rolls).
- **Fixed (2026-10-25, `--play_movies_with_ffmpeg`, on by default):** the
  movies are played through our own FFmpeg and drawn by our renderer at
  command 28's place (`native-movies.md`); what follows is how it was
  with the movie library.
  **The boot movie (`UBI_LOGO.wmv`) isn't drawn** in our window (seen by
  the user). It's drawn outside the command list (see "Movies" in
  `gpu-functions.md`), which the replay hooks don't see; the log names it
  ("DrawVertices ... called from 8248466C ... outside the command list").
  Tried 2026-10-14 (`2433232`, then removed): wrapping DrawVertices and
  drawing it after the library's call as an auto-indexed draw (vertex
  buffers copied from the fetch constants, `vkCmdDraw` from the start
  vertex), with the texture cache checking that draw's textures every
  frame. It drew on the render thread and showed the logo, but the user
  saw the playback judder in our window, and judged it not worth the
  effort for now: for milestone 7. Not yet known why it juddered; to find out, log per
  movie draw the frame number, the three planes' addresses and a hash of
  the Y plane, and look for repeated or out-of-order frames. The code is
  in `2433232` to start from.

- **Gamma** (done 2026-10-16, `xbox-gamma`; off by default, the user's
  call, 2026-10-19): our window was lighter than the game's (seen side by
  side, 2026-10-14), as the Xbox 360's output gamma wasn't applied.
  `--xbox_gamma=hdtv` applies it; it stays off by default.

  Found 2026-10-16 (branch `xbox-gamma`): at boot the graphics library
  writes the display controller's 256-entry gamma table (DC_LUT_RW_MODE
  0, DC_LUTA_CONTROL 0; `DC_LUT_30_COLOR`, 10 bits a channel, the same
  for all three). It isn't linear: entry 64 is 193/1023, 128 is 462, 255
  is 1023, which is exactly the sRGB curve decoded and re-encoded as
  BT.709 (0.5 → 0.450): the library builds it from the display type the
  kernel reports (`VdGetCurrentDisplayGamma`, type 2, BT.709, in the
  SDK's `xboxkrnl_video.cpp`). The 360's display output sends every pixel
  through it; we didn't. The tables were logged in exclusive mode
  (`gpu_link.cpp` in `f25f871`, at the swap after the table changes;
  removed once copied). So as not to depend on what the SDK reports, they
  are copied from those logs into
  `xbox_gamma_table.h`, one per display type, each captured with the
  SDK's `kDisplayGammaType` changed for one boot (not committed):

  | Type | Table | Entries 16 / 64 / 128 (of 1023; a straight line: 64 / 257 / 514) |
  |---|---|---|
  | 0, linear | the same as type 2 | |
  | 1, sRGB | a straight line (4 × i): no change | |
  | 2, BT.709 (HDTV; the SDK's) | `kXboxGammaHdtv`: darker | 24 / 193 / 462 |
  | 3, power 2.2222 (the SDK's) | `kXboxGammaPower`: lighter shadows | 96 / 268 / 513 |

  `--xbox_gamma=off|hdtv|power` (default `off`, anything else warns and
  is off) applies one to the shown image in place at the frame's end
  (`glsl/gamma.comp`, a compute pass; values between entries blended),
  before the copy to the window, so dumps show it too; it doesn't need
  exclusive mode. Checked with `hdtv` in two attract races with a dump a
  second: the same 19 moments 10-24% darker on average, blacks and whites
  unchanged; the user found it works. The user compared `hdtv` against
  the 360 (2026-10-16): pretty close, but kept off by default (`itc.toml`
  sets `xbox_gamma = "off"` and lists the choices).

- **Textures replaced in memory showed their old contents for a while**
  (fixed 2026-10-15). The game rewrites textures in place as it streams
  track sections; they were hashed again only every 240 frames, so a
  change was noticed up to 3,200 frames late. Now the library's memcpy,
  which writes them (as it does vertex and index data), marks them to be
  reloaded at the next frame; `--native_renderer_verify_textures` checks
  that nothing else changes them (none in an attract race). Five textures
  a race aren't written by memcpy at all, and their writer isn't known;
  they didn't change. Details in `texture-handling-optimization.md`.

- Textures are never freed (fixed 2026-10-19, `memory-leak`): memory
  reused for different textures (another race) left the old images behind. Measured 2026-10-19 (`memory-leak`,
  `--log_gpu_memory`, a 5-minute attract loop of 5 races): textures grew
  from 65 MB (427) to 611 MB (5,256), ~60 MB at each race load and
  ~1 MB/s during races (new textures keep coming as the car drives);
  resolve destinations from 25 to 48 MB (8 more at each of the first
  four loads). Together that's the driver's whole VRAM growth for the
  process (fdinfo `drm-memory-vram`, 327 to 906 MB); GTT (mirrors,
  staging, constant blocks: 1,344 MB) and the pipeline count (111)
  level off. 747 of the new textures started where an older one starts;
  the rest at new addresses, or overlapping old ones elsewhere. On the
  Steam Deck (1 GB VRAM by default) this is what the user saw grow.
  Fixed for race loads (2026-10-19; was `--free_textures_after_race`,
  removed once measured free): when the game leaves a race (`GameMessages_OnPassFinished`:
  the race's draw step stops running, once per race end), the texture
  cache retires every texture loaded from guest memory (resolve
  destinations stay: guest memory doesn't hold them), bumps its generation
  so no answer or last texture set keeps their views, and destroys them
  once the frames in flight are done. Draws load them again, as a race
  load did anyway (the next race's ~500 load in its first seconds).
  Same 5-minute loop: 950-1,200 textures (119-137 MB) freed at each race
  end, VRAM 330-410 MB throughout (906 MB before); the second race's
  frames drawn right. Checked in play by the user (2026-10-19,
  `itc_120.log`): four races with menus between, a pause mid-race (it
  doesn't leave the race: no free, no reload), nothing drawn wrong; VRAM
  back to ~370-380 MB after each race. Left: the growth within a race
  (~1 MB/s, freed at its end; a 107 s race reached 2,268 textures,
  218 MB, VRAM peaking at 575 MB), and resolve destinations (+8 at each
  of the first four loads, then +1). Render targets grew once (22 to 26,
  208 to 285 MB) in the first races and stayed: new targets, not a leak.
  Within a race (2026-10-19, `itc_121.log`): the textures drawn in the
  last 10 s stay at ~450-650 (65-85 MB); those not drawn for 10 s or more
  pile up (~460, ~50 MB by a minute's end). From ~20 s in, many new
  textures overlap held ones, and 97% of those were written since loaded:
  the game streams textures into reused memory. So a texture is freed when
  a new one is loaded over its memory and the game wrote there since it
  was loaded (was `--free_overwritten_textures`; unwritten overlaps are
  left, two textures reading the same memory both staying). Ten attract
  races (`itc_122.log`, 11 minutes): 3,121 overwritten textures freed
  (330 MB), textures at a race's end 76-102 MB (119-137 before), VRAM
  peaking at 403 MB and ending at 370; race 6's frame drawn right.
  Resolve destinations didn't level off: 15 to 48 over ten races. The
  race's glow chain (one 512x288 format 25, one 1024x576 and six 256x144
  format 26) is made again at loads 2, 3, 4 and 7 at another address
  (the game allocates it per race: 1B068000, 1B19B000, 1AA40000,
  1B118000, 1B198000 for the 512x288), ~7.5 MB each time, never freed.
  Fixed (was `--free_moved_resolve_destinations`, removed after the
  play test below): a new resolve
  destination made over the memory of one at another address frees it,
  unless something resolved into it in the last 2 s (a resolve into part
  of a bigger one); one replaced at its own address (another format or
  size) is now destroyed after the frames in flight instead of left
  behind. Ten attract races (`itc_123.log`): each race's new glow chain
  frees the last (all at race entry, ~5 s after their last use); resolve
  destinations stay at 23 (27-32 MB) from the third race on, VRAM peaks
  at 381 MB; race 8's frame drawn right, glow included. Frame rate
  unchanged (one uncapped attract race each with the three fixes off and
  on: 486.0 and 486.4 fps), so the two texture flags were removed: freeing
  a texture loaded from guest memory can't draw wrong (it's loaded again
  when drawn). The resolve destinations' flag stays until a play test, as
  one freed while still sampled would draw black.
  Play test (2026-10-19, `itc_127.log`): three races, one of 6.5 minutes;
  the previous race's whole glow chain freed at a race load (8, at
  14:58:05), nothing drawn wrong. In the long race, textures held grew
  from ~98 MB to ~150 MB in its first 3-4 minutes and then levelled off
  (150-161 MB to its end): the textures not drawn for over a minute and
  never written over stop at ~600 (~50 MB). VRAM peaked at 511 MB.
  With that, the resolve destinations' flag was removed too: all three
  frees always run.

- **Resizing the window and the swapchain** on Wayland: the compositor
  leaves the size to us and never reports the swapchain out of date, so the
  swapchain likely stays 1280x720. The user sees the image follow the
  window's size (2026-10-14), so to players it isn't a problem (maybe the
  compositor scales it); not a player-facing limit any more. Recreating
  the swapchain on the window's size-change events would still give a
  sharper image at other sizes.
- **Performance: shaders are found by hashing their microcode every
  draw** (fixed 2026-10-16, `shader-lookup`: lookups kept by what draws
  read from the shader objects, see "Shader lookup"; measured over races,
  a key never came back with other microcode, so no hooks on creation and
  release were needed). Translations are cached by content hash, so each patched version
  of a vertex shader is translated once; the cost is finding which one a
  draw uses. Since 2026-10-14 each microcode is hashed once a draw
  (`MicrocodeHash`, passed to `ShaderCache::GetInterface` and `Get`, and
  used by the diagnostic maps), not four to six times. Further: key by
  what the library tracks (the shader object and the declaration it's
  patched for; `sub_822AE340` is already wrapped) instead of hashing, but
  a freed object's memory reused for another shader would then draw with a
  stale translation unless shader creation and release are hooked too.
- **Hitches from first-seen shaders** (fixed 2026-10-15: the disk
  caches). Translating a shader took ~1 ms, and new scenery brings 15-25
  at once: pinned to one CPU (`taskset -c 0`, a stand-in for the Steam
  Deck), slow frames spent 21-26 ms translating, every session, since
  translations were kept only in memory; pipelines were made without a
  `VkPipelineCache` (Mesa's own disk cache likely covered the driver's
  compile on Linux). Now both are kept in `cache/` next to the executable
  (`disk_cache.h`, `--native_renderer_disk_cache=false` to turn off):
  - `shaders.bin`: each translation (key: stage, microcode hash, register
    count, interface; value: the SPIR-V and the bindings) and each vertex
    and pixel shader pair's interface, appended as made and flushed (the
    game exits without warning). A header holds a version
    (`kDiskVersion` in `shaders.cpp`: **bump it whenever what a
    translation produces changes**, the SDK's translator, the
    modification `ShaderCache::Get` sets or `TranslatedShader`'s fields)
    and the device features translations depend on; a mismatch starts a
    new file; a cut-short last record is dropped. Interfaces are now also
    kept in memory per shader pair instead of worked out every draw.
  - `pipelines.bin`: the `VkPipelineCache` for all pipelines, loaded if
    its header is this device and driver's, saved (to `.tmp`, renamed
    over) at most every 10 s after new pipelines.
  Second session, pinned to one CPU: all 69 shaders from the cache, none
  translated; 3 slow frames instead of 8, none translating, 17 pipelines
  made in 0.3 ms; the one slow frame in the race was texture loading
  (34.5 ms for 44 textures, 11 MB). Texture streaming is the hitch left.
- **Hitches from texture streaming** (improved 2026-10-15). New track
  sections bring textures loaded on the render thread in the frame that
  first uses them. Untiling went block by block (an address computed and
  a `memcpy` per 8- or 16-byte block); now `GatherTiledRow` copies whole
  runs (the tiled layout keeps 16 bytes contiguous, aligned in x; 8 for
  1-byte blocks), checked equal to the old gather on 180,224 rows of a
  race, and the byte swap uses SSSE3 shuffles (x86-64-v2 has them;
  scalar elsewhere). Pinned to one CPU, the race's first frame (44
  textures, 11 MB) went from 33.2 ms to 9.8 ms; during the race the
  frame spending the most on textures in each 5 s took 3-11 ms. The log
  now gives hashing time in "long frame" lines and, every 5 s, the time
  spent loading and hashing textures and the worst frame. A per-frame
  time budget (deferring loads to later frames) was considered and not
  done (the user's call): deferred first loads show white placeholders.
  Since then hashing is gone too (textures are marked written by the
  library's memcpy instead): texture time per 5 s pinned went from 30-40
  ms to 1-11 ms. What's left to try, in order, is in
  `texture-handling-optimization.md`.
- **The attract race's grayscale filter flickers with the game pinned to
  one CPU** (`taskset -c 0`; seen by the user, 2026-10-15). Since the
  frame pacer fix (`d8c10c5`, a due tick always gets the next pass); the
  build before it doesn't flicker pinned (it runs in slow motion
  instead), and nothing flickers unpinned or on the Steam Deck. Not
  investigated (the user's call): likely the filter is drawn from
  something that follows logic passes, and the pass pattern under one
  CPU differs. A known issue for now.
- **Performance: string-keyed caches** (fixed 2026-10-14). Pipelines, the
  ID pass's pipelines and pipeline layouts were keyed by `std::string`
  copies of their keys (a 96-byte `PipelineKey`: a `malloc` and a byte
  hash and compare every draw), and texture sets by a string of their
  contents in a map cleared every frame (a node and a key allocated per
  set). Now `PipelineKey` and handle pairs are the keys, and texture sets
  use `FrameSetCache` (an open-addressed table and one key buffer, kept
  between frames). With the shader hashing above: uncapped attract race
  239 to 258 fps mean (10th percentile 191 to 206; two runs each). The
  profile before (2026-10-14, uncapped, render thread): recompiled game
  code and graphics library 21%, libc 16.5% (`memcmp` ~5%, `memcpy`
  ~2.5%, `malloc` 2%+), `Passes::State::Draw` 12%, the Vulkan driver
  12%, blending 7%, textures 6.6%, shader lookup 5.2%, the mirror 5.1%,
  `ReadRegisters` 3.7%.
- **A freeze while driving** (closed 2026-10-19: no longer happens, not
  seen in extensive testing since, the user's call. Was to re-examine in
  milestone 7, the user's
  call; seen by the user, 2026-10-14, in a
  driven race after `4410ce8`, the indexed draw without packets; to look
  into later, the user's call). The log (`itc_560.log`) shows no slow
  second in the race (slowest 131 fps at the 144 cap) and the game's ticks
  stayed at 30, so either the hitch was under ~0.1 s or the picture
  stopped changing while frames still went out. The same race had **failed
  draws** in its busiest 5 s windows (36 and 74 a frame, with 3,000-3,300
  draws and up to 824 inline draws a frame; earlier logs had them once, 7
  a frame), not known to be related. Since `895055b` the log names each
  failed draw's reason ("failed draws a frame by reason") and any frame
  taking 100 ms or more ("long frame", since 2026-10-15 40 ms or more,
  with the frame's texture loads, shader translations and pipeline
  creations and the time each took: `frame_costs.h`); the next run that
  shows either should say which.
  The user then saw, in v0.3.0, the **HUD dropping out and flickering in
  busy scenes**, with the game stuttering and freezing (2026-10-14). The
  HUD is drawn last, so it's what a full per-frame buffer loses first: the
  constants ring (32 MB, ~9 KB a draw, so ~3,500 draws; the failures above
  came at ~3,050-3,400 attempted draws a frame), the texture descriptor
  pool (4,096 sets) or the inline vertices (4 MB). Now (`renderer-fixes`)
  the constants come in 64 MB blocks per frame (~7,000 draws each) and a
  frame that fills its blocks gets another, kept for later frames; texture
  sets come in pools of 8,192, grown the same way; the inline vertices,
  part of the guest memory mirror, are fixed at 32 MB, and running out is
  its own failed-draw reason. Each growth is logged ("block N added",
  "pool N added"). Checked with 2 MB blocks and 256-set pools (up to 14
  blocks a frame): no failed draws, the frame dumped looked right. A
  driven race on v0.3.0 (logging on) then logged "constants ring full"
  in its busiest 5 s (3,122 draws a frame on average), and nothing else
  failing, so the constants ring is the one that runs out; the HUD didn't
  visibly drop out that time. A driven race on the fix (2,867 draws a
  frame at most) grew nothing. The stutter and freezes weren't seen in
  either run: their cause isn't known.
- **No window when Vulkan has no surface support** (accepted 2026-10-19,
  not worth fixing, the user's call; out of milestone 7): with `XDG_DATA_DIRS`
  missing `/usr/share` (as in VS Code's terminal), the Vulkan loader finds
  no drivers, SDL fails to make the window ("Installed Vulkan doesn't
  implement the VK_KHR_surface extension"), and the renderer logs "couldn't
  start; continuing without it": the game runs with no window and no
  message to the player. It should stop with an error instead.
- **Performance: locked instructions are slow on the render thread** (a
  few hundred cycles each, 2026-10-14: the thread's many stores have to
  drain first). The shader reference count's compare-and-swap still costs
  ~1%, and any atomic added to per-draw code (counters included) shows up:
  keep per-draw counters per thread.
- **Performance, to do: the library's remaining packet writers** (moved
  here from milestone 6's step 5, the user's call, 2026-10-14: not clearly
  worth it now). Besides the indexed draw (done, see "The indexed draw
  without its packets"), the library still writes GPU packets nothing
  reads in exclusive mode: the shader loads' own packets (~1% of the
  render thread), inline draws (`sub_825A17A0`), SetTexture, SetIndices,
  pixel shader constants and others, ~3-4% together (2026-10-14 profile,
  before the reference count change). Each needs the same check as the
  indexed draw (`--native_renderer_check_draw_writes`: which device fields
  it changes besides the command pointer) before its packets are skipped.
- **The render thread is the limit** (2026-10-15): flat out on the Steam
  Deck, at about 7 µs a draw. Measurements and what's been done in
  "Performance: the render thread" below; the fix is the item below.
- **Performance: repeated state calls** (fixed 2026-10-15). Every draw
  recorded its viewport, scissor, depth bias, blend constants, pipeline,
  descriptor sets and index buffer, then the draw. A profile of the
  render thread (uncapped attract race, branch records `perf record -j
  any_call,u` to charge library time to its caller: unwinding through
  `itc` fails, and the release build has no line tables) put ~12% in the
  Vulkan driver, 9% of it from `Draw`, and ~5% in `memcmp`, some of it
  called by the driver. Counted over an attract race (the "following
  another draw" line every 5 s), of ~2,200 draws a frame each repeated the
  previous draw's viewport, scissor, depth bias and blend constants
  ~100%, its pipeline 70-74%, its descriptor sets (offsets aside) 44-51%,
  and its index buffer binding 1% (the same buffer and type 93-97%, at
  another offset). Now `Draw` records only what changed since the last
  draw (`RecordedState`, forgotten at a frame's start, after a resolve's
  draw and after the ID pass), and indexed draws bind the mirror at offset
  0 and start with `firstIndex` (97% then repeat the binding). Descriptor
  sets were still bound every draw, the constants' dynamic offsets
  changing; now only when they change (see "Performance: constants
  written every draw").
  `--native_renderer_skip_repeated_state=false` brings back the old calls.
  Frames dumped every 5 s of an attract race at 30 fps
  (`--native_renderer_dump_every=5`, interpolation off) were
  pixel-identical with and without. Uncapped attract race, alternating
  runs: 257 and 260 fps mean without, 275 and 276 with (10th percentile
  205/204 to 218/224). Pinned to one CPU: 51, 51, 59 without and 53, 62,
  62 with; noisy, so a small gain there at best.
- **Performance: constants written every draw** (improved 2026-10-15,
  branch `descriptor-reuse`). Each draw wrote its five constant blocks
  (system, vertex floats, pixel floats, bool/loop, fetch) to new space in
  the constants ring and bound its descriptor sets with the new offsets,
  though the game sets only the constants that change (on the 360 they
  stayed in the GPU's registers between draws). Each draw reserves ~9 KB
  of the ring (4 KB per float stage), but writes less: only the float
  registers its shaders read are packed in, ~2 KB a draw on average.
  Now `PlaceConstants` compares each block with the last one written in
  the block of the ring in use (`LastConstants`, a host copy; the ring
  itself is uncached memory, not read back) and, when the same, points the
  draw at it; the float registers are compared as they're packed, in the
  same pass. Descriptor sets are bound only when they or their offsets
  differ from the last draw's. Forgotten at a frame's start and when the
  ring moves to another block. `--native_renderer_reuse_constants=false`
  writes every block as before. Over an attract race (the "given
  constants" line every 5 s), blocks reused: system 88-90%, vertex floats
  74-75%, pixel floats 74-75%, bool/loop 100%, fetch 39-43%; constants
  written a frame 4.5 MB to 1.5 MB; descriptor sets bound again for 62% of
  draws instead of all ("with offsets" in the "following another draw"
  line). Frames dumped every 5 s at 30 fps were pixel-identical with and
  without. Uncapped attract race, alternating: 272.7 and 268.6 fps mean
  without, 276.4 and 272.6 with (~+1.4%; 10th percentile 222/215 against
  221/218).
  **Why the fetch block changes** (measured 2026-10-15,
  `--native_renderer_log_constant_changes`, uncapped attract race). The
  block (all 32 texture fetch constants, 768 bytes) differs from the last
  one written for ~60% of draws, and always in a fetch constant the draw's
  shaders read: a texture fetch constant read ~50% of draws, a vertex fetch
  constant read ~15% (its address alone ~5%), only unread ones 0%. So
  comparing or packing only the slots read would gain nothing. (The
  shaders read the block only at the fetch constants their instructions
  name, which `textures`, `samplers` and `vertex_fetch_constants` list,
  except `getWeights`, which reads a texture's size with no binding.) And
  the bind skips it could add are few: the texture descriptor sets
  themselves repeat for only ~47% of draws, and of those, the offsets
  differ for ~10% of draws, the fetch block's alone for 7-9%. Even a fetch
  block never changing would raise binds skipped from ~38% to ~46% of
  draws; the first 38% gained ~1.4%, so this is likely ~0.3%, within run
  to run noise. Not pursued: the texture changes rebind the sets anyway.
- **Performance: reading constants from guest memory** (fixed
  2026-10-15, branch `descriptor-reuse`). Profile of the render thread
  (uncapped attract race, user-time samples): packing each draw's float
  constants took ~14% (vertex 7.8%, pixel 6.6%) and `ReadRegisters` ~4.7%.
  In the packing loop ~85% of the samples were on testing each of the 256
  bits of the shader's `float_constants` mask in turn, a mispredicted
  branch; the loads were `REX_LOAD_U32`, a volatile load and byte swap per
  word, which can't be vectorized. Now the mask is walked run by run of
  consecutive registers (`countr_zero`/`countr_one`) and each run, like
  each of `ReadRegisters`' blocks, is copied by `guest::CopyU32s`, one
  plain loop the compiler vectorizes (`pshufb`) that also reports whether
  any word changed (for the constants reuse). It takes the host address
  once per range, so a range crossing 0xE0000000 (where the SDK's host
  offset changes; the device is at `0x40021B00`, far from it) is copied in
  two parts; tested against `LoadU32` word by word around the line. Kept
  out of a recursive call: that stopped the copy being inlined and
  vectorized. A temporary check computing
  every draw's constants both ways over a whole race: 0 mismatches in
  ~3.6 billion float words and ~12 billion register words. Uncapped
  attract race, alternating, 20 s runs: 284.6 and 284.9 fps mean before,
  329.1 and 319.9 after (~+14%; 10th percentile 247/244 against 284/277).
  (Frames dumped at the same moments can't check such changes any more:
  two runs of the same build already differ, the attract race allocating
  its vertex buffers at other addresses.)
- **Performance: diagnostics on every constant replay** (fixed
  2026-10-15). `BlendState_ReplayConstants` ran, for each vertex constant
  upload of 4+ registers (~1,500 a frame) and with logging off: a clock
  read, a matrix load and a status string (allocated) for a
  `--log_replayed_constants` line, and `SlotOwner`, a mutex and a map
  lookup in a table filled only with `--log_slot_callers`, for
  `--log_upload_owners`. Both now run only with their flag. Uncapped
  attract race, alternating: 276 and 275 fps mean before, 284 and 279
  after.
- **Performance, to do: our renderer's own code** (milestone 7, the
  user's call, 2026-10-14). After milestone 6's speed work our renderer is
  ~78% of the render thread, the replay handlers ~11%, the library ~9%.
  Biggest by the last profile (2026-10-14, after `d74d923`; uncapped
  attract race, ~235 fps; libc and driver time counted in the caller):
  `Passes::State::Draw` 27% (much of it in the Vulkan driver),
  `BlendState_ReplayConstants` 9% (1.3% waiting on its mutex), texture
  sets (`GetTextureSet`) 7%, `ReadRegisters` 3.6%, `TextureCache::GetView`
  3.4%, the mirror (`Mirror`, `IndexRange`, `Buffers_NewestWrite`) ~6%,
  shader lookups (`ShaderCache::Get`, `GetInterface`) 3.7%, `GetTarget`
  2%, `GetPipeline` 1.6%. Known leads: the shader hashing and the
  mirror's redundant copies (both above); texture sets keyed by strings.
  Profile again before picking one.
  Profiled again 2026-10-15 (the method, the breakdown and the next steps
  are in "Performance: the render thread", "Profile of 2026-10-15", below); the
  repeated state calls and the replay's diagnostics are done (above).
  The shares in this item are from 2026-10-14 and out of date: the latest
  breakdown is "Profile of 2026-10-15, after `read-registers`", and what's
  been done since is in that section's status.
- No Vulkan validation layer here yet (`--native_renderer_validation` falls
  back without it; still missing on 2026-10-16); install `vulkan-validation-layers` before drawing gets
  complicated.

## Performance: the render thread

The render thread is the frame-rate limit (flat out on the Steam Deck),
and its cost follows the number of draws: ~7 µs a draw on the Deck before
this work. The issue is the renderer's general load, so the work is making
every draw cheaper. This section was `first-person-performance.md` until
2026-10-15; the "Performance:" items in Known issues above are the fixes
from before it.

Status (2026-10-15, `main` after v0.3.7): skipping repeated state calls
and diagnostics left running (about +9% uncapped together, see "Profile
of 2026-10-15"); reusing constant blocks and skipping descriptor binds
(~+1.4%) and copying constants from guest memory vectorized (~+14%), both
from `descriptor-reuse`, released in v0.3.7 (uncapped ~285 to ~320 fps). A
fresh profile after v0.3.7 is in "Profile of 2026-10-15, after v0.3.7",
with where libc and driver time comes from and the next steps. Since
v0.3.7 (merged 2026-10-15 from `replay-allocations`, `blend-math` and
`read-registers`): interpolation's replay without allocations, blends
planned once a tick and cameras blended once a frame, the byte swap by
hand, and register reads of only what the library marked dirty; together
~12% fewer render thread cycles a draw than v0.3.7 (~7,660 to ~6,760, by
profile; see "Against v0.3.7"). Then the mirrors updated once a frame
(`mirrors-fix`, on by default): -14.7% render thread cycles a
frame ("Hypothesis to test: the mirrors updated once a tick" and what
follows). All of it released in v0.3.8 (uncapped attract race with
the standard flags ~430 fps). Since v0.3.9 (2026-10-16, on `main`):
`Buffers_OnCommand` and `ReplayStats_OnCommand` check their flag before
setting up their logging's stack frame (~-2% of the render thread's cycles
a frame), and `GetRenderer` no longer sets up `Init`'s stack frame on every
call (~-150 thousand cycles a frame); see "`Buffers_OnCommand`'s cost". None
of it checked on the Deck yet.
Then (`texture-binding`, 2026-10-16): texture views and samplers answered
from a table by the fetch constant's words, the signed binding reusing the
unsigned one's view, the table's key built in registers and its hash
fixed: texture binding from ~1,190 to ~350 thousand cycles a frame, the render thread
~5% fewer cycles a frame; then each stage's last texture set reused when
nothing it was built from changed, ~-2.4% more. Against `main`: -6.9%
render thread cycles a frame, +2.8% uncapped fps (see "Texture
binding").
Then (`shader-lookup`, 2026-10-16): shader lookups kept by what draws
read from the shader objects instead of hashing the microcode every draw:
-5.2% render thread cycles a frame (see "Shader lookup").

### The Deck's log (2026-10-15)

`itc_045.log` from the Deck (logging on, a race the user drove, build
of `47484c8`; the log isn't in the repo):

- **The render thread** (`XThreadA1FFD6C0`, entry `82091EF8`,
  `Renderer::ThreadLoop` in `functions.md`) is at 97-98% of a core
  throughout: with `--max_fps=144` it's always the limit on the Deck. The
  main thread is at 46-61%, everything else under 15%.
- **Its cost follows the draw count**: about 7-7.5 µs of render thread
  time per draw (1,875-3,050 draws a frame, 13.4-23.7 ms a frame).
- **Late ticks**: the 30 Hz game ticks are often released over 8 ms late
  (the "late" count in the fps lines; see "frame pacer" in
  `frame-interpolation.md`), 10-28 a second. Ticks per second stay at 30 with no
  grid restarts, so this is uneven motion (judder), not slow motion.
- **Not textures, shaders or pipelines**: no frame over 40 ms in the race
  (the "long frame" lines are all at loads), texture loading at most
  4.7 ms in any frame, all shaders from the disk cache.

### How to measure

The fix is making each draw cheaper on the render thread (or doing fewer
of them), which is the item "Performance, to do: our renderer's own code"
in Known issues above.

Measure on the PC before and after any change. For changes under a few
percent (most of them now), profile the render thread instead of counting
frames (`itc_recomp/tools/profile_render_thread.sh`, see "Measuring small
changes" and "Against v0.3.7"). For larger ones, an uncapped attract race
(`--max_fps=0`, ~430 fps mean with the standard flags since v0.3.8;
`timeout 20`, mean over
seconds 3-18 of the race, as in `CLAUDE.md`), alternating old and new
builds (keep a copy of the old binary outside the build directory; a copy
writes its logs to `logs/` beside itself, so read the newest log there and
check its time), and, only when the user agrees, a pinned one (`taskset -c
0`) as a stand-in for the Deck. Correctness: frames dumped at the same
moments (`--native_renderer_dump_every`) no longer match even between two
runs of the same build (the attract race allocates its buffers at other
addresses), so they can't check a change. Instead, for a change that
should give the same results by a faster path, add a temporary check that
computes both ways on every draw and logs the mismatches, run a whole race,
then remove it (as for the constant copies: 0 mismatches). Then a build for
a Steam Deck: local builds need a newer glibc than SteamOS has, so
push the branch and run CI on it (`gh workflow run build-linux.yml --ref
perf-debug`, then `gh run download <id> -D itc_recomp/out/dist/<name>`;
the release preset is `-O3` with ThinLTO and `-march=x86-64-v2`). The
user unzips it on the Deck (`chmod +x itc`) and drives a race with
logging on.

### Ideas for lightening the render load

Written 2026-10-15: estimates, to be checked. The game draws 2,000-3,000 draws a frame, little for a modern
GPU; the cost is our per-draw overhead from emulating how the 360 drew:
about 7 µs a draw on the Deck, roughly 1.5 µs on this PC (258 fps
uncapped at roughly 2,500 draws; a rough figure), where native renderers
manage well under 1 µs. Roughly by payoff for the effort:

1. **Redraw fewer passes on interpolated frames.** A race frame has ~25
   resolves: the shadow maps (two 1024x1024 depth passes), the 512x512
   and 1024x1024 reflection passes, the 256x144 glow chain, the 512x128
   one that may be the mirror. With interpolation, every in-between frame
   redraws all of them from the same tick. Shadows and reflections
   refreshed once a tick (30 Hz) likely wouldn't be noticed, and reusing
   the tick's images could remove a large share of the draws on most
   frames. Count draws per pass first (the dump tools in
   "Tools" above can) to see what's at stake.
2. **Upload less constant data.** (Done in part: blocks the same as the
   last written are reused, see "Profile of 2026-10-15", Next. The
   estimate below was too high: ~9 KB a draw is reserved in the ring, but
   only ~2 KB written, the floats being packed.) About 9 KB of shader constants is
   uploaded per draw (Known issues above, the constants
   ring): at 2,800 draws ~25 MB a frame, ~1.25 GB/s of copying at 50 fps,
   on the render thread. The translated shaders know which constants they
   read: upload only those, or only what changed since the last draw.
3. **Re-derive state only when it changed.** Every draw reads the whole
   register file, looks up shaders, builds a pipeline key and finds a
   texture set. The game's graphics library keeps dirty flags for exactly
   this; following them would skip most lookups, as consecutive draws
   usually change little (constants, maybe a texture). **Register reads:
   done** (`read-registers`, see "Register reads"): the register file is
   now read only where the dirty masks say. The lookups (shaders,
   pipeline key, texture set) don't use the masks yet.
4. **Split the render thread in two.** One thread replays the game's
   command list and runs the library, and also translates and records
   Vulkan. Recording on a second thread, pipelined a frame behind, could
   nearly double what the Deck can feed (its 4 cores are ~30% busy). The
   biggest structural change and the most work.
5. **Cheaper Vulkan calls**: push descriptors or descriptor buffers
   instead of allocating descriptor sets, more dynamic state, skipping
   rebinds of unchanged state (the last profile had `Passes::State::Draw`
   at 27%, much of it in the driver). **Skipping repeated state: done**
   (2026-10-15, `--native_renderer_skip_repeated_state`, see "Performance:
   repeated state calls" in Known issues): +6.5% uncapped. The
   descriptor sets have since been bound only when they change (62% of
   draws).
6. **Smaller items**: the interpolation blending (~2.5-3 ms a frame on
   the Deck; SIMD; largely done since: no allocations, blends
   planned once a tick, the byte swap vectorized, see "Done on
   `blend-math`"), and the library's remaining packet writers (~3-4%, in
   Known issues).

A draws-per-pass count shows whether 1 and 2 are as big as estimated.

Since (2026-10-16): a larger version of 1, translating every draw once a
tick and replaying our own list on in-between frames instead of the
game's, is written up as a lead in `docs/archived_docs/tick-replay.md`.

### Profile of 2026-10-15 (PC, attract race)

**How it was profiled, with the release build as is** (no debug build:
`-O0` changes what's slow). Start the game uncapped in the background, take
the render thread's tid (the busiest `XThread...` in `ps -L -o
tid=,pcpu=,comm= -p <pid>`), then `perf record -e cycles:u -t <tid>`.
- A flat profile (`perf report --no-children --sort dso,sym`) is reliable.
- Call stacks don't work: `--call-graph dwarf` drops every sample whose
  stack passes through `itc` (unwinding fails there), and the release build
  has no line tables (`addr2line` gives `passes.cpp:?`), though perf does
  name inlined functions.
- To charge libc and driver time to the function of ours that called it,
  record the CPU's branch records instead: `perf record -e cycles:u -j
  any_call,u -t <tid>`, then `perf script -F period,ip,sym,dso,brstacksym`
  (or `brstack` for addresses) and take the first branch whose source is in
  `itc`. Calls go through the GOT (`call *(%r15,%rbx,1)`), so disassembly
  doesn't name the target, but `brstack`'s target addresses do. Tail
  jumps aren't recorded, so a function entered by `jmp` (e.g. `memcmp`)
  is charged to the call before it: treat those with care.
- libc has no symbols perf reads, but `objdump -d /usr/lib/libc.so.6`
  names its internal functions (`__memcmp_evex_movbe`, ...); the load
  address is in `perf script --show-mmap-events`.
- Within a big function (`Draw` is ~15 KB, much of it inlined), `perf
  annotate` doesn't work on this build: it shows other functions'
  instructions under the name. Instead take `perf script -F ip,sym,symoff`
  (the `ip` alone is a run-time address, the executable being
  position-independent), add each sample's `symoff` to the function's
  address from `nm -S`, and count the samples in address ranges of `objdump
  -d --start-address=... --stop-address=...` of it: e.g. the loop between
  two branches. That's how the float constant loop was found.
- After changing code meant to be vectorized, check the disassembly for
  it (`pshufb` for byte swaps on x86-64-v2): a change can quietly stop the
  compiler inlining or vectorizing it.

**Render thread, before the changes below** (uncapped, ~260 fps):

| Part | Share |
|---|---|
| Our renderer (`native::`) | ~37%: `Passes::State::Draw` 13%, textures ~8%, mirror/buffers ~5%, shader lookups ~3.5%, `ReadRegisters` 3% |
| The game's Direct3D library and replay handlers (guest code) | ~21% |
| Vulkan driver (`libvulkan_radeon`) | ~12%, 9% of it called from `Draw` |
| `memcmp` | ~5%, some of it called by the driver |
| `memcpy` | ~4.4%: 2.9% `Draw` writing constants into the ring, 1.1% the mirror |
| Interpolation | ~10%: `BlendState_ReplayConstants` 6%, its mutex ~1.6%, malloc/free ~1% |
| malloc/free elsewhere, other mutexes | ~2-3% |

**Render thread, after v0.3.6, before the constant copies** (uncapped,
~285 fps, `perf record -e cycles:u`, user time only; 2026-10-15): `Draw`
~20% of which the float constant loops ~14% (vertex 7.8%, pixel 6.6%),
`BlendState_ReplayConstants` ~6-7%, `ReadRegisters` ~4.7%,
`TextureCache::GetView` 3.2%, `IndexRange` 2.2%, `GetTarget` 2.1%, the
library's AddRef/Release and packet writers ~1-2% each; libc ~11% and the
Vulkan driver ~8.5% of all samples. The float loops and `ReadRegisters`
are now much cheaper (see Next, 1); no profile has been taken since, so
take one before choosing what's next.

The matrix math in `interpolation/transform.cpp` is only ~1.5% (~137 ns
a product, ~470 blended products a frame, measured with a benchmark):
not worth SIMD.

**Done** (v0.3.6; details under "Performance: repeated state calls" and
"Performance: diagnostics on every constant replay" in
Known issues):
- Draws record viewport, scissor, depth bias, blend constants, pipeline
  and index buffer binding only when changed
  (`--native_renderer_skip_repeated_state`); indexed draws use
  `firstIndex`. Pixel-identical frames; uncapped 258 to 275 fps.
- The constant replay's diagnostics (a clock read and a status string,
  and a mutex-guarded lookup) run only with their flags: 275 to ~281.
- Pinned to one CPU the gain didn't show clearly (runs vary ~15%); the
  Deck's result is still to be seen.

**Next, in order of payoff for the effort:**
1. **Bind descriptor sets only when they change: done** (2026-10-15,
   branch `descriptor-reuse`; "Performance: constants written every draw"
   in Known issues). A block the same as the last one written is
   reused; sets are bound for 62% of draws instead of all, constants
   written fell from 4.5 to 1.5 MB a frame, and uncapped went up ~1.4%
   (272.7/268.6 to 276.4/272.6 fps), less than hoped. The fetch block,
   reused for only ~40% of draws, limits the binds skipped, but not
   worth more work (measured 2026-10-15): it changes only where the draw
   reads it (a texture ~50% of draws, a vertex buffer ~15%), mostly along
   with the texture descriptor sets, so reusing it more could skip binds
   for at most ~8% more draws (~0.3% by the gain above). Details in
   "Performance: constants written every draw".
   **Reading constants from guest memory: done** (2026-10-15, same
   branch): packing the float constants walked all 256 bits of the
   shader's mask with a mispredicted branch each, and every word was a
   volatile load; ~19% of the render thread with `ReadRegisters`. Now run
   by run, copied with a vectorized byte swap: uncapped ~285 to ~325 fps
   (+14%). See "Performance: reading constants from guest memory" in
   Known issues.
2. **Allocations in interpolation**: `PixelConstantBlender::Apply`
   returns a `std::vector` per lighting upload, and a `shared_ptr` is freed
   in the blending path. Check with a new profile whether any mutex is
   still taken per upload (the per-upload `SlotOwner` lock is gone).
3. The bigger ideas above: fewer passes redrawn on interpolated frames
   (1), following the library's dirty flags (3), splitting the render
   thread (4). Discussed with the user (2026-10-15), not tried: a host-side
   copy of the device's constants and state, kept up to date by hooking
   whatever sets them, so draws don't read guest memory. Guest memory has
   to be written as now regardless (the library reads its own device
   struct), and a write missed by the hooks gives wrong rendering, so the
   byte swaps it would save (now cheap) don't justify it alone; the
   payoff would be knowing what changed since the last draw without
   comparing, which is (3) and could skip shader, pipeline and texture
   set lookups too.

### Profile of 2026-10-15, after v0.3.7 (PC, attract race)

On `8ee1120` (v0.3.7 plus docs), uncapped attract race, ~318 fps mean
over the race's seconds 3-18; the render thread at ~98% of a core, the
main thread ~65%. Flat profile (`perf record -e cycles:u -t <tid>`, 12 s
from 14 s after launch, `--log_level=off` as released; a run with
info logging gave the same picture plus ~1% of its interface maps):
`itc` 77%, libc 12%, the Vulkan driver 9.4%, libstdc++ 0.9%. Nothing
dominates any more:

| Part | Share | Biggest items |
|---|---|---|
| `Passes::State::Draw` itself | 10.8% | |
| Vulkan driver | 9.4% | see below |
| libc | 12% | see below |
| Texture binding | ~8% | `GetView` 3.5, `GetSwizzledView` 1.4, `GetTextureSet` 1.4, `GetSampler` 1.2, `SwizzledSigns`, `GetTextureLayout` |
| Mirror | ~7% | `IndexRange` 2.8, `Buffers_NewestWrite` 1.4, the per-frame `mirrored` set's insert 1.3 (`unordered_set<uint64_t>`), `Mirror` 0.8, `TakePending` |
| Interpolation | ~7% (+ ~1.3% of libc) | `BlendState_ReplayConstants` 7.1, `QuaternionFromRotation` 0.5 |
| Reading state | ~6% | `ReadRegisters` 2.9, `GetTarget` 2.6, `GetHostViewportInfo` 0.7 |
| Shader lookup | ~4% | `ShaderCache::Get` 1.7, XXH3 of the microcode 1.4, `GetInterface` |
| Replay handlers and library (guest) | ~15% | render states 2.0, sampler states 1.7, the shader reference count ~3 (below), SetIndices 0.8 |

**Where libc and driver time comes from** (branch records, `-j any_call,u`,
8 s; each sample outside `itc` charged to the source of the first branch
from `itc`, by a script over `perf script -F period,ip,dso,brstack` with
the load addresses from `--show-mmap-events`; the flat profile of a
branch-record run is skewed, so take shares from a plain run):

- `Draw` calls 10.3% of the thread's time outside `itc`: the driver 6.6%
  (call sites, by the function table offset they call through and their
  arguments: `vkCmdBindDescriptorSets` 2.3%, `vkCmdDrawIndexed` 2.2%,
  `vkCmdBindPipeline` 1.3%, one more 0.8%), `memcpy` 0.7% (one site),
  `memcmp` ~2% spread over ~10 sites, some of it the driver's (tail jumps
  aren't recorded, so a driver function that jumps to `memcmp` is charged
  to the call before).
- `PlaceConstants`: `memcpy` 0.9% and `memcmp` 0.8% (writing and
  comparing constant blocks).
- Interpolation's allocations: `_int_free` from a `shared_ptr`'s control
  block 0.9%, malloc/free from `BlendState_ReplayConstants` ~0.6%,
  `vector<float>` copies 0.2%: ~1.7% with libstdc++.
- `BeginFrame` freeing 0.4%; `GetTextureSet` into the driver 0.6% (sets
  allocated); `Resolve` into the driver 0.4%.
- **The "Release" samples (`sub_822A67B0`, 2.3%)** follow a call to AddRef
  from SetVertexShader (`__imp__sub_822A8808`) in every sample: it calls
  AddRef on the new shader, then reaches Release of the old one by a tail
  jump (not recorded). So that's the locked compare-and-swap of binding a
  different vertex shader (the ~48% of binds that aren't the same one),
  ~3% with AddRef's own 0.8%.

**Next, from this** (estimates):
1. **Interpolation's allocations and the replay's lookups: done**
   (2026-10-15, branch `replay-allocations`). The lighting blender
   (`PixelConstantBlender::Apply`, inlined into
   `BlendState_ReplayConstants` with `Substitute` and `BlendProduct`; the
   matrix math in `transform.cpp` keeps its own symbols, ~1.5%) allocated a
   252-float vector per upload and copied it three times, allocated a
   `vector<bool>`, looked objects up in two `std::map`s (one cleared every
   frame, so a node per upload) and compared the upload with a copy of
   itself. It now reuses its buffers, keys both maps by hash (the
   occurrence counts go stale by frame instead of being cleared, and are
   pruned with the entries), skips that compare when blending from the
   latest value (the default), and copies what `--log_pixel_outcomes`
   reads only with it. The per-object extras are a fixed array, and the
   replay frame the render thread drops (~1,500 products, a node each) is
   freed by the main thread when it publishes the next. Checked over two
   whole attract races (~30 million lighting uploads each) against the old
   blender run side by side: every value uploaded and put back the same;
   outcomes differed only for uploads holding a NaN at the race's end
   (old "not as recorded", since NaN never equals itself; new "rejected";
   both left as recorded). Uncapped attract race, alternating, 20 s runs:
   312.7, 321.8, 320.5 fps mean before, 330.8, 331.4, 330.2 after (~+4%;
   10th percentile 271/281/281 against 289/289/285). Render thread:
   `BlendState_ReplayConstants` 7.1% to 6.0%, libc's `free` ~1.6% to
   ~0.5%.
   Then, the same day: lighting uploads loaded with `guest::CopyFloats` (a
   byte-swapping loop meant to vectorize; it didn't once inlined, see
   "Done on `blend-math`") straight into the entry, without the
   copy, stopping early when equal to last tick's bit for bit. Checked the
   same way (also with `--pixel_blend_from_latest=false`): every value
   the same. **No measurable gain**: `BlendState_ReplayConstants` stayed at
   6.0%, fps within noise (328.2, 328.2, 320.7 before; 330.4, 330.8, 331.6
   after). So the lighting uploads' loads and copies weren't where the
   remaining 6% goes; what is isn't known (the camera products'
   `Substitute`, matrix loads and stores, or the ~20 cvar reads an upload
   are the candidates): split it with a profile (functions marked
   `noinline`, or sample offsets within the function) before more work.
   **The split** (a build with `Apply`, `Substitute`, `BlendProduct`, the
   matrix loads and stores and the logs' upload hooks `noinline`):
   `PixelConstantBlender::Apply` 3.6% (~24% its loop sorting the 252
   components, ~17% the loop storing the blend, ~15% at its entry),
   `BlendState_ReplayConstants` itself 1.8% (~20% a locked increment per
   camera product, ~25% putting the lighting upload back float by
   float), `ReplayCameras::Substitute` 1.1% (~55% the `unordered_map`
   lookup: a divide, then a chain of nodes), the matrix math ~1.5%, the
   logs' hooks ~0.6%. Fixes, one at a time:
   1. **The locked increment: done.** `counts_.replayed_products`, a
      `std::atomic` read only by `--log_blend_state`, is counted only with
      it. `BlendState_ReplayConstants` 6.01% to 5.75%; fps within noise
      (325.0 to 327.4 mean over three alternating pairs, one pair the
      other way).
   2. **`Substitute`'s lookup: done.** The frame's products are in an
      open-addressed table (`ProductTable`: slots of address and index, at
      most half full, a multiplicative hash; the products stored together)
      built by the main thread. Checked over a whole attract race against
      the `unordered_map` kept beside it: the same product for all 33.8
      million lookups. Measured by profile, not fps (the user's call: fps
      runs vary more than such a change; see below): `BlendState_
      ReplayConstants` 919 to 822 thousand cycles a frame (two runs each),
      ~0.6% of the render thread.
   3. **`Apply`'s loops through local pointers: done.** The flags it
      writes are bytes, which may alias anything, so the loops reloaded
      the vectors' start and end and recomputed the size every iteration
      (seen in the disassembly: `mov (%r12)`, `mov 0x8(%r12)`, `sar`,
      before; a compare with a register after). Also switched slots by a
      per-register table instead of a scan of six ranges per component.
      Checked against the old blender as before (both blend modes; only
      the NaN uploads' outcome differs). `BlendState_ReplayConstants`
      834, 809, 823, 854, 833 thousand cycles a frame (step 2's runs) to
      813, 783, 761 (~-45 thousand, ~0.3% of the render thread; less than
      the split's ~0.9% for the whole loop: the reloads were only part of
      it).
   4. **Storing the blend and putting it back: done.** The blender
      computes the whole upload into a buffer (the blend where it blends,
      the recorded bits elsewhere) and writes it with `guest::StoreU32s`
      (the store counterpart of `CopyU32s`); the restore after the upload
      uses it too. The select loop vectorized only once written without
      branches (the blend computed for every component, chosen with `&`
      rather than `&&`): check the disassembly for `mulps`/`subps`.
      Checked against the old blender as before, bit for bit (both blend
      modes). `BlendState_ReplayConstants` 796, 790, 818 thousand cycles
      a frame (step 3, alternating) to 733, 746, 731 (~-60 thousand, ~0.4%
      of the render thread).

   Over steps 1-4, `BlendState_ReplayConstants` went from ~920 to ~737
   thousand cycles a frame (5.9% to 4.8% of the render thread), on top of
   the allocations removed before (7.1% to 6.0%, and libc's `free` ~1.6%
   to ~0.5%): from ~1.1 million cycles a frame to ~0.74, about 2.3% of
   the render thread, plus ~1.1% of `free`.

   **Measuring small changes.** Fps in alternating runs varies ~±1.5%
   between runs of one build, and so does the render thread's total
   cycles per frame (15.55 and 15.79 million for one build), so changes
   under a few percent don't show in either. Instead, profile both builds
   at the same point of an attract race and compare the changed
   function's **cycles per frame**: its share of the profile times the
   thread's cycles (perf's "Event count"), over the frames drawn in the
   profiled seconds (the `--log_fps` lines stamped within them). Two runs
   each agreed within ~3%.
2. **The mirror's per-draw work** (~7%): cache each draw's index range
   (lowest, highest) by index buffer, count and format, dropped on a
   memcpy write as the mirror's copies are; a flat table instead of the
   `mirrored` `unordered_set`.
3. **Texture binding** (~8%): cache what `GetView`, `GetSampler` and
   `SwizzledSigns` work out per fetch constant (its 6 words). **Done**
   for views and samplers, and texture sets reused (`texture-binding`,
   2026-10-16; see "Texture binding"); `SwizzledSigns` not.
4. **Descriptor binds** (2.3% in the driver plus our share of `Draw`):
   bound for ~62% of draws, mostly for new constant offsets. Push
   descriptors, or constants reached through one buffer with offsets in
   push constants, would cut them; a change to how the translated shaders
   read constants.
5. **The shader reference count** (~3%): the counts' atomics can't simply
   go (Release has ~40 callers, some on other threads). One option: hold a
   reference of our own to each vertex shader once bound, so SetVertexShader
   needn't touch counts; shaders would then never be destroyed (the user's
   call).
6. **Shader lookup** (~4%): key by object and declaration (Known issues).
   **Done** (`shader-lookup`, 2026-10-16; see "Shader lookup").

### Next: interpolation's blending logic and matrix math

After `replay-allocations` (merged 2026-10-15), measured with
`itc_recomp/tools/profile_render_thread.sh` (uncapped attract race, render
thread ~15.5 million cycles a frame): `BlendState_ReplayConstants` ~772
thousand cycles a frame (5.0%; `PixelConstantBlender::Apply`,
`ReplayCameras::Substitute` and `BlendProduct` are inlined into it), and
the matrix math in `transform.cpp` ~290 thousand (1.9%):
`QuaternionFromRotation` ~100, `SplitViewProjection` ~53, the transform
decompositions ~60, blends ~45, `Multiply` ~16.

Leads, not yet measured:

- **Decompositions repeated every frame** (done, see "Done on
  `blend-math`"). `BlendProduct` decomposes both
  ticks' world matrices (`ScaledTransformFromWorldMatrix`, quaternions) and
  splits both ticks' cameras (`SplitViewProjection`) for every product on
  every frame, though they depend only on the tick's inputs; at ~330 fps a
  tick is ~11 frames. And ~1,500 products a frame share a handful of
  cameras, each split again per product. Computing them once per tick (or
  per distinct matrix) would leave only the blend and the multiply per
  frame.
- **The lighting blender's per-component sorting** (in `Apply`): within a
  tick, render-only frames upload the same values, so its outcome and
  which components keep the tick's value could be kept per entry and
  reused while the upload is bit for bit the one sorted.
- A fresh split first (done on `blend-math`, below): mark `Apply`,
  `Substitute`, `BlendProduct` and the logs' upload hooks
  `[[gnu::noinline]]` in a temporary commit (as `adf4a8f` did), profile,
  revert (`76fe176`'s markers were only reverted on `read-registers`).

#### Done on `blend-math` (2026-10-15)

Measured with `profile_render_thread.sh`, two or three runs a build,
alternating. Builds with `PixelConstantBlender::Apply`, `Substitute`,
`BlendProduct` and the logs' upload hooks `[[gnu::noinline]]` (a temporary
commit, `76fe176`, removed on `read-registers`: all of this section's and
"Register reads"' profiles were taken with it), so the parts show apart. **The split** (thousand cycles a frame):
`Apply` ~370-410, `BlendState_ReplayConstants` itself ~250, `Substitute`
~85, and the math that depends only on the tick ~235:
`QuaternionFromRotation` ~130, `SplitViewProjection` ~50, the
decompositions ~60. All of `interpolation::` ~1,170.

1. **Blends planned once a tick.** The main thread, after `MatchTick`,
   works out each paired product's `ProductPlan` (both world matrices
   decomposed, which path the world takes: blend, wheel or the tick's) and
   splits each distinct pair of view-projections once (`CameraPair`,
   keyed by both matrices' bits); the replay frame shares the tick's
   plans. The render thread only blends and multiplies. Checked over two
   whole attract races (17 million products) against the old
   `BlendProduct` run beside it: the same matrix, parts and stats for
   every one. `interpolation::` ~1,170 to ~950 thousand cycles a frame.
   (`--log_blend_state`'s sample of rejected cameras is now logged once a
   tick per distinct pair rather than per product.)
2. **Each camera blended once a frame** (`CameraBlends`, by the plan's
   camera index, stamped by frame). Checked the same way (15.5 million
   camera products, the same view-projection and eye). ~993 to ~920.
3. **The byte swap by hand.** An annotated profile of `Apply` (by
   address: the build has no line info, and `perf annotate -s <name>`
   silently annotated another function) showed the sorting loop ~28%
   (mostly the per-component "unchanged" test), loading the upload
   (`CopyFloats`) ~16% and storing it (`StoreU32s`) ~8.5%, both a scalar
   `bswap` per word: the loops in `guest.h` vectorize alone but stayed
   scalar once inlined. They now swap four words with SSSE3's `pshufb`
   (`_mm_shuffle_epi8`, part of x86-64-v2), the rest one by one; scalar
   without SSSE3. Checked against the scalar loops for counts 0-70 at
   every alignment. `CopyU32s` is also how the renderer reads registers
   and constants. Its old loop did have `pshufb` in it, but only on the
   path for a range crossing 0xE0000000, which never happens: the
   ordinary path was the scalar one (~60% of `ReadRegisters`' samples in
   it). The hand-written swap serves both paths. Per symbol, thousand
   cycles a frame, three runs each: `Passes::State::Draw` (constants)
   ~1,733 to ~1,501, `Apply` ~409 to ~351, `BlendState_ReplayConstants`
   ~221 to ~184 (putting the lighting upload back), `ReadRegisters` ~453
   to ~417 (now ~46 plus ~371 in `CopyBlock`, no longer inlined: filter
   profiles by more than one name). The render thread ~330 thousand
   cycles a frame lower overall (~2.2%).
   `ReadRegisters` copies ~350 words a draw and is still ~417 with the
   copy vectorized (most samples on the `pshufb` after the load): see
   "Register reads" below for why, and the fix.
   Uncapped attract races, alternating: 341.8, 345.7, 346.1 fps mean
   against 332.1, 337.9, 335.6 before (~+2.8%).

#### Register reads (`read-registers`, 2026-10-15)

`ReadRegisters` (`native/state.cpp`) fills the renderer's `RegisterFile`
from the device's shadow: 7 register blocks and the fetch, bool and loop
constants, 349 words. Measured with `--native_renderer_log_register_reads`
(uncapped attract race):

- **It runs once per draw**, ~2,150 times a frame (`AfterDraw`; command
  18's items come one per command), copying ~750,000 words a frame
  (~3 MB). Only ~9,000 of them change (~4 a read); 40% of reads change
  nothing. By block, the share of reads changing it: fetch constants
  ~60%, 0x2180 ~27%, 0x2200 ~12%, 0x2100 ~10%, the rest ~1% or 0.
- **Not mainly memory stalls.** Timed with the time stamp counter, a copy
  took ~300 cycles and the same copy repeated right after ~233, so
  ~three quarters of it was the copy itself, not waiting on the shadow
  (the guest's library, which writes the shadow, runs on the render
  thread too, so the shadow should be in cache). The timing itself proved
  unreliable for small copies (it read ~200 whatever the code did, so
  the fences dominate), so changes were judged by profile; `perf stat`
  cache-miss counts weren't taken.
- **What changes is known already**: the library's setters mark what they
  write in three dirty masks (device +16, +24, +32), and its draw flushes
  the marked units and clears the masks (layout in "The register shadow
  as a whole", `docs/archived_docs/gpu-functions.md`). In exclusive mode our
  `DrawPackets_IndexedDraw` clears them itself, so it now hands the masks
  (with the bits the shader load returns) to `MarkDeviceDirty` first. Other
  library paths that flush (other draws, clears, predicated draws) go
  through the flush helpers, whose hooks mark what they're given
  (`sub_822ADE30`, `sub_822AE070`, and `sub_822ADC08`, which writes 0x2203
  itself), and InlineDraw marks the words it overwrites in `regs`.
  `ReadRegisters` copies only what's marked: ~15 words a read.

Checked over a whole attract race (boot, title, race; ~2,200 reads a
frame) against reading every block whole after each read: 0 words
differ. The first try differed only in 0x2203 (~1 a frame), until
`sub_822ADC08`'s hook marked it. Menus, other modes and the cockpit
weren't covered by the check.

Profiles, three runs each, alternating, thousand cycles a frame:

| Build | `ReadRegisters` (+`CopyBlock`) | `DrawPackets_IndexedDraw` | Marking | Render thread |
|---|---|---|---|---|
| `blend-math` | 431, 403, 478 | 53, 49, 56 | | 14,594, 14,929, 14,657 |
| dirty runs, by block (first try) | 239, 228, 239 | 74, 79, 83 | ~3 | 14,486, 14,696, 14,377 |
| dirty bits through a table | 141, 167, 151 | 75, 73, 87 | 30, 22, 26 | 14,133, 14,380, 14,528 |

So about −215 thousand cycles a frame (~1.5% of the render thread); the
thread's total fell ~380 on average, within its noise. The first try
converted the masks per block with `__builtin_bitreverse64` (the library
numbers units from the top bit) and looped over all 10 blocks, finding
runs: ~110 cycles a read for ~15 words, spread over the loop's
bookkeeping (no x86 instruction reverses bits, so each is a long run of
shifts and masks). Now the draw only ORs the masks, and the read walks
each mask's set bits through a 3×64 table (shadow offset, register,
words).

Left, unexplained or not done: `ReadRegisters` is still ~150 thousand
cycles a frame (~70 a read) for ~15 words, and the marking in the draw
~25 more; `MarkRegistersDirty` grew from ~3 to ~25 between the two builds
for no reason found (it's called from the flush helpers' hooks only).
Readers of `RegisterFile` could also learn what changed (the masks say
it), e.g. to skip comparing the fetch block when no fetch bit was set;
not tried.

#### Against v0.3.7 (2026-10-15)

v0.3.7 built from its tag in the same tree (only `itc_recomp/src`
differs; same compiler, ThinLTO) against `read-registers` at `4f8f436`
(`blend-math`, the register reads, the temporary noinline markers
removed). `profile_render_thread.sh`, three runs each, alternating, after
a warm-up run of v0.3.7 for its shader cache. The draws are the same
(~2,100 a frame in the attract race, from the log), so cycles a draw
compare directly.

| Build | Render thread, million cycles a frame | Per draw | Frames in the 12 s |
|---|---|---|---|
| v0.3.7 | 16.10, 16.12, 16.02 (16.08) | ~7,660 | 3,793, 3,798, 3,815 |
| current | 14.20, 14.07, 14.29 (14.19) | ~6,760 | 4,284, 4,333, 4,241 |

−11.8% of the render thread's cycles a draw, ~+13% frames. Biggest
changes by symbol (one pair, thousand cycles a frame):
`BlendState_ReplayConstants` 1,092 to 633 (planned blends, cameras once a
frame, the byte swap, and its parts inlined again), `State::Draw` 1,801
to 1,425 (constants' byte swap), `ReadRegisters` 427 to 148, `GetTarget`
453 to 225 (not changed on purpose; probably `CopyU32s` inlined into it,
not checked), `QuaternionFromRotation` and `SplitViewProjection` ~130 to
~11 (once a tick). Larger: `IndexRange` +46, `ShaderCache::GetInterface`
+35, `Buffers_OnCommand` +36 (noise or inlining, not looked into).

**To investigate: reusing the lighting blender's decisions within a tick.**
After the above, `Apply`'s per-component loop (does each component blend,
keep the tick's value, or reject the upload) is still ~28% of it, and the
light slot checks ~11%. The decisions depend only on the previous tick's
values (fixed within a tick), the upload as recorded and a few options, so
an entry could keep them with the upload they were made on and reuse them
while a frame's upload is bit for bit the same (the blend itself is still
computed per frame with that frame's amount). Not keyed by tick alone: the
light slots hold the previous tick's lights on a logic pass and the tick's
own after, so the first frame after it must decide again. Check against
the old blender over whole attract races, both blend modes; keep
`--log_blend_state`'s rejection counts per frame. Unmeasured: comparing
~1 KB per upload may eat most of the gain.

### Profile of 2026-10-15, after `read-registers` (`mirrors-fix`)

On `843af98` (`main` with `blend-math` and `read-registers`),
`profile_render_thread.sh`, two runs: 14.43 and 14.13 million cycles a
frame (4,193 and 4,295 frames in the 12 s). `itc` 77%, libc 11.3%, the
Vulkan driver 10.7%, libstdc++ 0.8%. By group (share of the render
thread, two runs):

| Part | Share | Biggest items (run a) |
|---|---|---|
| Replay handlers and library (guest, `sub_8...`) | ~26% | Release 2.4, `8258FBD0` 2.1, `8258FC30` 1.7 |
| `Passes::State::Draw` itself | ~10.2% | |
| Texture binding | ~8.9% | `GetView` 3.5, `GetTextureSet` 1.6, `GetSwizzledView` 1.5, `GetSampler` 1.3 |
| Mirror | ~8.4% | `IndexRange` 3.4 (~485 thousand cycles a frame), `Buffers_NewestWrite` 1.5 (~215), the `mirrored` set's insert 1.5, `Mirror` 1.2 (~172), `TakePending` 0.7 (~100) |
| Shader lookup | ~4.7% | XXH3 of the microcode 1.6, `ShaderCache::Get` 1.3, `GetInterface` 1.0 |
| Interpolation | ~4.8% | `BlendState_ReplayConstants` 4.4 |
| Reading state | ~3.1% | `GetTarget` 1.6, `ReadRegisters` 1.1 |
| Pipeline lookup | ~1.0% | the `PipelineKey` `unordered_map` 1.1 |

Also: memcpy's write tracking (`RecordWrite`: the `std::map` of segments,
its `operator[]` and tree rebalancing) ~1%. The script runs with info
logging (it counts frames from the `fps` lines), so its profiles include
`collect_interfaces`' `std::map` (`interpolators_by_shader`, 1.0%), which
a released build (`--log_level=off`) doesn't pay; the same in every build, so
comparisons hold.

So the mirror is now the largest of our own parts after `Draw`, ~1.2
million cycles a frame (~560 a draw at ~2,150 draws). Where it goes, per
draw:
- `IndexRange` scans every index of the draw (vectorized, `passes.cpp`)
  to find the lowest and highest vertex, though most index buffers are
  static and drawn again every frame (and several times a frame).
- `Mirror` inserts each range into `mirrored` (an `unordered_set`, a
  node allocated per new range and all freed at the frame's start) to copy
  a range at most once a frame, then looks it up in the frame's
  `GuestMirror::copied` and asks `Buffers_NewestWrite` (a `std::map`
  lookup, after `TakePending`) whether memcpy wrote it since.

Plan, to measure first (`CLAUDE.md`: logs before changes): count per
frame the index ranges seen, the distinct ones, how many were written by
memcpy since last seen, and the memcpy writes taken. Then:
1. Cache `IndexRange`'s result by (address, count, format, endian,
   restart), valid while memcpy hasn't written the range (its sequence, as
   the mirror keeps).
2. Replace `mirrored` with a flat open-addressed table stamped by frame
   (as `ProductTable`), so nothing is allocated or cleared.
3. Answer "written since?" cheaply when nothing was written since the last
   question (`Buffers_Sequence` unchanged), before the `std::map` lookup.

**Measured** (`--native_renderer_log_index_ranges`, uncapped attract race,
`itc_744.log`; per frame, the race's 5 s lines):
- **Index ranges are almost never rewritten.** ~1,700-2,200 scans a frame
  (~1.5-2.5 million indices), ~650-830 distinct ranges. Of the scans,
  ~61% repeat a range already scanned this frame, and ~100% find it
  unwritten by memcpy since its last scan (first seen and written since:
  0.0% when rounded). An unwritten range's kept result was the same as the
  scan for every one (0 mismatches over the race), so nothing but memcpy
  writes them. A cache would remove nearly all of `IndexRange`.
- **memcpy writes ~130-260 times a frame**, so the sequence is never
  unchanged between a range's copy and the mirror's next question (0% of
  ~1,100 questions a frame): plan item 3 as written gains nothing.
- **The mirror** is called ~4,800-6,100 times a frame (index and vertex
  ranges), 81% for a range already copied that frame (the `mirrored`
  insert finds it), and asks `Buffers_NewestWrite` ~950-1,150 times.

So a cache's check matters: `IndexRange` costs ~230 cycles a draw (~485
thousand a frame over ~2,100 draws), and `Buffers_NewestWrite` ~195 a
question (~215 thousand over ~1,100), about the same. Checking each cached
range with `Buffers_NewestWrite` on every draw would gain little. Instead:
- check each cached index range once a frame, as the mirror already does
  for the same range (same address and size; the mirror already assumes
  memcpy doesn't write a range between two draws of a frame, which
  `--native_renderer_check_late_writes` checks): ~61% of draws then need
  only the lookup;
- and make the "written since?" question itself cheaper, e.g. a table of
  the newest write's sequence per 4 KB page (1 MB for 512 MB), so a range
  is a few loads instead of a `std::map` search; a write in the same page
  but outside the range only costs an extra scan or copy. Count how often
  that happens before choosing it.

**Done: the index range cache** (`IndexRangeCache` in `passes.cpp`,
`--native_renderer_cache_index_ranges`, on by default). An open-addressed
table by address, count and format (emptied if it reaches 32,768 ranges)
keeps each range's lowest and highest index, the write sequence when
scanned, and the frame it was last found unwritten in. A draw whose range
was found this frame takes the result; otherwise `Buffers_NewestWrite`
decides once a frame whether it's scanned again. Checked with
`--native_renderer_check_index_cache` (scanned anyway and compared;
removed 2026-10-15 once the mirror work was done, in its last version
`2b7f2a2`): two whole attract races, ~62 million cached results, 0 differ.
Profiles, one binary with the cache off and on, three runs each,
alternating (`ITC_ARGS`, a new option of `profile_render_thread.sh`),
thousand cycles a frame:

| Cache | Render thread | `IndexRange` | `DrawIndexRange` | `Buffers_NewestWrite` |
|---|---|---|---|---|
| off | 14,463, 14,539, 14,207 (14,403) | 495, 458, 470 | 16, 17, 11 | 204, 193, 199 |
| on | 14,016, 13,452, 13,793 (13,754) | 0 | 83, 83, 86 | 313, 308, 308 |

So `IndexRange`'s ~475 is gone, for ~70 more in the lookup and ~110 more
in `Buffers_NewestWrite` (the once-a-frame checks): ~−290 directly, ~2% of
the thread (the total fell ~650, ~4.5%, but that's within its noise added
to the direct gain). Next: the mirror asks the same question of the same
range in the same draw (`Mirror` of the index range), so the cache's
answer can be passed to it, removing the added ~110.

**Done: the cache's answer passed to the mirror.** `DrawIndexRange`
keeps what `Buffers_NewestWrite` said of the draw's index range when it
asked (`draw_index_newest`, reset at each draw's start), and `Draw` passes
it to `Mirror`, which asks itself only without it (or when the range was
clipped at the end of physical memory). This relies on what the mirror
already did: no memcpy write to an index range between two points of one
draw. Checked over an attract race with `--native_renderer_verify_mirror`
(every range not copied compared with guest memory: 2.1 million, 0
differ) and `--native_renderer_check_index_cache` (4 million, 0 differ).
Profiles against the previous commit (separate binaries, three runs each,
alternating), thousand cycles a frame:

| Build | Render thread | `Buffers_NewestWrite` | `DrawIndexRange` |
|---|---|---|---|
| cache only | 13,795, 13,758, 12,584 | 338, 354, 311 | 139, 129, 121 |
| answer passed | 13,441, 13,656, 13,613 | 230, 285, 272 | 77, 94, 93 |

So ~−115 for the two together, as expected (the thread's totals are too
noisy to show it: the third "cache only" run drew ~8% more frames than
any other). Over both steps the mirror's per-draw work is ~−400 thousand
cycles a frame (~3% of the render thread).

### Hypothesis to test: the mirrors updated once a tick (the user's, 2026-10-15)

**Outcome:** done and merged (`mirrors-fix`, released in v0.3.8, on by
default); the handover below is kept as written, with the
results after it ("Test results", "The experiment", "Draws' mirror work
removed", "A race the user drove").

For a new session to test. Read "Buffers" and the "Guest memory is
mirrored" decision above first, and "Render command recording" and
"Interpolation" in `frame-interpolation.md`.

**Where things stand.** Branch `mirrors-fix` (not merged; whether to
start from it or merge it first is the user's call; ask before creating
branches) has, on top of `main`:
- the render thread profile after `read-registers`: the mirror ~8.4% of
  the render thread, the largest of our parts after `Draw`;
- `--native_renderer_log_index_ranges` (counts below);
- the index range cache (`IndexRangeCache`, `DrawIndexRange`), and its
  write check passed to `Mirror` (`draw_index_newest`): ~-400 thousand
  cycles a frame of ~14,000 together (~3%), checked over attract races;
- `--native_renderer_check_index_cache`, temporary (removed after the
  mirror work, see below);
- `profile_render_thread.sh` takes extra game flags in `ITC_ARGS`.

What the mirror still costs a frame on that branch, thousand cycles:
"written since?" (`Buffers_NewestWrite`, a `std::map` search of every
segment memcpy ever wrote) ~260 and `TakePending` ~95, `Mirror`'s own
time ~140 (mostly, by inference, the inlined lookup in
`GuestMirror::copied`), the `mirrored` set's inserts ~1.8%. All of it is
bookkeeping: ~6,000 `Mirror` calls a frame (81% for a range already handled
that frame) decide what to copy, and ~0.1 MB a frame is copied.

**Why the question is asked at all.** The mirrors (two 512 MB host-visible
buffers made once at start, one per frame in flight, used in turn) are
copies of guest memory, since RADV won't import it. The game writes vertex
and index data with plain memcpy (as on the 360, where the GPU read the
same memory) and never says what changed, so every copy is checked before
use: has memcpy written its range since? In every race checked, no range's
contents changed after loading (sections reloaded in place carry the same
data); the check guards memory reused for other data.

**The hypothesis.** The game was written for a fixed 30 Hz tick: logic
(and, the hypothesis says, everything that writes what the GPU reads)
runs only on ticks. So guest memory the GPU reads only changes on logic
passes, and the mirrors need updating once a tick, not checked draw by
draw. Then the mirrors work as front and back buffers alternating by tick:
the GPU draws from a mirror that doesn't change while it's in use, and the
other takes the writes. Draws do no mirror work at all.

**What's known that bears on it** (`frame-interpolation.md`):
- Every frame is a main loop pass. Logic passes (a 30 Hz tick due) run
  Update and Draw; render-only passes (in races) skip Update, and Draw
  records a new command list from the same game state. The command list is
  double-buffered and flipped every pass; the render thread replays the
  previous pass's list while the main thread runs the next pass. So drawing
  runs one pass behind, overlapping the next pass's logic, as it did one
  tick behind on the 360 (not a new hazard from interpolation; an earlier
  claim in this session that it was is wrong).
- memcpy writes into the physical views (`F7xxxxxx`-`FCxxxxxx`) ~130-260
  times **per render frame** (`--native_renderer_log_index_ranges`'s
  "memcpy writes taken", uncapped attract race, ~330 fps), yet index ranges
  drawn were 0% rewritten. So something writes physical memory every frame,
  most likely not vertex or index data (textures are written by the same
  memcpy, see `texture-handling-optimization.md`; or dynamic data). If
  those writes happen on render-only passes and include ranges draws read,
  the hypothesis fails for them.
- Pass type and number: `frame_pacing::GameMessages_IsRenderOnlyPass()`,
  `GameMessages_PassNumber()` (`game_messages.h`; main thread). The memcpy
  wrapper is `sub_825A7410` in `native/buffers.cpp` (writes into the
  physical views are queued in `g_pending` with their caller).

**Test first, with logs** (CLAUDE.md: logs, not guesses). Add a flag that,
for each memcpy into the physical views, records: the calling thread (main
or which other), the pass number and whether it's a logic or render-only
pass, the caller (`lr`), and whether the range overlaps a vertex or index
range drawn in the last two frames (the mirror's ranges; a per-frame list
is enough) or a texture. Summarize every 5 s by caller: writes and bytes
on logic and on render-only passes, by thread, and how many overlapped
drawn ranges. Run attract races and, with the user, a driven race (new
sections stream in as the car moves; attract races may not cover it).
- Hypothesis holds if every write overlapping drawn vertex or index data
  is on a logic pass (or is the same contents again). Writes on render-only
  passes into other memory (textures, non-drawn data) don't matter to the
  mirror.
- Also count writes landing in a range the render thread is drawing from
  at that moment (the list being replayed): if any, the game relies on the
  overlap being harmless, and the snapshot point below matters.

**If it holds, the design** (estimates; work out each before building):
- Each mirror is guest memory as of a pass's recording. A write goes into
  the back mirror at once (from the memcpy wrapper, on its thread; the
  mirrors are mapped, any thread can write) or is queued, and the front
  gets the writes it missed when it becomes the back.
- The swap: at the first pass after a logic pass whose list the render
  thread replays. Before writing into the old front, wait for the fences
  of frames still drawing from it (at most two frames in flight).
- Inline vertices are in the mirror too (`inline_offset`, written every
  frame by the render thread): move them to a small per-frame-slot buffer,
  or they'd change under a frame in flight.
- The index range cache (`mirrors-fix`) drops entries overlapping each
  applied write instead of asking `Buffers_NewestWrite`; the `mirrored`
  set, `GuestMirror::copied` and the per-draw `Buffers_NewestWrite` go.
  `g_writes` (the segment map) stays for the logging tools.
- At start: copy every segment memcpy wrote before the mirrors existed.
- It still assumes vertex and index data only arrives by memcpy (as now).

**Checking it**: `--native_renderer_verify_mirror` (every range not copied
compared with guest memory; adapt it to compare each drawn range with
guest memory as of the snapshot), `--native_renderer_check_late_writes`,
and the pictures (a driven race by the user). **Measuring it**:
`profile_render_thread.sh`, old and new binaries in their own directories,
three runs each, alternating; expect the mirror's ~1 million cycles a
frame mostly gone.

**A cheaper fallback** if it doesn't hold: a table of each 4 KB page's
newest write sequence instead of the `std::map` search (count first how
often a write lands in a cached range's page but outside the range), and a
flat table stamped by frame instead of the `mirrored` set.

**Test results, attract races (2026-10-15).** `--native_renderer_log_physical_writes`
(`buffers.cpp`): each memcpy into the physical views with its thread
(main, or numbered by first write), pass number and type, caller, the
render frame and whether a list was being replayed then, and whether the
bytes were already the same; checked a frame later against the vertex and
index ranges the mirror got in the frames from two before the write's to
one after, against the replayed frame's ranges, and against the texture
cache. Every 5 s a summary, overall and by caller and thread; each write
changing drawn data on a render-only pass or under the replay is logged
on its own line with the frames that drew it. Two uncapped attract races
(40 s and 70 s, logs `itc_753`, `itc_754`):
- ~75,000 writes a second (~250 a frame at ~300 fps, ~10-15 MB a second).
  ~95% are from one thread (thread 3; callers `822AE900`, `825A17FC`,
  `822B0278`, `825903B4`, `822A00AC`, `822A0060`, `8229F8D8`, `8229F88C`),
  steadily on every pass, never into drawn ranges or textures: by its
  steadiness most likely audio (not checked). Another thread (2; `820ED6B8`,
  `820ED910`, `820ED920`) writes textures in bursts, on any pass.
- **Drawn data does change on render-only passes**: 35 writes in the
  70 s race, in 4 bursts (one pass each, e.g. pass 1785, 12761), on the
  main thread from game code (`820E78E8`, `820E7DDC`, `820E7F5C`,
  `820E82B0`, `820E8368`, `820E8420`, `820E84D8`, `820E8590`: in
  `sub_820E7598`, `sub_820E7CA0`, `sub_820E8028`, see "Buffers"; all three
  called from one function near `820E86F0`-`820E8890`; small vertex
  ranges, 64 bytes to 26 KB, in pairs of the same size; what they hold
  isn't known). So with the mirrors swapped only on ticks, those ranges
  would be drawn from a mirror without them.
- But **every one of those ranges was drawn only in the frame after the
  write** (new data, drawn first by that pass's own list), never in the
  frames before it; logic passes' writes into drawn ranges likewise. **No
  write landed in a range the list being replayed reads** (0 in both
  races). So no range was changed while a frame could be drawing it.
- Not yet covered: a race the user drives (sections streamed as the car
  moves).

So the hypothesis's core holds in these races (nothing a frame in flight
reads is ever written), and only its timing doesn't (new data also
arrives on render-only passes).

**The experiment (2026-10-15).** `--native_renderer_mirror_by_tick` builds
the design above: draws read the front mirror, swapped as a logic pass's
list starts replaying (the main thread queues each list's pass type as
`Renderer::WaitForFrame` hands it over, `Renderer_OnListHandedOver`; the
render thread takes one per frame, `Renderer_OnReplayStart`); memcpy's
writes are applied at frame starts to the back mirror (free with two
frames in flight as long as it wasn't the front in the frame before);
inline vertices get half their region per frame slot. Draws do no
copying. `--native_renderer_verify_mirror` is no use with it (it slows
frames below 30, so every frame swaps), so drawn ranges are instead looked
up in the writes the front hasn't had (exact, given memcpy is the only
writer). 70 s attract race (`itc_756`): 150 swaps per 5 s (one a tick) in
~1,700 frames; drawn ranges missing a write: none in logic passes' lists;
in render-only passes' lists, exactly the loader bursts above (vertex
ranges of 768-25856 bytes, `820E7xxx` callers), each stale for the 2
frames left in its tick. Pictures otherwise right.

`--native_renderer_mirror_to_both` (with it): the writes taken at each
frame's start also go into the front mirror. 70 s race (`itc_757`): no
drawn range missing a write; the write log saw 45 writes changing drawn
data, every one drawn only in the frame after, none under the replay.
Speed, uncapped attract races alternating (seconds 3-18): default 360 and
358 fps, to both 372 and 366 (~+3%, near the run-to-run noise; draws
still make the `mirrored` set's inserts and the index range work, which
this would let go).

**Draws' mirror work removed (2026-10-15, `7d62381`).** With
`--native_renderer_mirror_by_tick` and none of the mirror's diagnostics,
draws skip the index range (`DrawIndexRange`), the vertex sizes and
`Mirror` (the `mirrored` set) altogether, as the mirrors need nothing from
them; the segment map (`g_writes`) isn't kept either (only diagnostics
and `--native_renderer_log_texture_writes` read it). With the mode,
`--native_renderer_verify_mirror` looks each drawn range up in the writes
the mirror hasn't had (fast; none missing over a 60 s race with
`--native_renderer_mirror_to_both`). Render thread profiles, same build,
alternating, `ITC_ARGS` off and on (`--native_renderer_mirror_by_tick=true
--native_renderer_mirror_to_both=true`), Mcycles a frame: off 13.643,
13.679, 13.622; on 11.649, 11.537, 11.722: **-14.7%** (frames drawn in the
12 s window 4,445 against 5,113). Gone: `Buffers_NewestWrite` ~245k,
`Mirror` ~185k, `TakePending` ~90k, `DrawIndexRange` ~70k cycles a frame,
and the inlined set and map work. Left: `Buffers_OnCommand` ~90k a frame
(see "To check" below).

**`Buffers_OnCommand`'s cost (fixed 2026-10-16).** Perf's attribution
was right; the `perf annotate` above was likely read against a rebuilt
binary. In a fresh profile the samples sat on the function's own prologue
and epilogue: ThinLTO had inlined `Seen` and the summary into it, so it
saved six registers, set up a 0x258-byte frame and a stack protector on
every replayed command (~27,000 a frame) before checking the flag.
`debug::ReplayStats_OnCommand` (`--log_replay_commands`) did the same,
~0.6% of the render thread. Both now check their flag and call a
`[[gnu::noinline]]` function for the logging; the check inlines into the
call site. Render thread, Mcycles a frame, alternating: before 11.442,
11.979, 11.883, 11.867, 11.796; after both fixes 11.699, 11.367, 11.592
(~-2%); neither symbol shows in the profile any more. Looking for the same pattern elsewhere (the render
thread's hot functions ranked by the share of their samples in their
first 64 bytes) found `GetRenderer()` (`renderer.cpp`): 1.3-2% of the
thread, 58% of it at entry, as `new Renderer()` and `Init` were inlined
into it with a 0x948-byte frame, set up on every call (several per
command). The start is now `[[gnu::noinline]] StartRenderer()` and
`GetRenderer` inlines into its callers: one profile each, 11.732 before,
11.402 after (~150 thousand cycles a frame, its share before). The rest
with many samples at entry (`sub_8258FD48`, `sub_8258FF50`) are wrappers
with small frames, not this pattern. What was written before:

**To check: `Buffers_OnCommand`'s cost.** `Buffers_OnCommand`
(`native/buffers.cpp`) is called from `Renderer_OnCommand`
(`native/renderer.cpp`) for every replayed command, and without
`--native_renderer_log_buffers` it returns at once (one cvar read). Yet
profiles give it 78-105 thousand cycles a frame (~0.7% of the render
thread; the six profiles above, mode off and on alike), and it was +36
thousand against v0.3.7 ("Against v0.3.7"). `perf annotate` of it
(`by_tick_2`) put most of its samples at addresses inside other
functions' code (`Seen`, `Buffers_OnFrameStart`), so perf's symbol
attribution in this ThinLTO build (code in `.ltext`) may be wrong, and
the cycles may belong elsewhere. To find out: profile a build with the
check moved to the call site (`if (Buffers_Logging())` around the call in
`Renderer_OnCommand`), or with `-DITC_LTO=OFF`, and see whether the 90k
goes or moves to another symbol; `perf report --sort sym,srcline` may
also show where the samples really are.

**A race the user drove (2026-10-15, `itc_769`)**, with both flags and
`--native_renderer_verify_mirror`, capped at 144: ~3.5 minutes, ~140 s
racing; no drawn range missing a write in any 5 s summary, and the
pictures looked right to the user.

Was suggested first (for the user to decide): since writes only
land in memory no frame in flight reads, each write could be copied into
both mirrors when memcpy makes it (on its thread), and draws would do no
mirror work at all; no swap and no fence wait. Inline vertices would
still need their own per-slot buffer, and the start-up catch-up copy
stays. Its risk is the same assumption as now (vertex and index data only
by memcpy), plus that nothing rewrites memory a frame in flight reads,
which `--native_renderer_check_late_writes` and
`--native_renderer_verify_mirror` would catch. Separately, thread 3's
writes are ~95% of what `TakePending` and the segment map handle each
frame for nothing.

Checking a change: run the old code beside the new over a whole attract
race and compare every result, as for steps 1-4 (the lighting blender:
cherry-pick `2c82ae6` and `5942f31`, then `--check_pixel_blender=true`; the
known difference is the outcome label of NaN uploads at the race's end;
the product table: `13ac56f`, which checked every lookup).

### Profile of 2026-10-16 (`main` at `2e7b4df`, v0.4.0 plus CI)

`profile_render_thread.sh`, two runs: 11.62 and 11.51 million cycles a
frame (5,104 and 5,186 frames in the 12 s). `itc` 75%, the Vulkan driver
13.5%, libc 10.6% (`memcmp` 5.1, `memcpy` 4.7). With the mirror's draw
work gone, the shares moved. By group (both runs within ~0.5 of each other):

| Part | Share | Biggest items |
|---|---|---|
| Replay handlers and library (guest) | ~34.5% | Release `822A67B0` 3.2 and AddRef `822A6738` 1.4, SetRenderState `8258FBD0` 2.5, SetSamplerState `8258FC30` 2.1, `8258E7E8` 1.5, `8258EC38` 1.4, shader load `822AED18` 1.3, `822A6008` 1.1, `8258FD48` 1.1+0.5, SetVertexShader `822A8808` 1.0, SetTexture `8258FCE0` 1.0, `822A3908` 1.0, constants `822A8308`/`822A81F8` ~1 each |
| Vulkan driver | ~13.5% | see below |
| Texture binding | ~10.7% | `GetView` 4.7, `GetTextureSet` 1.9, `GetSwizzledView` 1.8, `GetSampler` 1.4 |
| libc | ~10.6% | see below |
| `Passes::State::Draw` itself | ~8.7% | |
| Interpolation | ~5.9% | `BlendState_ReplayConstants` 5.5 |
| Shader lookup | ~5.1% | XXH3 2.4, `ShaderCache::Get` 1.4, `GetInterface` 0.9 |
| Reading state | ~4.8% | `GetTarget` 1.7, `ReadRegisters` 1.2, `GetHostViewportInfo` 1.0 |
| Pipeline lookup | ~2.1% | the `PipelineKey` `unordered_map` 1.2, `GetPipelineLayout` 0.7 |

`interpolators_by_shader`'s `std::map` (1.3%) is the script's info logging
only, as before.

**Callers of libc and the driver** (branch records, 8 s, `--log_level=off`,
charged to the first caller in `itc`): `Draw` into the driver 9.2% (by
their arguments: `vkCmdBindDescriptorSets` with 4 sets and 5 dynamic
offsets 3.1, `vkCmdDrawIndexed` 2.9, `vkCmdBindPipeline` 1.9, one more call
at `+0x38ac` 1.0); `Draw` into libc 4.3%, over ~15 sites; `PlaceConstants`
into libc 2.2% (`memcmp` with the last block 1.4, `memcpy` 0.6);
`GetTextureSet` 1.7% (driver 1.0, libc 0.7); `Resolve` 0.8%; 2.3% of driver
time had no `itc` caller in the stack (the driver's own calls).

### Texture binding (`texture-binding`, 2026-10-16)

Texture binding was the largest item in the profile above (~10.7%). For
every draw, `GetTextureSet` (`passes.cpp`) asks `TextureCache::GetView`
for each of the shaders' texture bindings and `GetSampler` for each
sampler, then builds a key from the results and finds the frame's
descriptor set by it; `SwizzledSigns` reads the same fetch constants again
for the system constants. `GetView` unpacks the 6 words (`ToFetch`), looks
the address up among resolve destinations (`current`, an
`unordered_map`), then the texture in `textures` (a `std::map` of 6-word
keys), reads a cvar, checks loaded/changed, and finds the view for the
swizzle (another `unordered_map`).

**Measured first** (`--native_renderer_log_texture_bindings`, every 5 s;
uncapped attract race, `itc_805.log`, 40 s). Race windows (boot and title
in the first are similar):

| A frame | |
|---|---|
| Draws | 1,750-2,300 (1,075-1,300 with textures or samplers) |
| `GetView` calls | 4,300-5,360 |
| `GetSampler` calls | 2,150-2,680 |
| Descriptor sets asked for | 3,500-4,600 (two a draw), 90-91% found already made this frame |

- **`GetView` is called twice for every texture**: the translator binds
  a signed and an unsigned view of each (`ShaderTexture::is_signed`),
  and both get the same view. So half the calls repeat the one just
  before.
- **The same words as the fetch constant's last call**: views 71-73%
  (much of it the signed binding), samplers 42-46%.
- **Seen earlier in the same generation** (any fetch constant; a
  generation ends when a cache would have to be emptied, below): views
  100.0% to one decimal, samplers 100.0% (samplers depend on nothing
  else). So a cache keyed by the fetch constant's words would answer
  nearly every call; textures new to it are 5-57 per 5 s.
- **What would empty a cache** (`TextureCache::generation()`, now
  counted): frames in which memcpy marked a texture written, 1-7 per 5 s
  (of ~2,000 frames); a resolve changing which image an address samples,
  15 in the boot window and none in the race. First loads and new
  textures don't need to empty it: they happen only on a key's first
  use (results that can change, such as the placeholder for a texture
  deferred because staging is full, mustn't be kept).
- **Whole draws**: the shaders and the fetch constants they read are the
  same as the last draw's for 43-50% of draws (vertex stage 71-75%, pixel
  43-50%). Generations change nothing here (the same to one decimal).

So the hypothesis holds: nearly all of the work is repeated.

(These counts include the signed binding's calls. Counting only the views
still asked of the texture cache once the signed binding copies the
unsigned one's, below, `itc_808.log`: 2,150-2,690 views a frame, the same
as the fetch constant's last 42-46%, as for samplers.)

**Done: answers kept by the fetch constant's words** (`06c72d2`; the
check removed in `0ab2ff7`). `TextureCache::GetView` and `GetSampler`
look the words up in a flat hash table (`BindingTable`, `textures.cpp`):
views by the 6 words and the view type, samplers by the 6 words and the
packed filter overrides. A view's entry holds while
`TextureCache::generation()` is unchanged (bumped when memcpy marks a
texture written, a resolve changes an address's image, or the debug hide
changes); a sampler's while `base_level_only` is. Not kept: null answers
(placeholders, perhaps only until staging has room) and textures still
marked changed (a reload deferred). With `verify_every_frame_` every call
takes the full path. `GetTextureSet` gives the signed binding the
unsigned one's view instead of asking again. The texture cache's stats
(loads, mismatches, resolve hits) now count only the calls not answered
from the table. `--native_renderer_cache_texture_bindings=false` turns the
table off.

Checked with a temporary `--native_renderer_check_texture_bindings`
(each answer from the table also worked out in full) over two whole
attract races with their results screens (`itc_806.log`, `itc_807.log`):
0 of 206 and 204 million answers differed.

Profiles (`profile_render_thread.sh`, three runs each, alternating;
`main`'s code at `7774a95` against `0ab2ff7`), thousand cycles a frame:

| Build | `GetView` | `GetSwizzledView` | `GetSampler` | `BindingTable::Find` | `GetTextureSet` | `SwizzledSigns` | `GetTextureLayout` | Sum | Render thread, million |
|---|---|---|---|---|---|---|---|---|---|
| `7774a95` | 468, 523, 506 | 191, 202, 195 | 167, 185, 180 | | 231, 218, 191 | 48, 42, 41 | 62, 56, 59 | 1,167, 1,225, 1,172 | 11.31, 11.59, 11.36 |
| `0ab2ff7` | (inlined) | | (inlined) | 253, 259, 240 | 130, 134, 129 | 73, 71, 77 | 61, 60, 70 | 517, 524, 515 | 10.86, 10.96, 10.69 |

So texture binding went from ~1,190 to ~520 thousand cycles a frame, and
the thread's total fell ~5% (all three new runs under all three old).
`GetView` and `GetSampler` are inlined into `GetTextureSet` and `Find`
now. `SwizzledSigns`, unchanged, came out ~30 higher; not looked into.

**Then: the lookups' stalls** (`393d641`, kept). Annotated by
instruction (`perf script -F ip,sym,symoff` against `objdump -d`: `perf
annotate` shows other functions' code for this ThinLTO build), most of
`Find`'s cycles (71%) were one stall: `GetView` built the 28-byte key on
the stack with stores of 16, 8 and 4 bytes, and `Find` read it back with a
16-byte load at byte 12, spanning them. A load spanning several stores
can't take its data from them (store forwarding fails), so it waits for
them to be written, ~10-15 cycles. Now the key is two 16-byte SSE2 halves
built in registers (`BindingTable::Key`: words 0-3; words 4-5, the view
type or packed overrides, 0), stored and loaded whole. And each fetch
constant's last answer (a copy of its entry, 32 for views and 32 for
samplers) is checked before hashing (42-46% of calls repeat it,
`itc_808.log`, counting only views asked of the cache). With those, the
signed binding's copy of the unsigned one's `VkDescriptorImageInfo` stalled
the same way (44% of `GetTextureSet`: an 8-byte read of the layout and
padding just after the 4-byte store of the layout), so it copies only the
view now.

Each against `0ab2ff7` (the plain table), three runs each, alternating;
the sum of `GetView`, `GetSampler`, `BindingTable::Find` and
`GetTextureSet` (whichever are inlined where), thousand cycles a frame:

| Variant | Its runs | `0ab2ff7`'s runs alongside |
|---|---|---|
| The per-fetch-constant records (`93a189f`) | 431, 433, 433 | 381, 409, 420 |
| + the SSE key (stall in the copy) | 419, 402, 428 | 401, 403, 402 |
| + the copy by field (`393d641`, kept) | 400, 385, 393 | 388, 402, 417 |
| The SSE key without the records (`a51218d`, reverted) | 443, 433, 410 | 354, 380, 408 |

In `393d641`, `Find` is ~110 (from ~270) and `GetTextureSet` ~280 (from
~130, with `GetView` and `GetSampler` inlined into it), no single stall
left. All the variants are within ~±30 of each other, ~0.3% of the
thread and within its noise: the lookups' remaining ~400 thousand
cycles a frame don't shrink much by arranging them differently. `393d641`
was kept for having the lowest mean (the user's call). Leaving out the
records with the SSE key (`a51218d`) moved more of `Find` back (~180).

**Then: the hash** (`0c67c5e`). What was left of `Find` was its probe
loop (~28% of its samples) and loads of entries: lookups walked long runs
of occupied slots. Counted for one attract race (a temporary counter, not
committed): 6.4-10.2 probes a lookup with the table 13-17% full (~1.1
expected), runs up to 72, worse as textures were added (`itc_809.log`).
The hash multiplied each 64-bit word in, which carries bits only upward,
then folded bits 32-43 down; the texture's address is in the high half of
the second word, so the index (the low 12 bits) hardly depended on it.
Mixed down with MurmurHash3's finalizer (`fmix64`): 1.04-1.07 probes,
runs up to 4 (`itc_810.log`). Profiles against `393d641`, three runs each,
alternating, thousand cycles a frame:

| Build | `Find` | `GetTextureSet` | Sum |
|---|---|---|---|
| `393d641` | 103, 119, 111 | 288, 287, 292 | 391, 406, 403 |
| `0c67c5e` | 56, 68, 58 | 239, 331, 281 | 295, 400, 339 |

`Find` halved in every run (~-50); `GetTextureSet` was noisier.

**Then: each stage's last set reused** (`f496710`; its check removed in
`9a83010`). `GetTextureSet` keeps, per stage, the last set built and what
it was built from: the shader, the layout, the words of the fetch
constants the shader reads (a mask worked out when the shader changes)
and the texture cache's two generations. When all are unchanged, the set
is given again: no lookups, no key, no `FrameSetCache`. A set isn't kept
when any answer it was built from wasn't kept by the texture cache
(`TextureCache::unkept_answers()`: placeholders, deferred reloads, the
table off), with `--native_renderer_hide_cubes`, or past the frame (sets
are the frame's). `--native_renderer_reuse_texture_sets=false` turns it
off. Checked with a temporary `--native_renderer_check_texture_sets`
(each reuse also built in full; the frame's set cache gives the same set
for the same contents) over two attract races (`itc_811.log`,
`itc_812.log`): 0 of 106.5 and 107.6 million reuses differed.

Counted (a temporary counter, uncommitted): vertex stage 73% reused, but
no vertex shader here samples a texture, so those skip only the empty
set's lookup; pixel stage 46-48% reused. Profiles against `0c67c5e`, three
runs each, alternating: render thread 10.91, 10.80, 10.86 million cycles
a frame against 10.56, 10.77, 10.47 (~-2.4%). `GetTextureSet` and `Find`
hardly moved (~240 and ~60): the reused draws' lookups were likely the
cheap ones (entries already in cache). The saving is where the set
lookup's work was, by symbol: libc at `0x184a65` 299 to 151 thousand
cycles a frame (by its address range likely `memcmp`: `FrameSetCache`
compares keys with `std::equal`), other libc spots nearby ~-50, XXH3 (the
set key's hash) 25 to 2.5.

**Against `main` in fps** (2026-10-16): uncapped attract races with
the standard flags, alternating, mean over the race's seconds 3-18 (as in
`CLAUDE.md`): `main`'s code (`7774a95`) 439.4, 434.9, 423.5 (432.6);
this branch (`9a83010`) 445.4, 450.8, 438.1 (444.8): +2.8%, each run above
the one before it. Less than the ~7% the profiles above add up to: those
are steps against different baselines, and fps also depends on the other
threads and the GPU.

**Against `main` by profile** (`profile_render_thread.sh`, three runs
each, alternating, `7774a95` against `9a83010`):

| | `7774a95` | `9a83010` |
|---|---|---|
| Render thread, million cycles a frame | 11.61, 11.61, 11.50 | 10.67, 10.85, 10.82 |
| Texture binding (`GetView`, `GetSwizzledView`, `GetSampler`, `BindingTable::Find`, `GetTextureSet`, `SwizzledSigns`, `GetTextureLayout`), thousand | 1,252, 1,190, 1,174 | 428, 426, 391 |
| Frames in the 12 s | 5,059, 5,058, 5,160 | 5,336, 5,209, 5,302 |

-6.9% render thread cycles a frame (~-793 thousand), nearly all of it
texture binding (~-790, -66%); the set reuse's libc and XXH3 savings
show elsewhere, and other parts moved within noise. Frames drawn rose
only ~3%: on this PC the render thread isn't the only limit (it waits on
the main thread and the GPU too). On the Deck, where it was flat out,
the gain should be nearer the cycles' 7%; not measured.

The user drove a race (build of `9a83010`, 2026-10-16): looks
fine.

**Left to try**, unmeasured estimates:

- Make building a set cheaper for the rest: `FrameSetCache`'s compare
  inline (fixed-size keys) instead of `memcmp`, and a cheaper hash than
  XXH3 for short keys.
- Keep descriptor sets from frame to frame: ~10% of sets are allocated
  and written each frame only because the pools are reset with the frame
  (`GetTextureSet`'s driver calls, ~1% of the thread).
- `SwizzledSigns` (~75) from the table's entry; `GetTextureLayout` (~60) on
  the shader.

### Profile of 2026-10-16, after `texture-binding` (`main` at `596cb3d`)

`profile_render_thread.sh`, two runs (`main_596cb3d_a`, `_b`): 10.66 and
11.70 million cycles a frame (5,343 and 4,864 frames in the 12 s; the
second run drew ~9% fewer frames, the noise seen before). `itc` 75%, the
Vulkan driver 14.2-14.5%, libc 10.4-10.6%. By group (both runs within
~0.3 of each other; the driver's group misses ~2.7% of its samples that
the by-library count has):

| Part | Share | Biggest items (run a), share and thousand cycles a frame |
|---|---|---|
| Replay handlers and library (guest) | ~37.4% | Release `822A67B0` 3.35 (357) and AddRef `822A6738` 1.5 (163), SetRenderState `8258FBD0` 2.7 (278), SetSamplerState `8258FC30` 2.4 (246), SetShaderConstants `8258FD48` 1.8, replay kind 3 `8258E7E8` 1.7, shader load `822AED18` 1.6, `8258EC38` 1.5, SetTexture `8258FCE0` 1.3, `822A3908` (SetIndices' caller) 1.3, DrawIndexedVertices `825902E0` 1.2, `822A6008` 1.2, SetVertexShader `822A8808` 1.2 and `8258FF50` 1.1, constants `822A8308`/`822A81F8` ~1.1 each, memcpy `825A7410` 1.1, SetBlendState `8258FC90` 1.0 |
| Vulkan driver | ~14.3% | one spot at `+0x235ab2` 2.5 |
| libc | ~10.5% | `0x184a65` 1.5 (likely `memcmp`), `0x18e093` 1.4 and `0x18e286` 0.9 (likely `memcpy`) |
| `Passes::State::Draw` itself | ~10.0% | 1,088 and 1,156 |
| Shader lookup | ~6.0% | XXH3 2.0 (215) + 1.1 for short microcode, `ShaderCache::Get` 1.8 (191), `GetInterface` 1.1 (115) |
| Interpolation | ~5.8% | `BlendState_ReplayConstants` 5.7 (604 and 679) |
| Reading state | ~4.4% | `GetTarget` 1.9, `ReadRegisters` 1.4, `GetHostViewportInfo` 1.1 |
| Texture binding | ~3.9% | `GetTextureSet` 2.3 (241), `SwizzledSigns` 0.5, `GetTextureLayout` 0.5, `Find` 0.5 |
| Pipeline lookup | ~2.6% | the `PipelineKey` `unordered_map` 1.7 (182), `GetPipelineLayout` 1.0 |
| Other renderer | ~2.2% | `ApplyBuffer` 0.7, `PlaceConstants` 0.5, `DrawPackets_IndexedDraw` 0.4 |

`interpolators_by_shader`'s `std::map` (1.2%) is the script's info
logging (`collect_interfaces`), as before; a released build doesn't pay it.

So with texture binding down to ~4%, the guest side (over a third) is the
largest part by far; of our own code, shader lookup (~6%: the microcode
hashed on every draw) is now bigger than texture binding, and pipeline
lookup has grown to ~2.6%. The driver and libc callers weren't split
this time (the branch-record method in "Profile of 2026-10-15, after
v0.3.7").

### Shader lookup (`shader-lookup`, 2026-10-16)

Every draw (`Passes::State::Draw`, `passes.cpp`) reads the shader objects
from the device, hashes both microcodes with XXH3 (`MicrocodeHash`), finds
the interface in `GetInterface` by both hashes and two registers, and the
translations in `ShaderCache::Get` by hash: ~6% of the render thread in
the profile above. The idea, as for texture binding: key the answer by
what the draw reads from the shader objects instead of the microcode's
contents. A stage's key: the object, the microcode's address and size
(vertex shader +48, +600; pixel +24, +64), and for the vertex shader the
id it's patched for (+24), the bound declaration's id and whether the
patched copy (`g_loaded_vertex_shader`) is drawn. The whole lookup adds
`SQ_PROGRAM_CNTL`, `SQ_CONTEXT_MISC` and the point and rectangle list
flags.

The risk is a key whose microcode changed behind it. The game's own code
doesn't write microcode (its HLSL was compiled offline and handed to its
Direct3D), so the writers are the game's Direct3D: creating a shader,
patching a vertex shader for a declaration (`sub_822AE340`, hooked: in
place, which changes the patched-for id at +24, or into a copy in the
command buffer), and memory reused after a shader is freed. A game can
also place resources in its own memory and register them with Direct3D
(`XGSetVertexShaderHeader` and the like); whether this one does isn't
known.

**Measured** (`--native_renderer_log_shader_lookups`, every 5 s; a key is
stale when met before this session with microcode hashing differently):

- An attract race, uncapped (`itc_817.log`, 40 s): 1,170-2,310 draws a
  frame; the same keys as the last draw 68-73% (vertex, pixel and the
  whole lookup alike); seen before 100.0%; **stale 0**; the patched copy
  drawn 0 times; ~40-50 thousand vertex shader patches per 5 s (~20 a
  frame), so a generation bumped by every patch would empty a cache
  constantly. The patched-for id in the key makes one unneeded.
- The user's run with the standard flags, capped at 144 (`itc_818.log`,
  ~4 minutes): menus, a race (20:53:15-20:54:30), menus, a second race
  (20:54:45-20:56:20; ~85 new keys at its start, new scenery or a new
  track). Up to 3,670 draws a frame in the second; the same keys as the
  last draw 65-74% in races (40-95% in menus); seen before 99.8-100.0%;
  **stale 0** in every window, for both stages; the patched copy never
  drawn; keys this session grew to 596 vertex, 582 pixel, 602 whole
  lookups.

So a cache by these keys would answer nearly every lookup, and no key
ever went stale here. Not covered: whether freed shaders' memory is
reused for others (the keys only grew, so a reuse with the same address
and size wasn't seen).

**Done: lookups kept by the key** (`294d611`; the check removed in
`31e1474`). `Draw` builds the key (12 words: both objects, their
microcode's address and size, the patched-for and declaration ids,
`SQ_PROGRAM_CNTL`, `SQ_CONTEXT_MISC`, the flags), compares it with the
last draw's, else looks it up in `ShaderLookupTable` (`passes.cpp`, open
addressing at most half full, never emptied); the answer is both
translations, the interface and the two hashes (for the diagnostics keyed
by them, `collect_interfaces`). Not kept: failed translations, draws of
the patched copy (its contents change at one host address), and with
`--native_renderer_log_shader_lookups` (it needs the hashes worked out).
Translations are never freed, so their pointers stay good.
`--native_renderer_cache_shader_lookups=false` turns it off.

Checked with a temporary `--native_renderer_check_shader_lookups` (each
kept answer also looked up in full and compared) over two 90 s attract
races (`itc_819.log`, `itc_820.log`): 0 of 72.5 million kept answers
differed in each (71.0% the last draw's, the rest from the table).

Profiles (`profile_render_thread.sh`, one binary, `ITC_ARGS` with the
cache off and on, three runs each, alternating), million cycles a frame:
off 10.855, 10.952, 10.795 (10.867); on 10.396, 10.303, 10.212 (10.304):
**-5.2%** (~-560 thousand), every run on below every run off. Gone,
thousand cycles a frame: `ShaderCache::Get` ~314, XXH3 of the long
microcodes ~220, `GetInterface` ~140, one of the two short-microcode
XXH3 copies ~65, a clone of `Draw` ~70; `Draw` itself within noise
(~1,040 against ~1,100) with the key's work inlined into it.

**The profile script recorded the wrong thread** in two of the first
runs with the cache on: it took the busiest thread at 14 s, and with the
render thread this light the main thread (~88% of a core, the render
thread ~87%) can be busier. `profile_render_thread.sh` now takes the
busiest thread but `Main XThread` (`74d8739`; the render thread's name,
`XThread<address>`, changes from run to run). Profiles made before it
were of the render thread (it was then clearly the busiest). On this PC,
the render thread is no longer the only limit: the main thread is about
as busy.

**Against v0.4.1 in pictures** (2026-10-16): the v0.4.1 release zip and
this branch (`0436f4f`), attract races of 20 s with the standard flags and
`--native_renderer_dump_every=1`, twice each: 19 frames a run, the same
moments (camera, traffic) in both, nothing drawn differently. The
replay's color filters (none, black and white, sepia) are chosen at
random each run, so pixel differences between runs mean nothing; one
dump a run falls either side of a camera cut (~1 s of drift, in either
build). The user looked at the montages and passed it for merging.

**Against v0.4.1 in fps** (2026-10-16, after merging): the v0.4.1
release zip against a local build of `main`'s code (`31e1474`),
uncapped attract races with the standard flags, alternating, mean over the
race's seconds 3-17 (the logs end a second early): v0.4.1 427.3, 426.4,
426.8 (426.8); `main` 449.7, 452.3, 457.1 (453.0): **+6.1%**, every run
above every v0.4.1 run. Since v0.4.1: texture-binding and shader-lookup.
The release is a CI build (clang 20, stripped) and `main` a local one
(the same preset), which may account for some of it.

### The main thread (2026-10-16, `main` at `2b33ade`)

Render thread baseline first (`profile_render_thread.sh`, two runs):
10.17 and 10.27 million cycles a frame; `itc` 73%, the driver 14.4%, libc
12.0%. But in the same uncapped attract race `top -H` had **`Main XThread`
at 99% of a core and the render thread at 87%**: the main thread (which
runs the game and records its command lists) is now the limit on this PC.
`ITC_THREAD=main profile_render_thread.sh ...` records it instead.

Its profile (8 s): `itc` 93%, libc 5.3%. `__imp__sub_8258CAA0`
(`CommandList::AllocateSlots`) 24.0%, `sub_820F4128` 13.1%,
`sub_821298C0` 10.0%, `CameraIds::Of` 7.4%, `sub_8209C6E0` (light
billboards) 6.4%, `DrawState::AfterDraw` 3.6%, `SplitViewProjection`
2.9%, `sub_825951E0` 2.5%.

**`perf annotate` is wrong on this binary**: it has two executable
segments with different file-offset-to-address deltas (`.ltext` 0x1000,
`.text` 0x3000), and annotate puts samples 0x2000 off (it showed a hot
spot in `__restvmx_87`, which nothing calls). `perf report`'s symbols are
right. To find hot instructions, take the IPs from `perf script -F
ip,sym` and map them by hand: address = IP - (the `r-xp` mapping's start
in `--show-mmap-events`) + 0x79000, then `objdump -d` there.

#### AllocateSlots

A ten-instruction function at a quarter of the thread: a temporary
counter (removed) found **~24 million calls a second, ~51,000 a frame**
at ~470 fps, 1.37 slots each on average, never a full list. Most come from
`sub_82146BD0` (the world geometry recorder), which has 70 call sites,
nearly all for one slot: every command header is its own call (~20 a
draw). So ~45 cycles a call, spent on the translated function's guest
stack frame (`stw lr`, `stwu r1`: byte-swapped guest stores) and a
store-forwarding stall (`stwu` writes `ctx.r1` 32 bits wide, the epilogue
reads it back 64 bits wide). The overflow path calls the game's debug
print (`sub_825A1318`, formatting into a 4 KB stack buffer; 37 callers);
it never ran (no samples in it or its formatter `sub_825A71B0`).

**Done** (`allocate-slots`, `0ab828e`): the override in
`blend_state.cpp` allocates natively (two loads, compare, two stores),
setting `r3`, `r9`-`r12` and `cr6` as the original leaves them, and calls
the original only for a full list. `--native_allocate_slots=false` turns
it off. Then the override's diagnostics (`--log_overlay_uploads`,
`--log_slot_callers`, `--log_recording_by_pass`) moved into a
`[[gnu::noinline]]` function: inlined, they made every call save six
registers, reserve ~700 bytes of stack and check a stack canary (as with
`Buffers_OnCommand`).

Main thread, million cycles a frame, three runs each, alternating, one
binary: native path only 11.31 (off) against 10.36 (on); with the
diagnostics split, 10.55 (off) against **9.68** (on), -8.2%, every run on
below every run off. Against `2b33ade` (11.31): **-14.4%**.
`AllocateSlots` from ~2,500 to ~460 thousand cycles a frame (~9 a call).
Frames counted in the 12 s barely moved (~5,500 to ~5,650): the render
thread (~87%) is nearly as busy, so both threads now matter.

Fps against `main` (`2b33ade`), uncapped attract races with the standard
flags, alternating, mean over the race's seconds 3-17: `main` 446.4,
438.5, 449.1 (444.7); `allocate-slots` 470.2, 455.1, 456.1 (460.5):
**+3.6%**, every run above every `main` run. Smaller than the main
thread's -14.4%, as the render thread is close behind.

Next on the main thread: `sub_820F4128` (13%, its hot spot a 4-byte store
to the guest stack followed by a 16-byte `lvx` of the same spot, also a
failed store forward), `sub_821298C0` (10%), and our `CameraIds::Of`
(7.4%), `DrawState::AfterDraw` and `SplitViewProjection`; other hot
overrides may have inlined diagnostics too.

#### Lights::FindNearest

Re-checked on `main` at `c18f74b` first: in an uncapped attract race
`top -H` had `Main XThread` and the render thread both at 93.6%.

`sub_820F4128` (14.4-14.9% of the main thread, ~1,480 thousand cycles a
frame) collects the lights nearest a point, nearest first (what it does is
in `functions/functions.md`). The check below also counted, over a whole attract
race: ~3 calls a frame (93% on render-only passes), each testing **~6,240
lights** for ~1-7 that pass; and ~63 groups a call scanned again (an
entry's count above 1 makes it scan the same group again), ~1,465 of
those lights. Per light tested the translated loop writes MXCSR at least
twice (`enableFlushModeUnconditional`/`disableFlushModeUnconditional`
around each vector instruction), byte-swaps every load, and reads back
with a 16-byte `lvx` the three floats it just stored to its stack frame.

**Done** (`perf-investigate`, `e283d7b`, `src/hooks/lights.cpp`): the
distance and cone tests run on four lights at a time (byte-swapped
16-byte loads, transposed), with the original's operations in its order
so the same lights pass: `vmsum3fp128` is `dpps` with mask 0xEF, which
adds z² to y² + x² (lanes reversed); the reciprocal square root is
1/sqrt and one Newton step, not fused. The few lights that pass are merged
and sorted one by one as the original does. A group scanned again takes
the lights its first scan passed (the tests don't depend on what's kept,
so it passes the same ones in the same order) instead of testing them
again. Only `r3` is set: the caller reads nothing else after the call.
Comparisons the original makes in double are made in float, so calls
whose f2 or f3 isn't a float go to the original (the caller passes
floats). `--native_nearest_lights=false` turns it off;
a temporary check (`--check_nearest_lights`, since removed) ran both on
every call and compared them: no differences in two whole attract races
(~67,000 calls each). Differences could only
come from denormals (the original's vector instructions flush them, ours
don't).

Main thread, million cycles a frame, three runs each, alternating, one
binary: off 10.14, 10.17, 9.91 (10.07); on 8.68, 8.76, 8.51 (8.65):
**-14.1%**. The function from ~1,480 to ~49 thousand cycles a frame (~3
cycles a light tested).

Fps against `main` (`c18f74b`), uncapped attract races, alternating, mean
over seconds 3-17: `main` 469.5, 470.3, 453.5 (464.4); this 472.0,
468.6, 465.5 (468.7): +0.9%, within the runs' spread. In the same race
`top -H` then had the render thread at 94.2% and `Main XThread` at 83.9%:
the render thread is the limit again, so the main thread's cut shows in
fps only once the render thread gets lighter.

Not done: 93% of the calls are on render-only passes, whose inputs may
be the tick's; if so, the result could be kept a tick (not checked).

#### CameraIds::Of

Main thread on `main` at `c3e4a51` (8.65 million cycles a frame):
`__imp__sub_821298C0` 13.3%, `__imp__sub_8209C6E0` (light billboards)
12.0%, our `interpolation::CameraIds::Of` 9.9% and `SplitViewProjection`
3.3%, which only `CameraIds::Of` calls on this thread: ~13% together.

`CameraIds::Of` (`blend_state.cpp`) numbers a view-projection's camera by
its projection (aspect ratio and depth mapping, matched within 1% in a
table bucketed on a log scale). Every call split the matrix
(`SplitViewProjection`, in double, then a quaternion it doesn't use),
took three `log`s and made up to 27 hash map lookups: ~345 cycles a call.
No diagnostics were inlined into it (its large frame is the split's
result on the stack). A temporary check (`--check_camera_ids`, since
removed) counted over a whole attract race:

- **~3,300 calls a frame**: ~1,400 from `DrawState::OnMultiply` (every
  multiply on the main thread that isn't the recorder's or by a camera
  pass, to find out whether `b` is a camera), ~550 from `OnCopy`, ~1,350
  from `Note` (each product noted, often the same matrix `OnMultiply`
  just checked). ~70% are perspective.
- Only **~250 distinct matrices a frame** (at most ~410) and 12 camera
  ids; **40% of calls are for the previous call's matrix**.
- The ids seen in all keep growing, ~25 a second (~1,580 after 90 s):
  some camera's projection drifts past the tolerance and gets new numbers
  (as the race overlays' did, see `Note`). Not looked into; the table
  grows by those few entries a second.

**Done** (`camera-ids`): the number is a function of the matrix (a
signature that has a number finds it again; the check confirmed it), so
`Of` keeps it by the matrix's bytes: the previous call's matrix first,
then a direct-mapped table of 1,024 entries (80 KB) by a hash of the 64
bytes, compared in full; a miss numbers it as before. 98% of calls hit
(95% with 256 entries). The hash is eight independent multiplies xored
(a chain of dependent ones cost ~30 cycles a call). `--cache_camera_ids=false`
turns it off. The check computed every call both ways: no differences
over a 90 s attract race.

Main thread, million cycles a frame, three runs each, alternating, one
binary: first version (chained hash, no previous-call check) off 8.20,
8.17, 8.27 (8.22), on 7.06, 7.11, 7.17 (7.11), -13.4%, the lookup still
~160 thousand cycles a frame; final version off 8.36, 8.33, 8.27 (8.32),
on 6.60, 7.09, 7.11 (6.93): **-16.7%** (-14.7% without the low 6.60).
`Compute` and `SplitViewProjection` from ~1,140 to ~10 thousand cycles a
frame, the lookup (`Cached`, `Of` now inlined) ~33 (~10 cycles a call).
`DrawState::Note` rose from ~160 to ~190, probably as the lookup is
inlined there.

Fps against `main` (`c3e4a51`), uncapped attract races, alternating, mean
over seconds 3-17: `main` 476.9, 443.6, 464.1 (461.5); this 462.2,
465.6, 466.1 (464.6): +0.7%, within the runs' spread. The render thread
limits, as after `Lights::FindNearest`.

Main thread after it (first-version profile, ~7.1 million cycles a
frame): `__imp__sub_821298C0` 16%, `__imp__sub_8209C6E0` 10%,
`AllocateSlots` 6-7%, `__imp__sub_82146BD0` 5.5%, `DrawState::AfterDraw`
5.4%, `__imp__sub_825951E0` 3.8%, `DrawState::Note` 2.7%. Not looked at
yet: `AfterDraw` and `Note`.

#### DrawState::Note and AfterDraw

Main thread on `main` at `7026d84` (7.98 million cycles a frame, one
run): `DrawState::AfterDraw` 5.1% (~406 thousand cycles a frame),
`DrawState::Note` 2.4% (~189), the `ProductKey` to `ProductInputs` maps'
lookups 1.5% (~122), `pass_outputs_`/`tick_outputs_`' `operator[]` and
`find` 1.3% (~100), `Replace`/`Restore` 1.2% (~97, `BeforeRecordObject`'s
blends). libc's samples aren't symbolized (its symbols are stripped);
their callers come from a recording with branch stacks (`perf record -j
any_call,u`, the first entry of each sample's stack): libc's `memcpy`
(2.2%) is nearly all called by `AfterDraw`, `memcmp` (2.0%) by the
game's `sub_8209BD50` (not ours), and `malloc` (~2%, with its lock) by
`Note`, `AfterDraw` and `operator new`.

`AfterDraw` runs once a Draw, that is once a frame, not once a draw call.
A temporary check (`--check_draw_state`: counts, table sizes, `rdtsc`
around the parts) over an attract race, a frame on average:

- **~1,400 `Note` calls**, ~90 on the logic pass (1 frame in ~15) and
  ~1,310-1,480 on render-only passes (~24 from `OnCopy`). Products are
  numbered among ~170 groups of the same operands (`product_occurrences_`).
- ~740 pass outputs (render-only products by address) and ~770 tick
  outputs (the logic pass's, unchanged until the next one), so **~1,480
  products published a frame**: their addresses differ, as each pass
  records into new command list memory.
- `PublishReplayFrame` ~490 thousand tsc cycles a frame (~330 a product):
  for each, five hash lookups by `ProductKey` (`current_tick_`, `paired_`,
  `previous_tick_`, `identities_`, `plan_of_`) and a ~420-byte
  `ReplayedProduct` (the product, both ticks' inputs and the plan) copied
  into a table allocated for the frame: ~620 KB written a frame, the same
  tick data again every frame.
- `MatchTick` and `PlanTick`, once a tick: ~2 million tsc cycles, ~140
  thousand a frame.
- `Note` ~370 tsc cycles a call (with the `rdtsc`s): an
  `operator[]` on `product_occurrences_` (cleared every frame, so a node
  allocated again for each group), a `current_tick_` lookup and two matrix
  compares (render-only passes check their inputs against the logic
  pass's), and an `operator[]` on `pass_outputs_` (also cleared every
  frame: a node allocated for each output).
- `Note`'s prologue saves six registers, reserves 0x308 bytes and checks
  a stack canary: `--log_overlay_products`' logging is inlined into it.

**Done** (`drawstate-investigate`), in four steps, each checked by
`--check_draw_state` over a 90 s attract race (no differences: ~58
million published products compared field by field with the per-frame
lookups, ~58 million notes' occurrence numbers and tick inputs with
`std::unordered_map`'s and `current_tick_`'s, the billboard cameras bit
for bit in ~39,000 frames):

1. `--publish_by_tick` (default on): `ReplayedProduct` is now the product
   written and a pointer to a `TickProduct` (identity, handler, plan, both
   ticks' inputs), built once a tick in `PlanTick` and kept in the tick's
   `TickPlans`, with an open-addressed index by key. The logic pass's
   outputs are resolved once a tick (again if one changes), each pass
   output with one lookup, and frames nobody holds any more are reused
   with their tables. Main thread, one binary, off 6.91, 7.52, 7.46
   (7.30), on 7.01, 7.10, 6.99 (7.03): -3.6%; by symbol, publishing
   from ~580 thousand cycles a frame (lookups, copies, libc's `memcpy`) to
   ~90, and `memcpy` gone from the profile.
2. `product_occurrences_`, `tick_outputs_` and `pass_outputs_` became
   `FlatMap`s (entries in a vector, an open-addressed index; clearing keeps
   the memory, so no node is allocated a note). `Note`'s render-only check
   finds the tick's inputs through the index and gives Publish the place
   found. `--log_overlay_products`' logging moved out of `Note` (its frame
   from 0x308 bytes with a canary to 0x128 without). Against step 1, two
   builds alternating: 6.99, 6.98, 6.90 (6.96) against 6.66, 6.68, 6.50
   (6.61): -5.0%; `malloc` from ~25 to ~8 thousand cycles a frame.
3. `Note`'s samples were then memory waits: 17% on the index slot's load
   (48-byte slots, ~200 KB, at random), ~35% in the matrix compares against
   the tick's inputs (~580 KB, scattered). Render-only passes note in the
   logic pass's order, so the tick's products are built in the order noted
   and `Note` tries the one after the last found before the index: 85% of
   all notes are found that way, read in order. The compares take four
   floats at a time (`SameMatrix`, the same `==` per float). `Note` from
   ~193 to ~107 thousand cycles a frame (totals 6.48 against 6.52, within
   the runs' spread).
4. `Replace`/`Restore` (~95 thousand cycles a frame) and `Blend`/
   `Multiply` came from the light billboards' override (`sub_8209C6E0`),
   which blended the camera again for every billboard set:
   `--cache_billboard_cameras` (default on) blends them once a Draw.
   `LoadMatrix`/`StoreMatrix` swap four words at a time with `pshufb`
   (the same bits) instead of sixteen volatile 4-byte accesses. Against
   step 3: 6.48, 6.50, 6.62 (6.53) against 6.02, 6.22, 6.06 (6.10): -6.6%.
   The game's `__imp__sub_8209C6E0` itself fell from ~1,020 to ~730
   thousand cycles a frame, probably as it reads the camera we write with
   16-byte loads, which our 4-byte stores kept from forwarding (not
   checked by IP).

Main thread against `main` (`7026d84`), three runs each, alternating:
`main` 7.88, 7.79, 7.94 (7.87); this 6.14, 6.11, 6.18 (6.14): **-22.0%**.
DrawState's symbols together from ~1,300 to ~280 thousand cycles a frame.
Render thread unchanged (two runs each: 10.22, 10.33 against 10.33,
10.28); `BlendState_ReplayConstants` from ~604 to ~562 thousand cycles a
frame, reading the tick's products in place of a fresh copy each frame.
No fps runs: at this point the profiles' cycles are the measure.

The check (`--check_draw_state`) was removed before merging.

Against the last release, v0.4.3 (`2b33ade`, before `allocate-slots`,
`perf-investigate`, `camera-ids` and this), built locally the same way,
alternating: main thread 11.14, 10.97, 11.14 (11.08) against 6.51, 6.37,
6.51 (6.46) million cycles a frame, **-41.7%**; render thread 10.27, 10.31
against 10.39, 10.26 (unchanged), so the render thread is what limits.

Left of ours: `Note` ~110 thousand cycles a frame (~75 a call),
`AfterDraw` ~40 (`MatchTick` and `PlanTick`, once a tick, still use
`std::unordered_map`).

**To investigate next** on the main thread (both translated game code,
the largest left; main thread ~6.1 million cycles a frame):

- `__imp__sub_821298C0`, ~16% of the main thread, the largest; not looked
  at yet (what it does isn't known). Since mapped (B7 loop, 2026-10-22,
  `functions/sprites.md`): `SpriteList::Reset`, which clears a race
  overlay's 500-sprite list on the stack and stores w = 1.0 in all 2,000
  corners (~32 KB a call), though only the first `count` sprites are
  recorded. Made native (B7 loop, `src/sprites/sprites.cpp`,
  `--native_sprites`, the same stores): main thread profile, two
  alternating runs each, 6.059 and 5.987 million cycles a frame with the
  flag off (`__imp__sub_821298C0` ~1,135 thousand) against 5.048 and 5.050
  with it on (`sprites::ResetSprites` ~140 thousand). About 17,000 calls a
  second in an attract race (~120 a frame at ~140 fps). Storing only the
  corners the count uses would cut more, but is a behavior change for the
  user to decide.
- `__imp__sub_8209C6E0` (the light billboards' vertex generation), ~12%
  (~730 thousand cycles a frame) after the change above. It fell ~30% when
  the camera we write into the pass went from 4-byte to 16-byte stores,
  which suggests store forwarding stalls (vector loads of what was just
  stored, as in `Lights::FindNearest`); find its hot instructions by IP
  (see the mapping above) and whether its own stack traffic stalls the
  same way.
  Made native (B7 loop, `src/sprites/billboards.cpp`,
  `--native_billboards`, behind the same override and camera blend; same
  results by harness, ~59,000 calls a second). Its vector steps (the light's
  distance and whether it's in front) switch MXCSR's flush bits twice a
  light, as the translated code's do (more often there), so denormals give
  the same results; not profiled (profiles are no longer part of the
  migration's checks).

### The render queue replay (`speedup-2`, 2026-11-30)

(Since `d3d11-speedup`, 2026-12-04, the direct path is
`hooks::DirectReplayCommands`: one call runs a whole run of direct commands,
the replay's registers written once a run; `docs/archived_docs/windows.md`, "Round
eleven".)

The replay (`src/graphics/render_queue.cpp`'s `RunCommands`, the direct
path `hooks::DirectReplayCommand`) was ~15% of the render thread (uncapped
attract race, ~9.4 M cycles a frame on this PC). Two changes, with no
change in behavior (same calls in the same order, same registers, memory
and float bits):

- The direct commands no longer read MXCSR each (`stmxcsr` and the load
  after it were the hottest pair in `DirectReplayCommand`, ~1.7%, and
  command 7's upload ~0.6% more): after a command the scalar float mode is
  known to be set (the direct bodies leave it, the replay's call puts it
  back), so only `RunCommands`' first command sets it. One call layer fewer
  (`DirectReplayCommand` is `rq::DirectCommand` itself, keyed by the
  command id and the handler the table holds for it), and command 7's
  upload goes to `BlendState_ReplayConstants` as a `base::FunctionRef`.
  9.46 -> 9.13 M cycles a frame (-3.4%).
- Command 8 (SetVertexShaders) is direct: each item's
  D3DDevice_SetVertexShader runs as its guest call would
  (`hooks::SetVertexShaderDirect`), Release's common path made directly
  (`refcount::TryRelease`), the call's registers made only for the guest
  calls it may make (the patches' memcpy, Release's path to 0). 9.28 ->
  9.13 M (-1.6%). (The stashed "direct SetVertexShaders" gained nothing
  because it copied the whole register set for every item.)

Uncapped fps against the build before both: 523 -> 537 (+2.8%, three
alternating 22 s runs each).

Release (`sub_822A67B0`, ~4%) stays. In an attract race it isn't command
20's (ReleaseResources; neither 20 nor 22 ran there, by
`--log_replay_commands`): every call is
SetVertexShader releasing the shader it replaces (~500 a frame, half of
command 8's items; the other half bind the shader already bound and skip
the pair). Its cost is the `lock cmpxchg` on the old shader's count, while
AddRef's on the new one costs ~37 cycles. Only the render thread writes
that line (a perf write watchpoint on it, per thread), so it isn't shared
with another thread. Tried without gain: Release without its entry's
register round trip (the cost moved into `TryRelease`), a prefetch of the
bound shader's count at each draw, a read of it before AddRef, and
`MADV_COLLAPSE` on the heap (refused, EINVAL). rdtsc timings around it
(with lfence) moved the cost around rather than measuring it, so they don't
say where it comes from.

### Loose ends in the Vulkan backend (`speedup-3`, 2026-11-30)

The driver (`libvulkan_radeon.so`) was ~15% of the render thread. Timed
call by call (rdtsc around each `vkCmd*`, attract race, ~560 fps): ~1,670
`vkCmdDrawIndexed` a frame at ~350 cycles, ~545 `vkCmdBindPipeline` at
~435, ~1,020 `vkCmdBindDescriptorSets` at ~210, ~19 `vkCmdClearColorImage`
at ~5,000, ~68 `vkCmdCopyBuffer` (the vertex arena's uploads) at ~935.
Two changes, the same commands' effect:

- `BindResources` keeps its last constants buffer and descriptor set: the
  hash map lookup it made on every bind is gone (forgotten when the map is
  written).
- `UploadBuffer` joins consecutive copies between the same staging and
  destination buffers into one `vkCmdCopyBuffer` with several regions,
  recorded before anything else goes into the uploads and before they're
  closed (separate copies weren't ordered among themselves either).

9.40 -> 9.15 M cycles a frame (-2.6%, three alternating profiles), uncapped
525 -> 539 fps (+2.6%).

Tried or ruled out: binding only the constants' descriptor set when just
the offsets change (4% of binds; no change in the call's cost); folding
the clears into the next pass's load (29 places use a target's image, and
a pass can be smaller than its target: not worth ~1%); `lroundf` (0.3%)
and `memcpy` (~2.7%, mostly constants written into the ring, which they
must be). Profiles with `--log_level=info` also pay for a diagnostic map
(`interpolators_by_shader`, ~1.2%) that players' runs don't fill. On
recordings with branch stacks, `perf report` defaults to branch mode, so
its percentages there aren't samples: count samples with `perf script`.
Batching draws further would need bindless textures, constants indexed
by draw and vertex pulling (a renderer redesign); see also
`docs/archived_docs/tick-replay.md`.

## Resolution (branch `unlocked-resolution`, 2026-10-16)

Goal: `--width`/`--height` and fullscreen. The game draws its 3D view at
1024x576 (2x MSAA) and its final frame at 1280x720; the plan is to scale
every render target and resolve destination by a factor per axis, for
any 16:9 size, and to letterbox other shapes (a real widescreen mode would
mean changing the game's projections, HUD and culling: not planned).

**The translator's scale.** The SDK's `SpirvShaderTranslator` takes
`draw_resolution_scale_x/y` as whole numbers, but uses them as floats
(pixel position `floor(gl_FragCoord) / scale`; scaled textures'
unnormalized coordinates and sizes times the scale), except for memory
export (eM writes, made once per guest pixel by `fragcoord mod scale`) and
the EDRAM emulation's tile sizes, which we don't use. So a fractional
scale only needs memory export to be absent.

**No shader writes memory** (2026-10-16, `itc_783.log`): with
`--native_renderer_disk_cache=false` so every shader is analyzed again,
the "analyzed ... shader" lines (`shaders.cpp`) show eM 00 and no stream
constants for all 74 shaders of the boot, title screen and an attract
race; the user's menu session (`itc_784.log`, 4 shaders more) found
none either. Races in cockpit and bumper view aren't covered yet.

**Nor does any fetch the translator would scale** (`itc_785.log`, the
same run with the line extended): no shader uses unnormalized texture
coordinates, getWeights or texel offsets, and no draw uses the pixel
position (`0.0 draws a frame with PsParamGen`). With these, the
translator's scale changes nothing in this game's translations, so
shaders are translated at scale 1 and the scaling is done in our renderer
alone (no SDK patch). A shader that does use them shows in the
"analyzed" lines.

**Done: the scale** (2026-10-16). `--width`/`--height` set the window
in pixels (one alone keeps 16:9; neither, 1280x720), and the drawing
scale is the largest that fits the window's pixels (the swapchain's size
at start), so 1920x1080 draws at 1.5x. (A `--resolution_scale` flag was
dropped as redundant, the user's call: fullscreen with `--width`/`--height`
already draws at a resolution other than the screen's.) `Passes` keeps each target's guest extent and
draws into an image of it times the scale; viewports are scaled, scissors
and resolve rectangles scaled with each edge rounded the same way in
source and destination (so resolves stay one-to-one copies), resolve
destinations are made at the scaled size by the texture cache
(`set_resolution_scale`), and the depth bias slope is multiplied by the
scale (as the plugin does). Shown frame and main view sizes scale with it.
Checked in attract races: at 1920x1080 every target and resolve at 1.5x
(3D view 1536x864, glow 384x216, shadow maps 1536x1536, frame 1920x1080),
the dumped frame right (`itc_786.log`; the user agreed it looks fine); at
the default, the same sizes as before, the 144 cap held, no failed draws
(`itc_787.log`).

**Done: fullscreen and black bars** (2026-10-16). Our window follows the
SDK's `--fullscreen` (default true, as the SDK's own window; `itc.toml` and
the test command in `CLAUDE.md` set it to false, and a bare
`--fullscreen` or `--no-fullscreen` works): borderless at the desktop's
resolution. In fullscreen `--width`/`--height` set only the drawing
resolution; without them the scale fits the screen.
**High pixel density**: the first fullscreen run (`itc_789.log`) got a
2648x1490 swapchain on this PC's 3840x2160 screen at 145% desktop scaling:
without `SDL_WINDOW_HIGH_PIXEL_DENSITY`, SDL gives the window's size in
the desktop's units and the compositor stretches it, so a 3x frame was
shrunk and stretched back. The window now asks for real pixels, and a
windowed `--width`/`--height` is divided by the pixel density for SDL
(`itc_790.log`: density 1.45, a 1920x1080 window got a 1920x1080
swapchain). Fullscreen then (`itc_791.log`, a race the user
drove): swapchain 3840x2161 (the screen's 1490 desktop units times 1.45),
drawn at 3x (frame 3840x2160, 3D view 3072x1728; one black row below),
150-151 fps at the 144 cap, no failed draws; the user found it looks
good.
At present the frame is blitted as large as fits, centered, the rest of
the swapchain image cleared black (`FitOffsets` in `renderer.cpp`). The
swapchain is made again when SDL reports our window's pixel size changed
(an event watch), since Wayland never reports it out of date. A 1600x1000
window (`itc_788.log`): swapchain 1600x1000, drawn at 1.25x (1600x900),
the cap held. Not done: toggling fullscreen while running, and the drawing
scale following a resized window (it's fixed at start).

**Done: the 3D view at the frame's resolution** (2026-10-16, the user's
request). With one scale for everything, the 3D view (1024x576, 80% of
the 1280x720 frame) came out at 80% of the chosen size and the game's
upscale draw stretched it. Now, at any scale but 1, the main view's
surfaces (pitch 1040, 2x MSAA, color and depth: `IsMainViewSurface`) are
drawn at the scale times 1.25 (`main_view_scale`), and each target keeps
its own scale (`Target::scale`): viewports, scissors and the depth bias
slope use the draw's target's. A resolve destination is made at the scale
of the target resolved into it, one image per scale (`TextureCache`'s
`resolved` by address and scale, `current` the one written last, which
draws sample): the upscale's source `1ECB9000` (1280x720) is also where the
menus resolve their frame, at the frame's scale, so it has two. The
upscale draw samples the left 80% of it in normalized coordinates, which
at 1.25 times the scale is exactly the frame's width: a one-to-one copy.
The default size (scale 1) keeps the console's 1024x576 upscaled. At
1920x1080 (`itc_793.log`): 3D view 1920x1080, its 1024x576 copies
1920x1080, `1ECB9000` 1920x1080 (menus) and 2400x1350 (race); the dumped
frame (cockpit view, with the mirror and HUD) right.

## Historical: what limited the frame rate under the emulated GPU

**Historical: the emulated GPU (2026-10-13).** This is what limited the
frame rate before the native renderer and native audio. Neither the
emulated GPU nor the Audio Worker runs any more by default, so none of it
describes the game as it runs now. For the current limit (the
render thread's own work), see "Performance: the render thread" in
`native-renderer.md`.

Measured 2026-10-13 in a race (9800X3D, RX 7900), with `--log_frame_times`
and `perf record -e cycles:u -g` over the whole run, cut to the race by
the samples in our blending code.

- **The render thread is the limit**: in busy areas it takes 7.5-7.8 ms a
  frame (129-134 fps) while the main thread's pass takes ~3.3 ms and then
  waits. Its CPU time is within 0.1 ms of its wall time, so it never
  sleeps.
- **About half of the render thread's time is a busy-wait on the emulated
  GPU.** `sub_8229D8A0` (46% of its samples) and `sub_825B9A60` (7%, it
  only reads a tick count from the processor block, r13+256 → +332) are
  the game's graphics library waiting on the GPU. `sub_8229D8A0` spins a
  few `db16cyc`, reads the tick count, and gives up after 5000 ticks
  (`sub_822ACAA8`). It's called in loops from four functions; the one in
  `sub_8229E908` waits for space in the ring buffer (see "Waits on the
  GPU" in `gpu-functions.md`). `perf` can't see callers, since the
  recompiled code has no frame pointers.
- **The emulated GPU's thread ("GPU Commands") is busy, not idle**: ~70% of
  a core in user code during the race, nearly all of it command processing
  rather than its idle spin. Its biggest costs are per-register work
  (`VulkanCommandProcessor::WriteRegister` 7.5%,
  `CommandProcessor::WriteRegister` 7.3%, `RegisterFile::GetRegisterInfo`
  4%, `ExecutePacketType0` 3.7%), `pthread_mutex_lock` 3.9%, binding
  updates, and ~3% looking up cvars by name (`cvar::HasNonDefaultValue`,
  a string-keyed hash table, in the draw path). The Vulkan driver itself is
  ~12% of it.
- Our blending is ~4-10% of the render thread (`BlendState_ReplayConstants`
  and the upload wrapper).
- The "Audio Worker" thread spins at ~80% of a core
  (`pthread_mutex_trylock`) the whole time: the SDK's polling wait, not
  audio work. Measured since: it didn't cost frame rate on this PC, and
  our own audio output replaced it (see `native-audio.md`).

So the frame rate in busy areas is set by how fast the emulated GPU
processes the game's commands; the render thread mostly waits for it.

(Moved here from `docs/functions/functions.md`, where it was "Performance", on 2026-10-20.)
