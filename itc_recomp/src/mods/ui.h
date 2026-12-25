// The UI movies mods hide (ItcModApi's hide_ui_movie). Logic thread.

#pragma once

#include <cstdint>
#include <vector>

namespace mods {

inline std::vector<uint32_t> g_hidden_ui_movies;  // their numbers

// Whether the UI movie at `movie` is hidden, asked as it's about to run.
bool UiMovieHidden(uint32_t movie);

}  // namespace mods
