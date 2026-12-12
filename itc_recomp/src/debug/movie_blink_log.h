#pragma once

#include <cstdint>

namespace debug {

// --log_movie_blinks (movie_blink_log.cpp): called by UiMovie::Update just
// before it draws `movie`, with its live tree posed for this update.
void MovieBlinkLog_BeforeDraw(uint32_t movie, bool draw_only);
// From RecordQuad, for each quad the movie's draw records (its vertices
// already written at `vertices`, 24 bytes each).
void MovieBlinkLog_Quad(uint32_t quad, uint32_t vertices, bool textured);
// After the update's draw: the quads compared with the last updates'.
void MovieBlinkLog_AfterDraw(uint32_t movie);

}  // namespace debug
