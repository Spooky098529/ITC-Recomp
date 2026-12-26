// The options mods register (ItcModApi's option_... functions) for the window F2
// opens (overlay.h), and their values kept in mods/<mod>.toml, a
// "label" = value line each. Changed on the game's main thread only, between its ticks.

#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace mods {

struct Option {
  enum class Kind : uint8_t { kCheckbox, kSlider, kWholeSlider, kNumber, kChoice, kButton };
  Kind kind;
  std::string label;
  // The mod's own variable, by the kind: a float for kSlider, else an int32_t.
  float* number = nullptr;
  int32_t* whole = nullptr;
  int32_t typed = 0;  // kNumber: what's in its field, the mod's once it's done with
  float least = 0.0f, most = 1.0f, fallback = 0.0f;  // (the fallback: its value when registered)
  std::vector<std::string> choices;
  void (*pressed)() = nullptr;

  float Get() const;
  void Set(float value);  // kept within its range
};

struct Mod;

// Adds it to the mod with its kept value, if it has one. False and why in the log if it can't be.
bool AddOption(Mod& mod, Option option);
// Writes the mod's values to its file.
void SaveOptions(const Mod& mod);

}  // namespace mods
