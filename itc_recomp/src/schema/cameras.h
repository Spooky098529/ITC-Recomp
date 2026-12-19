// The views of docs/functions/cameras.md's types (docs/archived_docs/e5-native.md, step 2):
// written by itc_recomp/tools/schema_gen.py from itc_recomp/schema/cameras.toml.
// Don't edit it by hand: edit the schema and run the tool again.

#pragma once

#include "schema/types.h"

namespace schema {

// embedded; measure: CameraPass, Camera, Billboards.+0
struct CameraPass : View {
  using View::View;
  static constexpr uint32_t kSize = 592;
  // 0x82001EC0 (Camera); 0x820027B0 for AppCameraCamera
  template <typename T = CameraVtable>
  T vtable() const { return T(guest::LoadU32(address + 0)); }
  void set_vtable(const View& v) const { guest::StoreU32(address + 0, v.address); }
  void set_vtable(uint32_t v) const { guest::StoreU32(address + 0, v); }
  uint32_t vtable_address() const { return address + 0; }
  // the view matrix (4x4 floats, row-major, row vectors)
  uint32_t view_address() const { return address + 16; }
  // the projection (Camera::BuildProjection)
  uint32_t projection_address() const { return address + 80; }
  // view x projection (Matrix::Multiply)
  uint32_t view_projection_address() const { return address + 144; }
  // Camera::Update's view as built, then copied to +16
  uint32_t view_built_address() const { return address + 208; }
  // the position Camera::Update builds the view from (w 1.0); x and y as one doubleword (the originals' ld/std copies)
  uint64_t position_xy() const { return guest::LoadU64(address + 272); }
  void set_position_xy(uint64_t v) const { guest::StoreU64(address + 272, v); }
  uint32_t position_xy_address() const { return address + 272; }
  // the position Camera::Update builds the view from (w 1.0)
  float position_x() const { return guest::LoadFloat(address + 272); }
  void set_position_x(float v) const { guest::StoreFloat(address + 272, v); }
  uint32_t position_x_address() const { return address + 272; }
  float position_y() const { return guest::LoadFloat(address + 276); }
  void set_position_y(float v) const { guest::StoreFloat(address + 276, v); }
  uint32_t position_y_address() const { return address + 276; }
  // z and w as one doubleword
  uint64_t position_zw() const { return guest::LoadU64(address + 280); }
  void set_position_zw(uint64_t v) const { guest::StoreU64(address + 280, v); }
  uint32_t position_zw_address() const { return address + 280; }
  float position_z() const { return guest::LoadFloat(address + 280); }
  void set_position_z(float v) const { guest::StoreFloat(address + 280, v); }
  uint32_t position_z_address() const { return address + 280; }
  float position_w() const { return guest::LoadFloat(address + 284); }
  void set_position_w(float v) const { guest::StoreFloat(address + 284, v); }
  uint32_t position_w_address() const { return address + 284; }
  // the Euler angles: x turns by RotateX, y by RotateY, z by RotateZ (negated); x and y as one doubleword (the originals' ld/std copies)
  uint64_t angles_xy() const { return guest::LoadU64(address + 288); }
  void set_angles_xy(uint64_t v) const { guest::StoreU64(address + 288, v); }
  uint32_t angles_xy_address() const { return address + 288; }
  // the Euler angles: x turns by RotateX, y by RotateY, z by RotateZ (negated)
  float angles_x() const { return guest::LoadFloat(address + 288); }
  void set_angles_x(float v) const { guest::StoreFloat(address + 288, v); }
  uint32_t angles_x_address() const { return address + 288; }
  float angles_y() const { return guest::LoadFloat(address + 292); }
  void set_angles_y(float v) const { guest::StoreFloat(address + 292, v); }
  uint32_t angles_y_address() const { return address + 292; }
  // z and w as one doubleword
  uint64_t angles_zw() const { return guest::LoadU64(address + 296); }
  void set_angles_zw(uint64_t v) const { guest::StoreU64(address + 296, v); }
  uint32_t angles_zw_address() const { return address + 296; }
  float angles_z() const { return guest::LoadFloat(address + 296); }
  void set_angles_z(float v) const { guest::StoreFloat(address + 296, v); }
  uint32_t angles_z_address() const { return address + 296; }
  float angles_w() const { return guest::LoadFloat(address + 300); }
  void set_angles_w(float v) const { guest::StoreFloat(address + 300, v); }
  uint32_t angles_w_address() const { return address + 300; }
  // a 4x4 matrix, probably (Camera::Camera sets its rows' fourth words to 1.0)
  uint32_t unknown_304_address() const { return address + 304; }
  // radians, wrapped into [-pi, pi]
  float field_of_view() const { return guest::LoadFloat(address + 368); }
  void set_field_of_view(float v) const { guest::StoreFloat(address + 368, v); }
  uint32_t field_of_view_address() const { return address + 368; }
  // Camera::Update: +380 x 0.5 / the half field of view's cosine polynomial x its sine polynomial
  float view_scale() const { return guest::LoadFloat(address + 372); }
  void set_view_scale(float v) const { guest::StoreFloat(address + 372, v); }
  uint32_t view_scale_address() const { return address + 372; }
  // the viewport's width
  float width() const { return guest::LoadFloat(address + 376); }
  void set_width(float v) const { guest::StoreFloat(address + 376, v); }
  uint32_t width_address() const { return address + 376; }
  // the viewport's height
  float height() const { return guest::LoadFloat(address + 380); }
  void set_height(float v) const { guest::StoreFloat(address + 380, v); }
  uint32_t height_address() const { return address + 380; }
  // the near plane
  float near() const { return guest::LoadFloat(address + 384); }
  void set_near(float v) const { guest::StoreFloat(address + 384, v); }
  uint32_t near_address() const { return address + 384; }
  // the far plane
  float far() const { return guest::LoadFloat(address + 388); }
  void set_far(float v) const { guest::StoreFloat(address + 388, v); }
  uint32_t far_address() const { return address + 388; }
  // width / height
  float aspect() const { return guest::LoadFloat(address + 392); }
  void set_aspect(float v) const { guest::StoreFloat(address + 392, v); }
  uint32_t aspect_address() const { return address + 392; }
  // the eye (CameraPass::FromViewport: a viewport entry's +16); x and y as one doubleword (the originals' ld/std copies)
  uint64_t eye_xy() const { return guest::LoadU64(address + 400); }
  void set_eye_xy(uint64_t v) const { guest::StoreU64(address + 400, v); }
  uint32_t eye_xy_address() const { return address + 400; }
  // the eye (CameraPass::FromViewport: a viewport entry's +16)
  float eye_x() const { return guest::LoadFloat(address + 400); }
  void set_eye_x(float v) const { guest::StoreFloat(address + 400, v); }
  uint32_t eye_x_address() const { return address + 400; }
  float eye_y() const { return guest::LoadFloat(address + 404); }
  void set_eye_y(float v) const { guest::StoreFloat(address + 404, v); }
  uint32_t eye_y_address() const { return address + 404; }
  // z and w as one doubleword
  uint64_t eye_zw() const { return guest::LoadU64(address + 408); }
  void set_eye_zw(uint64_t v) const { guest::StoreU64(address + 408, v); }
  uint32_t eye_zw_address() const { return address + 408; }
  float eye_z() const { return guest::LoadFloat(address + 408); }
  void set_eye_z(float v) const { guest::StoreFloat(address + 408, v); }
  uint32_t eye_z_address() const { return address + 408; }
  float eye_w() const { return guest::LoadFloat(address + 412); }
  void set_eye_w(float v) const { guest::StoreFloat(address + 412, v); }
  uint32_t eye_w_address() const { return address + 412; }
  // the target; x and y as one doubleword (the originals' ld/std copies)
  uint64_t target_xy() const { return guest::LoadU64(address + 416); }
  void set_target_xy(uint64_t v) const { guest::StoreU64(address + 416, v); }
  uint32_t target_xy_address() const { return address + 416; }
  // the target
  float target_x() const { return guest::LoadFloat(address + 416); }
  void set_target_x(float v) const { guest::StoreFloat(address + 416, v); }
  uint32_t target_x_address() const { return address + 416; }
  float target_y() const { return guest::LoadFloat(address + 420); }
  void set_target_y(float v) const { guest::StoreFloat(address + 420, v); }
  uint32_t target_y_address() const { return address + 420; }
  // z and w as one doubleword
  uint64_t target_zw() const { return guest::LoadU64(address + 424); }
  void set_target_zw(uint64_t v) const { guest::StoreU64(address + 424, v); }
  uint32_t target_zw_address() const { return address + 424; }
  float target_z() const { return guest::LoadFloat(address + 424); }
  void set_target_z(float v) const { guest::StoreFloat(address + 424, v); }
  uint32_t target_z_address() const { return address + 424; }
  float target_w() const { return guest::LoadFloat(address + 428); }
  void set_target_w(float v) const { guest::StoreFloat(address + 428, v); }
  uint32_t target_w_address() const { return address + 428; }
  // the up; x and y as one doubleword (the originals' ld/std copies)
  uint64_t up_xy() const { return guest::LoadU64(address + 432); }
  void set_up_xy(uint64_t v) const { guest::StoreU64(address + 432, v); }
  uint32_t up_xy_address() const { return address + 432; }
  // the up
  float up_x() const { return guest::LoadFloat(address + 432); }
  void set_up_x(float v) const { guest::StoreFloat(address + 432, v); }
  uint32_t up_x_address() const { return address + 432; }
  float up_y() const { return guest::LoadFloat(address + 436); }
  void set_up_y(float v) const { guest::StoreFloat(address + 436, v); }
  uint32_t up_y_address() const { return address + 436; }
  // z and w as one doubleword
  uint64_t up_zw() const { return guest::LoadU64(address + 440); }
  void set_up_zw(uint64_t v) const { guest::StoreU64(address + 440, v); }
  uint32_t up_zw_address() const { return address + 440; }
  float up_z() const { return guest::LoadFloat(address + 440); }
  void set_up_z(float v) const { guest::StoreFloat(address + 440, v); }
  uint32_t up_z_address() const { return address + 440; }
  float up_w() const { return guest::LoadFloat(address + 444); }
  void set_up_w(float v) const { guest::StoreFloat(address + 444, v); }
  uint32_t up_w_address() const { return address + 444; }
  // Matrix::RotateZ's angle on the view
  float roll() const { return guest::LoadFloat(address + 448); }
  void set_roll(float v) const { guest::StoreFloat(address + 448, v); }
  uint32_t roll_address() const { return address + 448; }
  // CameraPass::Update: target - eye, normalized (w 1.0); x and y as one doubleword (the originals' ld/std copies)
  uint64_t forward_xy() const { return guest::LoadU64(address + 464); }
  void set_forward_xy(uint64_t v) const { guest::StoreU64(address + 464, v); }
  uint32_t forward_xy_address() const { return address + 464; }
  // CameraPass::Update: target - eye, normalized (w 1.0)
  float forward_x() const { return guest::LoadFloat(address + 464); }
  void set_forward_x(float v) const { guest::StoreFloat(address + 464, v); }
  uint32_t forward_x_address() const { return address + 464; }
  float forward_y() const { return guest::LoadFloat(address + 468); }
  void set_forward_y(float v) const { guest::StoreFloat(address + 468, v); }
  uint32_t forward_y_address() const { return address + 468; }
  // z and w as one doubleword
  uint64_t forward_zw() const { return guest::LoadU64(address + 472); }
  void set_forward_zw(uint64_t v) const { guest::StoreU64(address + 472, v); }
  uint32_t forward_zw_address() const { return address + 472; }
  float forward_z() const { return guest::LoadFloat(address + 472); }
  void set_forward_z(float v) const { guest::StoreFloat(address + 472, v); }
  uint32_t forward_z_address() const { return address + 472; }
  float forward_w() const { return guest::LoadFloat(address + 476); }
  void set_forward_w(float v) const { guest::StoreFloat(address + 476, v); }
  uint32_t forward_w_address() const { return address + 476; }
  // CameraPass::Update: the forward crossed with +432, normalized (stvx)
  uint32_t up_again_address() const { return address + 480; }
  uint32_t viewport_x() const { return guest::LoadU32(address + 496); }
  void set_viewport_x(uint32_t v) const { guest::StoreU32(address + 496, v); }
  uint32_t viewport_x_address() const { return address + 496; }
  uint32_t viewport_y() const { return guest::LoadU32(address + 500); }
  void set_viewport_y(uint32_t v) const { guest::StoreU32(address + 500, v); }
  uint32_t viewport_y_address() const { return address + 500; }
  // pixels (Camera::SetViewportSize's width)
  uint32_t viewport_width() const { return guest::LoadU32(address + 504); }
  void set_viewport_width(uint32_t v) const { guest::StoreU32(address + 504, v); }
  uint32_t viewport_width_address() const { return address + 504; }
  // pixels; CameraPass::SetZoom reads it signed
  uint32_t viewport_height() const { return guest::LoadU32(address + 508); }
  void set_viewport_height(uint32_t v) const { guest::StoreU32(address + 508, v); }
  uint32_t viewport_height_address() const { return address + 508; }
  // 0 (CameraPass::Init)
  uint32_t unknown_512() const { return guest::LoadU32(address + 512); }
  void set_unknown_512(uint32_t v) const { guest::StoreU32(address + 512, v); }
  uint32_t unknown_512_address() const { return address + 512; }
  // CameraPass::SetZoom: the field of view is atan(height x 0.5 / zoom)
  float zoom() const { return guest::LoadFloat(address + 516); }
  void set_zoom(float v) const { guest::StoreFloat(address + 516, v); }
  uint32_t zoom_address() const { return address + 516; }
  // the float at 0x82000A30 (CameraPass::Init)
  float unknown_520() const { return guest::LoadFloat(address + 520); }
  void set_unknown_520(float v) const { guest::StoreFloat(address + 520, v); }
  uint32_t unknown_520_address() const { return address + 520; }
  // the float at 0x82000A30, 0x82001FD0 for type 0 (CameraPass::Init)
  float unknown_524() const { return guest::LoadFloat(address + 524); }
  void set_unknown_524(float v) const { guest::StoreFloat(address + 524, v); }
  uint32_t unknown_524_address() const { return address + 524; }
  // the float at 0x82000A34 (CameraPass::Init)
  float unknown_528() const { return guest::LoadFloat(address + 528); }
  void set_unknown_528(float v) const { guest::StoreFloat(address + 528, v); }
  uint32_t unknown_528_address() const { return address + 528; }
  // the float at 0x82001FD8 (CameraPass::Init)
  float unknown_532() const { return guest::LoadFloat(address + 532); }
  void set_unknown_532(float v) const { guest::StoreFloat(address + 532, v); }
  uint32_t unknown_532_address() const { return address + 532; }
  // the float at 0x82001FD4 (CameraPass::Init)
  float unknown_536() const { return guest::LoadFloat(address + 536); }
  void set_unknown_536(float v) const { guest::StoreFloat(address + 536, v); }
  uint32_t unknown_536_address() const { return address + 536; }
  // the float at 0x82001FD4 (CameraPass::Init)
  float unknown_540() const { return guest::LoadFloat(address + 540); }
  void set_unknown_540(float v) const { guest::StoreFloat(address + 540, v); }
  uint32_t unknown_540_address() const { return address + 540; }
  // the near plane CameraPass::Init copies to +384
  float init_near() const { return guest::LoadFloat(address + 544); }
  void set_init_near(float v) const { guest::StoreFloat(address + 544, v); }
  uint32_t init_near_address() const { return address + 544; }
  // the far plane CameraPass::Init copies to +388
  float init_far() const { return guest::LoadFloat(address + 548); }
  void set_init_far(float v) const { guest::StoreFloat(address + 548, v); }
  uint32_t init_far_address() const { return address + 548; }
  // 1 for types 1 to 3, else 0 (CameraPass::Init)
  uint32_t unknown_552() const { return guest::LoadU32(address + 552); }
  void set_unknown_552(uint32_t v) const { guest::StoreU32(address + 552, v); }
  uint32_t unknown_552_address() const { return address + 552; }
  // 0 (CameraPass::Init)
  uint32_t unknown_556() const { return guest::LoadU32(address + 556); }
  void set_unknown_556(uint32_t v) const { guest::StoreU32(address + 556, v); }
  uint32_t unknown_556_address() const { return address + 556; }
  // 1 (CameraPass::Init)
  uint32_t unknown_560() const { return guest::LoadU32(address + 560); }
  void set_unknown_560(uint32_t v) const { guest::StoreU32(address + 560, v); }
  uint32_t unknown_560_address() const { return address + 560; }
  // 0xFF000000, 0 for type 19
  uint32_t clear_color() const { return guest::LoadU32(address + 564); }
  void set_clear_color(uint32_t v) const { guest::StoreU32(address + 564, v); }
  uint32_t clear_color_address() const { return address + 564; }
  // 1 (CameraPass::Init)
  uint32_t unknown_568() const { return guest::LoadU32(address + 568); }
  void set_unknown_568(uint32_t v) const { guest::StoreU32(address + 568, v); }
  uint32_t unknown_568_address() const { return address + 568; }
  // an unsigned integer, recorded as a float
  uint32_t clear_depth() const { return guest::LoadU32(address + 572); }
  void set_clear_depth(uint32_t v) const { guest::StoreU32(address + 572, v); }
  uint32_t clear_depth_address() const { return address + 572; }
  // 0 for none
  template <typename T = CameraSurface>
  T color_surface() const { return T(guest::LoadU32(address + 576)); }
  void set_color_surface(const View& v) const { guest::StoreU32(address + 576, v.address); }
  void set_color_surface(uint32_t v) const { guest::StoreU32(address + 576, v); }
  uint32_t color_surface_address() const { return address + 576; }
  // 0 for none
  template <typename T = CameraSurface>
  T depth_surface() const { return T(guest::LoadU32(address + 580)); }
  void set_depth_surface(const View& v) const { guest::StoreU32(address + 580, v.address); }
  void set_depth_surface(uint32_t v) const { guest::StoreU32(address + 580, v); }
  uint32_t depth_surface_address() const { return address + 580; }
  // 0 to 20: sets the viewport, planes, clear and render targets
  uint32_t type() const { return guest::LoadU32(address + 584); }
  void set_type(uint32_t v) const { guest::StoreU32(address + 584, v); }
  uint32_t type_address() const { return address + 584; }
  // 1 when RecordBegins and RecordEnds record it
  uint32_t enabled() const { return guest::LoadU32(address + 588); }
  void set_enabled(uint32_t v) const { guest::StoreU32(address + 588, v); }
  uint32_t enabled_address() const { return address + 588; }
};

// file; measure: CameraPass.+0, AppCamera.+28.+0, [826BB540]
struct CameraVtable : View {
  using View::View;
  static constexpr uint32_t kSize = 20;
  // slot 0: Camera::SetViewportSize (sub_82593500)
  uint32_t set_viewport_size() const { return guest::LoadU32(address + 0); }
  void set_set_viewport_size(uint32_t v) const { guest::StoreU32(address + 0, v); }
  uint32_t set_viewport_size_address() const { return address + 0; }
  // slot 1: Camera::SetFieldOfView (sub_82593278)
  uint32_t set_field_of_view() const { return guest::LoadU32(address + 4); }
  void set_set_field_of_view(uint32_t v) const { guest::StoreU32(address + 4, v); }
  uint32_t set_field_of_view_address() const { return address + 4; }
  // slot 2: Camera::Update (sub_82593568)
  uint32_t update() const { return guest::LoadU32(address + 8); }
  void set_update(uint32_t v) const { guest::StoreU32(address + 8, v); }
  uint32_t update_address() const { return address + 8; }
  // slot 3: sub_825C8390 in AppCameraCamera's vtable
  uint32_t slot_3() const { return guest::LoadU32(address + 12); }
  void set_slot_3(uint32_t v) const { guest::StoreU32(address + 12, v); }
  uint32_t slot_3_address() const { return address + 12; }
  // slot 4: sub_8209FB80, never run
  uint32_t destructor() const { return guest::LoadU32(address + 16); }
  void set_destructor(uint32_t v) const { guest::StoreU32(address + 16, v); }
  uint32_t destructor_address() const { return address + 16; }
};

// embedded; measure: Device::CreateSurface.ret
struct CameraSurface : View {
  using View::View;
  static constexpr uint32_t kSize = 48;
  // the surface's EDRAM tiles x 5120 (SurfaceHeader::Set); the pass's depth surface starts after its color one (+44 / 5120 tiles)
  uint32_t edram_bytes() const { return guest::LoadU32(address + 44); }
  void set_edram_bytes(uint32_t v) const { guest::StoreU32(address + 44, v); }
  uint32_t edram_bytes_address() const { return address + 44; }
};

// allocated; measure: new<48>@sub_822A5C50
struct CameraCubeFaceSurface : View {
  using View::View;
  static constexpr uint32_t kSize = 48;
  uint32_t unknown_0() const { return guest::LoadU32(address + 0); }
  void set_unknown_0(uint32_t v) const { guest::StoreU32(address + 0, v); }
  uint32_t unknown_0_address() const { return address + 0; }
  uint32_t unknown_4() const { return guest::LoadU32(address + 4); }
  void set_unknown_4(uint32_t v) const { guest::StoreU32(address + 4, v); }
  uint32_t unknown_4_address() const { return address + 4; }
  uint32_t unknown_20() const { return guest::LoadU32(address + 20); }
  void set_unknown_20(uint32_t v) const { guest::StoreU32(address + 20, v); }
  uint32_t unknown_20_address() const { return address + 20; }
  // probably the cube map it's a face of
  View texture() const { return View(guest::LoadU32(address + 24)); }
  void set_texture(uint32_t v) const { guest::StoreU32(address + 24, v); }
  uint32_t texture_address() const { return address + 24; }
  uint32_t unknown_28() const { return guest::LoadU32(address + 28); }
  void set_unknown_28(uint32_t v) const { guest::StoreU32(address + 28, v); }
  uint32_t unknown_28_address() const { return address + 28; }
};

// allocated; measure: AppCamera
#pragma pack(push, 1)
struct AppCameraData {
  uint32_t vtable = 0;  // +0
  uint32_t unknown_4 = 0;  // +4
  uint32_t vtable_8 = 0;  // +8
  uint32_t vtable_12 = 0;  // +12
  uint32_t service = 0;  // +16
  uint8_t pad_20[8] = {};
  uint32_t camera = 0;  // +28
  uint32_t list = 0;  // +32
  uint8_t pad_36[12] = {};
  uint8_t unknown_48[32] = {};  // +48, guest order
  uint8_t pad_80[16] = {};
  uint8_t unknown_96[64] = {};  // +96, guest order
  uint8_t unknown_160[64] = {};  // +160, guest order
  uint8_t pad_224[16] = {};
  uint8_t unknown_240[64] = {};  // +240, guest order
  uint8_t pad_304[12] = {};
  uint32_t unknown_316 = 0;  // +316
  uint32_t unknown_320 = 0;  // +320
  uint32_t unknown_324 = 0;  // +324
  uint32_t unknown_328 = 0;  // +328
  uint32_t unknown_332 = 0;  // +332
  uint32_t unknown_336 = 0;  // +336
  uint32_t unknown_340 = 0;  // +340
  uint32_t unknown_344 = 0;  // +344
  uint8_t pad_348[20] = {};
};
#pragma pack(pop)
static_assert(sizeof(AppCameraData) == 368);
inline constexpr memory::LayoutField kAppCameraFields[] = {{0, 4}, {4, 4}, {8, 4}, {12, 4}, {16, 4}, {28, 4}, {32, 4}, {316, 4}, {320, 4}, {324, 4}, {328, 4}, {332, 4}, {336, 4}, {340, 4}, {344, 4}};
inline constexpr memory::Layout kAppCameraLayout = {kAppCameraFields, 15};

struct AppCamera : View {
  using View::View;
  static constexpr uint32_t kSize = 368;
  static constexpr bool kHost = true;
  static constexpr bool kDual = false;
  static constexpr uint32_t kVtable = 0x820026B8;
  AppCameraData* data() const { return static_cast<AppCameraData*>(memory::HandleObject(address)); }
  static AppCamera New() {
    return AppCamera(memory::MakeHandle(new AppCameraData(), sizeof(AppCameraData), "AppCamera", &kAppCameraLayout));
  }
  template <uint32_t Stride = kSize>
  static AppCamera NewArray(uint32_t count) {
    static_assert(sizeof(AppCameraData) == Stride, "an array's stride is the guest size");
    auto* p = static_cast<AppCameraData*>(::operator new(sizeof(AppCameraData) * std::max<uint32_t>(count, 1)));
    for (uint32_t i = 0; i < count; i++) new (p + i) AppCameraData();
    return AppCamera(memory::MakeHandle(p, sizeof(AppCameraData) * count, "AppCamera", &kAppCameraLayout, sizeof(AppCameraData)));
  }
  AppCamera at(uint32_t i) const { return AppCamera(address + i * kSize); }
  void Delete() const { if (address) memory::FreeHandle(address); }
  AppCameraData* direct() const { return static_cast<AppCameraData*>(memory::HandleOwn(address, &kAppCameraLayout)); }
  uint64_t load_at(uint32_t offset, uint32_t width) const { if (auto* d = direct()) return memory::LoadOverlay(reinterpret_cast<const uint8_t*>(d), kAppCameraLayout, offset, width); return memory::IsHandle(address + offset) ? memory::OwnerLoad(address + offset, width) : width == 1 ? guest::LoadU8(address + offset) : width == 2 ? guest::LoadU16(address + offset) : width == 4 ? guest::LoadU32(address + offset) : guest::LoadU64(address + offset); }
  void store_at(uint32_t offset, uint32_t width, uint64_t v) const { if (auto* d = direct()) { memory::StoreOverlay(reinterpret_cast<uint8_t*>(d), kAppCameraLayout, offset, width, v); return; } if (memory::IsHandle(address + offset)) memory::OwnerStore(address + offset, width, v); else if (width == 1) guest::StoreU8(address + offset, uint8_t(v)); else if (width == 2) guest::StoreU16(address + offset, uint16_t(v)); else if (width == 4) guest::StoreU32(address + offset, uint32_t(v)); else guest::StoreU64(address + offset, v); }
  // 0x820026B8
  uint32_t vtable_address() const { return address + 0; }
  uint32_t vtable_bits() const { if (auto* d = direct()) return d->vtable; return uint32_t((memory::IsHandle(address + 0) ? uint32_t(memory::OwnerLoad(address + 0, 4)) : guest::LoadU32(address + 0))); }
  void set_vtable_bits(uint32_t v) const { if (auto* d = direct()) { d->vtable = v; return; } if (memory::IsHandle(address + 0)) memory::OwnerStore(address + 0, 4, v); else guest::StoreU32(address + 0, v); }
  uint32_t vtable() const { if (auto* d = direct()) return d->vtable; return uint32_t((memory::IsHandle(address + 0) ? uint32_t(memory::OwnerLoad(address + 0, 4)) : guest::LoadU32(address + 0))); }
  void set_vtable(uint32_t v) const { if (auto* d = direct()) { d->vtable = v; return; } if (memory::IsHandle(address + 0)) memory::OwnerStore(address + 0, 4, v); else guest::StoreU32(address + 0, v); }
  // 0 (AppCamera::AppCamera)
  uint32_t unknown_4_address() const { return address + 4; }
  uint32_t unknown_4_bits() const { if (auto* d = direct()) return d->unknown_4; return uint32_t((memory::IsHandle(address + 4) ? uint32_t(memory::OwnerLoad(address + 4, 4)) : guest::LoadU32(address + 4))); }
  void set_unknown_4_bits(uint32_t v) const { if (auto* d = direct()) { d->unknown_4 = v; return; } if (memory::IsHandle(address + 4)) memory::OwnerStore(address + 4, 4, v); else guest::StoreU32(address + 4, v); }
  uint32_t unknown_4() const { if (auto* d = direct()) return d->unknown_4; return uint32_t((memory::IsHandle(address + 4) ? uint32_t(memory::OwnerLoad(address + 4, 4)) : guest::LoadU32(address + 4))); }
  void set_unknown_4(uint32_t v) const { if (auto* d = direct()) { d->unknown_4 = v; return; } if (memory::IsHandle(address + 4)) memory::OwnerStore(address + 4, 4, v); else guest::StoreU32(address + 4, v); }
  // 0x820026A8 (0x82002680 first)
  uint32_t vtable_8_address() const { return address + 8; }
  uint32_t vtable_8_bits() const { if (auto* d = direct()) return d->vtable_8; return uint32_t((memory::IsHandle(address + 8) ? uint32_t(memory::OwnerLoad(address + 8, 4)) : guest::LoadU32(address + 8))); }
  void set_vtable_8_bits(uint32_t v) const { if (auto* d = direct()) { d->vtable_8 = v; return; } if (memory::IsHandle(address + 8)) memory::OwnerStore(address + 8, 4, v); else guest::StoreU32(address + 8, v); }
  uint32_t vtable_8() const { if (auto* d = direct()) return d->vtable_8; return uint32_t((memory::IsHandle(address + 8) ? uint32_t(memory::OwnerLoad(address + 8, 4)) : guest::LoadU32(address + 8))); }
  void set_vtable_8(uint32_t v) const { if (auto* d = direct()) { d->vtable_8 = v; return; } if (memory::IsHandle(address + 8)) memory::OwnerStore(address + 8, 4, v); else guest::StoreU32(address + 8, v); }
  // 0x8200269C (0x82002690 first)
  uint32_t vtable_12_address() const { return address + 12; }
  uint32_t vtable_12_bits() const { if (auto* d = direct()) return d->vtable_12; return uint32_t((memory::IsHandle(address + 12) ? uint32_t(memory::OwnerLoad(address + 12, 4)) : guest::LoadU32(address + 12))); }
  void set_vtable_12_bits(uint32_t v) const { if (auto* d = direct()) { d->vtable_12 = v; return; } if (memory::IsHandle(address + 12)) memory::OwnerStore(address + 12, 4, v); else guest::StoreU32(address + 12, v); }
  uint32_t vtable_12() const { if (auto* d = direct()) return d->vtable_12; return uint32_t((memory::IsHandle(address + 12) ? uint32_t(memory::OwnerLoad(address + 12, 4)) : guest::LoadU32(address + 12))); }
  void set_vtable_12(uint32_t v) const { if (auto* d = direct()) { d->vtable_12 = v; return; } if (memory::IsHandle(address + 12)) memory::OwnerStore(address + 12, 4, v); else guest::StoreU32(address + 12, v); }
  // the block's +4 (the app's +4)
  uint32_t service_address() const { return address + 16; }
  uint32_t service_bits() const { if (auto* d = direct()) return d->service; return uint32_t((memory::IsHandle(address + 16) ? uint32_t(memory::OwnerLoad(address + 16, 4)) : guest::LoadU32(address + 16))); }
  void set_service_bits(uint32_t v) const { if (auto* d = direct()) { d->service = v; return; } if (memory::IsHandle(address + 16)) memory::OwnerStore(address + 16, 4, v); else guest::StoreU32(address + 16, v); }
  template <typename T = AppCameraService>
  T service() const { return T(service_bits()); }
  void set_service(const View& w) const { set_service_bits(w.address); }
  void set_service(uint32_t v) const { set_service_bits(v); }
  // or 0
  uint32_t camera_address() const { return address + 28; }
  uint32_t camera_bits() const { if (auto* d = direct()) return d->camera; return uint32_t((memory::IsHandle(address + 28) ? uint32_t(memory::OwnerLoad(address + 28, 4)) : guest::LoadU32(address + 28))); }
  void set_camera_bits(uint32_t v) const { if (auto* d = direct()) { d->camera = v; return; } if (memory::IsHandle(address + 28)) memory::OwnerStore(address + 28, 4, v); else guest::StoreU32(address + 28, v); }
  template <typename T = AppCameraCamera>
  T camera() const { return T(camera_bits()); }
  void set_camera(const View& w) const { set_camera_bits(w.address); }
  void set_camera(uint32_t v) const { set_camera_bits(v); }
  // or 0
  uint32_t list_address() const { return address + 32; }
  uint32_t list_bits() const { if (auto* d = direct()) return d->list; return uint32_t((memory::IsHandle(address + 32) ? uint32_t(memory::OwnerLoad(address + 32, 4)) : guest::LoadU32(address + 32))); }
  void set_list_bits(uint32_t v) const { if (auto* d = direct()) { d->list = v; return; } if (memory::IsHandle(address + 32)) memory::OwnerStore(address + 32, 4, v); else guest::StoreU32(address + 32, v); }
  template <typename T = AppCameraList>
  T list() const { return T(list_bits()); }
  void set_list(const View& w) const { set_list_bits(w.address); }
  void set_list(uint32_t v) const { set_list_bits(v); }
  // two vectors, probably (1.0 at +60 and +76)
  uint32_t unknown_48_address() const { return address + 48; }
  uint8_t* unknown_48() const { return memory::IsHandle(address) ? static_cast<uint8_t*>(memory::HandleObject(address)) + 48 : guest::Pointer(address + 48); }
  // a 4x4 matrix, probably (1.0 at its rows' fourth words)
  uint32_t unknown_96_address() const { return address + 96; }
  uint8_t* unknown_96() const { return memory::IsHandle(address) ? static_cast<uint8_t*>(memory::HandleObject(address)) + 96 : guest::Pointer(address + 96); }
  // a 4x4 matrix, probably (1.0 at its rows' fourth words)
  uint32_t unknown_160_address() const { return address + 160; }
  uint8_t* unknown_160() const { return memory::IsHandle(address) ? static_cast<uint8_t*>(memory::HandleObject(address)) + 160 : guest::Pointer(address + 160); }
  // a 4x4 matrix, probably (1.0 at its rows' fourth words)
  uint32_t unknown_240_address() const { return address + 240; }
  uint8_t* unknown_240() const { return memory::IsHandle(address) ? static_cast<uint8_t*>(memory::HandleObject(address)) + 240 : guest::Pointer(address + 240); }
  // 0 when made
  uint32_t unknown_316_address() const { return address + 316; }
  uint32_t unknown_316_bits() const { if (auto* d = direct()) return d->unknown_316; return uint32_t((memory::IsHandle(address + 316) ? uint32_t(memory::OwnerLoad(address + 316, 4)) : guest::LoadU32(address + 316))); }
  void set_unknown_316_bits(uint32_t v) const { if (auto* d = direct()) { d->unknown_316 = v; return; } if (memory::IsHandle(address + 316)) memory::OwnerStore(address + 316, 4, v); else guest::StoreU32(address + 316, v); }
  uint32_t unknown_316() const { if (auto* d = direct()) return d->unknown_316; return uint32_t((memory::IsHandle(address + 316) ? uint32_t(memory::OwnerLoad(address + 316, 4)) : guest::LoadU32(address + 316))); }
  void set_unknown_316(uint32_t v) const { if (auto* d = direct()) { d->unknown_316 = v; return; } if (memory::IsHandle(address + 316)) memory::OwnerStore(address + 316, 4, v); else guest::StoreU32(address + 316, v); }
  // 0 when made
  uint32_t unknown_320_address() const { return address + 320; }
  uint32_t unknown_320_bits() const { if (auto* d = direct()) return d->unknown_320; return uint32_t((memory::IsHandle(address + 320) ? uint32_t(memory::OwnerLoad(address + 320, 4)) : guest::LoadU32(address + 320))); }
  void set_unknown_320_bits(uint32_t v) const { if (auto* d = direct()) { d->unknown_320 = v; return; } if (memory::IsHandle(address + 320)) memory::OwnerStore(address + 320, 4, v); else guest::StoreU32(address + 320, v); }
  uint32_t unknown_320() const { if (auto* d = direct()) return d->unknown_320; return uint32_t((memory::IsHandle(address + 320) ? uint32_t(memory::OwnerLoad(address + 320, 4)) : guest::LoadU32(address + 320))); }
  void set_unknown_320(uint32_t v) const { if (auto* d = direct()) { d->unknown_320 = v; return; } if (memory::IsHandle(address + 320)) memory::OwnerStore(address + 320, 4, v); else guest::StoreU32(address + 320, v); }
  // 1 when made
  uint32_t unknown_324_address() const { return address + 324; }
  uint32_t unknown_324_bits() const { if (auto* d = direct()) return d->unknown_324; return uint32_t((memory::IsHandle(address + 324) ? uint32_t(memory::OwnerLoad(address + 324, 4)) : guest::LoadU32(address + 324))); }
  void set_unknown_324_bits(uint32_t v) const { if (auto* d = direct()) { d->unknown_324 = v; return; } if (memory::IsHandle(address + 324)) memory::OwnerStore(address + 324, 4, v); else guest::StoreU32(address + 324, v); }
  uint32_t unknown_324() const { if (auto* d = direct()) return d->unknown_324; return uint32_t((memory::IsHandle(address + 324) ? uint32_t(memory::OwnerLoad(address + 324, 4)) : guest::LoadU32(address + 324))); }
  void set_unknown_324(uint32_t v) const { if (auto* d = direct()) { d->unknown_324 = v; return; } if (memory::IsHandle(address + 324)) memory::OwnerStore(address + 324, 4, v); else guest::StoreU32(address + 324, v); }
  // 1 when made
  uint32_t unknown_328_address() const { return address + 328; }
  uint32_t unknown_328_bits() const { if (auto* d = direct()) return d->unknown_328; return uint32_t((memory::IsHandle(address + 328) ? uint32_t(memory::OwnerLoad(address + 328, 4)) : guest::LoadU32(address + 328))); }
  void set_unknown_328_bits(uint32_t v) const { if (auto* d = direct()) { d->unknown_328 = v; return; } if (memory::IsHandle(address + 328)) memory::OwnerStore(address + 328, 4, v); else guest::StoreU32(address + 328, v); }
  uint32_t unknown_328() const { if (auto* d = direct()) return d->unknown_328; return uint32_t((memory::IsHandle(address + 328) ? uint32_t(memory::OwnerLoad(address + 328, 4)) : guest::LoadU32(address + 328))); }
  void set_unknown_328(uint32_t v) const { if (auto* d = direct()) { d->unknown_328 = v; return; } if (memory::IsHandle(address + 328)) memory::OwnerStore(address + 328, 4, v); else guest::StoreU32(address + 328, v); }
  // 10 when made
  uint32_t unknown_332_address() const { return address + 332; }
  uint32_t unknown_332_bits() const { if (auto* d = direct()) return d->unknown_332; return uint32_t((memory::IsHandle(address + 332) ? uint32_t(memory::OwnerLoad(address + 332, 4)) : guest::LoadU32(address + 332))); }
  void set_unknown_332_bits(uint32_t v) const { if (auto* d = direct()) { d->unknown_332 = v; return; } if (memory::IsHandle(address + 332)) memory::OwnerStore(address + 332, 4, v); else guest::StoreU32(address + 332, v); }
  uint32_t unknown_332() const { if (auto* d = direct()) return d->unknown_332; return uint32_t((memory::IsHandle(address + 332) ? uint32_t(memory::OwnerLoad(address + 332, 4)) : guest::LoadU32(address + 332))); }
  void set_unknown_332(uint32_t v) const { if (auto* d = direct()) { d->unknown_332 = v; return; } if (memory::IsHandle(address + 332)) memory::OwnerStore(address + 332, 4, v); else guest::StoreU32(address + 332, v); }
  // 10 when made
  uint32_t unknown_336_address() const { return address + 336; }
  uint32_t unknown_336_bits() const { if (auto* d = direct()) return d->unknown_336; return uint32_t((memory::IsHandle(address + 336) ? uint32_t(memory::OwnerLoad(address + 336, 4)) : guest::LoadU32(address + 336))); }
  void set_unknown_336_bits(uint32_t v) const { if (auto* d = direct()) { d->unknown_336 = v; return; } if (memory::IsHandle(address + 336)) memory::OwnerStore(address + 336, 4, v); else guest::StoreU32(address + 336, v); }
  uint32_t unknown_336() const { if (auto* d = direct()) return d->unknown_336; return uint32_t((memory::IsHandle(address + 336) ? uint32_t(memory::OwnerLoad(address + 336, 4)) : guest::LoadU32(address + 336))); }
  void set_unknown_336(uint32_t v) const { if (auto* d = direct()) { d->unknown_336 = v; return; } if (memory::IsHandle(address + 336)) memory::OwnerStore(address + 336, 4, v); else guest::StoreU32(address + 336, v); }
  // 0 when made
  uint32_t unknown_340_address() const { return address + 340; }
  uint32_t unknown_340_bits() const { if (auto* d = direct()) return d->unknown_340; return uint32_t((memory::IsHandle(address + 340) ? uint32_t(memory::OwnerLoad(address + 340, 4)) : guest::LoadU32(address + 340))); }
  void set_unknown_340_bits(uint32_t v) const { if (auto* d = direct()) { d->unknown_340 = v; return; } if (memory::IsHandle(address + 340)) memory::OwnerStore(address + 340, 4, v); else guest::StoreU32(address + 340, v); }
  uint32_t unknown_340() const { if (auto* d = direct()) return d->unknown_340; return uint32_t((memory::IsHandle(address + 340) ? uint32_t(memory::OwnerLoad(address + 340, 4)) : guest::LoadU32(address + 340))); }
  void set_unknown_340(uint32_t v) const { if (auto* d = direct()) { d->unknown_340 = v; return; } if (memory::IsHandle(address + 340)) memory::OwnerStore(address + 340, 4, v); else guest::StoreU32(address + 340, v); }
  // 2 when made
  uint32_t unknown_344_address() const { return address + 344; }
  uint32_t unknown_344_bits() const { if (auto* d = direct()) return d->unknown_344; return uint32_t((memory::IsHandle(address + 344) ? uint32_t(memory::OwnerLoad(address + 344, 4)) : guest::LoadU32(address + 344))); }
  void set_unknown_344_bits(uint32_t v) const { if (auto* d = direct()) { d->unknown_344 = v; return; } if (memory::IsHandle(address + 344)) memory::OwnerStore(address + 344, 4, v); else guest::StoreU32(address + 344, v); }
  uint32_t unknown_344() const { if (auto* d = direct()) return d->unknown_344; return uint32_t((memory::IsHandle(address + 344) ? uint32_t(memory::OwnerLoad(address + 344, 4)) : guest::LoadU32(address + 344))); }
  void set_unknown_344(uint32_t v) const { if (auto* d = direct()) { d->unknown_344 = v; return; } if (memory::IsHandle(address + 344)) memory::OwnerStore(address + 344, 4, v); else guest::StoreU32(address + 344, v); }
};

// allocated; measure: AppCamera::Camera, AppCamera.+28
#pragma pack(push, 1)
struct AppCameraCameraData {
  uint32_t vtable = 0;  // +0
  uint8_t pad_4[12] = {};
  float view_m00 = 0;  // +16
  float view_m01 = 0;  // +20
  float view_m02 = 0;  // +24
  float view_m03 = 0;  // +28
  float view_m10 = 0;  // +32
  float view_m11 = 0;  // +36
  float view_m12 = 0;  // +40
  float view_m13 = 0;  // +44
  float view_m20 = 0;  // +48
  float view_m21 = 0;  // +52
  float view_m22 = 0;  // +56
  float view_m23 = 0;  // +60
  float view_m30 = 0;  // +64
  float view_m31 = 0;  // +68
  float view_m32 = 0;  // +72
  float view_m33 = 0;  // +76
  float projection_m00 = 0;  // +80
  float projection_m01 = 0;  // +84
  float projection_m02 = 0;  // +88
  float projection_m03 = 0;  // +92
  float projection_m10 = 0;  // +96
  float projection_m11 = 0;  // +100
  float projection_m12 = 0;  // +104
  float projection_m13 = 0;  // +108
  float projection_m20 = 0;  // +112
  float projection_m21 = 0;  // +116
  float projection_m22 = 0;  // +120
  float projection_m23 = 0;  // +124
  float projection_m30 = 0;  // +128
  float projection_m31 = 0;  // +132
  float projection_m32 = 0;  // +136
  float projection_m33 = 0;  // +140
  float view_projection_m00 = 0;  // +144
  float view_projection_m01 = 0;  // +148
  float view_projection_m02 = 0;  // +152
  float view_projection_m03 = 0;  // +156
  float view_projection_m10 = 0;  // +160
  float view_projection_m11 = 0;  // +164
  float view_projection_m12 = 0;  // +168
  float view_projection_m13 = 0;  // +172
  float view_projection_m20 = 0;  // +176
  float view_projection_m21 = 0;  // +180
  float view_projection_m22 = 0;  // +184
  float view_projection_m23 = 0;  // +188
  float view_projection_m30 = 0;  // +192
  float view_projection_m31 = 0;  // +196
  float view_projection_m32 = 0;  // +200
  float view_projection_m33 = 0;  // +204
  float view_built_m00 = 0;  // +208
  float view_built_m01 = 0;  // +212
  float view_built_m02 = 0;  // +216
  float view_built_m03 = 0;  // +220
  float view_built_m10 = 0;  // +224
  float view_built_m11 = 0;  // +228
  float view_built_m12 = 0;  // +232
  float view_built_m13 = 0;  // +236
  float view_built_m20 = 0;  // +240
  float view_built_m21 = 0;  // +244
  float view_built_m22 = 0;  // +248
  float view_built_m23 = 0;  // +252
  float view_built_m30 = 0;  // +256
  float view_built_m31 = 0;  // +260
  float view_built_m32 = 0;  // +264
  float view_built_m33 = 0;  // +268
  uint64_t position_xy = 0;  // +272
  uint64_t position_zw = 0;  // +280
  uint64_t angles_xy = 0;  // +288
  uint64_t angles_zw = 0;  // +296
  uint8_t unknown_304[64] = {};  // +304, guest order
  float field_of_view = 0;  // +368
  float view_scale = 0;  // +372
  float width = 0;  // +376
  float height = 0;  // +380
  float near = 0;  // +384
  float far = 0;  // +388
  float aspect = 0;  // +392
  uint8_t pad_396[4] = {};
  uint8_t unknown_400[16] = {};  // +400, guest order
  uint8_t unknown_416[16] = {};  // +416, guest order
  uint8_t unknown_432[16] = {};  // +432, guest order
  uint8_t unknown_448[16] = {};  // +448, guest order
  uint8_t unknown_464[16] = {};  // +464, guest order
  uint8_t unknown_480[16] = {};  // +480, guest order
  uint8_t unknown_496[16] = {};  // +496, guest order
  uint8_t unknown_512[16] = {};  // +512, guest order
  uint8_t pad_528[32] = {};
  uint8_t unknown_560[16] = {};  // +560, guest order
  uint8_t unknown_576[16] = {};  // +576, guest order
  uint8_t unknown_592[16] = {};  // +592, guest order
  uint8_t unknown_608[16] = {};  // +608, guest order
  uint8_t unknown_624[16] = {};  // +624, guest order
  uint8_t unknown_640[16] = {};  // +640, guest order
  uint8_t unknown_656[16] = {};  // +656, guest order
  float unknown_672 = 0;  // +672
  float unknown_676 = 0;  // +676
  float unknown_680 = 0;  // +680
  float unknown_684 = 0;  // +684
  float unknown_688 = 0;  // +688
  float unknown_692 = 0;  // +692
  uint8_t pad_696[108] = {};
  float unknown_804 = 0;  // +804
  float unknown_808 = 0;  // +808
  float unknown_812 = 0;  // +812
  float unknown_816 = 0;  // +816
  uint8_t pad_820[12] = {};
};
#pragma pack(pop)
static_assert(sizeof(AppCameraCameraData) == 832);
inline constexpr memory::LayoutField kAppCameraCameraFields[] = {{0, 4}, {16, 4}, {20, 4}, {24, 4}, {28, 4}, {32, 4}, {36, 4}, {40, 4}, {44, 4}, {48, 4}, {52, 4}, {56, 4}, {60, 4}, {64, 4}, {68, 4}, {72, 4}, {76, 4}, {80, 4}, {84, 4}, {88, 4}, {92, 4}, {96, 4}, {100, 4}, {104, 4}, {108, 4}, {112, 4}, {116, 4}, {120, 4}, {124, 4}, {128, 4}, {132, 4}, {136, 4}, {140, 4}, {144, 4}, {148, 4}, {152, 4}, {156, 4}, {160, 4}, {164, 4}, {168, 4}, {172, 4}, {176, 4}, {180, 4}, {184, 4}, {188, 4}, {192, 4}, {196, 4}, {200, 4}, {204, 4}, {208, 4}, {212, 4}, {216, 4}, {220, 4}, {224, 4}, {228, 4}, {232, 4}, {236, 4}, {240, 4}, {244, 4}, {248, 4}, {252, 4}, {256, 4}, {260, 4}, {264, 4}, {268, 4}, {272, 8}, {280, 8}, {288, 8}, {296, 8}, {368, 4}, {372, 4}, {376, 4}, {380, 4}, {384, 4}, {388, 4}, {392, 4}, {672, 4}, {676, 4}, {680, 4}, {684, 4}, {688, 4}, {692, 4}, {804, 4}, {808, 4}, {812, 4}, {816, 4}};
inline constexpr memory::Layout kAppCameraCameraLayout = {kAppCameraCameraFields, 86};

struct AppCameraCamera : View {
  using View::View;
  static constexpr uint32_t kSize = 832;
  static constexpr bool kHost = true;
  static constexpr bool kDual = false;
  static constexpr uint32_t kVtable = 0x820027B0;
  AppCameraCameraData* data() const { return static_cast<AppCameraCameraData*>(memory::HandleObject(address)); }
  static AppCameraCamera New() {
    return AppCameraCamera(memory::MakeHandle(new AppCameraCameraData(), sizeof(AppCameraCameraData), "AppCameraCamera", &kAppCameraCameraLayout));
  }
  template <uint32_t Stride = kSize>
  static AppCameraCamera NewArray(uint32_t count) {
    static_assert(sizeof(AppCameraCameraData) == Stride, "an array's stride is the guest size");
    auto* p = static_cast<AppCameraCameraData*>(::operator new(sizeof(AppCameraCameraData) * std::max<uint32_t>(count, 1)));
    for (uint32_t i = 0; i < count; i++) new (p + i) AppCameraCameraData();
    return AppCameraCamera(memory::MakeHandle(p, sizeof(AppCameraCameraData) * count, "AppCameraCamera", &kAppCameraCameraLayout, sizeof(AppCameraCameraData)));
  }
  AppCameraCamera at(uint32_t i) const { return AppCameraCamera(address + i * kSize); }
  void Delete() const { if (address) memory::FreeHandle(address); }
  AppCameraCameraData* direct() const { return static_cast<AppCameraCameraData*>(memory::HandleOwn(address, &kAppCameraCameraLayout)); }
  uint64_t load_at(uint32_t offset, uint32_t width) const { if (auto* d = direct()) return memory::LoadOverlay(reinterpret_cast<const uint8_t*>(d), kAppCameraCameraLayout, offset, width); return memory::IsHandle(address + offset) ? memory::OwnerLoad(address + offset, width) : width == 1 ? guest::LoadU8(address + offset) : width == 2 ? guest::LoadU16(address + offset) : width == 4 ? guest::LoadU32(address + offset) : guest::LoadU64(address + offset); }
  void store_at(uint32_t offset, uint32_t width, uint64_t v) const { if (auto* d = direct()) { memory::StoreOverlay(reinterpret_cast<uint8_t*>(d), kAppCameraCameraLayout, offset, width, v); return; } if (memory::IsHandle(address + offset)) memory::OwnerStore(address + offset, width, v); else if (width == 1) guest::StoreU8(address + offset, uint8_t(v)); else if (width == 2) guest::StoreU16(address + offset, uint16_t(v)); else if (width == 4) guest::StoreU32(address + offset, uint32_t(v)); else guest::StoreU64(address + offset, v); }
  // 0x82001EC0 (Camera); 0x820027B0 for AppCameraCamera
  uint32_t vtable_address() const { return address + 0; }
  uint32_t vtable_bits() const { if (auto* d = direct()) return d->vtable; return uint32_t((memory::IsHandle(address + 0) ? uint32_t(memory::OwnerLoad(address + 0, 4)) : guest::LoadU32(address + 0))); }
  void set_vtable_bits(uint32_t v) const { if (auto* d = direct()) { d->vtable = v; return; } if (memory::IsHandle(address + 0)) memory::OwnerStore(address + 0, 4, v); else guest::StoreU32(address + 0, v); }
  template <typename T = CameraVtable>
  T vtable() const { return T(vtable_bits()); }
  void set_vtable(const View& w) const { set_vtable_bits(w.address); }
  void set_vtable(uint32_t v) const { set_vtable_bits(v); }
  // the view matrix (4x4 floats, row-major, row vectors)
  uint32_t view_address() const { return address + 16; }
  uint8_t* view() const { return memory::IsHandle(address) ? static_cast<uint8_t*>(memory::HandleObject(address)) + 16 : guest::Pointer(address + 16); }
  uint32_t view_m00_address() const { return address + 16; }
  uint32_t view_m00_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->view_m00); return uint32_t((memory::IsHandle(address + 16) ? uint32_t(memory::OwnerLoad(address + 16, 4)) : guest::LoadU32(address + 16))); }
  void set_view_m00_bits(uint32_t v) const { if (auto* d = direct()) { d->view_m00 = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 16)) memory::OwnerStore(address + 16, 4, v); else guest::StoreU32(address + 16, v); }
  float view_m00() const { return std::bit_cast<float>(view_m00_bits()); }
  void set_view_m00(float v) const { set_view_m00_bits(std::bit_cast<uint32_t>(v)); }
  uint32_t view_m01_address() const { return address + 20; }
  uint32_t view_m01_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->view_m01); return uint32_t((memory::IsHandle(address + 20) ? uint32_t(memory::OwnerLoad(address + 20, 4)) : guest::LoadU32(address + 20))); }
  void set_view_m01_bits(uint32_t v) const { if (auto* d = direct()) { d->view_m01 = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 20)) memory::OwnerStore(address + 20, 4, v); else guest::StoreU32(address + 20, v); }
  float view_m01() const { return std::bit_cast<float>(view_m01_bits()); }
  void set_view_m01(float v) const { set_view_m01_bits(std::bit_cast<uint32_t>(v)); }
  uint32_t view_m02_address() const { return address + 24; }
  uint32_t view_m02_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->view_m02); return uint32_t((memory::IsHandle(address + 24) ? uint32_t(memory::OwnerLoad(address + 24, 4)) : guest::LoadU32(address + 24))); }
  void set_view_m02_bits(uint32_t v) const { if (auto* d = direct()) { d->view_m02 = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 24)) memory::OwnerStore(address + 24, 4, v); else guest::StoreU32(address + 24, v); }
  float view_m02() const { return std::bit_cast<float>(view_m02_bits()); }
  void set_view_m02(float v) const { set_view_m02_bits(std::bit_cast<uint32_t>(v)); }
  uint32_t view_m03_address() const { return address + 28; }
  uint32_t view_m03_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->view_m03); return uint32_t((memory::IsHandle(address + 28) ? uint32_t(memory::OwnerLoad(address + 28, 4)) : guest::LoadU32(address + 28))); }
  void set_view_m03_bits(uint32_t v) const { if (auto* d = direct()) { d->view_m03 = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 28)) memory::OwnerStore(address + 28, 4, v); else guest::StoreU32(address + 28, v); }
  float view_m03() const { return std::bit_cast<float>(view_m03_bits()); }
  void set_view_m03(float v) const { set_view_m03_bits(std::bit_cast<uint32_t>(v)); }
  uint32_t view_m10_address() const { return address + 32; }
  uint32_t view_m10_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->view_m10); return uint32_t((memory::IsHandle(address + 32) ? uint32_t(memory::OwnerLoad(address + 32, 4)) : guest::LoadU32(address + 32))); }
  void set_view_m10_bits(uint32_t v) const { if (auto* d = direct()) { d->view_m10 = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 32)) memory::OwnerStore(address + 32, 4, v); else guest::StoreU32(address + 32, v); }
  float view_m10() const { return std::bit_cast<float>(view_m10_bits()); }
  void set_view_m10(float v) const { set_view_m10_bits(std::bit_cast<uint32_t>(v)); }
  uint32_t view_m11_address() const { return address + 36; }
  uint32_t view_m11_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->view_m11); return uint32_t((memory::IsHandle(address + 36) ? uint32_t(memory::OwnerLoad(address + 36, 4)) : guest::LoadU32(address + 36))); }
  void set_view_m11_bits(uint32_t v) const { if (auto* d = direct()) { d->view_m11 = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 36)) memory::OwnerStore(address + 36, 4, v); else guest::StoreU32(address + 36, v); }
  float view_m11() const { return std::bit_cast<float>(view_m11_bits()); }
  void set_view_m11(float v) const { set_view_m11_bits(std::bit_cast<uint32_t>(v)); }
  uint32_t view_m12_address() const { return address + 40; }
  uint32_t view_m12_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->view_m12); return uint32_t((memory::IsHandle(address + 40) ? uint32_t(memory::OwnerLoad(address + 40, 4)) : guest::LoadU32(address + 40))); }
  void set_view_m12_bits(uint32_t v) const { if (auto* d = direct()) { d->view_m12 = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 40)) memory::OwnerStore(address + 40, 4, v); else guest::StoreU32(address + 40, v); }
  float view_m12() const { return std::bit_cast<float>(view_m12_bits()); }
  void set_view_m12(float v) const { set_view_m12_bits(std::bit_cast<uint32_t>(v)); }
  uint32_t view_m13_address() const { return address + 44; }
  uint32_t view_m13_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->view_m13); return uint32_t((memory::IsHandle(address + 44) ? uint32_t(memory::OwnerLoad(address + 44, 4)) : guest::LoadU32(address + 44))); }
  void set_view_m13_bits(uint32_t v) const { if (auto* d = direct()) { d->view_m13 = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 44)) memory::OwnerStore(address + 44, 4, v); else guest::StoreU32(address + 44, v); }
  float view_m13() const { return std::bit_cast<float>(view_m13_bits()); }
  void set_view_m13(float v) const { set_view_m13_bits(std::bit_cast<uint32_t>(v)); }
  uint32_t view_m20_address() const { return address + 48; }
  uint32_t view_m20_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->view_m20); return uint32_t((memory::IsHandle(address + 48) ? uint32_t(memory::OwnerLoad(address + 48, 4)) : guest::LoadU32(address + 48))); }
  void set_view_m20_bits(uint32_t v) const { if (auto* d = direct()) { d->view_m20 = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 48)) memory::OwnerStore(address + 48, 4, v); else guest::StoreU32(address + 48, v); }
  float view_m20() const { return std::bit_cast<float>(view_m20_bits()); }
  void set_view_m20(float v) const { set_view_m20_bits(std::bit_cast<uint32_t>(v)); }
  uint32_t view_m21_address() const { return address + 52; }
  uint32_t view_m21_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->view_m21); return uint32_t((memory::IsHandle(address + 52) ? uint32_t(memory::OwnerLoad(address + 52, 4)) : guest::LoadU32(address + 52))); }
  void set_view_m21_bits(uint32_t v) const { if (auto* d = direct()) { d->view_m21 = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 52)) memory::OwnerStore(address + 52, 4, v); else guest::StoreU32(address + 52, v); }
  float view_m21() const { return std::bit_cast<float>(view_m21_bits()); }
  void set_view_m21(float v) const { set_view_m21_bits(std::bit_cast<uint32_t>(v)); }
  uint32_t view_m22_address() const { return address + 56; }
  uint32_t view_m22_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->view_m22); return uint32_t((memory::IsHandle(address + 56) ? uint32_t(memory::OwnerLoad(address + 56, 4)) : guest::LoadU32(address + 56))); }
  void set_view_m22_bits(uint32_t v) const { if (auto* d = direct()) { d->view_m22 = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 56)) memory::OwnerStore(address + 56, 4, v); else guest::StoreU32(address + 56, v); }
  float view_m22() const { return std::bit_cast<float>(view_m22_bits()); }
  void set_view_m22(float v) const { set_view_m22_bits(std::bit_cast<uint32_t>(v)); }
  uint32_t view_m23_address() const { return address + 60; }
  uint32_t view_m23_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->view_m23); return uint32_t((memory::IsHandle(address + 60) ? uint32_t(memory::OwnerLoad(address + 60, 4)) : guest::LoadU32(address + 60))); }
  void set_view_m23_bits(uint32_t v) const { if (auto* d = direct()) { d->view_m23 = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 60)) memory::OwnerStore(address + 60, 4, v); else guest::StoreU32(address + 60, v); }
  float view_m23() const { return std::bit_cast<float>(view_m23_bits()); }
  void set_view_m23(float v) const { set_view_m23_bits(std::bit_cast<uint32_t>(v)); }
  uint32_t view_m30_address() const { return address + 64; }
  uint32_t view_m30_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->view_m30); return uint32_t((memory::IsHandle(address + 64) ? uint32_t(memory::OwnerLoad(address + 64, 4)) : guest::LoadU32(address + 64))); }
  void set_view_m30_bits(uint32_t v) const { if (auto* d = direct()) { d->view_m30 = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 64)) memory::OwnerStore(address + 64, 4, v); else guest::StoreU32(address + 64, v); }
  float view_m30() const { return std::bit_cast<float>(view_m30_bits()); }
  void set_view_m30(float v) const { set_view_m30_bits(std::bit_cast<uint32_t>(v)); }
  uint32_t view_m31_address() const { return address + 68; }
  uint32_t view_m31_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->view_m31); return uint32_t((memory::IsHandle(address + 68) ? uint32_t(memory::OwnerLoad(address + 68, 4)) : guest::LoadU32(address + 68))); }
  void set_view_m31_bits(uint32_t v) const { if (auto* d = direct()) { d->view_m31 = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 68)) memory::OwnerStore(address + 68, 4, v); else guest::StoreU32(address + 68, v); }
  float view_m31() const { return std::bit_cast<float>(view_m31_bits()); }
  void set_view_m31(float v) const { set_view_m31_bits(std::bit_cast<uint32_t>(v)); }
  uint32_t view_m32_address() const { return address + 72; }
  uint32_t view_m32_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->view_m32); return uint32_t((memory::IsHandle(address + 72) ? uint32_t(memory::OwnerLoad(address + 72, 4)) : guest::LoadU32(address + 72))); }
  void set_view_m32_bits(uint32_t v) const { if (auto* d = direct()) { d->view_m32 = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 72)) memory::OwnerStore(address + 72, 4, v); else guest::StoreU32(address + 72, v); }
  float view_m32() const { return std::bit_cast<float>(view_m32_bits()); }
  void set_view_m32(float v) const { set_view_m32_bits(std::bit_cast<uint32_t>(v)); }
  uint32_t view_m33_address() const { return address + 76; }
  uint32_t view_m33_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->view_m33); return uint32_t((memory::IsHandle(address + 76) ? uint32_t(memory::OwnerLoad(address + 76, 4)) : guest::LoadU32(address + 76))); }
  void set_view_m33_bits(uint32_t v) const { if (auto* d = direct()) { d->view_m33 = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 76)) memory::OwnerStore(address + 76, 4, v); else guest::StoreU32(address + 76, v); }
  float view_m33() const { return std::bit_cast<float>(view_m33_bits()); }
  void set_view_m33(float v) const { set_view_m33_bits(std::bit_cast<uint32_t>(v)); }
  // the projection (Camera::BuildProjection)
  uint32_t projection_address() const { return address + 80; }
  uint8_t* projection() const { return memory::IsHandle(address) ? static_cast<uint8_t*>(memory::HandleObject(address)) + 80 : guest::Pointer(address + 80); }
  uint32_t projection_m00_address() const { return address + 80; }
  uint32_t projection_m00_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->projection_m00); return uint32_t((memory::IsHandle(address + 80) ? uint32_t(memory::OwnerLoad(address + 80, 4)) : guest::LoadU32(address + 80))); }
  void set_projection_m00_bits(uint32_t v) const { if (auto* d = direct()) { d->projection_m00 = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 80)) memory::OwnerStore(address + 80, 4, v); else guest::StoreU32(address + 80, v); }
  float projection_m00() const { return std::bit_cast<float>(projection_m00_bits()); }
  void set_projection_m00(float v) const { set_projection_m00_bits(std::bit_cast<uint32_t>(v)); }
  uint32_t projection_m01_address() const { return address + 84; }
  uint32_t projection_m01_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->projection_m01); return uint32_t((memory::IsHandle(address + 84) ? uint32_t(memory::OwnerLoad(address + 84, 4)) : guest::LoadU32(address + 84))); }
  void set_projection_m01_bits(uint32_t v) const { if (auto* d = direct()) { d->projection_m01 = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 84)) memory::OwnerStore(address + 84, 4, v); else guest::StoreU32(address + 84, v); }
  float projection_m01() const { return std::bit_cast<float>(projection_m01_bits()); }
  void set_projection_m01(float v) const { set_projection_m01_bits(std::bit_cast<uint32_t>(v)); }
  uint32_t projection_m02_address() const { return address + 88; }
  uint32_t projection_m02_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->projection_m02); return uint32_t((memory::IsHandle(address + 88) ? uint32_t(memory::OwnerLoad(address + 88, 4)) : guest::LoadU32(address + 88))); }
  void set_projection_m02_bits(uint32_t v) const { if (auto* d = direct()) { d->projection_m02 = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 88)) memory::OwnerStore(address + 88, 4, v); else guest::StoreU32(address + 88, v); }
  float projection_m02() const { return std::bit_cast<float>(projection_m02_bits()); }
  void set_projection_m02(float v) const { set_projection_m02_bits(std::bit_cast<uint32_t>(v)); }
  uint32_t projection_m03_address() const { return address + 92; }
  uint32_t projection_m03_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->projection_m03); return uint32_t((memory::IsHandle(address + 92) ? uint32_t(memory::OwnerLoad(address + 92, 4)) : guest::LoadU32(address + 92))); }
  void set_projection_m03_bits(uint32_t v) const { if (auto* d = direct()) { d->projection_m03 = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 92)) memory::OwnerStore(address + 92, 4, v); else guest::StoreU32(address + 92, v); }
  float projection_m03() const { return std::bit_cast<float>(projection_m03_bits()); }
  void set_projection_m03(float v) const { set_projection_m03_bits(std::bit_cast<uint32_t>(v)); }
  uint32_t projection_m10_address() const { return address + 96; }
  uint32_t projection_m10_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->projection_m10); return uint32_t((memory::IsHandle(address + 96) ? uint32_t(memory::OwnerLoad(address + 96, 4)) : guest::LoadU32(address + 96))); }
  void set_projection_m10_bits(uint32_t v) const { if (auto* d = direct()) { d->projection_m10 = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 96)) memory::OwnerStore(address + 96, 4, v); else guest::StoreU32(address + 96, v); }
  float projection_m10() const { return std::bit_cast<float>(projection_m10_bits()); }
  void set_projection_m10(float v) const { set_projection_m10_bits(std::bit_cast<uint32_t>(v)); }
  uint32_t projection_m11_address() const { return address + 100; }
  uint32_t projection_m11_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->projection_m11); return uint32_t((memory::IsHandle(address + 100) ? uint32_t(memory::OwnerLoad(address + 100, 4)) : guest::LoadU32(address + 100))); }
  void set_projection_m11_bits(uint32_t v) const { if (auto* d = direct()) { d->projection_m11 = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 100)) memory::OwnerStore(address + 100, 4, v); else guest::StoreU32(address + 100, v); }
  float projection_m11() const { return std::bit_cast<float>(projection_m11_bits()); }
  void set_projection_m11(float v) const { set_projection_m11_bits(std::bit_cast<uint32_t>(v)); }
  uint32_t projection_m12_address() const { return address + 104; }
  uint32_t projection_m12_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->projection_m12); return uint32_t((memory::IsHandle(address + 104) ? uint32_t(memory::OwnerLoad(address + 104, 4)) : guest::LoadU32(address + 104))); }
  void set_projection_m12_bits(uint32_t v) const { if (auto* d = direct()) { d->projection_m12 = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 104)) memory::OwnerStore(address + 104, 4, v); else guest::StoreU32(address + 104, v); }
  float projection_m12() const { return std::bit_cast<float>(projection_m12_bits()); }
  void set_projection_m12(float v) const { set_projection_m12_bits(std::bit_cast<uint32_t>(v)); }
  uint32_t projection_m13_address() const { return address + 108; }
  uint32_t projection_m13_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->projection_m13); return uint32_t((memory::IsHandle(address + 108) ? uint32_t(memory::OwnerLoad(address + 108, 4)) : guest::LoadU32(address + 108))); }
  void set_projection_m13_bits(uint32_t v) const { if (auto* d = direct()) { d->projection_m13 = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 108)) memory::OwnerStore(address + 108, 4, v); else guest::StoreU32(address + 108, v); }
  float projection_m13() const { return std::bit_cast<float>(projection_m13_bits()); }
  void set_projection_m13(float v) const { set_projection_m13_bits(std::bit_cast<uint32_t>(v)); }
  uint32_t projection_m20_address() const { return address + 112; }
  uint32_t projection_m20_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->projection_m20); return uint32_t((memory::IsHandle(address + 112) ? uint32_t(memory::OwnerLoad(address + 112, 4)) : guest::LoadU32(address + 112))); }
  void set_projection_m20_bits(uint32_t v) const { if (auto* d = direct()) { d->projection_m20 = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 112)) memory::OwnerStore(address + 112, 4, v); else guest::StoreU32(address + 112, v); }
  float projection_m20() const { return std::bit_cast<float>(projection_m20_bits()); }
  void set_projection_m20(float v) const { set_projection_m20_bits(std::bit_cast<uint32_t>(v)); }
  uint32_t projection_m21_address() const { return address + 116; }
  uint32_t projection_m21_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->projection_m21); return uint32_t((memory::IsHandle(address + 116) ? uint32_t(memory::OwnerLoad(address + 116, 4)) : guest::LoadU32(address + 116))); }
  void set_projection_m21_bits(uint32_t v) const { if (auto* d = direct()) { d->projection_m21 = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 116)) memory::OwnerStore(address + 116, 4, v); else guest::StoreU32(address + 116, v); }
  float projection_m21() const { return std::bit_cast<float>(projection_m21_bits()); }
  void set_projection_m21(float v) const { set_projection_m21_bits(std::bit_cast<uint32_t>(v)); }
  uint32_t projection_m22_address() const { return address + 120; }
  uint32_t projection_m22_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->projection_m22); return uint32_t((memory::IsHandle(address + 120) ? uint32_t(memory::OwnerLoad(address + 120, 4)) : guest::LoadU32(address + 120))); }
  void set_projection_m22_bits(uint32_t v) const { if (auto* d = direct()) { d->projection_m22 = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 120)) memory::OwnerStore(address + 120, 4, v); else guest::StoreU32(address + 120, v); }
  float projection_m22() const { return std::bit_cast<float>(projection_m22_bits()); }
  void set_projection_m22(float v) const { set_projection_m22_bits(std::bit_cast<uint32_t>(v)); }
  uint32_t projection_m23_address() const { return address + 124; }
  uint32_t projection_m23_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->projection_m23); return uint32_t((memory::IsHandle(address + 124) ? uint32_t(memory::OwnerLoad(address + 124, 4)) : guest::LoadU32(address + 124))); }
  void set_projection_m23_bits(uint32_t v) const { if (auto* d = direct()) { d->projection_m23 = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 124)) memory::OwnerStore(address + 124, 4, v); else guest::StoreU32(address + 124, v); }
  float projection_m23() const { return std::bit_cast<float>(projection_m23_bits()); }
  void set_projection_m23(float v) const { set_projection_m23_bits(std::bit_cast<uint32_t>(v)); }
  uint32_t projection_m30_address() const { return address + 128; }
  uint32_t projection_m30_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->projection_m30); return uint32_t((memory::IsHandle(address + 128) ? uint32_t(memory::OwnerLoad(address + 128, 4)) : guest::LoadU32(address + 128))); }
  void set_projection_m30_bits(uint32_t v) const { if (auto* d = direct()) { d->projection_m30 = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 128)) memory::OwnerStore(address + 128, 4, v); else guest::StoreU32(address + 128, v); }
  float projection_m30() const { return std::bit_cast<float>(projection_m30_bits()); }
  void set_projection_m30(float v) const { set_projection_m30_bits(std::bit_cast<uint32_t>(v)); }
  uint32_t projection_m31_address() const { return address + 132; }
  uint32_t projection_m31_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->projection_m31); return uint32_t((memory::IsHandle(address + 132) ? uint32_t(memory::OwnerLoad(address + 132, 4)) : guest::LoadU32(address + 132))); }
  void set_projection_m31_bits(uint32_t v) const { if (auto* d = direct()) { d->projection_m31 = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 132)) memory::OwnerStore(address + 132, 4, v); else guest::StoreU32(address + 132, v); }
  float projection_m31() const { return std::bit_cast<float>(projection_m31_bits()); }
  void set_projection_m31(float v) const { set_projection_m31_bits(std::bit_cast<uint32_t>(v)); }
  uint32_t projection_m32_address() const { return address + 136; }
  uint32_t projection_m32_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->projection_m32); return uint32_t((memory::IsHandle(address + 136) ? uint32_t(memory::OwnerLoad(address + 136, 4)) : guest::LoadU32(address + 136))); }
  void set_projection_m32_bits(uint32_t v) const { if (auto* d = direct()) { d->projection_m32 = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 136)) memory::OwnerStore(address + 136, 4, v); else guest::StoreU32(address + 136, v); }
  float projection_m32() const { return std::bit_cast<float>(projection_m32_bits()); }
  void set_projection_m32(float v) const { set_projection_m32_bits(std::bit_cast<uint32_t>(v)); }
  uint32_t projection_m33_address() const { return address + 140; }
  uint32_t projection_m33_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->projection_m33); return uint32_t((memory::IsHandle(address + 140) ? uint32_t(memory::OwnerLoad(address + 140, 4)) : guest::LoadU32(address + 140))); }
  void set_projection_m33_bits(uint32_t v) const { if (auto* d = direct()) { d->projection_m33 = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 140)) memory::OwnerStore(address + 140, 4, v); else guest::StoreU32(address + 140, v); }
  float projection_m33() const { return std::bit_cast<float>(projection_m33_bits()); }
  void set_projection_m33(float v) const { set_projection_m33_bits(std::bit_cast<uint32_t>(v)); }
  // view x projection (Matrix::Multiply)
  uint32_t view_projection_address() const { return address + 144; }
  uint8_t* view_projection() const { return memory::IsHandle(address) ? static_cast<uint8_t*>(memory::HandleObject(address)) + 144 : guest::Pointer(address + 144); }
  uint32_t view_projection_m00_address() const { return address + 144; }
  uint32_t view_projection_m00_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->view_projection_m00); return uint32_t((memory::IsHandle(address + 144) ? uint32_t(memory::OwnerLoad(address + 144, 4)) : guest::LoadU32(address + 144))); }
  void set_view_projection_m00_bits(uint32_t v) const { if (auto* d = direct()) { d->view_projection_m00 = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 144)) memory::OwnerStore(address + 144, 4, v); else guest::StoreU32(address + 144, v); }
  float view_projection_m00() const { return std::bit_cast<float>(view_projection_m00_bits()); }
  void set_view_projection_m00(float v) const { set_view_projection_m00_bits(std::bit_cast<uint32_t>(v)); }
  uint32_t view_projection_m01_address() const { return address + 148; }
  uint32_t view_projection_m01_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->view_projection_m01); return uint32_t((memory::IsHandle(address + 148) ? uint32_t(memory::OwnerLoad(address + 148, 4)) : guest::LoadU32(address + 148))); }
  void set_view_projection_m01_bits(uint32_t v) const { if (auto* d = direct()) { d->view_projection_m01 = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 148)) memory::OwnerStore(address + 148, 4, v); else guest::StoreU32(address + 148, v); }
  float view_projection_m01() const { return std::bit_cast<float>(view_projection_m01_bits()); }
  void set_view_projection_m01(float v) const { set_view_projection_m01_bits(std::bit_cast<uint32_t>(v)); }
  uint32_t view_projection_m02_address() const { return address + 152; }
  uint32_t view_projection_m02_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->view_projection_m02); return uint32_t((memory::IsHandle(address + 152) ? uint32_t(memory::OwnerLoad(address + 152, 4)) : guest::LoadU32(address + 152))); }
  void set_view_projection_m02_bits(uint32_t v) const { if (auto* d = direct()) { d->view_projection_m02 = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 152)) memory::OwnerStore(address + 152, 4, v); else guest::StoreU32(address + 152, v); }
  float view_projection_m02() const { return std::bit_cast<float>(view_projection_m02_bits()); }
  void set_view_projection_m02(float v) const { set_view_projection_m02_bits(std::bit_cast<uint32_t>(v)); }
  uint32_t view_projection_m03_address() const { return address + 156; }
  uint32_t view_projection_m03_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->view_projection_m03); return uint32_t((memory::IsHandle(address + 156) ? uint32_t(memory::OwnerLoad(address + 156, 4)) : guest::LoadU32(address + 156))); }
  void set_view_projection_m03_bits(uint32_t v) const { if (auto* d = direct()) { d->view_projection_m03 = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 156)) memory::OwnerStore(address + 156, 4, v); else guest::StoreU32(address + 156, v); }
  float view_projection_m03() const { return std::bit_cast<float>(view_projection_m03_bits()); }
  void set_view_projection_m03(float v) const { set_view_projection_m03_bits(std::bit_cast<uint32_t>(v)); }
  uint32_t view_projection_m10_address() const { return address + 160; }
  uint32_t view_projection_m10_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->view_projection_m10); return uint32_t((memory::IsHandle(address + 160) ? uint32_t(memory::OwnerLoad(address + 160, 4)) : guest::LoadU32(address + 160))); }
  void set_view_projection_m10_bits(uint32_t v) const { if (auto* d = direct()) { d->view_projection_m10 = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 160)) memory::OwnerStore(address + 160, 4, v); else guest::StoreU32(address + 160, v); }
  float view_projection_m10() const { return std::bit_cast<float>(view_projection_m10_bits()); }
  void set_view_projection_m10(float v) const { set_view_projection_m10_bits(std::bit_cast<uint32_t>(v)); }
  uint32_t view_projection_m11_address() const { return address + 164; }
  uint32_t view_projection_m11_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->view_projection_m11); return uint32_t((memory::IsHandle(address + 164) ? uint32_t(memory::OwnerLoad(address + 164, 4)) : guest::LoadU32(address + 164))); }
  void set_view_projection_m11_bits(uint32_t v) const { if (auto* d = direct()) { d->view_projection_m11 = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 164)) memory::OwnerStore(address + 164, 4, v); else guest::StoreU32(address + 164, v); }
  float view_projection_m11() const { return std::bit_cast<float>(view_projection_m11_bits()); }
  void set_view_projection_m11(float v) const { set_view_projection_m11_bits(std::bit_cast<uint32_t>(v)); }
  uint32_t view_projection_m12_address() const { return address + 168; }
  uint32_t view_projection_m12_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->view_projection_m12); return uint32_t((memory::IsHandle(address + 168) ? uint32_t(memory::OwnerLoad(address + 168, 4)) : guest::LoadU32(address + 168))); }
  void set_view_projection_m12_bits(uint32_t v) const { if (auto* d = direct()) { d->view_projection_m12 = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 168)) memory::OwnerStore(address + 168, 4, v); else guest::StoreU32(address + 168, v); }
  float view_projection_m12() const { return std::bit_cast<float>(view_projection_m12_bits()); }
  void set_view_projection_m12(float v) const { set_view_projection_m12_bits(std::bit_cast<uint32_t>(v)); }
  uint32_t view_projection_m13_address() const { return address + 172; }
  uint32_t view_projection_m13_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->view_projection_m13); return uint32_t((memory::IsHandle(address + 172) ? uint32_t(memory::OwnerLoad(address + 172, 4)) : guest::LoadU32(address + 172))); }
  void set_view_projection_m13_bits(uint32_t v) const { if (auto* d = direct()) { d->view_projection_m13 = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 172)) memory::OwnerStore(address + 172, 4, v); else guest::StoreU32(address + 172, v); }
  float view_projection_m13() const { return std::bit_cast<float>(view_projection_m13_bits()); }
  void set_view_projection_m13(float v) const { set_view_projection_m13_bits(std::bit_cast<uint32_t>(v)); }
  uint32_t view_projection_m20_address() const { return address + 176; }
  uint32_t view_projection_m20_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->view_projection_m20); return uint32_t((memory::IsHandle(address + 176) ? uint32_t(memory::OwnerLoad(address + 176, 4)) : guest::LoadU32(address + 176))); }
  void set_view_projection_m20_bits(uint32_t v) const { if (auto* d = direct()) { d->view_projection_m20 = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 176)) memory::OwnerStore(address + 176, 4, v); else guest::StoreU32(address + 176, v); }
  float view_projection_m20() const { return std::bit_cast<float>(view_projection_m20_bits()); }
  void set_view_projection_m20(float v) const { set_view_projection_m20_bits(std::bit_cast<uint32_t>(v)); }
  uint32_t view_projection_m21_address() const { return address + 180; }
  uint32_t view_projection_m21_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->view_projection_m21); return uint32_t((memory::IsHandle(address + 180) ? uint32_t(memory::OwnerLoad(address + 180, 4)) : guest::LoadU32(address + 180))); }
  void set_view_projection_m21_bits(uint32_t v) const { if (auto* d = direct()) { d->view_projection_m21 = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 180)) memory::OwnerStore(address + 180, 4, v); else guest::StoreU32(address + 180, v); }
  float view_projection_m21() const { return std::bit_cast<float>(view_projection_m21_bits()); }
  void set_view_projection_m21(float v) const { set_view_projection_m21_bits(std::bit_cast<uint32_t>(v)); }
  uint32_t view_projection_m22_address() const { return address + 184; }
  uint32_t view_projection_m22_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->view_projection_m22); return uint32_t((memory::IsHandle(address + 184) ? uint32_t(memory::OwnerLoad(address + 184, 4)) : guest::LoadU32(address + 184))); }
  void set_view_projection_m22_bits(uint32_t v) const { if (auto* d = direct()) { d->view_projection_m22 = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 184)) memory::OwnerStore(address + 184, 4, v); else guest::StoreU32(address + 184, v); }
  float view_projection_m22() const { return std::bit_cast<float>(view_projection_m22_bits()); }
  void set_view_projection_m22(float v) const { set_view_projection_m22_bits(std::bit_cast<uint32_t>(v)); }
  uint32_t view_projection_m23_address() const { return address + 188; }
  uint32_t view_projection_m23_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->view_projection_m23); return uint32_t((memory::IsHandle(address + 188) ? uint32_t(memory::OwnerLoad(address + 188, 4)) : guest::LoadU32(address + 188))); }
  void set_view_projection_m23_bits(uint32_t v) const { if (auto* d = direct()) { d->view_projection_m23 = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 188)) memory::OwnerStore(address + 188, 4, v); else guest::StoreU32(address + 188, v); }
  float view_projection_m23() const { return std::bit_cast<float>(view_projection_m23_bits()); }
  void set_view_projection_m23(float v) const { set_view_projection_m23_bits(std::bit_cast<uint32_t>(v)); }
  uint32_t view_projection_m30_address() const { return address + 192; }
  uint32_t view_projection_m30_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->view_projection_m30); return uint32_t((memory::IsHandle(address + 192) ? uint32_t(memory::OwnerLoad(address + 192, 4)) : guest::LoadU32(address + 192))); }
  void set_view_projection_m30_bits(uint32_t v) const { if (auto* d = direct()) { d->view_projection_m30 = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 192)) memory::OwnerStore(address + 192, 4, v); else guest::StoreU32(address + 192, v); }
  float view_projection_m30() const { return std::bit_cast<float>(view_projection_m30_bits()); }
  void set_view_projection_m30(float v) const { set_view_projection_m30_bits(std::bit_cast<uint32_t>(v)); }
  uint32_t view_projection_m31_address() const { return address + 196; }
  uint32_t view_projection_m31_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->view_projection_m31); return uint32_t((memory::IsHandle(address + 196) ? uint32_t(memory::OwnerLoad(address + 196, 4)) : guest::LoadU32(address + 196))); }
  void set_view_projection_m31_bits(uint32_t v) const { if (auto* d = direct()) { d->view_projection_m31 = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 196)) memory::OwnerStore(address + 196, 4, v); else guest::StoreU32(address + 196, v); }
  float view_projection_m31() const { return std::bit_cast<float>(view_projection_m31_bits()); }
  void set_view_projection_m31(float v) const { set_view_projection_m31_bits(std::bit_cast<uint32_t>(v)); }
  uint32_t view_projection_m32_address() const { return address + 200; }
  uint32_t view_projection_m32_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->view_projection_m32); return uint32_t((memory::IsHandle(address + 200) ? uint32_t(memory::OwnerLoad(address + 200, 4)) : guest::LoadU32(address + 200))); }
  void set_view_projection_m32_bits(uint32_t v) const { if (auto* d = direct()) { d->view_projection_m32 = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 200)) memory::OwnerStore(address + 200, 4, v); else guest::StoreU32(address + 200, v); }
  float view_projection_m32() const { return std::bit_cast<float>(view_projection_m32_bits()); }
  void set_view_projection_m32(float v) const { set_view_projection_m32_bits(std::bit_cast<uint32_t>(v)); }
  uint32_t view_projection_m33_address() const { return address + 204; }
  uint32_t view_projection_m33_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->view_projection_m33); return uint32_t((memory::IsHandle(address + 204) ? uint32_t(memory::OwnerLoad(address + 204, 4)) : guest::LoadU32(address + 204))); }
  void set_view_projection_m33_bits(uint32_t v) const { if (auto* d = direct()) { d->view_projection_m33 = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 204)) memory::OwnerStore(address + 204, 4, v); else guest::StoreU32(address + 204, v); }
  float view_projection_m33() const { return std::bit_cast<float>(view_projection_m33_bits()); }
  void set_view_projection_m33(float v) const { set_view_projection_m33_bits(std::bit_cast<uint32_t>(v)); }
  // Camera::Update's view as built, then copied to +16
  uint32_t view_built_address() const { return address + 208; }
  uint8_t* view_built() const { return memory::IsHandle(address) ? static_cast<uint8_t*>(memory::HandleObject(address)) + 208 : guest::Pointer(address + 208); }
  uint32_t view_built_m00_address() const { return address + 208; }
  uint32_t view_built_m00_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->view_built_m00); return uint32_t((memory::IsHandle(address + 208) ? uint32_t(memory::OwnerLoad(address + 208, 4)) : guest::LoadU32(address + 208))); }
  void set_view_built_m00_bits(uint32_t v) const { if (auto* d = direct()) { d->view_built_m00 = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 208)) memory::OwnerStore(address + 208, 4, v); else guest::StoreU32(address + 208, v); }
  float view_built_m00() const { return std::bit_cast<float>(view_built_m00_bits()); }
  void set_view_built_m00(float v) const { set_view_built_m00_bits(std::bit_cast<uint32_t>(v)); }
  uint32_t view_built_m01_address() const { return address + 212; }
  uint32_t view_built_m01_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->view_built_m01); return uint32_t((memory::IsHandle(address + 212) ? uint32_t(memory::OwnerLoad(address + 212, 4)) : guest::LoadU32(address + 212))); }
  void set_view_built_m01_bits(uint32_t v) const { if (auto* d = direct()) { d->view_built_m01 = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 212)) memory::OwnerStore(address + 212, 4, v); else guest::StoreU32(address + 212, v); }
  float view_built_m01() const { return std::bit_cast<float>(view_built_m01_bits()); }
  void set_view_built_m01(float v) const { set_view_built_m01_bits(std::bit_cast<uint32_t>(v)); }
  uint32_t view_built_m02_address() const { return address + 216; }
  uint32_t view_built_m02_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->view_built_m02); return uint32_t((memory::IsHandle(address + 216) ? uint32_t(memory::OwnerLoad(address + 216, 4)) : guest::LoadU32(address + 216))); }
  void set_view_built_m02_bits(uint32_t v) const { if (auto* d = direct()) { d->view_built_m02 = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 216)) memory::OwnerStore(address + 216, 4, v); else guest::StoreU32(address + 216, v); }
  float view_built_m02() const { return std::bit_cast<float>(view_built_m02_bits()); }
  void set_view_built_m02(float v) const { set_view_built_m02_bits(std::bit_cast<uint32_t>(v)); }
  uint32_t view_built_m03_address() const { return address + 220; }
  uint32_t view_built_m03_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->view_built_m03); return uint32_t((memory::IsHandle(address + 220) ? uint32_t(memory::OwnerLoad(address + 220, 4)) : guest::LoadU32(address + 220))); }
  void set_view_built_m03_bits(uint32_t v) const { if (auto* d = direct()) { d->view_built_m03 = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 220)) memory::OwnerStore(address + 220, 4, v); else guest::StoreU32(address + 220, v); }
  float view_built_m03() const { return std::bit_cast<float>(view_built_m03_bits()); }
  void set_view_built_m03(float v) const { set_view_built_m03_bits(std::bit_cast<uint32_t>(v)); }
  uint32_t view_built_m10_address() const { return address + 224; }
  uint32_t view_built_m10_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->view_built_m10); return uint32_t((memory::IsHandle(address + 224) ? uint32_t(memory::OwnerLoad(address + 224, 4)) : guest::LoadU32(address + 224))); }
  void set_view_built_m10_bits(uint32_t v) const { if (auto* d = direct()) { d->view_built_m10 = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 224)) memory::OwnerStore(address + 224, 4, v); else guest::StoreU32(address + 224, v); }
  float view_built_m10() const { return std::bit_cast<float>(view_built_m10_bits()); }
  void set_view_built_m10(float v) const { set_view_built_m10_bits(std::bit_cast<uint32_t>(v)); }
  uint32_t view_built_m11_address() const { return address + 228; }
  uint32_t view_built_m11_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->view_built_m11); return uint32_t((memory::IsHandle(address + 228) ? uint32_t(memory::OwnerLoad(address + 228, 4)) : guest::LoadU32(address + 228))); }
  void set_view_built_m11_bits(uint32_t v) const { if (auto* d = direct()) { d->view_built_m11 = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 228)) memory::OwnerStore(address + 228, 4, v); else guest::StoreU32(address + 228, v); }
  float view_built_m11() const { return std::bit_cast<float>(view_built_m11_bits()); }
  void set_view_built_m11(float v) const { set_view_built_m11_bits(std::bit_cast<uint32_t>(v)); }
  uint32_t view_built_m12_address() const { return address + 232; }
  uint32_t view_built_m12_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->view_built_m12); return uint32_t((memory::IsHandle(address + 232) ? uint32_t(memory::OwnerLoad(address + 232, 4)) : guest::LoadU32(address + 232))); }
  void set_view_built_m12_bits(uint32_t v) const { if (auto* d = direct()) { d->view_built_m12 = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 232)) memory::OwnerStore(address + 232, 4, v); else guest::StoreU32(address + 232, v); }
  float view_built_m12() const { return std::bit_cast<float>(view_built_m12_bits()); }
  void set_view_built_m12(float v) const { set_view_built_m12_bits(std::bit_cast<uint32_t>(v)); }
  uint32_t view_built_m13_address() const { return address + 236; }
  uint32_t view_built_m13_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->view_built_m13); return uint32_t((memory::IsHandle(address + 236) ? uint32_t(memory::OwnerLoad(address + 236, 4)) : guest::LoadU32(address + 236))); }
  void set_view_built_m13_bits(uint32_t v) const { if (auto* d = direct()) { d->view_built_m13 = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 236)) memory::OwnerStore(address + 236, 4, v); else guest::StoreU32(address + 236, v); }
  float view_built_m13() const { return std::bit_cast<float>(view_built_m13_bits()); }
  void set_view_built_m13(float v) const { set_view_built_m13_bits(std::bit_cast<uint32_t>(v)); }
  uint32_t view_built_m20_address() const { return address + 240; }
  uint32_t view_built_m20_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->view_built_m20); return uint32_t((memory::IsHandle(address + 240) ? uint32_t(memory::OwnerLoad(address + 240, 4)) : guest::LoadU32(address + 240))); }
  void set_view_built_m20_bits(uint32_t v) const { if (auto* d = direct()) { d->view_built_m20 = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 240)) memory::OwnerStore(address + 240, 4, v); else guest::StoreU32(address + 240, v); }
  float view_built_m20() const { return std::bit_cast<float>(view_built_m20_bits()); }
  void set_view_built_m20(float v) const { set_view_built_m20_bits(std::bit_cast<uint32_t>(v)); }
  uint32_t view_built_m21_address() const { return address + 244; }
  uint32_t view_built_m21_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->view_built_m21); return uint32_t((memory::IsHandle(address + 244) ? uint32_t(memory::OwnerLoad(address + 244, 4)) : guest::LoadU32(address + 244))); }
  void set_view_built_m21_bits(uint32_t v) const { if (auto* d = direct()) { d->view_built_m21 = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 244)) memory::OwnerStore(address + 244, 4, v); else guest::StoreU32(address + 244, v); }
  float view_built_m21() const { return std::bit_cast<float>(view_built_m21_bits()); }
  void set_view_built_m21(float v) const { set_view_built_m21_bits(std::bit_cast<uint32_t>(v)); }
  uint32_t view_built_m22_address() const { return address + 248; }
  uint32_t view_built_m22_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->view_built_m22); return uint32_t((memory::IsHandle(address + 248) ? uint32_t(memory::OwnerLoad(address + 248, 4)) : guest::LoadU32(address + 248))); }
  void set_view_built_m22_bits(uint32_t v) const { if (auto* d = direct()) { d->view_built_m22 = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 248)) memory::OwnerStore(address + 248, 4, v); else guest::StoreU32(address + 248, v); }
  float view_built_m22() const { return std::bit_cast<float>(view_built_m22_bits()); }
  void set_view_built_m22(float v) const { set_view_built_m22_bits(std::bit_cast<uint32_t>(v)); }
  uint32_t view_built_m23_address() const { return address + 252; }
  uint32_t view_built_m23_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->view_built_m23); return uint32_t((memory::IsHandle(address + 252) ? uint32_t(memory::OwnerLoad(address + 252, 4)) : guest::LoadU32(address + 252))); }
  void set_view_built_m23_bits(uint32_t v) const { if (auto* d = direct()) { d->view_built_m23 = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 252)) memory::OwnerStore(address + 252, 4, v); else guest::StoreU32(address + 252, v); }
  float view_built_m23() const { return std::bit_cast<float>(view_built_m23_bits()); }
  void set_view_built_m23(float v) const { set_view_built_m23_bits(std::bit_cast<uint32_t>(v)); }
  uint32_t view_built_m30_address() const { return address + 256; }
  uint32_t view_built_m30_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->view_built_m30); return uint32_t((memory::IsHandle(address + 256) ? uint32_t(memory::OwnerLoad(address + 256, 4)) : guest::LoadU32(address + 256))); }
  void set_view_built_m30_bits(uint32_t v) const { if (auto* d = direct()) { d->view_built_m30 = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 256)) memory::OwnerStore(address + 256, 4, v); else guest::StoreU32(address + 256, v); }
  float view_built_m30() const { return std::bit_cast<float>(view_built_m30_bits()); }
  void set_view_built_m30(float v) const { set_view_built_m30_bits(std::bit_cast<uint32_t>(v)); }
  uint32_t view_built_m31_address() const { return address + 260; }
  uint32_t view_built_m31_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->view_built_m31); return uint32_t((memory::IsHandle(address + 260) ? uint32_t(memory::OwnerLoad(address + 260, 4)) : guest::LoadU32(address + 260))); }
  void set_view_built_m31_bits(uint32_t v) const { if (auto* d = direct()) { d->view_built_m31 = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 260)) memory::OwnerStore(address + 260, 4, v); else guest::StoreU32(address + 260, v); }
  float view_built_m31() const { return std::bit_cast<float>(view_built_m31_bits()); }
  void set_view_built_m31(float v) const { set_view_built_m31_bits(std::bit_cast<uint32_t>(v)); }
  uint32_t view_built_m32_address() const { return address + 264; }
  uint32_t view_built_m32_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->view_built_m32); return uint32_t((memory::IsHandle(address + 264) ? uint32_t(memory::OwnerLoad(address + 264, 4)) : guest::LoadU32(address + 264))); }
  void set_view_built_m32_bits(uint32_t v) const { if (auto* d = direct()) { d->view_built_m32 = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 264)) memory::OwnerStore(address + 264, 4, v); else guest::StoreU32(address + 264, v); }
  float view_built_m32() const { return std::bit_cast<float>(view_built_m32_bits()); }
  void set_view_built_m32(float v) const { set_view_built_m32_bits(std::bit_cast<uint32_t>(v)); }
  uint32_t view_built_m33_address() const { return address + 268; }
  uint32_t view_built_m33_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->view_built_m33); return uint32_t((memory::IsHandle(address + 268) ? uint32_t(memory::OwnerLoad(address + 268, 4)) : guest::LoadU32(address + 268))); }
  void set_view_built_m33_bits(uint32_t v) const { if (auto* d = direct()) { d->view_built_m33 = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 268)) memory::OwnerStore(address + 268, 4, v); else guest::StoreU32(address + 268, v); }
  float view_built_m33() const { return std::bit_cast<float>(view_built_m33_bits()); }
  void set_view_built_m33(float v) const { set_view_built_m33_bits(std::bit_cast<uint32_t>(v)); }
  // the position Camera::Update builds the view from (w 1.0); x and y as one doubleword (the originals' ld/std copies)
  uint32_t position_xy_address() const { return address + 272; }
  uint64_t position_xy_bits() const { if (auto* d = direct()) return d->position_xy; return uint64_t((memory::IsHandle(address + 272) ? uint64_t(memory::OwnerLoad(address + 272, 8)) : guest::LoadU64(address + 272))); }
  void set_position_xy_bits(uint64_t v) const { if (auto* d = direct()) { d->position_xy = v; return; } if (memory::IsHandle(address + 272)) memory::OwnerStore(address + 272, 8, v); else guest::StoreU64(address + 272, v); }
  uint64_t position_xy() const { if (auto* d = direct()) return d->position_xy; return uint64_t((memory::IsHandle(address + 272) ? uint64_t(memory::OwnerLoad(address + 272, 8)) : guest::LoadU64(address + 272))); }
  void set_position_xy(uint64_t v) const { if (auto* d = direct()) { d->position_xy = v; return; } if (memory::IsHandle(address + 272)) memory::OwnerStore(address + 272, 8, v); else guest::StoreU64(address + 272, v); }
  // the position Camera::Update builds the view from (w 1.0)
  uint32_t position_x_address() const { return address + 272; }
  uint32_t position_x_bits() const { if (auto* d = direct()) return uint32_t(memory::LoadOverlay(reinterpret_cast<uint8_t*>(d), kAppCameraCameraLayout, 272, 4)); return uint32_t((memory::IsHandle(address + 272) ? uint32_t(memory::OwnerLoad(address + 272, 4)) : guest::LoadU32(address + 272))); }
  void set_position_x_bits(uint32_t v) const { if (auto* d = direct()) { memory::StoreOverlay(reinterpret_cast<uint8_t*>(d), kAppCameraCameraLayout, 272, 4, v); return; } if (memory::IsHandle(address + 272)) memory::OwnerStore(address + 272, 4, v); else guest::StoreU32(address + 272, v); }
  float position_x() const { return std::bit_cast<float>(position_x_bits()); }
  void set_position_x(float v) const { set_position_x_bits(std::bit_cast<uint32_t>(v)); }
  uint32_t position_y_address() const { return address + 276; }
  uint32_t position_y_bits() const { if (auto* d = direct()) return uint32_t(memory::LoadOverlay(reinterpret_cast<uint8_t*>(d), kAppCameraCameraLayout, 276, 4)); return uint32_t((memory::IsHandle(address + 276) ? uint32_t(memory::OwnerLoad(address + 276, 4)) : guest::LoadU32(address + 276))); }
  void set_position_y_bits(uint32_t v) const { if (auto* d = direct()) { memory::StoreOverlay(reinterpret_cast<uint8_t*>(d), kAppCameraCameraLayout, 276, 4, v); return; } if (memory::IsHandle(address + 276)) memory::OwnerStore(address + 276, 4, v); else guest::StoreU32(address + 276, v); }
  float position_y() const { return std::bit_cast<float>(position_y_bits()); }
  void set_position_y(float v) const { set_position_y_bits(std::bit_cast<uint32_t>(v)); }
  // z and w as one doubleword
  uint32_t position_zw_address() const { return address + 280; }
  uint64_t position_zw_bits() const { if (auto* d = direct()) return d->position_zw; return uint64_t((memory::IsHandle(address + 280) ? uint64_t(memory::OwnerLoad(address + 280, 8)) : guest::LoadU64(address + 280))); }
  void set_position_zw_bits(uint64_t v) const { if (auto* d = direct()) { d->position_zw = v; return; } if (memory::IsHandle(address + 280)) memory::OwnerStore(address + 280, 8, v); else guest::StoreU64(address + 280, v); }
  uint64_t position_zw() const { if (auto* d = direct()) return d->position_zw; return uint64_t((memory::IsHandle(address + 280) ? uint64_t(memory::OwnerLoad(address + 280, 8)) : guest::LoadU64(address + 280))); }
  void set_position_zw(uint64_t v) const { if (auto* d = direct()) { d->position_zw = v; return; } if (memory::IsHandle(address + 280)) memory::OwnerStore(address + 280, 8, v); else guest::StoreU64(address + 280, v); }
  uint32_t position_z_address() const { return address + 280; }
  uint32_t position_z_bits() const { if (auto* d = direct()) return uint32_t(memory::LoadOverlay(reinterpret_cast<uint8_t*>(d), kAppCameraCameraLayout, 280, 4)); return uint32_t((memory::IsHandle(address + 280) ? uint32_t(memory::OwnerLoad(address + 280, 4)) : guest::LoadU32(address + 280))); }
  void set_position_z_bits(uint32_t v) const { if (auto* d = direct()) { memory::StoreOverlay(reinterpret_cast<uint8_t*>(d), kAppCameraCameraLayout, 280, 4, v); return; } if (memory::IsHandle(address + 280)) memory::OwnerStore(address + 280, 4, v); else guest::StoreU32(address + 280, v); }
  float position_z() const { return std::bit_cast<float>(position_z_bits()); }
  void set_position_z(float v) const { set_position_z_bits(std::bit_cast<uint32_t>(v)); }
  uint32_t position_w_address() const { return address + 284; }
  uint32_t position_w_bits() const { if (auto* d = direct()) return uint32_t(memory::LoadOverlay(reinterpret_cast<uint8_t*>(d), kAppCameraCameraLayout, 284, 4)); return uint32_t((memory::IsHandle(address + 284) ? uint32_t(memory::OwnerLoad(address + 284, 4)) : guest::LoadU32(address + 284))); }
  void set_position_w_bits(uint32_t v) const { if (auto* d = direct()) { memory::StoreOverlay(reinterpret_cast<uint8_t*>(d), kAppCameraCameraLayout, 284, 4, v); return; } if (memory::IsHandle(address + 284)) memory::OwnerStore(address + 284, 4, v); else guest::StoreU32(address + 284, v); }
  float position_w() const { return std::bit_cast<float>(position_w_bits()); }
  void set_position_w(float v) const { set_position_w_bits(std::bit_cast<uint32_t>(v)); }
  // the Euler angles: x turns by RotateX, y by RotateY, z by RotateZ (negated); x and y as one doubleword (the originals' ld/std copies)
  uint32_t angles_xy_address() const { return address + 288; }
  uint64_t angles_xy_bits() const { if (auto* d = direct()) return d->angles_xy; return uint64_t((memory::IsHandle(address + 288) ? uint64_t(memory::OwnerLoad(address + 288, 8)) : guest::LoadU64(address + 288))); }
  void set_angles_xy_bits(uint64_t v) const { if (auto* d = direct()) { d->angles_xy = v; return; } if (memory::IsHandle(address + 288)) memory::OwnerStore(address + 288, 8, v); else guest::StoreU64(address + 288, v); }
  uint64_t angles_xy() const { if (auto* d = direct()) return d->angles_xy; return uint64_t((memory::IsHandle(address + 288) ? uint64_t(memory::OwnerLoad(address + 288, 8)) : guest::LoadU64(address + 288))); }
  void set_angles_xy(uint64_t v) const { if (auto* d = direct()) { d->angles_xy = v; return; } if (memory::IsHandle(address + 288)) memory::OwnerStore(address + 288, 8, v); else guest::StoreU64(address + 288, v); }
  // the Euler angles: x turns by RotateX, y by RotateY, z by RotateZ (negated)
  uint32_t angles_x_address() const { return address + 288; }
  uint32_t angles_x_bits() const { if (auto* d = direct()) return uint32_t(memory::LoadOverlay(reinterpret_cast<uint8_t*>(d), kAppCameraCameraLayout, 288, 4)); return uint32_t((memory::IsHandle(address + 288) ? uint32_t(memory::OwnerLoad(address + 288, 4)) : guest::LoadU32(address + 288))); }
  void set_angles_x_bits(uint32_t v) const { if (auto* d = direct()) { memory::StoreOverlay(reinterpret_cast<uint8_t*>(d), kAppCameraCameraLayout, 288, 4, v); return; } if (memory::IsHandle(address + 288)) memory::OwnerStore(address + 288, 4, v); else guest::StoreU32(address + 288, v); }
  float angles_x() const { return std::bit_cast<float>(angles_x_bits()); }
  void set_angles_x(float v) const { set_angles_x_bits(std::bit_cast<uint32_t>(v)); }
  uint32_t angles_y_address() const { return address + 292; }
  uint32_t angles_y_bits() const { if (auto* d = direct()) return uint32_t(memory::LoadOverlay(reinterpret_cast<uint8_t*>(d), kAppCameraCameraLayout, 292, 4)); return uint32_t((memory::IsHandle(address + 292) ? uint32_t(memory::OwnerLoad(address + 292, 4)) : guest::LoadU32(address + 292))); }
  void set_angles_y_bits(uint32_t v) const { if (auto* d = direct()) { memory::StoreOverlay(reinterpret_cast<uint8_t*>(d), kAppCameraCameraLayout, 292, 4, v); return; } if (memory::IsHandle(address + 292)) memory::OwnerStore(address + 292, 4, v); else guest::StoreU32(address + 292, v); }
  float angles_y() const { return std::bit_cast<float>(angles_y_bits()); }
  void set_angles_y(float v) const { set_angles_y_bits(std::bit_cast<uint32_t>(v)); }
  // z and w as one doubleword
  uint32_t angles_zw_address() const { return address + 296; }
  uint64_t angles_zw_bits() const { if (auto* d = direct()) return d->angles_zw; return uint64_t((memory::IsHandle(address + 296) ? uint64_t(memory::OwnerLoad(address + 296, 8)) : guest::LoadU64(address + 296))); }
  void set_angles_zw_bits(uint64_t v) const { if (auto* d = direct()) { d->angles_zw = v; return; } if (memory::IsHandle(address + 296)) memory::OwnerStore(address + 296, 8, v); else guest::StoreU64(address + 296, v); }
  uint64_t angles_zw() const { if (auto* d = direct()) return d->angles_zw; return uint64_t((memory::IsHandle(address + 296) ? uint64_t(memory::OwnerLoad(address + 296, 8)) : guest::LoadU64(address + 296))); }
  void set_angles_zw(uint64_t v) const { if (auto* d = direct()) { d->angles_zw = v; return; } if (memory::IsHandle(address + 296)) memory::OwnerStore(address + 296, 8, v); else guest::StoreU64(address + 296, v); }
  uint32_t angles_z_address() const { return address + 296; }
  uint32_t angles_z_bits() const { if (auto* d = direct()) return uint32_t(memory::LoadOverlay(reinterpret_cast<uint8_t*>(d), kAppCameraCameraLayout, 296, 4)); return uint32_t((memory::IsHandle(address + 296) ? uint32_t(memory::OwnerLoad(address + 296, 4)) : guest::LoadU32(address + 296))); }
  void set_angles_z_bits(uint32_t v) const { if (auto* d = direct()) { memory::StoreOverlay(reinterpret_cast<uint8_t*>(d), kAppCameraCameraLayout, 296, 4, v); return; } if (memory::IsHandle(address + 296)) memory::OwnerStore(address + 296, 4, v); else guest::StoreU32(address + 296, v); }
  float angles_z() const { return std::bit_cast<float>(angles_z_bits()); }
  void set_angles_z(float v) const { set_angles_z_bits(std::bit_cast<uint32_t>(v)); }
  uint32_t angles_w_address() const { return address + 300; }
  uint32_t angles_w_bits() const { if (auto* d = direct()) return uint32_t(memory::LoadOverlay(reinterpret_cast<uint8_t*>(d), kAppCameraCameraLayout, 300, 4)); return uint32_t((memory::IsHandle(address + 300) ? uint32_t(memory::OwnerLoad(address + 300, 4)) : guest::LoadU32(address + 300))); }
  void set_angles_w_bits(uint32_t v) const { if (auto* d = direct()) { memory::StoreOverlay(reinterpret_cast<uint8_t*>(d), kAppCameraCameraLayout, 300, 4, v); return; } if (memory::IsHandle(address + 300)) memory::OwnerStore(address + 300, 4, v); else guest::StoreU32(address + 300, v); }
  float angles_w() const { return std::bit_cast<float>(angles_w_bits()); }
  void set_angles_w(float v) const { set_angles_w_bits(std::bit_cast<uint32_t>(v)); }
  // a 4x4 matrix, probably (Camera::Camera sets its rows' fourth words to 1.0)
  uint32_t unknown_304_address() const { return address + 304; }
  uint8_t* unknown_304() const { return memory::IsHandle(address) ? static_cast<uint8_t*>(memory::HandleObject(address)) + 304 : guest::Pointer(address + 304); }
  // radians, wrapped into [-pi, pi]
  uint32_t field_of_view_address() const { return address + 368; }
  uint32_t field_of_view_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->field_of_view); return uint32_t((memory::IsHandle(address + 368) ? uint32_t(memory::OwnerLoad(address + 368, 4)) : guest::LoadU32(address + 368))); }
  void set_field_of_view_bits(uint32_t v) const { if (auto* d = direct()) { d->field_of_view = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 368)) memory::OwnerStore(address + 368, 4, v); else guest::StoreU32(address + 368, v); }
  float field_of_view() const { return std::bit_cast<float>(field_of_view_bits()); }
  void set_field_of_view(float v) const { set_field_of_view_bits(std::bit_cast<uint32_t>(v)); }
  // Camera::Update: +380 x 0.5 / the half field of view's cosine polynomial x its sine polynomial
  uint32_t view_scale_address() const { return address + 372; }
  uint32_t view_scale_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->view_scale); return uint32_t((memory::IsHandle(address + 372) ? uint32_t(memory::OwnerLoad(address + 372, 4)) : guest::LoadU32(address + 372))); }
  void set_view_scale_bits(uint32_t v) const { if (auto* d = direct()) { d->view_scale = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 372)) memory::OwnerStore(address + 372, 4, v); else guest::StoreU32(address + 372, v); }
  float view_scale() const { return std::bit_cast<float>(view_scale_bits()); }
  void set_view_scale(float v) const { set_view_scale_bits(std::bit_cast<uint32_t>(v)); }
  // the viewport's width
  uint32_t width_address() const { return address + 376; }
  uint32_t width_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->width); return uint32_t((memory::IsHandle(address + 376) ? uint32_t(memory::OwnerLoad(address + 376, 4)) : guest::LoadU32(address + 376))); }
  void set_width_bits(uint32_t v) const { if (auto* d = direct()) { d->width = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 376)) memory::OwnerStore(address + 376, 4, v); else guest::StoreU32(address + 376, v); }
  float width() const { return std::bit_cast<float>(width_bits()); }
  void set_width(float v) const { set_width_bits(std::bit_cast<uint32_t>(v)); }
  // the viewport's height
  uint32_t height_address() const { return address + 380; }
  uint32_t height_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->height); return uint32_t((memory::IsHandle(address + 380) ? uint32_t(memory::OwnerLoad(address + 380, 4)) : guest::LoadU32(address + 380))); }
  void set_height_bits(uint32_t v) const { if (auto* d = direct()) { d->height = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 380)) memory::OwnerStore(address + 380, 4, v); else guest::StoreU32(address + 380, v); }
  float height() const { return std::bit_cast<float>(height_bits()); }
  void set_height(float v) const { set_height_bits(std::bit_cast<uint32_t>(v)); }
  // the near plane
  uint32_t near_address() const { return address + 384; }
  uint32_t near_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->near); return uint32_t((memory::IsHandle(address + 384) ? uint32_t(memory::OwnerLoad(address + 384, 4)) : guest::LoadU32(address + 384))); }
  void set_near_bits(uint32_t v) const { if (auto* d = direct()) { d->near = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 384)) memory::OwnerStore(address + 384, 4, v); else guest::StoreU32(address + 384, v); }
  float near() const { return std::bit_cast<float>(near_bits()); }
  void set_near(float v) const { set_near_bits(std::bit_cast<uint32_t>(v)); }
  // the far plane
  uint32_t far_address() const { return address + 388; }
  uint32_t far_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->far); return uint32_t((memory::IsHandle(address + 388) ? uint32_t(memory::OwnerLoad(address + 388, 4)) : guest::LoadU32(address + 388))); }
  void set_far_bits(uint32_t v) const { if (auto* d = direct()) { d->far = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 388)) memory::OwnerStore(address + 388, 4, v); else guest::StoreU32(address + 388, v); }
  float far() const { return std::bit_cast<float>(far_bits()); }
  void set_far(float v) const { set_far_bits(std::bit_cast<uint32_t>(v)); }
  // width / height
  uint32_t aspect_address() const { return address + 392; }
  uint32_t aspect_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->aspect); return uint32_t((memory::IsHandle(address + 392) ? uint32_t(memory::OwnerLoad(address + 392, 4)) : guest::LoadU32(address + 392))); }
  void set_aspect_bits(uint32_t v) const { if (auto* d = direct()) { d->aspect = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 392)) memory::OwnerStore(address + 392, 4, v); else guest::StoreU32(address + 392, v); }
  float aspect() const { return std::bit_cast<float>(aspect_bits()); }
  void set_aspect(float v) const { set_aspect_bits(std::bit_cast<uint32_t>(v)); }
  // (0, 0, 0, 1) when made
  uint32_t unknown_400_address() const { return address + 400; }
  uint8_t* unknown_400() const { return memory::IsHandle(address) ? static_cast<uint8_t*>(memory::HandleObject(address)) + 400 : guest::Pointer(address + 400); }
  // (0, 0, 10, 1) when made
  uint32_t unknown_416_address() const { return address + 416; }
  uint8_t* unknown_416() const { return memory::IsHandle(address) ? static_cast<uint8_t*>(memory::HandleObject(address)) + 416 : guest::Pointer(address + 416); }
  // the position (+272) when made
  uint32_t unknown_432_address() const { return address + 432; }
  uint8_t* unknown_432() const { return memory::IsHandle(address) ? static_cast<uint8_t*>(memory::HandleObject(address)) + 432 : guest::Pointer(address + 432); }
  // +416 when made
  uint32_t unknown_448_address() const { return address + 448; }
  uint8_t* unknown_448() const { return memory::IsHandle(address) ? static_cast<uint8_t*>(memory::HandleObject(address)) + 448 : guest::Pointer(address + 448); }
  // +416 when made
  uint32_t unknown_464_address() const { return address + 464; }
  uint8_t* unknown_464() const { return memory::IsHandle(address) ? static_cast<uint8_t*>(memory::HandleObject(address)) + 464 : guest::Pointer(address + 464); }
  // 1.0 at +492 when made
  uint32_t unknown_480_address() const { return address + 480; }
  uint8_t* unknown_480() const { return memory::IsHandle(address) ? static_cast<uint8_t*>(memory::HandleObject(address)) + 480 : guest::Pointer(address + 480); }
  // 1.0 at +508 when made
  uint32_t unknown_496_address() const { return address + 496; }
  uint8_t* unknown_496() const { return memory::IsHandle(address) ? static_cast<uint8_t*>(memory::HandleObject(address)) + 496 : guest::Pointer(address + 496); }
  // 1.0 at +524 when made
  uint32_t unknown_512_address() const { return address + 512; }
  uint8_t* unknown_512() const { return memory::IsHandle(address) ? static_cast<uint8_t*>(memory::HandleObject(address)) + 512 : guest::Pointer(address + 512); }
  // 1.0 at +572 when made
  uint32_t unknown_560_address() const { return address + 560; }
  uint8_t* unknown_560() const { return memory::IsHandle(address) ? static_cast<uint8_t*>(memory::HandleObject(address)) + 560 : guest::Pointer(address + 560); }
  // 1.0 at +588 when made
  uint32_t unknown_576_address() const { return address + 576; }
  uint8_t* unknown_576() const { return memory::IsHandle(address) ? static_cast<uint8_t*>(memory::HandleObject(address)) + 576 : guest::Pointer(address + 576); }
  // 1.0 at +604 when made
  uint32_t unknown_592_address() const { return address + 592; }
  uint8_t* unknown_592() const { return memory::IsHandle(address) ? static_cast<uint8_t*>(memory::HandleObject(address)) + 592 : guest::Pointer(address + 592); }
  // 1.0 at +620 when made
  uint32_t unknown_608_address() const { return address + 608; }
  uint8_t* unknown_608() const { return memory::IsHandle(address) ? static_cast<uint8_t*>(memory::HandleObject(address)) + 608 : guest::Pointer(address + 608); }
  // (0, 0, 0, 1) when made
  uint32_t unknown_624_address() const { return address + 624; }
  uint8_t* unknown_624() const { return memory::IsHandle(address) ? static_cast<uint8_t*>(memory::HandleObject(address)) + 624 : guest::Pointer(address + 624); }
  // (0, 0, 0, 1) when made
  uint32_t unknown_640_address() const { return address + 640; }
  uint8_t* unknown_640() const { return memory::IsHandle(address) ? static_cast<uint8_t*>(memory::HandleObject(address)) + 640 : guest::Pointer(address + 640); }
  // (0, 0, 0, 1) when made
  uint32_t unknown_656_address() const { return address + 656; }
  uint8_t* unknown_656() const { return memory::IsHandle(address) ? static_cast<uint8_t*>(memory::HandleObject(address)) + 656 : guest::Pointer(address + 656); }
  // 45.0 when made
  uint32_t unknown_672_address() const { return address + 672; }
  uint32_t unknown_672_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->unknown_672); return uint32_t((memory::IsHandle(address + 672) ? uint32_t(memory::OwnerLoad(address + 672, 4)) : guest::LoadU32(address + 672))); }
  void set_unknown_672_bits(uint32_t v) const { if (auto* d = direct()) { d->unknown_672 = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 672)) memory::OwnerStore(address + 672, 4, v); else guest::StoreU32(address + 672, v); }
  float unknown_672() const { return std::bit_cast<float>(unknown_672_bits()); }
  void set_unknown_672(float v) const { set_unknown_672_bits(std::bit_cast<uint32_t>(v)); }
  // 0.09 when made
  uint32_t unknown_676_address() const { return address + 676; }
  uint32_t unknown_676_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->unknown_676); return uint32_t((memory::IsHandle(address + 676) ? uint32_t(memory::OwnerLoad(address + 676, 4)) : guest::LoadU32(address + 676))); }
  void set_unknown_676_bits(uint32_t v) const { if (auto* d = direct()) { d->unknown_676 = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 676)) memory::OwnerStore(address + 676, 4, v); else guest::StoreU32(address + 676, v); }
  float unknown_676() const { return std::bit_cast<float>(unknown_676_bits()); }
  void set_unknown_676(float v) const { set_unknown_676_bits(std::bit_cast<uint32_t>(v)); }
  // 1.5 when made
  uint32_t unknown_680_address() const { return address + 680; }
  uint32_t unknown_680_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->unknown_680); return uint32_t((memory::IsHandle(address + 680) ? uint32_t(memory::OwnerLoad(address + 680, 4)) : guest::LoadU32(address + 680))); }
  void set_unknown_680_bits(uint32_t v) const { if (auto* d = direct()) { d->unknown_680 = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 680)) memory::OwnerStore(address + 680, 4, v); else guest::StoreU32(address + 680, v); }
  float unknown_680() const { return std::bit_cast<float>(unknown_680_bits()); }
  void set_unknown_680(float v) const { set_unknown_680_bits(std::bit_cast<uint32_t>(v)); }
  // 0.0 when made
  uint32_t unknown_684_address() const { return address + 684; }
  uint32_t unknown_684_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->unknown_684); return uint32_t((memory::IsHandle(address + 684) ? uint32_t(memory::OwnerLoad(address + 684, 4)) : guest::LoadU32(address + 684))); }
  void set_unknown_684_bits(uint32_t v) const { if (auto* d = direct()) { d->unknown_684 = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 684)) memory::OwnerStore(address + 684, 4, v); else guest::StoreU32(address + 684, v); }
  float unknown_684() const { return std::bit_cast<float>(unknown_684_bits()); }
  void set_unknown_684(float v) const { set_unknown_684_bits(std::bit_cast<uint32_t>(v)); }
  // 30.0 when made
  uint32_t unknown_688_address() const { return address + 688; }
  uint32_t unknown_688_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->unknown_688); return uint32_t((memory::IsHandle(address + 688) ? uint32_t(memory::OwnerLoad(address + 688, 4)) : guest::LoadU32(address + 688))); }
  void set_unknown_688_bits(uint32_t v) const { if (auto* d = direct()) { d->unknown_688 = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 688)) memory::OwnerStore(address + 688, 4, v); else guest::StoreU32(address + 688, v); }
  float unknown_688() const { return std::bit_cast<float>(unknown_688_bits()); }
  void set_unknown_688(float v) const { set_unknown_688_bits(std::bit_cast<uint32_t>(v)); }
  // 200.0 when made
  uint32_t unknown_692_address() const { return address + 692; }
  uint32_t unknown_692_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->unknown_692); return uint32_t((memory::IsHandle(address + 692) ? uint32_t(memory::OwnerLoad(address + 692, 4)) : guest::LoadU32(address + 692))); }
  void set_unknown_692_bits(uint32_t v) const { if (auto* d = direct()) { d->unknown_692 = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 692)) memory::OwnerStore(address + 692, 4, v); else guest::StoreU32(address + 692, v); }
  float unknown_692() const { return std::bit_cast<float>(unknown_692_bits()); }
  void set_unknown_692(float v) const { set_unknown_692_bits(std::bit_cast<uint32_t>(v)); }
  // -89.0 when made
  uint32_t unknown_804_address() const { return address + 804; }
  uint32_t unknown_804_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->unknown_804); return uint32_t((memory::IsHandle(address + 804) ? uint32_t(memory::OwnerLoad(address + 804, 4)) : guest::LoadU32(address + 804))); }
  void set_unknown_804_bits(uint32_t v) const { if (auto* d = direct()) { d->unknown_804 = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 804)) memory::OwnerStore(address + 804, 4, v); else guest::StoreU32(address + 804, v); }
  float unknown_804() const { return std::bit_cast<float>(unknown_804_bits()); }
  void set_unknown_804(float v) const { set_unknown_804_bits(std::bit_cast<uint32_t>(v)); }
  // 89.0 when made
  uint32_t unknown_808_address() const { return address + 808; }
  uint32_t unknown_808_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->unknown_808); return uint32_t((memory::IsHandle(address + 808) ? uint32_t(memory::OwnerLoad(address + 808, 4)) : guest::LoadU32(address + 808))); }
  void set_unknown_808_bits(uint32_t v) const { if (auto* d = direct()) { d->unknown_808 = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 808)) memory::OwnerStore(address + 808, 4, v); else guest::StoreU32(address + 808, v); }
  float unknown_808() const { return std::bit_cast<float>(unknown_808_bits()); }
  void set_unknown_808(float v) const { set_unknown_808_bits(std::bit_cast<uint32_t>(v)); }
  // -45.0 when made
  uint32_t unknown_812_address() const { return address + 812; }
  uint32_t unknown_812_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->unknown_812); return uint32_t((memory::IsHandle(address + 812) ? uint32_t(memory::OwnerLoad(address + 812, 4)) : guest::LoadU32(address + 812))); }
  void set_unknown_812_bits(uint32_t v) const { if (auto* d = direct()) { d->unknown_812 = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 812)) memory::OwnerStore(address + 812, 4, v); else guest::StoreU32(address + 812, v); }
  float unknown_812() const { return std::bit_cast<float>(unknown_812_bits()); }
  void set_unknown_812(float v) const { set_unknown_812_bits(std::bit_cast<uint32_t>(v)); }
  // 45.0 when made
  uint32_t unknown_816_address() const { return address + 816; }
  uint32_t unknown_816_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->unknown_816); return uint32_t((memory::IsHandle(address + 816) ? uint32_t(memory::OwnerLoad(address + 816, 4)) : guest::LoadU32(address + 816))); }
  void set_unknown_816_bits(uint32_t v) const { if (auto* d = direct()) { d->unknown_816 = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 816)) memory::OwnerStore(address + 816, 4, v); else guest::StoreU32(address + 816, v); }
  float unknown_816() const { return std::bit_cast<float>(unknown_816_bits()); }
  void set_unknown_816(float v) const { set_unknown_816_bits(std::bit_cast<uint32_t>(v)); }
};

// allocated; measure: AppCameraList, AppCamera.+32, sub_820A9200.r3
#pragma pack(push, 1)
struct AppCameraListData {
  uint32_t vtable = 0;  // +0
  uint32_t vector = 0;  // +4
};
#pragma pack(pop)
static_assert(sizeof(AppCameraListData) == 8);
inline constexpr memory::LayoutField kAppCameraListFields[] = {{0, 4}, {4, 4}};
inline constexpr memory::Layout kAppCameraListLayout = {kAppCameraListFields, 2};

struct AppCameraList : View {
  using View::View;
  static constexpr uint32_t kSize = 8;
  static constexpr bool kHost = true;
  static constexpr bool kDual = false;
  static constexpr uint32_t kVtable = 0x82002780;
  AppCameraListData* data() const { return static_cast<AppCameraListData*>(memory::HandleObject(address)); }
  static AppCameraList New() {
    return AppCameraList(memory::MakeHandle(new AppCameraListData(), sizeof(AppCameraListData), "AppCameraList", &kAppCameraListLayout));
  }
  template <uint32_t Stride = kSize>
  static AppCameraList NewArray(uint32_t count) {
    static_assert(sizeof(AppCameraListData) == Stride, "an array's stride is the guest size");
    auto* p = static_cast<AppCameraListData*>(::operator new(sizeof(AppCameraListData) * std::max<uint32_t>(count, 1)));
    for (uint32_t i = 0; i < count; i++) new (p + i) AppCameraListData();
    return AppCameraList(memory::MakeHandle(p, sizeof(AppCameraListData) * count, "AppCameraList", &kAppCameraListLayout, sizeof(AppCameraListData)));
  }
  AppCameraList at(uint32_t i) const { return AppCameraList(address + i * kSize); }
  void Delete() const { if (address) memory::FreeHandle(address); }
  AppCameraListData* direct() const { return static_cast<AppCameraListData*>(memory::HandleOwn(address, &kAppCameraListLayout)); }
  uint64_t load_at(uint32_t offset, uint32_t width) const { if (auto* d = direct()) return memory::LoadOverlay(reinterpret_cast<const uint8_t*>(d), kAppCameraListLayout, offset, width); return memory::IsHandle(address + offset) ? memory::OwnerLoad(address + offset, width) : width == 1 ? guest::LoadU8(address + offset) : width == 2 ? guest::LoadU16(address + offset) : width == 4 ? guest::LoadU32(address + offset) : guest::LoadU64(address + offset); }
  void store_at(uint32_t offset, uint32_t width, uint64_t v) const { if (auto* d = direct()) { memory::StoreOverlay(reinterpret_cast<uint8_t*>(d), kAppCameraListLayout, offset, width, v); return; } if (memory::IsHandle(address + offset)) memory::OwnerStore(address + offset, width, v); else if (width == 1) guest::StoreU8(address + offset, uint8_t(v)); else if (width == 2) guest::StoreU16(address + offset, uint16_t(v)); else if (width == 4) guest::StoreU32(address + offset, uint32_t(v)); else guest::StoreU64(address + offset, v); }
  // 0x82002780
  uint32_t vtable_address() const { return address + 0; }
  uint32_t vtable_bits() const { if (auto* d = direct()) return d->vtable; return uint32_t((memory::IsHandle(address + 0) ? uint32_t(memory::OwnerLoad(address + 0, 4)) : guest::LoadU32(address + 0))); }
  void set_vtable_bits(uint32_t v) const { if (auto* d = direct()) { d->vtable = v; return; } if (memory::IsHandle(address + 0)) memory::OwnerStore(address + 0, 4, v); else guest::StoreU32(address + 0, v); }
  template <typename T = AppCameraListVtable>
  T vtable() const { return T(vtable_bits()); }
  void set_vtable(const View& w) const { set_vtable_bits(w.address); }
  void set_vtable(uint32_t v) const { set_vtable_bits(v); }
  // a std::vector of words (16 bytes) or 0
  uint32_t vector_address() const { return address + 4; }
  uint32_t vector_bits() const { if (auto* d = direct()) return d->vector; return uint32_t((memory::IsHandle(address + 4) ? uint32_t(memory::OwnerLoad(address + 4, 4)) : guest::LoadU32(address + 4))); }
  void set_vector_bits(uint32_t v) const { if (auto* d = direct()) { d->vector = v; return; } if (memory::IsHandle(address + 4)) memory::OwnerStore(address + 4, 4, v); else guest::StoreU32(address + 4, v); }
  template <typename T = NewAny_MessageVector_Allocate>
  T vector() const { return T(vector_bits()); }
  void set_vector(const View& w) const { set_vector_bits(w.address); }
  void set_vector(uint32_t v) const { set_vector_bits(v); }
};

// file; measure: AppCamera.+32.+0
struct AppCameraListVtable : View {
  using View::View;
  static constexpr uint32_t kSize = 8;
  // slot 1: AppCameraList::Add (sub_820A9928)
  uint32_t add() const { return guest::LoadU32(address + 4); }
  void set_add(uint32_t v) const { guest::StoreU32(address + 4, v); }
  uint32_t add_address() const { return address + 4; }
};

// allocated; measure: AppCameraEntry
#pragma pack(push, 1)
struct AppCameraEntryData {
  uint32_t vtable = 0;  // +0
  uint32_t unknown_4 = 0;  // +4
  uint32_t unknown_8 = 0;  // +8
  uint32_t unknown_12 = 0;  // +12
};
#pragma pack(pop)
static_assert(sizeof(AppCameraEntryData) == 16);
inline constexpr memory::LayoutField kAppCameraEntryFields[] = {{0, 4}, {4, 4}, {8, 4}, {12, 4}};
inline constexpr memory::Layout kAppCameraEntryLayout = {kAppCameraEntryFields, 4};

struct AppCameraEntry : View {
  using View::View;
  static constexpr uint32_t kSize = 16;
  static constexpr bool kHost = true;
  static constexpr bool kDual = false;
  static constexpr uint32_t kVtable = 0x82002580;
  AppCameraEntryData* data() const { return static_cast<AppCameraEntryData*>(memory::HandleObject(address)); }
  static AppCameraEntry New() {
    return AppCameraEntry(memory::MakeHandle(new AppCameraEntryData(), sizeof(AppCameraEntryData), "AppCameraEntry", &kAppCameraEntryLayout));
  }
  template <uint32_t Stride = kSize>
  static AppCameraEntry NewArray(uint32_t count) {
    static_assert(sizeof(AppCameraEntryData) == Stride, "an array's stride is the guest size");
    auto* p = static_cast<AppCameraEntryData*>(::operator new(sizeof(AppCameraEntryData) * std::max<uint32_t>(count, 1)));
    for (uint32_t i = 0; i < count; i++) new (p + i) AppCameraEntryData();
    return AppCameraEntry(memory::MakeHandle(p, sizeof(AppCameraEntryData) * count, "AppCameraEntry", &kAppCameraEntryLayout, sizeof(AppCameraEntryData)));
  }
  AppCameraEntry at(uint32_t i) const { return AppCameraEntry(address + i * kSize); }
  void Delete() const { if (address) memory::FreeHandle(address); }
  AppCameraEntryData* direct() const { return static_cast<AppCameraEntryData*>(memory::HandleOwn(address, &kAppCameraEntryLayout)); }
  uint64_t load_at(uint32_t offset, uint32_t width) const { if (auto* d = direct()) return memory::LoadOverlay(reinterpret_cast<const uint8_t*>(d), kAppCameraEntryLayout, offset, width); return memory::IsHandle(address + offset) ? memory::OwnerLoad(address + offset, width) : width == 1 ? guest::LoadU8(address + offset) : width == 2 ? guest::LoadU16(address + offset) : width == 4 ? guest::LoadU32(address + offset) : guest::LoadU64(address + offset); }
  void store_at(uint32_t offset, uint32_t width, uint64_t v) const { if (auto* d = direct()) { memory::StoreOverlay(reinterpret_cast<uint8_t*>(d), kAppCameraEntryLayout, offset, width, v); return; } if (memory::IsHandle(address + offset)) memory::OwnerStore(address + offset, width, v); else if (width == 1) guest::StoreU8(address + offset, uint8_t(v)); else if (width == 2) guest::StoreU16(address + offset, uint16_t(v)); else if (width == 4) guest::StoreU32(address + offset, uint32_t(v)); else guest::StoreU64(address + offset, v); }
  // 0x82002580
  uint32_t vtable_address() const { return address + 0; }
  uint32_t vtable_bits() const { if (auto* d = direct()) return d->vtable; return uint32_t((memory::IsHandle(address + 0) ? uint32_t(memory::OwnerLoad(address + 0, 4)) : guest::LoadU32(address + 0))); }
  void set_vtable_bits(uint32_t v) const { if (auto* d = direct()) { d->vtable = v; return; } if (memory::IsHandle(address + 0)) memory::OwnerStore(address + 0, 4, v); else guest::StoreU32(address + 0, v); }
  uint32_t vtable() const { if (auto* d = direct()) return d->vtable; return uint32_t((memory::IsHandle(address + 0) ? uint32_t(memory::OwnerLoad(address + 0, 4)) : guest::LoadU32(address + 0))); }
  void set_vtable(uint32_t v) const { if (auto* d = direct()) { d->vtable = v; return; } if (memory::IsHandle(address + 0)) memory::OwnerStore(address + 0, 4, v); else guest::StoreU32(address + 0, v); }
  // 0 when made
  uint32_t unknown_4_address() const { return address + 4; }
  uint32_t unknown_4_bits() const { if (auto* d = direct()) return d->unknown_4; return uint32_t((memory::IsHandle(address + 4) ? uint32_t(memory::OwnerLoad(address + 4, 4)) : guest::LoadU32(address + 4))); }
  void set_unknown_4_bits(uint32_t v) const { if (auto* d = direct()) { d->unknown_4 = v; return; } if (memory::IsHandle(address + 4)) memory::OwnerStore(address + 4, 4, v); else guest::StoreU32(address + 4, v); }
  uint32_t unknown_4() const { if (auto* d = direct()) return d->unknown_4; return uint32_t((memory::IsHandle(address + 4) ? uint32_t(memory::OwnerLoad(address + 4, 4)) : guest::LoadU32(address + 4))); }
  void set_unknown_4(uint32_t v) const { if (auto* d = direct()) { d->unknown_4 = v; return; } if (memory::IsHandle(address + 4)) memory::OwnerStore(address + 4, 4, v); else guest::StoreU32(address + 4, v); }
  // 0 when made
  uint32_t unknown_8_address() const { return address + 8; }
  uint32_t unknown_8_bits() const { if (auto* d = direct()) return d->unknown_8; return uint32_t((memory::IsHandle(address + 8) ? uint32_t(memory::OwnerLoad(address + 8, 4)) : guest::LoadU32(address + 8))); }
  void set_unknown_8_bits(uint32_t v) const { if (auto* d = direct()) { d->unknown_8 = v; return; } if (memory::IsHandle(address + 8)) memory::OwnerStore(address + 8, 4, v); else guest::StoreU32(address + 8, v); }
  uint32_t unknown_8() const { if (auto* d = direct()) return d->unknown_8; return uint32_t((memory::IsHandle(address + 8) ? uint32_t(memory::OwnerLoad(address + 8, 4)) : guest::LoadU32(address + 8))); }
  void set_unknown_8(uint32_t v) const { if (auto* d = direct()) { d->unknown_8 = v; return; } if (memory::IsHandle(address + 8)) memory::OwnerStore(address + 8, 4, v); else guest::StoreU32(address + 8, v); }
  // 0 when made
  uint32_t unknown_12_address() const { return address + 12; }
  uint32_t unknown_12_bits() const { if (auto* d = direct()) return d->unknown_12; return uint32_t((memory::IsHandle(address + 12) ? uint32_t(memory::OwnerLoad(address + 12, 4)) : guest::LoadU32(address + 12))); }
  void set_unknown_12_bits(uint32_t v) const { if (auto* d = direct()) { d->unknown_12 = v; return; } if (memory::IsHandle(address + 12)) memory::OwnerStore(address + 12, 4, v); else guest::StoreU32(address + 12, v); }
  uint32_t unknown_12() const { if (auto* d = direct()) return d->unknown_12; return uint32_t((memory::IsHandle(address + 12) ? uint32_t(memory::OwnerLoad(address + 12, 4)) : guest::LoadU32(address + 12))); }
  void set_unknown_12(uint32_t v) const { if (auto* d = direct()) { d->unknown_12 = v; return; } if (memory::IsHandle(address + 12)) memory::OwnerStore(address + 12, 4, v); else guest::StoreU32(address + 12, v); }
};

// embedded; measure: AppCamera::AppCamera.r4
struct AppCameraBlock : View {
  using View::View;
  static constexpr uint32_t kSize = 8;
  // the app's +20 interface: slots 1, 3 and 4 take handlers
  template <typename T = AppCameraHandlerHost>
  T handlers() const { return T(guest::LoadU32(address + 0)); }
  void set_handlers(const View& v) const { guest::StoreU32(address + 0, v.address); }
  void set_handlers(uint32_t v) const { guest::StoreU32(address + 0, v); }
  uint32_t handlers_address() const { return address + 0; }
  // the app's +4 interface: slot 1 gives the object whose slot 3 is the screen
  template <typename T = AppCameraService>
  T service() const { return T(guest::LoadU32(address + 4)); }
  void set_service(const View& v) const { guest::StoreU32(address + 4, v.address); }
  void set_service(uint32_t v) const { guest::StoreU32(address + 4, v); }
  uint32_t service_address() const { return address + 4; }
};

// embedded; measure: AppCamera::AppCamera.r4.+0
struct AppCameraHandlerHost : View {
  using View::View;
  static constexpr uint32_t kSize = 20;
  uint32_t vtable() const { return guest::LoadU32(address + 0); }
  void set_vtable(uint32_t v) const { guest::StoreU32(address + 0, v); }
  uint32_t vtable_address() const { return address + 0; }
  // the measure files its vtable's slots here (a measure fault): slot 1
  uint32_t vtable_slot_1() const { return guest::LoadU32(address + 4); }
  void set_vtable_slot_1(uint32_t v) const { guest::StoreU32(address + 4, v); }
  uint32_t vtable_slot_1_address() const { return address + 4; }
  // as +4: slot 3
  uint32_t vtable_slot_3() const { return guest::LoadU32(address + 12); }
  void set_vtable_slot_3(uint32_t v) const { guest::StoreU32(address + 12, v); }
  uint32_t vtable_slot_3_address() const { return address + 12; }
  // as +4: slot 4
  uint32_t vtable_slot_4() const { return guest::LoadU32(address + 16); }
  void set_vtable_slot_4(uint32_t v) const { guest::StoreU32(address + 16, v); }
  uint32_t vtable_slot_4_address() const { return address + 16; }
};

// embedded; measure: AppCamera::AppCamera.r4.+4
struct AppCameraService : View {
  using View::View;
  static constexpr uint32_t kSize = 4;
  template <typename T = AppCameraServiceVtable>
  T vtable() const { return T(guest::LoadU32(address + 0)); }
  void set_vtable(const View& v) const { guest::StoreU32(address + 0, v.address); }
  void set_vtable(uint32_t v) const { guest::StoreU32(address + 0, v); }
  uint32_t vtable_address() const { return address + 0; }
};

// file; measure: AppCamera::AppCamera.r4.+4.+0
struct AppCameraServiceVtable : View {
  using View::View;
  static constexpr uint32_t kSize = 8;
  // gives the object whose slot 3 is the screen (its +296, +300)
  uint32_t slot_1() const { return guest::LoadU32(address + 4); }
  void set_slot_1(uint32_t v) const { guest::StoreU32(address + 4, v); }
  uint32_t slot_1_address() const { return address + 4; }
};

// file; measure: new<?>@MessageVector::Allocate, new<16>@AppCameraList::AppCameraList
struct NewAny_MessageVector_Allocate : View {
  using View::View;
  static constexpr uint32_t kSize = 16;
  static NewAny_MessageVector_Allocate New(uint32_t size) { return NewAny_MessageVector_Allocate(memory::NewBlob(size, "NewAny_MessageVector_Allocate")); }
  void Delete() const { if (address) memory::FreeHandle(address); }
  // as storage: the first element; a vector object leaves it unwritten
  uint32_t word_0() const { return guest::LoadU32(address + 0); }
  void set_word_0(uint32_t v) const { guest::StoreU32(address + 0, v); }
  uint32_t word_0_address() const { return address + 0; }
  // a vector of words' first (sub_820A93E8, sub_820A9818); as storage the second element
  uint32_t first() const { return guest::LoadU32(address + 4); }
  void set_first(uint32_t v) const { guest::StoreU32(address + 4, v); }
  uint32_t first_address() const { return address + 4; }
  // the vector's last; as storage the third element
  uint32_t last() const { return guest::LoadU32(address + 8); }
  void set_last(uint32_t v) const { guest::StoreU32(address + 8, v); }
  uint32_t last_address() const { return address + 8; }
  // the vector's end; as storage the fourth element
  template <typename T = NewAny_MessageVector_Allocate>
  T end() const { return T(guest::LoadU32(address + 12)); }
  void set_end(const View& v) const { guest::StoreU32(address + 12, v.address); }
  void set_end(uint32_t v) const { guest::StoreU32(address + 12, v); }
  uint32_t end_address() const { return address + 12; }
};

// embedded; measure: new<?>@MessageVector::Allocate.+8, sub_820A93E8.r6, sub_820A9818.r4
struct CameraListWord : View {
  using View::View;
  static constexpr uint32_t kSize = 4;
  // a word pushed onto AppCameraList's vector, or the slot it goes to
  uint32_t value() const { return guest::LoadU32(address + 0); }
  void set_value(uint32_t v) const { guest::StoreU32(address + 0, v); }
  uint32_t value_address() const { return address + 0; }
};

// embedded; measure: sub_820A9738.r3
struct CameraListIterator : View {
  using View::View;
  static constexpr uint32_t kSize = 8;
  // {vector, element} stored as one doubleword
  uint64_t pair() const { return guest::LoadU64(address + 0); }
  void set_pair(uint64_t v) const { guest::StoreU64(address + 0, v); }
  uint32_t pair_address() const { return address + 0; }
};

// embedded; measure: CourseView
struct CourseView : View {
  using View::View;
  static constexpr uint32_t kSize = 672;
  // Viewport::Set reads its eye from +0 (eight bytes at a time)
  uint64_t eye_xy() const { return guest::LoadU64(address + 0); }
  void set_eye_xy(uint64_t v) const { guest::StoreU64(address + 0, v); }
  uint32_t eye_xy_address() const { return address + 0; }
  uint64_t eye_zw() const { return guest::LoadU64(address + 8); }
  void set_eye_zw(uint64_t v) const { guest::StoreU64(address + 8, v); }
  uint32_t eye_zw_address() const { return address + 8; }
  // CourseView::Draw updates and draws this one's scenery (Scenery::Update, Draw)
  uint32_t scenery() const { return guest::LoadU32(address + 552); }
  void set_scenery(uint32_t v) const { guest::StoreU32(address + 552, v); }
  uint32_t scenery_address() const { return address + 552; }
  float unknown_664() const { return guest::LoadFloat(address + 664); }
  void set_unknown_664(float v) const { guest::StoreFloat(address + 664, v); }
  uint32_t unknown_664_address() const { return address + 664; }
  float unknown_668() const { return guest::LoadFloat(address + 668); }
  void set_unknown_668(float v) const { guest::StoreFloat(address + 668, v); }
  uint32_t unknown_668_address() const { return address + 668; }
};

// embedded; measure: Viewport::Set.r6, Viewport::Set.r7, Viewport::LookAt.r4, Viewport::LookAt.r5
struct CameraVector4 : View {
  using View::View;
  static constexpr uint32_t kSize = 16;
  // copied eight bytes at a time
  uint64_t xy() const { return guest::LoadU64(address + 0); }
  void set_xy(uint64_t v) const { guest::StoreU64(address + 0, v); }
  uint32_t xy_address() const { return address + 0; }
  uint64_t zw() const { return guest::LoadU64(address + 8); }
  void set_zw(uint64_t v) const { guest::StoreU64(address + 8, v); }
  uint32_t zw_address() const { return address + 8; }
};

// embedded; measure: Camera@+368
struct CameraPassAt368 : View {
  using View::View;
  static constexpr uint32_t kSize = 4;
  float unknown_0() const { return guest::LoadFloat(address + 0); }
  void set_unknown_0(float v) const { guest::StoreFloat(address + 0, v); }
  uint32_t unknown_0_address() const { return address + 0; }
};

// embedded; measure: Camera@+384
struct CameraPassAt384 : View {
  using View::View;
  static constexpr uint32_t kSize = 4;
  float unknown_0() const { return guest::LoadFloat(address + 0); }
  void set_unknown_0(float v) const { guest::StoreFloat(address + 0, v); }
  uint32_t unknown_0_address() const { return address + 0; }
};

// embedded; measure: Camera@+388
struct CameraPassAt388 : View {
  using View::View;
  static constexpr uint32_t kSize = 4;
  float unknown_0() const { return guest::LoadFloat(address + 0); }
  void set_unknown_0(float v) const { guest::StoreFloat(address + 0, v); }
  uint32_t unknown_0_address() const { return address + 0; }
};

// embedded; measure: Camera@+392
struct CameraPassAt392 : View {
  using View::View;
  static constexpr uint32_t kSize = 4;
  float unknown_0() const { return guest::LoadFloat(address + 0); }
  void set_unknown_0(float v) const { guest::StoreFloat(address + 0, v); }
  uint32_t unknown_0_address() const { return address + 0; }
};

// embedded; measure: CourseView@+592
struct CourseViewAt592 : View {
  using View::View;
  static constexpr uint32_t kSize = 16;
  uint64_t unknown_0() const { return guest::LoadU64(address + 0); }
  void set_unknown_0(uint64_t v) const { guest::StoreU64(address + 0, v); }
  uint32_t unknown_0_address() const { return address + 0; }
  uint64_t unknown_8() const { return guest::LoadU64(address + 8); }
  void set_unknown_8(uint64_t v) const { guest::StoreU64(address + 8, v); }
  uint32_t unknown_8_address() const { return address + 8; }
};

// embedded; measure: CourseView@+608
struct CourseViewAt608 : View {
  using View::View;
  static constexpr uint32_t kSize = 16;
  uint64_t unknown_0() const { return guest::LoadU64(address + 0); }
  void set_unknown_0(uint64_t v) const { guest::StoreU64(address + 0, v); }
  uint32_t unknown_0_address() const { return address + 0; }
  uint64_t unknown_8() const { return guest::LoadU64(address + 8); }
  void set_unknown_8(uint64_t v) const { guest::StoreU64(address + 8, v); }
  uint32_t unknown_8_address() const { return address + 8; }
};

// The image words docs/functions/cameras.md's code uses.
struct CamerasGlobals {
  // CameraPasses::SetMode's: 0 a 2D render target 1, 1 a cube map
  static uint32_t mode() { return guest::LoadU32(0x826BABC0u); }
  static void set_mode(uint32_t v) { guest::StoreU32(0x826BABC0u, v); }
  static constexpr uint32_t mode_address() { return 0x826BABC0u; }
  // a texture (CameraPasses::RenderTarget's ids 0 to 12)
  static uint32_t render_target_12() { return guest::LoadU32(0x826BABC4u); }
  static void set_render_target_12(uint32_t v) { guest::StoreU32(0x826BABC4u, v); }
  static constexpr uint32_t render_target_12_address() { return 0x826BABC4u; }
  static uint32_t render_target_3() { return guest::LoadU32(0x826BABC8u); }
  static void set_render_target_3(uint32_t v) { guest::StoreU32(0x826BABC8u, v); }
  static constexpr uint32_t render_target_3_address() { return 0x826BABC8u; }
  // id 1 in mode 1
  static uint32_t render_target_1_cube() { return guest::LoadU32(0x826BABCCu); }
  static void set_render_target_1_cube(uint32_t v) { guest::StoreU32(0x826BABCCu, v); }
  static constexpr uint32_t render_target_1_cube_address() { return 0x826BABCCu; }
  static uint32_t render_target_9() { return guest::LoadU32(0x826BABD0u); }
  static void set_render_target_9(uint32_t v) { guest::StoreU32(0x826BABD0u, v); }
  static constexpr uint32_t render_target_9_address() { return 0x826BABD0u; }
  static uint32_t render_target_4() { return guest::LoadU32(0x826BABD4u); }
  static void set_render_target_4(uint32_t v) { guest::StoreU32(0x826BABD4u, v); }
  static constexpr uint32_t render_target_4_address() { return 0x826BABD4u; }
  static uint32_t render_target_10() { return guest::LoadU32(0x826BABD8u); }
  static void set_render_target_10(uint32_t v) { guest::StoreU32(0x826BABD8u, v); }
  static constexpr uint32_t render_target_10_address() { return 0x826BABD8u; }
  static uint32_t render_target_2() { return guest::LoadU32(0x826BABDCu); }
  static void set_render_target_2(uint32_t v) { guest::StoreU32(0x826BABDCu, v); }
  static constexpr uint32_t render_target_2_address() { return 0x826BABDCu; }
  static uint32_t render_target_11() { return guest::LoadU32(0x826BABE0u); }
  static void set_render_target_11(uint32_t v) { guest::StoreU32(0x826BABE0u, v); }
  static constexpr uint32_t render_target_11_address() { return 0x826BABE0u; }
  // handed to CameraPass::Init as r5 (not read by it); 0 at boot
  static uint32_t init_argument() { return guest::LoadU32(0x826BABE4u); }
  static void set_init_argument(uint32_t v) { guest::StoreU32(0x826BABE4u, v); }
  static constexpr uint32_t init_argument_address() { return 0x826BABE4u; }
  static uint32_t render_target_0() { return guest::LoadU32(0x826BABE8u); }
  static void set_render_target_0(uint32_t v) { guest::StoreU32(0x826BABE8u, v); }
  static constexpr uint32_t render_target_0_address() { return 0x826BABE8u; }
  // id 1 in mode 0
  static uint32_t render_target_1_2d() { return guest::LoadU32(0x826BABECu); }
  static void set_render_target_1_2d(uint32_t v) { guest::StoreU32(0x826BABECu, v); }
  static constexpr uint32_t render_target_1_2d_address() { return 0x826BABECu; }
  static uint32_t render_target_8() { return guest::LoadU32(0x826BABF0u); }
  static void set_render_target_8(uint32_t v) { guest::StoreU32(0x826BABF0u, v); }
  static constexpr uint32_t render_target_8_address() { return 0x826BABF0u; }
  static uint32_t render_target_7() { return guest::LoadU32(0x826BABF4u); }
  static void set_render_target_7(uint32_t v) { guest::StoreU32(0x826BABF4u, v); }
  static constexpr uint32_t render_target_7_address() { return 0x826BABF4u; }
  static uint32_t render_target_6() { return guest::LoadU32(0x826BABF8u); }
  static void set_render_target_6(uint32_t v) { guest::StoreU32(0x826BABF8u, v); }
  static constexpr uint32_t render_target_6_address() { return 0x826BABF8u; }
  static uint32_t render_target_5() { return guest::LoadU32(0x826BABFCu); }
  static void set_render_target_5(uint32_t v) { guest::StoreU32(0x826BABFCu, v); }
  static constexpr uint32_t render_target_5_address() { return 0x826BABFCu; }
  // the 21 camera passes (CameraPass), 592 bytes each
  static constexpr uint32_t passes_address() { return 0x826BAC00u; }
  // the viewports' 12-byte block (camera-modes.toml): +0 and +4 the two viewports, +8 whether both are in use
  template <typename T = Viewports>
  static T viewports() { return T(guest::LoadU32(0x826C2CE8u)); }
  static void set_viewports(const View& v) { guest::StoreU32(0x826C2CE8u, v.address); }
  static void set_viewports(uint32_t v) { guest::StoreU32(0x826C2CE8u, v); }
  static constexpr uint32_t viewports_address() { return 0x826C2CE8u; }
  // (0, 1, 0, 1), made once by Viewport::Init
  static constexpr uint32_t up_vector_address() { return 0x826C2CF0u; }
  // (10, 0, 0, 1), made once by Viewport::Init
  static constexpr uint32_t side_vector_address() { return 0x826C2D00u; }
  // (0, 0, 0, 1), made once by Viewport::Init
  static constexpr uint32_t origin_vector_address() { return 0x826C2D10u; }
  // bits 1, 2, 4: origin_vector, side_vector, up_vector made
  static uint32_t vector_guard() { return guest::LoadU32(0x826C2D20u); }
  static void set_vector_guard(uint32_t v) { guest::StoreU32(0x826C2D20u, v); }
  static constexpr uint32_t vector_guard_address() { return 0x826C2D20u; }
};

}  // namespace schema
