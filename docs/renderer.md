# The renderer

The game draws through a renderer of our own: a regular PC renderer over a
small graphics API of ours, `gpu::Backend`, with a Vulkan 1.3 backend
(every platform) and a Direct3D 11 backend (Windows only). The game logic
keeps building its frame the way it always has. Its frame passes, camera
passes and post effects set targets, clear, resolve and hand chunks to its
render queue, which is now only `draws::DrawOrder`. What it records, though,
is our own pass lists and draw lists (`src/draws/`), not 360 commands. The
render thread draws those lists in the game's order into render targets of
its own. Every
shader is hand-written GLSL. Render targets are GPU images at the game's
size times a resolution scale, and a resolve becomes a GPU copy or draw into
the destination texture's image. There's no EDRAM, no 360 command list, no
command replay and no translated game shader. The frame ends as one
1280x720 (times the scale) RGBA16F image. That image is shown through an
optional Xbox gamma table and fitted into the window. In windows that aren't 16:9 the image takes
the window's shape ("Filling the screen", below).

## Where it lives

| Path | What |
|---|---|
| `itc_recomp/src/gpu/backend.h` | `gpu::Backend`, the API the renderer calls; `gpu/types.h` its types |
| `itc_recomp/src/gpu/vulkan/` | The Vulkan backend (`backend.*`), its functions loaded at run time through SDL (`functions.*`, our own Vulkan-Headers, no Vulkan library at build time) |
| `itc_recomp/src/gpu/vulkan-rt/` | A copy of the Vulkan backend for ray tracing (`--renderer=vulkan-rt`), being built: see [ray-tracing.md](ray-tracing.md). A fix to the Vulkan backend has to be made here too |
| `itc_recomp/src/gpu/vulkan-enhanced/` | That copy without the rays, for the game's own graphics with FSR (`--renderer=vulkan-enhanced`): see [vulkan-enhanced.md](vulkan-enhanced.md). The same goes for fixes |
| `itc_recomp/src/gpu/vulkan-vr/` | A copy of the enhanced backend for a headset (`--renderer=vulkan-vr`), begun: see [vulkan-vr.md](vulkan-vr.md). The same goes for fixes |
| `itc_recomp/src/gpu/d3d11/` | The D3D11 backend (`backend.*`) and its submit thread (`submit_thread.*`): see [d3d11-backend.md](d3d11-backend.md) |
| `itc_recomp/src/gpu/block_arena.*` | Uniform blocks as slots of one host-visible arena (Vulkan) |
| `itc_recomp/src/gpu/frame_time_log.*` | `--log_gpu_frame_time`, `--log_frame_costs` |
| `itc_recomp/src/native/renderer.cpp` | `Renderer`: the window, the backend's choice and set-up, the resolution scale, frame begin and end, dumps, the 5-second stats; the renderer's flags |
| `itc_recomp/src/native/passes.cpp` | `Passes`: targets per game surface, clears, resolves, tiling, movies, the shown image, gamma, dumps; `--msaa`, `--xbox_gamma` |
| `itc_recomp/src/native/scene/frame.cpp` | Applies a pass list's ops (targets, viewport, clears, resolves, tiling, a movie's frame) to the renderer's state |
| `itc_recomp/src/native/scene_draws.*` | Our draws on the render thread: the frame's packet applied (blocks, meshes) and a draw list drawn (see [draws.md](draws.md)) |
| `itc_recomp/src/render/state.*` | The renderer's own state between draws: render states, bound targets, viewport, scissor, sampler stages |
| `itc_recomp/src/draws/frame/` | Game thread: the frame's structure recorded as pass lists (`draws::frame::Chain`) |
| `itc_recomp/src/draws/` | Game thread: the packet of blocks, meshes and draw lists, per system ([draws.md](draws.md)) |
| `itc_recomp/src/native/textures.*`, `layer_arrays.*`, `texture_layers.*` | Textures and resolve destinations ([textures.md](textures.md)) |
| `itc_recomp/src/native/glsl/` | The renderer's own shaders (`resolve.*`, `movie.frag`, `gamma.comp`, `blit.frag`, `swizzle.frag`, `id.frag`) and the draws' (`scene/`); compiled headers `native/generated_*.h` ([shaders.md](shaders.md)) |
| `itc_recomp/src/native/disk_cache.cpp` | `cache/` next to the executable |
| `itc_recomp/src/native/gpu_memory.h` | The renderer's running count of GPU memory |
| `itc_recomp/src/frame_pacing/` | The 30 Hz tick, render-only passes, `--max_fps`, `--delta_time` (`time_step.*`); the main and render threads' hand-off (`renderer_hooks.cpp`) |
| `itc_recomp/src/app_start_up/scene_target.cpp` | The game's 3D view surfaces (`--hdr`) |
| `itc_recomp/src/scene_target/`, `post_effects/` | The game's scene target passes and post effects, recorded as pass lists (`--motion_blur` in `post_effects/record.cpp`) |
| `itc_recomp/src/app/hotkeys.cpp`, `native/app_window.cpp` | The fullscreen toggle and the window's title |

## How a frame goes

### Threads

- **Main thread (game logic).** It runs the game's main loop. Each pass
  posts an Update and a Draw. On a logic pass the Update ticks the game.
  The Draw runs the game's draw code, which writes this frame's packet
  (`draws::`: block updates, meshes, draw lists, pass lists) and hands
  chunks to the render queue (`draws::DrawOrder::Add`). At the end of the
  pass,
  `FrameDriver::WaitForFrame` (`frame_pacing/renderer_hooks.cpp`) hands the
  packet over (`draws::HandOver`), waits for the frame in flight, and then
  paces the next pass (see "Frame pacing").
- **Render thread (the game's own thread, named "render thread").**
  `Renderer_ThreadLoop` waits for the main thread's tick-done event, then
  draws exactly one frame: `Renderer_OnReplayStart` takes the packet,
  `FrameDriver::DrawFrame` runs the game's frame driver, and
  `Renderer_EndFrame` ends and presents the frame. The game's 2-vblank wait
  isn't there.
- **D3D11 submit thread** (D3D11 with `--d3d11_submit_thread`, on): the
  render thread records the frame's context calls and this thread makes
  them ([d3d11-backend.md](d3d11-backend.md)).

The main thread records frame N+1 while the render thread draws frame N.
The GPU has two frames in flight (`kFramesInFlight = 2`). On Vulkan
`BeginFrame` waits until its slot's earlier frame is done (a fence). D3D11
doesn't wait there: DXGI's frame latency (2, or 1 with vsync) blocks
`Present` instead, and its dynamic buffers discard on each frame's first map
([d3d11-backend.md](d3d11-backend.md), "Frames in flight").

### The renderer's start

The renderer starts on the first thing it's asked to draw (the frame's
draws, the front buffer resolve or a movie frame). `Renderer::Init` picks
the backend, opens the window on the main thread (SDL's window calls
belong there) and works out the resolution scale. Then it sets up `Passes`:
the shown image, 1x1 white and zero placeholder textures, the texture
cache and the layer arrays. It also opens the disk cache. If any of that
fails, the log says "couldn't start; continuing without it" and the game
runs with nothing drawn.

### Inside a frame

1. `Scene::Draw` (`frame_driver/frame_driver.cpp`), called by the game's
   frame driver, calls `draws::DrawOrder::Draw` (`draws/draw_order.h`, in
   place of the game's `RenderQueue::Replay`), which calls
   `render::DrawQueue`.
2. `Passes::DrawQueue` takes the packet's places and sorts them as the
   game's render queue did (`DrawOrder::Sort`: bucket, then key, then the
   order they were added in), and draws each chunk's lists in order.
3. `Passes::DrawSceneList` handles each list:
   - A **pass list** (`draws::PassOp`, recorded by `draws::frame::Chain`) is
     applied by `scene_frame::Apply`. Each op does the work of one of the
     game's old commands: render and sampler states, render and depth
     targets, saving and restoring the bound set (and restoring the
     device's boot-time targets, `kRestoreTargets`, which
     `DrawOrder::SaveDefaultTargets` keeps), viewport, scissor, blend
     control, clear, resolve, begin and end tiling, and a movie's frame.
     Shader and constant ops are recorded but nothing reads them.
   - A **draw list** is drawn into the bound targets. It gets a pass over
     the bound color and depth targets (begun only when they change), the
     viewport from the game's states (scaled, without the game's half pixel
     when the viewport transform is on), a scissor over the whole target,
     and the depth bias from the game's states. `SceneDraws` then draws the
     list (see [draws.md](draws.md)). A list marked for the main view
     (`draws::Target::kMainView`) is drawn only into the 3D view's target.
     A list is drawn at most once a frame.
4. The game's video output calls the front buffer resolve
   (`hooks/video_output.cpp` -> `Renderer_FrontBufferResolve`). It records
   which target is the frame and how big the front buffer is. The game's
   present (`frame_pacing/renderer_hooks.cpp`) then only flips the video
   output's front buffer index: the 360 graphics library's device, its
   command buffer and its Swap are gone, and the device the game passes
   around is a zeroed block with its default render target and depth
   surface (`hooks/video_mode.cpp`).
5. `Passes::EndFrame` picks what's shown (`Passes::shown()`): the frame's
   own target when it's single-sample and nothing needs a copy (no
   `--xbox_gamma`, no dump, no `--native_renderer_show_resolve`; the usual
   case, "frames shown from their target" in the 5-second log). Otherwise
   it copies the frame into the shown image: a single-sample target is
   blitted, a multisampled one resolved; with no front buffer resolve this
   frame the shown image is cleared to dark blue. `--xbox_gamma` is applied
   next, and then any dump is recorded.
6. `Backend::EndFrame` fits what's shown into the swapchain image (a
   linear blit on Vulkan, a draw on D3D11, with black bars where the aspect
   ratios differ; only the bars are cleared) and submits. The frame's uploads go in a command buffer submitted before the
   frame's own. Then it presents.

### Render targets

Each game surface gets its own target. The key is the surface object, its
size, its MSAA, the format it's drawn in, and whether it was made while
tiling (`Passes::State::GetTarget`). The surface's words (pitch, MSAA,
format, size) are read from the object `graphics::CreateSurface` made. The
EDRAM base is read only for the logs. A target is cleared to zero color
(depth 1.0) when it's made.

Formats (`ColorFormat`):

| Game format | Drawn as |
|---|---|
| 8_8_8_8, 8_8_8_8_GAMMA | `R8G8B8A8Unorm` |
| 2_10_10_10 (and AS_10_10_10_10) | `A2B10G10R10Unorm` |
| 2_10_10_10_FLOAT (7e3), 16_16_16_16, 16_16_16_16_FLOAT | `R16G16B16A16Float` |
| 16_16, 16_16_FLOAT | `R16G16Float` |
| 32_FLOAT, 32_32_FLOAT | `R32Float`, `R32G32Float` |
| every depth surface (24_8, 24_8_FLOAT) | `D32Float` |

Other formats aren't drawn (no target).

**Depth has no stencil.** No pipeline tests or writes stencil (neither
backend's depth state turns it on, and no shader reads it), so every depth
target is `D32Float`: Vulkan's `D32_SFLOAT`, and on D3D11 an
`R32_TYPELESS` image viewed as `D32_FLOAT` (drawn into) and `R32_FLOAT`
(sampled), which feature level 10_0 has too. That's 4 bytes a sample
instead of the 5 (AMD) to 8 (NVIDIA, D3D11) that `D32FloatS8Uint` took. The
game's stencil clears are dropped (`ClearTarget` clears only what the
format has), and a Vulkan pass has no stencil attachment. The backends
still take `D32FloatS8Uint` for an image made with it; nothing makes one.

**Lifetimes.** A target lives from its first use until the program ends,
with two exceptions:

- **The menus' tiled targets** (an RGBA16F color and depth pair with 4x MSAA,
  ~42 MiB at 1280x720, more at higher resolutions or with `--msaa=8x`) are freed
  when no tiling has begun for 5 seconds (`FreeIdleTargets`, at a frame's
  start), so a race after the menus doesn't keep them. The next tiling
  makes them again (a menu's entry). Each tiling clears them first, so
  nothing they held is lost.
- A **hand-over** swaps a target's image with its destination's (below).

Freed images go through the texture cache (`TextureCache::RetirePassImage`),
which destroys them with any views it kept for them once no frame in
flight can use them.

**The 3D view.** The scene target (`SceneTarget::SceneTarget`,
`app_start_up/scene_target.cpp`) is 1280x720. The 360 drew it at 1024x576
and upscaled it. It's the game's 7e3 float format, drawn as RGBA16F, or
the game's 8-bit format with `--hdr=false`, and it has 2x MSAA.
`SceneTarget::RecordPasses` resolves it and draws it over the frame one to
one, with no upscale. The HUD is then drawn on top of the 8-bit frame.
The nitrous's screen objects (`screen_objects::Construct`) are made at
the same 1280x720 game size (the game asks for 1024x576), so their frame
copy is the frame's resolution like every resolve (1920x1080 at 1080p).

**Clears** take the whole target. The game's clear rectangles are counted
but not used.

**Predicated tiling** (the menus' 3D pictures) is drawn whole, not tile by
tile. A target made while tiling is as large as all the tiles together
(each side at most 8192). `EndTiling` makes one resolve of all of it.

### MSAA

The game draws some surfaces with MSAA: 2x for the 3D view; 4x for the
rear-view mirror, the paint's reflection map, the minimap's outline and
the menus' tiled pictures. `--msaa` (`game` by default) keeps those counts
or replaces them for every surface the game draws with MSAA: `off`, `2x`,
`4x` or `8x`. Surfaces without MSAA stay at one sample. `TargetSamples`
caps the count at what the GPU takes for both the target's format and the
depth format (`Backend::MaxSamples`), so color and depth always match, and
logs a warning when it caps. D3D11 at feature level 10_0 has no
multisampled depth ([d3d11-backend.md](d3d11-backend.md)). The 3D view is
recognized by the game's MSAA value and pitch, never by the sample count.

### Resolves

`Passes::State::Resolve` takes the game's resolve flags (the XDK's
D3DRESOLVE layout: bits 0-1 the render target, 0x4 depth, 0x100 and 0x200
clear afterwards, bits 26-31 a signed exponent bias). The destination is
the texture's own image in the texture cache, made at the source target's
scale (`TextureCache::GetResolveDestination`, see
[textures.md](textures.md)). Two paths:

- **Hand-over** (`--native_renderer_hand_over_resolves`, on). A whole-image
  copy from a single-sample target with compatible components doesn't
  copy anything. The target's image becomes the destination texture's
  image, and the target draws on into the image the destination held
  before (or into a new one). The readers make up for what the copy would
  have done: a red/blue swap through the view's swizzle, and the exponent
  bias or a clamp through a reader scale. A depth target can be handed
  over too, into an R32F destination with no bias, if the depth format can
  be filtered. If the target is drawn into or read again before a clear
  while the destination still holds its old image, that image is copied
  back first (`RestoreContents`).
- **Resolve draw** (`Backend::DrawResolve`, `glsl/resolve.*`; the
  multisampled source as `resolve_ms`). This path takes the source
  rectangle into the destination point and averages any sample count. It
  also applies the exponent bias, swaps red and blue when the
  destination's swizzle asks for it, and clamps when a normalized
  destination is kept as floats.

Resolves into a mip level or a volume slice (`level_or_slice`) are skipped
and counted.

### The shown image, gamma and motion blur

- **The shown image** is `R16G16B16A16Float`, 1280x720 times the scale
  (`kShownWidth`, `kShownHeight`), made only when a frame needs it
  (`EnsureShownImage`: gamma, dumps, `--native_renderer_show_resolve`, a
  multisampled frame, no front buffer resolve) and freed after 5 s unused
  (`kShownIdle`).
- **Resolve flags of ours** (`native/passes.h`, bits the 360's don't use):
  `kResolveDiscardSource` (the target's next draw covers it opaquely, so
  no copy-back after its hand-over: the ground shadows' TargetFilter blur
  and the glow's resolves; "copy-backs left out" in the 5-second log) and
  `kResolveIntoFrame` (race mode 1, `scene_target/scene_target.cpp`
  `RecordPasses`: the 3D view resolved straight into the frame's target,
  `ResolveIntoTarget`, instead of into the scene texture and drawn over the
  frame with a quad; "straight into a target").
- **`--xbox_gamma`** (`off` by default): `hdtv` or `power` runs the shown
  image through the 360 video output's gamma table for that kind of display
  (`native/xbox_gamma_table.h`, 256 entries out of 1023, the same for R, G
  and B). This is a compute pass, `glsl/gamma.comp` (`Backend::ApplyGamma`).
  `off` is a PC monitor: no change. It's skipped on D3D11 at feature level
  10_x, which has no compute shaders.
- **`--motion_blur`** (on): when false, the motion blur's full-screen quad
  is left out (`post_effects/record.cpp`) and so are the velocity pass's
  scene draws (`draws/shadows/shadows.cpp`). Its velocity surfaces aren't
  bound, cleared or resolved either, so their targets (the 640x360 RG16F
  velocity target and its depth) and the velocity texture are never made.
  `--motion_blur_style=per_object` leaves them out too and has its own
  ([vulkan-enhanced.md](vulkan-enhanced.md)).
  The frame's resolve stays (the color filter shares its texture). The
  glow is always drawn.
- **Movies** (FFmpeg's frames, see [movies.md](movies.md)) are uploaded as
  three planes (Y, U, V) into per-frame images. `Backend::DrawMovie`
  (`glsl/movie.frag`, BT.709) draws them over the bound target's top-left
  1280x720 game pixels. The planes and their staging buffers are made at a
  movie's first frame and freed once no movie frame has been drawn for 2
  seconds (`ReleaseMovieResources`).

## Frame pacing

The game logic runs at 30 ticks a second (`frame_pacing::kTickPeriod`). An
accumulator of real time decides each main-loop pass
(`TimeStep_WaitForPass`, `frame_pacing/time_step.cpp`):

- **In races.** When a tick is due, the next pass is a logic pass. When the
  `--max_fps` frame slot comes first, the pass is render-only: its Update
  messages are skipped and the game's Draw runs again without moving the
  game on. An overdue tick always goes first. A backlog of more than a tick
  (a loading screen) is dropped, not caught up.
- **Everywhere else** (the game's mode, `game_state::g_state`, isn't the race's, or the race is
  still loading). Every pass is a logic pass at 30 fps.

Without `--delta_time` (off by default), a render-only pass would draw the
same game state again, so `app/main.cpp` sets `max_fps` to 30 at start-up and
races run a pass a tick. With
`--delta_time`, the race simulation steps every pass by `GetTimeDelta()`
([delta-time.md](delta-time.md)).

- `--max_fps` (code default `0`, unlimited; `itc.toml` ships `144`; set to
  30 at start-up without `--delta_time`) caps the passes and so the frames. On Windows the wait sleeps on a
  high-resolution waitable timer and spins the last millisecond (2 ms with
  the 1 ms system timer before Windows 10 1803). The compat build yields
  instead of spinning.
- `--vsync` (off): each frame waits for a refresh of its own. On Vulkan
  that's FIFO with 2 swapchain images. Without vsync, Vulkan takes MAILBOX,
  then IMMEDIATE, then FIFO, with 4 images (`--swapchain_images` overrides
  the count). D3D11 uses a sync interval of 1.
- `--log_fps` logs `fps <n> ticks/s <n> (late <n>, grid restarts <n>)` once
  a second. A race shows 30 ticks/s.

## Resolution, fullscreen and the window

- **The window** is made on the main thread by `CreateWindowOnMainThread`
  (`native/renderer.cpp`). It's resizable and high-DPI
  (`SDL_WINDOW_HIGH_PIXEL_DENSITY`, so the size is in real pixels under
  desktop scaling), and titled `itc <version>` (`native/app_window.cpp`).
  It's the app's only window: its key presses go to the hotkeys and the
  keyboard controls ([input.md](input.md)). `--video_driver` picks SDL's
  video driver (for example `wayland` or `x11`).
- **`--width`, `--height`** (`0`): the window's size in pixels. Set one and
  the other follows at 16:9. With neither, the window is 1280x720.
- **`--fullscreen`** (code default `true`; `itc.toml` ships `false`):
  borderless at the desktop's mode. With `--width`/`--height` the game
  draws at that size and the frame is scaled to the screen.
- **`--exclusive_fullscreen`** (`false`): fullscreen switches the display
  mode instead, to `--width`/`--height` (or the screen's own size) at its
  highest refresh rate, or the closest mode SDL finds. On Wayland the compositor scales instead. On Windows the
  backend also takes the API's exclusive fullscreen while the window is
  fullscreen and focused. D3D11 sets the display mode itself
  (`gpu::Backend::TakeDisplayMode`; SDL keeps the window borderless at the
  desktop's mode, since SDL and DXGI both changing it collided on a return
  from the taskbar on Vista): the buffers at the mode's size,
  `SetFullscreenState(TRUE)`, then `ResizeTarget` to the mode (so DXGI
  keeps its refresh rate), the buffers following the mode while exclusive;
  DXGI puts the desktop's mode back on focus loss; a refusal is logged and
  tried again half a second later. D3D9 makes its device exclusive at start
  ([d3d9-backend.md](d3d9-backend.md)). Vulkan keeps SDL's mode change, with
  `VK_EXT_full_screen_exclusive` in application-controlled mode on top (with
  `VK_KHR_get_surface_capabilities2`; without them, the mode change alone,
  logged). Each backend's `UpdateExclusive`, before a present, compares
  SDL's window flags with its state: entered again after an Alt+Tab took it
  away (DXGI's `GetFullscreenState`, Vulkan's exclusive-lost result from
  acquire or present), left while it's minimized. D3D11's presents drop `DXGI_PRESENT_ALLOW_TEARING` while
  exclusive (DXGI refuses it there; an exclusive swap chain tears without
  it). The log says when it's wanted, entered, refused, left and lost. The
  Vulkan part is compiled only on Windows. Checked under Wine (D3D11 on
  DXVK, both swap chains; Wine's Vulkan has no such extension).
- **`--capture_mouse`** (`false`): SDL's relative mouse mode (the cursor is
  hidden and kept inside the window).
- **The resolution scale** (`ResolutionScale`) is set once at start:
  min(width / 1280, height / 720), or with `--fill_screen` a part across and
  one down ("Filling the screen", below). The size used is the window's pixels
  (the swapchain's size), or `--width`/`--height` in borderless fullscreen
  with a size given. The scale is capped so that 1280 times it fits the
  device's largest image (`MaxImageSize`: 8192 at D3D11 feature level
  10_x). Every target and resolve destination is its game size times the
  scale, except the shadow and reflection targets when
  `--shadow_resolution` or `--reflection_resolution` sets their own scale
  (read at start; any positive number, capped per target by
  `MaxImageSize`, logged when it caps). The camera code marks their surfaces
  (`native/surface_classes.h`: `cameras/cameras.cpp` `SetUpSurfaces` for
  passes 3, 4, the cube faces and 10-18, 20; the ground shadows'
  TargetFilter surface in `post_effects/post_effects.cpp`, which must match
  the shadow it blurs), and `GetTarget` picks the class's scale; the
  minimap (19), the main view and the post chain keep the frame's. A target
  keeps its own scale everywhere after: viewports, the depth bias slope,
  resolve destinations (made at the source's scale) and the readers'
  scale. Viewports, resolve rectangles and the depth bias slope are scaled
  and rounded to whole pixels.
- **Filling the screen** (`--fill_screen`, on; read at start; not in VR).
  The game's coordinates stay 1280x720, and the scale has two parts
  (`native::Scale`, `native/scale.h`): width / 1280 across and height / 720
  down, for shapes from 5:4 to 43:18. Within 0.3% of 16:9 the two are the same.
  - Targets of the frame's shape (16:9 in the game's pixels: the frame, the
    3D view, the post effects' smaller copies) are drawn at both parts
    (`frame_scale`); shadow maps, reflections, the mirror and the minimap at
    the smaller one (`scale`), so they keep their shape. Resolve
    destinations are keyed by both.
  - The main camera's projection makes up for the shape (`FitToFrame` in
    `cameras/cameras.cpp`, by `display::g_frame_stretch`): a wider frame sees
    more at the sides, a narrower one more above and below. Culling follows,
    as it tests against the same matrix; the scenery's areas are picked by
    distance alone.
  - Pictures in the screen's pixels (UI quads, text, screen rectangles:
    `draws::Draw::centered`) are drawn through a 16:9 viewport of their own
    in the middle (`PlacedViewport`, `native/scene_draws.cpp`), and so are
    movies. Fades, plain quads over the whole screen and post effects cover
    all of it.
  - The race's HUD goes to the window's edges (`--hud_position=edges`, the
    default; `center` keeps it in the middle): `Draw::side_x` and `side_y`.
    Which edge is by the part's node in its UI movie, in the tables of
    `race_hud_object/sides.cpp` (the dashboard, the racers' bars, the timer,
    the splits, movie 19 and the replay's HUD); a group's nodes have the
    group's side unless they have their own. The movies' draw walk
    (`ui_movies/draw.cpp`) puts them in a `draws::ui::SideScope`, which only
    counts inside an `EdgeScope` (`race_hud_machine/handlers.cpp`). The
    mirror and the road signs stay at the top in the middle; warnings, the
    countdown and what no table names stay in the middle.
    `--log_hud_layout` logs every piece's place and side.
- **Black bars**: the shown image keeps its shape inside any swapchain size
  (`FitOffsets` in `gpu/vulkan/backend.cpp`, with its counterpart in the
  D3D11 backend). A resize remakes the swapchain before the next present.
  On Wayland the resize comes from SDL's pixel-size event.

## The backends

`gpu::Backend` (`gpu/backend.h`) is what the renderer's logic asks of the
graphics API: images, buffers, views, samplers, shaders, pipelines (made on
first use and kept), texture sets, uniform blocks kept on the GPU,
passes, dynamic state, draws, copies, clears, blits, resolves, uploads,
the present, and the renderer's own passes (resolve, movie, gamma, draw
IDs). `src/native/` holds only this interface and `gpu::` types.

- **Vulkan** (`gpu/vulkan/`): needs Vulkan 1.3 with dynamic rendering.
  It's loaded at run time through SDL. The swapchain prefers
  `B8G8R8A8_UNORM` or `R8G8B8A8_UNORM`. Uniform blocks are slots in one
  host-visible arena bound as dynamic uniform buffers
  (`gpu::BlockArena`): a block that changes gets one slot per frame in
  flight plus one, and an update writes the next slot. The pipeline cache
  is kept in `cache/`. `--native_renderer_validation` turns on the
  validation layer if it's installed.
- **Direct3D 11** (`gpu/d3d11/`, `--renderer=d3d11`, Windows only, no
  fallback from Vulkan): feature levels 11_1 down to 10_0, the Windows 7
  paths and the submit thread. See [d3d11-backend.md](d3d11-backend.md);
  its flags (`--d3d11_*`, `--log_present_timing`, `--log_d3d11_stalls`)
  are listed there. `--renderer=d3d11` anywhere but Windows logs a warning
  and uses Vulkan.

## Flags and settings

Player settings (also in `itc.toml`, see [settings.md](settings.md)), with
the code's defaults:

| Flag | Default | What |
|---|---|---|
| `--renderer` | `vulkan` | `vulkan`, `vulkan-enhanced` ([vulkan-enhanced.md](vulkan-enhanced.md)), `vulkan-vr` (begun, [vulkan-vr.md](vulkan-vr.md)), `vulkan-rt` (being built, [ray-tracing.md](ray-tracing.md)), `d3d11` or `d3d9` (Windows) |
| `--width`, `--height` | `0` | Window size in pixels (0: 1280x720, or 16:9 from the other) |
| `--fullscreen` | `true` (`itc.toml`: `false`) | Borderless fullscreen |
| `--exclusive_fullscreen` | `false` | Fullscreen changes the display mode |
| `--fill_screen` | `true` | The frame in the window's shape, 5:4 to 21:9 |
| `--hud_position` | `edges` | The race HUD's place then: `edges` or `center` |
| `--capture_mouse` | `false` | Hide and keep the cursor in the window |
| `--vsync` | `false` | A refresh per frame |
| `--max_fps` | `0` (`itc.toml`: `144`) | Frame cap; 0 unlimited; 30 without `--delta_time` |
| `--delta_time` | `false` | The race simulation stepped every frame |
| `--msaa` | `game` | `game`, `off`, `2x`, `4x`, `8x` |
| `--reflection_rate` | `full` | `full`, or `reduced`: with `--delta_time`, passes 4-9 only on logic passes ([draws.md](draws.md)) |
| `--shadow_resolution`, `--reflection_resolution` | `default` | `default` (the frame's scale) or a scale of the game's sizes (`1x`, `2x`, `1.5`, ...): the shadow passes' targets (10-18, 20, the ground shadows' blur), the mirror's and reflections' (3, 4, cube faces) |
| `--hdr` | `true` | The 3D view in float (false: 8-bit) |
| `--motion_blur` | `true` | The motion blur's quad and its velocity pass's draws |
| `--xbox_gamma` | `off` | `off`, `hdtv`, `power` |
| `--texture_filtering`, `--filter_ui_sprites`, `--ui_sprite_filter` | `16x`, `true`, `bilinear` | See [textures.md](textures.md) and [draws.md](draws.md) |

Other renderer flags:

| Flag | Default | What |
|---|---|---|
| `--native_renderer_disk_cache` | `true` | Shaders and pipelines kept in `cache/` next to the executable |
| `--native_renderer_hand_over_resolves` | `true` | Hand-over instead of a copy (above) |
| `--swapchain_images` | `0` | Vulkan swapchain images (0: 2 with vsync, else 4) |
| `--video_driver` | empty | SDL video driver |

## Debugging and logging

All of these are off or empty by default.

**Frame dumps** (`--native_renderer_dump=<dir>`). Each dump goes into
`<dir>/<n>/` as PFM files (little-endian float RGB, rows bottom to top):

- `shown.pfm`: the shown image.
- `resolve_<i>_<address>_format<f>.pfm`: each of the frame's resolve
  destinations.
- `hide_memory.pfm`, then `hide_resolved.pfm`: the next frames, with every
  texture loaded from memory replaced by a placeholder, and then every
  resolve destination.

A dump starts automatically 600 frames into a race (a frame with at least
20 resolves counts as a race frame), and again whenever a file named `now`
appears in `<dir>`. The game waits while a dump is written.

- `--native_renderer_dump_at_tick=<t>`: dump at that race tick instead
  (counted as `--state_digest` counts), so builds and backends dump the
  same moment.
- `--native_renderer_dump_every=<s>`: only `shown.pfm`, every that many
  seconds of a race.
- `--tick_replay_dump_frames=<n>`: instead of the timed dump, the shown
  image of `n` frames in a row, written to `<dir>/<n>/sequence/frame_<i>_tick_<t>.pfm`.
- `itc_recomp/tools/pfm_to_png.py <dir>` turns them into PNGs.
  `itc_recomp/tools/compare_pfm.py a.pfm b.pfm` gives the mean difference
  and the share of pixels that differ.
- Attract races put a random sepia or gray filter on the screen. Run them
  with `--replay_filters=false` so frames compare
  (`itc_recomp/tools/attract_race.sh` passes it).

**Showing other images.** `--native_renderer_show_resolve=<n>` shows the
frame's nth resolve destination instead of the frame. Every 1,200 frames
the log lists the frame's resolves by index ("this frame's resolves").

**Logs** (most need `--log_level=info`, the code's default; `itc.toml`
ships `off`):

- Every 5 s, always: frames presented a second and skipped (no swapchain
  image), targets, clears, resolves (handed over, copied back, skipped),
  tilings, and the texture cache's counts.
- Always: a "long frame" line for any present 40 ms or more after the last,
  with the textures, shaders and pipelines made in that frame. Each target,
  resolve pair, tiling and hand-over that makes a new image is logged once.
- `--log_memory_use`: every 5 s, the renderer's GPU memory count (the
  "GPU memory:" line, below), the driver's own count, plus the resident
  memory by block and the process's resident set ([memory.md](memory.md)).
- `--log_gpu_memory`: every 5 s, the same "GPU memory:" and driver lines
  without the resident memory.
- `--log_gpu_frame_time`: the GPU's time a frame (timestamp queries), mean
  and worst, once a second.
- `--log_frame_times`: every 2 s, where frame time goes (logic and
  render-only work, the wait for the render thread, the frame cap, the
  render thread's draw and CPU time, the present).
- `--log_render_phases`: CPU cycles a frame in each phase of the render
  and main threads (`debug/render_phases.h`).
- `--log_frame_costs`: once a second, each frame's kind and its time on
  the render thread, the submit thread and the GPU.
- `--log_slow_frames`: in races, frames much slower than their neighbors,
  with what the threads did.
- `--log_thread_cpu`: each busy thread's CPU use every 2 s.
- `--log_bind_repeats` (Vulkan): draws that repeat the previous draw's
  bindings, and the driver's time in each kind of call.
- `--rt_lamps=false`, `--rt_lamp_brightness=<percent>` (`vulkan-rt`): the street lamps'
  light on the cars off, or brighter or dimmer; `--rt_lamp_shadows=false`: the game's
  ground shadows in place of the lamps'; `--rt_neon=false`, `--rt_neon_brightness=<percent>`:
  the neons as the game projects them, or brighter or dimmer; `--rt_car_lights=false`,
  `--rt_headlight_brightness=<percent>`, `--rt_brake_light_brightness=<percent>`: the game's
  headlights in place of every car's own lights, or those brighter or dimmer ([ray-tracing.md](ray-tracing.md)).
- `--rt_course_lamps=false`, `--rt_baked_light=<percent>` (`vulkan-rt`): the course with its
  baked light instead of the traced street lamps', or with some of it kept (0);
  `--rt_bloom=true`: the game's bloom back; `--rt_signs=false`,
  `--rt_sign_brightness=<percent>`: the signs' light off, or brighter or dimmer;
  `--rt_ambient=<percent>`: the light from the sky and the city;
  `--rt_tunnel_brightness=<percent>`: the tunnels' lamps;
  `--rt_road_reflections=<percent>`: the road's reflections.
- `--rt_car_reflections=original`, `--rt_distance=<m>` (`vulkan-rt`): the cars' traced
  reflections off, or how far their rays go.
- `--rt_debug=full|split|mix|color|color-split|color-mix` (`vulkan-rt`): what each
  pixel's camera ray hits, over the frame, a color a part or shaded ([ray-tracing.md](ray-tracing.md)).
- `--log_rt_scene` (`vulkan-rt`): every 5 s, what rays would see and what the
  cars reflect ([ray-tracing.md](ray-tracing.md)).
- `--log_samplers`: each distinct sampler our draws use, once.
- `--log_uploads`: what the game thread sends the GPU through `draws::`.

**Other aids:**

- `--native_renderer_serialize`: waits for the GPU to be idle as each
  frame begins, so no two frames are in flight.
- `--native_renderer_base_level_only`: samples only each texture's first
  mip level.
- `--native_renderer_validation`: the Vulkan validation layer (or the D3D11
  debug layer).
- The draws' own aids (`--scene_test_draw`, `--scene_*_draws_black`,
  `--scene_course_draws_only`, `--scene_post_draws_skip`,
  `--scene_check_mesh_updates`) are in [draws.md](draws.md).
- Don't use `--native_renderer_verify_textures`: it breaks rendering.
- How to measure speed (uncapped runs, `profile_render_thread.sh`) is in
  [performance.md](performance.md) and [testing.md](testing.md).

## GPU memory

### The `less-vram` work (2026-12-19)

Measured in attract races (`attract_race.sh 40`, defaults) from amdgpu's
per-process count (`/proc/<pid>/fdinfo`, `drm-memory-*`), sampled 12, 22
and 32 s after launch; the baseline is `main` before the branch:

| Resolution, `texture_quality` | VRAM before | VRAM now | GTT before | GTT now |
|---|---|---|---|---|
| 1280x720, `high` (the default) | 461-467 MiB | 363-370 MiB | 82 MiB | 50 MiB |
| 1280x720, `medium` | | 271-276 MiB | | 34 MiB |
| 1280x720, `low` | | 254-258 MiB | | 26 MiB |
| 1920x1080, `high` | 618-625 MiB | 507-513 MiB | 82 MiB | 50 MiB |
| 1920x1080, `medium` | | 415-420 MiB | | 34 MiB |
| 1920x1080, `low` | | 397-402 MiB | | 26 MiB |

At every setting the state digest matches the baseline's, and at `high`
the frames are identical (`medium` and `low` are softer, as meant). What
changed, by commit:

- Depth targets are `D32Float` without stencil (nothing tests or writes
  stencil), scene meshes take 16-bit indices where they fit, the velocity
  surfaces aren't made with `--motion_blur=false`, the menus' tiled
  targets are freed after 5 s without a tiling and the movies' planes after
  2 s without a movie, and D3D11's fan index buffer is made only when a
  fan is drawn. `images` went from ~155 to ~65 MB at 720p.
- The renderer's "GPU memory:" line counts what it left out (meshes, the
  block arena, the swapchain) and the driver's own count is logged beside
  it ("driver memory:").
- The layer arrays are sized to their used layers plus a quarter (not to
  powers of two), trimmed when their top layers stay free, and freed when
  their class empties (its course left). The sweep that does it also runs
  mid-race, kept by the user's call until it causes issues
  ([textures.md](textures.md), "Sizes and sweeps").
- `texture_quality` (`high`, `medium`, `low`; [textures.md](textures.md),
  "Texture quality") drops the top mip levels of the course's and cars'
  textures at load.
- The course's merged textures are stored once, in their layer
  ([textures.md](textures.md), "Stored once"): textures 136 -> 104 MB.
- Textures bigger than a frame's staging are loaded over several frames.
  The staging was cut to 16 MB a frame in flight (8 at `medium`, 4 at
  `low`), then put back to 32 MB at every quality: at 4 MB the garage's car
  was drawn white while its textures waited (host-visible memory, not
  VRAM; the GTT figures above were measured with the cut, so GTT is now
  higher by the difference, up to 28 MB at `low`).

The renderer's own `GPU` total at 720p `high` is now ~354 MB (textures 104,
mesh vertices 89, images 65, layer arrays 41, resolved 29, swapchain 14,
mesh indices 10), against the driver's ~364-370 MiB device-local; before
the branch its count (~388 MB) counted the staging as GPU memory and left
out the meshes, the block arena and the swapchain.

### The memory lines in the log

**The "GPU memory:" line** (with `--log_memory_use` or `--log_gpu_memory`)
counts what the renderer made, by kind, each with its MB and its number of
allocations in parentheses, in two totals:

- `GPU`: the GPU's own memory (device-local on Vulkan,
  `D3D11_USAGE_DEFAULT` on D3D11): `textures` (loaded from game memory),
  `resolved` (resolve destinations), `images` (targets, dummies, the shown
  frame), `layer arrays` (the course's texture arrays), `mesh vertices` and
  `mesh indices` (the scene meshes' buffers, `native/scene_draws.cpp`),
  `frame meshes` (a packet's short-lived meshes), `swapchain` (counted at 4
  bytes a pixel) and `other` (the gamma table, the movies' staging).
- `host-visible (GTT or system memory)`: memory the CPU writes, not VRAM:
  `texture staging` (GTT on Vulkan, plain system memory on D3D11) and
  `block arena` (Vulkan's uniform blocks, `gpu/block_arena.h`), with its
  bytes in use by blocks now and the most ever handed out (the arena is a
  fixed 16 MiB; the high-water mark says how much of it is needed).

Then the counts of views, samplers, descriptor pools and pipelines. Vulkan's
sizes are its allocation sizes; D3D11's are computed from the format, every
mip level, layer and sample (a single-level target counts once), without
the driver's padding.

**The driver's line** ("driver memory:", logged once at start and after
each "GPU memory:" line) is the driver's own count of this process's
memory and its budget: Vulkan's `VK_EXT_memory_budget` (enabled where the
device has it), the heaps summed as device-local and system; on Windows 10
and later DXGI's `QueryVideoMemoryInfo`, local and non-local. Without them
(Windows 7, a driver without the extension) the line isn't logged. The
difference between it and the renderer's `GPU` total is what the renderer
doesn't count: driver objects, descriptor pools, pipelines, padding.

## What's left and known limits

- The resolution scale doesn't follow a resized window or a fullscreen
  toggle while the game runs. The window changes, and the frame is scaled
  into it.
- Resolves into a mip level or volume slice aren't done (skipped,
  counted). Clear rectangles clear the whole target.
- Menus run at 30 fps. Without `--delta_time`, so do races (`max_fps` is
  set to 30 at start-up).
- Leftovers in the code from the 360 command replay: the names `Replay`,
  `kRenderReplay` and `tick_replay_dump_frames` remain. `native/buffers.*`
  still tracks physical-memory writes for the texture cache.
- Known visual issues: [known-issues.md](known-issues.md).

History: how the renderer grew (the emulated GPU, the command replay, the
vertex arena, the translated shaders, the earlier resolution work) is in
`docs/archived_docs/native-renderer.md`, `pc-renderer.md`,
`shader-rework.md`, `shader-rework-step5-frame.md`, `unlocked-res.md` and
`gpu-functions.md`.
