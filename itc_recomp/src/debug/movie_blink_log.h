#pragma once

#include <cstdint>

namespace debug {

// --log_movie_blinks (movie_blink_log.cpp): called by UiMovie::Update just
// before it draws `movie`, with its live tree posed for this update.
void MovieBlinkLog_BeforeDraw(uint32_t movie, bool draw_only);

}  // namespace debug
