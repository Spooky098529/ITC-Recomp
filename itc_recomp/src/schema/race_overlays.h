// The views of docs/functions/race-overlays.md's types (docs/archived_docs/e5-native.md, step 2):
// written by itc_recomp/tools/schema_gen.py from itc_recomp/schema/race-overlays.toml.
// Don't edit it by hand: edit the schema and run the tool again.

#pragma once

#include "schema/types.h"

namespace schema {

// embedded; measure: RaceOverlays
struct RaceOverlays : View {
  using View::View;
  static constexpr uint32_t kSize = 100;
  // overlay 0: loads the texture set the others share
  template <typename T = CarOverlays>
  T overlay_0() const { return T(guest::LoadU32(address + 0)); }
  void set_overlay_0(const View& v) const { guest::StoreU32(address + 0, v.address); }
  void set_overlay_0(uint32_t v) const { guest::StoreU32(address + 0, v); }
  uint32_t overlay_0_address() const { return address + 0; }
  // overlays 1 to 24 (pointers; in races 1 to 6 are CarOverlays, the rest 0)
  uint32_t others_address() const { return address + 4; }
};

// image; measure: CarOverlays.+0, sub_8215E6C0.r3@+9608.+8.+0
struct OverlayVtable : View {
  using View::View;
  static constexpr uint32_t kSize = 32;
  // slot 0 (r4 bit 0: free)
  uint32_t deleting_destructor() const { return guest::LoadU32(address + 0); }
  void set_deleting_destructor(uint32_t v) const { guest::StoreU32(address + 0, v); }
  uint32_t deleting_destructor_address() const { return address + 0; }
  uint32_t unknown_4() const { return guest::LoadU32(address + 4); }
  void set_unknown_4(uint32_t v) const { guest::StoreU32(address + 4, v); }
  uint32_t unknown_4_address() const { return address + 4; }
  uint32_t unknown_8() const { return guest::LoadU32(address + 8); }
  void set_unknown_8(uint32_t v) const { guest::StoreU32(address + 8, v); }
  uint32_t unknown_8_address() const { return address + 8; }
  // slot 3
  uint32_t reset() const { return guest::LoadU32(address + 12); }
  void set_reset(uint32_t v) const { guest::StoreU32(address + 12, v); }
  uint32_t reset_address() const { return address + 12; }
  // slot 4, once a tick
  uint32_t update() const { return guest::LoadU32(address + 16); }
  void set_update(uint32_t v) const { guest::StoreU32(address + 16, v); }
  uint32_t update_address() const { return address + 16; }
  // slot 5 (the car overlays': each child's slot 7)
  uint32_t record() const { return guest::LoadU32(address + 20); }
  void set_record(uint32_t v) const { guest::StoreU32(address + 20, v); }
  uint32_t record_address() const { return address + 20; }
  // slot 6: r4 a set-up (CarOverlays: 28 bytes; the children: 12), r5 a capacity
  uint32_t init() const { return guest::LoadU32(address + 24); }
  void set_init(uint32_t v) const { guest::StoreU32(address + 24, v); }
  uint32_t init_address() const { return address + 24; }
  // slot 7: a child's recording, r4 the camera pass index (sprites.md)
  uint32_t record_child() const { return guest::LoadU32(address + 28); }
  void set_record_child(uint32_t v) const { guest::StoreU32(address + 28, v); }
  uint32_t record_child_address() const { return address + 28; }
};

// image; measure: CarOverlays.+4.+0
struct OverlayViewVtable : View {
  using View::View;
  static constexpr uint32_t kSize = 4;
  // slot 0
  uint32_t deleting_destructor() const { return guest::LoadU32(address + 0); }
  void set_deleting_destructor(uint32_t v) const { guest::StoreU32(address + 0, v); }
  uint32_t deleting_destructor_address() const { return address + 0; }
};

// allocated; measure: CarOverlays, sub_8215E6C0.r3@+9608.+8
#pragma pack(push, 1)
struct CarOverlaysData {
  uint32_t vtable = 0;  // +0
  uint8_t views[100] = {};  // +4, guest order
  uint32_t textures = 0;  // +104
  uint32_t texture_set = 0;  // +108
  uint32_t loaded = 0;  // +112
  uint32_t viewport_entry = 0;  // +116
  uint32_t second_index = 0;  // +120
  uint32_t unknown_124 = 0;  // +124
  uint32_t view_slot = 0;  // +128
  uint32_t race_word_4 = 0;  // +132
  uint32_t race_word_28 = 0;  // +136
  uint32_t race_word_32 = 0;  // +140
  uint32_t params = 0;  // +144
  uint8_t trails[16] = {};  // +148, guest order
  uint8_t smokes[16] = {};  // +164, guest order
  uint8_t unknown_180[20] = {};  // +180, guest order
  uint8_t light_sprites[16] = {};  // +200, guest order
  uint8_t unknown_216[56] = {};  // +216, guest order
  uint8_t unknown_272[56] = {};  // +272, guest order
  uint8_t sparks[32] = {};  // +328, guest order
  uint8_t particles_b[16] = {};  // +360, guest order
  uint32_t marker = 0;  // +376
  uint8_t particles_c[16] = {};  // +380, guest order
  uint8_t model_sprites[36] = {};  // +396, guest order
  uint8_t wheels[48] = {};  // +432, 4 x CarOverlaysWheel
  uint8_t unknown_480[48] = {};  // +480, guest order
  uint8_t smoke_rates[192] = {};  // +528, guest order
  uint32_t vehicle_word_2252 = 0;  // +720
  uint8_t pad_724[24] = {};
  float unknown_748 = 0;  // +748
  uint8_t unknown_752[12] = {};  // +752, guest order
  float unknown_764 = 0;  // +764
  float color_r = 0;  // +768
  float color_g = 0;  // +772
  float color_b = 0;  // +776
  float color_a = 0;  // +780
  uint32_t view_mode = 0;  // +784
  uint32_t unknown_788 = 0;  // +788
  uint8_t pad_792[4] = {};
  uint32_t viewport_record = 0;  // +796
  uint32_t camera_pass = 0;  // +800
  uint8_t viewport_pair[8] = {};  // +804, guest order
  uint32_t sparks_updating = 0;  // +812
  uint32_t marker_shown = 0;  // +816
  uint32_t unknown_820 = 0;  // +820
  uint32_t unknown_824 = 0;  // +824
  uint32_t unknown_828 = 0;  // +828
  uint32_t last_vehicle = 0;  // +832
  int32_t racer_id = 0;  // +836
  uint8_t pad_840[8] = {};
};
#pragma pack(pop)
static_assert(sizeof(CarOverlaysData) == 848);
inline constexpr memory::LayoutField kCarOverlaysFields[] = {{0, 4}, {104, 4}, {108, 4}, {112, 4}, {116, 4}, {120, 4}, {124, 4}, {128, 4}, {132, 4}, {136, 4}, {140, 4}, {144, 4}, {376, 4}, {432, 4}, {436, 4}, {440, 4}, {444, 4}, {448, 4}, {452, 4}, {456, 4}, {460, 4}, {464, 4}, {468, 4}, {472, 4}, {476, 4}, {720, 4}, {748, 4}, {764, 4}, {768, 4}, {772, 4}, {776, 4}, {780, 4}, {784, 4}, {788, 4}, {796, 4}, {800, 4}, {812, 4}, {816, 4}, {820, 4}, {824, 4}, {828, 4}, {832, 4}, {836, 4}};
inline constexpr memory::Layout kCarOverlaysLayout = {kCarOverlaysFields, 43};

struct CarOverlays : View {
  using View::View;
  static constexpr uint32_t kSize = 848;
  static constexpr bool kHost = true;
  static constexpr bool kDual = false;
  static constexpr uint32_t kVtable = 0x82008524;
  CarOverlaysData* data() const { return static_cast<CarOverlaysData*>(memory::HandleObject(address)); }
  static CarOverlays New() {
    return CarOverlays(memory::MakeHandle(new CarOverlaysData(), sizeof(CarOverlaysData), "CarOverlays", &kCarOverlaysLayout));
  }
  template <uint32_t Stride = kSize>
  static CarOverlays NewArray(uint32_t count) {
    static_assert(sizeof(CarOverlaysData) == Stride, "an array's stride is the guest size");
    auto* p = static_cast<CarOverlaysData*>(::operator new(sizeof(CarOverlaysData) * std::max<uint32_t>(count, 1)));
    for (uint32_t i = 0; i < count; i++) new (p + i) CarOverlaysData();
    return CarOverlays(memory::MakeHandle(p, sizeof(CarOverlaysData) * count, "CarOverlays", &kCarOverlaysLayout, sizeof(CarOverlaysData)));
  }
  CarOverlays at(uint32_t i) const { return CarOverlays(address + i * kSize); }
  void Delete() const { if (address) memory::FreeHandle(address); }
  CarOverlaysData* direct() const { return static_cast<CarOverlaysData*>(memory::HandleOwn(address, &kCarOverlaysLayout)); }
  uint64_t load_at(uint32_t offset, uint32_t width) const { if (auto* d = direct()) return memory::LoadOverlay(reinterpret_cast<const uint8_t*>(d), kCarOverlaysLayout, offset, width); return memory::IsHandle(address + offset) ? memory::OwnerLoad(address + offset, width) : width == 1 ? guest::LoadU8(address + offset) : width == 2 ? guest::LoadU16(address + offset) : width == 4 ? guest::LoadU32(address + offset) : guest::LoadU64(address + offset); }
  void store_at(uint32_t offset, uint32_t width, uint64_t v) const { if (auto* d = direct()) { memory::StoreOverlay(reinterpret_cast<uint8_t*>(d), kCarOverlaysLayout, offset, width, v); return; } if (memory::IsHandle(address + offset)) memory::OwnerStore(address + offset, width, v); else if (width == 1) guest::StoreU8(address + offset, uint8_t(v)); else if (width == 2) guest::StoreU16(address + offset, uint16_t(v)); else if (width == 4) guest::StoreU32(address + offset, uint32_t(v)); else guest::StoreU64(address + offset, v); }
  // 0x82008524 (OverlayVtable)
  uint32_t vtable_address() const { return address + 0; }
  uint32_t vtable_bits() const { if (auto* d = direct()) return d->vtable; return uint32_t((memory::IsHandle(address + 0) ? uint32_t(memory::OwnerLoad(address + 0, 4)) : guest::LoadU32(address + 0))); }
  void set_vtable_bits(uint32_t v) const { if (auto* d = direct()) { d->vtable = v; return; } if (memory::IsHandle(address + 0)) memory::OwnerStore(address + 0, 4, v); else guest::StoreU32(address + 0, v); }
  uint32_t vtable() const { if (auto* d = direct()) return d->vtable; return uint32_t((memory::IsHandle(address + 0) ? uint32_t(memory::OwnerLoad(address + 0, 4)) : guest::LoadU32(address + 0))); }
  void set_vtable(uint32_t v) const { if (auto* d = direct()) { d->vtable = v; return; } if (memory::IsHandle(address + 0)) memory::OwnerStore(address + 0, 4, v); else guest::StoreU32(address + 0, v); }
  // 25 OverlayView pointers, one a view slot (0 none)
  uint32_t views_address() const { return address + 4; }
  uint8_t* views() const { return memory::IsHandle(address) ? static_cast<uint8_t*>(memory::HandleObject(address)) + 4 : guest::Pointer(address + 4); }
  // the texture table (42 textures, loaded by overlay 0 and shared)
  uint32_t textures_address() const { return address + 104; }
  uint32_t textures_bits() const { if (auto* d = direct()) return d->textures; return uint32_t((memory::IsHandle(address + 104) ? uint32_t(memory::OwnerLoad(address + 104, 4)) : guest::LoadU32(address + 104))); }
  void set_textures_bits(uint32_t v) const { if (auto* d = direct()) { d->textures = v; return; } if (memory::IsHandle(address + 104)) memory::OwnerStore(address + 104, 4, v); else guest::StoreU32(address + 104, v); }
  uint32_t textures() const { if (auto* d = direct()) return d->textures; return uint32_t((memory::IsHandle(address + 104) ? uint32_t(memory::OwnerLoad(address + 104, 4)) : guest::LoadU32(address + 104))); }
  void set_textures(uint32_t v) const { if (auto* d = direct()) { d->textures = v; return; } if (memory::IsHandle(address + 104)) memory::OwnerStore(address + 104, 4, v); else guest::StoreU32(address + 104, v); }
  uint32_t texture_set_address() const { return address + 108; }
  uint32_t texture_set_bits() const { if (auto* d = direct()) return d->texture_set; return uint32_t((memory::IsHandle(address + 108) ? uint32_t(memory::OwnerLoad(address + 108, 4)) : guest::LoadU32(address + 108))); }
  void set_texture_set_bits(uint32_t v) const { if (auto* d = direct()) { d->texture_set = v; return; } if (memory::IsHandle(address + 108)) memory::OwnerStore(address + 108, 4, v); else guest::StoreU32(address + 108, v); }
  uint32_t texture_set() const { if (auto* d = direct()) return d->texture_set; return uint32_t((memory::IsHandle(address + 108) ? uint32_t(memory::OwnerLoad(address + 108, 4)) : guest::LoadU32(address + 108))); }
  void set_texture_set(uint32_t v) const { if (auto* d = direct()) { d->texture_set = v; return; } if (memory::IsHandle(address + 108)) memory::OwnerStore(address + 108, 4, v); else guest::StoreU32(address + 108, v); }
  uint32_t loaded_address() const { return address + 112; }
  uint32_t loaded_bits() const { if (auto* d = direct()) return d->loaded; return uint32_t((memory::IsHandle(address + 112) ? uint32_t(memory::OwnerLoad(address + 112, 4)) : guest::LoadU32(address + 112))); }
  void set_loaded_bits(uint32_t v) const { if (auto* d = direct()) { d->loaded = v; return; } if (memory::IsHandle(address + 112)) memory::OwnerStore(address + 112, 4, v); else guest::StoreU32(address + 112, v); }
  uint32_t loaded() const { if (auto* d = direct()) return d->loaded; return uint32_t((memory::IsHandle(address + 112) ? uint32_t(memory::OwnerLoad(address + 112, 4)) : guest::LoadU32(address + 112))); }
  void set_loaded(uint32_t v) const { if (auto* d = direct()) { d->loaded = v; return; } if (memory::IsHandle(address + 112)) memory::OwnerStore(address + 112, 4, v); else guest::StoreU32(address + 112, v); }
  // an index into the 12-byte entries at 0x82008558 (the set-up's +0)
  uint32_t viewport_entry_address() const { return address + 116; }
  uint32_t viewport_entry_bits() const { if (auto* d = direct()) return d->viewport_entry; return uint32_t((memory::IsHandle(address + 116) ? uint32_t(memory::OwnerLoad(address + 116, 4)) : guest::LoadU32(address + 116))); }
  void set_viewport_entry_bits(uint32_t v) const { if (auto* d = direct()) { d->viewport_entry = v; return; } if (memory::IsHandle(address + 116)) memory::OwnerStore(address + 116, 4, v); else guest::StoreU32(address + 116, v); }
  uint32_t viewport_entry() const { if (auto* d = direct()) return d->viewport_entry; return uint32_t((memory::IsHandle(address + 116) ? uint32_t(memory::OwnerLoad(address + 116, 4)) : guest::LoadU32(address + 116))); }
  void set_viewport_entry(uint32_t v) const { if (auto* d = direct()) { d->viewport_entry = v; return; } if (memory::IsHandle(address + 116)) memory::OwnerStore(address + 116, 4, v); else guest::StoreU32(address + 116, v); }
  // an index into the pairs at 0x820085A0 (the set-up's +4)
  uint32_t second_index_address() const { return address + 120; }
  uint32_t second_index_bits() const { if (auto* d = direct()) return d->second_index; return uint32_t((memory::IsHandle(address + 120) ? uint32_t(memory::OwnerLoad(address + 120, 4)) : guest::LoadU32(address + 120))); }
  void set_second_index_bits(uint32_t v) const { if (auto* d = direct()) { d->second_index = v; return; } if (memory::IsHandle(address + 120)) memory::OwnerStore(address + 120, 4, v); else guest::StoreU32(address + 120, v); }
  uint32_t second_index() const { if (auto* d = direct()) return d->second_index; return uint32_t((memory::IsHandle(address + 120) ? uint32_t(memory::OwnerLoad(address + 120, 4)) : guest::LoadU32(address + 120))); }
  void set_second_index(uint32_t v) const { if (auto* d = direct()) { d->second_index = v; return; } if (memory::IsHandle(address + 120)) memory::OwnerStore(address + 120, 4, v); else guest::StoreU32(address + 120, v); }
  uint32_t unknown_124_address() const { return address + 124; }
  uint32_t unknown_124_bits() const { if (auto* d = direct()) return d->unknown_124; return uint32_t((memory::IsHandle(address + 124) ? uint32_t(memory::OwnerLoad(address + 124, 4)) : guest::LoadU32(address + 124))); }
  void set_unknown_124_bits(uint32_t v) const { if (auto* d = direct()) { d->unknown_124 = v; return; } if (memory::IsHandle(address + 124)) memory::OwnerStore(address + 124, 4, v); else guest::StoreU32(address + 124, v); }
  uint32_t unknown_124() const { if (auto* d = direct()) return d->unknown_124; return uint32_t((memory::IsHandle(address + 124) ? uint32_t(memory::OwnerLoad(address + 124, 4)) : guest::LoadU32(address + 124))); }
  void set_unknown_124(uint32_t v) const { if (auto* d = direct()) { d->unknown_124 = v; return; } if (memory::IsHandle(address + 124)) memory::OwnerStore(address + 124, 4, v); else guest::StoreU32(address + 124, v); }
  // the slot of the car's own view
  uint32_t view_slot_address() const { return address + 128; }
  uint32_t view_slot_bits() const { if (auto* d = direct()) return d->view_slot; return uint32_t((memory::IsHandle(address + 128) ? uint32_t(memory::OwnerLoad(address + 128, 4)) : guest::LoadU32(address + 128))); }
  void set_view_slot_bits(uint32_t v) const { if (auto* d = direct()) { d->view_slot = v; return; } if (memory::IsHandle(address + 128)) memory::OwnerStore(address + 128, 4, v); else guest::StoreU32(address + 128, v); }
  uint32_t view_slot() const { if (auto* d = direct()) return d->view_slot; return uint32_t((memory::IsHandle(address + 128) ? uint32_t(memory::OwnerLoad(address + 128, 4)) : guest::LoadU32(address + 128))); }
  void set_view_slot(uint32_t v) const { if (auto* d = direct()) { d->view_slot = v; return; } if (memory::IsHandle(address + 128)) memory::OwnerStore(address + 128, 4, v); else guest::StoreU32(address + 128, v); }
  // [0x826C5B2C] + 4 at the set-up
  uint32_t race_word_4_address() const { return address + 132; }
  uint32_t race_word_4_bits() const { if (auto* d = direct()) return d->race_word_4; return uint32_t((memory::IsHandle(address + 132) ? uint32_t(memory::OwnerLoad(address + 132, 4)) : guest::LoadU32(address + 132))); }
  void set_race_word_4_bits(uint32_t v) const { if (auto* d = direct()) { d->race_word_4 = v; return; } if (memory::IsHandle(address + 132)) memory::OwnerStore(address + 132, 4, v); else guest::StoreU32(address + 132, v); }
  uint32_t race_word_4() const { if (auto* d = direct()) return d->race_word_4; return uint32_t((memory::IsHandle(address + 132) ? uint32_t(memory::OwnerLoad(address + 132, 4)) : guest::LoadU32(address + 132))); }
  void set_race_word_4(uint32_t v) const { if (auto* d = direct()) { d->race_word_4 = v; return; } if (memory::IsHandle(address + 132)) memory::OwnerStore(address + 132, 4, v); else guest::StoreU32(address + 132, v); }
  // [0x826C5B2C] + 28 at the set-up; the effects update with 0 or 3
  uint32_t race_word_28_address() const { return address + 136; }
  uint32_t race_word_28_bits() const { if (auto* d = direct()) return d->race_word_28; return uint32_t((memory::IsHandle(address + 136) ? uint32_t(memory::OwnerLoad(address + 136, 4)) : guest::LoadU32(address + 136))); }
  void set_race_word_28_bits(uint32_t v) const { if (auto* d = direct()) { d->race_word_28 = v; return; } if (memory::IsHandle(address + 136)) memory::OwnerStore(address + 136, 4, v); else guest::StoreU32(address + 136, v); }
  uint32_t race_word_28() const { if (auto* d = direct()) return d->race_word_28; return uint32_t((memory::IsHandle(address + 136) ? uint32_t(memory::OwnerLoad(address + 136, 4)) : guest::LoadU32(address + 136))); }
  void set_race_word_28(uint32_t v) const { if (auto* d = direct()) { d->race_word_28 = v; return; } if (memory::IsHandle(address + 136)) memory::OwnerStore(address + 136, 4, v); else guest::StoreU32(address + 136, v); }
  // [0x826C5B2C] + 32 at the set-up
  uint32_t race_word_32_address() const { return address + 140; }
  uint32_t race_word_32_bits() const { if (auto* d = direct()) return d->race_word_32; return uint32_t((memory::IsHandle(address + 140) ? uint32_t(memory::OwnerLoad(address + 140, 4)) : guest::LoadU32(address + 140))); }
  void set_race_word_32_bits(uint32_t v) const { if (auto* d = direct()) { d->race_word_32 = v; return; } if (memory::IsHandle(address + 140)) memory::OwnerStore(address + 140, 4, v); else guest::StoreU32(address + 140, v); }
  uint32_t race_word_32() const { if (auto* d = direct()) return d->race_word_32; return uint32_t((memory::IsHandle(address + 140) ? uint32_t(memory::OwnerLoad(address + 140, 4)) : guest::LoadU32(address + 140))); }
  void set_race_word_32(uint32_t v) const { if (auto* d = direct()) { d->race_word_32 = v; return; } if (memory::IsHandle(address + 140)) memory::OwnerStore(address + 140, 4, v); else guest::StoreU32(address + 140, v); }
  // the effects' parameter table 0x82616F50
  uint32_t params_address() const { return address + 144; }
  uint32_t params_bits() const { if (auto* d = direct()) return d->params; return uint32_t((memory::IsHandle(address + 144) ? uint32_t(memory::OwnerLoad(address + 144, 4)) : guest::LoadU32(address + 144))); }
  void set_params_bits(uint32_t v) const { if (auto* d = direct()) { d->params = v; return; } if (memory::IsHandle(address + 144)) memory::OwnerStore(address + 144, 4, v); else guest::StoreU32(address + 144, v); }
  template <typename T = CarOverlaysParams>
  T params() const { return T(params_bits()); }
  void set_params(const View& w) const { set_params_bits(w.address); }
  void set_params(uint32_t v) const { set_params_bits(v); }
  // 4 Trail pointers, one a wheel
  uint32_t trails_address() const { return address + 148; }
  uint8_t* trails() const { return memory::IsHandle(address) ? static_cast<uint8_t*>(memory::HandleObject(address)) + 148 : guest::Pointer(address + 148); }
  // 4 Smoke pointers, one a wheel
  uint32_t smokes_address() const { return address + 164; }
  uint8_t* smokes() const { return memory::IsHandle(address) ? static_cast<uint8_t*>(memory::HandleObject(address)) + 164 : guest::Pointer(address + 164); }
  // five words cleared by CreateChildren
  uint32_t unknown_180_address() const { return address + 180; }
  uint8_t* unknown_180() const { return memory::IsHandle(address) ? static_cast<uint8_t*>(memory::HandleObject(address)) + 180 : guest::Pointer(address + 180); }
  // 4 LightSprite pointers (model points 4-7)
  uint32_t light_sprites_address() const { return address + 200; }
  uint8_t* light_sprites() const { return memory::IsHandle(address) ? static_cast<uint8_t*>(memory::HandleObject(address)) + 200 : guest::Pointer(address + 200); }
  // 14 words cleared by CreateChildren
  uint32_t unknown_216_address() const { return address + 216; }
  uint8_t* unknown_216() const { return memory::IsHandle(address) ? static_cast<uint8_t*>(memory::HandleObject(address)) + 216 : guest::Pointer(address + 216); }
  // 14 words cleared by CreateChildren
  uint32_t unknown_272_address() const { return address + 272; }
  uint8_t* unknown_272() const { return memory::IsHandle(address) ? static_cast<uint8_t*>(memory::HandleObject(address)) + 272 : guest::Pointer(address + 272); }
  // 8 Sparks pointers
  uint32_t sparks_address() const { return address + 328; }
  uint8_t* sparks() const { return memory::IsHandle(address) ? static_cast<uint8_t*>(memory::HandleObject(address)) + 328 : guest::Pointer(address + 328); }
  // 4 ParticlesB pointers (model points 4-7)
  uint32_t particles_b_address() const { return address + 360; }
  uint8_t* particles_b() const { return memory::IsHandle(address) ? static_cast<uint8_t*>(memory::HandleObject(address)) + 360 : guest::Pointer(address + 360); }
  // the marker above the car
  uint32_t marker_address() const { return address + 376; }
  uint32_t marker_bits() const { if (auto* d = direct()) return d->marker; return uint32_t((memory::IsHandle(address + 376) ? uint32_t(memory::OwnerLoad(address + 376, 4)) : guest::LoadU32(address + 376))); }
  void set_marker_bits(uint32_t v) const { if (auto* d = direct()) { d->marker = v; return; } if (memory::IsHandle(address + 376)) memory::OwnerStore(address + 376, 4, v); else guest::StoreU32(address + 376, v); }
  template <typename T = Marker>
  T marker() const { return T(marker_bits()); }
  void set_marker(const View& w) const { set_marker_bits(w.address); }
  void set_marker(uint32_t v) const { set_marker_bits(v); }
  // 4 ParticlesC handles (model points 14-17: the red trails behind the lights)
  uint32_t particles_c_address() const { return address + 380; }
  uint8_t* particles_c() const { return memory::IsHandle(address) ? static_cast<uint8_t*>(memory::HandleObject(address)) + 380 : guest::Pointer(address + 380); }
  // 9 ModelSprite pointers
  uint32_t model_sprites_address() const { return address + 396; }
  uint8_t* model_sprites() const { return memory::IsHandle(address) ? static_cast<uint8_t*>(memory::HandleObject(address)) + 396 : guest::Pointer(address + 396); }
  // 12 bytes a wheel
  template <typename T = CarOverlaysWheel>
  T wheels(uint32_t i) const { return T(address + 432 + i * T::kSize); }
  // cleared by the reset (with the rates after it)
  uint32_t unknown_480_address() const { return address + 480; }
  uint8_t* unknown_480() const { return memory::IsHandle(address) ? static_cast<uint8_t*>(memory::HandleObject(address)) + 480 : guest::Pointer(address + 480); }
  // +48 x wheel: the wheel's smoke rate accumulator (f32), the rest of each 48 bytes cleared by the reset
  uint32_t smoke_rates_address() const { return address + 528; }
  uint8_t* smoke_rates() const { return memory::IsHandle(address) ? static_cast<uint8_t*>(memory::HandleObject(address)) + 528 : guest::Pointer(address + 528); }
  // the vehicle's word +2252
  uint32_t vehicle_word_2252_address() const { return address + 720; }
  uint32_t vehicle_word_2252_bits() const { if (auto* d = direct()) return d->vehicle_word_2252; return uint32_t((memory::IsHandle(address + 720) ? uint32_t(memory::OwnerLoad(address + 720, 4)) : guest::LoadU32(address + 720))); }
  void set_vehicle_word_2252_bits(uint32_t v) const { if (auto* d = direct()) { d->vehicle_word_2252 = v; return; } if (memory::IsHandle(address + 720)) memory::OwnerStore(address + 720, 4, v); else guest::StoreU32(address + 720, v); }
  uint32_t vehicle_word_2252() const { if (auto* d = direct()) return d->vehicle_word_2252; return uint32_t((memory::IsHandle(address + 720) ? uint32_t(memory::OwnerLoad(address + 720, 4)) : guest::LoadU32(address + 720))); }
  void set_vehicle_word_2252(uint32_t v) const { if (auto* d = direct()) { d->vehicle_word_2252 = v; return; } if (memory::IsHandle(address + 720)) memory::OwnerStore(address + 720, 4, v); else guest::StoreU32(address + 720, v); }
  // 1.0 at construction
  uint32_t unknown_748_address() const { return address + 748; }
  uint32_t unknown_748_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->unknown_748); return uint32_t((memory::IsHandle(address + 748) ? uint32_t(memory::OwnerLoad(address + 748, 4)) : guest::LoadU32(address + 748))); }
  void set_unknown_748_bits(uint32_t v) const { if (auto* d = direct()) { d->unknown_748 = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 748)) memory::OwnerStore(address + 748, 4, v); else guest::StoreU32(address + 748, v); }
  float unknown_748() const { return std::bit_cast<float>(unknown_748_bits()); }
  void set_unknown_748(float v) const { set_unknown_748_bits(std::bit_cast<uint32_t>(v)); }
  // probably a vector, 1.0 at construction
  uint32_t unknown_752_address() const { return address + 752; }
  uint8_t* unknown_752() const { return memory::IsHandle(address) ? static_cast<uint8_t*>(memory::HandleObject(address)) + 752 : guest::Pointer(address + 752); }
  // 1.0 at construction
  uint32_t unknown_764_address() const { return address + 764; }
  uint32_t unknown_764_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->unknown_764); return uint32_t((memory::IsHandle(address + 764) ? uint32_t(memory::OwnerLoad(address + 764, 4)) : guest::LoadU32(address + 764))); }
  void set_unknown_764_bits(uint32_t v) const { if (auto* d = direct()) { d->unknown_764 = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 764)) memory::OwnerStore(address + 764, 4, v); else guest::StoreU32(address + 764, v); }
  float unknown_764() const { return std::bit_cast<float>(unknown_764_bits()); }
  void set_unknown_764(float v) const { set_unknown_764_bits(std::bit_cast<uint32_t>(v)); }
  // 0.0 at construction and reset
  uint32_t color_r_address() const { return address + 768; }
  uint32_t color_r_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->color_r); return uint32_t((memory::IsHandle(address + 768) ? uint32_t(memory::OwnerLoad(address + 768, 4)) : guest::LoadU32(address + 768))); }
  void set_color_r_bits(uint32_t v) const { if (auto* d = direct()) { d->color_r = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 768)) memory::OwnerStore(address + 768, 4, v); else guest::StoreU32(address + 768, v); }
  float color_r() const { return std::bit_cast<float>(color_r_bits()); }
  void set_color_r(float v) const { set_color_r_bits(std::bit_cast<uint32_t>(v)); }
  // 0.0 at construction and reset
  uint32_t color_g_address() const { return address + 772; }
  uint32_t color_g_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->color_g); return uint32_t((memory::IsHandle(address + 772) ? uint32_t(memory::OwnerLoad(address + 772, 4)) : guest::LoadU32(address + 772))); }
  void set_color_g_bits(uint32_t v) const { if (auto* d = direct()) { d->color_g = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 772)) memory::OwnerStore(address + 772, 4, v); else guest::StoreU32(address + 772, v); }
  float color_g() const { return std::bit_cast<float>(color_g_bits()); }
  void set_color_g(float v) const { set_color_g_bits(std::bit_cast<uint32_t>(v)); }
  // 0.0 at construction and reset
  uint32_t color_b_address() const { return address + 776; }
  uint32_t color_b_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->color_b); return uint32_t((memory::IsHandle(address + 776) ? uint32_t(memory::OwnerLoad(address + 776, 4)) : guest::LoadU32(address + 776))); }
  void set_color_b_bits(uint32_t v) const { if (auto* d = direct()) { d->color_b = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 776)) memory::OwnerStore(address + 776, 4, v); else guest::StoreU32(address + 776, v); }
  float color_b() const { return std::bit_cast<float>(color_b_bits()); }
  void set_color_b(float v) const { set_color_b_bits(std::bit_cast<uint32_t>(v)); }
  // 1.0 at construction and reset
  uint32_t color_a_address() const { return address + 780; }
  uint32_t color_a_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->color_a); return uint32_t((memory::IsHandle(address + 780) ? uint32_t(memory::OwnerLoad(address + 780, 4)) : guest::LoadU32(address + 780))); }
  void set_color_a_bits(uint32_t v) const { if (auto* d = direct()) { d->color_a = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 780)) memory::OwnerStore(address + 780, 4, v); else guest::StoreU32(address + 780, v); }
  float color_a() const { return std::bit_cast<float>(color_a_bits()); }
  void set_color_a(float v) const { set_color_a_bits(std::bit_cast<uint32_t>(v)); }
  // the viewport's +1860: 1 and 2 turn some effects off
  uint32_t view_mode_address() const { return address + 784; }
  uint32_t view_mode_bits() const { if (auto* d = direct()) return d->view_mode; return uint32_t((memory::IsHandle(address + 784) ? uint32_t(memory::OwnerLoad(address + 784, 4)) : guest::LoadU32(address + 784))); }
  void set_view_mode_bits(uint32_t v) const { if (auto* d = direct()) { d->view_mode = v; return; } if (memory::IsHandle(address + 784)) memory::OwnerStore(address + 784, 4, v); else guest::StoreU32(address + 784, v); }
  uint32_t view_mode() const { if (auto* d = direct()) return d->view_mode; return uint32_t((memory::IsHandle(address + 784) ? uint32_t(memory::OwnerLoad(address + 784, 4)) : guest::LoadU32(address + 784))); }
  void set_view_mode(uint32_t v) const { if (auto* d = direct()) { d->view_mode = v; return; } if (memory::IsHandle(address + 784)) memory::OwnerStore(address + 784, 4, v); else guest::StoreU32(address + 784, v); }
  // 6 at construction and reset
  uint32_t unknown_788_address() const { return address + 788; }
  uint32_t unknown_788_bits() const { if (auto* d = direct()) return d->unknown_788; return uint32_t((memory::IsHandle(address + 788) ? uint32_t(memory::OwnerLoad(address + 788, 4)) : guest::LoadU32(address + 788))); }
  void set_unknown_788_bits(uint32_t v) const { if (auto* d = direct()) { d->unknown_788 = v; return; } if (memory::IsHandle(address + 788)) memory::OwnerStore(address + 788, 4, v); else guest::StoreU32(address + 788, v); }
  uint32_t unknown_788() const { if (auto* d = direct()) return d->unknown_788; return uint32_t((memory::IsHandle(address + 788) ? uint32_t(memory::OwnerLoad(address + 788, 4)) : guest::LoadU32(address + 788))); }
  void set_unknown_788(uint32_t v) const { if (auto* d = direct()) { d->unknown_788 = v; return; } if (memory::IsHandle(address + 788)) memory::OwnerStore(address + 788, 4, v); else guest::StoreU32(address + 788, v); }
  // the bound viewport's camera entry (CarOverlays::BindViewport's out +0)
  uint32_t viewport_record_address() const { return address + 796; }
  uint32_t viewport_record_bits() const { if (auto* d = direct()) return d->viewport_record; return uint32_t((memory::IsHandle(address + 796) ? uint32_t(memory::OwnerLoad(address + 796, 4)) : guest::LoadU32(address + 796))); }
  void set_viewport_record_bits(uint32_t v) const { if (auto* d = direct()) { d->viewport_record = v; return; } if (memory::IsHandle(address + 796)) memory::OwnerStore(address + 796, 4, v); else guest::StoreU32(address + 796, v); }
  uint32_t viewport_record() const { if (auto* d = direct()) return d->viewport_record; return uint32_t((memory::IsHandle(address + 796) ? uint32_t(memory::OwnerLoad(address + 796, 4)) : guest::LoadU32(address + 796))); }
  void set_viewport_record(uint32_t v) const { if (auto* d = direct()) { d->viewport_record = v; return; } if (memory::IsHandle(address + 796)) memory::OwnerStore(address + 796, 4, v); else guest::StoreU32(address + 796, v); }
  // the bound camera pass (its eye at +400)
  uint32_t camera_pass_address() const { return address + 800; }
  uint32_t camera_pass_bits() const { if (auto* d = direct()) return d->camera_pass; return uint32_t((memory::IsHandle(address + 800) ? uint32_t(memory::OwnerLoad(address + 800, 4)) : guest::LoadU32(address + 800))); }
  void set_camera_pass_bits(uint32_t v) const { if (auto* d = direct()) { d->camera_pass = v; return; } if (memory::IsHandle(address + 800)) memory::OwnerStore(address + 800, 4, v); else guest::StoreU32(address + 800, v); }
  uint32_t camera_pass() const { if (auto* d = direct()) return d->camera_pass; return uint32_t((memory::IsHandle(address + 800) ? uint32_t(memory::OwnerLoad(address + 800, 4)) : guest::LoadU32(address + 800))); }
  void set_camera_pass(uint32_t v) const { if (auto* d = direct()) { d->camera_pass = v; return; } if (memory::IsHandle(address + 800)) memory::OwnerStore(address + 800, 4, v); else guest::StoreU32(address + 800, v); }
  // the two words at 0x820085A0 + 8 x the second index
  uint32_t viewport_pair_address() const { return address + 804; }
  uint8_t* viewport_pair() const { return memory::IsHandle(address) ? static_cast<uint8_t*>(memory::HandleObject(address)) + 804 : guest::Pointer(address + 804); }
  // 1 during UpdateSparks (0 again in view modes 1 and 2)
  uint32_t sparks_updating_address() const { return address + 812; }
  uint32_t sparks_updating_bits() const { if (auto* d = direct()) return d->sparks_updating; return uint32_t((memory::IsHandle(address + 812) ? uint32_t(memory::OwnerLoad(address + 812, 4)) : guest::LoadU32(address + 812))); }
  void set_sparks_updating_bits(uint32_t v) const { if (auto* d = direct()) { d->sparks_updating = v; return; } if (memory::IsHandle(address + 812)) memory::OwnerStore(address + 812, 4, v); else guest::StoreU32(address + 812, v); }
  uint32_t sparks_updating() const { if (auto* d = direct()) return d->sparks_updating; return uint32_t((memory::IsHandle(address + 812) ? uint32_t(memory::OwnerLoad(address + 812, 4)) : guest::LoadU32(address + 812))); }
  void set_sparks_updating(uint32_t v) const { if (auto* d = direct()) { d->sparks_updating = v; return; } if (memory::IsHandle(address + 812)) memory::OwnerStore(address + 812, 4, v); else guest::StoreU32(address + 812, v); }
  uint32_t marker_shown_address() const { return address + 816; }
  uint32_t marker_shown_bits() const { if (auto* d = direct()) return d->marker_shown; return uint32_t((memory::IsHandle(address + 816) ? uint32_t(memory::OwnerLoad(address + 816, 4)) : guest::LoadU32(address + 816))); }
  void set_marker_shown_bits(uint32_t v) const { if (auto* d = direct()) { d->marker_shown = v; return; } if (memory::IsHandle(address + 816)) memory::OwnerStore(address + 816, 4, v); else guest::StoreU32(address + 816, v); }
  uint32_t marker_shown() const { if (auto* d = direct()) return d->marker_shown; return uint32_t((memory::IsHandle(address + 816) ? uint32_t(memory::OwnerLoad(address + 816, 4)) : guest::LoadU32(address + 816))); }
  void set_marker_shown(uint32_t v) const { if (auto* d = direct()) { d->marker_shown = v; return; } if (memory::IsHandle(address + 816)) memory::OwnerStore(address + 816, 4, v); else guest::StoreU32(address + 816, v); }
  // 0 at the set-up; read by the marker's and model sprites' kinds
  uint32_t unknown_820_address() const { return address + 820; }
  uint32_t unknown_820_bits() const { if (auto* d = direct()) return d->unknown_820; return uint32_t((memory::IsHandle(address + 820) ? uint32_t(memory::OwnerLoad(address + 820, 4)) : guest::LoadU32(address + 820))); }
  void set_unknown_820_bits(uint32_t v) const { if (auto* d = direct()) { d->unknown_820 = v; return; } if (memory::IsHandle(address + 820)) memory::OwnerStore(address + 820, 4, v); else guest::StoreU32(address + 820, v); }
  uint32_t unknown_820() const { if (auto* d = direct()) return d->unknown_820; return uint32_t((memory::IsHandle(address + 820) ? uint32_t(memory::OwnerLoad(address + 820, 4)) : guest::LoadU32(address + 820))); }
  void set_unknown_820(uint32_t v) const { if (auto* d = direct()) { d->unknown_820 = v; return; } if (memory::IsHandle(address + 820)) memory::OwnerStore(address + 820, 4, v); else guest::StoreU32(address + 820, v); }
  // 0 at the set-up; read by the marker's kind
  uint32_t unknown_824_address() const { return address + 824; }
  uint32_t unknown_824_bits() const { if (auto* d = direct()) return d->unknown_824; return uint32_t((memory::IsHandle(address + 824) ? uint32_t(memory::OwnerLoad(address + 824, 4)) : guest::LoadU32(address + 824))); }
  void set_unknown_824_bits(uint32_t v) const { if (auto* d = direct()) { d->unknown_824 = v; return; } if (memory::IsHandle(address + 824)) memory::OwnerStore(address + 824, 4, v); else guest::StoreU32(address + 824, v); }
  uint32_t unknown_824() const { if (auto* d = direct()) return d->unknown_824; return uint32_t((memory::IsHandle(address + 824) ? uint32_t(memory::OwnerLoad(address + 824, 4)) : guest::LoadU32(address + 824))); }
  void set_unknown_824(uint32_t v) const { if (auto* d = direct()) { d->unknown_824 = v; return; } if (memory::IsHandle(address + 824)) memory::OwnerStore(address + 824, 4, v); else guest::StoreU32(address + 824, v); }
  // 0 at the set-up; read by the marker's and model sprites' kinds
  uint32_t unknown_828_address() const { return address + 828; }
  uint32_t unknown_828_bits() const { if (auto* d = direct()) return d->unknown_828; return uint32_t((memory::IsHandle(address + 828) ? uint32_t(memory::OwnerLoad(address + 828, 4)) : guest::LoadU32(address + 828))); }
  void set_unknown_828_bits(uint32_t v) const { if (auto* d = direct()) { d->unknown_828 = v; return; } if (memory::IsHandle(address + 828)) memory::OwnerStore(address + 828, 4, v); else guest::StoreU32(address + 828, v); }
  uint32_t unknown_828() const { if (auto* d = direct()) return d->unknown_828; return uint32_t((memory::IsHandle(address + 828) ? uint32_t(memory::OwnerLoad(address + 828, 4)) : guest::LoadU32(address + 828))); }
  void set_unknown_828(uint32_t v) const { if (auto* d = direct()) { d->unknown_828 = v; return; } if (memory::IsHandle(address + 828)) memory::OwnerStore(address + 828, 4, v); else guest::StoreU32(address + 828, v); }
  uint32_t last_vehicle_address() const { return address + 832; }
  uint32_t last_vehicle_bits() const { if (auto* d = direct()) return d->last_vehicle; return uint32_t((memory::IsHandle(address + 832) ? uint32_t(memory::OwnerLoad(address + 832, 4)) : guest::LoadU32(address + 832))); }
  void set_last_vehicle_bits(uint32_t v) const { if (auto* d = direct()) { d->last_vehicle = v; return; } if (memory::IsHandle(address + 832)) memory::OwnerStore(address + 832, 4, v); else guest::StoreU32(address + 832, v); }
  uint32_t last_vehicle() const { if (auto* d = direct()) return d->last_vehicle; return uint32_t((memory::IsHandle(address + 832) ? uint32_t(memory::OwnerLoad(address + 832, 4)) : guest::LoadU32(address + 832))); }
  void set_last_vehicle(uint32_t v) const { if (auto* d = direct()) { d->last_vehicle = v; return; } if (memory::IsHandle(address + 832)) memory::OwnerStore(address + 832, 4, v); else guest::StoreU32(address + 832, v); }
  // -1 none
  uint32_t racer_id_address() const { return address + 836; }
  uint32_t racer_id_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->racer_id); return uint32_t((memory::IsHandle(address + 836) ? uint32_t(memory::OwnerLoad(address + 836, 4)) : guest::LoadU32(address + 836))); }
  void set_racer_id_bits(uint32_t v) const { if (auto* d = direct()) { d->racer_id = std::bit_cast<int32_t>(v); return; } if (memory::IsHandle(address + 836)) memory::OwnerStore(address + 836, 4, v); else guest::StoreU32(address + 836, v); }
  int32_t racer_id() const { return int32_t(racer_id_bits()); }
  void set_racer_id(int32_t v) const { set_racer_id_bits(uint32_t(v)); }
};

// embedded; measure: -
#pragma pack(push, 1)
struct CarOverlaysWheelData {
  uint32_t trail_counter = 0;  // +0
  uint32_t smoke_counter = 0;  // +4
  uint32_t trail_added = 0;  // +8
};
#pragma pack(pop)
static_assert(sizeof(CarOverlaysWheelData) == 12);
inline constexpr memory::LayoutField kCarOverlaysWheelFields[] = {{0, 4}, {4, 4}, {8, 4}};
inline constexpr memory::Layout kCarOverlaysWheelLayout = {kCarOverlaysWheelFields, 3};

struct CarOverlaysWheel : View {
  using View::View;
  static constexpr uint32_t kSize = 12;
  static constexpr bool kHost = true;
  static constexpr bool kDual = false;
  CarOverlaysWheelData* data() const { return static_cast<CarOverlaysWheelData*>(memory::HandleObject(address)); }
  static CarOverlaysWheel New() {
    return CarOverlaysWheel(memory::MakeHandle(new CarOverlaysWheelData(), sizeof(CarOverlaysWheelData), "CarOverlaysWheel", &kCarOverlaysWheelLayout));
  }
  template <uint32_t Stride = kSize>
  static CarOverlaysWheel NewArray(uint32_t count) {
    static_assert(sizeof(CarOverlaysWheelData) == Stride, "an array's stride is the guest size");
    auto* p = static_cast<CarOverlaysWheelData*>(::operator new(sizeof(CarOverlaysWheelData) * std::max<uint32_t>(count, 1)));
    for (uint32_t i = 0; i < count; i++) new (p + i) CarOverlaysWheelData();
    return CarOverlaysWheel(memory::MakeHandle(p, sizeof(CarOverlaysWheelData) * count, "CarOverlaysWheel", &kCarOverlaysWheelLayout, sizeof(CarOverlaysWheelData)));
  }
  CarOverlaysWheel at(uint32_t i) const { return CarOverlaysWheel(address + i * kSize); }
  void Delete() const { if (address) memory::FreeHandle(address); }
  CarOverlaysWheelData* direct() const { return static_cast<CarOverlaysWheelData*>(memory::HandleOwn(address, &kCarOverlaysWheelLayout)); }
  uint64_t load_at(uint32_t offset, uint32_t width) const { if (auto* d = direct()) return memory::LoadOverlay(reinterpret_cast<const uint8_t*>(d), kCarOverlaysWheelLayout, offset, width); return memory::IsHandle(address + offset) ? memory::OwnerLoad(address + offset, width) : width == 1 ? guest::LoadU8(address + offset) : width == 2 ? guest::LoadU16(address + offset) : width == 4 ? guest::LoadU32(address + offset) : guest::LoadU64(address + offset); }
  void store_at(uint32_t offset, uint32_t width, uint64_t v) const { if (auto* d = direct()) { memory::StoreOverlay(reinterpret_cast<uint8_t*>(d), kCarOverlaysWheelLayout, offset, width, v); return; } if (memory::IsHandle(address + offset)) memory::OwnerStore(address + offset, width, v); else if (width == 1) guest::StoreU8(address + offset, uint8_t(v)); else if (width == 2) guest::StoreU16(address + offset, uint16_t(v)); else if (width == 4) guest::StoreU32(address + offset, uint32_t(v)); else guest::StoreU64(address + offset, v); }
  // counts the slipping ticks against the table's +156 and +160
  uint32_t trail_counter_address() const { return address + 0; }
  uint32_t trail_counter_bits() const { if (auto* d = direct()) return d->trail_counter; return uint32_t((memory::IsHandle(address + 0) ? uint32_t(memory::OwnerLoad(address + 0, 4)) : guest::LoadU32(address + 0))); }
  void set_trail_counter_bits(uint32_t v) const { if (auto* d = direct()) { d->trail_counter = v; return; } if (memory::IsHandle(address + 0)) memory::OwnerStore(address + 0, 4, v); else guest::StoreU32(address + 0, v); }
  uint32_t trail_counter() const { if (auto* d = direct()) return d->trail_counter; return uint32_t((memory::IsHandle(address + 0) ? uint32_t(memory::OwnerLoad(address + 0, 4)) : guest::LoadU32(address + 0))); }
  void set_trail_counter(uint32_t v) const { if (auto* d = direct()) { d->trail_counter = v; return; } if (memory::IsHandle(address + 0)) memory::OwnerStore(address + 0, 4, v); else guest::StoreU32(address + 0, v); }
  // up to 25 on surface 8, then counts down while smoke is emitted
  uint32_t smoke_counter_address() const { return address + 4; }
  uint32_t smoke_counter_bits() const { if (auto* d = direct()) return d->smoke_counter; return uint32_t((memory::IsHandle(address + 4) ? uint32_t(memory::OwnerLoad(address + 4, 4)) : guest::LoadU32(address + 4))); }
  void set_smoke_counter_bits(uint32_t v) const { if (auto* d = direct()) { d->smoke_counter = v; return; } if (memory::IsHandle(address + 4)) memory::OwnerStore(address + 4, 4, v); else guest::StoreU32(address + 4, v); }
  uint32_t smoke_counter() const { if (auto* d = direct()) return d->smoke_counter; return uint32_t((memory::IsHandle(address + 4) ? uint32_t(memory::OwnerLoad(address + 4, 4)) : guest::LoadU32(address + 4))); }
  void set_smoke_counter(uint32_t v) const { if (auto* d = direct()) { d->smoke_counter = v; return; } if (memory::IsHandle(address + 4)) memory::OwnerStore(address + 4, 4, v); else guest::StoreU32(address + 4, v); }
  // whether the last tick added a trail point
  uint32_t trail_added_address() const { return address + 8; }
  uint32_t trail_added_bits() const { if (auto* d = direct()) return d->trail_added; return uint32_t((memory::IsHandle(address + 8) ? uint32_t(memory::OwnerLoad(address + 8, 4)) : guest::LoadU32(address + 8))); }
  void set_trail_added_bits(uint32_t v) const { if (auto* d = direct()) { d->trail_added = v; return; } if (memory::IsHandle(address + 8)) memory::OwnerStore(address + 8, 4, v); else guest::StoreU32(address + 8, v); }
  uint32_t trail_added() const { if (auto* d = direct()) return d->trail_added; return uint32_t((memory::IsHandle(address + 8) ? uint32_t(memory::OwnerLoad(address + 8, 4)) : guest::LoadU32(address + 8))); }
  void set_trail_added(uint32_t v) const { if (auto* d = direct()) { d->trail_added = v; return; } if (memory::IsHandle(address + 8)) memory::OwnerStore(address + 8, 4, v); else guest::StoreU32(address + 8, v); }
};

// image; measure: -
struct CarOverlaysParams : View {
  using View::View;
  static constexpr uint32_t kSize = 164;
  uint32_t unknown_0() const { return guest::LoadU32(address + 0); }
  void set_unknown_0(uint32_t v) const { guest::StoreU32(address + 0, v); }
  uint32_t unknown_0_address() const { return address + 0; }
  // scales the smoke rates when DebugSwitchOff is set
  float debug_rate_scale() const { return guest::LoadFloat(address + 4); }
  void set_debug_rate_scale(float v) const { guest::StoreFloat(address + 4, v); }
  uint32_t debug_rate_scale_address() const { return address + 4; }
  // smoke on marking surfaces: this plus +12 x slip
  float marks_rate() const { return guest::LoadFloat(address + 8); }
  void set_marks_rate(float v) const { guest::StoreFloat(address + 8, v); }
  uint32_t marks_rate_address() const { return address + 8; }
  float marks_rate_slip() const { return guest::LoadFloat(address + 12); }
  void set_marks_rate_slip(float v) const { guest::StoreFloat(address + 12, v); }
  uint32_t marks_rate_slip_address() const { return address + 12; }
  // the size draw on marking surfaces
  float marks_size() const { return guest::LoadFloat(address + 16); }
  void set_marks_size(float v) const { guest::StoreFloat(address + 16, v); }
  uint32_t marks_size_address() const { return address + 16; }
  // WheelSlip's threshold for the smoke
  float smoke_slip_threshold() const { return guest::LoadFloat(address + 20); }
  void set_smoke_slip_threshold(float v) const { guest::StoreFloat(address + 20, v); }
  uint32_t smoke_slip_threshold_address() const { return address + 20; }
  // times the rate on surface 8
  float surface8_rate() const { return guest::LoadFloat(address + 24); }
  void set_surface8_rate(float v) const { guest::StoreFloat(address + 24, v); }
  uint32_t surface8_rate_address() const { return address + 24; }
  // times the rate while the wheel's smoke counter runs
  float counter_rate() const { return guest::LoadFloat(address + 28); }
  void set_counter_rate(float v) const { guest::StoreFloat(address + 28, v); }
  uint32_t counter_rate_address() const { return address + 28; }
  uint32_t unknown_32_address() const { return address + 32; }
  // the size draw on surface 8 and while the counter runs
  float surface8_size() const { return guest::LoadFloat(address + 44); }
  void set_surface8_size(float v) const { guest::StoreFloat(address + 44, v); }
  uint32_t surface8_size_address() const { return address + 44; }
  uint32_t unknown_48_address() const { return address + 48; }
  // times the rate on surfaces 1-2
  float surface12_rate() const { return guest::LoadFloat(address + 68); }
  void set_surface12_rate(float v) const { guest::StoreFloat(address + 68, v); }
  uint32_t surface12_rate_address() const { return address + 68; }
  uint32_t unknown_72_address() const { return address + 72; }
  // the size draw on surfaces 1-2
  float surface12_size() const { return guest::LoadFloat(address + 80); }
  void set_surface12_size(float v) const { guest::StoreFloat(address + 80, v); }
  uint32_t surface12_size_address() const { return address + 80; }
  uint32_t unknown_84_address() const { return address + 84; }
  // WheelSlip's threshold for the trails
  float trail_slip_threshold() const { return guest::LoadFloat(address + 152); }
  void set_trail_slip_threshold(float v) const { guest::StoreFloat(address + 152, v); }
  uint32_t trail_slip_threshold_address() const { return address + 152; }
  // a trail point is due from this many slipping ticks
  uint32_t trail_least_count() const { return guest::LoadU32(address + 156); }
  void set_trail_least_count(uint32_t v) const { guest::StoreU32(address + 156, v); }
  uint32_t trail_least_count_address() const { return address + 156; }
  // up to this many (the counter capped at twice it)
  uint32_t trail_most_count() const { return guest::LoadU32(address + 160); }
  void set_trail_most_count(uint32_t v) const { guest::StoreU32(address + 160, v); }
  uint32_t trail_most_count_address() const { return address + 160; }
};

// image; measure: -
struct OverlayParams : View {
  using View::View;
  static constexpr uint32_t kSize = 16;
  // in ticks
  uint32_t life() const { return guest::LoadU32(address + 0); }
  void set_life(uint32_t v) const { guest::StoreU32(address + 0, v); }
  uint32_t life_address() const { return address + 0; }
  float size() const { return guest::LoadFloat(address + 4); }
  void set_size(float v) const { guest::StoreFloat(address + 4, v); }
  uint32_t size_address() const { return address + 4; }
  // the alpha or brightness (the trails: the base width)
  float alpha() const { return guest::LoadFloat(address + 8); }
  void set_alpha(float v) const { guest::StoreFloat(address + 8, v); }
  uint32_t alpha_address() const { return address + 8; }
  // fades over this many ticks of life left
  uint32_t fade_ticks() const { return guest::LoadU32(address + 12); }
  void set_fade_ticks(uint32_t v) const { guest::StoreU32(address + 12, v); }
  uint32_t fade_ticks_address() const { return address + 12; }
};

// allocated; measure: OverlayView, CarOverlays.+4
#pragma pack(push, 1)
struct OverlayViewData {
  uint32_t vtable = 0;  // +0
  uint32_t vehicle = 0;  // +4
  uint32_t model = 0;  // +8
  uint32_t viewport = 0;  // +12
};
#pragma pack(pop)
static_assert(sizeof(OverlayViewData) == 16);
inline constexpr memory::LayoutField kOverlayViewFields[] = {{0, 4}, {4, 4}, {8, 4}, {12, 4}};
inline constexpr memory::Layout kOverlayViewLayout = {kOverlayViewFields, 4};

struct OverlayView : View {
  using View::View;
  static constexpr uint32_t kSize = 16;
  static constexpr bool kHost = true;
  static constexpr bool kDual = false;
  static constexpr uint32_t kVtable = 0x82010B5C;
  OverlayViewData* data() const { return static_cast<OverlayViewData*>(memory::HandleObject(address)); }
  static OverlayView New() {
    return OverlayView(memory::MakeHandle(new OverlayViewData(), sizeof(OverlayViewData), "OverlayView", &kOverlayViewLayout));
  }
  template <uint32_t Stride = kSize>
  static OverlayView NewArray(uint32_t count) {
    static_assert(sizeof(OverlayViewData) == Stride, "an array's stride is the guest size");
    auto* p = static_cast<OverlayViewData*>(::operator new(sizeof(OverlayViewData) * std::max<uint32_t>(count, 1)));
    for (uint32_t i = 0; i < count; i++) new (p + i) OverlayViewData();
    return OverlayView(memory::MakeHandle(p, sizeof(OverlayViewData) * count, "OverlayView", &kOverlayViewLayout, sizeof(OverlayViewData)));
  }
  OverlayView at(uint32_t i) const { return OverlayView(address + i * kSize); }
  void Delete() const { if (address) memory::FreeHandle(address); }
  OverlayViewData* direct() const { return static_cast<OverlayViewData*>(memory::HandleOwn(address, &kOverlayViewLayout)); }
  uint64_t load_at(uint32_t offset, uint32_t width) const { if (auto* d = direct()) return memory::LoadOverlay(reinterpret_cast<const uint8_t*>(d), kOverlayViewLayout, offset, width); return memory::IsHandle(address + offset) ? memory::OwnerLoad(address + offset, width) : width == 1 ? guest::LoadU8(address + offset) : width == 2 ? guest::LoadU16(address + offset) : width == 4 ? guest::LoadU32(address + offset) : guest::LoadU64(address + offset); }
  void store_at(uint32_t offset, uint32_t width, uint64_t v) const { if (auto* d = direct()) { memory::StoreOverlay(reinterpret_cast<uint8_t*>(d), kOverlayViewLayout, offset, width, v); return; } if (memory::IsHandle(address + offset)) memory::OwnerStore(address + offset, width, v); else if (width == 1) guest::StoreU8(address + offset, uint8_t(v)); else if (width == 2) guest::StoreU16(address + offset, uint16_t(v)); else if (width == 4) guest::StoreU32(address + offset, uint32_t(v)); else guest::StoreU64(address + offset, v); }
  // 0x82010B5C (OverlayViewVtable)
  uint32_t vtable_address() const { return address + 0; }
  uint32_t vtable_bits() const { if (auto* d = direct()) return d->vtable; return uint32_t((memory::IsHandle(address + 0) ? uint32_t(memory::OwnerLoad(address + 0, 4)) : guest::LoadU32(address + 0))); }
  void set_vtable_bits(uint32_t v) const { if (auto* d = direct()) { d->vtable = v; return; } if (memory::IsHandle(address + 0)) memory::OwnerStore(address + 0, 4, v); else guest::StoreU32(address + 0, v); }
  uint32_t vtable() const { if (auto* d = direct()) return d->vtable; return uint32_t((memory::IsHandle(address + 0) ? uint32_t(memory::OwnerLoad(address + 0, 4)) : guest::LoadU32(address + 0))); }
  void set_vtable(uint32_t v) const { if (auto* d = direct()) { d->vtable = v; return; } if (memory::IsHandle(address + 0)) memory::OwnerStore(address + 0, 4, v); else guest::StoreU32(address + 0, v); }
  uint32_t vehicle_address() const { return address + 4; }
  uint32_t vehicle_bits() const { if (auto* d = direct()) return d->vehicle; return uint32_t((memory::IsHandle(address + 4) ? uint32_t(memory::OwnerLoad(address + 4, 4)) : guest::LoadU32(address + 4))); }
  void set_vehicle_bits(uint32_t v) const { if (auto* d = direct()) { d->vehicle = v; return; } if (memory::IsHandle(address + 4)) memory::OwnerStore(address + 4, 4, v); else guest::StoreU32(address + 4, v); }
  uint32_t vehicle() const { if (auto* d = direct()) return d->vehicle; return uint32_t((memory::IsHandle(address + 4) ? uint32_t(memory::OwnerLoad(address + 4, 4)) : guest::LoadU32(address + 4))); }
  void set_vehicle(uint32_t v) const { if (auto* d = direct()) { d->vehicle = v; return; } if (memory::IsHandle(address + 4)) memory::OwnerStore(address + 4, 4, v); else guest::StoreU32(address + 4, v); }
  // its scene model (0 none)
  uint32_t model_address() const { return address + 8; }
  uint32_t model_bits() const { if (auto* d = direct()) return d->model; return uint32_t((memory::IsHandle(address + 8) ? uint32_t(memory::OwnerLoad(address + 8, 4)) : guest::LoadU32(address + 8))); }
  void set_model_bits(uint32_t v) const { if (auto* d = direct()) { d->model = v; return; } if (memory::IsHandle(address + 8)) memory::OwnerStore(address + 8, 4, v); else guest::StoreU32(address + 8, v); }
  uint32_t model() const { if (auto* d = direct()) return d->model; return uint32_t((memory::IsHandle(address + 8) ? uint32_t(memory::OwnerLoad(address + 8, 4)) : guest::LoadU32(address + 8))); }
  void set_model(uint32_t v) const { if (auto* d = direct()) { d->model = v; return; } if (memory::IsHandle(address + 8)) memory::OwnerStore(address + 8, 4, v); else guest::StoreU32(address + 8, v); }
  uint32_t viewport_address() const { return address + 12; }
  uint32_t viewport_bits() const { if (auto* d = direct()) return d->viewport; return uint32_t((memory::IsHandle(address + 12) ? uint32_t(memory::OwnerLoad(address + 12, 4)) : guest::LoadU32(address + 12))); }
  void set_viewport_bits(uint32_t v) const { if (auto* d = direct()) { d->viewport = v; return; } if (memory::IsHandle(address + 12)) memory::OwnerStore(address + 12, 4, v); else guest::StoreU32(address + 12, v); }
  uint32_t viewport() const { if (auto* d = direct()) return d->viewport; return uint32_t((memory::IsHandle(address + 12) ? uint32_t(memory::OwnerLoad(address + 12, 4)) : guest::LoadU32(address + 12))); }
  void set_viewport(uint32_t v) const { if (auto* d = direct()) { d->viewport = v; return; } if (memory::IsHandle(address + 12)) memory::OwnerStore(address + 12, 4, v); else guest::StoreU32(address + 12, v); }
};

// embedded; measure: ViewDesc, OverlayView::Set.r4
struct ViewDesc : View {
  using View::View;
  static constexpr uint32_t kSize = 12;
  uint32_t vehicle() const { return guest::LoadU32(address + 0); }
  void set_vehicle(uint32_t v) const { guest::StoreU32(address + 0, v); }
  uint32_t vehicle_address() const { return address + 0; }
  uint32_t model() const { return guest::LoadU32(address + 4); }
  void set_model(uint32_t v) const { guest::StoreU32(address + 4, v); }
  uint32_t model_address() const { return address + 4; }
  uint32_t viewport() const { return guest::LoadU32(address + 8); }
  void set_viewport(uint32_t v) const { guest::StoreU32(address + 8, v); }
  uint32_t viewport_address() const { return address + 8; }
};

// embedded; measure: -
struct OverlayViewportBinding : View {
  using View::View;
  static constexpr uint32_t kSize = 16;
  // [[0x826C2CE8] + 4 x entry.0] + 80 x entry.1
  uint32_t record() const { return guest::LoadU32(address + 0); }
  void set_record(uint32_t v) const { guest::StoreU32(address + 0, v); }
  uint32_t record_address() const { return address + 0; }
  // 0x826BAC00 + 592 x entry.2
  uint32_t camera_pass() const { return guest::LoadU32(address + 4); }
  void set_camera_pass(uint32_t v) const { guest::StoreU32(address + 4, v); }
  uint32_t camera_pass_address() const { return address + 4; }
  uint32_t pair_0() const { return guest::LoadU32(address + 8); }
  void set_pair_0(uint32_t v) const { guest::StoreU32(address + 8, v); }
  uint32_t pair_0_address() const { return address + 8; }
  uint32_t pair_1() const { return guest::LoadU32(address + 12); }
  void set_pair_1(uint32_t v) const { guest::StoreU32(address + 12, v); }
  uint32_t pair_1_address() const { return address + 12; }
};

// image; measure: -
struct OverlayViewportEntry : View {
  using View::View;
  static constexpr uint32_t kSize = 12;
  // an index into [0x826C2CE8]
  uint32_t viewport() const { return guest::LoadU32(address + 0); }
  void set_viewport(uint32_t v) const { guest::StoreU32(address + 0, v); }
  uint32_t viewport_address() const { return address + 0; }
  // an 80-byte record of the viewport
  uint32_t record() const { return guest::LoadU32(address + 4); }
  void set_record(uint32_t v) const { guest::StoreU32(address + 4, v); }
  uint32_t record_address() const { return address + 4; }
  // an index of the 592-byte camera passes at 0x826BAC00
  uint32_t camera_pass() const { return guest::LoadU32(address + 8); }
  void set_camera_pass(uint32_t v) const { guest::StoreU32(address + 8, v); }
  uint32_t camera_pass_address() const { return address + 8; }
};

// embedded; measure: Overlay
#pragma pack(push, 1)
struct OverlayData {
  uint32_t vtable = 0;  // +0
  uint8_t pad_4[100] = {};
  uint32_t textures = 0;  // +104
  uint32_t textures_108 = 0;  // +108
};
#pragma pack(pop)
static_assert(sizeof(OverlayData) == 112);
inline constexpr memory::LayoutField kOverlayFields[] = {{0, 4}, {104, 4}, {108, 4}};
inline constexpr memory::Layout kOverlayLayout = {kOverlayFields, 3};

struct Overlay : View {
  using View::View;
  static constexpr uint32_t kSize = 112;
  static constexpr bool kHost = false;
  static constexpr bool kDual = true;
  static constexpr uint32_t kVtable = 0x820085D8;
  OverlayData* data() const { return static_cast<OverlayData*>(memory::HandleObject(address)); }
  bool on_host() const { return memory::IsHandle(address); }
  static Overlay New() {
    return Overlay(memory::MakeHandle(new OverlayData(), sizeof(OverlayData), "Overlay", &kOverlayLayout));
  }
  template <uint32_t Stride = kSize>
  static Overlay NewArray(uint32_t count) {
    static_assert(sizeof(OverlayData) == Stride, "an array's stride is the guest size");
    auto* p = static_cast<OverlayData*>(::operator new(sizeof(OverlayData) * std::max<uint32_t>(count, 1)));
    for (uint32_t i = 0; i < count; i++) new (p + i) OverlayData();
    return Overlay(memory::MakeHandle(p, sizeof(OverlayData) * count, "Overlay", &kOverlayLayout, sizeof(OverlayData)));
  }
  Overlay at(uint32_t i) const { return Overlay(address + i * kSize); }
  void Delete() const { if (address) memory::FreeHandle(address); }
  OverlayData* direct() const { return static_cast<OverlayData*>(memory::HandleOwn(address, &kOverlayLayout)); }
  uint64_t load_at(uint32_t offset, uint32_t width) const { if (auto* d = direct()) return memory::LoadOverlay(reinterpret_cast<const uint8_t*>(d), kOverlayLayout, offset, width); return memory::IsHandle(address + offset) ? memory::OwnerLoad(address + offset, width) : width == 1 ? guest::LoadU8(address + offset) : width == 2 ? guest::LoadU16(address + offset) : width == 4 ? guest::LoadU32(address + offset) : guest::LoadU64(address + offset); }
  void store_at(uint32_t offset, uint32_t width, uint64_t v) const { if (auto* d = direct()) { memory::StoreOverlay(reinterpret_cast<uint8_t*>(d), kOverlayLayout, offset, width, v); return; } if (memory::IsHandle(address + offset)) memory::OwnerStore(address + offset, width, v); else if (width == 1) guest::StoreU8(address + offset, uint8_t(v)); else if (width == 2) guest::StoreU16(address + offset, uint16_t(v)); else if (width == 4) guest::StoreU32(address + offset, uint32_t(v)); else guest::StoreU64(address + offset, v); }
  // 0x820085D8 for the base class
  uint32_t vtable_address() const { return address + 0; }
  uint32_t vtable_bits() const { if (auto* d = direct()) return d->vtable; return uint32_t((memory::IsHandle(address + 0) ? uint32_t(memory::OwnerLoad(address + 0, 4)) : guest::LoadU32(address + 0))); }
  void set_vtable_bits(uint32_t v) const { if (auto* d = direct()) { d->vtable = v; return; } if (memory::IsHandle(address + 0)) memory::OwnerStore(address + 0, 4, v); else guest::StoreU32(address + 0, v); }
  uint32_t vtable() const { if (auto* d = direct()) return d->vtable; return uint32_t((memory::IsHandle(address + 0) ? uint32_t(memory::OwnerLoad(address + 0, 4)) : guest::LoadU32(address + 0))); }
  void set_vtable(uint32_t v) const { if (auto* d = direct()) { d->vtable = v; return; } if (memory::IsHandle(address + 0)) memory::OwnerStore(address + 0, 4, v); else guest::StoreU32(address + 0, v); }
  // SetTextures104 (the car overlays' texture table; particle effect C's texture)
  uint32_t textures_address() const { return address + 104; }
  uint32_t textures_bits() const { if (auto* d = direct()) return d->textures; return uint32_t((memory::IsHandle(address + 104) ? uint32_t(memory::OwnerLoad(address + 104, 4)) : guest::LoadU32(address + 104))); }
  void set_textures_bits(uint32_t v) const { if (auto* d = direct()) { d->textures = v; return; } if (memory::IsHandle(address + 104)) memory::OwnerStore(address + 104, 4, v); else guest::StoreU32(address + 104, v); }
  uint32_t textures() const { if (auto* d = direct()) return d->textures; return uint32_t((memory::IsHandle(address + 104) ? uint32_t(memory::OwnerLoad(address + 104, 4)) : guest::LoadU32(address + 104))); }
  void set_textures(uint32_t v) const { if (auto* d = direct()) { d->textures = v; return; } if (memory::IsHandle(address + 104)) memory::OwnerStore(address + 104, 4, v); else guest::StoreU32(address + 104, v); }
  // SetTextures108 (the texture holder of the trails, smoke, sparks and particle effect B)
  uint32_t textures_108_address() const { return address + 108; }
  uint32_t textures_108_bits() const { if (auto* d = direct()) return d->textures_108; return uint32_t((memory::IsHandle(address + 108) ? uint32_t(memory::OwnerLoad(address + 108, 4)) : guest::LoadU32(address + 108))); }
  void set_textures_108_bits(uint32_t v) const { if (auto* d = direct()) { d->textures_108 = v; return; } if (memory::IsHandle(address + 108)) memory::OwnerStore(address + 108, 4, v); else guest::StoreU32(address + 108, v); }
  uint32_t textures_108() const { if (auto* d = direct()) return d->textures_108; return uint32_t((memory::IsHandle(address + 108) ? uint32_t(memory::OwnerLoad(address + 108, 4)) : guest::LoadU32(address + 108))); }
  void set_textures_108(uint32_t v) const { if (auto* d = direct()) { d->textures_108 = v; return; } if (memory::IsHandle(address + 108)) memory::OwnerStore(address + 108, 4, v); else guest::StoreU32(address + 108, v); }
};

// allocated; measure: -
struct Trail : View {
  using View::View;
  static constexpr uint32_t kSize = 64160;
  static constexpr uint32_t kVtable = 0x820086C0;
  uint32_t vtable() const { return guest::LoadU32(address + 0); }
  void set_vtable(uint32_t v) const { guest::StoreU32(address + 0, v); }
  uint32_t vtable_address() const { return address + 0; }
  // the entries' capacity
  uint32_t capacity() const { return guest::LoadU32(address + 104); }
  void set_capacity(uint32_t v) const { guest::StoreU32(address + 104, v); }
  uint32_t capacity_address() const { return address + 104; }
  // SetTextures108
  uint32_t texture_holder() const { return guest::LoadU32(address + 108); }
  void set_texture_holder(uint32_t v) const { guest::StoreU32(address + 108, v); }
  uint32_t texture_holder_address() const { return address + 108; }
  template <typename T = OverlayParams>
  T params() const { return T(guest::LoadU32(address + 112)); }
  void set_params(const View& v) const { guest::StoreU32(address + 112, v.address); }
  void set_params(uint32_t v) const { guest::StoreU32(address + 112, v); }
  uint32_t params_address() const { return address + 112; }
  // 500 TrailPoint
  uint32_t points_address() const { return address + 128; }
  // the oldest point's index
  uint32_t oldest() const { return guest::LoadU32(address + 64128); }
  void set_oldest(uint32_t v) const { guest::StoreU32(address + 64128, v); }
  uint32_t oldest_address() const { return address + 64128; }
  // where the next point goes
  uint32_t tail() const { return guest::LoadU32(address + 64132); }
  void set_tail(uint32_t v) const { guest::StoreU32(address + 64132, v); }
  uint32_t tail_address() const { return address + 64132; }
  uint32_t count() const { return guest::LoadU32(address + 64136); }
  void set_count(uint32_t v) const { guest::StoreU32(address + 64136, v); }
  uint32_t count_address() const { return address + 64136; }
  // a vector
  uint32_t last_position_address() const { return address + 64144; }
};

// embedded; measure: -
struct TrailPoint : View {
  using View::View;
  static constexpr uint32_t kSize = 128;
  // a vector
  uint32_t position_address() const { return address + 0; }
  // a vector: the trail's last position when added
  uint32_t last_position_address() const { return address + 16; }
  uint32_t red() const { return guest::LoadU32(address + 32); }
  void set_red(uint32_t v) const { guest::StoreU32(address + 32, v); }
  uint32_t red_address() const { return address + 32; }
  uint32_t green() const { return guest::LoadU32(address + 36); }
  void set_green(uint32_t v) const { guest::StoreU32(address + 36, v); }
  uint32_t green_address() const { return address + 36; }
  uint32_t blue() const { return guest::LoadU32(address + 40); }
  void set_blue(uint32_t v) const { guest::StoreU32(address + 40, v); }
  uint32_t blue_address() const { return address + 40; }
  // the width (+56) as an integer
  uint32_t width_int() const { return guest::LoadU32(address + 44); }
  void set_width_int(uint32_t v) const { guest::StoreU32(address + 44, v); }
  uint32_t width_int_address() const { return address + 44; }
  // the value AddPoint is given; 1 once more than a tick old
  uint32_t shown() const { return guest::LoadU32(address + 48); }
  void set_shown(uint32_t v) const { guest::StoreU32(address + 48, v); }
  uint32_t shown_address() const { return address + 48; }
  // the width AddPoint is given (the edges' distance)
  float side_width() const { return guest::LoadFloat(address + 52); }
  void set_side_width(float v) const { guest::StoreFloat(address + 52, v); }
  uint32_t side_width_address() const { return address + 52; }
  // fades from +124
  float width() const { return guest::LoadFloat(address + 56); }
  void set_width(float v) const { guest::StoreFloat(address + 56, v); }
  uint32_t width_address() const { return address + 56; }
  // ticks left
  uint32_t age() const { return guest::LoadU32(address + 60); }
  void set_age(uint32_t v) const { guest::StoreU32(address + 60, v); }
  uint32_t age_address() const { return address + 60; }
  // a vector: position less last position
  uint32_t difference_address() const { return address + 64; }
  // a vector: the ribbon's edge (position less the side)
  uint32_t edge_minus_address() const { return address + 80; }
  // a vector: the ribbon's other edge
  uint32_t edge_plus_address() const { return address + 96; }
  // 1 or 2 (2: joined to the one before)
  uint32_t state() const { return guest::LoadU32(address + 112); }
  void set_state(uint32_t v) const { guest::StoreU32(address + 112, v); }
  uint32_t state_address() const { return address + 112; }
  // set to 1 where the trail breaks
  uint32_t broken() const { return guest::LoadU32(address + 116); }
  void set_broken(uint32_t v) const { guest::StoreU32(address + 116, v); }
  uint32_t broken_address() const { return address + 116; }
  uint32_t texture_coordinate() const { return guest::LoadU32(address + 120); }
  void set_texture_coordinate(uint32_t v) const { guest::StoreU32(address + 120, v); }
  uint32_t texture_coordinate_address() const { return address + 120; }
  float full_width() const { return guest::LoadFloat(address + 124); }
  void set_full_width(float v) const { guest::StoreFloat(address + 124, v); }
  uint32_t full_width_address() const { return address + 124; }
};

// allocated; measure: -
struct Smoke : View {
  using View::View;
  static constexpr uint32_t kSize = 32640;
  static constexpr uint32_t kVtable = 0x820086F4;
  uint32_t vtable() const { return guest::LoadU32(address + 0); }
  void set_vtable(uint32_t v) const { guest::StoreU32(address + 0, v); }
  uint32_t vtable_address() const { return address + 0; }
  // the entries' capacity
  uint32_t capacity() const { return guest::LoadU32(address + 104); }
  void set_capacity(uint32_t v) const { guest::StoreU32(address + 104, v); }
  uint32_t capacity_address() const { return address + 104; }
  // SetTextures108
  uint32_t texture_holder() const { return guest::LoadU32(address + 108); }
  void set_texture_holder(uint32_t v) const { guest::StoreU32(address + 108, v); }
  uint32_t texture_holder_address() const { return address + 108; }
  template <typename T = OverlayParams>
  T params() const { return T(guest::LoadU32(address + 112)); }
  void set_params(const View& v) const { guest::StoreU32(address + 112, v.address); }
  void set_params(uint32_t v) const { guest::StoreU32(address + 112, v); }
  uint32_t params_address() const { return address + 112; }
  // 0 at construction; the set-up's +0 at Init
  uint32_t unknown_116() const { return guest::LoadU32(address + 116); }
  void set_unknown_116(uint32_t v) const { guest::StoreU32(address + 116, v); }
  uint32_t unknown_116_address() const { return address + 116; }
  // 45 SmokePuff
  uint32_t puffs_address() const { return address + 128; }
  uint32_t oldest() const { return guest::LoadU32(address + 32528); }
  void set_oldest(uint32_t v) const { guest::StoreU32(address + 32528, v); }
  uint32_t oldest_address() const { return address + 32528; }
  // where the next puff goes
  uint32_t head() const { return guest::LoadU32(address + 32532); }
  void set_head(uint32_t v) const { guest::StoreU32(address + 32532, v); }
  uint32_t head_address() const { return address + 32532; }
  uint32_t count() const { return guest::LoadU32(address + 32536); }
  void set_count(uint32_t v) const { guest::StoreU32(address + 32536, v); }
  uint32_t count_address() const { return address + 32536; }
  // a vector (Smoke::SetVelocity)
  uint32_t velocity_address() const { return address + 32544; }
  // a vector: with +32,576, the span puffs drift along when the region is on
  uint32_t region_start_address() const { return address + 32560; }
  // a vector
  uint32_t region_end_address() const { return address + 32576; }
  // a vector: SetRegion's second point (the rear axle's), InRegion's a
  uint32_t region_rear_address() const { return address + 32592; }
  // a vector: SetRegion's first point (the front axle's), InRegion's b
  uint32_t region_front_address() const { return address + 32608; }
  // the view mode SetRegion is given; 1 turns the region on
  uint32_t region_on() const { return guest::LoadU32(address + 32624); }
  void set_region_on(uint32_t v) const { guest::StoreU32(address + 32624, v); }
  uint32_t region_on_address() const { return address + 32624; }
};

// embedded; measure: -
struct SmokePuff : View {
  using View::View;
  static constexpr uint32_t kSize = 720;
  // a vector, (0, 0, 0, 1) at a reset
  uint32_t unknown_0_address() const { return address + 0; }
  // a vector, (0, 0, 0, 1) at a reset
  uint32_t unknown_16_address() const { return address + 16; }
  // a vector
  uint32_t unknown_32_address() const { return address + 32; }
  // a vector
  uint32_t position_address() const { return address + 48; }
  // a vector: the smoke's velocity (+32,544) at the emit
  uint32_t velocity_address() const { return address + 64; }
  uint32_t red() const { return guest::LoadU32(address + 80); }
  void set_red(uint32_t v) const { guest::StoreU32(address + 80, v); }
  uint32_t red_address() const { return address + 80; }
  uint32_t green() const { return guest::LoadU32(address + 84); }
  void set_green(uint32_t v) const { guest::StoreU32(address + 84, v); }
  uint32_t green_address() const { return address + 84; }
  uint32_t blue() const { return guest::LoadU32(address + 88); }
  void set_blue(uint32_t v) const { guest::StoreU32(address + 88, v); }
  uint32_t blue_address() const { return address + 88; }
  // the alpha (+104) as an integer (fctiwz)
  uint32_t alpha_int() const { return guest::LoadU32(address + 92); }
  void set_alpha_int(uint32_t v) const { guest::StoreU32(address + 92, v); }
  uint32_t alpha_int_address() const { return address + 92; }
  uint32_t shown() const { return guest::LoadU32(address + 96); }
  void set_shown(uint32_t v) const { guest::StoreU32(address + 96, v); }
  uint32_t shown_address() const { return address + 96; }
  float size() const { return guest::LoadFloat(address + 100); }
  void set_size(float v) const { guest::StoreFloat(address + 100, v); }
  uint32_t size_address() const { return address + 100; }
  float alpha() const { return guest::LoadFloat(address + 104); }
  void set_alpha(float v) const { guest::StoreFloat(address + 104, v); }
  uint32_t alpha_address() const { return address + 104; }
  // ticks left (an age counting up for the marker)
  uint32_t life() const { return guest::LoadU32(address + 108); }
  void set_life(uint32_t v) const { guest::StoreU32(address + 108, v); }
  uint32_t life_address() const { return address + 108; }
  // the size Smoke::Emit is given
  float emit_size() const { return guest::LoadFloat(address + 112); }
  void set_emit_size(float v) const { guest::StoreFloat(address + 112, v); }
  uint32_t emit_size_address() const { return address + 112; }
  float growth() const { return guest::LoadFloat(address + 116); }
  void set_growth(float v) const { guest::StoreFloat(address + 116, v); }
  uint32_t growth_address() const { return address + 116; }
  float most_alpha() const { return guest::LoadFloat(address + 120); }
  void set_most_alpha(float v) const { guest::StoreFloat(address + 120, v); }
  uint32_t most_alpha_address() const { return address + 120; }
  float start_size() const { return guest::LoadFloat(address + 124); }
  void set_start_size(float v) const { guest::StoreFloat(address + 124, v); }
  uint32_t start_size_address() const { return address + 124; }
  // 2 to 10
  uint32_t particle_count() const { return guest::LoadU32(address + 128); }
  void set_particle_count(uint32_t v) const { guest::StoreU32(address + 128, v); }
  uint32_t particle_count_address() const { return address + 128; }
  // a 4x4 matrix (Smoke::SetFrame)
  uint32_t frame_address() const { return address + 144; }
  // a vector: the frame's +64
  uint32_t frame_position_address() const { return address + 208; }
  // the frame's +80 (a float's bits)
  uint32_t frame_value() const { return guest::LoadU32(address + 224); }
  void set_frame_value(uint32_t v) const { guest::StoreU32(address + 224, v); }
  uint32_t frame_value_address() const { return address + 224; }
  float unknown_228() const { return guest::LoadFloat(address + 228); }
  void set_unknown_228(float v) const { guest::StoreFloat(address + 228, v); }
  uint32_t unknown_228_address() const { return address + 228; }
  // 10 OverlayParticle
  uint32_t particles_address() const { return address + 240; }
};

// embedded; measure: Particle
struct OverlayParticle : View {
  using View::View;
  static constexpr uint32_t kSize = 48;
  // a vector (1.0 in its w at construction)
  uint32_t position_address() const { return address + 0; }
  // a vector (1.0 in its w at construction)
  uint32_t velocity_address() const { return address + 16; }
  // rand() % 3 (probably a texture coordinate choice)
  uint32_t pick_a() const { return guest::LoadU32(address + 32); }
  void set_pick_a(uint32_t v) const { guest::StoreU32(address + 32, v); }
  uint32_t pick_a_address() const { return address + 32; }
  // rand() % 4 (probably a texture coordinate choice)
  uint32_t pick_b() const { return guest::LoadU32(address + 36); }
  void set_pick_b(uint32_t v) const { guest::StoreU32(address + 36, v); }
  uint32_t pick_b_address() const { return address + 36; }
  uint32_t shown() const { return guest::LoadU32(address + 40); }
  void set_shown(uint32_t v) const { guest::StoreU32(address + 40, v); }
  uint32_t shown_address() const { return address + 40; }
};

// allocated; measure: -
struct Sparks : View {
  using View::View;
  static constexpr uint32_t kSize = 29824;
  static constexpr uint32_t kVtable = 0x820087BC;
  uint32_t vtable() const { return guest::LoadU32(address + 0); }
  void set_vtable(uint32_t v) const { guest::StoreU32(address + 0, v); }
  uint32_t vtable_address() const { return address + 0; }
  // the entries' capacity
  uint32_t capacity() const { return guest::LoadU32(address + 104); }
  void set_capacity(uint32_t v) const { guest::StoreU32(address + 104, v); }
  uint32_t capacity_address() const { return address + 104; }
  // SetTextures108
  uint32_t texture_holder() const { return guest::LoadU32(address + 108); }
  void set_texture_holder(uint32_t v) const { guest::StoreU32(address + 108, v); }
  uint32_t texture_holder_address() const { return address + 108; }
  template <typename T = OverlayParams>
  T params() const { return T(guest::LoadU32(address + 112)); }
  void set_params(const View& v) const { guest::StoreU32(address + 112, v.address); }
  void set_params(uint32_t v) const { guest::StoreU32(address + 112, v); }
  uint32_t params_address() const { return address + 112; }
  // 200 Spark
  uint32_t sparks_address() const { return address + 128; }
  uint32_t streak_counter() const { return guest::LoadU32(address + 28928); }
  void set_streak_counter(uint32_t v) const { guest::StoreU32(address + 28928, v); }
  uint32_t streak_counter_address() const { return address + 28928; }
  uint32_t oldest() const { return guest::LoadU32(address + 28932); }
  void set_oldest(uint32_t v) const { guest::StoreU32(address + 28932, v); }
  uint32_t oldest_address() const { return address + 28932; }
  // where the next spark goes
  uint32_t head() const { return guest::LoadU32(address + 28936); }
  void set_head(uint32_t v) const { guest::StoreU32(address + 28936, v); }
  uint32_t head_address() const { return address + 28936; }
  uint32_t count() const { return guest::LoadU32(address + 28940); }
  void set_count(uint32_t v) const { guest::StoreU32(address + 28940, v); }
  uint32_t count_address() const { return address + 28940; }
  float spread() const { return guest::LoadFloat(address + 28944); }
  void set_spread(float v) const { guest::StoreFloat(address + 28944, v); }
  uint32_t spread_address() const { return address + 28944; }
  // a vector
  uint32_t position_address() const { return address + 28960; }
  uint32_t streaking() const { return guest::LoadU32(address + 28976); }
  void set_streaking(uint32_t v) const { guest::StoreU32(address + 28976, v); }
  uint32_t streaking_address() const { return address + 28976; }
  // a vector
  uint32_t previous_position_address() const { return address + 28992; }
  // a vector
  uint32_t latest_position_address() const { return address + 29008; }
  // 50 vectors
  uint32_t random_vectors_address() const { return address + 29024; }
};

// embedded; measure: -
struct Spark : View {
  using View::View;
  static constexpr uint32_t kSize = 144;
  // a vector, (0, 0, 0, 1) at a reset
  uint32_t unknown_0_address() const { return address + 0; }
  // a vector, (0, 0, 0, 1) at a reset
  uint32_t unknown_16_address() const { return address + 16; }
  // a vector
  uint32_t velocity_address() const { return address + 32; }
  // a vector
  uint32_t position_address() const { return address + 48; }
  // a vector: where it started (the emitter's position at the emit)
  uint32_t origin_address() const { return address + 64; }
  uint32_t red() const { return guest::LoadU32(address + 80); }
  void set_red(uint32_t v) const { guest::StoreU32(address + 80, v); }
  uint32_t red_address() const { return address + 80; }
  uint32_t green() const { return guest::LoadU32(address + 84); }
  void set_green(uint32_t v) const { guest::StoreU32(address + 84, v); }
  uint32_t green_address() const { return address + 84; }
  uint32_t blue() const { return guest::LoadU32(address + 88); }
  void set_blue(uint32_t v) const { guest::StoreU32(address + 88, v); }
  uint32_t blue_address() const { return address + 88; }
  // the alpha (+104) as an integer (fctiwz)
  uint32_t alpha_int() const { return guest::LoadU32(address + 92); }
  void set_alpha_int(uint32_t v) const { guest::StoreU32(address + 92, v); }
  uint32_t alpha_int_address() const { return address + 92; }
  uint32_t shown() const { return guest::LoadU32(address + 96); }
  void set_shown(uint32_t v) const { guest::StoreU32(address + 96, v); }
  uint32_t shown_address() const { return address + 96; }
  float size() const { return guest::LoadFloat(address + 100); }
  void set_size(float v) const { guest::StoreFloat(address + 100, v); }
  uint32_t size_address() const { return address + 100; }
  float alpha() const { return guest::LoadFloat(address + 104); }
  void set_alpha(float v) const { guest::StoreFloat(address + 104, v); }
  uint32_t alpha_address() const { return address + 104; }
  // ticks left (an age counting up for the marker)
  uint32_t life() const { return guest::LoadU32(address + 108); }
  void set_life(uint32_t v) const { guest::StoreU32(address + 108, v); }
  uint32_t life_address() const { return address + 108; }
  // a vector: position less origin
  uint32_t offset_address() const { return address + 112; }
  // 0 to 2
  uint32_t state() const { return guest::LoadU32(address + 128); }
  void set_state(uint32_t v) const { guest::StoreU32(address + 128, v); }
  uint32_t state_address() const { return address + 128; }
  uint32_t unknown_132() const { return guest::LoadU32(address + 132); }
  void set_unknown_132(uint32_t v) const { guest::StoreU32(address + 132, v); }
  uint32_t unknown_132_address() const { return address + 132; }
  // a streak's length limit
  float limit() const { return guest::LoadFloat(address + 136); }
  void set_limit(float v) const { guest::StoreFloat(address + 136, v); }
  uint32_t limit_address() const { return address + 136; }
};

// allocated; measure: -
struct ParticlesB : View {
  using View::View;
  static constexpr uint32_t kSize = 2816;
  static constexpr uint32_t kVtable = 0x82008720;
  uint32_t vtable() const { return guest::LoadU32(address + 0); }
  void set_vtable(uint32_t v) const { guest::StoreU32(address + 0, v); }
  uint32_t vtable_address() const { return address + 0; }
  // the entries' capacity
  uint32_t capacity() const { return guest::LoadU32(address + 104); }
  void set_capacity(uint32_t v) const { guest::StoreU32(address + 104, v); }
  uint32_t capacity_address() const { return address + 104; }
  // SetTextures108
  uint32_t texture_holder() const { return guest::LoadU32(address + 108); }
  void set_texture_holder(uint32_t v) const { guest::StoreU32(address + 108, v); }
  uint32_t texture_holder_address() const { return address + 108; }
  template <typename T = OverlayParams>
  T params() const { return T(guest::LoadU32(address + 112)); }
  void set_params(const View& v) const { guest::StoreU32(address + 112, v.address); }
  void set_params(uint32_t v) const { guest::StoreU32(address + 112, v); }
  uint32_t params_address() const { return address + 112; }
  // the set-up's +0 at Init
  uint32_t unknown_116() const { return guest::LoadU32(address + 116); }
  void set_unknown_116(uint32_t v) const { guest::StoreU32(address + 116, v); }
  uint32_t unknown_116_address() const { return address + 116; }
  // 15 ParticlesBEntry
  uint32_t entries_address() const { return address + 128; }
  uint32_t oldest() const { return guest::LoadU32(address + 2768); }
  void set_oldest(uint32_t v) const { guest::StoreU32(address + 2768, v); }
  uint32_t oldest_address() const { return address + 2768; }
  // where the next entry goes
  uint32_t head() const { return guest::LoadU32(address + 2772); }
  void set_head(uint32_t v) const { guest::StoreU32(address + 2772, v); }
  uint32_t head_address() const { return address + 2772; }
  uint32_t count() const { return guest::LoadU32(address + 2776); }
  void set_count(uint32_t v) const { guest::StoreU32(address + 2776, v); }
  uint32_t count_address() const { return address + 2776; }
  // a vector
  uint32_t position_address() const { return address + 2784; }
  // a vector: the last emit's position less the position before
  uint32_t moved_address() const { return address + 2800; }
};

// embedded; measure: -
struct ParticlesBEntry : View {
  using View::View;
  static constexpr uint32_t kSize = 176;
  // a vector, (0, 0, 0, 1) at a reset
  uint32_t unknown_0_address() const { return address + 0; }
  // a vector, (0, 0, 0, 1) at a reset
  uint32_t unknown_16_address() const { return address + 16; }
  // a vector
  uint32_t velocity_address() const { return address + 32; }
  // a vector
  uint32_t position_address() const { return address + 48; }
  // a vector: where it started (the emitter's position at the emit)
  uint32_t origin_address() const { return address + 64; }
  uint32_t red() const { return guest::LoadU32(address + 80); }
  void set_red(uint32_t v) const { guest::StoreU32(address + 80, v); }
  uint32_t red_address() const { return address + 80; }
  uint32_t green() const { return guest::LoadU32(address + 84); }
  void set_green(uint32_t v) const { guest::StoreU32(address + 84, v); }
  uint32_t green_address() const { return address + 84; }
  uint32_t blue() const { return guest::LoadU32(address + 88); }
  void set_blue(uint32_t v) const { guest::StoreU32(address + 88, v); }
  uint32_t blue_address() const { return address + 88; }
  // the alpha (+104) as an integer (fctiwz)
  uint32_t alpha_int() const { return guest::LoadU32(address + 92); }
  void set_alpha_int(uint32_t v) const { guest::StoreU32(address + 92, v); }
  uint32_t alpha_int_address() const { return address + 92; }
  uint32_t shown() const { return guest::LoadU32(address + 96); }
  void set_shown(uint32_t v) const { guest::StoreU32(address + 96, v); }
  uint32_t shown_address() const { return address + 96; }
  float size() const { return guest::LoadFloat(address + 100); }
  void set_size(float v) const { guest::StoreFloat(address + 100, v); }
  uint32_t size_address() const { return address + 100; }
  float alpha() const { return guest::LoadFloat(address + 104); }
  void set_alpha(float v) const { guest::StoreFloat(address + 104, v); }
  uint32_t alpha_address() const { return address + 104; }
  // ticks left (an age counting up for the marker)
  uint32_t life() const { return guest::LoadU32(address + 108); }
  void set_life(uint32_t v) const { guest::StoreU32(address + 108, v); }
  uint32_t life_address() const { return address + 108; }
  float most_alpha() const { return guest::LoadFloat(address + 112); }
  void set_most_alpha(float v) const { guest::StoreFloat(address + 112, v); }
  uint32_t most_alpha_address() const { return address + 112; }
  uint32_t particle_count() const { return guest::LoadU32(address + 116); }
  void set_particle_count(uint32_t v) const { guest::StoreU32(address + 116, v); }
  uint32_t particle_count_address() const { return address + 116; }
  // an OverlayParticle
  uint32_t particle_address() const { return address + 128; }
};

// allocated; measure: -
#pragma pack(push, 1)
struct ParticlesCData {
  uint32_t vtable = 0;  // +0
  uint8_t pad_4[100] = {};
  uint32_t texture = 0;  // +104
  uint32_t params = 0;  // +108
  uint8_t entries[38400] = {};  // +112, 300 x ParticlesCEntry
  float position_x = 0;  // +38512
  float position_y = 0;  // +38516
  float position_z = 0;  // +38520
  float position_w = 0;  // +38524
  uint32_t oldest = 0;  // +38528
  uint32_t newest = 0;  // +38532
  uint32_t count = 0;  // +38536
  uint32_t capacity = 0;  // +38540
  float speed = 0;  // +38544
  uint32_t tick_capacity = 0;  // +38548
  uint32_t tick_serial = 0;  // +38552
  uint32_t reset_epoch = 0;  // +38556
  uint64_t tick_emits = 0;  // +38560
  uint8_t tick_jitter[64] = {};  // +38568, guest order
  uint8_t pad_38632[8] = {};
};
#pragma pack(pop)
static_assert(sizeof(ParticlesCData) == 38640);
inline constexpr memory::LayoutField kParticlesCFields[] = {{0, 4}, {104, 4}, {108, 4}, {112, 4}, {116, 4}, {120, 4}, {124, 4}, {128, 4}, {132, 4}, {136, 4}, {140, 4}, {144, 4}, {148, 4}, {152, 4}, {156, 4}, {160, 4}, {164, 4}, {168, 4}, {172, 4}, {176, 4}, {180, 4}, {184, 4}, {188, 4}, {192, 4}, {196, 4}, {200, 4}, {204, 4}, {208, 4}, {212, 4}, {216, 4}, {220, 4}, {224, 4}, {228, 4}, {232, 4}, {236, 4}, {240, 4}, {244, 4}, {248, 4}, {252, 4}, {256, 4}, {260, 4}, {264, 4}, {268, 4}, {272, 4}, {276, 4}, {280, 4}, {284, 4}, {288, 4}, {292, 4}, {296, 4}, {300, 4}, {304, 4}, {308, 4}, {312, 4}, {316, 4}, {320, 4}, {324, 4}, {328, 4}, {332, 4}, {336, 4}, {340, 4}, {344, 4}, {348, 4}, {352, 4}, {356, 4}, {360, 4}, {364, 4}, {368, 4}, {372, 4}, {376, 4}, {380, 4}, {384, 4}, {388, 4}, {392, 4}, {396, 4}, {400, 4}, {404, 4}, {408, 4}, {412, 4}, {416, 4}, {420, 4}, {424, 4}, {428, 4}, {432, 4}, {436, 4}, {440, 4}, {444, 4}, {448, 4}, {452, 4}, {456, 4}, {460, 4}, {464, 4}, {468, 4}, {472, 4}, {476, 4}, {480, 4}, {484, 4}, {488, 4}, {492, 4}, {496, 4}, {500, 4}, {504, 4}, {508, 4}, {512, 4}, {516, 4}, {520, 4}, {524, 4}, {528, 4}, {532, 4}, {536, 4}, {540, 4}, {544, 4}, {548, 4}, {552, 4}, {556, 4}, {560, 4}, {564, 4}, {568, 4}, {572, 4}, {576, 4}, {580, 4}, {584, 4}, {588, 4}, {592, 4}, {596, 4}, {600, 4}, {604, 4}, {608, 4}, {612, 4}, {616, 4}, {620, 4}, {624, 4}, {628, 4}, {632, 4}, {636, 4}, {640, 4}, {644, 4}, {648, 4}, {652, 4}, {656, 4}, {660, 4}, {664, 4}, {668, 4}, {672, 4}, {676, 4}, {680, 4}, {684, 4}, {688, 4}, {692, 4}, {696, 4}, {700, 4}, {704, 4}, {708, 4}, {712, 4}, {716, 4}, {720, 4}, {724, 4}, {728, 4}, {732, 4}, {736, 4}, {740, 4}, {744, 4}, {748, 4}, {752, 4}, {756, 4}, {760, 4}, {764, 4}, {768, 4}, {772, 4}, {776, 4}, {780, 4}, {784, 4}, {788, 4}, {792, 4}, {796, 4}, {800, 4}, {804, 4}, {808, 4}, {812, 4}, {816, 4}, {820, 4}, {824, 4}, {828, 4}, {832, 4}, {836, 4}, {840, 4}, {844, 4}, {848, 4}, {852, 4}, {856, 4}, {860, 4}, {864, 4}, {868, 4}, {872, 4}, {876, 4}, {880, 4}, {884, 4}, {888, 4}, {892, 4}, {896, 4}, {900, 4}, {904, 4}, {908, 4}, {912, 4}, {916, 4}, {920, 4}, {924, 4}, {928, 4}, {932, 4}, {936, 4}, {940, 4}, {944, 4}, {948, 4}, {952, 4}, {956, 4}, {960, 4}, {964, 4}, {968, 4}, {972, 4}, {976, 4}, {980, 4}, {984, 4}, {988, 4}, {992, 4}, {996, 4}, {1000, 4}, {1004, 4}, {1008, 4}, {1012, 4}, {1016, 4}, {1020, 4}, {1024, 4}, {1028, 4}, {1032, 4}, {1036, 4}, {1040, 4}, {1044, 4}, {1048, 4}, {1052, 4}, {1056, 4}, {1060, 4}, {1064, 4}, {1068, 4}, {1072, 4}, {1076, 4}, {1080, 4}, {1084, 4}, {1088, 4}, {1092, 4}, {1096, 4}, {1100, 4}, {1104, 4}, {1108, 4}, {1112, 4}, {1116, 4}, {1120, 4}, {1124, 4}, {1128, 4}, {1132, 4}, {1136, 4}, {1140, 4}, {1144, 4}, {1148, 4}, {1152, 4}, {1156, 4}, {1160, 4}, {1164, 4}, {1168, 4}, {1172, 4}, {1176, 4}, {1180, 4}, {1184, 4}, {1188, 4}, {1192, 4}, {1196, 4}, {1200, 4}, {1204, 4}, {1208, 4}, {1212, 4}, {1216, 4}, {1220, 4}, {1224, 4}, {1228, 4}, {1232, 4}, {1236, 4}, {1240, 4}, {1244, 4}, {1248, 4}, {1252, 4}, {1256, 4}, {1260, 4}, {1264, 4}, {1268, 4}, {1272, 4}, {1276, 4}, {1280, 4}, {1284, 4}, {1288, 4}, {1292, 4}, {1296, 4}, {1300, 4}, {1304, 4}, {1308, 4}, {1312, 4}, {1316, 4}, {1320, 4}, {1324, 4}, {1328, 4}, {1332, 4}, {1336, 4}, {1340, 4}, {1344, 4}, {1348, 4}, {1352, 4}, {1356, 4}, {1360, 4}, {1364, 4}, {1368, 4}, {1372, 4}, {1376, 4}, {1380, 4}, {1384, 4}, {1388, 4}, {1392, 4}, {1396, 4}, {1400, 4}, {1404, 4}, {1408, 4}, {1412, 4}, {1416, 4}, {1420, 4}, {1424, 4}, {1428, 4}, {1432, 4}, {1436, 4}, {1440, 4}, {1444, 4}, {1448, 4}, {1452, 4}, {1456, 4}, {1460, 4}, {1464, 4}, {1468, 4}, {1472, 4}, {1476, 4}, {1480, 4}, {1484, 4}, {1488, 4}, {1492, 4}, {1496, 4}, {1500, 4}, {1504, 4}, {1508, 4}, {1512, 4}, {1516, 4}, {1520, 4}, {1524, 4}, {1528, 4}, {1532, 4}, {1536, 4}, {1540, 4}, {1544, 4}, {1548, 4}, {1552, 4}, {1556, 4}, {1560, 4}, {1564, 4}, {1568, 4}, {1572, 4}, {1576, 4}, {1580, 4}, {1584, 4}, {1588, 4}, {1592, 4}, {1596, 4}, {1600, 4}, {1604, 4}, {1608, 4}, {1612, 4}, {1616, 4}, {1620, 4}, {1624, 4}, {1628, 4}, {1632, 4}, {1636, 4}, {1640, 4}, {1644, 4}, {1648, 4}, {1652, 4}, {1656, 4}, {1660, 4}, {1664, 4}, {1668, 4}, {1672, 4}, {1676, 4}, {1680, 4}, {1684, 4}, {1688, 4}, {1692, 4}, {1696, 4}, {1700, 4}, {1704, 4}, {1708, 4}, {1712, 4}, {1716, 4}, {1720, 4}, {1724, 4}, {1728, 4}, {1732, 4}, {1736, 4}, {1740, 4}, {1744, 4}, {1748, 4}, {1752, 4}, {1756, 4}, {1760, 4}, {1764, 4}, {1768, 4}, {1772, 4}, {1776, 4}, {1780, 4}, {1784, 4}, {1788, 4}, {1792, 4}, {1796, 4}, {1800, 4}, {1804, 4}, {1808, 4}, {1812, 4}, {1816, 4}, {1820, 4}, {1824, 4}, {1828, 4}, {1832, 4}, {1836, 4}, {1840, 4}, {1844, 4}, {1848, 4}, {1852, 4}, {1856, 4}, {1860, 4}, {1864, 4}, {1868, 4}, {1872, 4}, {1876, 4}, {1880, 4}, {1884, 4}, {1888, 4}, {1892, 4}, {1896, 4}, {1900, 4}, {1904, 4}, {1908, 4}, {1912, 4}, {1916, 4}, {1920, 4}, {1924, 4}, {1928, 4}, {1932, 4}, {1936, 4}, {1940, 4}, {1944, 4}, {1948, 4}, {1952, 4}, {1956, 4}, {1960, 4}, {1964, 4}, {1968, 4}, {1972, 4}, {1976, 4}, {1980, 4}, {1984, 4}, {1988, 4}, {1992, 4}, {1996, 4}, {2000, 4}, {2004, 4}, {2008, 4}, {2012, 4}, {2016, 4}, {2020, 4}, {2024, 4}, {2028, 4}, {2032, 4}, {2036, 4}, {2040, 4}, {2044, 4}, {2048, 4}, {2052, 4}, {2056, 4}, {2060, 4}, {2064, 4}, {2068, 4}, {2072, 4}, {2076, 4}, {2080, 4}, {2084, 4}, {2088, 4}, {2092, 4}, {2096, 4}, {2100, 4}, {2104, 4}, {2108, 4}, {2112, 4}, {2116, 4}, {2120, 4}, {2124, 4}, {2128, 4}, {2132, 4}, {2136, 4}, {2140, 4}, {2144, 4}, {2148, 4}, {2152, 4}, {2156, 4}, {2160, 4}, {2164, 4}, {2168, 4}, {2172, 4}, {2176, 4}, {2180, 4}, {2184, 4}, {2188, 4}, {2192, 4}, {2196, 4}, {2200, 4}, {2204, 4}, {2208, 4}, {2212, 4}, {2216, 4}, {2220, 4}, {2224, 4}, {2228, 4}, {2232, 4}, {2236, 4}, {2240, 4}, {2244, 4}, {2248, 4}, {2252, 4}, {2256, 4}, {2260, 4}, {2264, 4}, {2268, 4}, {2272, 4}, {2276, 4}, {2280, 4}, {2284, 4}, {2288, 4}, {2292, 4}, {2296, 4}, {2300, 4}, {2304, 4}, {2308, 4}, {2312, 4}, {2316, 4}, {2320, 4}, {2324, 4}, {2328, 4}, {2332, 4}, {2336, 4}, {2340, 4}, {2344, 4}, {2348, 4}, {2352, 4}, {2356, 4}, {2360, 4}, {2364, 4}, {2368, 4}, {2372, 4}, {2376, 4}, {2380, 4}, {2384, 4}, {2388, 4}, {2392, 4}, {2396, 4}, {2400, 4}, {2404, 4}, {2408, 4}, {2412, 4}, {2416, 4}, {2420, 4}, {2424, 4}, {2428, 4}, {2432, 4}, {2436, 4}, {2440, 4}, {2444, 4}, {2448, 4}, {2452, 4}, {2456, 4}, {2460, 4}, {2464, 4}, {2468, 4}, {2472, 4}, {2476, 4}, {2480, 4}, {2484, 4}, {2488, 4}, {2492, 4}, {2496, 4}, {2500, 4}, {2504, 4}, {2508, 4}, {2512, 4}, {2516, 4}, {2520, 4}, {2524, 4}, {2528, 4}, {2532, 4}, {2536, 4}, {2540, 4}, {2544, 4}, {2548, 4}, {2552, 4}, {2556, 4}, {2560, 4}, {2564, 4}, {2568, 4}, {2572, 4}, {2576, 4}, {2580, 4}, {2584, 4}, {2588, 4}, {2592, 4}, {2596, 4}, {2600, 4}, {2604, 4}, {2608, 4}, {2612, 4}, {2616, 4}, {2620, 4}, {2624, 4}, {2628, 4}, {2632, 4}, {2636, 4}, {2640, 4}, {2644, 4}, {2648, 4}, {2652, 4}, {2656, 4}, {2660, 4}, {2664, 4}, {2668, 4}, {2672, 4}, {2676, 4}, {2680, 4}, {2684, 4}, {2688, 4}, {2692, 4}, {2696, 4}, {2700, 4}, {2704, 4}, {2708, 4}, {2712, 4}, {2716, 4}, {2720, 4}, {2724, 4}, {2728, 4}, {2732, 4}, {2736, 4}, {2740, 4}, {2744, 4}, {2748, 4}, {2752, 4}, {2756, 4}, {2760, 4}, {2764, 4}, {2768, 4}, {2772, 4}, {2776, 4}, {2780, 4}, {2784, 4}, {2788, 4}, {2792, 4}, {2796, 4}, {2800, 4}, {2804, 4}, {2808, 4}, {2812, 4}, {2816, 4}, {2820, 4}, {2824, 4}, {2828, 4}, {2832, 4}, {2836, 4}, {2840, 4}, {2844, 4}, {2848, 4}, {2852, 4}, {2856, 4}, {2860, 4}, {2864, 4}, {2868, 4}, {2872, 4}, {2876, 4}, {2880, 4}, {2884, 4}, {2888, 4}, {2892, 4}, {2896, 4}, {2900, 4}, {2904, 4}, {2908, 4}, {2912, 4}, {2916, 4}, {2920, 4}, {2924, 4}, {2928, 4}, {2932, 4}, {2936, 4}, {2940, 4}, {2944, 4}, {2948, 4}, {2952, 4}, {2956, 4}, {2960, 4}, {2964, 4}, {2968, 4}, {2972, 4}, {2976, 4}, {2980, 4}, {2984, 4}, {2988, 4}, {2992, 4}, {2996, 4}, {3000, 4}, {3004, 4}, {3008, 4}, {3012, 4}, {3016, 4}, {3020, 4}, {3024, 4}, {3028, 4}, {3032, 4}, {3036, 4}, {3040, 4}, {3044, 4}, {3048, 4}, {3052, 4}, {3056, 4}, {3060, 4}, {3064, 4}, {3068, 4}, {3072, 4}, {3076, 4}, {3080, 4}, {3084, 4}, {3088, 4}, {3092, 4}, {3096, 4}, {3100, 4}, {3104, 4}, {3108, 4}, {3112, 4}, {3116, 4}, {3120, 4}, {3124, 4}, {3128, 4}, {3132, 4}, {3136, 4}, {3140, 4}, {3144, 4}, {3148, 4}, {3152, 4}, {3156, 4}, {3160, 4}, {3164, 4}, {3168, 4}, {3172, 4}, {3176, 4}, {3180, 4}, {3184, 4}, {3188, 4}, {3192, 4}, {3196, 4}, {3200, 4}, {3204, 4}, {3208, 4}, {3212, 4}, {3216, 4}, {3220, 4}, {3224, 4}, {3228, 4}, {3232, 4}, {3236, 4}, {3240, 4}, {3244, 4}, {3248, 4}, {3252, 4}, {3256, 4}, {3260, 4}, {3264, 4}, {3268, 4}, {3272, 4}, {3276, 4}, {3280, 4}, {3284, 4}, {3288, 4}, {3292, 4}, {3296, 4}, {3300, 4}, {3304, 4}, {3308, 4}, {3312, 4}, {3316, 4}, {3320, 4}, {3324, 4}, {3328, 4}, {3332, 4}, {3336, 4}, {3340, 4}, {3344, 4}, {3348, 4}, {3352, 4}, {3356, 4}, {3360, 4}, {3364, 4}, {3368, 4}, {3372, 4}, {3376, 4}, {3380, 4}, {3384, 4}, {3388, 4}, {3392, 4}, {3396, 4}, {3400, 4}, {3404, 4}, {3408, 4}, {3412, 4}, {3416, 4}, {3420, 4}, {3424, 4}, {3428, 4}, {3432, 4}, {3436, 4}, {3440, 4}, {3444, 4}, {3448, 4}, {3452, 4}, {3456, 4}, {3460, 4}, {3464, 4}, {3468, 4}, {3472, 4}, {3476, 4}, {3480, 4}, {3484, 4}, {3488, 4}, {3492, 4}, {3496, 4}, {3500, 4}, {3504, 4}, {3508, 4}, {3512, 4}, {3516, 4}, {3520, 4}, {3524, 4}, {3528, 4}, {3532, 4}, {3536, 4}, {3540, 4}, {3544, 4}, {3548, 4}, {3552, 4}, {3556, 4}, {3560, 4}, {3564, 4}, {3568, 4}, {3572, 4}, {3576, 4}, {3580, 4}, {3584, 4}, {3588, 4}, {3592, 4}, {3596, 4}, {3600, 4}, {3604, 4}, {3608, 4}, {3612, 4}, {3616, 4}, {3620, 4}, {3624, 4}, {3628, 4}, {3632, 4}, {3636, 4}, {3640, 4}, {3644, 4}, {3648, 4}, {3652, 4}, {3656, 4}, {3660, 4}, {3664, 4}, {3668, 4}, {3672, 4}, {3676, 4}, {3680, 4}, {3684, 4}, {3688, 4}, {3692, 4}, {3696, 4}, {3700, 4}, {3704, 4}, {3708, 4}, {3712, 4}, {3716, 4}, {3720, 4}, {3724, 4}, {3728, 4}, {3732, 4}, {3736, 4}, {3740, 4}, {3744, 4}, {3748, 4}, {3752, 4}, {3756, 4}, {3760, 4}, {3764, 4}, {3768, 4}, {3772, 4}, {3776, 4}, {3780, 4}, {3784, 4}, {3788, 4}, {3792, 4}, {3796, 4}, {3800, 4}, {3804, 4}, {3808, 4}, {3812, 4}, {3816, 4}, {3820, 4}, {3824, 4}, {3828, 4}, {3832, 4}, {3836, 4}, {3840, 4}, {3844, 4}, {3848, 4}, {3852, 4}, {3856, 4}, {3860, 4}, {3864, 4}, {3868, 4}, {3872, 4}, {3876, 4}, {3880, 4}, {3884, 4}, {3888, 4}, {3892, 4}, {3896, 4}, {3900, 4}, {3904, 4}, {3908, 4}, {3912, 4}, {3916, 4}, {3920, 4}, {3924, 4}, {3928, 4}, {3932, 4}, {3936, 4}, {3940, 4}, {3944, 4}, {3948, 4}, {3952, 4}, {3956, 4}, {3960, 4}, {3964, 4}, {3968, 4}, {3972, 4}, {3976, 4}, {3980, 4}, {3984, 4}, {3988, 4}, {3992, 4}, {3996, 4}, {4000, 4}, {4004, 4}, {4008, 4}, {4012, 4}, {4016, 4}, {4020, 4}, {4024, 4}, {4028, 4}, {4032, 4}, {4036, 4}, {4040, 4}, {4044, 4}, {4048, 4}, {4052, 4}, {4056, 4}, {4060, 4}, {4064, 4}, {4068, 4}, {4072, 4}, {4076, 4}, {4080, 4}, {4084, 4}, {4088, 4}, {4092, 4}, {4096, 4}, {4100, 4}, {4104, 4}, {4108, 4}, {4112, 4}, {4116, 4}, {4120, 4}, {4124, 4}, {4128, 4}, {4132, 4}, {4136, 4}, {4140, 4}, {4144, 4}, {4148, 4}, {4152, 4}, {4156, 4}, {4160, 4}, {4164, 4}, {4168, 4}, {4172, 4}, {4176, 4}, {4180, 4}, {4184, 4}, {4188, 4}, {4192, 4}, {4196, 4}, {4200, 4}, {4204, 4}, {4208, 4}, {4212, 4}, {4216, 4}, {4220, 4}, {4224, 4}, {4228, 4}, {4232, 4}, {4236, 4}, {4240, 4}, {4244, 4}, {4248, 4}, {4252, 4}, {4256, 4}, {4260, 4}, {4264, 4}, {4268, 4}, {4272, 4}, {4276, 4}, {4280, 4}, {4284, 4}, {4288, 4}, {4292, 4}, {4296, 4}, {4300, 4}, {4304, 4}, {4308, 4}, {4312, 4}, {4316, 4}, {4320, 4}, {4324, 4}, {4328, 4}, {4332, 4}, {4336, 4}, {4340, 4}, {4344, 4}, {4348, 4}, {4352, 4}, {4356, 4}, {4360, 4}, {4364, 4}, {4368, 4}, {4372, 4}, {4376, 4}, {4380, 4}, {4384, 4}, {4388, 4}, {4392, 4}, {4396, 4}, {4400, 4}, {4404, 4}, {4408, 4}, {4412, 4}, {4416, 4}, {4420, 4}, {4424, 4}, {4428, 4}, {4432, 4}, {4436, 4}, {4440, 4}, {4444, 4}, {4448, 4}, {4452, 4}, {4456, 4}, {4460, 4}, {4464, 4}, {4468, 4}, {4472, 4}, {4476, 4}, {4480, 4}, {4484, 4}, {4488, 4}, {4492, 4}, {4496, 4}, {4500, 4}, {4504, 4}, {4508, 4}, {4512, 4}, {4516, 4}, {4520, 4}, {4524, 4}, {4528, 4}, {4532, 4}, {4536, 4}, {4540, 4}, {4544, 4}, {4548, 4}, {4552, 4}, {4556, 4}, {4560, 4}, {4564, 4}, {4568, 4}, {4572, 4}, {4576, 4}, {4580, 4}, {4584, 4}, {4588, 4}, {4592, 4}, {4596, 4}, {4600, 4}, {4604, 4}, {4608, 4}, {4612, 4}, {4616, 4}, {4620, 4}, {4624, 4}, {4628, 4}, {4632, 4}, {4636, 4}, {4640, 4}, {4644, 4}, {4648, 4}, {4652, 4}, {4656, 4}, {4660, 4}, {4664, 4}, {4668, 4}, {4672, 4}, {4676, 4}, {4680, 4}, {4684, 4}, {4688, 4}, {4692, 4}, {4696, 4}, {4700, 4}, {4704, 4}, {4708, 4}, {4712, 4}, {4716, 4}, {4720, 4}, {4724, 4}, {4728, 4}, {4732, 4}, {4736, 4}, {4740, 4}, {4744, 4}, {4748, 4}, {4752, 4}, {4756, 4}, {4760, 4}, {4764, 4}, {4768, 4}, {4772, 4}, {4776, 4}, {4780, 4}, {4784, 4}, {4788, 4}, {4792, 4}, {4796, 4}, {4800, 4}, {4804, 4}, {4808, 4}, {4812, 4}, {4816, 4}, {4820, 4}, {4824, 4}, {4828, 4}, {4832, 4}, {4836, 4}, {4840, 4}, {4844, 4}, {4848, 4}, {4852, 4}, {4856, 4}, {4860, 4}, {4864, 4}, {4868, 4}, {4872, 4}, {4876, 4}, {4880, 4}, {4884, 4}, {4888, 4}, {4892, 4}, {4896, 4}, {4900, 4}, {4904, 4}, {4908, 4}, {4912, 4}, {4916, 4}, {4920, 4}, {4924, 4}, {4928, 4}, {4932, 4}, {4936, 4}, {4940, 4}, {4944, 4}, {4948, 4}, {4952, 4}, {4956, 4}, {4960, 4}, {4964, 4}, {4968, 4}, {4972, 4}, {4976, 4}, {4980, 4}, {4984, 4}, {4988, 4}, {4992, 4}, {4996, 4}, {5000, 4}, {5004, 4}, {5008, 4}, {5012, 4}, {5016, 4}, {5020, 4}, {5024, 4}, {5028, 4}, {5032, 4}, {5036, 4}, {5040, 4}, {5044, 4}, {5048, 4}, {5052, 4}, {5056, 4}, {5060, 4}, {5064, 4}, {5068, 4}, {5072, 4}, {5076, 4}, {5080, 4}, {5084, 4}, {5088, 4}, {5092, 4}, {5096, 4}, {5100, 4}, {5104, 4}, {5108, 4}, {5112, 4}, {5116, 4}, {5120, 4}, {5124, 4}, {5128, 4}, {5132, 4}, {5136, 4}, {5140, 4}, {5144, 4}, {5148, 4}, {5152, 4}, {5156, 4}, {5160, 4}, {5164, 4}, {5168, 4}, {5172, 4}, {5176, 4}, {5180, 4}, {5184, 4}, {5188, 4}, {5192, 4}, {5196, 4}, {5200, 4}, {5204, 4}, {5208, 4}, {5212, 4}, {5216, 4}, {5220, 4}, {5224, 4}, {5228, 4}, {5232, 4}, {5236, 4}, {5240, 4}, {5244, 4}, {5248, 4}, {5252, 4}, {5256, 4}, {5260, 4}, {5264, 4}, {5268, 4}, {5272, 4}, {5276, 4}, {5280, 4}, {5284, 4}, {5288, 4}, {5292, 4}, {5296, 4}, {5300, 4}, {5304, 4}, {5308, 4}, {5312, 4}, {5316, 4}, {5320, 4}, {5324, 4}, {5328, 4}, {5332, 4}, {5336, 4}, {5340, 4}, {5344, 4}, {5348, 4}, {5352, 4}, {5356, 4}, {5360, 4}, {5364, 4}, {5368, 4}, {5372, 4}, {5376, 4}, {5380, 4}, {5384, 4}, {5388, 4}, {5392, 4}, {5396, 4}, {5400, 4}, {5404, 4}, {5408, 4}, {5412, 4}, {5416, 4}, {5420, 4}, {5424, 4}, {5428, 4}, {5432, 4}, {5436, 4}, {5440, 4}, {5444, 4}, {5448, 4}, {5452, 4}, {5456, 4}, {5460, 4}, {5464, 4}, {5468, 4}, {5472, 4}, {5476, 4}, {5480, 4}, {5484, 4}, {5488, 4}, {5492, 4}, {5496, 4}, {5500, 4}, {5504, 4}, {5508, 4}, {5512, 4}, {5516, 4}, {5520, 4}, {5524, 4}, {5528, 4}, {5532, 4}, {5536, 4}, {5540, 4}, {5544, 4}, {5548, 4}, {5552, 4}, {5556, 4}, {5560, 4}, {5564, 4}, {5568, 4}, {5572, 4}, {5576, 4}, {5580, 4}, {5584, 4}, {5588, 4}, {5592, 4}, {5596, 4}, {5600, 4}, {5604, 4}, {5608, 4}, {5612, 4}, {5616, 4}, {5620, 4}, {5624, 4}, {5628, 4}, {5632, 4}, {5636, 4}, {5640, 4}, {5644, 4}, {5648, 4}, {5652, 4}, {5656, 4}, {5660, 4}, {5664, 4}, {5668, 4}, {5672, 4}, {5676, 4}, {5680, 4}, {5684, 4}, {5688, 4}, {5692, 4}, {5696, 4}, {5700, 4}, {5704, 4}, {5708, 4}, {5712, 4}, {5716, 4}, {5720, 4}, {5724, 4}, {5728, 4}, {5732, 4}, {5736, 4}, {5740, 4}, {5744, 4}, {5748, 4}, {5752, 4}, {5756, 4}, {5760, 4}, {5764, 4}, {5768, 4}, {5772, 4}, {5776, 4}, {5780, 4}, {5784, 4}, {5788, 4}, {5792, 4}, {5796, 4}, {5800, 4}, {5804, 4}, {5808, 4}, {5812, 4}, {5816, 4}, {5820, 4}, {5824, 4}, {5828, 4}, {5832, 4}, {5836, 4}, {5840, 4}, {5844, 4}, {5848, 4}, {5852, 4}, {5856, 4}, {5860, 4}, {5864, 4}, {5868, 4}, {5872, 4}, {5876, 4}, {5880, 4}, {5884, 4}, {5888, 4}, {5892, 4}, {5896, 4}, {5900, 4}, {5904, 4}, {5908, 4}, {5912, 4}, {5916, 4}, {5920, 4}, {5924, 4}, {5928, 4}, {5932, 4}, {5936, 4}, {5940, 4}, {5944, 4}, {5948, 4}, {5952, 4}, {5956, 4}, {5960, 4}, {5964, 4}, {5968, 4}, {5972, 4}, {5976, 4}, {5980, 4}, {5984, 4}, {5988, 4}, {5992, 4}, {5996, 4}, {6000, 4}, {6004, 4}, {6008, 4}, {6012, 4}, {6016, 4}, {6020, 4}, {6024, 4}, {6028, 4}, {6032, 4}, {6036, 4}, {6040, 4}, {6044, 4}, {6048, 4}, {6052, 4}, {6056, 4}, {6060, 4}, {6064, 4}, {6068, 4}, {6072, 4}, {6076, 4}, {6080, 4}, {6084, 4}, {6088, 4}, {6092, 4}, {6096, 4}, {6100, 4}, {6104, 4}, {6108, 4}, {6112, 4}, {6116, 4}, {6120, 4}, {6124, 4}, {6128, 4}, {6132, 4}, {6136, 4}, {6140, 4}, {6144, 4}, {6148, 4}, {6152, 4}, {6156, 4}, {6160, 4}, {6164, 4}, {6168, 4}, {6172, 4}, {6176, 4}, {6180, 4}, {6184, 4}, {6188, 4}, {6192, 4}, {6196, 4}, {6200, 4}, {6204, 4}, {6208, 4}, {6212, 4}, {6216, 4}, {6220, 4}, {6224, 4}, {6228, 4}, {6232, 4}, {6236, 4}, {6240, 4}, {6244, 4}, {6248, 4}, {6252, 4}, {6256, 4}, {6260, 4}, {6264, 4}, {6268, 4}, {6272, 4}, {6276, 4}, {6280, 4}, {6284, 4}, {6288, 4}, {6292, 4}, {6296, 4}, {6300, 4}, {6304, 4}, {6308, 4}, {6312, 4}, {6316, 4}, {6320, 4}, {6324, 4}, {6328, 4}, {6332, 4}, {6336, 4}, {6340, 4}, {6344, 4}, {6348, 4}, {6352, 4}, {6356, 4}, {6360, 4}, {6364, 4}, {6368, 4}, {6372, 4}, {6376, 4}, {6380, 4}, {6384, 4}, {6388, 4}, {6392, 4}, {6396, 4}, {6400, 4}, {6404, 4}, {6408, 4}, {6412, 4}, {6416, 4}, {6420, 4}, {6424, 4}, {6428, 4}, {6432, 4}, {6436, 4}, {6440, 4}, {6444, 4}, {6448, 4}, {6452, 4}, {6456, 4}, {6460, 4}, {6464, 4}, {6468, 4}, {6472, 4}, {6476, 4}, {6480, 4}, {6484, 4}, {6488, 4}, {6492, 4}, {6496, 4}, {6500, 4}, {6504, 4}, {6508, 4}, {6512, 4}, {6516, 4}, {6520, 4}, {6524, 4}, {6528, 4}, {6532, 4}, {6536, 4}, {6540, 4}, {6544, 4}, {6548, 4}, {6552, 4}, {6556, 4}, {6560, 4}, {6564, 4}, {6568, 4}, {6572, 4}, {6576, 4}, {6580, 4}, {6584, 4}, {6588, 4}, {6592, 4}, {6596, 4}, {6600, 4}, {6604, 4}, {6608, 4}, {6612, 4}, {6616, 4}, {6620, 4}, {6624, 4}, {6628, 4}, {6632, 4}, {6636, 4}, {6640, 4}, {6644, 4}, {6648, 4}, {6652, 4}, {6656, 4}, {6660, 4}, {6664, 4}, {6668, 4}, {6672, 4}, {6676, 4}, {6680, 4}, {6684, 4}, {6688, 4}, {6692, 4}, {6696, 4}, {6700, 4}, {6704, 4}, {6708, 4}, {6712, 4}, {6716, 4}, {6720, 4}, {6724, 4}, {6728, 4}, {6732, 4}, {6736, 4}, {6740, 4}, {6744, 4}, {6748, 4}, {6752, 4}, {6756, 4}, {6760, 4}, {6764, 4}, {6768, 4}, {6772, 4}, {6776, 4}, {6780, 4}, {6784, 4}, {6788, 4}, {6792, 4}, {6796, 4}, {6800, 4}, {6804, 4}, {6808, 4}, {6812, 4}, {6816, 4}, {6820, 4}, {6824, 4}, {6828, 4}, {6832, 4}, {6836, 4}, {6840, 4}, {6844, 4}, {6848, 4}, {6852, 4}, {6856, 4}, {6860, 4}, {6864, 4}, {6868, 4}, {6872, 4}, {6876, 4}, {6880, 4}, {6884, 4}, {6888, 4}, {6892, 4}, {6896, 4}, {6900, 4}, {6904, 4}, {6908, 4}, {6912, 4}, {6916, 4}, {6920, 4}, {6924, 4}, {6928, 4}, {6932, 4}, {6936, 4}, {6940, 4}, {6944, 4}, {6948, 4}, {6952, 4}, {6956, 4}, {6960, 4}, {6964, 4}, {6968, 4}, {6972, 4}, {6976, 4}, {6980, 4}, {6984, 4}, {6988, 4}, {6992, 4}, {6996, 4}, {7000, 4}, {7004, 4}, {7008, 4}, {7012, 4}, {7016, 4}, {7020, 4}, {7024, 4}, {7028, 4}, {7032, 4}, {7036, 4}, {7040, 4}, {7044, 4}, {7048, 4}, {7052, 4}, {7056, 4}, {7060, 4}, {7064, 4}, {7068, 4}, {7072, 4}, {7076, 4}, {7080, 4}, {7084, 4}, {7088, 4}, {7092, 4}, {7096, 4}, {7100, 4}, {7104, 4}, {7108, 4}, {7112, 4}, {7116, 4}, {7120, 4}, {7124, 4}, {7128, 4}, {7132, 4}, {7136, 4}, {7140, 4}, {7144, 4}, {7148, 4}, {7152, 4}, {7156, 4}, {7160, 4}, {7164, 4}, {7168, 4}, {7172, 4}, {7176, 4}, {7180, 4}, {7184, 4}, {7188, 4}, {7192, 4}, {7196, 4}, {7200, 4}, {7204, 4}, {7208, 4}, {7212, 4}, {7216, 4}, {7220, 4}, {7224, 4}, {7228, 4}, {7232, 4}, {7236, 4}, {7240, 4}, {7244, 4}, {7248, 4}, {7252, 4}, {7256, 4}, {7260, 4}, {7264, 4}, {7268, 4}, {7272, 4}, {7276, 4}, {7280, 4}, {7284, 4}, {7288, 4}, {7292, 4}, {7296, 4}, {7300, 4}, {7304, 4}, {7308, 4}, {7312, 4}, {7316, 4}, {7320, 4}, {7324, 4}, {7328, 4}, {7332, 4}, {7336, 4}, {7340, 4}, {7344, 4}, {7348, 4}, {7352, 4}, {7356, 4}, {7360, 4}, {7364, 4}, {7368, 4}, {7372, 4}, {7376, 4}, {7380, 4}, {7384, 4}, {7388, 4}, {7392, 4}, {7396, 4}, {7400, 4}, {7404, 4}, {7408, 4}, {7412, 4}, {7416, 4}, {7420, 4}, {7424, 4}, {7428, 4}, {7432, 4}, {7436, 4}, {7440, 4}, {7444, 4}, {7448, 4}, {7452, 4}, {7456, 4}, {7460, 4}, {7464, 4}, {7468, 4}, {7472, 4}, {7476, 4}, {7480, 4}, {7484, 4}, {7488, 4}, {7492, 4}, {7496, 4}, {7500, 4}, {7504, 4}, {7508, 4}, {7512, 4}, {7516, 4}, {7520, 4}, {7524, 4}, {7528, 4}, {7532, 4}, {7536, 4}, {7540, 4}, {7544, 4}, {7548, 4}, {7552, 4}, {7556, 4}, {7560, 4}, {7564, 4}, {7568, 4}, {7572, 4}, {7576, 4}, {7580, 4}, {7584, 4}, {7588, 4}, {7592, 4}, {7596, 4}, {7600, 4}, {7604, 4}, {7608, 4}, {7612, 4}, {7616, 4}, {7620, 4}, {7624, 4}, {7628, 4}, {7632, 4}, {7636, 4}, {7640, 4}, {7644, 4}, {7648, 4}, {7652, 4}, {7656, 4}, {7660, 4}, {7664, 4}, {7668, 4}, {7672, 4}, {7676, 4}, {7680, 4}, {7684, 4}, {7688, 4}, {7692, 4}, {7696, 4}, {7700, 4}, {7704, 4}, {7708, 4}, {7712, 4}, {7716, 4}, {7720, 4}, {7724, 4}, {7728, 4}, {7732, 4}, {7736, 4}, {7740, 4}, {7744, 4}, {7748, 4}, {7752, 4}, {7756, 4}, {7760, 4}, {7764, 4}, {7768, 4}, {7772, 4}, {7776, 4}, {7780, 4}, {7784, 4}, {7788, 4}, {7792, 4}, {7796, 4}, {7800, 4}, {7804, 4}, {7808, 4}, {7812, 4}, {7816, 4}, {7820, 4}, {7824, 4}, {7828, 4}, {7832, 4}, {7836, 4}, {7840, 4}, {7844, 4}, {7848, 4}, {7852, 4}, {7856, 4}, {7860, 4}, {7864, 4}, {7868, 4}, {7872, 4}, {7876, 4}, {7880, 4}, {7884, 4}, {7888, 4}, {7892, 4}, {7896, 4}, {7900, 4}, {7904, 4}, {7908, 4}, {7912, 4}, {7916, 4}, {7920, 4}, {7924, 4}, {7928, 4}, {7932, 4}, {7936, 4}, {7940, 4}, {7944, 4}, {7948, 4}, {7952, 4}, {7956, 4}, {7960, 4}, {7964, 4}, {7968, 4}, {7972, 4}, {7976, 4}, {7980, 4}, {7984, 4}, {7988, 4}, {7992, 4}, {7996, 4}, {8000, 4}, {8004, 4}, {8008, 4}, {8012, 4}, {8016, 4}, {8020, 4}, {8024, 4}, {8028, 4}, {8032, 4}, {8036, 4}, {8040, 4}, {8044, 4}, {8048, 4}, {8052, 4}, {8056, 4}, {8060, 4}, {8064, 4}, {8068, 4}, {8072, 4}, {8076, 4}, {8080, 4}, {8084, 4}, {8088, 4}, {8092, 4}, {8096, 4}, {8100, 4}, {8104, 4}, {8108, 4}, {8112, 4}, {8116, 4}, {8120, 4}, {8124, 4}, {8128, 4}, {8132, 4}, {8136, 4}, {8140, 4}, {8144, 4}, {8148, 4}, {8152, 4}, {8156, 4}, {8160, 4}, {8164, 4}, {8168, 4}, {8172, 4}, {8176, 4}, {8180, 4}, {8184, 4}, {8188, 4}, {8192, 4}, {8196, 4}, {8200, 4}, {8204, 4}, {8208, 4}, {8212, 4}, {8216, 4}, {8220, 4}, {8224, 4}, {8228, 4}, {8232, 4}, {8236, 4}, {8240, 4}, {8244, 4}, {8248, 4}, {8252, 4}, {8256, 4}, {8260, 4}, {8264, 4}, {8268, 4}, {8272, 4}, {8276, 4}, {8280, 4}, {8284, 4}, {8288, 4}, {8292, 4}, {8296, 4}, {8300, 4}, {8304, 4}, {8308, 4}, {8312, 4}, {8316, 4}, {8320, 4}, {8324, 4}, {8328, 4}, {8332, 4}, {8336, 4}, {8340, 4}, {8344, 4}, {8348, 4}, {8352, 4}, {8356, 4}, {8360, 4}, {8364, 4}, {8368, 4}, {8372, 4}, {8376, 4}, {8380, 4}, {8384, 4}, {8388, 4}, {8392, 4}, {8396, 4}, {8400, 4}, {8404, 4}, {8408, 4}, {8412, 4}, {8416, 4}, {8420, 4}, {8424, 4}, {8428, 4}, {8432, 4}, {8436, 4}, {8440, 4}, {8444, 4}, {8448, 4}, {8452, 4}, {8456, 4}, {8460, 4}, {8464, 4}, {8468, 4}, {8472, 4}, {8476, 4}, {8480, 4}, {8484, 4}, {8488, 4}, {8492, 4}, {8496, 4}, {8500, 4}, {8504, 4}, {8508, 4}, {8512, 4}, {8516, 4}, {8520, 4}, {8524, 4}, {8528, 4}, {8532, 4}, {8536, 4}, {8540, 4}, {8544, 4}, {8548, 4}, {8552, 4}, {8556, 4}, {8560, 4}, {8564, 4}, {8568, 4}, {8572, 4}, {8576, 4}, {8580, 4}, {8584, 4}, {8588, 4}, {8592, 4}, {8596, 4}, {8600, 4}, {8604, 4}, {8608, 4}, {8612, 4}, {8616, 4}, {8620, 4}, {8624, 4}, {8628, 4}, {8632, 4}, {8636, 4}, {8640, 4}, {8644, 4}, {8648, 4}, {8652, 4}, {8656, 4}, {8660, 4}, {8664, 4}, {8668, 4}, {8672, 4}, {8676, 4}, {8680, 4}, {8684, 4}, {8688, 4}, {8692, 4}, {8696, 4}, {8700, 4}, {8704, 4}, {8708, 4}, {8712, 4}, {8716, 4}, {8720, 4}, {8724, 4}, {8728, 4}, {8732, 4}, {8736, 4}, {8740, 4}, {8744, 4}, {8748, 4}, {8752, 4}, {8756, 4}, {8760, 4}, {8764, 4}, {8768, 4}, {8772, 4}, {8776, 4}, {8780, 4}, {8784, 4}, {8788, 4}, {8792, 4}, {8796, 4}, {8800, 4}, {8804, 4}, {8808, 4}, {8812, 4}, {8816, 4}, {8820, 4}, {8824, 4}, {8828, 4}, {8832, 4}, {8836, 4}, {8840, 4}, {8844, 4}, {8848, 4}, {8852, 4}, {8856, 4}, {8860, 4}, {8864, 4}, {8868, 4}, {8872, 4}, {8876, 4}, {8880, 4}, {8884, 4}, {8888, 4}, {8892, 4}, {8896, 4}, {8900, 4}, {8904, 4}, {8908, 4}, {8912, 4}, {8916, 4}, {8920, 4}, {8924, 4}, {8928, 4}, {8932, 4}, {8936, 4}, {8940, 4}, {8944, 4}, {8948, 4}, {8952, 4}, {8956, 4}, {8960, 4}, {8964, 4}, {8968, 4}, {8972, 4}, {8976, 4}, {8980, 4}, {8984, 4}, {8988, 4}, {8992, 4}, {8996, 4}, {9000, 4}, {9004, 4}, {9008, 4}, {9012, 4}, {9016, 4}, {9020, 4}, {9024, 4}, {9028, 4}, {9032, 4}, {9036, 4}, {9040, 4}, {9044, 4}, {9048, 4}, {9052, 4}, {9056, 4}, {9060, 4}, {9064, 4}, {9068, 4}, {9072, 4}, {9076, 4}, {9080, 4}, {9084, 4}, {9088, 4}, {9092, 4}, {9096, 4}, {9100, 4}, {9104, 4}, {9108, 4}, {9112, 4}, {9116, 4}, {9120, 4}, {9124, 4}, {9128, 4}, {9132, 4}, {9136, 4}, {9140, 4}, {9144, 4}, {9148, 4}, {9152, 4}, {9156, 4}, {9160, 4}, {9164, 4}, {9168, 4}, {9172, 4}, {9176, 4}, {9180, 4}, {9184, 4}, {9188, 4}, {9192, 4}, {9196, 4}, {9200, 4}, {9204, 4}, {9208, 4}, {9212, 4}, {9216, 4}, {9220, 4}, {9224, 4}, {9228, 4}, {9232, 4}, {9236, 4}, {9240, 4}, {9244, 4}, {9248, 4}, {9252, 4}, {9256, 4}, {9260, 4}, {9264, 4}, {9268, 4}, {9272, 4}, {9276, 4}, {9280, 4}, {9284, 4}, {9288, 4}, {9292, 4}, {9296, 4}, {9300, 4}, {9304, 4}, {9308, 4}, {9312, 4}, {9316, 4}, {9320, 4}, {9324, 4}, {9328, 4}, {9332, 4}, {9336, 4}, {9340, 4}, {9344, 4}, {9348, 4}, {9352, 4}, {9356, 4}, {9360, 4}, {9364, 4}, {9368, 4}, {9372, 4}, {9376, 4}, {9380, 4}, {9384, 4}, {9388, 4}, {9392, 4}, {9396, 4}, {9400, 4}, {9404, 4}, {9408, 4}, {9412, 4}, {9416, 4}, {9420, 4}, {9424, 4}, {9428, 4}, {9432, 4}, {9436, 4}, {9440, 4}, {9444, 4}, {9448, 4}, {9452, 4}, {9456, 4}, {9460, 4}, {9464, 4}, {9468, 4}, {9472, 4}, {9476, 4}, {9480, 4}, {9484, 4}, {9488, 4}, {9492, 4}, {9496, 4}, {9500, 4}, {9504, 4}, {9508, 4}, {9512, 4}, {9516, 4}, {9520, 4}, {9524, 4}, {9528, 4}, {9532, 4}, {9536, 4}, {9540, 4}, {9544, 4}, {9548, 4}, {9552, 4}, {9556, 4}, {9560, 4}, {9564, 4}, {9568, 4}, {9572, 4}, {9576, 4}, {9580, 4}, {9584, 4}, {9588, 4}, {9592, 4}, {9596, 4}, {9600, 4}, {9604, 4}, {9608, 4}, {9612, 4}, {9616, 4}, {9620, 4}, {9624, 4}, {9628, 4}, {9632, 4}, {9636, 4}, {9640, 4}, {9644, 4}, {9648, 4}, {9652, 4}, {9656, 4}, {9660, 4}, {9664, 4}, {9668, 4}, {9672, 4}, {9676, 4}, {9680, 4}, {9684, 4}, {9688, 4}, {9692, 4}, {9696, 4}, {9700, 4}, {9704, 4}, {9708, 4}, {9712, 4}, {9716, 4}, {9720, 4}, {9724, 4}, {9728, 4}, {9732, 4}, {9736, 4}, {9740, 4}, {9744, 4}, {9748, 4}, {9752, 4}, {9756, 4}, {9760, 4}, {9764, 4}, {9768, 4}, {9772, 4}, {9776, 4}, {9780, 4}, {9784, 4}, {9788, 4}, {9792, 4}, {9796, 4}, {9800, 4}, {9804, 4}, {9808, 4}, {9812, 4}, {9816, 4}, {9820, 4}, {9824, 4}, {9828, 4}, {9832, 4}, {9836, 4}, {9840, 4}, {9844, 4}, {9848, 4}, {9852, 4}, {9856, 4}, {9860, 4}, {9864, 4}, {9868, 4}, {9872, 4}, {9876, 4}, {9880, 4}, {9884, 4}, {9888, 4}, {9892, 4}, {9896, 4}, {9900, 4}, {9904, 4}, {9908, 4}, {9912, 4}, {9916, 4}, {9920, 4}, {9924, 4}, {9928, 4}, {9932, 4}, {9936, 4}, {9940, 4}, {9944, 4}, {9948, 4}, {9952, 4}, {9956, 4}, {9960, 4}, {9964, 4}, {9968, 4}, {9972, 4}, {9976, 4}, {9980, 4}, {9984, 4}, {9988, 4}, {9992, 4}, {9996, 4}, {10000, 4}, {10004, 4}, {10008, 4}, {10012, 4}, {10016, 4}, {10020, 4}, {10024, 4}, {10028, 4}, {10032, 4}, {10036, 4}, {10040, 4}, {10044, 4}, {10048, 4}, {10052, 4}, {10056, 4}, {10060, 4}, {10064, 4}, {10068, 4}, {10072, 4}, {10076, 4}, {10080, 4}, {10084, 4}, {10088, 4}, {10092, 4}, {10096, 4}, {10100, 4}, {10104, 4}, {10108, 4}, {10112, 4}, {10116, 4}, {10120, 4}, {10124, 4}, {10128, 4}, {10132, 4}, {10136, 4}, {10140, 4}, {10144, 4}, {10148, 4}, {10152, 4}, {10156, 4}, {10160, 4}, {10164, 4}, {10168, 4}, {10172, 4}, {10176, 4}, {10180, 4}, {10184, 4}, {10188, 4}, {10192, 4}, {10196, 4}, {10200, 4}, {10204, 4}, {10208, 4}, {10212, 4}, {10216, 4}, {10220, 4}, {10224, 4}, {10228, 4}, {10232, 4}, {10236, 4}, {10240, 4}, {10244, 4}, {10248, 4}, {10252, 4}, {10256, 4}, {10260, 4}, {10264, 4}, {10268, 4}, {10272, 4}, {10276, 4}, {10280, 4}, {10284, 4}, {10288, 4}, {10292, 4}, {10296, 4}, {10300, 4}, {10304, 4}, {10308, 4}, {10312, 4}, {10316, 4}, {10320, 4}, {10324, 4}, {10328, 4}, {10332, 4}, {10336, 4}, {10340, 4}, {10344, 4}, {10348, 4}, {10352, 4}, {10356, 4}, {10360, 4}, {10364, 4}, {10368, 4}, {10372, 4}, {10376, 4}, {10380, 4}, {10384, 4}, {10388, 4}, {10392, 4}, {10396, 4}, {10400, 4}, {10404, 4}, {10408, 4}, {10412, 4}, {10416, 4}, {10420, 4}, {10424, 4}, {10428, 4}, {10432, 4}, {10436, 4}, {10440, 4}, {10444, 4}, {10448, 4}, {10452, 4}, {10456, 4}, {10460, 4}, {10464, 4}, {10468, 4}, {10472, 4}, {10476, 4}, {10480, 4}, {10484, 4}, {10488, 4}, {10492, 4}, {10496, 4}, {10500, 4}, {10504, 4}, {10508, 4}, {10512, 4}, {10516, 4}, {10520, 4}, {10524, 4}, {10528, 4}, {10532, 4}, {10536, 4}, {10540, 4}, {10544, 4}, {10548, 4}, {10552, 4}, {10556, 4}, {10560, 4}, {10564, 4}, {10568, 4}, {10572, 4}, {10576, 4}, {10580, 4}, {10584, 4}, {10588, 4}, {10592, 4}, {10596, 4}, {10600, 4}, {10604, 4}, {10608, 4}, {10612, 4}, {10616, 4}, {10620, 4}, {10624, 4}, {10628, 4}, {10632, 4}, {10636, 4}, {10640, 4}, {10644, 4}, {10648, 4}, {10652, 4}, {10656, 4}, {10660, 4}, {10664, 4}, {10668, 4}, {10672, 4}, {10676, 4}, {10680, 4}, {10684, 4}, {10688, 4}, {10692, 4}, {10696, 4}, {10700, 4}, {10704, 4}, {10708, 4}, {10712, 4}, {10716, 4}, {10720, 4}, {10724, 4}, {10728, 4}, {10732, 4}, {10736, 4}, {10740, 4}, {10744, 4}, {10748, 4}, {10752, 4}, {10756, 4}, {10760, 4}, {10764, 4}, {10768, 4}, {10772, 4}, {10776, 4}, {10780, 4}, {10784, 4}, {10788, 4}, {10792, 4}, {10796, 4}, {10800, 4}, {10804, 4}, {10808, 4}, {10812, 4}, {10816, 4}, {10820, 4}, {10824, 4}, {10828, 4}, {10832, 4}, {10836, 4}, {10840, 4}, {10844, 4}, {10848, 4}, {10852, 4}, {10856, 4}, {10860, 4}, {10864, 4}, {10868, 4}, {10872, 4}, {10876, 4}, {10880, 4}, {10884, 4}, {10888, 4}, {10892, 4}, {10896, 4}, {10900, 4}, {10904, 4}, {10908, 4}, {10912, 4}, {10916, 4}, {10920, 4}, {10924, 4}, {10928, 4}, {10932, 4}, {10936, 4}, {10940, 4}, {10944, 4}, {10948, 4}, {10952, 4}, {10956, 4}, {10960, 4}, {10964, 4}, {10968, 4}, {10972, 4}, {10976, 4}, {10980, 4}, {10984, 4}, {10988, 4}, {10992, 4}, {10996, 4}, {11000, 4}, {11004, 4}, {11008, 4}, {11012, 4}, {11016, 4}, {11020, 4}, {11024, 4}, {11028, 4}, {11032, 4}, {11036, 4}, {11040, 4}, {11044, 4}, {11048, 4}, {11052, 4}, {11056, 4}, {11060, 4}, {11064, 4}, {11068, 4}, {11072, 4}, {11076, 4}, {11080, 4}, {11084, 4}, {11088, 4}, {11092, 4}, {11096, 4}, {11100, 4}, {11104, 4}, {11108, 4}, {11112, 4}, {11116, 4}, {11120, 4}, {11124, 4}, {11128, 4}, {11132, 4}, {11136, 4}, {11140, 4}, {11144, 4}, {11148, 4}, {11152, 4}, {11156, 4}, {11160, 4}, {11164, 4}, {11168, 4}, {11172, 4}, {11176, 4}, {11180, 4}, {11184, 4}, {11188, 4}, {11192, 4}, {11196, 4}, {11200, 4}, {11204, 4}, {11208, 4}, {11212, 4}, {11216, 4}, {11220, 4}, {11224, 4}, {11228, 4}, {11232, 4}, {11236, 4}, {11240, 4}, {11244, 4}, {11248, 4}, {11252, 4}, {11256, 4}, {11260, 4}, {11264, 4}, {11268, 4}, {11272, 4}, {11276, 4}, {11280, 4}, {11284, 4}, {11288, 4}, {11292, 4}, {11296, 4}, {11300, 4}, {11304, 4}, {11308, 4}, {11312, 4}, {11316, 4}, {11320, 4}, {11324, 4}, {11328, 4}, {11332, 4}, {11336, 4}, {11340, 4}, {11344, 4}, {11348, 4}, {11352, 4}, {11356, 4}, {11360, 4}, {11364, 4}, {11368, 4}, {11372, 4}, {11376, 4}, {11380, 4}, {11384, 4}, {11388, 4}, {11392, 4}, {11396, 4}, {11400, 4}, {11404, 4}, {11408, 4}, {11412, 4}, {11416, 4}, {11420, 4}, {11424, 4}, {11428, 4}, {11432, 4}, {11436, 4}, {11440, 4}, {11444, 4}, {11448, 4}, {11452, 4}, {11456, 4}, {11460, 4}, {11464, 4}, {11468, 4}, {11472, 4}, {11476, 4}, {11480, 4}, {11484, 4}, {11488, 4}, {11492, 4}, {11496, 4}, {11500, 4}, {11504, 4}, {11508, 4}, {11512, 4}, {11516, 4}, {11520, 4}, {11524, 4}, {11528, 4}, {11532, 4}, {11536, 4}, {11540, 4}, {11544, 4}, {11548, 4}, {11552, 4}, {11556, 4}, {11560, 4}, {11564, 4}, {11568, 4}, {11572, 4}, {11576, 4}, {11580, 4}, {11584, 4}, {11588, 4}, {11592, 4}, {11596, 4}, {11600, 4}, {11604, 4}, {11608, 4}, {11612, 4}, {11616, 4}, {11620, 4}, {11624, 4}, {11628, 4}, {11632, 4}, {11636, 4}, {11640, 4}, {11644, 4}, {11648, 4}, {11652, 4}, {11656, 4}, {11660, 4}, {11664, 4}, {11668, 4}, {11672, 4}, {11676, 4}, {11680, 4}, {11684, 4}, {11688, 4}, {11692, 4}, {11696, 4}, {11700, 4}, {11704, 4}, {11708, 4}, {11712, 4}, {11716, 4}, {11720, 4}, {11724, 4}, {11728, 4}, {11732, 4}, {11736, 4}, {11740, 4}, {11744, 4}, {11748, 4}, {11752, 4}, {11756, 4}, {11760, 4}, {11764, 4}, {11768, 4}, {11772, 4}, {11776, 4}, {11780, 4}, {11784, 4}, {11788, 4}, {11792, 4}, {11796, 4}, {11800, 4}, {11804, 4}, {11808, 4}, {11812, 4}, {11816, 4}, {11820, 4}, {11824, 4}, {11828, 4}, {11832, 4}, {11836, 4}, {11840, 4}, {11844, 4}, {11848, 4}, {11852, 4}, {11856, 4}, {11860, 4}, {11864, 4}, {11868, 4}, {11872, 4}, {11876, 4}, {11880, 4}, {11884, 4}, {11888, 4}, {11892, 4}, {11896, 4}, {11900, 4}, {11904, 4}, {11908, 4}, {11912, 4}, {11916, 4}, {11920, 4}, {11924, 4}, {11928, 4}, {11932, 4}, {11936, 4}, {11940, 4}, {11944, 4}, {11948, 4}, {11952, 4}, {11956, 4}, {11960, 4}, {11964, 4}, {11968, 4}, {11972, 4}, {11976, 4}, {11980, 4}, {11984, 4}, {11988, 4}, {11992, 4}, {11996, 4}, {12000, 4}, {12004, 4}, {12008, 4}, {12012, 4}, {12016, 4}, {12020, 4}, {12024, 4}, {12028, 4}, {12032, 4}, {12036, 4}, {12040, 4}, {12044, 4}, {12048, 4}, {12052, 4}, {12056, 4}, {12060, 4}, {12064, 4}, {12068, 4}, {12072, 4}, {12076, 4}, {12080, 4}, {12084, 4}, {12088, 4}, {12092, 4}, {12096, 4}, {12100, 4}, {12104, 4}, {12108, 4}, {12112, 4}, {12116, 4}, {12120, 4}, {12124, 4}, {12128, 4}, {12132, 4}, {12136, 4}, {12140, 4}, {12144, 4}, {12148, 4}, {12152, 4}, {12156, 4}, {12160, 4}, {12164, 4}, {12168, 4}, {12172, 4}, {12176, 4}, {12180, 4}, {12184, 4}, {12188, 4}, {12192, 4}, {12196, 4}, {12200, 4}, {12204, 4}, {12208, 4}, {12212, 4}, {12216, 4}, {12220, 4}, {12224, 4}, {12228, 4}, {12232, 4}, {12236, 4}, {12240, 4}, {12244, 4}, {12248, 4}, {12252, 4}, {12256, 4}, {12260, 4}, {12264, 4}, {12268, 4}, {12272, 4}, {12276, 4}, {12280, 4}, {12284, 4}, {12288, 4}, {12292, 4}, {12296, 4}, {12300, 4}, {12304, 4}, {12308, 4}, {12312, 4}, {12316, 4}, {12320, 4}, {12324, 4}, {12328, 4}, {12332, 4}, {12336, 4}, {12340, 4}, {12344, 4}, {12348, 4}, {12352, 4}, {12356, 4}, {12360, 4}, {12364, 4}, {12368, 4}, {12372, 4}, {12376, 4}, {12380, 4}, {12384, 4}, {12388, 4}, {12392, 4}, {12396, 4}, {12400, 4}, {12404, 4}, {12408, 4}, {12412, 4}, {12416, 4}, {12420, 4}, {12424, 4}, {12428, 4}, {12432, 4}, {12436, 4}, {12440, 4}, {12444, 4}, {12448, 4}, {12452, 4}, {12456, 4}, {12460, 4}, {12464, 4}, {12468, 4}, {12472, 4}, {12476, 4}, {12480, 4}, {12484, 4}, {12488, 4}, {12492, 4}, {12496, 4}, {12500, 4}, {12504, 4}, {12508, 4}, {12512, 4}, {12516, 4}, {12520, 4}, {12524, 4}, {12528, 4}, {12532, 4}, {12536, 4}, {12540, 4}, {12544, 4}, {12548, 4}, {12552, 4}, {12556, 4}, {12560, 4}, {12564, 4}, {12568, 4}, {12572, 4}, {12576, 4}, {12580, 4}, {12584, 4}, {12588, 4}, {12592, 4}, {12596, 4}, {12600, 4}, {12604, 4}, {12608, 4}, {12612, 4}, {12616, 4}, {12620, 4}, {12624, 4}, {12628, 4}, {12632, 4}, {12636, 4}, {12640, 4}, {12644, 4}, {12648, 4}, {12652, 4}, {12656, 4}, {12660, 4}, {12664, 4}, {12668, 4}, {12672, 4}, {12676, 4}, {12680, 4}, {12684, 4}, {12688, 4}, {12692, 4}, {12696, 4}, {12700, 4}, {12704, 4}, {12708, 4}, {12712, 4}, {12716, 4}, {12720, 4}, {12724, 4}, {12728, 4}, {12732, 4}, {12736, 4}, {12740, 4}, {12744, 4}, {12748, 4}, {12752, 4}, {12756, 4}, {12760, 4}, {12764, 4}, {12768, 4}, {12772, 4}, {12776, 4}, {12780, 4}, {12784, 4}, {12788, 4}, {12792, 4}, {12796, 4}, {12800, 4}, {12804, 4}, {12808, 4}, {12812, 4}, {12816, 4}, {12820, 4}, {12824, 4}, {12828, 4}, {12832, 4}, {12836, 4}, {12840, 4}, {12844, 4}, {12848, 4}, {12852, 4}, {12856, 4}, {12860, 4}, {12864, 4}, {12868, 4}, {12872, 4}, {12876, 4}, {12880, 4}, {12884, 4}, {12888, 4}, {12892, 4}, {12896, 4}, {12900, 4}, {12904, 4}, {12908, 4}, {12912, 4}, {12916, 4}, {12920, 4}, {12924, 4}, {12928, 4}, {12932, 4}, {12936, 4}, {12940, 4}, {12944, 4}, {12948, 4}, {12952, 4}, {12956, 4}, {12960, 4}, {12964, 4}, {12968, 4}, {12972, 4}, {12976, 4}, {12980, 4}, {12984, 4}, {12988, 4}, {12992, 4}, {12996, 4}, {13000, 4}, {13004, 4}, {13008, 4}, {13012, 4}, {13016, 4}, {13020, 4}, {13024, 4}, {13028, 4}, {13032, 4}, {13036, 4}, {13040, 4}, {13044, 4}, {13048, 4}, {13052, 4}, {13056, 4}, {13060, 4}, {13064, 4}, {13068, 4}, {13072, 4}, {13076, 4}, {13080, 4}, {13084, 4}, {13088, 4}, {13092, 4}, {13096, 4}, {13100, 4}, {13104, 4}, {13108, 4}, {13112, 4}, {13116, 4}, {13120, 4}, {13124, 4}, {13128, 4}, {13132, 4}, {13136, 4}, {13140, 4}, {13144, 4}, {13148, 4}, {13152, 4}, {13156, 4}, {13160, 4}, {13164, 4}, {13168, 4}, {13172, 4}, {13176, 4}, {13180, 4}, {13184, 4}, {13188, 4}, {13192, 4}, {13196, 4}, {13200, 4}, {13204, 4}, {13208, 4}, {13212, 4}, {13216, 4}, {13220, 4}, {13224, 4}, {13228, 4}, {13232, 4}, {13236, 4}, {13240, 4}, {13244, 4}, {13248, 4}, {13252, 4}, {13256, 4}, {13260, 4}, {13264, 4}, {13268, 4}, {13272, 4}, {13276, 4}, {13280, 4}, {13284, 4}, {13288, 4}, {13292, 4}, {13296, 4}, {13300, 4}, {13304, 4}, {13308, 4}, {13312, 4}, {13316, 4}, {13320, 4}, {13324, 4}, {13328, 4}, {13332, 4}, {13336, 4}, {13340, 4}, {13344, 4}, {13348, 4}, {13352, 4}, {13356, 4}, {13360, 4}, {13364, 4}, {13368, 4}, {13372, 4}, {13376, 4}, {13380, 4}, {13384, 4}, {13388, 4}, {13392, 4}, {13396, 4}, {13400, 4}, {13404, 4}, {13408, 4}, {13412, 4}, {13416, 4}, {13420, 4}, {13424, 4}, {13428, 4}, {13432, 4}, {13436, 4}, {13440, 4}, {13444, 4}, {13448, 4}, {13452, 4}, {13456, 4}, {13460, 4}, {13464, 4}, {13468, 4}, {13472, 4}, {13476, 4}, {13480, 4}, {13484, 4}, {13488, 4}, {13492, 4}, {13496, 4}, {13500, 4}, {13504, 4}, {13508, 4}, {13512, 4}, {13516, 4}, {13520, 4}, {13524, 4}, {13528, 4}, {13532, 4}, {13536, 4}, {13540, 4}, {13544, 4}, {13548, 4}, {13552, 4}, {13556, 4}, {13560, 4}, {13564, 4}, {13568, 4}, {13572, 4}, {13576, 4}, {13580, 4}, {13584, 4}, {13588, 4}, {13592, 4}, {13596, 4}, {13600, 4}, {13604, 4}, {13608, 4}, {13612, 4}, {13616, 4}, {13620, 4}, {13624, 4}, {13628, 4}, {13632, 4}, {13636, 4}, {13640, 4}, {13644, 4}, {13648, 4}, {13652, 4}, {13656, 4}, {13660, 4}, {13664, 4}, {13668, 4}, {13672, 4}, {13676, 4}, {13680, 4}, {13684, 4}, {13688, 4}, {13692, 4}, {13696, 4}, {13700, 4}, {13704, 4}, {13708, 4}, {13712, 4}, {13716, 4}, {13720, 4}, {13724, 4}, {13728, 4}, {13732, 4}, {13736, 4}, {13740, 4}, {13744, 4}, {13748, 4}, {13752, 4}, {13756, 4}, {13760, 4}, {13764, 4}, {13768, 4}, {13772, 4}, {13776, 4}, {13780, 4}, {13784, 4}, {13788, 4}, {13792, 4}, {13796, 4}, {13800, 4}, {13804, 4}, {13808, 4}, {13812, 4}, {13816, 4}, {13820, 4}, {13824, 4}, {13828, 4}, {13832, 4}, {13836, 4}, {13840, 4}, {13844, 4}, {13848, 4}, {13852, 4}, {13856, 4}, {13860, 4}, {13864, 4}, {13868, 4}, {13872, 4}, {13876, 4}, {13880, 4}, {13884, 4}, {13888, 4}, {13892, 4}, {13896, 4}, {13900, 4}, {13904, 4}, {13908, 4}, {13912, 4}, {13916, 4}, {13920, 4}, {13924, 4}, {13928, 4}, {13932, 4}, {13936, 4}, {13940, 4}, {13944, 4}, {13948, 4}, {13952, 4}, {13956, 4}, {13960, 4}, {13964, 4}, {13968, 4}, {13972, 4}, {13976, 4}, {13980, 4}, {13984, 4}, {13988, 4}, {13992, 4}, {13996, 4}, {14000, 4}, {14004, 4}, {14008, 4}, {14012, 4}, {14016, 4}, {14020, 4}, {14024, 4}, {14028, 4}, {14032, 4}, {14036, 4}, {14040, 4}, {14044, 4}, {14048, 4}, {14052, 4}, {14056, 4}, {14060, 4}, {14064, 4}, {14068, 4}, {14072, 4}, {14076, 4}, {14080, 4}, {14084, 4}, {14088, 4}, {14092, 4}, {14096, 4}, {14100, 4}, {14104, 4}, {14108, 4}, {14112, 4}, {14116, 4}, {14120, 4}, {14124, 4}, {14128, 4}, {14132, 4}, {14136, 4}, {14140, 4}, {14144, 4}, {14148, 4}, {14152, 4}, {14156, 4}, {14160, 4}, {14164, 4}, {14168, 4}, {14172, 4}, {14176, 4}, {14180, 4}, {14184, 4}, {14188, 4}, {14192, 4}, {14196, 4}, {14200, 4}, {14204, 4}, {14208, 4}, {14212, 4}, {14216, 4}, {14220, 4}, {14224, 4}, {14228, 4}, {14232, 4}, {14236, 4}, {14240, 4}, {14244, 4}, {14248, 4}, {14252, 4}, {14256, 4}, {14260, 4}, {14264, 4}, {14268, 4}, {14272, 4}, {14276, 4}, {14280, 4}, {14284, 4}, {14288, 4}, {14292, 4}, {14296, 4}, {14300, 4}, {14304, 4}, {14308, 4}, {14312, 4}, {14316, 4}, {14320, 4}, {14324, 4}, {14328, 4}, {14332, 4}, {14336, 4}, {14340, 4}, {14344, 4}, {14348, 4}, {14352, 4}, {14356, 4}, {14360, 4}, {14364, 4}, {14368, 4}, {14372, 4}, {14376, 4}, {14380, 4}, {14384, 4}, {14388, 4}, {14392, 4}, {14396, 4}, {14400, 4}, {14404, 4}, {14408, 4}, {14412, 4}, {14416, 4}, {14420, 4}, {14424, 4}, {14428, 4}, {14432, 4}, {14436, 4}, {14440, 4}, {14444, 4}, {14448, 4}, {14452, 4}, {14456, 4}, {14460, 4}, {14464, 4}, {14468, 4}, {14472, 4}, {14476, 4}, {14480, 4}, {14484, 4}, {14488, 4}, {14492, 4}, {14496, 4}, {14500, 4}, {14504, 4}, {14508, 4}, {14512, 4}, {14516, 4}, {14520, 4}, {14524, 4}, {14528, 4}, {14532, 4}, {14536, 4}, {14540, 4}, {14544, 4}, {14548, 4}, {14552, 4}, {14556, 4}, {14560, 4}, {14564, 4}, {14568, 4}, {14572, 4}, {14576, 4}, {14580, 4}, {14584, 4}, {14588, 4}, {14592, 4}, {14596, 4}, {14600, 4}, {14604, 4}, {14608, 4}, {14612, 4}, {14616, 4}, {14620, 4}, {14624, 4}, {14628, 4}, {14632, 4}, {14636, 4}, {14640, 4}, {14644, 4}, {14648, 4}, {14652, 4}, {14656, 4}, {14660, 4}, {14664, 4}, {14668, 4}, {14672, 4}, {14676, 4}, {14680, 4}, {14684, 4}, {14688, 4}, {14692, 4}, {14696, 4}, {14700, 4}, {14704, 4}, {14708, 4}, {14712, 4}, {14716, 4}, {14720, 4}, {14724, 4}, {14728, 4}, {14732, 4}, {14736, 4}, {14740, 4}, {14744, 4}, {14748, 4}, {14752, 4}, {14756, 4}, {14760, 4}, {14764, 4}, {14768, 4}, {14772, 4}, {14776, 4}, {14780, 4}, {14784, 4}, {14788, 4}, {14792, 4}, {14796, 4}, {14800, 4}, {14804, 4}, {14808, 4}, {14812, 4}, {14816, 4}, {14820, 4}, {14824, 4}, {14828, 4}, {14832, 4}, {14836, 4}, {14840, 4}, {14844, 4}, {14848, 4}, {14852, 4}, {14856, 4}, {14860, 4}, {14864, 4}, {14868, 4}, {14872, 4}, {14876, 4}, {14880, 4}, {14884, 4}, {14888, 4}, {14892, 4}, {14896, 4}, {14900, 4}, {14904, 4}, {14908, 4}, {14912, 4}, {14916, 4}, {14920, 4}, {14924, 4}, {14928, 4}, {14932, 4}, {14936, 4}, {14940, 4}, {14944, 4}, {14948, 4}, {14952, 4}, {14956, 4}, {14960, 4}, {14964, 4}, {14968, 4}, {14972, 4}, {14976, 4}, {14980, 4}, {14984, 4}, {14988, 4}, {14992, 4}, {14996, 4}, {15000, 4}, {15004, 4}, {15008, 4}, {15012, 4}, {15016, 4}, {15020, 4}, {15024, 4}, {15028, 4}, {15032, 4}, {15036, 4}, {15040, 4}, {15044, 4}, {15048, 4}, {15052, 4}, {15056, 4}, {15060, 4}, {15064, 4}, {15068, 4}, {15072, 4}, {15076, 4}, {15080, 4}, {15084, 4}, {15088, 4}, {15092, 4}, {15096, 4}, {15100, 4}, {15104, 4}, {15108, 4}, {15112, 4}, {15116, 4}, {15120, 4}, {15124, 4}, {15128, 4}, {15132, 4}, {15136, 4}, {15140, 4}, {15144, 4}, {15148, 4}, {15152, 4}, {15156, 4}, {15160, 4}, {15164, 4}, {15168, 4}, {15172, 4}, {15176, 4}, {15180, 4}, {15184, 4}, {15188, 4}, {15192, 4}, {15196, 4}, {15200, 4}, {15204, 4}, {15208, 4}, {15212, 4}, {15216, 4}, {15220, 4}, {15224, 4}, {15228, 4}, {15232, 4}, {15236, 4}, {15240, 4}, {15244, 4}, {15248, 4}, {15252, 4}, {15256, 4}, {15260, 4}, {15264, 4}, {15268, 4}, {15272, 4}, {15276, 4}, {15280, 4}, {15284, 4}, {15288, 4}, {15292, 4}, {15296, 4}, {15300, 4}, {15304, 4}, {15308, 4}, {15312, 4}, {15316, 4}, {15320, 4}, {15324, 4}, {15328, 4}, {15332, 4}, {15336, 4}, {15340, 4}, {15344, 4}, {15348, 4}, {15352, 4}, {15356, 4}, {15360, 4}, {15364, 4}, {15368, 4}, {15372, 4}, {15376, 4}, {15380, 4}, {15384, 4}, {15388, 4}, {15392, 4}, {15396, 4}, {15400, 4}, {15404, 4}, {15408, 4}, {15412, 4}, {15416, 4}, {15420, 4}, {15424, 4}, {15428, 4}, {15432, 4}, {15436, 4}, {15440, 4}, {15444, 4}, {15448, 4}, {15452, 4}, {15456, 4}, {15460, 4}, {15464, 4}, {15468, 4}, {15472, 4}, {15476, 4}, {15480, 4}, {15484, 4}, {15488, 4}, {15492, 4}, {15496, 4}, {15500, 4}, {15504, 4}, {15508, 4}, {15512, 4}, {15516, 4}, {15520, 4}, {15524, 4}, {15528, 4}, {15532, 4}, {15536, 4}, {15540, 4}, {15544, 4}, {15548, 4}, {15552, 4}, {15556, 4}, {15560, 4}, {15564, 4}, {15568, 4}, {15572, 4}, {15576, 4}, {15580, 4}, {15584, 4}, {15588, 4}, {15592, 4}, {15596, 4}, {15600, 4}, {15604, 4}, {15608, 4}, {15612, 4}, {15616, 4}, {15620, 4}, {15624, 4}, {15628, 4}, {15632, 4}, {15636, 4}, {15640, 4}, {15644, 4}, {15648, 4}, {15652, 4}, {15656, 4}, {15660, 4}, {15664, 4}, {15668, 4}, {15672, 4}, {15676, 4}, {15680, 4}, {15684, 4}, {15688, 4}, {15692, 4}, {15696, 4}, {15700, 4}, {15704, 4}, {15708, 4}, {15712, 4}, {15716, 4}, {15720, 4}, {15724, 4}, {15728, 4}, {15732, 4}, {15736, 4}, {15740, 4}, {15744, 4}, {15748, 4}, {15752, 4}, {15756, 4}, {15760, 4}, {15764, 4}, {15768, 4}, {15772, 4}, {15776, 4}, {15780, 4}, {15784, 4}, {15788, 4}, {15792, 4}, {15796, 4}, {15800, 4}, {15804, 4}, {15808, 4}, {15812, 4}, {15816, 4}, {15820, 4}, {15824, 4}, {15828, 4}, {15832, 4}, {15836, 4}, {15840, 4}, {15844, 4}, {15848, 4}, {15852, 4}, {15856, 4}, {15860, 4}, {15864, 4}, {15868, 4}, {15872, 4}, {15876, 4}, {15880, 4}, {15884, 4}, {15888, 4}, {15892, 4}, {15896, 4}, {15900, 4}, {15904, 4}, {15908, 4}, {15912, 4}, {15916, 4}, {15920, 4}, {15924, 4}, {15928, 4}, {15932, 4}, {15936, 4}, {15940, 4}, {15944, 4}, {15948, 4}, {15952, 4}, {15956, 4}, {15960, 4}, {15964, 4}, {15968, 4}, {15972, 4}, {15976, 4}, {15980, 4}, {15984, 4}, {15988, 4}, {15992, 4}, {15996, 4}, {16000, 4}, {16004, 4}, {16008, 4}, {16012, 4}, {16016, 4}, {16020, 4}, {16024, 4}, {16028, 4}, {16032, 4}, {16036, 4}, {16040, 4}, {16044, 4}, {16048, 4}, {16052, 4}, {16056, 4}, {16060, 4}, {16064, 4}, {16068, 4}, {16072, 4}, {16076, 4}, {16080, 4}, {16084, 4}, {16088, 4}, {16092, 4}, {16096, 4}, {16100, 4}, {16104, 4}, {16108, 4}, {16112, 4}, {16116, 4}, {16120, 4}, {16124, 4}, {16128, 4}, {16132, 4}, {16136, 4}, {16140, 4}, {16144, 4}, {16148, 4}, {16152, 4}, {16156, 4}, {16160, 4}, {16164, 4}, {16168, 4}, {16172, 4}, {16176, 4}, {16180, 4}, {16184, 4}, {16188, 4}, {16192, 4}, {16196, 4}, {16200, 4}, {16204, 4}, {16208, 4}, {16212, 4}, {16216, 4}, {16220, 4}, {16224, 4}, {16228, 4}, {16232, 4}, {16236, 4}, {16240, 4}, {16244, 4}, {16248, 4}, {16252, 4}, {16256, 4}, {16260, 4}, {16264, 4}, {16268, 4}, {16272, 4}, {16276, 4}, {16280, 4}, {16284, 4}, {16288, 4}, {16292, 4}, {16296, 4}, {16300, 4}, {16304, 4}, {16308, 4}, {16312, 4}, {16316, 4}, {16320, 4}, {16324, 4}, {16328, 4}, {16332, 4}, {16336, 4}, {16340, 4}, {16344, 4}, {16348, 4}, {16352, 4}, {16356, 4}, {16360, 4}, {16364, 4}, {16368, 4}, {16372, 4}, {16376, 4}, {16380, 4}, {16384, 4}, {16388, 4}, {16392, 4}, {16396, 4}, {16400, 4}, {16404, 4}, {16408, 4}, {16412, 4}, {16416, 4}, {16420, 4}, {16424, 4}, {16428, 4}, {16432, 4}, {16436, 4}, {16440, 4}, {16444, 4}, {16448, 4}, {16452, 4}, {16456, 4}, {16460, 4}, {16464, 4}, {16468, 4}, {16472, 4}, {16476, 4}, {16480, 4}, {16484, 4}, {16488, 4}, {16492, 4}, {16496, 4}, {16500, 4}, {16504, 4}, {16508, 4}, {16512, 4}, {16516, 4}, {16520, 4}, {16524, 4}, {16528, 4}, {16532, 4}, {16536, 4}, {16540, 4}, {16544, 4}, {16548, 4}, {16552, 4}, {16556, 4}, {16560, 4}, {16564, 4}, {16568, 4}, {16572, 4}, {16576, 4}, {16580, 4}, {16584, 4}, {16588, 4}, {16592, 4}, {16596, 4}, {16600, 4}, {16604, 4}, {16608, 4}, {16612, 4}, {16616, 4}, {16620, 4}, {16624, 4}, {16628, 4}, {16632, 4}, {16636, 4}, {16640, 4}, {16644, 4}, {16648, 4}, {16652, 4}, {16656, 4}, {16660, 4}, {16664, 4}, {16668, 4}, {16672, 4}, {16676, 4}, {16680, 4}, {16684, 4}, {16688, 4}, {16692, 4}, {16696, 4}, {16700, 4}, {16704, 4}, {16708, 4}, {16712, 4}, {16716, 4}, {16720, 4}, {16724, 4}, {16728, 4}, {16732, 4}, {16736, 4}, {16740, 4}, {16744, 4}, {16748, 4}, {16752, 4}, {16756, 4}, {16760, 4}, {16764, 4}, {16768, 4}, {16772, 4}, {16776, 4}, {16780, 4}, {16784, 4}, {16788, 4}, {16792, 4}, {16796, 4}, {16800, 4}, {16804, 4}, {16808, 4}, {16812, 4}, {16816, 4}, {16820, 4}, {16824, 4}, {16828, 4}, {16832, 4}, {16836, 4}, {16840, 4}, {16844, 4}, {16848, 4}, {16852, 4}, {16856, 4}, {16860, 4}, {16864, 4}, {16868, 4}, {16872, 4}, {16876, 4}, {16880, 4}, {16884, 4}, {16888, 4}, {16892, 4}, {16896, 4}, {16900, 4}, {16904, 4}, {16908, 4}, {16912, 4}, {16916, 4}, {16920, 4}, {16924, 4}, {16928, 4}, {16932, 4}, {16936, 4}, {16940, 4}, {16944, 4}, {16948, 4}, {16952, 4}, {16956, 4}, {16960, 4}, {16964, 4}, {16968, 4}, {16972, 4}, {16976, 4}, {16980, 4}, {16984, 4}, {16988, 4}, {16992, 4}, {16996, 4}, {17000, 4}, {17004, 4}, {17008, 4}, {17012, 4}, {17016, 4}, {17020, 4}, {17024, 4}, {17028, 4}, {17032, 4}, {17036, 4}, {17040, 4}, {17044, 4}, {17048, 4}, {17052, 4}, {17056, 4}, {17060, 4}, {17064, 4}, {17068, 4}, {17072, 4}, {17076, 4}, {17080, 4}, {17084, 4}, {17088, 4}, {17092, 4}, {17096, 4}, {17100, 4}, {17104, 4}, {17108, 4}, {17112, 4}, {17116, 4}, {17120, 4}, {17124, 4}, {17128, 4}, {17132, 4}, {17136, 4}, {17140, 4}, {17144, 4}, {17148, 4}, {17152, 4}, {17156, 4}, {17160, 4}, {17164, 4}, {17168, 4}, {17172, 4}, {17176, 4}, {17180, 4}, {17184, 4}, {17188, 4}, {17192, 4}, {17196, 4}, {17200, 4}, {17204, 4}, {17208, 4}, {17212, 4}, {17216, 4}, {17220, 4}, {17224, 4}, {17228, 4}, {17232, 4}, {17236, 4}, {17240, 4}, {17244, 4}, {17248, 4}, {17252, 4}, {17256, 4}, {17260, 4}, {17264, 4}, {17268, 4}, {17272, 4}, {17276, 4}, {17280, 4}, {17284, 4}, {17288, 4}, {17292, 4}, {17296, 4}, {17300, 4}, {17304, 4}, {17308, 4}, {17312, 4}, {17316, 4}, {17320, 4}, {17324, 4}, {17328, 4}, {17332, 4}, {17336, 4}, {17340, 4}, {17344, 4}, {17348, 4}, {17352, 4}, {17356, 4}, {17360, 4}, {17364, 4}, {17368, 4}, {17372, 4}, {17376, 4}, {17380, 4}, {17384, 4}, {17388, 4}, {17392, 4}, {17396, 4}, {17400, 4}, {17404, 4}, {17408, 4}, {17412, 4}, {17416, 4}, {17420, 4}, {17424, 4}, {17428, 4}, {17432, 4}, {17436, 4}, {17440, 4}, {17444, 4}, {17448, 4}, {17452, 4}, {17456, 4}, {17460, 4}, {17464, 4}, {17468, 4}, {17472, 4}, {17476, 4}, {17480, 4}, {17484, 4}, {17488, 4}, {17492, 4}, {17496, 4}, {17500, 4}, {17504, 4}, {17508, 4}, {17512, 4}, {17516, 4}, {17520, 4}, {17524, 4}, {17528, 4}, {17532, 4}, {17536, 4}, {17540, 4}, {17544, 4}, {17548, 4}, {17552, 4}, {17556, 4}, {17560, 4}, {17564, 4}, {17568, 4}, {17572, 4}, {17576, 4}, {17580, 4}, {17584, 4}, {17588, 4}, {17592, 4}, {17596, 4}, {17600, 4}, {17604, 4}, {17608, 4}, {17612, 4}, {17616, 4}, {17620, 4}, {17624, 4}, {17628, 4}, {17632, 4}, {17636, 4}, {17640, 4}, {17644, 4}, {17648, 4}, {17652, 4}, {17656, 4}, {17660, 4}, {17664, 4}, {17668, 4}, {17672, 4}, {17676, 4}, {17680, 4}, {17684, 4}, {17688, 4}, {17692, 4}, {17696, 4}, {17700, 4}, {17704, 4}, {17708, 4}, {17712, 4}, {17716, 4}, {17720, 4}, {17724, 4}, {17728, 4}, {17732, 4}, {17736, 4}, {17740, 4}, {17744, 4}, {17748, 4}, {17752, 4}, {17756, 4}, {17760, 4}, {17764, 4}, {17768, 4}, {17772, 4}, {17776, 4}, {17780, 4}, {17784, 4}, {17788, 4}, {17792, 4}, {17796, 4}, {17800, 4}, {17804, 4}, {17808, 4}, {17812, 4}, {17816, 4}, {17820, 4}, {17824, 4}, {17828, 4}, {17832, 4}, {17836, 4}, {17840, 4}, {17844, 4}, {17848, 4}, {17852, 4}, {17856, 4}, {17860, 4}, {17864, 4}, {17868, 4}, {17872, 4}, {17876, 4}, {17880, 4}, {17884, 4}, {17888, 4}, {17892, 4}, {17896, 4}, {17900, 4}, {17904, 4}, {17908, 4}, {17912, 4}, {17916, 4}, {17920, 4}, {17924, 4}, {17928, 4}, {17932, 4}, {17936, 4}, {17940, 4}, {17944, 4}, {17948, 4}, {17952, 4}, {17956, 4}, {17960, 4}, {17964, 4}, {17968, 4}, {17972, 4}, {17976, 4}, {17980, 4}, {17984, 4}, {17988, 4}, {17992, 4}, {17996, 4}, {18000, 4}, {18004, 4}, {18008, 4}, {18012, 4}, {18016, 4}, {18020, 4}, {18024, 4}, {18028, 4}, {18032, 4}, {18036, 4}, {18040, 4}, {18044, 4}, {18048, 4}, {18052, 4}, {18056, 4}, {18060, 4}, {18064, 4}, {18068, 4}, {18072, 4}, {18076, 4}, {18080, 4}, {18084, 4}, {18088, 4}, {18092, 4}, {18096, 4}, {18100, 4}, {18104, 4}, {18108, 4}, {18112, 4}, {18116, 4}, {18120, 4}, {18124, 4}, {18128, 4}, {18132, 4}, {18136, 4}, {18140, 4}, {18144, 4}, {18148, 4}, {18152, 4}, {18156, 4}, {18160, 4}, {18164, 4}, {18168, 4}, {18172, 4}, {18176, 4}, {18180, 4}, {18184, 4}, {18188, 4}, {18192, 4}, {18196, 4}, {18200, 4}, {18204, 4}, {18208, 4}, {18212, 4}, {18216, 4}, {18220, 4}, {18224, 4}, {18228, 4}, {18232, 4}, {18236, 4}, {18240, 4}, {18244, 4}, {18248, 4}, {18252, 4}, {18256, 4}, {18260, 4}, {18264, 4}, {18268, 4}, {18272, 4}, {18276, 4}, {18280, 4}, {18284, 4}, {18288, 4}, {18292, 4}, {18296, 4}, {18300, 4}, {18304, 4}, {18308, 4}, {18312, 4}, {18316, 4}, {18320, 4}, {18324, 4}, {18328, 4}, {18332, 4}, {18336, 4}, {18340, 4}, {18344, 4}, {18348, 4}, {18352, 4}, {18356, 4}, {18360, 4}, {18364, 4}, {18368, 4}, {18372, 4}, {18376, 4}, {18380, 4}, {18384, 4}, {18388, 4}, {18392, 4}, {18396, 4}, {18400, 4}, {18404, 4}, {18408, 4}, {18412, 4}, {18416, 4}, {18420, 4}, {18424, 4}, {18428, 4}, {18432, 4}, {18436, 4}, {18440, 4}, {18444, 4}, {18448, 4}, {18452, 4}, {18456, 4}, {18460, 4}, {18464, 4}, {18468, 4}, {18472, 4}, {18476, 4}, {18480, 4}, {18484, 4}, {18488, 4}, {18492, 4}, {18496, 4}, {18500, 4}, {18504, 4}, {18508, 4}, {18512, 4}, {18516, 4}, {18520, 4}, {18524, 4}, {18528, 4}, {18532, 4}, {18536, 4}, {18540, 4}, {18544, 4}, {18548, 4}, {18552, 4}, {18556, 4}, {18560, 4}, {18564, 4}, {18568, 4}, {18572, 4}, {18576, 4}, {18580, 4}, {18584, 4}, {18588, 4}, {18592, 4}, {18596, 4}, {18600, 4}, {18604, 4}, {18608, 4}, {18612, 4}, {18616, 4}, {18620, 4}, {18624, 4}, {18628, 4}, {18632, 4}, {18636, 4}, {18640, 4}, {18644, 4}, {18648, 4}, {18652, 4}, {18656, 4}, {18660, 4}, {18664, 4}, {18668, 4}, {18672, 4}, {18676, 4}, {18680, 4}, {18684, 4}, {18688, 4}, {18692, 4}, {18696, 4}, {18700, 4}, {18704, 4}, {18708, 4}, {18712, 4}, {18716, 4}, {18720, 4}, {18724, 4}, {18728, 4}, {18732, 4}, {18736, 4}, {18740, 4}, {18744, 4}, {18748, 4}, {18752, 4}, {18756, 4}, {18760, 4}, {18764, 4}, {18768, 4}, {18772, 4}, {18776, 4}, {18780, 4}, {18784, 4}, {18788, 4}, {18792, 4}, {18796, 4}, {18800, 4}, {18804, 4}, {18808, 4}, {18812, 4}, {18816, 4}, {18820, 4}, {18824, 4}, {18828, 4}, {18832, 4}, {18836, 4}, {18840, 4}, {18844, 4}, {18848, 4}, {18852, 4}, {18856, 4}, {18860, 4}, {18864, 4}, {18868, 4}, {18872, 4}, {18876, 4}, {18880, 4}, {18884, 4}, {18888, 4}, {18892, 4}, {18896, 4}, {18900, 4}, {18904, 4}, {18908, 4}, {18912, 4}, {18916, 4}, {18920, 4}, {18924, 4}, {18928, 4}, {18932, 4}, {18936, 4}, {18940, 4}, {18944, 4}, {18948, 4}, {18952, 4}, {18956, 4}, {18960, 4}, {18964, 4}, {18968, 4}, {18972, 4}, {18976, 4}, {18980, 4}, {18984, 4}, {18988, 4}, {18992, 4}, {18996, 4}, {19000, 4}, {19004, 4}, {19008, 4}, {19012, 4}, {19016, 4}, {19020, 4}, {19024, 4}, {19028, 4}, {19032, 4}, {19036, 4}, {19040, 4}, {19044, 4}, {19048, 4}, {19052, 4}, {19056, 4}, {19060, 4}, {19064, 4}, {19068, 4}, {19072, 4}, {19076, 4}, {19080, 4}, {19084, 4}, {19088, 4}, {19092, 4}, {19096, 4}, {19100, 4}, {19104, 4}, {19108, 4}, {19112, 4}, {19116, 4}, {19120, 4}, {19124, 4}, {19128, 4}, {19132, 4}, {19136, 4}, {19140, 4}, {19144, 4}, {19148, 4}, {19152, 4}, {19156, 4}, {19160, 4}, {19164, 4}, {19168, 4}, {19172, 4}, {19176, 4}, {19180, 4}, {19184, 4}, {19188, 4}, {19192, 4}, {19196, 4}, {19200, 4}, {19204, 4}, {19208, 4}, {19212, 4}, {19216, 4}, {19220, 4}, {19224, 4}, {19228, 4}, {19232, 4}, {19236, 4}, {19240, 4}, {19244, 4}, {19248, 4}, {19252, 4}, {19256, 4}, {19260, 4}, {19264, 4}, {19268, 4}, {19272, 4}, {19276, 4}, {19280, 4}, {19284, 4}, {19288, 4}, {19292, 4}, {19296, 4}, {19300, 4}, {19304, 4}, {19308, 4}, {19312, 4}, {19316, 4}, {19320, 4}, {19324, 4}, {19328, 4}, {19332, 4}, {19336, 4}, {19340, 4}, {19344, 4}, {19348, 4}, {19352, 4}, {19356, 4}, {19360, 4}, {19364, 4}, {19368, 4}, {19372, 4}, {19376, 4}, {19380, 4}, {19384, 4}, {19388, 4}, {19392, 4}, {19396, 4}, {19400, 4}, {19404, 4}, {19408, 4}, {19412, 4}, {19416, 4}, {19420, 4}, {19424, 4}, {19428, 4}, {19432, 4}, {19436, 4}, {19440, 4}, {19444, 4}, {19448, 4}, {19452, 4}, {19456, 4}, {19460, 4}, {19464, 4}, {19468, 4}, {19472, 4}, {19476, 4}, {19480, 4}, {19484, 4}, {19488, 4}, {19492, 4}, {19496, 4}, {19500, 4}, {19504, 4}, {19508, 4}, {19512, 4}, {19516, 4}, {19520, 4}, {19524, 4}, {19528, 4}, {19532, 4}, {19536, 4}, {19540, 4}, {19544, 4}, {19548, 4}, {19552, 4}, {19556, 4}, {19560, 4}, {19564, 4}, {19568, 4}, {19572, 4}, {19576, 4}, {19580, 4}, {19584, 4}, {19588, 4}, {19592, 4}, {19596, 4}, {19600, 4}, {19604, 4}, {19608, 4}, {19612, 4}, {19616, 4}, {19620, 4}, {19624, 4}, {19628, 4}, {19632, 4}, {19636, 4}, {19640, 4}, {19644, 4}, {19648, 4}, {19652, 4}, {19656, 4}, {19660, 4}, {19664, 4}, {19668, 4}, {19672, 4}, {19676, 4}, {19680, 4}, {19684, 4}, {19688, 4}, {19692, 4}, {19696, 4}, {19700, 4}, {19704, 4}, {19708, 4}, {19712, 4}, {19716, 4}, {19720, 4}, {19724, 4}, {19728, 4}, {19732, 4}, {19736, 4}, {19740, 4}, {19744, 4}, {19748, 4}, {19752, 4}, {19756, 4}, {19760, 4}, {19764, 4}, {19768, 4}, {19772, 4}, {19776, 4}, {19780, 4}, {19784, 4}, {19788, 4}, {19792, 4}, {19796, 4}, {19800, 4}, {19804, 4}, {19808, 4}, {19812, 4}, {19816, 4}, {19820, 4}, {19824, 4}, {19828, 4}, {19832, 4}, {19836, 4}, {19840, 4}, {19844, 4}, {19848, 4}, {19852, 4}, {19856, 4}, {19860, 4}, {19864, 4}, {19868, 4}, {19872, 4}, {19876, 4}, {19880, 4}, {19884, 4}, {19888, 4}, {19892, 4}, {19896, 4}, {19900, 4}, {19904, 4}, {19908, 4}, {19912, 4}, {19916, 4}, {19920, 4}, {19924, 4}, {19928, 4}, {19932, 4}, {19936, 4}, {19940, 4}, {19944, 4}, {19948, 4}, {19952, 4}, {19956, 4}, {19960, 4}, {19964, 4}, {19968, 4}, {19972, 4}, {19976, 4}, {19980, 4}, {19984, 4}, {19988, 4}, {19992, 4}, {19996, 4}, {20000, 4}, {20004, 4}, {20008, 4}, {20012, 4}, {20016, 4}, {20020, 4}, {20024, 4}, {20028, 4}, {20032, 4}, {20036, 4}, {20040, 4}, {20044, 4}, {20048, 4}, {20052, 4}, {20056, 4}, {20060, 4}, {20064, 4}, {20068, 4}, {20072, 4}, {20076, 4}, {20080, 4}, {20084, 4}, {20088, 4}, {20092, 4}, {20096, 4}, {20100, 4}, {20104, 4}, {20108, 4}, {20112, 4}, {20116, 4}, {20120, 4}, {20124, 4}, {20128, 4}, {20132, 4}, {20136, 4}, {20140, 4}, {20144, 4}, {20148, 4}, {20152, 4}, {20156, 4}, {20160, 4}, {20164, 4}, {20168, 4}, {20172, 4}, {20176, 4}, {20180, 4}, {20184, 4}, {20188, 4}, {20192, 4}, {20196, 4}, {20200, 4}, {20204, 4}, {20208, 4}, {20212, 4}, {20216, 4}, {20220, 4}, {20224, 4}, {20228, 4}, {20232, 4}, {20236, 4}, {20240, 4}, {20244, 4}, {20248, 4}, {20252, 4}, {20256, 4}, {20260, 4}, {20264, 4}, {20268, 4}, {20272, 4}, {20276, 4}, {20280, 4}, {20284, 4}, {20288, 4}, {20292, 4}, {20296, 4}, {20300, 4}, {20304, 4}, {20308, 4}, {20312, 4}, {20316, 4}, {20320, 4}, {20324, 4}, {20328, 4}, {20332, 4}, {20336, 4}, {20340, 4}, {20344, 4}, {20348, 4}, {20352, 4}, {20356, 4}, {20360, 4}, {20364, 4}, {20368, 4}, {20372, 4}, {20376, 4}, {20380, 4}, {20384, 4}, {20388, 4}, {20392, 4}, {20396, 4}, {20400, 4}, {20404, 4}, {20408, 4}, {20412, 4}, {20416, 4}, {20420, 4}, {20424, 4}, {20428, 4}, {20432, 4}, {20436, 4}, {20440, 4}, {20444, 4}, {20448, 4}, {20452, 4}, {20456, 4}, {20460, 4}, {20464, 4}, {20468, 4}, {20472, 4}, {20476, 4}, {20480, 4}, {20484, 4}, {20488, 4}, {20492, 4}, {20496, 4}, {20500, 4}, {20504, 4}, {20508, 4}, {20512, 4}, {20516, 4}, {20520, 4}, {20524, 4}, {20528, 4}, {20532, 4}, {20536, 4}, {20540, 4}, {20544, 4}, {20548, 4}, {20552, 4}, {20556, 4}, {20560, 4}, {20564, 4}, {20568, 4}, {20572, 4}, {20576, 4}, {20580, 4}, {20584, 4}, {20588, 4}, {20592, 4}, {20596, 4}, {20600, 4}, {20604, 4}, {20608, 4}, {20612, 4}, {20616, 4}, {20620, 4}, {20624, 4}, {20628, 4}, {20632, 4}, {20636, 4}, {20640, 4}, {20644, 4}, {20648, 4}, {20652, 4}, {20656, 4}, {20660, 4}, {20664, 4}, {20668, 4}, {20672, 4}, {20676, 4}, {20680, 4}, {20684, 4}, {20688, 4}, {20692, 4}, {20696, 4}, {20700, 4}, {20704, 4}, {20708, 4}, {20712, 4}, {20716, 4}, {20720, 4}, {20724, 4}, {20728, 4}, {20732, 4}, {20736, 4}, {20740, 4}, {20744, 4}, {20748, 4}, {20752, 4}, {20756, 4}, {20760, 4}, {20764, 4}, {20768, 4}, {20772, 4}, {20776, 4}, {20780, 4}, {20784, 4}, {20788, 4}, {20792, 4}, {20796, 4}, {20800, 4}, {20804, 4}, {20808, 4}, {20812, 4}, {20816, 4}, {20820, 4}, {20824, 4}, {20828, 4}, {20832, 4}, {20836, 4}, {20840, 4}, {20844, 4}, {20848, 4}, {20852, 4}, {20856, 4}, {20860, 4}, {20864, 4}, {20868, 4}, {20872, 4}, {20876, 4}, {20880, 4}, {20884, 4}, {20888, 4}, {20892, 4}, {20896, 4}, {20900, 4}, {20904, 4}, {20908, 4}, {20912, 4}, {20916, 4}, {20920, 4}, {20924, 4}, {20928, 4}, {20932, 4}, {20936, 4}, {20940, 4}, {20944, 4}, {20948, 4}, {20952, 4}, {20956, 4}, {20960, 4}, {20964, 4}, {20968, 4}, {20972, 4}, {20976, 4}, {20980, 4}, {20984, 4}, {20988, 4}, {20992, 4}, {20996, 4}, {21000, 4}, {21004, 4}, {21008, 4}, {21012, 4}, {21016, 4}, {21020, 4}, {21024, 4}, {21028, 4}, {21032, 4}, {21036, 4}, {21040, 4}, {21044, 4}, {21048, 4}, {21052, 4}, {21056, 4}, {21060, 4}, {21064, 4}, {21068, 4}, {21072, 4}, {21076, 4}, {21080, 4}, {21084, 4}, {21088, 4}, {21092, 4}, {21096, 4}, {21100, 4}, {21104, 4}, {21108, 4}, {21112, 4}, {21116, 4}, {21120, 4}, {21124, 4}, {21128, 4}, {21132, 4}, {21136, 4}, {21140, 4}, {21144, 4}, {21148, 4}, {21152, 4}, {21156, 4}, {21160, 4}, {21164, 4}, {21168, 4}, {21172, 4}, {21176, 4}, {21180, 4}, {21184, 4}, {21188, 4}, {21192, 4}, {21196, 4}, {21200, 4}, {21204, 4}, {21208, 4}, {21212, 4}, {21216, 4}, {21220, 4}, {21224, 4}, {21228, 4}, {21232, 4}, {21236, 4}, {21240, 4}, {21244, 4}, {21248, 4}, {21252, 4}, {21256, 4}, {21260, 4}, {21264, 4}, {21268, 4}, {21272, 4}, {21276, 4}, {21280, 4}, {21284, 4}, {21288, 4}, {21292, 4}, {21296, 4}, {21300, 4}, {21304, 4}, {21308, 4}, {21312, 4}, {21316, 4}, {21320, 4}, {21324, 4}, {21328, 4}, {21332, 4}, {21336, 4}, {21340, 4}, {21344, 4}, {21348, 4}, {21352, 4}, {21356, 4}, {21360, 4}, {21364, 4}, {21368, 4}, {21372, 4}, {21376, 4}, {21380, 4}, {21384, 4}, {21388, 4}, {21392, 4}, {21396, 4}, {21400, 4}, {21404, 4}, {21408, 4}, {21412, 4}, {21416, 4}, {21420, 4}, {21424, 4}, {21428, 4}, {21432, 4}, {21436, 4}, {21440, 4}, {21444, 4}, {21448, 4}, {21452, 4}, {21456, 4}, {21460, 4}, {21464, 4}, {21468, 4}, {21472, 4}, {21476, 4}, {21480, 4}, {21484, 4}, {21488, 4}, {21492, 4}, {21496, 4}, {21500, 4}, {21504, 4}, {21508, 4}, {21512, 4}, {21516, 4}, {21520, 4}, {21524, 4}, {21528, 4}, {21532, 4}, {21536, 4}, {21540, 4}, {21544, 4}, {21548, 4}, {21552, 4}, {21556, 4}, {21560, 4}, {21564, 4}, {21568, 4}, {21572, 4}, {21576, 4}, {21580, 4}, {21584, 4}, {21588, 4}, {21592, 4}, {21596, 4}, {21600, 4}, {21604, 4}, {21608, 4}, {21612, 4}, {21616, 4}, {21620, 4}, {21624, 4}, {21628, 4}, {21632, 4}, {21636, 4}, {21640, 4}, {21644, 4}, {21648, 4}, {21652, 4}, {21656, 4}, {21660, 4}, {21664, 4}, {21668, 4}, {21672, 4}, {21676, 4}, {21680, 4}, {21684, 4}, {21688, 4}, {21692, 4}, {21696, 4}, {21700, 4}, {21704, 4}, {21708, 4}, {21712, 4}, {21716, 4}, {21720, 4}, {21724, 4}, {21728, 4}, {21732, 4}, {21736, 4}, {21740, 4}, {21744, 4}, {21748, 4}, {21752, 4}, {21756, 4}, {21760, 4}, {21764, 4}, {21768, 4}, {21772, 4}, {21776, 4}, {21780, 4}, {21784, 4}, {21788, 4}, {21792, 4}, {21796, 4}, {21800, 4}, {21804, 4}, {21808, 4}, {21812, 4}, {21816, 4}, {21820, 4}, {21824, 4}, {21828, 4}, {21832, 4}, {21836, 4}, {21840, 4}, {21844, 4}, {21848, 4}, {21852, 4}, {21856, 4}, {21860, 4}, {21864, 4}, {21868, 4}, {21872, 4}, {21876, 4}, {21880, 4}, {21884, 4}, {21888, 4}, {21892, 4}, {21896, 4}, {21900, 4}, {21904, 4}, {21908, 4}, {21912, 4}, {21916, 4}, {21920, 4}, {21924, 4}, {21928, 4}, {21932, 4}, {21936, 4}, {21940, 4}, {21944, 4}, {21948, 4}, {21952, 4}, {21956, 4}, {21960, 4}, {21964, 4}, {21968, 4}, {21972, 4}, {21976, 4}, {21980, 4}, {21984, 4}, {21988, 4}, {21992, 4}, {21996, 4}, {22000, 4}, {22004, 4}, {22008, 4}, {22012, 4}, {22016, 4}, {22020, 4}, {22024, 4}, {22028, 4}, {22032, 4}, {22036, 4}, {22040, 4}, {22044, 4}, {22048, 4}, {22052, 4}, {22056, 4}, {22060, 4}, {22064, 4}, {22068, 4}, {22072, 4}, {22076, 4}, {22080, 4}, {22084, 4}, {22088, 4}, {22092, 4}, {22096, 4}, {22100, 4}, {22104, 4}, {22108, 4}, {22112, 4}, {22116, 4}, {22120, 4}, {22124, 4}, {22128, 4}, {22132, 4}, {22136, 4}, {22140, 4}, {22144, 4}, {22148, 4}, {22152, 4}, {22156, 4}, {22160, 4}, {22164, 4}, {22168, 4}, {22172, 4}, {22176, 4}, {22180, 4}, {22184, 4}, {22188, 4}, {22192, 4}, {22196, 4}, {22200, 4}, {22204, 4}, {22208, 4}, {22212, 4}, {22216, 4}, {22220, 4}, {22224, 4}, {22228, 4}, {22232, 4}, {22236, 4}, {22240, 4}, {22244, 4}, {22248, 4}, {22252, 4}, {22256, 4}, {22260, 4}, {22264, 4}, {22268, 4}, {22272, 4}, {22276, 4}, {22280, 4}, {22284, 4}, {22288, 4}, {22292, 4}, {22296, 4}, {22300, 4}, {22304, 4}, {22308, 4}, {22312, 4}, {22316, 4}, {22320, 4}, {22324, 4}, {22328, 4}, {22332, 4}, {22336, 4}, {22340, 4}, {22344, 4}, {22348, 4}, {22352, 4}, {22356, 4}, {22360, 4}, {22364, 4}, {22368, 4}, {22372, 4}, {22376, 4}, {22380, 4}, {22384, 4}, {22388, 4}, {22392, 4}, {22396, 4}, {22400, 4}, {22404, 4}, {22408, 4}, {22412, 4}, {22416, 4}, {22420, 4}, {22424, 4}, {22428, 4}, {22432, 4}, {22436, 4}, {22440, 4}, {22444, 4}, {22448, 4}, {22452, 4}, {22456, 4}, {22460, 4}, {22464, 4}, {22468, 4}, {22472, 4}, {22476, 4}, {22480, 4}, {22484, 4}, {22488, 4}, {22492, 4}, {22496, 4}, {22500, 4}, {22504, 4}, {22508, 4}, {22512, 4}, {22516, 4}, {22520, 4}, {22524, 4}, {22528, 4}, {22532, 4}, {22536, 4}, {22540, 4}, {22544, 4}, {22548, 4}, {22552, 4}, {22556, 4}, {22560, 4}, {22564, 4}, {22568, 4}, {22572, 4}, {22576, 4}, {22580, 4}, {22584, 4}, {22588, 4}, {22592, 4}, {22596, 4}, {22600, 4}, {22604, 4}, {22608, 4}, {22612, 4}, {22616, 4}, {22620, 4}, {22624, 4}, {22628, 4}, {22632, 4}, {22636, 4}, {22640, 4}, {22644, 4}, {22648, 4}, {22652, 4}, {22656, 4}, {22660, 4}, {22664, 4}, {22668, 4}, {22672, 4}, {22676, 4}, {22680, 4}, {22684, 4}, {22688, 4}, {22692, 4}, {22696, 4}, {22700, 4}, {22704, 4}, {22708, 4}, {22712, 4}, {22716, 4}, {22720, 4}, {22724, 4}, {22728, 4}, {22732, 4}, {22736, 4}, {22740, 4}, {22744, 4}, {22748, 4}, {22752, 4}, {22756, 4}, {22760, 4}, {22764, 4}, {22768, 4}, {22772, 4}, {22776, 4}, {22780, 4}, {22784, 4}, {22788, 4}, {22792, 4}, {22796, 4}, {22800, 4}, {22804, 4}, {22808, 4}, {22812, 4}, {22816, 4}, {22820, 4}, {22824, 4}, {22828, 4}, {22832, 4}, {22836, 4}, {22840, 4}, {22844, 4}, {22848, 4}, {22852, 4}, {22856, 4}, {22860, 4}, {22864, 4}, {22868, 4}, {22872, 4}, {22876, 4}, {22880, 4}, {22884, 4}, {22888, 4}, {22892, 4}, {22896, 4}, {22900, 4}, {22904, 4}, {22908, 4}, {22912, 4}, {22916, 4}, {22920, 4}, {22924, 4}, {22928, 4}, {22932, 4}, {22936, 4}, {22940, 4}, {22944, 4}, {22948, 4}, {22952, 4}, {22956, 4}, {22960, 4}, {22964, 4}, {22968, 4}, {22972, 4}, {22976, 4}, {22980, 4}, {22984, 4}, {22988, 4}, {22992, 4}, {22996, 4}, {23000, 4}, {23004, 4}, {23008, 4}, {23012, 4}, {23016, 4}, {23020, 4}, {23024, 4}, {23028, 4}, {23032, 4}, {23036, 4}, {23040, 4}, {23044, 4}, {23048, 4}, {23052, 4}, {23056, 4}, {23060, 4}, {23064, 4}, {23068, 4}, {23072, 4}, {23076, 4}, {23080, 4}, {23084, 4}, {23088, 4}, {23092, 4}, {23096, 4}, {23100, 4}, {23104, 4}, {23108, 4}, {23112, 4}, {23116, 4}, {23120, 4}, {23124, 4}, {23128, 4}, {23132, 4}, {23136, 4}, {23140, 4}, {23144, 4}, {23148, 4}, {23152, 4}, {23156, 4}, {23160, 4}, {23164, 4}, {23168, 4}, {23172, 4}, {23176, 4}, {23180, 4}, {23184, 4}, {23188, 4}, {23192, 4}, {23196, 4}, {23200, 4}, {23204, 4}, {23208, 4}, {23212, 4}, {23216, 4}, {23220, 4}, {23224, 4}, {23228, 4}, {23232, 4}, {23236, 4}, {23240, 4}, {23244, 4}, {23248, 4}, {23252, 4}, {23256, 4}, {23260, 4}, {23264, 4}, {23268, 4}, {23272, 4}, {23276, 4}, {23280, 4}, {23284, 4}, {23288, 4}, {23292, 4}, {23296, 4}, {23300, 4}, {23304, 4}, {23308, 4}, {23312, 4}, {23316, 4}, {23320, 4}, {23324, 4}, {23328, 4}, {23332, 4}, {23336, 4}, {23340, 4}, {23344, 4}, {23348, 4}, {23352, 4}, {23356, 4}, {23360, 4}, {23364, 4}, {23368, 4}, {23372, 4}, {23376, 4}, {23380, 4}, {23384, 4}, {23388, 4}, {23392, 4}, {23396, 4}, {23400, 4}, {23404, 4}, {23408, 4}, {23412, 4}, {23416, 4}, {23420, 4}, {23424, 4}, {23428, 4}, {23432, 4}, {23436, 4}, {23440, 4}, {23444, 4}, {23448, 4}, {23452, 4}, {23456, 4}, {23460, 4}, {23464, 4}, {23468, 4}, {23472, 4}, {23476, 4}, {23480, 4}, {23484, 4}, {23488, 4}, {23492, 4}, {23496, 4}, {23500, 4}, {23504, 4}, {23508, 4}, {23512, 4}, {23516, 4}, {23520, 4}, {23524, 4}, {23528, 4}, {23532, 4}, {23536, 4}, {23540, 4}, {23544, 4}, {23548, 4}, {23552, 4}, {23556, 4}, {23560, 4}, {23564, 4}, {23568, 4}, {23572, 4}, {23576, 4}, {23580, 4}, {23584, 4}, {23588, 4}, {23592, 4}, {23596, 4}, {23600, 4}, {23604, 4}, {23608, 4}, {23612, 4}, {23616, 4}, {23620, 4}, {23624, 4}, {23628, 4}, {23632, 4}, {23636, 4}, {23640, 4}, {23644, 4}, {23648, 4}, {23652, 4}, {23656, 4}, {23660, 4}, {23664, 4}, {23668, 4}, {23672, 4}, {23676, 4}, {23680, 4}, {23684, 4}, {23688, 4}, {23692, 4}, {23696, 4}, {23700, 4}, {23704, 4}, {23708, 4}, {23712, 4}, {23716, 4}, {23720, 4}, {23724, 4}, {23728, 4}, {23732, 4}, {23736, 4}, {23740, 4}, {23744, 4}, {23748, 4}, {23752, 4}, {23756, 4}, {23760, 4}, {23764, 4}, {23768, 4}, {23772, 4}, {23776, 4}, {23780, 4}, {23784, 4}, {23788, 4}, {23792, 4}, {23796, 4}, {23800, 4}, {23804, 4}, {23808, 4}, {23812, 4}, {23816, 4}, {23820, 4}, {23824, 4}, {23828, 4}, {23832, 4}, {23836, 4}, {23840, 4}, {23844, 4}, {23848, 4}, {23852, 4}, {23856, 4}, {23860, 4}, {23864, 4}, {23868, 4}, {23872, 4}, {23876, 4}, {23880, 4}, {23884, 4}, {23888, 4}, {23892, 4}, {23896, 4}, {23900, 4}, {23904, 4}, {23908, 4}, {23912, 4}, {23916, 4}, {23920, 4}, {23924, 4}, {23928, 4}, {23932, 4}, {23936, 4}, {23940, 4}, {23944, 4}, {23948, 4}, {23952, 4}, {23956, 4}, {23960, 4}, {23964, 4}, {23968, 4}, {23972, 4}, {23976, 4}, {23980, 4}, {23984, 4}, {23988, 4}, {23992, 4}, {23996, 4}, {24000, 4}, {24004, 4}, {24008, 4}, {24012, 4}, {24016, 4}, {24020, 4}, {24024, 4}, {24028, 4}, {24032, 4}, {24036, 4}, {24040, 4}, {24044, 4}, {24048, 4}, {24052, 4}, {24056, 4}, {24060, 4}, {24064, 4}, {24068, 4}, {24072, 4}, {24076, 4}, {24080, 4}, {24084, 4}, {24088, 4}, {24092, 4}, {24096, 4}, {24100, 4}, {24104, 4}, {24108, 4}, {24112, 4}, {24116, 4}, {24120, 4}, {24124, 4}, {24128, 4}, {24132, 4}, {24136, 4}, {24140, 4}, {24144, 4}, {24148, 4}, {24152, 4}, {24156, 4}, {24160, 4}, {24164, 4}, {24168, 4}, {24172, 4}, {24176, 4}, {24180, 4}, {24184, 4}, {24188, 4}, {24192, 4}, {24196, 4}, {24200, 4}, {24204, 4}, {24208, 4}, {24212, 4}, {24216, 4}, {24220, 4}, {24224, 4}, {24228, 4}, {24232, 4}, {24236, 4}, {24240, 4}, {24244, 4}, {24248, 4}, {24252, 4}, {24256, 4}, {24260, 4}, {24264, 4}, {24268, 4}, {24272, 4}, {24276, 4}, {24280, 4}, {24284, 4}, {24288, 4}, {24292, 4}, {24296, 4}, {24300, 4}, {24304, 4}, {24308, 4}, {24312, 4}, {24316, 4}, {24320, 4}, {24324, 4}, {24328, 4}, {24332, 4}, {24336, 4}, {24340, 4}, {24344, 4}, {24348, 4}, {24352, 4}, {24356, 4}, {24360, 4}, {24364, 4}, {24368, 4}, {24372, 4}, {24376, 4}, {24380, 4}, {24384, 4}, {24388, 4}, {24392, 4}, {24396, 4}, {24400, 4}, {24404, 4}, {24408, 4}, {24412, 4}, {24416, 4}, {24420, 4}, {24424, 4}, {24428, 4}, {24432, 4}, {24436, 4}, {24440, 4}, {24444, 4}, {24448, 4}, {24452, 4}, {24456, 4}, {24460, 4}, {24464, 4}, {24468, 4}, {24472, 4}, {24476, 4}, {24480, 4}, {24484, 4}, {24488, 4}, {24492, 4}, {24496, 4}, {24500, 4}, {24504, 4}, {24508, 4}, {24512, 4}, {24516, 4}, {24520, 4}, {24524, 4}, {24528, 4}, {24532, 4}, {24536, 4}, {24540, 4}, {24544, 4}, {24548, 4}, {24552, 4}, {24556, 4}, {24560, 4}, {24564, 4}, {24568, 4}, {24572, 4}, {24576, 4}, {24580, 4}, {24584, 4}, {24588, 4}, {24592, 4}, {24596, 4}, {24600, 4}, {24604, 4}, {24608, 4}, {24612, 4}, {24616, 4}, {24620, 4}, {24624, 4}, {24628, 4}, {24632, 4}, {24636, 4}, {24640, 4}, {24644, 4}, {24648, 4}, {24652, 4}, {24656, 4}, {24660, 4}, {24664, 4}, {24668, 4}, {24672, 4}, {24676, 4}, {24680, 4}, {24684, 4}, {24688, 4}, {24692, 4}, {24696, 4}, {24700, 4}, {24704, 4}, {24708, 4}, {24712, 4}, {24716, 4}, {24720, 4}, {24724, 4}, {24728, 4}, {24732, 4}, {24736, 4}, {24740, 4}, {24744, 4}, {24748, 4}, {24752, 4}, {24756, 4}, {24760, 4}, {24764, 4}, {24768, 4}, {24772, 4}, {24776, 4}, {24780, 4}, {24784, 4}, {24788, 4}, {24792, 4}, {24796, 4}, {24800, 4}, {24804, 4}, {24808, 4}, {24812, 4}, {24816, 4}, {24820, 4}, {24824, 4}, {24828, 4}, {24832, 4}, {24836, 4}, {24840, 4}, {24844, 4}, {24848, 4}, {24852, 4}, {24856, 4}, {24860, 4}, {24864, 4}, {24868, 4}, {24872, 4}, {24876, 4}, {24880, 4}, {24884, 4}, {24888, 4}, {24892, 4}, {24896, 4}, {24900, 4}, {24904, 4}, {24908, 4}, {24912, 4}, {24916, 4}, {24920, 4}, {24924, 4}, {24928, 4}, {24932, 4}, {24936, 4}, {24940, 4}, {24944, 4}, {24948, 4}, {24952, 4}, {24956, 4}, {24960, 4}, {24964, 4}, {24968, 4}, {24972, 4}, {24976, 4}, {24980, 4}, {24984, 4}, {24988, 4}, {24992, 4}, {24996, 4}, {25000, 4}, {25004, 4}, {25008, 4}, {25012, 4}, {25016, 4}, {25020, 4}, {25024, 4}, {25028, 4}, {25032, 4}, {25036, 4}, {25040, 4}, {25044, 4}, {25048, 4}, {25052, 4}, {25056, 4}, {25060, 4}, {25064, 4}, {25068, 4}, {25072, 4}, {25076, 4}, {25080, 4}, {25084, 4}, {25088, 4}, {25092, 4}, {25096, 4}, {25100, 4}, {25104, 4}, {25108, 4}, {25112, 4}, {25116, 4}, {25120, 4}, {25124, 4}, {25128, 4}, {25132, 4}, {25136, 4}, {25140, 4}, {25144, 4}, {25148, 4}, {25152, 4}, {25156, 4}, {25160, 4}, {25164, 4}, {25168, 4}, {25172, 4}, {25176, 4}, {25180, 4}, {25184, 4}, {25188, 4}, {25192, 4}, {25196, 4}, {25200, 4}, {25204, 4}, {25208, 4}, {25212, 4}, {25216, 4}, {25220, 4}, {25224, 4}, {25228, 4}, {25232, 4}, {25236, 4}, {25240, 4}, {25244, 4}, {25248, 4}, {25252, 4}, {25256, 4}, {25260, 4}, {25264, 4}, {25268, 4}, {25272, 4}, {25276, 4}, {25280, 4}, {25284, 4}, {25288, 4}, {25292, 4}, {25296, 4}, {25300, 4}, {25304, 4}, {25308, 4}, {25312, 4}, {25316, 4}, {25320, 4}, {25324, 4}, {25328, 4}, {25332, 4}, {25336, 4}, {25340, 4}, {25344, 4}, {25348, 4}, {25352, 4}, {25356, 4}, {25360, 4}, {25364, 4}, {25368, 4}, {25372, 4}, {25376, 4}, {25380, 4}, {25384, 4}, {25388, 4}, {25392, 4}, {25396, 4}, {25400, 4}, {25404, 4}, {25408, 4}, {25412, 4}, {25416, 4}, {25420, 4}, {25424, 4}, {25428, 4}, {25432, 4}, {25436, 4}, {25440, 4}, {25444, 4}, {25448, 4}, {25452, 4}, {25456, 4}, {25460, 4}, {25464, 4}, {25468, 4}, {25472, 4}, {25476, 4}, {25480, 4}, {25484, 4}, {25488, 4}, {25492, 4}, {25496, 4}, {25500, 4}, {25504, 4}, {25508, 4}, {25512, 4}, {25516, 4}, {25520, 4}, {25524, 4}, {25528, 4}, {25532, 4}, {25536, 4}, {25540, 4}, {25544, 4}, {25548, 4}, {25552, 4}, {25556, 4}, {25560, 4}, {25564, 4}, {25568, 4}, {25572, 4}, {25576, 4}, {25580, 4}, {25584, 4}, {25588, 4}, {25592, 4}, {25596, 4}, {25600, 4}, {25604, 4}, {25608, 4}, {25612, 4}, {25616, 4}, {25620, 4}, {25624, 4}, {25628, 4}, {25632, 4}, {25636, 4}, {25640, 4}, {25644, 4}, {25648, 4}, {25652, 4}, {25656, 4}, {25660, 4}, {25664, 4}, {25668, 4}, {25672, 4}, {25676, 4}, {25680, 4}, {25684, 4}, {25688, 4}, {25692, 4}, {25696, 4}, {25700, 4}, {25704, 4}, {25708, 4}, {25712, 4}, {25716, 4}, {25720, 4}, {25724, 4}, {25728, 4}, {25732, 4}, {25736, 4}, {25740, 4}, {25744, 4}, {25748, 4}, {25752, 4}, {25756, 4}, {25760, 4}, {25764, 4}, {25768, 4}, {25772, 4}, {25776, 4}, {25780, 4}, {25784, 4}, {25788, 4}, {25792, 4}, {25796, 4}, {25800, 4}, {25804, 4}, {25808, 4}, {25812, 4}, {25816, 4}, {25820, 4}, {25824, 4}, {25828, 4}, {25832, 4}, {25836, 4}, {25840, 4}, {25844, 4}, {25848, 4}, {25852, 4}, {25856, 4}, {25860, 4}, {25864, 4}, {25868, 4}, {25872, 4}, {25876, 4}, {25880, 4}, {25884, 4}, {25888, 4}, {25892, 4}, {25896, 4}, {25900, 4}, {25904, 4}, {25908, 4}, {25912, 4}, {25916, 4}, {25920, 4}, {25924, 4}, {25928, 4}, {25932, 4}, {25936, 4}, {25940, 4}, {25944, 4}, {25948, 4}, {25952, 4}, {25956, 4}, {25960, 4}, {25964, 4}, {25968, 4}, {25972, 4}, {25976, 4}, {25980, 4}, {25984, 4}, {25988, 4}, {25992, 4}, {25996, 4}, {26000, 4}, {26004, 4}, {26008, 4}, {26012, 4}, {26016, 4}, {26020, 4}, {26024, 4}, {26028, 4}, {26032, 4}, {26036, 4}, {26040, 4}, {26044, 4}, {26048, 4}, {26052, 4}, {26056, 4}, {26060, 4}, {26064, 4}, {26068, 4}, {26072, 4}, {26076, 4}, {26080, 4}, {26084, 4}, {26088, 4}, {26092, 4}, {26096, 4}, {26100, 4}, {26104, 4}, {26108, 4}, {26112, 4}, {26116, 4}, {26120, 4}, {26124, 4}, {26128, 4}, {26132, 4}, {26136, 4}, {26140, 4}, {26144, 4}, {26148, 4}, {26152, 4}, {26156, 4}, {26160, 4}, {26164, 4}, {26168, 4}, {26172, 4}, {26176, 4}, {26180, 4}, {26184, 4}, {26188, 4}, {26192, 4}, {26196, 4}, {26200, 4}, {26204, 4}, {26208, 4}, {26212, 4}, {26216, 4}, {26220, 4}, {26224, 4}, {26228, 4}, {26232, 4}, {26236, 4}, {26240, 4}, {26244, 4}, {26248, 4}, {26252, 4}, {26256, 4}, {26260, 4}, {26264, 4}, {26268, 4}, {26272, 4}, {26276, 4}, {26280, 4}, {26284, 4}, {26288, 4}, {26292, 4}, {26296, 4}, {26300, 4}, {26304, 4}, {26308, 4}, {26312, 4}, {26316, 4}, {26320, 4}, {26324, 4}, {26328, 4}, {26332, 4}, {26336, 4}, {26340, 4}, {26344, 4}, {26348, 4}, {26352, 4}, {26356, 4}, {26360, 4}, {26364, 4}, {26368, 4}, {26372, 4}, {26376, 4}, {26380, 4}, {26384, 4}, {26388, 4}, {26392, 4}, {26396, 4}, {26400, 4}, {26404, 4}, {26408, 4}, {26412, 4}, {26416, 4}, {26420, 4}, {26424, 4}, {26428, 4}, {26432, 4}, {26436, 4}, {26440, 4}, {26444, 4}, {26448, 4}, {26452, 4}, {26456, 4}, {26460, 4}, {26464, 4}, {26468, 4}, {26472, 4}, {26476, 4}, {26480, 4}, {26484, 4}, {26488, 4}, {26492, 4}, {26496, 4}, {26500, 4}, {26504, 4}, {26508, 4}, {26512, 4}, {26516, 4}, {26520, 4}, {26524, 4}, {26528, 4}, {26532, 4}, {26536, 4}, {26540, 4}, {26544, 4}, {26548, 4}, {26552, 4}, {26556, 4}, {26560, 4}, {26564, 4}, {26568, 4}, {26572, 4}, {26576, 4}, {26580, 4}, {26584, 4}, {26588, 4}, {26592, 4}, {26596, 4}, {26600, 4}, {26604, 4}, {26608, 4}, {26612, 4}, {26616, 4}, {26620, 4}, {26624, 4}, {26628, 4}, {26632, 4}, {26636, 4}, {26640, 4}, {26644, 4}, {26648, 4}, {26652, 4}, {26656, 4}, {26660, 4}, {26664, 4}, {26668, 4}, {26672, 4}, {26676, 4}, {26680, 4}, {26684, 4}, {26688, 4}, {26692, 4}, {26696, 4}, {26700, 4}, {26704, 4}, {26708, 4}, {26712, 4}, {26716, 4}, {26720, 4}, {26724, 4}, {26728, 4}, {26732, 4}, {26736, 4}, {26740, 4}, {26744, 4}, {26748, 4}, {26752, 4}, {26756, 4}, {26760, 4}, {26764, 4}, {26768, 4}, {26772, 4}, {26776, 4}, {26780, 4}, {26784, 4}, {26788, 4}, {26792, 4}, {26796, 4}, {26800, 4}, {26804, 4}, {26808, 4}, {26812, 4}, {26816, 4}, {26820, 4}, {26824, 4}, {26828, 4}, {26832, 4}, {26836, 4}, {26840, 4}, {26844, 4}, {26848, 4}, {26852, 4}, {26856, 4}, {26860, 4}, {26864, 4}, {26868, 4}, {26872, 4}, {26876, 4}, {26880, 4}, {26884, 4}, {26888, 4}, {26892, 4}, {26896, 4}, {26900, 4}, {26904, 4}, {26908, 4}, {26912, 4}, {26916, 4}, {26920, 4}, {26924, 4}, {26928, 4}, {26932, 4}, {26936, 4}, {26940, 4}, {26944, 4}, {26948, 4}, {26952, 4}, {26956, 4}, {26960, 4}, {26964, 4}, {26968, 4}, {26972, 4}, {26976, 4}, {26980, 4}, {26984, 4}, {26988, 4}, {26992, 4}, {26996, 4}, {27000, 4}, {27004, 4}, {27008, 4}, {27012, 4}, {27016, 4}, {27020, 4}, {27024, 4}, {27028, 4}, {27032, 4}, {27036, 4}, {27040, 4}, {27044, 4}, {27048, 4}, {27052, 4}, {27056, 4}, {27060, 4}, {27064, 4}, {27068, 4}, {27072, 4}, {27076, 4}, {27080, 4}, {27084, 4}, {27088, 4}, {27092, 4}, {27096, 4}, {27100, 4}, {27104, 4}, {27108, 4}, {27112, 4}, {27116, 4}, {27120, 4}, {27124, 4}, {27128, 4}, {27132, 4}, {27136, 4}, {27140, 4}, {27144, 4}, {27148, 4}, {27152, 4}, {27156, 4}, {27160, 4}, {27164, 4}, {27168, 4}, {27172, 4}, {27176, 4}, {27180, 4}, {27184, 4}, {27188, 4}, {27192, 4}, {27196, 4}, {27200, 4}, {27204, 4}, {27208, 4}, {27212, 4}, {27216, 4}, {27220, 4}, {27224, 4}, {27228, 4}, {27232, 4}, {27236, 4}, {27240, 4}, {27244, 4}, {27248, 4}, {27252, 4}, {27256, 4}, {27260, 4}, {27264, 4}, {27268, 4}, {27272, 4}, {27276, 4}, {27280, 4}, {27284, 4}, {27288, 4}, {27292, 4}, {27296, 4}, {27300, 4}, {27304, 4}, {27308, 4}, {27312, 4}, {27316, 4}, {27320, 4}, {27324, 4}, {27328, 4}, {27332, 4}, {27336, 4}, {27340, 4}, {27344, 4}, {27348, 4}, {27352, 4}, {27356, 4}, {27360, 4}, {27364, 4}, {27368, 4}, {27372, 4}, {27376, 4}, {27380, 4}, {27384, 4}, {27388, 4}, {27392, 4}, {27396, 4}, {27400, 4}, {27404, 4}, {27408, 4}, {27412, 4}, {27416, 4}, {27420, 4}, {27424, 4}, {27428, 4}, {27432, 4}, {27436, 4}, {27440, 4}, {27444, 4}, {27448, 4}, {27452, 4}, {27456, 4}, {27460, 4}, {27464, 4}, {27468, 4}, {27472, 4}, {27476, 4}, {27480, 4}, {27484, 4}, {27488, 4}, {27492, 4}, {27496, 4}, {27500, 4}, {27504, 4}, {27508, 4}, {27512, 4}, {27516, 4}, {27520, 4}, {27524, 4}, {27528, 4}, {27532, 4}, {27536, 4}, {27540, 4}, {27544, 4}, {27548, 4}, {27552, 4}, {27556, 4}, {27560, 4}, {27564, 4}, {27568, 4}, {27572, 4}, {27576, 4}, {27580, 4}, {27584, 4}, {27588, 4}, {27592, 4}, {27596, 4}, {27600, 4}, {27604, 4}, {27608, 4}, {27612, 4}, {27616, 4}, {27620, 4}, {27624, 4}, {27628, 4}, {27632, 4}, {27636, 4}, {27640, 4}, {27644, 4}, {27648, 4}, {27652, 4}, {27656, 4}, {27660, 4}, {27664, 4}, {27668, 4}, {27672, 4}, {27676, 4}, {27680, 4}, {27684, 4}, {27688, 4}, {27692, 4}, {27696, 4}, {27700, 4}, {27704, 4}, {27708, 4}, {27712, 4}, {27716, 4}, {27720, 4}, {27724, 4}, {27728, 4}, {27732, 4}, {27736, 4}, {27740, 4}, {27744, 4}, {27748, 4}, {27752, 4}, {27756, 4}, {27760, 4}, {27764, 4}, {27768, 4}, {27772, 4}, {27776, 4}, {27780, 4}, {27784, 4}, {27788, 4}, {27792, 4}, {27796, 4}, {27800, 4}, {27804, 4}, {27808, 4}, {27812, 4}, {27816, 4}, {27820, 4}, {27824, 4}, {27828, 4}, {27832, 4}, {27836, 4}, {27840, 4}, {27844, 4}, {27848, 4}, {27852, 4}, {27856, 4}, {27860, 4}, {27864, 4}, {27868, 4}, {27872, 4}, {27876, 4}, {27880, 4}, {27884, 4}, {27888, 4}, {27892, 4}, {27896, 4}, {27900, 4}, {27904, 4}, {27908, 4}, {27912, 4}, {27916, 4}, {27920, 4}, {27924, 4}, {27928, 4}, {27932, 4}, {27936, 4}, {27940, 4}, {27944, 4}, {27948, 4}, {27952, 4}, {27956, 4}, {27960, 4}, {27964, 4}, {27968, 4}, {27972, 4}, {27976, 4}, {27980, 4}, {27984, 4}, {27988, 4}, {27992, 4}, {27996, 4}, {28000, 4}, {28004, 4}, {28008, 4}, {28012, 4}, {28016, 4}, {28020, 4}, {28024, 4}, {28028, 4}, {28032, 4}, {28036, 4}, {28040, 4}, {28044, 4}, {28048, 4}, {28052, 4}, {28056, 4}, {28060, 4}, {28064, 4}, {28068, 4}, {28072, 4}, {28076, 4}, {28080, 4}, {28084, 4}, {28088, 4}, {28092, 4}, {28096, 4}, {28100, 4}, {28104, 4}, {28108, 4}, {28112, 4}, {28116, 4}, {28120, 4}, {28124, 4}, {28128, 4}, {28132, 4}, {28136, 4}, {28140, 4}, {28144, 4}, {28148, 4}, {28152, 4}, {28156, 4}, {28160, 4}, {28164, 4}, {28168, 4}, {28172, 4}, {28176, 4}, {28180, 4}, {28184, 4}, {28188, 4}, {28192, 4}, {28196, 4}, {28200, 4}, {28204, 4}, {28208, 4}, {28212, 4}, {28216, 4}, {28220, 4}, {28224, 4}, {28228, 4}, {28232, 4}, {28236, 4}, {28240, 4}, {28244, 4}, {28248, 4}, {28252, 4}, {28256, 4}, {28260, 4}, {28264, 4}, {28268, 4}, {28272, 4}, {28276, 4}, {28280, 4}, {28284, 4}, {28288, 4}, {28292, 4}, {28296, 4}, {28300, 4}, {28304, 4}, {28308, 4}, {28312, 4}, {28316, 4}, {28320, 4}, {28324, 4}, {28328, 4}, {28332, 4}, {28336, 4}, {28340, 4}, {28344, 4}, {28348, 4}, {28352, 4}, {28356, 4}, {28360, 4}, {28364, 4}, {28368, 4}, {28372, 4}, {28376, 4}, {28380, 4}, {28384, 4}, {28388, 4}, {28392, 4}, {28396, 4}, {28400, 4}, {28404, 4}, {28408, 4}, {28412, 4}, {28416, 4}, {28420, 4}, {28424, 4}, {28428, 4}, {28432, 4}, {28436, 4}, {28440, 4}, {28444, 4}, {28448, 4}, {28452, 4}, {28456, 4}, {28460, 4}, {28464, 4}, {28468, 4}, {28472, 4}, {28476, 4}, {28480, 4}, {28484, 4}, {28488, 4}, {28492, 4}, {28496, 4}, {28500, 4}, {28504, 4}, {28508, 4}, {28512, 4}, {28516, 4}, {28520, 4}, {28524, 4}, {28528, 4}, {28532, 4}, {28536, 4}, {28540, 4}, {28544, 4}, {28548, 4}, {28552, 4}, {28556, 4}, {28560, 4}, {28564, 4}, {28568, 4}, {28572, 4}, {28576, 4}, {28580, 4}, {28584, 4}, {28588, 4}, {28592, 4}, {28596, 4}, {28600, 4}, {28604, 4}, {28608, 4}, {28612, 4}, {28616, 4}, {28620, 4}, {28624, 4}, {28628, 4}, {28632, 4}, {28636, 4}, {28640, 4}, {28644, 4}, {28648, 4}, {28652, 4}, {28656, 4}, {28660, 4}, {28664, 4}, {28668, 4}, {28672, 4}, {28676, 4}, {28680, 4}, {28684, 4}, {28688, 4}, {28692, 4}, {28696, 4}, {28700, 4}, {28704, 4}, {28708, 4}, {28712, 4}, {28716, 4}, {28720, 4}, {28724, 4}, {28728, 4}, {28732, 4}, {28736, 4}, {28740, 4}, {28744, 4}, {28748, 4}, {28752, 4}, {28756, 4}, {28760, 4}, {28764, 4}, {28768, 4}, {28772, 4}, {28776, 4}, {28780, 4}, {28784, 4}, {28788, 4}, {28792, 4}, {28796, 4}, {28800, 4}, {28804, 4}, {28808, 4}, {28812, 4}, {28816, 4}, {28820, 4}, {28824, 4}, {28828, 4}, {28832, 4}, {28836, 4}, {28840, 4}, {28844, 4}, {28848, 4}, {28852, 4}, {28856, 4}, {28860, 4}, {28864, 4}, {28868, 4}, {28872, 4}, {28876, 4}, {28880, 4}, {28884, 4}, {28888, 4}, {28892, 4}, {28896, 4}, {28900, 4}, {28904, 4}, {28908, 4}, {28912, 4}, {28916, 4}, {28920, 4}, {28924, 4}, {28928, 4}, {28932, 4}, {28936, 4}, {28940, 4}, {28944, 4}, {28948, 4}, {28952, 4}, {28956, 4}, {28960, 4}, {28964, 4}, {28968, 4}, {28972, 4}, {28976, 4}, {28980, 4}, {28984, 4}, {28988, 4}, {28992, 4}, {28996, 4}, {29000, 4}, {29004, 4}, {29008, 4}, {29012, 4}, {29016, 4}, {29020, 4}, {29024, 4}, {29028, 4}, {29032, 4}, {29036, 4}, {29040, 4}, {29044, 4}, {29048, 4}, {29052, 4}, {29056, 4}, {29060, 4}, {29064, 4}, {29068, 4}, {29072, 4}, {29076, 4}, {29080, 4}, {29084, 4}, {29088, 4}, {29092, 4}, {29096, 4}, {29100, 4}, {29104, 4}, {29108, 4}, {29112, 4}, {29116, 4}, {29120, 4}, {29124, 4}, {29128, 4}, {29132, 4}, {29136, 4}, {29140, 4}, {29144, 4}, {29148, 4}, {29152, 4}, {29156, 4}, {29160, 4}, {29164, 4}, {29168, 4}, {29172, 4}, {29176, 4}, {29180, 4}, {29184, 4}, {29188, 4}, {29192, 4}, {29196, 4}, {29200, 4}, {29204, 4}, {29208, 4}, {29212, 4}, {29216, 4}, {29220, 4}, {29224, 4}, {29228, 4}, {29232, 4}, {29236, 4}, {29240, 4}, {29244, 4}, {29248, 4}, {29252, 4}, {29256, 4}, {29260, 4}, {29264, 4}, {29268, 4}, {29272, 4}, {29276, 4}, {29280, 4}, {29284, 4}, {29288, 4}, {29292, 4}, {29296, 4}, {29300, 4}, {29304, 4}, {29308, 4}, {29312, 4}, {29316, 4}, {29320, 4}, {29324, 4}, {29328, 4}, {29332, 4}, {29336, 4}, {29340, 4}, {29344, 4}, {29348, 4}, {29352, 4}, {29356, 4}, {29360, 4}, {29364, 4}, {29368, 4}, {29372, 4}, {29376, 4}, {29380, 4}, {29384, 4}, {29388, 4}, {29392, 4}, {29396, 4}, {29400, 4}, {29404, 4}, {29408, 4}, {29412, 4}, {29416, 4}, {29420, 4}, {29424, 4}, {29428, 4}, {29432, 4}, {29436, 4}, {29440, 4}, {29444, 4}, {29448, 4}, {29452, 4}, {29456, 4}, {29460, 4}, {29464, 4}, {29468, 4}, {29472, 4}, {29476, 4}, {29480, 4}, {29484, 4}, {29488, 4}, {29492, 4}, {29496, 4}, {29500, 4}, {29504, 4}, {29508, 4}, {29512, 4}, {29516, 4}, {29520, 4}, {29524, 4}, {29528, 4}, {29532, 4}, {29536, 4}, {29540, 4}, {29544, 4}, {29548, 4}, {29552, 4}, {29556, 4}, {29560, 4}, {29564, 4}, {29568, 4}, {29572, 4}, {29576, 4}, {29580, 4}, {29584, 4}, {29588, 4}, {29592, 4}, {29596, 4}, {29600, 4}, {29604, 4}, {29608, 4}, {29612, 4}, {29616, 4}, {29620, 4}, {29624, 4}, {29628, 4}, {29632, 4}, {29636, 4}, {29640, 4}, {29644, 4}, {29648, 4}, {29652, 4}, {29656, 4}, {29660, 4}, {29664, 4}, {29668, 4}, {29672, 4}, {29676, 4}, {29680, 4}, {29684, 4}, {29688, 4}, {29692, 4}, {29696, 4}, {29700, 4}, {29704, 4}, {29708, 4}, {29712, 4}, {29716, 4}, {29720, 4}, {29724, 4}, {29728, 4}, {29732, 4}, {29736, 4}, {29740, 4}, {29744, 4}, {29748, 4}, {29752, 4}, {29756, 4}, {29760, 4}, {29764, 4}, {29768, 4}, {29772, 4}, {29776, 4}, {29780, 4}, {29784, 4}, {29788, 4}, {29792, 4}, {29796, 4}, {29800, 4}, {29804, 4}, {29808, 4}, {29812, 4}, {29816, 4}, {29820, 4}, {29824, 4}, {29828, 4}, {29832, 4}, {29836, 4}, {29840, 4}, {29844, 4}, {29848, 4}, {29852, 4}, {29856, 4}, {29860, 4}, {29864, 4}, {29868, 4}, {29872, 4}, {29876, 4}, {29880, 4}, {29884, 4}, {29888, 4}, {29892, 4}, {29896, 4}, {29900, 4}, {29904, 4}, {29908, 4}, {29912, 4}, {29916, 4}, {29920, 4}, {29924, 4}, {29928, 4}, {29932, 4}, {29936, 4}, {29940, 4}, {29944, 4}, {29948, 4}, {29952, 4}, {29956, 4}, {29960, 4}, {29964, 4}, {29968, 4}, {29972, 4}, {29976, 4}, {29980, 4}, {29984, 4}, {29988, 4}, {29992, 4}, {29996, 4}, {30000, 4}, {30004, 4}, {30008, 4}, {30012, 4}, {30016, 4}, {30020, 4}, {30024, 4}, {30028, 4}, {30032, 4}, {30036, 4}, {30040, 4}, {30044, 4}, {30048, 4}, {30052, 4}, {30056, 4}, {30060, 4}, {30064, 4}, {30068, 4}, {30072, 4}, {30076, 4}, {30080, 4}, {30084, 4}, {30088, 4}, {30092, 4}, {30096, 4}, {30100, 4}, {30104, 4}, {30108, 4}, {30112, 4}, {30116, 4}, {30120, 4}, {30124, 4}, {30128, 4}, {30132, 4}, {30136, 4}, {30140, 4}, {30144, 4}, {30148, 4}, {30152, 4}, {30156, 4}, {30160, 4}, {30164, 4}, {30168, 4}, {30172, 4}, {30176, 4}, {30180, 4}, {30184, 4}, {30188, 4}, {30192, 4}, {30196, 4}, {30200, 4}, {30204, 4}, {30208, 4}, {30212, 4}, {30216, 4}, {30220, 4}, {30224, 4}, {30228, 4}, {30232, 4}, {30236, 4}, {30240, 4}, {30244, 4}, {30248, 4}, {30252, 4}, {30256, 4}, {30260, 4}, {30264, 4}, {30268, 4}, {30272, 4}, {30276, 4}, {30280, 4}, {30284, 4}, {30288, 4}, {30292, 4}, {30296, 4}, {30300, 4}, {30304, 4}, {30308, 4}, {30312, 4}, {30316, 4}, {30320, 4}, {30324, 4}, {30328, 4}, {30332, 4}, {30336, 4}, {30340, 4}, {30344, 4}, {30348, 4}, {30352, 4}, {30356, 4}, {30360, 4}, {30364, 4}, {30368, 4}, {30372, 4}, {30376, 4}, {30380, 4}, {30384, 4}, {30388, 4}, {30392, 4}, {30396, 4}, {30400, 4}, {30404, 4}, {30408, 4}, {30412, 4}, {30416, 4}, {30420, 4}, {30424, 4}, {30428, 4}, {30432, 4}, {30436, 4}, {30440, 4}, {30444, 4}, {30448, 4}, {30452, 4}, {30456, 4}, {30460, 4}, {30464, 4}, {30468, 4}, {30472, 4}, {30476, 4}, {30480, 4}, {30484, 4}, {30488, 4}, {30492, 4}, {30496, 4}, {30500, 4}, {30504, 4}, {30508, 4}, {30512, 4}, {30516, 4}, {30520, 4}, {30524, 4}, {30528, 4}, {30532, 4}, {30536, 4}, {30540, 4}, {30544, 4}, {30548, 4}, {30552, 4}, {30556, 4}, {30560, 4}, {30564, 4}, {30568, 4}, {30572, 4}, {30576, 4}, {30580, 4}, {30584, 4}, {30588, 4}, {30592, 4}, {30596, 4}, {30600, 4}, {30604, 4}, {30608, 4}, {30612, 4}, {30616, 4}, {30620, 4}, {30624, 4}, {30628, 4}, {30632, 4}, {30636, 4}, {30640, 4}, {30644, 4}, {30648, 4}, {30652, 4}, {30656, 4}, {30660, 4}, {30664, 4}, {30668, 4}, {30672, 4}, {30676, 4}, {30680, 4}, {30684, 4}, {30688, 4}, {30692, 4}, {30696, 4}, {30700, 4}, {30704, 4}, {30708, 4}, {30712, 4}, {30716, 4}, {30720, 4}, {30724, 4}, {30728, 4}, {30732, 4}, {30736, 4}, {30740, 4}, {30744, 4}, {30748, 4}, {30752, 4}, {30756, 4}, {30760, 4}, {30764, 4}, {30768, 4}, {30772, 4}, {30776, 4}, {30780, 4}, {30784, 4}, {30788, 4}, {30792, 4}, {30796, 4}, {30800, 4}, {30804, 4}, {30808, 4}, {30812, 4}, {30816, 4}, {30820, 4}, {30824, 4}, {30828, 4}, {30832, 4}, {30836, 4}, {30840, 4}, {30844, 4}, {30848, 4}, {30852, 4}, {30856, 4}, {30860, 4}, {30864, 4}, {30868, 4}, {30872, 4}, {30876, 4}, {30880, 4}, {30884, 4}, {30888, 4}, {30892, 4}, {30896, 4}, {30900, 4}, {30904, 4}, {30908, 4}, {30912, 4}, {30916, 4}, {30920, 4}, {30924, 4}, {30928, 4}, {30932, 4}, {30936, 4}, {30940, 4}, {30944, 4}, {30948, 4}, {30952, 4}, {30956, 4}, {30960, 4}, {30964, 4}, {30968, 4}, {30972, 4}, {30976, 4}, {30980, 4}, {30984, 4}, {30988, 4}, {30992, 4}, {30996, 4}, {31000, 4}, {31004, 4}, {31008, 4}, {31012, 4}, {31016, 4}, {31020, 4}, {31024, 4}, {31028, 4}, {31032, 4}, {31036, 4}, {31040, 4}, {31044, 4}, {31048, 4}, {31052, 4}, {31056, 4}, {31060, 4}, {31064, 4}, {31068, 4}, {31072, 4}, {31076, 4}, {31080, 4}, {31084, 4}, {31088, 4}, {31092, 4}, {31096, 4}, {31100, 4}, {31104, 4}, {31108, 4}, {31112, 4}, {31116, 4}, {31120, 4}, {31124, 4}, {31128, 4}, {31132, 4}, {31136, 4}, {31140, 4}, {31144, 4}, {31148, 4}, {31152, 4}, {31156, 4}, {31160, 4}, {31164, 4}, {31168, 4}, {31172, 4}, {31176, 4}, {31180, 4}, {31184, 4}, {31188, 4}, {31192, 4}, {31196, 4}, {31200, 4}, {31204, 4}, {31208, 4}, {31212, 4}, {31216, 4}, {31220, 4}, {31224, 4}, {31228, 4}, {31232, 4}, {31236, 4}, {31240, 4}, {31244, 4}, {31248, 4}, {31252, 4}, {31256, 4}, {31260, 4}, {31264, 4}, {31268, 4}, {31272, 4}, {31276, 4}, {31280, 4}, {31284, 4}, {31288, 4}, {31292, 4}, {31296, 4}, {31300, 4}, {31304, 4}, {31308, 4}, {31312, 4}, {31316, 4}, {31320, 4}, {31324, 4}, {31328, 4}, {31332, 4}, {31336, 4}, {31340, 4}, {31344, 4}, {31348, 4}, {31352, 4}, {31356, 4}, {31360, 4}, {31364, 4}, {31368, 4}, {31372, 4}, {31376, 4}, {31380, 4}, {31384, 4}, {31388, 4}, {31392, 4}, {31396, 4}, {31400, 4}, {31404, 4}, {31408, 4}, {31412, 4}, {31416, 4}, {31420, 4}, {31424, 4}, {31428, 4}, {31432, 4}, {31436, 4}, {31440, 4}, {31444, 4}, {31448, 4}, {31452, 4}, {31456, 4}, {31460, 4}, {31464, 4}, {31468, 4}, {31472, 4}, {31476, 4}, {31480, 4}, {31484, 4}, {31488, 4}, {31492, 4}, {31496, 4}, {31500, 4}, {31504, 4}, {31508, 4}, {31512, 4}, {31516, 4}, {31520, 4}, {31524, 4}, {31528, 4}, {31532, 4}, {31536, 4}, {31540, 4}, {31544, 4}, {31548, 4}, {31552, 4}, {31556, 4}, {31560, 4}, {31564, 4}, {31568, 4}, {31572, 4}, {31576, 4}, {31580, 4}, {31584, 4}, {31588, 4}, {31592, 4}, {31596, 4}, {31600, 4}, {31604, 4}, {31608, 4}, {31612, 4}, {31616, 4}, {31620, 4}, {31624, 4}, {31628, 4}, {31632, 4}, {31636, 4}, {31640, 4}, {31644, 4}, {31648, 4}, {31652, 4}, {31656, 4}, {31660, 4}, {31664, 4}, {31668, 4}, {31672, 4}, {31676, 4}, {31680, 4}, {31684, 4}, {31688, 4}, {31692, 4}, {31696, 4}, {31700, 4}, {31704, 4}, {31708, 4}, {31712, 4}, {31716, 4}, {31720, 4}, {31724, 4}, {31728, 4}, {31732, 4}, {31736, 4}, {31740, 4}, {31744, 4}, {31748, 4}, {31752, 4}, {31756, 4}, {31760, 4}, {31764, 4}, {31768, 4}, {31772, 4}, {31776, 4}, {31780, 4}, {31784, 4}, {31788, 4}, {31792, 4}, {31796, 4}, {31800, 4}, {31804, 4}, {31808, 4}, {31812, 4}, {31816, 4}, {31820, 4}, {31824, 4}, {31828, 4}, {31832, 4}, {31836, 4}, {31840, 4}, {31844, 4}, {31848, 4}, {31852, 4}, {31856, 4}, {31860, 4}, {31864, 4}, {31868, 4}, {31872, 4}, {31876, 4}, {31880, 4}, {31884, 4}, {31888, 4}, {31892, 4}, {31896, 4}, {31900, 4}, {31904, 4}, {31908, 4}, {31912, 4}, {31916, 4}, {31920, 4}, {31924, 4}, {31928, 4}, {31932, 4}, {31936, 4}, {31940, 4}, {31944, 4}, {31948, 4}, {31952, 4}, {31956, 4}, {31960, 4}, {31964, 4}, {31968, 4}, {31972, 4}, {31976, 4}, {31980, 4}, {31984, 4}, {31988, 4}, {31992, 4}, {31996, 4}, {32000, 4}, {32004, 4}, {32008, 4}, {32012, 4}, {32016, 4}, {32020, 4}, {32024, 4}, {32028, 4}, {32032, 4}, {32036, 4}, {32040, 4}, {32044, 4}, {32048, 4}, {32052, 4}, {32056, 4}, {32060, 4}, {32064, 4}, {32068, 4}, {32072, 4}, {32076, 4}, {32080, 4}, {32084, 4}, {32088, 4}, {32092, 4}, {32096, 4}, {32100, 4}, {32104, 4}, {32108, 4}, {32112, 4}, {32116, 4}, {32120, 4}, {32124, 4}, {32128, 4}, {32132, 4}, {32136, 4}, {32140, 4}, {32144, 4}, {32148, 4}, {32152, 4}, {32156, 4}, {32160, 4}, {32164, 4}, {32168, 4}, {32172, 4}, {32176, 4}, {32180, 4}, {32184, 4}, {32188, 4}, {32192, 4}, {32196, 4}, {32200, 4}, {32204, 4}, {32208, 4}, {32212, 4}, {32216, 4}, {32220, 4}, {32224, 4}, {32228, 4}, {32232, 4}, {32236, 4}, {32240, 4}, {32244, 4}, {32248, 4}, {32252, 4}, {32256, 4}, {32260, 4}, {32264, 4}, {32268, 4}, {32272, 4}, {32276, 4}, {32280, 4}, {32284, 4}, {32288, 4}, {32292, 4}, {32296, 4}, {32300, 4}, {32304, 4}, {32308, 4}, {32312, 4}, {32316, 4}, {32320, 4}, {32324, 4}, {32328, 4}, {32332, 4}, {32336, 4}, {32340, 4}, {32344, 4}, {32348, 4}, {32352, 4}, {32356, 4}, {32360, 4}, {32364, 4}, {32368, 4}, {32372, 4}, {32376, 4}, {32380, 4}, {32384, 4}, {32388, 4}, {32392, 4}, {32396, 4}, {32400, 4}, {32404, 4}, {32408, 4}, {32412, 4}, {32416, 4}, {32420, 4}, {32424, 4}, {32428, 4}, {32432, 4}, {32436, 4}, {32440, 4}, {32444, 4}, {32448, 4}, {32452, 4}, {32456, 4}, {32460, 4}, {32464, 4}, {32468, 4}, {32472, 4}, {32476, 4}, {32480, 4}, {32484, 4}, {32488, 4}, {32492, 4}, {32496, 4}, {32500, 4}, {32504, 4}, {32508, 4}, {32512, 4}, {32516, 4}, {32520, 4}, {32524, 4}, {32528, 4}, {32532, 4}, {32536, 4}, {32540, 4}, {32544, 4}, {32548, 4}, {32552, 4}, {32556, 4}, {32560, 4}, {32564, 4}, {32568, 4}, {32572, 4}, {32576, 4}, {32580, 4}, {32584, 4}, {32588, 4}, {32592, 4}, {32596, 4}, {32600, 4}, {32604, 4}, {32608, 4}, {32612, 4}, {32616, 4}, {32620, 4}, {32624, 4}, {32628, 4}, {32632, 4}, {32636, 4}, {32640, 4}, {32644, 4}, {32648, 4}, {32652, 4}, {32656, 4}, {32660, 4}, {32664, 4}, {32668, 4}, {32672, 4}, {32676, 4}, {32680, 4}, {32684, 4}, {32688, 4}, {32692, 4}, {32696, 4}, {32700, 4}, {32704, 4}, {32708, 4}, {32712, 4}, {32716, 4}, {32720, 4}, {32724, 4}, {32728, 4}, {32732, 4}, {32736, 4}, {32740, 4}, {32744, 4}, {32748, 4}, {32752, 4}, {32756, 4}, {32760, 4}, {32764, 4}, {32768, 4}, {32772, 4}, {32776, 4}, {32780, 4}, {32784, 4}, {32788, 4}, {32792, 4}, {32796, 4}, {32800, 4}, {32804, 4}, {32808, 4}, {32812, 4}, {32816, 4}, {32820, 4}, {32824, 4}, {32828, 4}, {32832, 4}, {32836, 4}, {32840, 4}, {32844, 4}, {32848, 4}, {32852, 4}, {32856, 4}, {32860, 4}, {32864, 4}, {32868, 4}, {32872, 4}, {32876, 4}, {32880, 4}, {32884, 4}, {32888, 4}, {32892, 4}, {32896, 4}, {32900, 4}, {32904, 4}, {32908, 4}, {32912, 4}, {32916, 4}, {32920, 4}, {32924, 4}, {32928, 4}, {32932, 4}, {32936, 4}, {32940, 4}, {32944, 4}, {32948, 4}, {32952, 4}, {32956, 4}, {32960, 4}, {32964, 4}, {32968, 4}, {32972, 4}, {32976, 4}, {32980, 4}, {32984, 4}, {32988, 4}, {32992, 4}, {32996, 4}, {33000, 4}, {33004, 4}, {33008, 4}, {33012, 4}, {33016, 4}, {33020, 4}, {33024, 4}, {33028, 4}, {33032, 4}, {33036, 4}, {33040, 4}, {33044, 4}, {33048, 4}, {33052, 4}, {33056, 4}, {33060, 4}, {33064, 4}, {33068, 4}, {33072, 4}, {33076, 4}, {33080, 4}, {33084, 4}, {33088, 4}, {33092, 4}, {33096, 4}, {33100, 4}, {33104, 4}, {33108, 4}, {33112, 4}, {33116, 4}, {33120, 4}, {33124, 4}, {33128, 4}, {33132, 4}, {33136, 4}, {33140, 4}, {33144, 4}, {33148, 4}, {33152, 4}, {33156, 4}, {33160, 4}, {33164, 4}, {33168, 4}, {33172, 4}, {33176, 4}, {33180, 4}, {33184, 4}, {33188, 4}, {33192, 4}, {33196, 4}, {33200, 4}, {33204, 4}, {33208, 4}, {33212, 4}, {33216, 4}, {33220, 4}, {33224, 4}, {33228, 4}, {33232, 4}, {33236, 4}, {33240, 4}, {33244, 4}, {33248, 4}, {33252, 4}, {33256, 4}, {33260, 4}, {33264, 4}, {33268, 4}, {33272, 4}, {33276, 4}, {33280, 4}, {33284, 4}, {33288, 4}, {33292, 4}, {33296, 4}, {33300, 4}, {33304, 4}, {33308, 4}, {33312, 4}, {33316, 4}, {33320, 4}, {33324, 4}, {33328, 4}, {33332, 4}, {33336, 4}, {33340, 4}, {33344, 4}, {33348, 4}, {33352, 4}, {33356, 4}, {33360, 4}, {33364, 4}, {33368, 4}, {33372, 4}, {33376, 4}, {33380, 4}, {33384, 4}, {33388, 4}, {33392, 4}, {33396, 4}, {33400, 4}, {33404, 4}, {33408, 4}, {33412, 4}, {33416, 4}, {33420, 4}, {33424, 4}, {33428, 4}, {33432, 4}, {33436, 4}, {33440, 4}, {33444, 4}, {33448, 4}, {33452, 4}, {33456, 4}, {33460, 4}, {33464, 4}, {33468, 4}, {33472, 4}, {33476, 4}, {33480, 4}, {33484, 4}, {33488, 4}, {33492, 4}, {33496, 4}, {33500, 4}, {33504, 4}, {33508, 4}, {33512, 4}, {33516, 4}, {33520, 4}, {33524, 4}, {33528, 4}, {33532, 4}, {33536, 4}, {33540, 4}, {33544, 4}, {33548, 4}, {33552, 4}, {33556, 4}, {33560, 4}, {33564, 4}, {33568, 4}, {33572, 4}, {33576, 4}, {33580, 4}, {33584, 4}, {33588, 4}, {33592, 4}, {33596, 4}, {33600, 4}, {33604, 4}, {33608, 4}, {33612, 4}, {33616, 4}, {33620, 4}, {33624, 4}, {33628, 4}, {33632, 4}, {33636, 4}, {33640, 4}, {33644, 4}, {33648, 4}, {33652, 4}, {33656, 4}, {33660, 4}, {33664, 4}, {33668, 4}, {33672, 4}, {33676, 4}, {33680, 4}, {33684, 4}, {33688, 4}, {33692, 4}, {33696, 4}, {33700, 4}, {33704, 4}, {33708, 4}, {33712, 4}, {33716, 4}, {33720, 4}, {33724, 4}, {33728, 4}, {33732, 4}, {33736, 4}, {33740, 4}, {33744, 4}, {33748, 4}, {33752, 4}, {33756, 4}, {33760, 4}, {33764, 4}, {33768, 4}, {33772, 4}, {33776, 4}, {33780, 4}, {33784, 4}, {33788, 4}, {33792, 4}, {33796, 4}, {33800, 4}, {33804, 4}, {33808, 4}, {33812, 4}, {33816, 4}, {33820, 4}, {33824, 4}, {33828, 4}, {33832, 4}, {33836, 4}, {33840, 4}, {33844, 4}, {33848, 4}, {33852, 4}, {33856, 4}, {33860, 4}, {33864, 4}, {33868, 4}, {33872, 4}, {33876, 4}, {33880, 4}, {33884, 4}, {33888, 4}, {33892, 4}, {33896, 4}, {33900, 4}, {33904, 4}, {33908, 4}, {33912, 4}, {33916, 4}, {33920, 4}, {33924, 4}, {33928, 4}, {33932, 4}, {33936, 4}, {33940, 4}, {33944, 4}, {33948, 4}, {33952, 4}, {33956, 4}, {33960, 4}, {33964, 4}, {33968, 4}, {33972, 4}, {33976, 4}, {33980, 4}, {33984, 4}, {33988, 4}, {33992, 4}, {33996, 4}, {34000, 4}, {34004, 4}, {34008, 4}, {34012, 4}, {34016, 4}, {34020, 4}, {34024, 4}, {34028, 4}, {34032, 4}, {34036, 4}, {34040, 4}, {34044, 4}, {34048, 4}, {34052, 4}, {34056, 4}, {34060, 4}, {34064, 4}, {34068, 4}, {34072, 4}, {34076, 4}, {34080, 4}, {34084, 4}, {34088, 4}, {34092, 4}, {34096, 4}, {34100, 4}, {34104, 4}, {34108, 4}, {34112, 4}, {34116, 4}, {34120, 4}, {34124, 4}, {34128, 4}, {34132, 4}, {34136, 4}, {34140, 4}, {34144, 4}, {34148, 4}, {34152, 4}, {34156, 4}, {34160, 4}, {34164, 4}, {34168, 4}, {34172, 4}, {34176, 4}, {34180, 4}, {34184, 4}, {34188, 4}, {34192, 4}, {34196, 4}, {34200, 4}, {34204, 4}, {34208, 4}, {34212, 4}, {34216, 4}, {34220, 4}, {34224, 4}, {34228, 4}, {34232, 4}, {34236, 4}, {34240, 4}, {34244, 4}, {34248, 4}, {34252, 4}, {34256, 4}, {34260, 4}, {34264, 4}, {34268, 4}, {34272, 4}, {34276, 4}, {34280, 4}, {34284, 4}, {34288, 4}, {34292, 4}, {34296, 4}, {34300, 4}, {34304, 4}, {34308, 4}, {34312, 4}, {34316, 4}, {34320, 4}, {34324, 4}, {34328, 4}, {34332, 4}, {34336, 4}, {34340, 4}, {34344, 4}, {34348, 4}, {34352, 4}, {34356, 4}, {34360, 4}, {34364, 4}, {34368, 4}, {34372, 4}, {34376, 4}, {34380, 4}, {34384, 4}, {34388, 4}, {34392, 4}, {34396, 4}, {34400, 4}, {34404, 4}, {34408, 4}, {34412, 4}, {34416, 4}, {34420, 4}, {34424, 4}, {34428, 4}, {34432, 4}, {34436, 4}, {34440, 4}, {34444, 4}, {34448, 4}, {34452, 4}, {34456, 4}, {34460, 4}, {34464, 4}, {34468, 4}, {34472, 4}, {34476, 4}, {34480, 4}, {34484, 4}, {34488, 4}, {34492, 4}, {34496, 4}, {34500, 4}, {34504, 4}, {34508, 4}, {34512, 4}, {34516, 4}, {34520, 4}, {34524, 4}, {34528, 4}, {34532, 4}, {34536, 4}, {34540, 4}, {34544, 4}, {34548, 4}, {34552, 4}, {34556, 4}, {34560, 4}, {34564, 4}, {34568, 4}, {34572, 4}, {34576, 4}, {34580, 4}, {34584, 4}, {34588, 4}, {34592, 4}, {34596, 4}, {34600, 4}, {34604, 4}, {34608, 4}, {34612, 4}, {34616, 4}, {34620, 4}, {34624, 4}, {34628, 4}, {34632, 4}, {34636, 4}, {34640, 4}, {34644, 4}, {34648, 4}, {34652, 4}, {34656, 4}, {34660, 4}, {34664, 4}, {34668, 4}, {34672, 4}, {34676, 4}, {34680, 4}, {34684, 4}, {34688, 4}, {34692, 4}, {34696, 4}, {34700, 4}, {34704, 4}, {34708, 4}, {34712, 4}, {34716, 4}, {34720, 4}, {34724, 4}, {34728, 4}, {34732, 4}, {34736, 4}, {34740, 4}, {34744, 4}, {34748, 4}, {34752, 4}, {34756, 4}, {34760, 4}, {34764, 4}, {34768, 4}, {34772, 4}, {34776, 4}, {34780, 4}, {34784, 4}, {34788, 4}, {34792, 4}, {34796, 4}, {34800, 4}, {34804, 4}, {34808, 4}, {34812, 4}, {34816, 4}, {34820, 4}, {34824, 4}, {34828, 4}, {34832, 4}, {34836, 4}, {34840, 4}, {34844, 4}, {34848, 4}, {34852, 4}, {34856, 4}, {34860, 4}, {34864, 4}, {34868, 4}, {34872, 4}, {34876, 4}, {34880, 4}, {34884, 4}, {34888, 4}, {34892, 4}, {34896, 4}, {34900, 4}, {34904, 4}, {34908, 4}, {34912, 4}, {34916, 4}, {34920, 4}, {34924, 4}, {34928, 4}, {34932, 4}, {34936, 4}, {34940, 4}, {34944, 4}, {34948, 4}, {34952, 4}, {34956, 4}, {34960, 4}, {34964, 4}, {34968, 4}, {34972, 4}, {34976, 4}, {34980, 4}, {34984, 4}, {34988, 4}, {34992, 4}, {34996, 4}, {35000, 4}, {35004, 4}, {35008, 4}, {35012, 4}, {35016, 4}, {35020, 4}, {35024, 4}, {35028, 4}, {35032, 4}, {35036, 4}, {35040, 4}, {35044, 4}, {35048, 4}, {35052, 4}, {35056, 4}, {35060, 4}, {35064, 4}, {35068, 4}, {35072, 4}, {35076, 4}, {35080, 4}, {35084, 4}, {35088, 4}, {35092, 4}, {35096, 4}, {35100, 4}, {35104, 4}, {35108, 4}, {35112, 4}, {35116, 4}, {35120, 4}, {35124, 4}, {35128, 4}, {35132, 4}, {35136, 4}, {35140, 4}, {35144, 4}, {35148, 4}, {35152, 4}, {35156, 4}, {35160, 4}, {35164, 4}, {35168, 4}, {35172, 4}, {35176, 4}, {35180, 4}, {35184, 4}, {35188, 4}, {35192, 4}, {35196, 4}, {35200, 4}, {35204, 4}, {35208, 4}, {35212, 4}, {35216, 4}, {35220, 4}, {35224, 4}, {35228, 4}, {35232, 4}, {35236, 4}, {35240, 4}, {35244, 4}, {35248, 4}, {35252, 4}, {35256, 4}, {35260, 4}, {35264, 4}, {35268, 4}, {35272, 4}, {35276, 4}, {35280, 4}, {35284, 4}, {35288, 4}, {35292, 4}, {35296, 4}, {35300, 4}, {35304, 4}, {35308, 4}, {35312, 4}, {35316, 4}, {35320, 4}, {35324, 4}, {35328, 4}, {35332, 4}, {35336, 4}, {35340, 4}, {35344, 4}, {35348, 4}, {35352, 4}, {35356, 4}, {35360, 4}, {35364, 4}, {35368, 4}, {35372, 4}, {35376, 4}, {35380, 4}, {35384, 4}, {35388, 4}, {35392, 4}, {35396, 4}, {35400, 4}, {35404, 4}, {35408, 4}, {35412, 4}, {35416, 4}, {35420, 4}, {35424, 4}, {35428, 4}, {35432, 4}, {35436, 4}, {35440, 4}, {35444, 4}, {35448, 4}, {35452, 4}, {35456, 4}, {35460, 4}, {35464, 4}, {35468, 4}, {35472, 4}, {35476, 4}, {35480, 4}, {35484, 4}, {35488, 4}, {35492, 4}, {35496, 4}, {35500, 4}, {35504, 4}, {35508, 4}, {35512, 4}, {35516, 4}, {35520, 4}, {35524, 4}, {35528, 4}, {35532, 4}, {35536, 4}, {35540, 4}, {35544, 4}, {35548, 4}, {35552, 4}, {35556, 4}, {35560, 4}, {35564, 4}, {35568, 4}, {35572, 4}, {35576, 4}, {35580, 4}, {35584, 4}, {35588, 4}, {35592, 4}, {35596, 4}, {35600, 4}, {35604, 4}, {35608, 4}, {35612, 4}, {35616, 4}, {35620, 4}, {35624, 4}, {35628, 4}, {35632, 4}, {35636, 4}, {35640, 4}, {35644, 4}, {35648, 4}, {35652, 4}, {35656, 4}, {35660, 4}, {35664, 4}, {35668, 4}, {35672, 4}, {35676, 4}, {35680, 4}, {35684, 4}, {35688, 4}, {35692, 4}, {35696, 4}, {35700, 4}, {35704, 4}, {35708, 4}, {35712, 4}, {35716, 4}, {35720, 4}, {35724, 4}, {35728, 4}, {35732, 4}, {35736, 4}, {35740, 4}, {35744, 4}, {35748, 4}, {35752, 4}, {35756, 4}, {35760, 4}, {35764, 4}, {35768, 4}, {35772, 4}, {35776, 4}, {35780, 4}, {35784, 4}, {35788, 4}, {35792, 4}, {35796, 4}, {35800, 4}, {35804, 4}, {35808, 4}, {35812, 4}, {35816, 4}, {35820, 4}, {35824, 4}, {35828, 4}, {35832, 4}, {35836, 4}, {35840, 4}, {35844, 4}, {35848, 4}, {35852, 4}, {35856, 4}, {35860, 4}, {35864, 4}, {35868, 4}, {35872, 4}, {35876, 4}, {35880, 4}, {35884, 4}, {35888, 4}, {35892, 4}, {35896, 4}, {35900, 4}, {35904, 4}, {35908, 4}, {35912, 4}, {35916, 4}, {35920, 4}, {35924, 4}, {35928, 4}, {35932, 4}, {35936, 4}, {35940, 4}, {35944, 4}, {35948, 4}, {35952, 4}, {35956, 4}, {35960, 4}, {35964, 4}, {35968, 4}, {35972, 4}, {35976, 4}, {35980, 4}, {35984, 4}, {35988, 4}, {35992, 4}, {35996, 4}, {36000, 4}, {36004, 4}, {36008, 4}, {36012, 4}, {36016, 4}, {36020, 4}, {36024, 4}, {36028, 4}, {36032, 4}, {36036, 4}, {36040, 4}, {36044, 4}, {36048, 4}, {36052, 4}, {36056, 4}, {36060, 4}, {36064, 4}, {36068, 4}, {36072, 4}, {36076, 4}, {36080, 4}, {36084, 4}, {36088, 4}, {36092, 4}, {36096, 4}, {36100, 4}, {36104, 4}, {36108, 4}, {36112, 4}, {36116, 4}, {36120, 4}, {36124, 4}, {36128, 4}, {36132, 4}, {36136, 4}, {36140, 4}, {36144, 4}, {36148, 4}, {36152, 4}, {36156, 4}, {36160, 4}, {36164, 4}, {36168, 4}, {36172, 4}, {36176, 4}, {36180, 4}, {36184, 4}, {36188, 4}, {36192, 4}, {36196, 4}, {36200, 4}, {36204, 4}, {36208, 4}, {36212, 4}, {36216, 4}, {36220, 4}, {36224, 4}, {36228, 4}, {36232, 4}, {36236, 4}, {36240, 4}, {36244, 4}, {36248, 4}, {36252, 4}, {36256, 4}, {36260, 4}, {36264, 4}, {36268, 4}, {36272, 4}, {36276, 4}, {36280, 4}, {36284, 4}, {36288, 4}, {36292, 4}, {36296, 4}, {36300, 4}, {36304, 4}, {36308, 4}, {36312, 4}, {36316, 4}, {36320, 4}, {36324, 4}, {36328, 4}, {36332, 4}, {36336, 4}, {36340, 4}, {36344, 4}, {36348, 4}, {36352, 4}, {36356, 4}, {36360, 4}, {36364, 4}, {36368, 4}, {36372, 4}, {36376, 4}, {36380, 4}, {36384, 4}, {36388, 4}, {36392, 4}, {36396, 4}, {36400, 4}, {36404, 4}, {36408, 4}, {36412, 4}, {36416, 4}, {36420, 4}, {36424, 4}, {36428, 4}, {36432, 4}, {36436, 4}, {36440, 4}, {36444, 4}, {36448, 4}, {36452, 4}, {36456, 4}, {36460, 4}, {36464, 4}, {36468, 4}, {36472, 4}, {36476, 4}, {36480, 4}, {36484, 4}, {36488, 4}, {36492, 4}, {36496, 4}, {36500, 4}, {36504, 4}, {36508, 4}, {36512, 4}, {36516, 4}, {36520, 4}, {36524, 4}, {36528, 4}, {36532, 4}, {36536, 4}, {36540, 4}, {36544, 4}, {36548, 4}, {36552, 4}, {36556, 4}, {36560, 4}, {36564, 4}, {36568, 4}, {36572, 4}, {36576, 4}, {36580, 4}, {36584, 4}, {36588, 4}, {36592, 4}, {36596, 4}, {36600, 4}, {36604, 4}, {36608, 4}, {36612, 4}, {36616, 4}, {36620, 4}, {36624, 4}, {36628, 4}, {36632, 4}, {36636, 4}, {36640, 4}, {36644, 4}, {36648, 4}, {36652, 4}, {36656, 4}, {36660, 4}, {36664, 4}, {36668, 4}, {36672, 4}, {36676, 4}, {36680, 4}, {36684, 4}, {36688, 4}, {36692, 4}, {36696, 4}, {36700, 4}, {36704, 4}, {36708, 4}, {36712, 4}, {36716, 4}, {36720, 4}, {36724, 4}, {36728, 4}, {36732, 4}, {36736, 4}, {36740, 4}, {36744, 4}, {36748, 4}, {36752, 4}, {36756, 4}, {36760, 4}, {36764, 4}, {36768, 4}, {36772, 4}, {36776, 4}, {36780, 4}, {36784, 4}, {36788, 4}, {36792, 4}, {36796, 4}, {36800, 4}, {36804, 4}, {36808, 4}, {36812, 4}, {36816, 4}, {36820, 4}, {36824, 4}, {36828, 4}, {36832, 4}, {36836, 4}, {36840, 4}, {36844, 4}, {36848, 4}, {36852, 4}, {36856, 4}, {36860, 4}, {36864, 4}, {36868, 4}, {36872, 4}, {36876, 4}, {36880, 4}, {36884, 4}, {36888, 4}, {36892, 4}, {36896, 4}, {36900, 4}, {36904, 4}, {36908, 4}, {36912, 4}, {36916, 4}, {36920, 4}, {36924, 4}, {36928, 4}, {36932, 4}, {36936, 4}, {36940, 4}, {36944, 4}, {36948, 4}, {36952, 4}, {36956, 4}, {36960, 4}, {36964, 4}, {36968, 4}, {36972, 4}, {36976, 4}, {36980, 4}, {36984, 4}, {36988, 4}, {36992, 4}, {36996, 4}, {37000, 4}, {37004, 4}, {37008, 4}, {37012, 4}, {37016, 4}, {37020, 4}, {37024, 4}, {37028, 4}, {37032, 4}, {37036, 4}, {37040, 4}, {37044, 4}, {37048, 4}, {37052, 4}, {37056, 4}, {37060, 4}, {37064, 4}, {37068, 4}, {37072, 4}, {37076, 4}, {37080, 4}, {37084, 4}, {37088, 4}, {37092, 4}, {37096, 4}, {37100, 4}, {37104, 4}, {37108, 4}, {37112, 4}, {37116, 4}, {37120, 4}, {37124, 4}, {37128, 4}, {37132, 4}, {37136, 4}, {37140, 4}, {37144, 4}, {37148, 4}, {37152, 4}, {37156, 4}, {37160, 4}, {37164, 4}, {37168, 4}, {37172, 4}, {37176, 4}, {37180, 4}, {37184, 4}, {37188, 4}, {37192, 4}, {37196, 4}, {37200, 4}, {37204, 4}, {37208, 4}, {37212, 4}, {37216, 4}, {37220, 4}, {37224, 4}, {37228, 4}, {37232, 4}, {37236, 4}, {37240, 4}, {37244, 4}, {37248, 4}, {37252, 4}, {37256, 4}, {37260, 4}, {37264, 4}, {37268, 4}, {37272, 4}, {37276, 4}, {37280, 4}, {37284, 4}, {37288, 4}, {37292, 4}, {37296, 4}, {37300, 4}, {37304, 4}, {37308, 4}, {37312, 4}, {37316, 4}, {37320, 4}, {37324, 4}, {37328, 4}, {37332, 4}, {37336, 4}, {37340, 4}, {37344, 4}, {37348, 4}, {37352, 4}, {37356, 4}, {37360, 4}, {37364, 4}, {37368, 4}, {37372, 4}, {37376, 4}, {37380, 4}, {37384, 4}, {37388, 4}, {37392, 4}, {37396, 4}, {37400, 4}, {37404, 4}, {37408, 4}, {37412, 4}, {37416, 4}, {37420, 4}, {37424, 4}, {37428, 4}, {37432, 4}, {37436, 4}, {37440, 4}, {37444, 4}, {37448, 4}, {37452, 4}, {37456, 4}, {37460, 4}, {37464, 4}, {37468, 4}, {37472, 4}, {37476, 4}, {37480, 4}, {37484, 4}, {37488, 4}, {37492, 4}, {37496, 4}, {37500, 4}, {37504, 4}, {37508, 4}, {37512, 4}, {37516, 4}, {37520, 4}, {37524, 4}, {37528, 4}, {37532, 4}, {37536, 4}, {37540, 4}, {37544, 4}, {37548, 4}, {37552, 4}, {37556, 4}, {37560, 4}, {37564, 4}, {37568, 4}, {37572, 4}, {37576, 4}, {37580, 4}, {37584, 4}, {37588, 4}, {37592, 4}, {37596, 4}, {37600, 4}, {37604, 4}, {37608, 4}, {37612, 4}, {37616, 4}, {37620, 4}, {37624, 4}, {37628, 4}, {37632, 4}, {37636, 4}, {37640, 4}, {37644, 4}, {37648, 4}, {37652, 4}, {37656, 4}, {37660, 4}, {37664, 4}, {37668, 4}, {37672, 4}, {37676, 4}, {37680, 4}, {37684, 4}, {37688, 4}, {37692, 4}, {37696, 4}, {37700, 4}, {37704, 4}, {37708, 4}, {37712, 4}, {37716, 4}, {37720, 4}, {37724, 4}, {37728, 4}, {37732, 4}, {37736, 4}, {37740, 4}, {37744, 4}, {37748, 4}, {37752, 4}, {37756, 4}, {37760, 4}, {37764, 4}, {37768, 4}, {37772, 4}, {37776, 4}, {37780, 4}, {37784, 4}, {37788, 4}, {37792, 4}, {37796, 4}, {37800, 4}, {37804, 4}, {37808, 4}, {37812, 4}, {37816, 4}, {37820, 4}, {37824, 4}, {37828, 4}, {37832, 4}, {37836, 4}, {37840, 4}, {37844, 4}, {37848, 4}, {37852, 4}, {37856, 4}, {37860, 4}, {37864, 4}, {37868, 4}, {37872, 4}, {37876, 4}, {37880, 4}, {37884, 4}, {37888, 4}, {37892, 4}, {37896, 4}, {37900, 4}, {37904, 4}, {37908, 4}, {37912, 4}, {37916, 4}, {37920, 4}, {37924, 4}, {37928, 4}, {37932, 4}, {37936, 4}, {37940, 4}, {37944, 4}, {37948, 4}, {37952, 4}, {37956, 4}, {37960, 4}, {37964, 4}, {37968, 4}, {37972, 4}, {37976, 4}, {37980, 4}, {37984, 4}, {37988, 4}, {37992, 4}, {37996, 4}, {38000, 4}, {38004, 4}, {38008, 4}, {38012, 4}, {38016, 4}, {38020, 4}, {38024, 4}, {38028, 4}, {38032, 4}, {38036, 4}, {38040, 4}, {38044, 4}, {38048, 4}, {38052, 4}, {38056, 4}, {38060, 4}, {38064, 4}, {38068, 4}, {38072, 4}, {38076, 4}, {38080, 4}, {38084, 4}, {38088, 4}, {38092, 4}, {38096, 4}, {38100, 4}, {38104, 4}, {38108, 4}, {38112, 4}, {38116, 4}, {38120, 4}, {38124, 4}, {38128, 4}, {38132, 4}, {38136, 4}, {38140, 4}, {38144, 4}, {38148, 4}, {38152, 4}, {38156, 4}, {38160, 4}, {38164, 4}, {38168, 4}, {38172, 4}, {38176, 4}, {38180, 4}, {38184, 4}, {38188, 4}, {38192, 4}, {38196, 4}, {38200, 4}, {38204, 4}, {38208, 4}, {38212, 4}, {38216, 4}, {38220, 4}, {38224, 4}, {38228, 4}, {38232, 4}, {38236, 4}, {38240, 4}, {38244, 4}, {38248, 4}, {38252, 4}, {38256, 4}, {38260, 4}, {38264, 4}, {38268, 4}, {38272, 4}, {38276, 4}, {38280, 4}, {38284, 4}, {38288, 4}, {38292, 4}, {38296, 4}, {38300, 4}, {38304, 4}, {38308, 4}, {38312, 4}, {38316, 4}, {38320, 4}, {38324, 4}, {38328, 4}, {38332, 4}, {38336, 4}, {38340, 4}, {38344, 4}, {38348, 4}, {38352, 4}, {38356, 4}, {38360, 4}, {38364, 4}, {38368, 4}, {38372, 4}, {38376, 4}, {38380, 4}, {38384, 4}, {38388, 4}, {38392, 4}, {38396, 4}, {38400, 4}, {38404, 4}, {38408, 4}, {38412, 4}, {38416, 4}, {38420, 4}, {38424, 4}, {38428, 4}, {38432, 4}, {38436, 4}, {38440, 4}, {38444, 4}, {38448, 4}, {38452, 4}, {38456, 4}, {38460, 4}, {38464, 4}, {38468, 4}, {38472, 4}, {38476, 4}, {38480, 4}, {38484, 4}, {38488, 4}, {38492, 4}, {38496, 4}, {38500, 4}, {38504, 4}, {38508, 4}, {38512, 4}, {38516, 4}, {38520, 4}, {38524, 4}, {38528, 4}, {38532, 4}, {38536, 4}, {38540, 4}, {38544, 4}, {38548, 4}, {38552, 4}, {38556, 4}, {38560, 8}};
inline constexpr memory::Layout kParticlesCLayout = {kParticlesCFields, 9616};

struct ParticlesC : View {
  using View::View;
  static constexpr uint32_t kSize = 38640;
  static constexpr bool kHost = true;
  static constexpr bool kDual = false;
  static constexpr uint32_t kVtable = 0x82008750;
  ParticlesCData* data() const { return static_cast<ParticlesCData*>(memory::HandleObject(address)); }
  static ParticlesC New() {
    return ParticlesC(memory::MakeHandle(new ParticlesCData(), sizeof(ParticlesCData), "ParticlesC", &kParticlesCLayout));
  }
  template <uint32_t Stride = kSize>
  static ParticlesC NewArray(uint32_t count) {
    static_assert(sizeof(ParticlesCData) == Stride, "an array's stride is the guest size");
    auto* p = static_cast<ParticlesCData*>(::operator new(sizeof(ParticlesCData) * std::max<uint32_t>(count, 1)));
    for (uint32_t i = 0; i < count; i++) new (p + i) ParticlesCData();
    return ParticlesC(memory::MakeHandle(p, sizeof(ParticlesCData) * count, "ParticlesC", &kParticlesCLayout, sizeof(ParticlesCData)));
  }
  ParticlesC at(uint32_t i) const { return ParticlesC(address + i * kSize); }
  void Delete() const { if (address) memory::FreeHandle(address); }
  ParticlesCData* direct() const { return static_cast<ParticlesCData*>(memory::HandleOwn(address, &kParticlesCLayout)); }
  uint64_t load_at(uint32_t offset, uint32_t width) const { if (auto* d = direct()) return memory::LoadOverlay(reinterpret_cast<const uint8_t*>(d), kParticlesCLayout, offset, width); return memory::IsHandle(address + offset) ? memory::OwnerLoad(address + offset, width) : width == 1 ? guest::LoadU8(address + offset) : width == 2 ? guest::LoadU16(address + offset) : width == 4 ? guest::LoadU32(address + offset) : guest::LoadU64(address + offset); }
  void store_at(uint32_t offset, uint32_t width, uint64_t v) const { if (auto* d = direct()) { memory::StoreOverlay(reinterpret_cast<uint8_t*>(d), kParticlesCLayout, offset, width, v); return; } if (memory::IsHandle(address + offset)) memory::OwnerStore(address + offset, width, v); else if (width == 1) guest::StoreU8(address + offset, uint8_t(v)); else if (width == 2) guest::StoreU16(address + offset, uint16_t(v)); else if (width == 4) guest::StoreU32(address + offset, uint32_t(v)); else guest::StoreU64(address + offset, v); }
  uint32_t vtable_address() const { return address + 0; }
  uint32_t vtable_bits() const { if (auto* d = direct()) return d->vtable; return uint32_t((memory::IsHandle(address + 0) ? uint32_t(memory::OwnerLoad(address + 0, 4)) : guest::LoadU32(address + 0))); }
  void set_vtable_bits(uint32_t v) const { if (auto* d = direct()) { d->vtable = v; return; } if (memory::IsHandle(address + 0)) memory::OwnerStore(address + 0, 4, v); else guest::StoreU32(address + 0, v); }
  uint32_t vtable() const { if (auto* d = direct()) return d->vtable; return uint32_t((memory::IsHandle(address + 0) ? uint32_t(memory::OwnerLoad(address + 0, 4)) : guest::LoadU32(address + 0))); }
  void set_vtable(uint32_t v) const { if (auto* d = direct()) { d->vtable = v; return; } if (memory::IsHandle(address + 0)) memory::OwnerStore(address + 0, 4, v); else guest::StoreU32(address + 0, v); }
  // SetTextures104
  uint32_t texture_address() const { return address + 104; }
  uint32_t texture_bits() const { if (auto* d = direct()) return d->texture; return uint32_t((memory::IsHandle(address + 104) ? uint32_t(memory::OwnerLoad(address + 104, 4)) : guest::LoadU32(address + 104))); }
  void set_texture_bits(uint32_t v) const { if (auto* d = direct()) { d->texture = v; return; } if (memory::IsHandle(address + 104)) memory::OwnerStore(address + 104, 4, v); else guest::StoreU32(address + 104, v); }
  uint32_t texture() const { if (auto* d = direct()) return d->texture; return uint32_t((memory::IsHandle(address + 104) ? uint32_t(memory::OwnerLoad(address + 104, 4)) : guest::LoadU32(address + 104))); }
  void set_texture(uint32_t v) const { if (auto* d = direct()) { d->texture = v; return; } if (memory::IsHandle(address + 104)) memory::OwnerStore(address + 104, 4, v); else guest::StoreU32(address + 104, v); }
  // in the image (Init: its set-up's +8)
  uint32_t params_address() const { return address + 108; }
  uint32_t params_bits() const { if (auto* d = direct()) return d->params; return uint32_t((memory::IsHandle(address + 108) ? uint32_t(memory::OwnerLoad(address + 108, 4)) : guest::LoadU32(address + 108))); }
  void set_params_bits(uint32_t v) const { if (auto* d = direct()) { d->params = v; return; } if (memory::IsHandle(address + 108)) memory::OwnerStore(address + 108, 4, v); else guest::StoreU32(address + 108, v); }
  template <typename T = OverlayParams>
  T params() const { return T(params_bits()); }
  void set_params(const View& w) const { set_params_bits(w.address); }
  void set_params(uint32_t v) const { set_params_bits(v); }
  // a ring of the capacity's first entries (the game's object had 20)
  template <typename T = ParticlesCEntry>
  T entries(uint32_t i) const { return T(address + 112 + i * T::kSize); }
  // the emitter's position (the game's +2672)
  uint32_t position_x_address() const { return address + 38512; }
  uint32_t position_x_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->position_x); return uint32_t((memory::IsHandle(address + 38512) ? uint32_t(memory::OwnerLoad(address + 38512, 4)) : guest::LoadU32(address + 38512))); }
  void set_position_x_bits(uint32_t v) const { if (auto* d = direct()) { d->position_x = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 38512)) memory::OwnerStore(address + 38512, 4, v); else guest::StoreU32(address + 38512, v); }
  float position_x() const { return std::bit_cast<float>(position_x_bits()); }
  void set_position_x(float v) const { set_position_x_bits(std::bit_cast<uint32_t>(v)); }
  uint32_t position_y_address() const { return address + 38516; }
  uint32_t position_y_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->position_y); return uint32_t((memory::IsHandle(address + 38516) ? uint32_t(memory::OwnerLoad(address + 38516, 4)) : guest::LoadU32(address + 38516))); }
  void set_position_y_bits(uint32_t v) const { if (auto* d = direct()) { d->position_y = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 38516)) memory::OwnerStore(address + 38516, 4, v); else guest::StoreU32(address + 38516, v); }
  float position_y() const { return std::bit_cast<float>(position_y_bits()); }
  void set_position_y(float v) const { set_position_y_bits(std::bit_cast<uint32_t>(v)); }
  uint32_t position_z_address() const { return address + 38520; }
  uint32_t position_z_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->position_z); return uint32_t((memory::IsHandle(address + 38520) ? uint32_t(memory::OwnerLoad(address + 38520, 4)) : guest::LoadU32(address + 38520))); }
  void set_position_z_bits(uint32_t v) const { if (auto* d = direct()) { d->position_z = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 38520)) memory::OwnerStore(address + 38520, 4, v); else guest::StoreU32(address + 38520, v); }
  float position_z() const { return std::bit_cast<float>(position_z_bits()); }
  void set_position_z(float v) const { set_position_z_bits(std::bit_cast<uint32_t>(v)); }
  // 1.0 at construction
  uint32_t position_w_address() const { return address + 38524; }
  uint32_t position_w_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->position_w); return uint32_t((memory::IsHandle(address + 38524) ? uint32_t(memory::OwnerLoad(address + 38524, 4)) : guest::LoadU32(address + 38524))); }
  void set_position_w_bits(uint32_t v) const { if (auto* d = direct()) { d->position_w = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 38524)) memory::OwnerStore(address + 38524, 4, v); else guest::StoreU32(address + 38524, v); }
  float position_w() const { return std::bit_cast<float>(position_w_bits()); }
  void set_position_w(float v) const { set_position_w_bits(std::bit_cast<uint32_t>(v)); }
  // the game's +2688
  uint32_t oldest_address() const { return address + 38528; }
  uint32_t oldest_bits() const { if (auto* d = direct()) return d->oldest; return uint32_t((memory::IsHandle(address + 38528) ? uint32_t(memory::OwnerLoad(address + 38528, 4)) : guest::LoadU32(address + 38528))); }
  void set_oldest_bits(uint32_t v) const { if (auto* d = direct()) { d->oldest = v; return; } if (memory::IsHandle(address + 38528)) memory::OwnerStore(address + 38528, 4, v); else guest::StoreU32(address + 38528, v); }
  uint32_t oldest() const { if (auto* d = direct()) return d->oldest; return uint32_t((memory::IsHandle(address + 38528) ? uint32_t(memory::OwnerLoad(address + 38528, 4)) : guest::LoadU32(address + 38528))); }
  void set_oldest(uint32_t v) const { if (auto* d = direct()) { d->oldest = v; return; } if (memory::IsHandle(address + 38528)) memory::OwnerStore(address + 38528, 4, v); else guest::StoreU32(address + 38528, v); }
  // where the next entry goes (the game's +2692)
  uint32_t newest_address() const { return address + 38532; }
  uint32_t newest_bits() const { if (auto* d = direct()) return d->newest; return uint32_t((memory::IsHandle(address + 38532) ? uint32_t(memory::OwnerLoad(address + 38532, 4)) : guest::LoadU32(address + 38532))); }
  void set_newest_bits(uint32_t v) const { if (auto* d = direct()) { d->newest = v; return; } if (memory::IsHandle(address + 38532)) memory::OwnerStore(address + 38532, 4, v); else guest::StoreU32(address + 38532, v); }
  uint32_t newest() const { if (auto* d = direct()) return d->newest; return uint32_t((memory::IsHandle(address + 38532) ? uint32_t(memory::OwnerLoad(address + 38532, 4)) : guest::LoadU32(address + 38532))); }
  void set_newest(uint32_t v) const { if (auto* d = direct()) { d->newest = v; return; } if (memory::IsHandle(address + 38532)) memory::OwnerStore(address + 38532, 4, v); else guest::StoreU32(address + 38532, v); }
  // the game's +2696
  uint32_t count_address() const { return address + 38536; }
  uint32_t count_bits() const { if (auto* d = direct()) return d->count; return uint32_t((memory::IsHandle(address + 38536) ? uint32_t(memory::OwnerLoad(address + 38536, 4)) : guest::LoadU32(address + 38536))); }
  void set_count_bits(uint32_t v) const { if (auto* d = direct()) { d->count = v; return; } if (memory::IsHandle(address + 38536)) memory::OwnerStore(address + 38536, 4, v); else guest::StoreU32(address + 38536, v); }
  uint32_t count() const { if (auto* d = direct()) return d->count; return uint32_t((memory::IsHandle(address + 38536) ? uint32_t(memory::OwnerLoad(address + 38536, 4)) : guest::LoadU32(address + 38536))); }
  void set_count(uint32_t v) const { if (auto* d = direct()) { d->count = v; return; } if (memory::IsHandle(address + 38536)) memory::OwnerStore(address + 38536, 4, v); else guest::StoreU32(address + 38536, v); }
  // Init's r5 (20; the game's +2700)
  uint32_t capacity_address() const { return address + 38540; }
  uint32_t capacity_bits() const { if (auto* d = direct()) return d->capacity; return uint32_t((memory::IsHandle(address + 38540) ? uint32_t(memory::OwnerLoad(address + 38540, 4)) : guest::LoadU32(address + 38540))); }
  void set_capacity_bits(uint32_t v) const { if (auto* d = direct()) { d->capacity = v; return; } if (memory::IsHandle(address + 38540)) memory::OwnerStore(address + 38540, 4, v); else guest::StoreU32(address + 38540, v); }
  uint32_t capacity() const { if (auto* d = direct()) return d->capacity; return uint32_t((memory::IsHandle(address + 38540) ? uint32_t(memory::OwnerLoad(address + 38540, 4)) : guest::LoadU32(address + 38540))); }
  void set_capacity(uint32_t v) const { if (auto* d = direct()) { d->capacity = v; return; } if (memory::IsHandle(address + 38540)) memory::OwnerStore(address + 38540, 4, v); else guest::StoreU32(address + 38540, v); }
  // SetPosition's speed (the game's +2704)
  uint32_t speed_address() const { return address + 38544; }
  uint32_t speed_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->speed); return uint32_t((memory::IsHandle(address + 38544) ? uint32_t(memory::OwnerLoad(address + 38544, 4)) : guest::LoadU32(address + 38544))); }
  void set_speed_bits(uint32_t v) const { if (auto* d = direct()) { d->speed = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 38544)) memory::OwnerStore(address + 38544, 4, v); else guest::StoreU32(address + 38544, v); }
  float speed() const { return std::bit_cast<float>(speed_bits()); }
  void set_speed(float v) const { set_speed_bits(std::bit_cast<uint32_t>(v)); }
  // delta time (ours): Init's r5 (20), the once-a-tick ring's capacity; the capacity is then the 300 slots
  uint32_t tick_capacity_address() const { return address + 38548; }
  uint32_t tick_capacity_bits() const { if (auto* d = direct()) return d->tick_capacity; return uint32_t((memory::IsHandle(address + 38548) ? uint32_t(memory::OwnerLoad(address + 38548, 4)) : guest::LoadU32(address + 38548))); }
  void set_tick_capacity_bits(uint32_t v) const { if (auto* d = direct()) { d->tick_capacity = v; return; } if (memory::IsHandle(address + 38548)) memory::OwnerStore(address + 38548, 4, v); else guest::StoreU32(address + 38548, v); }
  uint32_t tick_capacity() const { if (auto* d = direct()) return d->tick_capacity; return uint32_t((memory::IsHandle(address + 38548) ? uint32_t(memory::OwnerLoad(address + 38548, 4)) : guest::LoadU32(address + 38548))); }
  void set_tick_capacity(uint32_t v) const { if (auto* d = direct()) { d->tick_capacity = v; return; } if (memory::IsHandle(address + 38548)) memory::OwnerStore(address + 38548, 4, v); else guest::StoreU32(address + 38548, v); }
  // delta time (ours): the ticks' ParticlesC::Update calls counted
  uint32_t tick_serial_address() const { return address + 38552; }
  uint32_t tick_serial_bits() const { if (auto* d = direct()) return d->tick_serial; return uint32_t((memory::IsHandle(address + 38552) ? uint32_t(memory::OwnerLoad(address + 38552, 4)) : guest::LoadU32(address + 38552))); }
  void set_tick_serial_bits(uint32_t v) const { if (auto* d = direct()) { d->tick_serial = v; return; } if (memory::IsHandle(address + 38552)) memory::OwnerStore(address + 38552, 4, v); else guest::StoreU32(address + 38552, v); }
  uint32_t tick_serial() const { if (auto* d = direct()) return d->tick_serial; return uint32_t((memory::IsHandle(address + 38552) ? uint32_t(memory::OwnerLoad(address + 38552, 4)) : guest::LoadU32(address + 38552))); }
  void set_tick_serial(uint32_t v) const { if (auto* d = direct()) { d->tick_serial = v; return; } if (memory::IsHandle(address + 38552)) memory::OwnerStore(address + 38552, 4, v); else guest::StoreU32(address + 38552, v); }
  // delta time (ours): the replay resets' count when last emptied
  uint32_t reset_epoch_address() const { return address + 38556; }
  uint32_t reset_epoch_bits() const { if (auto* d = direct()) return d->reset_epoch; return uint32_t((memory::IsHandle(address + 38556) ? uint32_t(memory::OwnerLoad(address + 38556, 4)) : guest::LoadU32(address + 38556))); }
  void set_reset_epoch_bits(uint32_t v) const { if (auto* d = direct()) { d->reset_epoch = v; return; } if (memory::IsHandle(address + 38556)) memory::OwnerStore(address + 38556, 4, v); else guest::StoreU32(address + 38556, v); }
  uint32_t reset_epoch() const { if (auto* d = direct()) return d->reset_epoch; return uint32_t((memory::IsHandle(address + 38556) ? uint32_t(memory::OwnerLoad(address + 38556, 4)) : guest::LoadU32(address + 38556))); }
  void set_reset_epoch(uint32_t v) const { if (auto* d = direct()) { d->reset_epoch = v; return; } if (memory::IsHandle(address + 38556)) memory::OwnerStore(address + 38556, 4, v); else guest::StoreU32(address + 38556, v); }
  // delta time (ours): bit k set when the tick tick_serial - k emitted in the once-a-tick ring (its life and rand() draws)
  uint32_t tick_emits_address() const { return address + 38560; }
  uint64_t tick_emits_bits() const { if (auto* d = direct()) return d->tick_emits; return uint64_t((memory::IsHandle(address + 38560) ? uint64_t(memory::OwnerLoad(address + 38560, 8)) : guest::LoadU64(address + 38560))); }
  void set_tick_emits_bits(uint64_t v) const { if (auto* d = direct()) { d->tick_emits = v; return; } if (memory::IsHandle(address + 38560)) memory::OwnerStore(address + 38560, 8, v); else guest::StoreU64(address + 38560, v); }
  uint64_t tick_emits() const { if (auto* d = direct()) return d->tick_emits; return uint64_t((memory::IsHandle(address + 38560) ? uint64_t(memory::OwnerLoad(address + 38560, 8)) : guest::LoadU64(address + 38560))); }
  void set_tick_emits(uint64_t v) const { if (auto* d = direct()) { d->tick_emits = v; return; } if (memory::IsHandle(address + 38560)) memory::OwnerStore(address + 38560, 8, v); else guest::StoreU64(address + 38560, v); }
  // delta time (ours): rand() % 3 drawn for the entries of tick serial n, at n % 64
  uint32_t tick_jitter_address() const { return address + 38568; }
  uint8_t* tick_jitter() const { return memory::IsHandle(address) ? static_cast<uint8_t*>(memory::HandleObject(address)) + 38568 : guest::Pointer(address + 38568); }
};

// embedded; measure: -
#pragma pack(push, 1)
struct ParticlesCEntryData {
  float right_x = 0;  // +0
  float right_y = 0;  // +4
  float right_z = 0;  // +8
  float right_w = 0;  // +12
  float up_x = 0;  // +16
  float up_y = 0;  // +20
  float up_z = 0;  // +24
  float up_w = 0;  // +28
  float velocity_x = 0;  // +32
  float velocity_y = 0;  // +36
  float velocity_z = 0;  // +40
  float velocity_w = 0;  // +44
  float position_x = 0;  // +48
  float position_y = 0;  // +52
  float position_z = 0;  // +56
  float position_w = 0;  // +60
  float origin_x = 0;  // +64
  float origin_y = 0;  // +68
  float origin_z = 0;  // +72
  float origin_w = 0;  // +76
  uint32_t red = 0;  // +80
  uint32_t green = 0;  // +84
  uint32_t blue = 0;  // +88
  uint32_t alpha_int = 0;  // +92
  uint32_t shown = 0;  // +96
  float size = 0;  // +100
  float alpha = 0;  // +104
  uint32_t life = 0;  // +108
  uint32_t unknown_112 = 0;  // +112
  float age = 0;  // +116
  float share = 0;  // +120
  uint32_t tick = 0;  // +124
};
#pragma pack(pop)
static_assert(sizeof(ParticlesCEntryData) == 128);
inline constexpr memory::LayoutField kParticlesCEntryFields[] = {{0, 4}, {4, 4}, {8, 4}, {12, 4}, {16, 4}, {20, 4}, {24, 4}, {28, 4}, {32, 4}, {36, 4}, {40, 4}, {44, 4}, {48, 4}, {52, 4}, {56, 4}, {60, 4}, {64, 4}, {68, 4}, {72, 4}, {76, 4}, {80, 4}, {84, 4}, {88, 4}, {92, 4}, {96, 4}, {100, 4}, {104, 4}, {108, 4}, {112, 4}, {116, 4}, {120, 4}, {124, 4}};
inline constexpr memory::Layout kParticlesCEntryLayout = {kParticlesCEntryFields, 32};

struct ParticlesCEntry : View {
  using View::View;
  static constexpr uint32_t kSize = 128;
  static constexpr bool kHost = true;
  static constexpr bool kDual = false;
  ParticlesCEntryData* data() const { return static_cast<ParticlesCEntryData*>(memory::HandleObject(address)); }
  static ParticlesCEntry New() {
    return ParticlesCEntry(memory::MakeHandle(new ParticlesCEntryData(), sizeof(ParticlesCEntryData), "ParticlesCEntry", &kParticlesCEntryLayout));
  }
  template <uint32_t Stride = kSize>
  static ParticlesCEntry NewArray(uint32_t count) {
    static_assert(sizeof(ParticlesCEntryData) == Stride, "an array's stride is the guest size");
    auto* p = static_cast<ParticlesCEntryData*>(::operator new(sizeof(ParticlesCEntryData) * std::max<uint32_t>(count, 1)));
    for (uint32_t i = 0; i < count; i++) new (p + i) ParticlesCEntryData();
    return ParticlesCEntry(memory::MakeHandle(p, sizeof(ParticlesCEntryData) * count, "ParticlesCEntry", &kParticlesCEntryLayout, sizeof(ParticlesCEntryData)));
  }
  ParticlesCEntry at(uint32_t i) const { return ParticlesCEntry(address + i * kSize); }
  void Delete() const { if (address) memory::FreeHandle(address); }
  ParticlesCEntryData* direct() const { return static_cast<ParticlesCEntryData*>(memory::HandleOwn(address, &kParticlesCEntryLayout)); }
  uint64_t load_at(uint32_t offset, uint32_t width) const { if (auto* d = direct()) return memory::LoadOverlay(reinterpret_cast<const uint8_t*>(d), kParticlesCEntryLayout, offset, width); return memory::IsHandle(address + offset) ? memory::OwnerLoad(address + offset, width) : width == 1 ? guest::LoadU8(address + offset) : width == 2 ? guest::LoadU16(address + offset) : width == 4 ? guest::LoadU32(address + offset) : guest::LoadU64(address + offset); }
  void store_at(uint32_t offset, uint32_t width, uint64_t v) const { if (auto* d = direct()) { memory::StoreOverlay(reinterpret_cast<uint8_t*>(d), kParticlesCEntryLayout, offset, width, v); return; } if (memory::IsHandle(address + offset)) memory::OwnerStore(address + offset, width, v); else if (width == 1) guest::StoreU8(address + offset, uint8_t(v)); else if (width == 2) guest::StoreU16(address + offset, uint16_t(v)); else if (width == 4) guest::StoreU32(address + offset, uint32_t(v)); else guest::StoreU64(address + offset, v); }
  // the quad's half width along the camera's right, from Record ((0, 0, 0, 1) at a reset)
  uint32_t right_x_address() const { return address + 0; }
  uint32_t right_x_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->right_x); return uint32_t((memory::IsHandle(address + 0) ? uint32_t(memory::OwnerLoad(address + 0, 4)) : guest::LoadU32(address + 0))); }
  void set_right_x_bits(uint32_t v) const { if (auto* d = direct()) { d->right_x = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 0)) memory::OwnerStore(address + 0, 4, v); else guest::StoreU32(address + 0, v); }
  float right_x() const { return std::bit_cast<float>(right_x_bits()); }
  void set_right_x(float v) const { set_right_x_bits(std::bit_cast<uint32_t>(v)); }
  uint32_t right_y_address() const { return address + 4; }
  uint32_t right_y_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->right_y); return uint32_t((memory::IsHandle(address + 4) ? uint32_t(memory::OwnerLoad(address + 4, 4)) : guest::LoadU32(address + 4))); }
  void set_right_y_bits(uint32_t v) const { if (auto* d = direct()) { d->right_y = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 4)) memory::OwnerStore(address + 4, 4, v); else guest::StoreU32(address + 4, v); }
  float right_y() const { return std::bit_cast<float>(right_y_bits()); }
  void set_right_y(float v) const { set_right_y_bits(std::bit_cast<uint32_t>(v)); }
  uint32_t right_z_address() const { return address + 8; }
  uint32_t right_z_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->right_z); return uint32_t((memory::IsHandle(address + 8) ? uint32_t(memory::OwnerLoad(address + 8, 4)) : guest::LoadU32(address + 8))); }
  void set_right_z_bits(uint32_t v) const { if (auto* d = direct()) { d->right_z = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 8)) memory::OwnerStore(address + 8, 4, v); else guest::StoreU32(address + 8, v); }
  float right_z() const { return std::bit_cast<float>(right_z_bits()); }
  void set_right_z(float v) const { set_right_z_bits(std::bit_cast<uint32_t>(v)); }
  uint32_t right_w_address() const { return address + 12; }
  uint32_t right_w_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->right_w); return uint32_t((memory::IsHandle(address + 12) ? uint32_t(memory::OwnerLoad(address + 12, 4)) : guest::LoadU32(address + 12))); }
  void set_right_w_bits(uint32_t v) const { if (auto* d = direct()) { d->right_w = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 12)) memory::OwnerStore(address + 12, 4, v); else guest::StoreU32(address + 12, v); }
  float right_w() const { return std::bit_cast<float>(right_w_bits()); }
  void set_right_w(float v) const { set_right_w_bits(std::bit_cast<uint32_t>(v)); }
  // the quad's half height, from Record ((0, 0, 0, 1) at a reset)
  uint32_t up_x_address() const { return address + 16; }
  uint32_t up_x_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->up_x); return uint32_t((memory::IsHandle(address + 16) ? uint32_t(memory::OwnerLoad(address + 16, 4)) : guest::LoadU32(address + 16))); }
  void set_up_x_bits(uint32_t v) const { if (auto* d = direct()) { d->up_x = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 16)) memory::OwnerStore(address + 16, 4, v); else guest::StoreU32(address + 16, v); }
  float up_x() const { return std::bit_cast<float>(up_x_bits()); }
  void set_up_x(float v) const { set_up_x_bits(std::bit_cast<uint32_t>(v)); }
  uint32_t up_y_address() const { return address + 20; }
  uint32_t up_y_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->up_y); return uint32_t((memory::IsHandle(address + 20) ? uint32_t(memory::OwnerLoad(address + 20, 4)) : guest::LoadU32(address + 20))); }
  void set_up_y_bits(uint32_t v) const { if (auto* d = direct()) { d->up_y = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 20)) memory::OwnerStore(address + 20, 4, v); else guest::StoreU32(address + 20, v); }
  float up_y() const { return std::bit_cast<float>(up_y_bits()); }
  void set_up_y(float v) const { set_up_y_bits(std::bit_cast<uint32_t>(v)); }
  uint32_t up_z_address() const { return address + 24; }
  uint32_t up_z_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->up_z); return uint32_t((memory::IsHandle(address + 24) ? uint32_t(memory::OwnerLoad(address + 24, 4)) : guest::LoadU32(address + 24))); }
  void set_up_z_bits(uint32_t v) const { if (auto* d = direct()) { d->up_z = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 24)) memory::OwnerStore(address + 24, 4, v); else guest::StoreU32(address + 24, v); }
  float up_z() const { return std::bit_cast<float>(up_z_bits()); }
  void set_up_z(float v) const { set_up_z_bits(std::bit_cast<uint32_t>(v)); }
  uint32_t up_w_address() const { return address + 28; }
  uint32_t up_w_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->up_w); return uint32_t((memory::IsHandle(address + 28) ? uint32_t(memory::OwnerLoad(address + 28, 4)) : guest::LoadU32(address + 28))); }
  void set_up_w_bits(uint32_t v) const { if (auto* d = direct()) { d->up_w = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 28)) memory::OwnerStore(address + 28, 4, v); else guest::StoreU32(address + 28, v); }
  float up_w() const { return std::bit_cast<float>(up_w_bits()); }
  void set_up_w(float v) const { set_up_w_bits(std::bit_cast<uint32_t>(v)); }
  // the emit's position less the emitter's
  uint32_t velocity_x_address() const { return address + 32; }
  uint32_t velocity_x_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->velocity_x); return uint32_t((memory::IsHandle(address + 32) ? uint32_t(memory::OwnerLoad(address + 32, 4)) : guest::LoadU32(address + 32))); }
  void set_velocity_x_bits(uint32_t v) const { if (auto* d = direct()) { d->velocity_x = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 32)) memory::OwnerStore(address + 32, 4, v); else guest::StoreU32(address + 32, v); }
  float velocity_x() const { return std::bit_cast<float>(velocity_x_bits()); }
  void set_velocity_x(float v) const { set_velocity_x_bits(std::bit_cast<uint32_t>(v)); }
  uint32_t velocity_y_address() const { return address + 36; }
  uint32_t velocity_y_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->velocity_y); return uint32_t((memory::IsHandle(address + 36) ? uint32_t(memory::OwnerLoad(address + 36, 4)) : guest::LoadU32(address + 36))); }
  void set_velocity_y_bits(uint32_t v) const { if (auto* d = direct()) { d->velocity_y = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 36)) memory::OwnerStore(address + 36, 4, v); else guest::StoreU32(address + 36, v); }
  float velocity_y() const { return std::bit_cast<float>(velocity_y_bits()); }
  void set_velocity_y(float v) const { set_velocity_y_bits(std::bit_cast<uint32_t>(v)); }
  uint32_t velocity_z_address() const { return address + 40; }
  uint32_t velocity_z_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->velocity_z); return uint32_t((memory::IsHandle(address + 40) ? uint32_t(memory::OwnerLoad(address + 40, 4)) : guest::LoadU32(address + 40))); }
  void set_velocity_z_bits(uint32_t v) const { if (auto* d = direct()) { d->velocity_z = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 40)) memory::OwnerStore(address + 40, 4, v); else guest::StoreU32(address + 40, v); }
  float velocity_z() const { return std::bit_cast<float>(velocity_z_bits()); }
  void set_velocity_z(float v) const { set_velocity_z_bits(std::bit_cast<uint32_t>(v)); }
  uint32_t velocity_w_address() const { return address + 44; }
  uint32_t velocity_w_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->velocity_w); return uint32_t((memory::IsHandle(address + 44) ? uint32_t(memory::OwnerLoad(address + 44, 4)) : guest::LoadU32(address + 44))); }
  void set_velocity_w_bits(uint32_t v) const { if (auto* d = direct()) { d->velocity_w = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 44)) memory::OwnerStore(address + 44, 4, v); else guest::StoreU32(address + 44, v); }
  float velocity_w() const { return std::bit_cast<float>(velocity_w_bits()); }
  void set_velocity_w(float v) const { set_velocity_w_bits(std::bit_cast<uint32_t>(v)); }
  uint32_t position_x_address() const { return address + 48; }
  uint32_t position_x_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->position_x); return uint32_t((memory::IsHandle(address + 48) ? uint32_t(memory::OwnerLoad(address + 48, 4)) : guest::LoadU32(address + 48))); }
  void set_position_x_bits(uint32_t v) const { if (auto* d = direct()) { d->position_x = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 48)) memory::OwnerStore(address + 48, 4, v); else guest::StoreU32(address + 48, v); }
  float position_x() const { return std::bit_cast<float>(position_x_bits()); }
  void set_position_x(float v) const { set_position_x_bits(std::bit_cast<uint32_t>(v)); }
  uint32_t position_y_address() const { return address + 52; }
  uint32_t position_y_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->position_y); return uint32_t((memory::IsHandle(address + 52) ? uint32_t(memory::OwnerLoad(address + 52, 4)) : guest::LoadU32(address + 52))); }
  void set_position_y_bits(uint32_t v) const { if (auto* d = direct()) { d->position_y = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 52)) memory::OwnerStore(address + 52, 4, v); else guest::StoreU32(address + 52, v); }
  float position_y() const { return std::bit_cast<float>(position_y_bits()); }
  void set_position_y(float v) const { set_position_y_bits(std::bit_cast<uint32_t>(v)); }
  uint32_t position_z_address() const { return address + 56; }
  uint32_t position_z_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->position_z); return uint32_t((memory::IsHandle(address + 56) ? uint32_t(memory::OwnerLoad(address + 56, 4)) : guest::LoadU32(address + 56))); }
  void set_position_z_bits(uint32_t v) const { if (auto* d = direct()) { d->position_z = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 56)) memory::OwnerStore(address + 56, 4, v); else guest::StoreU32(address + 56, v); }
  float position_z() const { return std::bit_cast<float>(position_z_bits()); }
  void set_position_z(float v) const { set_position_z_bits(std::bit_cast<uint32_t>(v)); }
  uint32_t position_w_address() const { return address + 60; }
  uint32_t position_w_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->position_w); return uint32_t((memory::IsHandle(address + 60) ? uint32_t(memory::OwnerLoad(address + 60, 4)) : guest::LoadU32(address + 60))); }
  void set_position_w_bits(uint32_t v) const { if (auto* d = direct()) { d->position_w = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 60)) memory::OwnerStore(address + 60, 4, v); else guest::StoreU32(address + 60, v); }
  float position_w() const { return std::bit_cast<float>(position_w_bits()); }
  void set_position_w(float v) const { set_position_w_bits(std::bit_cast<uint32_t>(v)); }
  // where it started (the emitter's position at the emit)
  uint32_t origin_x_address() const { return address + 64; }
  uint32_t origin_x_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->origin_x); return uint32_t((memory::IsHandle(address + 64) ? uint32_t(memory::OwnerLoad(address + 64, 4)) : guest::LoadU32(address + 64))); }
  void set_origin_x_bits(uint32_t v) const { if (auto* d = direct()) { d->origin_x = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 64)) memory::OwnerStore(address + 64, 4, v); else guest::StoreU32(address + 64, v); }
  float origin_x() const { return std::bit_cast<float>(origin_x_bits()); }
  void set_origin_x(float v) const { set_origin_x_bits(std::bit_cast<uint32_t>(v)); }
  uint32_t origin_y_address() const { return address + 68; }
  uint32_t origin_y_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->origin_y); return uint32_t((memory::IsHandle(address + 68) ? uint32_t(memory::OwnerLoad(address + 68, 4)) : guest::LoadU32(address + 68))); }
  void set_origin_y_bits(uint32_t v) const { if (auto* d = direct()) { d->origin_y = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 68)) memory::OwnerStore(address + 68, 4, v); else guest::StoreU32(address + 68, v); }
  float origin_y() const { return std::bit_cast<float>(origin_y_bits()); }
  void set_origin_y(float v) const { set_origin_y_bits(std::bit_cast<uint32_t>(v)); }
  uint32_t origin_z_address() const { return address + 72; }
  uint32_t origin_z_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->origin_z); return uint32_t((memory::IsHandle(address + 72) ? uint32_t(memory::OwnerLoad(address + 72, 4)) : guest::LoadU32(address + 72))); }
  void set_origin_z_bits(uint32_t v) const { if (auto* d = direct()) { d->origin_z = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 72)) memory::OwnerStore(address + 72, 4, v); else guest::StoreU32(address + 72, v); }
  float origin_z() const { return std::bit_cast<float>(origin_z_bits()); }
  void set_origin_z(float v) const { set_origin_z_bits(std::bit_cast<uint32_t>(v)); }
  uint32_t origin_w_address() const { return address + 76; }
  uint32_t origin_w_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->origin_w); return uint32_t((memory::IsHandle(address + 76) ? uint32_t(memory::OwnerLoad(address + 76, 4)) : guest::LoadU32(address + 76))); }
  void set_origin_w_bits(uint32_t v) const { if (auto* d = direct()) { d->origin_w = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 76)) memory::OwnerStore(address + 76, 4, v); else guest::StoreU32(address + 76, v); }
  float origin_w() const { return std::bit_cast<float>(origin_w_bits()); }
  void set_origin_w(float v) const { set_origin_w_bits(std::bit_cast<uint32_t>(v)); }
  // 255 at the emit
  uint32_t red_address() const { return address + 80; }
  uint32_t red_bits() const { if (auto* d = direct()) return d->red; return uint32_t((memory::IsHandle(address + 80) ? uint32_t(memory::OwnerLoad(address + 80, 4)) : guest::LoadU32(address + 80))); }
  void set_red_bits(uint32_t v) const { if (auto* d = direct()) { d->red = v; return; } if (memory::IsHandle(address + 80)) memory::OwnerStore(address + 80, 4, v); else guest::StoreU32(address + 80, v); }
  uint32_t red() const { if (auto* d = direct()) return d->red; return uint32_t((memory::IsHandle(address + 80) ? uint32_t(memory::OwnerLoad(address + 80, 4)) : guest::LoadU32(address + 80))); }
  void set_red(uint32_t v) const { if (auto* d = direct()) { d->red = v; return; } if (memory::IsHandle(address + 80)) memory::OwnerStore(address + 80, 4, v); else guest::StoreU32(address + 80, v); }
  uint32_t green_address() const { return address + 84; }
  uint32_t green_bits() const { if (auto* d = direct()) return d->green; return uint32_t((memory::IsHandle(address + 84) ? uint32_t(memory::OwnerLoad(address + 84, 4)) : guest::LoadU32(address + 84))); }
  void set_green_bits(uint32_t v) const { if (auto* d = direct()) { d->green = v; return; } if (memory::IsHandle(address + 84)) memory::OwnerStore(address + 84, 4, v); else guest::StoreU32(address + 84, v); }
  uint32_t green() const { if (auto* d = direct()) return d->green; return uint32_t((memory::IsHandle(address + 84) ? uint32_t(memory::OwnerLoad(address + 84, 4)) : guest::LoadU32(address + 84))); }
  void set_green(uint32_t v) const { if (auto* d = direct()) { d->green = v; return; } if (memory::IsHandle(address + 84)) memory::OwnerStore(address + 84, 4, v); else guest::StoreU32(address + 84, v); }
  uint32_t blue_address() const { return address + 88; }
  uint32_t blue_bits() const { if (auto* d = direct()) return d->blue; return uint32_t((memory::IsHandle(address + 88) ? uint32_t(memory::OwnerLoad(address + 88, 4)) : guest::LoadU32(address + 88))); }
  void set_blue_bits(uint32_t v) const { if (auto* d = direct()) { d->blue = v; return; } if (memory::IsHandle(address + 88)) memory::OwnerStore(address + 88, 4, v); else guest::StoreU32(address + 88, v); }
  uint32_t blue() const { if (auto* d = direct()) return d->blue; return uint32_t((memory::IsHandle(address + 88) ? uint32_t(memory::OwnerLoad(address + 88, 4)) : guest::LoadU32(address + 88))); }
  void set_blue(uint32_t v) const { if (auto* d = direct()) { d->blue = v; return; } if (memory::IsHandle(address + 88)) memory::OwnerStore(address + 88, 4, v); else guest::StoreU32(address + 88, v); }
  // the alpha (+104) as an integer (fctiwz)
  uint32_t alpha_int_address() const { return address + 92; }
  uint32_t alpha_int_bits() const { if (auto* d = direct()) return d->alpha_int; return uint32_t((memory::IsHandle(address + 92) ? uint32_t(memory::OwnerLoad(address + 92, 4)) : guest::LoadU32(address + 92))); }
  void set_alpha_int_bits(uint32_t v) const { if (auto* d = direct()) { d->alpha_int = v; return; } if (memory::IsHandle(address + 92)) memory::OwnerStore(address + 92, 4, v); else guest::StoreU32(address + 92, v); }
  uint32_t alpha_int() const { if (auto* d = direct()) return d->alpha_int; return uint32_t((memory::IsHandle(address + 92) ? uint32_t(memory::OwnerLoad(address + 92, 4)) : guest::LoadU32(address + 92))); }
  void set_alpha_int(uint32_t v) const { if (auto* d = direct()) { d->alpha_int = v; return; } if (memory::IsHandle(address + 92)) memory::OwnerStore(address + 92, 4, v); else guest::StoreU32(address + 92, v); }
  uint32_t shown_address() const { return address + 96; }
  uint32_t shown_bits() const { if (auto* d = direct()) return d->shown; return uint32_t((memory::IsHandle(address + 96) ? uint32_t(memory::OwnerLoad(address + 96, 4)) : guest::LoadU32(address + 96))); }
  void set_shown_bits(uint32_t v) const { if (auto* d = direct()) { d->shown = v; return; } if (memory::IsHandle(address + 96)) memory::OwnerStore(address + 96, 4, v); else guest::StoreU32(address + 96, v); }
  uint32_t shown() const { if (auto* d = direct()) return d->shown; return uint32_t((memory::IsHandle(address + 96) ? uint32_t(memory::OwnerLoad(address + 96, 4)) : guest::LoadU32(address + 96))); }
  void set_shown(uint32_t v) const { if (auto* d = direct()) { d->shown = v; return; } if (memory::IsHandle(address + 96)) memory::OwnerStore(address + 96, 4, v); else guest::StoreU32(address + 96, v); }
  uint32_t size_address() const { return address + 100; }
  uint32_t size_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->size); return uint32_t((memory::IsHandle(address + 100) ? uint32_t(memory::OwnerLoad(address + 100, 4)) : guest::LoadU32(address + 100))); }
  void set_size_bits(uint32_t v) const { if (auto* d = direct()) { d->size = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 100)) memory::OwnerStore(address + 100, 4, v); else guest::StoreU32(address + 100, v); }
  float size() const { return std::bit_cast<float>(size_bits()); }
  void set_size(float v) const { set_size_bits(std::bit_cast<uint32_t>(v)); }
  uint32_t alpha_address() const { return address + 104; }
  uint32_t alpha_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->alpha); return uint32_t((memory::IsHandle(address + 104) ? uint32_t(memory::OwnerLoad(address + 104, 4)) : guest::LoadU32(address + 104))); }
  void set_alpha_bits(uint32_t v) const { if (auto* d = direct()) { d->alpha = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 104)) memory::OwnerStore(address + 104, 4, v); else guest::StoreU32(address + 104, v); }
  float alpha() const { return std::bit_cast<float>(alpha_bits()); }
  void set_alpha(float v) const { set_alpha_bits(std::bit_cast<uint32_t>(v)); }
  // ticks left
  uint32_t life_address() const { return address + 108; }
  uint32_t life_bits() const { if (auto* d = direct()) return d->life; return uint32_t((memory::IsHandle(address + 108) ? uint32_t(memory::OwnerLoad(address + 108, 4)) : guest::LoadU32(address + 108))); }
  void set_life_bits(uint32_t v) const { if (auto* d = direct()) { d->life = v; return; } if (memory::IsHandle(address + 108)) memory::OwnerStore(address + 108, 4, v); else guest::StoreU32(address + 108, v); }
  uint32_t life() const { if (auto* d = direct()) return d->life; return uint32_t((memory::IsHandle(address + 108) ? uint32_t(memory::OwnerLoad(address + 108, 4)) : guest::LoadU32(address + 108))); }
  void set_life(uint32_t v) const { if (auto* d = direct()) { d->life = v; return; } if (memory::IsHandle(address + 108)) memory::OwnerStore(address + 108, 4, v); else guest::StoreU32(address + 108, v); }
  uint32_t unknown_112_address() const { return address + 112; }
  uint32_t unknown_112_bits() const { if (auto* d = direct()) return d->unknown_112; return uint32_t((memory::IsHandle(address + 112) ? uint32_t(memory::OwnerLoad(address + 112, 4)) : guest::LoadU32(address + 112))); }
  void set_unknown_112_bits(uint32_t v) const { if (auto* d = direct()) { d->unknown_112 = v; return; } if (memory::IsHandle(address + 112)) memory::OwnerStore(address + 112, 4, v); else guest::StoreU32(address + 112, v); }
  uint32_t unknown_112() const { if (auto* d = direct()) return d->unknown_112; return uint32_t((memory::IsHandle(address + 112) ? uint32_t(memory::OwnerLoad(address + 112, 4)) : guest::LoadU32(address + 112))); }
  void set_unknown_112(uint32_t v) const { if (auto* d = direct()) { d->unknown_112 = v; return; } if (memory::IsHandle(address + 112)) memory::OwnerStore(address + 112, 4, v); else guest::StoreU32(address + 112, v); }
  // delta time (ours): ticks since the emit (fractional)
  uint32_t age_address() const { return address + 116; }
  uint32_t age_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->age); return uint32_t((memory::IsHandle(address + 116) ? uint32_t(memory::OwnerLoad(address + 116, 4)) : guest::LoadU32(address + 116))); }
  void set_age_bits(uint32_t v) const { if (auto* d = direct()) { d->age = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 116)) memory::OwnerStore(address + 116, 4, v); else guest::StoreU32(address + 116, v); }
  float age() const { return std::bit_cast<float>(age_bits()); }
  void set_age(float v) const { set_age_bits(std::bit_cast<uint32_t>(v)); }
  // delta time (ours): the ticks this entry stands for (its pass's GetTimeScale)
  uint32_t share_address() const { return address + 120; }
  uint32_t share_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->share); return uint32_t((memory::IsHandle(address + 120) ? uint32_t(memory::OwnerLoad(address + 120, 4)) : guest::LoadU32(address + 120))); }
  void set_share_bits(uint32_t v) const { if (auto* d = direct()) { d->share = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 120)) memory::OwnerStore(address + 120, 4, v); else guest::StoreU32(address + 120, v); }
  float share() const { return std::bit_cast<float>(share_bits()); }
  void set_share(float v) const { set_share_bits(std::bit_cast<uint32_t>(v)); }
  // delta time (ours): the tick serial it was emitted in (its rand() % 3)
  uint32_t tick_address() const { return address + 124; }
  uint32_t tick_bits() const { if (auto* d = direct()) return d->tick; return uint32_t((memory::IsHandle(address + 124) ? uint32_t(memory::OwnerLoad(address + 124, 4)) : guest::LoadU32(address + 124))); }
  void set_tick_bits(uint32_t v) const { if (auto* d = direct()) { d->tick = v; return; } if (memory::IsHandle(address + 124)) memory::OwnerStore(address + 124, 4, v); else guest::StoreU32(address + 124, v); }
  uint32_t tick() const { if (auto* d = direct()) return d->tick; return uint32_t((memory::IsHandle(address + 124) ? uint32_t(memory::OwnerLoad(address + 124, 4)) : guest::LoadU32(address + 124))); }
  void set_tick(uint32_t v) const { if (auto* d = direct()) { d->tick = v; return; } if (memory::IsHandle(address + 124)) memory::OwnerStore(address + 124, 4, v); else guest::StoreU32(address + 124, v); }
};

// embedded; measure: -
struct OverlaySpriteEntry : View {
  using View::View;
  static constexpr uint32_t kSize = 132;
  // a vector, (0, 0, 0, 1) at a reset
  uint32_t unknown_0_address() const { return address + 0; }
  // a vector, (0, 0, 0, 1) at a reset
  uint32_t unknown_16_address() const { return address + 16; }
  // a vector
  uint32_t velocity_address() const { return address + 32; }
  // a vector
  uint32_t position_address() const { return address + 48; }
  // a vector, (0, 0, 0, 1) at a reset
  uint32_t unknown_64_address() const { return address + 64; }
  uint32_t red() const { return guest::LoadU32(address + 80); }
  void set_red(uint32_t v) const { guest::StoreU32(address + 80, v); }
  uint32_t red_address() const { return address + 80; }
  uint32_t green() const { return guest::LoadU32(address + 84); }
  void set_green(uint32_t v) const { guest::StoreU32(address + 84, v); }
  uint32_t green_address() const { return address + 84; }
  uint32_t blue() const { return guest::LoadU32(address + 88); }
  void set_blue(uint32_t v) const { guest::StoreU32(address + 88, v); }
  uint32_t blue_address() const { return address + 88; }
  // the alpha (+104) as an integer (fctiwz)
  uint32_t alpha_int() const { return guest::LoadU32(address + 92); }
  void set_alpha_int(uint32_t v) const { guest::StoreU32(address + 92, v); }
  uint32_t alpha_int_address() const { return address + 92; }
  uint32_t shown() const { return guest::LoadU32(address + 96); }
  void set_shown(uint32_t v) const { guest::StoreU32(address + 96, v); }
  uint32_t shown_address() const { return address + 96; }
  float size() const { return guest::LoadFloat(address + 100); }
  void set_size(float v) const { guest::StoreFloat(address + 100, v); }
  uint32_t size_address() const { return address + 100; }
  float alpha() const { return guest::LoadFloat(address + 104); }
  void set_alpha(float v) const { guest::StoreFloat(address + 104, v); }
  uint32_t alpha_address() const { return address + 104; }
  // ticks left (an age counting up for the marker)
  uint32_t life() const { return guest::LoadU32(address + 108); }
  void set_life(uint32_t v) const { guest::StoreU32(address + 108, v); }
  uint32_t life_address() const { return address + 108; }
  // the texture: the marker's kind 0-3; the car-model sprite's state (1-8, +336); 0 for the light sprite
  uint32_t kind() const { return guest::LoadU32(address + 112); }
  void set_kind(uint32_t v) const { guest::StoreU32(address + 112, v); }
  uint32_t kind_address() const { return address + 112; }
  // 4 at a reset; the light sprite's rand() % 4 when shown
  uint32_t unknown_116() const { return guest::LoadU32(address + 116); }
  void set_unknown_116(uint32_t v) const { guest::StoreU32(address + 116, v); }
  uint32_t unknown_116_address() const { return address + 116; }
  // the car-model sprite's (9 at a reset)
  uint32_t unknown_120() const { return guest::LoadU32(address + 120); }
  void set_unknown_120(uint32_t v) const { guest::StoreU32(address + 120, v); }
  uint32_t unknown_120_address() const { return address + 120; }
  // the car-model sprite's (12 at a reset)
  uint32_t unknown_124() const { return guest::LoadU32(address + 124); }
  void set_unknown_124(uint32_t v) const { guest::StoreU32(address + 124, v); }
  uint32_t unknown_124_address() const { return address + 124; }
  // the car-model sprite's (0 at a reset)
  uint32_t unknown_128() const { return guest::LoadU32(address + 128); }
  void set_unknown_128(uint32_t v) const { guest::StoreU32(address + 128, v); }
  uint32_t unknown_128_address() const { return address + 128; }
};

// allocated; measure: -
struct LightSprite : View {
  using View::View;
  static constexpr uint32_t kSize = 288;
  static constexpr uint32_t kVtable = 0x82008444;
  uint32_t vtable() const { return guest::LoadU32(address + 0); }
  void set_vtable(uint32_t v) const { guest::StoreU32(address + 0, v); }
  uint32_t vtable_address() const { return address + 0; }
  // nine texture table entries' addresses
  uint32_t textures_address() const { return address + 104; }
  template <typename T = OverlayParams>
  T params() const { return T(guest::LoadU32(address + 140)); }
  void set_params(const View& v) const { guest::StoreU32(address + 140, v.address); }
  void set_params(uint32_t v) const { guest::StoreU32(address + 140, v); }
  uint32_t params_address() const { return address + 140; }
  // an OverlaySpriteEntry
  uint32_t sprite_address() const { return address + 144; }
  // a vector, (0, 0, 0, 1) at a reset
  uint32_t unknown_272_address() const { return address + 272; }
};

// allocated; measure: -
struct Marker : View {
  using View::View;
  static constexpr uint32_t kSize = 304;
  static constexpr uint32_t kVtable = 0x82008784;
  uint32_t vtable() const { return guest::LoadU32(address + 0); }
  void set_vtable(uint32_t v) const { guest::StoreU32(address + 0, v); }
  uint32_t vtable_address() const { return address + 0; }
  // four texture table entries' addresses
  uint32_t textures_address() const { return address + 104; }
  template <typename T = OverlayParams>
  T params() const { return T(guest::LoadU32(address + 120)); }
  void set_params(const View& v) const { guest::StoreU32(address + 120, v.address); }
  void set_params(uint32_t v) const { guest::StoreU32(address + 120, v); }
  uint32_t params_address() const { return address + 120; }
  // an OverlaySpriteEntry
  uint32_t sprite_address() const { return address + 128; }
  uint32_t view_mode() const { return guest::LoadU32(address + 256); }
  void set_view_mode(uint32_t v) const { guest::StoreU32(address + 256, v); }
  uint32_t view_mode_address() const { return address + 256; }
  // a vector
  uint32_t camera_position_address() const { return address + 272; }
  // 1 for the camera-facing quad
  uint32_t facing() const { return guest::LoadU32(address + 288); }
  void set_facing(uint32_t v) const { guest::StoreU32(address + 288, v); }
  uint32_t facing_address() const { return address + 288; }
};

// allocated; measure: -
struct ModelSprite : View {
  using View::View;
  static constexpr uint32_t kSize = 576;
  static constexpr uint32_t kVtable = 0x820084E8;
  uint32_t vtable() const { return guest::LoadU32(address + 0); }
  void set_vtable(uint32_t v) const { guest::StoreU32(address + 0, v); }
  uint32_t vtable_address() const { return address + 0; }
  // Init's r5 as a float
  float unknown_104() const { return guest::LoadFloat(address + 104); }
  void set_unknown_104(float v) const { guest::StoreFloat(address + 104, v); }
  uint32_t unknown_104_address() const { return address + 104; }
  // 25 texture table entries' addresses
  uint32_t textures_address() const { return address + 108; }
  template <typename T = OverlayParams>
  T params() const { return T(guest::LoadU32(address + 208)); }
  void set_params(const View& v) const { guest::StoreU32(address + 208, v.address); }
  void set_params(uint32_t v) const { guest::StoreU32(address + 208, v); }
  uint32_t params_address() const { return address + 208; }
  // an OverlaySpriteEntry
  uint32_t sprite_address() const { return address + 224; }
  // a vector, (0, 0, 0, 1) at a reset
  uint32_t unknown_368_address() const { return address + 368; }
  // a vector, (0, 0, 0, 1) at a reset
  uint32_t unknown_384_address() const { return address + 384; }
  // -1 at a reset
  int32_t unknown_404() const { return int32_t(guest::LoadU32(address + 404)); }
  void set_unknown_404(int32_t v) const { guest::StoreU32(address + 404, uint32_t(v)); }
  uint32_t unknown_404_address() const { return address + 404; }
  // -1 at a reset
  int32_t unknown_408() const { return int32_t(guest::LoadU32(address + 408)); }
  void set_unknown_408(int32_t v) const { guest::StoreU32(address + 408, uint32_t(v)); }
  uint32_t unknown_408_address() const { return address + 408; }
  // ten vectors, (0, 0, 0, 1) at a reset
  uint32_t unknown_416_address() const { return address + 416; }
};

// embedded; measure: Sprite, Line::RecordFlat.r4
struct OverlaySprite : View {
  using View::View;
  static constexpr uint32_t kSize = 144;
  // a 4x4 matrix (identity at ResetStyle2)
  uint32_t matrix_address() const { return address + 0; }
  // drawn only when 0
  uint32_t skip() const { return guest::LoadU32(address + 64); }
  void set_skip(uint32_t v) const { guest::StoreU32(address + 64, v); }
  uint32_t skip_address() const { return address + 64; }
  // a render state mode, 0-5
  uint32_t blend_mode() const { return guest::LoadU32(address + 68); }
  void set_blend_mode(uint32_t v) const { guest::StoreU32(address + 68, v); }
  uint32_t blend_mode_address() const { return address + 68; }
  // a render state mode, 0-3 (2 at ResetStyle2)
  uint32_t address_mode() const { return guest::LoadU32(address + 72); }
  void set_address_mode(uint32_t v) const { guest::StoreU32(address + 72, v); }
  uint32_t address_mode_address() const { return address + 72; }
  // four corners (x, y, z, w); 1.0 in the first two's w at ResetStyle2
  uint32_t corners_address() const { return address + 80; }
  // from LineSprite (power-graph)
  float end0_x() const { return guest::LoadFloat(address + 80); }
  void set_end0_x(float v) const { guest::StoreFloat(address + 80, v); }
  uint32_t end0_x_address() const { return address + 80; }
  // from LineSprite (power-graph)
  float end0_y() const { return guest::LoadFloat(address + 84); }
  void set_end0_y(float v) const { guest::StoreFloat(address + 84, v); }
  uint32_t end0_y_address() const { return address + 84; }
  // from LineSprite (power-graph)
  float end0_z() const { return guest::LoadFloat(address + 88); }
  void set_end0_z(float v) const { guest::StoreFloat(address + 88, v); }
  uint32_t end0_z_address() const { return address + 88; }
  // from LineSprite (power-graph)
  float end1_x() const { return guest::LoadFloat(address + 96); }
  void set_end1_x(float v) const { guest::StoreFloat(address + 96, v); }
  uint32_t end1_x_address() const { return address + 96; }
  // from LineSprite (power-graph)
  float end1_y() const { return guest::LoadFloat(address + 100); }
  void set_end1_y(float v) const { guest::StoreFloat(address + 100, v); }
  uint32_t end1_y_address() const { return address + 100; }
  // from LineSprite (power-graph)
  float end1_z() const { return guest::LoadFloat(address + 104); }
  void set_end1_z(float v) const { guest::StoreFloat(address + 104, v); }
  uint32_t end1_z_address() const { return address + 104; }
  // 0 to 255 (from LineSprite, power-graph)
  uint32_t end0_red() const { return guest::LoadU32(address + 112); }
  void set_end0_red(uint32_t v) const { guest::StoreU32(address + 112, v); }
  uint32_t end0_red_address() const { return address + 112; }
  // end0_red's low byte, as Line::RecordFlat reads it (from LineSprite, power-graph)
  uint8_t end0_red_byte() const { return guest::LoadU8(address + 115); }
  void set_end0_red_byte(uint8_t v) const { guest::StoreU8(address + 115, v); }
  uint32_t end0_red_byte_address() const { return address + 115; }
  // from LineSprite (power-graph)
  uint32_t end0_green() const { return guest::LoadU32(address + 116); }
  void set_end0_green(uint32_t v) const { guest::StoreU32(address + 116, v); }
  uint32_t end0_green_address() const { return address + 116; }
  // from LineSprite (power-graph)
  uint8_t end0_green_byte() const { return guest::LoadU8(address + 119); }
  void set_end0_green_byte(uint8_t v) const { guest::StoreU8(address + 119, v); }
  uint32_t end0_green_byte_address() const { return address + 119; }
  // from LineSprite (power-graph)
  uint32_t end0_blue() const { return guest::LoadU32(address + 120); }
  void set_end0_blue(uint32_t v) const { guest::StoreU32(address + 120, v); }
  uint32_t end0_blue_address() const { return address + 120; }
  // from LineSprite (power-graph)
  uint8_t end0_blue_byte() const { return guest::LoadU8(address + 123); }
  void set_end0_blue_byte(uint8_t v) const { guest::StoreU8(address + 123, v); }
  uint32_t end0_blue_byte_address() const { return address + 123; }
  // shifted into the vertex color's top byte (from LineSprite, power-graph)
  uint32_t end0_alpha() const { return guest::LoadU32(address + 124); }
  void set_end0_alpha(uint32_t v) const { guest::StoreU32(address + 124, v); }
  uint32_t end0_alpha_address() const { return address + 124; }
  // from LineSprite (power-graph)
  uint32_t end1_red() const { return guest::LoadU32(address + 128); }
  void set_end1_red(uint32_t v) const { guest::StoreU32(address + 128, v); }
  uint32_t end1_red_address() const { return address + 128; }
  // from LineSprite (power-graph)
  uint8_t end1_red_byte() const { return guest::LoadU8(address + 131); }
  void set_end1_red_byte(uint8_t v) const { guest::StoreU8(address + 131, v); }
  uint32_t end1_red_byte_address() const { return address + 131; }
  // from LineSprite (power-graph)
  uint32_t end1_green() const { return guest::LoadU32(address + 132); }
  void set_end1_green(uint32_t v) const { guest::StoreU32(address + 132, v); }
  uint32_t end1_green_address() const { return address + 132; }
  // from LineSprite (power-graph)
  uint8_t end1_green_byte() const { return guest::LoadU8(address + 135); }
  void set_end1_green_byte(uint8_t v) const { guest::StoreU8(address + 135, v); }
  uint32_t end1_green_byte_address() const { return address + 135; }
  // from LineSprite (power-graph)
  uint32_t end1_blue() const { return guest::LoadU32(address + 136); }
  void set_end1_blue(uint32_t v) const { guest::StoreU32(address + 136, v); }
  uint32_t end1_blue_address() const { return address + 136; }
  // from LineSprite (power-graph)
  uint8_t end1_blue_byte() const { return guest::LoadU8(address + 139); }
  void set_end1_blue_byte(uint8_t v) const { guest::StoreU8(address + 139, v); }
  uint32_t end1_blue_byte_address() const { return address + 139; }
  // from LineSprite (power-graph)
  uint32_t end1_alpha() const { return guest::LoadU32(address + 140); }
  void set_end1_alpha(uint32_t v) const { guest::StoreU32(address + 140, v); }
  uint32_t end1_alpha_address() const { return address + 140; }
};

// embedded; measure: RaceMode@+157552
struct RaceOverlaysAt157552 : View {
  using View::View;
  static constexpr uint32_t kSize = 4;
  uint32_t unknown_0() const { return guest::LoadU32(address + 0); }
  void set_unknown_0(uint32_t v) const { guest::StoreU32(address + 0, v); }
  uint32_t unknown_0_address() const { return address + 0; }
};

// embedded; measure: RaceOverlays::OnUpdate.r3@+9608
struct RaceOverlaysAt9608 : View {
  using View::View;
  static constexpr uint32_t kSize = 4;
  uint32_t unknown_0() const { return guest::LoadU32(address + 0); }
  void set_unknown_0(uint32_t v) const { guest::StoreU32(address + 0, v); }
  uint32_t unknown_0_address() const { return address + 0; }
};

// embedded; measure: sub_8215E158.r3@+9608
struct RaceOverlaysAt9608_2 : View {
  using View::View;
  static constexpr uint32_t kSize = 4;
  uint32_t unknown_0() const { return guest::LoadU32(address + 0); }
  void set_unknown_0(uint32_t v) const { guest::StoreU32(address + 0, v); }
  uint32_t unknown_0_address() const { return address + 0; }
};

// embedded; measure: sub_8215E680.r3@+9608
struct RaceOverlaysAt9608_3 : View {
  using View::View;
  static constexpr uint32_t kSize = 8;
  uint32_t unknown_0() const { return guest::LoadU32(address + 0); }
  void set_unknown_0(uint32_t v) const { guest::StoreU32(address + 0, v); }
  uint32_t unknown_0_address() const { return address + 0; }
  uint32_t unknown_4() const { return guest::LoadU32(address + 4); }
  void set_unknown_4(uint32_t v) const { guest::StoreU32(address + 4, v); }
  uint32_t unknown_4_address() const { return address + 4; }
};

// embedded; measure: sub_8215E6C0.r3@+9608
struct RaceOverlaysAt9608_4 : View {
  using View::View;
  static constexpr uint32_t kSize = 12;
  uint32_t unknown_0() const { return guest::LoadU32(address + 0); }
  void set_unknown_0(uint32_t v) const { guest::StoreU32(address + 0, v); }
  uint32_t unknown_0_address() const { return address + 0; }
  uint32_t unknown_4() const { return guest::LoadU32(address + 4); }
  void set_unknown_4(uint32_t v) const { guest::StoreU32(address + 4, v); }
  uint32_t unknown_4_address() const { return address + 4; }
  uint32_t unknown_8() const { return guest::LoadU32(address + 8); }
  void set_unknown_8(uint32_t v) const { guest::StoreU32(address + 8, v); }
  uint32_t unknown_8_address() const { return address + 8; }
};

// embedded; measure: sub_8215E6C0.r3@+9608.+0
struct CarOverlaysPart : View {
  using View::View;
  static constexpr uint32_t kSize = 108;
  uint32_t unknown_0() const { return guest::LoadU32(address + 0); }
  void set_unknown_0(uint32_t v) const { guest::StoreU32(address + 0, v); }
  uint32_t unknown_0_address() const { return address + 0; }
  uint32_t unknown_24() const { return guest::LoadU32(address + 24); }
  void set_unknown_24(uint32_t v) const { guest::StoreU32(address + 24, v); }
  uint32_t unknown_24_address() const { return address + 24; }
  uint32_t unknown_104() const { return guest::LoadU32(address + 104); }
  void set_unknown_104(uint32_t v) const { guest::StoreU32(address + 104, v); }
  uint32_t unknown_104_address() const { return address + 104; }
};

// embedded; measure: sub_8215E6C0.r3@+9608.+4
struct CarOverlaysPart_2 : View {
  using View::View;
  static constexpr uint32_t kSize = 4;
  uint32_t unknown_0() const { return guest::LoadU32(address + 0); }
  void set_unknown_0(uint32_t v) const { guest::StoreU32(address + 0, v); }
  uint32_t unknown_0_address() const { return address + 0; }
};

// embedded; measure: sub_8215E6C0.r3@+9608.+4.+0
struct OverlayVtablePart : View {
  using View::View;
  static constexpr uint32_t kSize = 28;
  uint32_t unknown_24() const { return guest::LoadU32(address + 24); }
  void set_unknown_24(uint32_t v) const { guest::StoreU32(address + 24, v); }
  uint32_t unknown_24_address() const { return address + 24; }
};

// allocated; measure: -
struct CarOverlaysTextureFile : View {
  using View::View;
  static constexpr uint32_t kSize = 0;
  static CarOverlaysTextureFile New(uint32_t size) { return CarOverlaysTextureFile(memory::NewBlob(size, "CarOverlaysTextureFile")); }
  void Delete() const { if (address) memory::FreeHandle(address); }
};

// The image words docs/functions/race-overlays.md's code uses.
struct RaceOverlaysGlobals {
  // 0.0
  static float zero() { return guest::LoadFloat(0x82000A34u); }
  static void set_zero(float v) { guest::StoreFloat(0x82000A34u, v); }
  static constexpr uint32_t zero_address() { return 0x82000A34u; }
  // 1.0
  static float one() { return guest::LoadFloat(0x82000A30u); }
  static void set_one(float v) { guest::StoreFloat(0x82000A30u, v); }
  static constexpr uint32_t one_address() { return 0x82000A30u; }
  // the race data (racer records from +48, the race mode at +0xA3AF4)
  static uint32_t race_data() { return guest::LoadU32(0x826C5B2Cu); }
  static void set_race_data(uint32_t v) { guest::StoreU32(0x826C5B2Cu, v); }
  static constexpr uint32_t race_data_address() { return 0x826C5B2Cu; }
  // OverlayViewportEntry, 12 bytes each
  static uint32_t viewport_entries() { return guest::LoadU32(0x82008558u); }
  static void set_viewport_entries(uint32_t v) { guest::StoreU32(0x82008558u, v); }
  static constexpr uint32_t viewport_entries_address() { return 0x82008558u; }
  // pairs of words, 8 bytes each
  static uint32_t viewport_pairs() { return guest::LoadU32(0x820085A0u); }
  static void set_viewport_pairs(uint32_t v) { guest::StoreU32(0x820085A0u, v); }
  static constexpr uint32_t viewport_pairs_address() { return 0x820085A0u; }
  // the viewports (camera-modes.toml)
  static uint32_t viewport_owners() { return guest::LoadU32(0x826C2CE8u); }
  static void set_viewport_owners(uint32_t v) { guest::StoreU32(0x826C2CE8u, v); }
  static constexpr uint32_t viewport_owners_address() { return 0x826C2CE8u; }
  // the camera passes (592 bytes each, cameras.toml)
  static uint32_t camera_passes() { return guest::LoadU32(0x826BAC00u); }
  static void set_camera_passes(uint32_t v) { guest::StoreU32(0x826BAC00u, v); }
  static constexpr uint32_t camera_passes_address() { return 0x826BAC00u; }
  // the sprite recorders' render queue (Overlays::SetRenderTargets)
  static uint32_t render_queue() { return guest::LoadU32(0x826C5D5Cu); }
  static void set_render_queue(uint32_t v) { guest::StoreU32(0x826C5D5Cu, v); }
  static constexpr uint32_t render_queue_address() { return 0x826C5D5Cu; }
  // the sprite recorders' command list
  static uint32_t command_list() { return guest::LoadU32(0x826C5D60u); }
  static void set_command_list(uint32_t v) { guest::StoreU32(0x826C5D60u, v); }
  static constexpr uint32_t command_list_address() { return 0x826C5D60u; }
  // the game's own rand's seed
  static uint32_t rand_seed() { return guest::LoadU32(0x82638188u); }
  static void set_rand_seed(uint32_t v) { guest::StoreU32(0x82638188u, v); }
  static constexpr uint32_t rand_seed_address() { return 0x82638188u; }
  // probably 1/32,767
  static float rand_scale() { return guest::LoadFloat(0x82002BD4u); }
  static void set_rand_scale(float v) { guest::StoreFloat(0x82002BD4u, v); }
  static constexpr uint32_t rand_scale_address() { return 0x82002BD4u; }
  static float axle_scale() { return guest::LoadFloat(0x82001FBCu); }
  static void set_axle_scale(float v) { guest::StoreFloat(0x82001FBCu, v); }
  static constexpr uint32_t axle_scale_address() { return 0x82001FBCu; }
  static float marker_slope() { return guest::LoadFloat(0x82002FB0u); }
  static void set_marker_slope(float v) { guest::StoreFloat(0x82002FB0u, v); }
  static constexpr uint32_t marker_slope_address() { return 0x82002FB0u; }
  static float marker_most_size() { return guest::LoadFloat(0x82002C3Cu); }
  static void set_marker_most_size(float v) { guest::StoreFloat(0x82002C3Cu, v); }
  static constexpr uint32_t marker_most_size_address() { return 0x82002C3Cu; }
  static float marker_least_size() { return guest::LoadFloat(0x82002568u); }
  static void set_marker_least_size(float v) { guest::StoreFloat(0x82002568u, v); }
  static constexpr uint32_t marker_least_size_address() { return 0x82002568u; }
  static float trail_most_width() { return guest::LoadFloat(0x82000C44u); }
  static void set_trail_most_width(float v) { guest::StoreFloat(0x82000C44u, v); }
  static constexpr uint32_t trail_most_width_address() { return 0x82000C44u; }
  // the trails' side scale, particle effect B's spread, the sparks' size scale
  static float half() { return guest::LoadFloat(0x82001BE4u); }
  static void set_half(float v) { guest::StoreFloat(0x82001BE4u, v); }
  static constexpr uint32_t half_address() { return 0x82001BE4u; }
  static float particles_b_size_scale() { return guest::LoadFloat(0x82008540u); }
  static void set_particles_b_size_scale(float v) { guest::StoreFloat(0x82008540u, v); }
  static constexpr uint32_t particles_b_size_scale_address() { return 0x82008540u; }
  // a random angle's low end
  static float angle_low() { return guest::LoadFloat(0x820029C4u); }
  static void set_angle_low(float v) { guest::StoreFloat(0x820029C4u, v); }
  static constexpr uint32_t angle_low_address() { return 0x820029C4u; }
  // a random angle's high end
  static float angle_high() { return guest::LoadFloat(0x82002240u); }
  static void set_angle_high(float v) { guest::StoreFloat(0x82002240u, v); }
  static constexpr uint32_t angle_high_address() { return 0x82002240u; }
  static float spread_low() { return guest::LoadFloat(0x82006908u); }
  static void set_spread_low(float v) { guest::StoreFloat(0x82006908u, v); }
  static constexpr uint32_t spread_low_address() { return 0x82006908u; }
  static float spread_high() { return guest::LoadFloat(0x82002208u); }
  static void set_spread_high(float v) { guest::StoreFloat(0x82002208u, v); }
  static constexpr uint32_t spread_high_address() { return 0x82002208u; }
  // the sparks' spread and the smoke's growth from the speed
  static float speed_scale() { return guest::LoadFloat(0x820029E4u); }
  static void set_speed_scale(float v) { guest::StoreFloat(0x820029E4u, v); }
  static constexpr uint32_t speed_scale_address() { return 0x820029E4u; }
  static float sparks_most_spread() { return guest::LoadFloat(0x82002C50u); }
  static void set_sparks_most_spread(float v) { guest::StoreFloat(0x82002C50u, v); }
  static constexpr uint32_t sparks_most_spread_address() { return 0x82002C50u; }
  static float sparks_mode_factor() { return guest::LoadFloat(0x820035B0u); }
  static void set_sparks_mode_factor(float v) { guest::StoreFloat(0x820035B0u, v); }
  static constexpr uint32_t sparks_mode_factor_address() { return 0x820035B0u; }
  static float sparks_limit_high() { return guest::LoadFloat(0x820021E4u); }
  static void set_sparks_limit_high(float v) { guest::StoreFloat(0x820021E4u, v); }
  static constexpr uint32_t sparks_limit_high_address() { return 0x820021E4u; }
  // the sparks' limit low end, the smoke's frame scale, the trails' width scale
  static float frame_scale() { return guest::LoadFloat(0x820021E8u); }
  static void set_frame_scale(float v) { guest::StoreFloat(0x820021E8u, v); }
  static constexpr uint32_t frame_scale_address() { return 0x820021E8u; }
  static float sparks_step() { return guest::LoadFloat(0x82002674u); }
  static void set_sparks_step(float v) { guest::StoreFloat(0x82002674u, v); }
  static constexpr uint32_t sparks_step_address() { return 0x82002674u; }
  static float sparks_speed_out() { return guest::LoadFloat(0x82002204u); }
  static void set_sparks_speed_out(float v) { guest::StoreFloat(0x82002204u, v); }
  static constexpr uint32_t sparks_speed_out_address() { return 0x82002204u; }
  static float sparks_speed_in() { return guest::LoadFloat(0x820087B8u); }
  static void set_sparks_speed_in(float v) { guest::StoreFloat(0x820087B8u, v); }
  static constexpr uint32_t sparks_speed_in_address() { return 0x820087B8u; }
  static float sparks_rise_state0() { return guest::LoadFloat(0x820087B0u); }
  static void set_sparks_rise_state0(float v) { guest::StoreFloat(0x820087B0u, v); }
  static constexpr uint32_t sparks_rise_state0_address() { return 0x820087B0u; }
  static float sparks_rise_state2() { return guest::LoadFloat(0x820087B4u); }
  static void set_sparks_rise_state2(float v) { guest::StoreFloat(0x820087B4u, v); }
  static constexpr uint32_t sparks_rise_state2_address() { return 0x820087B4u; }
  static float smoke_growth_high() { return guest::LoadFloat(0x82002C4Cu); }
  static void set_smoke_growth_high(float v) { guest::StoreFloat(0x82002C4Cu, v); }
  static constexpr uint32_t smoke_growth_high_address() { return 0x82002C4Cu; }
  static float smoke_rise_high() { return guest::LoadFloat(0x820029D4u); }
  static void set_smoke_rise_high(float v) { guest::StoreFloat(0x820029D4u, v); }
  static constexpr uint32_t smoke_rise_high_address() { return 0x820029D4u; }
  static float smoke_drift_scale() { return guest::LoadFloat(0x820086F0u); }
  static void set_smoke_drift_scale(float v) { guest::StoreFloat(0x820086F0u, v); }
  static constexpr uint32_t smoke_drift_scale_address() { return 0x820086F0u; }
  static float smoke_drift_high() { return guest::LoadFloat(0x82002C48u); }
  static void set_smoke_drift_high(float v) { guest::StoreFloat(0x82002C48u, v); }
  static constexpr uint32_t smoke_drift_high_address() { return 0x82002C48u; }
  static float smoke_radius_base() { return guest::LoadFloat(0x8200222Cu); }
  static void set_smoke_radius_base(float v) { guest::StoreFloat(0x8200222Cu, v); }
  static constexpr uint32_t smoke_radius_base_address() { return 0x8200222Cu; }
  static float smoke_count_scale() { return guest::LoadFloat(0x820029ECu); }
  static void set_smoke_count_scale(float v) { guest::StoreFloat(0x820029ECu, v); }
  static constexpr uint32_t smoke_count_scale_address() { return 0x820029ECu; }
  static float smoke_radius_scale() { return guest::LoadFloat(0x820086ECu); }
  static void set_smoke_radius_scale(float v) { guest::StoreFloat(0x820086ECu, v); }
  static constexpr uint32_t smoke_radius_scale_address() { return 0x820086ECu; }
  // a puff's size at a reset
  static float smoke_puff_size() { return guest::LoadFloat(0x82002A90u); }
  static void set_smoke_puff_size(float v) { guest::StoreFloat(0x82002A90u, v); }
  static constexpr uint32_t smoke_puff_size_address() { return 0x82002A90u; }
  static float particles_b_most_speed() { return guest::LoadFloat(0x82002A34u); }
  static void set_particles_b_most_speed(float v) { guest::StoreFloat(0x82002A34u, v); }
  static constexpr uint32_t particles_b_most_speed_address() { return 0x82002A34u; }
  static float particles_b_least_speed() { return guest::LoadFloat(0x82002A3Cu); }
  static void set_particles_b_least_speed(float v) { guest::StoreFloat(0x82002A3Cu, v); }
  static constexpr uint32_t particles_b_least_speed_address() { return 0x82002A3Cu; }
  static float particles_c_speed_scale() { return guest::LoadFloat(0x82002BF0u); }
  static void set_particles_c_speed_scale(float v) { guest::StoreFloat(0x82002BF0u, v); }
  static constexpr uint32_t particles_c_speed_scale_address() { return 0x82002BF0u; }
  static float particles_c_pull_scale() { return guest::LoadFloat(0x8200874Cu); }
  static void set_particles_c_pull_scale(float v) { guest::StoreFloat(0x8200874Cu, v); }
  static constexpr uint32_t particles_c_pull_scale_address() { return 0x8200874Cu; }
  // a vector added to the wheels' contacts
  static float contact_offset() { return guest::LoadFloat(0x826C5D40u); }
  static void set_contact_offset(float v) { guest::StoreFloat(0x826C5D40u, v); }
  static constexpr uint32_t contact_offset_address() { return 0x826C5D40u; }
  // a vector added to the trails' points
  static float trail_lift() { return guest::LoadFloat(0x82616F40u); }
  static void set_trail_lift(float v) { guest::StoreFloat(0x82616F40u, v); }
  static constexpr uint32_t trail_lift_address() { return 0x82616F40u; }
  static float smoke_spin_scale() { return guest::LoadFloat(0x8200805Cu); }
  static void set_smoke_spin_scale(float v) { guest::StoreFloat(0x8200805Cu, v); }
  static constexpr uint32_t smoke_spin_scale_address() { return 0x8200805Cu; }
  static float smoke_slip_scale() { return guest::LoadFloat(0x82008060u); }
  static void set_smoke_slip_scale(float v) { guest::StoreFloat(0x82008060u, v); }
  static constexpr uint32_t smoke_slip_scale_address() { return 0x82008060u; }
  static float smoke_spin_most() { return guest::LoadFloat(0x82002C38u); }
  static void set_smoke_spin_most(float v) { guest::StoreFloat(0x82002C38u, v); }
  static constexpr uint32_t smoke_spin_most_address() { return 0x82002C38u; }
  static float smoke_slip_most() { return guest::LoadFloat(0x820029D0u); }
  static void set_smoke_slip_most(float v) { guest::StoreFloat(0x820029D0u, v); }
  static constexpr uint32_t smoke_slip_most_address() { return 0x820029D0u; }
  // ModelSprite::Entry's tables (9 words each)
  static uint32_t model_sprite_kind1() { return guest::LoadU32(0x82616CC4u); }
  static void set_model_sprite_kind1(uint32_t v) { guest::StoreU32(0x82616CC4u, v); }
  static constexpr uint32_t model_sprite_kind1_address() { return 0x82616CC4u; }
  static uint32_t model_sprite_kind2() { return guest::LoadU32(0x82616CE8u); }
  static void set_model_sprite_kind2(uint32_t v) { guest::StoreU32(0x82616CE8u, v); }
  static constexpr uint32_t model_sprite_kind2_address() { return 0x82616CE8u; }
  static uint32_t model_sprite_kind345() { return guest::LoadU32(0x82616D0Cu); }
  static void set_model_sprite_kind345(uint32_t v) { guest::StoreU32(0x82616D0Cu, v); }
  static constexpr uint32_t model_sprite_kind345_address() { return 0x82616D0Cu; }
  static uint32_t model_sprite_kind6() { return guest::LoadU32(0x82616D30u); }
  static void set_model_sprite_kind6(uint32_t v) { guest::StoreU32(0x82616D30u, v); }
  static constexpr uint32_t model_sprite_kind6_address() { return 0x82616D30u; }
  static uint32_t model_sprite_kind7() { return guest::LoadU32(0x82616D54u); }
  static void set_model_sprite_kind7(uint32_t v) { guest::StoreU32(0x82616D54u, v); }
  static constexpr uint32_t model_sprite_kind7_address() { return 0x82616D54u; }
  static uint32_t model_sprite_kind8() { return guest::LoadU32(0x82616D78u); }
  static void set_model_sprite_kind8(uint32_t v) { guest::StoreU32(0x82616D78u, v); }
  static constexpr uint32_t model_sprite_kind8_address() { return 0x82616D78u; }
  static uint32_t model_sprite_other() { return guest::LoadU32(0x826C5CF0u); }
  static void set_model_sprite_other(uint32_t v) { guest::StoreU32(0x826C5CF0u, v); }
  static constexpr uint32_t model_sprite_other_address() { return 0x826C5CF0u; }
};

}  // namespace schema
