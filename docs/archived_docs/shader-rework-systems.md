# Shader rework: the other systems' maps

Step 4's groundwork for `shader-rework.md`: each remaining draw system
mapped as the course was ("The course's uniform data" there), by five
read-only agents on 2026-12-17 (by reading the code; nothing checked in a
run). Paths under `itc_recomp/src/`; slots are vec4 entries of a stage's
constant array. Each section: the draw path, the shaders and their uniform
data (name, source, writer, update rate), the vertex inputs, the passes,
what it means for the design, and open questions.

## The cars

Mapped 2026-12-17 by reading the code only; nothing was checked in a run. Paths are under `itc_recomp/src/`. Slots are vec4 entries of a stage's constant array.

**The short version:** a car part draws through the same recorders as the course set's model: `Recorder::RecordObject`, `RecordSceneLights` and a material recorder of its own, `Model::RecordMaterials`. Three things make cars harder than the course:
- They have real per-object transforms (the body, doors, wheels, needles and glows).
- Their point-light arrays are rewritten for each car in each pass.
- They draw into the projection passes (10, 11, 12, 20) that the course and the cars themselves later sample.

#### 1. Draw path

Per frame, `CarScene::Draw` (`car_scene_draw/scene_draw.cpp:1193`, `sub_820C5DE8`) runs in this order:
- `LightArrays` (`:540`): the scene lights, once a frame.
- `Projections` (`:747`): the projector, fit and light chunks.
- `PassLoop` (`:896`): for each pass description (table `0x82002DF8`, see section 4), it copies the pass's eye to `0x8265ECE0` and its view to `0x8265ECA0` (`:963-967`). Then for each scene model it runs `OtherHeadlights` (`:1027`) and `DrawModel` (`:1131`), which sets the sort keys and mask and calls `Car::DrawUpdate`.

`Car::DrawUpdate` (`car_draw/update.cpp:134`, `sub_820DAC68`) draws, in order:
- **Light kit** (neons, LEDs): `SceneLights::Draw` (`:383`, `sub_820DDE58`, `car_draw/light_kit.cpp`).
- **Parts:** `SceneParts::Draw` (`:400`, `sub_820E2EE8`), then `PartsPoints::DrawRace` (`car_draw/parts.cpp:874`, `sub_820E2760`) or `DrawFrontEnd` (`sub_820E2448`). These cover the body pieces, doors, mirrors, windows, engine, head and tail lamps with their glows (`car_draw/lamps.cpp`), and the shadows (`car_draw/shadows.cpp:112`, `sub_820E1D88`).
- **Light slots 2-5 cleared** (`update.cpp:403-425`).
- **Wheels:** `SceneWheels::Draw` (`:428`, `sub_820ECE28`, `car_draw/wheels.cpp`).
- **Interior:** `SceneInterior::Draw` (`:432`, `sub_820E53F0`, `car_draw/interior.cpp`): dial faces, needles, the digital speed, seats, roll cage.
- **Special cases:** the cockpit view's model draws only `SceneCockpit::Draw` (`car_draw/cockpit.cpp:154`, `sub_820DC498`); traffic draws `SceneTraffic::Draw` (`shadows.cpp:222`).

Every piece goes through `CarPart::Draw` (`car_draw/car_draw.cpp:318`, `sub_820D06F0`), then `Model::Draw` (`:162`, `sub_820D04E8`):
- `RecordObject` (`:227`; `scenery_lists/model_draws.cpp:864`, `sub_825953D0`).
- `RecordSceneLights` (`:230`; `model_draws.cpp:898`, `sub_82595490`).
- `Model::RecordMaterials` for groups 0 and 1 (`:260`; `model_draws.cpp:3477`, body at `:3234`, `sub_820CECA0`).
- Optionally `RecordShapeDepth` (`:305`).
- Each entry is handed to `RenderQueue::Add` under the keys `0x8296B90C`, `0x8296B900` and `0x8296B908`.

Depth and shadow pieces take `Model::DrawShapeDepth` instead (`car_draw.cpp:342`). With `--merge_draws`, `PartBatch` (`car_draw/part_batches.cpp:628`, `:791`) joins group 0 materials.

#### 2. Shaders and uniform slots

**Which shaders:**
- **Per-part pairs** come from the part file's pair table (`rec.shader_pair()`): `vs_00`-`vs_10` and `ps_00`-`ps_27` (`lit.frag` for 25, `unlit.frag` for 3).
- **Shared pairs 1000-1005** are assets 22801-22811 (files 00022800-00022811), selected at `model_draws.cpp:3296-3320`. Pair 1005 is forced when the model's +440 is set; 1004 draws with 1000's shaders.

| Pair | VS / PS | Probably |
|---|---|---|
| 1000 | `vs_14A3DA2062CEEF19` / `ps_A3888CA6DC7CAAAA` | the body paint: tx0 = vinyl sheet (+444), `BaseColor`, `refmasktx0`, sphere reflection, Fresnel, `dlshd00` |
| 1001 | `vs_14A3...` / `ps_375EE1E85E22C6A3` | paint with base color over tx0 (`sprefalphatx0`) |
| 1002 | `vs_0AA13C6A33820C28` / `ps_0E7B2A6B2E322308` | windows: tx0 plus the vinyl sheet as tx1, two-sided, 2 point lights; alpha set per draw |
| 1003 | `vs_14A3...` / `ps_0B0CB89AB60BE5C7` | `SPECULAR_ALPHA`, its texture swappable (+436 → +460) |
| 1004 | (1000's shaders) | category 2 paint |
| 1005 | `vs_E76C7F598230D74B` / `ps_4F4860F071E25904` | unlit tx0 (the cockpit's cabin window) |

The files for pair 1004 (`vs_C5A6...`, `ps_AFAA...`) are never bound, probably.

**Per piece, every pass** (the same recorders as the course):

| Slots | Name | Source | Writer | Rate |
|---|---|---|---|---|
| VS 0-3 | matWVPVS | world × the pass's view-projection (pass +144, or a frame copy of it) | `RecordObject` | per object, per pass |
| VS 4-7 | matWorldVS | the world: the block's +16 for the body; per-draw products for wheels, doors (+6016), the pop-up lamps (+3120), needles and glows | same | per object, per tick (glows per pass) |
| VS 8 | (eye) | `0x8265ECE0` | same | per pass |
| PS 0-3 | matView | `0x8265ECA0` (pass +16; `scene_draw.cpp:966`) | `RecordSceneLights` | per pass |
| PS 4 | EyePos | `0x8265ECE0` | same | per pass |
| PS 5-7 | DLightDir | `0x8296B950` | `LightArrays` (`scene_draw.cpp:540`) | per frame |
| PS 8-15, 16-23, 24-31, 32-39, 47-54, 55-62 | PntLightPos, PntLightAtten, SpotLightDir, SpotLightCone, PntLightColor, PntLightSpecularColor | `0x8296B9E0`, `0x8296BA60`, `0x8296BBE0`, `0x8296BC60`, `0x8296BAE0`, `0x8296BB60` | see the bullets below | per car, per pass |
| PS 40 | AmbientColor | `0x8265ED00` (the scene's +5280) | `LightArrays` | per frame |
| PS 41-43 | DLightColor | `0x8296B980` | same | per frame, probably constant |
| PS 44-46 | DLightSpecularColor | `0x8296B9B0` | same | per frame, probably constant |

Who writes the point-light slots (PS 8-62 above):
- **Slots 0-1:** the street lamps nearest the car, from `CarLighting::Gather` (`car_draw/lighting.cpp:223`, `sub_820C9170`; `:333-343`). It is called from the shadows (`shadows.cpp:127`) and the cockpit (`cockpit.cpp:145`).
- **Slots 2-7:** the other cars' headlights, from `OtherHeadlights` (`scene_draw.cpp:1027`).
- **Slots 2-5 again:** zeroed after the parts (`update.cpp:403`).

This resolves two of the course's open questions: the shader tables name PS 44-46 `DLightSpecularColor` (so `0x8296B9B0` is the directional specular color) and PS 64 `MatParam`.

**Per material**, from `ModelRecordMaterialsChecked`, which writes VS c9-c13 at `:3328` and PS c63-c67 at `:3405`:

| Slots | Name | Source | Rate |
|---|---|---|---|
| VS 9-12 | TexOffsetVS | per texture (0, 0, 0, 1), xy from the model's +320 table (index at +208) | load-once, or animated |
| VS 13 | MatColorVS | record +0 | changed by the paint passes |
| PS 63 | BaseColor | record +64 | same |
| PS 64 | MatParam | record +80 (y = reflection amount) | load-once |
| PS 65 | MatAmbientDiffuse | record +16, w = +88 | paint |
| PS 66 | MatSpecularColor | record +32 | paint |
| PS 67 | ModTexAlpha | the textures' third floats | load-once, or animated |

The material record changes in three ways:
- **When the paint changes:** `PartModel::SetPaint`, `SetPaintBody` and `ApplyPalette` (`material_passes/paint.cpp`; called from `load_poll.cpp:351-852`). This is load-time or garage work.
- **Per draw:** `SetAlpha` and `SetPair1002Alpha` change the record's +12 (the alpha) for windows and glow fades (`parts.cpp:86`, `cockpit.cpp:58`, `lamps.cpp:321`, `:571`, `wheels.cpp:1045`).
- **Per draw, other edits:** `SetMaterials` sets the glow color (`lamps.cpp:351`); `SetTexture` swaps in the digit textures (`interior.cpp:119-124`); `FlipCulling` changes the cull for mirrored wheels (`wheels.cpp:593`).

Render states 3 (blend), 96, 48, 100 and 56 (cull) and the samplers come per material (`:3323-3434`). Sampler 6 is the environment texture: `[0x8296B8F0]` (`scene_draw.cpp:845`; the shared assets' texture, else render target 1), or the provider's.

**State left by chunks.** The car's shaders also read state that other chunks leave in the array, never written by the car's own draws:
- VS 14-17 `matDLVPVS`, sampler 7 `dlshd00` and PS 77 `shadowMapSize`: the light's chunk (`scene_draw.cpp:837`; also `:528`).
- PS b0 `UseProjTex`: `cameras/cameras.cpp:1324`.

Depth and shadow draws use the pass chunk's shaders; PS 43 is the shadow weights `0x8265ED10`, written per car by `Gather` (`lighting.cpp:345-354`).

#### 3. Vertex inputs

From `vertex/variants.txt`:
- `vs_14A3`: position, normal, color, UV0, and the world position through `matDLVPVS` into `SHADOW_REG`.
- `vs_0AA1` and `vs_06`: add UV1 (probably the vinyl sheet's coordinates).
- `vs_08`: UV0-UV2.
- `vs_09`: a tangent (normal map `btx0`).
- `vs_10`: position and color only.
- `vs_04` and `vs_05`: color first.

Formats come at run time from `models::VertexDeclaration` (`models/model.cpp:281`). Each shape has streams 0, 1 and 2 (stream 1 is positions only, for depth) and an index buffer per material.

Where the vertex data lives:
- **Most parts:** the `.part` model files' blobs.
- **Skinned shapes** (command 22): the accessories.
- **Morphed wheels:** fresh vertex memory on every draw. `Model::MorphShape` (`car_draw/morph.cpp:172`, `sub_82595110`) allocates it through `WorkMem::AllocVertexBuffer`, and a worker job (`sub_820AC7F0`) blends it. This happens when the wheels record's +8 is set; otherwise the wheels were baked once at set-up.
- **Merged parts:** `PartBatch` keeps copies with 11 extra words per vertex.

#### 4. Passes

Race pass descriptions (image `0x82002DF8`):

| Desc | Camera pass | Group 0, 1, depth keys | Mask |
|---|---|---|---|
| 0 | 0 (main) | 167, 270, 163 | 0x1FF |
| 1 | 3 (mirror) | 51, 53, 163 | 0x9 |
| 2, 3 | 1, 2 (split screen) | 167/270 and 388/491 | 0xFD |

The front end has one description (pass 0, mask 0x119).

Within description 0, by mask bit:
- **Shadows** into pass 10 (the headlight projector's depth, bit 0x4).
- **Plain and planar shadows** into pass 11 (the from-above fit, bits 0x10-0x80).
- **The light kit** into pass 12 (the band fit, sampled as `prjtx1`).
- **Mirror and spoiler** into pass 20 (the light's orthographic shadow map, `light_matrix` × pass 20, bit 0x100; `parts.cpp:740`).

Cameras:
- Passes 0-3 come from `FromViewport`.
- Passes 10-12 and 20 get their +144 from `CarScene::Draw`'s `Projector::Build`, `TextureProjection::Fit` and `BuildOrtho` (`:688`, `:787`, `:808`, `:831`).
- The cockpit uses pass 0 directly.
- Glows are built facing each pass's view (`lamps.cpp:540-575`).

Whether cars draw into the velocity pass is unknown (see 6).

#### 5. What it means for the design

- **Camera per pass:** view-projection, view and eye, for 0-3, 10-12 and 20.
- **Lights once a frame:** directional light, ambient, specular. The point-light arrays don't fit: they are per car. Either a per-object light block (8 slot indices or values) or a global light list with per-object picks (street lamps 0-1, other cars' headlights 2-7, slots 2-5 off for wheels and interior).
- **Per object:** the world matrix, with wheels, doors, needles and glows as their own objects.
- **Per material:** MatColor, BaseColor, MatParam, AmbientDiffuse, Specular, ModTexAlpha and the offsets. They're uploaded when paint changes, plus a per-draw alpha (windows, glows) that should become a per-object value rather than a material rewrite.
- **Shadow and projection:** `matDLVPVS`, `shadowMapSize` and `UseProjTex` belong in the frame or pass block.
- **What doesn't fit:**
  - The morphed wheels: CPU-built vertices on every draw. A shader blend with weights would replace them.
  - Billboard glows built per pass.
  - Render-to-texture inputs: the reflection (sampler 6), the mirror (category 5, `CameraPasses::RenderTarget(0)`, probably), and the pass 10/11/12/20 maps the cars both write and read.
  - The vinyl sheet: a CPU-rasterized, DXT-compressed texture (`car_models/vinyl.cpp:110`, `decals.cpp`), rebuilt on edits.
  - Digit textures swapped per tick.
- **Difficulty:** harder than the course; about 6 shared shaders and 39 part shaders, all from `lit.frag` and `unlit.frag`, so a few hand-written ones would cover them. `PartBatch`'s per-part c0-c7 table (`render/state.cpp:555`, `native/passes.cpp:5058`) already works as a per-object transform array.

#### 6. Open questions

- What `UseProjTex` is during pass 0: if it's 0 there, `dlshd00` self-shadowing never applies in the main view.
- Which chunk's PS 77 a main-pass draw sees: the headlight's (key 20) or the light's (key 24).
- Who sets loop constants 30 and 31 (the light counts for the `ps_NN` shaders).
- Whether the cars draw into the velocity pass, and with what.
- Which render target id 0 and render target 1 (`0x8296B8F0`) are; whether sampler 6 is a sphere or a cube in races.
- Whether pair 1004's own files are ever used.
- Whether wheel morphing per draw happens in play (the wheels record's +8).
- The real vertex formats (log the declarations).
- Pass 20's draw: `ModelDraw` with `depth_too` records both the material entries and the depth entry under the shadow key. Which ones land in pass 20?

## Shadows and depth/projection passes

I mapped this by reading the code. Nothing was checked in a run. Paths are under `itc_recomp/src/`. Pass numbers are camera passes: `0x826BAC00` + 592 × n.

**What the passes are.** This is a correction to "Passes" in `docs/archived_docs/shader-rework.md`. It comes from `CameraPass::Init` (`cameras/cameras.cpp:799`, `sub_820A3DB0`), `SetUpSurfaces` (`:667`, `sub_820A2F40`) and the records at `0x82002D40`, read from `image/image_rdata.cpp`:

| Passes (records 0/1/2) | Size | Target | What | Sampled as |
|---|---|---|---|---|
| 10 / 13 / 16 (w1) | 1024 / 512 / 512 | depth only (id 2/5/8) | the headlight projector's shadow map | sampler 8 `plshd00`, VS 87-90 `matPLVPVS` |
| 11 / 14 / 17 (w2) | 512 / 256 / 256 | RGBA8 (id 3/6/9) | ground shadows seen from straight above, one layer per channel | sampler 9 `prjtx0`, VS 70-73 |
| 12 / 15 / 18 (w3) | 1024 / 256 / 256 | RGBA8 (id 4/7/10) | the light kit (neon, LEDs, spots) seen from above, which makes the colored light pools | sampler 10 `prjtx1`, VS 74-77 |
| 20 (w4, all three records) | 1024 | depth only (id 12) | the car's self-shadow map along the light | sampler 7 `dlshd00`, VS 14-17 `matDLVPVS` |

Pass 11's layers are split by channel. `FramePasses::Record` adds head 10 at bucket 4 (pair 0, Z off, color write mask 1), heads 11-13 at buckets 6, 8 and 10 (masks 2, 4, 8) and head 14 at bucket 12 (mask 15, Z on). The heads are in `frame_passes/record_part2.cpp:163` and `record_part3.cpp:96-110`; their buckets are in `frame_passes/record.cpp:72-86`. Between them, at keys 5, 7, 9 and 11, come the four shadow sets below, so each one writes its own channel. The course's pixel shader sums the four channels (`ps_A38DF64E59CB943C.frag:587-588`, a dp4 with 1s).

#### 1. Draw paths

- **`CarScene::Draw`** (`car_scene_draw/scene_draw.cpp`, `sub_820C5DE8`) runs once per main-thread pass. In a race it runs `SecondPath` (`:843`). For each record whose pass w0 is enabled, it calls:
  - `HeadlightProjector` (`:631`) for pass w1;
  - `SharedTextures` (samplers 11-15);
  - `Projections` (`:747`), which runs `TextureProjection::Fit` three times, for w2, w3 and w4.

  Each result is copied into that pass's +144 and recorded by `ProjectionChunk` (`:356`): a matrix upload, the sampler's states and its texture set to the pass's render target.

  The first path (`:441`, the front end) builds w4 with `Projector::BuildOrtho` instead (`:523`).

  `PassLoop` (`:896`) then copies each of the 4 pass descriptions (`0x82002DF8`) to the scene's +5072. Description 0 is pass 0 with shadow cameras 10 and 11, light kit camera 12, parts' shadow camera 20, and mask 511. For each scene model, `DrawModel` (`:1131`) calls `Car::DrawUpdate` (`car_draw/update.cpp:137`, `sub_820DAC68`).
- **Shadow shapes** come from `PartsDrawShadows` (`car_draw/shadows.cpp:110`, `sub_820E1D88`; called from `parts.cpp:889`). It first runs `CarLighting::Gather` (`lighting.cpp:223`, `sub_820C9170`), which finds up to 3 lights that cast a shadow and builds a planar shadow matrix for each with `Matrix::Shadow` (`:161`, `sub_82597FE0`). It then draws 4 depth draws per set, using the shapes `shadow_a_00` and `shadow_b_00`:

| Set | Pass | Key | Mask bit | World |
|---|---|---|---|---|
| 1 | 10 | 17 | 0x4 | the car's world |
| 2 | 11 | 5 | 0x10 | the car's world |
| 3-5 | 11 | 7 / 9 / 11 | 0x20 / 0x40 / 0x80 | world × light i's shadow matrix |

  Traffic does the same per part model in `SceneTraffic::Draw` (`shadows.cpp:220`, `sub_820E6A40`).
- **Tires**: `TireDepth` (`wheels.cpp:223`) draws into pass 10 under key 17 and mask bit 0x4.
- **Mirrors and spoiler**: `PartsDrawShadowed` (`parts.cpp:740`, `sub_820E1138`/`sub_820E1260`) draws depth-only into pass 20 under key 23 and mask bit 0x100. Its view-projection is the description's +112 (a translation against the light from `ScenePass::SetLight`, `sub_820C4EB8`) × pass 20's view-projection (`:770`).
- **Light kit**: `SceneLights::Draw` (`light_kit.cpp:200-250`) draws into pass 12 under key 14. These are ordinary part draws with their own materials.
- **Course**: `Scenery::DrawArea` (`course_scenery/draw_area.cpp`, `sub_820F3B70`) draws depth-only into passes 10, 13 and 16 (`:190-199`, mask 1). It also draws velocity depth into the main views (`:262`: types 0 and 1 at key 116, type 2 at key 119, when post effect 3, 7 or 11 is active).
- **Every depth draw** goes through `Model::DrawShapeDepth` (`scenery_lists/model_draws.cpp:1633`, `sub_82596D48`). That runs `Recorder::RecordObject` (`:864`) and then `RecordShapeDepthCheckedAt` (`:1515`, `sub_825960D0`).
- **Pass begins and ends**: `CameraPass::RecordBegin` and `RecordEnd` (`cameras/cameras.cpp:1335`, `:1404`) record each pass's targets, its clear and its resolve. Begin buckets: 16 (passes 10 and 13), 41 (16), 4/29 (11, 14 / 17), 13/38 (12, 15 / 18), 22 (20). End buckets: 20, 45, 12, 37, 15, 40, 24.
- **Motion blur**: `MotionBlur::Record` (`post_effects/record.cpp:361`, `sub_821363F0`) records the VS 100 upload. It then binds the velocity target, clears it to `0x80808000` and binds shader pair 32 (`:427`), at the blur's second sort key − 2. The resolve follows at that key.

#### 2. Shaders and uniform slots

The shaders for depth draws come from the pass, not the draw. `RecordShapeDepth` binds no shaders. Shader pair 0 (`vs_B2BD800956768112.vert` + `ps_4B65AAC8168F306F.frag`) is bound by head 7 at buckets 16 and 41 (with depth bias, no color targets) and by head 10 at bucket 4. Nothing binds shaders at pass 20's start, so pair 0 is still bound there (probably). Pair 0's vertex shader is position × `matWVPVS`; its pixel shader outputs PS 43 as the color.

The velocity pass uses pair 32 (`vs_13D2A485CE84A7A9.vert` + `ps_ECCA4F5E7E71FB5F.frag`). The light kit uses its parts' own pairs (not read).

| Slots | Name | Source | Writer | Rate |
|---|---|---|---|---|
| VS 0-3 | matWVPVS | world × the pass's view-projection (frame copies of pass +144) | `RecordObject` (`model_draws.cpp:864`, `sub_825953D0`) | per draw |
| VS 4-7, 8 | matWorldVS, eye | the world; `0x8265ECE0` | same | per draw (pair 0 ignores them) |
| PS 43 | DLightColor[2], used as the layer's weight | `0x8265ED10` = (1 − l0 − l1 − l2, l0, l1, l2) × the scene's lighting end, copied inline when the draw is recorded (`model_draws.cpp:1539`) | `CarLighting::Gather` (`lighting.cpp:358`) | per car, per description. **Not constant**: the course doc's row is wrong |
| VS 100-103 | matOldWVPVS | the previous tick's view-projection (blur +8144/+8080, from its camera pass +144) | `MotionBlur::Record` (`record.cpp:387`) | per frame (once per tick on logic passes) |

Projection chunks (keys from the records: 20, 12 and 15 sit beside each pass's resolve, 24 for pass 20; record 1 uses 150, record 2 uses 371):

| Slots | Name | Writer | Rate |
|---|---|---|---|
| VS 87-90, PS 77 | matPLVPVS, shadowMapSize (the size of pass w1) | `scene_draw.cpp:694` | per tick (the car's matrix) |
| VS 70-73, PS 68 | matTXVPVS[0], ProjectionPos[0] = (0, 1, 0, height) | `:793` | per tick (car and camera field of view) |
| VS 74-77, PS 69 | matTXVPVS[1], ProjectionPos[1] | `:814` | per tick |
| VS 14-17 | matDLVPVS | `:837`; front end `:528` (with PS 77 = pass 20's size) | per tick |
| VS 119+4k | matPLMVPVS (other cars' beam masks, sampler 11) | `course_scenery/headlights.cpp:312-330` | per tick, recorded again per area |
| PS b0 | UseProjTex | `cameras.cpp:1385` sets it to 1 at **key 161** (382 for passes 16-18); `:1468` sets it to 0 at 603 | per frame |

The b0 row corrects the doc: b0 is on while the main views draw, which is when the projected textures are valid. It is not on during the projection passes themselves.

Receivers:
- **Course** (pairs listed in the course section): samplers 8-11 through VS 70-90 and 119+.
- **Car materials**, pairs 1000, 1001 and 1003 (`vs_14A3DA2062CEEF19` + `ps_A3888CA6DC7CAAAA`, `ps_375EE1E85E22C6A3`, `ps_0B0CB89AB60BE5C7`): only `matDLVPVS`, `dlshd00` on sampler 7, and shadowMapSize.
- **Pair 6** (`ps_6E9AB15C8DAAAB83`) has `dlshd00` on fetch 10. Its user wasn't found.

#### 3. Vertex inputs

Depth draws read stream 1 only: the shape's +320, a positions-only stream (the skinned stream when skinned). The declaration comes from `VertexDeclarations::ForDepth` (`scenery_lists/scenery_lists.cpp:276`, `sub_82589970`: one declaration, or another for stream type 11). Skinned shapes add command 22 with their skin object. The index lists and render states 100 and 56 come from each material.

This data sits in the model file blobs (course areas, car part files, traffic). Merged objects use their copies (`scenery_batches::DepthShape`). Pair 0 and pair 32 each read one fetch, the position. Nothing here is built on the CPU per draw.

#### 4. Passes and their cameras

| Pass | Camera | Built by |
|---|---|---|
| 10/13/16 | perspective from the record's car headlight (eye = scene +5376 × the car's matrix, direction = −beam (`sub_820DAAC8`), field of view = scene +5436, far `[0x82002FA8]`) | `Projector::Build`, `scene_draw.cpp:631-700` |
| 11/14/17 | Fit straight down around the car, bounded by the main camera's frustum (pass w0 +368) | `:750-768` |
| 12/15/18 | Fit in a height band | `:770-792` |
| 20 | Fit along the light (race), orthographic (front end). Parts draw with an extra translation against the light | `:796-815`, `:523` |
| velocity | the main pass's current view-projection plus VS 100's previous one | |

The projections are per record, so split screen fills 13-18. All three records write pass 20, so the last enabled record wins.

#### 5. Design implications

- **Camera block per pass:** passes 10-12 and 20 (13-18 in split screen) need one view-projection each, set once per tick from the car's matrix and the main camera. The same matrices are also needed as a "projectors" block that the receivers read (the course's 70-90 and 119+, the cars' 14-17, ProjectionPos, the sizes). That block is per frame, once per tick.
- **Per-object transform:** the depth draws reuse the per-object world (car, wheel, traffic part, course identity). The planar shadows need world × light i's shadow matrix: either a per-draw product computed on the CPU, or the shadow matrix as a small per-car uniform (three matrices and the weights) applied in the shader.
- **Per draw:** the layer weight (PS 43) becomes a per-car value, with the channel picked by the set. It is cleaner to output the weight to a named channel than to rely on color write masks.
- **One depth shader** (position × view-projection × world) serves every shadow pass and the course's pre-pass, plus one velocity shader. Nothing here needs a material, except the light kit into pass 12, which uses its parts' own shaders.
- **Render to texture:** six small targets with fixed sizes and formats, rendered before the main pass. They already go through ids and resolves, so they fit our own render-graph passes.
- **Difficulty:** moderate. The geometry is static and positions-only, and the cameras come from known math. The work is in the ordering: the course and the cars draw into the same passes, so both systems must move together, or the bridge must keep the targets shared. The three-matrix planar shadow sets need care.

#### 6. Open questions

- Pass 20 has no shader-binding head at bucket 22. Confirm in a trace that pair 0 is still bound there.
- In the race, PS 77 is the last chunk's value (pass w1's size), but the car materials use it for pass 20's map. In split screen that gives 512 against 1024.
- Who uses pair 6, which samples `dlshd00` on fetch 10?
- Which shaders the light kit binds in pass 12, and whether neon is ever drawn in attract races (the trace shows that target cleared and never drawn).
- The motion blur's sort keys (+12, +8) weren't read, so the velocity bucket's 116 against the blur's key − 2 isn't confirmed.
- Whether the cars should get velocity: only course areas draw into the velocity pass.
- The values of `0x82002EF8` (front-end descriptions) weren't decoded beyond their first two rows.

## Sprites, billboards and particles

Mapped 2026-12-17 by reading the code only; nothing was checked in a run. Paths are under `itc_recomp/src/`. A slot is a vec4 entry of a stage's constant array. Every draw here is an inline draw: the CPU builds camera-facing quads in world space every pass, and the shaders only multiply by one matrix and sample one texture.

**Shaders.** Four shaders are compiled from HLSL at boot (stored compiles in `graphics/compiled_shaders.h:324-335`); they are not model-file shaders.

| Shader | Source | GLSL (hand-written) | Uniforms |
|---|---|---|---|
| `vs_EB69AFFB9A940463` | `0x82001778` (drawer VS 0; also `[0x82600A54]`, the billboards' VS) | `screen.vert` `POSITION=0 COLOR=1 UV0=2 TRANSFORM=matWVP` | `matWVP` VS 0-3 |
| `ps_9567C79307ACC6F5` | `0x82001078` (drawer PS 2; also `[0x82600A60]`, the billboards' PS) | `sprite.frag` `TEXTURE VERTEX_COLOR` | sampler 0 `Texture`, no float slots |
| drawer VS 1 | `0x82071D40` (no own entry in shaders.json: it dedups to another hash, probably `vs_3E4D3F93E10ABFFF` or `vs_100B3DED4CFC57D1`, pretransformed with no uniforms) | `screen.vert` `POSITION_3D/2D PIXEL_CENTER` (probably) | none; viewport transform off (render state 304) |
| drawer PS 0/1 | `0x82001548` / `0x820012F0` | `ps_46E16128…` / `ps_800BAA98…` (`sprite.frag`) | not used by this system |

The "drawer" is the primitive drawer at `[0x82970BB8]`. Command 13 `{type, vs index, ps index}` picks its shaders from the tables at `0x82970F2C` and `0x82970F44` (`graphics/replay_commands.cpp:200-215`). Command 15 then draws command 5's 24-byte vertices inline (`replay_commands.cpp:221-244`).

#### 1. Draw paths

**A. Light groups (the light glows' billboards), after the course areas**
- Course areas: `Scenery::DrawArea` (`course_scenery/draw_area.cpp:280-297`, `sub_820F3B70`).
- The course set: `Scenery::Draw` (`course_scenery/draw.cpp:332-355`, `sub_820F6068`).
- Both run only with mask `0x400` and outside shadow passes. They call `SetBillboardPass` (`scenery_lists/scenery_lists.cpp:269`, `sub_82148650`), which sets set+0 to the camera pass and set+4 to the queue layer (`key_b`).
- Then the call chain is:
  - `LightGroups::Draw` (`sprites/billboard_record.cpp:415`, `sub_82148658`): per group, a material on its stack (alpha mode 1024/64/32, blend mode 2/4) and its texture from the XPR (or its animation's current frame).
  - → `Billboards::Draw` (`:398`, `sub_8209CDB0`)
  - → `Billboards::Record` (`:320`, `sub_8209CC38`)
  - → `Billboards::RecordState` (`:168`, `sub_8209C1A0`): render states, the command 7, shaders and texture.
  - → `Billboards::BuildVertices` (`sprites/billboards.cpp:479`, `sub_8209C6E0`, inside interpolation's camera blend `interpolation/blend_state.cpp:5312`): command 10, then command 19 (DrawPrimitiveUP, quad list).
  - → `RenderQueue::Add` (layer = set+4, key 0.0).
- About 420 groups a frame.

**B. Race overlays (light trails, smoke, particles, sparks, light sprites, the marker)**
- Update handler → `RaceOverlays::Run` (`frame_pacing/per_frame_logic.cpp:508`, `sub_8215DEA0`). Updates run on logic passes only. The recording runs every pass, with the logic pass's camera passes (`0x826BAC00`, 21×592 bytes) put back around it.
- → `CarOverlays::Record` (`race_overlays/race_overlays.cpp:3433`, `sub_82122958`), which calls each child's slot 7 with a camera pass index. Split screen records passes 1 and 2; otherwise pass 0, plus pass 3 in view modes 1 and 2 (`:3588-3640`).
- The children:

| Child | Recorder | Output |
|---|---|---|
| `Trail::Record` | `race_overlays/updates.cpp:4259`, `sub_82129A08` | 2 sprite lists |
| `Smoke::Record` | `:2938`, `sub_8212ACF0` | 1 list, up to ~45 emitters |
| `ParticlesB::Record` | `race_overlays.cpp:4041`, `sub_8212BB20` | 1 list |
| `ParticlesC::Record` | `updates.cpp:3326`, `sub_8212C6D0` | 1 list |
| `Sparks::Record` | `:4890`, `sub_8212DFB8` | 2 lists ×8 |
| `LightSprite::Record` | `:3851`, `sub_8211EC18` | single sprite ×4 per car |
| `Marker::Record` | `:5471`, `sub_8212CE40` | single sprite, then `ScreenRect::Draw` |
| `ModelSprite::Record` | `race_overlays.cpp:3859` | none seen in play |

- Each recorder faces its quads to the pass camera on the CPU into a 0x10A00-byte list on its own stack (`SpriteList::Reset`, `sprites/sprites.cpp:31`). It then calls `Overlay::LayerFor` (`sprites.cpp:84`): 270 for passes 0 and 1, 491 for pass 2, 53 for pass 3. Then:
  - `SpriteList::Draw` → `SpriteList::Record` (`sprites/world_sprites.cpp:437`, `sub_82128750`; wrap `per_frame_logic.cpp:896`, which blends the corners between ticks).
  - or `Sprite::Draw` → `Sprite::Record` (`world_sprites.cpp:415`, `sub_821281A8`; wrap `per_frame_logic.cpp:1046`).
- Each record opens a chunk, records its states (`OpenAndRecordStates`, `:279`), records command 7, then per sprite commands 13 `{6,0,2}`, 5 (4 vertices) and 15. With `--merge_draws` the whole list is one triangle list `{4,0,2}` (`ListStates`, `:363`). The chunk is closed and handed to `RenderQueue::Add` with key = −c3.z.

**C. Screen rectangle** (probably the marker's off-screen arrow)
- `ScreenRect::Record` (`sprites/sprites.cpp:134`, `sub_82128E70`): command 13 `{6,1,2}`, four white vertices in pixels, command 15, layer 604.
- It was not seen in a 25 s attract race.

#### 2. Uniform slots

| Draw | Slots | Name | Source | Writer | Rate |
|---|---|---|---|---|---|
| Billboards | VS 0-3 | matWVP | identity × (camera pass +16 view × +80 projection), built on RecordState's 368-byte stack frame | `billboard_record.cpp:287-306` (`sub_8209C1A0`), both multiplies noted for interpolation | per pass, per tick (camera); re-recorded for every light group |
| Overlay sprites and lists | VS 0-3 | matWVP | the sprite's or list's +0 matrix (identity from `Reset`, probably never changed) × camera pass +144 view-projection | `world_sprites.cpp:275` `Multiply` (`MultiplyIntoList`, noted) | per pass, per tick; once per recording |
| Screen rectangle | none | | | | |
| All | PS | `Texture` sampler 0, no float slots | | | |

Textures:
- **Billboards:** the group's XPR texture (`SetTexture` stage 0), or stages 0-3 unbound. It is animated through the course's texture animations, so per tick.
- **Overlays:** the state word (sprite +224, list +0x109F4), an index into the 42 textures overlay 0 loads at +104. Per object.

Render states:
- **Billboards:** by alpha mode (alpha test, ref `[0x8266D090]`) and blend mode (`billboard_record.cpp:221-260`).
- **Overlays:** by +72 (`address_mode`, state 56) and +68 (`blend_mode`, states 72/76) (`world_sprites.cpp:248-272`); z-write off (48 = 0).

#### 3. Vertex inputs

| Draw | Layout | Fetches | Where it lives |
|---|---|---|---|
| Billboards | 28 bytes, declaration `0x826A50A8` (made by `Billboards::Init` `sub_8209BE88`) | 0: float4 position (world, w = 1); 1: D3DCOLOR (ARGB from the light's float color); 2: float2 UV (corners 0/1) | ring in the image at `0x8266D098`, 2 halves × 4,096 vertices, flipped every pass (`Billboards::FlipRing` `sub_8209BD18`); copied inline by command 19. The source data is the light file (static: position, color, width, height, 48 bytes a light), loaded once. The CPU culls by draw distance (pass +548) and facing (eye +400, target +416) and builds the quad from the view's right and up columns (`billboards.cpp:280-470`). |
| Overlay sprites | 24 bytes, drawer declaration `0x8266B2EC` | 0: float3 world position; 1: D3DCOLOR packed from 4 float words; 2: float2 UV (single sprite +208-220; lists use the choice words at +64080/+66080 and `size_scale`) | command 5 inline data in the command list, rebuilt every pass from corners the recorders computed that pass |
| Screen rectangle | 24 bytes | x, y in pixels, 1.0, white, u, v | inline |

#### 4. Passes and cameras

| Pass | Camera | What it gets |
|---|---|---|
| Camera pass 0, main view (course entries 16-18) | +144 / +16 / +80 / +400 | billboards and all overlays |
| Camera passes 1 and 2 (split screen) | the same, per pass | billboards and overlays |
| Camera pass 3, the 512×128 mirror | its own | overlays only, in view modes 1 and 2 (layer 53) |
| Shadow, depth and velocity passes | | nothing |

- The render queue sorts by layer, then by depth key.
- Probably the billboards are not in the reflection cube or mirror entries (6-12), since they're gated by mask `0x400`; not checked.

#### 5. What it means for the design

- **The camera block per pass is all the uniform data.** There is no per-object data (the world is the identity) and no lights.
- **Per-material data:** a texture plus blend and alpha states. Billboards have about 2-4 state combinations; overlays use their blend and address modes. This fits pipeline variants plus a texture binding.
- **Dynamic, CPU-built geometry every pass.** This is the main misfit with "meshes uploaded once":
  - **Billboards fit the new design well.** Their source is static per course: positions, colors and sizes from the light file. Upload the lights once as an instance buffer (or a storage buffer). Expand the quads in the vertex shader from the camera block's right and up vectors, and do the distance and facing cull in the shader (or keep it on the CPU as a visibility mask). The group texture comes from the animated texture frame. This removes `BuildVertices` (~12% of the main thread) and the 4,096-vertex ring. Effort: moderate. The cull must match: the facing test flattens y, and the distance is capped at the pass's far distance.
  - **Overlays are true per-tick simulations.** Trail points, smoke puffs and sparks are written by logic, and the corners are built facing the pass camera.
    - Simplest: a per-frame dynamic vertex buffer (one draw per list, as merged trails already are) plus the camera block.
    - Better: upload per-particle records (center, axes or size, color, UV choice) once a tick and expand them in the vertex shader. Interpolation then blends the particle centers, not the corners.
    - Effort: moderate to high. There are 7 recorders, each in lifted-style code (`updates.cpp`) with its own facing math.
  - **Screen rectangle:** a 2D overlay quad. It belongs with the HUD system, not here.
- **Not render-to-texture.** Everything draws straight into the passes above, through the render queue's layer ordering. A marker command per layer (270, 53, 491, and the billboards' `key_b`) would keep the order.

#### 6. Open questions

- Which hash drawer VS 1 (`0x82071D40`) dedups to; log the bound shader to find out.
- Whether any recorder writes a sprite list's +0 matrix after `Reset`. If none does, VS 0-3 is just the view-projection.
- Whether billboards draw into passes 3-9 (mirror and reflection) or only into 16-18 (the mask `0x400` per entry).
- Names and meanings of overlay render states 56/72/76 and of the `address_mode` and `blend_mode` fields.
- What `ParticlesB` and `ParticlesC` are on screen, whether `Trail` is light trails or skid marks, and which of these is tire smoke (`Smoke` probably).
- The billboard alpha modes in real data: always 1024/64/32, so the quad-list path always applies?

## The HUD and UI movies

Mapped 2026-12-17 by reading the code. Nothing here was checked in a run. Paths are under `itc_recomp/src/`. A "bucket" is `RenderQueue::Add`'s r5 (`graphics/render_queue.cpp:334`, `sub_8258EDC8`, range 0-2056). The replay walks buckets in order, sorting within a bucket by the f1 key and then the submission sequence. Every system below submits through that same queue.

**The main finding:** the HUD, the menus, the texts, the rear-view mirror quad and the upscale use **no uniform slots at all**. There is no command 7 anywhere on their path. Every vertex is built on the CPU every frame, already in screen pixels, and recorded inline into the command list. The minimap's markers are the only exception: each triangle carries a 4-slot matrix.

#### 1. Draw path

**UI movies** (race HUD, alt HUD, countdown, rival logo, pause menu and front-end menus):

- The race HUD machine's Draw handlers: `race_hud_machine/handlers.cpp:96` (`sub_8216C330`), `:147` (`sub_8216C5B8`), `:191` (`sub_8216CE00`).
- They call `RaceHud::RunMovie` (`race_hud/race_hud.cpp:12`, `sub_822141E8`) or `AltHud::RunMovie`. The rival logo goes through `race_hud/race_hud.cpp:31` (`sub_82211A28`).
- Then `UiMovie::Run` / `Draw` (`hooks/ui_movies_game.cpp:651` / `:610`; `sub_8211E1B8`, `sub_8211D280`), then `UiMovie::Update` (`ui_movies/update.cpp:21`, `sub_8211D2F8`), then `sub_8259FA00` (`hooks/ui_movies.cpp:357`).
- `DrawNode` (`ui_movies/draw.cpp:531`, `sub_8259F848`) walks the tree. Each node's 4x4 matrix, color and clip are folded on the CPU by `ApplyTransform` (`:74`, `sub_8259E6C8`).
- PIC nodes: `BuildPicture` (`:372`, `sub_8259ED40`). PRM nodes: `BuildPrimitive` (`:459`, `sub_8259F348`). Both transform the corners by the context matrix on the CPU (`debug::Vec4Transform`).
- Then `sub_8259EBE8` (`hooks/ui_movies.cpp:229`), then `ui_movies::RecordQuad` (`ui_movies/recording.cpp:102`; `sub_8259DAD0` textured, `sub_8259E098` untextured).
- `Submit` (`hooks/ui_movies.cpp:127`) hands the chunk to `[0x82970C18]` slot 4, which is the render queue's `Add`. The bucket is the node's +72 layer offset and f1 is 0.0.
- When a quad is clipped, and after every movie (buckets 678 and 148), `sub_8259D7B0` records a scissor reset and a state reset (`recording.cpp:188`, `:199`).
- TXT nodes: `QueueText` (`draw.cpp:242`, `sub_8259F770`), then `UiMovie::DrawTexts` (`ui_movies/texts.cpp:83`, `sub_8211CD90`), then `Text::Draw` / `Font::Draw` (`sub_8210A758`, `sub_8210A400`).
- `Font::DrawPass` (`strings_and_font/font.cpp:569`, `sub_82109EF0`) builds 6 vertices a glyph (`FontAddGlyph`, `:407`). It is submitted at `hooks/strings_and_font.cpp:251`, bucket = text params +116, + 1.

**Rear-view mirror quad:** `ui_movies/effect.cpp:57` (`sub_8211BEE8`). It is a blend-mode-4 quad over HUD node 19, textured with a camera pass's render target, bucket 597, through `sub_8259EBE8`. `RaceHud::SetUpMirror` (`race_hud_object/setup.cpp:71`, `sub_822135B0`) swaps the dashboard movie's texture 56 for the mirror target.

**Minimap:** `Minimap::Draw` (`minimap/draw.cpp:476`, `sub_820F5740`) runs from `Scenery::Draw`'s pass entry 19, into camera pass 19.

- The map itself: `Drawer::Map` (`:155`) draws course-set models through `SceneryDrawShape`. These are the course's shaders, already covered in "The course's uniform data".
- The point and car markers: `DrawMarker` (`minimap/minimap.cpp:440`, `sub_820F4888` / `sub_820F4BA8`), then `TriangleRecordFlat` (`:305`, `sub_8217C370`) with `RecordTransform` (`:265`, `sub_8217AEA8`). These are single commands on `[0x826D83D4]`, bucket 104.

**Upscale and final 2D pass:** `SceneTarget::RecordPasses` (`scene_target/scene_target.cpp:295`, `sub_8209B3D0`, once a frame, buckets 150, 602 and 121).

- `TexturedRectRecordFlat` (`:130`, `sub_8217AA98`) draws the 1024x576 scene texture as a 1280x720 quad with UV 0 to 0.8. That is the race's bucket 602.
- In the menus it draws the tiled frame (EndTiling, bucket 594).

#### 2. Shaders and uniform data

**The primitive drawer.** UI quads, the upscale and the minimap markers all draw through it (commands 13/5/15, `graphics/replay_commands.cpp` `SetUpDrawer`/`DrawerDraw`). Its shaders are compiled at boot from HLSL, and the stored copies are in `graphics/compiled_shaders.h`. The source tables are at `0x82970F2C` (vertex shaders) and `0x82970F44` (pixel shaders).

| Index | Source | GLSL (shaders.json) | Uniforms | Used by |
|---|---|---|---|---|
| VS 0 | `82001778` | `vs_EB69AFFB9A940463` (screen.vert, TRANSFORM=matWVP) | `matWVP` VS 0-3 | minimap markers |
| VS 1 | `82071D40`: `Pos.xy - 0.5`, z kept, w = 1 | probably `vs_3E4D3F93E10ABFFF` (screen.vert POSITION_3D PIXEL_CENTER) | none | UI quads, mirror, upscale |
| PS 0 | `82001548` | `ps_46E16128D157D50B` (sprite.frag VERTEX_COLOR) | none | untextured quads, minimap |
| PS 1 | `820012F0` | `ps_800BAA981E59B832` (TEXTURE) | none | not seen here |
| PS 2 | `82001078` | `ps_9567C79307ACC6F5` (TEXTURE VERTEX_COLOR) | none | textured quads, upscale |
| PS 3 | `82071A68` (depth to gray) | not in shaders.json | none | probably debug |
| PS 4 | `82071528` | `ps_96D33712FBEEAD32` (hue gradient) | PS 0-3 `StartPixel`, `EndPixel`, `StartY`, `EndY` | probably the vinyl color picker, not the HUD |

A quad's item is `[6 strips, VS 1, PS 2 or 0]`. The minimap's is `[4 lists, VS 0, PS 0]`.

**The font** (`Font::CreateShaders`, `sub_821088B8`):

- Vertex shader `82007730`, which is `vs_100B3DED4CFC57D1` (POSITION_2D PIXEL_CENTER, z = 0).
- One pixel shader per texture channel (`font +16568 + 4i`): `ps_958E44CCD28B2BE7` (x), `ps_CA0FB1474BA9BB09` (y), `ps_95CDB2FE143FD9E7` (z), `ps_E2CEF62EAE21A6AB` (w). Each is sprite.frag with VERTEX_COLOR and ALPHA_CHANNEL: the four font pages are packed into one texture's four channels.
- No uniforms.

**The only uniform data on this path:**

| Slots | Name | Source | Writer | Rate |
|---|---|---|---|---|
| VS 0-3 (single 7) | matWVP | the marker's matrix (+16 rows, car or point position and heading) x camera pass 19's view-projection (+144); noted via `BlendState_OnMultiply`, 0x8217AEDC | `RecordTransform` (`minimap.cpp:279`) | per marker triangle, per frame (7 triangles a car marker, 22 a point marker) |

**What the UI path sets instead of uniforms,** all per quad:

| What | Source | Rate |
|---|---|---|
| Transform | folded into the vertices on the CPU (node matrices via `MultiplyInto`, noted for interpolation) | per frame (each movie update) |
| Color | the vertex colors: context RGBA x node RGB x `0x82000C44` | per frame |
| Texture | the movie's texture table (context +96) by the node's entry; the mirror and upscale use render targets | per node; load-once except the mirror |
| Sampler min/mag filter | 0 or 1, by the context's "scaled" flag (+108) | per quad |
| Blend states | quad +68, modes 0-4 (`recording.cpp:66`): alpha, two additive-like modes, mode 3 with a blend op, mode 4 opaque with Z off | per node |
| Scissor | command 31 from the clip rectangle, or render state 200 = 0 | per quad |
| Viewport transform | render state 304 = 0 (positions in pixels) | per draw |

#### 3. Vertex inputs

There is one declaration for the drawer (`0x8266B2EC`, `PrimitiveDrawer::Init`, `sub_825A1438`) and the font's own (`0x826032F8`, the same 24-byte shape):

| Fetch | Format | What |
|---|---|---|
| 0 | float3 | position in 1280x720 pixels (z from the transform; 1.0 for the rects) |
| 1 | D3DCOLOR (ARGB) | vertex color |
| 2 | float2 | UV (left as is when untextured) |

Vertex data:

- UI quads and minimap triangles: written into the command list each frame (command 5, `AllocateVertices`).
- Glyphs: `AllocateBytes` + command 21, drawn as `DrawPrimitiveUP` (command 19) triangle lists, one draw a channel.
- Minimap markers: model-space triangles from constant tables (`0x826C5520` and the point table), made once.

Nothing comes from model-file vertex buffers except the minimap's map.

#### 4. Passes

| What | Pass | Camera |
|---|---|---|
| HUD, texts, mirror quad, rival logo | the final 1280x720 frame, after the upscale (bucket 602), ordered by node buckets | none (pixel space, viewport transform off) |
| Menus' UI movies | probably inside the predicated tiling (bucket 108, then EndTiling into scene target +24, drawn back at 594) | none |
| Upscale | 1280x720, bucket 602 (race) | none |
| Minimap markers | camera pass 19 (256x256 target), after the map's course draws | pass 19's +144 view-projection |

The minimap texture reaches the screen through a HUD movie picture, probably by texture swap like the mirror. Not confirmed.

#### 5. What it means for the design

- **No camera, lights or material blocks are needed** for the HUD and menus. One per-frame "screen" block is enough: the 1280x720 to target scale, replacing the -0.5 and the disabled viewport transform. Our renderer currently handles other resolutions by drawing the pass scaled; a uniform would make that explicit.
- **The geometry is entirely dynamic and CPU-built:** about 4 vertices a node, rebuilt every movie update. This does not fit "meshes uploaded once." The natural move is a 2D batch API: per frame, a list of (rectangle or vertices, color, texture, blend mode, scissor, bucket) appended into one persistent dynamic vertex buffer, drawn in bucket order with one pipeline per blend mode. This is far fewer state changes than today's chunk per quad.
- **Per-quad state** (texture, blend mode, filter, scissor) maps to a per-draw key, not to uniforms.
- **Minimap markers:** a per-object transform block (the marker's matrix) plus pass 19's camera block, or instanced triangles. The map reuses the course's move.
- **Render-to-texture:** the mirror (texture 56 swapped for a camera pass target), the upscale (scene target +24) and the minimap target all need our renderer's pass textures exposed as UI textures.
- **Difficulty:** low for the shaders (three tiny ones, already hand-written as screen.vert and sprite.frag). Moderate for the submission:
  - ~630 movie call sites reach one recorder (`RecordQuad`), one font pass and one textured rect, so three recorders change.
  - Ordering must keep the queue's bucket semantics while the HUD shares buckets with replayed systems (the mirror at 597 and the upscale at 602), so the marker bridge needs one marker for each bucket used.
  - The interpolation hooks (`BlendState_OnCopy`/`OnMultiply` in `ApplyTransform` and `QueueText`) and the per-frame movie replay (`--per_tick_ui_movies`) sit on this path.

#### 6. Open questions

- The buckets the HUD nodes actually use (+72 offsets), and how they sit against the upscale's 602 and the mirror's 597. Log them.
- Whether the menus' movies draw inside the tiling (108 to 594) or after it.
- How the minimap's 256x256 texture reaches the HUD (a movie texture swap?).
- `vs_3E4D3F93E10ABFFF` as VS 1 is inferred from the source; the `k8206EB20` label doesn't match `82071D40`. Confirm by log.
- What "cockpit overlay" means here. The cockpit dials are 3D needles drawn with the car (`docs/archived_docs/cockpit-dial-interpolation.md`), not UI movies; the race overlays and world sprites are the sprites system.
- PS 3 and PS 4's users. The drawer's indexed draw (command 16) wasn't seen.
- The quad depth (layer x `0x82071520`) is computed but never read by the recorders. Is it needed for anything?

## Post effects and full-screen passes

I mapped this by reading the code only; nothing was checked in a run. Paths are under `itc_recomp/src/`. "Pair N" is shared shader pair N. `Shaders::LoadAll` (`models/shader_pairs.cpp:47`) loads pair p from `BUILD_OUT` entries 3+2p (the vertex shader) and 4+2p (the pixel shader). The shader names below come from `shaders.json` and `glsl/post/variants.txt`. Every post effect pixel shader takes its data from pixel slots. The vertex shaders read no uniform slots, except the velocity pass.

**1. Draw path**

- **Effects in a race:** `Race::DrawStep` (`race_update/draw_step.cpp:104`, `sub_8215B4F8`) calls `PostEffects::RecordAll` (`sub_82133960`, the rewrite at `debug/frame_state_diff.cpp:815`).
  - It runs each effect at `0x826C5D80` whose camera pass is active (+588) and whose +52 is clear.
  - It calls the effect's vtable slot 0, then clears +48 and +8056 and flips +8060.
  - Effects 1-3 are the glow, the color filter and the motion blur (camera pass 0). Effect 14 is a target filter made at boot.
- **Recorders** (each records its own chunk and hands it to the render queue with the effect's sort key):
  - `post_effects/record.cpp:800`, `GlowRecord` (`sub_821379D8`). It is wrapped by `interpolation/glow.cpp` and calls:
    - `:622` `GlowRecordStar` (`sub_82136FA8`), which calls `:528` `GlowRecordStarPass` (`sub_82134060`) 8 times.
  - `:361` `MotionBlurRecord` (`sub_821363F0`).
  - `:229` `ColorFilterRecord` (`sub_821351F0`).
  - `:303` `TargetFilterRecord` (`sub_82135B50`).
- **Shared helpers** (`post_effects/post_effects.cpp`):
  - `RecordBeginStates` `:240` (`sub_82133340`) and `RecordEndStates` `:259` (`sub_82133608`)
  - `RecordTargets` `:272` (`sub_82133790`)
  - `RecordPixelConstants` `:288` (`sub_82133D00`)
  - `RecordPixelBool` `:303` (`sub_82133D70`)
  - `RecordTexelSize` `:315` (`sub_82133DD8`)
  - `AddQuad` `:333` (`sub_82133E30`)
  - `RecordResolve` `:375` (`sub_82133F58`)
- **Every frame:** `FramePasses::Record` (`frame_passes/record.cpp:92`, `sub_82096418`; tick handler 3) runs:
  - about 20 chunks of state resets: targets back, a Clear, default render and sampler states, pair 0, the viewport; no draws;
  - `RecordConstants` (`frame_passes.cpp:88`, `sub_82096360`);
  - `SceneTarget::RecordPasses` (`scene_target/scene_target.cpp:293`, `sub_8209B3D0`), whose rectangles go through `TexturedRectRecordFlat` (`:130`, `sub_8217AA98`).
- **Gamma:** not game code. `--xbox_gamma` is our own compute pass over the shown image (`native/passes.cpp:1218`, `glsl/gamma.comp`).

**2. Shaders and uniform data**

All slots are pixel slots unless marked.

| Effect / step | Pair: shaders | Slots read (name) | Source | Writer | Rate |
|---|---|---|---|---|---|
| Glow, bright pass, drawn twice into the 1/4 surface +8412 | 10: vs `7A210C9D` (`screen.vert`, position, color, UV), ps `0E2F6DFF` (`bright_pass.frag` GRID=4 MAXIMUM) | 32 `PS_CONSTANT_TEX_SIZE` | (1/w, 1/h, 0, 0) from the effect's size | `record.cpp:847` | constant |
| | | 33 `PS_CONSTANT_PARAM_0` (.x the threshold) | (+8440, then +8436; +8452 strength; +8456; +8476) | `:848-853` | per tick (`Glow::SetFromSpeed`, `sub_82133878`, from `sub_8215D2B0`); otherwise per race (`Glows::SetParams`, `sub_8228F0B0`); blended per frame by `interpolation/glow.cpp` |
| Glow, history cross-fade | 7: `7A21` + ps `E0D070FB` (`textured_color`) | none | the weight is in the **vertex alpha** (+8460, 0 on reset), written into the quad | `:870-889` | per tick, blended per frame |
| Star, 4 lines x 2 passes | 17: vs probably `7A21`, ps `61DB6B3F` (`weighted_blur`) | 0-7 `g_avSampleOffsets`, 16-23 `g_avSampleWeights` (16 slots each recorded) | built on the stack from the star definition and the camera's yaw (inverse of the camera pass's view) | `:588-591` | per frame (camera) |
| Star lines merged | 18: ps `9750599D` (`glow_combine`) | 33.y (strength), 34.x (limit) | 33 is **left over** from the bright pass; 34 = (+8444, +8448, 0, 0) | `:829` | per tick |
| Star blurred | 23, then 22: ps `4592974A` / `92A5199E` (`gaussian_blur` TAPS=5, horizontal / vertical) | 32 | quarter size | `:784` | constant |
| Glow added over the main view | 21: ps `CC253DC7` (`glow_add`) | 33.w (exposure, +8476) | left over from the bright pass | none | per race |
| Motion blur, previous view-projection | (a chunk of its own) | **VS 100-103** `matOldWVPVS` | +8080 on logic passes, else +8144 (the pass's +144 copied on) | `:383-404` | per tick |
| Velocity pass | 32: vs `13D2A485` (`model.vert`: `matWVPVS` VS 0-3, `matOldWVPVS` VS 100-103), ps `ECCA4F5E` (`screen_motion`) | VS 0-3 come from the scene's own draws | | `:427`; the pair stays bound for the course's draws at keys 116 and 119 | per tick |
| Motion blur composite | 33: vs `208503E5`, ps `7EB16456` (`motion_blur`) | 40 `POSTBLUR` | (+8208 0.4, +8212 0.035, +8216 0.5, `0x82008828`) | `:456-462` | constant (set by the constructor; split screen has its own values) |
| | | 41 `POSTBLUR2` | ((1/w)^2 x +8220^2, 0, 0, 0) | `:463-477` | constant |
| Color filter (the attract replay's sepia or grayscale, and fades) | 31: vs `F5BD719D`, ps `C5EDA6DC` (`final_color`) | 37 `GAMMA` | 1 / +8080-8088 | `:273` | per camera cut or style |
| | | 38 `CARIBRATE` | (+8120, (1 + clamp(+8112)) x tan, +8116) | `:280` | same |
| | | 39 `HSV_SCALE` | +8096-8104 | `:286` | same |
| | | b0, b1 | +8068, +8072 | `:287-288` | same |
| Target filter (effect 14: blurs render target 3, pass 11's projection texture) | 28/29 (or 24/25): `gaussian_blur` 5 (or 9) taps, vertical then horizontal | 32 | | `TexelSize` | constant |
| Frame defaults | none | VS 86, PS 76 | `0x8265ED20`, `0x8265ED30` | `frame_passes.cpp:88` | per frame |

- **Writers of the color filter's fields:** `ColorFilter::SetStyle` (`camera_modes/camera_modes.cpp:341`, `sub_82152108`) and `director.cpp:707-710`.
- **Scene target rectangles:** they use no uniform slots. They draw with the primitive drawer's shaders, vertex index 1 and pixel index 2 from the tables at `0x82970F2C` and `0x82970F44` (`graphics/replay_commands.cpp:212`). Those are probably the textured `sprite.frag` (not checked).

**3. Vertex inputs**

- **Effect quads:** rectangle lists of 3 vertices drawn inline (command 19), 40 bytes a vertex.
  - Layout: position (x, y in pixels, 1, 1), color (v, v, v, 1), UV.
  - The declaration is `[0x826C5DBC]`, from `0x826176C4`.
  - The CPU writes them on every draw into the effect's two 100-vertex buffers (+56 to +8055, flipped each frame), in host byte order.
- **Scene target rectangles:** 4 vertices of 24 bytes (x, y, 1, color `0xFFFFFFFF`, u, v) through the drawer (commands 13, 5 and 15), built on the CPU every frame.
- **Velocity pass:** the course's depth streams (positions only, from the model files).

**4. Passes and cameras** (the numbers are the rows of `gpu-functions.md`'s "A race frame's passes")

Everything here is screen space, except the velocity pass.

- **Pass 9, velocity:** the 512x288 16_16 surface +8072, depth +8076, cleared to `0x80808000`. It uses camera pass 0's +144, with the previous view-projection in VS 100.
- **Pass 10, main view:** the effects resolve it by the view's rectangle into texture id 1 (1024x576). The glow, color filter and motion blur share that texture and resolve into it again each time.
- **Pass 11, glow:** the 256x144 surface +8412. Its results are resolved into the history (+8408), 4 line textures and the star texture (+8384).
- **Pass 12, main view again:** `SceneTarget::RecordBoundTargets` (`record.cpp:914`) binds the 1024x576 targets again for pair 21. The motion blur and color filter draw onto whatever is bound at their keys (probably the main view).
- **Pass 13, upscale:** in a race, mode 1 sets bit 4.
  - The 1024x576 view is resolved into the scene target's 1280x720 texture (+24).
  - The saved targets come back.
  - A 1280x720 rectangle with UVs 0-0.8 is drawn at bucket 602.
  - Other modes:
    - bit 8, the menus: predicated tiling with EndTiling into +24, then a full-screen rectangle at 594;
    - bit 1: a clear;
    - bit 2: a 1280x720 resolve drawn back at 1024x576.
- **Pass 2, target filter:** the 512x512 8_8_8_8 projection texture, blurred twice.

**5. What it means for the design**

- **It fits as one post chain, not per-object blocks.** Nearly all of its uniform data is constant or set once a race. Only a small per-frame block is needed:
  - the glow: threshold, strength, history weight, exposure, the star's 16 offsets and weights;
  - the previous and current view-projection for velocity, taken from the camera block;
  - the color filter's three vec4s and two bools, uploaded when the style changes.
- **Uniform data carried across draws:** pairs 18 and 21 read slot 33 written for the bright pass, and the velocity pass reads data a different system records. Named per-pass blocks have to make these explicit.
- **Per-draw CPU vertices:** every quad is rebuilt per frame, and the history weight sits in the vertex alpha. A full-screen triangle with the weight as a uniform replaces them.
- **Render to texture throughout:** these are resolves out of EDRAM-style surfaces. On the new path each is a render pass into an image of its own (the 1/4 chain, 1/2 velocity, ping-pong on the star texture). Today the textures are shared by id (id 1 is copied several times a frame).
- **The velocity pass is really the course drawn again** (about 350-470 draws) with only a camera delta: `matOldWVPVS` has no world, so it is right only for world-identity geometry. This moves with the course: the course's depth draws plus a "previous camera" uniform. Or compute velocity from depth and the two cameras in one full-screen pass, which drops those draws, but that is a behavior change.
- **Difficulty: low to moderate.** It is a fixed chain of about 25 full-screen draws with known shaders, already hand-written. The hard parts:
  - the keys interleaved with the course's draws (velocity at second key −2, the composites at the effect's key);
  - the upscale and the drawer's rectangle, shared with the HUD and menus;
  - frame interpolation's hooks (`glow.cpp`, `BlendState_MotionBlurCopy`), which go with the queue anyway.

**6. Open questions**

- The pair 21 bindings may not match `glow_add.frag`'s comment, which names tx0 the glow and tx2 the scene:
  - the record binds sampler 0 to the frame copy (+8352), 1 to +8404 and 2 to the star texture;
  - check which is which in a dump.
- The bright pass draws twice into +8412 with blending off, so the first draw (threshold +8440) looks overwritten.
- The value of `0x82008828`: it is the quads' vertex color and `POSTBLUR.w`.
- Which target is bound for the motion blur's and the color filter's composites, and the effects' sort keys (the table at `0x826174A8`).
- Whether the cars draw into the velocity pass, and with which world.
- Pair 33's vertex shader asks for 3 UVs from a declaration with one; probably they alias.
- The drawer's pixel shader index 2: which `sprite.frag` variant.
- Whether ps `4B65AAC8` (pair 0, the frame-pass default) is ever drawn with.
