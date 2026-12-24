# Inventory: every world position in a drawn frame

Step 1 of [camera-relative.md](camera-relative.md): where each world position is generated, where it's rounded, how it
reaches the renderer, and what reads or keeps it. From reading the code (2026-12-24), nothing changed or run.
Line numbers are of that date, and paths relative to `itc_recomp/src/`.

| Area | State |
|---|---|
| Cars and what's placed from them | Done, below; the main claims checked a second time |
| Cameras | Done, below; the main claims checked a second time |
| Course, lights, shadow and projector matrices | Done, below; the main claims checked a second time |
| The render thread (upscalers, ray tracing, lamps, VR, shaders) | Done, below; the main claims checked a second time |
| Effects, sprites, overlays, UI, post | Done, below; the main claims checked a second time |

Each area ends with what wasn't read or is unsure.

What the renderer receives (`draws::Packet`, `draws/draws.h`), gone through field by field:

| What | World positions |
|---|---|
| Course's pass block | view-projection, view, eye |
| Course's lights block | the 8 light positions, the 7 projector matrices, one height (`ProjectionPos.w`, twice) |
| Course's material block | none |
| Course's vertices (`meshes`, `mesh_updates`) | the vertices themselves; kept on the GPU in the world |
| Cars' scene block | view, eye, the 8 light positions, the shadow matrix |
| Cars' object block | world x view-projection, world |
| Cars' material block, vertices (`frame_meshes` too) | none: the vertices are the model's own |
| Shadows' object block | world x the shadow camera's view-projection |
| Velocity block (motion blur) | last frame's view-projection |
| Sprites' transform and billboard blocks | view-projection; the eye |
| Sprites' vertices (`frame_meshes`) | race overlays: yes; minimap markers: their own space; the rest: the screen |
| Light glows' instances (`meshes`) | the lights' places; kept on the GPU in the world |
| Post, UI, the test quad: blocks and vertices | none (pixels) |
| `lists`: pass ops | none (targets, clears, states) |
| `places`: sort keys | none as such, but worked out from the matrices: see below |
| `car_lights`, `vr` | yes; only the enhanced, ray tracing and VR renderers read them |
| `serial`, `chunks`, `destroyed_meshes`, `mirror_picture`, `object_blur`, `step_seconds` | none |

**Sort keys.** The race overlays' key is minus `product[14]` (`sprites/world_sprites.cpp`), where their matrix is the
identity: the depth of the map's origin, which a relative matrix changes. A car part's (`object[14]`) is its own depth,
the same either way. Whether other draws share the overlays' layers wasn't settled, so the simple way is to keep
working out such keys from the world matrices, which leaves the order as it is.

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
| **`race_overlays/race_overlays.cpp:5679` `OverlayView::ModelMatrix`** (spelled `+ 4288 + 16`), called by `CarOverlays::Update` at `race_overlays/updates.cpp:2005` | Update compares the model's matrix BYTE FOR BYTE with the rigid body's (`BodyMatrixCopy`, :2120) each time it gets there; any difference runs `FindModel` (:2162). An in-place swap still in force then makes it search every time |
| **`race_overlays/updates.cpp:1897` `CarOverlays::FindModel` (`ModelAtBody`, :1874; the lifted `CarOverlays::Init` still calls the lifted copy when a view has no model)** | The search: the first model whose matrix equals the body's, byte for byte, else the first of type 2. **With a swapped matrix it can bind the effects to the wrong car.** `lifted/batch_006.cpp:5990` is the same comparison lifted |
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

## The cameras

Read from the source only (nothing built or run). Paths are relative to `itc_recomp/src/`. "~" before a
line means the line is approximate. "Rounded" means rounded to a 32-bit float: the ported code rounds after
every step (`Lfs`/`Stfs`/`Fadds`/`Fsubs`), so a sum in world coordinates is rounded at once.
Matrices are row-major with row vectors; a translation is row 3.

### 1. Passes, globals, and how a view is made

#### The chain

1. A camera mode writes the viewport object (two, `[0x826C2CE8]`): eye +1600, target +1616, up +1632, look +1648
   (what the reflections and minimap center on), view 1's target +1664. All but up are world floats.
2. `ViewportUpdateEntries` (`cameras/cameras.cpp:1126`, called by CameraUpdate, `camera_modes/director.cpp:792-795`)
   derives 20 entries (eye, target, up) from those.
3. `FromViewport` (`cameras/cameras.cpp:1029`) copies an entry into a camera pass (21 of 592 bytes at 0x826BAC00).
   Called by `RefreshCameraPasses` (`course_scenery/collect.cpp:323-342`) and again at draw time by
   `car_scene_draw/headlights.cpp:105-118` (the same viewport).
4. `PassUpdate` (`cameras/cameras.cpp:1456`) makes the view and the view-projection.

#### The view's translation (`PassUpdate`)

| Step | Where | Rounding |
|---|---|---|
| forward = target − eye, normalized | `cameras/cameras.cpp:1456`-1514 | both ends are already-rounded world floats, so the direction inherits their error |
| translation = Dot3(−eye, right), Dot3(−eye, up2), Dot3(−eye, forward) | :1514-1516 | single-precision SIMD: large products that nearly cancel; **no unrounded value exists** |
| view stored, then RotateZ by the roll | :1543-1547 | float |
| view-projection = view × projection, to pass +144 | :1561 | float |

With an eye of (0,0,0) the same code gives a zero translation; only `forward` still needs target − eye made
relative. Passes 10-18 and 20 return after the projection: this function makes no view for them.

Pass fields: +16 view, +80 projection, +144 view-projection, +400 eye, +416 target, +432 up, +448 roll,
+464 forward, +480 up again, +588 enabled. (+272 position is the library camera's only.)

#### The passes

| Pass | Entry | Purpose | Eye | Target |
|---|---|---|---|---|
| 0 | 0 | main view | viewport eye | viewport target |
| 1, 2 | 0 of viewport 0, 1 | split screen halves | as pass 0 | as pass 0 |
| 3 | 1 | rear-view mirror (views 1 and 2) | main eye (:1170) | eye − normalized (T − eye) with y replaced by 0.06 (:1168); T = view 1's target in the cockpit, else the target |
| 4 | 2 | cars' reflections; cube face 0 in reflection mode 1 | look | main eye (mode 0) or look + 1 in x (mode 1) (:1184-1192) |
| 5-9 | 3-7 | the other cube faces (mode 1) | look | look ± 1 along an axis, rounded (:1197-1213) |
| 10, 13, 16 | 8 (second viewport for 16) | headlight projector | see "Not covered" | view and VP written by `car_scene_draw/scene_draw.cpp:602` |
| 11, 14, 17 | - | shadow map, fit down | - | `scene_draw.cpp:670` |
| 12, 15, 18 | - | shadow map, fit band | - | `scene_draw.cpp:687` |
| 19 | 18 | minimap | (look.x, 4000, look.z) | (look.x, 0, look.z), up (0,0,1) |
| 20 | - | light's shadow map | - | `scene_draw.cpp:440`, :706 |

- The pass numbers of 10-18 and 20 against those four writers are inferred from the car pass table at
  0x82002DF8 (probably). The shadow fit reads the main pass's view and inverts it to get the camera in the
  world (`car_scene_draw/texture_projection.cpp:184-219`), so it takes the eye's rounding too.
- Entries 8-16 look from the main eye along −z (`cameras.cpp:1214-1217`); 17 and 19 copy the main eye.
- Course scenery pass table 0x82603060 (read from the image data): sky in passes 0, 1, 2; the course in 0, 1, 2 (two lists);
  mirror 3; reflections 4-9; entry 8's in 10, 13, 16; minimap 19.
- Enabled by `EnableForView` (`cameras/cameras.cpp:944`): single 0, 10, 11, 12, 19, 20, plus 3 in views 1 and 2,
  plus 4 (or 4-9 in mode 1); split 1, 2, 13-18, 20 plus reflections. `--reflection_rate=reduced` and VR's bare
  paint skip the reflections.

#### Globals and objects that carry a camera position

| What | Where | Written by | Read by |
|---|---|---|---|
| Viewport eye/target/look | viewport +1600/+1616/+1648 | the camera modes (sections 2-4) | `ViewportUpdateEntries`, area culling (section 5) |
| Pass eye, target, forward, view, VP | 0x826BAC00 + 592n | `FromViewport`, `PassUpdate` | everything drawn, below |
| Current view | 0x8265ECA0 | `car_scene_draw/scene_draw.cpp:839-843`, `course_scenery/collect.cpp:518`, `course_scenery/draw.cpp:233`, :280, `minimap/draw.cpp:143`, probably `course_scenery/draw_area.cpp:104` | `draws/course_frame.cpp:301-303` |
| Current eye | 0x8265ECE0 | `scene_draw.cpp:839-843` (per car pass), `headlights.cpp:273-274`, `camera_modes/chase.cpp:1093` (garage), `location_screen/pages.cpp:157-160` | `draws/course_frame.cpp:301-303` (the course pass block's kEye), `scenery_lists/model_draws.cpp:2835`, 2847, 2887, 3290 (draw blocks' eye) |
| Previous view-projection | MotionBlur object +8080 current, +8144 previous | `post_effects/record.cpp:354-391` | sent by `draws::shadows::SetOldViewProjection` (:379) |
| VR eye places | `vr::View::eye_places` | `vr/vr.cpp:299-306` | `native/upscale_scene.cpp:373`, 492 |

The two "current" globals are both start-up defaults elsewhere (`frame_driver/scene_set_up.cpp:46`).

#### Who draws with a pass's eye or VP (other areas' crossings)

| Reader | Uses |
|---|---|
| `car_draw/*` (parts, wheels, interior, lamps, shadows, cockpit, traffic, light kit) | pass VP; `car_draw/lamps.cpp:374-378` eye − lamp position |
| `sprites/world_sprites.cpp:114`, `sprites/billboard_record.cpp:116-152` | VP; eye and target − eye |
| `race_overlays/race_overlays.cpp:4055-4075` | (sprite − eye)·forward |
| `race_overlays/race_overlays.cpp:4529`, 4749-4752 | forward; point − eye (`IsBehindCamera`, against the car's position) |
| `race_overlays/updates.cpp` UpdateMarker ~1560, LightSpriteRecord ~3543, MarkerRecord ~5180 and ~5537 | eye and forward (seen as reads of +400 to +408 and +464; the math not read) |
| `race_overlays/race_overlays.cpp:483` | the marker keeps a camera position of its own (callers not read) |
| `material_passes/projector.cpp:146-158` | forward, view |
| `course_scenery/draw.cpp:224-250` (sky) | world matrix = translate(eye), multiplied by the VP on the CPU: **the eye cancels**, but only after both are rounded. In relative form it is an identity |
| `front_end_car_draw/garage_stage.cpp:687` | pass 0's VP for the floor |

#### Kept or compared across frames

| What | Where | Matters because |
|---|---|---|
| Previous VP | `post_effects/record.cpp:354-391` | absolute; moved on logic passes only, and on render-only passes the two are **lerped element by element** (:369-377). Relative VPs from two frames have different origins: the previous one needs the eye's movement put back |
| All 21 passes of the last logic pass | `per_frame_logic.cpp:804-816`, 901 | swapped in while overlays are recorded on render-only passes, so an old eye is used beside a new one |
| Tracker's last position and point | `camera_modes/views.cpp:190-193` | world floats of the last update |
| Viewport +1760 (last eye, target, up) | `cameras/cameras.cpp:1145-1146` | no reader found |
| Chase's rotation, speed and pull state | `camera_modes/chase.cpp` `ChaseFollow`, `ChaseUpdate` | relative or scalar, not world |
| Sound listener's last place | `car_sounds/car_sound_3d.cpp:169-170`, 217 | world, for the velocity |
| Course pass block | `draws/course_frame.cpp:439-448` | sent again only when its bytes change |

### 2. The race's cameras

Views: 0 chase, 1 cockpit, 2 bumper, 3 intro, 4 TV, 5 cutscene (`camera_modes/director.cpp:607-611`);
split screen is two view 2 cameras (:615-621).

**What they all start from: `TargetTrack`** (`camera_modes/views.cpp:171-245`): the car's place is row 3 of the
body matrix, copied (:198-204), so it is the physics' world float and nothing finer exists in the camera code.
The turn is built again from the body's quaternion (:232-242), **not** taken from the body matrix the car is
drawn with, so the two can differ by rounding. The point (:213-230) is the mean of two vehicle world vectors.

| Camera | First made at | From | First rounded to world | Unrounded or relative value there |
|---|---|---|---|---|
| Chase eye | `ChaseFollow`, `camera_modes/chase.cpp:420` | car body + set offsets | :417 (anchor), :420 (eye = offset + anchor) | **yes**: turned offset base_eye − view1_target at f+128 (:408), before the anchor is added |
| Chase target | :426 | base_target through turn × translate | :426 | base_target (car-local) |
| Chase look | :432 | tracker position copied | the physics | none (it is the car's place) |
| Chase, eye put on the far side (state +380, probably look-back) | :709-735 | target ± direction × constants | :726-734, onto the rounded target | the direction × constants |
| Shake | `ViewportOffset`, `camera_modes/views.cpp:355`, amounts :436-448 | rand × 0.000175 along the view's axes | added in place to the world **target**, three rounded adds an axis (:336-352) | the offsets; held for render-only passes (:374-418) |
| Pull back | `ViewportPullBack`, `camera_modes/views.cpp:361` | speed | added in place to the world **eye** (:336-352) | the offsets |
| Cockpit eye | `View1Update`, `chase.cpp:874` | per-car offsets at 0x82618DC0 (:870-871) | :874 | **yes, exact**: the car-local eye at f+80 |
| Cockpit target | :875 | same table + 16 | :875 | **yes, exact**: f+112 |
| Cockpit target after the look stick | :911-912 | unit direction (:908) + eye | :912 | **yes**: the unit direction at f+96, itself from the two rounded points |
| Cockpit view1_target | :877 | copy of the first target | :875 | as the target |
| Bumper eye, target, view1_target | `View2Update`, :1011, :1014, :1017 | base offsets from the car's size (`View2Construct`, :959-985) | the same lines | **yes**: base_eye, base_target, base_look (car-local) |
| Cockpit and bumper look | `LookPoint`, :214-243 | eye + unit direction | there | the direction |
| Mirror | `cameras.cpp:1168-1170` | main eye and target | the target | the direction (before × −1 and + eye) |
| VR head | `FollowHead`, `chase.cpp:748-785` | the **already rounded** eye and target, read as doubles, + the head's place | :783 (eye), :784 (target) | the head's move, as doubles; but the base is already rounded |
| VR reflections' look | `AimReflections`, :792-795 | eye + car's ahead | :795 | the direction |
| VR eye places | `vr/vr.cpp:299-306` | pass 0's float eye + eye offset × the view's right column | there | the offset; the per-eye matrices work from relative values |

- All go to passes 0-2, then 3-9 and 19 through the entries.
- `docs/known-issues.md` puts the cockpit's judder at 1 to 4 mm a tick, x about −8,000 to −10,000. The cockpit's target
  is 1 m from the eye, so the rounded target − eye also turns the view slightly (at −9,320 a step is
  0.97 mm, so up to about a milliradian). Fixing only the translation would leave that.
- Render-only passes (`--delta_time`) run the camera again between ticks (`frame_pacing/sim_step.cpp:331`, 350-368).
- `vr::SeesAround` compares pass 4's VP bit for bit (`vr/vr.cpp:254-260`).

### 3. Intro, TV (replays, attract) and cutscenes

| Camera | First made at | From | First rounded to world | Unrounded or relative value there |
|---|---|---|---|---|
| Intro shots | `camera_modes/views.cpp:511` (eye), :514 (target) | offsets from the car's size, through the **body** matrix | the same lines | **yes**: base_eye, base_target |
| Intro orbit | :699, :704 | an orbit about the car | the same lines | **yes**: the local eye at f+80 |
| Intro, render-only | `IntroPass`, :1107-1108, :1141-1142 | the same local values | there | yes |
| TV from a path file | `PathEvaluateIn`, `camera_modes/paths.cpp:1060-1061` (z flipped :1131, :1134) | absolute world keys in the path file, interpolated | in the file | **no**: the file's floats are world positions |
| TV, placed by the car | `BlendPlaced`, :1004-1023 (called :1073, :1082) | car position + turned offset | there | the turned offset |
| TV, on the route | `RoutePoint`, :976-994 (used :1087-1115) | route spline point (map data) + offset | there | the offset; the spline point is world |
| TV to the viewport | `TvStep`, :1414-1415; look = tracker position :1421 | the above | - | - |
| TV fallback | `TvUpdate`, :1523 | runs the chase camera first; TvStep (:1528) overwrites it when a path covers the car | as chase | as chase |
| Cutscene | `camera_modes/views.cpp:926-927`, to the viewport :1028 | animation local to a car (`camera_modes/anims.cpp:346`, 386) through the body matrix | :926-927 | **yes**: exact local at frame+160 and +144 |
| Cutscene, render-only | `CutscenePass`, :1202-1203 | lerp of the local values | there | yes (`g_cutscene` keeps local values) |

- The intro doesn't set the look point, so passes 4-9 and 19 probably use an old one during it.
- The TV camera's next eye (viewport +1840, `paths.cpp:1466`, 1510): no reader found.
- For path cameras a relative scene still works (car − eye in doubles), but the eye itself only has the file's precision.

### 4. Menus and garage

| Camera | First made at | From | Notes |
|---|---|---|---|
| Garage | `GarageUpdate`, `camera_modes/chase.cpp:1046-1093` (transforms :1087-1088) | orbit, tilt, distance and a translation (constants or presets: `type67_modes/garage_camera.cpp:232-318`, `front_end_car_draw/garage_stage.cpp:315-337`) | near the origin, so rounding is negligible; eye also to 0x8265ECE0 (:1093) |
| Location screen's 3D course | `location_screen/view.cpp:60-79`, set by `lifted/batch_012.cpp:13665-13731` | camera animation, world map data | **a real course drawn from a world eye**: `Viewport::Set`, then `Scenery::Update` and `Draw`; no relative value; eye also to 0x8265ECE0 (`location_screen/pages.cpp:157-160`) |
| Upscaler and ray tracing in the garage | `native/upscale_scene.cpp:129`, 152; `native/rt_garage.cpp:174-185` | find the garage camera in the frame's packet | render thread's area; math not read |
| App camera | `app_start_up/app_camera.cpp:461-463`, `cameras/cameras.cpp:444` | constant (0, −10, −30) | no drawing reader found |

### 5. Readers that must keep the world eye

| Reader | Where | Uses |
|---|---|---|
| Sound listener | `car_sounds/car_sound_3d.cpp:195-240` | pass eye as listener (and emitter in the own view), forward as front (:219-224), velocity from last frame's place (:169-170, 217) |
| Course areas: which are loaded and drawn | `course_scenery/collect.cpp:93-95`, 151-190, 226-317 | viewport eye x/z against the map's corners; far distance :350 |
| Cars behind the camera | `car_draw/update.cpp:164-185` | position through the VP: works in relative form if both change together |
| Models by height | `car_draw/update.cpp:186` | the player's height |
| Car scene's per-frame update | `race_update/race_update.cpp:363-368` | reads pass 0's eye and target, makes a direction **nothing uses**: no change needed |
| Which car is hidden or shown as cockpit | `race_update/race_update.cpp:441`, 450; `race_hud_object/dashboard.cpp:289-290` | only the view's number, no position |
| Glow star's angle | `post_effects/record.cpp:698-737` | inverse view, rotation only |
| TV camera's choice of path | `camera_modes/director.cpp:850-853` | route position, not the eye |

### Not covered / unsure

- Passes 10-18 and 20: how their views are made from the light and the car was only skimmed (the lights' and shadows' area).
- `SmokeRecord`, `TrailRecord`, `SparksRecord` (`race_overlays/updates.cpp:2957`, 3955, 4578): they come up in a search for camera reads; what they read was not read.
- The marker's own camera position (`race_overlays.cpp:483`): who sets it was not read.
- `course_scenery/draw_area.cpp`'s write of 0x8265ECA0: from its comment only.
- "Look-back" for chase's state +380: the code moves the eye to the other side of the target; what sets the state was not read.
- "No reader found" (viewport +1760, +1840; chase camera +352; the app camera) comes from searches by name; an access by raw offset in lifted code could be missed.
- Debug logs that print the eye (`LogCutsceneMotion`, `log_chase_camera`) are left out of the tables.
- The render thread's own uses of the VP and eye (upscaler, ray tracing) are only noted where met.
- Nothing was checked by running the game; the size of each error is from the float step at that distance.

## The course, the lights, the shadow and projector matrices

Paths are relative to `itc_recomp/src/`. From reading the code only; nothing was built or run. "probably" = inferred, "not read" = not read.
"R" = the reference point everything would be measured from (the main camera's eye). Matrices are row-vector (`v * World * View * Proj`); the game rounds to a float at every step.
Shifting every position by the same R leaves differences (eye - point, light - point) alone. A matrix that takes world positions must be rebuilt from relative inputs, or have T(+R) put in front of it.

Schema names that mislead (`schema/scenery_lists.h:282-327`): `projector_origin` 0x8265ED00 = AmbientColor; `projector_rows_a/b` = DLightColor / DLightSpecularColor; `headlight_eyes` 0x8296B9E0 = PntLightPos; `headlight_shapes` = PntLightAtten; `headlight_extras` 0x8296BC60 = SpotLightCone; `headlight_directions` = SpotLightDir.

### 1. The blocks

#### 1a. Course pass block (block 0, 12 slots: `draws/course.h:21-30`, filled `draws/course_frame.cpp:300-309`)

| Slot | What | Kind | Filled from |
|---|---|---|---|
| 0-3 | view-projection (the course's world is the identity) | **matrix with a translation** | the camera pass's: `course_scenery/draw_area.cpp:118-119`, `draw.cpp:276`, `collect.cpp:531`, 560; made in `cameras/cameras.cpp:504`, 1561 |
| 4-7 | view | **matrix with a translation** | 0x8265ECA0, from `draw_area.cpp:127`, `draw.cpp:233`, 280, `collect.cpp:518`, `minimap/draw.cpp:143`, `car_scene_draw/scene_draw.cpp:842`. No course shader in `scene/` reads it; the render thread does |
| 8 | eye | **WORLD POSITION** | 0x8265ECE0, from `course_scenery/headlights.cpp:273`, `scene_draw.cpp:840`, `camera_modes/chase.cpp:1093` (garage) |
| 9 | near, far, 1/(far-near), 0 | neither | 0x8265ED20; a loose draw's own range |
| 10 | UseProjTex flags | neither | keyed, `course_frame.cpp:432` |
| 11 | color scale | neither | |

Loose pass blocks (`LoosePassBlock`, `course_frame.cpp:215-240`): a copy of the current pass's block, eye and view included, with slots 0-3 replaced by world x VP and slot 9 by the draw's range.

#### 1b. Course lights block (block 2, 89 slots: `draws/course.h:33-48`; 0-57 filled `course_frame.cpp:314-326`, 58-88 keyed, copied at :431)

| Slots | What | Kind |
|---|---|---|
| 0-2 | DLightDir[3] | direction |
| 3-10 | **PntLightPos[8]** (0x8296B9E0) | **WORLD POSITIONS** |
| 11-18 | PntLightAtten[8] | neither |
| 19-26 | SpotLightDir[8] | direction |
| 27-34 | SpotLightCone[8] | neither |
| 35 | AmbientColor | neither |
| 36-38, 39-41 | DLightColor, DLightSpecularColor | neither |
| 42-49, 50-57 | PntLightColor (w > 0.5 = on), PntLightSpecularColor | neither |
| 58-61 | **matTXVPVS[0]** (ground shadow from above, darkens) | **matrix, world -> projector** |
| 62-65 | **matTXVPVS[1]** (band fit, lightens) | **same** |
| 66-69 | **matPLVPVS** (headlight projector) | **same** |
| 70-85 | **matPLMVPVS[4]** (headlight masks) | **same** |
| 86-87 | **ProjectionPos[2]**: xyz = direction (0, 1, 0), **w = the car's WORLD HEIGHT** | direction + **world y** |
| 88 | shadowMapSize | neither |

#### 1c. Car scene block (block 0, 69 slots: `draws/cars/car.h:32-40`)

Slots 0-62 come from `SceneLightsValues` (`scenery_lists/model_draws.cpp:2838-2878`), the rest keyed, resolved at `draws/cars/cars.cpp:1687-1724`.

| Slots | What | Kind |
|---|---|---|
| 0-3 | view (:2843, 0x8265ECA0) | **matrix with a translation**; the shader uses only its rotation (`cars/lit.frag:353-354`) |
| 4 | eye (:2847, 0x8265ECE0) | **WORLD POSITION** |
| 5-7 | DLightDir | direction |
| 8-15 | **PntLightPos[8]** (the same globals as 1b's) | **WORLD POSITIONS** |
| 16-23 | PntLightAtten | neither |
| 24-31 | SpotLightDir | direction |
| 32-39 | SpotLightCone | neither |
| 40, 41-43, 44-46, 47-54, 55-62 | colors | neither |
| 63-66 | **matDLVPVS** (cars' shadow map; from `cars.cpp:1657-1669`) | **matrix, world -> light** |
| 67, 68 | shadowMapSize, UseProjTex | neither |

Car object block (`ObjectValues`, `model_draws.cpp:2828`; `VisiblePartDraws` :3274-3290): world x VP, world, eye (at float 32).

#### 1d. Shadow and velocity blocks (`draws/shadows/`)

| Block | What | Made |
|---|---|---|
| Object 0-3 | world x the shadow pass's VP, multiplied on the CPU | `shadows.cpp:456-462` |
| Object 4 | the shadow's weight | neither |
| Velocity, block 2 | **last frame's view-projection** | `post_effects/record.cpp:357-391`; sent when changed, `shadows.cpp:421-431`; identity until the first, :540-546 |

#### 1e. `frame_passes/`
`RecordConstantsInto` (`frame_passes.cpp:46-57`): vertex c86 (range) and pixel c76 (fog color), no positions. `record_part1-3.cpp`: only grepped (states, samplers).

### 2. Where each position or matrix is made

#### 2a. PntLightPos: three writers of the same 8 globals (0x8296B9E0), so what a draw gets depends on the order

| Writer | From | First rounded; relative value there? | Slots |
|---|---|---|---|
| Course headlights: `RecordHeadlightProjectors`, `course_scenery/headlights.cpp:178-224` | car matrix (:178) x lamp offset, scene +5376 (:132) | `Transform` :182, stored :224. Yes: the car-space offset | up to 8 cars; camera pass 2 swaps 0 and 1 (:168-174) |
| Cars, other cars' headlights: `SceneDraw::OtherHeadlights`, `car_scene_draw/scene_draw.cpp:903-1005` | the same, per other car | :941-942, stored :998. Yes, the same offset | 2-7; skipped when `lighting_fixed` |
| Street lamps nearest a car: `CarLighting::Gather`, `car_draw/lighting.cpp:223-361` | course light files, through `lights::FindNearest` (`hooks/lights.cpp:365`) | static map floats, no camera in them. None needed: subtracting R once is exact enough | 0-1, :336-342, per car draw (`car_draw/shadows.cpp:126`, :238, `cockpit.cpp:146`) |

Read by `course_frame.cpp:317` and `model_draws.cpp:2858`. `car_draw/update.cpp:403-425` clears slots 2-5's colors and directions, not positions.

#### 2b. Projector and shadow matrices (the views of camera passes 10-18 and 20)

None of these views come from `cameras/`: `scene_draw.cpp` builds a whole view x projection and copies it over the pass's `view_projection`. So the same matrix serves the depth pass and the shaders that look the map up, and both change together.

| Matrix | Passes | Made | Absolute inputs | Carried in |
|---|---|---|---|---|
| matPLVPVS (headlight projector) | 10, 13, 16 | `HeadlightProjector`, `scene_draw.cpp:544-606`: eye :562, target :586, `ProjectorBuild` :594, pass VP :602 | car matrix x offsets | course 66-69; depth draws |
| matTXVPVS[0] (from above) | 11, 14, 17 | `Projections`, :660-675 (Fit), pass VP :670 | main pass's view; car's height +/- a band (:645-652) | course 58-61, 86; ground shadow draws |
| matTXVPVS[1] (band) | 12, 15, 18 | :677-692, pass VP :687 | same | course 62-65, 87 |
| matDLVPVS, race | 20 | :695-711 (Fit along the light), pass VP :706 | same | car scene 63-66 |
| matDLVPVS, menus and garage | 20 | `FirstPath` :387-448: eye = car position + direction x distance, target = car position, `ProjectorBuildOrtho`, pass VP :440 | car matrix | car scene 63-66 |
| matPLMVPVS[0-3] (masks) | none, look-up only | `headlights.cpp:235-265` (target = eye - direction, :241) | car matrix | course 70-85. A fifth is built and dropped (`course_frame.cpp:51-62`) |

(Pass numbers against writers: probably; from `draws/shadows/shadows.cpp:42-56` and docs/camera-relative-inventory.md. Split-screen passes 13-18 aren't drawn, per that comment.)

How each builder uses absolute values:
- `LookAt` (`car_scene_draw/projectors.cpp:48-156`): forward = target - eye, from two rounded world points; translation = -dot(axis, eye) (:134-155), a big number. Give it relative eye and target and nothing else changes.
- `TextureProjectionFit` (`texture_projection.cpp:168-596`): copies the pass's view (:184), inverts it to get the camera in the world (:219, :252), cuts its frustum at two world heights (:223-263), then works in view space; result = view x fit x bias (:583-586). So it works unchanged on a relative view, **if the two heights are relative as well**. Only the view and the heights are absolute.
- `SetUp` (`scene_draw.cpp:333-354`): with a matrix, pass 0's VP is replaced by matrix x VP and put back at `End` :1061. Whether races use it: unknown.

ProjectionPos.w: `HeightConstant` (`scene_draw.cpp:323-329`) = the car's world y. The only absolute height found reaching a `scene/` shader.

#### 2c. Other matrices

| What | Made | Note |
|---|---|---|
| Planar car shadows from street lamps, `MatrixShadow` | `car_draw/lighting.cpp:161-219`, up to 3 lights (:300-321); used `car_draw/shadows.cpp:163-166`, 324+ | from the lamp's and car's world positions; **multiplies absolute coordinates together** (light x plane), the worst rounding here. Works as is with a relative lamp and point |
| `ScenePassSetLight`'s light matrix | `car_scene_draw/lights.cpp:51-90`, used `car_draw/parts.cpp:768-776` | an offset (-distance x direction), not a position: **must not be shifted** |
| Previous view-projection | `post_effects/record.cpp:369-378` | with delta time, **interpolated element by element** between two frames' matrices; those must be measured from the same R |

### 3. Vertices and models

**The course's vertices are in world space**: absolute map data, static floats, only byte-swapped (`draws/course_meshes.cpp:138-259`; `course.h:18-20`). There is no world matrix or offset slot in the course's blocks.

| Model | World matrix | Path |
|---|---|---|
| Areas | identity | `draw_area.cpp:110-117`, 223 |
| Set list +528 | identity | `course_scenery/draw.cpp:259-316` |
| Set lists c, d, e | identity, own range | `collect.cpp:494-592`, a loose pass block each |
| Set model +96 (the sky, probably) | **translation = the pass's eye** | `course_scenery/draw.cpp:205-255` (:226-228), `ModelDrawShape`, possibly through the cars' programs (`model_draws.cpp:2360`). Relative: eye - R, which is nothing for the main camera but not for the mirror or other passes |
| Point lists' objects | **rotation about y, then the point's x, y, z** (map data) | `model_draws.cpp:2732-2823`, loose block. Skips points below a height: keep that test in world |
| Minimap map | identity, minimap camera | `minimap/draw.cpp:150-199`, loose block; its eye and view are left over from the last course pass |
| Garage floor | caller's matrix with its translation zeroed: at the origin | `front_end_car_draw/garage_stage.cpp:664-709`, pass 0's VP, cars' programs |
| Location screen | no model of its own seen: a real course drawn by `Scenery::Update` and `Draw` from a world camera | docs/camera-relative-inventory.md, cameras section 4; `location_screen/` not read here |
| Accessories | caller's world | `model_draws.cpp:2398-2445`, called from `car_draw/interior.cpp:519` (cars' area) |
| Lamps' glows, light groups | - | `draw_area.cpp:271-277`, `draw.cpp:351-374` (sprites' area) |

Course areas are also drawn into the headlight projector's depth (`draw_area.cpp:177-189`, identity x projector VP) and the velocity pass (:237-256).

### 4. Kept or compared across draws and frames

| Where | What | With relative values |
|---|---|---|
| `course_frame.cpp:256-272` `MatchesCurrent`, `MatchesCurrentWords` (from `model_draws.cpp:1315`) | a draw's VP bytes against the pass block's | **if only one of the two is swapped, nothing matches**: every course draw falls to loose blocks and `KeptShape` stops applying |
| `MatricesFor::identity`, `LooseViewOf` (`model_draws.cpp:729-759`, 1312-1345), `course_draws.cpp:206` | world must be the identity except for the vertex color and fog kinds | **a translation as the course's world is refused** for the lit kinds |
| `course_frame.cpp:133-181`, `g_end` :124 | keyed projector matrices, carried into the next frame if a pass doesn't record its own | **a carried matrix is measured from the previous frame's R** |
| `course_frame.cpp:439-449` | pass and lights blocks re-sent when bytes change | fine; the lights block changes whenever R moves |
| `course_frame.cpp:332-339` | warns when a frame's set-ups differ | fine if R is fixed for the frame |
| `model_draws.cpp:1686-1898` `KeptShape` | kept draws, blocks patched per pass; no positions | fine, given the first row |
| `model_draws.cpp:2880-2921` `SceneLightsValuesCached` | byte comparison of its sources | fine if the swap happens in the sources or R is added to the comparison |
| `cars.cpp:122-160` `Pool` | blocks by bytes | fine, fewer hits |
| `shadows.cpp:305-317` | last object block reused | fine |

Stays in world on the game's side: `ShapeVisible` / `CornersVisible` (`model_draws.cpp:525-625`, world corners x VP), `CollectAreas` / `CollectModels` (`collect.cpp:151-321`), `FindNearest`, `IsNearPlayerHeight`. Culling needs the world VP, or corners shifted as the VP is.

### 5. The shaders (`native/glsl/scene/`)

| Use | Where | Verdict |
|---|---|---|
| eye - world | `course_lit_projected.frag:166`, `_bump.frag:195`, `course_vertex_color_world.frag:204`, `cars/lit.frag:379` | safe |
| light - world | `course_lit_projected.frag:197`, `_bump.frag:214`, `course_vertex_color_world.frag:126`, `cars/lit.frag:323` | safe if PntLightPos shifts |
| world x projector matrices | `course_lit_projected.vert`, `_bump.vert:94-97`, `cars/part.vert:85` | safe if the matrices are rebuilt |
| **abs(ProjectionPos.w - world.y) / 3** | `course_lit_projected.frag:147`, `_bump.frag:163`, `enhanced/course_lamps.frag:105`, `rt/scene.glsl:599` | **breaks unless w shifts by R.y** |
| **v_world = in_position** | `course_lit_projected.vert`, `_bump.vert:73-78`, `course_vertex_color_world.vert:56`, 61 | **needs a change**: no slot to subtract R with |
| **previous VP x in_position** | `shadows/velocity.vert:38-40` | needs the same offset, or a previous VP that takes the current relative positions |
| matrix only | `course_vertex_color.vert`, `course_fog.vert` (fades by clip w), `cars/unlit.frag`, `shadows/depth.*` | safe |

No pattern, noise or fog fixed to world x, y or z was found in `scene/`.

Crossing into the render thread's area, seen by grep only: grids fixed to world xz in `rt/scene.glsl:322` and `enhanced/lamp_light.glsl:46` (their corner must shift too); the garage floor's plane and circle in `rt/garage_floor.frag:36-42`. The noise there is by screen pixel.

D3D9 / D3D11 HLSL: the same uses (`native/d3d9_shaders/sm3_scene_course.h:275` height, :354 eye, :378 light). D3D9 computes the four mask projections in the pixel shader from `v_world` (`docs/d3d9-shaders.md`, "Interpolators"). Spot-checked only. Headers are edited by hand, so each course shader change is made in every set.

### 6. Also reads these (other areas)

- Lamp positions handed over by `car_scene_draw/car_lights.cpp:50-153` (:92 car, :111 lamps) in `Packet::car_lights`: world; the relative value is the car-space offset.
- Render thread readers of the blocks: `native/rt_scene.cpp` (563, 721, 1229, 1423-1442, 1522, 1629, 1736-1742, 1838-1839, 1921-1977), `native/upscale_scene.cpp:147-187`, `native/rt_garage.cpp:159-192`.

### Not covered / unsure

- Not read: `scenery_lists/batches.cpp`, most of `course_scenery/course_scenery.cpp`, `location_screen/`, `LightFileToHostOrder` (the lamps' parse).
- "Sky" for the set's +96 model is inferred, and which path (course or cars' programs) it takes in play wasn't checked.
- Where DLightDir's table (0x8296B950) is filled beyond `scene_draw.cpp:478-533`: not traced (directions, so no effect).
- Whether `SetUp`'s matrix is ever set in a race: unknown.
- The D3D9 and D3D11 sets weren't compared shader by shader.

## The render thread

Paths are under `itc_recomp/src/`. US = `native/upscale_scene.cpp` (the enhanced and VR renderers), RS = `native/rt_scene.cpp` (vulkan-rt).
**R** = the frame's origin (the main camera's world place); **M** = R now - R last frame.
Classes: (a) a difference within one frame, safe if everything shifts together; (b) compared with or carried from an earlier frame; (c) built once in world space; (d) fixed to the world or the origin.
All read in the code unless marked. Nothing was run; what "breaks" is worked out from the code.

### 0. What the render thread needs from the packet

1. **One R per frame for all passes and blocks**, not each pass's own camera at 0. Data crosses passes: the rear-view camera's VP is applied to main-view positions (RS:1218-1236, `native/glsl/rt/car_lit.frag:1147`), and the cars' object blocks, the lights block and `car_lights` are read by lamps, shadow maps and rays. Passes with another camera keep a (small) eye and translation relative to R.
2. **R itself, exact (doubles or as the game's floats), with every frame.** World-space data stays on this side (section 2), and M can't be recovered from relative values.
3. **Every block holding a position sent again every frame.** The hand-over sends only blocks its owner changed; `blocks_` keeps the rest (`native/scene_draws.cpp:485-511`, US:107-117, RS:318-326). A block not sent again would keep positions measured from an older R.

Formulas (rel = world - R): a still point's place last frame is `rel_then = rel_now + M`.
- `to_last = last VP(rel) x translate(M) x inverse(VP(rel))`.
- An object's own move in the world is `(then_rel - now_rel) - M`.
- `then_rel x inverse(now_rel)` maps now's space to last frame's and already contains M; for the course the same map is `translate(M)`, no longer identity.

### 1. Compared or carried between frames (b), and the (d) tests in them

#### Enhanced / VR

| What | Where | Data | Kept in | What happens / what it needs |
|---|---|---|---|---|
| **"Still" test** `then->world == part.world` skips the part | US:242 | car object block, world | `last_parts_` | (d) **Meaning flips**: parked cars differ each frame, and what moves with the camera (cockpit) compares equal, is skipped and gets the road's motion. Compare after taking out M; better, an exact flag or world matrices compared before the subtraction |
| Part's `change` = then - now | US:255; used `native/glsl/enhanced/motion.glsl:34-42`, `part_motion.*` | same | `last_parts_` | (b) Added on top of the camera's move, so M would be **counted twice**: subtract M |
| Match a part to last frame's: same mesh and block, else nearest within 10 m | US:222-241 | same | `last_parts_` | (b)(d) Nearest and the limit are off by M: add M |
| Wheel spin's shift | US:265-284 | same | `last_parts_` | (b) Rotation safe; the translation difference (:281) needs M |
| Cut test, eye moved < 30 m | US:345-347 | pass block eye (slot 8) | `last_` | (b)(d) **Never trips with eye = 0**: test the length of M |
| `to_last`, `last_from_world`, `last_eye` | US:350-356; sky's `last_eye - eye` in `enhanced/motion.comp:27-31` | pass VP, eye | `last_` | (b) Insert M; the sky's change becomes -M |
| Car reflections: may last frame's picture be used (eye < 30 m, facing) | US:647 | eye | `kept_mirror_`, `kept_facing_`, `mirror_frame_` | (b)(d) As the cut test |
| Reflections' cars matched to last frame's, 10 m | US:652-666 | car middles | `kept_cars_` | (b)(d) Add M |
| Reflections' numbers: car now, car then, last eye | US:666-697; `enhanced/car_mirror.glsl:13,28-32` | same | `kept_mirror_` | (b) Shader mixes now's position with last frame's eye and car: "then" values must be in last frame's space throughout, or shifted by -M into now's |
| Garage projection kept while within 1e-4 | US:181 | WVP, world, view | `garage_projection_` | Projection only: safe, but WVP, world and view must agree on R |
| Main camera = the pass block most course draws used last frame | US:126-150 | block ids | `pass_blocks_`, `camera_block_` | Ids: safe |
| Lamp shadow slots | `native/lamp_shadows.cpp:155-200` | lamp index | `slots_` | Keyed by index: safe |

#### Ray tracing

| What | Where | Data | Kept in | What happens / what it needs |
|---|---|---|---|---|
| **"Still" test** `then->world == part->world` leaves the move identity | RS:1798 | object block, world | `last_parts_` | (d) **Flips** as above. Identity then also means the wrong thing: a still part's move must be `translate(M)` |
| Part's move = then x inverse(now), float | RS:1799-1809 | same | `last_parts_` | (b) Right as a map between the two frames' spaces, M included; more exact than now |
| Match, block or nearest < 10 m | RS:1772-1795 | same | `last_parts_` | (b)(d) Add M |
| Denoiser: last VP, last to_world, last eye | RS:1724-1770; `rt/denoise.comp:67-107,217-231` | pass VP, eye | `last_projection_`, `last_to_world_`, `last_eye_` | (b) The course's move is identity (`denoise.comp:71-79`): must be `translate(M)`. `last_eye` is in last frame's space |
| Denoiser STEP 4: `from = back * (last_at - moved)`, but `watcher = number(13)` (last eye) | `denoise.comp:217-231` | same | same | (b) Mixes now's space with last frame's eye: shift the eye by -M |
| Upscaler: `to_last`, sky change, parts' change | RS:1829-1906; `rt/motion.comp:39-68` | same | `motion_projection_`, `motion_eye_`, `motion_frame_` | (b) `move x p - p` then contains M on top of `to_last`: **counted twice**, subtract M |
| Cut test 30 m | RS:1885-1888 | eye | `motion_eye_` | (b)(d) **Never trips with eye = 0**: use M |

**Safe:** the denoiser's history textures (`gpu/vulkan-rt/denoise.cpp:135-144`; g, raw, light, moments, change) hold distances, normals, light, instance ids and seeds, no places. FSR (`gpu/vulkan-*/upscale.cpp`) gets near, far, field of view and motion only. `KeepCarMirror`'s pictures hold distances. The renderer's own motion blur works in screen space from the motion above. There are no reservoirs (`--rt_random_lamp` keeps a seed, not a lamp).

The game's own velocity pass applies last frame's VP (block 2) to in_position (`native/glsl/scene/shadows/velocity.vert:16-41`): (b), filled on the game side; covered in docs/camera-relative-inventory.md 1d.

### 2. Built once or kept in world space (c)

Keep these in world and apply R each frame; don't rebuild them.

| What | Where | Source | What it needs |
|---|---|---|---|
| **Enhanced lamps' grid buffer** `packed_`: lamps' world places and the squares, repacked only when the eye's 32 m square or the lamp list changes | `native/lamp_light.cpp:58-62,86`; `enhanced/lamp_light.glsl:45-50,62-82` | lamp list, pass eye | (d) **Worst silent break**: with eye = 0 the square never changes, so the lamps freeze round the origin. Take the corner from R, keep the buffer in world, and pass R (or corner - R plus a lamp offset) every frame |
| RT lamps' grid: corner snapped to 32 m | RS:824-862, `rt/scene.glsl:321-328` | `all_lamps_`, eye | (d) but rewritten every frame. Choose the squares from R in world, then write corner - R and lamp - R |
| RT lamp list, deduped by 4 m world cells | RS:785-815 (`all_lamps_`) | light files' vertices | (d) Stays in world |
| RT lamps from light files, listed lamps | RS:328-367 (`lamps_`), `rt_parking_areas.cpp:25-33,67-149` | course vertices, constants | (c) Stay in world. RS:717-781 (LampShown, AddLamps) compare them with the eye and cars: use R + rel, or lamp - R |
| RT course vertices kept | RS:900-936 (`kept_`) | course vertices | (c) World; used to find panels and signs |
| RT signs, deduped by `llround(position * 50)` | RS:945-1093 (hash :1011) | course vertices | (d) Stays in world |
| Signs handed to the shader | RS:1095-1134 | `mesh.signs` | place - R each frame |
| RT acceleration structures of the course | RS:1387-1416; `gpu/vulkan-rt/trace.cpp:401-510` | course vertices in world | (c) Keep. The instance's transform becomes `translate(-R)` (now identity, RS:1606-1634). The top level is rebuilt each frame anyway (`trace.cpp:512-602`), so no added cost |
| RT sky's instance, placed at the eye | RS:1625-1632 | eye | (a) Place at eye(rel), 0 for the main camera |
| Enhanced lamp list, deduped by 1 m cells | `native/lamp_beams.cpp:24-81` | light files | (d) Stays in world |
| Beams' lamps, eye subtracted in doubles | `lamp_beams.cpp:91-95` | list, eye | Already relative; must subtract R (+ eye rel), not the relative eye alone |
| Lamp shadow maps' lamps and course boxes | `native/lamp_shadows.cpp:21-42,67-94` | world | (c) Stay in world |
| Course's lamp shadow maps, drawn once and loaded each frame | `gpu/vulkan-enhanced/lamp_shadows.cpp:239-275` | mesh place - lamp place | Contents are relative to the lamp: **stay valid**. Draw with lamp and vertices both in world |
| Cars' lamp shadow maps, drawn every frame | `lamp_shadows.cpp:136-148,207` | car world, lamp world | **Mixes** a relative car with a world lamp: lamp - R here |
| Headlight maps: course pieces with identity transform, `CourseNear` against world boxes | `headlights.cpp:130-132`, `lamp_shadows.cpp:105,110-122`; push at `gpu/vulkan-enhanced/headlights.cpp:215-230` | `car_lights`, world vertices | **Mixes** a relative headlight with world course: transform `translate(-R)`, and test boxes with place + R |
| Lamp glows' instances (light files) | `enhanced/lamp_glow.vert:39-72` | world vertices, pass eye, VP | (c) As the course's vertices: subtract R in the shader |
| Course vertices in every shader that passes them on as world | `rt/course_lit.vert:32-37`, `rt/course_lamps.vert:29-34`, `scene/course_vertex_color_world.vert:61`; `scene/course_lit_projected*.vert:66/78` pass `world.xyz` | course vertices | `in_position - R`; VP without R's translation |

Lamp code uses the same lamps in two ways (maps kept in world, cars relative): the safest rule is "lists in world, minus R in doubles when written to a buffer".

### 3. Anything else fixed to the world or the origin (d)

| What | Where | What happens / what it needs |
|---|---|---|
| **Sky recognized by a VP with no translation** (`IsSky`: 4th column about 0, no depth test) | RS:556-565, called from BeginBuild :598-607 | **Breaks**: a main-camera VP looks the same once relative. The camera's own block is tested first, but any other block of a camera at R with depth testing off passes. Give the sky a flag in the draw or pass |
| **Absolute height in ProjectionPos.w** against `position.y` | `rt/scene.glsl:599`, `enhanced/course_lamps.frag:105`, `scene/course_lit_projected.frag:147`, `_bump.frag:163` | Easily missed: a scalar in a "direction" slot. w - R.y (writer: `HeightConstant`, already in the course inventory) |
| **Garage floor's plane** at world y 0 | `rt_garage.cpp:32,184-197`; `rt/garage_floor.frag:40-44` | Send 0 - R.y. The rest is differences; middle `more.xy` is from `car_places_` (relative) |
| Garage's fixed lamps round the origin | `rt_garage.cpp:20-30,137-144` | World constants: minus R |
| Listed parking lamps | `rt_parking_areas.cpp:25-33` | World constants: in the world list (section 2) |
| Lamp taken only if `y > 0` | RS:745-749 | y is lamp - car: safe with lamp and car in one space |
| Same part drawn twice, `world ==` / memcmp | US:212, RS:627 (neon), RS:650 | In one frame: holds only if every copy gets the identical subtraction. Subtract once per car part before copying |
| Parts grouped to a car by equal matrix, then nearest 1.75 m | US:565-630, RS:665-715 | In one frame: same condition. Better precision than now |
| Car light's owner within 1 m | RS:1251 | `car_lights` must use the same R |
| Headlight's own car: exact `std::equal` on `l.car`; body part > 1 m | `headlights.cpp:134-139,168` | Same |
| LED strip told by equal ends | `rt/scene.glsl:625` | Safe while both ends get the same math |

**No noise, hash or pattern by world position exists.** Every `fract`, `floor`, `mod`, `hash` in the live GLSL (`rt/`, `enhanced/`, `scene/`) was listed: they use `gl_FragCoord`, pixel plus frame, a ray's index or UI pixels. The two lamp grids are the only world cells in shaders.

#### Within one frame (a), safe if all share R

| What | Where |
|---|---|
| Near and far from the VP and eye | US:323-335, RS:1829-1906 |
| Occlusion (camera space) | US:429-450, `enhanced/occlusion*.comp` |
| to_world and eye for rays, debug, lamp shadows; `camera_ray` | RS:1918-1933, `rt/scene.glsl:1093-1148` |
| Point lights, mask and projector matrices, car lights, neon | RS:499-533,1238-1271,1418-1453; `rt/scene.glsl:219-247,595-739` |
| Lighting in the plain, car and enhanced shaders: eye - position, light - position | `scene/cars/lit.frag:374-382`, `scene/course_lit_projected.frag:166,197`, `enhanced/car_lamps.frag:894-1030`, `enhanced/headlights.glsl` |
| Beams and headlight beams (already from the eye) | `native/headlights.cpp:209-218`, `enhanced/lamp_beams.*`, `headlight_beams.*` |
| Billboards: eye - position, distance limit | `scene/sprites/billboard.vert:49-70` (kEye must use R too) |
| `WithoutProjections` zeroes directions and colors only | RS:1946-1981 |

Rays' own offsets (`first_free`, face normals) use mat3 parts and distances: they improve with small numbers.

### 4. VR and the plain backends

| What | Where | Class |
|---|---|---|
| `FrameView.eye_places` = pass eye + offset, "in the world" | made `vr/vr.cpp:301-307` (game thread), field `vr/vr.h:44`; read US:373,492 | (a) From R; the float sum gets exact |
| `SeesAround` memcmp of a pass's VP with pass 4's | `vr/vr.cpp:253-260` (game thread) | (d) In one frame. Passes that differ only by position could compare equal if each were at its own 0; right with one R |
| Eye, panel and around matrices; per-eye draws and scissors | `vr/vr.cpp:334-395`, `native/scene_draws.cpp:1343-1420`, `native/passes.cpp:2170-2186`, `gpu/vulkan-vr/eye_matrix.cpp` | Clip or head space: safe |
| OpenXR poses | `vr/openxr.cpp:138-147,446-569` | Room space: safe |
| `vr/garage_cabin.cpp`, `gpu/vulkan-vr/panel.cpp` | grep only | No eye or world places found |
| vulkan-vr's lamp_shadows, headlights, lamp_light, lamp_beams | diffed with enhanced's | Same for positions; only eye halves and bindings differ |
| vulkan-enhanced motion, car_mirror, lamp_light, headlights, lamp_beams .cpp | read in part | Copy the numbers through: safe |
| Vulkan, D3D11, D3D9 | grep | None reads positions out of blocks |
| D3D9's "position fix" | `gpu/d3d9/backend.cpp:2591-2611` | Viewport and half pixel, clip space: safe |
| D3D9 sends only constants that changed | `backend.cpp:2442-2466` | Safe; blocks changing each frame mean more uploads |
| HLSL headers (D3D11, D3D9 SM3) | not read here | Same math as the GLSL; must get the same R (course inventory, section 5) |

### Not covered / unsure

- `native/passes.cpp`: grepped and read in parts only; no world position found.
- `native/scene_draws.cpp`: read around blocks and VR draws; the rest grepped.
- `rt/car_lit.frag`, `enhanced/car_lamps.frag`: long material sections skimmed; the pattern search covers them.
- `gpu/vulkan-enhanced/motion_blur.cpp`, `occlusion.cpp`, vulkan-vr's `motion`/`occlusion`: not read (their shaders were).
- `rt_checks.cpp`: grepped; material blocks only. FSR's own shaders: not read.
- Whether any course draw other than the sky meets `IsSky` in a real frame once relative: not checked (needs a run).
- Whether garage and menu draws would get their own R or R = 0: undecided. R = 0 there would leave all garage constants as they are, but the switch must then count as a cut.

## Effects, sprites, overlays, UI and post

Read-only survey, 2026-12-24. Paths are under `itc_recomp/src/`. Short names: RO = `race_overlays/race_overlays.cpp`,
UP = `race_overlays/updates.cpp`, PF = `frame_pacing/per_frame_logic.cpp`, WS = `sprites/world_sprites.cpp`,
BR = `sprites/billboard_record.cpp`, DS = `draws/sprites/sprites.cpp`. "doc" = taken from `docs/functions/`, not re-read in the code.

**In one line:** everything world-space here goes through two places: `SubmitOurs` (WS:113-150: all race overlays, vertices already in the
world, identity matrix) and `ComputePassValues` (BR:110-154: the light glows). The minimap is a third (own camera, own matrices). Post, UI,
HUD, screen objects and the power graph hold no world position; the motion blur's previous view-projection is the one exception in post.

### 1. Every draw through the sprites' system

`Add` and `AddBillboards` (DS:196, 233) have these callers only (grep over `itc_recomp/src`).

| Caller | Draws | Vertices | Transform (block 0) |
|---|---|---|---|
| `SubmitOurs`, WS:146, from `SpriteRecord` / `SpriteListRecord` (WS:166, 187) | all race overlays (section 2) | **world**, 24 bytes, float x, y, z; made each frame | object matrix x pass VP (WS:113-115). The matrix is the identity `ResetSprites` writes (`sprites/sprites.cpp:32-81`); every overlay recorder resets its list first, and none was seen setting another |
| `RecordOurBillboards`, BR:290 | light glows | **world**: the light file's own places, 48 bytes an instance | pass VP as stored at +144 (BR:116, 154) |
| `AddColored`, `minimap/minimap.cpp:280-287`, from `TriangleRecordFlat` (:297-327) | minimap markers | **object** space: constant tables (:456-457) | marker matrix x minimap pass VP (`PrimitiveTransform`, :277) |
| `AddColored`, `power_graph/power_graph.cpp:105` | power graph lines | **screen** pixels | `ScreenTransform` (:97). It also computes a product with the pass's VP (:82) that nothing draws with |
| `RecordScreenRect`, `sprites/sprites.cpp:112-159` | the marker's screen rectangle | **screen** pixels | `ScreenTransform` (:136) |

The transform and camera blocks are found by content (`BlockCache`, DS:24-60), so a value that changes each frame costs an update, as it does today.

### 2. The race overlays: where positions are made and kept

One `CarOverlays` a car (doc: up to 7). All positions are float world. The updates run on logic ticks (PF:820ff); the recordings run every pass.

| Effect | First made | From | First rounded; is a relative value there? | Kept over frames | Recorded (quads made) |
|---|---|---|---|---|---|
| **Red trails** (ParticlesC) | `WorldPoint`, RO:4972-4982, called at RO:5100 (tick) and in `ParticlesCStep`, RO:5197ff (delta time, every pass) | model points 14-17 x the rigid body's matrix (`BodyMatrixCopy`, RO:4700-4720) | at `Vec4Transform` in `WorldPoint`. **Yes: the point in the car's space** (`OverlayViewPointPosition`) just before | **yes**: `ParticlesCEntryData` position and origin (`ParticlesCEmit`, RO:815-850), ring of 20, 300 with delta time. The newest takes the light's place and older ones are pulled along, differences of world floats (`ParticlesCUpdate` RO:3247-3296; `ParticlesCStep`) | `ParticlesCRecord`, RO:4512-4697 |
| **Particles B** (model points 4-7) | `WorldPoint` in `UpdateParticlesB`, RO:5036-5068 | points 4-7 x body matrix, x shifted | as above, yes | **yes**: entry +48, +64, each particle's position (`ParticlesBEmit`, RO:1093-1178); `+= velocity` each tick (RO:3159) | `ParticlesBRecord`, RO:4207-4490 |
| **Light sprites** (probably backfire: shown on vehicle +2504, `backfire_strength` beside it) | `UpdateLightSprites`, RO:5011-5033 | points 4-7 x body matrix | as above, yes | one place a sprite, reset each tick while shown (`LightSpriteSetPosition`, RO:488) | `LightSpriteRecord`, UP:3514-3914 |
| **Skid trails** (Trail) | `UpdateTrails`, RO:4867-4895 | wheel contact (`WheelContact`, RO:3331) + constant offset + lift | the contact is the wheel's track position, whose point is copied from the wheel's `mount_point` (`vehicle/vehicle.cpp:269`, set at `car_physics/vehicle_state.cpp:131`): already float world. A car-space value probably exists before that; not read | **yes, longest**: up to 500 `TrailPoint` of 128 bytes: position, last position, **both ribbon edges in the world** (`TrailAddPoint`, RO:963-1088) | `TrailRecord`, UP:3922-4543: corners from the stored edges |
| **Tire smoke** | `UpdateSmoke`, RO:5532-5625 | wheel contact + offset + wheel lift; also two axle midpoints as a region | as the skid trails | **yes**: puffs of 720 bytes, each particle its own world place (`SmokeEmit`, RO:1755-1918); `+= velocity` each tick (RO:3014-3028) | `SmokeRecord`, UP:2933-3313 |
| **Sparks** | `UpdateSparks`, UP:2270-2906 | the collision contact's position (UP:2534); box corners x body matrix choose the side (UP:2327-2419) | the contact is float world from the collision world; nothing relative seen (collision not read) | **yes**: position, origin, two last streak places (`SparksEmit`, RO:1543; `SparksUpdateStreak`, RO:1346-1525); `+= velocity` (RO:2688) | `SparksRecord`, UP:4553-5126 |
| **Marker above opponents** | `UpdateMarker`, UP:1504-1831 | the opponent's body position (UP:1678) + (box corner 0 - corner 2) + a constant height | in that sum. **Yes: the offset (corner 0 - corner 2 + height)** | no trail: one place (`MarkerSet`, RO:578), remade each tick | `MarkerRecord`, UP:5134-5849 |
| Car-model sprites | `UpdateModelSprites`, UP:753ff | box corners x body matrix | - | remade each tick | `ModelSpriteRecord`, RO:4025ff; always hidden in play (doc) |

The effects read the **rigid body's** matrix and position, never the car's draw block, so a swapped draw matrix doesn't reach them:
they'd be left in the world until they get a swap of their own.

#### What the recorders read of the camera (the question left in the main inventory)

All take the pass record at 0x826BAC00 + 592 x pass. Forward (+464) faces the quads; the eye (+400 to +408) appears only as `position - eye`.

| Recorder | Forward +464 | Eye +400..408 | Use |
|---|---|---|---|
| `SmokeRecord` | UP:3014 | UP:3147-3155 | a particle behind the camera is skipped: (place - eye) . forward < 0 |
| `TrailRecord` | UP:4067 | UP:4068-4079 | (point - eye) with forward: points not in front are skipped |
| `SparksRecord` | UP:4633 | not read (none in UP:4553-5126) | facing only |
| `LightSpriteRecord` | UP:3546 | UP:3551-3558 | behind the camera: not drawn |
| `ModelSpriteRecord` | RO:4070 | RO:4057-4065 | the same |
| `ParticlesBRecord` | RO:4257-4317 | not read | facing only |
| `ParticlesCRecord` | RO:4530 | not read | facing only |
| `MarkerRecord`, world quad (+288 = 1) | UP:5183 | UP:5188-5195 | behind the camera: not drawn; facing |
| `MarkerRecord`, screen rectangle (+288 = 0) | UP:5544 | UP:5552-5557, 5695-5710 | the **angle** between two flattened directions (`Vector::AngleBetween`) sets the pixel x: directions only, no projection matrix |
| `IsBehindCamera` (whether a red trail emits) | - | RO:4749-4752 | (point - eye) . (point - car), RO:4765-4770 |

Everything above is a difference or a direction: right if place and eye shift together, wrong if only one is swapped.

**The marker's own camera position (+272)** isn't a camera's: it's the **followed car's body position** (view slot 0), set by `UpdateMarker`
(UP:1821-1824), the only native caller. `MarkerRecord`'s screen rectangle uses it twice, both as
differences: the marker's place less it (UP:5627-5660), and, where a length is 0, it less the eye (UP:5690-5710). `UpdateMarker` also reads pass 0's eye and forward
(0x826AAC00 + 400, + 464: UP:1563-1623) for the marker's distance: a difference.

#### Render-only passes with delta time (PF:785-905)

- The camera passes of the last **logic** pass are copied back in for the recording, except those stepped this pass (PF:804-816). Where a pass
  isn't stepped, an old eye and old VP go with places that may be new.
- `MoveOverlayForRecording` (PF:639ff) moves the marker, its +272 and Particles B by `body now - body at the tick` or by a share of the
  velocity, written into the stored world floats and put back after. A second rounding in the world; the movement itself is a small exact-ish difference.
- `NoteOverlayTick` (PF:532) keeps each car's and the followed car's world body position from the tick for that.
- Smoke, skid trails and sparks aren't moved between ticks there.

### 3. The light glows

| What | Where | Notes |
|---|---|---|
| Lights' places | the light files, parsed in `LightFileToHostOrder` (`course_scenery/course_scenery.cpp:1853-1898`) | static map floats, no rounding of ours |
| **Cached on the GPU** | `QueueLightFile` (DS:165) -> `MakeMesh`, one mesh a file (DS:112-160) | world places kept for the file's life. Must stay in the world, with an offset, like the course's vertices |
| Fallback | DS:244-255: lights not in a light file's mesh are copied into the frame's vertices | also world |
| Per pass | `ComputePassValues`, BR:110-154: VP +144; view's axes; eye +400; look = target - eye; draw distance | block 0 = VP, block 1 = right, up, forward, eye, look. Cached per pass and frame (BR:166-190) |
| Drawn from | `draw_area.cpp:275`, `draw.cpp:370` (`course_scenery/`; the areas' lights, and the set's for draw entries 16-18), never in shadow passes | each pass with its own eye |
| **Also read by the render thread** | `native/rt_scene.cpp:340-367`, `native/lamp_beams.cpp:50-92` | lamp lists from the same meshes, compared with a world eye; covered in the main inventory's render part |

The lamp glows on **cars** (`car_draw/lamps.cpp`) are the cars' part, not here.

### 4. The shaders

| Shader | World use | Kind |
|---|---|---|
| `sprite.vert:33` | `transform * position` | transform only; no eye, nothing fixed to the world |
| `billboard.vert:51-58` | `eye - position`: distance and facing | difference only |
| `billboard.vert:69-76` | position + axes, then `transform` | needs `position - origin` before the transform if the mesh stays in the world |
| `sprite.frag` | none | - |
| `native/glsl/enhanced/lamp_glow.vert:41-70` | a hand copy of `billboard.vert`, plus `length(offset)` for the size | the same; a second copy to change |

No pattern fixed to the world. A changed `billboard.vert` has four copies: the SPIR-V, the HLSL (`native/generated_scene_sprites_hlsl.h:308-333`),
the SM3 HLSL (`native/d3d9_shaders/sm3_scene_sprites.h:301-326`) and `lamp_glow.vert`. With the lights left in the world, block 1 needs the
map's origin from the camera, and the eye becomes 0 (or the pass's eye less the main camera's).

### 5. Post, HUD, minimap, screen objects

| System | World position? | Where |
|---|---|---|
| **Motion blur's previous VP** | **yes** | `post_effects/record.cpp:354-391`: current +8080, previous +8144, moved on in logic passes; with delta time **lerped element by element** (:369-377); sent by `SetOldViewProjection` (:379). Its reader is the velocity pass (cars' and course's parts). Composite: screen only |
| Glow's star | no | `record.cpp:698-740` inverts the view and turns (0, 0, 1, **0**): direction only |
| Glow, filters, target filter | no | full-screen quads; the passes are read for `enabled` only (`record.cpp:293-299`) |
| Screen objects (nitrous fan and rings) | no | `screen_objects/record.cpp:139-147`, 160-175: the pass's viewport and pixels; strength from the speed (`race_update/race_update.cpp:647`) |
| UI, font, fades | no | `draws/ui/ui.h`: 1280x720 pixels |
| `draws/frame/` | no | targets, viewports, clears; `FlatRect` in pixels (`frame.h:92`) |
| Race HUD, alt HUD, mirror quad | none found | a grep for matrices, projections and body positions in `race_hud*/`, `alt_hud/` found none; files not read whole |
| Projecting a world point to the screen | **none** | `Matrix::ProjectPoint` has no caller outside `matrix_math/` and the harnesses; no sun or lens flare code found |
| **Minimap: the map** | yes | course path, identity x VP of pass 19 (`minimap/draw.cpp:135-143`, `Map` :150-199); main inventory's course part |
| **Minimap: point markers** | yes | `Points`, `minimap/draw.cpp:203ff`: the course file's points, y set to 0, made a matrix by `Translate` (:225) |
| **Minimap: car markers** | yes | `CarMarkers`: the vehicle's own +3312 matrix (:376-397), or a route slice's center for cars without one (:408-422) |

The minimap has its own camera 4,000 m above the followed place (main inventory, entry 19). Markers and map only have to agree with each
other: swap all three (map, points, cars) and its camera together, or leave the whole minimap in the world. Remade every frame, nothing kept.

### 6. Debug drawing

| What | World position? |
|---|---|
| `draws/test_draw.cpp:33-51` | no: a quad in clip space |
| `debug/` | draws nothing found; it logs, dumps and compares state. `WatchLights` (`debug/frame_state_diff.cpp:604`) watches words of the light files |
| `--rt_debug` (`native/rt_scene.cpp:1935`) | render thread's part |

### 7. What this means for the swap

1. **Kept places can't be stored camera-relative**: trails, smoke, sparks and particles live over many frames. They stay in the world and are
   swapped when recorded.
2. **One spot covers all overlays' vertices**: `OurVertex` (WS:155) subtracts, and `SubmitOurs` (WS:113) takes the relative VP. But by then each
   corner is place +- axis, rounded in the world (e.g. RO:4640-4680), so corners keep up to one rounding step of error. Subtracting from the place
   before the axes are added avoids it: seven recorders instead of one.
3. **What's attached to the player's car needs the exact gap**: the red trails' newest entry, Particles B, light sprites. Their car-space point
   exists in `WorldPoint`. The rest can take a plain subtraction.
4. **The sort key** is `-product[14]` (WS:150), from the VP's translation: it changes with a relative VP. All overlays of a pass have the same matrix, so
   the same key, and keep the order they were added in (stable sort, `draws/draw_order.cpp:86-93`). Whether other draws share their
   layers (270, 491, 53) with other keys: not checked.
5. The recorders' eye tests run on world values before the swap, so they can stay as they are if the swap is at 2's spot.

### Not covered / unsure

- Read in outline only: the lifted bodies `TrailRecord`, `SparksRecord`, `LightSpriteRecord`, `MarkerRecord`, `UpdateSparks`; the camera reads were
  checked, the corners' math wasn't followed line by line.
- Not read: how the collision contact's position and the wheels' `mount_point` are worked out; whether +3312 differs from the body's matrix.
- Not read: `race_hud_machine/`, `race_hud_object/`, `alt_hud/` beyond the grep; the lifted screen object steps `f8212F600`, `f8212F778`.
- Not checked: that all light files are found by `QueueLightFile` in play; split-screen passes 1 and 2; VR (it moves clip space by a matrix an eye, `vr/vr.h:84-88`).
- `docs/functions/` calls the overlays' trails "probably skid marks" (inputs: slipping wheels); not seen in play here.
