/* What a logic mod is built against (docs/logic-mods.md): a library in the
 * game's mods folder that replaces some of its functions with its own. This
 * header and itc_mod_structs.h are all it needs, in C or C++.
 *
 *   #include "itc_mod.h"
 *
 *   static ItcFn_VehicleEngineTorque previous;
 *
 *   static double MyTorque(ItcVehicle* vehicle, double x) {
 *     return previous(vehicle, x) * 1.2;
 *   }
 *
 *   ITC_MOD_INIT(api) {
 *     return ITC_HOOK(api, VehicleEngineTorque, MyTorque, &previous);
 *   }
 */

#ifndef ITC_MOD_H
#define ITC_MOD_H

#include <stdint.h>

#include "itc_mod_structs.h"

/* Raised when anything here or in itc_mod_structs.h changes. The game refuses
 * a mod built for another version. */
#define ITC_MOD_API_VERSION 2

/* What the menu page's input was called with: only passed on to the previous
 * function. */
typedef struct ItcParkingAreaPage ItcParkingAreaPage;

/* An AI driver, by its address in the game's memory: for the api's functions. */
typedef uint32_t ItcAiDriver;

/* --- The functions a mod can replace ---------------------------------------
 *
 * ITC_MOD_FUNCTIONS(X) runs X(returns, name, (parameters), (arguments)) on
 * each. All of them are called on the game's logic thread.
 *
 * The cars' (every car in a race; ItcVehicle's fields are the car's state):
 *
 * VehicleEngineTorque: the engine's torque at an rpm, x (0 to 1 of the rev
 *   limit). Asked several times a step, for the gears not in use and the oil's
 *   heat too: keep it 0 or more, and don't count its calls.
 * VehicleSetThrottle, VehicleSetBrake, VehicleSetHandbrake: the driver's (or
 *   the AI's) input, 0 to 1, stored in the vehicle. Return what was stored.
 * VehicleSetGearValues: the ratios of the vehicle's gear, on a gear change.
 * VehicleSuspensionTorques: the suspension's torques on the body. Return what
 *   the previous function returns, or 1 without calling it.
 * VehicleAntiLock, VehicleBrakeTorques: the brakes, in this order.
 * VehicleAccumulateTireForces: the tires' forces added to the step's.
 * VehicleRollingResistance: the wheels' rolling resistance.
 *
 * With "Unlock FPS" the physics steps every frame, not 30 times a second:
 * scale what builds up over time by the vehicle's dt (the step's time) or
 * substep_dt (a part of the step's).
 *
 * The parking area's:
 *
 * ParkingAreaInput: the menu page's input, 30 times a second while a page is
 *   shown (not while it changes to another). Without a call of the previous
 *   function the menu doesn't react.
 *
 * The career's, after a race that's won. Rivals are known by number. Prizes are in
 * thousands, and go into the player's save: they stay there without the mod.
 *
 * OpponentPrize: the prize for one of the rivals beaten.
 * OpponentBonus: the bonus for the first win against it (0 for most).
 *
 * The AI drivers':
 *
 * AiLoadSkill: sets a driver's skill as it starts to race (every tick for the car
 *   the AI drives in the player's place). Call the previous function, then change
 *   what it set with get_ai_skill and set_ai_skill. */
#define ITC_MOD_FUNCTIONS(X)                                                      \
  X(double, VehicleEngineTorque, (ItcVehicle * vehicle, double x), (vehicle, x))  \
  X(double, VehicleSetThrottle, (ItcVehicle * vehicle, double value), (vehicle, value))  \
  X(double, VehicleSetBrake, (ItcVehicle * vehicle, double value), (vehicle, value))     \
  X(double, VehicleSetHandbrake, (ItcVehicle * vehicle, double value), (vehicle, value)) \
  X(void, VehicleSetGearValues, (ItcVehicle * vehicle), (vehicle))                \
  X(uint32_t, VehicleSuspensionTorques, (ItcVehicle * vehicle), (vehicle))        \
  X(void, VehicleAntiLock, (ItcVehicle * vehicle), (vehicle))                     \
  X(void, VehicleBrakeTorques, (ItcVehicle * vehicle), (vehicle))                 \
  X(void, VehicleAccumulateTireForces, (ItcVehicle * vehicle), (vehicle))         \
  X(void, VehicleRollingResistance, (ItcVehicle * vehicle), (vehicle))            \
  X(void, ParkingAreaInput, (const ItcParkingAreaPage* page), (page))             \
  X(uint32_t, OpponentPrize, (uint32_t rival), (rival))                           \
  X(uint32_t, OpponentBonus, (uint32_t rival), (rival))                           \
  X(void, AiLoadSkill, (ItcAiDriver driver), (driver))

/* Each one's type: ItcFn_VehicleEngineTorque, ... */
#define ITC_MOD_TYPE_(returns, name, parameters, arguments) typedef returns(*ItcFn_##name) parameters;
ITC_MOD_FUNCTIONS(ITC_MOD_TYPE_)

typedef void (*ItcAnyFunction)(void);

/* --- The pad ---------------------------------------------------------------- */

enum {
  ITC_PAD_UP = 0x0001,
  ITC_PAD_DOWN = 0x0002,
  ITC_PAD_LEFT = 0x0004,
  ITC_PAD_RIGHT = 0x0008,
  ITC_PAD_START = 0x0010,
  ITC_PAD_BACK = 0x0020,
  ITC_PAD_LEFT_STICK = 0x0040,
  ITC_PAD_RIGHT_STICK = 0x0080,
  ITC_PAD_LB = 0x0100,
  ITC_PAD_RB = 0x0200,
  ITC_PAD_A = 0x1000,
  ITC_PAD_B = 0x2000,
  ITC_PAD_X = 0x4000,
  ITC_PAD_Y = 0x8000
};

typedef struct ItcPad {
  uint32_t buttons; /* ITC_PAD_ bits held */
  float left_x;     /* -1 to 1, right and up positive; no dead zone */
  float left_y;
  float right_x;
  float right_y;
  float left_trigger; /* 0 to 1 */
  float right_trigger;
} ItcPad;

/* Where a thing is and how it's turned: its x, y (up) and z axes and its place in
 * the world, each a row (x, y, z and a fourth to ignore). */
typedef struct ItcMatrix {
  float x[4];
  float y[4];
  float z[4];
  float place[4];
} ItcMatrix;

/* How an AI driver drives. */
typedef struct ItcAiSkill {
  int32_t rival;          /* its number, -1 without one (don't change it) */
  int32_t top_speed;      /* the most it aims for, in km/h; 500 is no limit */
  int32_t throttle_limit; /* percent, 0 to 100 */
  int32_t cornering;      /* -100 to 100, for the speed it takes corners at */
  int32_t pace;           /* -100 to 100, raises or lowers the speed it aims for */
} ItcAiSkill;

typedef struct ItcTriangle {
  float corners[3][3]; /* x, y (up), z, in meters */
} ItcTriangle;

/* --- The game's side --------------------------------------------------------
 *
 * Every function takes the api it's called through. hook and keep_scene work only
 * in ITC_MOD_INIT; the others only in the replaced functions, once the game runs
 * (log in both). */
typedef struct ItcModApi ItcModApi;
struct ItcModApi {
  uint32_t version; /* ITC_MOD_API_VERSION */

  /* Puts `function` in place of the game's function `name`; *previous becomes
   * what was there: the game's own, or an earlier mod's. 0 (and a line in the
   * log) when there's no such function. Use ITC_HOOK, which checks the types. */
  int (*hook)(const ItcModApi* api, const char* name, ItcAnyFunction function,
              ItcAnyFunction* previous);

  /* A line in the game's log (log_level = "info" shows it), with the mod's name. */
  void (*log)(const ItcModApi* api, const char* text);

  /* The game's memory, by its own 32-bit addresses. An address that isn't the
   * game's ends the program, and the log names it. */
  uint8_t (*load_u8)(const ItcModApi* api, uint32_t address);
  uint16_t (*load_u16)(const ItcModApi* api, uint32_t address);
  uint32_t (*load_u32)(const ItcModApi* api, uint32_t address);
  float (*load_float)(const ItcModApi* api, uint32_t address);
  void (*store_u8)(const ItcModApi* api, uint32_t address, uint8_t value);
  void (*store_u16)(const ItcModApi* api, uint32_t address, uint16_t value);
  void (*store_u32)(const ItcModApi* api, uint32_t address, uint32_t value);
  void (*store_float)(const ItcModApi* api, uint32_t address, float value);

  /* What the game last read of a player's pad (0 to 3), the menu keys when the
   * keyboard is player 1. 0 when there's none. */
  int (*pad)(const ItcModApi* api, uint32_t player, ItcPad* pad);

  /* Hides one of the game's UI movies (menus and overlays, by their number), or
   * shows it again. A hidden one stands still. */
  void (*hide_ui_movie)(const ItcModApi* api, uint32_t number, int hidden);

  /* Asks for the scene's geometry to be kept, for get_scene: only in
   * ITC_MOD_INIT. It takes memory (a race's course is large), so only mods that
   * use it should. */
  void (*keep_scene)(const ItcModApi* api);

  /* The scene's geometry near a place, to collide with: the triangles whose bounds
   * touch the box from `low` to `high`, at most `most` of them: how many. It's the
   * scenery the game has loaded, in races and parking areas (the garage's stage
   * isn't scenery): what's drawn, with either side out and some of it twice, and
   * without the cars. None without keep_scene. */
  uint32_t (*get_scene)(const ItcModApi* api, const float low[3], const float high[3],
                        ItcTriangle* triangles, uint32_t most);

  /* Where the scene's cars are, in races, parking areas and the garage, at most
   * `most` of them: how many. Not the traffic. */
  uint32_t (*get_cars)(const ItcModApi* api, ItcMatrix* cars, uint32_t most);

  /* An AI driver's skill (AiLoadSkill). It lasts until the driver's next start. */
  void (*get_ai_skill)(const ItcModApi* api, ItcAiDriver driver, ItcAiSkill* skill);
  void (*set_ai_skill)(const ItcModApi* api, ItcAiDriver driver, const ItcAiSkill* skill);

  /* Options for the player, in the window F2 opens over the game: only in
   * ITC_MOD_INIT. Each changes a variable of the mod's, which must stay where it is;
   * its value then is the default. Changes are kept in mods/<mod>.cfg by the label,
   * and what was kept is in the variable when these return. They're made between
   * ticks, on the thread the hooks run on. 1 if added, else 0 (the log says why). */
  int (*option_checkbox)(const ItcModApi* api, const char* label, int32_t* value);
  int (*option_slider)(const ItcModApi* api, const char* label, float* value, float least,
                       float most);
  int (*option_slider_whole)(const ItcModApi* api, const char* label, int32_t* value,
                             int32_t least, int32_t most);
  /* `value`: which of the `count` names, from 0. */
  int (*option_choice)(const ItcModApi* api, const char* label, int32_t* value,
                       const char* const* names, uint32_t count);
  int (*option_button)(const ItcModApi* api, const char* label, void (*pressed)(void));
};

/* --- The mod's side --------------------------------------------------------- */

#ifdef _WIN32
#define ITC_MOD_EXPORT_ __declspec(dllexport)
#else
#define ITC_MOD_EXPORT_ __attribute__((visibility("default")))
#endif
#ifdef __cplusplus
#define ITC_MOD_C_ extern "C"
#else
#define ITC_MOD_C_
#endif

/* The mod's start, once, before the game's: hook functions and return nonzero.
 * Returning 0 refuses to load: the mod's hooks are taken out again. Keep `api`,
 * it stays valid. */
#define ITC_MOD_INIT(api)                                                                 \
  ITC_MOD_C_ ITC_MOD_EXPORT_ uint32_t itc_mod_api_version(void) { return ITC_MOD_API_VERSION; } \
  ITC_MOD_C_ ITC_MOD_EXPORT_ int itc_mod_init(const ItcModApi* api)

/* api->hook with the function's and previous's types checked. */
#define ITC_HOOK(api, name, function, previous)                                    \
  ((api)->hook((api), #name, (ItcAnyFunction)(1 ? (function) : (ItcFn_##name)0),   \
               (ItcAnyFunction*)(1 ? (previous) : (ItcFn_##name*)0)))

#endif /* ITC_MOD_H */
