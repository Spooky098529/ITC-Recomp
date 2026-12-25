// The keyboard as player 1 (see keyboard.h).
//
// Threads: SDL calls the event watch on the UI thread, which pumps events
// (SDL_WaitEvent in app::RunLoop); it only updates the held keys under our
// mutex. The game's main thread reads them.

#include "keyboard.h"

#include "base/flags.h"
#include "app/hotkeys.h"
#include "base/log.h"
#if defined(ITC_MODDING_ENABLED)
#include "mods/overlay.h"
#endif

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
              "Log the keyboard's key presses and the race actions they press "
              "(src/input/keyboard.cpp)");

namespace input {
namespace {

// A menu action: the pad control it presses.
enum class Kind { kButton, kLeftTrigger, kRightTrigger, kStick };

struct MenuAction {
  const char* name;
  const char* keys;  // the default, as SDL names keys, comma-separated
  Kind kind;
  uint16_t button;  // kButton: its XInput bit
  int stick;        // kStick: 0 left x, 1 left y
  int direction;    // kStick: -1 or 1 (y positive up)
};

constexpr MenuAction kMenuActions[] = {
    {"up", "Up, W", Kind::kButton, 0x0001, 0, 0},                // d-pad up
    {"down", "Down, S", Kind::kButton, 0x0002, 0, 0},            // d-pad down
    {"left", "Left, A", Kind::kButton, 0x0004, 0, 0},            // d-pad left
    {"right", "Right, D", Kind::kButton, 0x0008, 0, 0},          // d-pad right
    {"confirm", "Return, Space", Kind::kButton, 0x1000, 0, 0},   // A
    {"back", "Escape, Backspace", Kind::kButton, 0x2000, 0, 0},  // B
    {"option_1", "X", Kind::kButton, 0x4000, 0, 0},              // X
    {"option_2", "Y", Kind::kButton, 0x8000, 0, 0},              // Y
    {"previous_page", "Q", Kind::kButton, 0x0100, 0, 0},         // LB
    {"next_page", "E", Kind::kButton, 0x0200, 0, 0},             // RB
    {"jump_first", "Home, Z", Kind::kLeftTrigger, 0, 0, 0},      // LT
    {"jump_last", "End, C", Kind::kRightTrigger, 0, 0, 0},       // RT
    {"pause", "Tab", Kind::kButton, 0x0010, 0, 0},               // Start
    {"move_up", "I", Kind::kStick, 0, 1, 1},                     // left stick
    {"move_down", "K", Kind::kStick, 0, 1, -1},
    {"move_left", "J", Kind::kStick, 0, 0, -1},
    {"move_right", "L", Kind::kStick, 0, 0, 1},
};
constexpr int kMenuCount = int(std::size(kMenuActions));

struct RaceActionName {
  const char* name;
  const char* keys;
};

// In RaceAction's order.
constexpr RaceActionName kRaceActions[] = {
    {"steer_left", "A, Left"},
    {"steer_right", "D, Right"},
    {"accel", "W, Up"},
    {"brake", "S, Down"},
    {"back_view", "B"},
    {"view_change", "V"},
    {"shift_up", "E"},
    {"shift_down", "Q"},
    {"hand_brake", "Space"},
    {"passing", "F"},
    {"horn", "H"},
    {"swing_left", "Z"},
    {"swing_right", "X"},
    {"nitro", "Left Shift"},
    {"pause", "Escape, P"},
};
constexpr int kRaceCount = int(RaceAction::kCount);
static_assert(std::size(kRaceActions) == kRaceCount);

// The bindings' text, as flags named "keyboard_menu.<action>" and
// "keyboard_race.<action>" (itc.toml's tables, or --keyboard_race.nitro=...).
struct BindingText {
  std::string menu[kMenuCount];
  std::string race[kRaceCount];
};

BindingText& Text() {
  static BindingText text = [] {
    BindingText t;
    for (int i = 0; i < kMenuCount; i++) {
      t.menu[i] = kMenuActions[i].keys;
    }
    for (int i = 0; i < kRaceCount; i++) {
      t.race[i] = kRaceActions[i].keys;
    }
    return t;
  }();
  return text;
}

[[maybe_unused]] const bool g_registered = [] {
  BindingText& text = Text();
  // The registry copies the name.
  for (int i = 0; i < kMenuCount; i++) {
    const std::string name = std::string("keyboard_menu.") + kMenuActions[i].name;
    base::flags::Register(name.c_str(), base::flags::Type::kString, &text.menu[i],
                          "Keys for this menu action (itc.toml)");
  }
  for (int i = 0; i < kRaceCount; i++) {
    const std::string name = std::string("keyboard_race.") + kRaceActions[i].name;
    base::flags::Register(name.c_str(), base::flags::Type::kString, &text.race[i],
                          "Keys for this race action (itc.toml)");
  }
  return true;
}();

// For each key, the actions it presses: menu ones, race ones.
std::vector<int> g_menu_keys[SDL_SCANCODE_COUNT];
std::vector<int> g_race_keys[SDL_SCANCODE_COUNT];
bool g_enabled = false;

std::mutex g_mutex;
std::bitset<SDL_SCANCODE_COUNT> g_held;

// Main thread: the race actions held at the last Keyboard_ReadRace.
bool g_race_held[kRaceCount] = {};

std::string_view Trim(std::string_view text) {
  while (!text.empty() && (text.front() == ' ' || text.front() == '\t')) {
    text.remove_prefix(1);
  }
  while (!text.empty() && (text.back() == ' ' || text.back() == '\t')) {
    text.remove_suffix(1);
  }
  return text;
}

void Bind(std::vector<int>* keys, const char* set, const char* action, int index,
          const std::string& text) {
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
      ITC_LOG_WARN("keyboard: keyboard_{}.{}: no key named \"{}\"", set, action, name);
      continue;
    }
    keys[code].push_back(index);
  }
}

bool OnEvent(void*, SDL_Event* event) {
  switch (event->type) {
    case SDL_EVENT_KEY_DOWN:
    case SDL_EVENT_KEY_UP: {
      if (event->key.repeat || event->key.scancode >= SDL_SCANCODE_COUNT) {
        break;
      }
      // A hotkey's press (Alt+Return, say) isn't also the game's.
      if (event->key.down && app::Hotkeys_Match(event->key)) {
        break;
      }
#if defined(ITC_MODDING_ENABLED)
      // Nor is what's typed in the mods' options.
      if (event->key.down && mods::overlay::Typing()) {
        break;
      }
#endif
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

std::bitset<SDL_SCANCODE_COUNT> Held() {
  std::lock_guard lock(g_mutex);
  return g_held;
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
  for (int i = 0; i < kMenuCount; i++) {
    Bind(g_menu_keys, "menu", kMenuActions[i].name, i, text.menu[i]);
  }
  for (int i = 0; i < kRaceCount; i++) {
    Bind(g_race_keys, "race", kRaceActions[i].name, i, text.race[i]);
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
  const std::bitset<SDL_SCANCODE_COUNT> held = Held();
  *pad = {};
  int stick[2][2] = {};  // per axis: held toward -1, toward 1
  for (size_t code = 0; code < held.size(); code++) {
    if (!held[code]) {
      continue;
    }
    for (int index : g_menu_keys[code]) {
      const MenuAction& a = kMenuActions[index];
      switch (a.kind) {
        case Kind::kButton:
          pad->buttons |= a.button;
          break;
        case Kind::kLeftTrigger:
          pad->left_trigger = 0xFF;
          break;
        case Kind::kRightTrigger:
          pad->right_trigger = 0xFF;
          break;
        case Kind::kStick:
          stick[a.stick][a.direction > 0] = 1;
          break;
      }
    }
  }
  // Both directions held: centered.
  int16_t* axes[2] = {&pad->thumb_lx, &pad->thumb_ly};
  for (int i = 0; i < 2; i++) {
    if (stick[i][0] != stick[i][1]) {
      *axes[i] = stick[i][1] ? int16_t(32767) : int16_t(-32768);
    }
  }
  return true;
}

bool Keyboard_ReadRace(RaceKeys* keys) {
  if (!g_enabled) {
    return false;
  }
  const std::bitset<SDL_SCANCODE_COUNT> held = Held();
  *keys = {};
  for (size_t code = 0; code < held.size(); code++) {
    if (held[code]) {
      for (int index : g_race_keys[code]) {
        keys->held[index] = true;
      }
    }
  }
  for (int i = 0; i < kRaceCount; i++) {
    keys->pressed[i] = keys->held[i] && !g_race_held[i];
    if (keys->pressed[i] && ITC_FLAG(log_keyboard)) {
      ITC_LOG_INFO("keyboard: race action {}", kRaceActions[i].name);
    }
    g_race_held[i] = keys->held[i];
  }
  return true;
}

bool Keyboard_PeekRace(RaceKeys* keys) {
  if (!g_enabled) {
    return false;
  }
  const std::bitset<SDL_SCANCODE_COUNT> held = Held();
  *keys = {};
  for (size_t code = 0; code < held.size(); code++) {
    if (held[code]) {
      for (int index : g_race_keys[code]) {
        keys->held[index] = true;
      }
    }
  }
  return true;
}

}  // namespace input
