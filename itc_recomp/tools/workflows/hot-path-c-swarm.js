export const meta = {
  name: 'hot-path-c-swarm',
  description: 'Host-order plan wave C: six large units side by side, then Vehicle (its core, then its readers in two halves); edits only, the lead retires lifted copies, builds and checks after',
  phases: [
    { title: 'Convert', detail: 'six units; units sharing files never run side by side' },
    { title: 'Vehicle core', detail: 'Vehicle to host order with the physics' },
    { title: 'Vehicle readers', detail: 'the other areas reading Vehicle, in two halves' },
  ],
}

const CONCURRENCY = 6
async function schedule(items, fn) {
  const out = new Array(items.length).fill(null)
  const held = new Set()
  const waiting = items.map((_, k) => k)
  let running = 0
  return await new Promise(resolve => {
    function pump() {
      if (!waiting.length && !running) { resolve(out); return }
      for (let i = 0; i < waiting.length && running < CONCURRENCY; ) {
        const k = waiting[i]
        if (items[k].files.some(f => held.has(f))) { i++; continue }
        waiting.splice(i, 1)
        items[k].files.forEach(f => held.add(f))
        running++
        Promise.resolve().then(() => fn(items[k], k)).catch(() => null).then(r => {
          out[k] = r || null
          items[k].files.forEach(f => held.delete(f))
          running--
          pump()
        })
      }
    }
    pump()
  })
}

const RULES = `
The repo root is where CLAUDE.md is; branch host-memory (stay on it). Several agents edit this working tree at once, one per unit, so these rules are strict:
- Never build (no cmake, no ninja), never run the game, never run git commands that change anything (read-only git such as git show, git log, git diff is fine), never run tools/lift.py, tools/lift_originals.py, tools/entry_list.py, tools/type_map.py, tools/e5_movable.py or the full tools/schema_gen.py. Allowed: python3 -I itc_recomp/tools/schema_gen.py --area <area>, python3 -I itc_recomp/tools/schema_check.py <area>, and read-only commands (read itc_recomp/coverage/e5_movable.tsv instead of running e5_movable.py).
- Never hand-edit itc_recomp/src/schema/ or itc_recomp/src/lifted/ (generated: the lead retires lifted functions), itc_recomp/generated/ (the reference, read only), itc_recomp/tools/ (describe a needed tool change in for_lead), docs/ (the lead writes docs and rows), or itc_recomp/src/interpolation/. Interpolation's types stay as they are (wave D): every matrix multiply or copy interpolation notes keeps its operands at their addresses in the 360 layout.
- Your unit's files (below) are yours for this run. Another file may be edited by another agent at the same time: edit one only when your unit needs it, keep the edit small, and if the Edit tool says the file changed since you read it, read it again and redo the edit.
- No behavior change at all: the same game, tick for tick, bit for bit (the lead compares an attract race's state digest with a baseline). Port each function step for step from its lifted body (src/lifted/batch_*.cpp or originals.cpp; generated/ is the original): the same values, the same order of loads and stores where they can alias, the same calls in the same order, the same float rounding (fmuls, fadds, fsubs as double results rounded to single; fmadds/fmsubs as std::fma on doubles rounded to single; vector code as the lifted body does it). A path never seen in play still gets ported faithfully. A lifted fallback a log shows never runs may be deleted instead (say so in your report).
- American English in code and comments. No absolute local paths anywhere (the repo is public).
- Your context is limited: work in steps, read files in parts, and keep the scope to your unit. If the unit is bigger than you can finish, finish a coherent part that compiles by reading, and list the rest as leftovers.`

const READ = `Read first: docs/hot-path-host-order.md ("Step 1: the list" sections 2 and 3 for your unit's row, the "Wave A1", "Wave A2" and "Wave B" sections, and "Leftovers"), docs/more-native.md, itc_recomp/src/hooks/native_entry.h (ITC_NATIVE_ENTRY: a hand port's entry at an address; see hooks/collision.cpp for examples), itc_recomp/src/lifted/lifted.h (lifted::Call, TryDirect, Regs), itc_recomp/src/vehicle_accessors/vectors.h and matrix_math/matrix_math.h (wave A2's host-order Vector/Mat4 overloads), guest.h and memory/handles.h. For the schema's storage kinds: docs/loops/e5-loop.md "Step 4: shared objects" and "Step 5 as one swarm", and tools/schema_gen.py's header comments. Wave B's examples of a type moved with its lifted blockers: graphics/render_queue.cpp (ListAccess), framework/run_loop.cpp, track_collision/track_mesh.cpp, track_route/file_words.h.

How a lifted function is retired:
1. You write its typed C++ port in your area's files (host-order data where your type moves; plain parameters, not registers), and an entry at its address: ITC_NATIVE_ENTRY(<address>, true) { ... } in the area's hooks file, a thin adapter from ctx's registers to the port (as the existing entries do). Read the lifted body to find what it reads from its registers and returns.
2. Hand ports that reached it (lifted::f<address>(...) directly, lifted::Call(0x<address>, ...), lifted::TryDirect, or lifted::Enter / lifted::original::c<address> / e<address> for an original) call your port directly instead.
3. You list the address under retire (batch functions, f<address> in src/lifted/batch_*.cpp) or retire_originals (lifted::original::c<address> in originals.cpp that a hand port used as a fallback: make the hand port cover that case itself, then list it).
After the swarm the lead removes them from the batches' registration tables, re-emits the lifted code (lifted callers then call your entry directly) and the originals, and builds. Don't leave a retired function's callers in hand ports pointing at the lifted copy.`

const LEFT = {
  type: 'array',
  items: {
    type: 'object',
    properties: { what: { type: 'string' }, where: { type: 'string' }, kept_by: { type: 'string' }, cleared_by: { type: 'string' } },
    required: ['what', 'where', 'kept_by', 'cleared_by'],
  },
}
const REPORT = {
  type: 'object',
  properties: {
    unit: { type: 'string' },
    changed: { type: 'array', items: { type: 'object', properties: { type: { type: 'string' }, what: { type: 'string' }, files: { type: 'array', items: { type: 'string' } } }, required: ['type', 'what', 'files'] } },
    retire: { type: 'array', items: { type: 'string' }, description: 'addresses (8 hex digits) of batch functions you ported with an entry, whose lifted copies the lead removes' },
    retire_originals: { type: 'array', items: { type: 'string' }, description: 'addresses of lifted::original functions no hand port calls any more' },
    entries: { type: 'string', description: 'each new ITC_NATIVE_ENTRY: address, file, and the port it calls' },
    skipped: { type: 'array', items: { type: 'object', properties: { type: { type: 'string' }, why: { type: 'string' } }, required: ['type', 'why'] } },
    leftovers: LEFT,
    leftovers_cleared: { type: 'string', description: 'entries of the plan\'s Leftovers list you cleared, or "none"' },
    behavior_risk: { type: 'string' },
    row_changes: { type: 'string', description: 'docs/functions rows to add or change (| Address | Name | Status | Notes |; ported functions become Native; for a changed row, what changes), or "none"' },
    for_lead: { type: 'string' },
  },
  required: ['unit', 'changed', 'retire', 'retire_originals', 'entries', 'skipped', 'leftovers', 'leftovers_cleared', 'behavior_risk', 'row_changes', 'for_lead'],
}

function prompt(unit, extra) {
  return `You're one of several agents doing wave C of this game port's host-order plan (docs/hot-path-host-order.md), each for one unit. Wave C: the big or blocked types; you port their lifted blockers to typed C++, then move the type. Your unit: \`${unit.name}\`.
- Types and notes: ${unit.what}
- Lifted blockers to port and retire (find any others yourself): ${unit.lifted}
- Leftovers from earlier waves your unit should clear: ${unit.leftovers || 'none'}
- Your files (held for you while you run): ${unit.files.join(', ')}.
${extra || ''}
${RULES}
${READ}

The goal for the type: per-frame code reaches it without byte swaps or address translation on each access: host-order data (a host struct, or a blob swapped once where it's loaded, in a hand port such as an OnLoaded), read through typed C++.

Your work:
1. Find every reader and writer of your types (hand ports and lifted; grep itc_recomp/src outside schema/ and lifted/, and src/lifted for the addresses and functions), the lifted blockers' bodies and callers, and the per-frame paths.
2. Port the lifted blockers (with entries), rewire the hand-port callers, then move the type to host order with every reader you can change. A reader you can't change (another wave's lifted function, interpolation): keep what it needs and record a leftover.
3. Every mention of a changed thing must still compile: grep for them. If you changed a schema file, run schema_gen.py --area <area> and schema_check.py <area>.
4. Re-read your diff (git diff on your files) for behavior changes and compile errors you can see by reading.
Then report, with the addresses to retire and every leftover.`
}

const H = 'itc_recomp/src/hooks/'
const S = 'itc_recomp/src/'
const C = 'itc_recomp/schema/'
const UNITS = [
  { name: 'part-models',
    what: 'Model/PartModel with their TextureProvider and XPR (the plan\'s 2.3% row): the model\'s and provider\'s fields kept as guest-order bytes in host owners; resolve each owner once and read host-order structs. TextureHeaders are read by address by the renderer: keep what the renderer reads (src/native, src/render) in place and say so.',
    lifted: '1+1 lifted users (not seen) and 25 lifted originals the hand ports fall back to (find them: lifted::original::c... calls in models/, car_models/, material_passes/, scene_models/, stand_models/ and their hooks). Guest calls get the model\'s and provider\'s addresses.',
    leftovers: 'none named',
    files: [S + 'models', S + 'car_models', S + 'material_passes', H + 'models.cpp', H + 'car_models.cpp', H + 'material_passes.cpp', C + 'models.toml', C + 'car-models.toml', C + 'material-passes.toml'] },
  { name: 'scenery-pools',
    what: 'The model header blocks and the scenery and light files in ObjectPoolsBlock (they share a blob with objects), the AnimationSet entry, the billboard light file (BillboardLight, LightGroup), and the scenery list items\' key and list headers. Swap each file\'s extent once where it is loaded and read it host order.',
    lifted: 'Lights::FindNearest\'s original 820F4128 (hooks/lights.cpp), the Scenery::DrawArea and Draw originals 820F2EF8 and 820F5238, and any lifted reader of the blob you find.',
    leftovers: 'From the plan\'s Leftovers: "The light file in 360 byte order" (swap at CourseSetParse and AreaLightsParse, convert FindNearest, its original and the billboards together); "The texture animations\' host copy" (FindAnimationByTexture\'s cache: make the blob host order, convert Animation::Advance, CurrentFrame and the AnimationFrameEntry readers in scenery_lists/model_draws.cpp and course_scenery/billboard_record.cpp, then drop the cache); "The scenery list items\' key (+8) and the list headers" (Acquire and Find copying keys into the pool objects\' key buffers).',
    files: [S + 'course_scenery', S + 'scenery_lists', H + 'lights.cpp', H + 'course_scenery.cpp', H + 'scenery_lists.cpp', C + 'course-scenery.toml', C + 'scenery-lists.toml'] },
  { name: 'camera-block',
    what: 'The RaceMode camera block (the director, cameras, viewports: bytes in the host RaceMode). Viewport is read by 9 areas: give them typed accessors.',
    lifted: '9 lifted users, 5 seen: 82166B40, 822282E8, 8215E2E0, 82151D20, 82107518 (find the other 4), and the camera path fallbacks 82152E08, 821562F8, 821593D8, 820AC248, 820AC060, 820AC1D0.',
    leftovers: 'From the plan\'s Leftovers: "The camera path files\' host copy" and "The camera path evaluation frames" (rewrite those fallbacks, then make the blob host order in place and drop camera_modes::PathWords\' copy); "Viewport and entry fields" (cameras\' ViewportUpdateEntries, SetZoom, SetRoll, Set, LookAt, FromViewport); the route file\'s raw readers among c82152E08/c821562F8 (wave B\'s route leftover: read through track_route/file_words.h). Don\'t touch interpolation\'s noted operands (Camera::Update\'s +80/+112/-80, CameraPass::Update\'s +128/-80: wave D).',
    files: [S + 'camera_modes', S + 'cameras', H + 'camera_modes.cpp', H + 'cameras.cpp', C + 'camera-modes.toml', C + 'cameras.toml'] },
  { name: 'overlay-effects',
    what: 'The race overlays\' effects on the guest heap: Smoke, Particles B and C (no lifted readers; host_alloc in 82123450), and Trail, Sparks, LightSprite, ModelSprite, Marker (with lifted readers). Their records write guest sprite lists: keep the sprite lists as they are.',
    lifted: '5 seen: 82129A08, 8212DFB8, 8211EC18, 8211E8C0, 82121CC0, and about 7 not seen (find them).',
    leftovers: 'none named',
    files: [S + 'race_overlays', H + 'race_overlays.cpp', H + 'race_overlay_updates.cpp', C + 'race-overlays.toml'] },
  { name: 'xaudio',
    what: 'XAudio\'s objects (the game\'s copy of XAudio, guest memory from a bump allocator, shared with the audio thread), and the CarSound members XAudio reads by address. Guest frames and calls between them.',
    lifted: '16 lifted functions (0 seen; find them: lifted users of XAudio\'s objects and the xaudio::GuestCall/XAudioFramed targets).',
    leftovers: 'From wave B\'s leftovers: "CarSound parts\' and voice holders\' per-access view lookups" (car_sound_parts.cpp, car_sound_voices.cpp: one translation per part update once XAudio\'s entries are native and direct); "The DSP matrix" (X3DAudioDspSettings +0, 24 bytes, guest order: host order with Update3D, Curves, Pan, Matrix, Cone); "The output and reverb maps and the send lists" (CarSound +224..+356, xaudio/objects.cpp CarSoundLevelsAt).',
    files: [S + 'xaudio', S + 'car_sounds', H + 'xaudio.cpp', H + 'xaudio_engine.cpp', H + 'xaudio_objects.cpp', H + 'car_sounds.cpp', C + 'xaudio.toml', C + 'xaudio-engine.toml', C + 'xaudio-objects.toml', C + 'car-sounds.toml'] },
  { name: 'ai-table',
    what: 'The AI driver table (AiDriver[7] at [0x826C6074], 43,120 bytes, with its embedded AiPath/AiPathEntry/AiCorner/AiOther/AiSkill), on the guest heap in 360 byte order: move it to host storage (NewArray in Create, freed in Destroy) with typed embedded members, its frames as host locals. It reads Vehicle (leave Vehicle\'s accesses as they are: another unit moves Vehicle after you) and the route (read the route through track_route/file_words.h).',
    lifted: 'The fallback originals that reach the table: c8213ADF8 AllSettled, c8213B1E0 Create, c8213B2B8 Destroy, c82139628 UpdateAll with the flag off, c8215F678 DriveCar, c821399A8 UpdateIdle, c8213F2E0 DropPassed, c8213F530 AiPath::Update, c8213B310 AiDriver::Update, and unit_12\'s AdvanceCorners fallback. Their conditions probably never fail with the native heap: port them or drop the never-failing fallbacks (say which).',
    leftovers: 'From wave B\'s leftovers: "The AI driver table" (this unit); "UpdateTrack and UpdateStarting still take r13" (drop the parameter); "The AI\'s LimitByCurve table and a few raw reads" (find their owner).',
    files: [S + 'ai_drivers', H + 'ai_drivers.cpp', H + 'direct/unit_12.cpp', C + 'ai-drivers.toml'] },
]

phase('Convert')
const first = await schedule(UNITS, u => agent(prompt(u), { label: `c:${u.name}`, phase: 'Convert', schema: REPORT }))

phase('Vehicle core')
const core = { name: 'vehicle-core',
  what: 'Vehicle (one object per car, 7 in a race, on the guest heap in 360 byte order; schema in itc_recomp/schema/car-physics.toml and vehicle.toml): make it a host-order object (storage host, allocated where it is made now), and convert the physics and vehicle code to read it as a typed host struct (car_physics/, vehicle/, vehicle_accessors/). The state digest (--state_digest) hashes Vehicle\'s first 68 bytes: by the user\'s call it swaps them back to 360 order only when hashing, so the digest stays comparable (find the digest code with grep state_digest). Addresses into Vehicle are passed to the vector and matrix libraries and to interpolation (wave D): where interpolation notes an operand inside Vehicle, keep that field\'s address valid and say so. Lifted code that reads Vehicle by raw guest loads keeps working through the handle raw-access path (correct but logged): note each such reader you see as a leftover.',
  lifted: 'About 12 lifted users (0 seen) and 4 originals: 820BFD30, 820ADE68, 82101FD0, 82211AB0 (port the ones on per-tick paths; list the rest).',
  leftovers: 'From the plan\'s Leftovers: "The Vehicle\'s fields (ground vectors, accumulators, wheels, axles, car data)"; "Points, colors and normals of track positions ... inside Vehicle +5232/+5328" (track_ground.cpp, track_cell.cpp); "VehicleEngineTorque\'s stores to its caller\'s frame" and "VehicleUnflip\'s frame" if they fall out naturally.',
  files: [S + 'car_physics', S + 'vehicle', S + 'vehicle_accessors', S + 'track_collision', H + 'car_physics.cpp', H + 'vehicle.cpp', H + 'vehicle_native.cpp', H + 'vehicle_accessors.cpp', C + 'car-physics.toml', C + 'vehicle.toml', C + 'vehicle-accessors.toml'] }
const coreReport = await agent(prompt(core, `You run alone (the other units are done). Also list, in for_lead, every other file (outside your files) that still reads Vehicle through views or by address, with what it reads, for two agents that convert those readers after you.`), { label: 'c:vehicle-core', phase: 'Vehicle core', schema: REPORT })

phase('Vehicle readers')
const handoff = coreReport ? JSON.stringify({ changed: coreReport.changed, leftovers: coreReport.leftovers, for_lead: coreReport.for_lead }) : 'The vehicle-core agent did not report: read git diff on car_physics/, vehicle/ and the car-physics schema to see what it did.'
const halves = [
  { name: 'vehicle-readers-a', what: 'The other areas reading Vehicle whose directory names start with a to q (itc_recomp/src/<area>/ and their hooks files), outside the core\'s files.', lifted: 'Lifted users of Vehicle in these areas, if any are on per-tick paths.', leftovers: 'Wave B\'s "Native readers in other areas still read the route blob with byte swaps" for the files you touch anyway (read through track_route/file_words.h).', files: [] },
  { name: 'vehicle-readers-b', what: 'The other areas reading Vehicle whose directory names start with r to z (itc_recomp/src/<area>/ and their hooks files), outside the core\'s files.', lifted: 'Lifted users of Vehicle in these areas, if any are on per-tick paths.', leftovers: 'Wave B\'s "Native readers in other areas still read the route blob with byte swaps" for the files you touch anyway (race_world/*, race_states/*, race_event/event.cpp: read through track_route/file_words.h).', files: [] },
]
const readers = await parallel(halves.map(h => () => agent(prompt(h, `The vehicle-core agent just made Vehicle host order. Its report (what changed, what it left, and the list of readers outside its files): ${handoff}
Convert the readers in your half to the typed host struct the core made, as the core's own code reads it. The other half runs at the same time on other directories; the core's files (car_physics/, vehicle/, vehicle_accessors/, track_collision/) are done: edit them only for a small accessor you need.`), { label: `c:${h.name}`, phase: 'Vehicle readers', schema: REPORT })))

const reports = [...first, coreReport, ...readers].filter(Boolean)
const all = UNITS.length + 1 + halves.length
log(`${reports.length} of ${all} units reported; ${reports.reduce((n, r) => n + r.retire.length, 0)} lifted functions and ${reports.reduce((n, r) => n + r.retire_originals.length, 0)} originals to retire`)
return { units: reports.length, missing: [...UNITS, core, ...halves].filter((u, k) => ![...first, coreReport, ...readers][k]).map(u => u.name), reports }
