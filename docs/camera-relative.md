# Possible plan: the renderer only gets camera-relative positions

**Status: built in all three renderers. The enhanced renderer (`vulkan-enhanced`) draws everything so and answers yes; steady in play 9.8 km from the map's middle, with FSR and without. The ray tracing one (`vulkan-rt`) does too, looks good in play as far out, with FSR and the denoiser. The VR one (`vulkan-vr`) does too, looks good in a headset as far out. The list of positions is [camera-relative-inventory.md](camera-relative-inventory.md)** (worked out with the user 2026-12-24). This is what engines usually do
with big maps (camera-relative rendering). **Only for the enhanced, VR and ray tracing renderers**: the original ones
(`vulkan`, `d3d11`, `d3d9`) stay as they are, as the course's shaders have to change for it. It's meant to fix the cockpit's judder far from the map's origin
([known-issues.md](known-issues.md)) at its source, for the picture and for what's worked out from it.

## Why

A float world position steps by about 0.5 mm from 4 km from the map's origin and 1 mm from 8 km. The rounding
comes in at three places, the first two before the renderer:

1. **The physics** stores the car's position. Harmless alone: the whole car is off by the same amount.
2. **The camera** stores its position. The game knows the eye's place in the car exactly, then adds the car's
   world position and rounds. The car and the eye round apart, so the distance between them jumps.
3. **The matrices** (world x view-projection, on the CPU, in the game's draw code): two huge numbers that
   nearly cancel.

Then whatever compares frames (FSR's motion, for one) works from the rounded world positions and brings the
error back, however precisely the picture was drawn. So the renderer's own math can't fix it: the unrounded
values have to come from where the camera is placed.

Moving the world's origin in the game itself was considered and turned down: the course, its collision, the
physics, the AI's routes, zones, cameras, trails and replays all keep absolute positions, and every one
would have to move at the same instant. The physics doesn't need it, as far as tested: in a unit test (a made-up
car on flat ground) the idle shake was the same at 0 and 14 km.

## The design

1. The game keeps its world positions as they are: physics, AI, zones, sound.
2. Each frame everything drawn gets a position relative to the camera, worked out once from the **unrounded**
   camera (the car's position, plus the eye's offset from it, which the cockpit camera's update,
   `View1Update` in `camera_modes/chase.cpp`, has before it adds the two and rounds).
3. The renderer gets only that set, never a world position. Something missed then shows at once as drawn in
   the wrong place, not as a faint judder at 9 km.
4. Movement is this frame's camera-relative place against the last one's, for everything. The dash, still
   relative to the camera, hasn't moved; the road has moved back by as much as the camera went forward.

The course's vertices stay as they are, in the world: the course gets one offset, the map's origin from the camera.

## Step 1: find every world position in a frame

First, with no code changed: list **every place where a world position in a frame is generated**, followed
from there to where the renderer reads it. For each one:

| Column | What |
|---|---|
| Generated | The function and file that first makes it (the physics, a camera, an effect), not the one that passes it on |
| Rounded | Where it's first stored as a float, and whether an unrounded value exists there |
| Handed over | The block, vertex, matrix or packet field that carries it |
| Read by | Shaders, and CPU code on the render thread (the upscalers' motion, the ray tracing scene, lamps, VR) |
| Kept | Whether it's cached over frames, or compared with the last frame |

Matrices count when they hold a position: a view, a view-projection, a shadow matrix, and their inverses.
The list is done when every block and vertex layout in `src/draws/` and every field of `draws::Packet` has been
gone through and is either in it or noted as having no world position.

### Where to start

Found by a search on 2026-12-24, by where they're **handed over**. Where each is generated is still to be
traced, and the list isn't complete.

| Handed over | What | Where |
|---|---|---|
| Course pass block | View-projection, view, eye | `draws/course.h` (`kViewProjection`, `kView`, `kEye`), filled in `draws/course_frame.cpp` |
| Course vertices | The course's own places, in the world | `draws/course_meshes.cpp` |
| Course lights block | To be read: the lights' positions, shadow matrix | `draws/course_frame.cpp` |
| Car scene block | View, eye, shadow matrix, lights | `draws/cars/car.h` (`kView`, `kEye`, `kShadowMatrix`) |
| Car object block | World x view-projection, world | `draws/cars/car.h` (`kWvp`, `kWorld`), from `Model::Draw` (`car_draw/car_draw.cpp`) |
| Shadows and velocity blocks | World x view-projection, the last frame's view-projection | `draws/shadows/contract.h` |
| Sprites and light trails | Eye; vertices made each frame | `draws/sprites/` |
| `Packet::car_lights` | Each lamp's position and its car's | `draws/draws.h` (`CarLight`) |
| `Packet::vr` | The eyes' places in the world | `vr/vr.h` (`View::eye_places`) |

Worked out or kept on the render thread, from the above:

| What | Where |
|---|---|
| Street lamps, beams, their shadows, headlights | `native/lamp_*`, `native/headlights.*` |
| The ray tracing scene: instances, lamps, neon, signs | `native/rt_scene.*` |
| The last frame's: cameras, parts, reflections' picture | `last_*`, `motion_*` in `rt_scene.h`; `last_*`, `kept_*` in `upscale_scene.h` |
| The denoiser's and FSR's history | `glsl/rt/denoise.comp`, `glsl/rt/motion.comp`, `glsl/enhanced/motion.glsl` |

And where the camera itself is made: `camera_modes/` (each mode's update), then `CameraPass::Update`
(`cameras/cameras.cpp`) for every pass, the rear-view mirror's and the reflections' among them.

## Step 2: the shim

In short: each object gets a second, camera-relative matrix (its world position minus the camera's), and the camera a
second one at 0, 0, 0 with the same turn and projection. Those are what's drawn with.

**The rule for everything: the world value is never changed.** The camera-relative one is a separate value beside it,
returned by the shared function, which never writes over what it's given, and used only for drawing, when the
renderer supports precise vertices. When it doesn't, the second values are neither made nor used.

| What | World value, kept | Camera-relative one, for drawing |
|---|---|---|
| Camera | its place and matrices: sound, map areas, culling | a second set, the main one at 0, 0, 0 |
| Cars | the draw block's matrix | a second matrix a car |
| Lights | the 8 positions | a second 8 |
| Shadows, headlight projectors | the game's matrices | a second set, made from the relative places |
| Effects | their stored places | made when they're recorded |
| Course, light glows | the vertices on the GPU | worked out in the shader |

One shared piece of code that every world matrix and position goes through on its way to the renderer, put at
the places step 1 finds. It takes the world's and gives the camera-relative one.

- **Once an object, before its parts are placed.** A car's relative matrix is made once a frame, and its wheels,
  seats, dash and needles are placed from it. Making it in each draw is too late: a part with a
  matrix of its own (a needle, a seat) has by then been placed in the world, and rounded.
- **Before the matrices are multiplied.** The game's draw code multiplies a part's world matrix by the
  view-projection on the CPU, and the renderer gets the product, with the rounding already in it. So the shim
  takes the world matrix first; the product is then made with a view-projection without a translation.
- **Positions as well as matrices:** lamps, headlights, the eye, the light trails' vertices.
- **The player's car gets the exact gap** between it and the camera, unrounded (from `View1Update`, above; the direction it looks in too).
  Subtracting the rounded camera from the rounded car would keep the judder. Everything else just has the
  camera's position subtracted.
- **The course** is placed by its one matrix, once a camera. Its vertices aren't rewritten; their own rounding is
  the same every frame, so it doesn't judder. Its collision is the game's and stays in the world.

Where it goes, as far as known:

- **The cars:** two matrices each. The world one (the draw block's, `block + 16`) is never changed; one function
  makes the camera-relative one from it, once a frame, kept beside it. The code that draws a car asks for the matrix
  to draw with: the relative one when the renderer supports precise vertices, else the world one. What needs the
  world (the search for the street lamps near a car, `CarLighting::Gather`; the cull by the player's height; the
  race overlays, which compare it with the physics' to find a car's model) goes on reading the world one. Every
  place that places a part has to ask (the inventory's list of parts); one that's missed draws its part kilometers
  away, so it shows. Not in `Model::Draw`, which gets each part's matrix already made.
  Turned down: swapping the block's own matrix while the cars are drawn and putting it back after. Fewer places
  change, but what needs the world one would silently get the wrong one.
- **The course's pass block, the lights, the shadows' matrices and the effects:** a place each, see the inventory.

### The camera

Built: `cameras/precise_places.h`. A camera mode places its eye and target by putting an offset through the car's
matrix, and stores floats. Beside each stored point the mode **notes** the same point worked out in doubles
(`NoteTransformed`, `Note`); the stored one isn't touched. The notes are found again by the stored floats, so a point
the game copies on (to the viewport's entries, the camera passes, back from last tick's passes) still finds its
unrounded one. A note further from its stored point than rounding puts it is refused.

- `Main()`: the main camera's (pass 0's) unrounded place, taken at the end of its update.
- `RelativeView(pass)`: a pass's second view and view-projection, measured from it. The direction is the unrounded one
  when both its eye and target were noted, else the game's.
- Noted: the cockpit, in-car and chase views, their shake and pull back, the intro and cutscene shots placed by a car,
  the look point (the reflections' camera) and the mirror. Not: the TV cameras (only world positions exist), the
  chase camera's one-frame move when its state is set.
- VR's head (`FollowHead`, `camera_modes/chase.cpp`): its move is added to the unrounded eye as to the stored one, and
  noted; the ways the camera looks, which the head's turn starts from, are the unrounded ones with the setting on. The
  eyes' places (`vr::View::eye_places`) and the reflections' axes are taken from the views the frame is drawn with, and
  `vr::SeesAround` knows the reflections' pass by either of its matrices. An eye's own matrix works on clip space, so
  it needs nothing, and the shaders with a second version get it added as the others do (`gpu/vulkan-vr/eye_matrix.cpp`).
  Checked against the build before: off, the same picture bit for bit; on, the same to the eye, looking ahead, 60 degrees
  right and leaned with the garage's interior, and 35 left with the lamps' light and full reflections; the garage too.
- Without a renderer that supports precise vertices nothing is noted. `--log_precise_camera=true` does it anyway, compares
  the second cameras with the game's and logs the differences every 5 s: at 2.3 km from the middle they're off by
  up to about 0.5 mm and 0.17 mrad, the rounding expected there.

### The cars

Built. A car's struct (`SceneModel`) holds its world `matrix`, a `relative_matrix` measured from the main camera, and
`active_matrix`, the address of the one to draw with. `car_draw::SetActiveMatrix` sets it at the start of each car's
draw: the world one when the renderer's answer is no, else the relative one, filled there.

- **The car drawing code** (`car_draw/`: body, parts, wheels, lamps, interior, needles) reads `ActiveMatrix(block)`,
  always with its partner, `cameras::precise::ActiveViewProjection(pass)` (`ActiveView`, `ActiveEye` for the lamps'
  glows, which face the eye). One without the other puts the thing drawn off the screen or in the wrong place.
- **The interior's accessory** (`accessories::Draw`) hangs at a point of the car, noted unrounded when it's placed
  (`ModelUpdate`), and makes its own matrix from the camera.
- **A pass given another view-projection** after its update (the car shadows') has that one moved to the main camera.
- **Still on the world matrix on purpose:** what asks where the car is (lighting's gather, culling, the overlays,
  accessory anchors), the garage's floor, and the lamp grid's data.
- **Not yet:** the course's own blocks (its lights, projectors, headlight masks and `ProjectionPos.w`): they switch with
  its shaders. Course models drawn with the cars' programs still get a world matrix but the relative eye and lights.
- **The setting** "Enhanced vertex precision" (`precise_vertices`, on by default; the enhanced renderer's tab in the
  launcher and its F1 panel) turns it off and on in play. `draws::HandOver` takes it between two frames, so a frame is
  measured from one place throughout. `Supported()` is the renderer's answer and picks its shaders once;
  `PreciseVertices()` is that and the setting, for the game's side. Off, the shaders take 0, 0, 0 off each vertex and
  the unrounded notes are still made, so the next frame can switch back.
- **The compat and 32-bit builds have none of it** (`ITC_ENHANCED_RENDERING` off): `PreciseVertices()` is a constant
  false, `cameras::precise` answers with the game's own values and `ActiveMatrix` is the block's world matrix. Only the
  scene model's three unused fields' 68 bytes are left (the schema has no conditions).
- `--force_precise_vertices=true` (a debug flag) treats the answer as yes on any renderer, to test the game's side: the
  cars should look the same but for their edges, in a race and in the garage.

### The cars' lights and shadows

Built. The game's own values stay in the world; the second ones are made where they're handed over.

- **The cars' scene block** (`SceneLightsValues`, `ObjectValues`, `scenery_lists/model_draws.cpp`): the view, the eye
  (unrounded when noted) and the 8 light positions, measured from the main camera. The block's cache also compares the
  camera's place.
- **Shadow map and headlight matrices** (`car_scene_draw/scene_draw.cpp`, `StoreProjector`): the pass keeps the world one
  and `cameras::precise::SetRelativeViewProjection` its partner, built again from relative places by the same code.
  `TextureProjectionFit` takes the relative view, with its two heights less the camera's.
- **Shadows cast by street lamps** (`CarLightingGather`): `MatrixShadow` gets the lamp and the car from the camera. The
  search for the lamps stays in the world.
- **The garage:** the mirrored car needs nothing of its own (pass 0's mirrored view-projection is moved to the camera);
  the floor is placed at 0 less the camera (`FloorDraw`).

### The effects

Built. Smoke, sparks, the skid and red light trails, light sprites and the marker above opponents keep their places in
the world, some for hundreds of ticks. They all reach the renderer through `sprites/world_sprites.cpp`: `OurVertex`
measures each finished corner from the main camera, `SubmitOurs` draws with the pass's relative view-projection. Their
order in the layer still comes from the world one.

The corners are worked out in the world first, so each keeps up to one rounding of it (about 0.5 mm at 9 km), as the
stored places themselves do. Turned down for that: subtracting in each of the seven recorders, before the corners.

Checked over attract races, 2.8 km out, with and without `--delta_time`: each corner on the screen against the world's
way, on average within 0.03 pixels, at worst about 1 (corners about a meter from the camera). Which effects were drawn
wasn't identified, beyond two kinds drawn all the time and light sprites; sparks need a collision.

Not switched: the game's own velocity pass (the original motion blur's), whose vertices and both view-projections
stay in the world.

### The course and the lamps

Built. The course's vertices and the lamps' glows are stored on the GPU in the world, so their vertex shaders take the
camera's place off.

- **The shaders** (`native/generated_camera_relative.h`, compiled by hand from the plain ones' sources with
  `-DCAMERA_RELATIVE`): picked where the plain ones are (`scene_programs.cpp`, `scene/sprites.cpp`, `lamp_light.cpp`,
  `lamp_beams.cpp`). The pixel shaders are the same ones.
- **The camera's place** is two floats a coordinate, the nearest one and the rest (`camera_relative::Split`): in y, z, w
  of the course's pass block's `kFlags` and `kColorScale`. The glows' block has room for the first alone, so the rest of
  that block is measured from the rounded place.
- **The course's blocks** (`draws/course_frame.cpp`, `OnPass`): view-projection, view, eye and lights are the relative
  ones. The world's view-projection is kept beside them, as the game's draws are recognized by it. Projections no pass
  sets again in a frame are moved to that frame's camera (`HandOver`).
- **Projections** (`scene_draw.cpp`, `course_scenery/headlights.cpp`): the relative partners, and `ProjectionPos`'s
  height less the camera's.
- **Models with a world matrix of their own** (the point lists, the sky, the minimap's map; `RelativeOf`,
  `model_draws.cpp`): the matrix and the pass's view-projection as their relative partners; nothing left for the shader to
  take off, except from a model that is in the world.
- **The render thread** gets the camera's place with each frame (`Packet::from`). The lamps' lists, their grid and the
  course's shadow maps stay in the world; what's written for the shaders each frame has it taken off. The cars' lights
  (`car_lights.cpp`) come relative.
- **What's kept from the last frame** (`UpscaleScene::MeasureFrom`: its camera, parts, reflections) is moved to this
  frame's camera at the frame's start, so what compares the two didn't have to change. FSR's motion and the per-object
  blur go through it too.

Checked at 2 km from the middle: plain Vulkan's pictures and digest the same as before; with `--force_precise_vertices`
and with the enhanced renderer (lamp light, beams, headlights, reflections; no FSR) the same picture but for a shift of up
to 0.13 pixels, which is what the game's rounded camera is off by there (0.14 mrad, `--log_precise_camera`). In play at
9.8 km from the middle (FSR off): the cockpit and needles steady, shadows, headlights and minimap in place.

## Step 3: what compares two frames

In the enhanced renderer: built (`UpscaleScene::MeasureFrom`, above). In play with FSR, 8 to 10 km from the
middle: the dials, the needles and the car steady. Checked 2 km out, each frame's motion against the one from the world's places: the camera's within 0.02 pixels as a rule
(at most 0.5) of some 22; the parts' within 0.14 in the outside view, and in the cockpit, 0.3 m from the eye, off by a
fraction of a millimeter (at most 2 mm, 6.6 pixels), about what the world's rounding gives. The per-object blur looks the
same. A part whose place changed by less than 0.1 mm in a frame counts as still, as last frame's is rounded twice.

In the ray tracing renderer: built (`RtScene::MeasureFrom`, `native/rt_scene.cpp`), the same way: the last frame's cameras
and parts are moved to be measured from this frame's camera, so the denoiser's and the motion's shaders are as they were.
What's made once stays in the world: the course's shapes for the rays (each one's instance is moved by the camera's place,
nothing rebuilt), the lamps and the signs (chosen in the world, `Measured` as they're written for the shaders), the garage
floor's height. The sky is known by a camera at 0, 0, 0, which the main one is too: a block with a place to take off isn't
the sky's. Of the shaders only `rt/course_lit.vert` has a second version. Checked near the middle against the build before:
with the setting off the same picture bit for bit; on, races from two views, the garage and two parking areas look the same,
with the denoiser and FSR and without, and the motion too (fewer of the cockpit's edges taken for the road).

The parking areas have menu cameras nothing notes, so theirs are the game's rounded places. Shiodome, Kyobashi and Shibuya
are near 0, 0, 0; Tatsumi, Shibaura and Yoyogi are at their places on the map, about 4.5, 4.5 and 7.3 km out, where a
camera's place is a fraction of a millimeter off, and everything drawn with it by the same. All six seen in stills with the
setting on (Shibuya and Tatsumi against it off); Yoyogi looked good in play with ray tracing.

Within one frame nothing else has to change: lighting, reflections, shadows and rays compare places measured
from the same camera. What compares two frames does, as each frame's places are measured from its own camera:
FSR's motion, the per-object motion blur, the denoiser, and the reflections from the last frame's picture.

FSR's motion today is the camera's move plus each part's move in the world. With camera-relative places a
part's move already has the camera's in it, so the old code would count the camera twice. Instead:

- **A car's part:** where its matrices drew it last frame against where they draw it now. Nothing to add.
- **The course:** the same, with its one matrix of each frame, its change worked out from the unrounded camera.
- **Kept pictures and light** (the reflections', the denoiser's): moved by how far the camera went.

## The order

Only the enhanced, VR and ray tracing renderers get this. The original ones (`vulkan`, `d3d11`, `d3d9`) keep their
picture and their shaders exactly as they are, the cockpit's judder far from the origin included.

All of them get their frames from the same game code, so the game asks the renderer one question, "supports precise
vertices?" (a call on `gpu::Backend`, say `SupportsPreciseVertices()`). No, as `vulkan`, `d3d11` and `d3d9` always
answer: nothing is done, and the game hands over what it does today. Yes: everything it hands over is measured from
the main camera. The player's setting turns it off and on (`precise_vertices`).

Shaders the three share with `vulkan` that take a world vertex (the course's that aren't their own yet, the light
glows', the velocity pass's) get a version of their own that subtracts the origin, picked by the renderer. No
Direct3D shader changes.

Within a renderer the whole scene switches together. A half-converted scene is what made the trial below fail:
every part of it that was still measured from the map's origin needed a workaround.

1. The list (step 1), done: what's missing from it will be drawn in the wrong place.
2. The game's side: the question, and everything handed over measured from the camera on a yes, with every renderer
   still answering no. The check:
   the original renderers' frames are the same as before, byte for byte (frame dumps at one tick,
   [testing.md](testing.md)).
3. The enhanced renderer without FSR: its shaders and what it keeps in the world (the lamps' grid, the shadow maps),
   then its answer yes. FSR, and whatever else compares two frames, may be broken meanwhile. It isn't tested in play
   or called working until everything drawn is in; nothing gets the origin added back. The check: near the map's
   middle the same picture as before but for edges, then a far spot (x about -9,300 m), with FSR off.
4. FSR in the enhanced renderer, with the rest of what compares two frames there (step 3): the per-object motion
   blur and the cars' reflections from the last frame. The check: the far spot with FSR on.
5. Ray tracing, then VR, answering no until then.

## What a trial showed

A trial on 2026-12-24, since taken out, did this for the player's cockpit alone, with special cases for FSR:

- Drawing the cockpit from a car matrix relative to the camera, with the view built from the unrounded
  direction, stopped its judder at x = -9,320 m (seen in play). The game's own camera was off by up to 0.46 mrad
  and 0.97 mm there.
- The gauge pod's needles didn't flicker with it, so `lift_pod_needles` (they were drawn 0.3 mm off their
  dials) was removed, for every renderer.
- With `--renderer=vulkan-rt` and FSR on, the dials still juddered, and not with FSR off: `glsl/rt/motion.comp`
  worked out each pixel's move from world positions. Measuring it from the eye fixed the dials, but the car
  itself was still unstable with FSR on. So FSR's motion has to change with the rest (step 3).

## To settle on the way

- **Passes with other cameras** (the mirror, shadow maps, reflections): each from its own camera, or all
  from the main one. Probably all from the main one: a car is drawn in up to four passes, and its relative
  matrix is then made once a frame. The mirror's camera has a small position of its own instead of 0, 0, 0. In split screen
  there are two main cameras.
- **The camera's direction.** The view's turn is worked out from the target minus the eye, both already rounded in
  the world (`PassUpdate`, `cameras/cameras.cpp`). In the cockpit the target is 1 m away, so far from the origin
  the view also turns by up to about a milliradian. The target has to be relative too, taken from the unrounded
  offsets the race's cameras have before they add the car's place. TV cameras on a path have only world positions.
- **Two eyes in one frame.** With `--delta_time`, passes between ticks record the overlays with the last tick's
  cameras for the passes that weren't moved (`frame_pacing/per_frame_logic.cpp`): everything still has to be
  measured from one origin.
- **The course's vertices.** They're in the world, and three of its vertex shaders pass the vertex on as the world
  position the lights and shadows use, with no slot to subtract the camera with. So a matrix alone doesn't place
  the course: those shaders have to subtract the camera's position themselves, in versions of their own for
  the renderers that switch. Probably every
  course vertex shader should, instead of the matrix holding it: a matrix with a large translation rounds as
  today's does.
- **Matrices carried into the next frame** (the projectors', `draws/course_frame.cpp`): measured from the last
  frame's camera, so they need the camera's move, or to be made again.
- **The camera's own world position goes along with each frame.** The renderer keeps the map's fixed things (the
  course's vertices and ray tracing structures, the lists of lamps and signs) in the world and subtracts it from
  them each frame, and what compares two frames gets the camera's move from it.
- **Tests that would go wrong without an error**: the enhanced renderer's lamp grid is packed again only when the eye
  changes square, cuts are noticed by how far the eye moved, "still" parts by equal world matrices, and the ray
  tracing's sky by a view-projection without a translation. Each needs the camera's world position, its move or a flag.
- **Every block with a position in it is sent every frame.** Today one is sent only when it changed.
- **The garage and menus**: probably measured from 0 (nothing changes for them), the switch to a race counted as a cut.
- **Effects that live over many frames** (smoke, sparks, the light and skid trails) keep their places in the world and
  get their relative ones when they're recorded, before the quads' corners are worked out.
- **Absolute heights.** The projections' heights, the cull by the player's height and the garage's mirror and
  floor (at the world's 0) use a world height, not a distance: see the inventory.
- **What's cached.** A position that never changed in the world changes every frame relative to the camera.
  Check the kept draws ([draws.md](draws.md)) and the ray tracing scene's structures: the course's should stay as
  built and be placed by the one offset.
- **The game's own shaders' use of world places** other than for lighting (patterns fixed to the world, for
  one), which would slide with the camera.
- **The other backends** (D3D11, D3D9) and plain Vulkan: decided, they aren't switched ("The order").
