# Logic mods

A logic mod changes how the game plays: how cars handle, what races pay, which
rivals appear, how the AI drives. It's a folder with a small library (a `.dll` on
Windows, an `.so` on Linux) that replaces some of the game's functions with its own.

- [Using mods](#using-mods)
- [Making your first mod](#making-your-first-mod)
- [Replacing functions](#replacing-functions)
- [What can be replaced](#what-can-be-replaced)
- [What a mod can ask the game for](#what-a-mod-can-ask-the-game-for)
- [Options for the player](#options-for-the-player)
- [Things to watch for](#things-to-watch-for)
- [Finding problems](#finding-problems)
- [The examples](#the-examples)
- [For work on the game itself](#for-work-on-the-game-itself)

A mod can also replace the game's files, with or without code
([file-mods.md](file-mods.md)). Mods can't yet add files or draw
anything of their own.

## Using mods

**A mod is a program. It can do anything on your PC that you can, so only use ones
you trust.**

1. Put the mod's folder in the `mods` folder next to the game. The **Mods** tab of the
   settings window (`itcconfig`) has a button that opens it.
2. In that tab, turn mods on and check the ones you want.
3. Start the game. **F2** opens a window with the mods' options.

Mods load from the top of the list down. Where two change the same thing, the lower
one has the last word.

Changes take effect the next time the game starts. To remove a mod, uncheck it. What
it changed in your save (money, unlocked cars, the day) stays there, so back up the
`saves` folder before trying a mod that touches your career.

Mods need the normal 64-bit builds. The compat and Windows XP builds don't load them.
A mod also has to be built for your system: a Windows mod doesn't work on Linux, nor
the other way around.

The settings behind the tab are `enable_mods` and `mods` ([config.md](config.md#mods)).

## Making your first mod

You need a C or C++ compiler for 64-bit programs, and two files: `itc_mod.h` and
`itc_mod_structs.h`. They're in the game's `mods/sdk` folder, with this guide and the
examples' code (in the repo, `itc_recomp/mod_sdk/`). You don't need to build the game. The headers and
examples are under the MIT license (`LICENSE.txt` beside them), so your mod can have any
license you like.

Put this in `my_mod.c`, next to those two files:

```c
#include "itc_mod.h"

static float power = 150.0f; /* percent */

static ItcFn_VehicleEngineTorque previous;

static double EngineTorque(ItcVehicle* vehicle, double x) {
  return previous(vehicle, x) * power * 0.01;
}

ITC_MOD_INIT(api) {
  api->option_slider(api, "Engine power (%)", &power, 50, 300);
  api->log(api, "hello from my mod");
  return ITC_HOOK(api, VehicleEngineTorque, EngineTorque, &previous);
}
```

Compile it:

| Compiler | Command |
|---|---|
| Linux, gcc or clang | `gcc -shared -fPIC -O2 -o my_mod.so my_mod.c -lm` |
| Windows, Visual Studio (its "x64 Native Tools" prompt) | `cl /LD /O2 my_mod.c` |
| Windows, clang | `clang -shared -O2 -o my_mod.dll my_mod.c` |

Make a folder for it in the game's `mods` folder, `mods/my_mod`, and put the library
there with a text file, `MOD.xml`:

```xml
<Mod Id="my_mod" Name="My mod" Version="1.0" Author="You" Game="itc">
  <Description>More power for every car.</Description>
  <Code Windows="my_mod.dll" Linux="my_mod.so"/>
</Mod>
```

`Code` names the library for each system. Leave out the one you haven't built: the mod
then says it isn't made for that system. `Game="itc"` says which game
it's for.

Turn the mod on in the **Mods** tab. Every car now has half as much torque again, and F2
has a slider for it.

The folder's name is the mod's name in the settings and the log. It can't have a comma
in it.

## Replacing functions

`ITC_MOD_INIT` runs once, before the game starts. It's where a mod replaces functions,
with `ITC_HOOK`:

```c
ITC_HOOK(api, VehicleEngineTorque, EngineTorque, &previous)
```

From then on the game calls your `EngineTorque` wherever it would have called its own.
`previous` is what was there before: the game's function, or that of a mod loaded
earlier. The compiler checks that your function has the right parameters: each
function has a type, `ItcFn_<name>`.

You can:

- **change what goes in**: call `previous` with other values;
- **change what comes out**: call `previous`, then change its answer or what it wrote;
- **replace it**: don't call `previous`. Mods loaded before yours that replaced the
  same function then don't run either, so do this only when you mean to.

Return nonzero from `ITC_MOD_INIT` when all went well. Returning 0 means the mod
can't run: its replacements are taken out again and the game goes on without it. Keep
the `api` pointer; you need it for everything else.

Some functions take a `call` argument. It's something the game's own function needs:
pass it on to `previous` as it is.

## What can be replaced

`itc_mod.h` has the full description of each: what it does, when it's called, and
what to return.

### Cars and physics

Each gets the car as an `ItcVehicle*`, whose fields you can read and change: speed,
controls, wheels, forces. They run for **every** car in a race, not just the player's.

| Function | What it works out |
|---|---|
| `VehiclePhysicsStep` | A car's whole step. It runs most of the ones below, and is the place for something you do once a step |
| `VehicleSteerTowards` | The player's steering |
| `VehicleSetSteering` | An AI driver's steering |
| `VehicleSetThrottle`, `VehicleSetBrake`, `VehicleSetHandbrake` | The pedals and the handbrake |
| `VehicleUpdateSteering` | The front wheels' angles |
| `VehicleSuspensionSpring` | One wheel's spring and damper |
| `VehicleSuspensionTorques` | The suspension's push on the body |
| `VehicleEngineTorque` | The engine's torque at an rpm |
| `VehicleSetGearValues` | The gear's ratios, on a gear change |
| `VehicleUpdateDrivetrain` | The torque's way to the wheels, and their spin |
| `VehicleAntiLock`, `VehicleBrakeTorques` | The brakes |
| `VehicleUpdateTireGrip` | How much each tire can hold |
| `VehicleUpdateTireForces` | Each tire's slip, and its push sideways and forward |
| `VehicleAccumulateTireForces` | The tires' pushes added up |
| `VehicleRollingResistance` | Rolling resistance |
| `VehicleUpdateAero` | Drag and downforce |
| `VehicleApplyForces` | All of it applied to the car, which then moves |

To change only the player's car, note which one it is: the game calls
`VehicleSteerTowards` for a car the player drives and `VehicleSetSteering` for one the
AI does. `alternate_handling` and `drift_nitrous` do this.

### Career

| Function | What it does |
|---|---|
| `RacePrize` | Works out a race's payout |
| `OpponentPrize`, `OpponentBonus` | The prize for a rival, and the bonus for the first win |
| `OpponentAvailable` | Whether a rival can appear now |
| `ConditionMet` | Whether a condition is met, for rivals and unlocks |
| `CareerNextDay` | Goes to the next day |
| `CareerNewGame` | Sets a save up for a new career |
| `CareerRestart` | Starts a new career that keeps the garage, money and unlocks |
| `CarDealerOpen` | Fills the dealer's lists as it opens |
| `CarPrice` | What the dealer asks for a car |
| `SalePrice` | What one of the player's cars sells for |

### Races, AI and the camera

| Function | What it does |
|---|---|
| `RaceGo`, `RaceEnd` | The start of a race, after the countdown, and its end |
| `CourseRoute` | Where a race starts and finishes |
| `AiLoadSkill` | Sets how well an AI driver drives |
| `AiDriveCar` | Works out an AI driver's throttle, brake and steering |
| `ChaseCameraUpdate` | Places the camera behind the car |

### Parking areas

| Function | What it does |
|---|---|
| `ParkingAreaInput` | The parking area menu's input |

## What a mod can ask the game for

These are in `api`, and each takes `api` as its first argument. Use them inside your
replaced functions, not in `ITC_MOD_INIT`, except where the table says so.

| For | Functions |
|---|---|
| The log | `log` (also in `ITC_MOD_INIT`) |
| Money and the day | `get_money`, `add_money`, `get_day` |
| Cars at the dealer | `car_unlocked`, `unlock_car` |
| A car's record: its price, engine, tires and the rest | `car_spec`, then `load_...` and `store_...` |
| The race, and who's in it | `get_race`, `racer_vehicle`, `racer_driver` |
| What a function works on | `get_race_prize`, `set_race_prize`, `get_condition`, `get_input`, `set_input`, `get_camera`, `set_camera`, `get_ai_skill`, `set_ai_skill` |
| The player's pad | `pad` |
| The scenery's geometry and where the cars are | `keep_scene` (only in `ITC_MOD_INIT`), `get_scene`, `get_cars` |
| Hiding a menu or overlay | `hide_ui_movie` |
| The game's memory, by address | `load_u8`, `load_u16`, `load_u32`, `load_float`, and `store_...` for each |

The memory functions reach whatever the game has loaded, if you know where it is.
[known-data.md](known-data.md) lists what's been worked out. `car_spec` changes the
table in memory and never the game's files, so the changes are gone when the game
closes.

For example, this pays double for every race:

```c
static const ItcModApi* itc;
static ItcFn_RacePrize previous;

static void Prize(uint32_t machine, uint32_t prize) {
  ItcRacePrize p;
  previous(machine, prize);
  itc->get_race_prize(itc, prize, &p);
  p.opponents *= 2;
  p.distance *= 2;
  itc->set_race_prize(itc, prize, &p);
}

ITC_MOD_INIT(api) {
  itc = api;
  return ITC_HOOK(api, RacePrize, Prize, &previous);
}
```

## Options for the player

Add these in `ITC_MOD_INIT`, and they show up in the F2 window under your mod's name:

| Function | What the player gets |
|---|---|
| `option_checkbox` | A check box (an `int32_t`, 0 or 1) |
| `option_slider`, `option_slider_whole` | A slider (a `float`, or an `int32_t`) |
| `option_number` | A field to type a whole number into |
| `option_choice` | A list to pick from |
| `option_button` | A button that calls your function |

Each works on a variable of yours, which must stay where it is: make it `static`. Its
value at the start is the default. The game changes it when the player does, saves it
in `mods/<mod>.toml`, and puts it back the next time. Options are saved by their label,
so renaming one loses what the player had set.

## Things to watch for

- **The player's save.** Money, unlocked cars, the day and the price a car was bought
  at are saved with the career, and stay when your mod is gone. Say so in your
  description.
- **Unlock FPS.** With it on (`delta_time`), the physics runs every frame, so its
  steps get shorter as the frame rate goes up. Scale anything that builds up over time
  by the step: the vehicle's `dt`, or `substep_dt` in the functions that run several
  times a step (`itc_mod.h` says which). Try your mod with it on and off.
- **The AI uses the same physics.** Less grip for everyone can put opponents into
  walls. Change only the player's car if that's what you mean.
- **Don't hold the game up.** Your functions run in the middle of the game's work, some
  of them many times a frame. Don't wait, read files or log on every call.
- **Don't keep pointers.** An `ItcVehicle*` or an address is good while the race it came
  from goes on. The game reuses them for other cars later.
- **Versions.** A mod keeps working in later versions of the game without being compiled
  again. An older game than the headers you built it with refuses it, so use the headers
  of the oldest version you want it to work in. Two things have no such promise: the game's
  memory by address (`load_...` and `store_...`), and fields named `unknown_...`, which get
  a proper name once it's known what they are.

## Finding problems

Set `log_level = "info"` in `itc.toml`. The newest file in the `logs` folder then says
which mods loaded, what each one replaced, and why one was refused:

```
mods: my_mod: hooked VehicleEngineTorque
mods: loaded my_mod
mods: 1 of 1 loaded
```

| The log says | What it means |
|---|---|
| `there's no mods/.../MOD.xml` | The name in `mods` isn't a folder there, or it has no `MOD.xml` |
| `its code isn't built for ...` | `MOD.xml`'s `<Code>` doesn't name a library for this system |
| `not a mod (no ITC_MOD_INIT)` | It's some other library |
| `it needs a newer version of the game` | It was built with newer headers than the game's |
| `too old: it needs an update from its author` | The game no longer has something it relies on. Compile it again with the new headers |
| `built for another kind of Windows program` | It's a 32-bit library |
| `it refused to start` | Its `ITC_MOD_INIT` returned 0: often a replacement that failed, on the line above |
| `an access at ..., in no block` | A `load_...` or `store_...` with a bad address. The game stops there |

These start the game somewhere useful for testing, from a terminal in the game's folder:

| Option | Where |
|---|---|
| `--garage` | Your garage, with your save. Nothing is saved |
| `--parking_area=1` to `6` | A parking area, on a new game. Nothing is saved |
| `--attract_race` | A race between AI cars |

## The examples

Their code is in `mods/sdk/examples` (in the repo, `itc_recomp/mod_sdk/examples/`). All
but `engine_torque` come with the game, ready to turn on. To build one yourself, from
its folder, tell the compiler where the headers are:

```sh
gcc -shared -fPIC -O2 -I../.. -o drift_nitrous.so drift_nitrous.c -lm
```

With `cl` that's `/I..\..`, and with clang on Windows `-I../..`.

| Mod | What it does | What it shows |
|---|---|---|
| `engine_torque` | Twice the torque for every car | The smallest mod there is |
| `unlock_cut_cars` | Puts four cars cut from the game at the dealer in a new career, at prices you choose | The career, a car's record, typed options |
| `alternate_handling` | Handling closer to a racing simulator's, for the player | Changing the physics, the player's car only, something kept for each car |
| `drift_nitrous` | Drifting refills the nitrous | Something done every step |
| `parking_walk` | Walk around the parking areas | Input, the camera, the scenery's geometry, hiding menus |

## For work on the game itself

The code is in `itc_recomp/src/mods/`:

| File | What |
|---|---|
| `mod_table.h`, `mod_table.cpp` | The table: a pointer for each function mods can replace, the game's own until a mod puts another there. Separate from the lifted code's dispatch table |
| `loader.cpp` | Loads the mods `mods` lists, in `main`, before the game's thread starts. The table never changes after that |
| `api_functions.cpp` | The functions in `ItcModApi` |
| `scene.cpp`, `ui.h` | The scenery kept for `get_scene`, and the hidden UI movies |
| `options.cpp`, `overlay.cpp` | The options, and F2's window (drawn by `src/native/overlay_draw.*`) |

**To make another function replaceable.** It has to be native C++: port a lifted one
first. Then:

1. Rename its body to `<Name>_Original`, and make its name an inline function that
   calls `ITC_MODDABLE(<Name>)(...)`. No caller changes.
2. Add it at the end of `ITC_MODDABLE_FUNCTIONS` (`mod_table.h`) and, in the same
   place, `ITC_MOD_FUNCTIONS` (`mod_sdk/itc_mod.h`), with a description. Outside the
   physics, add a `using` line in `mod_table.cpp` and a stand-in in
   `unit_tests/stubs.cpp`.
3. Leave out arguments a mod has no use for. What the body still needs (a stack
   position, the caller's callbacks) goes in one opaque `call` argument.
4. Check that nothing gets around the name: another copy of the logic, or a call by
   address that doesn't end in it.
5. Raise `ITC_MOD_API_VERSION` (once for each release of the game that adds something) and
   run `itc_recomp/tools/mod_api_lock.py`.
6. Tag its row in `docs/functions/` **Moddable**, and run
   `itc_recomp/tools/check_function_statuses.py --mods`.

Tiny functions in hot loops stay out: a call through the table can't be inlined.

### Keeping old mods working

A mod built for an earlier version has to keep working, so what's been released only
gets added to:

- New functions in `ItcModApi` go at its end.
- A replaceable function keeps its name, parameters and meaning. The table's order can
  change: mods find functions by name.
- The structs keep their size and their fields' places. Something more to report gets a
  new struct and a new function.
- What has to change gets a new name, and the old one stays, made from the new.

`src/mods/api_lock.inc` holds all of that as a list the compiler checks, so a change that
breaks a rule doesn't build. `itc_recomp/tools/mod_api_lock.py` adds what's new to it and
never changes what's there. It can't check that a function still means the same.

If something really must go, take its lines out of the list and raise `kOldestApiVersion`
(`src/mods/api_functions.h`): the game then refuses the mods built before it, and says so.

`itc_mod_structs.h` is written from our own structs by `itc_recomp/tools/mod_structs.py`.
The api stays general: something to get a scene, not to walk around a parking area.

`itc_recomp/tools/package_mods.sh` makes the zips' `mods` folder, for the release
workflows. A new example goes in CMake's list, and then it's packaged too.

**`ITC_MODDING_ENABLED`** (CMake, on by default) turns all of it off, which the compat
and 32-bit builds do. The names then call the game's own functions directly.

The first plan is in [archived_docs/logic-mod-plan.md](archived_docs/logic-mod-plan.md).
