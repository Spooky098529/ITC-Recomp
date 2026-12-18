// Cars through our renderer (docs/shader-rework.md, step 4; "Step 4's
// groundwork"): the cars (car parts, wheels, interior, lamps and glows, the light kit, traffic): Car::DrawUpdate's pieces through CarPart::Draw and Model::Draw, the merged parts (car_draw/part_batches.cpp, marker 0x42).
//
// This system's slot: its game thread code lives in draws/cars/ (any .cpp
// there is built: CMakeLists.txt's glob), its shaders in
// native/glsl/scene/cars/ (listed by native/glsl/scene/systems/cars.py,
// compiled by compile_scene.py into native/generated_scene_cars*.h), its
// programs described on the render thread by native/scene/cars.cpp. Its
// draws name draws::Program::kCars and their program in Draw::variant.
//
// Behind --scene_cars_draws (off: the replay draws it as before).

#pragma once

#include <cstdint>

namespace draws::cars {

// --scene_cars_draws.
bool Enabled();

// At the frame's hand-over (draws::HandOver, main thread), before the
// packet goes: blocks to update, values known only now.
void HandOver();

}  // namespace draws::cars
