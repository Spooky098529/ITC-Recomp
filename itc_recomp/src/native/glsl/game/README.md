# The game's original shaders, as GLSL

The files in this folder are the game's own shaders (Xenos microcode)
translated to GLSL by SBX-Recomp's shader port tool
(`itc_recomp/tools/shader_port/`), used with its author's OK. There are 151
of them: 114 pixel shaders (`ps_<hash>.frag`) and 37 vertex shaders
(`vs_<hash>.vert`). Each one follows its shader's microcode instruction by
instruction. `xe_interface.glsl` has the helpers they share, and
`shaders.json` describes each shader's constants, samplers and
interpolators.

None of them have been built since the shader rework's step 5. The game is
drawn with hand-written shaders in `../scene/`. These files are kept as the
reference for how the original game shades something. Read them when a
hand-written shader has to match the original.

`shaders.json` is still read by `../scene/systems/cars.py`, which uses it to
generate the cars' programs. Don't delete or reformat it.

See `docs/shaders.md`.
