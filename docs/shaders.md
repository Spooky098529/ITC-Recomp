# Shaders

Every shader the game is drawn with is our own hand-written GLSL. It is
compiled offline to SPIR-V for Vulkan and, through SPIRV-Cross, to HLSL for
Direct3D 11. The results are checked in as C++ headers,
`itc_recomp/src/native/generated_*.h`. **Those headers are the working
shaders.** The build doesn't compile shaders and needs no shader compiler.
The game's own shader objects (Xenos microcode) are still loaded, but they
never run. Their microcode hashes only pick which of our programs a draw
uses. The game's original shaders, translated to GLSL, are kept in
`itc_recomp/src/native/glsl/game/` as a reference for the original shading.
They aren't built.

**Don't run the shader generators** (`compile_scene.py`, `compile.sh`,
`compile_game.py`) unless the user asks. Some generated headers are
hand-edited, and running a generator would undo those edits (see "Hand-edited
headers"). To fix a shader, edit its generated header (see "Fixing a shader").

## Where it lives

All paths are under `itc_recomp/src/native/`.

| Path | What |
|---|---|
| `glsl/scene/` | The game's draws, one family per system (below). Compiled by `glsl/scene/compile_scene.py`. |
| `glsl/scene/systems/*.py` | One module per system. Each lists its programs and the defines each source gets. |
| `glsl/*.vert`, `*.frag`, `*.comp` | The renderer's own passes (resolve, gamma, movies, D3D11 helpers). Compiled by `glsl/compile.sh`. |
| `generated_scene_<system>.h` | A system's SPIR-V and its `kPrograms` table, in `namespace native::scene_<system>`. |
| `generated_scene_<system>_hlsl.h` | The same system's HLSL (`kHlsl`, only compiled on `_WIN32`). |
| `generated_<name>.h`, `generated_<name>_hlsl.h` | `compile.sh`'s output: `k_<name>` (SPIR-V words) and `k_hlsl_<name>`. |
| `scene_programs.h`, `.cpp` | The course's programs (`Describe`, `Name`). `FillShaders` turns a generated program into `gpu::ShaderDesc`s. |
| `scene/<system>.cpp` | Each other system's `Describe(variant, FamilyProgram&)` over its generated header. |
| `shaders.h`, `.cpp` | `MicrocodeHash`, the XXH3-64 of a game shader object's microcode. |
| `glsl/game/` | The translated original shaders (unbuilt, see "The unbuilt GLSL"). |
| `glsl/materials/`, `post/`, `boot/`, `vertex/` | The earlier hand-written versions of the game's shaders (unbuilt). |

These offline tools are under `itc_recomp/tools/`:

- `build_spirv_cross.sh` builds SPIRV-Cross's CLI (tag
  `vulkan-sdk-1.4.363.0`) into `itc_recomp/out/tools/spirv-cross/`. Run it
  from the repo root.
- `hlsl_check/` (`build.sh`, then `hlsl_check.exe`) compiles HLSL with
  `D3DCompile` under Wine, for the generators' `--check-hlsl`.
- `shader_port/` is the microcode-to-GLSL tool that made `glsl/game/`. It
  comes from SBX-Recomp, used with its author's OK. It still writes headers
  that were deleted, so it doesn't feed the build (see
  `tools/shader_port/README.md`).

## What the build uses

Every generated header is included somewhere. Nothing else in `glsl/` is
read by the build (`CMakeLists.txt` and `cmake/` don't mention it).

| Header(s) | Source | Included by | Used for |
|---|---|---|---|
| `generated_scene_course*.h` | `scene/course_*.vert/.frag` | `scene_programs.cpp` | The course: 36 programs, 45 shaders |
| `generated_scene_cars*.h` | `scene/cars/part.vert`, `lit.frag`, `unlit.frag` | `scene/cars.cpp` | Car parts, wheels, interior, lamps: 68 programs, 33 shaders |
| `generated_scene_shadows*.h` | `scene/shadows/depth.*`, `velocity.*` | `scene/shadows.cpp` | Shadow and projection depth passes, the motion blur's velocity pass: 2 programs |
| `generated_scene_sprites*.h` | `scene/sprites/sprite.*` | `scene/sprites.cpp` | World-space sprites, race overlays, minimap markers, power graph lines: 2 programs |
| `generated_scene_ui*.h` | `scene/ui/ui.*` | `scene/ui.cpp` | HUD, UI movies, font: 8 programs |
| `generated_camera_relative.h` | `scene/course_*.vert`, `scene/sprites/billboard.vert`, `enhanced/course_lamps.vert`, `enhanced/lamp_glow.vert`, with `-DCAMERA_RELATIVE` | `scene_programs.cpp`, `scene/sprites.cpp`, `lamp_light.cpp`, `lamp_beams.cpp` | The vertices measured from the main camera, for renderers that support precise vertices (docs/camera-relative.md). By hand; a change to one of these sources goes here too |
| `generated_scene_post*.h` | `scene/post/*` | `scene/post.cpp` | Post effects and screen rectangles: 12 programs |
| `generated_scene_test_{vert,frag}*.h` | `scene/test.*` | `scene_draws.cpp` | `--scene_test_draw` (default `false`): a colored quad that checks the draw path |
| `generated_resolve_vert*.h`, `generated_resolve_frag*.h` | `resolve.vert`, `resolve.frag` | both backends | Resolves (copies between render targets) |
| `generated_resolve_ms_frag*.h` | `resolve.frag -DMULTISAMPLE` | both backends | Resolving a multisampled target (`--msaa`, default `game`) |
| `generated_gamma_comp*.h` | `gamma.comp` | both backends | `--xbox_gamma` (default `off`) |
| `generated_movie_frag*.h` | `movie.frag` | both backends | Movie frames: Y, U and V planes to RGB, BT.709 limited range (docs/movies.md) |
| `generated_id_frag*.h` | `id.frag` | both backends | The draw ID pass. Its pipelines are built on demand, and nothing outside the backends calls `SetDrawId` now. |
| `generated_blit_frag_hlsl.h` | `blit.frag` | D3D11 only | Scaled image copies, which D3D11 lacks (`vkCmdBlitImage` does this on Vulkan) |
| `generated_swizzle_frag_hlsl.h` | `swizzle.frag` | D3D11 only | View swizzles, which D3D11 views don't have |

Counts are as of the current headers. Run `compile_scene.py --list` to see
them. It only prints and writes nothing.

## The scene systems

A draw names its family (`draws::Program` in `itc_recomp/src/draws/draws.h`:
`kTest`, `kCourse`, `kCars`, `kShadows`, `kSprites`, `kUi`, `kPost`) and a
program within it (`Draw::variant`, or `Draw::course` for the course). On
the render thread, `scene_draws.cpp` asks the family's `Describe` for the
program's two shaders and makes the pipeline from them. See docs/draws.md
for the game-thread side.

**The shared layout**

- Four uniform blocks: set 1, bindings 0-3, std140 arrays of `vec4`. Each
  system's header says what each block holds. For example, the course uses
  block 0 for the pass and block 3 for the material.
- Pixel textures: set 3, the views first and then one sampler for each view.
  Most textures are `texture2DArray`s, for the layer classes of
  docs/textures.md. The generated `Program` marks which bindings are cubes
  and which are plain `texture2D`.
- Vertex inputs: each system's own locations. The generated `Program`
  records them as a bit mask (`attributes`).

**Contracts.** A system's block slots and vertex layout are C++ constants
in its header:

- `draws/course.h`
- `draws/cars/car.h`
- `draws/shadows/contract.h`
- `draws/sprites/sprites.h`
- `draws/post/post.h`
- `draws/ui/ui.h`, which has no defines

`compile_scene.py` puts them after each source's `#version 450` line as
`#define`s, so the GLSL follows the C++. Examples: `COURSE_PASS_SLOTS`,
`CARS_MATERIAL_...`, `SHADOWS_OBJECT_WEIGHT`, `SPRITES_PASS_TRANSFORM`,
`POST_SLOTS_TEXEL_SIZE`. If you change a contract header, the shaders have
to be regenerated (ask first).

**The systems:**

- **Course** (`systems/course.py`). There are five kinds, each with one
  source pair:
  - `course_vertex_color`
  - `course_vertex_color_world`
  - `course_lit_projected`
  - `course_lit_projected_bump`
  - `course_fog`

  The variant bits from `draws/course.h` become defines (`TWO_TEXTURES`,
  `DETAIL_BLEND`/`DETAIL_ADD`, `VERTEX_ALPHA`, `SHADE_*`, `ENV_CUBE`,
  `POINT_LIGHTS`, `HAS_TX1`, `HAS_COLOR`, `TWO_UVS`, `VERTEX_COLOR`). The
  programs compiled are the ones `ProgramOfPair` returns, parsed out of
  `course.h`. A draw's program comes from the game's shared shader pair
  number. A model with its own pair gets a pseudo pair from its shaders'
  microcode hashes (`PairOfShaders`, `scenery_lists/model_draws.cpp`).
- **Cars** (`systems/cars.py`). There is one program for each of the
  game's car pixel shaders:
  - Pixel stage: `cars/lit.frag` or `cars/unlit.frag`, with the features
    from that shader's line in `glsl/materials/variants.txt`. Its lights,
    samplers and cubes come from `glsl/game/shaders.json`.
  - Vertex stage: always `cars/part.vert`, with `NORMALIZE_NORMAL` for the
    game's normalizing vertex shaders (variant bit `0x100`).
  - The generated table keeps each program's game pixel shader hash
    (`game_pixel_shader`). `draws::cars::ProgramFor` finds a draw's program
    by the `MicrocodeHash` of the bound pixel shader object.
- **Shadows** (`systems/shadows.py`): the depth program (variant 0) and the
  motion blur's velocity program (variant 1).
- **Sprites** (`systems/sprites.py`): textured times vertex color, or vertex
  color alone (`VERTEX_COLOR_ONLY`), both with the material's alpha test.
- **UI** (`systems/ui.py`): colored, textured, the font's four channels
  (`FONT_CHANNEL=n`, with `FLAT_Z` in the vertex stage), and two textured
  filters for `--ui_sprite_filter` (default `bilinear`; `sharp_bilinear`
  uses `SHARP_BILINEAR`, `bicubic` uses `BICUBIC`).
- **Post** (`systems/post.py`): one program for each `draws::post::Kind`.
  All of them use `post/post.vert`; the screen rectangle adds
  `PIXEL_CENTER`. The pixel shaders are bright pass, textured color,
  weighted blur, glow combine, 5- and 9-tap Gaussians (vertical and
  horizontal), glow add, motion blur, final color and rect.

`glsl/materials/variants.txt` and `glsl/game/shaders.json` are inputs to the
cars' system even though the rest of those folders isn't built.
`compile_scene.py` also imports `compile_game.py` for its compile and HLSL
functions. `compile_game.py` itself is never run.

## How GLSL becomes the headers

**`compile_scene.py`** (`python3 glsl/scene/compile_scene.py [system ...]
[--check-hlsl] [--list]`) works one system at a time. With no system named,
it compiles every system. For each shader it:

1. Inserts the contract defines and the program's defines after `#version
   450`.
2. Runs `glslangValidator -V -g0 --target-env vulkan1.3`, then `spirv-opt
   --eliminate-dead-functions`. The SPIR-V is deliberately left
   unoptimized: the driver optimizes it, and inlining made the modules
   several times bigger.
3. Compiles the shader again with names, then runs `spirv-cross --hlsl
   --shader-model 50` to get readable HLSL. Vertex shaders get
   `--flip-vert-y` and the draw's base vertex and first instance from
   constant block `b4` (`VERTEX_OPTIONS` in `compile_game.py`).
4. Reads the preprocessed source to record the vertex locations used and
   the pixel textures (count, cubes, plain 2D).

It writes `generated_scene_<system>.h` and `_hlsl.h` for the systems named
and leaves the others' headers untouched. Shader names are
`<stem>_<vs|ps>_<n>`, and the program's log name is `"<vs> + <ps><suffix>"`.

**`compile.sh`** (run from `glsl/`, `./compile.sh [--check-hlsl]`)
regenerates all of the renderer's own shaders in one go. It uses `glslc -O
--target-env=vulkan1.3 -mfmt=c` for the SPIR-V and `spirv-cross --hlsl
--shader-model 50` for the HLSL. `blit` and `swizzle` are HLSL only.

Both scripts look for SPIRV-Cross in `$SPIRV_CROSS`, then at
`itc_recomp/out/tools/spirv-cross/spirv-cross`, then on the `PATH`.
`--check-hlsl` needs `itc_recomp/out/tools/hlsl_check.exe` and a Wine prefix
(`$WINEPREFIX`, default `itc_recomp/out/wineprefix`). The tool versions
matter: a different glslang or SPIRV-Cross changes every array in a header
even when no shader changed.

## At run time

- **Vulkan** makes shader modules straight from the SPIR-V arrays. The
  pipelines go into the disk cache (`cache/pipelines.bin` next to the
  executable; `--native_renderer_disk_cache`, default `true`).
- **D3D11** loads `d3dcompiler_47.dll` and compiles each HLSL string with
  `D3DCompile` the first time it's used. The HLSL is written for Shader
  Model 5 and compiled as `vs_5_0`/`ps_5_0`. At feature level 10_1 it uses
  `vs_4_1`/`ps_4_1`, and below that `vs_4_0`/`ps_4_0`. Compiled code is
  kept in memory and in `cache/d3d11_shaders/<hash>.dxbc`, keyed by the
  hash of the source, the profile and the defines. See
  docs/d3d11-backend.md.
- If a draw has no program for its game shader, it isn't drawn and an
  error is logged. Search the log for "not drawn" (for example
  `scenery_lists/model_draws.cpp`'s "a material our draws refuse").

## Hand-edited headers

Check a generated header's first comment lines before regenerating it.

- **`generated_scene_cars_hlsl.h`**: `car_ps_0` and `car_ps_1` (from
  `unlit.frag`) declare all of `car_vs`'s outputs (`TEXCOORD0`-`7`).
  SPIRV-Cross had dropped the ones they don't read, and D3D links stages by
  register order, so those parts drew solid colors or nothing. Running
  `compile_scene.py cars` would undo this. Running it for another system
  doesn't touch this file.

- **`generated_scene_sprites.h`, `generated_scene_sprites_hlsl.h`**: the
  billboard program (variant 2, `k_scene_billboard_vs_0`, compiled alone
  from `sprites/billboard.vert`) and its HLSL (`k_hlsl_scene_billboard_vs_0`,
  written by hand, not through SPIRV-Cross; `kHlsl`'s 3) were added by
  hand. `compile_scene.py sprites` would renumber `kHlsl` and replace the
  HLSL with SPIRV-Cross's, which reads its base vertex from b4.

## Fixing a shader

1. Find the program. `compile_scene.py --list` maps programs to shaders.
   With `--log_level=info`, the log names each program the first time it is
   made: "course program made" or "our program made: family F program V:
   <vs> + <ps>".
2. Edit the shader in its generated header:
   - The HLSL in `_hlsl.h` is plain text. Edit it in place.
   - The SPIR-V in the non-HLSL header is a word array. Compile just that
     shader by hand (step 2 of the list above, with the system's contract
     and program defines, which `--list` and the system module give). Then
     replace only that `k_scene_<name>` array, or `k_<name>` for
     `compile.sh`'s shaders.
3. Make the same change in the GLSL source, so the source stays true for
   whenever the user has the headers regenerated.
4. Check the fix with an attract race and a frame dump (docs/testing.md).
   For D3D11, also run a Wine race (docs/windows.md). To check HLSL by
   itself, compile it with `hlsl_check.exe` (`<profile>:<file>`).

Regenerate a whole system only when the user asks, and keep any hand edits
listed above.

## Debugging

- `--native_renderer_dump=<dir>` dumps frames (docs/renderer.md,
  docs/testing.md).
- `--dump_shader_files=<dir>` (default empty) writes every shader file the
  game loads, as input for `tools/shader_port`.
- `--dump_shader_compiles=<dir>` writes the shaders the game's HLSL
  compiler makes at boot. `--use_hardcoded_shaders` (default `true`) plugs
  in those 14 stored results (`src/graphics/compiled_shaders.h`, written by
  `tools/compiled_shaders.py`) instead of compiling them at boot. This is
  about the game's own shader objects, not ours.

## The unbuilt GLSL

- **`glsl/game/`**: the game's original shaders translated to GLSL by
  SBX-Recomp's tool (`tools/shader_port/`, used with its author's OK).
  - 151 shaders: 114 pixel (`ps_<hash>.frag`) and 37 vertex
    (`vs_<hash>.vert`), with `xe_interface.glsl`.
  - `shaders.json` describes each shader's constants, samplers and
    interpolators. The cars' system still reads it.
  - Each port follows the microcode instruction by instruction. They are
    the reference for how the original game shades something. See
    `glsl/game/README.md`.
- **`glsl/materials/`, `post/`, `boot/`, `vertex/`** with `variants.txt` and
  `compile_game.py`: an earlier generation of hand-written versions of the
  game's shaders, which `compile_game.py` compiled into
  `generated_game_shaders*.h`. Those headers and the renderer code that
  used them are gone. Running `compile_game.py` would write headers that
  nothing includes. `materials/variants.txt` still feeds the cars (above),
  and `scene/cars/lit.frag` takes the same feature defines as the older
  `materials/lit.frag`.
- `glsl/scene/post/` (built) and `glsl/post/` (unbuilt) are different
  folders.

## Known limits

- The cars' HLSL has hand edits that their generator doesn't make (above).
  A fix in `compile_game.to_hlsl` that pads the pixel inputs to the vertex
  outputs would make regenerating safe.
- Nothing runs or tests the GLSL sources on their own. The headers are the
  truth, and a source can drift from its header after a hand fix.
- The draw ID pass (`id.frag`) is compiled into both backends but has no
  caller.

History: how the shaders were made and used before the current scene
programs (the microcode ports drawn directly, the hand-written replacements
by game shader hash, the run-time fitting) is in
docs/archived_docs/shaders.md, docs/archived_docs/shader-rework.md and
docs/archived_docs/pc-renderer.md.
