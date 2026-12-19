#include "sprites/billboards.h"

#include "guest.h"
#include "schema/sprites.h"

namespace sprites {

using Material = schema::BillboardMaterial;

void InitBillboardMaterial(uint32_t material) {
  const Material m(material);
  m.set_unknown_8(0);
  m.set_alpha_mode(1);
  m.set_blend_mode(1);
  m.set_texture(0);
  m.set_unknown_16(0);
  m.set_light_count(0);
  m.set_lights(0u);
}

void SetBillboardLights(uint32_t material, uint32_t count, uint32_t lights) {
  if (count == 0) {
    return;
  }
  const Material m(material);
  m.set_light_count(count);
  m.set_lights(lights);
}

}  // namespace sprites
