# Unlocked resolution

Drawing at resolutions other than the game's own 1280x720, on the branch
`unlocked-resolution` (2026-10-16). This is a first pass: it works and the
user is happy with it, but it keeps the game's own way of building the
frame, including its upscale draw (see "Later: a more native approach").
The details of how it was built and checked are in "Resolution" at the
end of `native-renderer.md`; this file is the summary and what's next.

## What it does

- `--width`/`--height`: the window's size in real pixels (one alone keeps
  16:9; neither gives 1280x720). The window is high-DPI
  (`SDL_WINDOW_HIGH_PIXEL_DENSITY`), so desktop scaling doesn't shrink it.
- `--fullscreen` (ours, `native/renderer.cpp`, default true; `itc.toml` and the test
  command in `CLAUDE.md` set it to false): borderless at the
  desktop's resolution. With `--width`/`--height` the game draws at that
  resolution and the frame is scaled to the screen.
- `--exclusive_fullscreen` (on `exclusive-fullscreen`, 2026-12-12; off by
  default, in `itc.toml` and both launchers): fullscreen switches the
  display mode instead, to `--width`/`--height`'s resolution (the screen's
  own without them) at its highest refresh rate, or the closest mode SDL
  finds (`ExclusiveMode` in `renderer.cpp`, `SDL_SetWindowFullscreenMode`).
  The mode is set on the window once, so the `toggle_fullscreen` hotkey
  uses it too. The game draws at the mode's size. The same for Vulkan and
  D3D11 (the swapchain is made again as for any resize; D3D11 stays a flip
  swapchain, not DXGI's own exclusive state). On Wayland the compositor
  scales instead of changing the mode.
- `--capture_mouse` (on `exclusive-fullscreen`, 2026-12-12; off by
  default, in `itc.toml` and both launchers): SDL's relative mouse mode on
  the window, so the cursor is hidden and kept inside it while it has
  focus. The game doesn't use the mouse.
- Screens and windows that aren't 16:9 get black bars (`FitOffsets` in
  `gpu/vulkan/backend.cpp`, its counterpart in `gpu/d3d11/backend.cpp`). The swapchain is made again when the window's size
  changes.
- The drawing scale is the largest that fits the window's pixels at start
  (`ResolutionScale` in `renderer.cpp`); it doesn't follow later resizes.

## How

Everything is in our renderer. When this was written the game's shaders
were translated unscaled, relying on no shader reading the pixel position
or fetching in texels, or writing memory (checked then by the translator's
"analyzed ... shader" log lines: none in boot, menus, attract races or the
cockpit view). Since the shader rework (2026-12-18) every shader is our own
GLSL (`src/native/glsl/scene/`); the translator and the SDK are gone.

- Each target is drawn at its guest size times a scale
  (`Target::scale`); viewports, scissors, resolve rectangles and the depth
  bias slope are scaled by it.
- The 3D view is the frame's size (since 2026-12-18, on `merged-objects`:
  the game's scene target is made at 1280x720 instead of the 360's
  1024x576, its post effects with it, and its last draw copies it one to
  one, texture coordinates 1.0 instead of 0.8; "Later: a more native
  approach" below). Before, it was 1024x576 and upscaled, and drawn 1.25
  times the frame's scale at other sizes so the upscale became a copy.
- Resolve destinations are made at the scale of the target resolved into
  them, one image per scale (the upscale's source `1ECB9000` is also where
  the menus resolve their frame, at the frame's scale); draws sample the
  one written last.

## Checked

- Attract races at 1920x1080 (dumped frames right, including the cockpit
  view with the rear-view mirror) and at the default size (unchanged, the
  144 cap held).
- The user: fullscreen at 3x on a 4K screen at 145% desktop scaling (a
  race, 150 fps at the cap, before the 3D view was drawn at full size),
  and a 1400x1050 window (black bars above and below, resizing and
  maximizing).
- The user: fullscreen at 4K with the 3D view at full size (2026-10-16,
  `itc_795.log`): 3D view and frame 3840x2160, ~3 minutes of racing at
  150-151 fps at the 144 cap (two seconds at 138-139), the render thread at
  ~48-57% of a core (waiting on the cap); "looks sick".

## The first column and row (2026-12-19)

Above 1280x720 the frame's first column and top row were black (seen at
2560x1440, partly at 1920x1080), and the motion blur's zoom, reading past
the edge with clamped addressing, pulled that black inward as dark bands on
the 3D view (inset copies of the frame's edge, ~64 and ~90 px in at
2560x1440). Cause: `Passes::DrawSceneList` put the game's half pixel
(HalfPixelOffset off) into the Vulkan viewport, scaled with the target, and
Vulkan clips to the viewport, so at scale 2 its edge started at pixel 1.0
and nothing drew column or row 0 (found in frame dumps: the main view's
resolves had them at exactly 0). Fix: with the viewport transform on, the
viewport leaves the half pixel out (the 3D views move by half a game pixel)
and the UI's screen block leaves out its matching half pixel
(`draws/ui/ui.cpp`), so the UI lands where it did; the post passes (viewport
transform off) are unchanged. Checked: a 2560x1440 attract race's dump (column
and row 0 as their neighbors, the HUD in place) and the user's drive at
2560x1440 with delta time.

## Texture filtering (`texture_filtering`, 2026-12-19)

What each system samples with, measured by `--log_samplers` (each distinct
sampler logged once at `SceneDraws::MakeTextureSet`, with the game's
anisotropy table and Vulkan's limit) in an attract race: the course's main
textures trilinear with 2x anisotropy (`MaxAnisotropy` 3, the game's table
`0 0 2 2 3 3 3 4`, so 2x), full mip chains, no LOD bias; the cars' textures
trilinear, no anisotropy; some car draws point-sampled with no mips (the
filters the frame's heads leave at their keys, `draws/cars/cars.cpp`; not
looked at yet); sprites trilinear; post and UI linear or point on one-level
textures. Nothing was broken: at 720p and above 2x blurs the road at a
slant. `texture_filtering` in `itc.toml` (`--texture_filtering`): `game`,
`bilinear`, `trilinear`, `2x`, `4x`, `8x` or `16x` (the default), applied in
`TextureCache`'s `DescFromState` to course and car textures with mips the
game samples linearly with linear mips (`render::SamplerState::world`, set
by `SamplerFrom`); the rest stays as the game sets it. Both backends take
`SamplerDesc::max_anisotropy` (Vulkan clamps to the device's limit, D3D11 to
16). Frame dumps of an attract race: 16x sharper on the far road's lane
markings (15-27% more local contrast than `game`).

## Anti-aliasing (`msaa`, 2026-12-06)

The game picks MSAA per surface: 2x for the 3D view (pitch 1040), 4x for
the rear-view mirror, the paint's reflection map, the minimap's outline
and the menus' tiled 3D pictures; the rest has none
(`conventional-renderer.md`'s table of passes). `msaa` in `itc.toml`
(`--msaa`): `game` (the default, those counts), `off`, `2x`, `4x` or `8x`
for every surface the game draws with MSAA; surfaces without stay at one
sample. `native/passes.cpp`'s `TargetSamples` gives a target the count,
capped at what the GPU takes for both the target's format and depth
(`gpu::Backend::MaxSamples`: Vulkan's image format properties, D3D11's
`CheckMultisampleQualityLevels`; a warning in the log when it caps), so a
target's color and depth always match. The resolves average any count
(`resolve.frag`), and the main view is told apart by the game's MSAA value,
not the count. Checked in attract races with each value on Linux (Vulkan)
and `off` and `8x` under Wine (D3D11): the targets' logged counts, no
errors, and the shown frame (`off` stair-stepped on the lane markings,
`8x` smoother than the game's 2x). The menus' tiled targets weren't seen
with another value yet.

## The HUD's and menus' filtering (2026-12-12, `renderer-cleanup`)

Many of the 2D elements are sampled with point filtering by the game's own
sampler states (frame dumps' `draws.txt` gave each texture's filters then;
it went with the replay in the shader rework's step 5):
on the title screen 30 draws of a 256x128 texture, 14 of a 48x48 and others;
in a race the HUD's 176x80, 48x56, 464x96 and more, all through the 2D
shaders (`glsl/boot/sprite.frag`), while their other sprites and the font are
bilinear. Made for 1:1 pixels at 720p, they turn blocky when scaled up.
Everything else point-sampled (the shadow depth maps, the post effects'
reads) stays as the game has it.

- `--filter_ui_sprites` (on; `filter_ui_sprites` in `itc.toml`, "Filter all
  HUD and menu elements" in the launcher's Video tab): the 2D shaders'
  point-sampled textures got a linear sampler (`passes.cpp`,
  `IsSpritePixelShader`). **No effect since the shader rework's step 5**
  (2026-12-18): it filtered the replay's 2D draws, and the flag is kept only
  so `itc.toml` and the launcher stay valid (`draws/post/post.cpp`).
- `--ui_sprite_filter` (`bilinear`, the default and the game's;
  `sharp_bilinear`; `bicubic`; "HUD and menu filter"): how every filtered 2D
  element is drawn: since the shader rework, the post effects' rectangle
  program variant (`kRect`, `kRectSharp`, `kRectBicubic`; `RectKind()` in
  `draws/post/post.cpp`).
  Sharp bilinear keeps each texel flat and blends only its edges over one
  screen pixel (close to unfiltered, the user found); bicubic is Catmull-Rom
  from nine bilinear fetches, colors kept non-negative and alpha capped at 1.
  Checked at 2560x1440 on Vulkan and under Wine on D3D11 (DXVK) by the user.

## Still open

- The bloom and motion blur at high scales, judged while driving (nothing
  wrong seen yet).
- The Steam Deck (fullscreen on its 1280x800 screen: 1x with bars).
- The drawing scale following a resized window, or fullscreen toggled
  while running (the `toggle_fullscreen` hotkey, `hotkeys.md`, since
  2026-12-10: the window switches, the scale stays the start's).
- The README and release notes for players.

## Later: a more native approach

Done in part (2026-12-18, `merged-objects`): no upscale. The scene target
(`SceneTarget::SceneTarget`, `app_start_up/scene_target.cpp`) is 1280x720,
the single view's post effects (`PostEffects::Create`'s table entries 0 to
3) too, and `SceneTarget::RecordPasses` resolves the whole view and draws
it over the frame one to one; the renderer's 1.25 scale for the main view
is gone. What's left is that copy: the 3D view's samples averaged and its
float color put into the 8-bit frame before the HUD. `--hdr=false`
(`hdr` in `itc.toml`) makes the view in the game's 8-bit format instead
(the glow loses the parts above white; an attract race looked the same).
The rest of this section is from before.

The game builds its frame in two images: the 3D view (HDR, 2x MSAA, where
the post-processing runs) and the 1280x720 frame (8-bit, where the HUD is
drawn). Its "upscale" draw (the first draw of the last pass, after the
last resolve; see "The end of a frame" in `gpu-functions.md`) samples the
3D view's resolved copy across the frame, and the HUD goes on top. At
custom sizes this pass makes it a one-to-one copy, but the frame is still
built the game's way: a resolve of the 3D view into `1ECB9000`, then a
full-screen draw.

To investigate: skipping the game's upscale step altogether and
composing the frame natively, e.g. drawing the 3D view straight into the
frame's image, or resolving it into the frame at the right place, and
drawing the HUD over it. First find out:

- What the upscale draw's pixel shader does besides sampling (tone
  mapping or gamma going from HDR to 8-bit?). Since the shader rework it is
  one of our own post programs (`draws/post/`, `native/glsl/scene/`); read
  it there. If it changes colors,
  whatever replaces it must do the same.
- Whether anything else reads `1ECB9000` or the frame between the upscale
  and the HUD, in races and in menus (which resolve their own frame into
  the same address).
- What it would gain: at 4K the copy is one full-screen draw, likely well
  under a millisecond, so the case for it is a simpler frame and the
  resolve and its second image per scale gone, not speed. Measure before
  and after.
