export const meta = {
  name: 'hot-path-a1-swarm',
  description: 'Host-order plan wave A1 as one swarm: one agent per unit moves its hot type to host order or typed access (edits only; the lead builds and checks after)',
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
- Never build (no cmake, no ninja), never run the game, never run git commands that change anything (read-only git such as git show, git log, git diff is fine), never run tools/lift.py, tools/lift_originals.py, tools/type_map.py or the full tools/schema_gen.py. Allowed: python3 -I itc_recomp/tools/schema_gen.py --area <area>, python3 -I itc_recomp/tools/schema_check.py <area>, python3 -I itc_recomp/tools/e5_movable.py <area>, and read-only commands.
- Never hand-edit itc_recomp/src/schema/ or itc_recomp/src/lifted/ (generated), itc_recomp/tools/ (if your unit needs a tool change, don't make it: describe it in for_lead and skip what depends on it), docs/ (the lead writes the docs and rows), or itc_recomp/src/interpolation/. Leave alone anything interpolation reads by address (the noted matrix operands, CameraPass, the car draw's matrix blocks, CarDrawBlock, AppCamera): those move in wave D.
- Your unit's files (below) are yours for this run. Another file may be edited by another agent at the same time: edit one only when your unit needs it, keep the edit small, and if the Edit tool says the file changed since you read it, read it again and redo the edit.
- No behavior change at all: the same game, tick for tick (the lead compares an attract race's state digest with a baseline from the build before). Same values, same order of side effects. Only how data is stored and reached may change.
- American English in code and comments. No absolute local paths anywhere (the repo is public).`

const HOW = `Read first: docs/hot-path-host-order.md (whole; "Step 1: the list", sections 2 and 3, describe your unit: its row in the table is quoted below), docs/more-native.md (the translation paths: memory::ObjectWords, a type's direct(), guest::PlainRange, owner_fields::Fields, and why out-of-line translation costs), and the headers itc_recomp/src/memory/handles.h, object_words.h, owner_fields.h, host_copy.h and itc_recomp/src/guest.h. Background on the schema and storage kinds (host, dual, blob, guest; bytes fields kept in guest order): docs/loops/e5-loop.md "Step 4: shared objects" and "Step 5 as one swarm", and tools/schema_gen.py's header comments.
The goal for each type: per-frame code reaches it without byte swaps or address translation on each access.
- A blob or guest-order bytes read every frame: make the data host order. Prefer a plain C++ struct in host order, built or swapped once where the data is loaded or set up (in a hand port; if the load is lifted, find the hand-ported point after it, such as an OnLoaded), and have the per-frame readers read that. Other readers of the same bytes (lifted code, other areas) must keep seeing what they saw: if any reader of those bytes you can't change remains, keep the guest copy as it is and make the host copy beside it, or skip with the reason.
- A translation-only item: resolve the owner once (direct(), ObjectWords, typed owners passed down) and read through that, instead of translating per word.
- A stack frame (guest-shaped locals): make them host locals where every user is a hand port; a lifted fallback still using the frame keeps it on that path only.
Use e5_movable.py and grep (hand ports in itc_recomp/src outside schema/ and lifted/; lifted code in src/lifted/) to find every reader and writer before changing a layout. If a lifted function touches the bytes, the type isn't A1: skip it and name the function (it goes to wave B).`

const REPORT = {
  type: 'object',
  properties: {
    unit: { type: 'string' },
    changed: {
      type: 'array',
      items: {
        type: 'object',
        properties: {
          type: { type: 'string' },
          what: { type: 'string', description: 'what changed: storage, where it is swapped or built, which readers now read host order or resolve once' },
          files: { type: 'array', items: { type: 'string' } },
        },
        required: ['type', 'what', 'files'],
      },
    },
    skipped: {
      type: 'array',
      items: { type: 'object', properties: { type: { type: 'string' }, why: { type: 'string' } }, required: ['type', 'why'] },
    },
    behavior_risk: { type: 'string', description: 'anything that could change the game (order, values, readers you could not change), or "none known"' },
    row_changes: { type: 'string', description: 'docs/functions rows you propose adding or changing, in the table format (| Address | Name | Status | Notes |), for functions you read or changed, or "none"' },
    for_lead: { type: 'string', description: 'tool changes needed, edits in files outside your unit, what to look at in the build or the race (brief)' },
  },
  required: ['unit', 'changed', 'skipped', 'behavior_risk', 'row_changes', 'for_lead'],
}

phase('Convert')
const results = await schedule(UNITS, unit => agent(
`You're one of several agents doing wave A1 of this game port's host-order plan (docs/hot-path-host-order.md) as one swarm, each agent for one unit. Your unit: \`${unit.name}\`.
- Types: ${unit.types}
- The survey's notes: ${unit.notes}
- Your files (held for you while you run): ${unit.files.join(', ')}.
${RULES}
${HOW}

Your work:
1. Find every reader and writer of your types' data (hand ports and lifted), where it's allocated or loaded, and which readers run per frame in a race.
2. Decide what can change under the rules; skip the rest with the reason.
3. Make the change. Every hand-port mention of a changed type must still compile: grep for them. If you changed a schema file, run schema_gen.py --area <area> and schema_check.py <area>.
4. Re-read your diff (git diff on your files) for behavior changes and compile errors you can see by reading.
Then report.`,
  { label: `a1:${unit.name}`, phase: 'Convert', schema: REPORT }))

const reports = results.filter(Boolean)
log(`${reports.length} of ${UNITS.length} units reported; ${reports.reduce((n, r) => n + r.changed.length, 0)} types changed`)
return { units: reports.length, missing: UNITS.filter((u, k) => !results[k]).map(u => u.name), reports }
