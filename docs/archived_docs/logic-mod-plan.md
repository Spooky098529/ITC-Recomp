# Plan: logic mods

**Status: planned 2026-12-25, nothing built.** What isn't known is under "To
check first".

## The aim

A player can drop a library (a DLL on Windows, an `.so` on Linux) into a folder,
and it replaces some of the game's functions with its own. We choose which
functions are moddable, and they're listed in one table. The loader puts a mod's
functions in the table, and every call to a moddable function goes through it.

The table is new and only for mods. It's separate from the lifted code's dispatch
table (`src/lifted/lifted.h`), which is keyed by the game's addresses and stays
as it is.

## The table

A struct of typed function pointers, one for each moddable function:

```cpp
struct ModTable {
  double (*VehicleEngineTorque)(schema::VehicleData*, double x);
  double (*VehicleSetBrake)(schema::VehicleData*, double value);
};
```

Each pointer starts out as our own function, set at compile time. So a call needs
no null check, and without mods the game behaves as it does now.

A list of names, with each slot's place and signature, goes with it: the loader
finds a slot by its name. Names are unique, so an overloaded function
(`RigidBodySetVelocity`) needs a name for each version it exposes.

## Making a function moddable

Its body is renamed, and the old name becomes a forwarder:

```cpp
double VehicleEngineTorque_Original(schema::VehicleData* h, double x) {
  // today's body
}

inline double VehicleEngineTorque(schema::VehicleData* h, double x) {
  return g_mods.VehicleEngineTorque(h, x);
}
```

- No call site changes: native callers keep using the name.
- Calls from lifted code, and calls by address, reach the hand port's entry in
  `src/hooks/`. The entry calls the same C++ name, so they go through the table
  too.
- For each function, check that nothing gets around the name: a second copy of the
  logic, a call folded into its caller, or a case in `lifted::TryDirect`
  (`src/hooks/direct_calls.cpp`).
- Only hand ports become moddable. A lifted function is ported by hand first.

## What a mod looks like

It exports one C function:

```cpp
static double (*previous)(VehicleData*, double);

static double MyTorque(VehicleData* h, double x) {
  return previous(h, x) * 1.2;
}

extern "C" bool itc_mod_init(const ItcModApi* api) {
  return api->hook("VehicleEngineTorque", &MyTorque, &previous);
}
```

`previous` is what was in the slot before: our function, or an earlier mod's. A
mod can call it before or after its own work, or not at all. This also lets two
mods hook the same function.

`ItcModApi` is a plain C struct:

| Member | What |
|---|---|
| `version` | The API's version. |
| `hook(name, function, previous)` | Puts a function in the table. False if there's no such name. |
| `log(text)` | Writes to the game's log, with the mod's name. |
| Loads and stores | Read and write the game's memory by its 32-bit addresses, over `src/guest.h`. |
| Pad input | The sticks and buttons (for the second example mod). |
| UI movies | Show or hide one of the game's UI movies (for the second example mod). |

A mod is built against one header, which holds this struct, the moddable
functions' signatures and the structs they take. It needs nothing else of ours.

## The loader

- It loads the enabled libraries in `mods/`, next to the executable, in the order
  that `itc.toml` lists them (below). That order is also the order of the hooks: the
  last one loaded runs first, so it has the last word.
- It runs in `main` after the settings are read and before the game's thread
  starts. The table never changes after that, so it needs no lock.
- It logs each mod, each hook, and every mod it refuses, with the reason. A mod
  that fails to load is skipped, and the game starts without it.
- A library in `mods/` that `itc.toml` doesn't list isn't loaded.

The settings, in `itc.toml` (and in `docs/config.md` and `docs/settings.md`):

| Setting | Default | What |
|---|---|---|
| `enable_mods` | `false` | Loads mods at all. |
| `mods` | `""` | The enabled mods in load order: file names without their extension, separated by commas (`"engine_torque, parking_walk"`). |

`mods` is one string, as the key bindings' lists are.

## The launcher's tab

`itcconfig` gets a "Mods" tab, so nobody has to edit `itc.toml` by hand:

- An "Enable mods" checkbox (`enable_mods`), with a line saying that mods are
  programs and to use only ones you trust.
- A list of the libraries in `mods/`, each with a checkbox to enable it. The enabled
  ones come first, in load order. "Move up" and "Move down" change the order, and a
  note says that where two mods change the same thing, the lower one has the last
  word.
- A mod just dropped in the folder shows up disabled.
- An enabled mod whose file is gone is shown as missing, and can be unchecked.
- "Open mods folder" (made if it isn't there) and "Refresh".

It saves with the other settings, and takes effect when the game next starts.

**The launcher never loads a mod**: that would run its code before the player enabled
it. It lists file names. A mod can come with a text file of the same name
(`engine_torque.toml`: its name, author, version and description), and the tab shows
those instead.

There are two launchers, so the tab is written twice: Qt on Linux
(`itc_recomp/launcher/main_qt.cpp`) and Win32 on Windows (`main_win32.cpp`). Listing
the folder, reading the text files and the `mods` setting go in a shared file. The
Win32 one places its tabs by number (the ray tracing tab is put in at 1 and taken
out), so the new one goes after "Game options".

## What needs care

- **Struct layouts.** The hardest part. A mod that reads `VehicleData` breaks if
  its layout changes. The header carries an API version, raised when a signature or
  an exposed struct changes, and the loader refuses a mod built for another
  version. How the mod reports its version is still to be designed (another
  exported function would do).
- **The game's addresses.** Many functions take a 32-bit address of the game's,
  not a pointer. Functions that take real pointers are nicer to mod, so they come
  first.
- **Speed.** A call through the table can't be inlined. That should be fine for
  functions called a few times per car each step. Tiny functions in hot loops stay
  out of the table unless a mod needs them.
- **Platforms.** A mod is built for each target it supports: Windows x64, 32-bit
  Windows (XP), Linux x64, Linux ARM64. The C interface is what lets a mod use a
  different compiler from ours.
- **Unlock FPS.** With `--delta_time` the race simulation steps every frame, so a
  physics mod must scale by the time step or it behaves differently at higher
  frame rates ([delta-time.md](delta-time.md)).
- **Trust.** A mod is native code and can do anything the player can on their PC.
  The docs for players and the launcher's tab must say so.

## The first functions

Car physics, from `src/car_physics/car_physics.h`. All of these take a
`schema::VehicleData*`:

| Function | What |
|---|---|
| `VehicleEngineTorque` | The torque curve read at an rpm |
| `VehicleSetThrottle` | The throttle, clamped to 0-1 |
| `VehicleSetBrake` | The brake, clamped to 0-1 |
| `VehicleSetHandbrake` | The handbrake, clamped to 0-1 |
| `VehicleSetGearValues` | The current gear's ratio and values |
| `VehicleBrakeTorques` | The brakes' torque on the wheels |
| `VehicleAntiLock` | The anti-lock brakes |
| `VehicleAccumulateTireForces` | The tires' forces added up on the body |
| `VehicleRollingResistance` | Rolling resistance |
| `VehicleSuspensionTorques` | The suspension's torques |

`VehicleRequestShiftUp` and `VehicleRequestShiftDown` are left out: their comments
say they've never been seen in play. `TireMagicFormula` (the tires' grip curve)
would be useful for handling mods, but it takes its coefficients by address.

## The second example: walking around a parking area

The player leaves the menu and walks around the parking area in first person. It
comes after the engine torque mod, which tests the loader with almost no game code.
From reading the code; nothing tried.

**How the parking area works now**
([location-screen.md](functions/location-screen.md)):

- The screen's object, at `[0x82814E50]`, holds the camera's position (+592), its
  target (+608), its roll (+664) and its zoom (+668). `CourseView::Draw`
  (`sub_822282E8`) gives them to the viewport each frame.
- `Scenery::Update` picks the scenery to draw from that viewport, so it should follow
  a camera the mod moves.
- The scenery is probably in meters: the ray tracing renderer's ceiling lamps are at
  3.3 to 3.6 (`src/native/rt_parking_areas.cpp`). The eye would be about 1.7 up.

**The mod:**

1. It hooks `LocationScreen::UpdatePage` (a hand port, `src/location_screen/`), which
   runs the menu page's input. A button starts and stops walking. While walking, the
   original isn't called, so the sticks don't move the menu.
2. The left stick moves the position and the right stick turns the view, written to
   +592 and +608.
3. The menu (UI movie 21) is hidden while walking. Stopping puts the camera and the
   menu back as they were.

**Collision** is the hard part: the track's is loaded only for races
(`TrackCollision::Load`). In stages:

1. None: a free camera, to see what the scenery looks like from everywhere.
2. A flat floor, boundary boxes made by hand for each of the six areas, and a box
   around each parked car.
3. Later, the scenery's triangles, for ramps and pillars. The ray tracing renderer
   keeps a copy of them on the CPU (`kept_`, `src/native/rt_scene.h`); the other
   renderers would need one too.

**Limits:**

- 30 fps, like the rest of the parking area.
- First person only. No walking character's model is known in the docs or the code;
  the archives weren't searched.
- Scenery may be missing or one-sided where the game's camera never looks.

`--parking_area=<n>` starts in one of the six areas ([testing.md](testing.md)). A later
idea: walk up to a car and press a button to open that rival's race menu.

## Steps

1. The table, the forwarders and the loader, with `VehicleEngineTorque` only.
2. An example mod that raises the engine's torque. Check that it changes the
   car, and that with no mods an attract race's digest matches the one from before
   ([testing.md](testing.md)).
3. The rest of the first functions, and the structs they need in the mod header.
4. The version check, the settings and the load order.
5. The launcher's tab, on Linux and Windows.
6. The second example: walking around a parking area, starting as a free camera.
7. A guide for people making mods, with the examples as its start.
8. More functions as mods need them.

## To check first

- Whether `VehicleData` can go in the mod header as it is, or needs a smaller
  struct or accessors. Its generated header includes ours.
- Where the car data that the vehicle points at lives (torque curve, gear
  ratios), and whether a mod can reach it through pointers.
- What some of the first functions' `frame` argument (a stack address) is still
  needed for. A mod shouldn't have to pass it.
- `VehicleEngineTorque` has two native callers (`src/car_physics/vehicle_update.cpp`
  and `src/vehicle/vehicle.cpp`): what the second one uses the torque for.
- That the ThinLTO builds keep the table and the loader's calls into a library
  working.

- For the parking area: whether anything else writes the camera while a page is
  shown (the page transitions do; `UpdatePage` doesn't run a page during one), and how
  to hide movie 21, which the lifted `LocationScreen::Update` runs.

## Open

What to make moddable after car physics: AI, race rules or something else.
