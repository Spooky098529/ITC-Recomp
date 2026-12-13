export const meta = {
  name: 'hot-path-b-swarm',
  description: 'Host-order plan wave B as one swarm: one agent per unit ports its lifted blockers to typed C++ entries and converts its type (edits only; the lead retires the lifted copies, builds and checks after)',
  phases: [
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
The repo root is where CLAUDE.md is; branch host-memory (stay on it). Several agents edit this working tree at once, one per unit, so these rules are strict:
- Never build (no cmake, no ninja), never run the game, never run git commands that change anything (read-only git such as git show, git log, git diff is fine), never run tools/lift.py, tools/lift_originals.py, tools/entry_list.py, tools/type_map.py, tools/e5_movable.py or the full tools/schema_gen.py. Allowed: python3 -I itc_recomp/tools/schema_gen.py --area <area>, python3 -I itc_recomp/tools/schema_check.py <area>, and read-only commands (read itc_recomp/coverage/e5_movable.tsv instead of running e5_movable.py).
- Never hand-edit itc_recomp/src/schema/ or itc_recomp/src/lifted/ (generated: the lead retires lifted functions), itc_recomp/generated/ (the reference, read only), itc_recomp/tools/ (describe a needed tool change in for_lead), docs/ (the lead writes docs and rows), or itc_recomp/src/interpolation/. Interpolation's types stay as they are (wave D): every matrix multiply or copy interpolation notes keeps its operands at their addresses in the 360 layout.
- Your unit's files (below) are yours for this run. Another file may be edited by another agent at the same time: edit one only when your unit needs it, keep the edit small, and if the Edit tool says the file changed since you read it, read it again and redo the edit.
- No behavior change at all: the same game, tick for tick, bit for bit (the lead compares an attract race's state digest with a baseline). Port each function step for step from its lifted body (src/lifted/batch_*.cpp or originals.cpp; generated/ is the original): the same values, the same order of loads and stores where they can alias, the same calls in the same order, the same float rounding (fmuls, fadds, fsubs as double results rounded to single; fmadds/fmsubs as std::fma on doubles rounded to single; vector code as the lifted body does it). A path never seen in play still gets ported faithfully.
- American English in code and comments. No absolute local paths anywhere (the repo is public).`

const READ = `Read first: docs/hot-path-host-order.md (whole: "Step 1: the list" sections 2 and 3 for your unit's row, "Wave A1", "Wave A2" and "Leftovers"), docs/more-native.md, itc_recomp/src/hooks/native_entry.h (ITC_NATIVE_ENTRY: a hand port's entry at an address; see hooks/collision.cpp for examples), itc_recomp/src/lifted/lifted.h (lifted::Call, TryDirect, Regs), itc_recomp/src/vehicle_accessors/vectors.h and matrix_math/matrix_math.h (wave A2's host-order Vector/Mat4 overloads), guest.h and memory/handles.h. For the schema's storage kinds: docs/loops/e5-loop.md "Step 4: shared objects" and "Step 5 as one swarm", and tools/schema_gen.py's header comments.

How a lifted function is retired (this wave's new step):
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

phase('Convert')
const results = await schedule(UNITS, unit => agent(
`You're one of several agents doing wave B of this game port's host-order plan (docs/hot-path-host-order.md) as one swarm, each for one unit. Wave B: types blocked by a few lifted functions; you port those to typed C++, then move the type. Your unit: \`${unit.name}\`.
- Types and notes: ${unit.what}
- Lifted blockers to port and retire: ${unit.lifted}
- Leftovers from earlier waves your unit should clear: ${unit.leftovers || 'none'}
- Your files (held for you while you run): ${unit.files.join(', ')}.
${RULES}
${READ}

The goal for the type: per-frame code reaches it without byte swaps or address translation on each access: host-order data (a host struct, or a blob swapped once where it's loaded, in a hand port such as an OnLoaded), read through typed C++.

Your work:
1. Find every reader and writer of your types (hand ports and lifted; grep itc_recomp/src outside schema/ and lifted/, and src/lifted for the addresses and functions), the lifted blockers' bodies and callers, and the per-frame paths.
2. Port the lifted blockers (with entries), rewire the hand-port callers, then move the type to host order with every reader you can change. A reader you can't change (another wave's lifted function, interpolation): keep what it needs and record a leftover.
3. Every mention of a changed thing must still compile: grep for them. If you changed a schema file, run schema_gen.py --area <area> and schema_check.py <area>.
4. Re-read your diff (git diff on your files) for behavior changes and compile errors you can see by reading.
Then report, with the addresses to retire and every leftover.`,
  { label: `b:${unit.name}`, phase: 'Convert', schema: REPORT }))

const reports = results.filter(Boolean)
log(`${reports.length} of ${UNITS.length} units reported; ${reports.reduce((n, r) => n + r.retire.length, 0)} lifted functions and ${reports.reduce((n, r) => n + r.retire_originals.length, 0)} originals to retire`)
return { units: reports.length, missing: UNITS.filter((u, k) => !results[k]).map(u => u.name), reports }
