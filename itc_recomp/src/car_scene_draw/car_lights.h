// See car_lights.cpp.

#pragma once

#include <cstdint>
#include <functional>

namespace car_scene_draw {

// Game thread, once a frame of a race: the lights of the scene's `count`
// models (`model_at`: the n-th's address, 0 for none).
void HandOverCarLights(uint32_t count, const std::function<uint32_t(uint32_t)>& model_at);

}  // namespace car_scene_draw
