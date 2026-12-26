/* What a logic mod is built against (docs/logic-mods.md): a library in the
 * game's mods folder that replaces some of its functions with its own. This
 * header and itc_mod_structs.h are all it needs, in C or C++. Both, and the
 * examples, are under the MIT license (LICENSE.txt).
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

/* The version of all this, which goes into a mod as it's built. It's raised when
 * something is added; nothing already here changes or moves, so a mod keeps working in
 * later versions of the game. An older game refuses it. */
#define ITC_MOD_API_VERSION 3

/* What the menu page's input was called with: only passed on to the previous
 * function. */
typedef struct ItcParkingAreaPage ItcParkingAreaPage;

/* An AI driver, by its address in the game's memory: for the api's functions. */
typedef uint32_t ItcAiDriver;

/* What a function was called with that a mod has no use for: only passed on to the
 * previous function. */
typedef struct ItcGameCall ItcGameCall;

/* A race's start and finish (CourseRoute). A place is a section of the road and a
 * point along it, both 0xFFFF for none. */
typedef struct ItcRoutePlace {
  uint16_t section;
  uint16_t slice; /* the game's own roads have one every 6.25 m */
} ItcRoutePlace;
typedef struct ItcCourseRoute {
  ItcRoutePlace places[5]; /* the start, up to three timing points, the finish: the last
                              one there is */
} ItcCourseRoute;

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
 * VehicleSteerTowards: the player's steering: moves the vehicle's steering_input (-1 to
 *   1) toward `target` over `dt`, faster with a higher `rate`; `left` or `right` set
 *   means all the way. Return 1.
 * VehicleSetSteering: an AI driver's, straight into steering_input. Return what the
 *   previous function returns, or 0 without calling it.
 * VehicleUpdateSteering: the front wheels' angles from steering_input, the speed and
 *   the car's rotation. Return 1.
 * VehicleSuspensionSpring: one wheel's (0 to 3) spring and damper. Returns its force;
 *   `speed`, the wheel's vertical speed, is updated.
 * VehicleUpdateTireGrip: each wheel's grip and force_limit, from its load.
 * VehicleUpdateTireForces: each wheel's slip, lateral_force and longitudinal_force.
 * VehicleUpdateDrivetrain: the engine's torque to the wheels, and their spin.
 * VehicleUpdateAero: the drag and downforce.
 * VehicleApplyForces: all the step's forces given to the body, which then moves.
 * VehiclePhysicsStep: a car's whole step of `dt` seconds: it runs the ones above but
 *   the inputs. Once a step and car: the place for what a mod does each step.
 *   (VehicleUpdateTireForces, UpdateAero, ApplyForces and PhysicsStep: return what the previous function returns,
 *   or 0 without calling it.)
 *
 * In a step, VehicleAntiLock, VehicleBrakeTorques, VehicleUpdateTireForces,
 * VehicleAccumulateTireForces, VehicleRollingResistance and VehicleUpdateDrivetrain run
 * substep_count times, in that order, each for substep_dt; the others once, for dt
 * (VehicleSuspensionSpring once a wheel).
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
 * The career's. Rivals are known by number, and money is in thousands. What these
 * change goes into the player's save, and stays there without the mod.
 *
 * OpponentPrize: the prize for one of the rivals beaten in a race.
 * OpponentBonus: the bonus for the first win against it (0 for most).
 * RacePrize: works out a race's whole payout (with the two above) into `prize`,
 *   before it's shown and paid. Call the previous function, then change what it
 *   worked out with get_race_prize and set_race_prize.
 * OpponentAvailable: 1 when a rival can appear now, else 0.
 * ConditionMet: 1 when a condition is met, else 0: for rivals to appear (from
 *   OpponentAvailable) and for unlocks. get_condition reads it.
 * CarPrice: what the dealer asks for a car, by its number; `price` is the game's. For
 *   a price that holds everywhere, change it in car_spec's record.
 * CarDealerOpen: the dealer lists the cars it has, as it's opened. It copies them from
 *   car_spec's records: change those before calling the previous function.
 * SalePrice: what one of the player's cars sells for; load_u32(car + 12) is its number.
 * CareerNextDay: the change to the next day. After the previous function, get_day is
 *   the new day.
 * CareerNewGame: sets a save up for a new career. Also runs at start-up, on the
 *   empty saves.
 * CareerRestart: a new career that keeps the last one's garage, money and unlocks. It
 *   calls CareerNewGame, then puts those back.
 *
 * Races':
 *
 * CourseRoute: where race `number` starts and finishes, each time the game looks it up.
 *   `route` comes with the game's; change it after calling the previous function. The
 *   races: 0 to 7 the time attack's courses, 8 to 10 the test course's (a lap, 400 m and
 *   1000 m), 11 to 22 the parking areas'. The road must lead from the start to the finish.
 * RaceGo: the end of the countdown, for each stage of a race. get_race says what it
 *   is.
 * RaceEnd: the end of a race. get_race has its results.
 * ChaseCameraUpdate: places the camera behind the car, each frame. Call the previous
 *   function, then move it with get_camera and set_camera: the next frame starts
 *   from the game's own again. It also runs, unseen, under the replays' cameras.
 *
 * The AI drivers':
 *
 * AiLoadSkill: sets a driver's skill as it starts to race (every tick for the car
 *   the AI drives in the player's place). Call the previous function, then change
 *   what it set with get_ai_skill and set_ai_skill.
 * AiDriveCar: works out a driver's throttle, brake and steering into `input`, each
 *   step. `racer` is its number in the race. Call the previous function, then change
 *   them with get_input and set_input. */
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
  X(void, RacePrize, (uint32_t machine, uint32_t prize), (machine, prize))        \
  X(uint32_t, OpponentAvailable, (uint32_t rival, const ItcGameCall* call), (rival, call)) \
  X(uint32_t, ConditionMet, (uint32_t condition, uint32_t level, const ItcGameCall* call), \
    (condition, level, call))                                                     \
  X(uint32_t, CarPrice, (uint32_t car, uint32_t price), (car, price))             \
  X(uint32_t, CareerNextDay, (uint32_t save, const ItcGameCall* call), (save, call)) \
  X(void, RaceGo, (uint32_t race, uint32_t call), (race, call))                   \
  X(uint64_t, RaceEnd, (uint64_t race, const ItcGameCall* call), (race, call))    \
  X(void, AiLoadSkill, (ItcAiDriver driver), (driver))                            \
  X(void, AiDriveCar, (uint32_t input, uint32_t racer, uint32_t flag, const ItcGameCall* call), \
    (input, racer, flag, call))                                                   \
  X(void, ChaseCameraUpdate, (uint32_t camera, const ItcGameCall* call), (camera, call)) \
  X(uint32_t, CareerNewGame, (uint32_t save), (save))                             \
  X(void, CareerRestart, (uint32_t save), (save))                                 \
  X(uint64_t, CarDealerOpen, (const ItcGameCall* call), (call))                   \
  X(uint32_t, SalePrice, (uint32_t car, uint32_t call), (car, call)) \
  X(void, VehicleUpdateTireGrip, (ItcVehicle * vehicle), \
    (vehicle)) \
  X(uint32_t, VehicleUpdateSteering, (ItcVehicle * vehicle, uint32_t call), \
    (vehicle, call)) \
  X(uint32_t, VehicleUpdateTireForces, (ItcVehicle * vehicle, uint32_t call), \
    (vehicle, call)) \
  X(uint32_t, VehicleUpdateAero, (ItcVehicle * vehicle), \
    (vehicle)) \
  X(uint32_t, VehicleApplyForces, (ItcVehicle * vehicle, uint32_t call), \
    (vehicle, call)) \
  X(double, VehicleSetSteering, (ItcVehicle * vehicle, double steering), \
    (vehicle, steering)) \
  X(uint32_t, VehicleSteerTowards, (ItcVehicle * vehicle, double target, double dt, double rate, uint32_t left, uint32_t right, double* call), \
    (vehicle, target, dt, rate, left, right, call)) \
  X(double, VehicleSuspensionSpring, (ItcVehicle * vehicle, uint32_t wheel, double change, float* speed), \
    (vehicle, wheel, change, speed)) \
  X(void, VehicleUpdateDrivetrain, (ItcVehicle * vehicle, uint32_t call), \
    (vehicle, call)) \
  X(uint32_t, VehiclePhysicsStep, (ItcVehicle * vehicle, double dt, const ItcGameCall* call), \
    (vehicle, dt, call)) \
  X(void, CourseRoute, (uint32_t number, ItcCourseRoute* route), (number, route))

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

/* A race's payout, in thousands. The total isn't here: it's worked out from these,
 * for the results screen and for what's paid. */
#define ITC_MOST_PRIZE_EXTRAS 17
typedef struct ItcRacePrize {
  uint32_t opponents;   /* for the rivals beaten */
  uint32_t distance;    /* for the distance raced */
  float streak_factor;  /* multiplies the two above: grows with wins in a row */
  uint32_t first_wins;  /* for the first wins */
  uint32_t extra_count; /* the results screen's further lines (don't change it) */
  uint32_t extras[ITC_MOST_PRIZE_EXTRAS];
} ItcRacePrize;

/* A condition: met when the test of its kind answers what's wanted. Kinds known: 0
 * always, 1 the day is at least the arguments, 2 it's one of these weekdays, 10 the
 * money is at least the arguments, 67 never (docs/functions/race-event.md has more). */
typedef struct ItcCondition {
  int32_t kind;
  int32_t wanted;
  int32_t arguments[4]; /* -1: unused */
} ItcCondition;

#define ITC_MOST_RACERS 4
typedef struct ItcRacer {
  int32_t rival;   /* its number; -1 the player's, or a car without one */
  uint32_t place;  /* from 0, the leader */
  float seconds;   /* raced */
  int32_t sp;      /* the SP it has left */
  float top_speed; /* km/h */
  uint32_t wall_hits;
  uint32_t car_hits;
  float distance; /* along the route */
} ItcRacer;

typedef struct ItcRace {
  uint32_t kind;   /* 0 the title screen's demo, 1 the career, others the other modes */
  uint32_t replay; /* 1: a replay of one */
  uint32_t finish; /* 1 won, 2 lost, 3 probably a draw, 0 none */
  uint32_t racer_count;
  ItcRacer racers[ITC_MOST_RACERS]; /* the player's first */
} ItcRace;

/* A car's controls. */
typedef struct ItcInput {
  float throttle;  /* 0 to 1 */
  float brake;     /* 0 to 1 */
  float steering;  /* -1 to 1 */
  float handbrake; /* 0 to 1 */
} ItcInput;

typedef struct ItcCamera {
  float eye[3];    /* x, y (up), z in the world, in meters */
  float target[3]; /* what it looks at */
  float fov;       /* the field of view's angle in degrees, 1 to 170; the game's is 30 */
} ItcCamera;

/* How an AI driver drives. */
typedef struct ItcAiSkill {
  int32_t rival;          /* its number, -1 without one (don't change it) */
  int32_t top_speed;      /* the most it aims for, in km/h; 500 is no limit */
  int32_t throttle_limit; /* percent, 0 to 100 */
  int32_t cornering;      /* -100 to 100, for the speed it takes corners at */
  int32_t pace;           /* -100 to 100, raises or lowers the speed it aims for */
} ItcAiSkill;

/* Where the price is in car_spec's record: a u32. */
#define ITC_CAR_SPEC_PRICE 744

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

  /* The career's money, in thousands. add_money's `amount` can be negative; what's
   * left is kept from 0 to 9,999,999 and returned. It's in the player's save. A
   * screen that's already open shows the old amount. */
  uint32_t (*get_money)(const ItcModApi* api);
  uint32_t (*add_money)(const ItcModApi* api, int32_t amount);
  /* The career's day, from 1. */
  uint32_t (*get_day)(const ItcModApi* api);
  /* Whether the dealer has a car (by its number, 0 to 71) in a save, and changing it:
   * `save` is the argument of that name. It's kept in the player's save. */
  int (*car_unlocked)(const ItcModApi* api, uint32_t save, uint32_t car);
  void (*unlock_car)(const ItcModApi* api, uint32_t save, uint32_t car, int unlocked);
  /* The address of a car's record (by its number, 0 to 71) in the table the game loads
   * from its files, for load_... and store_...; 0 for no such car. A change lasts until
   * the game ends. A car keeps the price it was bought at, which its parts' prices come
   * from. */
  uint32_t (*car_spec)(const ItcModApi* api, uint32_t car);

  /* What the replaced functions work on: `prize`, `condition`, `race`, `input` and
   * `camera` are their arguments of that name, and mean nothing outside them. */
  void (*get_race_prize)(const ItcModApi* api, uint32_t prize, ItcRacePrize* values);
  void (*set_race_prize)(const ItcModApi* api, uint32_t prize, const ItcRacePrize* values);
  void (*get_condition)(const ItcModApi* api, uint32_t condition, ItcCondition* values);
  void (*get_race)(const ItcModApi* api, uint64_t race, ItcRace* values);
  void (*get_input)(const ItcModApi* api, uint32_t input, ItcInput* values);
  void (*set_input)(const ItcModApi* api, uint32_t input, const ItcInput* values);
  void (*get_camera)(const ItcModApi* api, uint32_t camera, ItcCamera* values);
  void (*set_camera)(const ItcModApi* api, uint32_t camera, const ItcCamera* values);

  /* A racer's car and AI driver, by its number in the race. Null and 0 when there's
   * none. */
  ItcVehicle* (*racer_vehicle)(const ItcModApi* api, uint32_t racer);
  ItcAiDriver (*racer_driver)(const ItcModApi* api, uint32_t racer);

  /* An AI driver's skill (AiLoadSkill). It lasts until the driver's next start. */
  void (*get_ai_skill)(const ItcModApi* api, ItcAiDriver driver, ItcAiSkill* skill);
  void (*set_ai_skill)(const ItcModApi* api, ItcAiDriver driver, const ItcAiSkill* skill);

  /* Options for the player, in the window F2 opens over the game: only in
   * ITC_MOD_INIT. Each changes a variable of the mod's, which must stay where it is;
   * its value then is the default. Changes are kept in mods/<mod>.toml by the label,
   * and what was kept is in the variable when these return. They're made between
   * ticks, on the thread the hooks run on. 1 if added, else 0 (the log says why). */
  int (*option_checkbox)(const ItcModApi* api, const char* label, int32_t* value);
  int (*option_slider)(const ItcModApi* api, const char* label, float* value, float least,
                       float most);
  int (*option_slider_whole)(const ItcModApi* api, const char* label, int32_t* value,
                             int32_t least, int32_t most);
  /* A field the player types a whole number into; the mod's variable changes once they're
   * done (Enter, or a click elsewhere). The range within 16777216 either way. */
  int (*option_number)(const ItcModApi* api, const char* label, int32_t* value, int32_t least,
                       int32_t most);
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
