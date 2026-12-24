# Inventory: every world position in a drawn frame

Step 1 of [camera-relative.md](camera-relative.md): where each world position is generated, where it's rounded, how it
reaches the renderer, and what reads or keeps it. From reading the code (2026-12-24), nothing changed or run.
Line numbers are of that date, and paths relative to `itc_recomp/src/`.

| Area | State |
|---|---|
| Cars and what's placed from them | Done, below; the main claims checked a second time |
| Cameras | Not started |
| Course, lights, shadow and projector matrices | Not started |
| The render thread (upscalers, ray tracing, lamps, VR, shaders) | Not started |
| Effects, sprites, overlays, UI, post | Not started |

What the renderer can receive, so what the list has to account for: the blocks of `draws/course.h` (pass, lights),
`draws/cars/car.h` (scene, object), `draws/shadows/contract.h` (object, velocity), `draws/sprites/sprites.h`
(transform, billboards' camera), `draws/post/post.h` and `draws/ui/ui.h`; the meshes' vertices; and
`Packet::car_lights` and `Packet::vr` (`draws/draws.h`).

## Cars and what's placed from them

Paths are relative to `itc_recomp/src/`. "~" = the function was read, the line is approximate. "probably" / "not read" as marked.

`SceneModel` + 4288 = the draw block (736 bytes). **Block + 16 = SceneModel + 4304 = the car's world matrix** (row vectors, translation in row 3).
Block + 80 + 64k (wheel turns R) and + 336 + 64k (wheel spins S) are car-LOCAL. Code reaches the matrix under two names: `block + 16` / `world_address()` and `SceneModel::matrix_address()` / `m.matrix`.
The camera pass = 592 bytes from 0x826BAC00, view-projection at + 144.

### 1. Writers of block + 16

| Where | From what | First float world position, and is there anything finer | When |
|---|---|---|---|
| `race_update/race_update.cpp:467-468` (hidden view), `:504-505` (drawn), `TickUpdate` | memcpy of the rigid body's matrix (body + 288); all racers, traffic too | Copy only. Made in `car_physics/rigid_body.cpp:81-92` `UpdateOriginHost` (non-host path 230-256): origin = center of mass (float, row 3 of + 224) - turned center-of-mass offset, stored as float at :91. **The body's own position is already float: no unrounded world value exists** | Each tick; each pass with delta time |
| `race_update/race_update.cpp:263-276` `RemakeCarModel` | identity | - | Car (re)made |
| `second_set/objects.cpp:632-636`, `:649-660` (called at 358, 462-464) | constructor / Reset: identity | - | Object made or reset |
| `front_end_car_draw/pose.cpp:69-` `GarageStagePoseCar` (world at :78) | identity, height, pitch, yaw | Near the origin: rounding harmless | Each garage draw, called from `front_end_car_draw/draw.cpp:103` INSIDE the draw |
| `location_screen/view.cpp:405-430` `PollLoad` (:412), then `location_screen/pose.cpp:71` `PoseCar` (~:128) | `camera_modes::AnimsObjectMatrix`, then x height/turn | The animation's matrix (not read; may be real course coordinates) | When the opponents' cars finish loading |

Not writers: `race_update.cpp:538` (wheel spins), `:567` (wheel turns): car-local. `car_physics/vehicle_state.cpp:74-154` copies the body matrix to the vehicle's own fields, not the block.

### 2. Non-drawing readers of block + 16 (must keep the WORLD matrix)

| Reader | Why |
|---|---|
| **`race_overlays/race_overlays.cpp:5679` `OverlayView::ModelMatrix`** (spelled `+ 4288 + 16`), called by `CarOverlays::Update` at `race_overlays/updates.cpp:2124` | Update compares the model's matrix BYTE FOR BYTE with the rigid body's (`BodyMatrixCopy`, :2120) each time it gets there; any difference runs `FindModel` (:2162). An in-place swap still in force then makes it search every time |
| **`race_overlays/updates.cpp:1853` `CarOverlays::FindModel` (:1977-1983)** | The search: the first model whose matrix equals the body's, byte for byte, else the first of type 2. **With a swapped matrix it can bind the effects to the wrong car.** `lifted/batch_006.cpp:5990` is the same comparison lifted |
| `scene_models/scene_models.cpp:548` `ModelUpdate` | Accessory anchor = node x matrix -> `Accessory::SetAnchor`; `accessories/swing.cpp:266` `SwingStep` compares with last frame's anchor. Between TickUpdate and CarScene::Draw |
| `car_draw/lighting.cpp` ~205-360 `CarLighting::Gather` | Car position against the course's WORLD lights; writes light positions and planar shadow matrices used by the draw |
| `car_draw/car_draw.cpp` ~283-340 `SceneModelIsNearPlayerHeight` | Car's y against the player's `matrix_3312` y |
| `car_draw/update.cpp:173` `Car::DrawUpdate` | Behind-the-camera cull: matrix x view-projection; right in either space if both are swapped |
| `car_scene_draw/scene_draw.cpp:404, 557, 650, 941`; `car_scene_draw/car_lights.cpp:85`; `course_scenery/headlights.cpp:178-179` | Light and projector set-up, section 5 |
| `car_draw/wheels.cpp:56-59` `LogRimLooks`, `hooks/cockpit_dials.cpp` | Logs |

Not a reader, though `docs/functions/camera-modes.md:197` reads that way: `ViewCamera1::Update` (`camera_modes/chase.cpp:867-877`) uses the found model only for its block number (offset table); its pose is the camera tracker's.

Read the rigid body, not the block, so unaffected: `camera_modes/views.cpp:198,501,695,918,1077`; `race_overlays/race_overlays.cpp:3328,4720`; `car_physics/vehicle_physics.cpp:105-124`; `car_physics/collision_world.cpp:1470`. No sound, AI or collision read of the block was found.

### 3. Parts' world matrices (drawn)

All are float products of a car-local matrix with block + 16, frame-local unless said. Swapping block + 16 before the parts are placed fixes them.

| Part | Where | Notes |
|---|---|---|
| Body and fixed parts | `car_draw/parts.cpp:165,188,212,286,304,330,339,352,365,412,440,470,806,889` | world = block + 16 itself |
| Interior | `car_draw/interior.cpp:94,130,185,223,292,361,390,397,417,434` | same |
| Cockpit, VR garage body | `car_draw/cockpit.cpp:46,156` | same |
| Traffic | `car_draw/traffic.cpp:40,89,115` | same |
| Neon, LEDs, spots | `car_draw/light_kit.cpp:117,148`; `SceneLightsDraw` ~326-400 | From a LOCAL copy of the whole 736-byte block. Front end: overwrites the copy's world y with 0.001 (absolute y) |
| Lamps | `car_draw/lamps.cpp:452,579,610,702,772` | |
| Bonnet | `parts.cpp:514` | hinge x world |
| Doors | `parts.cpp:646-650` | STORED in the point block + 6016; read :243, :275, mirrors :826, :829. Rewritten before use in each car draw |
| Pop-up headlights | `parts.cpp:680,706,728,731` | STORED at + 3120, read by `PartsDrawHeadlights`. Same |
| Wheels, rims, brakes | `car_draw/wheels.cpp:159-173` `Chain`; tires 254-429, rims 520-809, brakes 905-965 | S x R x T x world |
| Seats | `interior.cpp` ~267-340 | |
| **Dial needles** | `hooks/cockpit_dials.cpp` `InputsFor`/`DrawNeedle` | **Keeps the car's WORLD matrix across passes (`g_cars[].world_now/world_before`)**; without delta time render-only passes draw with the kept one. A kept relative matrix would be stale against a moved camera |
| Lamp glows (billboards) | `lamps.cpp` ~365-879 `TowardEye`, `TailGlows`, `PartsDrawHeadlights`, `TrafficDrawHeadlights` | node x world; ALSO read the pass's eye and view: the eye must be in the same space |
| Car shadows | `car_draw/shadows.cpp:126,139` `PartsDrawShadows`, `:238,246` `SceneTrafficDraw` | world x Gather's planar matrices x shadow cameras' view-projection |
| Mirror/spoiler shadowed, tire depth | `parts.cpp:739-782`; `wheels.cpp:220-248` | shadow cameras' view-projection: must be in the same space |
| Morphed wheels | `car_draw/morph.cpp`, `draws/cars/cars.cpp:1255-1310` | vertices are MODEL-LOCAL, placed by the object block |
| **Swinging accessory** | `lifted/batch_004.cpp:6071` `Accessory::Draw` | **INDEPENDENT of block + 16 at draw time**: from its own world anchor (+ 992), made earlier by `ModelUpdate`. Needs its own swap. Never seen in play |

### 4. Hand-over to the renderer

| Step | Where | Notes |
|---|---|---|
| world x view-projection | `scenery_lists/model_draws.cpp:729-753` `MatricesFor`, from `VisiblePartDraws` (:3274-3292) | The float product where big translations cancel. Cache = last pair, compared by words: safe |
| Culling | same (`ShapeVisibleWith`/`CornersVisible`); `DrawShapeDepth` :984-1040 with its own product :525-545 | From the product |
| Sort depth | `object[14]` | From the product |
| Object block | `object[36]`: product 0-15, world 16-31, camera position 32-35 -> `draws/cars/cars.cpp:1601,1636` `RecordPartGroup`/`RecordPartDepth` -> `kWvp`, `kWorld` (`draws/cars/car.h`) | World matrix AND camera position reach the shader: swap both together |
| `KeptPart` | `model_draws.cpp:3083-3125, 3225-3270` | Materials/textures only, no matrices |
| VR garage cabin | `draws/cars/cars.cpp:1585-1592` `Deeper` | Scales the product's z only. `vr/garage_cabin.cpp` places nothing |
| Second route | `model_draws.cpp:2243-2300` `ModelDrawAsPart`, `AccessoryDrawShape`, via `ObjectValues` :2828-2834 | Same block |
| Shadow depth | `draws/shadows/shadows.cpp:452-461` | Loads world and view-projection by address and multiplies. Object block reused only within a frame (:278-315, reset :436) |

### 5. Lights and projections made from car matrices

| Where | Made | Goes to |
|---|---|---|
| `car_scene_draw/scene_draw.cpp:404` `FirstPath` (garage) | light projector eye from the car's position | light pass view-projection, `OnProjectionChunk` |
| `:557` `HeadlightProjector` | headlight node x matrix = eye | headlight pass, chunk c87 |
| `:650` `Projections` | car position; height as an ABSOLUTE y band | c70, c74, c14 and WORLD height in pixel c68/c69 (car and course shaders) |
| `:941` `OtherHeadlights` | the OTHER cars' headlight positions | headlight slots 2-7. **Reads other cars' matrices while drawing car i**: swapping one car at a time mixes spaces |
| `SetUp(matrix)` / `End()` (garage reflection) | pass 0's view-projection = mirror about y = 0 x view-projection | A world-space mirror: must be re-expressed around the camera |
| `car_scene_draw/car_lights.cpp:68-140` `HandOverCarLights` (:85) | `light.car`, `light.position`, up, direction | `Packet::car_lights`; before `PassLoop`, all cars |
| `course_scenery/headlights.cpp:178-179` | headlight eye, beam, up for the course | course slots and projectors |
| `car_scene_draw/lights.cpp` `SetLight` (~75-90) | shift = -distance x direction | No car position in it |

`PassLoop` draws every car for up to 4 pass descriptions (main, mirror, second player): **a relative matrix is per camera pass, not per frame**, unless all passes share one origin.

Garage floor: `front_end_car_draw/draw.cpp:128` copies block + 16, and `front_end_car_draw/garage_stage.cpp:664` `FloorDraw` sets the copy's translation to (0, 0, 0): the floor is drawn at the WORLD ORIGIN with the car's turn. It takes nothing from a swapped translation, so under camera-relative drawing it needs its own (0 - camera).

### 6. Placed from a car, but not from block + 16

| What | Where | Source |
|---|---|---|
| Marker above opponents | `race_overlays/updates.cpp:1806-1831` -> `MarkerSet` | `ModelPoint` (`race_overlays.cpp:3370`) = corners of the vehicle's physics box; `BodyPosition`. Independent |
| Light sprites, smoke, other particles of a car | `race_overlays/updates.cpp` (`BodyMatrixCopy` :894, 2331-2415; `ModelPoint` :817-1129, 1653, 2327-2411, 2765) | Rigid body matrix and box corners. Independent; the sprites area's (only the calls read) |

Swapping block + 16 does not move any of these.

### 7. What it means for the swap

1. Don't overwrite SceneModel + 4304 for the whole draw step: `PassLoop` draws several passes, `OtherHeadlights` reads other cars' matrices mid-draw, and overlays compare the matrix with the body's.
2. One place covers nearly all parts: `Car::DrawUpdate` (`car_draw/update.cpp:160`), which takes the block's address once and passes it to every part function. Give it a relative copy there, or swap and restore around it. The light kit already draws from a copied block.
3. A copied block isn't free: `lamps.cpp:95-160` finds the SceneModel from a block's address (handle + 4288), and some of the block's words are in host byte order there.
4. Still to be handled by themselves inside the car draw: `Gather`, `IsNearPlayerHeight`, the glows' eye, shadow cameras' matrices, the needles' kept matrix, the light kit's and `Projections`' absolute y, the accessory's anchor, the garage's mirror and floor.
5. The subtraction gains nothing beyond the float body position (section 1), but it does avoid the product world x view-projection with large translations.

### Not covered / unsure

- Not read: `AnimsObjectMatrix` (location screen's coordinates); `replays/` (`replay_snapshots/records.cpp:125-126,376-377,655-656` copies matrices named like the rigid body's: probably the body's, then copied by TickUpdate); `car_draw/blink.cpp`; `second_set/morph.cpp`; `lights::FindNearest`'s inside.
- `TextureProjection::Fit` (`car_scene_draw/texture_projection.cpp`): read in part. It works in view space and reaches world by the view; not checked for absolute world values.
- `material_passes/projector.cpp:146-160` `ProjectorMatrices`: reads the pass's forward and view, transforms the world point by the view; the rest not read.
- `model_animation/model_animation.cpp:886`: the skeleton's root times its matrix; whether the accessory's skinned vertices carry the world position is unsure. All other skinned car shapes were taken as model-local from the comments and the object block, not by checking data.
- Lifted originals (`lifted/originals.cpp:76101, 77389, 80904, 108632, 110049, 138681`) read + 4304 too: probably the fallbacks of the functions above, which of them can still run wasn't checked.
- `lifted/batch_007.cpp:8109` loads a word at + 4304 of another object (`RaceStates::CarsLoaded`, per `docs/functions/race-states.md:206`), probably not a car matrix.
- Readers were found by grep (`matrix_address`, `world_address`, `draw_block_address`, `4288`, `4304`, row 3's 4352-4360). `lamps.cpp:100` and `update.cpp:93` name 4288 as a constant; an address handed on under another name could still be missed.
- Nothing was run: "never seen in play" is from the docs.
