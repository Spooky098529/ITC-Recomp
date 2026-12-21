# Shader model 3 shaders (D3D9 experiment)

`itc_recomp/src/native/d3d9_shaders/` holds a second HLSL set, for a
possible Direct3D 9.0c backend: shader model 3 (`vs_3_0`/`ps_3_0`), kept
apart from the D3D11 set (`src/native/generated_*_hlsl.h`). It is on the
`d3d9-experimental` branch, not built, and nothing uses it yet; no D3D9
backend exists. [old-hardware.md](old-hardware.md) has the assessment of
D3D9 as a whole.

The headers started as copies of the D3D11 headers and are hand-edited:
nothing generates them. Names are `k_sm3_*` in `native::d3d9` (and
`native::d3d9::scene_*` for the scene systems), with the D3D11 tables
(`kHlsl`, `kPrograms`' columns) carried over under the new names.

## Checking

```sh
itc_recomp/tools/check_sm3_shaders.py [name-substring...]
```

compiles each shader with Microsoft's `D3DCompile` under Wine
(`tools/hlsl_check`, built by its `build.sh`; the prefix
`itc_recomp/out/wineprefix` with `d3dcompiler_47.dll`). The stage comes from
the name: `_ps` or `_frag` is a pixel shader, anything else a vertex shader.
All 119 compile (2026-12-21).

## Embedded bytecode

The backend compiles nothing at run time: `sm3_bytecode.h` (in the same
folder) holds every shader's `vs_3_0`/`ps_3_0` bytecode, compiled ahead of
time by

```sh
itc_recomp/tools/d3d9_bytecode.py
```

(the k_sm3_* literals and the backend's own `kClearHlsl`, with
`D3DCOMPILE_OPTIMIZATION_LEVEL3` and `d3dcompiler_47` under Wine, through
`tools/hlsl_check -o`). Run it after changing any SM3 shader. Each entry is
keyed by an FNV-1a hash of its HLSL and its stage; `Backend::Compile` hashes
the HLSL it's handed, so a shader edited without running the tool isn't
found: the log warns ("not in the embedded set") and it's compiled at first
use with `D3DCompile` (`d3dcompiler_47`, or `d3dcompiler_43` in the 32-bit
XP build) and kept in `cache/d3d9_shaders/`. Shader model 3 bytecode is one
format whichever compiler makes it, and every Windows version's D3D9 runtime
takes it. Compiling at run time was slow on Windows XP machines (full
optimization on a NetBurst CPU), and needed the DirectX End-User Runtime
there.

## Conventions a D3D9 backend must follow

**Constants.** Every D3D11 constant block is a global `float4` array at a
fixed `c` register. Within a system the blocks follow each other in order of
their D3D11 `b` slot, sized to the largest use; vertex and pixel shaders use
the same layout (each in its own constant file).

| System | Layout |
|---|---|
| Course | pass (b0) c0-c11, lights (b2) c12-c100, material (b3) c101-c110 |
| Cars | scene (b0) c0-c68, object (b1) c69-c196 (vertex only), material (b3) c197-c205 |
| Post | draw slots (b1) c0-c24, texture scales (b2) c25-c27, texture sizes c28-c31 |
| Shadows | object (b1) c0-c4, velocity (b2) c5-c8, material (b3) c9 |
| Sprites | pass (b0) c0-c3, billboard (b1) c4-c8, material (b3) c9 |
| UI | screen (b0) c0, texture sizes c1-c4 |
| Test | frame or material c0 |

The backend's own passes (blit, movie, resolve, swizzle, id, gamma) say
their constants in a comment at the top of each shader.

**Texture sizes.** SM3 can't query a texture's size: the post and UI pixel
shaders read `texture_sizes[stage].xy` (width, height in texels), which the
backend sets for each bound texture.

**Textures and samplers.** Each texture is a `sampler2D` or `samplerCUBE` on
the stage of its D3D11 `t` index; D3D9 keeps the sampler state per stage,
so the D3D11 `s` registers are gone and the backend sets each stage's
filtering and addressing where it binds the texture.

**No texture arrays.** D3D9 has none. The layer inputs and varyings are
removed and layers read as 0: each draw binds its one texture, so the merged
course draws (which pick a layer per vertex) have to be drawn unmerged, or
from atlases. This is the backend's largest change, not the shaders'.

**Vertex inputs.** Still `TEXCOORDn`, matched by the vertex declaration's
usage and index. The layer attributes are gone. vs_3_0 has no vertex id:
- the backend's full-screen triangle (`k_sm3_resolve_vert`) takes the index
  (0, 1, 2) as a float in `TEXCOORD0`;
- the billboards (`k_sm3_scene_billboard_vs_0`) take the corner's index
  (0-5) as a float in `TEXCOORD3` from stream 0, and the light per instance
  from stream 1 (`SetStreamSourceFreq`).

**Interpolators.** ps_3_0 has ten. The course's `lit_projected` and
`lit_projected_bump` shaders computed four mask projections in the vertex
shader; the pixel shader now computes them from `v_world` and the lights'
matrices (light slots 70 + 4i), which gives the same values as they were
linear in the world position.

**Outputs and positions.** `COLOR0` and `POSITION`. Pixel shaders that read
the pixel position use `VPOS`, which is the pixel's corner in D3D9, and add
0.5 to match the D3D11 versions' `SV_Position`.

**Integers.** SM3 has none in practice (they are floats) and no bit
operations: the alpha test's function bits are tested arithmetically, the
post texture-scale lookup divides, and the billboard color is unpacked with
`fmod`.

**The backend's own passes.**
- MSAA resolve: no shader; D3D9 resolves with `StretchRect`
  (`resolve_ms_frag` isn't in the set).
- Resolve and swizzle copies: SM3 has no texel loads, so they point-sample at
  the texel's center (the backend sets the source's size and a point
  filter). The swizzle has no layer.
- Id pass: D3D9 has no integer targets; the id is written as a float (exact
  up to 2^24) into an R32F target.
- Gamma: D3D11 runs it as a compute shader in place; `k_sm3_gamma_frag` is a
  full-screen pass from the frame into another target, with the ramp as a
  256x1 R32F texture (values 0-1023).

## Loops

ps_3_0 can't index constants by a variable, so `lights[42 + i]` or
`offsets[k]` in a loop the compiler keeps is a chain of compares each time
round (17 of the 27 instructions of a shadow tap). So the loops are marked
`[unroll]` wherever the shader stays within 512 instruction slots, the most
ps_3_0 guarantees (check a new one's count):

- The 16-tap shadow loops (`lit_projected*_ps_*`, `car_ps_25`, `27`-`29`),
  also inside `[branch] if (inside)`: outside the light's view the taps
  aren't read, nor in `lit_projected*` when the pass has no projections
  (`UseProjTex`, slot 10 of the pass block: on in the main view, off in the
  car reflections).
  The table is ordered so its first 8 taps are spread like all 16: with
  `dx9_shadow_taps.x` (pixel c223, the backend's own) at 0 only those are
  read and counted twice (`shadow_resolution = "0.75x"`).
- The cars' (`gather_light`) three directional and four point lights
  (`car_ps_30`: two), and `vertex_color_world_ps_7`-`11`'s four
  (`point_lights`), are worked out at once, as `lit_projected*`'s below.
- `lit_projected*_ps_*`'s light loop, unrolled as it was, would be about
  550-670 slots. Instead the four lights are worked out at once, one to a
  component of float4s (`distance2`, `cosine`, `spot`, `strength`), and a
  light that's off or whose cone misses the pixel is given 0 at the end.

Counted from the bytecode (2026-12-21, instructions executed at most, every
light reaching the pixel): `lit_projected_ps_0` 1,018 to 397,
`lit_projected_bump_ps_6` 1,100 to 420, `car_ps_27` 969 to 355,
`car_ps_10` 443 to 168, `vertex_color_world_ps_11` 318 to 120. The largest in slots is
`lit_projected_bump_ps_6`, 430. Not timed on an SM3 GPU. The frames
at ticks 300 (wined3d) and 600 (DXVK) are the same as before, and the
compiled shaders, old and new, run on random pixels in a small bytecode
interpreter, gave the same colors but for rounding.

No shader uses half precision (`half`, `_pp`), which GeForce 6/7 gain from.

## Open

- **Half-pixel offset.** D3D9 rasterizes with pixel centers on whole
  coordinates, half a pixel off D3D10+. Nothing in the shaders corrects it
  yet; a backend would shift each vertex shader's output position by
  (-1/width, 1/height) times w (a reserved constant), or adjust its
  matrices.
- Nothing has been drawn with these shaders: they compile, and the edits
  were kept to what SM3 required, but their output is unchecked.
