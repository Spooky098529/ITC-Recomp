export const meta = {
  name: 'hot-path-d',
  description: 'Host-order plan wave D: interpolation notes by identity with host-order data (one agent), then its noted types moved in two parts (cameras and vehicle matrices; the car draw); edits only, the lead builds and checks',
  phases: [
    { title: 'Interpolation', detail: 'notes keyed by identity, matrices passed or read host order' },
    { title: 'Types', detail: 'cameras and vehicle matrices; car draw blocks and frames' },
  ],
}

const RULES = `
The repo root is where CLAUDE.md is; branch host-memory (stay on it). Other agents may edit this working tree at the same time, so these rules are strict:
- Never build (no cmake, no ninja), never run the game, never run git commands that change anything (read-only git is fine), never run tools/lift.py, lift_originals.py, entry_list.py, type_map.py, e5_movable.py or the full schema_gen.py. Allowed: python3 -I itc_recomp/tools/schema_gen.py --area <area> and schema_check.py <area>, and read-only commands.
- Never hand-edit itc_recomp/src/schema/ or src/lifted/ (generated), itc_recomp/generated/ (read only), itc_recomp/tools/ (describe a tool change in for_lead), or docs/.
- No behavior change at all: the same game tick for tick (the lead compares an attract race's state digest with a baseline) AND the same frames: interpolation must blend exactly what it blends now (the lead compares rendered tick frames and kept frames at several amounts with a baseline, pixel by pixel). Same values, same float rounding, same order of loads and stores where they can alias, same calls in the same order. Interpolation's pairing (which product pairs with which across ticks, the camera numbers, the cut checks, the sources' names and callers) must come out identical.
- The user's rule (docs/hot-path-host-order.md, "Native code takes pointers"): between native functions pass real C++ pointers or host values, not 32-bit 360 addresses; addresses stay only for calls to or from lifted code and fields stored in the 360 layout.
- American English in code and comments. No absolute local paths anywhere.
- Your context is limited: work in steps, read files in parts (interpolation/blend_state.cpp is ~5,200 lines: read the parts you need, by grep). If you can't finish, finish a coherent part that compiles by reading (check every caller of a changed signature by grep) and list the rest.`

const READ = `Read first: docs/hot-path-host-order.md (sections "3. Proposed waves" for wave D, "Native code takes pointers", the wave A2 to C results, and in "Leftovers" every entry whose "Cleared by" names wave D), docs/frame-interpolation.md (how interpolation works: the frame's structure, notes, pairing, what's blended), docs/tick-replay.md (the kept frame and BlendState_EvaluateKeptSources' patches), itc_recomp/src/interpolation/blend_state.h, matrix_math/matrix_math.h (the noted Multiply, Copy, Rotate*, MultiplyTranslation and their host overloads from wave A2), vehicle_accessors/vectors.h, guest.h, memory/handles.h, car_physics/vehicle_host.h.`

const LEFT = { type: 'array', items: { type: 'object', properties: { what: { type: 'string' }, where: { type: 'string' }, kept_by: { type: 'string' }, cleared_by: { type: 'string' } }, required: ['what', 'where', 'kept_by', 'cleared_by'] } }
const REPORT = {
  type: 'object',
  properties: {
    unit: { type: 'string' },
    changed: { type: 'array', items: { type: 'object', properties: { what: { type: 'string' }, files: { type: 'array', items: { type: 'string' } } }, required: ['what', 'files'] } },
    interface: { type: 'string', description: 'the new interpolation interface (functions, parameters, how identity and data are passed), for the type agents and the lead' },
    retire: { type: 'array', items: { type: 'string' } },
    retire_originals: { type: 'array', items: { type: 'string' } },
    leftovers: LEFT,
    leftovers_cleared: { type: 'string' },
    behavior_risk: { type: 'string' },
    row_changes: { type: 'string' },
    for_lead: { type: 'string' },
  },
  required: ['unit', 'changed', 'interface', 'retire', 'retire_originals', 'leftovers', 'leftovers_cleared', 'behavior_risk', 'row_changes', 'for_lead'],
}

phase('Interpolation')
const core = await agent(`You're doing the first part of wave D of this game port's host-order plan: interpolation's interface. Interpolation is native C++ (itc_recomp/src/interpolation/), but it identifies what it blends by 360 address: the multiply hook (BlendState_OnMultiply, the wrapper of sub_8209BD50) and the copy hook (BlendState_OnCopy) note each product keyed by its operands' addresses, and read the matrices through those addresses in 360 byte order (LoadMatrix/StoreMatrix: guest::PlainRange or GuestOrderMatrix for handles, then a swap). So a noted operand can't be a host-order struct field or a host local today.

The design (decided; implement it): separate a note's IDENTITY from its DATA.
- Identity: the 32-bit number interpolation keys and pairs by stays exactly the number it is today (the operand's 360 address: a heap or image address, a handle, or a guest stack frame address). It's only a key: nothing has to be stored there any more.
- Data: the matrices come in host order from the caller. Add hook overloads that take, besides the identities and caller, the operands' and product's matrices as host-order values (Matrix4 / float[16] or matrix_math::Mat4), and make the noted matrix_math host overloads (Multiply, Copy, MultiplyTranslation, Rotate* where interpolation notes them) call them, so a caller that holds a matrix in a host struct or a host local passes its data plus the identity number it had. Inside interpolation, wherever a noted matrix is read back later by address (LoadMatrix on a noted operand, the kept sources, the live poses, the camera reads, motion blur's copy, billboard cameras), use the data stored in the note at note time instead, or a host-order read through a typed path, so nothing depends on the bytes at the identity address being 360-order. Where interpolation WRITES a matrix back to memory for the game or the renderer (blended constants into the command list, which stays big-endian; any StoreMatrix into game data), keep the destination's byte order as it is.
- LoadMatrix/StoreMatrix: add a host-order path for a range that is a host-order f32 matrix of a host object (a typed host struct's 16 lone f32 fields: the layout says so), keeping today's paths for 360-order ranges, so readers work whichever way an operand is stored during the transition.
- The address-only hooks stay for callers not yet converted, built on the new ones (they read the 360-order data at the address, as now).
Then convert the noted calls inside matrix_math/ itself to the new interface where they hold host data. Don't move other areas' types: two agents do that after you (cameras/camera_modes/race_update/car_physics, and car_draw/car_scene_draw), using your interface: describe it precisely in your report's "interface" field (function names, parameters, how identity and data are passed, and an example call for a host local and for a host struct field).
Your files: itc_recomp/src/interpolation/*, itc_recomp/src/matrix_math/*, frame_pacing/renderer_hooks.cpp if it holds interpolation's wrappers.
${RULES}
${READ}`, { label: 'd:interpolation', phase: 'Interpolation', schema: REPORT })

phase('Types')
const handoff = core ? JSON.stringify({ interface: core.interface, changed: core.changed, leftovers: core.leftovers, for_lead: core.for_lead }) : 'The interpolation agent did not report: read git diff on itc_recomp/src/interpolation/ and matrix_math/ to learn the new interface.'
const UNITS = [
  { name: 'cameras-vehicle', files: 'itc_recomp/src/cameras/*, camera_modes/*, race_update/*, car_physics/* (only the noted matrix calls and the frames around them), vehicle/vehicle.cpp, app_states/* (AppCamera), and their hooks files',
    what: `CameraPass (0.25% of the main thread) and AppCamera (0.08%) as host-order structs; the cameras' noted operands left in the 360 shape in wave A2: Camera::Update's angle slot (+80), identity (+112) and turn (-80); CameraPass::Update's view (+128) and turn (-80); the camera and pass fields; MultiplyTranslation's matrix (+112); Car::TickUpdate's wheel matrices (+464, +528, +624), steering angle (+80), turn scratch (-80) and axle position (+128) (race_update.cpp); the vehicle's noted matrices in SyncFromBody (+3312, +3248, +208: MatrixMultiplyTranslation, mm::Multiply, BlendState_OnMultiply, MatrixCopyRows, set_vehicle_matrix; car_physics/vehicle_state.cpp) and TickUpdate's RotateZ on the wheel angle; the viewport and entry fields if the camera block left them (see Leftovers). Frame temporaries become host locals passing their old frame address as identity. Also clear the Leftovers entries naming wave D in these areas, and VehicleAddressOf's uses for the interpolation-noted calls (car_physics/vehicle_host.h).` },
  { name: 'car-draw', files: 'itc_recomp/src/car_draw/*, car_scene_draw/*, and their hooks files',
    what: `The car draw's matrix blocks (0.15%) and CarDrawBlock (0.1%) as host-order data; Fit's frame and the Vector16 header, and the box in ExtendHost (car_scene_draw/geometry.cpp), from the plan's Leftovers ("The box in ExtendHost", "Fit's frame and the Vector16 header", "Vector16::PushBack and InsertN's element copies" if small); the car draw's frames around noted multiplies as host locals with their old frame address as identity. Clear the Leftovers entries naming wave D in these areas.` },
]
const parts = await parallel(UNITS.map(u => () => agent(`You're doing the second part of wave D of this game port's host-order plan: moving interpolation's noted types to host order, now that interpolation takes notes by identity with host-order data. Your unit: \`${u.name}\`. The other unit runs at the same time on other files.
- What: ${u.what}
- Your files: ${u.files}. Edit another file only for a small change your unit needs.
- The interpolation agent's report (the new interface, what it changed, what it left): ${handoff}
Work: find every noted multiply/copy/rotate on your types (grep BlendState_On, matrix_math:: calls, and the hooks), switch them to the identity+data interface, move the data to host order (host structs through the schema where the type is a schema type: change storage and fields in itc_recomp/schema/<area>.toml, run schema_gen.py --area and schema_check.py; frame temporaries as host locals), convert every reader you can, and keep what lifted readers need (record a leftover). Native functions you touch take pointers, not addresses, where their callers are native.
${RULES}
${READ}
Then report.`, { label: `d:${u.name}`, phase: 'Types', schema: REPORT })))

const reports = [core, ...parts].filter(Boolean)
return { units: reports.length, reports }
