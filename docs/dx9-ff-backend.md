# The dx9_ff renderer (DirectX 8 class GPUs)

`--renderer=dx9_ff` (Windows, an experiment): Direct3D 9's API with only
`vs_1_1` and `ps_1_1` shaders, for GPUs without shader model 3. The backend,
`src/gpu/dx9_ff/`, is a copy of `src/gpu/d3d9/` (`d3d9-backend.md`) cut to that;
the two are kept apart on purpose.

**State:** attract races draw right under wined3d on a GPU with every
capability. Not run yet: a GPU, or wined3d, limited to shader model 1.

## What isn't drawn

Reflections, shadows, the glow, motion blur, the color filter, bump, highlights,
the projected images on the road (the underglow), HDR, MSAA resolves scaled above
1, `--xbox_gamma`, the draw ID pass. `src/app/main.cpp` turns the settings for
these off after `itc.toml` is read; `--light_shadows=false` leaves the shadow
passes out (`src/cameras/cameras.cpp`).

## The shaders

`src/native/dx9_ff_shaders/*.hlsl`, compiled ahead of time into `ff_bytecode.h` by
`tools/ff_shaders.py` (run it after changing one). The compiler is `d3dx9_31.dll`,
the last that takes `ps_1_1`; `tools/fetch_d3dx9_31.py` gets it. Only the build
tool uses it, not the game. `ShaderDesc::hlsl` holds a shader's name.

- `ps_1_1` has 8 instructions, 4 textures (stage n reads TEXCOORDn), constants
  within -1 to 1. The compiler lets some longer ones past; `ff_shaders.py` doesn't.
- A constant's single component costs an instruction (`dp3`); an interpolated
  color's or texture's alpha is free. Hence the texture factors in the alphas.
- Constant arrays are named `b<block>_<first slot>`; c92-c95 are the backend's.
- The alpha test is a render state, read from the material block.
- Colors are D3DCOLOR: red and blue come exchanged.
- Billboards are expanded to six vertices an instance on the CPU (no instancing).

## The headlights on the course

The road's polygons are too large for lighting at the vertices: it steps from one
to the next. The player's headlights (light 0) are therefore two textures, which
the backend bakes (`MakeBeam`, `MakeReach`), again when the light's shape changes:

- the beam, projected from the car (the texture stage divides by w):
  `sqrt(mask * cone * c)`, the mask the game's own `plmask00`, c the cosine to the
  beam's axis;
- the reach, by the distance w along the axis and the light's height h over the
  surface: `sqrt(h / w / 1.6 * falloff)`.

The pixel shader squares their product: N.L * mask * cone * falloff. h is the same
all over a flat polygon, so nothing steps. The square roots keep the far road from
banding in 8 bits. The unmasked kinds (`kVertexColorWorld`) use a beam of the cone
alone. Lights 1-3, and all the lights on the cars, are worked out at the vertices.
Two kinds of material have no instruction left for their textures' factors: taken
as 1, with a warning if they aren't (none seen).

## Left to do

- wined3d limited to shader model 1, then what such GPUs lack: half-float vertex
  attributes, textures of any size, 32-bit indices, separate alpha blending.
- Memory on 64-128 MB cards.
- The underglow and a car shadow, if a second pass is affordable.
