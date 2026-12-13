export const meta = {
  name: 'hot-path-last-pass',
  description: 'Host-order plan, last pass: one agent per area verifies and clears the leftovers list (edits only; the lead builds, retires and checks)',
  phases: [{ title: 'Clean up', detail: 'one agent per area; areas sharing files never run side by side' }],
}

const IDS = {"cameras-interp": [0, 1, 4, 5, 31, 32, 76, 77, 79, 96, 108, 109, 119, 120, 121, 122, 124, 125, 128, 129, 130, 131], "car-draw-scene": [2, 3, 6, 7, 15, 16, 34, 52, 53, 80, 81, 82, 85, 86, 87, 88, 89, 90, 91, 97, 98, 99, 100, 126, 127], "framework-app": [8, 9, 10, 61, 62, 63, 64, 65, 66, 67, 68, 70, 71], "track-collision": [11, 12, 18, 23, 26, 37, 39, 40, 41, 42, 44, 45, 47, 48, 103, 107], "audio-input-overlays": [13, 14, 54, 55, 56, 57, 58, 59, 60, 83, 84, 92, 93, 94, 95, 114], "libraries": [17, 24, 35, 36], "rigid-body-collision": [19, 20, 21, 22, 25, 30, 38, 43, 46, 69], "vehicle": [27, 28, 29, 33, 101, 102, 104, 105, 106, 110, 111, 112, 115, 116, 117, 118, 123, 132, 133, 134, 135], "route-ai": [49, 50, 51, 72, 73, 74, 75, 78, 113]}
const S = 'itc_recomp/src/'
const UNITS = [
  { name: 'vehicle', hold: ['car_physics', 'vehicle', 'vehicle_accessors', 'race_update', 'replay_snapshots', 'race_states'] },
  { name: 'rigid-body-collision', hold: ['car_physics', 'collision', 'vehicle_accessors'] },
  { name: 'track-collision', hold: ['track_collision', 'collision', 'hooks/collision_world'] },
  { name: 'route-ai', hold: ['track_route', 'ai_drivers', 'race_world', 'race_event'] },
  { name: 'cameras-interp', hold: ['interpolation', 'cameras', 'camera_modes', 'minimap', 'matrix_math'] },
  { name: 'car-draw-scene', hold: ['car_draw', 'car_scene_draw', 'course_scenery', 'scenery_lists', 'sprites', 'models', 'car_models', 'material_passes'] },
  { name: 'framework-app', hold: ['framework', 'app_states', 'frame_driver', 'graphics', 'std_list', 'frame_pacing', 'game_modes'] },
  { name: 'audio-input-overlays', hold: ['car_sounds', 'xaudio', 'input', 'action_mappers', 'race_overlays', 'sound_cues'] },
  { name: 'libraries', hold: ['vehicle_accessors', 'matrix_math', 'car_physics/float_ops.h', 'car_physics/rigid_body.cpp'] },
]
for (const u of UNITS) u.ids = IDS[u.name] || []

const CONCURRENCY = 6
async function schedule(items, fn) {
  const out = new Array(items.length).fill(null)
  const held = new Set()
  const waiting = items.map((_, k) => k)
  let running = 0
  const clash = (a) => [...held].some(h => a.some(f => f === h || f.startsWith(h + '/') || h.startsWith(f + '/')))
  return await new Promise(resolve => {
    function pump() {
      if (!waiting.length && !running) { resolve(out); return }
      for (let i = 0; i < waiting.length && running < CONCURRENCY; ) {
        const k = waiting[i]
        if (clash(items[k].hold)) { i++; continue }
        waiting.splice(i, 1)
        items[k].hold.forEach(f => held.add(f))
        running++
        Promise.resolve().then(() => fn(items[k], k)).catch(() => null).then(r => {
          out[k] = r || null
          items[k].hold.forEach(f => held.delete(f))
          running--
          pump()
        })
      }
    }
    pump()
  })
}

const RULES = `
The repo root is where CLAUDE.md is; branch host-memory (stay on it). Several agents edit this working tree at once, one per area, so these rules are strict:
- Never build (no cmake, no ninja), never run the game, never run git commands that change anything (read-only git is fine), never run tools/lift.py, lift_originals.py, entry_list.py, type_map.py, e5_movable.py or the full schema_gen.py. Allowed: python3 -I itc_recomp/tools/schema_gen.py --area <area> and schema_check.py <area>, and read-only commands.
- Never hand-edit itc_recomp/src/schema/ or src/lifted/ (generated: the lead retires lifted functions and originals), itc_recomp/generated/ (read only), itc_recomp/tools/ (describe a tool change in for_lead), or docs/.
- Your area's directories (under itc_recomp/src/ and their hooks files) are yours for this run: ${'${HOLD}'}. Edit another file only when an entry needs it, keep the edit small, and if the Edit tool says the file changed since you read it, read it again and redo the edit.
- No behavior change at all: the same game tick for tick and the same frames (the lead compares an attract race's state digest and rendered frames with baselines). Same values, same float rounding, same order of loads and stores where they can alias, same calls in the same order. Interpolation pairs by identity numbers (see "Wave D" in the plan): keep every identity exactly as it is.
- The user's rule ("Native code takes pointers" in the plan): native functions take real C++ pointers or host values, not 32-bit 360 addresses; addresses stay only for calls to or from lifted code and fields stored in the 360 layout.
- A lifted fallback or original a hand port calls only on a path that can't happen with the default settings (a flag's off path, a native-heap allocation failing, an overlap the native copy can't hit) may be dropped: make the hand port cover or drop that path and list the original under retire_originals. A batch function you port with an ITC_NATIVE_ENTRY goes under retire.
- American English in code and comments. No absolute local paths anywhere.
- Your context is limited: take the entries in order of per-tick cost first (hot paths), read files in parts, and keep every edit compiling by reading (names, types, includes, every caller of a changed signature by grep).`

const REPORT = {
  type: 'object',
  properties: {
    unit: { type: 'string' },
    entries: { type: 'array', items: { type: 'object', properties: {
      id: { type: 'number' },
      outcome: { type: 'string', enum: ['cleared', 'already cleared', 'kept: lifted callers (step 10)', 'kept: other reason', 'not done (out of time)'] },
      note: { type: 'string', description: 'what you did, or what keeps it and what would clear it' },
    }, required: ['id', 'outcome', 'note'] } },
    changed_files: { type: 'array', items: { type: 'string' } },
    retire: { type: 'array', items: { type: 'string' } },
    retire_originals: { type: 'array', items: { type: 'string' } },
    behavior_risk: { type: 'string' },
    row_changes: { type: 'string', description: 'docs/functions rows to add or change, or "none"' },
    for_lead: { type: 'string' },
  },
  required: ['unit', 'entries', 'changed_files', 'retire', 'retire_originals', 'behavior_risk', 'row_changes', 'for_lead'],
}

phase('Clean up')
const results = await schedule(UNITS, u => agent(
`You're one of several agents doing the last pass of this game port's host-order plan (docs/hot-path-host-order.md): clearing its Leftovers list, one agent per area. Your area: \`${u.name}\`.

Read first: docs/hot-path-host-order.md (the paragraph "Native code takes pointers", the results of waves A1, A2, B, C and D, and the whole "Leftovers" section: other waves may have cleared an entry since it was written), docs/more-native.md, itc_recomp/src/hooks/native_entry.h, lifted/lifted.h, vehicle_accessors/vectors.h, matrix_math/matrix_math.h, interpolation/blend_state.h (wave D's NotedMatrix interface), car_physics/vehicle_host.h, guest.h, memory/handles.h.

Your entries: ids ${u.ids.join(', ')} in a JSON list of the Leftovers entries the lead writes (path given at run time) (a JSON list; each entry has id, wave, unit and text: the Leftovers entry as written in the plan). Read that file and take only your ids.

For each entry: check whether it still applies (read the code; a later wave may have cleared it). If it applies and can be cleared without lifted code changing, clear it. If what keeps it is lifted code reading or calling by address (only step 10, the lifted code made typed C++, can change that), or a reason outside your area, keep it and say exactly what keeps it.
${RULES.replace('${HOLD}', u.hold.join(', '))}

Then report one outcome per entry id.`,
  { label: `last:${u.name}`, phase: 'Clean up', schema: REPORT }))

const reports = results.filter(Boolean)
return { units: reports.length, missing: UNITS.filter((u, k) => !results[k]).map(u => u.name), reports }
