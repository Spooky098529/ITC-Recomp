# Known functions

Names for the generated `sub_XXXXXXXX` functions, worked out so far. The
address is the function's location in the original `default.xex`, so it also
matches Ghidra or IDA. Names are our own guesses; the game shipped without
symbols.

Status:

- **Native**: plain C++ in `itc_recomp/src/` that doesn't use the
  PowerPC context (`ctx`): normal arguments and host structs (it may
  still read and write guest memory through `src/guest.h` while
  recompiled code shares the data). The game reaches it without `ctx`,
  from native or overridden callers, and the recompiled original is no
  longer called (except behind a fallback flag or to check against it).
  No `REX_FUNC` override of it exists, not even an adapter kept only for
  a harness (that's Overridden until the adapter goes).
  The end state for every function.
- **Overridden**: an `extern "C" REX_FUNC(sub_XXXXXXXX)` override in
  `itc_recomp/src/` (or a macro defining one) does the work instead of
  the original: a thin adapter in front of native code, or a body that
  still uses `ctx` (calling guest code, reading registers). It may call
  the original when its flag is off, or to check itself against it.
- **Wrapped**: an override that does something of its own (skipping
  render-only passes, logging, timing) and still calls the original
  (`__imp__sub_XXXXXXXX`) for the work.
- **Dropped**: its work isn't needed on PC (hardware set-up, kernel calls
  the SDK already stubbed), so it no longer runs: an override in
  `itc_recomp/src/` replaces it with nothing (or a fixed return value), or
  its callers, made native, leave the call out (no override then; the row
  says which caller). Logs, a harness or the renderer's frame dumps have
  shown that nothing reads what it did. The original is no longer called,
  except behind a fallback flag while the drop is being checked. A
  function the game never calls in the first place isn't Dropped: its
  status stays blank and its row says it's never called.
- **Merged**: its work is done inside a native caller's plain C++ (a
  few lines only that caller needs), so it has no function or override of
  its own in `itc_recomp/src/`. The row names the caller(s) and the
  harness that covers the work. The original is no longer called, except
  behind the caller's fallback flag.
- **Patched**: the generated code was edited in place (search for
  `PATCH:`).
- **Lifted**: translated from `generated/` by `itc_recomp/tools/lift.py`
  into plain C++ in `itc_recomp/src/lifted/` (the lift sweep,
  `docs/archived_docs/loops/lift-sweep.md`): typed parameters, registers as locals,
  calls direct or through the dispatch table. While the SDK or code not
  native yet still reaches it, its entry for them is an override in
  `src/lifted/` (deleted when nothing reaches it that way).
- **Host**: E5 (`docs/archived_docs/e5-native.md`, steps 3 to 5): our C++ whose objects
  are host structs (host byte order, host pointers, made with `new` or
  kept in containers), read and written as C++ members instead of by
  offset in guest memory. A Native or Lifted function becomes Host when
  its area's objects move to the host.

A function usually moves from recompiled or Wrapped to Overridden to
Native as the `ctx` edge moves up through its callers, or straight to
Dropped when its work isn't needed.
`itc_recomp/tools/check_function_statuses.py` checks this column, in
every file of the tables, against `src/` (an override marked Native, a
status with no override, an override with no row, a row in two files);
run it after changing either, on any branch.

The table is being split by subsystem into `docs/functions/`, one file
per area, each with the same columns, one function a row, and these
status definitions copied at its top (change them in every file).
Rows not yet moved stay in the table below. So far:

- [`system-services.md`](system-services.md):
  sign-in, profile, dialogs, sessions and achievements, Xbox Live,
  the player's music (XMP), network and system link, voice chat,
  notifications, the loader and start-up, console settings (B5 in
  `docs/archived_docs/rexglue-removal.md`).
- [`files-and-saves.md`](files-and-saves.md): the file calls, the
  game's file layer and archives, the C runtime's I/O, the save slots
  (B4).
- [`audio.md`](audio.md): the audio library's render driver client, its
  XMA layer and the voice category volume (B2).
- [`sprites.md`](sprites.md): the camera-facing sprites: the race
  overlays' sprite lists (trails, particles), single sprites and screen
  rectangles, and the light glows' billboards (B7).
- [`race-overlays.md`](race-overlays.md): the race overlays' manager
  and update side: the overlays per car, their views of the vehicles,
  and the trails, smoke, sparks, particles, light sprites and the marker
  above opponents fed from the cars' wheels and bodies (B7; their
  recordings are in `sprites.md`).
- [`command-list.md`](command-list.md): the graphics library's command
  list the recorders write render commands into: its set-up and flip,
  opening and closing chunks, allocating slots, vertices, bytes and
  resolves (B7).
- [`c-runtime.md`](c-runtime.md): the C runtime and math library as seen
  in play: math functions and their floating-point helpers, string,
  memory and character helpers, number parsing and formatting, and the
  pure parts of its start-up, and the compiler's array constructor and
  destructor helpers (B7; the heap and what calls kernel imports aren't
  in it).
- [`ui-movies.md`](ui-movies.md): the UI movie library (the HUD's, the
  menus' and the pause screens' 2D movies): loading and fixing up movie
  files, applying animations' tracks to nodes, and drawing the node tree
  as quads, with the game's movie update and rest pose (B7; the rest of
  the game's `UiMovie::` side is in `ui-movies-game.md`).
- [`ui-movies-game.md`](ui-movies-game.md): the game's side of the UI
  movies (`UiMovie::`): loading and unloading movies and the table of
  them by id, node lookups and setters, the animation queue and the
  looping animations, the movies' texts and the text list's draw (B7).
- [`vehicle-accessors.md`](vehicle-accessors.md): the small accessors on
  the vehicles, their wheels, rigid bodies, collision objects and
  contacts, the scene's object pools, the race data's stages and racer
  records and the players' save data, with the vector library they use
  (B7; the physics itself isn't in it).
- [`matrix-math.md`](matrix-math.md): the matrix, vector and quaternion
  math: the 4x4 matrix copy, multiply, inverse and turns and a vector
  transformed by a matrix (`8209B000`-`820AC000`), and the matrix and
  quaternion half of the physics' vector library (`82293598`-`82293F10`)
  (B7).
- [`car-physics.md`](car-physics.md): the cars' physics: the car data
  derived at load, the vehicle's physics set-up, the physics step
  (ground, suspension, steering, tires, engine, gearbox, drivetrain,
  brakes, aerodynamics), the rigid body's integration, and the
  collision world's objects, pairs, update and surface settings (B7;
  the narrow phase and shapes are in `collision.md`).
- [`heap.md`](heap.md): memory allocation: the C runtime's allocators,
  LocalAlloc and XMemAlloc, the process heap, VirtualAlloc and physical
  memory, routed to the native allocation layer (B7's first step,
  `../native-memory.md`); the C runtime's heap above it read in full by
  the B7 loop (2026-10-22).
- [`collision.md`](collision.md): the collision world's narrow phase and
  shapes: the shape record each collision object carries, the box shape
  (placed, moved, its corners, faces and edges), a pair's next check
  time, its separation, impact and push-out tests and its response (B7;
  the world, its objects and pairs are in `car-physics.md`).
- [`collision-world.md`](collision-world.md): the collision world's
  owner (its load, tick, reset and unload) and the track's collision:
  the course's mesh and route files loaded, the queries the world calls
  (walls, ground) and the ground probe the wheels use, the mesh's
  lookups and the track positions they keep (B7; the course's route
  queries are a lead).
- [`sound-cues.md`](sound-cues.md): the game's sound manager (sound
  bank pairs loaded and released, cues played as sounds with a 3D
  emitter each, stopped and removed, the listener and the categories)
  and its thin wrapper over XACT and X3DAudio, with the libraries'
  entry points it calls (B7; the rest of XACT and X3DAudio is a lead).
- [`xact.md`](xact.md): XACT, the 360's sound library linked into the
  game, as far as the game's wrapper reaches it in play: the engine
  (start-up, DoWork, the audio callback, categories), its global
  settings and variables, sound banks, wave banks, cues, sounds and
  faders, and where it meets XAudio and the kernel (B7; the tracks,
  waves and voices below are a lead).
- [`action-mappers.md`](action-mappers.md): the action mappers (one per
  player: the pads' sticks and buttons turned into 30 actions with held,
  pressed and repeating words and analog values): their set-up at boot,
  the client list they're kept in, binding to the pads, the update and
  the read slots seen in play (B7; the input path below them is B1's,
  in `input.md`).
- [`input.md`](input.md): the input below the action mappers: the
  input manager with its logical and physical pads, input processors
  and listener lists, their constructors and the manager's slots at
  boot, the `std::list` of pointers the lists are, the button tests,
  and B1's native update, pad read and XInput wrappers (B7).
- [`data-tables.md`](data-tables.md): the game's data tables at
  `[0x826C5CA0]`: twelve archive assets loaded once at boot into one
  block, byte-swapped by their load callbacks, and the accessors that
  index them (the 400 3,008-byte items and the 56-, 20- and 40-byte
  tables; B7).
- [`car-specs.md`](car-specs.md): the car parameter tables at
  `[0x826C2E48]` (assets 72-83: the car specs, wheels and aero parts),
  their loads and byte swaps, the accessors, and the car object a car's
  tuned spec is copied into (`Car::Refresh`); from SBX-Recomp's notes,
  checked against our code.
- [`car-models.md`](car-models.md): loading a car's models (the outside
  sets a and b, the cockpit set c, the interior, the wheels) through load
  slots and the shared load buffer, the nodes they're placed at, and the
  vinyl sheet drawn from the decal TGAs on the CPU.
- [`models.md`](models.md): the graphics library's models (part files,
  node files and skeletons, recording a shape's draws), the XPR2 texture
  bundles and the boot's shader pairs.
- [`model-animation.md`](model-animation.md): the graphics library's
  keyframed model animation: a model's track sets for its part file's
  sections, their tracks, curves and keys, the per-draw sampling step,
  and the skeleton class under the node file; with the library's
  primitive drawer beside it (B7).
- [`cameras.md`](cameras.md): the cameras under the game's camera
  modes: the graphics library's camera class, the 21 camera passes
  (their set-up by type, render targets and surfaces, enabling, update
  and the commands recorded at a pass's start and end) and the two
  viewports with their 20 camera entries the camera modes write (B7).
- [`strings-and-font.md`](strings-and-font.md): the game's texts: the
  string table (17 string files loaded by mask, a string id formatted
  with its arguments into UTF-16, pages) and the bitmap font (four pages
  of glyphs in a texture's channels, their shaders, a text's width, and
  drawing a text as quads through the command list) (B7).
- [`std-string.md`](std-string.md): the C++ library's narrow string
  (`std::string`: constructors, `_Tidy` and the destructor, growth,
  assign and append) as seen in play, with the library's wildcard search
  and replace over it and two global strings' static set-ups (B7).
- [`track-route.md`](track-route.md): the course's route at
  `0x826C5B10`: route positions (a section and a slice) normalized and
  moved along its linked sections by lane, branch or path, points and
  lanes on it, distances along it, and following a point along it for
  the track positions (B7).
- [`ai-drivers.md`](ai-drivers.md): the AI drivers: the computer
  racers' table of drivers, filling their cars' input records, the path
  each keeps along the course's route (its line across the road, the
  corners, the room left by other racers), their target speeds, pedals
  and steering, their records of the other racers, and their skill
  blocks (B7).
- [`racer-controllers.md`](racer-controllers.md): the racer
  controllers: the cars' input records at `0x826C5B30`, filled every
  tick from the player's pad (the control map, dead zones and flags) or
  by the racer's AI driver, the input recordings and replays, the race
  flow's handlers that pick which each racer gets, and each AI driver's
  set-up with its profile (B7).
- [`track-zones.md`](track-zones.md): the track zones: 70 stretches
  of the course's route, each a few route ranges (a start and an end
  section and slice, and the sections to take at forks), that the
  player's car is checked against for the HUD, their owner at
  `0x828161EC`, and the fixed-size lists they're kept in (B7).
- [`graphics-resources.md`](graphics-resources.md): the graphics
  library's resources: texture and surface headers and what's worked
  out from them (block sizes, formats, types, a level's size, layout,
  offset and description), making textures, surfaces with their EDRAM
  tiles, surface levels and vertex and index buffers, the device's
  current targets and stream, locks and unlocks, reference counts and
  destruction (B7).
- [`video-output.md`](video-output.md): the game's video output: its
  set-up, the display and the front buffers, present and the vblank
  wait, the frame's unbinding, the device lock (with the device's thread
  word) and the core's sync primitives under it (the semaphore, events,
  critical sections, scoped locks, waits) (B7).
- [`device-state.md`](device-state.md): the graphics device's state
  setters: the render states and sampler states (the device's setter
  tables), the render target, depth surface, viewport and scissor, the
  stream sources, index buffer and textures, the blend controls and
  shader constants, the default state at boot, and the GPU register
  split, the screen scissor and the gamma ramp with the packets they
  write (B7).
- [`course-scenery.md`](course-scenery.md): the course scenery: its
  manager at `0x826C5514`, the areas and their models and lights
  collected around the viewports each update and streamed in and out of
  five fixed pools of physical memory, the course's shared set, the
  lights' nearest search and the scenery's draw with the cars' headlight
  projectors (B7).
- [`post-effects.md`](post-effects.md): the post effects drawn over
  each view: their table and the 15 objects at `0x826C5D80` (the glow
  with its glare and star definitions, the color filter, the motion
  blur, the render target filter), the render texture pool they share,
  their shared command recorders (states, targets, constants, quads,
  resolves), and the race's toggle over them (B7).
- [`screen-objects.md`](screen-objects.md): the race's screen objects
  (one a view, at the race object's +31152 to +31160): their texture,
  vertex declaration and the fan and rings built at their set-up, the
  map of the rings' texture coordinates by position (two `std::map`
  instantiations), the speed update and the draw, probably a screen
  blur while the nitrous runs (B7).
- [`framework.md`](framework.md): the app framework: the framework
  object `main` makes, its set-up and the factories of its services
  (named only as far as the framework makes them), its sixteen
  interfaces' getters, the run loop (`App::Run`, its tick handler and
  listener maps and the requests applied each pass) and the frame start
  and debug text it owns (B7).
- [`game-modes.md`](game-modes.md): the game modes (the object the app
  runs at a time, made by type when the mode changes) and the race's,
  their message dispatcher and the state machines that handle the
  messages (a transition table keyed by state and message), with the
  race overlays' state machine and its handlers (B7).
- [`mode-tick.md`](mode-tick.md): what the mode manager's tick runs
  besides the mode: the per-mode settings (the system checks allowed,
  the scene target's mode, presence), the sign-in watch, the screen
  fades and the color rectangle they draw, the billboards' ring flip,
  the menu music's start and the input unblocked on a mode change (B7).
- [`minimap.md`](minimap.md): the race's minimap: the map's models,
  the point markers and the car markers (by type, in five colors, with
  the blink clock that flashes the player's), the triangles they're
  drawn with, their 80-slot lists, and two of the race manager's
  accessors (B7).
- [`scene-models.md`](scene-models.md): the scene models (the cars as
  the scene holds them, in its second set of pools): their set-up and
  build over the parts' pools, the build deferred to their update, the
  set-up dispatch, the parts' links, the records' defaults and copies,
  the parts' and the traffic body's loaders, and a record re-applied
  (B7; the load poll and the release aren't in it).
- [`scenery-lists.md`](scenery-lists.md): the course set's six lists
  of models (loaded, released, picked by the race and drawn, the +3180
  list at its points), the scenery model's shape draw and record with
  the course's texture animations, and the model draws they share: the
  shape's visibility test, the per-object and scene light constants,
  the depth-only record, the generic shape draws and the texture
  provider's slots 2 and 4 (B7).
- [`shader-objects.md`](shader-objects.md): the shader objects made
  from shader files (vertex and pixel: their fields, their fetch
  instructions, the library's create calls) and the memory blocks with
  an `XLMM` header they are made in (the virtual and physical makers and
  the pending frees' walk at the pass's start); `XMemCpy`'s rows are in
  `c-runtime.md` (B7).
- [`race-hud.md`](race-hud.md): the race HUD's movie picker (a UI
  movie run by the HUD's state) and the rival intro's logo draw (B7;
  the HUD's set-up, update and teardown are in `race-hud-object.md`).
- [`race-setup.md`](race-setup.md): the race's set-up (the race data
  reset, its route and the course routes' table, the racers made from
  the garage, the rival's items and the traffic, their start positions,
  the stage list by the rival's race kind), the car object's set-up
  (its parts' resets, from a car spec and from a car build), the race
  data's other records and the event's accessors (B7).
- [`vehicle.md`](vehicle.md): the vehicle code above the car physics:
  the seven vehicles made and destroyed, a vehicle set up from a car
  object, its tick (the car input applied to the controls, two physics
  steps, the track positions, the status record: speed, place on the
  route, wrong way, distance, temperatures), its placement on the route,
  the engine's power curve and a few queries (B7).
- [`app-states.md`](app-states.md): the app's update (its four handler
  maps, their requests, its message queue and the toggle player 1's
  Start flips) and the state stack at the app's +116: a tree of layers,
  each with a stack of states (the game modes' holder the only one in
  play), its children and its queued operations, with the lists and
  vector it instantiates (B7).
- [`scene-loaders.md`](scene-loaders.md): the first set of the scene's
  object pools and its seven loading classes (the car model, parts,
  cockpit body, interior, pool 4's model, wheels and traffic body): the
  set made and filled, each class's constructor, reset, release and
  destructors with the loads it embeds, the cockpit's, interior's and
  traffic body's load callbacks (skeletons bound and searched by node
  name), their loaded queries and walks, and the XPR name lookup and
  model point search the car code shares (B7).
- [`save-data.md`](save-data.md): a player's save data in memory, made
  with its defaults and deleted: the progress (the stats record, the
  garage list, the item records, the unlock bit sets), the course
  records, the options and the default control maps, and the title
  screen's reset that makes player 0's again (B7).
- [`texture-compression.md`](texture-compression.md): XGraphics'
  surface compression and conversion, linked into the game:
  `XGCompressSurface` (the vinyl sheet to DXT5, its only use in play),
  D3DX's image blitter and filters, a codec for each format (rows
  decoded to and encoded from float4s), the DXT block encoders and
  decoders, `XGCopySurface` and the endian swaps (B7).
- [`race-world.md`](race-world.md): the race world, the race mode's
  state machine that loads, settles, ticks and frees the race's cars and
  collision world, and the racers' manager at `[0x826D82F4]`: its
  entries for the opponents and traffic, which of them get one of the
  seven vehicles near the player (streamed every tick), the others moved
  along the route, the racers' list, and the event's start positions
  (B7).
- [`race-states.md`](race-states.md): the race's states, the race
  mode's state machine that runs a race from start to end (each stage's
  set-up, the loading screen waits, the rolling and standing starts, the
  countdown, the end, the replay and the menu after the race) and the
  race's progress at `[0x826D82E8]`: each racer's time, laps, distance
  along the route, hits, spirit points and place (B7).
- [`archive.md`](archive.md): the archive streaming's functions not
  met in B4 (whose rows stay in `files-and-saves.md`): the TOC lookup,
  the queue's length, wait and cancel, the loader thread's functor, the
  request queue's list class and the static set-ups and clean-ups of
  the queue, the request slots and the four semaphores (B7).
- [`file-layer.md`](file-layer.md): the file layer above the file
  calls: the file objects' class chain (the game's file over an
  overlapped file over `File::`), the path objects that build a full
  path with sprintf and the game's path buffer (B7; the `File::` class
  and the open for read by name stay in `files-and-saves.md`).
- [`save-interface.md`](save-interface.md): the save system's
  interface between the front end and the save devices: the interface
  over the app at `0x826BDC90` and the save devices' and users' slots it
  reaches (the slots' request setters and getters), and the front end's
  save layer: the save buffers, the game data's save and load and the
  replays' list, save, load and delete, with the play time update; the
  save devices' constructor and their slot handlers (the states
  `SaveDevices::Update` runs, with their waits) (B7; the save slots'
  B4 steps and the save and load steps stay in `files-and-saves.md`).
- [`car-sounds.md`](car-sounds.md): the car sounds, the game's own
  sounds for each racer played straight through XAudio's voices (the
  engine's two layers, the tires, hits, wind, road noise, pass by and
  others, the in-memory wave banks' reader), their 3D positioning, and
  X3DAudio, the 3D audio library linked into the game (B7;
  X3DAudioInitialize stays in `sound-cues.md`).
- [`xaudio.md`](xaudio.md): XAudio's API entry points and its voices
  (the source and submix voices the car sounds, XACT and the voice chat
  call: create, start, stop, state, volume, pitch, outputs, effects,
  release), their set-up, outputs and mixer passes, and XAudio's three
  locks (B7; XAudioInitialize stays in `sound-cues.md`).
- [`xact-waves.md`](xact-waves.md): XACT's waves and voices: the voice
  class over XAudio's source voices (create, state, volume, pitch,
  packets, start, stop, flush, outputs, release) and the reverb submix,
  the waves that play a wave bank's entries through them (in-memory and
  streaming: prepare, play, stop, pause, the game thread's and the audio
  callback's updates, the notifications), their stream entries and the
  sound banks' variation tables (B7; the rest of XACT stays in
  `xact.md`).
- [`xact-tracks.md`](xact-tracks.md): XACT's tracks and events: the
  sounds' tracks (volume, pitch, outputs, play, stop, pause, the game
  thread's and the audio callback's updates, the RPC hooks), their
  instances (one play of a track's events), the clip events made from
  the sound banks' records (the play-wave event that owns each wave,
  the wave-variation, stop and transition events) and the waves'
  forwarders to their voices (B7; the parameter events are a lead).
- [`xaudio-engine.md`](xaudio-engine.md): XAudio's engine and mixer:
  the engine's creation and set-up (its size, processors, threads and
  kernel objects), the object factory, the allocators, the mastering
  voice and its render driver object, the mixer's callback, the
  processor threads, the stages' passes and barrier, the processing
  callbacks and the commit (B7; XAudioInitialize stays in
  `sound-cues.md`, the category volume in `audio.md`).
- [`xaudio-objects.md`](xaudio-objects.md): the objects XAudio's
  factory makes: the class tables, the source voices' codecs (the packet
  queue, PCM and XMA: submit, flush, state, start, stop, volume, pitch,
  format, the pass) and their resampler, the output matrices (set, mix),
  the reverb and the volume meter (B7; the XMA voice's hardware side
  stays in `audio.md`).
- [`app-start-up.md`](app-start-up.md): the app's constructor and its
  start-up at boot: the app's vtables, maps, tick handler and listener,
  the objects it owns, the globals that keep its interface, the scene's
  1024 × 576 target and tile surfaces, the light billboards' shaders and
  vertex declaration, `CreateVertexDeclaration`, and the voice engine's
  set-up parts that had no rows (its talkers, processing objects and
  XAudio voices; the rest of voice stays in `system-services.md`) (B7).
- [`data-load.md`](data-load.md): the game's data load at boot and its
  unload: the objects kept for the session (the race data's, the input
  recordings' and the kept replay's makers, the 5,232-byte records'
  constructors), the save defaults' bit sets, the loading screen's and
  another set of UI movies, and two static copies of the replay (B7;
  the loads it calls stay in their files).
- [`career.md`](career.md): the player's career over the save data:
  a race's result in the stats record and the items' records, the
  unlocks and rewards checked after a race, the stages, the day's
  advance and the day's races picked, and the garage's list (B7; the
  race event it makes has its own lead).
- [`race-event.md`](race-event.md): the race event at `[0x826C6078]`:
  the opponents a career race offers, picked from the items by their
  unlock conditions (68 kinds of test over the save data and the car),
  grouped by location, and the list the race's set-up and the race
  world read (B7).
- [`camera-modes.md`](camera-modes.md): the race's camera director and
  its six views' cameras (chase, two in-car, the start's look at the
  racers, the TV camera with its paths along the route, the scripted
  cutscenes with the rival's logo), the camera animation files and two
  front-end cameras (B7; the viewports below them are in `cameras.md`).
- [`location-screen.md`](location-screen.md): the career's location
  screen in the front end: its state machine, the course scenery and the
  location's opponents posed as cars, the pictures loaded from the
  archive, its 16 pages (menus, texts, the race's set-up) and 36 page
  transitions over two UI movies (B7).
- [`material-passes.md`](material-passes.md): the passes over a part
  model's material records: the paint colors from hue, saturation and
  value or from the paint palette at `0x826C5110` (and the palette's
  set-up), the alpha, brightness, texture and cull mode of a model's
  draws and its fields set by a mask, with the second set's small
  helpers beside them (a projector's matrices, a look-at, table lookups)
  (B7).
- [`race-hud-object.md`](race-hud-object.md): the race HUD object and
  the in-race screens' holder around it: the movies' set-up, the
  dashboard's gauges (tachometer, boost, speed, gear, extra gauges), the
  rear-view mirror's texture, the expressway sign and place name by the
  track zones, the countdown, the warning, the racers' bars, the item
  popup and the timer (B7).
- [`alt-hud.md`](alt-hud.md): the alternate HUD, the in-race screens'
  holder's object at +1004: a second dashboard on UI movie 22 (the
  race HUD's gauges plus the throttle, brake and steering), its set-up,
  tick, view switch and teardown, and two menu list helpers (B7).
- [`race-scene.md`](race-scene.md): the race scene: the race mode's
  state machine at +87936 and its object at `[0x826D82D4]`: the race
  cars' scene model slots, a set of 11 lights, the post effects and
  screen objects made at the race's set-up with the glows' and color
  filters' parameters from a table, the pause toggle, and the teardown
  (B7).
- [`menu-sounds.md`](menu-sounds.md): the menu sounds: the helpers the
  screens play their sounds through (`MenuSound::Play`, about 270
  callers) and set the effects and music volume options through, and
  the sound manager's interface methods not in `sound-cues.md` (the
  object at `[0x826C5C80]` is the sound manager) (B7).
- [`accessories.md`](accessories.md): the interior accessories: the
  set at `[0x826C5510]`, its reference-counted entries loaded from the
  archive, the accessory (a part model with a small swinging skeleton,
  probably a hanging ornament), its skeleton's set-up, step and swing,
  its draw, and the small file class the three use (B7).
- [`race-hud-machine.md`](race-hud-machine.md): the race HUD machine:
  the race mode's state machine at +128664 that drives the in-race
  screens' holder through a race (made and destroyed, the HUD set up,
  its ticks and draws by the race kind before the start, in a free
  run's intro, the countdown, the race, the pause menus, the results and
  the menu after the race), and the career race's prize money (B7).
- [`race-screens.md`](race-screens.md): the other in-race screens the
  holder makes: the pause menu (its main list, the HUD options, the
  volumes, three adjustments), the confirm dialog with the replay's
  save steps, the career's results, the menu after the race with the
  replay list, the makers of four screens never seen in play, and the
  shared menu list's and page object's helpers (B7).
- [`device-shaders.md`](device-shaders.md): the device's shader
  setters under the primitive drawer (`SetVertexShader`,
  `SetPixelShader`, `SetVertexDeclaration`) and the render queue at
  scene + 64 that makes the drawer, with its two pass lists, its
  methods (the add, the flip, the replay with its sort) and the chunk
  walker under the replay (B7).
- [`scene.md`](scene.md): the car scene at `[0x826C2E44]` that holds
  the cars' models in the race and the front end: its making, the
  shared assets it loads (XPR2 bundles, part models, the TGA images)
  and their load callback, its update, the first set's deferred
  texture releases, and its teardown (the two pool sets destroyed, the
  assets released, the scene freed) (B7).
- [`second-set.md`](second-set.md): the scene's second set of object
  pools: the eight objects' constructors, resets, releases and
  destructors, their 240-byte point records named after the part
  models' nodes and shapes (bumpers, doors, lights, dials, wheels) and
  the point set-ups the parts' finishers call, with the wheels' morphs
  to the car's tire and rim sizes (B7).
- [`load-poll.md`](load-poll.md): the scene models' load poll: the
  parts' finishers (the car model, the parts, the interior, the
  cockpit, the light kit, the traffic body, the wheels) that hand the
  arrived part models to the second set's objects, the ready flags,
  and the record applied once (palettes, vinyl sheet, paint, the light
  kit's record, the wheels' points and paint) (B7).
- [`boot-mode.md`](boot-mode.md): the boot mode (the game mode of
  type 3 that plays the boot movies and asks for the front end after
  them), its state machine's handlers, and the modes' other methods
  beside it: the base's deleting destructor, the delegate's next-mode
  query, the front-end screens' state machine constructor, the type 8
  mode's constructors and the app's shut-down (B7).
- [`car-draw.md`](car-draw.md): the car draw: `Car::DrawUpdate`, a
  scene model's per-pass update (the boost, the culling, the load
  poll's finishers run from the draw, the second wheels' swap) and the
  draws of its second-set objects: the light kit's neons, LEDs and
  spots, the parts (doors, lights and glows, plates, shadows), the
  wheels (morphed once or at every draw), the interior with its dials,
  the traffic body and the cockpit, through `CarPart::Draw` and
  `Model::Draw` (B7).
- [`race-flow.md`](race-flow.md): the race flow: the race mode's state
  machine at +97548 whose states pick how the racers' input records
  are filled (the racer controllers' handlers), its set-up with the 53
  transitions, and the handlers not seen in play (B7).
- [`car-scene-draw.md`](car-scene-draw.md): the car scene's draw
  (`sub_820C5DE8`): the projected textures' chunks (the headlight
  projector, the shared textures, the projections fitted to the car's
  view and the light's) and the passes' loop over the scene models
  with the other cars' headlights as lights, with the projectors'
  matrices and `TextureProjection::Fit`'s geometry (frustum, planes, a
  box over a `std::vector` of points) (B7).
- [`front-end-car-draw.md`](front-end-car-draw.md): the front end's
  car draw (`sub_8217FE60`) on its stand: the stand's camera presets,
  animations (the turn, the bonnet and the doors) and commands, its
  lights, the car posed with its wheels, the number plates and the light
  kit, and the mirrored pass with the floor model for the reflection
  (B7).
- [`replay-snapshots.md`](replay-snapshots.md): the race's snapshots
  for its replay: the seven vehicles' state (track positions, rigid
  body, physics part, collision object) and the racers' manager saved
  into the input recordings' two blocks at the countdown and before the
  replay and put back for and after it, the replay kept after a race,
  and their destructors (B7).
- [`race-sounds.md`](race-sounds.md): the race's sounds: the race
  mode's state machine at +138284 that allocates the scene models' sound
  buffers, loads the effects' wave bank, gives each car its wave banks
  and updates the car sounds, pauses and resumes them and the music,
  picks and changes the race's music (fades, bank 2's load by name) and
  frees it all at the end (B7).
- [`race-loading.md`](race-loading.md): the race's loading: the race
  mode's state machine at +848 (`CourseSetup::`) that fades in, waits
  for the course and the archive, fades out and posts the race world
  loaded, goes back through it on a restart and posts the unload at the
  end; the race mode's tick (`RaceMode::NextMode`) and its +32 slots;
  and the loading screen's three UI movies (`LoadingScreen::Show`, `Run`,
  `Finish`) (B7).
- [`scene-target.md`](scene-target.md): the scene target's passes:
  the chunks that bind the 1024 × 576 surfaces (and the menus' tile-sized
  ones), clear them, resolve them into the 1280 × 720 texture and draw it
  back over the screen (the race's upscale draw), and the textured screen
  rectangle they draw with (B7).
- [`frame-passes.md`](frame-passes.md): the frame passes object the
  framework keeps at +108: its boot job (the post effects' set-up under
  the device lock), the frame's shared pass chunks it records every pass
  (targets put back and cleared, default render and sampler states, the
  viewport) and adds to the render queue at 58 buckets, the work
  memory's flip, and the worker job's wait (B7).
- [`command-buffer.md`](command-buffer.md): the graphics library's
  command buffer: the data space it reserves (the inline vertices),
  its segments, their tails (fences and the read position) and kicks,
  the waits on them, the callbacks, the coherency flush packets, and
  the predicated tiling's block chains (B7).
- [`single-commands.md`](single-commands.md): the render command
  replay's single commands (the table `0x8265ED48`, walked by
  `ChunkChain::RunSingles`): the state, bind and draw commands in their
  single-slot forms, the primitive drawer's set-up and draws (the
  minimap's player triangle) and the callback the movie draws through
  (B7).
- [`predicated-tiling.md`](predicated-tiling.md): the graphics
  library's predicated tiling (the menus' 3D views drawn once per tile):
  `BeginTiling`, `EndTiling` and the predication select, the tiled
  segments' chains and header, and the library's tiling worker threads
  and their job (B7).
- [`power-graph.md`](power-graph.md): the front end's power and
  torque graph (the tuning screen's and the car list's): two sets of
  stack sprites as line segments from a car data's torque curve, and
  the line recorder that puts each on the command list (B7).
- [`car-makers.md`](car-makers.md): the car objects' makers outside
  the race's set-up: the garage cars' reset and their car data, the
  cars put on the front end's stand (by id or from a build) and turned
  into the stand's scene model record, the stand's fit to the car and
  its model's remake, and one front-end screen's update around them
  (B7).
- [`menu-helpers.md`](menu-helpers.md): the front end's menu helpers:
  the 68-byte menus about a hundred front-end screens step by the pad
  (`Menu::Step`) and read accept and back on (`Menu::Pressed`) (B7).
- [`race-update.md`](race-update.md): the race's update on the race
  scene's side: the course scenery made and loaded for the race, the
  directional lights' constants, the cars' tick update (their scene
  models remade and their draw blocks filled from the vehicles) and the
  screen objects driven by the followed cars (B7).
- [`stand-models.md`](stand-models.md): the front end's small
  functions over the car stand's scene model: its making from a default
  record, the wheels and tire grades the tuning screen picks (their
  numbers, colors and sizes in the record, the axles refitted, the second
  wheels), and the record setters for the parts, the interior, the decal
  placements and the lights, each followed by the model's re-apply, and
  the setters the tuning screen reaches for the paint, the stickers and
  the aero sets (B7).
- [`build-screen.md`](build-screen.md): the 21 transitions of the
  front-end screen whose update is `sub_821A1380` (probably a car shop):
  its groups by category, a group's builds, one build put on the stand
  and its details, with their menu lists, rows, texts, prompts and the
  builds' lists (B7).
- [`tuning-screen.md`](tuning-screen.md): the tuning shop's screen
  below its update and refresh: the parts' tables and prices, the
  choices stored into the garage car, the stand car's previews (parts,
  wheels, decals), the command runners and node helpers over its UI
  movies, and the debug menus' empty state handlers (B7); since
  2026-11-11 the refresh itself (`TuningScreen::Refresh`, its pages by
  state, the paint, light kit and interior pages).
- [`tuning-pages.md`](tuning-pages.md): the tuning shop's input pages:
  its input handler by state (the category, items, level, type and
  option pages, the wheels', paint's, light kits' and interior
  accessory's, leaving the screen and the editors), their movie-side
  updates, the confirm dialogs' yes answers, and the decal images the
  vinyl and sticker editors draw (B7).
- [`sticker-editor.md`](sticker-editor.md): the tuning shop's sticker
  editor: its input pages (the tuning screen's states 38 to 46 and 49:
  the area, slot, operation, edit, order, picker, move, rotate, scale
  and free look pages) and their helpers (the menus' movie sides, the
  slots' nodes and textures, the picker over the owned stickers, the
  held views) (B7; mapped).
- [`screen-constructors.md`](screen-constructors.md): the
  constructors of the type 6 and 7 game modes' front-end screen blocks:
  their list, node and panel screens, the state machines with ten words
  after them, the node tables, list parts, panel groups, panels and the
  panel set (B7).
- [`type6-type7-modes.md`](type6-type7-modes.md): the type 6 and 7
  front-end modes (hubs over the player's own car on the stand): their
  slots and delegates, the stand scene and garage cameras, the first
  screens' menus, the yes/no dialogs, the options' controller pages, and
  the Inits of their list, node, panel, power graph, options and save
  screens (B7).
- [`options-screen.md`](options-screen.md): the front end's options
  screen (UI movie 7) and its settings: the machine's handlers, the
  settings' reset, read from and write to the save data, the category
  pages (HUD, sound with the music preview, sliders, buttons, analog
  inputs, the two-player ones), their steps and helpers, and the
  options' and controller pages' Inits of types 2, 4 and 8 (B7).
- [`type67-screens.md`](type67-screens.md): the type 6 and 7 modes'
  list, panel and node screens: their machines' handlers, their vtable
  slots and their bases' (the race set-ups, the car pick, the movies'
  opens and releases, the destructors), the list part and the panel
  screens' group pair (B7).
- [`car-list.md`](car-list.md): the car list the type 6 and 7 panel
  screens show (`PanelSet`): its slots, its lists of unlocked and garage
  cars, its pages and steps, the stand's car, its tab, row, color and
  car panels, the two-player variant and its confirm panel (B7).
- [`front-end-screen-helpers.md`](front-end-screen-helpers.md): the
  front end's callers of the UI movie helpers: the 852-byte modes'
  releases (types 2, 4, 5, 9, 10 and 12), the save screen's and the
  options' save dialogs (their text setters and the steps that show
  them) and the car cards (B7).
- [`car-dealer.md`](car-dealer.md): the car dealer, a screen of the
  type 2 mode where the player buys a car (the first one at the
  career's start): its state machine, pages and transitions, its car
  lists, colors and the buy, and the help line (B7).
- [`type2-screens.md`](type2-screens.md): four more screen machines of
  the type 2 mode: the hub (its menu over the stand, the status, the
  notices and their images), the spec sheet's machine, the build
  screen's machine with its entry, exit and pages, and the license plate
  editor the car dealer opens (B7).
- [`save-screen.md`](save-screen.md): the front end's save screen (UI
  movie 44) in the type 2, 4, 6, 8 and 10 modes: its state machine's
  Inits and handlers, its kinds (the game data's check, save and load,
  the replays, the two-player load, the controller pick), its dialog
  steps and its 27 pages (B7).
- [`type2-dialog.md`](type2-dialog.md): the type 2 mode's dialog
  (its machine at +0x1E4C8): the yes/no questions and notices over UI
  movies 16 to 19, their pages and their open, close and cursor steps
  (B7).
- [`garage-screen.md`](garage-screen.md): the type 2 mode's garage
  screen (its machine at +0x23018, UI movie 5): the list of the
  player's cars over the stand, each car's actions (make it current,
  sell it, its plate, the view on the stand, its spec sheet), its pages
  and transitions (B7).
- [`tuning-machine.md`](tuning-machine.md): the tuning screen's machine
  (the type 2 mode's +19792, opened by message 12, UI movies 2, 13 and
  14): its creation, start (the screen's set-up from the selected garage
  car: current choices, owned and unlocked parts, prices), the dialog's
  replies, leave, close and teardown (B7; the screen's update, pages
  and helpers are in `tuning-screen.md` and `tuning-pages.md`).
- [`race-menu.md`](race-menu.md): the type 2 mode's race menu (its
  machine at +9640, opened by message 8, UI movie 1): the race mode,
  the event and its variant picked, the yes/no question, the race's
  set-up (`Career::SetUpEvent`, `Race::SetUp`) and the way back to the
  hub (B7).
- [`car-settings.md`](car-settings.md): the car settings screen (the
  type 2 mode's machine at +0x173D0, opened by message 18, UI movie 3,
  and the type 5 mode's): the selected garage car's gear ratios and
  setting bytes edited page by page, applied to the garage car, and the
  test run's set-up on routes 8 to 10 (B7; its transitions a lead).
- [`type2-mode.md`](type2-mode.md): the type 2 front-end mode itself:
  its Init (the 14 screen machines in its block, the first screen), its
  delegate functions (the load wait, the next-mode query, a screen's
  leave, the teardown), its +32 interface and the delegates' slot
  thunks (B7).
- [`user-info.md`](user-info.md): the type 2 mode's user info screen
  (its machine at +0x102D8, opened by message 27, UI movie 10): the
  player's record, its texts and its way back to the hub (B7).
- [`title-screen.md`](title-screen.md): the type 4 front-end mode, the
  title screen: its Init and delegate functions, the title load (the
  data load at boot and the logo before the title), the title screen's
  machine ("press start", the main menu, the career menu, the attract
  race's set-up) (B7).
- [`type10-mode.md`](type10-mode.md): the type 10 front-end mode, the
  replay theater: its Init and delegate functions, the slots it shares
  with the type 9 mode, and the theater's machine (UI movie 45: the
  saved replays' list through the save screen, a replay's load and the
  race set up from it) (B7).
- [`todays-result.md`](todays-result.md): the type 9 front-end mode,
  the career's end of the day: its Init and delegate functions, today's
  result (UI movie 27: the day's and the career's counts, the next day)
  and today's event (UI movie 0: the unlocks just made, a page each with
  their images), and the movies queued after them (B7).
- [`network-mode.md`](network-mode.md): the type 12 front-end mode,
  the Xbox Live mode ("NETWORK BATTLE", "NETWORK TIME ATTACK"): its Init
  and delegate functions, its fourteen screen machines' set-ups and
  teardowns, and the mode select's machine (UI movie 35: the Live
  sign-in, the privilege check, the two items) (B7; mapped, an Xbox
  feature).
- [`type5-mode.md`](type5-mode.md): the type 5 front-end mode, the
  parking area's mode: its Init and delegate functions, its +32
  interface, and its dialog's machine (the yes/no questions and notices
  over UI movies 16 to 19 the parking area and the car settings open)
  (B7).
- [`race-end.md`](race-end.md): the race's end, the mode a race goes
  to when it's over (the career's progress asked, the boot movies queued
  after the stages that end with them) (B7).
- [`options-load-save.md`](options-load-save.md): the options screen's
  load and save pages (categories 5 and 6, pages 9 and 10): their
  sub-pages over the save layer, the dialogs' setters and the closing
  steps 41 and 42 (B7).
- [`power-graph-screen.md`](power-graph-screen.md): the type 6 and 7
  modes' power graph screen (UI movie 9 over the picked car): the
  handlers both machines register, its pages and its open and close
  steps, the spec texts, and the members' vtable slots (B7).
- [`achievements.md`](achievements.md): the achievements: after a
  race, which of the 27 the race earned (items beaten, course times,
  a count), and their write (`XUserWriteAchievements`) (B7; mapped, an
  Xbox feature).
- [`frame-driver.md`](frame-driver.md): the frame driver (framework + 76: its
  constructor, the render thread's frame and listeners, the `Thread`
  class and its kernel wrappers) and the app's scene (framework + 80:
  its constructor setting up the command list, the render queue and
  the graphics library's draw globals, `Scene::Update` and `Draw`)
  (B7; mapped).
- [`morph-jobs.md`](morph-jobs.md): the morph jobs (the 224-byte job
  `Model::MorphShape` posts to the second worker pool for each per-draw
  wheel morph, its maker, slots and release) and the worker pools' work
  item class every pool job holds (B7; mapped).
- [`type8-screens.md`](type8-screens.md): the type 8 mode's (probably
  the two-player mode's) panel screen, the two players' car pick over
  `PanelSetPair`, with its inline panels, and its two list screens (the
  race kind and course, and the color list), their list parts with a
  settings block a player, pages, steps and race set-ups for two cars
  (B7; mapped, none seen in play).
- [`type8-mode.md`](type8-mode.md): the type 8 mode itself (probably
  the two-player mode): its Init, its delegate slots (the loads' wait,
  the next-mode query, the teardown), its +32 interface, its first
  screen (the five-item menu over the two players' cars on the stand,
  with the stand's model updates) and its yes/no dialog (B7; mapped,
  none seen in play).
- [`race-screens-unseen.md`](race-screens-unseen.md): the four in-race
  screens never seen in play: kind 4's pause menu (probably the split
  screen's), the results at the holder's +1028 and +1032 (with the
  network battle's result exchange) and kind 6's screen after the race
  (the Xbox Live mode's race: its menu, the replay's save and the time
  attack's leaderboard) (B7; mapped, none seen in play).
- [`c-runtime-core.md`](c-runtime-core.md): the C runtime's parts over
  kernel imports: the per-thread data over the kernel's TLS (`_mtinit`,
  `_getptd`), the lock table and the stream and file handle locks,
  `errno` and the shared error paths, the exit, abort and C++ exception
  paths with the unhandled exception filters, the streams and the
  low-level I/O under them, the %e, %a and %g helpers, `_cinit` and
  XAPI's thread notify routines, thread start and `CloseHandle` (B7;
  mapped, almost none seen in play).

These files hold functions only. What used to follow the table here moved
out on 2026-10-20: how frame interpolation works, its options and what
didn't work to `../frame-interpolation.md`, the boot and attract race to
`../title-screen.md`, the known issues to `../known-issues.md`, the
globals and object fields to `../known-data.md`, and the emulated GPU's
old performance notes to the end of `../native-renderer.md`.

| Address | Name | Status | Notes |
|---|---|---|---|
| `sub_82095AF0` | | Lifted | A worker thread's loop (started through `sub_8258DE50`): waits on an event, runs jobs through function pointers, signals events; it opens the game's data files at boot. On the Steam Deck it spiked to 66-82% of a core with 15-32% in the kernel around race loads; here (2026-10-14) ~29% with ~68,000 minor page faults in 2 s while a race loads. On the Deck (`itc_041.log`) the kernel time is page faults: 37-69% of a core (19-24% kernel) with 27,000-52,000 minor faults and no major ones per 2 s, its system call samples all `running` (in a fault, not a call) but once `202` (futex: waiting). Only around loads (2-4 s each); in a race it's at 0-15%. The fix, if worth it: populate the guest memory's pages in advance (e.g. `MADV_POPULATE_WRITE` on the views), moving the cost to startup. Lifted by `lift.py` (2026-11-16, `src/lifted/batch_034.cpp`, `--native_lifted_034`; the rewiring's stage 4: reached by address with no entry). |
| `sub_8223A3F0` | `Delegate::Invoke` | Native | Calls the function at +8 with the argument at +4: `r3 = [r3+4]; ctr = [r3+8]; bctr` (a tail call: lr and r4 to r10 left). Used for tick and draw listeners and message handlers (the message dispatcher's handler objects' slot 0, `TickHandler::Invoke`'s delegates' slot 1). Lifted by `lift.py` (2026-11-15, `src/lifted/batch_013.cpp`, `--native_lifted_013`); the lifted body passes its target f1 to f13 and the caller's r31 as zero. Native (2026-12-06): `framework::DelegateInvokeObject`, its work done in the message dispatcher, `TickHandler::Invoke`, the framework's tail calls and `AppStatesCalls` (`framework/delegate_call.h`), the function called directly with the registers the lifted body passes; other by-address callers still reach the lifted body. |
| `sub_82233460` | `MemberDelegate::Invoke` | Native | Calls the member function at +8 on the object at +4, adjusted by +12: reads +12, +4, +8 in that order; r3 = [+12] + [+4] (a 64-bit add), r9 = the function, r10 = the object, a tail call through ctr. Framework::OnTick (`sub_820902C8`) is reached through it. Lifted by `lift.py` (2026-11-15, `src/lifted/batch_013.cpp`, `--native_lifted_013`). Native (2026-12-06): `framework::MemberDelegateInvokeCall`, done in the same callers as `Delegate::Invoke` (`framework/delegate_call.h`); other by-address callers still reach the lifted body. |
| `sub_8258D4D8` | `VideoOutput::OnVblank` | Lifted | The vblank callback (device +15144): adds 1 to `8296BD2C` and `8296BD30` and signals the event at `8296BD34` (`Event::Signal`). Only `sub_8229DEA0` calls it, which is never called now. Its counts and event were read and waited on only by the original `VideoOutput::WaitForVblank`, which our override replaced. Never called. Lifted by `lift.py` (2026-11-15, `src/lifted/batch_020.cpp`, `--native_lifted_020`). |
| `sub_825DA470` | | Lifted | Static set-up: makes the vblank event at `8296BD34` (`sub_8258DCC8`) and registers its clean-up (`sub_825A7068`). Not read in detail. Lifted by `lift.py` (2026-11-15, `src/lifted/batch_026.cpp`, `--native_lifted_026`). |
| `sub_825DB2C0` | | Lifted | Static clean-up: closes the vblank event at `8296BD34` (`sub_8258DD60`). Lifted by `lift.py` (2026-11-15, `src/lifted/batch_028.cpp`, `--native_lifted_028`). |
| `sub_8258DD60` | | Lifted | Probably `Event::Close`: r3 = the event. Not read. Lifted by `lift.py` (2026-11-15, `src/lifted/batch_020.cpp`, `--native_lifted_020`). |
| `sub_822B20D8` | | Dropped | Frame statistics, for a debugger: frame counter (+20024 += 1), time since the last Swap from the timebase (+20028; +20032/+20036 the last), +20048/+20056 moved to +20064/+20068 and zeroed, debugger requests (+15168 through `820007F0`), the GPU performance counters while +20104 is 1 or 2 (`Device::SetClockGating`, `sub_8229B930`, `sub_8229B9C8`, `sub_8229BFE8`, `sub_82106540`, `sub_822976F8`), then `sub_822B1788` and the debugger's callback at `820007B4` +4. Was called once a frame, only from Swap. Readers of what it leaves: `sub_822B1088` and `sub_822ACAA8`. The native Swap leaves the call out (before that, skipped behind a temporary switch: only +20024 and +20028 differed, frames right). |
| `sub_825BA0C8` | `QueryPerformanceCounter` | Overridden | r3 = the 64-bit count (out); returns 1. Read the timebase (`mftb`, the SDK's guest clock: 50 MHz from 0 at its start), again when its low word was 0 (the 360's timebase erratum). Leaf. 23 callers, 5 seen in play: XACT's clock (`sub_825BFE28`) and `XACTSound::AudioUpdate` (`sub_825CBD10`, [`xact.md`](xact.md)), `sub_82465428` and `sub_8258D090`, `sub_8258D0D8`, `sub_8258D170` (not read: probably timing). Nothing else seen in play reads `mftb` (its other readers, `sub_822B20D8` and `sub_8245D288`, are Dropped; `sub_8229D6F0` and `sub_8229D720` never ran), so nothing compares the two. Ours (2026-10-29, the user's call, followed as GetTickCount's): the adapter in `src/hooks/clock.cpp` stores `helpers::PerformanceCounter()` (`src/helpers/clock.cpp`): ticks at QueryPerformanceFrequency's 50 MHz (`sub_825B9A70`) since start from the host's steady clock, read again on a low word of 0 as the original; native callers call it directly, so both share one clock. No flag. Harness `clock` (r3, the bytes past the count, the advance over sleeps within 1 ms of the SDK's timebase). |
| `sub_822956F0` | `GetTickCount` | Overridden | Returned the word at `[0x82000854]` + 16: the kernel's `KeTimeStampBundle` (a variable import; the SDK sets +16 to its uptime in milliseconds every 1 ms), the game's only reader of it. Leaf. 25 callers, 5 seen in play: XACT's clock (`sub_825BFE28`) and `sub_825CBD10` ([`xact.md`](xact.md)), `sub_8214F6E8` ([`system-services.md`](system-services.md)), `824CF448`, `824CF840`. Ours (2026-10-23, the user's call): the adapter in `src/hooks/clock.cpp` returns `helpers::TickCount()` (`src/helpers/clock.cpp`), milliseconds since start from the host's steady clock, wrapping at 2^32; native callers call it directly, so both share one clock. No flag (a fallback would split the callers between two clocks). Harness `clock` (the advance over sleeps, within 3 ms of the SDK's). |
| `sub_820C0128` | `Vehicle::GetSpeedKmh` | Overridden | Returns the float at vehicle+48 (m/s) times 3.6. The plain C++ (`Vehicle_GetSpeedKmh`, `src/hooks/vehicle.h`) is also called directly by the native `OverlayView::SpeedKmh` (`sub_821268C0`, [`race-overlays.md`](race-overlays.md)); the adapter also tells the state capture (`--capture_dir`) about the vehicle. Checked against the original by the `race_overlays` harness. |
| `sub_8215B4F8` | `Race::DrawStep` | Overridden | The race's draw step (Draw message). Its running marks the pass as in a race (the wrap in `src/frame_pacing/game_messages.cpp`, which also logs `--log_input`'s pause signs from the caller's r31). Read in full (2026-11-15): r3 = the race. `CameraPass::Disable` on the 21 camera passes at `0x826BAC00` (592 bytes each), `CameraPasses::EnableForView`, `RecordBegins`, `RecordEnds`; then, when drawn (camera pass 0's +588, or with the race mode's word +0xA3AF0 4 and its +0x59AE4 bit 0x80 clear, pass 1's +1180 set and pass 2's +1772), `CarScene::Update`, `CarScene::Draw([0x826C2E44], 0)`, `Scenery::Draw([race])`, each screen object's (+31152, +31156, +31160) +88 and +92 = `PostEffects::Get` 1 and 2, 5 and 6, 9 and 10, `ScreenObject::Record` on each when the HUD's (`[[0x826C2CE8]]`) +1860 is 0, 1 or 2, and `PostEffects::RecordAll`. 112-byte frame (`__savegprlr_29`). Native since 2026-11-15 inside its wrap: `race_update::RaceDrawStep` (`src/race_update/draw_step.cpp`, its callees through the dispatch table: their overrides and wraps) behind `--native_race_draw_step`; render-path code, checked by frame dumps (an attract race's against the flag off: the same draws, the shown frame within run noise) and the pad replay. |
| `sub_8258FD48` | `Command::SetShaderConstants` | Dropped | Dropped: the 360 command replay is gone since the shader rework's step 5 (2026-12-18); the game draws through our packet (`src/draws/`). Before: Render thread, command 7: r3 = payload, r4 = register count, r5 = stage << 24 \| type << 16 \| start << 8 \| count. Interpolation substitutes blended values here. Its wrap (`src/interpolation/blend_state.cpp`: the stats logger, the native renderer, `BlendState_ReplayConstants`' substitution around the upload) is kept; the upload is its plain C++ (`src/graphics/replay_commands.h`, `--native_replay_commands`, 2026-11-15): r5's stage (bits 24-31, signed) 0 (vertex) or 1 (pixel), else returns 0; its type (bits 16-23, signed, compared unsigned) 0 the loop constants (`sub_822A84C8`, `sub_822A8518`, guest calls), 1 the floats (`Device::SetVertexShaderConstantF` or `SetPixelShaderConstantF`, plain C++, with the dirty mask of their 4-register blocks), 2 the bools (`sub_822A8418` a guest call; `SetPixelShaderConstantB` plain C++), 3 `OutputDebugStringA` (`helpers::DebugOutput`), above 3 nothing; the first register is bits 8-15. Returns r4. Checked by frame dumps with the other handlers (no harness: the render path). |
| `sub_82296270` | `OutputDebugStringA` | Overridden | r3 = text: puts it in an `ANSI_STRING` (`RtlInitAnsiString`) and passes the text to `sub_822972D0`, which ends in `sub_82297DC0`, an empty function (the retail game drops its debug output). Called from 19 files. Ours (`src/hooks/debug_output.cpp`, in front of `helpers::DebugOutput`, `src/helpers/debug_output.cpp`) does nothing. See B6 in `docs/archived_docs/rexglue-removal.md`. |
| `sub_822970A8` | `InitNamedObjectAttributes` | Overridden | r3 = attributes (12 bytes), r4 = an `ANSI_STRING` (8 bytes), r5 = the name's text; returns r3. Fills the string by `RtlInitAnsiString`'s rule and the attributes as root directory -4 (the named objects' root; -3 is `ObDosDevices`), name, attributes `0x80` (probably `OBJ_OPENIF`). Callers: named event and timer creation (`sub_82295E78`, `sub_825BA2B0`), only when given a name; a boot and an attract race make none. Plain C++ in `src/helpers/object_attributes.cpp` behind `src/hooks/object_attributes.cpp`; a temporary self-test (5 strings: a name, empty, none, 300 characters, one character) gave the same 20 bytes as the recompiled version. See B6 in `docs/archived_docs/rexglue-removal.md`. |
| `sub_825BA4A0` | `OutputDebugStringW` | Overridden | r3 = UTF-16 text: converts it to ANSI on the kernel's heap (`RtlInitUnicodeString`, `RtlUnicodeStringToAnsiString`), passes it to `OutputDebugStringA` (`sub_82296270`, which drops it) and frees it. Ours (`src/hooks/debug_output.cpp`) does nothing. See B6 in `docs/archived_docs/rexglue-removal.md`. |
| `sub_822968B8` | `GetLocalTime` | Overridden | r3 = SYSTEMTIME (out): the time now (`KeQuerySystemTime`) less the bias (`sub_82297678`), as fields. Ours: `src/hooks/time.cpp`, the clock and math in `src/helpers/time.cpp` (the host's UTC time as FILETIME); works out the bias itself; no guest calls (the zone from the native time zone read, `sub_8229B440`, B5). Called once at boot, from `0x82247978` (`LoadingScreen::Show` `sub_822478D0`, `race-loading.md`: whenever it shows movie 0 with a tip, its milliseconds pick the tip; 2026-11-04; that native caller calls it through this override). While the race's loading's harness asks, it answers with a made-up time (`time_hooks::SetFakeNow`, so both versions pick the same tip). |
| `sub_82297678` | `GetTimeZoneBias` | Native | r3 = 64-bit bias (out, 100 ns units): the zone's bias plus its standard or daylight bias by `sub_82297DC8`'s state (0 for an error). Native: `helpers::TimeZoneBias` (`src/helpers/time.cpp`), called by GetLocalTime's adapter through `time_hooks::GetTimeZoneBias`; the recompiled one is no longer called (its only caller was GetLocalTime). 6 zones the same, including one whose biases overflow 32 bits. |
| `sub_82297DC8` | `GetTimeZoneInformation` | Overridden | r3 = TIME_ZONE_INFORMATION (172 bytes: bias +0, standard name +4, standard date +68, standard bias +84, daylight name +88, daylight date +152, daylight bias +168). Reads the zone from the console's settings (`sub_8229B440`), clears the daylight fields when it says there's no daylight saving, then returns 1 (standard time) or 2 (daylight time) by the two cutovers (`sub_8229B1E8`), 0 without dates, -1 when the settings can't be read (the last error set). The SDK's zone has no dates, so the game gets 0. Ours: `helpers::TimeZoneState`, the zone from `time_hooks::ReadTimeZoneSettings` (native, no guest call; it can't fail, so no -1); the same bytes and answer as the recompiled one on eleven made-up zones (northern, southern, absolute dates, invalid ones). |
| `sub_8229B1E8` | `GetCutoverTime` | Overridden | r3 = a time zone date (SYSTEMTIME; year 0 = a rule: `wDay` the week, 5 the last, `wDayOfWeek` the weekday), r4 = the cutover (out, FILETIME), r5 = now, r6 = from this year (low byte); returns 1 when found. An absolute date's time is stored even when it's past (0 returned). Ours: `helpers::CutoverTime`; 4,000 random cases the same as the recompiled one. |
| `sub_8229B680` | `SystemTimeToFileTime` | Overridden | r3 = SYSTEMTIME, r4 = FILETIME (out); returns 1, or 0 for an invalid date (`sub_82296E88` sets STATUS_INVALID_PARAMETER). Ours: `helpers::SystemTimeToFileTime`; the same as the recompiled one on 2,000 random dates in 1678-2261. Outside those years the SDK's `RtlTimeFieldsToTime` overflows `system_clock`'s nanoseconds and gives wrong times; ours gives the right ones. |
| `sub_8229B720` | `FileTimeToSystemTime` | Overridden | r3 = FILETIME, r4 = SYSTEMTIME (out); returns 1. Ours: `helpers::FileTimeToSystemTime`; the same on 2,000 random times in 1678-2261 (outside, the SDK's `RtlTimeToTimeFields` overflows, as above). |
| `sub_825B9A70` | `QueryPerformanceFrequency` | Overridden | r3 = 64-bit rate (out); returns 1. Ours stores 50,000,000 (`src/helpers/clock.h`), the rate the SDK's runtime gives the timebase recompiled `mftb` reads. |
| `sub_82296648` | `MultiByteToWideChar` | Overridden | r3 = code page, r5 = source, r6 = its length (-1: terminated, terminator counted), r7 = destination, r8 = its room in characters (0 to measure); returns the characters, 0 with error 122 (`sub_82296FD0`) when the room is short. UTF-8 (65001) goes to the game's converter `sub_82297340` (a guest call); other code pages widen each byte (the SDK's `RtlMultiByteToUnicodeN`). Ours: `src/hooks/strings.cpp`, `src/helpers/strings.cpp`; 3,000 random cases the same. Called once at boot, from `0x8214E44C`. |
| `sub_82296720` | `WideCharToMultiByte` | Overridden | The same layout as `MultiByteToWideChar`, room in bytes, r10 = "default used" (out, 0); characters above 255 become '?' (the SDK's `RtlUnicodeToMultiByteN`), UTF-8 through `sub_82297540`. Ours as above; 3,000 random cases the same. |
| `sub_82296870` | `swprintf` | Overridden | r3 = buffer, r4 = format, then the arguments (to `vswprintf`). One call site (`sub_8214F290`, returning to `0x8214F338`), with a Japanese "VS MODE" format at `0x82009218` that has no conversions; ours copies the format (`%%` made `%`) and logs an error at any other conversion. The same as the recompiled one on that format and 199 made-up ones. |
| `sub_822972D0` | | | OutputDebugStringA's sink: passes the text (`[r3+4]`, the ANSI_STRING's buffer) to `sub_82297DC0`. |
| `sub_82297DC0` | | | Empty (`blr`): the retail game's debug output goes nowhere. |
| `sub_82296E70` | `SetLastError` | Overridden | r3 = the error: stored in the current thread's last error, `[[r13+256]+352]` (r13 = the PCR, +256 its current thread), unless `[r13+336]` is set (probably: in a DPC). Ours: `last_error::Set` (`src/hooks/last_error.cpp`), a thin adapter for the recompiled callers; our adapters call it directly. 2,000 cases the same as the recompiled one (with `sub_82296FD0`). |
| `sub_82296FD0` | `SetLastError` | Overridden | Jumps to `sub_82296E70`. Ours: the same as `sub_82296E70`. |
| `sub_82296EC0` | `GetLastError` | Native | The thread's last error (`[[r13+256]+352]`), or 0 while `[r13+336]` is set. Called by `sub_82294ED8` after its XMsg call (Dropped, never runs), and through `sub_82295F18`. Ours (B7 loop, 2026-10-30, a ready group under the car models' `LoadSlot::Load`): `last_error::Get` (`src/hooks/last_error.cpp`, as `SetLastError`'s, no flag), reached by `sub_82295F18`'s adapter and `car_models::LoadSlotLoad`; its own adapter removed (its only caller in play is `sub_82295F18`'s, a temporary counter saw no call in an attract race). Harness `last_error` (64 cases, both entry points against this one; its register steps, r11 as the original leaves it, in the harness file).
| `sub_82294DA0` | `GlobalMemoryStatus` | Dropped | r3 = a MEMORYSTATUS (32 bytes) filled from `MmQueryStatistics`. From `sub_82106548`, `sub_82106618` and `sub_82107910` (25 calls in a session), each with a buffer in its frame that it never reads. Ours (`src/hooks/memory_status.cpp`): writes nothing. `BootData::Load`'s plain C++ (`src/data_load/boot.cpp`, 2026-10-30) leaves both its calls out, as `App::StartUp`'s does. |
| `sub_82295F18` | `GetLastError` | Overridden | Jumps to `sub_82296EC0`. Called after failed file calls (GetDiskFreeSpaceEx, XGetOverlappedResult, the C runtime's I/O), and on free's and realloc's failure paths (`heap.md`, never ran), and `LoadSlot::Load`'s (`car-models.md`) when its VirtualAlloc fails (the result not read). Ours: the same as `sub_82296EC0` (`last_error::Get`). |
| `sub_82296E88` | `SetLastErrorFromStatus` | Overridden | r3 = an NTSTATUS: `SetLastError(RtlNtStatusToDosError(r3))` (the same check of `[r13+336]`), returning the DOS error. Called after failed kernel calls (27 files). Ours: `last_error::SetFromStatus`, the mapping from the SDK's `xeRtlNtStatusToDosError` (C++, no guest call) until the import's last recompiled caller, `sub_822953E8`, is native and the table is ours. 1,000 statuses across the mapping's branches the same as the recompiled one. |
| `sub_82297340` | | Lifted | UTF-8 to UTF-16, for `MultiByteToWideChar`'s code page 65001: r3 = source, r4 = its length, r5 = destination, r6 = its room. Not read. Lifted by `lift.py` (2026-11-16, `src/lifted/batch_035.cpp`, `--native_lifted_035`; the rewiring's stage 4: called by address with no entry, on paths only the harnesses took). |
| `sub_82297540` | | Lifted | UTF-16 to UTF-8, for `WideCharToMultiByte`'s code page 65001; arguments as `sub_82297340`. Not read. Lifted by `lift.py` (2026-11-15, `src/lifted/batch_014.cpp`, `--native_lifted_014`). |
| `sub_82295E78` | `CreateEvent` | Lifted | r4 = manual reset, r5 = initial state, r6 = name (0 for none): `NtCreateEvent`, with `sub_822970A8`'s object attributes only for a name. None named in a boot and attract race. Threads and sync (core). Lifted by `lift.py` (2026-11-15, `src/lifted/batch_014.cpp`, `--native_lifted_014`). |
| `sub_825BA2B0` | `CreateTimer` | | `NtCreateTimer`, named the same way. Threads and sync (core). |
| `sub_82295500` | `Sleep` | Lifted | r3 = milliseconds (from `sub_8245D288`'s `Sleep(1000)`; not read). Lifted by `lift.py` (2026-11-15, `src/lifted/batch_014.cpp`, `--native_lifted_014`). |
| `sub_82482B18` | | Overridden | `src/hooks/video_mode.cpp`, without `XGetVideoMode` (it read only `is_widescreen`; ours is `display::kWidescreen`). Once at boot, from `sub_82483130` (`82483174`), r3 = an object (+56 the device). Stores the back buffer's size (`sub_8229B7B0`) as floats at +132/+136 and the display's aspect (16/9 or 4/3, the game's constants at `8204D300`/`8204D2FC`) over the back buffer's at +140 (1.0), makes a 12-byte index buffer (`sub_822A6968`, to +60, filled with 0-5 through `sub_822A6A18`/`sub_822A6A78`), a 120-byte vertex buffer (`sub_822A6830`, to +64) and a vertex declaration (`sub_822A8980` with `8264D550`, to +68), then returns the object's vtable +96 call (0), or `0x8007000E` if one couldn't be made. What the object is isn't known. |
| `sub_82483130` | | Lifted | Calls `sub_8229D7E0`, then `sub_82482B18` at boot. Not read. Lifted by `lift.py` (2026-11-15, `src/lifted/batch_017.cpp`, `--native_lifted_017`). |
| `sub_824846D8` | | | Vtable function (no direct callers), seen in play. Makes a vertex shader (`sub_822AA018`) and pixel shaders (`sub_822A9EE8`, twice) without compiling: probably where the game's precompiled shaders are made. Not read. |
| `sub_8248FBE0` | | | A method that isn't implemented: `DbgPrint` and `0x80004001` (E_NOTIMPL). No direct caller (a vtable). Never called in play (two attract races and two sessions the user played, 2026-10-21). |
| `sub_8229B7B0` | | | Copies four words of the device's presentation parameters (+13188 width, +13192 height, +13236, +13196) to r5. r3 device, r4 unused (0). From `sub_82482B18`. |
| `sub_820E42E8` | `Dash::PoseTachometer` | Overridden | `src/hooks/cockpit_dials.cpp` (`--native_cockpit_dials`; `docs/archived_docs/cockpit-dial-interpolation.md`). r3 = the dash, r4 = the car, r5 = the camera passes. Gets two angles from `sub_820D3740([dash + 2896], car, [dash])`: `a` the speedometer, `b` the tachometer. Each needle's world matrix is `(B * RotZ(angle)) * A * car + 16`, with A, B at dash + 32/+96 for `a` and + 272/+336 for `b`; drawn with `sub_820D06F0(dash + 496 / + 736, r5 + 144, world, 0, 0)`, both part `...06A0`. |
| `sub_820E45A8` | `Dash::PoseDials` | Overridden | Same file. r3 = the dash, r4 = the car, r5 = the camera passes. Seven needle slots k = 0-6, each drawn if `[[dash] + 8 + 12k]` and its model (`[dash + 1700]`, `1940`, `2660`, `2900`, `3620`, `3860`, `4100`) are set: stores `[dash + 5296 + 4k]` into the model + 48, angle `sub_820D3688([dash + 5328 + 4k], [[dash] + 12 + 12k], car)`, world `(B * RotZ(angle)) * A * car + 16` with A at dash + 32 + 240k and B 64 bytes on, drawn with `sub_820D06F0` (dash + 2176, 2416, 3136, 3376, 4336, 4576, 4816). In mode 5 (`[dash + 4]`) slot 1 is the turbo gauge: `[dash + 5324]` into the model, angle from car + 704: above 0, `[0x820062E0]` times it, capped at `[0x820062E0]` above 1; below the double at `0x820062D8`, `[0x820062D0]`; else value * `[0x820062CC]` * `[0x820062D0]`. B is A's inverse (seen in one car's slots 4-6, logged with `--log_cockpit_needles`), so a needle model is placed on the dash at rest and turns about A's local z axis through A's origin; A's z row is square to the dial and points at the driver. In the car driven 2026-12-12, slots 4-6 are the gauge pod's three needles (A turned 100°, 110° and 120° about y, the pivots on their dials' planes); their model's shaft rises from 0 at its root, beside the cap, to ~0.3 mm at the tip, so the root grazes the dial and flickers as the needle jitters at idle (the original's own, seen in 360 footage). `--lift_pod_needles` (on) draws slots 4-6 0.3 mm along A's z after `--check_native_cockpit_dials`' comparison. |
| `sub_820D3688` | `Dial::Angle` | Native | `DialAngle` in `src/hooks/cockpit_dials.cpp`, called by the native `sub_820E45A8` (its only caller; the translated one runs only with `--native_cockpit_dials=false` or for `--check_native_cockpit_dials`). r3 = range, r4 = gauge (0-3: car + 704, 712, 716, 720), r5 = the car; returns f1, no state. `[0x82000A34]` with no range. Else from = range + 0, to = + 4, angles + 8, + 12: below from the first angle, above to the second, between `(v - from) / (to - from) * (a1 - a0)` (without `+ a0`, the game's own), all times `[0x82002948]`. |
| `sub_820D3740` | `Dial::TachometerAngles` | Native | `TachAngles` in `src/hooks/cockpit_dials.cpp`, called by the native `sub_820E42E8` (its only caller; the translated one runs only with `--native_cockpit_dials=false` or for `--check_native_cockpit_dials`). r3 = table, r4 = the car, r5 = [dash], r6 = &a, r7 = &b; no state. `a` from car + 696: `[0x82000A34]` below it; up to from (table + 0, or + 8 when `[[dash]]` isn't 0) value / from * table[16]; up to to (+ 4 or + 12) linear to table[20]; above, table[20]. `b` from car + 700: table[28] below table[24], linear over table[24..36] then table[32..44], clamped at table[44]. |
| `sub_822AD298` | `Device::Init` | Overridden | `src/hooks/graphics_device.cpp`, without its kernel video calls. r3 device, r4 parameters. Once at boot, from `sub_8229DB38`. `sub_822AD228`, two critical sections (+13548, +13576), stores the device in `VdGlobalDevice` (`820007B0`), the console's video flags into +15164 (`00040000`, `helpers::kVideoFlags`, in place of `ExGetXConfigSetting(3, 10)`, B5), `Device::SetUpRing` (r4 + 72), the worker threads (`sub_822B6D70`), `sub_822AC2A0`, `Device::SetUpDisplay`, `sub_822ACB90` (`Device::SetDefaultState`'s plain C++ with `--native_device_state`, `device-state.md`, since 2026-10-24), ends the command segment, the counter's rate and period as floats (+20040, +20044), debug callbacks (`sub_822B1E70`), `sub_822A3B90`, and `sub_822B43C0`; failures printed through `sub_822AC530`. Returns 1, or 0. Left out: `Device::InitEngines`, `RetrainEdram`, `VdIsHSIOTrainingSucceeded` (the "training failed" flag at `829537BC` stays 0), and handing +15168/+15172/+20024/+20028 to the kernel's debug monitor data (`820007F0`, which points to 0 without a debugger). Needed to draw: it creates the device (command buffer, surfaces, the worker threads). |
| `sub_822AD228` | | Lifted | From `Device::Init`: device +52 = 1, +10752 from `82638ED0`, +10760 from `sub_825B9A60` (not read), +15176 = `sub_822976F8(4800, B5800000)`; returns 0 if that failed. Not read in detail. Lifted by `lift.py` (2026-11-15, `src/lifted/batch_014.cpp`, `--native_lifted_014`). |
| `sub_822AD190` | `Device::InitEngines` | Dropped | Left out by native `Device::Init`, its only caller. It only made `VdInitializeEngines` (twice, with a `VdShutdownEngines` between; the PFP and ME microcode at `82016148` and `820165C8`, callback `sub_822ACB48`), `ExRegisterTitleTerminateNotification(82639098, 1)` and `VdSetGraphicsInterruptCallback(sub_8229DEA0, device)` calls, which the SDK ignores without a GPU plugin. |
| `sub_822ACB48` | | | The callback given to `VdInitializeEngines`: writes GPU registers `7FC83214` = 7 and `7FC83408` = 2048. The SDK never calls it. Not needed to draw: never called (attract race and play). |
| `sub_822ACB68` | | Lifted | `ExRegisterTitleTerminateNotification(r3, 0)` and `VdShutdownEngines`. No callers in code: probably the terminate notification's routine (`82639098`), its address only in the image's data. Never called in an attract race. Not needed to draw: never called (attract race and play). Lifted by `lift.py` (2026-11-15, `src/lifted/batch_014.cpp`, `--native_lifted_014`). |
| `sub_8229F280` | `Device::SetUpRing` | Overridden | Same file. r3 device, r4 parameters (+4 ring size, +8 a ring, +12 command buffer size, +16 a command buffer, +20 segments; 0 only frees). Waits (`sub_8229F1B0`), frees the old buffers, allocates any ring or command buffer not given (the game gives both), the progress block (96 bytes, +10768) and the callback block (32 bytes, +10772), sets the ring's (+13496..) and command buffer's (+13504..) fields and the segment (+40, +44, +48), and writes the scratch registers' set-up into the command buffer (`sub_8229F0E0` after it). Returns 0, or `8007000E`. Left out: `VdInitializeRingBuffer`, `VdEnableRingBufferRPtrWriteBack`, `VdSetSystemCommandBufferGpuIdentifierAddress`, `VdVerifyMEInitCommand` (imported as `KiApcNormalRoutineNop`), `MmGetPhysicalAddress`, and ME_INIT written into the primary ring (`sub_8229DD70`), which nothing reads. Needed to draw: the command buffer, progress block (the fences our kick writes) and callback block (the scratch set-up our kick uses for the boot callback). |
| `sub_822ACE00` | `Device::SetUpDisplay` | Overridden | Same file. r3 device, r4 parameters (+0 width, +4 height, +8 render target format, +16 passed to both surfaces, +36 non-zero for a depth surface, +40 its format, +56 and +60 non-zero to skip the render target and the front buffer (the game sets +60), +64 front buffer format, +68 display format, +96 the scaler's). The display mode is ours (`src/display/display.h`, 1280x720) into +19988..+20000 instead of `VdQueryVideoMode`; creates the render target (`sub_822A5E28`, set with `sub_822A3D30`) and depth surface (set with `sub_822A4060`; both through their plain C++ with `--native_device_state`, `device-state.md`, since 2026-10-24); copies the parameters to +13188 (124 bytes); the scaler's parameters (`sub_822B42D0`); sets +10809 bit 4 (display mode to set at the next Swap). Returns 1, or 0. Once at boot. Needed to draw. |
| `sub_822AD0B0` | `Device::SetDisplayMode` | Overridden | Same file. r3 device, r4 parameters, r5 set. Runs the default gamma ramp through the display's gamma (`sub_822B0E08` → `sub_822A3A20`, `Device::SetGammaRamp`'s plain C++ with `--native_device_state` since 2026-10-24, `device-state.md`; or for formats 7 and 54 `sub_822B0E60` → `sub_822A3AA8`), and puts our display size in +19988..+20000 (format 0, as the SDK's answer gave). Left out: `VdSetDisplayMode` and `VdGetCurrentDisplayInformation`. Once, from the first Swap. Not needed to draw, but kept for the gamma ramps (kept native for `--xbox_gamma`). |
| `sub_822B0910` | `ComputeGammaRamp` | Overridden | Plain C++ (`src/display/gamma.cpp`) behind an adapter (`src/hooks/gamma.cpp`); checked by the `gamma` harness. r3 out, r4 in (three channels of 256 16-bit values; may be the same), r5 inverse. A 1024-entry 10-bit curve from the display's gamma (1 sRGB, 2 BT.709, 3 power; ours: 2), then `out = curve[in >> 6] << 6`. With r5 = 0 the ramp's values are decoded from sRGB first; with r5 ≠ 0 the display's curve is inverted and the result encoded to sRGB. The tables `--xbox_gamma` copied. Once at boot, from `sub_822A3A20`. Not needed to draw today (`--xbox_gamma` uses fixed tables captured from the game), but kept native so it can follow the game's ramp later. |
| `sub_822B0AB0` | `ComputeGammaRampPwl` | Overridden | Same files. The same curve for a 128-entry piecewise-linear ramp (three channels of (base, delta) pairs): base `curve[base >> 6] << 6`, delta `(curve[min(base>>6 + delta>>6, 1023)] − curve[base >> 6]) << 6`, wrapped to 16 bits. Never called in play. Not needed to draw today (`--xbox_gamma` uses fixed tables captured from the game), but kept native so it can follow the game's ramp later. |
| `sub_822B07B0` | `SrgbCurve` | Native | `display::Srgb` (`src/display/gamma.cpp`). f1 x, r4 to linear; returns f1 (float). To linear: x > 0.04045 → ((x + 0.055) × (1/1.055))^2.4, else x / 12.92; from linear: x > 0.0031308 → 1.055 × x^(1/2.4) − 0.055 (fused), else x × 12.92. Called only by the two gamma ramps, now native. Its dispatch table entry (calls by address, which only the harnesses made) is `lift.py`'s translation (2026-11-16, `src/lifted/batch_035.cpp`). |
| `sub_822B0860` | `Bt709Curve` | Native | `display::Bt709`, same file. To linear: x ≥ 0.0812 → ((x + 0.099) × (1/1.099))^(1/0.45), else x / 4.5; from linear: x ≥ 0.018 → 1.099 × x^0.45 − 0.099 (fused), else x × 4.5. Called only by the two gamma ramps, now native. Its dispatch table entry (calls by address, which only the harnesses made) is `lift.py`'s translation (2026-11-16, `src/lifted/batch_035.cpp`). |
| `sub_822A3AA8` | | Lifted | Calls `ComputeGammaRampPwl`; from `Device::SetDisplayMode` for formats 7 and 54. Not read. Lifted by `lift.py` (2026-11-15, `src/lifted/batch_014.cpp`, `--native_lifted_014`). |
| `sub_822B0E08` | | Lifted | Fill a ramp (r3, r4 = 0) before `Device::SetDisplayMode` runs it through the gamma functions; also called by `sub_822A05A8`. Probably the default (identity) ramps. Not read. Lifted by `lift.py` (2026-11-15, `src/lifted/batch_014.cpp`, `--native_lifted_014`). |
| `sub_822B0E60` | | Lifted | Fill a ramp (r3, r4 = 0) before `Device::SetDisplayMode` runs it through the gamma functions; also called by `sub_822A05A8`. Probably the default (identity) ramps. Not read. Lifted by `lift.py` (2026-11-15, `src/lifted/batch_014.cpp`, `--native_lifted_014`). |
| `sub_822A08A0` | `Device::Swap` | Overridden | `src/hooks/graphics_device.cpp`, without its kernel video calls. r3 device, r4 the front buffer (a texture header), r5 parameters; r3 returned as `sub_822A3B90` leaves it (`FrameDriver::Present` and `sub_8209ACB8` ignore it, `sub_822A0E50` returns it). Once a frame, only from `FrameDriver::Present` (`sub_8258DC58`, `8258DCA4`) in play; also from `sub_822A0E50` (r5 = device +13284), the tiling worker `sub_822B69A8` (r4 = device +13444, never: needs +10810 bit 2) and `sub_8209ACB8` (r5 0). Kept: the header's 52 bytes copied to +13444 (the game's memcpy); `Device::SetDisplayMode` with +10809 bit 4 (first Swap), then the bit cleared; with +10810 bit 5 (first Swap) +13312 (56 bytes) and the bit cleared; +10811 bit 7 cleared; ends the segment (`sub_8229EF48`), `sub_8229EC00(device, +13512 >> 2)`, clears +10809 bit 5, fences +13540 (the position before the segment end) and +13544 (old +13540), `sub_822A3B90(device, 0)`. Left out (each step in "Swap, step by step" under B3 in `docs/archived_docs/rexglue-removal.md`): the timestamps `sub_822B1F68` (+20080, never), the segment end with `829537C0` (never), the capture check `sub_822B5C58`, `VdGetSystemCommandBuffer` and `VdSwap` with their 64 words (`sub_8229F148`; +20120, +20432), `sub_822B42D0` when r5 differs from +13284 (never), `Device::SetUpScaler` and its 10 words, `sub_822A05A8` (never), register `0x1844` and +20004 (every Swap), the `7FC86110` write (+10809 bit 1, never), REG_RMW, `VdPersistDisplay` and `MmFreePhysicalMemory` (first Swap), `RetrainEdram` and the frame statistics `sub_822B20D8`. Checked against the recompiled Swap: the same fields but +20004, +20024 and +20028, and one segment fewer at the first Swap (the gamma ramp's packets fit without `VdSwap`'s words). |
| `sub_822B2388` | `RetrainEdram` | Dropped | `src/hooks/graphics_drops.cpp`: returns 1 (Swap ignores it). r3 device, r4 and r5 (0, 0 from Swap; 1, 1 from `Device::Init`, which no longer calls it). Under a critical section, `VdRetrainEDRAMWorker` (if r5), then `VdRetrainEDRAM` in a loop writing into the command buffer while it returns non-zero; the SDK returns 0, so it only took and released the lock. Once a frame. |
| `sub_8229B848` | `Device::SetClockGating` | | r3 device, r4 on. If changed: waits, `VdEnableDisableClockGating`, and when off two REG_RMW packets (registers 129, 130, from `829537E4` and `829537E8`); +10810 bit 1. From `sub_822B1788` and `sub_822B20D8`. Never called in an attract race. Not needed to draw: never called (attract race and play). |
| `sub_822B2470` | `ComputeScalerRect` | Dropped | r3 device, r4 and r5 front buffer size, r6 parameters, r7 output (56 bytes). The scaler's rectangle and output height (`VdQueryVideoFlags`). Twice at boot. No longer called: their only callers (`sub_822B2610`, `sub_822B3FE0`) are dropped. |
| `sub_822B2610` | | Dropped | Same file: returns 0, as the SDK's `VdCallGraphicsNotificationRoutines` did (its caller `sub_822B4250` passes it on, and that caller's callers ignore it). It passed the front buffer and display sizes to that call after `sub_822B2470`. Once at boot. |
| `sub_822B3A78` | | Dropped | The scaler's filters (`VdQueryVideoMode`, `sub_822B3798` twice). Not read in detail. Once at boot, from `sub_822B3FE0`. No longer called: their only callers (`sub_822B2610`, `sub_822B3FE0`) are dropped. |
| `sub_822B3FE0` | `Device::SetUpScaler` | Dropped | Same file: does nothing (Swap ignores the return). The 360's output scaler: `sub_822B2470`, `sub_822B3A78`, `RtlFillMemoryUlong`, then the scaler's command buffer (`VdInitializeScalerCommandBuffer`, NOPs from the SDK) and display register packets written into the command buffer, which our renderer doesn't read. Once at boot, from Swap. |
| `sub_822B4F10` | | Lifted | Writes a file with a 2048-byte header (display information, gamma ramp; `sub_82295D50`, `sub_82294E20`), deletes a symbolic link. Probably a debug capture. From `sub_822B58F0`, `sub_822B5C58`, `sub_822ACFB8` and `sub_822B58C0`. Never called in an attract race. Not read in detail. Not needed to draw: never called (attract race and play). Lifted by `lift.py` (2026-11-15, `src/lifted/batch_015.cpp`, `--native_lifted_015`). |
| `sub_822B8230` | | | The shader build that `sub_822B8868` wraps: r3-r10 its arguments; r3 < 0 for a failure. No longer called with `--use_hardcoded_shaders` (`sub_822B8F10`). Not read. |
| `sub_822B8D28` | | | Calls `sub_822B8868`, and again with r6 bit 2 set when the first returns `88760B6C` and bit 2 wasn't set. No longer called with `--use_hardcoded_shaders` (`sub_822B8F10`). Not read in detail. |
| `sub_822B8DA0` | | | Probably D3DXCompileShader's body (`sub_822B8F10` passes its arguments on): a profile not starting with `v` or `p` sets flag `0x10000`; calls `sub_822B8D28`, then hands back the outputs, releasing the ones not asked for through their vtables. No longer called with `--use_hardcoded_shaders` (`sub_822B8F10`). Not read in detail. |
| `sub_822B8F10` | `D3DXCompileShader` | Overridden | `src/hooks/shader_compiles.cpp` (`--use_hardcoded_shaders`, on): the stored shader for the source, length and profile (`src/graphics/hardcoded_shaders.h`, `compiled_shaders.h`; made by `tools/compiled_shaders.py` from `--dump_shader_compiles`, which compiles and dumps instead) in a buffer from `D3DXCreateBuffer` (`sub_822BE450`); no error buffer or constant table (0 in their outputs); r3 0. Harness `hardcoded_shaders`: 11 of 12 the same as a live compile, the HSV gradient's (`82071528`) constants in another order when compiled during a race (expected to differ). The font drew right in the user's session (2026-10-25). The D3DX HLSL compiler's entry, linked into the game: r3 the source, r4 its length, r5 the defines, r6 the include handler, r7 the entry point (`main`), r8 the profile (`vs_3_0`, `ps_3_0`, `ps_2_0`), r9 the flags, r10 and the caller's stack words +84 and +92 the outputs (the shader buffer, the errors, the constant table). 14 calls at boot of 12 sources: `PrimitiveDrawer::Init` `sub_825A1438` (7), `Font::CreateShaders` `sub_821088B8` (5), `sub_8209BE88` (2, the same as two of the drawer's); no defines, include handler or flags; no constant table asked for; the only error text the "unused inputs" warning (four of the drawer's, printed through `OutputDebugStringA`, dropped). The sources are HLSL text in the image (textured and plain colored quads, the font's one-channel alpha, a pass-through vertex shader with a WVP matrix, a depth view `(texel.r - 0.1) / 3000`, an HSV gradient). The game's own shaders don't come through here (`sub_824846D8`). |
| `sub_822BA5A0` | | | Probably the HLSL preprocessor's directive reader: branches on the directive's first letter (`d`, `e`, `i`, `l`, `p`, `u`: define, else/endif, if/include, line, pragma, undef). No longer called with `--use_hardcoded_shaders` (`sub_822B8F10`). Not read in detail. |
| `sub_822BE278` | `D3DXBuffer::Release` (probably) | Lifted | Vtable `0x82019DC0` slot 2: decrements the count at +4 and, when it was 1, calls slot 5 with r4 = 1 (the deleting destructor, `sub_822BE3E8`); returns the new count. Still runs: `D3DXCompileShader`'s override (`sub_822B8F10`) makes its buffers with `D3DXCreateBuffer` (`sub_822BE450`). Seen in play. Lifted by `lift.py` (2026-11-16, `src/lifted/batch_034.cpp`, `--native_lifted_034`; the rewiring's stage 4: reached by address with no entry). |
| `sub_822BE2D0` | | Lifted | Vtable `0x82019DC0` slot 6: allocates r4 bytes (`XMemAlloc`, `sub_822976F8`, attributes `0x24810000`) into +12 and puts the size at +8; returns `0x8007000E` when the allocation fails, else 0. From `D3DXCreateBuffer` (`sub_822BE450`). Seen in play. Lifted by `lift.py` (2026-11-16, `src/lifted/batch_034.cpp`, `--native_lifted_034`; the rewiring's stage 4: reached by address with no entry). |
| `sub_822BE3E8` | `D3DXBuffer::~D3DXBuffer` | Lifted | Vtable `0x82019DC0` slot 5: frees the data (+12, `XMemFree`), and the object when r4 bit 0 is set. Lifted by `lift.py` (2026-11-16, `src/lifted/batch_034.cpp`, `--native_lifted_034`; the rewiring's stage 4: reached by address with no entry). |
| `sub_822BE450` | `D3DXCreateBuffer` | Lifted | r3 the size, r4 where the buffer goes. A 16-byte object (`XMemAlloc`): +0 the vtable `0x82019DC0`, +4 the reference count (1), +8 the size, +12 the data, allocated through vtable slot 6 (`sub_822BE2D0`); on failure releases it through slot 5 and returns the error (`0x8876086C` for a null r4). Called by `sub_822B8F10` for its shader buffers, and by the compiler. Not read in detail. Lifted by `lift.py` (2026-11-16, `src/lifted/batch_034.cpp`, `--native_lifted_034`; the rewiring's stage 4: reached by address with no entry). |
| `sub_825DA090` | | Lifted | A static initializer (from the C runtime's start-up): `sub_82411640(0x82954DD4, 109)`. That global is read only by D3DX functions that never ran (`sub_82372790`, `sub_823B7388` and others). Seen in play. Lifted by `lift.py` (2026-11-15, `src/lifted/batch_026.cpp`, `--native_lifted_026`). |
| `sub_825DA0A0` | | Lifted | A static initializer: `sub_8240FBA0(0x82954DF8, 0x82954DD4)`. That global is read only by D3DX functions that never ran (`sub_82393008`, `sub_823964E0`). Seen in play. Lifted by `lift.py` (2026-11-15, `src/lifted/batch_000.cpp`, `--native_lifted_000`). |
| `sub_82411640` | | Lifted | In D3DX: clears 36 bytes at r3 and puts r4 into +8's bits 7-13, setting bit `0x00400000`. From `sub_825DA090` only. Seen in play. Lifted by `lift.py` (2026-11-15, `src/lifted/batch_015.cpp`, `--native_lifted_015`). |
| `sub_8240FBA0` | | Lifted | In D3DX: clears 20 bytes at r3, links r3 and r4 (r3+16 = r4, r4+4 = r3) and sets +0's top bit. From `sub_825DA0A0` only. Seen in play. Lifted by `lift.py` (2026-11-15, `src/lifted/batch_015.cpp`, `--native_lifted_015`). |
| `sub_822BC8A8` | | | The HLSL compiler's grammar actions (a switch on r4, 46 rules): one calls `sub_822BC588` (`#include`). No longer called with `--use_hardcoded_shaders` (`sub_822B8F10`). Not read in detail. |
| `sub_822A0688` | | | Reads GPU registers at `7FC8xxxx`. No callers in code. Not read. Never called (attract races and play, 2026-10-20, a counter). |
| `sub_822AD500` | `Device::Release` | Lifted | r3 device. Waits, frees, `sub_822ACFB8`, `sub_822B58C0`, clears the interrupt callback, `sub_8229F280(device, 0)`, unregisters the terminate notification, `VdShutdownEngines`. From `sub_8229D978`. Never called in an attract race. Not needed to draw: never called (attract race and play). Lifted by `lift.py` (2026-11-15, `src/lifted/batch_014.cpp`, `--native_lifted_014`). |
| `sub_8229DB38` | | Lifted | Probably Direct3D's CreateDevice: r3 0, r4 1, r5 0, r6 0, r7 the presentation parameters, r8 where the device goes; calls `Device::Init`; returns a negative value on failure. From the display set-up `sub_8258D568` (`8258D6C8`), once at boot. Not read in detail. Lifted by `lift.py` (2026-11-15, `src/lifted/batch_014.cpp`, `--native_lifted_014`). |
| `sub_8229DA20` | | Lifted | Stores r4 at device +15144: the callback the interrupt handler `sub_8229DEA0` calls on vblanks. From the display set-up with `sub_8258D4D8`. Lifted by `lift.py` (2026-11-15, `src/lifted/batch_014.cpp`, `--native_lifted_014`). |
| `sub_8229D978` | | Lifted | Calls `Device::Release`. Called by `sub_8229DB38`, `sub_824829A0`, `sub_82491758`, `sub_82491A00`, `sub_8258DBA8`. Probably the device's reference count drop. Not read. Lifted by `lift.py` (2026-11-15, `src/lifted/batch_014.cpp`, `--native_lifted_014`). |
| `sub_822AC2A0` | | Lifted | From `Device::Init` (r3 device); writes into the command buffer (ends the segment through `sub_8229EF48`). Not read. Lifted by `lift.py` (2026-11-15, `src/lifted/batch_014.cpp`, `--native_lifted_014`). |
| `sub_822B43C0` | | Lifted | From `Device::Init` (r3 device); a 0 return makes it print a warning (the string at `82014180`). Not read. Lifted by `lift.py` (2026-11-15, `src/lifted/batch_000.cpp`, `--native_lifted_000`). |
| `sub_822B1E70` | | Lifted | From `Device::Init` (no arguments): passes two callbacks (28: `822B1AC8`; 47: a block holding 2 and `822B1CB0`) to a function from the kernel variable at `820007B4`, or from the debug monitor data (`820007F0`, +24) if that's set (it points to 0 without a debugger), and clears the global at `82953D14`. Not read in detail. Lifted by `lift.py` (2026-11-15, `src/lifted/batch_014.cpp`, `--native_lifted_014`). |
| `sub_822AC530` | | Lifted | The library's debug print (r3 a format): `_vsnprintf` into a 260-byte buffer, then `DbgPrint` (see B6). From `Device::Init`'s failures (ours too), `sub_8229DEA0`, `sub_822AC5B8`, the "GPU hung" handler `sub_822ACAA8`, the capture `sub_822B1788` (Dropped) and mounting `sub_822B58F0` (never called). Never called in play (two attract races and two sessions the user played, 2026-10-21). Lifted by `lift.py` (2026-11-15, `src/lifted/batch_014.cpp`, `--native_lifted_014`). |
| `sub_825B9A60` | | Overridden | The current thread's id (r13 +256's +332). Leaf. From `sub_822AD228` (its result goes to device +10760; in play +10760 reads 0, the main thread 3), `Resource::Lock` (whose native code leaves it out with the packet it picks a path for: Dropped, `graphics-resources.md`) and `XACTEngine::CheckNotInCallback` (`xact.md`). Native in `src/graphics/video_output.cpp` (`CurrentThreadId`, `--native_video_output`, harness `video_output`): the thread object's +0x14C (+332) on our threads (every thread running game code since E1); 0, logged once, on any other thread (the SDK's `XThread::GetCurrentThreadId` before E2); called directly by `Device::AcquireThreadOwnership`'s plain C++ (`video-output.md`). The adapter stays (`sub_822AD228` and XACT are recompiled). |
| `sub_822B42D0` | | Lifted | The scaler's parameters: r3 device, r4 them (presentation parameters +96); calls `sub_822B2598`, then `sub_822B4250` (which sets +10810 bit 5, the scaler set up at the next Swap). From `Device::SetUpDisplay`; from Swap only when r5 differs from +13284 (never). Not read in detail. Lifted by `lift.py` (2026-11-15, `src/lifted/batch_015.cpp`, `--native_lifted_015`). |
| `sub_822B4250` | | Lifted | Copies 56 bytes (probably the scaler's parameters into the device) and calls `sub_822B2610` (Dropped), returning what it returns. Not read in detail. Lifted by `lift.py` (2026-11-15, `src/lifted/batch_015.cpp`, `--native_lifted_015`). |
| `sub_822B2598` | | Lifted | From `sub_822B42D0`. Not read. Lifted by `lift.py` (2026-11-15, `src/lifted/batch_015.cpp`, `--native_lifted_015`). |
| `sub_822B3798` | | | From `sub_822B3A78` (twice): the scaler's filters. Not read. |
| `sub_822B0760` | | Native | One piecewise-linear gamma ramp entry (r3 out, r4 in, r5 the curve), from `sub_822B0AB0`: base `curve[in.base >> 6] << 6`, delta the curve's rise to `min(base>>6 + delta>>6, 1023)` `<< 6`. `display::ApplyGammaCurve` does it natively; no longer called. |
| `sub_822B0D18` | | Lifted | Called by `sub_822A3A20` and `sub_822A3AA8` after their gamma ramp. Not read. Lifted by `lift.py` (2026-11-15, `src/lifted/batch_014.cpp`, `--native_lifted_014`). |
| `sub_822A05A8` | | | r3 device, r4 front buffer format, r5 a ramp (or 0). The display's gamma packets: REG_RMW on `0x1841` (bit 8 for format `28280136`), register `0x1930` (3 for that format, else 0), then the ramp (the default from `sub_822B0E08`/`sub_822B0E60` when r5 is 0) through `sub_822B0D18` or `sub_822B0C38`. Only from Swap, with +10811 bit 7, which no code sets: never called. Not needed to draw: display registers. The native Swap leaves the call out: no callers left. |
| `sub_822B5C58` | | Dropped | The capture check: r3 device, r4 the front buffer. With the byte at `82953E1C` set: tail-calls `sub_822B5208` (device +20424 bit 3) or the mounting `sub_822B58F0`; else `sub_822B4F10` with bit 3; else returns. No code writes either (0 in play), so it returns. Was called once a frame, only from Swap. The native Swap leaves the call out (before that, skipped behind a temporary switch: nothing changed). |
| `sub_822ACFB8` | | Lifted | From `Device::Release` (never called); both reach `sub_822B4F10`. Not read. Lifted by `lift.py` (2026-11-15, `src/lifted/batch_014.cpp`, `--native_lifted_014`). |
| `sub_822B58C0` | | Lifted | From `Device::Release` (never called); both reach `sub_822B4F10`. Not read. Lifted by `lift.py` (2026-11-15, `src/lifted/batch_015.cpp`, `--native_lifted_015`). |
| `sub_822B1788` | | Dropped | The capture's state machine (`82953D10`, states 11-17: `sub_825B9AA8`/`sub_825B9B30`, `sub_822B1718`, the full wait, the +19980 object released, clock gating, messages through `sub_822AC530`). Otherwise hands the frame count (+20024) to the debugger through `820007B4`/`820007F0` (none). State 0 in play, so nothing. Only from `sub_822B20D8` (Dropped), so no longer called. Not read in detail. |
| `sub_822A0718` | | Lifted | Before every Swap, from `VideoOutput::WaitForVblank` (and the movies' `sub_822A0E50`, the tiling worker, `sub_8209ACB8`). r3 device. If +13240 isn't `80000000` and +13476 (the header copied by Swap) holds an address: `sub_822B1FF8(device, 1)`, scratch register 1 = 1 (our kick writes it back to callback block +4), WAIT_REG_MEMs on that word around `sub_8229E9D0` (from +13240 and +11596). Probably the GPU's wait for the vblank interval. Sets +10809 bit 5, which Swap clears. Not read in detail. Lifted by `lift.py` (2026-11-15, `src/lifted/batch_014.cpp`, `--native_lifted_014`). |
| `sub_822B1F68` | | | GPU timestamp: r3 device, r4 an address (progress block +64..+92). Writes EVENT_WRITE_SHD with initiator `80000003` (bit 31: the GPU's swap counter), that address and `DEADBEEF`. Only from Swap, with +20080 set by the debugger (never). The native Swap leaves the call out: no callers left. |
| `sub_822B1CB0` | | Lifted | The library's debugger command handler (r3 command, r4 argument; the device from `VdGlobalDevice`): 0 and 16 turn statistics off, 17 on (with 6: +20080 = 1, the GPU timestamps), 34 stores +20124, others query `sub_822B1088`. No callers in code: handed to the debug monitor by `sub_822B1E70`, which doesn't happen without a debugger. Lifted by `lift.py` (2026-11-15, `src/lifted/batch_014.cpp`, `--native_lifted_014`). |
| `sub_822B1088` | | Lifted | Statistics query for the debugger: r3 device, r4 0-17; floats from +20024, +20028, +20040, +20064, +20068, +20120 and the performance counters (`sub_822B0F70`). Only from `sub_822B1CB0`. Not read in detail. Lifted by `lift.py` (2026-11-15, `src/lifted/batch_014.cpp`, `--native_lifted_014`). |
| `sub_822B0F70` | | Lifted | Samples the GPU performance counters (+20100, +20108, +20112, `sub_8229BFD0`, `sub_8229D688`; +20104 0 → 1 starts them) once per frame count (+20116). Only from `sub_822B1088` (the debugger). Not read in detail. Lifted by `lift.py` (2026-11-15, `src/lifted/batch_014.cpp`, `--native_lifted_014`). |
| `sub_822B1FF8` | | Lifted | With +20104 = 2 (performance counters on; never without a debugger): command buffer packets for the next counter sample. From `sub_822A0718`. Not read in detail. Lifted by `lift.py` (2026-11-15, `src/lifted/batch_014.cpp`, `--native_lifted_014`). |
| `sub_822B1718` | | | Capture: the full wait, then an object from `sub_822B7AF8` stored in +19980, given the progress block's physical address. From `sub_822B1788` (states 13-15). Not read in detail. |
| `sub_822B1AC8` | | Lifted | Two `sprintf` calls, `sub_822B43E8` and one indirect call; no direct caller (through a pointer). Never called in play (two attract races and two sessions the user played, 2026-10-21). Not read. Lifted by `lift.py` (2026-11-15, `src/lifted/batch_014.cpp`, `--native_lifted_014`). |
| `sub_822B5208` | | | From `sub_822B5C58` (capture, device +20424 bit 3; never), its only caller, now Dropped: no callers left. Reserves words with `sub_8229F148`. Not read. |
| `sub_822A0E50` | | | Movies (per Swap's callers): `sub_822A0718`, `sub_822A3450`, then Swap with +13428 and +13284. Never seen calling Swap. Not read in detail. |
| `sub_8209ACB8` | | Lifted | Calls `sub_822A0718`, `sub_8258D4A8`, then Swap (its result as the front buffer, r5 0). No direct callers. Not read in detail. Lifted by `lift.py` (2026-11-15, `src/lifted/batch_002.cpp`, `--native_lifted_002`). |
| `sub_822ACAA8` | | Lifted | The library's "GPU hung" handler: after a wait times out, sets +10809 bit 1 and the progress to position − 2; reads +20024; calls `sub_822AC918`, which reads and writes GPU registers. Never called (attract race and play, 2026-10-20): our kick completes every wait. Not read in detail. Lifted by `lift.py` (2026-11-15, `src/lifted/batch_014.cpp`, `--native_lifted_014`). |
| `sub_822AC918` | | Lifted | From the "GPU hung" handler `sub_822ACAA8`: reads and writes GPU registers (1488, 3878, 1403, ...) through `sub_822AC590` and `sub_822AC5A0` (or a function given in r5); probably a dump of the GPU's state for a debugger. Never called (attract race and play). Not read in detail. Lifted by `lift.py` (2026-11-15, `src/lifted/batch_014.cpp`, `--native_lifted_014`). |
| `sub_822AC590` | | Lifted | Reads GPU register r3 (`7FC80000` + 4·r3) with a plain load, so not through any MMIO handler. Only through a pointer in `sub_822AC918`. Never called (attract race and play). Lifted by `lift.py` (2026-11-15, `src/lifted/batch_014.cpp`, `--native_lifted_014`). |
| `sub_822AC5A0` | | | Writes GPU register r3 = r4 (`7FC80000` + 4·r3). Only through a pointer in `sub_822AC918`. Never called (attract race and play). |
| `sub_822AC638` | | Lifted | Formats with `sprintf`. Only from `sub_822AC918` (the "GPU hung" dump, never called). Never called in play (two attract races and two sessions the user played, 2026-10-21). Not read. Lifted by `lift.py` (2026-11-15, `src/lifted/batch_014.cpp`, `--native_lifted_014`). |
| `sub_8229B930` | | | GPU performance counters, from `sub_822B20D8` while +20104 is 1 or 2 (never without a debugger); `sub_8229B9C8` and `sub_8229BFE8` reserve words with `sub_8229F148`. Not read. |
| `sub_8229B9C8` | | | GPU performance counters, from `sub_822B20D8` while +20104 is 1 or 2 (never without a debugger); `sub_8229B9C8` and `sub_8229BFE8` reserve words with `sub_8229F148`. Not read. |
| `sub_8229BFE8` | | | GPU performance counters, from `sub_822B20D8` while +20104 is 1 or 2 (never without a debugger); `sub_8229B9C8` and `sub_8229BFE8` reserve words with `sub_8229F148`. Not read. |
| `sub_825BE708` | `DrawIndexedVertices` | Overridden | r3 the device, r4 the primitive type, r5 the base vertex, r6 the start index, r7 the index count. The original writes the dirty state's packets (five masks at device +0 to +32) and DRAW_INDX. An entry in `src/hooks/replay_commands.cpp` (`native::DrawPackets_IndexedDraw`, `src/hooks/draw_packets.cpp`): without its packets (the five packet writers Dropped), it clears the dirty masks, sets the bound shaders' fences (+8) to 0, runs `Device::LoadShaders` (`sub_822AED18`, native) when shader state bits 49-52 are dirty and sets the HiZ word +11584 when render state bit 1 is. Since the PC renderer's step 3 (2026-11-27) command 18 draws through our renderer (`render::DrawIndexed`) and no longer calls it; a call from elsewhere is logged. Predicated draws take the same path. |
| `sub_822AE340` | `Device::PatchVertexShader` (probably) | Overridden | `src/native/replay_hooks.cpp`: keeps the patched copy of a vertex shader's microcode (made when the GPU may still use the original) for the native renderer. Its work is plain C++ inside that wrap (`graphics::shader_patch::PatchVertexShader`, `src/graphics/shader_patch.h`, `--native_replay_commands`, 2026-11-15, read from `generated/`), kept whole: our renderer translates the patched microcode, and nothing in it is a packet. r3 the vertex shader (+60 the fetch count, +64 a word a fetch: the instruction's index in its low 12 bits, the usage and its index at bits 12-15 and 16-19, group marks at 20-21; +192 the fetch instructions, 12 bytes each), r4 where the patched instructions go, r5 the vertex declaration (+24 its element count, +52 the 12-byte elements: +0 the stream, +2 the offset, +4 the type, +9 the usage, +10 its index), r6 a byte a stream. In its 592-byte frame, a record a fetch at +96: the element with the fetch's usage and index sets the instruction's stream (its constant from `(95 - stream) x 0x01560056`), offset, format, stride and the four swizzle selects (through the halfword masks at `0x82014224`); a fetch with no element reads stream 95; its first pass reads the frame's +80, which the original never writes (the stack's leftover, read the same). Each group of fetches (between two with bits 20-21 set) is then bubble-sorted by stream, offset and format size (`0x82014238`) and neighbors within 8 words merged into one fetch; the records are copied over the microcode's instructions with memcpy (a guest call to its override, which records copies for the renderer's mirrors). Returns r3 as the original leaves it (the last instruction's address; the shader with no fetches). From `Device::LoadShaders` (`sub_822AED18`) for the bound declaration. No harness (the render path); while it was written, a temporary check in its adapter ran the original on the same inputs after it and compared the patched microcode, the shader and r3: 125,697 calls in a 40 s attract race and 349,121 in the pad replay (menus and a race), 0 differing (removed before the commit); frame dumps as the command handlers'. No longer called (`docs/archived_docs/pc-renderer.md`, step 3, 2026-11-27): the shader load doesn't patch, and the renderer takes each fetch's fields from the declaration and the strides (`graphics::shader_patch::FetchFromDeclaration`, `src/graphics/shader_patch.h`: its first loop for one fetch; the sort and merge into mini-fetches left out, as they change only how the GPU fetches the same values). Its wrap in `src/native/replay_hooks.cpp` and `graphics::shader_patch::PatchVertexShader` are removed; an entry in `src/hooks/shader_load.cpp` runs the lifted original (only the lifted shader load, which no longer runs, names it). |
| `sub_825BD8F0` | `BeginVertices` | Overridden | r3 = the device, r4 = the primitive type, r5 = the vertex count, r6 = the stride in bytes; returns the space for the caller's vertices (count × stride, 16-byte aligned, `Device::AllocateFromCommandBuffer` `sub_8229E308`) or 0. Its wrap (`src/native/replay_hooks.cpp`: the inline draw noted for `EndVertices`' wrap) is kept, and inside it the work is plain C++ (`graphics::inline_draws::BeginVertices`, `src/graphics/inline_draws.h`, `--native_inline_draws`, on by default, falling back to the original; 2026-11-15, read from `generated/`): the inline stride byte +12272 set to stride / 4 for the flush (the shader state's bit 51 set when it differs from the bound +11568) and put back after; the dirty state's flush (device +0 to +32 cleared, `Device::LoadShaders` `sub_822AED18` through the dispatch table, the native renderer's dirty marks that the dropped packet writers' overrides make, `src/native/draw_packets.cpp`, with the same masks and first registers; the HiZ word +11584), the segment's end (`sub_8229EF48`) when the write position +40 has passed the soft end +48; the space reserved; on success the shader state's bit 12 (4096) set, +13092 = the write position (where `End` puts +40), +13096 = the space, +13104 = its words; on failure +40 = the write position. Dropped (the graphics rule): its GPU packets and, under predicated tiling, its draw chain record (+12976), which nothing reads (our kick acts only on fences and interrupts; the chains are never kicked, `predicated-tiling.md`); the write position +40 is left where it was, as the dropped writers leave it. Checked by a temporary comparison with the original on copies of the device (20 KB) in the wrap (removed): over 524,288 calls in an attract race and 2,097,152 in the pad replay, 0 differing (r3 and the device but +13092, which the native sets to +40, and the chain cursor +12984; calls ending the segment, ~0.1%, not compared, as the original's kick would run twice); frame dumps against `--native_inline_draws=false` (the same inline draws in `draws.txt`, the rest within run-to-run noise). Since the PC renderer's step 3 (`docs/archived_docs/pc-renderer.md`, step 3, 2026-11-27): no longer called by commands 15 and 19 (our renderer draws their vertices, `render::DrawUP`); its wrap moved to `src/hooks/replay_commands.cpp`, and an inline draw outside the replay is logged. |
| `sub_825BDDA0` | `EndVertices` | Overridden | r3 = the device: the write position +40 = +13092 (where `BeginVertices` left it); then, without a recording command buffer (+10808 bit 0x80 clear), a tail call to the empty `sub_82106540`. Its wrap (`src/native/replay_hooks.cpp`: the inline draw `BeginVertices` noted handed to the native renderer in commands 15 and 19, `Renderer_InlineDraw`, else logged) is kept, and inside it the work is plain C++ (`graphics::inline_draws::EndVertices`, `--native_inline_draws`, falling back to the original; 2026-11-15): the store, the empty call left out. r3 left as the device, as the original. Checked by frame dumps with `BeginVertices`. Since the PC renderer's step 3 (`docs/archived_docs/pc-renderer.md`, step 3, 2026-11-27): called only by command 27 (`DrawIndexedVerticesUP`); commands 15 and 19 no longer call it. Its wrap moved to `src/hooks/replay_commands.cpp` (`Renderer_InlineDraw` removed). |
| `sub_822AFA58` | `Device::Resolve` | Overridden | r3 = the device, r4 = the flags (bits 0-2 the source: render target 0-3 or 4 the depth buffer; 0x70 its kind, from the surface's +24 when 0; 0x100 clear the color, 0x200 clear the depth, 0x2000 a sample mode), r5 = the source rectangle (0: the target's size), r6 = the destination texture, r7 = the destination point (0: `0x8204A9F4`'s), r8 = the level, r9 = the slice, r10 = the clear color (four floats; 0: zeros), f1 = the clear depth, the stack's +92 and +100 the clear helpers' arguments. Its wrap (`src/native/replay_hooks.cpp`: command 33's resolves, one per tile, passed to the native renderer, others outside command 25 logged) is kept, and inside it the work is plain C++ (`graphics::resolve::Resolve`, `src/graphics/resolve.h`, `--native_resolve`, on by default, falling back to the original; 2026-11-15, read from `generated/`). Kept, as the original: the copy registers in the register shadow (+10648 `RB_COPY_CONTROL`, +10652 the destination base, +10656 its pitch and rows, +10660 its info, +10692 for tiled destinations, from the texture header or `Texture::LevelOffset` `sub_822A4FF0` for a level or slice; the format remap; `sub_822AF2D8`, lifted), the clear depth and color words (`sub_822AF438`, `sub_822AF8A0`, lifted, called directly), the other state's dirty bits (4, 0x3C00), the dirty masks' flush (+16, +24, +32 cleared as the original, with the native renderer's marks the dropped packet writers' overrides make), +10810 bit 0x10 cleared, +10809 bit 4 and +16 bit 49 for a depth clear, `Device::WriteDefaultDrawRegisters` (`sub_822AF978`, its override) and its write position, +24's bit for a multisampled depth target, the segment ends where the original checks, the six-word data space reserved (`sub_8229E308`; when none, the early return), the destination texture's fences (+8 = the fence counter +10780, and +12 when it isn't 0), +16's bits after the copy, +10648 and +10660 cleared, the fence list (+13168, its flush `sub_822AD790`, lifted) and the stack words its entry is built from. Dropped (the graphics rule): the GPU packets (the copy's draw and register writes, the cache flush events, predicated tiling's per-tile copies, the 60 fixed register bytes memcpy'd from `0x82014278`), the copy rectangle's six floats in the data space, `Device::SetScreenScissor` (`sub_822A0F80`, already Dropped: only packets) and `sub_822ADC08`'s depth control packet; the write position +40 is left where it was, as the dropped writers leave it. r3 not kept (no caller reads it). Checked by a temporary comparison in the wrap (removed): the original and the plain C++ run on copies of the device (20 KB) and the texture header, compared but for +40: 131,072 calls in an attract race and 131,072 in the pad replay (117,860 in command 25, 5,555 in command 33, 7,657 from the front buffer's resolve), 0 differing; calls where the original's packets ended a segment (~1.5%) not compared, as their kick would run twice. Frame dumps against `--native_resolve=false`: `draws.txt` and the shown frame within run-to-run noise. Since the PC renderer's step 3 (`docs/archived_docs/pc-renderer.md`, step 3, 2026-11-27): commands 25 and 33 no longer call it (our renderer resolves, `render::Resolve` and `render::EndTiling`, handing a whole single-sample target's image to the destination texture); only the front buffer's resolve reaches it. Its wrap moved to `src/hooks/replay_commands.cpp`. |
| `sub_822AED18` | `Device::LoadShaders` (probably) | Native | r3 the device, r4 its shader state's dirty mask (+16); returns the mask with bits 47 and 48 added (callers don't read it). The draw's shader load, from `DrawIndexedVertices`, `BeginVertices` and `BeginIndexedVertices` when shader state is dirty. Read 2026-11-26 from the lifted copy (`src/lifted/batch_033.cpp`) with its copy path `sub_822AEBF0`. Each shader's program control block (the vertex shader's +592 plus its +612, the pixel shader's +56 plus its +76): SQ_PROGRAM_CNTL (+10400) and SQ_CONTEXT_MISC (+10404) the two shaders' words 0 and 1 together; no pixel shader: RB_MODECONTROL (+10452) mode 5 (depth only), else mode 4 with SQ_INTERPOLATOR_CNTL (+10408) from the pixel shader's +24 when bit 52 is dirty; +10810 bit 4 (export mode) from the program control; RB_HIZCONTROL (+10432), +10809 bit 2 and +10810 bit 6 from the depth state (`sub_822ADA98`, `sub_822ADA28`); the tiling's last EDRAM mode +12440. With a new declaration (bit 51) or outputs the pixel shader doesn't read: the declaration's id (+48, from the counter at `0x829537F0`, under a lock) and the strides the shader is loaded with (+11568 from +12272). The original also patches the vertex shader for the declaration (`sub_822AE340`, in place, or in a copy in the command buffer with `sub_822AEBF0` when the GPU may still read it), remaps the vertex shader's exports to the pixel shader's interpolators in a copy when they differ (`sub_822AEAA0`), sets the shaders' fences and fence list (`sub_822AD790`) and writes the microcode's IM_LOAD packets, the HiZ event and the tiling's register packets. Native (`docs/archived_docs/pc-renderer.md`, step 3, 2026-11-27): `graphics::shader_load::LoadShaders` (`src/graphics/shader_load.cpp`) behind `hooks::LoadShaders` (its 256-byte frame), without the packets, the fences and the patch (the renderer takes each vertex fetch's fields from the declaration and the strides, `graphics::shader_patch::FetchFromDeclaration`); the export remap, never seen, logged as an error. Frames checked by attract races, the pad replay and frame dumps. |
| `sub_822A04F8` | `Device::Clear` | Lifted | Not read. From `Command::*` 26 (`sub_82590620`): the rect count and rects, flags (bits 0-3 render targets, `0x10` Z, `0x20` stencil), color (a D3DCOLOR), Z, stencil (`native-renderer.md`, "Progress on milestone 4"). Lifted by `lift.py` (2026-11-15, `src/lifted/batch_029.cpp`, `--native_lifted_029`). No longer called from command 26 (`docs/archived_docs/pc-renderer.md`, step 3, 2026-11-27): our renderer clears (`render::Clear`). |
| `sub_8258FBD0` | `Command::SetRenderStates` (1) | Dropped | Dropped: the 360 command replay is gone since the shader rework's step 5 (2026-12-18); the game draws through our packet (`src/draws/`). Before: Overridden: the wrap (`REPLAY_COUNTED_HANDLER`, `src/native/replay_hooks.cpp`: the stats logger and the native renderer see every command, `g_current_command` set around it) is kept, and inside it the handler's work is its plain C++ (`src/graphics/replay_commands.h`, `--native_replay_commands`, on by default, falling back to the original; 2026-11-15, read from `generated/`): For each 16-byte item, the render state setter at [device + item +0 + 56] (a guest call: the setter tables in the device) with r4 = item +4. Returns the count. The device's native setters (`device-state.md`) and render target getters (`graphics-resources.md`) are called as plain C++ (the single commands' precedent, `single-commands.md`); everything else is a guest call from a frame made where the original makes its own, so the adapters and our renderer's wraps run as before. No harness (the render path): checked by frame dumps against `--native_replay_commands=false` (attract race and the pad replay's tuning shop: the same `draws.txt`, pixels within run-to-run noise) and the race and pad replay with no error lines. Returns r3 as the original. |
| `sub_8258FC30` | `Command::SetSamplerStates` (2) | Dropped | Dropped: the 360 command replay is gone since the shader rework's step 5 (2026-12-18); the game draws through our packet (`src/draws/`). Before: Overridden: the wrap (`REPLAY_COUNTED_HANDLER`, `src/native/replay_hooks.cpp`: the stats logger and the native renderer see every command, `g_current_command` set around it) is kept, and inside it the handler's work is its plain C++ (`src/graphics/replay_commands.h`, `--native_replay_commands`, on by default, falling back to the original; 2026-11-15, read from `generated/`): For each 16-byte item, the sampler state setter at [device + item +4 + 440] with r4 = item +0 (the sampler), r5 = item +8. Returns the count. The device's native setters (`device-state.md`) and render target getters (`graphics-resources.md`) are called as plain C++ (the single commands' precedent, `single-commands.md`); everything else is a guest call from a frame made where the original makes its own, so the adapters and our renderer's wraps run as before. No harness (the render path): checked by frame dumps against `--native_replay_commands=false` (attract race and the pad replay's tuning shop: the same `draws.txt`, pixels within run-to-run noise) and the race and pad replay with no error lines. Returns r3 as the original. |
| `sub_8258FC90` | `Command::SetBlendControls` (3) | Dropped | Dropped: the 360 command replay is gone since the shader rework's step 5 (2026-12-18); the game draws through our packet (`src/draws/`). Before: Overridden: the wrap (`REPLAY_COUNTED_HANDLER`, `src/native/replay_hooks.cpp`: the stats logger and the native renderer see every command, `g_current_command` set around it) is kept, and inside it the handler's work is its plain C++ (`src/graphics/replay_commands.h`, `--native_replay_commands`, on by default, falling back to the original; 2026-11-15, read from `generated/`): For each item, `Device::SetBlendControl` (item +0, item +4). Returns the count. The device's native setters (`device-state.md`) and render target getters (`graphics-resources.md`) are called as plain C++ (the single commands' precedent, `single-commands.md`); everything else is a guest call from a frame made where the original makes its own, so the adapters and our renderer's wraps run as before. No harness (the render path): checked by frame dumps against `--native_replay_commands=false` (attract race and the pad replay's tuning shop: the same `draws.txt`, pixels within run-to-run noise) and the race and pad replay with no error lines. Returns r3 as the original. |
| `sub_8258FCE0` | `Command::SetTextures` (4) | Dropped | Dropped: the 360 command replay is gone since the shader rework's step 5 (2026-12-18); the game draws through our packet (`src/draws/`). Before: Overridden: the wrap (`REPLAY_COUNTED_HANDLER`, `src/native/replay_hooks.cpp`: the stats logger and the native renderer see every command, `g_current_command` set around it) is kept, and inside it the handler's work is its plain C++ (`src/graphics/replay_commands.h`, `--native_replay_commands`, on by default, falling back to the original; 2026-11-15, read from `generated/`): For each item, `Device::SetTexture` (stage item +0, texture +4, dirty 1 << 63 >> (stage + 20)); its original through its adapter where the plain C++ refuses (a full fence list). Returns the count. The device's native setters (`device-state.md`) and render target getters (`graphics-resources.md`) are called as plain C++ (the single commands' precedent, `single-commands.md`); everything else is a guest call from a frame made where the original makes its own, so the adapters and our renderer's wraps run as before. No harness (the render path): checked by frame dumps against `--native_replay_commands=false` (attract race and the pad replay's tuning shop: the same `draws.txt`, pixels within run-to-run noise) and the race and pad replay with no error lines. Returns r3 as the original. |
| `sub_8258E9F8` | `Command::InlineVertices` (5) | Dropped | Dropped: the 360 command replay is gone since the shader rework's step 5 (2026-12-18); the game draws through our packet (`src/draws/`). Before: Overridden: the wrap (`REPLAY_COUNTED_HANDLER`, `src/native/replay_hooks.cpp`: the stats logger and the native renderer see every command, `g_current_command` set around it) is kept, and inside it the handler's work is its plain C++ (`src/graphics/replay_commands.h`, `--native_replay_commands`, on by default, falling back to the original; 2026-11-15, read from `generated/`): The drawer state [0x82970BBC] +12 = r3 (the vertices), +16 = r4 (their count). Returns (count x 24 + 15) >> 4. The device's native setters (`device-state.md`) and render target getters (`graphics-resources.md`) are called as plain C++ (the single commands' precedent, `single-commands.md`); everything else is a guest call from a frame made where the original makes its own, so the adapters and our renderer's wraps run as before. No harness (the render path): checked by frame dumps against `--native_replay_commands=false` (attract race and the pad replay's tuning shop: the same `draws.txt`, pixels within run-to-run noise) and the race and pad replay with no error lines. Returns r3 as the original. |
| `sub_8258EA20` | `Command::InlineIndices` (6) | Dropped | Dropped: the 360 command replay is gone since the shader rework's step 5 (2026-12-18); the game draws through our packet (`src/draws/`). Before: Overridden: the wrap (`REPLAY_COUNTED_HANDLER`, `src/native/replay_hooks.cpp`: the stats logger and the native renderer see every command, `g_current_command` set around it) is kept, and inside it the handler's work is its plain C++ (`src/graphics/replay_commands.h`, `--native_replay_commands`, on by default, falling back to the original; 2026-11-15, read from `generated/`): The drawer state +20, +24, +28 = r3, r4, r5. Returns ((r5 ? 4 : 2) x r4 + 15) >> 4. Not seen in play. The device's native setters (`device-state.md`) and render target getters (`graphics-resources.md`) are called as plain C++ (the single commands' precedent, `single-commands.md`); everything else is a guest call from a frame made where the original makes its own, so the adapters and our renderer's wraps run as before. No harness (the render path): checked by frame dumps against `--native_replay_commands=false` (attract race and the pad replay's tuning shop: the same `draws.txt`, pixels within run-to-run noise) and the race and pad replay with no error lines. Returns r3 as the original. |
| `sub_8258FF50` | `Command::SetVertexShaders` (8) | Dropped | Dropped: the 360 command replay is gone since the shader rework's step 5 (2026-12-18); the game draws through our packet (`src/draws/`). Before: Overridden: the wrap (`REPLAY_COUNTED_HANDLER`, `src/native/replay_hooks.cpp`: the stats logger and the native renderer see every command, `g_current_command` set around it) is kept, and inside it the handler's work is its plain C++ (`src/graphics/replay_commands.h`, `--native_replay_commands`, on by default, falling back to the original; 2026-11-15, read from `generated/`): For each item, `D3DDevice_SetVertexShader` (`sub_822A8958`, a guest call to its adapter) with item +0. Returns the count. The device's native setters (`device-state.md`) and render target getters (`graphics-resources.md`) are called as plain C++ (the single commands' precedent, `single-commands.md`); everything else is a guest call from a frame made where the original makes its own, so the adapters and our renderer's wraps run as before. No harness (the render path): checked by frame dumps against `--native_replay_commands=false` (attract race and the pad replay's tuning shop: the same `draws.txt`, pixels within run-to-run noise) and the race and pad replay with no error lines. Returns r3 as the original. Since 2026-11-30 also run directly from the replay (`hooks::DirectReplayCommand`, the same steps as its wrap): each item's `D3DDevice_SetVertexShader` by `hooks::SetVertexShaderDirect`, the call's registers made only for the guest calls it makes; the replay's f1 carried through them. |
| `sub_8258FFA0` | `Command::SetPixelShaders` (9) | Dropped | Dropped: the 360 command replay is gone since the shader rework's step 5 (2026-12-18); the game draws through our packet (`src/draws/`). Before: Overridden: the wrap (`REPLAY_COUNTED_HANDLER`, `src/native/replay_hooks.cpp`: the stats logger and the native renderer see every command, `g_current_command` set around it) is kept, and inside it the handler's work is its plain C++ (`src/graphics/replay_commands.h`, `--native_replay_commands`, on by default, falling back to the original; 2026-11-15, read from `generated/`): For each item, `Device::SetPixelShader` (`sub_822A8618`, a guest call) with item +0. Returns the count. The device's native setters (`device-state.md`) and render target getters (`graphics-resources.md`) are called as plain C++ (the single commands' precedent, `single-commands.md`); everything else is a guest call from a frame made where the original makes its own, so the adapters and our renderer's wraps run as before. No harness (the render path): checked by frame dumps against `--native_replay_commands=false` (attract race and the pad replay's tuning shop: the same `draws.txt`, pixels within run-to-run noise) and the race and pad replay with no error lines. Returns r3 as the original. |
| `sub_8258FFF0` | `Command::SetVertexDeclarations` (10) | Dropped | Dropped: the 360 command replay is gone since the shader rework's step 5 (2026-12-18); the game draws through our packet (`src/draws/`). Before: Overridden: the wrap (`REPLAY_COUNTED_HANDLER`, `src/native/replay_hooks.cpp`: the stats logger and the native renderer see every command, `g_current_command` set around it) is kept, and inside it the handler's work is its plain C++ (`src/graphics/replay_commands.h`, `--native_replay_commands`, on by default, falling back to the original; 2026-11-15, read from `generated/`): For each item, `Device::SetVertexDeclaration` (`sub_822A8960`, a guest call) with item +0. Returns the count. The device's native setters (`device-state.md`) and render target getters (`graphics-resources.md`) are called as plain C++ (the single commands' precedent, `single-commands.md`); everything else is a guest call from a frame made where the original makes its own, so the adapters and our renderer's wraps run as before. No harness (the render path): checked by frame dumps against `--native_replay_commands=false` (attract race and the pad replay's tuning shop: the same `draws.txt`, pixels within run-to-run noise) and the race and pad replay with no error lines. Returns r3 as the original. |
| `sub_82590040` | `Command::SetStreamSources` (11) | Dropped | Dropped: the 360 command replay is gone since the shader rework's step 5 (2026-12-18); the game draws through our packet (`src/draws/`). Before: Overridden: the wrap (`REPLAY_COUNTED_HANDLER`, `src/native/replay_hooks.cpp`: the stats logger and the native renderer see every command, `g_current_command` set around it) is kept, and inside it the handler's work is its plain C++ (`src/graphics/replay_commands.h`, `--native_replay_commands`, on by default, falling back to the original; 2026-11-15, read from `generated/`): For each item, `Device::SetStreamSource` (stream +0, buffer +4, offset +8, stride +12, dirty 1 << 63 >> ((((95 - stream) x 21846) >> 16) + 20)); the original through its adapter where the plain C++ refuses. Returns the count. The device's native setters (`device-state.md`) and render target getters (`graphics-resources.md`) are called as plain C++ (the single commands' precedent, `single-commands.md`); everything else is a guest call from a frame made where the original makes its own, so the adapters and our renderer's wraps run as before. No harness (the render path): checked by frame dumps against `--native_replay_commands=false` (attract race and the pad replay's tuning shop: the same `draws.txt`, pixels within run-to-run noise) and the race and pad replay with no error lines. Returns r3 as the original. |
| `sub_825900B8` | `Command::SetIndices` (12) | Dropped | Dropped: the 360 command replay is gone since the shader rework's step 5 (2026-12-18); the game draws through our packet (`src/draws/`). Before: Overridden: the wrap (`REPLAY_COUNTED_HANDLER`, `src/native/replay_hooks.cpp`: the stats logger and the native renderer see every command, `g_current_command` set around it) is kept, and inside it the handler's work is its plain C++ (`src/graphics/replay_commands.h`, `--native_replay_commands`, on by default, falling back to the original; 2026-11-15, read from `generated/`): For each item, `Device::SetIndices` (item +0); the original through its adapter where the plain C++ refuses. Returns the count. The device's native setters (`device-state.md`) and render target getters (`graphics-resources.md`) are called as plain C++ (the single commands' precedent, `single-commands.md`); everything else is a guest call from a frame made where the original makes its own, so the adapters and our renderer's wraps run as before. No harness (the render path): checked by frame dumps against `--native_replay_commands=false` (attract race and the pad replay's tuning shop: the same `draws.txt`, pixels within run-to-run noise) and the race and pad replay with no error lines. Returns r3 as the original. |
| `sub_8258EA58` | `Command::SetUpDrawer` (13, 14) | Dropped | Dropped: the 360 command replay is gone since the shader rework's step 5 (2026-12-18); the game draws through our packet (`src/draws/`). Before: Overridden: the wrap (`REPLAY_COUNTED_HANDLER`, `src/native/replay_hooks.cpp`: the stats logger and the native renderer see every command, `g_current_command` set around it) is kept, and inside it the handler's work is its plain C++ (`src/graphics/replay_commands.h`, `--native_replay_commands`, on by default, falling back to the original; 2026-11-15, read from `generated/`): For each item, the drawer state +4, +8, +0 = item +4, +8, +0, then the drawer [0x82970BB8]'s vtable slot 2 (`PrimitiveDrawer::SetShaders`) with r4 = the device, r5, r6 = item +4, +8. Returns the count. The device's native setters (`device-state.md`) and render target getters (`graphics-resources.md`) are called as plain C++ (the single commands' precedent, `single-commands.md`); everything else is a guest call from a frame made where the original makes its own, so the adapters and our renderer's wraps run as before. No harness (the render path): checked by frame dumps against `--native_replay_commands=false` (attract race and the pad replay's tuning shop: the same `draws.txt`, pixels within run-to-run noise) and the race and pad replay with no error lines. Returns r3 as the original. |
| `sub_82590108` | `Command::DrawerDraw` (15) | Dropped | Dropped: the 360 command replay is gone since the shader rework's step 5 (2026-12-18); the game draws through our packet (`src/draws/`). Before: Overridden: the wrap (`REPLAY_COUNTED_HANDLER`, `src/native/replay_hooks.cpp`: the stats logger and the native renderer see every command, `g_current_command` set around it) is kept, and inside it the handler's work is its plain C++ (`src/graphics/replay_commands.h`, `--native_replay_commands`, on by default, falling back to the original; 2026-11-15, read from `generated/`): r4 times: when the drawer state +16 isn't 0, `GetRenderState_ViewportEnable` read (not kept), `SetRenderState_ViewportEnable`(state +4 == 1 ? 0 : 1), the drawer's vtable slot 3 (`PrimitiveDrawer::Draw`, r4 the device, r5-r7 = state +0, +12, +16), then the setting 1. Returns the count. The device's native setters (`device-state.md`) and render target getters (`graphics-resources.md`) are called as plain C++ (the single commands' precedent, `single-commands.md`); everything else is a guest call from a frame made where the original makes its own, so the adapters and our renderer's wraps run as before. No harness (the render path): checked by frame dumps against `--native_replay_commands=false` (attract race and the pad replay's tuning shop: the same `draws.txt`, pixels within run-to-run noise) and the race and pad replay with no error lines. Returns r3 as the original. |
| `sub_825901B0` | `Command::DrawerDrawIndexed` (16) | Dropped | Dropped: the 360 command replay is gone since the shader rework's step 5 (2026-12-18); the game draws through our packet (`src/draws/`). Before: Overridden: the wrap (`REPLAY_COUNTED_HANDLER`, `src/native/replay_hooks.cpp`: the stats logger and the native renderer see every command, `g_current_command` set around it) is kept, and inside it the handler's work is its plain C++ (`src/graphics/replay_commands.h`, `--native_replay_commands`, on by default, falling back to the original; 2026-11-15, read from `generated/`): As 15 with the drawer's vtable slot 4 (r5-r10 = state +0, +12, +16, +20, +24, +28), the viewport setting put back after. Returns the count. Not seen in play. The device's native setters (`device-state.md`) and render target getters (`graphics-resources.md`) are called as plain C++ (the single commands' precedent, `single-commands.md`); everything else is a guest call from a frame made where the original makes its own, so the adapters and our renderer's wraps run as before. No harness (the render path): checked by frame dumps against `--native_replay_commands=false` (attract race and the pad replay's tuning shop: the same `draws.txt`, pixels within run-to-run noise) and the race and pad replay with no error lines. Returns r3 as the original. |
| `sub_82590268` | `Command::DrawVertices` (17) | Dropped | Dropped: the 360 command replay is gone since the shader rework's step 5 (2026-12-18); the game draws through our packet (`src/draws/`). Before: Overridden: the wrap (`REPLAY_COUNTED_HANDLER`, `src/native/replay_hooks.cpp`: the stats logger and the native renderer see every command, `g_current_command` set around it) is kept, and inside it the handler's work is its plain C++ (`src/graphics/replay_commands.h`, `--native_replay_commands`, on by default, falling back to the original; 2026-11-15, read from `generated/`): For each 16-byte item, `DrawVertices` (`sub_825BE300`, a guest call through its wrap) with r4 = item +0 (the type), r5 = +4, r6 = the vertex count from +8 and the type's multiplier and addend at `0x82000950`. Returns the count. Not seen in play. The device's native setters (`device-state.md`) and render target getters (`graphics-resources.md`) are called as plain C++ (the single commands' precedent, `single-commands.md`); everything else is a guest call from a frame made where the original makes its own, so the adapters and our renderer's wraps run as before. No harness (the render path): checked by frame dumps against `--native_replay_commands=false` (attract race and the pad replay's tuning shop: the same `draws.txt`, pixels within run-to-run noise) and the race and pad replay with no error lines. Returns r3 as the original. |
| `sub_825902E0` | `Command::DrawIndexedVertices` (18) | Dropped | Dropped: the 360 command replay is gone since the shader rework's step 5 (2026-12-18); the game draws through our packet (`src/draws/`). Before: Overridden: the wrap (`REPLAY_COUNTED_HANDLER`, `src/native/replay_hooks.cpp`: the stats logger and the native renderer see every command, `g_current_command` set around it) is kept, and inside it the handler's work is its plain C++ (`src/graphics/replay_commands.h`, `--native_replay_commands`, on by default, falling back to the original; 2026-11-15, read from `generated/`): For each 12-byte item, `DrawIndexedVertices` (`sub_825BE708`, a guest call to its override) with r4 = item +0, r5 = item +4 >> 16 (signed), r6 = its low half, r7 = the index count from +8 (the same table). Returns the count. The device's native setters (`device-state.md`) and render target getters (`graphics-resources.md`) are called as plain C++ (the single commands' precedent, `single-commands.md`); everything else is a guest call from a frame made where the original makes its own, so the adapters and our renderer's wraps run as before. No harness (the render path): checked by frame dumps against `--native_replay_commands=false` (attract race and the pad replay's tuning shop: the same `draws.txt`, pixels within run-to-run noise) and the race and pad replay with no error lines. Returns r3 as the original. |
| `sub_82590360` | `Command::DrawVerticesUP` (19) | Dropped | Dropped: the 360 command replay is gone since the shader rework's step 5 (2026-12-18); the game draws through our packet (`src/draws/`). Before: Overridden: the wrap (`REPLAY_COUNTED_HANDLER`, `src/native/replay_hooks.cpp`: the stats logger and the native renderer see every command, `g_current_command` set around it) is kept, and inside it the handler's work is its plain C++ (`src/graphics/replay_commands.h`, `--native_replay_commands`, on by default, falling back to the original; 2026-11-15, read from `generated/`): For each 12-byte item, `BeginVertices` (r4 = +0, r5 = the halfword +4, r6 = +6, through its wrap); when it returns an address, memcpy (`sub_825A7410`, its override) of +6 x +4 bytes from [item +8] there and `EndVertices`. Returns the count. The device's native setters (`device-state.md`) and render target getters (`graphics-resources.md`) are called as plain C++ (the single commands' precedent, `single-commands.md`); everything else is a guest call from a frame made where the original makes its own, so the adapters and our renderer's wraps run as before. No harness (the render path): checked by frame dumps against `--native_replay_commands=false` (attract race and the pad replay's tuning shop: the same `draws.txt`, pixels within run-to-run noise) and the race and pad replay with no error lines. Returns r3 as the original. |
| `sub_825903D8` | `Command::ReleaseResources` (20) | Dropped | Dropped: the 360 command replay is gone since the shader rework's step 5 (2026-12-18); the game draws through our packet (`src/draws/`). Before: Overridden: the wrap (`REPLAY_COUNTED_HANDLER`, `src/native/replay_hooks.cpp`: the stats logger and the native renderer see every command, `g_current_command` set around it) is kept, and inside it the handler's work is its plain C++ (`src/graphics/replay_commands.h`, `--native_replay_commands`, on by default, falling back to the original; 2026-11-15, read from `generated/`): `Resource::Release` (`sub_822A67B0`, a guest call) of each 16-byte item's +0 that isn't 0. Returns the count. Not seen in play. The device's native setters (`device-state.md`) and render target getters (`graphics-resources.md`) are called as plain C++ (the single commands' precedent, `single-commands.md`); everything else is a guest call from a frame made where the original makes its own, so the adapters and our renderer's wraps run as before. No harness (the render path): checked by frame dumps against `--native_replay_commands=false` (attract race and the pad replay's tuning shop: the same `draws.txt`, pixels within run-to-run noise) and the race and pad replay with no error lines. Returns r3 as the original. |
| `sub_8258EAD0` | `Command::Skip` (21) | Dropped | Dropped: the 360 command replay is gone since the shader rework's step 5 (2026-12-18); the game draws through our packet (`src/draws/`). Before: Overridden: the wrap (`REPLAY_COUNTED_HANDLER`, `src/native/replay_hooks.cpp`: the stats logger and the native renderer see every command, `g_current_command` set around it) is kept, and inside it the handler's work is its plain C++ (`src/graphics/replay_commands.h`, `--native_replay_commands`, on by default, falling back to the original; 2026-11-15, read from `generated/`): Nothing: returns (r4 + 15) >> 4. The device's native setters (`device-state.md`) and render target getters (`graphics-resources.md`) are called as plain C++ (the single commands' precedent, `single-commands.md`); everything else is a guest call from a frame made where the original makes its own, so the adapters and our renderer's wraps run as before. No harness (the render path): checked by frame dumps against `--native_replay_commands=false` (attract race and the pad replay's tuning shop: the same `draws.txt`, pixels within run-to-run noise) and the race and pad replay with no error lines. Returns r3 as the original. |
| `sub_82591798` | `Command::DeferRelease` (22) | Dropped | Dropped: the 360 command replay is gone since the shader rework's step 5 (2026-12-18); the game draws through our packet (`src/draws/`). Before: Overridden: the wrap (`REPLAY_COUNTED_HANDLER`, `src/native/replay_hooks.cpp`: the stats logger and the native renderer see every command, `g_current_command` set around it) is kept, and inside it the handler's work is its plain C++ (`src/graphics/replay_commands.h`, `--native_replay_commands`, on by default, falling back to the original; 2026-11-15, read from `generated/`): For each 16-byte item, the object at +4: its vtable slot 2 (r3 only); when that returns 0 in its low byte and item +8 is 1, its slot 1, `PtrVector::PushBack` (`sub_82591540`, a guest call) of item + 4 onto the release list at [0x8296BD8C], then its slot 3. Returns the count. Seen in play by the coverage list, not in the checks' runs. The device's native setters (`device-state.md`) and render target getters (`graphics-resources.md`) are called as plain C++ (the single commands' precedent, `single-commands.md`); everything else is a guest call from a frame made where the original makes its own, so the adapters and our renderer's wraps run as before. No harness (the render path): checked by frame dumps against `--native_replay_commands=false` (attract race and the pad replay's tuning shop: the same `draws.txt`, pixels within run-to-run noise) and the race and pad replay with no error lines. Returns r3 as the original. |
| `sub_82590428` | `Command::SetRenderTargets` (23) | Dropped | Dropped: the 360 command replay is gone since the shader rework's step 5 (2026-12-18); the game draws through our packet (`src/draws/`). Before: Overridden: the wrap (`REPLAY_COUNTED_HANDLER`, `src/native/replay_hooks.cpp`: the stats logger and the native renderer see every command, `g_current_command` set around it) is kept, and inside it the handler's work is its plain C++ (`src/graphics/replay_commands.h`, `--native_replay_commands`, on by default, falling back to the original; 2026-11-15, read from `generated/`): Since 2026-11-27 (`docs/archived_docs/pc-renderer.md`, step 3) only `render::SetRenderTarget` (item +0, +4); the device's setters are no longer called (nothing outside the replay reads the device's bound surfaces after boot). Returns the count. The device's native setters (`device-state.md`) and render target getters (`graphics-resources.md`) are called as plain C++ (the single commands' precedent, `single-commands.md`); everything else is a guest call from a frame made where the original makes its own, so the adapters and our renderer's wraps run as before. No harness (the render path): checked by frame dumps against `--native_replay_commands=false` (attract race and the pad replay's tuning shop: the same `draws.txt`, pixels within run-to-run noise) and the race and pad replay with no error lines. Returns r3 as the original. |
| `sub_82590478` | `Command::SetDepthStencilSurfaces` (24) | Dropped | Dropped: the 360 command replay is gone since the shader rework's step 5 (2026-12-18); the game draws through our packet (`src/draws/`). Before: Overridden: the wrap (`REPLAY_COUNTED_HANDLER`, `src/native/replay_hooks.cpp`: the stats logger and the native renderer see every command, `g_current_command` set around it) is kept, and inside it the handler's work is its plain C++ (`src/graphics/replay_commands.h`, `--native_replay_commands`, on by default, falling back to the original; 2026-11-15, read from `generated/`): Since 2026-11-27 (`docs/archived_docs/pc-renderer.md`, step 3) only `render::SetDepthTarget` (item +0); the device's setters are no longer called (nothing outside the replay reads the device's bound surfaces after boot). Returns the count. The device's native setters (`device-state.md`) and render target getters (`graphics-resources.md`) are called as plain C++ (the single commands' precedent, `single-commands.md`); everything else is a guest call from a frame made where the original makes its own, so the adapters and our renderer's wraps run as before. No harness (the render path): checked by frame dumps against `--native_replay_commands=false` (attract race and the pad replay's tuning shop: the same `draws.txt`, pixels within run-to-run noise) and the race and pad replay with no error lines. Returns r3 as the original. |
| `sub_825904C8` | `Command::Resolves` (25) | Dropped | Dropped: the 360 command replay is gone since the shader rework's step 5 (2026-12-18); the game draws through our packet (`src/draws/`). Before: Overridden: the wrap (`REPLAY_COUNTED_HANDLER`, `src/native/replay_hooks.cpp`: the stats logger and the native renderer see every command, `g_current_command` set around it) is kept, and inside it the handler's work is its plain C++ (`src/graphics/replay_commands.h`, `--native_replay_commands`, on by default, falling back to the original; 2026-11-15, read from `generated/`): For each 68-byte item, `Device::Resolve` (a guest call through its wrap): r4 = +4, and by the bits of +0 r5 = item + 8 (the source rectangle), r6 = [+24] (the destination texture), r7 = item + 28, r10 = the clear color (the bytes +44 to +47 as floats times the float at `0x82002200`, at the frame's +144, stored whatever the bits), the frame's +100 = item + 56; r8 = +36, r9 = +40, f1 = the float +48, the frame's +92 = +52. Returns (count x 68 + 15) >> 4. The device's native setters (`device-state.md`) and render target getters (`graphics-resources.md`) are called as plain C++ (the single commands' precedent, `single-commands.md`); everything else is a guest call from a frame made where the original makes its own, so the adapters and our renderer's wraps run as before. No harness (the render path): checked by frame dumps against `--native_replay_commands=false` (attract race and the pad replay's tuning shop: the same `draws.txt`, pixels within run-to-run noise) and the race and pad replay with no error lines. Returns r3 as the original. |
| `sub_82590620` | `Command::Clears` (26) | Dropped | Dropped: the 360 command replay is gone since the shader rework's step 5 (2026-12-18); the game draws through our packet (`src/draws/`). Before: Overridden: the wrap (`REPLAY_COUNTED_HANDLER`, `src/native/replay_hooks.cpp`: the stats logger and the native renderer see every command, `g_current_command` set around it) is kept, and inside it the handler's work is its plain C++ (`src/graphics/replay_commands.h`, `--native_replay_commands`, on by default, falling back to the original; 2026-11-15, read from `generated/`): For each 280-byte item, `Device::Clear` (`sub_822A04F8`, a guest call) with r4 = +4 (the rectangles), r5 = item + 12 when that isn't 0, r6 = +8, r7 = +268, f1 = the float +272, r9 = +276, r10 = 0 (r8, unset by the original, isn't read: 0). Returns (count x 280 + 15) >> 4. The device's native setters (`device-state.md`) and render target getters (`graphics-resources.md`) are called as plain C++ (the single commands' precedent, `single-commands.md`); everything else is a guest call from a frame made where the original makes its own, so the adapters and our renderer's wraps run as before. No harness (the render path): checked by frame dumps against `--native_replay_commands=false` (attract race and the pad replay's tuning shop: the same `draws.txt`, pixels within run-to-run noise) and the race and pad replay with no error lines. Returns r3 as the original. |
| `sub_82590698` | `Command::DrawIndexedVerticesUP` (27) | Dropped | Dropped: the 360 command replay is gone since the shader rework's step 5 (2026-12-18); the game draws through our packet (`src/draws/`). Before: Overridden: the wrap (`REPLAY_COUNTED_HANDLER`, `src/native/replay_hooks.cpp`: the stats logger and the native renderer see every command, `g_current_command` set around it) is kept, and inside it the handler's work is its plain C++ (`src/graphics/replay_commands.h`, `--native_replay_commands`, on by default, falling back to the original; 2026-11-15, read from `generated/`): For each 32-byte item, `BeginIndexedVertices` (`sub_825BDDC0`, through its wrap) with r4-r9 = +0 to +20, r10 = the frame's +96 and the stack argument +84 = the frame's +100 (both cleared first); when it returns 0, memcpy of +12 x (+16 == 1 ? 2 : 4) bytes from [+24] to [frame +96] and of +20 x +8 bytes from [+28] to [frame +100], then `EndVertices`. Returns (count x 32 + 15) >> 4. Not seen in play. The device's native setters (`device-state.md`) and render target getters (`graphics-resources.md`) are called as plain C++ (the single commands' precedent, `single-commands.md`); everything else is a guest call from a frame made where the original makes its own, so the adapters and our renderer's wraps run as before. No harness (the render path): checked by frame dumps against `--native_replay_commands=false` (attract race and the pad replay's tuning shop: the same `draws.txt`, pixels within run-to-run noise) and the race and pad replay with no error lines. Returns r3 as the original. |
| `sub_8258EAE0` | `Command::Callbacks` (28) | Dropped | Dropped: the 360 command replay is gone since the shader rework's step 5 (2026-12-18); the game draws through our packet (`src/draws/`). Before: Overridden: the wrap (`REPLAY_COUNTED_HANDLER`, `src/native/replay_hooks.cpp`: the stats logger and the native renderer see every command, `g_current_command` set around it) is kept, and inside it the handler's work is its plain C++ (`src/graphics/replay_commands.h`, `--native_replay_commands`, on by default, falling back to the original; 2026-11-15, read from `generated/`): For each item, the object at +4: its vtable slot 0 with r4 = the device. Returns the count. Not seen in play. The device's native setters (`device-state.md`) and render target getters (`graphics-resources.md`) are called as plain C++ (the single commands' precedent, `single-commands.md`); everything else is a guest call from a frame made where the original makes its own, so the adapters and our renderer's wraps run as before. No harness (the render path): checked by frame dumps against `--native_replay_commands=false` (attract race and the pad replay's tuning shop: the same `draws.txt`, pixels within run-to-run noise) and the race and pad replay with no error lines. Returns r3 as the original. |
| `sub_82590768` | `Command::RestoreSurfaces` (29) | Dropped | Dropped: the 360 command replay is gone since the shader rework's step 5 (2026-12-18); the game draws through our packet (`src/draws/`). Before: Overridden: the wrap (`REPLAY_COUNTED_HANDLER`, `src/native/replay_hooks.cpp`: the stats logger and the native renderer see every command, `g_current_command` set around it) is kept, and inside it the handler's work is its plain C++ (`src/graphics/replay_commands.h`, `--native_replay_commands`, on by default, falling back to the original; 2026-11-15, read from `generated/`): For each 4-byte item, by its bits 0-3 render targets 0-3 from the set at [0x82970BC0] (+0 to +12), and by bit 7 (`0x80`) the depth surface from its +16: since 2026-11-27 (`docs/archived_docs/pc-renderer.md`, step 3) only `render::SetRenderTarget` / `render::SetDepthTarget`; the device's setters are no longer called (nothing outside the replay reads the device's bound surfaces after boot). Returns the count. The device's native setters (`device-state.md`) and render target getters (`graphics-resources.md`) are called as plain C++ (the single commands' precedent, `single-commands.md`); everything else is a guest call from a frame made where the original makes its own, so the adapters and our renderer's wraps run as before. No harness (the render path): checked by frame dumps against `--native_replay_commands=false` (attract race and the pad replay's tuning shop: the same `draws.txt`, pixels within run-to-run noise) and the race and pad replay with no error lines. Returns r3 as the original. |
| `sub_82590860` | `Command::SetViewports` (30) | Dropped | Dropped: the 360 command replay is gone since the shader rework's step 5 (2026-12-18); the game draws through our packet (`src/draws/`). Before: Overridden: the wrap (`REPLAY_COUNTED_HANDLER`, `src/native/replay_hooks.cpp`: the stats logger and the native renderer see every command, `g_current_command` set around it) is kept, and inside it the handler's work is its plain C++ (`src/graphics/replay_commands.h`, `--native_replay_commands`, on by default, falling back to the original; 2026-11-15, read from `generated/`): For each 16-byte item, `Device::SetViewport` with the viewport built in the frame's +80: the halfwords +0 to +6 as words, the floats +8 and +12. Returns the count. The device's native setters (`device-state.md`) and render target getters (`graphics-resources.md`) are called as plain C++ (the single commands' precedent, `single-commands.md`); everything else is a guest call from a frame made where the original makes its own, so the adapters and our renderer's wraps run as before. No harness (the render path): checked by frame dumps against `--native_replay_commands=false` (attract race and the pad replay's tuning shop: the same `draws.txt`, pixels within run-to-run noise) and the race and pad replay with no error lines. Returns r3 as the original. |
| `sub_825908E0` | `Command::SetScissorRects` (31) | Dropped | Dropped: the 360 command replay is gone since the shader rework's step 5 (2026-12-18); the game draws through our packet (`src/draws/`). Before: Overridden: the wrap (`REPLAY_COUNTED_HANDLER`, `src/native/replay_hooks.cpp`: the stats logger and the native renderer see every command, `g_current_command` set around it) is kept, and inside it the handler's work is its plain C++ (`src/graphics/replay_commands.h`, `--native_replay_commands`, on by default, falling back to the original; 2026-11-15, read from `generated/`): For each 8-byte item, `SetRenderState_ScissorTestEnable(1)` and `Device::SetScissorRect` with its four signed halfwords as words at the frame's +80. Returns the count. The device's native setters (`device-state.md`) and render target getters (`graphics-resources.md`) are called as plain C++ (the single commands' precedent, `single-commands.md`); everything else is a guest call from a frame made where the original makes its own, so the adapters and our renderer's wraps run as before. No harness (the render path): checked by frame dumps against `--native_replay_commands=false` (attract race and the pad replay's tuning shop: the same `draws.txt`, pixels within run-to-run noise) and the race and pad replay with no error lines. Returns r3 as the original. |
| `sub_82590968` | `Command::BeginTiling` (32) | Dropped | Dropped: the 360 command replay is gone since the shader rework's step 5 (2026-12-18); the game draws through our packet (`src/draws/`). Before: Overridden: the wrap (`REPLAY_COUNTED_HANDLER`, `src/native/replay_hooks.cpp`: the stats logger and the native renderer see every command, `g_current_command` set around it) is kept, and inside it the handler's work is its plain C++ (`src/graphics/replay_commands.h`, `--native_replay_commands`, on by default, falling back to the original; 2026-11-15, read from `generated/`): r4 times `Device::BeginTiling` (`sub_825BED08`, a guest call) with the first item's +0, +4, +8 (the original doesn't step through the items), r7 = four copies of the float at `0x82000A34` at the frame's +80, r9 = 0, f1 = that float (r8, unset by the original, isn't read: 0). Returns the count. Menus only. The device's native setters (`device-state.md`) and render target getters (`graphics-resources.md`) are called as plain C++ (the single commands' precedent, `single-commands.md`); everything else is a guest call from a frame made where the original makes its own, so the adapters and our renderer's wraps run as before. No harness (the render path): checked by frame dumps against `--native_replay_commands=false` (attract race and the pad replay's tuning shop: the same `draws.txt`, pixels within run-to-run noise) and the race and pad replay with no error lines. Returns r3 as the original. |
| `sub_825909E8` | `Command::EndTiling` (33) | Dropped | Dropped: the 360 command replay is gone since the shader rework's step 5 (2026-12-18); the game draws through our packet (`src/draws/`). Before: Overridden: the wrap (`REPLAY_COUNTED_HANDLER`, `src/native/replay_hooks.cpp`: the stats logger and the native renderer see every command, `g_current_command` set around it) is kept, and inside it the handler's work is its plain C++ (`src/graphics/replay_commands.h`, `--native_replay_commands`, on by default, falling back to the original; 2026-11-15, read from `generated/`): r4 times `Device::EndTiling` (`sub_825BF200`, a guest call) with r4 = the first item's +0, r5 = 0, r6 = +4, r7 as 32's, r9 = r10 = 0, f1 that float. Returns the count. Menus only. The device's native setters (`device-state.md`) and render target getters (`graphics-resources.md`) are called as plain C++ (the single commands' precedent, `single-commands.md`); everything else is a guest call from a frame made where the original makes its own, so the adapters and our renderer's wraps run as before. No harness (the render path): checked by frame dumps against `--native_replay_commands=false` (attract race and the pad replay's tuning shop: the same `draws.txt`, pixels within run-to-run noise) and the race and pad replay with no error lines. Returns r3 as the original. |
| `sub_82590A68` | `Command::SaveSurfaces` (34) | Dropped | Dropped: the 360 command replay is gone since the shader rework's step 5 (2026-12-18); the game draws through our packet (`src/draws/`). Before: Plain C++ in `src/graphics/replay_commands.cpp` (wrap in `src/hooks/replay_commands.cpp`). Since 2026-11-27 (`docs/archived_docs/pc-renderer.md`, step 3): render targets 0-3 and the depth surface as `render::` has them bound, each `refcount::AddRef`ed as `Device::GetRenderTarget` and `GetDepthStencilSurface` do, saved at `0x8296BD60` (+24 to +36, +40), then `render::SaveTargets`. The device's viewport (`Device::GetViewport`, which only this read) is no longer saved. Before: the device's viewport, targets and depth surface through the device's getters. Checked by the tick replay and the pad replay with dumps (the tuning shop's tiled view). Returns r4. |
| `sub_82590AD0` | `Command::RestoreSavedSurfaces` (35) | Dropped | Dropped: the 360 command replay is gone since the shader rework's step 5 (2026-12-18); the game draws through our packet (`src/draws/`). Before: Plain C++ in `src/graphics/replay_commands.cpp` (wrap in `src/hooks/replay_commands.cpp`). Since 2026-11-27 (`docs/archived_docs/pc-renderer.md`, step 3) only `render::RestoreTargets`. Before: `SetRenderTarget_External` for targets 0-3, `SetDepthStencilSurface` and `SetViewport` from what 34 saved. Returns r4. |
| `sub_822AE1D0` |  | Dropped | One of the draw's packet writers (r3 the device): the dirty shader constants' 64-byte blocks copied into packets. Read 2026-11-15 (`generated/`): it writes only GPU packets into the command buffer, the write position (+40) and, when the buffer is full, the segment's end (`sub_8229EF48`), which nothing reads since the emulated GPU went (our kick looks only for fences and interrupts; `--native_renderer_check_draw_writes` found no other device field changed, "The indexed draw without its packets" in `../native-renderer.md`). Its work is Dropped by the graphics rule, always since the PC renderer's step 3 (2026-11-27: `--native_draw_packets`, `--native_renderer_check_draw_writes` and the fallback to the original removed): an entry in `src/hooks/draw_packets.cpp` that leaves r3 as the device; the renderer no longer marks registers to read again (it reads no register shadow). Callers: `DrawVertices`, `BeginVertices`, `BeginIndexedVertices`, `DrawIndexedVertices` (predicated or the library's path), `Device::Resolve`, `Device::Clear`'s worker, `Device::EndTiling`, and the device's native flushes (`device-state.md`). Checked by frame dumps against the flag off (attract race and the pad replay's tuning shop: the same `draws.txt`, pixels within run-to-run noise), no error lines. |
| `sub_822ADE30` |  | Dropped | One of the draw's packet writers (r3 the device): register blocks from the shadow into packets (r4 the mask, r5 the first register, r6 the shadow; through `sub_822ADB50`, which ends the segment when full). Read 2026-11-15 (`generated/`): it writes only GPU packets into the command buffer, the write position (+40) and, when the buffer is full, the segment's end (`sub_8229EF48`), which nothing reads since the emulated GPU went (our kick looks only for fences and interrupts; `--native_renderer_check_draw_writes` found no other device field changed, "The indexed draw without its packets" in `../native-renderer.md`). Its work is Dropped by the graphics rule, always since the PC renderer's step 3 (2026-11-27: `--native_draw_packets`, `--native_renderer_check_draw_writes` and the fallback to the original removed): an entry in `src/hooks/draw_packets.cpp` that leaves r3 as the device; the renderer no longer marks registers to read again (it reads no register shadow). Callers: `DrawVertices`, `BeginVertices`, `BeginIndexedVertices`, `DrawIndexedVertices` (predicated or the library's path), `Device::Resolve`, `Device::Clear`'s worker, `Device::EndTiling`, and the device's native flushes (`device-state.md`). Checked by frame dumps against the flag off (attract race and the pad replay's tuning shop: the same `draws.txt`, pixels within run-to-run noise), no error lines. |
| `sub_822ADEF0` |  | Dropped | One of the draw's packet writers (r3 the device): a second set of register blocks into packets. Read 2026-11-15 (`generated/`): it writes only GPU packets into the command buffer, the write position (+40) and, when the buffer is full, the segment's end (`sub_8229EF48`), which nothing reads since the emulated GPU went (our kick looks only for fences and interrupts; `--native_renderer_check_draw_writes` found no other device field changed, "The indexed draw without its packets" in `../native-renderer.md`). Its work is Dropped by the graphics rule, always since the PC renderer's step 3 (2026-11-27: `--native_draw_packets`, `--native_renderer_check_draw_writes` and the fallback to the original removed): an entry in `src/hooks/draw_packets.cpp` that leaves r3 as the device; the renderer no longer marks registers to read again (it reads no register shadow). Callers: `DrawVertices`, `BeginVertices`, `BeginIndexedVertices`, `DrawIndexedVertices` (predicated or the library's path), `Device::Resolve`, `Device::Clear`'s worker, `Device::EndTiling`, and the device's native flushes (`device-state.md`). Checked by frame dumps against the flag off (attract race and the pad replay's tuning shop: the same `draws.txt`, pixels within run-to-run noise), no error lines. |
| `sub_822AE070` |  | Dropped | One of the draw's packet writers (r3 the device): the dirty fetch constants into packets (r4 the mask). Read 2026-11-15 (`generated/`): it writes only GPU packets into the command buffer, the write position (+40) and, when the buffer is full, the segment's end (`sub_8229EF48`), which nothing reads since the emulated GPU went (our kick looks only for fences and interrupts; `--native_renderer_check_draw_writes` found no other device field changed, "The indexed draw without its packets" in `../native-renderer.md`). Its work is Dropped by the graphics rule, always since the PC renderer's step 3 (2026-11-27: `--native_draw_packets`, `--native_renderer_check_draw_writes` and the fallback to the original removed): an entry in `src/hooks/draw_packets.cpp` that leaves r3 as the device; the renderer no longer marks registers to read again (it reads no register shadow). Callers: `DrawVertices`, `BeginVertices`, `BeginIndexedVertices`, `DrawIndexedVertices` (predicated or the library's path), `Device::Resolve`, `Device::Clear`'s worker, `Device::EndTiling`, and the device's native flushes (`device-state.md`). Checked by frame dumps against the flag off (attract race and the pad replay's tuning shop: the same `draws.txt`, pixels within run-to-run noise), no error lines. |
| `sub_822ADC08` |  | Dropped | One of the draw's packet writers (r3 the device): the HiZ and surface set-up packets (register `0x2203` = r5, the bound surfaces against the tiling's saved ones, per tile when tiling); returns its mask r4 with bit 8 cleared. Read 2026-11-15 (`generated/`): it writes only GPU packets into the command buffer, the write position (+40) and, when the buffer is full, the segment's end (`sub_8229EF48`), which nothing reads since the emulated GPU went (our kick looks only for fences and interrupts; `--native_renderer_check_draw_writes` found no other device field changed, "The indexed draw without its packets" in `../native-renderer.md`). Its work is Dropped by the graphics rule, always since the PC renderer's step 3 (2026-11-27: `--native_draw_packets`, `--native_renderer_check_draw_writes` and the fallback to the original removed): an entry in `src/hooks/draw_packets.cpp` that leaves r3 as the device (its mask with bit 8 cleared); the renderer no longer marks registers to read again (it reads no register shadow). Callers: `DrawVertices`, `BeginVertices`, `BeginIndexedVertices`, `DrawIndexedVertices` (predicated or the library's path), `Device::Resolve`, `Device::Clear`'s worker, `Device::EndTiling`, and the device's native flushes (`device-state.md`). Checked by frame dumps against the flag off (attract race and the pad replay's tuning shop: the same `draws.txt`, pixels within run-to-run noise), no error lines. |
| `sub_825BE300` | `DrawVertices` | Overridden | r3 = the device, r4 = the primitive type, r5 = the start vertex, r6 = the vertex count. Not seen in play (our renderer draws nothing for it). Its wrap (`src/native/replay_hooks.cpp`: logged when called outside command 17) is kept, and inside it the work is plain C++ (`graphics::inline_draws::DrawVertices`, `--native_inline_draws`, falling back to the original; 2026-11-15, read from `generated/`): the dirty state's flush (device +0 to +32 cleared, `Device::LoadShaders` `sub_822AED18` through the dispatch table, the native renderer's dirty marks that the dropped packet writers' overrides make, `src/native/draw_packets.cpp`, with the same masks and first registers; the HiZ word +11584), the segment's end (`sub_8229EF48`) when the write position +40 has passed the soft end +48, once per draw of at most 65,535 vertices it's cut into (the type's multiplier and addend at `0x82000950`), +40 stored back. Dropped (the graphics rule): its GPU packets and, under predicated tiling, its draw chain record (+12976), which nothing reads (our kick acts only on fences and interrupts; the chains are never kicked, `predicated-tiling.md`); the write position +40 is left where it was, as the dropped writers leave it. r3 left as the device (its callers, `Command::DrawVertices` and `Single::DrawVertices`, don't read it). Checked by reading (never runs in play). |
| `sub_825BDDC0` | `BeginIndexedVertices` | Overridden | r3 = the device, r4 = the primitive type, r5 a word for its packets, r6 = the vertex count, r7 = the index count, r8 = the index format (bit 0x4: 32-bit indices, else 16-bit), r9 = the stride, r10 = where the index space goes, the stack's +84 where the vertex space goes. Not seen in play (our renderer draws nothing for it). Its wrap (`src/native/replay_hooks.cpp`: logged when called outside command 27) is kept, and inside it the work is plain C++ (`graphics::inline_draws::BeginIndexedVertices`, `--native_inline_draws`, falling back to the original; 2026-11-15, read from `generated/`): the inline stride as `BeginVertices`; the dirty state's flush (device +0 to +32 cleared, `Device::LoadShaders` `sub_822AED18` through the dispatch table, the native renderer's dirty marks that the dropped packet writers' overrides make, `src/native/draw_packets.cpp`, with the same masks and first registers; the HiZ word +11584), the segment's end (`sub_8229EF48`) when the write position +40 has passed the soft end +48; the vertices' and then the indices' space reserved; on success r3 = 0, the shader state's bit 12 set, +13092 = the write position, +13096 the vertex space, +13100 the index space, +13104 and +13108 their words, both stored for the caller; when either fails r3 = 0x8007000E, +40 = the write position, both stored 0. Dropped (the graphics rule): its GPU packets and, under predicated tiling, its draw chain record (+12976), which nothing reads (our kick acts only on fences and interrupts; the chains are never kicked, `predicated-tiling.md`); the write position +40 is left where it was, as the dropped writers leave it. Checked by reading (never runs in play). |
| `sub_8210BA68` | `ActionMapper::AnalogValue` | Overridden | The action mappers' read slot 5 (vtable `0x82007F78`; r3 the mapper, r4 the action id 151-180): f1 = the float at +1132 + 4 × `IndexOf(id)` (the analog values after the u16s at +1072), or the float at `0x82000A34` for an id out of range; r3 left as `IndexOf`'s result. Not seen in play. 96-byte frame. Read in full (2026-11-15). Native: `action_mappers::AnalogValue` (`src/action_mappers/action_mappers.cpp`) behind `--native_action_mappers`, its adapter in `src/hooks/action_mappers.cpp` (reached through the vtable) keeping the `--log_pause_menu` note (moved from `src/debug/pause_menu_log.cpp`); harness `action_mappers`. Since 2026-12-06 (more-native) `lifted::TryDirect` (`src/hooks/direct_calls.cpp`) answers it (slot 5, the analog value) from the caller's registers, with the `--log_pause_menu` note. |
| `sub_8210BED8` | `ActionMapper::HeldBefore` | Overridden | The action mappers' read slot 9 (vtable `0x82007F78`; r3 the mapper, r4 the action id 151-180): bit `IndexOf(id)` of the held-before word (+452), 0 for an id out of range. Not seen in play. 96-byte frame. Read in full (2026-11-15). Native: `action_mappers::HeldBefore` (`src/action_mappers/action_mappers.cpp`) behind `--native_action_mappers`, its adapter in `src/hooks/action_mappers.cpp` (reached through the vtable) keeping the `--log_pause_menu` note (moved from `src/debug/pause_menu_log.cpp`); harness `action_mappers`. |
| `sub_8210BFA8` | `ActionMapper::Released` | Overridden | The action mappers' read slot 11 (vtable `0x82007F78`; r3 the mapper, r4 the action id 151-180): bit `IndexOf(id)` of the released word (+460), 0 for an id out of range. Not seen in play. 96-byte frame. Read in full (2026-11-15). Native: `action_mappers::Released` (`src/action_mappers/action_mappers.cpp`) behind `--native_action_mappers`, its adapter in `src/hooks/action_mappers.cpp` (reached through the vtable) keeping the `--log_pause_menu` note (moved from `src/debug/pause_menu_log.cpp`); harness `action_mappers`. |
| `sub_82597118` | `XPR::GetTexture` | Overridden | r3 = an XPR object, r4 = an index: the r4-th record's resource header (the header block + the record's +4); an index past the count (+20) gives record 0. Any record type, not only textures. Leaf. 20 call sites. Name from SBX-Recomp. r3 is the 64-bit sum of the two zero-extended words (a carry reaches bit 32). Native in `src/models/xpr.cpp` (`models::XprGetTexture`, behind `--native_models`; harness `models`, B7 loop 2026-11-01). Its adapter is the diagnostics' wrap in `src/debug/frame_state_diff.cpp` (`--find_per_frame_state`, `--debug_hide`), kept around the native call, as `Vec4Transform`'s; it stays while recompiled callers reach it (20 call sites). |
| `sub_820C5C88` | `ScenePools::ReleaseB` | Overridden | r3 = the second set, r4 = a pool, r5 = an index: the object (`List::At` on +4944 + 12 × pool, as `(pool + 412) × 12 + set`); when its +16 is 3, its pool's release (0 `SceneCarModel::Release`, 1 `SceneParts::Release`, 2 `SceneCockpit::Release`, 3 `SceneInterior::Release`, 4 `SceneLights::Release`, 5 `SceneWheels::Release`, 6 `SceneTraffic::Release`, 7 `SceneModel::Release`, all in `second-set.md`; nothing for pools past 7), then +16 = 0; otherwise nothing. Returns the release's r3 (the object otherwise). Recursive: `SceneModel::Release` (pool 7) calls it on the scene model's parts and `SceneCockpit::Release` (pool 2) on the cockpit's interior. 15 call sites. The first-set twin is `ScenePools::ReleaseA` (`scene-loaders.md`). Read in full 2026-11-01. Native in `src/second_set/objects.cpp` (`second_set::ReleaseB`, behind `--native_second_set` where the pool's release runs natively: native memcpy, `ReleaseA`'s plain C++ for the pool, the parts' with `--native_material_passes`; `hooks::SecondSetReleaseNative`); where a pool's release isn't native or declines with nothing done (its `ReleaseA` refusing), the original `ReleaseB` from the same frame (`ReleaseCalls::release_b`, a guest call), at the top or nested. Harness `second_set` (a second set with one object of each pool, nested through the scene model and the cockpit; pool 0 left to the original; pool 0 with a first-set car model), B7 loop 2026-11-01. Seen in an attract race (`native running (game)`, with `SceneModel::Release`). Its adapter is the diagnostics' wrap in `src/debug/frame_state_diff.cpp` (`--find_per_frame_state`, `--debug_hide`), kept around the native call, as `XPR::GetTexture`'s; the nested calls from the native releases call the plain C++, not the wrap. It stays while recompiled callers reach it. |
