// The keyboard as player 1's pad (see keyboard.h).
//
// Threads: SDL calls the event watch on the UI thread, which pumps events
// (SDL_WaitEvent in app::RunLoop); it only updates the held keys under our
// mutex. The game's main thread reads them in Keyboard_Read.

#include "keyboard.h"

#include "base/flags.h"
#include "base/log.h"
#include "frame_pacing/game_messages.h"

#include <SDL3/SDL.h>

#include <bitset>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

ITC_FLAG_STRING(input_type, "gamepad", "ITC",
                "Player 1's controls: \"gamepad\", or \"keyboard\" (by the bindings in "
                "itc.toml's [keyboard_menu] and [keyboard_race]; src/input/keyboard.cpp)");
ITC_FLAG_BOOL(log_keyboard, false, "ITC",
              "Log the keyboard's key presses, the pad controls they press and the "
              "bindings set in use (src/input/keyboard.cpp)");

namespace input {
namespace {

enum class Kind { kButton, kLeftTrigger, kRightTrigger, kStick };

// A pad control a key can press, by its name in itc.toml.
struct Control {
  const char* name;
  Kind kind;
  uint16_t button;  // kButton: its XInput bit
  int stick;        // kStick: 0 left x, 1 left y, 2 right x, 3 right y
  int direction;    // kStick: -1 or 1 (y positive up)
};

constexpr Control kControls[] = {
    {"a", Kind::kButton, 0x1000, 0, 0},
    {"b", Kind::kButton, 0x2000, 0, 0},
    {"x", Kind::kButton, 0x4000, 0, 0},
    {"y", Kind::kButton, 0x8000, 0, 0},
    {"start", Kind::kButton, 0x0010, 0, 0},
    {"back", Kind::kButton, 0x0020, 0, 0},
    {"left_shoulder", Kind::kButton, 0x0100, 0, 0},
    {"right_shoulder", Kind::kButton, 0x0200, 0, 0},
    {"left_trigger", Kind::kLeftTrigger, 0, 0, 0},
    {"right_trigger", Kind::kRightTrigger, 0, 0, 0},
    {"left_stick_press", Kind::kButton, 0x0040, 0, 0},
    {"right_stick_press", Kind::kButton, 0x0080, 0, 0},
    {"dpad_up", Kind::kButton, 0x0001, 0, 0},
    {"dpad_down", Kind::kButton, 0x0002, 0, 0},
    {"dpad_left", Kind::kButton, 0x0004, 0, 0},
    {"dpad_right", Kind::kButton, 0x0008, 0, 0},
    {"left_stick_up", Kind::kStick, 0, 1, 1},
    {"left_stick_down", Kind::kStick, 0, 1, -1},
    {"left_stick_left", Kind::kStick, 0, 0, -1},
    {"left_stick_right", Kind::kStick, 0, 0, 1},
    {"right_stick_up", Kind::kStick, 0, 3, 1},
    {"right_stick_down", Kind::kStick, 0, 3, -1},
    {"right_stick_left", Kind::kStick, 0, 2, -1},
    {"right_stick_right", Kind::kStick, 0, 2, 1},
};
constexpr int kControlCount = int(std::size(kControls));

// The defaults, by control (kControls' order); key names as SDL names them
// (SDL_GetScancodeName), several separated by commas, "" for none.
constexpr const char* kMenuDefaults[kControlCount] = {
    "Return, Space",      // a
    "Escape, Backspace",  // b
    "X",                  // x
    "Y",                  // y
    "Tab",                // start
    "Q",                  // back
    "PageUp",             // left_shoulder
    "PageDown",           // right_shoulder
    "Home",               // left_trigger
    "End",                // right_trigger
    "",                   // left_stick_press
    "",                   // right_stick_press
    "Up, W",              // dpad_up
    "Down, S",            // dpad_down
    "Left, A",            // dpad_left
    "Right, D",           // dpad_right
    "",                   // left_stick_up
    "",                   // left_stick_down
    "",                   // left_stick_left
    "",                   // left_stick_right
    "",                   // right_stick_up
    "",                   // right_stick_down
    "",                   // right_stick_left
    "",                   // right_stick_right
};
constexpr const char* kRaceDefaults[kControlCount] = {
    "Space, Return",  // a
    "Left Shift",     // b
    "Left Ctrl",      // x
    "C",              // y
    "Escape",         // start
    "Tab",            // back
    "Q",              // left_shoulder
    "E",              // right_shoulder
    "S, Down",        // left_trigger
    "W, Up",          // right_trigger
    "",               // left_stick_press
    "",               // right_stick_press
    "1",              // dpad_up
    "2",              // dpad_down
    "3",              // dpad_left
    "4",              // dpad_right
    "",               // left_stick_up
    "",               // left_stick_down
    "A, Left",        // left_stick_left
    "D, Right",       // left_stick_right
    "I",              // right_stick_up
    "K",              // right_stick_down
    "J",              // right_stick_left
    "L",              // right_stick_right
};

// The bindings' text, as flags named "keyboard_menu.<control>" and
// "keyboard_race.<control>" (itc.toml's tables, or --keyboard_race.a=...).
struct BindingText {
  std::string menu[kControlCount];
  std::string race[kControlCount];
};

std::vector<std::string>& FlagNames() {
  static std::vector<std::string> names;
  return names;
}

BindingText& Text() {
  static BindingText text = [] {
    BindingText t;
    for (int i = 0; i < kControlCount; i++) {
      t.menu[i] = kMenuDefaults[i];
      t.race[i] = kRaceDefaults[i];
    }
    return t;
  }();
  return text;
}

[[maybe_unused]] const bool g_registered = [] {
  BindingText& text = Text();
  // The registry keeps the name's pointer: the strings must stay put.
  FlagNames().reserve(2 * kControlCount);
  for (int set = 0; set < 2; set++) {
    for (int i = 0; i < kControlCount; i++) {
      FlagNames().push_back(std::string(set ? "keyboard_race." : "keyboard_menu.") +
                            kControls[i].name);
      base::flags::Register(FlagNames().back().c_str(), base::flags::Type::kString,
                            set ? &text.race[i] : &text.menu[i],
                            set ? "Keys for this pad control while racing (itc.toml)"
                                : "Keys for this pad control in menus (itc.toml)");
    }
  }
  return true;
}();

// The bindings: for each key, the controls it presses in each set.
struct Bindings {
  std::vector<int> controls[2][SDL_SCANCODE_COUNT];  // [0] menus, [1] races
};
Bindings g_bindings;
bool g_enabled = false;

std::mutex g_mutex;
std::bitset<SDL_SCANCODE_COUNT> g_held;

// Main thread: the set in use, and the keys held when it last changed.
int g_set = 0;
std::bitset<SDL_SCANCODE_COUNT> g_ignored;

std::string_view Trim(std::string_view text) {
  while (!text.empty() && (text.front() == ' ' || text.front() == '\t')) {
    text.remove_prefix(1);
  }
  while (!text.empty() && (text.back() == ' ' || text.back() == '\t')) {
    text.remove_suffix(1);
  }
  return text;
}

void Bind(int set, int control, const std::string& text) {
  std::string_view rest = text;
  while (!rest.empty()) {
    const size_t comma = rest.find(',');
    const std::string name(Trim(rest.substr(0, comma)));
    rest = comma == std::string_view::npos ? std::string_view() : rest.substr(comma + 1);
    if (name.empty()) {
      continue;
    }
    const SDL_Scancode code = SDL_GetScancodeFromName(name.c_str());
    if (code == SDL_SCANCODE_UNKNOWN) {
      ITC_LOG_WARN("keyboard: keyboard_{}.{}: no key named \"{}\"", set ? "race" : "menu",
                   kControls[control].name, name);
      continue;
    }
    g_bindings.controls[set][code].push_back(control);
  }
}

bool OnEvent(void*, SDL_Event* event) {
  switch (event->type) {
    case SDL_EVENT_KEY_DOWN:
    case SDL_EVENT_KEY_UP: {
      if (event->key.repeat || event->key.scancode >= SDL_SCANCODE_COUNT) {
        break;
      }
      {
        std::lock_guard lock(g_mutex);
        g_held[event->key.scancode] = event->key.down;
      }
      if (ITC_FLAG(log_keyboard)) {
        ITC_LOG_INFO("keyboard: {} {}", SDL_GetScancodeName(event->key.scancode),
                     event->key.down ? "down" : "up");
      }
      break;
    }
    case SDL_EVENT_WINDOW_FOCUS_LOST: {
      // Keys let go of in another window send no key up here.
      std::lock_guard lock(g_mutex);
      g_held.reset();
      break;
    }
    default:
      break;
  }
  return true;
}

}  // namespace

void Keyboard_Start() {
  const std::string& type = ITC_FLAG(input_type);
  if (type != "keyboard") {
    if (type != "gamepad") {
      ITC_LOG_WARN("keyboard: input_type \"{}\" isn't \"gamepad\" or \"keyboard\": gamepad",
                   type);
    }
    return;
  }
  const BindingText& text = Text();
  for (int i = 0; i < kControlCount; i++) {
    Bind(0, i, text.menu[i]);
    Bind(1, i, text.race[i]);
  }
  SDL_AddEventWatch(OnEvent, nullptr);
  g_enabled = true;
  ITC_LOG_INFO("keyboard: started");
}

bool Keyboard_Enabled() {
  return g_enabled;
}

bool Keyboard_Read(KeyboardPad* pad) {
  if (!g_enabled) {
    return false;
  }
  std::bitset<SDL_SCANCODE_COUNT> held;
  {
    std::lock_guard lock(g_mutex);
    held = g_held;
  }
  // Racing: the race's draw step ran and the pause screen didn't.
  const int set =
      frame_pacing::GameMessages_InRace() && !frame_pacing::GameMessages_Paused() ? 1 : 0;
  if (set != g_set) {
    g_set = set;
    g_ignored = held;
    if (ITC_FLAG(log_keyboard)) {
      ITC_LOG_INFO("keyboard: {} bindings", set ? "race" : "menu");
    }
  }
  g_ignored &= held;
  held &= ~g_ignored;

  *pad = {};
  int stick[4][2] = {};  // per axis: held toward -1, toward 1
  for (size_t code = 0; code < held.size(); code++) {
    if (!held[code]) {
      continue;
    }
    for (int control : g_bindings.controls[set][code]) {
      const Control& c = kControls[control];
      switch (c.kind) {
        case Kind::kButton:
          pad->buttons |= c.button;
          break;
        case Kind::kLeftTrigger:
          pad->left_trigger = 0xFF;
          break;
        case Kind::kRightTrigger:
          pad->right_trigger = 0xFF;
          break;
        case Kind::kStick:
          stick[c.stick][c.direction > 0] = 1;
          break;
      }
    }
  }
  // Both directions held: centered.
  int16_t* axes[4] = {&pad->thumb_lx, &pad->thumb_ly, &pad->thumb_rx, &pad->thumb_ry};
  for (int i = 0; i < 4; i++) {
    if (stick[i][0] != stick[i][1]) {
      *axes[i] = stick[i][1] ? int16_t(32767) : int16_t(-32768);
    }
  }
  return true;
}

}  // namespace input
