export const meta = {
  name: 'hot-path-a2-swarm',
  description: 'Host-order plan wave A2: host-order vector and matrix overloads (one agent), a build, then one swarm over the physics and frame units (edits only; the lead checks after)',
  phases: [
    { title: 'Library', detail: 'host-order overloads of vector_library and matrix_math' },
    { title: 'Build', detail: 'build and fix compile errors, alone' },
    { title: 'Convert', detail: 'one agent per unit; units sharing files never run side by side' },
  ],
}

const UNITS = args.units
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
The repo root is where CLAUDE.md is; branch host-memory (stay on it). Other agents may edit this working tree at the same time, so these rules are strict:
- Never build (no cmake, no ninja) unless your task says so, never run the game, never run git commands that change anything (read-only git such as git show, git log, git diff is fine), never run tools/lift.py, tools/lift_originals.py, tools/type_map.py or the full tools/schema_gen.py. Allowed: python3 -I itc_recomp/tools/schema_gen.py --area <area>, python3 -I itc_recomp/tools/schema_check.py <area>, and read-only commands. Don't run tools/e5_movable.py (it rewrites a tracked file); read itc_recomp/coverage/e5_movable.tsv instead.
- Never hand-edit itc_recomp/src/schema/ or itc_recomp/src/lifted/ (generated), itc_recomp/tools/ (describe a needed tool change in for_lead instead), docs/ (the lead writes docs and rows), or itc_recomp/src/interpolation/. Interpolation's types stay as they are (wave D): every matrix multiply or copy interpolation notes (a call to interpolation::BlendState_OnMultiply or OnCopy after it, or Matrix::Multiply's and Matrix::Copy's address entries, whose adapters are interpolation's wrappers) keeps its operands at their addresses, in the 360 layout. Don't replace such a call with a host overload.
- Your files (below) are yours for this run. Another file may be edited by another agent at the same time: edit one only when your work needs it, keep the edit small, and if the Edit tool says the file changed since you read it, read it again and redo the edit.
- No behavior change at all: the same game, tick for tick, bit for bit (the lead compares an attract race's state digest with a baseline from the build before). Same float arithmetic step for step (the library's rounding rules: fmuls, fadds, fsubs as double results rounded to single; fmadds and fmsubs as std::fma on doubles rounded to single; the dot product's flush-to-zero), same order of loads and stores where an output can alias an input, same side effects.
- American English in code and comments. No absolute local paths anywhere (the repo is public).`

const READ = `Read first: docs/hot-path-host-order.md (whole: wave A2 in "Step 1: the list" sections 2 and 3, "Wave A1", and "Leftovers"), docs/more-native.md, and the headers itc_recomp/src/vehicle_accessors/vectors.h, itc_recomp/src/matrix_math/matrix_math.h, itc_recomp/src/car_physics/host_body.h, itc_recomp/src/car_physics/float_ops.h, itc_recomp/src/guest.h and itc_recomp/src/memory/handles.h. For the schema's storage kinds (host, dual, blob, guest; bytes fields kept in guest order): docs/loops/e5-loop.md "Step 4: shared objects", and tools/schema_gen.py's header comments.`

const LEFT = {
  type: 'array',
  description: 'what you left on a hot path that still swaps or translates, or a host copy kept beside 360 bytes; one entry each',
  items: {
    type: 'object',
    properties: {
      what: { type: 'string' }, where: { type: 'string' },
      kept_by: { type: 'string', description: 'what keeps it: a lifted function, another wave\'s type, interpolation, or nothing but scope' },
      cleared_by: { type: 'string', description: 'which later wave or unit removes the blocker, or "last pass"' },
    },
    required: ['what', 'where', 'kept_by', 'cleared_by'],
  },
}

const REPORT = {
  type: 'object',
  properties: {
    unit: { type: 'string' },
    changed: {
      type: 'array',
      items: {
        type: 'object',
        properties: { type: { type: 'string' }, what: { type: 'string' }, files: { type: 'array', items: { type: 'string' } } },
        required: ['type', 'what', 'files'],
      },
    },
    skipped: { type: 'array', items: { type: 'object', properties: { type: { type: 'string' }, why: { type: 'string' } }, required: ['type', 'why'] } },
    leftovers: LEFT,
    leftovers_cleared: { type: 'string', description: 'entries of the plan\'s Leftovers list you cleared, or "none"' },
    behavior_risk: { type: 'string' },
    row_changes: { type: 'string', description: 'docs/functions rows to add or change (| Address | Name | Status | Notes |; for a changed row, what changes), or "none"' },
    for_lead: { type: 'string' },
  },
  required: ['unit', 'changed', 'skipped', 'leftovers', 'leftovers_cleared', 'behavior_risk', 'row_changes', 'for_lead'],
}

phase('Library')
const lib = await agent(
`You're the first step of wave A2 of this game port's host-order plan (docs/hot-path-host-order.md): the host-order overloads of the vector library and the matrix math, which the physics units after you will call.
Your files: itc_recomp/src/vehicle_accessors/vectors.h, vectors.cpp, itc_recomp/src/matrix_math/matrix_math.h, matrix_math.cpp, and (for the leftover below) itc_recomp/src/track_collision/track_wall_query.cpp.
${RULES}
${READ}

Your work:
1. Add host-order versions of the vector library's and the matrix math's functions the physics, camera and race update code calls (grep itc_recomp/src/car_physics, cameras, race_update, track_collision, vehicle for vector_library:: and matrix_math:: calls; start with the ones those per-frame paths call most). Operands are host-order floats in host memory: a small struct such as Vec4 { float x, y, z, w; } and Mat4 (16 floats, rows of 4) declared in vectors.h, or float pointers; pick one form for both libraries and say which in the header's comment. Keep the arithmetic exactly as the address versions do it, step for step, aliasing included (an output may be an input). Prefer one core per function shared by the address version and the host one (for example templated on how a word is read and written), so the two can't drift; the address versions must still give exactly what they give now.
2. Keep every address entry point: lifted code (33 lifted callers) and interpolation's noted operands use them.
3. The leftover from wave A1: track_wall_query.cpp has copies of NormalizeVector's steps (track_ground.cpp) and vl::Vec3Direction's (vectors.cpp) as Normalize and Direction. If your host versions do exactly those steps, make track_wall_query.cpp call them and delete the copies; if they differ in any step, leave them and say how.
4. Re-read your diff for compile errors and behavior changes.
Report: the overloads added (names and signatures, in for_lead, so the units after you can use them), and the rest as the schema asks. unit = "library".`,
  { label: 'a2:library', phase: 'Library', schema: REPORT })

phase('Build')
const build = await agent(
`Wave A2 of the host-order plan (docs/hot-path-host-order.md): the library step just added host-order overloads to itc_recomp/src/vehicle_accessors/vectors.h/.cpp and itc_recomp/src/matrix_math/matrix_math.h/.cpp (and may have edited itc_recomp/src/track_collision/track_wall_query.cpp). No other agent is running now. Your task: build and fix compile errors.
From the repo root: cmake --build itc_recomp/out/build/linux-amd64-release -j$(nproc) 2>&1 | grep -E "error|FAILED" (run it in the foreground with a long timeout; a build with ThinLTO takes several minutes). Fix each error in those files only, keeping the arithmetic exactly as written (no behavior change; never change an address version's behavior). Repeat until it builds. Don't run the game, don't commit. If an error needs a change outside those files, make the smallest one and say so.
Report as plain text: whether it built, what you fixed, anything left.`,
  { label: 'a2:build', phase: 'Build' })

phase('Convert')
const results = await schedule(UNITS, unit => agent(
`You're one of several agents doing wave A2 of this game port's host-order plan (docs/hot-path-host-order.md) as one swarm, each for one unit. Your unit: \`${unit.name}\`.
- What: ${unit.what}
- Your files (held for you while you run): ${unit.files.join(', ')}.
${RULES}
${READ}
The library step before you added host-order overloads of the vector library and the matrix math. Its notes (what was added, signatures): ${lib ? lib.for_lead : '(the library step reported nothing: read vectors.h and matrix_math.h for the host overloads)'}
The build after it: ${build || '(no report)'}

The goal: per-frame code reaches its data without byte swaps or address translation on each access.
- Stack frames (guest-shaped locals reached as sp + offset or through PlainRange): make them host locals (host-order floats, Vec4 and Mat4) where every reader and writer is a hand port you can change, and call the host overloads on them. A frame slot read by a lifted fallback, a direct entry reached from lifted code, or interpolation keeps its 360 shape on that path only (copy in and out at that boundary, as wave A1's wall query did), or stays.
- Image constants the per-frame code loads by address (float_ops.h's kOne, kZero, kZeroVector and the like): a constexpr host value where the word is read-only image data (.rdata; check that nothing writes it: some may be .data) and the value is the same bits.
- Object fields: only where your unit says so.
Find every reader and writer before changing a layout (grep itc_recomp/src outside schema/ and lifted/; grep src/lifted for the addresses and functions). If a lifted function touches data you'd change, leave that data and record it as a leftover.

Your work:
1. Find the per-frame paths in your files and the frames, constants and fields they reach.
2. Convert what the rules allow; skip the rest with the reason.
3. Every mention of a changed thing must still compile: grep for them. If you changed a schema file, run schema_gen.py --area <area> and schema_check.py <area>.
4. Re-read your diff (git diff on your files) for behavior changes and compile errors you can see by reading.
Then report, with every leftover as an entry.`,
  { label: `a2:${unit.name}`, phase: 'Convert', schema: REPORT }))

const reports = results.filter(Boolean)
log(`library ${lib ? 'reported' : 'missing'}; ${reports.length} of ${UNITS.length} units reported`)
return { library: lib, build, units: reports.length, missing: UNITS.filter((u, k) => !results[k]).map(u => u.name), reports }
