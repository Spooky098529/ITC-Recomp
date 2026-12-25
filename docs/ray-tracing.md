# Plan: a ray tracing renderer (`--renderer=vulkan-rt`)

**Status: steps A to D done, E built 2026-12-22 (its look waits for the user)**: the copy runs, the course and the cars'
rigid parts are in a scene on the GPU, and `--rt_debug` shows that scene over the
frame, in the game's own colors. The cars' reflections are traced in the main view, and
the street lamps light the cars, with traced shadows (step G, its look waits for the
user too).

## The aim

Real reflections on the cars first, then ray-traced shadows and street lights,
keeping the game's own look. Not a path tracer: the frame is still rasterized
by the same draws, and rays replace single effects, one at a time.

It's a **renderer of its own**, as Direct3D 9 is: a copy of the Vulkan backend
in a new folder, picked with `renderer = "vulkan-rt"`. The Vulkan, D3D11 and
D3D9 backends don't change.

## The backend

| | |
|---|---|
| Folder | `itc_recomp/src/gpu/vulkan-rt/`, copied from `src/gpu/vulkan/` (about 3,350 lines) |
| Namespace | `gpu::vulkan_rt` (a namespace can't have a hyphen). The copy's `vk::` function table goes inside it, or the two would be the same symbols |
| Chosen in | `src/native/renderer.cpp`, beside `api == "d3d9"` |
| Built in | every build but the Windows compat and 32-bit ones (`ITC_ENHANCED_RENDERING`, below) |
| Its own files | the pipeline cache is `cache/pipelines_rt.bin`, not `pipelines.bin`, since both backends would write it |
| Flags | it follows `--log_bind_repeats`; `--swapchain_images` is the Vulkan backend's alone (defined in its unnamed namespace), so the copy always asks for 4 images, or 2 with vsync |
| Course merging | stays on (`TextureLayers_Merging` is off only for `d3d9`) |

The device also needs, on top of what the Vulkan backend asks for:
`VK_KHR_acceleration_structure`, `VK_KHR_ray_query`,
`VK_KHR_deferred_host_operations`, and from Vulkan 1.2 `bufferDeviceAddress`
and descriptor indexing (runtime arrays, partially bound, updated after bind,
non-uniform indexing). Without them the log says what's missing and the
renderer stops: the window stays open with nothing drawn. It doesn't fall back to another renderer by itself: the player
sets `renderer = "vulkan"`.

**Ray queries, not ray tracing pipelines.** A ray query runs inside an ordinary
pixel shader, so the frame's passes, MSAA and draw order stay as they are, and
there's no shader binding table.

The backends share `gpu::Backend`. What's new goes in it as virtual functions
that do nothing by default, as `WarmShaders` does, so the other backends need no
edits:

- whether the backend traces rays (false by default);
- a mesh's ranges to be traced (its acceleration structure made or dropped);
- the frame's instances, before its first pass.

A fix made to the Vulkan backend later has to be made in the copy too.

**Its shaders are its own.** Every shader that traces rays is in
`src/native/glsl/rt/`, compiled by hand into a `native/generated_rt_*.h` header
only this backend includes. Its ordinary draws use the same shaders as the other
backends, unchanged; one that needs rays gets a copy in `glsl/rt/`, and the
existing file and header stay as they are.

**Not in every build.** `ITC_ENHANCED_RENDERING` (CMake, on) builds all of this and FSR; the Windows compat and
32-bit builds never have it (`windows.md`). Whatever the shared code has for it is under
`#if defined(ITC_ENHANCED_RENDERING)`, which the enhanced renderer shares.

## The scene the rays see

A **bottom level** structure (BLAS) holds a mesh's triangles. The **top level**
(TLAS) places them, and is built again every frame.

| What | BLAS | Each frame |
|---|---|---|
| Course shapes | one a shape copy, made from the triangles the main view draws of it (not compacted yet); one geometry for each range drawn | in the TLAS as they are (world coordinates, identity matrix) |
| Car parts (rigid) | one a part mesh, made once, shared by its draws | the part's world matrix (`car.h`, block 1, `kWorld`) |
| Skinned car shapes | their vertices are a new frame mesh each frame | left out at first; then one built each frame |
| Sky | its dome, moved with the camera | four textures, unlit |
| Sprites, UI, minimap | none | none |

- **Meshes.** Their buffers are already on the GPU
  (`SceneDraws::BeginPacket`). The copy adds the usages a BLAS build needs. The
  positions are the first three floats of the vertex in both layouts (`course.h`
  48 bytes, `car.h` 160 bytes). Indices may be 16-bit (`--scene_16bit_indices`).
- **Course triangles** are the index ranges the main view's draws use, taken from
  the frame before. Blended materials and fog are left out. A shape's structure is
  made once its ranges have stayed the same for 3 frames, and again if they change.
- **Which shapes.** Every course shape drawn once and still loaded: about 60, 60
  MB at most. The ones drawn in a frame are half to nearly all of those, so
  taking only them would save little and leave out what's behind the camera.
- **When.** New BLASes are built in `BeginPacket` after the uploads, a set
  amount a frame, so an area streaming in doesn't cause a hitch; then the TLAS,
  before the first pass opens.
- **Freed** with their mesh, after the frames in flight.
- **Memory.** Structures are placed in a few large buffers, not one allocation
  each. The backend now makes one allocation a buffer, and some drivers limit how
  many there may be (RADV here doesn't).

**The code (step C).** `native/rt_scene.*` keeps what's in the scene, from the
draws; `gpu/vulkan-rt/trace.cpp` builds the structures (at most about 150,000
triangles a frame, in 32 MB buffers) and draws the debug view. Rays miss back
faces, as the draws cull them; the few ranges drawn from both sides are in a
structure of their own. `--rt_debug=full`,
`split` (the right half) or `mix` (every other pixel) shows what each pixel's
camera ray hits: a color a car part, a paler one a course range, dark purple for
nothing. `color`, `color-split` and `color-mix` show the hits shaded (step D).
In a race: 54-56 course shapes and 37-55 car
parts, 62-67 MB of structures.

## What a hit looks like

A ray can land on something that isn't on screen, so it needs its color worked
out on the spot. `native/rt_scene.cpp` writes a table every frame with an entry
for each geometry (about 500), and `glsl/rt/scene.glsl` shades from it:

- the addresses of its vertices and indices, and their formats;
- its texture (a number in one big texture array binding, and a layer) and
  texture offsets;
- its material color, alpha test and flags.

**Course hits** are cheap to shade well: much of the course is only its textures
times the vertex color, with the light already in the vertices (`kVertexColor`).
So a hit is that, plus the headlights' point lights from the pass's lights block
for the lit kinds. **Car hits** get their paint color or texture, ambient light
and the directional lights. No ray starts from a hit.

**Cut-out materials** (fences, signs) are marked not opaque, and the shader reads
their alpha at each candidate hit. Everything else is opaque, which is much
faster. The number of candidates a ray may go through is capped, so no ray can
loop without end.

**The textures** (about 160) are looked up again every frame, the way the draws
look theirs up, into a descriptor set of the frame's own, so a freed or moved one
is never left in it. A hit's mip level comes from how wide a pixel's cone is there.

**How close it is.** At tick 300, eight patches of the shaded view against the
main view before the post effects: walls, buildings and unlit road within about
1%, road under the headlights within about 3%. The headlights need their mask
texture (`plmask00`), or a wall they light is 2.5 times too bright. Left out:
highlights, reflections, shadows and projected images, so the car's body is
darker than drawn; blended draws and sprites aren't in the scene.

**Cost** at 30 fps, 1280x720, medians of one run each: 1.29 ms of GPU time a frame
with `vulkan`, 1.61 with `vulkan-rt` (the structures and tables made, no rays),
about 2.8 with every pixel's ray traced and shaded.

## Step 1: reflections on the cars

The game already does the hard part. `cars/lit.frag` works out each pixel's
reflected direction, then reads it from a picture: a sphere map (`ENV_SPHERE`) or
a cube (`ENV_CUBE`), times the material's strength and, for some, Fresnel. The
picture is camera pass 4's (and its cube faces', passes 5-9), one viewpoint for
every pixel.

For the materials with `ENV_SPHERE` (`car_ps` programs 19, 20, 30, 31, 32 and 33 by
`Draw::variant`; the ones with `ENV_CUBE` reflect nothing in races and are left as
they are):

1. Trace a ray from the pixel along that direction, up to a set distance.
2. On a hit, use the hit's color, clamped to 0-1 as the picture is, in place of
   the picture's.
3. On a miss, use the picture as now. It has the sky, the far buildings and the
   lights' glows. Near the distance limit, blend the two.
4. The strength, Fresnel, masks and alpha stay as they are.

- **A car's own body** is left out of its rays at first, with an instance mask,
  so a coarse body doesn't speckle itself.
- **No denoiser**: one sharp ray a pixel. Paint in the game is mirror-like.
- **Normals.** Sharp reflections show faceting the blurry picture hides. If it
  looks bad, that's what to work on next.
- **Pass 4 is still drawn** in this step, for the misses. Its cost can go once
  the sky and lights are in the rays' scene.

**The shaders.** The scene's descriptors go in set 0, which is empty today. The
ray versions of `lit.frag`'s environment programs are new shaders in a new
header, used only by this backend. The existing generated headers aren't touched
and their generators aren't run ([shaders.md](shaders.md)).

**As built.** `glsl/rt/car_lit.frag` is a copy of `lit.frag` for those six programs;
only `reflection_color` differed at first (step 2 below adds the lamps and the other
lit programs). `SceneDraws::DrawList` swaps it in for the main
view's draws (`RtScene::RayShader`), with the draw's own textures and blocks, and
the scene at set 0. Draws with no alpha test have a version of their own with
early depth tests. A car's parts are put together by where they are
(`RtScene::GroupCars`: body parts share a matrix, wheels are within 1.7 m of it) and
each car gets a bit of the instances' mask, so its rays leave it out; with more
than 7 cars two share a bit and don't reflect each other. Skinned shapes and
see-through parts aren't in the scene.

**Settings:** `--rt_car_reflections` (`rt`, or `original`: the game's picture alone; "Car reflections" in the launcher and the panel) and `--rt_distance` (150 m; the last quarter
blends into the picture).

**Cost** (one run each, 30 fps, 1280x720, the GPU at low clocks): about 1.2 ms of GPU
time a frame over `original` (1.6 ms). About 0.5 ms of it stays with
rays 1 m long. Early depth tests made no difference; not tracing for helper pixels
saved about 15% of the frame's GPU time. Later, with everything else traced too (1080p, one attract race, one run
each): 71.5 ms a frame, 67.3 with `original`.

## Step 2: the street lamps on the cars

The game has every lamp's place and color in its light files (the glows' billboards,
`draws/sprites/sprites.h`, `instance::`). The cars have no baked light, so real lamps
can light them.

- **Which lamps.** `RtScene::MeshMade` keeps each light file's lights. Each frame every car
  gets every one above it within 150 m (no limit on how many: the user's call), lights within 4 m of each other taken as one
  (`RtScene::AddLamps`; the game's own `Lights::FindNearest` merges at 4 m too): 27 or so
  a car on the highway. They go after the lights in the frame's table.
- **How bright.** The files don't say. At 100% (`--rt_lamp_brightness`) a lamp straight above
  from about 12.5 m, their usual height, lights as much as its color; it falls with the distance squared, fades
  out at 150 m and shines only downward. Highlights are 2.5 times the diffuse light:
  as the game's own (`CarLighting::Gather`: 2 and 5 times the lamp's color).
- **Shadows.** A ray from the pixel to each lamp that would show (`lit_by`, `scene.glsl`),
  against everything, the car itself included (from 8 cm on), so a wing shades the trunk
  and the wheel arches stay dark. Sharp edges, no denoiser.
- **In place of** the game's own lamps on the cars, the nearest two (`CarLighting::Gather`,
  the point lights' slots 0 and 1): `RtScene::WithoutProjections` makes those black. (Until
  step 5 both lit the cars.) The rest of the game's light on them is unchanged.
- **Every lit car program** (3 to 33) has a version in `car_lit.frag` now, not only the
  reflective ones, or paint would be lit and trim not.
- **In reflections** other cars are lit by the lamps too. The course isn't: its own light
  has them.

**Cost** with at most 8 lamps a car, before the shadows and the neon (30 fps, 1280x720, low clocks, medians of two runs each): 2.9 ms of GPU time a
frame without the lamps, 5.2 with; 4.5 with the lamps and no reflections (one run).

**Settings:** `--rt_lamps` (on), `--rt_lamp_brightness` (100), `--rt_lamp_shadows` (on), `--rt_neon` (on), `--rt_neon_brightness` (100). Not in `itc.toml` yet.

## Step 3: the cars' shadows from the lamps

They replace the game's ground shadows, here only (`--rt_lamp_shadows`, on). The game draws
a picture of the cars from above and the road's shaders subtract it, at a strength of
0.04 (`prjtx0`, the darkening projector). `RtScene::WithoutProjections` turns that off
in the course's lights block as it's uploaded (`ProjectionPos` 0: nothing faces it); the
shaders and the passes that draw the picture are as they were.

- **Where.** A full-screen pass in the main view once the course is drawn, before the
  first car (`RtScene::DrawLampShadows`, `glsl/rt/lamp_shadows.frag`). It finds each pixel's
  place with a camera ray at the course alone, so it needs no depth.
- **How dark.** The course's light is in its vertices, the lamps' with it. The pass works
  out the lamps' light at the point, and 0.35 (by eye) for the light from all around; what
  the cars take of both is the share the target is darkened by. A lamp the course hides
  doesn't count. Four rays a lamp over 35 cm, 16 fixed rays up to 3 m for the light around
  (the dark under the car), no noise.
- **Not darkened:** what the cars' own lights add to the course (`Hit::added`: the
  headlights, the neon's picture), which the pass gives back.
- **Reach:** 14 m from a car, with the lamps of the car nearest the pixel.

Drawn at the pixel's center, so a 2x MSAA edge shares one shadow value.

## Step 4: the neon as a light

The game projects a picture of the neons on the road (`prjtx1`, the lighting projector);
here (`--rt_neon`, on) they're tubes that light the road, the walls, their own car and
the others, with traced shadows. `RtScene::WithoutProjections` turns the picture off as
it does the ground shadows'.

- **Where the tubes are.** The picture is made of flat strips, one a tube, on the road
  plane in the car's space: one at the front, one at the rear, one a side
  (`fb_neon01_shape` and the like). `RtScene::FindStrips` finds them when a mesh is made
  (few vertices, all at the road and facing up; triangles joined by their vertices) and
  puts a tube along each one's middle, 7 cm over it: at 12 cm the skirts hid the side
  ones.
- **Color and blinking** are the game's: its texture read along the tube, and the draw's
  alpha (`LightKit::BlinkLevel`).
- **LED kits** (the game's other kind: 11 dots a strip) are squares of about 22 cm on the road,
  where a tube's strip is at least twice as long as wide: each is one point of light, a ray each
  (`is_led`, `kLedStrength`, `scene.glsl`; by eye). The spot kits weren't looked at.
- **Light.** Eight points a tube, a ray each (`neon_part`, `scene.glsl`), up to 8 m, scaled to
  what the whole line gives (`neon_even`): near a tube they'd show as dots. The road
  gets it in the lamps' shadows' pass, cars in `gather_neon` (`car_lit.frag`), and what's
  seen in a reflection has it too. `--rt_neon_brightness` (100; the user's pick by eye).

## Step 5: the cars' own lights

The game gives each car one headlight, from the car's middle: up to 8 of them on the
course (4 read by its shaders, traffic's left out) and the other cars' on each car (2
read). Its tail and brake lights light nothing. Here (`--rt_car_lights`, on) every lamp of
every car, traffic too, lights the course and the other cars, with traced shadows.

- **Which lamps.** `car_scene_draw/car_lights.cpp` hands them over with each race frame's
  packet (`draws::CarLight`, only when the renderer asks: `draws::WantCarLights`), from the
  car models, not from the draws: the game draws no glow that faces away from the camera
  and nothing of a car behind it, whose headlights still have to light what's ahead. The
  places are the glows' nodes (`hl**ef_*`, `tl**_0k_ef`, `br**_0k_ef`), on or off by the
  draw block's bits (0x1 on, 0x8 braking, 0x40 high beams). Reversing lights and winkers
  light nothing.
- **Headlights** keep the game's color, falloff, cone and picture of a beam (its lights'
  mask, `plmask00`), thrown from each lamp, the car's light shared between them. Up to
  150 m.
- **Tail and brake lights** are red, brightest straight back (the car faces +x in its own
  space), up to 20 m; how bright is by eye (`kTailStrength`, `kBrakeStrength`).
- **The game's headlights** are made black in the lights' blocks as they're uploaded
  (`WithoutProjections`), in every pass, so the mirror's picture has no headlight light.
- **Where:** the course in its own shaders, with the neon (`course_lit.frag`; until step 7's
  shaders took them over, and still with `--rt_course_lamps=false`, in the lamps' shadows'
  pass before the first car's draw. In the cockpit view the game draws the car before the
  course, 4 of some 740 course draws came before the pass, and the road had no headlights), the
  cars in `gather_car_lights` (not a car's own lights), and what's seen in reflections. The
  road's bump maps show in it (not in that pass, which uses the mesh's normal).
- `--rt_headlight_distance` (30 m, 20 to 200): where a headlight's light has faded to nothing.
- `--rt_headlight_brightness` (100), `--rt_brake_light_brightness` (40; the tail
  lights' too).
- **Checked** in attract races, 2026-12-22: headlights and tail lights in still frames. No
  car was seen braking there, so the brake lights were checked by forcing them on. Not
  checked: high beams, the mirror. In the cockpit view: headlights on the road, one still frame.

## Step 6: the wing mirrors

- **In the game** the glass is a car part drawn by `car_ps_12` with the rear-view camera's
  picture (`CameraPasses::RenderTarget(0)`, 512x128) as its texture, dimmed: both sides show
  the same view straight back.
- **Here** a ray goes from the glass along the true reflection (`mirror_color` in
  `car_lit.frag`), so each side shows what's really beside and behind it. What it hits is lit
  by the neon and the cars' lights, and cars by the street lamps too. The glass gives back
  `kGlass` (0.85) of it.
- **Past the rays' reach**, or with nothing hit (the sky), it's the rear-view camera's picture,
  looked up in the ray's direction (`AddMirror`: its matrix and picture's number in `lights`,
  found from slot 1).
- **Which draws:** `IsMirror`, by the texture; bit 31 of the push constant's mask tells the
  shader. It's on with `--rt_wing_mirrors=rt` (the default; `original`: the game's picture), whatever
  `--rt_car_reflections` is. `car_ps_21`, the trim whose cube is black in
  races, uses the same function, with `--rt_car_reflections=rt`.
- **The HUD's rear-view mirror** is left as the game draws it, without our lights (the user's
  call, for now). An unfinished, unchecked try is in the history, reverted.
- **Cars behind** are in the rays' scene only if some view draws them. In the in-car views the
  rear-view camera does; with `--hud_mirror=false` or from the chase camera they're missing.
- **Checked** in still frames of an attract race in view 1 (`--attract_view=1`), 2026-12-22.
  Not checked: another car in the glass, the left mirror, motion.

## Step 7: the street lamps on the course

The course's light is in its vertices' color, an attribute beside its textures, every
source in it together. In a race this renderer skips it and lights the course itself
(`--rt_course_lamps`, on; needs `--rt_car_lights`, as the game's headlights go too).

- **Shaders:** `course_lit.vert` and `course_lit.frag`, one for every kind of course
  material (`generated_rt_course_lit.h`: 8 sets of textures, each with and without an alpha
  test), in place of the game-shaped ones in the main view (`RtScene::RayCourse`). The
  vertex color's alpha still counts. A material that reads no vertex color is drawn as before.
- **Left as they were:** the sky as drawn and anything else not drawn with the camera's pass block,
  light blended over the course, the minimap, and the other passes (the rear-view camera's
  picture and the paint's reflection map still have the baked light).
- **Lamps:** all the light files' (7,348 on the loaded course, one a place), the ones
  near the camera in a grid of 64 x 64 squares of 32 m (`AddCourseLamps`, `lamps_on`), so a
  pixel looks only at those within 150 m: 385 in the grid in the race checked. Without the grid it ran at 13-15 fps.
- **How bright:** half of what they are on the cars (`kCourseLampStrength`, by eye), as 30 or
  so add up. `--rt_lamp_brightness` is both's.
- **Tunnels:** 2,978 of the lamps are in rows 6 m apart. The game draws no glow for them, so
  their size in the light files is 0, which is how `MeshMade` tells them. As strong as street
  lamps they lit the road some 6 times as much (computed from the files) and it was white. Each
  is a fifth of one (`kTunnelStrength`, on the cars too; `--rt_tunnel_brightness`, percent) and
  reaches 40 m. They also light softly all around without rays (`kTunnelBounce`, by eye), for
  the ceiling, which nothing else lit. The user drove one: "a bit better", not settled yet.
- **Shadows:** a ray a lamp against the course and the cars, four within 14 m of a car. The
  pass of step 3 isn't drawn then.
- **In reflections** and the wing mirrors the course is lit the same way.
- **Above the lamps**, with no sign near, only step 9's light reaches.
  `--rt_baked_light` (percent, 0) keeps some of the vertices' light.
- **The game's bloom** is off with this renderer (`--rt_bloom`): it was made for the baked
  light and washed the lit road out.

## Step 8: the signs as lights, and the buildings' glass

**Signs and billboards** (`--rt_signs`, on; `--rt_sign_brightness`):

- **Which:** the game marks them. Most of the course's vertices are 0.2 to 0.5 bright, but a
  sign's are all pure white, so its picture shows as it is. `RtScene::KeepCourse` keeps a course mesh's
  vertices, and `FindSigns` takes the white, flat, upright pieces of 0.5 to 600 square meters. About
  480 near the camera in the race checked: ad boards, road signs and rooftop billboards.
- **Shown** at their picture's own brightness, not lit by anything (`shines`, `scene.glsl`).
- **Their light** is their picture's color there, so a yellow board lights yellow (`sign_part`):
  4 parts with a ray each up close, one from far away, only in front of the board, with
  the lamps' grid for which reach a pixel. Faint contributions are skipped: with them it ran at 9
  fps. `kSignStrength` (4, by eye) is over what the picture's brightness on screen would give.
- **On** the road, walls, buildings and cars, and in what reflections show.
- **Not the game's bloom test** (the user's idea) by itself: a pale wall under a lamp passes it too.
- **Lit windows** (`--rt_windows`, off): the walls whose material leaves its first texture, the
  windows, unshaded under the shaded wall. Each wall is cut into sections of up to 24 m that light
  as signs do, by the windows' average color there; 1,700 to 2,000 within 600 m. In the frame
  compared (TV camera, tick 420) only 0.3% of the pixels got 1/255 brighter or more, so it's off.

**Sheets over the road:** its markings (and some of its layers) are pieces of their own, mostly 2 to
12 cm over it and up to 25, many of them solid. They used to shade the road under them. A shadow's ray
going up that ends at a level piece of the course less than 30 cm over its start goes on from there
(`lit_by`, `kSheetHeight`, `scene.glsl`).

**The glass is a little rough:** 8 rays a pixel, spread by `kGlassRough` (0.03), and `kGlassShare`
(75%) of what the material gives back (`course_lit.frag`; one mirror ray was too reflective), times
`--rt_glass_reflections` (percent, 100: as the user chose it; 0 traces nothing). The
light on the first surface hit stands for the others'.

**The buildings' glass** (`ENV` in `course_lit.frag`) reflects what a ray hits, lit by the
lamps and signs, in place of the game's fixed picture of a street.

**The sky** is in the rays' scene for it: one dome (`IsSky`: drawn without a depth test by a camera
that turns but stays at 0), placed at the camera each frame. The cars' paint and the wing mirrors
stop at `--rt_distance` and still use the game's pictures past it (step 16 is the way around it).

## Step 9: the light from all around

On the course and the cars (`ambient_on`, `scene.glsl`; `--rt_ambient`, percent, 100).

- **On the cars** (`around_color`, `car_lit.frag`) it's in place of the game's own, a flat 0.25
  and a white 0.5 from one fixed side with its highlight (the values logged in an attract race):
  24 rays a pixel, fading to none from 60 to 120 m. Cars seen in reflections get it without
  rays. The game's light is back with `--rt_ambient=0` or `--rt_course_lamps=false`, and outside races.
  Checked in one still frame of the cockpit view, whose interior is darker now, as the roof is in the
  way; the user approved it. Not checked: other paints, the garage and menus.

- **Its color:** the average of the sky dome's four pictures from above, a little warm city
  light (`kCityColor`, by eye) from the sides and below. `kAmbientStrength` (0.5) is by eye too.
- **Kept out** by what's within 6 m: 12 fixed rays a pixel, no noise, so corners, the undersides of
  bridges and the road under cars stay darker. None past 200 m, nor in reflections: a flat 0.7.
- **Speed:** at 1280x720 the chase view checked ran at 19 to 24 fps with it, the TV view at 25 to 30.
  Under 30 the game itself runs slow.

## Step 10: the road's reflections

What's level and lit, the road mostly, reflects as rough, dry asphalt (`road_reflection`,
`course_lit.frag`; `--rt_road_reflections`, percent, 100).

- **Lamps and the cars' lights:** no ray can hit them, so it's worked out from their places
  (`road_lobe`, GGX, roughness `kRoadRough`), a shadow ray each. From low down it stretches toward the eye.
- **Signs, buildings, cars, the sky:** 12 rays spread every way as that roughness spreads them
  (0.45), so what's reflected is a soft patch of color, not an image, with no noise; more at
  shallow angles, none past 200 m. What they hit is lit by the lamps and signs at the first
  ray's hit only, for all of them.
- **Broken up by the road's picture:** times the square of how much brighter it is there than
  around (its mip 5), so the stones catch the light and the gaps don't.
- **How strong:** `kRoadReflections` (0.2) of that, by eye. A first version (roughness 0.25, 6 rays
  fanned upright, not broken up) looked wet to the user at 1 and still too reflective at 0.4.
- **Checked** in still frames, chase (tick 300) and TV (tick 240). Not checked: the tunnels, motion.
- **Speed:** at 1280x720, 15 to 19 fps in the chase view with the first version.

## Step 11: bounced light, and how many rays

**Bounced light** (`--rt_bounce`, percent, 100): step 9's rays now go 30 m (`kBounceReach`) and
give back the light on what they hit (`ambient_on`, `bounce_light`, `scene.glsl`), on the course
and the cars: the road lights the barriers, the walls and the ceiling.

- **The light where a ray lands:** the lamps' and the cars', each with its shadow (with
  `--rt_cheap_bounce` one shadow ray, to the one that lights it most, for all of them); the neon's with its own. A sign's isn't added: it lights things itself (step 8).
- **One bounce** by default (`--rt_bounces`, step 14). The rest is step 9's flat light on what's hit.
- **In place of** the tunnels' soft light (`kTunnelBounce`), which `--rt_bounce=0` brings back.

**Rays a pixel** (the first three 0 to 64): `--rt_around_rays` (1: sky and bounce on the course),
`--rt_car_around_rays` (2), `--rt_reflection_rays` (1: the road's), `--rt_shadow_rays` (4, 1 to 64: a lamp's soft
shadow near cars). Without the denoiser (step 12) the same directions for every pixel, so few rays show as steps, not grain.

- **Speed** at 1280x720, chase view: 8 fps with 12, 24, 12 and 4 rays; 15 to 16 with 6, 8, 6 and 4;
  21 to 27 with 2, 2, 1 and 1.
- **Checked** in still frames, chase (tick 300) and TV (tick 240). Not checked: tunnels, motion.

**In the launcher** each ray count and each light's strength has a slider, on a tab shown only
with this renderer ([settings.md](settings.md), "The settings window"), in Linux's window and Windows'.

## Step 12: the denoiser

`--rt_denoise` (on; a check box in the launcher): the sky's and the bounced light from a few random
rays a pixel, cleaned up. Ours: A-SVGF, written from the papers (Schied et al., 2017 and 2018), not
from Quake II RTX's code, which is GPL. `glsl/rt/denoise.comp`, `gpu/vulkan-rt/denoise.cpp`,
`RtScene::AddDenoiser`; before the frame's first pass, in a race whose course the lamps light.

1. **Rays:** one from the camera a pixel, then `--rt_around_rays` or `--rt_car_around_rays` random ones
   from what it hits. One pixel in 3 x 3 repeats the last frame's surface and random numbers: what
   differs is the light, not noise.
2. **Change:** those differences, smoothed (3 turns).
3. **Over time:** the last frames' light, followed by the camera's and each car part's move, dropped
   where the light changed or the surface isn't the same.
4. **Filter:** 5 turns of a widening one that stops at edges, looser where it's noisier.

- **Read by** `ambient_here` (`scene.glsl`) in the course's and the cars' shaders. Where no pixel around
  shows the surface drawn, up to 4 fixed rays from there.
- **Cars' parts** are matched with the last frame's by mesh and block, else the nearest.
- **Defaults** with it: 1 ray on the course, 2 on the cars. Without it 6 and 8 or more.
- **The neon in the bounced light** now has shadows: it shone through its car onto the road, and from
  there on the fences (the user saw it, and no longer does).
- **Checked:** chase, tick 300, still frames (no validation layer installed there). 14 to 18 fps there in most of the
  race, about as before: the reflections and the lamps' shadows still trace their own rays.
  In motion, an attract race in the chase view: the user says it looks good. Not checked: tunnels,
  other views and courses.
- **Not yet through it:** the lamps' shadows and the cars' and the glass's reflections. (The road's: step 13.)

## Step 13: the road's reflections through the denoiser

What the road reflects by rays (signs, buildings, cars, the sky) is the denoiser's second signal: a
layer of its own in its images (`signal` in `denoise.comp`), `--rt_reflection_rays` random rays (now 1;
without the denoiser 6 or more). The lamps' and the cars' lights' glints stay in the course's shader:
no ray can hit them.

- **Followed over time** by where the reflected thing seems to be, behind the road by 0.65 of its
  distance (the road is rough), then by the road itself. At most some 12 frames are kept (`0.08`).
- **The change's sample** takes the last frame's eye too, or a reflection would differ by the move.
- **How strong and how broken up** by the asphalt's texture is added after, in the course's shader.
- **Checked:** chase, tick 300, a still frame (no validation layer installed there). Not checked: motion.

**Full light by default, cheaper by choice** (the user's rule: a better GPU should get the better
light; speed doesn't decide defaults for now). Where a bounce lands every lamp and car's light has
its own shadow ray, and so has every lamp and sign on what the road reflects.
`--rt_cheap_bounce` and `--rt_cheap_reflections` (off; check boxes in the launcher) take one shadow
ray for all of them, the second without the signs' light.

## Step 14: how many bounces, the ambient shadows' strength, the road's reflections' resolution

Three sliders in the launcher, at what was there before by default.

- **`--rt_bounces`** (0 to 8, 1): `ambient_ray` goes on from where a ray lands, one random way, in
  place of the flat light there (`Hit::around`), which only the last bounce takes. 0: the sky's light
  with its shadows alone (what RTAO is), and the tunnels' soft light (`kTunnelBounce`). From the
  second bounce on a sign that's hit gives its light (what it lights at first is `signs_on`'s).
  In a still frame: 0 to 1 the barriers a third brighter, 1 to 3 another 4%.
- **`--rt_ambient_shadows`** (percent, 100): the light from around times how open a place is, to the
  power of the strength less 1; below 100% the light kept out is given back. How open: how far the
  rays go, up to 3 m (`kShadowReach`): the denoiser's third signal, only filtered when it's not 100%.
  (By how much light there is it did nothing: the bounced light fills the same places.) The user
  watched a race at 300%: fine.
- **`--rt_reflection_resolution`** (percent of each side, 100; 25 to 100, or 0): so many of the road's
  pixels of each 4 x 4 trace their reflection in a frame, by turns, with the denoiser; each counts
  more the fewer there are. 0: no road reflections at all, the lamps' glints neither, denoiser or not.
  Not looked at yet below 100%.

## Step 15: what's slow, and two more sliders

(Ideas for making it faster: `rt-speedup.md`.)

Measured at 1280x720 in the attract race's chase view (ticks 60 to 200, open road), with one thing off at a
time, of 66.3 ms a frame: the bounced light 21.5 ms, the signs' light 6, the road's reflections 5,
the lamps' soft shadows near cars (1 ray for 4) 5, the cars' reflections 3. Not measured in a tunnel,
where the user saw it slowest.

- **`--rt_bounce_resolution`** (percent of each side, 100; 25 to 100): so many pixels of each 4 x 4 trace
  the bounced light and the sky's in a frame, by turns, with the denoiser. At 50%: 58.1 ms for 63.9. A
  still frame at 50% (before the packing) looked the same; not looked at in motion.
- **Packed:** the pixels that trace are a dispatch of their own (`STEP` 4 in `denoise.comp`), next to each
  other. Spread over the picture they saved nothing: the GPU waits for the slowest of a block. The
  road's reflections' resolution goes the same way.
- **`--rt_lamp_limit`** (0, all; 1 to 30): only the lamps that light a place most have shadow rays, the
  others count as shadowed as those are on average. On the course, the cars and the road's glints.
  At 5 it gained nothing on open road; not tried in a tunnel.
- **`--rt_light_distance`** (meters, 0: all): street and tunnel lamps farther than this from the camera
  are left out of the frame's table, for the course and the cars, and fade over the last quarter before
  it (`LampShown`). Signs and the cars' lights stay. Past it the course has no lamp light and its baked
  light isn't brought back, so it's darker. An experiment, its look not judged by
  the user yet. In one attract race (1080p, one run each) 300 m left 59 of 388 lamps and gained nothing;
  100 m left 26, was some 2 to 5% faster, and darkened the far road and walls a little.
- **Where the denoiser has no such surface** (badges, stickers, edges: 0.5% of the picture) a pixel now
  takes the light of what it's nearly on, before rays of its own. Without those pixels' rays at
  all the frame took 56.1 ms, but this change gained nothing measurable: which of them cost it isn't known.
- **Where the rest of the bounced light's time goes** isn't known either: no bounces took 44.4 ms.

**Tunnels** were measured with `--rt_cost_test --log_gpu_frame_time` (in races, one effect turned down
or off at a time, 4 seconds each, logged as "rt cost test: ..."), at 1280x720 with FSR's quality
setting, staying in one tunnel: everything 51 to 56 ms a frame; 5 lamps checked for shadows 30; no
sky or bounce rays 33; no bounced light 37; one shadow ray a lamp 46; no road reflections 54; no signs
54. So the lamps' shadow rays are most of it, and `--rt_lamp_limit` is the way to a faster tunnel (off
by default; how it looks there at 5 or 10 hasn't been judged).

## Step 16: the cars reflect the scenery

**`--rt_reflect_scenery`** (off; "Cars reflect scenery" in the launcher): the cars' paint and windows
reflect the far buildings and the sky that are really there, where the game's picture of the
surroundings took over past `--rt_distance`. It's only a longer reach for the cars' rays
(`kSceneryReach`, past the sky's dome), so the shaders are the same. The wing mirrors keep
`--rt_distance` and the rear-view camera's picture past it. Off by default: it makes the cars
visibly shinier, and the user likes the look without it. Checked in one still frame of the
attract race (no validation layer installed there): the skyline shows on the boot lid and the bumper, the sky in the
rear window. Not timed, and not looked at in motion.

## Step 17: upscaling (FSR 3.1)

**`--upscaler=fsr`** (off) and **`--upscaler_quality`** (native 100%, quality 67%, balanced 59%,
performance 50%, ultra_performance 33% of each side): the 3D view of races and
parking areas is drawn smaller and AMD's FSR 3.1.4 makes it the
frame's size. The HUD and menus are always drawn at full size. In those alone: elsewhere, or with
FSR failing, a smaller view is stretched. No game code knows of it.

- **The smaller view** (`Passes::State`, `native/passes.cpp`): the 3D view's targets
  (`RtScene::IsMainView`) get their own scale (`view_scale`) and one sample. The upscaling is at the resolve that already
  copied that view into the frame (`UpscaleInto`). A parking area's view goes to a texture that's then
  drawn into the frame, so it's upscaled at that copy, into a full-size target of its own (`GetTarget`'s
  `upscaled`). A race copies its view to textures too, before it's finished: those copies aren't
  upscaled. FSR must run once a frame (three times over, it moved its history three times).
- **The shift:** each frame the view moves by part of a pixel (Halton's sequence): the viewport moves,
  and the rays' matrices move with it (`RtScene::Shift`), so the denoiser and the upscaler agree.
- **Motion** (`glsl/rt/motion.comp`, `RtScene::AddMotion`): each pixel's place on the screen and its depth, put
  through one matrix from this frame's camera to the last one's; on a car, a ray says which part it is, and the part's
  own move is added. `--upscaler_debug` shows it. The matrix is made in doubles, and what's still must
  come out as exactly 0: by way of world places in floats, kilometers from the middle, each pixel moved a
  little at random, and FSR smeared a parking area's still view (its near distance, 1 cm, makes the
  rounding worse).
- **The depth:** far is 0 and near 1 in the game's depth image. FSR's shaders are compiled for the usual
  way round, so `motion.comp` writes its copy turned (1 - depth); the motion uses it as it is. (Turning it
  there too put every pixel 14 cm from the camera: smearing whenever the camera shook.)
- **FSR** (`gpu/vulkan-rt/upscale.cpp`): `Backend::Upscale` takes color, depth, motion and the shift,
  all another upscaler would need. `fsr/compat.h` and `fsr/glue.cpp` stand in for what the SDK's Windows
  build gives it, and get round two crashes: it calls functions of extensions we don't turn on (we
  report one extension), and one of its structures asks for more alignment than its memory has.
  `compat.h` also gives it the float `abs()` it means: with C's, for whole numbers, its Lanczos table was
  wrong, each frame blurred the last one a little, and any still view went soft.
- **Cuts:** FSR starts afresh when the camera jumps 30 m or turns by more than 45 degrees in a frame
  (looking back did the second, and the forward view smeared into it), and what was behind the camera a
  frame ago has no history. `--attract_look_back=<step>` holds the look-back in attract races to check it.
- **No sharper textures:** AMD advises picking sharper texture levels. Here that made moire on the
  course's mesh walls (faintly at half a level), so it isn't done.

Checked in stills of the attract race at 1280x720 and 2560x1440 (no validation layer installed there, so our Vulkan use is unchecked). At 720p (from
848x477) small text is rough; at 1440p (from 1712x963) it's clear. Not done: the mask for
see-through things (smoke, light trails), which may leave trails. Not looked at: the other qualities,
the garage and menus.

## Step 18: the parking areas

The career's parking areas are ray traced as a race is. Which scene it is comes from the game's own
state, a global anything can read (`game_state::g_state`, `src/game_state/`): the mode (1 a race, 5 a
parking area), which area (1 to 6) and the 3D view's color and depth surfaces, set in the tick the game
enters a mode. `RtScene::BeginPacket` reads it once a frame, and `IsMainView` compares surfaces. (The
render thread is a frame behind the game, so a mode's last frame may be drawn with the next one's.)
The garage is step 19; the other menus aren't ray traced.

A parking area's near distance is 1 cm. The denoiser's and the lamp shadows' camera rays are aimed by
a point at the far distance (depth 0): by one near the eye, the rounding gave neighboring pixels the
same ray, and blocky patches round the cars.

**Their lights** are all in `src/native/rt_parking_areas.cpp`, an entry an area:

- **Tatsumi, Yoyogi:** the light files' lamps, as on the course.
- **Shibaura:** the same, at half: they're tunnel lamps, low and a few meters apart.
- **Shiodome, Kyobashi** (one garage) **and Shibuya:** their light files have none, so without
  this they're drawn with the baked light. A lamp goes under each lit ceiling panel of the
  scenery (white vertices, flat, facing down, 0.2 to 3 m2: 20 in Shiodome, 6 in Shibuya),
  and more are listed where the scenery has none lit: Shiodome's elevator hall (3) and over
  Shibuya's rows of cars (14). The listed places and all brightnesses are by eye.

Seen in stills of all six (`--parking_area`, `testing.md`) from the menu's first camera,
at 1280x720 without MSAA: Shiodome, Kyobashi and Shibuya held 30 fps, Yoyogi 18, Tatsumi 12,
Shibaura 11. With FSR (quality, 2560x1440) Tatsumi alone was looked at since its motion was
made exact: about 9 fps, 5 without. Not looked at: the other pages' cameras, and the opponents' own lights (none
were on).

## Step 19: the garage

The career's garage (mode 2) is one car before a flat picture: the backdrop's two sprites are drawn
into the 3D view first, then the car upside down (its places as they are, its camera mirrored), then
the car. No scenery, no light files; four spots and three directional lights, without shadows on the
floor. What's particular to it is all in `src/native/rt_garage.cpp`:

- **The camera:** there are no course draws to take it from. The view and the eye are in the cars'
  lights' block; the projection is a part's matrix without the view and the part's place, kept while
  it's the same but for rounding, so a still camera is exactly still (FSR).
- **The lamps:** four listed ones, by eye, lit through the same code as the street lamps (which
  leaves the game's own spots and directional lights out).
- **The floor** (`glsl/rt/garage_floor.frag`): level at the wheels' height, drawn over the backdrop
  before the car, fading into it. 16 rays reflect the car, a little blurred; the lamps light it with
  the car's soft shadows. It writes its depth, for FSR's motion. See-through parts (the windows)
  aren't in the reflection: they aren't in the rays' scene.
- **The car upside down** isn't drawn (`RtScene::LeftOut`).
- **The neon** (step 4) lights the floor too. The garage's copies of its shapes have no normals,
  which `FindStrips` allows for; the game's own flat glow is under our floor.
- **A rival not met yet** is shown black: the game sets all its garage's lights to 0
  (`GarageStage::SetDark`), and then ours are off too (`RtScene::GarageLightsOff`). The paint still
  reflects the studio's picture (the user's call).

FSR upscales it as a parking area's view; the backdrop counts as still (`motion.comp`). What the paint
reflects is the game's picture of a studio, as before.

Seen in one still (`--garage`, 2560x1440, FSR quality): it held the 30 fps cap. Not checked: the
car shop, the opened doors, other cars, and a moving camera.

**Time Attack's and Free Run's menus** (modes 6 and 7) are the same stage (`GarageStage::Draw`), so all of
this applies to them as it is. Seen in a still each (`--car_stand=6` and `7`, 1920x1080, FSR quality), at
the 30 fps cap.

## Step 20: the settings over the game

F1 (`hotkeys.rt_panel`) opens a panel to change the ray tracing settings while the game runs
(`src/gpu/vulkan-rt/panel.cpp`, Dear ImGui, the `thirdparty/imgui` submodule). `--rt_panel=true` opens it from
the start.

- **What's in it:** the launcher's Ray tracing tab, from the same lists (`launcher/settings.h`), the frame rate
  and the GPU's time a frame, and switches for single effects in a closed Debugging section.
- **How a change gets there:** it writes the flag (`base::flags::Find`), which the renderer reads again every
  frame. The upscaler and its quality too (`Passes::State::FollowUpscalerSettings`): another choice drops the
  3D view's targets, which are made again at the new size, and FSR and the denoiser start afresh.
  `--upscaler_test` changes them every 3 seconds.
- **Save** writes `itc.toml` as the launcher does (`launcher::ConfigFile`); without it changes last until you
  quit. The debugging switches are never saved.
- **Input:** it's used with the mouse alone, so the keyboard and the pad still drive. `--capture_mouse` is let go
  of while it's open. The events are queued on SDL's thread and read on the render thread.
- **Drawing:** in `Backend::EndFrame`, on the window's image after the picture is copied there. So it's at the
  window's resolution whatever the upscaler does, and in no frame dump.
- Built only with `ITC_ENHANCED_RENDERING`.

## Step 21: the shaders compiled in the background

The ray traced shaders take up to seconds each to compile the first time; done while drawing, a first race
froze for up to 23 s. Now `Compiles` (`src/gpu/vulkan-rt/compiles.cpp`) compiles them on up to 8 threads (half the
processor's): the course's and cars', the lamps' shadows', the garage's floor and the denoiser's.

- **Until one is ready** its draws aren't made (`GetPipeline` gives null), so parts of the course and cars are
  missing, and with the denoiser's missing the light isn't smoothed. The game goes on meanwhile.
- **"Compiling shaders: n left"** shows in the corner, or in the settings panel, once it has taken 0.3 s.
- `cache/pipelines_rt.bin` is saved once none are left, so a quit before that compiles them again.
- **To test a first launch:** move that file away and give the driver an empty cache of its own
  (`MESA_SHADER_CACHE_DIR` with Mesa).
- The game's own shaders and FSR's are still compiled as they're first used: they're quick.

## Step 22: variable rate shading

**`--rt_vrs`** (off) and **`--rt_vrs_strength`** (percent, 100; 50 to 1000), under "Tweaks" in the panel and the
launcher: the course's and the cars' pixel shaders run once for 2 or 4 pixels, their rays with them, where the last
frame's picture had little contrast or moved fast. Depth and edges stay at every pixel. `--rt_vrs_debug` shows it in a
corner: red each pixel, yellow 2 at once, green 4.

- **The rates** (`glsl/rt/rates.comp`, `gpu/vulkan-rt/rates.cpp`): made once the 3D view is finished, from its picture
  and FSR's motion, for the next frame, whose passes of that size have them as their shading rate attachment
  (`BeginPass`). A tile is 8 or 16 pixels, the smallest the GPU has. After a cut everything is at full rate.
- **AMD FidelityFX Variable Shading's method**, not its shader: theirs, for tiles of 8 pixels, mixes the samples of 4
  tiles. 100% is their sample's cutoff (0.015) and motion factor (0.01).
- **Always at full rate:** what has holes (`ShaderDesc::coarse` isn't set) or is see-through. Leaves' edges were
  blocky, and stickers on windows, which are judged by the motion of what's behind them.
- **It needs the upscaler on** (native is enough): motion is only worked out for it. Without, only contrast counts, and
  the road's texture has too much: 0.4% fewer pixels shaded. Parking areas and the garage have no rates at all then.
- **Not touched:** the bounced light, the sky's and the road's reflections, which the denoiser traces.
- **Needs** `VK_KHR_fragment_shading_rate` with attachments; without it the setting does nothing (the log says so).
- **Checked:** stills of attract races, chase view. No validation layer installed there. Gains: `rt-speedup.md`.

## Later steps

- **Speed:** many rays a pixel now (lamps, signs, this).
- Glowing shapes for the lamps in reflections were dropped (the user's call): the lamps'
  highlights take their place.

4. **Reflections on the road** and the course's own `ENV_CUBE` materials. The
   road isn't shiny in the game, so this changes its look: the user's call.
5. **Bounced light.** Only if still wanted. It's noisy and needs a denoiser,
   which is a large piece of work.

## What was checked (step B)

Logged with `--log_rt_scene` (`native/rt_checks.*`, only with this renderer) in
one 40 s attract race, 2026-12-22, at 1280x720. It only counts and asks the
driver for sizes: nothing is built or traced. The menus and garage weren't
looked at.

**What the cars reflect.** Every car material that reflects takes pass 4's
picture (256x256); none named a texture of its own. By program, draws a frame in
the main view:

| Program | Kind | Draws | Strength (`MatParam.y`) |
|---|---|---|---|
| `car_ps_17` | sphere | 18-22 | 0.15-0.5 |
| `car_ps_27` | sphere | 8 | 1.2 |
| `car_ps_29` | sphere | 12-21 | 0.15-0.9 |
| `car_ps_30` | sphere | 4-6 | 0.25-7 |
| `car_ps_18` | cube | 1-2 | 0.58-1 |

- `car_ps_18` asks for a cube, and in races pass 4 draws one flat picture
  (`CameraPasses::Mode(1)` 0; cube faces only in mode 1). A flat picture can't be
  bound as a cube, so every renderer gives it black: these parts reflect nothing
  in races. Rays would give them a reflection the game doesn't show: the user's
  call at step E.
- The course's own `ENV_CUBE` materials (24-30 draws) read a fixed DXT1 cube, not
  pass 4's.

**Brightness.** Pass 4's picture is 10-bit, 0 to 1, resolved with no exponent
bias, and the course's shaders have no factor for it, so it's on the main view's
scale with everything above 1 cut off. A hit's color has to be clamped to 0-1
before the strength, or a bright sign would be far brighter by ray (strengths go
up to 7).

**No cars in pass 4.** Cars are drawn only in the main view and one 1024x1024
shadow pass, so today's reflections never show another car. With rays they will.

**Sizes** (structures before compacting, as the driver gives them):

| | Meshes | Geometries | Not opaque | Triangles | Structures |
|---|---|---|---|---|---|
| Course, main view's in a frame | 25-57 | 256-459 | 91-165 | 218,000-359,000 | 35-57 MB |
| Course, all drawn and still loaded | 60-62 | 404-466 | 138-170 | 327,000-376,000 | 52-60 MB |
| Car parts, main view's in a frame | 45-70 | 71-102 | 18-33 | 44,000-57,000 | 7-9 MB |
| Car parts, all drawn and still loaded | 73-127 | 105-172 | 36-69 | 57,000-81,000 | 9-13 MB |

The largest shape has 43,039 triangles and needs 5.3 MB of scratch. "Not opaque"
is an alpha test or a blend. Geometries are the draws' (merged groups), fewer
than one a material.

**Skinned car shapes:** none in the race's main view, so they can wait.

**Other passes that draw cars:** the mirror wasn't on in this race. The main view
alone at first, as planned.

## Order of work

Each step ends with a build, an attract race and a commit.

| | What | Done when |
|---|---|---|
| A (done) | The copy, chosen with `renderer = "vulkan-rt"`, nothing new in it | its frame dump is the same as Vulkan's at the same tick (tick 300: all 21 images identical in 3 runs of 4, the fourth 0.6% of the shown pixels off by more than 1/255; plain Vulkan has since given the same difference, so it isn't the copy's) |
| B (done) | The device's extensions and features; the checks above logged | it starts here, and names what's missing on a GPU without them |
| C (done) | BLASes and the TLAS | a debug view (`--rt_debug`) of each pixel's camera ray lines up with the drawn frame |
| D (done) | The geometry table and hit shading | the same view in color looks like the course and cars |
| E (built) | The cars' reflections | the user likes how they look, and the GPU's time is measured |
| G (built) | The street lamps on the cars | the user likes how they look |
| H (built) | The cars' shadows from the lamps on the road | the user likes how they look |
| J (done) | The neon as a traced light | it lights the road and the car |
| I (done) | The cars' headlights, tail and brake lights traced | they light the road and the other cars |
| K (built) | The wing mirrors' glass traced | the user likes how they look |
| L (built) | The street lamps light the course, its baked light skipped | the user likes how it looks |
| M (built) | The signs as lights, the buildings' glass and the sky in the rays' scene | the user likes how it looks |
| N (built) | The light from the sky and the city | the user likes how it looks |
| O (built) | The road's reflections | the user likes how they look |
| P (built) | Bounced light, the ray counts as settings | the user likes how it looks |
| Q (built) | The denoiser (A-SVGF) for the sky's and the bounced light | the user likes how it looks in motion |
| W (built) | The parking areas | all six look right in stills |
| V (built) | Upscaling: FSR 3.1 | the user likes how it looks in motion |
| U (built) | The cars reflect the far scenery and the sky (a setting, off) | built |
| T (built) | The bounced light's resolution, a limit on the lamps checked | built |
| S (built) | The bounce count, the ambient shadows' strength, the road's reflections' resolution | built |
| R (built) | The road's reflections through it; the cheaper light as settings | the user likes how it looks in motion |
| X (built) | Variable rate shading (a setting, off) | built |
| F | Settings, `itc.toml`, `itcconfig`, these docs | players can turn it on and set it |
| Last | The Windows build, once the rest is done | it runs there |

C and D come before E on purpose: a wrong scene is easy to see in a full-screen
view and hard to see in a car door.

**Validation:** `--native_renderer_validation` checks our Vulkan calls (it needs the `VK_LAYER_KHRONOS_validation` layer installed; the log
says "validation layer not installed" without it. Its messages go into our log as
"Vulkan validation: ...", not tried with the layer yet). The shaders' loops are bounded, every ray has a
finite length, and a mesh with a position that isn't finite is left out.

**Measuring:** `--log_gpu_frame_time`, uncapped, alternating runs against
`renderer = "vulkan"` ([testing.md](testing.md)). No targets are set before E's
first numbers.
