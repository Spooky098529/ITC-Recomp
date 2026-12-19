# Hot paths in host byte order (step 1 and waves A1 to D done 2026-12-13, merged into `main` cdedb87b)

Written 2026-12-04 on `d3d11-speedup`, after the low-end test PC's runs
(`docs/archived_docs/windows.md`, round thirteen). The waves and the last pass were done
2026-12-13 on `host-memory`, merged into `main` the same day.

Since the shader rework's step 5 (2026-12-18), frame interpolation's code
(`DrawState`, `CameraIds`, `blend_state`, the `--blend_while_drawing` and
`--log_motion_blur_velocity` flags) and the command list are deleted:
leads and leftovers below about them are history.

## The goal

The user's rule: **no byte swapping outside loads from the game's files**.
It matters on the hot paths, so this plan is limited to them: the code that
runs every frame in a race reads and writes the game's objects as host-order
C++ structs, and swaps only where data is loaded from the game's files (and,
for the saves, where they're read and written).

This is part of what E5 leaves (`docs/archived_docs/e5-native.md`, "What's left of step 10":
1,590 schema types still in the 360's layout, 112,420 guest loads and stores
in the lifted code, 24,268 in the hand ports). Here only the hot paths'
types are converted, not all of E5.

## Why

On the low-end test PC (512 KB L2, no L3) a pair of frames costs the main thread's
logic pass (~62 M cycles: the game's update ~28, its draw step ~21,
interpolation ~13) plus a render thread frame (~49), ~111 against the ~100
60 fps needs (`docs/archived_docs/windows.md`). The same code takes ~5-9x this PC's cycles
there, mostly memory latency. The hot paths still reach the game's objects
by 360 addresses (`guest.h`'s translation) in big-endian layout (`bswap` in
`Passes::State::Draw`, `guest::LoadWords`, `memory::LoadOverlay`,
`LoadHandleWords` in the low-end PC's profile).

## The hot paths (the low-end PC's `itc_068`, race seconds)

- Render thread: the render queue's replay and its command handlers
  (`graphics/render_queue.cpp`, `graphics/replay_commands.cpp`,
  `hooks/replay_commands.cpp`), `Passes::State::Draw` and the texture sets
  (`native/passes.cpp`), interpolation's constant replay
  (`BlendState_ReplayConstants`).
- Main thread: the draw step (`course_scenery::Draw` and `DrawArea`,
  `scenery_lists`, `car_draw`, `sprites`' billboards, `race_overlays`),
  interpolation's notes (`OnMultiply`, `Note`, reading the multiplies'
  matrices), the update (`race_world::Tick`, `vehicle::VehicleTick`,
  `car_physics`).

## The gap: who else touches a type

A type made host-order has to change in **every** function touching it, or
those functions read the wrong bytes. That includes:

- **Lifted code** (register-level C++ with raw guest loads and stores): it
  doesn't go through the schema's accessors, so a type it touches can't
  move until those functions are rewritten as typed C++ (or the type stays).
- **The command list**: written by ~50 recorders (hand ports and lifted
  functions) in big-endian slots, read by the replay. Its payload (command
  7's constants, inline vertices) can only go host-order once every recorder
  writes host order, and every reader (the replay, interpolation's notes and
  replay, the diagnostics) reads it.
- **Data loaded from files in place** (E5 step 5's blobs, kept in the
  guest's byte order): converted at load, so every reader of that blob type
  changes together.
- **What the GPU reads** (vertex and index data, textures): already swapped
  at upload; it stays as it is.
- **The saves**: their on-disk format is the 360's; swapped where read and
  written.

The E5 tools already find every function touching a type, raw accesses
included: the type measure (`tools/type_map.py`) behind
`tools/e5_movable.py` and `tools/e5_status.py`.

## The steps

1. **The list.** For each hot path above, the schema types (and raw
   addresses) it reads and writes, with every function touching each type,
   split into hand ports through the schema's accessors and lifted
   functions. Out of that, the types that can move now and the lifted
   functions blocking the rest. This sizes the work; nothing changes yet.
2. **The user's call** on the size and the order.
3. **Types that can move now**, area by area: storage host-order, swapped
   at load; each area checked before the next.
4. **The blocked types**: their lifted users rewritten as typed C++, then the
   type moved.
5. **The command list**, if the list says it's worth it: recorders and
   readers together.

Checks for each change: a build, an attract race, `tools/tick_replay.sh`
(the same game tick for tick against a baseline), a frame dump; the render
and main threads' phases (`--log_render_phases`) on this PC against the step
before (the user's call, 2026-12-13: no Wine or low-end PC measurement).

## Open questions

- How much of the low-end PC's time the swaps and address translation really
  are, against the hot paths' own data volume (interpolation's tables, the
  per-draw lookups): step 1 should measure it before step 3 starts
  (`perf` locally, counting the guest accessors' share of each hot
  function).
- Whether the command list's payload is hot enough to be worth its ~50
  recorders.

## Step 1: the list (2026-12-07, done)

A read-only survey of seven units (one per hot path) and a merge that
spot-checked the largest claims; the profiles were of this PC, an uncapped
attract race. For the user's call (step 2).

### 1. Summary

Profiles: this PC, uncapped attract race, 25 s (`hot_main`, `hot_render`, `br.tsv`). Nothing was run or changed for this merge.

- **Main thread.** Swaps plus address translation on the hot paths come to about **12–15% of the thread**. Each unit's estimate, with the overlap between units removed:

  | Area | Share of main thread |
  |---|---|
  | Draw step: scenery and models | ~3.4% |
  | Draw step: car draw, sprites, overlays | ~1.4% |
  | Physics and track | ~4.5% |
  | Race, AI and cameras, plus vector_library and matrix_math | ~5.0% |
  | Audio, input and framework | ~1.5% |
  | Overlap removed (library share counted twice) | −0.4% |

  The blob unit cuts across the others, so it is not added on top.
  - About 4.7% of the thread is out-of-line translation (memory::, guest::, owner_fields::, schema::). The rest is inline range checks and bswaps.
  - Of the total, about 1.6% is blocked by interpolation (its noted matrices, CameraPass, CarDrawBlock) and about 0.6% is command-list stores (step 5's).
- **Render thread.** About **0.5%** (0.3–0.8%), all of it once per tick in the tick's frame. DrawKept and the kept frame already work on host-order data. The thread's time goes to the Vulkan driver (53%), the kept frame's memcmp and memcpy (~25%) and interpolation (~6%).
- **How sure.** Per-type figures are ±30% (about 12 samples per 0.1%), and unit totals ±25%. Two units estimated their inline share by reading the code, not by annotation. Skid moves samples between neighboring functions. All of it was measured on this PC; on the low-end PC, which is latency-bound, the translation lookups (table chases) probably weigh more, but that isn't measured. The gains below are the cost each change addresses, so they are upper bounds.

### Spot-checks

I checked the three biggest claimed gains and the three biggest "movable-now" types against the code and the profile.

- **vector_library (claimed 2.2%).** The cost is real. Vec4ScaleTo does two ObjectBytes/HostObjectBytes lookups and 8 conditional swaps against 4 multiplies (`vehicle_accessors/vectors.cpp:424`).
  - Correction: it isn't a gain of its own. `GuestWords` already reads host-order ranges through a flag. Turning an operand's bytes fields host-order only flips that flag, and the HostElement lookup stays.
  - The cost only goes once callers pass host values to new overloads. About 2.6 of the library's 7.85% self time comes from car_physics. I count it under wave A2, at about 0.5% realized.
- **Vehicle (1.3%).** Confirmed: guest storage (embedded in the heap block, read inline with guest::LoadFloat).
  - Also confirmed: `debug/state_digest.cpp:92-93` memcpys the vehicle's +3312 and +2440 as guest bytes. A host-order Vehicle needs those swapped back for the digest, or a new baseline.
- **Model/PartModel (1.2%) and TextureProvider/XPR (1.1%).** Confirmed as translation. `XprGetTexture` (0.70% self) is an ObjectWords window plus 3 loads (`models/xpr.cpp:74`).
  - Correction: the blob unit's "model files 1.2%" counts the same functions again (scenery_lists and models swap samples, with command-list stores among them). Merged, it is about 2.3% translation for part models, providers and XPRs, about 0.25% header-block swaps, and about 0.4% command-list stores.
- **WallQuery frames (0.4%, movable).** Confirmed. DotTo and the wall tests read and write the query's stack frame (`track_wall_query.cpp:143`, `:413`).
  - The lifted WallHits only runs as a fallback (`hooks/collision_world.cpp:169-177`), so the frame stays on that path only.
  - Caveat: the track mesh, box and frame rows together claim 1.5%, but the blob unit counted only 0.47% of swap samples in track_collision. The real total is probably about 1.0%.
- **Car draw records (0.35%, movable).** Corrected. The records' named word fields are already host-order lone fields of host owners (SceneWheels' `kind`, `front_wheel` and so on; `OwnedWords::Load`'s class-4 path, `car_draw.cpp:93`).
  - The cost is DescribeHandle per record plus a class check per word. That makes it a translation-only change: carry typed owners (`direct()`), with no storage move.
  - Revised to about 0.3%.
- **RigidBody (0.35%, movable).** Corrected. Declaring its bytes fields as host-order f32 only flips GuestWords' flag, because the vector library still finds the body through HostObjectBytes.
  - On its own it is worth about 0.1–0.15%; more with the library overloads and typed callers (wave A2).

### 2. Types, deduplicated, ranked by gain per line

Gains are % of the main thread (M) unless marked R (render thread). "Lifted" counts lifted users or the lifted originals the hand ports fall back to. Seen-in-play marks come from `coverage/seen_in_play.txt`, which predates the lift; the draw unit used the attract logs instead.

| Type | Storage | Threads and paths | Est. gain % | Lifted blockers (count, seen) | Other blockers | Class | Lines |
|---|---|---|---|---|---|---|---|
| OverlayView (resolve once per update) | host | M, race_overlays updates | 0.22 | 0 (Bind 8215E2E0 builds the views only) | none | movable (translation only) | 150 |
| Model/PartModel + TextureProvider/XPR (owner resolved once, host structs) | bytes in host owners, guest order | M, car and scenery draws | 2.3 | 1+1 lifted users (not seen); 25 lifted originals as fallbacks | guest calls get the model's and provider's addresses; owners in 8 areas; TextureHeaders read by address by the renderer | blocked-other | 1,600 (likely low) |
| AnimationSet (course texture animations) | blob, one entry of ObjectPoolsBlock | M, FindAnimationByTexture | 0.14 | 0 | the swap must cover exactly this entry's extent | movable | 150 |
| TrackMeshFile and its records | blob | M, ground and walls | 0.75 | 4 (0 seen): 820F6C88, 820F7D70, 820F7E30, 820F7EE8 | loader lifted, but OnLoaded (sub_820F69B0) is a hand port; inner handles kept | blocked-by-lifted (small) | 850 |
| StateMachine table | bytes in 28 owners | M, game_modes dispatch | 0.15 (0.1–0.9: the two profiles differ 8x) | 0 | check that no owner reads the table bytes | movable | 200 |
| Delegates (RunLoop, App, FrameDriver) | guest/dual | M, tick handlers | 0.15 | 0 | goes best with HandlerMap | movable | 200 |
| X3DAudio structs | dual embeds of CarSound | M, car sounds | 0.27 | 2 (0 seen): 82481708, 82480780 | default curves are .rdata (host copy); DSP matrix goes to XAudio | blocked-by-lifted (small) | 400 |
| WallQuery / ground query frames | stack | M, track_collision | 0.4 (track_collision total likely ~1.0) | 0 (WallHits original as fallback) | hits go into CollisionHit (dual) | movable | 600 |
| Billboard light file (LightGroup, BillboardLight) | blob, file data in place | M, BuildBillboardVertices | 0.08 | 0 | other entries of the blob stay guest; the vertex ring output stays | movable | 120 |
| Render queue (queue, pass lists, sort array) | guest | M Add/PassListAdd (~0.2 of 0.7 self, unverified); R 0.08 | 0.2 M + 0.08 R | 3 (0 seen): 82590C48, 82590DE0, 820EF790 | embedded in the scene and font; guest frames | blocked-by-lifted (small) | 450 |
| Input + action mappers | host, guest-order bytes members | M, input update | 0.3 | 1 (0 seen): 8209F138 | none | blocked-by-lifted (small) | 500 |
| CarScenePoint / Vector16 | dual/guest | M, car_scene_draw | 0.15 | 0 | output matrices noted by interpolation stay | movable | 250 |
| Physics frames + vector_library/matrix_math host overloads | stack | M, vehicle step, rigid body, collision world | 0.85 (0.35 frames + ~0.5 library) | 0 in play (2 fallbacks never seen) | library address entry points kept for 33 lifted callers | movable | 1,650 |
| Car draw records (typed owners) | host owners; named words already host order | M, car_draw | 0.3 | 0 | matrices beside them stay guest (interpolation) | movable (translation only) | 600 |
| App states and lists | host/dual | M, app update | 0.25 | 8 (1 seen: 82118850) | states are other areas' objects behind guest vtables | blocked-by-lifted | 550 |
| BoxShape | dual | M, wall and box queries | 0.35 | 7 (0 seen): 820B9C30, 820BA1D0, 820BC560, 820BDA48, 820BDE40, 820BE4F0, 820BE8A8 | Place's 608-byte stack copy; replay snapshots | blocked-by-lifted (small) | 800 |
| CarSound family | host; bytes members guest order | M, car sounds | 0.25 | 1 (0 seen): 8210CDE8 | XAudio reads the send lists by address | blocked-by-lifted (small) | 600 |
| SceneryListItem + pointer arrays | physical memory, guest order | M, SortFast, ListAddNoting | 0.12 | 0 | list headers stay in Scenery | movable | 300 |
| Camera path files | blob | M, camera_modes paths | 0.12 | 0 (821540B0 is a false join in the measure) | attract race overweights TV cameras | movable | 300 |
| HandlerMap / RequestVector / RunLoop | dual/guest | M, tick loop | 0.17 | 10 (2 seen: 820925F8 FrameStart::OnTick, 82090A08 Framework::Init) | none | blocked-by-lifted | 450 |
| Image constants used by physics (constexpr) | image | M, tire forces and the step | 0.15 | 0 (lifted code keeps the image) | check each word is .rdata (kZeroVector may be .data) | movable | 400 |
| Vehicle (one host struct for 7 cars) | guest heap | M, physics + ~45 reader files | 1.3 | ~12 (0 seen) + 4 originals (820BFD30, 820ADE68, 82101FD0, 82211AB0) | breadth (150 hand ports); state digest; addresses passed to the libraries | blocked-other | 4,000 |
| RigidBody (host f32 fields) | dual | M, physics | 0.15 alone (more with A2) | 0 | RigidBody::Mass is shared with the render queue's sort | movable | 500 |
| Hand ports' frames (cameras, race_update) | stack | M | 0.2 (part noted by interpolation) | 0 | needs the library overloads | movable | 800 |
| TrackRouteFile | blob | M, route, AI, zones, cameras | 0.35 | 4 (0 seen): 820FB2B0, 8213AB40, 8213BDF0, 8213BE80 | readers in ~12 areas, all changed at once | blocked-by-lifted (wide) | 1,500 |
| RaceMode camera block (director, cameras, viewports) | bytes in host RaceMode | M, camera_modes | 0.35 | 9 (5 seen: 82166B40, 822282E8, 8215E2E0, 82151D20, 82107518) | Viewport read by 9 areas | blocked-by-lifted | 1,500 |
| AI driver table | guest heap | M, ai_drivers | 0.4 | 1 seen (8213C248 AiPath::NoteFixedSections) + 13 lifted copies | reads Vehicle and the route | blocked-by-lifted | 1,800 |
| Overlay effects without lifted readers (Smoke, Particles B and C) | guest heap | M, race_overlays | 0.12 | 0 (host_alloc in 82123450) | records write guest sprite lists | movable | 900 |
| Overlay effects with lifted readers (Trail, Sparks, LightSprite, ModelSprite, Marker) | guest heap | M | 0.08 | 5 seen (82129A08, 8212DFB8, 8211EC18, 8211E8C0, 82121CC0) + ~7 not seen | big costs are resets that don't swap | blocked-by-lifted | 1,100 |
| XAudio objects | guest (bump allocator) | M + audio thread | 0.25 | 16 (0 seen) | audio thread shares them; guest frames and calls | blocked-other | 3,000 |
| Shader objects | guest | R, ApplyLiterals, Draw | 0.05 R | 0 | microcode stays; caching literals per object is cheaper | movable | 300 |

**Wave D, not A to C: interpolation reads these by address** (section 3). matrix_math's noted operands (~1.1), CameraPass (0.25), the car draw's matrix blocks (0.15), CarDrawBlock (0.1), AppCamera (0.08).

**Not worth it.** The scenery lump (0.15), Collision* small types (0.25 together), RaceManager/RaceData (0.05), the audio lump (0.15), device resources (0.06 R), image tables (0.02 R), sprite lists (0.08: ResetSprites is store bandwidth), other blobs (0.05).

### 3. Proposed waves

**Wave A1: movable now, cheap.** About **1.8% of the main thread, about 2,900 lines.**
- OverlayView, AnimationSet, StateMachine table, Delegates, WallQuery frames, billboard light file, CarScenePoint/Vector16, car draw records, camera path files, scenery list items.
- No lifted rewrites.
- Two of them (OverlayView, car draw records) change no storage: they pass typed owners instead of addresses.

**Wave A2: physics typed pass.** About **1.3% of the main thread, about 3,350 lines.**
- First the host-order overloads of vector_library and matrix_math (about 450 lines). The address entry points stay for lifted code and interpolation's noted operands.
- Then the physics frames as host locals, RigidBody's fields as host f32, the image constants as constexpr, and the camera and race_update frames that nothing notes.

**Wave B: small lifted rewrites.** About **3.3% of the main thread plus 0.08% of the render thread, about 7,900 lines, 58 lifted functions** (all but 4 unseen).
- Track mesh: 820F6C88, 820F7D70, 820F7E30, 820F7EE8.
- BoxShape: 820B9C30, 820BA1D0, 820BC560, 820BDA48, 820BDE40, 820BE4F0, 820BE8A8.
- Track route: 820FB2B0, 8213AB40, 8213BDF0, 8213BE80.
- Input: 8209F138.
- X3DAudio and CarSound: 82481708, 82480780, 8210CDE8.
- HandlerMap: 82093638, 82093850, 82099BA8, 82099CF8, 8209A008, 8209A6E0, 82090350, 820905E0, **820925F8 (seen, every tick)**, **82090A08 (seen, at boot)**.
- App states: 820AD190, 820AD5B0, 820AD8D0, 820ADA70, 820ADB28, 820ADB80, 82118790, **82118850 (seen)**.
- Render queue: 82590C48, 82590DE0, 820EF790.
- AI drivers: **8213C248 (seen)**, plus 13 lifted copies: 821398C0, 8213A1B8, 82138FA8, 821392D8, 82139A08, 8213A200, 8213AB40, 8213BDF0, 8213BE80, 8213D898, 8213F7E0, 8213F868, 821462A0.
- The route's readers in about 12 areas make it the widest item. It could move to wave C.

**Wave C: big or blocked.** About **4.3% of the main thread, about 11,200 lines,** plus the command list.
- **Part models with providers and XPRs:** 2.3%, 25 lifted originals, guest calls that get the model's address, 8 owner areas.
- **Vehicle:** 1.3%, about 4,000 lines.
- **Model header blocks and the scenery and light files in ObjectPoolsBlock:** they share a blob with objects. Net about zero before step 5.
- **The rest:** the RaceMode camera block (5 seen lifted users), overlay effects with lifted readers, and XAudio.
- **Excluded:** interpolation's readers (about 1.6%), left for wave D.

**Wave D: interpolation's types, last** (added 2026-12-13, the user's call). About **1.6% of the main thread.** Not sized in lines yet.
- **Why last:** interpolation is native C++, but it identifies what it blends by 360 address. The multiply hook (`sub_8209BD50`) notes each product keyed by its operands' addresses and reads the matrices through them with `guest::` loads. A type it notes can't become a host struct with host pointers unless interpolation changes in the same step. Done after A to C, the types around these are already host-shaped, and the most delicate code in the port changes once.
- **Types:** matrix_math's noted operands (~1.1), CameraPass (0.25), the car draw's matrix blocks (0.15), CarDrawBlock (0.1), AppCamera (0.08).
- **What changes in interpolation:** the notes and their pairing keys no longer depend on 360 addresses, and the matrices are read host-order. The tick replay's patches (`BlendState_EvaluateKeptSources`) are built from the same notes, so they move with them.
- **What stays:** the constant replay's reads and writes of command 7's payload, since the command list stays big-endian (section 4).
- **Checks:** besides each wave's checks, `--tick_replay_dump_frames` (the kept frame at several amounts against the tick frame) and the cameras' cuts and the cars' parts paired by position seen in a drive.

### 4. The command list (step 5): not worth it

- **Render side:** the read side is at most 0.2–0.4% of the render thread (SetSamplerStates, SetConstants' SwapWords, Partition).
- **Main side:** the slot stores are about 0.6% (about 0.4% in scenery_lists, about 0.25% in sprites and car_draw).
- **What it takes:** about 75 recorders (57 hand ports and 2 lifted on CommandList +48, plus AllocateBytes' and AllocateVertices' users) and 24 lifted single-command handlers.
- **Interpolation:** its constant replay reads and writes command 7's matrices by address (LoadMatrix/StoreMatrix at the payload, +64 and +128), which is interpolation's own blocker.
- **What stays big-endian anyway:** inline vertices are GPU data.

Recommendation: drop step 5. The only thing it would unlock is a host-order model header block, which is worth about 0.25%.

Two small wins need no storage change:
- Read the render queue sort's key directly instead of through RigidBody::mass_bits (0.03% R).
- Cache ApplyLiterals' records per shader object.

### 5. Open questions for the user

1. **Scope:** answered 2026-12-13: every wave, in order, A1, A2, B, C, then D (interpolation's types) last.
2. **Lifted originals the hand ports fall back to** (25 for models and providers, 4 for Vehicle, WallHits and others): answered 2026-12-13: they're lifted users of their type like any other, rewritten as typed C++ with the rest, or deleted where a log shows they never run.
3. **Vehicle and the tick-replay digest:** answered 2026-12-13: the digest swaps the 68 bytes back to the 360's order when it hashes, so old baselines still match. It runs only with `--state_digest` (off by default, `debug/state_digest.cpp`), so players never pay for it.
4. **Interpolation-blocked types** (about 1.6% of the main thread: the noted matrices, CameraPass, CarDrawBlock): answered 2026-12-13, they move last, with interpolation, in wave D.
5. **XAudio** (a rewrite of about 3,000 lines for 0.25%, shared with the audio thread): answered 2026-12-13: included, in wave C. The 0.25% is the main thread's share only; the audio thread (the mixer, resampler, reverb and codecs walking its objects) wasn't profiled, so it probably understates the gain.
6. **Low-end PC:** measure wave A1 on the low-end PC (or under Wine with `--log_render_phases`) before committing to A2 and B? All of these figures are from this PC, where the latency-bound lookups weigh less. Answered 2026-12-13: no gate (every wave is done) and no Athlon measurement; the waves are tested on this PC.

## Running the waves as swarms (2026-12-13, the user's call)

Each wave runs as a swarm, as E5's steps did (`docs/archived_docs/loops/e5-loop.md`; the
script `itc_recomp/tools/workflows/e5-step3-swarm.js`), except where a wave
doesn't split. A wave's workflow starts only when the user asks for it.

| Wave | How it runs | Why |
|---|---|---|
| A1 | One swarm, an agent per type or pair | About 10 independent types, no lifted rewrites. |
| A2 | The lead first, then a swarm | The host-order overloads of vector_library and matrix_math (about 450 lines) come first, done once by the lead; then the physics frames, RigidBody and the image constants split across agents. |
| B | One swarm, an agent per type family | Track mesh, BoxShape, route, input, car sounds, HandlerMap, app states, render queue, AI drivers, each agent rewriting its own lifted functions. The route reaches about 12 areas: one agent alone, or merged last. |
| C | A few large units | Vehicle (about 150 hand ports read it), part models with providers and XPRs, the RaceMode camera block, the overlay effects, XAudio. Few agents with clear file ownership; Vehicle possibly alone. |
| D | No swarm | Interpolation is one system: one agent or the lead. |

How a swarm runs:

- **Units share no files.** Units are cut from the type measure
  (`tools/type_map.py`, `tools/e5_movable.py`), and a scheduler never runs
  two units holding the same file side by side. The agents edit the one
  working tree, as E5's swarms did (worktrees were planned, but each would
  need its own full build of the lifted code).
- **Agents don't build or run the game.** The lead builds once the units
  are in, fixes what doesn't compile, and runs the checks ("The steps").
- **Leftovers:** each unit's report names what it left (below), and a
  later unit gets the leftovers its work clears.
- **Size:** under 10 agents per workflow (the session's guideline). A1 and
  B each fit one workflow, C a smaller one.
- **Records:** each swarm's reports go in `docs/archived_docs/loops/` (as
  `e5-step4-reports.md` did), and each wave's results go here: the types
  moved, the lifted functions rewritten or deleted, and the main thread's
  share before and after (`--log_render_phases`).

**Native code takes pointers** (the user's call, 2026-12-13, during wave C):
between native functions there is no reason to pass a 32-bit 360 address.
As a type moves to host, the native functions that take it get real C++
pointers (`VehicleData*`, `VehicleWheelData*`) as parameters, and the
handle is turned into a pointer once at the boundary: in the
`ITC_NATIVE_ENTRY` adapter for a lifted caller, or where the handle is read
from a field still in the 360 layout (a 4-byte pointer word lifted code
reads). Addresses stay only on calls to and from lifted code and in stored
360-layout fields. Waves A1 to C's functions are brought to this in the
follow-ups and the last pass.

## Wave A1 (2026-12-13, done)

One swarm of nine units (the script as run: `itc_recomp/tools/workflows/hot-path-a1-swarm.js`),
then the lead's build and checks. Commit 552ed009; 28 files, about 1,600
lines added and 600 removed. It built with no fixes needed.

What changed, by unit:

- **Overlay views:** the race overlays' updates (CarOverlays::Update,
  UpdateMarker, FindModel) resolve the view once and read its words from the
  host struct (`race_overlays/updates.cpp`).
- **Scenery list items:** distance, mask, object and the pointer arrays'
  slots host order (`course_scenery::list_items`); the key stays 360 order.
- **Texture animations:** `FindAnimationByTexture` scans a host-order copy
  of each animation's texture word, rebuilt after a course set loads.
- **The StateMachine table:** the walk compares raw words with the key
  swapped once (no swap or class check per word); the table stays 360 order.
- **Delegates:** the tick handlers reach AppDelegate and FrameStart through
  `direct()` once, not the out-of-line path.
- **The wall query:** WallHits' native path keeps the query and its callees'
  temporaries as host locals (`HostWallQuery`); the lifted fallbacks copy
  in and out.
- **Billboard light groups:** the group header translated once; the lights
  stay 360 order (see the leftovers).
- **Car scene points:** the Vector16 points' host array found once per walk.
- **Car draw records:** `car_draw::OwnerScope` carries the scene's owner
  through its draw, so records skip the per-record lookup.
- **Camera paths:** TV cameras read a host-order copy of the path file made
  at `CameraPath::OnLoaded`; the blob stays for the lifted fallbacks.

Checked: the build; two attract races' state digests equal the baseline's
(the build before, two runs equal to each other) on every tick both reached;
the handles' raw-access warnings the same 4,096 lines; a frame dump at race
tick 300 drawn correctly. `--log_render_phases`, uncapped, against one
baseline run: main thread work a tick 8.18 against 8.28 and 8.40 Mcycles,
render thread 3.79 against 3.77 and 3.79 Mcycles a frame: within the runs'
noise, as expected on this PC (the survey's estimate was about 1.8% of the
main thread, an upper bound).

## Wave A2 (2026-12-13, done)

One workflow (`itc_recomp/tools/workflows/hot-path-a2-swarm.js`): the
library step (one agent), a build (one agent: clean on the first try), then
six units side by side. Commit 2c551138; 24 files.

- **Library:** host-order overloads of the vector library and the matrix
  math on `vector_library::Vector` and a new `Mat4`, sharing one template of
  steps with the address versions, which stay for lifted code and
  interpolation. Matrix::Copy and Rotate* get none (interpolation notes
  them). A1's duplicated `Direction` deleted (its callers use the overload).
- **Rigid body:** its eleven per-tick vectors and matrices are host f32
  fields (schema `car-physics.toml`), read through `host_body.h`'s
  `BodyVector`/`BodyMatrix`; `rigid_body.cpp`'s per-tick functions take a
  host path for host bodies (every body in play).
- **Vehicle step and physics, vehicle update and state, collision world,
  cameras, race update:** frame temporaries as host `Vector`/`Mat4` locals
  through the overloads (dead frame stores dropped), and every per-tick
  `.rdata` float as a constexpr with the same bits (`float_ops.h`,
  `vehicle_rdata.h`, local tables). `.data` words (kZeroVector among them)
  are still read by address.

Checked: the build; two attract races' digests equal the baseline's on every
tick both reached; the raw-access warnings unchanged; a frame dump at tick
300 the same as A1's. Phases (uncapped, main thread work a tick): 8.43 and
8.39 Mcycles, against 8.28 and 8.40 for A1 and 8.18 for the one baseline
run; render thread 3.74 and 3.73. Within noise on this PC.

## Wave B (2026-12-13, done)

One workflow (`itc_recomp/tools/workflows/hot-path-b-swarm.js`): nine units
side by side, each giving the lifted functions on its hot path typed ports
with `ITC_NATIVE_ENTRY` entries, then the lead retired them. Commits
3b281938 (the units) and 087f5cf6 (the retirement: 52 lifted functions and 7
originals gone, lifted 3,715 -> 3,663, about 10,000 lines fewer).

- **Track mesh:** a host copy of the mesh file made at `OnLoaded`, the
  ground frames and the ground callback's result (`HostGroundResult`) host.
- **Box shape:** BoxShape's words named and in host order, the box paths
  ported, fallbacks `820B81C8`, `820B72C8`, `820BB868`, `820B7B60` retired.
- **Track route:** the route file's host copy (`track_route/file_words.h`).
- **AI drivers:** 11 entries for the per-tick lifted callees.
- **Input:** the input manager's and mappers' members in host order,
  `8209F138` ported.
- **Car sounds:** X3DAudio ported, the curves' fields f32.
- **Handler map:** the run loop a host type, 10 ports.
- **App states:** 9 ports.
- **Render queue:** the pass lists host (`ListAccess`), 3 ports.

Checked: the build; two attract races' digests equal the baseline's on every
tick both reached; no error lines; a frame dump at tick 300 the same as A1's
and A2's; the raw-access warnings gained one (a RunLoop's +0, a leftover).
The phase runs first showed the render thread ~23% slower, but alternating
render thread profiles of B and of A2 built on its own gave the same cost
(A2 2.55 and 2.40 Mcycles a frame, B 2.40 and 2.43): a busy machine during
those runs, not the change.

## Wave C (2026-12-13, done)

One workflow (`itc_recomp/tools/workflows/hot-path-c-swarm.js`): six units
side by side, then Vehicle's core alone, then its readers in two halves;
then two follow-up agents on Vehicle. Commits 3b7195f0 (the units), d81ef4c9
(the retirement: 32 lifted functions and 22 originals gone, lifted 3,663 ->
3,631), 2ed4d97f and 7f95417e (the follow-ups).

- **Vehicle:** a host object in host order (seven in one host array), its
  vectors and matrices f32 fields, its wheels, axles, car data, steering
  record and status embedded host types read through
  `car_physics/vehicle_host.h`; the state digest swaps its words back when
  hashing. The per-tick physics reads members, and its chain takes
  `VehicleData*` (the lookup once at the top or in the entry adapters: "Native
  code takes pointers" above). Readers in the AI, car sounds, HUDs, overlays,
  race world and race states read the host structs too. `Vehicle::ApplyInput`
  fully native (seven lifted helpers ported).
- **AI driver table:** its ten fallback originals dropped (none can fail with
  the native heap), its r13 parameter gone, its raw reads' owners found. The
  table itself is still in 360 order (a leftover).
- **Camera block:** the camera path files host order in place (no copy),
  their six fallbacks and two more removed, `CameraDirector::SetState3`
  ported.
- **Overlay effects:** six per-tick lifted bodies ported (the light and
  model sprites' updates and records, the trail's, sparks' and marker's
  records).
- **XAudio:** CarSound's reverb and output maps host order, 15 small XAudio
  slots ported.
- **Scenery pools:** the light file and the texture animation set swapped to
  host order once at parse (the animations' host copy dropped);
  `Lights::FindNearest` and the billboards read them without swaps.
- **Part models:** `XPR::FindTexture` and `Model::SkinShape` ported, the
  provider's owner resolved once per draw. Model, PartModel and the XPR
  words themselves stay as they are (about 20 readers in other areas: a
  leftover).

Checked: the build; two attract races' digests equal the baseline's on every
tick both reached, after the swarm, after the retirement and after each
follow-up; no error lines; a frame dump at tick 300 the same as before. The
swarm's first build stopped at boot (Vehicle::Reset and three other clears
zeroed a host object through a helper for the old blocks; fixed with
`memory::FillWithHandles`). Phases: right after the swarm the main thread
did 9.5 Mcycles of work a tick against about 8.2: the physics still reached
the now-host Vehicle by address, a handle and layout lookup per access. The
first follow-up (members) brought it to 8.0 to 8.2, the second (pointers) to
7.1 and 7.8. Render thread 3.7 throughout.

## Wave D (2026-12-13, done)

One workflow (`itc_recomp/tools/workflows/hot-path-d.js`): one agent on
interpolation's interface, then two side by side on the noted types.
Commit 32e68ce9 (original `8209C6E0` retired).

- **Interpolation: identity apart from data.** A note keeps the 32-bit key it
  pairs by (the operand's 360 address, a handle or a guest frame address:
  the same number as before), and takes the matrices in host order from the
  caller (`NotedMatrix`, data overloads of `BlendState_OnMultiply`, `OnCopy`
  and `MotionBlurCopy`; matrix_math's noted host overloads of `Multiply`,
  `Copy` and `Rotate*` with `MultiplyIds`, `CopyIds`, `RotateIds`). Nothing is
  read at the key when data is given. `LoadMatrix`/`StoreMatrix` read a host
  object's lone-f32 matrix fields in host order. The billboard builder's
  fallback dropped.
- **Cameras and vehicle:** Camera::Update's, CameraPass::Update's and
  CameraAnim::Matrix's frame matrices and turns, Car::TickUpdate's wheel
  matrices, steering angle and axle position, and Vehicle::SyncFromBody's
  three products as host values, noted under their old addresses;
  `MatrixMultiplyTranslation` and `QuaternionToMatrix` host overloads.
- **Car draw:** every noted multiply and copy in `car_draw/` and
  `car_scene_draw/` hands interpolation its data
  (`car_draw/noted_matrices.h`), the draw block's operands found once per
  draw; the box in `ExtendHost` loaded and stored once.

Checked: the build; three attract races' digests equal the baseline's on
every tick both reached; no error lines; rendered frames compared pixel by
pixel with a baseline taken before the wave (`--tick_replay_dump_frames=3`
at tick 300: the tick frame and the kept frame at two amounts): every
difference within the baseline's own run-to-run noise (0.0001 to 0.0002
mean), and each run's kept frame at the tick's amount equals its tick frame
as closely as before (0.000065). Phases: main thread 7.4 and 7.8 Mcycles a
tick, render thread 3.7 (as after wave C). Not yet checked: a drive by the
user (the cameras' cuts, the cars' parts paired by position), as the plan's
wave D asks.

## The last pass (2026-12-13, done)

One workflow (`itc_recomp/tools/workflows/hot-path-last-pass.js`): nine
agents, one per area, worked through all 136 entries of the Leftovers list
below. Commits a84a09bf (the edits) and a00ead87 (4 lifted functions and 24
originals retired: the app states' layer slots and counts, the render
queue's warning path and guest-list constructors, and fallbacks taken only
with a flag off or a native-heap allocation failing). Outcomes: 32 cleared,
17 found already cleared by a later wave, 17 kept because lifted code reads
or calls by address (step 10), 63 kept for another reason, 7 not done (all
set-up code, none per tick).

Checked: the build; attract races' digests equal the baseline's on every
tick (before and after the retirement); no error lines; each run's kept
frame at the tick's amount equals its tick frame as closely as the
baseline's (0.000065); frames against the baseline differ by the dump's
amount (the timed dump landed at 0.019 and 0.025 where the baseline's landed
at 0.020), and the frames look right. Phases: main thread 7.4 and 7.5
Mcycles of work a tick, render thread 3.7.

### What is left after the plan

The entries above stay in the list as they were written; what keeps each is:

**Kept by lifted code (step 10 clears them):**

- The StateMachine table: Small item cleared: StateMachineHandle
  (game_modes) takes an optional `part_bytes` out-parameter and hands back
  the found part's 20 bytes inside the machine's host table (only when
  MachineWords::RawTable() covers them, the case where ObjectWords read them
  as plain guest-order words anyway). Deliver
  (frame_pacing/game_messages.cpp) builds its words from them with a new
  memory::ObjectWords::FromPlain, so the second handle lookup per handler is
  gone.
- OverlayView's per-call lookups: Vehicle is host now, so the accessors
  already read host structs (schema::Vehicle(...) direct(), TryInVehicle).
  The one view lookup a call that is left is the boundary: SpeedKmh,
  RacerFlags, RacerId, VehicleWord340 and the others are entries that take
  the view's 360 address from lifted-shaped callers (updates.cpp's register-
  form bodies through direct::, and lifted code).
- Viewport and entry fields: Viewport is still origin = "file" on guest
  pages (camera-modes.toml). Lifted StageLoadTick (82166B40) and
  CourseView::Draw (822282E8), both still in lifted batches 008 and 012,
  read it raw.
- The ground callback's result on the address path for lifted callers:
  Unflip's part is cleared. VehicleUnflip now takes the ground result as a
  host HostGroundResult (CollisionWorldCallbackHost) and builds its matrix,
  rows, quaternion and lowered position as host locals through the existing
  host overloads (SetIdentity, Vec4Copy, Vec3Cross, Vec3NormalizeSelf,
  QuaternionFromMatrix).
- BoxShape stays dual (every word now has a name and is in host order):
  Lifted f820BF690 (batch_004, about 720 lines, never ran) still copies a
  BoxShape onto its guest stack at r1+256 and calls the box's functions on
  it, so BoxShape has to stay dual. CollisionShape::Place's 608-byte stack
  copy could move to host, but that alone wouldn't let BoxShape stop being
  dual.
- The route file's blob is kept in 360 order beside the host copy (memory
  doubled for the route file): Lifted readers of the route blob are still
  there: f820FA8F8, f820F9DD0 (batch_005), f820F8FA0 (batch_029) and
  82166658 (batch_008). So are the fallback originals c820AB498, c820C3608,
  c820F2D28, c820F5740, c820F9768, c820F9B48, c820FE598, c820FEFB0,
  c82145B08, c82155288 and c82162330.
- X3DAudio's 360-shaped stack frames: the prologue saves, back chains and
  vector temporaries (frame+80 and others) stored and read by address:
  X3DAudio's frames (Pan's prologue saves and back chain, Curves' default
  curve at frame+80/+96, Matrix's and Cone's temporaries) are still written
  and read by address. The Vec helpers take addresses, and
  X3DAudioCalculate's direct entry is shared with the lifted sound-cues
  caller sub_8259D160, which hands in its own frame and structures.
- The run loop's requests (12-byte elements in the block RequestVector
  allocates through PtrList::AllocateNodes) are still guest heap memory in
  360 order, read per request by ForEachRequest and CopyRequest through the
  Request view: Partly cleared: the RequestVector::PushBack fallback
  original c8209A930 is gone from all four sites (the 8209A930 entry and
  AddRequest in hooks/framework.cpp, AddRequestStep in hooks/app_states.cpp,
  FrameDriverAddListener in hooks/frame_driver.cpp). RequestsPushBack hands
  back only on an allocation refusal, the size limit or a broken vector
  (first past last), so those now stop through a new
  framework::RequestsPushBackRefused (logs, then abort).
- The layers' walks still build guest stack frames (AppCalls::in_frame) and
  pack iterators and functors on them as the original does: The functors and
  slots the layers' walks call are still lifted: 820ACD40, 820ACE80,
  820ACEC8 (lifted/batch_004.cpp) and the modes' state vtables. They take an
  r1 frame and write their parameter save areas, so the walks must keep
  building the original's frames.
- Viewport and entry fields (cameras' ViewportUpdateEntries, SetZoom,
  SetRoll, Set, LookAt, FromViewport) still read guest-order heap pages:
  Viewport stays on guest pages because lifted 82166B40 (view_mode) and
  822282E8 (entries+72) read it raw; both are still lifted. Typed accessors
  and host storage need those two ported first.
- The CameraDirector block (RaceMode +10512, 77,392 bytes: director,
  TvCamera, chase, view and intro cameras, cutscene) is still guest-order
  bytes in the host RaceMode: Lifted RaceMode::Init (82151D20, batch_007)
  and the destructor (82107518, batch_005) still hand the CameraDirector
  block's address (RaceMode +10512) to the member constructors and
  destructors. Every camera_modes port reads the block in guest order
  through it.
- Lifted code and other areas' hand ports that read Vehicle by raw guest
  loads now take the handle raw-access path (correct, logged once per type
  and offset): Lifted 82160880, 821653E8, 82166658 and 82216850, and the
  originals kept as fallbacks, still read Vehicle with raw loads through the
  handle's raw-access path (correct, logged once). Only step 10 or the
  lead's re-emit changes that.
- RaceStates::LinkTick (82166658) is still lifted and reads Vehicle
  car_flags, body and status+8 by raw loads, every tick in free run (kind
  2): RaceStates::LinkTick (82166658) is still lifted and is tail-called
  from lifted FreeRunTick. Free run can't be checked with the attract race
  or the tick replay.
- 821653E8 (RaceTick's 0x8 check) and 82216850 (PreRaceUpdate's kind 4) are
  lifted readers of Vehicle that are never seen in play: 821653E8 and
  82216850 are lifted readers reached only through lifted originals and
  never seen in play. Step 10.
- The r3 convention: Lifted callers read r3 after the entry adapters
  (kR3Vehicle/VehicleR3). It clears only when they are typed.
- The per-object recorder's world (r5) is read by address in
  BeforeRecordObject, and written back by address under
  --blend_while_drawing (off by default): The recorder (825953D0) is still
  entered from lifted code, for example batch_004.cpp's two
  Recorder::RecordObject calls, which pass the world in r5 as an address.
  LoadMatrix already reads both 360-order ranges and host lone-f32 fields,
  so nothing is needed until a caller has a matrix with no handle.
- camera_modes' noted matrices on the CameraDirector block and frames:
  chase.cpp's four MatrixMultiplyTranslation(address) calls (out f+160,
  f+208, f+112; translation written at f-80) and its RotateY(f+144, f+144,
  c.look_angle_address(), f-80); views.cpp TargetTrack's Copy(last_turn,
  turn): chase.cpp's MatrixMultiplyTranslation calls and its RotateY on the
  look angle take their inputs from the CameraDirector block (turn, point,
  look_angle) and store results into Viewport. Both stay guest-order because
  of lifted code: RaceMode::Init and the destructor (entry 77), and 82166B40
  and 822282E8 (entry 76).

**Kept for another reason:**

- The box in `ExtendHost`: Wave D already took most of this: BoxFromPoints
  loads the box once and stores it once per walk, so its words are no longer
  swapped per point. What's left is that the box sits in
  TextureProjection::Fit's 360 stack frame.
- `Fit`'s frame and the Vector16 header: Fit's frame is still guest-stack
  locals, and every native Vector16 function and BoxFromPoints takes its
  addresses. Wave D's noted multiplies already hand interpolation their
  data; the frame addresses are only identities now.
- Vector16::PushBack and InsertN's element copies: Same as 127. Each element
  copy is one inline granule-table lookup (ops::TryLoad4/TryStore4), about 8
  pushes per Fit and a few Fits a frame.
- The camera path evaluation frames: The stated reason is gone:
  HermiteBasis, Curve::Evaluate, Key::Vec3, CameraPath::Evaluate and
  RoutePoint (82293A48, 820AC060, 820AC1D0, 820AC248, 820ABDA8) have no
  lifted callers left, only their ITC_DIRECT_ENTRYs. What keeps the frames
  now is a stale stack read: CurveEvaluateIn's kind >= 3 path returns the
  stack word at f+80 as the stack holds it (whatever an earlier HermiteBasis
  left there).
- The scenery list items' key: Same as 99. Two things keep it.
- WallQuery's schema type and the fallbacks' copy in and out: Same blocker
  as 42. The six originals (820FF1B0, 820FDF38, 820FDC18, 820FC3C8,
  820FC900, 820FC188) are still the non-box fallbacks (the 820FF1B0 entry
  falls back to c820FF1B0), so LoadWallQuery and StoreWallQuery and the
  WallQuery schema type stay.
- ModelDraw's part model header word and PointsTail: The ModelDraw header
  word and PointsTail read the part model, which belongs to another owner
  (Model/PartModel bytes are still in guest order inside host owners).
  Clears together with 91.
- RigidBody's address fallbacks: Still needed, and not because of the render
  queue. CarData::Derive (car_data.cpp, f + 352) builds a temporary
  RigidBody on its stack frame.
- `kZeroVector` and the other `.data` floats: Kept: the writers of these
  .data words aren't proven, and most of their reads are in other areas'
  files (vehicle_update.cpp, impacts.cpp, car_data.cpp, vehicle_state.cpp,
  collision_world.cpp). What I found by scanning generated/ for the lis+addi
  pairs and direct stores that form each address: (1) kZeroVector 0x82953790
  is formed at 14 sites.
- Respond's summary hit record: Partly cleared earlier: Collide passes the
  flag by value (frame+80 isn't written), and the Respond fallback 820B81C8
  is retired. The summary record at Respond's f+128 is still written by
  CollisionRecordsMerge through its address parameter and read by address in
  Respond (f+144, f+160, f+176, f+184).
- VehicleUnflip's frame: I moved Unflip's +2528 axis read to the host
  struct. Its frame stays for its callees, which take frame addresses:
  CollisionWorldCallback writes the ground result to frame+288 and passes
  the frame as r1 to TrackCollision::GroundCallback (track_collision's
  address interface), and RigidBodySetCenterOfMassPosition and
  SetOrientation take a point, a quaternion and a frame by address.
- UploadDirectional's light entries: Outside this area. RaceLightEntry's
  vectors are bytes fields in race-update.toml, embedded in RaceScene (race-
  scene's layout), and the destinations are the image's 360-order shader-
  constant arrays read by address.
- Init-only constants: Partly cleared. Done: rigid_body.cpp's set-up paths
  (RigidBodyReset's caps FLT_MAX, gravity -9.8 and inertia 0.4 as bits,
  RigidBodyConstruct's 0.0, and every kOne/kZero read in the file, per tick
  or not, as kOneBits/kZeroBits/kOneValue/kZeroValue, with CopyWord becoming
  StoreBits; FrictionImpulse's minimum read through the existing
  kFrictionMinimum). matrix_math's ZeroMatrix and IdentityMatrix static set-
  ups take the bits. cameras.cpp: Construct (-10, -30, near 0.1, far 3000,
  640, 480, the aspect, pi/4), MakeRenderTarget (the existing kCubeMapSize
  instead of loading 0x82001EF0), InitPass (the 16 offsets as a switch of
  bits, with an image load left for any unlisted offset) and ViewportInit
  (10000 at entry 17, 10, 8000, 4.096).
- The mesh file's host copy kept beside the 360-order blob (double the
  file's memory while a course is loaded): The non-box fallbacks c820FC188
  and c820FDC18 (and c820FEBD0, GroundHits' fallback for non-box shapes)
  still read the 360-order mesh blob with guest loads, so the host copy
  can't replace it in place. This clears with 42.
- TrackPosition::Update's frame +80 (the previous route position) passed by
  address to track_route::Follow: track_route::Follow (route area) is frame-
  shaped all the way through: copy, best, distance and branch at
  frame+80..+95, and NoteShoulder's and FullSearch's frames below.
  TrackPositionUpdate must hand it the previous route position at frame+80
  until a host overload of Follow exists in track_route.
- Points, colors and normals of track positions, and the boxes' corners,
  read through VecRef's guest path (one translation, with swaps): Vehicle is
  host since wave C, but the track positions embedded at +5232 and +5328 are
  still the guest type TrackPosition (entry 103), and box corners go through
  BoxShape's dual storage (44). So VecRef's guest path stays for those
  fields.
- The wall query falls back to its originals for shapes that aren't boxes.
  The guest-query overloads and LoadWallQuery/StoreWallQuery copy in and
  out, and the WallQuery schema type stays: The wall query's native paths
  cover boxes only (Boxes()); a template or copy that isn't a box runs the
  originals. Clearing it means generalizing CornersThroughWall,
  EdgesAcrossWall, TestCell and GatherCells (about 1,000 lines) to go
  through shape slot calls in the original call order, or proving that every
  collision shape is a box.
- ContactImpulseWith's fixed-body term reads leftover words from the guest
  stack (frame +80 and +96): This is the original's behavior. The fixed-body
  term reads leftover stack words.
- Native readers in other areas still read the blob with byte swaps: This
  area's part is done. TrackPositionInit in track_cell.cpp now reads the
  route file's section table, section word and slice mesh_cell through
  track_route::FileU32: the same values in the same order. track_world.cpp
  reads only the TrackRoute object's state, not the file.
- The AI driver table (AiDriver[7] at [0x826C6074], 43,120 bytes, with its
  embedded AiPath/AiPathEntry/AiCorner/AiOther/AiSkill) is still on the
  guest heap, in 360 byte order. Every per-tick access is guest-address
  translation plus a swap: Its first half is done: wave C dropped the ten
  fallback originals (AllSettled, Create, Destroy, UpdateAll, DriveCar,
  UpdateIdle and the others are ITC_NATIVE_ENTRY_ALWAYS ports now). Its
  second half is the same as entry 72: the 43,120-byte AiDriver[7] table is
  still on the guest heap in 360 order.
- PhysicalPad's XInput capabilities at +192 (and anything else in it with no
  field) are still written in guest order, with swaps, by ReadPhysicalPad
  when the caps are read: Outside this area: model-animation.toml's
  PhysicalPad has no fields past +188 (caps +192..+211), and the writer is
  hooks/input_update.cpp. Adding the fields changes PhysicalPad's layout
  embedded in the InputManager, so it needs that area's schema regenerated.
- ActionMapper.unknown_2452 (12 bytes) is still guest order: No hand port
  reads ActionMapper.unknown_2452. The only native '2452' hits are Vehicle's
  own unknown_2452 and a garage frame offset.
- The DSP matrix (operator new[], 24 bytes in guest memory, guest order),
  byte-swapped on every X3DAudio and Update3D access: Duplicate of entry
  93's matrix finding (see 92). XAudio doesn't read the matrix; what keeps
  it is the heap allocation and the shared X3DAudio code.
- The HandlerMap and RequestVector types stay dual: the app's four maps and
  request vector, and the frame driver's maps, are still read through the
  views (OwnerLoad per word). Only the run loop's containers are host words
  now: App half cleared: run_loop.cpp's container lookup (now
  HostContainerWords) also takes the App host struct (kAppLayout: maps at
  +28, +40, +52, +64; request vector at +96; each a lone host-order 4-byte
  field).
- The layers' and sound lists' nodes are in 360 byte order, read through a
  handle translation and a swap on every access: PtrListNode is a dual type
  in input.toml (the input area's schema), shared with the input manager,
  the action mappers, the run loop's block allocator and the sound manager.
  The lifted originals 82095958, 82099C08, 8209A0E8 and 820AD058 also read
  it by address.
- RenderQueue and RenderQueueState stay in guest storage, 360 order:
  RenderQueue and RenderQueueState are embedded in Scene and Font, which
  other areas own. The state's interior addresses are published to globals
  read by the single commands and by the release list's PtrVector users.
- A raw 4-byte access at +0 of a RunLoop: Not found by reading. In src/
  outside the lifted code, every read of a run loop's +0 goes through the
  RunLoop view (direct()), guest::VtableWord or lifted::VtableWord (both
  OwnerLoad, which doesn't log), or the vcall helpers that use them.
- The AI driver table (AiDriver[7] at [0x826C6074], 43,120 bytes, with its
  embedded AiPath/AiPathEntry/AiCorner/AiOther/AiSkill) is still on the
  guest heap, in 360 byte order: every per-tick access is an address
  translation plus a byte swap: Still applies, and only its size keeps it.
  No lifted code reads the table, but ai_drivers.cpp (5,861 lines) is
  written on guest addresses throughout: Lfs/Stfs on *_address(), views by
  address, frames passed by address. racer_controllers and race_world_reset
  reach it too.
- UpdateTrack/UpdateStarting (Frame96) and NoteFixedSections still write the
  lifted prologue's stack words (saved lr, r30/r31 and the back chain) into
  guest stack pages: Still applies. Frame96 (ai_drivers.cpp, in the
  anonymous namespace before NoteFixedSections) and NoteFixedSections still
  store the prologue words (sp-8, sp-16/sp-24, the back chain) into the
  heap-backed stack pages.
- The camera path evaluation frames (CurveEvaluate's +80..+124 Hermite
  frame, PathEvaluate's and TvStep's frames, SplinePoint's 720-byte frame):
  First half done: the seven direct entries 820AB6A0, 820AC178, 82293A48,
  820ABDA8, 820AC060, 820AC1D0 and 820AC248 are deleted from
  hooks/camera_modes.cpp. Nothing called them: no lifted batch or original
  refers to them by address or by their game:: names, and they were not in
  the dispatch table.
- The effect types are still guest-heap objects in the 360 byte order. Every
  per-frame access swaps, and accesses outside the stack frame go through
  guest.h or Memory's heap path: race_overlays/ is not one of this run's
  directories, and the change is about 4,000 lines of address-based hand
  ports that must move together with the lifted set-up and teardown readers
  (81).
- Lifted set-up and teardown readers of the effect types (not per frame):
  CreateChildren 82123450 (allocates the 38 children through sub_82295398),
  DeleteChildren 82125970, the Inits 821292C8 (Trail), 8212B3A8 (Smoke),
  8212C0C0 (ParticlesC), 8212CBC8 (Marker), 8211E8A8 (LightSprite) and
  8211F178 (ModelSprite), and the destructors 8212A1C0, 8212CB70, 8212D680,
  8212EA40, 8211F0C0 and 82122900: These are lifted set-up and teardown
  functions (batch_006), not per frame. They need ports, or step 10's typed
  C++, together with 80's type move.
- The lifted ModelSprite state steps 8211F530, 8211F6F8, 8211F1C8, 8211F278,
  8211F8C0 and 8211FF20, called by name from the new ModelSpriteUpdate port.
  They never run in play because +336 stays 0: About 1,000 lines of lifted
  ModelSprite state steps called by name from race_overlays/updates.cpp.
  They never run in play (+336 stays 0).
- Lifted originals the effects' hand ports fall back to when they decline.
  The declines are capacity 0 or -1, where the original traps
  (lifted::Trap), so they probably never run: c821292E8 Trail::Update,
  c8212D818 Sparks::Emit, c8212DDC8 Sparks::Update, c8212AA78 Smoke::Update,
  c8212B748 ParticlesB::Update, c8212C2F0 ParticlesC::Update, c82124EE0
  UpdateTrails, c821252D0 UpdateParticlesB and c82125B60 UpdateSmoke, plus
  their e-forms in updates.cpp's direct::: Still applies. lifted::Trap only
  logs and returns, so on a decline the original carries on past the trap
  with whatever the PPC divide gives for a zero or -1 divisor. A hand port
  covering it would have to reproduce that through each whole body.
- LightSprite::Record's early-return check in CarOverlays::Record still
  reads the sprite's +96 through guest::LoadU32: LightSprite is still guest
  storage (schema race-overlays.toml has no storage line). Moving it means
  changing its allocation site in lifted code to host_alloc, through
  lift.py, which agents can't run.
- Fallbacks for declined cases in the model lifetime and the texture
  provider vector: no room in the pending frees, a block not from the
  allocation layer, LoadFits, or operator new declining: Data-dependent
  declines: no room in the pending frees, a block not from the allocation
  layer, LoadFits, operator new declining. Clearing needs ports of the
  pending frees' full path and of Model::Load's original paths (about 20
  functions), which is more than this pass can do.
- Fallbacks for the declined cases of VertexDeclaration and
  VertexShader::Init: Half done. VertexDeclaration's decline (82589728) is
  now ported in the entry: its frame stores, game::DebugPrintf with the
  original's registers (format 0x8206BF90, r8=a*4, r9=c*4, r10=kind word),
  then [0x8296B7F4+196].
- Car model fallbacks for declined cases beyond the flags: These fall back
  on data checks (TextureFreeable, DecalsNative, TgaDecodable,
  DecalRegionPorted, CarModelsSceneSetUpNative, LoadExterior and the like
  declining), which can be hit with the default settings. Each needs its
  unported path ported.
- Model, PartModel, XPR and TextureProvider bytes are still in guest order
  inside host owners, and other readers still look up the owner for each
  object: About 20 reader files across areas (scene_loaders,
  native/vertex_arena.cpp reading model fields by address, among others),
  and the embedded XPR and provider words' order is set by other owners'
  schemas. That takes a unit holding those schema files and a full schema
  regeneration, which this run doesn't allow.
- The DSP matrix (24 bytes from operator new[] in the heap, guest order),
  translated and swapped on every X3DAudio and Update3D access: Not done. A
  host-side matrix would have to come from a host allocation instead of the
  heap's operator new[] in CarSoundsSetUp, which drops a 24-byte heap block
  at race set-up.
- The 32 remaining lifted XAudio functions (teardown, destructors, factory
  creates, XmaCodec::SubmitPacket, SubmixVoice::SetFormat, the allocator's
  82460538/82460410/82460470): Scope. None of the 32 lifted XAudio functions
  (teardown, destructors, factory creates, XmaCodec::SubmitPacket,
  SubmixVoice::SetFormat, the allocator's 82460538/82460410/82460470) runs
  in play or on a per-frame path; most run only at XAudio shutdown, which
  never happens.
- The XAudio objects themselves (voices, engine, codecs, matrices, packet
  lists, reverb) in guest heap memory, 360 order: Needs a unit of its own.
  Every voice, codec and mixer function walks the bump allocator's heap
  addresses, on the audio thread too.
- The scenery list items' key (+8) and the list headers, 360 order: Same as
  7: the key is a byte string copied and compared with the pool objects' key
  buffers and the course set's 360-order table entries, and Scenery is in
  physical memory in the 360 layout.
- Swap-once assumption: Still applies: all four swap sites run once per load
  at the parse (CourseSetParse, the 820F1A70 adapter after its original,
  AreaLightsParse). A per-address guard would be wrong when a freed blob's
  address is reused, so this stays the lead's digest-plus-log check.
- Track positions inside the vehicle (+5232, +5328) stay in the 360's order
  (swaps on every field read; the range is now found once through
  plain::Bytes): Making TrackPosition host means settling the overlapping
  fields in collision-world.toml (cell/section/slice,
  route_position/route_section, point_xy/point_x, *_zw). It also means
  moving every reader off address access, across about 20 files in other
  areas (track_route's Follow, Point and NoteShoulder take position
  addresses; the box cache words; ai_drivers, camera_modes, race_world,
  race_states, replay_snapshots, car_sounds, vehicle), then embedding it in
  Vehicle.
- HVehicle/HWheel/HCarData etc. abort, with a log line naming the address,
  when given a record outside the vehicles' array: No change needed. Every
  native caller passes a record in the vehicles' array, and anything else
  stops the program with a named log line, by design.
- VehicleEngineTorque's stores to its caller's frame; VehicleUnflip's frame:
  The EngineTorque half is cleared (see 27). Unflip's frame stays for the
  reason given in 28.
- TrackPosition views on the vehicle's +5232 and +5328 (car_sound_parts.cpp,
  the wheels' track flags and the own position's flags) still read guest-
  order bytes: Waits on TrackPosition becoming host (103).
  car_sound_parts.cpp is in another area.
- Lfs/Stfs by address on the vehicle in camera_modes (RigidBody accessors
  through body()) and Vec4Copy on wheel mount points: TargetTrack
  (views.cpp) copies the body matrix and wheel mount points through handles
  in place (CopyDoublewords, Vec4Copy). The results go into guest-stack
  frame words that are read back with Lfs, and the tracker lives in the
  CameraDirector block, which is still guest-order bytes (entry 77).
- race_overlays read the view's vehicle's records through TryInVehicle,
  keeping a view fallback that never runs in play: None needed, as the entry
  says. TryInVehicle's view fallback stays as a precaution because
  OverlayView's vehicle isn't proven to always be one of the vehicles.
- The vehicle accessors on addresses: The callers are in other areas, each
  one's own conversion: VehicleIdentity in about 12 areas, DistancePerFrame,
  Float2224, Speed, SpeedRecord, WheelSlip and SetObjectHalf114 in
  ai_drivers, race_world, car_sounds, race_hud_object, alt_hud,
  race_overlays and hooks/direct. VehicleIdentity and WheelContact return
  addresses of 360-layout TrackPositions that their callers read through
  views.
- `VehicleAddressOf`: I removed the Unflip axis use (host load, then a host
  Vec3Cross stored to frame+256). Still left: ProbeGround's wheel position
  for TrackCollisionGroundCallback (track_collision takes the point by
  address); SurfaceValue's check of whether the surface record (a 360-layout
  pointer word) lies in the vehicle; the cold fallbacks in SurfaceRecord and
  UpdateGearbox for offsets outside the in-place tables; and SyncFromBody's
  identities (135).
- Camera passes are read and written by image address in 360 order
  (CameraOf, OnTick's projection and look-ats, BeforeDraw's and the
  billboards' Replace/Restore, PassOfViewProjection's range). Their
  addresses are also the camera products' identities (kCameraPasses
  0x826BAC00 + pass*592): CameraPass stays as 360 bytes at its image
  addresses (0x826BAC00 + 592*i). Those addresses are interpolation's camera
  identities and PassOfViewProjection's range, and an image range can't be a
  host object behind a handle at the same numbers.
- Motion blur's velocity log (--log_motion_blur_velocity) reads
  view+8080/+8144 and view+44/+48 by address: Diagnostic only
  (--log_motion_blur_velocity, off by default). LoadMatrix and
  guest::LoadU32 read the view correctly whatever its storage.
- Glow interpolation reads and writes the glow object's words by address
  (guest::LoadFloat/LoadU32/StoreU32): glow.cpp reads and writes the post
  effects object's offsets (+40, +48, +8436..+8476) by address, once per
  frame. The object's storage and field types belong to post_effects, not my
  area. guest::Load/Store already go through handles.
- CarDrawBlock (the scene model's +4288..+4915: world +16, wheel turns and
  spins +80..+591) and the car draw's matrix blocks stay as guest-order
  bytes inside the host SceneModel. The notes now get their data from those
  bytes, swapped at the note, rather than interpolation looking them up:
  CarDrawBlock and the matrix bytes inside the host SceneModel are read in
  guest order by about 11 native areas outside mine, plus lifted batches
  that reach SceneModel +4288 raw.
- The car draws' frames stay on the guest stack, including the RotateX/Y/Z
  turn scratch at frame - 80 (parts.cpp, wheels.cpp) and the frame matrices
  handed on as worlds: The car draw frames (car_draw/*, not my area) pass
  frame matrices as worlds to the recorder, which lifted code enters by r5
  address (entry 120). The turn stack stores are kept for stale-stack
  readers.
- Fit's frame and the Vector16 header (car_scene_draw) are still 360 stack
  locals. Interpolation no longer keeps them (Fit's notes carry data now):
  Fit's callees take addresses: Inverse, Perspective, FrustumFromMatrix,
  PlaneSegmentCrossing, BoxFromPoints, Times, PushBack. Its noted multiplies
  pair by frame addresses.
- Vector16::PushBack and InsertN's element copies still do one handle lookup
  each: Same as 2: one inline handle lookup per element, 8 pushes per Fit.
- CameraPass's storage is still 360-order bytes in the image (0x826BAC00 +
  592*i). Its view, projection, view_projection and view_built are read and
  written by address, as words: Same as entry 119. The passes' image
  addresses are camera identities, and lifted originals read the passes with
  guest loads.
- MatrixMultiplyTranslation's address versions still write the translation
  into the caller's frame (+112) for their remaining callers: The address
  versions still build the translation at frame+112 for callers whose
  operands are addresses: minimap/draw.cpp, material_passes/projector.cpp
  (2), scenery_lists/model_draws.cpp, camera_modes/chase.cpp (4), and the
  lifted callers through the 820B0D68 entry. It clears with each area's
  conversion to the host overloads.
- TickUpdate stores its two wheel products into the car draw block by
  address (guest::StoreWords at wheel_spins/wheel_turns + 64k): CarDrawBlock
  is still 360 storage, a view embedded in SceneModel at +4288 with no host
  struct, and it belongs to the car_draw/scene_models area. The wheel
  products have to be stored in its layout.
- VehicleAddressOf in SyncFromBody: No change needed. The identities
  interpolation pairs by are the handle addresses of +208, +3248 and +3312,
  and the body's vehicle-matrix word is a 360-layout field.

**Not done (set-up code only):**

- Respond's summary hit record (frame +128, 80 bytes) is still on the guest
  stack: Respond's summary record (frame +128) is still written by address
  by CollisionRecordsMerge. Clearing it needs a Merge overload with a host
  summary (CollisionRecordCopy into a host record, Vec4ScaleBy and
  NormalizePush on host values).
- Input::Update and the mappers' update still go through
  owner_fields::Fields (no swaps now, but a class check per access): Still
  applies. hooks/input_update.cpp's Scope and action_mappers.cpp's *In
  helpers read through owner_fields::Fields, with a class check per access.
  Clearing it means rewriting Input::Update (about 340 lines) and the
  mappers' update helpers as typed struct access, plus a Fields accessor for
  the host element.
- CarSound parts' and voice holders' per-access view lookups (one OwnerLoad
  or OwnerStore per word): Same as entry 93: the parts' and voice holders'
  per-access view lookups (LoadIn/StoreIn over 32-bit part, vehicle and
  holder addresses in car_sound_parts.cpp and car_sound_voices.cpp).
  Clearing it takes one Fields or host-struct pointer per part update, kept
  across the XAudio GuestCalls, and pointer parameters instead of addresses:
  about 2,100 lines.
- CarSound parts' and voice holders' per-access view lookups (OwnerLoad or
  OwnerStore per word): Still applies, as written: one Fields or
  CarSoundArray element pointer per part update, kept across the XAudio
  GuestCalls (the array never moves), with pointer parameters for the parts'
  functions. About 2,100 lines across car_sound_parts.cpp and
  car_sound_voices.cpp, beyond this run's budget.
- Remaining view accesses to the vehicle's embedded records outside the
  converted per-tick functions go through OwnerLoad (owner layout lookup,
  out of line, not logged): What's left is all set-up code (CarDataDerive,
  VehicleApplyTuning, SetUp, CarDataApplySettings, VehicleSetupFromCar,
  CarDataConvertUnits, CarDataSetDefaults, CarDataFillAxle, Destroy,
  Construct): about 600 view accesses, none per tick. The per-tick files
  have no embedded-record views left.
- The replay snapshots' vehicle copies go through raw word copies on the
  host vehicle: The snapshot records (ReplayRecord, ReplayVehiclePhysics)
  are views in the 360's layout and order. Save and Restore copy about 200
  fields one by one into the host Vehicle through the raw-access path.
- Set-up paths on addresses: VehicleReset (110 address accesses),
  VehicleSetUpGearing, VehicleConstruct, WheelCopy, car_data.cpp and
  car_setup.cpp are set-up only, run once per vehicle or per race. They need
  a typed rewrite onto VehicleData/CarDataData members.


### Next leads (2026-12-13, after the plan)

From a main-thread profile of the finished plan (an uncapped attract race,
`ITC_THREAD=main tools/profile_render_thread.sh`), three leads, none started:

- **The address lookups left:** about 3 to 4% of the main thread in the
  lookup functions still visible: `memory::LoadOverlay` 1.4% (a field read
  across other fields of a host object: unions, halves of words),
  `vector_library::HostObjectBytes` 0.75% (address-path accesses to host
  objects), the part models' and providers' words (`ObjectWordsAt`,
  `SlotGet`, XPR's lookups, about 1%: Model, PartModel and the XPR words
  still in 360 order), `memory::RawObject` 0.45% (lifted code's raw reads of
  host objects: step 10), the rest about 0.5%. Pointers everywhere would win
  a few percent at most; `LoadOverlay` and the part models are most of it.
  The once-per-call lookups (`direct()`, `ListAccess`, `OwnerScope`) are
  inlined and cheap.
  **Done 2026-12-13** (ab06ff51, a swarm of two, edits only): the
  vehicles' track positions (+5232, +5328) a host struct in host order, read
  through `track_collision::Pos` by track collision, track route, the
  vehicle, race stream and car sounds; race overlays, car draw, cameras,
  camera modes and collision shapes on members. State digest matches (two
  runs), the frame right, main thread 7.21/7.39 Mcycles a tick (7.46/7.43
  before), render 3.7. By branch-stack profile, the lookup functions
  (`RawObject`, `LoadOverlay`, `RawHandleLoad`, `HostObjectBytes`) went
  from 3.9% to 1.8% of the main thread. What's left is spread thin (no
  caller above 0.15%): `Ground`'s remaining reads, track route's route
  position words (~60 calls through the view, passed by address through
  ~40 functions), race states' and AI drivers' reads of a vehicle's track
  position, `Camera::Update` on app cameras; lifted callers about 0.04%.
- **`base::Fma`** (done 2026-12-13, 36e9d3f7, ea61dff5, 4608e400,
  41b9441d): it was not a software fma: on CPUs with FMA it ran the
  instruction, but the builds target `x86-64-v2` (no FMA), so every fused
  multiply-add the game does was a call into `base/fma.cpp`, then the checks
  (rounding to nearest, zero operands, each operand in range), then a second
  function holding `vfmadd` (about 35 instructions a call). The original's
  fmadd rounds once; a plain `a * b + c` rounds twice and would change the
  game, so the fma stays. Now, all in `base/fmadds.h`, inline:
  - **CPUs with FMA:** the instruction itself, as inline assembly behind the
    start-up check (`fma_detail::g_has_fma`); AArch64 `__builtin_fma` (one
    `fmadd`, 3,239 of them inline in the ARM build, no calls). Main thread
    7.09/6.93 Mcycles a tick against 7.21/7.39; `base::Fma` gone from the
    profile. Windows checked under Wine: same digest.
  - **CPUs without FMA** (`fma_detail::Checked`, forced inline with
    `always_inline`: clang kept a plain `inline` out of line): a shortcut
    for float operands widened to doubles (`a * b + c`, exact in any
    rounding mode), range checks compared as doubles, then the emulation.
    Nearly all of this path's cost was the emulation called from the C
    runtime's arctangent and sine polynomials (`AtanReduced`,
    `SinPolynomial`), from the tires' `TireMagicFormula`; inline, the
    compiler splits each polynomial's common operand once and overlaps
    arctangent's two chains. Measured with the FMA path forced off on this
    PC: main thread 7.92/7.87 against 8.40/8.37 (the float shortcut alone
    made no measurable difference); the FMA path unchanged (alternating
    runs: 7.08 mean without forced inlining, 7.02 with).
  - Checks: `tools/fma_check.cpp` now also tests `Checked`, with float
    operands in all four rounding modes (0 differ in 383 million cases);
    state digest matches in both modes. Tiny-number cases under
    flush-to-zero on Windows (instruction against Microsoft's `std::fma`)
    are left unless shown to matter (the user's call).
- **Interpolation's bookkeeping:** about 13% of the main thread:
  `DrawState::AfterDraw` 5.7%, `DrawState::Note` 4.4%, `CameraIds::Of` 1.6%,
  `ScaledTransformFromWorldMatrix` 1.4%. Per-draw and per-multiply work on
  the logic passes; see "DrawState::Note and AfterDraw" in
  `docs/archived_docs/native-renderer.md` for what was done before.
  **Done in part 2026-12-13** (e4464473, d4b50f78): the logic pass's
  outputs find their tick product by their place in the plan (the index
  built only for render-only passes), and
  `ScaledTransformFromWorldMatrix` four floats at a time (13.2 against
  15.4 ns a call, bit-identical over 26 million matrices,
  `tools/decompose_check.cpp`). Digest matches; the main thread showed no
  measurable change (6.98/7.02/6.96 against 7.13/6.99/6.95). Timed a tick
  (TSC): the match ~0.2M cycles, the plan ~0.52M, the publish ~0.065M,
  `OnMultiply` with `Note` ~0.5M (`Note` 0.32M for ~1,490 calls), copies
  ~0.06M; about half the products have the same world matrix as the tick
  before.

### Leads after a driven race (2026-12-13; track_route done since)

Attract races don't run everything a race does (the traffic manager, the
player's car), so these come from races the user drove under perf
(`perf record -F 1000 -e cycles:u` around `itc` with the standard flags
and `--log_render_phases=true`; `perf report --comms "the main thread"
--percentage relative --time <race start>%-99%`, the race starting where
the log's fps jumps to ~150). Shares are of the main thread.
The profiles and logs are kept locally in
`itc_recomp/out/profiles/2026-12-13-driven-races/` (its README says which
is which; not in git).

- **track_route** (done 2026-12-13): 5.5% in the first drive, mostly the
  traffic manager (`race_world.cpp`, `Distance` per entry) converting 360
  addresses for every field. Now the route's functions take resolved
  references (`track_route/refs.h`: `RouteFile`, `SectionRef`,
  `SliceRef`, `RoutePos`; 58c95d61), and the file's objects read only
  from the host-order copy, with no blob fallback, so their getters
  inline (2947d880; a read the copy doesn't hold stops the program,
  `NotInCopy`): 4.2% after the first, 2.4% after the second.
  `section_address` likewise (the table's word from the copy). Left:
  `LinkDistance` 0.91% (the distance math itself) and `FromIndex` 0.53%
  (it walks the sections table from the start every call, summing slice
  counts; `ToIndex` the same). A table of each section's first slice
  index would make it a lookup, but the user declined a binary search for
  now (risk of bugs).
- **The AI drivers' corner data:** about 50 reads still by 360 address in
  `ai_drivers.cpp` (the same problem as track_route's); a `CornerRef` like
  `SectionRef` would resolve them once. Gain not measured on its own.
- **The sprite and spark list resets**, about 3%: `ResetSprites` 1.8% and
  `SparksReset` clear their lists every tick; to read whether they clear
  more than they need to.
- **scenery_lists**, 9.6%: mostly `RecordShapeChecked` (each shape's
  draw recorded). The largest area after interpolation; not looked at.
- **race_overlays**, 5.6%: not looked at.
- **Interpolation**, 15.9%: still the largest then (deleted in the shader
  rework's step 5, 2026-12-18). Much of what's left is
  memcpy from `Note`, `AfterDraw` and `PlanTick` (libc ~6% in attract
  races, mostly from there). Dropping the outputs' `before` field was
  declined by the user; copying the publish table less often is open.
- **`base::Fma`'s out-of-line copies**, about 1.3% in attract races: a few
  functions still call an out-of-line copy instead of the inline
  instruction.

Other areas in the driven race, for scale: sprites 6.9%, course_scenery
4.8%, car_physics 4.1%, memory 3.8%, track_collision 3.4%, matrix_math
3.3%, models 3.2%, c_runtime 2.1%.

### The texture provider (2026-12-14, on `game-speedup`, done)

The main thread's most concentrated address lookups were the texture
provider's chain, per texture of every scenery and car shape:
`TextureProvider::GetXprTexture` -> its slot 3 through the vtable word ->
the slot vector -> `XPR::GetTexture`'s record, each an owner or handle
lookup and a swap. Now (`models/texture_provider.h`, `models/xpr.h`):

- An XPR's record table is built in host order by the native
  `XPR::Create` (each texture's header address); `XPR::XPR`, `Release`,
  `~XPR` and the adapters' fallbacks to the originals drop it.
- `models::ProviderAt(provider)`, once a shape, returns a per-thread copy
  of the provider (null where the old path must run: `--native_models`
  off, another vtable, storage not plain); `Get` and `GetXprTexture` per
  texture compare the slot's word as stored with the copy's (no swap) and
  read the table. A changed word is taken again (one swap and a locked
  lookup), so every writer, lifted ones included, is followed without
  upkeep calls. `Scenery::DrawArea` sets a slot per area model, so that
  path runs once a model; a small per-thread cache before the lock is the
  next step if it shows up.
- Callers: `scenery_lists`' `RecordShapeChecked` and its model and
  material variants, `car_scene_draw`, `car_draw`'s `BlankPlate` and
  `billboard_record`.

Checked: state digest twice, 861 of 861 ticks; frames within noise. The
chain on the main thread went from ~8.3 to ~6.4 kcycles a frame (profile,
two uncapped attract races each), about 1% of the thread; totals within
noise.

## Leftovers (since wave A1)

What a wave left on a hot path: a swap or a translation still made, or a
host copy kept beside the 360 bytes, with what keeps it there and what
clears it. When a later unit's work removes the blocker, the lead puts the
leftover (and its files) into that unit's prompt, and the agent clears it in
the same change and says so in its report. What's left after wave D is
cleaned up in a last pass. Each entry: **what**, where, *kept by*, cleared by.

From wave A1 (2026-12-13):

- **The box in `ExtendHost`** (`car_scene_draw/geometry.cpp`): the points
  are host, the box's 32 bytes are still swapped on every load and store.
  *Kept by:* the box is a 360 stack frame its caller owns (`BoxFromPoints`'s
  `box`, `stack`). Cleared by: the unit converting `Fit`'s frame (wave D,
  with interpolation's noted operands in it), or the last pass.
- **`Fit`'s frame and the Vector16 header** (`car_scene_draw`): 360 stack
  locals read inline. *Kept by:* interpolation's noted Matrix::Multiply
  operands in the frame; the lifted PushBack fallback reads the header.
  Cleared by: wave D for the frame; the PushBack fallback's rewrite (wave B
  or the last pass) for the header.
- **Vector16::PushBack and InsertN's element copies** (`vector16.cpp`): a
  handle lookup a call. *Kept by:* nothing but size (small gain). Cleared by:
  the last pass.
- **The light file in 360 byte order** (`BillboardLight`, `LightGroup`;
  the course set's +1592, `AreaLights` +80): the billboards read it with
  swaps. *Kept by:* `Lights::FindNearest` (`hooks/lights.cpp`) and its
  lifted original `820F4128`, and the lifted `Scenery::DrawArea` and `Draw`
  originals (`820F2EF8`, `820F5238`). Cleared by: a unit converting
  FindNearest, its original and the billboards together, swapping at
  `CourseSetParse` and `AreaLightsParse` (wave B or C).
- **The camera path files' host copy** (`camera_modes::PathWords`, beside
  the 360-order blob): *Kept by:* the lifted fallbacks `82152E08`,
  `821562F8`, `821593D8`, `820AC248`, `820AC060`, `820AC1D0`. Cleared by:
  their rewrite (wave B): then the blob is made host order in place and the
  copy goes.
- **The camera path evaluation frames** (`CurveEvaluate`, `PathEvaluate`,
  `TvStep`): *Kept by:* `HermiteBasis` and the direct entries reached from
  those lifted fallbacks. Cleared by: the same rewrite.
- **The texture animations' host copy** (`FindAnimationByTexture`'s cache,
  beside the AnimationSet blob): *Kept by:* `Animation::Advance` writing the
  blob every tick, `CurrentFrame` (`scenery_lists.cpp`) handing out
  addresses into it, and the AnimationFrameEntry views in `model_draws.cpp`
  and `billboard_record.cpp`. Cleared by: a unit converting the scenery
  lists' animations with those readers (wave C, with ObjectPoolsBlock's
  entries), then the cache goes.
- **The scenery list items' key** (+8) and the list headers (Scenery
  +116 to +171): 360 order. *Kept by:* `Acquire` and `Find` copying the key
  into the pool objects' key buffers; other readers of Scenery. Cleared by:
  the pool objects' and Scenery's conversion (wave C or the last pass).
- **The StateMachine table** (28 owners' `transitions` bytes): the walk no
  longer swaps per word, but the table is 360 order. *Kept by:* 28 owner
  schemas, `Deliver` (`frame_pacing/game_messages.cpp`), the delegate paths
  and the image's default transition at `0x826C5B68`. Cleared by: the last
  pass, all together. Small item beside it: `Deliver` looks the found part
  up again (`ObjectWords(part, 20)`); `StateMachine::Handle` could hand back
  its host pointer.
- **HandlerMap, RequestVector, RunLoop** and the tick handler's frame
  stores: *Kept by:* the lifted `820925F8` (FrameStart::OnTick), `82090A08`
  (Framework::Init) and the HandlerMap functions. Cleared by: wave B's
  HandlerMap unit.
- **MemberDelegate's reads** (`sub_82233460`): the out-of-line path.
  *Kept by:* its delegates aren't host objects. Cleared by: the last pass.
- **The ground query frames** (GroundHits, Ground, GroundHeight,
  QuadHeight, FindTriangle's out words): 360 frames passed down by address.
  *Kept by:* `track_ground.cpp`'s functions also take real objects'
  addresses (TrackPosition, direct entries in unit_8 and unit_53); they need
  host pointer overloads. Cleared by: wave B's track mesh unit.
- **WallQuery's schema type and the fallbacks' copy in and out**
  (`collision-world.toml`): the native path uses a host struct; the
  fallbacks copy the query in and out. *Kept by:* the lifted originals
  `820FF1B0`, `820FDF38`, `820FDC18`, `820FC3C8`, `820FC900`, `820FC188`.
  Cleared by: their rewrite (wave B, with BoxShape), then the copies go.
  Beside it: `Normalize` and `Direction` duplicated into
  `track_wall_query.cpp` from `track_ground.cpp` and `vectors.cpp`, to share
  later.
- **CarOverlays' own words** (`race_overlays/updates.cpp`, `Memory::overlays`):
  a handle lookup on every out-of-line access. *Kept by:* nothing but scope.
  Cleared by: the last pass, or wave C's overlay effects unit.
- **OverlayView's per-call lookups** in `race_overlays.cpp`'s accessors
  (SpeedKmh, RacerFlags and others): one lookup a call. *Kept by:* they read
  Vehicle (360 storage). Cleared by: wave C's Vehicle unit.
- **The wheel, interior and light kit records** (`wheels.cpp`,
  `interior.cpp`, `cockpit.cpp`, `light_kit.cpp`): owner looked up per
  record. *Kept by:* nothing but scope; each needs one `OwnerScope` line at
  its scene-level draw. Cleared by: the last pass, or whichever unit holds
  those files.
- **ModelDraw's part model header word and PointsTail** (`car_draw`):
  per-draw lookups. *Kept by:* the part model is another owner's object.
  Cleared by: wave C's part models unit.

From wave A2 (2026-12-13):

- **The libraries' own constants** (1.0, 0.0, two, half, the identity, the
  fourth row: `vectors.cpp`'s and `matrix_math.cpp`'s `G`): still loaded
  from the image on every call, host overloads included. *Kept by:* nothing
  but scope. Cleared by: the last pass (constexpr where `.rdata`).
- **`Normalize` duplicated in `track_wall_query.cpp`** (track_ground's
  vector-unit steps, not the library's): *Kept by:* `NormalizeVector` takes
  addresses only. Cleared by: wave B's track mesh unit.
- **RigidBody's other vectors** (force +64, torque +128,
  center_of_mass_offset +192, inertia +352, angular_momentum +400, gravity
  +480, weight +496): swapped on every per-tick access. *Kept by:* scope.
  Cleared by: the last pass (with `vehicle_accessors.cpp`'s AddForce,
  AddTorque, AddForceAt).
- **RigidBody's address fallbacks** (a body in guest memory) in every
  converted function: *Kept by:* dual storage (Mass shared with the render
  queue's guest entries). Cleared by: the last pass, once RigidBody is
  host only. Its set-up functions (SetPosition, Reset, Construct,
  SetInertia, EffectiveMassAt) stay on the address path for now.
- **The rigid body's address-only entry points** (SetVelocity,
  SetAngularVelocity, SetCenterOfMassPosition, FrictionImpulse, Integrate,
  `va::RigidBodyAddForce`, `AddTorque`, `AddTorqueAt`): callers store a host
  value to a frame slot just to pass its address (vehicle step +112,
  vehicle update's AtRest and ApplyForces slots, collision world's Respond
  +80/+96/+112, Translate +80, Update +112, SolvePairs +80/+96/+112).
  *Kept by:* no host overloads yet; lifted callers through
  `hooks/car_physics.cpp` and `hooks/direct/unit_36.cpp`. Cleared by: host
  overloads of those entries (the last pass, or the unit that next holds
  `rigid_body.cpp` and `vehicle_accessors.cpp`).
- **BodyWords' per-word users** that could read `BodyVector`/`BodyMatrix`
  (vehicle_state's body matrix and velocity copies, vehicle_update's rows
  and force copy, vehicle_physics' velocity, collision_world's center of
  mass y): *Kept by:* scope. Cleared by: the last pass.
- **The fixed-body fallbacks** (`sub_820B72C8` ContactImpulseWith's lifted
  original, and CollisionPair::Respond's, which read stack leftovers; the
  frames they overlap, AccumulateForce's +80..+127, stay 360-shaped):
  never reached in play (fixed is always 0). Cleared by: wave B or the last
  pass (rewrite or delete them).
- **`kZeroVector` and the other `.data` floats** (0x82953790; the tire
  tables 0x82600D00/D10/D20; kUp 0x82638280; the wheel axis 0x82638270):
  read by address. *Kept by:* `.data` may be written (lifted code forms
  0x82953790 in batch_004 and originals). Cleared by: the last pass, after
  checking their writers.
- **The ground callback's result** (VehicleProbeGround's +176..+231, read
  back with guest loads): *Kept by:* `TrackCollisionGroundCallback` writes
  by address. Cleared by: wave B's track mesh unit (a host result struct).
- **Respond's summary hit record** (+128, 80 bytes) and Collide's flag
  (+80): *Kept by:* Merge's address parameter (a direct entry for lifted
  callers) and the lifted Respond fallback `820B81C8`. Cleared by: wave B's
  BoxShape unit (with that fallback).
- **VehicleEngineTorque's stores to its caller's frame** (-16/-12):
  *Kept by:* scope. Cleared by: the last pass.
- **VehicleUnflip's frame** (rare path): *Kept by:* scope and address
  callees. Cleared by: the last pass.
- **The Vehicle's fields** (ground vectors, accumulators, wheels, axles,
  car data) through LoadVector, GuestWords and schema views: *Kept by:*
  Vehicle in 360 storage. Cleared by: wave C's Vehicle unit.
- **The collision objects' push and torque fields**: *Kept by:* scope.
  Cleared by: wave C or the last pass.
- **Viewport and entry fields** (cameras' ViewportUpdateEntries, SetZoom,
  SetRoll, Set, LookAt, FromViewport): *Kept by:* the RaceMode camera
  block's lifted users. Cleared by: wave C's camera block unit.
- **Interpolation's operands left in the 360 shape**: Camera::Update's angle
  slot (+80), identity (+112) and turn (-80); CameraPass::Update's view
  (+128) and turn (-80); the camera and pass fields; MultiplyTranslation's
  matrix (+112); TickUpdate's wheel matrices (+464, +528, +624), steering
  angle (+80), turn scratch (-80) and axle position (+128). *Kept by:*
  interpolation's notes (Copy, Rotate*, Multiply). Cleared by: wave D.
- **TickUpdate's stages copy** (+688): *Kept by:* `va::StagesCopy`'s
  address interface and the lifted Stages::Copy `820FFD88`. Cleared by: the
  last pass.
- **UploadDirectional's light entries** (RaceLightEntry's guest-order
  bytes, swapped stores into the image's shader-constant arrays): *Kept by:*
  scope. Cleared by: the last pass.
- **Init-only constants** (cameras' Construct, InitPass, ViewportInit,
  MakeRenderTarget; the physics' SetUp paths): *Kept by:* scope. Cleared
  by: the last pass.
- **Duplicated constants:** `rigid_body.cpp`'s local kOneFloat, kZeroFloat
  beside `float_ops.h`'s kOneValue, kZeroValue. Cleared by: the last pass.

From wave B (2026-12-13):

- **The mesh file's host copy kept beside the 360-order blob (double the
  file's memory while a course is loaded)** (track_collision/track_mesh.cpp
  (MakeHostMesh), track_collision.h plain::HostMesh): *Kept by:* The lifted
  originals 820FC188 (GatherCells) and 820FDC18 (TestCell), the non-box
  fallbacks, which read the blob with guest loads. Cleared by: Their rewrite
  with the wall query's other fallbacks (BoxShape / wave B leftover, or the
  last pass). After that, swap in place in OnLoaded using HostMeshBuilder's
  walk on the blob, and drop the copy and its publish/forget calls.
- **The ground callback's result on the address path for lifted callers**
  (hooks/collision_world.cpp 820FEAB0 entry, car_physics/vehicle_physics.cpp
  CollisionWorldCallback (the hooks/car_physics.cpp 820B8798 adapter),
  VehicleUnflip's f+288): *Kept by:* Lifted CollisionWorld callers through
  the entries, and Unflip's frame shared with address-only vector/matrix
  calls. Cleared by: The last pass (Unflip); lifted callers once typed.
- **TrackPosition::Update's frame +80 (the previous route position) passed
  by address to track_route::Follow** (track_collision/track_cell.cpp
  TrackPositionUpdate): *Kept by:* track_route::Follow's address interface
  (the route unit's file). Cleared by: A host overload of Follow (the route
  unit or the last pass).
- **Points, colors and normals of track positions, and the boxes' corners,
  read through VecRef's guest path (one translation, with swaps)**
  (track_ground.cpp, track_cell.cpp (TrackPosition fields inside Vehicle
  +5232/+5328)): *Kept by:* Vehicle in 360 storage. Cleared by: Wave C's
  Vehicle unit.
- **Schema types no native code uses any more: TrackNearestDistance,
  TrackFoundSection, TrackFoundTriangle (and TrackMeshTriangle/Section views
  now used only for kSize)** (itc_recomp/schema/collision-world.toml): *Kept
  by:* Lifted code's measure names. Cleared by: The lead's schema cleanup
  after the re-emit.
- **The wall query falls back to its originals for shapes that aren't boxes.
  The guest-query overloads and LoadWallQuery/StoreWallQuery copy in and
  out, and the WallQuery schema type stays**
  (itc_recomp/src/track_collision/track_wall_query.cpp, track_walls.cpp,
  hooks/collision_world.cpp (820FF1B0 falls back to c820FF1B0),
  hooks/direct/unit_8.cpp, unit_12.cpp, unit_14.cpp, unit_53.cpp): *Kept
  by:* HostWallQuery's box-only native paths (the Boxes() check). Cleared
  by: A unit that generalizes the wall query through collision.h's Shape*
  slot helpers in the original call order, passes
  hooks::CollisionWorldUpdateCalls(ctx) or Collide's guest call as a
  SlotCall, then deletes the guest overloads, the Load/Store copies, and the
  direct entries only the originals call (820FC110, 820FC188, 820FC2E0,
  820FC3C8, 820FC658, 820FC900, 820FD6D8, 820FDC18, 820FDF38).
- **Respond's summary hit record (frame +128, 80 bytes) is still on the
  guest stack** (itc_recomp/src/car_physics/collision_world.cpp
  CollisionObjectRespond and CollisionRecordsMerge): *Kept by:* Merge writes
  the summary by address; there is no host overload yet. Cleared by: A host-
  summary overload of CollisionRecordsMerge for Respond. Merge stays a
  direct entry for lifted callers (unit_36).
- **BoxShape stays dual (every word now has a name and is in host order)**
  (itc_recomp/schema/collision.toml): *Kept by:* Guest stack copies:
  CollisionShape::Place's stack copy, and lifted 820BF690's copy at r1+256,
  which it hands to 820B9C30. Cleared by: Porting Place's 608-byte copy and
  820BF690 with host copies.
- **The new ports call lifted batch functions directly: f820BC198, f820B97C0
  (from ShapeSurfaceDepth) and f820911F8 (from ShapesCornerImpacts)**
  (itc_recomp/src/collision/impacts.cpp): *Kept by:* Those functions have no
  hand port yet. Cleared by: Porting them, then switching the calls.
- **ContactImpulseWith's fixed-body term reads leftover words from the guest
  stack (frame +80 and +96)** (itc_recomp/src/car_physics/rigid_body.cpp):
  *Kept by:* The original's behavior, kept faithfully. Cleared by: Nothing:
  this is how the game behaves. Any change to the stack writes of earlier
  native callees at pair frame -192 to -164 (CollisionShape::Translate and
  SetCenterOfMassPosition frames under Translate's) would change it.
- **The route file's blob is kept in 360 order beside the host copy (memory
  doubled for the route file)** (track_route/file_words.h,
  TrackRoute::OnLoaded (track_collision/track_mesh.cpp)): *Kept by:* Lifted
  readers: f820FA8F8 and f820F9DD0 (batch_005); f820F8FA0 (SlicePoint's
  cases 5 to 16, reached by the in-play SlicePoint entry through
  lifted::original::c820F9768); RaceStates::LinkTick 82166658 (batch_008).
  Fallback originals that read the file raw: c820AB498, c820AB6A0,
  c820C3608, c820F2D28, c820F5740, c820F9768, c820F9B48, c820FE598,
  c820FEFB0, c8213F530, c82145B08, c82155288, c821562F8, c82162330. Cleared
  by: Their rewrite (the last pass, or the units that hold their areas:
  camera block and minimap in wave C, the AI unit for AiPath::Update and
  CompareWith). Then swap the blob in place at OnLoaded and drop the copy.
- **Native readers in other areas still read the blob with byte swaps**
  (minimap/minimap.cpp and draw.cpp (the sections table),
  vehicle/vehicle.cpp:1381, race_world/* (race_stream, race_start,
  race_manager, race_world, race_event), race_states/* (route_distance,
  follow_route, handlers), race_event/event.cpp,
  track_collision/track_cell.cpp and track_world.cpp): *Kept by:* Scope: not
  this unit's files (values are correct as they are). Cleared by: Whichever
  unit holds those files, or the last pass: include track_route/file_words.h
  and read the file's bytes with FileU32, FileU16 and FileU8.
- **The AI's LimitByCurve 'table' and a few raw reads whose owner I couldn't
  confirm were left on guest loads** (ai_drivers/ai_drivers.cpp
  (LimitByCurve's table +0 and +4 and its 8-byte entries; LoadS16(record +
  10) near the corner steps)): *Kept by:* Not confirmed to be route file
  addresses (left as they were: correct either way). Cleared by: The AI unit
  after this one, if they are file reads.
- **The AI driver table (AiDriver[7] at [0x826C6074], 43,120 bytes, with its
  embedded AiPath/AiPathEntry/AiCorner/AiOther/AiSkill) is still on the
  guest heap, in 360 byte order. Every per-tick access is guest-address
  translation plus a swap** (itc_recomp/src/ai_drivers/ai_drivers.cpp (whole
  area), schema ai-drivers.toml): *Kept by:* Size: the area's code is
  written on guest addresses (Lfs/Stfs/Load on *_address(), views of
  embedded objects by address, frames passed by address). Also the fallback
  originals that reach the table: c8213ADF8 AllSettled, c8213B1E0 Create,
  c8213B2B8 Destroy, c82139628 UpdateAll with the flag off, c8215F678
  DriveCar, c821399A8 UpdateIdle, c8213F2E0 DropPassed, c8213F530
  AiPath::Update, c8213B310 AiDriver::Update, and unit_12's AdvanceCorners
  fallback. Their conditions (CornersMovable, InOneView, heap checks,
  operator new failing) probably never fail with the native heap, but they
  still read the table by address. Cleared by: A unit of its own (wave C or
  the last pass), for ai_drivers.cpp alone. Drop the never-failing fallbacks
  first (retire those originals), then rewrite the area on host pointers:
  AiDriverData with typed embedded members, frames as host locals. Allocate
  it with NewArray in Create and free it in Destroy.
- **UpdateTrack and UpdateStarting still take r13 (unused since
  NoteFixedSections is plain C++) and write the lifted prologue's stack
  words** (itc_recomp/src/ai_drivers/ai_drivers.cpp): *Kept by:* The
  signatures shared with hooks/ai_drivers.cpp's CallDriverUpdate and the new
  entries. Cleared by: The last pass (drop the parameter).
- **PhysicalPad's own layout constant (kPhysicalPadLayout) is stale: it
  still treats values 7-39 as guest order**
  (itc_recomp/src/schema/model_animation.h (PhysicalPad embeds
  ActionPadValues at +8)): *Kept by:* I only regenerated my own areas. In
  play all four physical pads are inside the InputManager, whose regenerated
  layout already has the new order, and every access goes through a layout,
  so values match either way. Cleared by: The lead's full schema_gen run (or
  schema_gen --area model-animation).
- **PhysicalPad's XInput capabilities at +192 (and anything else in it with
  no field) are still written in guest order, with swaps, by ReadPhysicalPad
  when the caps are read** (itc_recomp/src/hooks/input_update.cpp
  ReadPhysicalPad; schema model-animation.toml PhysicalPad): *Kept by:*
  PhysicalPad's schema is model-animation's: no fields for the caps yet.
  Cleared by: Whoever owns model-animation.toml adding the caps' fields
  (last pass).
- **Input::Update and the mappers' update still go through
  owner_fields::Fields (no swaps now, but a class check per access)**
  (itc_recomp/src/hooks/input_update.cpp,
  itc_recomp/src/action_mappers/action_mappers.cpp): *Kept by:*
  owner_fields::Fields doesn't expose its host element. The listeners
  (mapper + 2464) are reached by a list node's value, so finding their owner
  takes a handle lookup. Cleared by: Last pass: a Fields accessor for the
  host run, then typed struct access.
- **ActionMapper.unknown_2452 (12 bytes) is still guest order**
  (itc_recomp/schema/action-mappers.toml): *Kept by:* Unknown and not read
  by any hand port. Cleared by: Last pass, if anything turns out to read it.
- **CarSound parts' and voice holders' per-access view lookups (one
  OwnerLoad or OwnerStore per word)**
  (itc_recomp/src/car_sounds/car_sound_parts.cpp, car_sound_voices.cpp):
  *Kept by:* XAudio guest calls (xaudio::GuestCall, XAudioFramed) between
  accesses: a Fields translation can't be held across game code. Cleared by:
  wave C's XAudio unit (XAudio's entry points native and direct), then one
  translation per part update; or the last pass.
- **The DSP matrix (operator new[], 24 bytes in guest memory, guest order),
  byte-swapped on every X3DAudio and Update3D access** (X3DAudioDspSettings
  +0, written by Curves, Pan, Matrix and Cone, read by Update3D): *Kept by:*
  XAudio reads it by address (wave C). Cleared by: wave C's XAudio unit.
- **The output and reverb maps and the send lists (CarSound +224..+356) as
  guest-order bytes** (car_sound_3d.cpp (Update3D writes them through
  Fields), xaudio/objects.cpp CarSoundLevelsAt): *Kept by:* XAudio reads
  them by address (MembersOverKept, guest-order bytes). Cleared by: wave C's
  XAudio unit.
- **X3DAudio's 360-shaped stack frames: the prologue saves, back chains and
  vector temporaries (frame+80 and others) stored and read by address**
  (itc_recomp/src/car_sounds/x3daudio.cpp (Calculate, Curves, Pan, Matrix,
  Cone, Doppler, EmitterAngle, Delay), car_sound_3d.cpp): *Kept by:* the
  address interfaces of the Vec helpers and the direct entries the lifted
  callers use (sound cues' sub_8259D160, never seen). Cleared by: the last
  pass (host Vector locals, frames dropped once lifted callers are typed).
- **X3DAudio's and Update3D's .rdata constants loaded by address on every
  call (kZero, kOne, kAxisAbove/Below, kLfeAzimuth, Pan's azimuth tables,
  Update3D's factors)** (itc_recomp/src/car_sounds/x3daudio.cpp,
  car_sound_3d.cpp): *Kept by:* scope. Cleared by: the last pass (constexpr
  where .rdata).
- **The run loop's requests (12-byte elements in the block RequestVector
  allocates through PtrList::AllocateNodes) are still guest heap memory in
  360 order, read per request by ForEachRequest and CopyRequest through the
  Request view** (itc_recomp/src/framework/run_loop.cpp, main_loop.cpp
  (ForEachRequest)): *Kept by:* The lifted originals
  RequestVector::PushBack/Insert/InsertN/Erase (c8209A930, c8209A600,
  c8209A0E8, c82092EF8), still fallbacks for hooks/frame_driver.cpp and
  hooks/app_states.cpp, and PtrList::AllocateNodes shared with the lists.
  Requests only exist on the ticks a handler is added, so this costs little.
  Cleared by: A unit that converts the app's and frame driver's request
  vectors with those originals (the app-states unit or the last pass).
- **The HandlerMap and RequestVector types stay dual: the app's four maps
  and request vector, and the frame driver's maps, are still read through
  the views (OwnerLoad per word). Only the run loop's containers are host
  words now** (app_states/app.cpp, frame_driver/frame_driver.cpp,
  schema/framework.toml): *Kept by:* The App and FrameDriver owners (other
  units' files) and the lifted App/FrameDriver destructors (820941F0,
  820921A8), which call MapDestroy by address. Cleared by: The app-states
  unit (and frame driver's): read their embedded maps' words from their host
  structs as run_loop.cpp now does for the run loop.
- **ApplyRequest (8209A458) and TickHandler::Invoke (82099A98) are still
  reached from ForEachRequest and ForEachTickHandler through calls.call
  (CallFromContextThroughDelegates, TryDirect/CallKnown), not as direct C++
  calls** (itc_recomp/src/framework/main_loop.cpp): *Kept by:*
  TickHandler::Invoke's entry is wrapped by frame_pacing/game_messages.cpp
  (render-only pass skip, diagnostics), which isn't my file; ApplyRequest's
  entry keeps its original fallback for removals. Cleared by: The last pass.
- **The layers' and sound lists' nodes are in 360 byte order, read through a
  handle translation and a swap on every access** (app_states/layers.cpp
  (ListForEach, LayerUpdate, the toggles, OnExit); app_states/containers.cpp
  (ListRemoveIf, ListRemoveValue, ListClear)): *Kept by:* PtrListNode
  (input.toml) is dual and shared by std_list/ptr_list.cpp and every PtrList
  user (input manager, action mappers, run loop, sound manager). Cleared by:
  A unit converting PtrListNode to host storage together with std_list
  (input area, or the last pass).
- **The layers' walks still build guest stack frames (AppCalls::in_frame)
  and pack iterators and functors on them as the original does**
  (app_states/layers.cpp (LayerUpdate, TopThenChildren, LayerApplyOps,
  LayerExit, ListForEach, ListForEachReverse)): *Kept by:* The functors and
  the states' slots are guest calls (lifted 820ACD40, 820ACE80, 820ACEC8,
  the modes' state vtables) that take an r1 frame and write their parameter
  save areas. Cleared by: Porting the states' functors and slots (the last
  pass).
- **Lifted readers of StateLayer reach the host object through raw guest
  loads (handle raw access)** (lifted 820AD2B0 and 820AD300 (the layer's
  state slots 6 and 7, on_covered/on_uncovered), 820AD228 and 820AE198
  (count states). Not seen in play): *Kept by:* Not on this unit's list.
  Cleared by: Their typed ports (small; the last pass).
- **RenderQueue::Add's warning path runs the lifted original c8258EDC8,
  which calls the original PassList::Add c8258EB88. On host lists that means
  raw handle loads and stores, which are correct but logged**
  (itc_recomp/src/hooks/render_queue.cpp NativeRenderQueueAdd;
  itc_recomp/src/hooks/direct_calls.cpp RenderQueueAdd): *Kept by:*
  DebugPrintf's r6 (the key's bits) can't be passed through GuestCall, and
  direct_calls.cpp is shared. Never seen in play (bucket > 2056 or key
  outside +/-10,000). Cleared by: The last pass: make the DebugPrintf call
  through lifted::Call in both adapters and continue natively, then retire
  originals 8258EDC8 and 8258EB88.
- **The fallback originals that make guest lists: c825915E0
  (RenderQueue::RenderQueue) and c82590B38 (through the direct entry
  e82590B38). Because of them, ListAccess and PassListClear keep view
  fallbacks for guest lists** (itc_recomp/src/hooks/device_shaders.cpp
  (825915E0), itc_recomp/src/hooks/direct/unit_44.cpp (82590B38)): *Kept
  by:* --native_heap=false, or a failed state allocation, runs the original
  constructor. Cleared by: The last pass: build host lists without the
  native heap, then drop the fallbacks and the guest paths in ListAccess.
- **RigidBody's dual storage: the render queue no longer reaches
  RigidBody::Mass natively, but with --native_render_queue=false the lifted
  original Replay (c82591238) still passes getter 0x820B6708 to the original
  Partition. The entry would then get an item+4 interior handle into a
  PassListItem array** (lifted originals c82591238, c8258EC38, c82590CB0;
  itc_recomp/src/hooks/vehicle_accessors.cpp 820B6708): *Kept by:* The flag-
  off fallback only. Cleared by: The last pass: RigidBody can go host-only
  as far as the render queue is concerned once the flag-off replay original
  is out of the picture.
- **RenderQueue and RenderQueueState stay in guest storage, 360 order**
  (schema/device-shaders.toml): *Kept by:* Embedded in Scene and Font; the
  state's interior addresses are published to globals read by the single
  commands and the release-list PtrVector users. Cleared by: Wave C or the
  last pass, with the scene and font owners and the single commands.
- **A raw 4-byte access at +0 of a RunLoop** (logged once per attract race
  since wave B; the RunLoop is host now): *Kept by:* a lifted or original
  reader of the run loop's vtable word not found yet. Cleared by: the last
  pass (find it with the raw-access log's caller).

From wave C (2026-12-13):

- **The AI driver table (AiDriver[7] at [0x826C6074], 43,120 bytes, with its
  embedded AiPath/AiPathEntry/AiCorner/AiOther/AiSkill) is still on the
  guest heap, in 360 byte order: every per-tick access is an address
  translation plus a byte swap** (ai-table;
  itc_recomp/src/ai_drivers/ai_drivers.cpp (whole area), schema ai-
  drivers.toml): *Kept by:* Size alone. The fallbacks no longer block it:
  every reader is now a hand port (no lifted code reads the table).
  Suggested plan: a host struct AiDriverData with typed embedded members,
  allocated with NewArray in Create and freed in Destroy, and [0x826C6074]
  holding its handle. Then convert the area function by function from
  uint32_t addresses to AiDriverData&/AiPath& (AllSettled's 6,160-byte frame
  copy becomes a host copy), with frame out-parameters as host locals, and
  racer_controllers and race_world_reset given references or indices. This
  needs several agents, split by section of ai_drivers.cpp (set-up and
  skill; speeds and steering; the path and its corners; others; updates),
  and all of it has to land in one change. Cleared by: A dedicated wave-C
  follow-up (multiple units over ai_drivers.cpp, landed together).
- **UpdateTrack/UpdateStarting (Frame96) and NoteFixedSections still write
  the lifted prologue's stack words (saved lr, r30/r31 and the back chain)
  into guest stack pages** (ai-table;
  itc_recomp/src/ai_drivers/ai_drivers.cpp (Frame96, NoteFixedSections)):
  *Kept by:* No behavior change: those words land in heap-backed stack
  pages, which a later uninitialized read could see. Dropping them is
  probably safe but unverified. Cleared by: The table move above, or the
  lead after a digest check with the writes removed.
- **The native_ai_drivers flag no longer gates the ten entries above, and
  the other ITC_AI_DRIVERS entries still register with it, although their
  lifted copies were retired in wave B. With the flag off, those addresses
  have no lifted body to fall back to** (ai-table;
  itc_recomp/src/hooks/ai_drivers.cpp): *Kept by:* Out of scope: same as
  wave B's entries. Cleared by: The lead: make the area's entries always on
  and drop the flag, or keep it as documentation only.
- **The camera path evaluation frames (CurveEvaluate's +80..+124 Hermite
  frame, PathEvaluate's and TvStep's frames, SplinePoint's 720-byte frame)**
  (camera-block; itc_recomp/src/camera_modes/paths.cpp): *Kept by:* The
  address interfaces of HermiteBasis, SplinePoint and RoutePoint, and the
  direct entries 820AC060, 820AC1D0, 820AC178, 820AC248, 82293A48, 820ABDA8
  and 820AB6A0. Once the originals in retire_originals are gone, nothing
  calls those entries. Cleared by: The last pass: delete those direct
  entries once the originals are re-emitted, then give HermiteBasis,
  SplinePoint and RoutePoint host Vector overloads with host locals.
- **Viewport and entry fields (cameras' ViewportUpdateEntries, SetZoom,
  SetRoll, Set, LookAt, FromViewport) still read guest-order heap pages**
  (camera-block; itc_recomp/src/cameras/cameras.cpp, camera_modes/*.cpp):
  *Kept by:* Viewport is still on guest pages. The raw lifted accesses in
  StageLoadTick 82166B40 (view_mode) and CourseView::Draw 822282E8
  (entries+72), the hand ports' raw-address copies, and interpolation
  reading viewport entries through CameraPass::FromViewport. Cleared by: A
  follow-up camera-block unit that ports 82166B40 and 822282E8 (or wave D
  for the interpolation-noted entries), then makes Viewport host storage
  behind typed accessors.
- **The CameraDirector block (RaceMode +10512, 77,392 bytes: director,
  TvCamera, chase, view and intro cameras, cutscene) is still guest-order
  bytes in the host RaceMode** (camera-block;
  itc_recomp/src/camera_modes/*.cpp (words.h, GuestWords cam.U/SetU)): *Kept
  by:* Scope: every camera_modes hand port reads it in guest order. Lifted
  RaceMode::Init 82151D20 and Dtor 82107518 hand its address to the member
  constructors and destructors. Cleared by: A dedicated unit converting the
  camera_modes hand ports together (or the last pass).
- **Route file raw reader c82155288 (the TvCamera::TvCamera original) is
  still referenced** (camera-block; itc_recomp/src/hooks/camera_modes.cpp
  (ITC_CAMERA_MODES_CONSTRUCT macro's flag fallback, and
  CameraModesStep82155288's ChaseNative/NativeAtexit fallback)): *Kept by:*
  The construct macro, which is shared by six constructors, falls back to
  its original when native_camera_modes is off. Cleared by: Dropping the
  macro's flag fallback and the step's fallback, the same way as this unit's
  (the last pass).
- **Direct entry 82152D80 (CameraPath::Load) still falls back to c82152D80
  when native_heap or the archive queue is off** (camera-block;
  itc_recomp/src/hooks/camera_modes.cpp): *Kept by:* Not a path-file reader:
  the native OnLoaded still swaps the file. Left as it is. Cleared by: The
  last pass.
- **The effect types are still guest-heap objects in the 360 byte order.
  Every per-frame access swaps, and accesses outside the stack frame go
  through guest.h or Memory's heap path** (overlay-effects;
  race_overlays/race_overlays.cpp
  (Trail/Smoke/Sparks/ParticlesB/C/Marker/LightSprite/ModelSprite updates,
  emits, resets, constructors) and race_overlays/updates.cpp (all Record
  ports)): *Kept by:* About 4,000 lines of address-based hand ports, plus
  the lifted set-up and teardown readers below. Cleared by: A later unit
  that converts the effects' hand ports to host structs together with the
  set-up and teardown readers below, possibly split by type (Smoke,
  Particles B and C first, since no lifted code reads them per frame).
- **Lifted set-up and teardown readers of the effect types (not per frame):
  CreateChildren 82123450 (allocates the 38 children through sub_82295398),
  DeleteChildren 82125970, the Inits 821292C8 (Trail), 8212B3A8 (Smoke),
  8212C0C0 (ParticlesC), 8212CBC8 (Marker), 8211E8A8 (LightSprite) and
  8211F178 (ModelSprite), and the destructors 8212A1C0, 8212CB70, 8212D680,
  8212EA40, 8211F0C0 and 82122900** (overlay-effects;
  src/lifted/batch_006.cpp): *Kept by:* Scope: not on the hot path. Cleared
  by: The type move's unit. CreateChildren needs lift.py's host_alloc for
  its 38 allocations, or a port.
- **The lifted ModelSprite state steps 8211F530, 8211F6F8, 8211F1C8,
  8211F278, 8211F8C0 and 8211FF20, called by name from the new
  ModelSpriteUpdate port. They never run in play because +336 stays 0**
  (overlay-effects; src/lifted/batch_029.cpp and related batches; called
  from race_overlays/updates.cpp ModelSpriteUpdate): *Kept by:* Scope (about
  1,000 lifted lines, never seen in play). Cleared by: The type move's unit,
  or the last pass.
- **Lifted originals the effects' hand ports fall back to when they decline.
  The declines are capacity 0 or -1, where the original traps
  (lifted::Trap), so they probably never run: c821292E8 Trail::Update,
  c8212D818 Sparks::Emit, c8212DDC8 Sparks::Update, c8212AA78 Smoke::Update,
  c8212B748 ParticlesB::Update, c8212C2F0 ParticlesC::Update, c82124EE0
  UpdateTrails, c821252D0 UpdateParticlesB and c82125B60 UpdateSmoke, plus
  their e-forms in updates.cpp's direct::** (overlay-effects;
  hooks/race_overlays.cpp and race_overlays/updates.cpp direct::): *Kept
  by:* Each hand port would have to cover the trap case itself: the
  original's stores up to the trap, then lifted::Trap. Not done here.
  Cleared by: The type move's unit, or the last pass. Alternatively the lead
  deletes them if a log shows they never run.
- **LightSprite::Record's early-return check in CarOverlays::Record still
  reads the sprite's +96 through guest::LoadU32** (overlay-effects;
  race_overlays/race_overlays.cpp record_direct): *Kept by:* The LightSprite
  type is still guest storage. Cleared by: The type move.
- **Fallbacks taken only with a flag off: --native_heap
  (hooks::NativeHeapActive() is ITC_FLAG(native_heap) now that the harness
  scope is gone), --native_memcpy, or --native_models** (part-models;
  hooks/car_models.cpp: c820D07C8, c820D5D20 (heap part), c820ED6D0 (heap
  part), c820ECF08, c820D59D8, c820D5AC0, c820EEAE8, c820EEF08, c820C4DD8
  and c820ED630 (native_memcpy). hooks/models.cpp: c8258E138, c82596F68
  (memcpy and lifetime), c820A08A0 and c820A07F0 (archive queue and heap).):
  *Kept by:* the flags' off paths (the default is on, so these never run
  with the default settings). Cleared by: the lead deciding to drop those
  flags' off paths (then each fallback goes); or the last pass.
- **Fallbacks for declined cases in the model lifetime and the texture
  provider vector: no room in the pending frees, a block not from the
  allocation layer, LoadFits, or operator new declining** (part-models;
  hooks/models.cpp: c825970A8 and c82597148 (XPR release and destructor),
  c82590EF0, c82594850, c825943E0, c825948C0, c82594970, c82594F58,
  c820CE928, c820CE990, c8258E410, c8258E498, c82594570, c825942B8,
  c825947D0, c82596920, c825963F0, c8259A9E0, c82599A20, c820A06D0, and
  c825A70E8 (operator delete).): *Kept by:* the hand ports' checks that hand
  the case back before changing anything. Cleared by: porting the pending
  frees' full path and Model::Load's original's paths (a later wave or the
  last pass).
- **The ScopedLock fallbacks for critical sections other than the memory
  blocks' and the movie wrapper's** (part-models; hooks/models.cpp:
  c8258E580 and c8258E5B8): *Kept by:* other critical sections still go
  through the kernel's import (RtlEnter and RtlLeaveCriticalSection).
  Cleared by: a typed port that calls the import directly (small; the last
  pass).
- **Fallbacks for the declined cases of VertexDeclaration and
  VertexShader::Init** (part-models; hooks/models.cpp: c82589728 (a type
  pair the tables don't cover: a debug message) and c822A8740
  (VertexShader::Init's original, called where its plain C++ declines)):
  *Kept by:* paths never seen in play that print debug messages. Cleared by:
  the last pass.
- **Material passes fallbacks for memcpy declines and frame overlap** (part-
  models; hooks/material_passes.cpp: c820D1CB0 (TransposeRotation when
  c_runtime::Memcpy refuses), c820D3318 (SetMaterials declining), c820D1EB8
  (ProjectorMatrices declining)): *Kept by:* c_runtime::Memcpy's overlap and
  no-block refusals, which leave the copy order to the original. Cleared by:
  a memcpy port that covers overlap in the original's loop order (the last
  pass).
- **Car model fallbacks for declined cases beyond the flags** (part-models;
  hooks/car_models.cpp: c820D0758, c820D5EC8, c820D9110, c820D67E8,
  c820D79B0, c820D47A8/c820D4F80, c825998A0, c820D4508, c820ECFC8,
  c820D5750, c820ED020, c820C8DE8, c820EE638, c820C3CE0, c820D4078,
  c820ED090, c820EEA78, plus lifted::Enter(game::Resource::Release)): *Kept
  by:* the ports' checks (TextureFreeable, DecalsNative, TgaDecodable,
  DecalRegionPorted, CarModelsSceneSetUpNative), which hand back unported
  paths. Cleared by: later waves or the last pass.
- **Model, PartModel, XPR and TextureProvider bytes are still in guest order
  inside host owners, and other readers still look up the owner for each
  object** (part-models; scenery_lists/model_draws.cpp (Model::RecordShape,
  RecordMaterials), car_draw, course_scenery, native/vertex_arena.cpp,
  scene_loaders, and the direct XprGetTexture callers
  (sprites/billboard_record.cpp, car_draw/parts.cpp,
  car_scene_draw/scene_draw.cpp, scene_loaders/pools.cpp)): *Kept by:* the
  readers spread over about 20 files, the renderer's vertex arena reading
  model fields by address, and the owners' schemas deciding the embedded
  words' order. Cleared by: a unit that holds scenery_lists, car_draw and
  the owners' schema files: declare the embedded XPR and provider words as
  lone host fields in each owner and pass resolved owners (ObjectWords::Near
  or direct()) down the draw.
- **The DSP matrix (24 bytes from operator new[] in the heap, guest order),
  translated and swapped on every X3DAudio and Update3D access** (xaudio;
  itc_recomp/src/car_sounds/x3daudio.cpp (MatrixWord and the Lfs/Stfs on
  m.U32(Dsp(dsp).matrix_address()) in Curves, Pan, Matrix, Cone),
  car_sound_3d.cpp (Update3D's coefficient read), hooks/car_sounds.cpp
  CarSoundsSetUp (allocation)): *Kept by:* Not XAudio, as the wave B
  leftover said: XAudio never reads the matrix, because Update3D copies its
  coefficients into the output map. The real blocker is that X3DAudio's code
  is shared with the lifted sound cues caller (sub_8259D160, through the
  X3DAudioCalculate entry), which passes its own guest-order matrix. A host-
  order matrix for the car sounds alone needs x3daudio::Mem to carry a per-
  call matrix order, or that caller typed. Cleared by: The last pass: give
  x3daudio::Mem a matrix accessor (the matrix translated once per call, host
  order only when Update3D built the Mem), allocate the car sounds' matrix
  host-side in CarSoundsSetUp, and free it in CarSoundsDestroy.
- **CarSound parts' and voice holders' per-access view lookups (OwnerLoad or
  OwnerStore per word)** (xaudio;
  itc_recomp/src/car_sounds/car_sound_parts.cpp, car_sound_voices.cpp):
  *Kept by:* Not done in this run, which covered the lifted slots and the
  maps. XAudio's entry points are native, but car_sound_voices still reaches
  them through GuestCall (lifted::Call and ImportAt for the locks) between
  accesses. A Fields could in fact be held across those calls (the
  CarSoundArray never moves and XAudio never frees it), but making it so
  means reworking about 2,100 lines. Cleared by: The last pass: one Fields
  (or the CarSoundArray element's host struct) per part update, kept across
  the XAudio calls.
- **The 32 remaining lifted XAudio functions (teardown, destructors, factory
  creates, XmaCodec::SubmitPacket, SubmixVoice::SetFormat, the allocator's
  82460538/82460410/82460470)** (xaudio; src/lifted/batch_015.cpp,
  batch_016.cpp, batch_021.cpp, batch_026.cpp, batch_027.cpp): *Kept by:*
  Scope: none seen in play and none in a per-frame path; most only run at
  XAudio's shutdown, which never happens. Cleared by: The last pass, or a
  unit that moves the XAudio objects to host order.
- **The XAudio objects themselves (voices, engine, codecs, matrices, packet
  lists, reverb) in guest heap memory, 360 order** (xaudio;
  itc_recomp/src/xaudio/*, schema xaudio*.toml): *Kept by:* Size: the bump
  allocator hands out heap addresses that every voice and codec function and
  the mixer walk by address. This is shared with the audio thread. Cleared
  by: A unit of its own (the last pass): host-allocate the bump allocator's
  block as typed objects, then port the voices and codecs to typed access.
- **8209C6E0's original fallback still reads the lights in guest order**
  (scenery-pools; interpolation/blend_state.cpp
  ITC_NATIVE_ENTRY_ALWAYS(8209C6E0), the !native_billboards branch): *Kept
  by:* interpolation files (wave D; not editable here). Cleared by: the lead
  or wave D: drop the else branch (call the native builder always), then
  retire original 8209C6E0. It is reached only from the 8209CC38 original.
- **8209CC38's original fallback (Billboards::Record) reaches the 8209C6E0
  original** (scenery-pools; debug/frame_state_diff.cpp
  ITC_NATIVE_ENTRY_ALWAYS(8209CC38), the !BillboardsNative branch): *Kept
  by:* its only lifted caller, the 8209CDB0 original, called from the
  82148658 original (retired here), so it should now be unreachable. Cleared
  by: the lead: drop the fallback and retire originals 8209CC38 and 8209CDB0
  if nothing else calls them.
- **SceneryModel::RecordShape's original (82146BD0) reads the
  AnimationFrameEntry in guest order** (scenery-pools;
  hooks/scenery_lists.cpp SceneryListsRecordShape, the SlotDiagnostics()
  branch): *Kept by:* the slot diagnostics mode (non-default debug flag),
  which runs the original. Cleared by: the lead or the last pass: drop that
  fallback (diagnostics then use the port) and retire original 82146BD0.
  Until then, slot diagnostics read animated textures' ids swapped.
- **The scenery list items' key (+8) and the list headers, 360 order**
  (scenery-pools; course_scenery list_items, Scenery +116 to +171): *Kept
  by:* Acquire and Find copying keys into the pool objects' key buffers;
  other readers of Scenery. Cleared by: the pool objects' and Scenery's
  conversion (the last pass).
- **Swap-once assumption** (scenery-pools; LightFileToHostOrder and
  AnimationSetToHostOrder): *Kept by:* each runs once per load, at the parse
  (OnLoaded after Archive::Load). Re-parsing the same loaded data without a
  reload would swap it back. Cleared by: the lead's check: the attract race
  digest plus a log, or a once-per-blob guard if a re-parse ever shows up.
- **Remaining view accesses to the vehicle's embedded records outside the
  converted per-tick functions go through OwnerLoad (owner layout lookup,
  out of line, not logged)** (vehicle-core; car_physics/car_data.cpp,
  car_setup.cpp, rigid_body.cpp, collision_world.cpp,
  vehicle_accessors/vehicle_accessors.cpp, plus the _address() calls of
  every converted file): *Kept by:* scope (no typed rewrite yet);
  schema_gen's direct() resolves only a type's own handle. Cleared by: the
  last pass, or a schema_gen change (see for_lead) that makes direct() work
  for embedded host records.
- **The vehicles' own vectors and matrices are host-order lone fields, but
  code still reads them by address (LoadVector, StoreVector, GuestWords,
  Lfs/Stfs, the matrix and vector libraries), with one HostObjectBytes
  lookup per access** (vehicle-core; car_physics/*.cpp,
  vehicle/vehicle.cpp): *Kept by:* the libraries' address interfaces, and
  interpolation notes some of these operands by address (body matrix +3312,
  ground matrix, body matrix copy +208). Cleared by: wave D for the operands
  interpolation notes; the last pass for the others (host Vector/Mat4
  overloads on the struct's floats).
- **Track positions inside the vehicle (+5232, +5328) stay in the 360's
  order (swaps on every field read; the range is now found once through
  plain::Bytes)** (vehicle-core; track_collision/track_ground.cpp,
  track_cell.cpp, vehicle/vehicle.cpp (TrackPositionCopy,
  UpdateTrackPositions)): *Kept by:* TrackPosition is a guest type in
  collision-world.toml with overlapping u16/u32/u64 fields, so host members
  would need those overlaps settled first. Cleared by: a unit that holds
  collision-world.toml: make TrackPosition host (resolve point_xy/point_x
  and the cell/section overlaps), then embed it in Vehicle.
- **Lifted code and other areas' hand ports that read Vehicle by raw guest
  loads now take the handle raw-access path (correct, logged once per type
  and offset)** (vehicle-core; lifted 82160880, 821653E8, 82166658,
  82216850; the originals used as fallbacks (820AF1C0, 820C27E8, 820C0D28,
  820B0EE8, 820B5B08, 820B5670 and others, if they ever run); hand ports
  listed in for_lead): *Kept by:* other units' files and lifted code.
  Cleared by: the two follow-up agents (hand ports) and the lead's re-emit
  (lift.py on host types).
- **HVehicle/HWheel/HCarData etc. abort, with a log line naming the address,
  when given a record outside the vehicles' array** (vehicle-core;
  car_physics/vehicle_host.h): *Kept by:* the typed fast path has no
  fallback per member. Cleared by: none needed if every caller passes a
  vehicle's record, which is true for all native callers I traced. A lifted
  caller passing another record would stop the game with a named log line.
- **VehicleEngineTorque's stores to its caller's frame; VehicleUnflip's
  frame** (vehicle-core; car_physics/vehicle_update.cpp,
  vehicle_physics.cpp): *Kept by:* scope. Cleared by: the last pass.
- **TrackPosition views on the vehicle's +5232 and +5328
  (car_sound_parts.cpp, the wheels' track flags and the own position's
  flags) still read guest-order bytes** (vehicle-readers-a;
  car_sounds/car_sound_parts.cpp lines ~486 and ~1295): *Kept by:*
  TrackPosition is a guest type (the core's leftover). Cleared by: the unit
  that makes TrackPosition host (collision-world.toml).
- **The vehicle's matrix +3312 is copied by address through Buffers_Memcpy**
  (vehicle-readers-a; car_draw/car_draw.cpp:342, minimap/draw.cpp:379):
  *Kept by:* interpolation notes these copies by address. Cleared by: wave
  D.
- **Lfs/Stfs by address on the vehicle in camera_modes (RigidBody accessors
  through body()) and Vec4Copy on wheel mount points** (vehicle-readers-a;
  camera_modes/views.cpp): *Kept by:* scope; they already read host bytes in
  place. Cleared by: the last pass.
- **RaceStates::LinkTick (82166658) is still lifted and reads Vehicle
  car_flags, body and status+8 by raw loads, every tick in free run (kind
  2)** (vehicle-readers-b; src/lifted/batch_008.cpp (f82166658, tail-called
  from f82169290 FreeRunTick)): *Kept by:* Size, and it can't be checked:
  free run doesn't happen in the attract race or the tick replay. Cleared
  by: The lead's re-emit for the named fields, or a later unit that ports
  LinkTick together with NewStage (821634D8) and FreeRunTick, checked with a
  free-run pad replay.
- **821653E8 (RaceTick's 0x8 check) and 82216850 (PreRaceUpdate's kind 4)
  are lifted readers of Vehicle that are never seen in play** (vehicle-
  readers-b; src/lifted/batch_036.cpp, batch_037.cpp; reached through
  RaceTick's and PreRaceUpdate's originals): *Kept by:* Scope (not per
  tick). Cleared by: The last pass.
- **The replay snapshots' vehicle copies go through raw word copies on the
  host vehicle** (vehicle-readers-b; replay_snapshots/records.cpp
  (Record5232 Save/Restore, Member1136 Save/Restore)): *Kept by:* Twice a
  race only; the raw path is correct. Cleared by: The last pass (typed
  copies between the snapshot records and VehicleData).
- **Route blob reads with byte swaps in the race_world and race_states files
  I didn't touch** (vehicle-readers-b; race_world/race_manager.cpp,
  race_world.cpp, race_states/handlers.cpp, race_event/event.cpp, and any
  route views left in race_states/route_distance.cpp beyond Fits): *Kept
  by:* Scope: the wave B leftover was only for files touched anyway. Cleared
  by: Whoever holds those files next.
- **race_overlays read the view's vehicle's records through TryInVehicle,
  keeping a view fallback that never runs in play** (vehicle-readers-b;
  race_overlays/race_overlays.cpp): *Kept by:* Caution: OverlayView's
  vehicle isn't proven to always be a vehicle. Cleared by: None needed.
- **The vehicle accessors on addresses** (`vehicle_accessors/vehicle_accessors.cpp`:
  VehicleSpeed, VehicleFloat2224, VehicleIdentity and the rest): *Kept by:*
  about 15 areas calling them with handles from `Vehicle::Get` and 360
  fields. Cleared by: the last pass (pointer versions, the lookup at each
  area's call site).
- **`VehicleAddressOf`** (`car_physics/vehicle_host.h`, a pointer back to its
  handle for the address-only callees: the track collision callback, Unflip's
  axis, SurfaceValue's record check, the interpolation-noted matrix calls):
  one image word and a `DescribeHandle` a call. *Kept by:* those callees'
  address interfaces. Cleared by: their pointer versions (wave D for the
  matrix calls, the last pass for the rest).
- **The r3 convention** (`car_physics/car_physics.h`, `kR3Vehicle` and
  `VehicleR3`: pointer functions return an offset into the vehicle, the
  entry adapters turn it back into the address lifted callers see in r3):
  *Kept by:* lifted callers reading r3. Cleared by: those callers typed (step
  10), or dropped where no caller reads r3.
- **Set-up paths on addresses** (`VehicleReset`, `VehicleSetUpGearing`,
  `VehicleConstruct`, `WheelCopy`, `car_data.cpp`, `car_setup.cpp`):
  *Kept by:* scope (not per tick). Cleared by: the last pass.

From wave D (2026-12-13):

- **Camera passes are read and written by image address in 360 order
  (CameraOf, OnTick's projection and look-ats, BeforeDraw's and the
  billboards' Replace/Restore, PassOfViewProjection's range). Their
  addresses are also the camera products' identities (kCameraPasses
  0x826BAC00 + pass*592)** (interpolation;
  itc_recomp/src/interpolation/blend_state.cpp (CameraPass,
  PassOfViewProjection, CameraOf, OnTick, BeforeDraw, BeforeBillboards)):
  *Kept by:* CameraPass stays in the image as 360 bytes. Its address range
  is the identity that pairing and PassOfViewProjection use. Cleared by: The
  cameras agent: keep CameraPass at its image addresses (identity). If its
  bytes turn host order, it must be reachable as a host object's lone f32
  fields behind handles at the same numbers (LoadMatrix/StoreMatrix's new
  host path), or interpolation gets typed accessors for the passes in the
  same change. Moving the passes to other addresses would change the
  identities, which is not allowed.
- **The per-object recorder's world (r5) is read by address in
  BeforeRecordObject, and written back by address under
  --blend_while_drawing (off by default)** (interpolation;
  itc_recomp/src/interpolation/blend_state.cpp BeforeRecordObject /
  ITC_NATIVE_ENTRY_ALWAYS(825953D0)): *Kept by:* The recorder is entered
  only through its entry with ctx.r5 (lifted or native callers pass an
  address). Cleared by: Not needed while the world is a 360-order range or a
  host object's lone f32 fields behind a handle (LoadMatrix's host path
  reads both). A data overload is needed only if a caller hands the recorder
  a matrix with no handle.
- **Motion blur's velocity log (--log_motion_blur_velocity) reads
  view+8080/+8144 and view+44/+48 by address** (interpolation;
  itc_recomp/src/interpolation/blend_state.cpp MotionBlurLog::OnCopy): *Kept
  by:* Diagnostic only (flag off by default). Cleared by: Last pass, or
  post_effects' view becoming typed.
- **Glow interpolation reads and writes the glow object's words by address
  (guest::LoadFloat/LoadU32/StoreU32)** (interpolation;
  itc_recomp/src/interpolation/glow.cpp): *Kept by:* The glow object's
  storage (post effects). It works on host objects through RawHandleLoad.
  Cleared by: Last pass, with the post effects' types.
- **MatrixMultiplyTranslation has no noted host overload** (interpolation;
  itc_recomp/src/car_physics/vehicle_update.cpp (not my files)): *Kept by:*
  It lives in car_physics, not matrix_math. Cleared by: The
  cameras/car_physics agent: if it notes (or its callers note its output),
  use matrix_math::Multiply's noted overload or
  BlendState_OnMultiply(NotedMatrix...) in its host overload.
- **CarDrawBlock (the scene model's +4288..+4915: world +16, wheel turns and
  spins +80..+591) and the car draw's matrix blocks stay as guest-order
  bytes inside the host SceneModel. The notes now get their data from those
  bytes, swapped at the note, rather than interpolation looking them up**
  (car-draw; itc_recomp/schema/scene-models.toml (SceneModel
  draw_block/matrix bytes), car-draw.toml CarDrawBlock; car_draw/lamps.cpp
  BlockMatrices; interpolation/blend_state.cpp FindHandleMatrix's SceneModel
  +4304 case; matrix_math.cpp SceneModelMatrixBytes): *Kept by:* Readers of
  the block's bytes in guest order in about 11 native files outside this
  unit (second_set/objects.cpp, location_screen, race_update,
  front_end_car_draw, stand_models/setters.cpp, tuning_machine,
  tuning_screen, tuning_pages, race_overlays, scene_models, course_routes),
  plus lifted batches that reach the scene model's +4288 range raw.
  Interpolation's FindHandleMatrix and matrix_math's SceneModelMatrixBytes
  both treat +4304 as guest order. Cleared by: One unit that owns
  SceneModel's draw block together with all its readers: declare the world
  and wheel matrices as lone f32 fields (host order), drop the SceneModel
  special cases in FindHandleMatrix and SceneModelMatrixBytes, give
  BlockMatrices host Mat4 references, and pass Mat4 data straight to the
  notes. Or the last pass.
- **The car draws' frames stay on the guest stack, including the RotateX/Y/Z
  turn scratch at frame - 80 (parts.cpp, wheels.cpp) and the frame matrices
  handed on as worlds** (car-draw; itc_recomp/src/car_draw/parts.cpp,
  wheels.cpp, shadows.cpp, interior.cpp, lamps.cpp): *Kept by:* Frame
  products are passed as the world to CarPart::Draw/ModelDraw, and the
  recorder reads them by address (BlendState_BeforeRecordObject,
  RecordObject's r5). The turn's stack stores were kept because callees read
  stale stack words ('what the stack held'), so dropping those stores could
  change what a later read finds. That is a behavior risk for a tiny gain
  (the note reads only the turn, which is not a camera). Cleared by: The
  last pass, once the recorder takes its world by data and the stale-stack
  readers are typed.
- **Fit's frame and the Vector16 header (car_scene_draw) are still 360 stack
  locals. Interpolation no longer keeps them (Fit's notes carry data now)**
  (car-draw; itc_recomp/src/car_scene_draw/texture_projection.cpp,
  vector16.cpp): *Kept by:* Callees that take addresses (Inverse,
  Perspective, FrustumFromMatrix, PlaneSegmentCrossing, BoxFromPoints,
  Vector16PushBack, Times) and the lifted PushBack fallback, which reads the
  header. Fit runs a few times a frame. Cleared by: The last pass.
- **Vector16::PushBack and InsertN's element copies still do one handle
  lookup each** (car-draw; itc_recomp/src/car_scene_draw/vector16.cpp):
  *Kept by:* Size only (8 pushes per Fit). Cleared by: The last pass.
- **minimap's copy of the vehicle's +3312 through Buffers_Memcpy (the other
  half of that leftover)** (car-draw; itc_recomp/src/minimap/draw.cpp:379):
  *Kept by:* Not this unit's file. It isn't noted by interpolation either:
  Buffers_Memcpy has no BlendState call. Cleared by: Whoever holds minimap:
  car_physics::HVehicle(v)->matrix_3312_m00.. stored with guest::StoreWords,
  as done in car_draw.cpp.
- **CameraPass's storage is still 360-order bytes in the image (0x826BAC00 +
  592*i). Its view, projection, view_projection and view_built are read and
  written by address, as words** (cameras-vehicle;
  itc_recomp/src/cameras/cameras.cpp (Cam = schema::CameraPass), plus about
  25 reader areas (car_draw/*, course_scenery/*, race_overlays, sprites,
  minimap, post_effects, material_passes and others), lifted/originals.cpp,
  and interpolation/blend_state.cpp (CameraOf, OnTick, BeforeDraw, the
  billboards, PassOfViewProjection)): *Kept by:* The passes' image addresses
  are interpolation's camera identities and PassOfViewProjection's range, so
  they can't move. An image range can't be a host object behind a handle at
  the same numbers, so LoadMatrix's host path can't serve it. Lifted
  originals read the passes with guest loads. Cleared by: The last pass:
  typed accessors for the 21 passes in blend_state.cpp, every reader area
  and the lifted originals, all in one change (the bytes swapped to host
  order in place, at the same addresses). Not worth it for this unit's
  0.25%: the per-pass frame work is now host order.
- **AppCameraCamera's matrices (view, projection, view_projection,
  view_built) are still bytes fields in the guest's order inside its host
  object** (cameras-vehicle; itc_recomp/schema/cameras.toml
  [AppCameraCamera]; read through cameras.cpp's Camera::Update and Lvx/Stvx
  (HostObjectBytes)): *Kept by:* Scope: AppCamera itself is already a host
  type, and its per-tick handlers (app_start_up/app_camera.cpp) read their
  members through direct(). The camera's matrices are written only by
  Camera::Update, which now stores host values once each. Cleared by: The
  last pass: turn the four matrices into 16 lone f32 fields each. Address
  readers and LoadMatrix's host path then read them in host order unchanged.
  Before that, check the lifted readers' raw accesses.
- **camera_modes' noted matrices on the CameraDirector block and frames:
  chase.cpp's four MatrixMultiplyTranslation(address) calls (out f+160,
  f+208, f+112; translation written at f-80) and its RotateY(f+144, f+144,
  c.look_angle_address(), f-80); views.cpp TargetTrack's Copy(last_turn,
  turn)** (cameras-vehicle; itc_recomp/src/camera_modes/chase.cpp,
  camera_modes/views.cpp): *Kept by:* The CameraDirector block (RaceMode
  +10512) is still guest-order bytes, and the frames feed
  matrix_math::Vec4Transform's address interface. Cleared by: The
  camera_modes block conversion unit (existing leftover). It can use
  car_physics' new host MultiplyTranslation overloads and the noted Rotate
  overloads.
- **MatrixMultiplyTranslation's address versions still write the translation
  into the caller's frame (+112) for their remaining callers** (cameras-
  vehicle; itc_recomp/src/car_physics/vehicle_update.cpp
  (MultiplyTranslationWords); callers minimap/draw.cpp,
  material_passes/projector.cpp (2), scenery_lists/model_draws.cpp,
  camera_modes/chase.cpp (4)): *Kept by:* Those callers' operands are
  addresses (other units' areas). Cleared by: Each area's own conversion,
  using the host overloads (TranslationIds, or address out with host m).
- **SyncFromBody's non-host-body branch copies the body matrix with
  MatrixCopyRows by address** (cameras-vehicle;
  itc_recomp/src/car_physics/vehicle_state.cpp): *Kept by:* Only for a rigid
  body without a host struct (none in play). Cleared by: The last pass (drop
  the branch once every body is host).
- **TickUpdate stores its two wheel products into the car draw block by
  address (guest::StoreWords at wheel_spins/wheel_turns + 64k)** (cameras-
  vehicle; itc_recomp/src/race_update/race_update.cpp (MultiplyInto, the
  MultiplyTranslation address-out overload)): *Kept by:* CarDrawBlock
  belongs to the other wave D unit. Cleared by: That unit, or the last pass:
  take the block's host matrix as the out and use the host-out overloads.
- **VehicleAddressOf in SyncFromBody** (cameras-vehicle;
  itc_recomp/src/car_physics/vehicle_state.cpp): *Kept by:* It's needed for
  the identities (the handle addresses of +208/+3248/+3312) and for the
  body's vehicle_matrix pointer word (a 360-layout field). One call per
  SyncFromBody. Cleared by: None needed. Removing it would need an identity
  that isn't an address, which interpolation doesn't take.
