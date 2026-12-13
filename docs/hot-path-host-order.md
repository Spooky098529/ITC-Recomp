# Hot paths in host byte order (a plan; step 1 done)

Written 2026-12-04 on `d3d11-speedup`, after the Athlon II's runs
(`docs/windows.md`, round thirteen). For the user's review.

## The goal

The user's rule: **no byte swapping outside loads from the game's files**.
It matters on the hot paths, so this plan is limited to them: the code that
runs every frame in a race reads and writes the game's objects as host-order
C++ structs, and swaps only where data is loaded from the game's files (and,
for the saves, where they're read and written).

This is part of what E5 leaves (`docs/e5-native.md`, "What's left of step 10":
1,590 schema types still in the 360's layout, 112,420 guest loads and stores
in the lifted code, 24,268 in the hand ports). Here only the hot paths'
types are converted, not all of E5.

## Why

On the Athlon II (512 KB L2, no L3) a pair of frames costs the main thread's
logic pass (~62 M cycles: the game's update ~28, its draw step ~21,
interpolation ~13) plus a render thread frame (~49), ~111 against the ~100
60 fps needs (`docs/windows.md`). The same code takes ~5-9x this PC's cycles
there, mostly memory latency. The hot paths still reach the game's objects
by 360 addresses (`guest.h`'s translation) in big-endian layout (`bswap` in
`Passes::State::Draw`, `guest::LoadWords`, `memory::LoadOverlay`,
`LoadHandleWords` in the Athlon's profile).

## The hot paths (the Athlon's `itc_068`, race seconds)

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
before (the user's call, 2026-12-13: no Wine or Athlon measurement).

## Open questions

- How much of the Athlon's time the swaps and address translation really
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
- **How sure.** Per-type figures are ±30% (about 12 samples per 0.1%), and unit totals ±25%. Two units estimated their inline share by reading the code, not by annotation. Skid moves samples between neighboring functions. All of it was measured on this PC; on the Athlon, which is latency-bound, the translation lookups (table chases) probably weigh more, but that isn't measured. The gains below are the cost each change addresses, so they are upper bounds.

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
6. **Athlon:** measure wave A1 on the Athlon (or under Wine with `--log_render_phases`) before committing to A2 and B? All of these figures are from this PC, where the latency-bound lookups weigh less. Answered 2026-12-13: no gate (every wave is done) and no Athlon measurement; the waves are tested on this PC.

## Running the waves as swarms (2026-12-13, the user's call)

Each wave runs as a swarm, as E5's steps did (`docs/loops/e5-loop.md`; the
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
- **Records:** each swarm's reports go in `docs/loops/` (as
  `e5-step4-reports.md` did), and each wave's results go here: the types
  moved, the lifted functions rewritten or deleted, and the main thread's
  share before and after (`--log_render_phases`).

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
