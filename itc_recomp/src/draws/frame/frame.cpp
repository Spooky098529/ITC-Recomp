// See frame.h.

#include "draws/frame/frame.h"

#include "command_list/command_list.h"
#include "draws/ui/ui.h"
#include "gpu/types.h"
#include "render/state.h"
#include "schema/command_list.h"

#include <algorithm>
#include <bit>
#include <cstring>

namespace draws::frame {

namespace {

uint32_t Bits(float value) { return std::bit_cast<uint32_t>(value); }

}  // namespace

Chain::Chain() : list_(OpenList(Target::kAny)) {}

void Chain::Put(const PassOp& op) {
  AddOp(list_, op);
  ops_++;
}

void Chain::RenderState(uint32_t state, uint32_t value) {
  PassOp op{PassOpKind::kRenderState};
  op.a = state;
  op.b = value;
  Put(op);
}

void Chain::RenderStates(std::initializer_list<std::pair<uint32_t, uint32_t>> states) {
  for (const auto& [state, value] : states) {
    RenderState(state, value);
  }
}

void Chain::SamplerState(uint32_t stage, uint32_t state, uint32_t value) {
  PassOp op{PassOpKind::kSamplerState};
  op.a = stage;
  op.b = state;
  op.c = value;
  Put(op);
}

void Chain::VertexShader(uint32_t shader) {
  PassOp op{PassOpKind::kVertexShader};
  op.a = shader;
  Put(op);
}

void Chain::PixelShader(uint32_t shader) {
  PassOp op{PassOpKind::kPixelShader};
  op.a = shader;
  Put(op);
}

void Chain::Constants(uint32_t stage, uint32_t type, uint32_t first, uint32_t count,
                      const uint32_t* words) {
  // Runs of up to 16 words an op (4 float or loop registers, 16 bools).
  const uint32_t per = type == 2 ? 1 : 4;
  const uint32_t most = 16 / per;
  while (count != 0) {
    const uint32_t n = std::min(count, most);
    PassOp op{PassOpKind::kConstants};
    op.a = stage;
    op.b = type;
    op.c = first;
    op.d = n;
    std::memcpy(op.words, words, size_t(n) * per * 4);
    Put(op);
    first += n;
    count -= n;
    words += n * per;
  }
}

void Chain::RenderTarget(uint32_t index, uint32_t surface) {
  PassOp op{PassOpKind::kRenderTarget};
  op.a = index;
  op.b = surface;
  Put(op);
}

void Chain::DepthTarget(uint32_t surface) {
  PassOp op{PassOpKind::kDepthTarget};
  op.a = surface;
  Put(op);
}

void Chain::RestoreTargets(uint32_t mask) {
  PassOp op{PassOpKind::kRestoreTargets};
  op.a = mask;
  Put(op);
}

void Chain::Viewport(uint32_t x, uint32_t y, uint32_t width, uint32_t height, float min_z,
                     float max_z) {
  PassOp op{PassOpKind::kViewport};
  op.a = x;
  op.b = y;
  op.c = width;
  op.d = height;
  op.words[0] = Bits(min_z);
  op.words[1] = Bits(max_z);
  Put(op);
}

void Chain::Scissor(int32_t left, int32_t top, int32_t right, int32_t bottom) {
  PassOp op{PassOpKind::kScissor};
  op.a = uint32_t(left);
  op.b = uint32_t(top);
  op.c = uint32_t(right);
  op.d = uint32_t(bottom);
  Put(op);
}

void Chain::Clear(uint32_t flags, uint32_t color, float z, uint32_t stencil) {
  PassOp op{PassOpKind::kClear};
  op.a = flags;
  op.b = color;
  op.c = stencil;
  op.words[0] = Bits(z);
  Put(op);
}

void Chain::Resolve(uint32_t flags, uint32_t destination, bool level_or_slice,
                    const float clear_color[4], float clear_z, uint32_t clear_stencil) {
  PassOp op{PassOpKind::kResolve};
  op.a = flags;
  op.b = destination;
  op.c = level_or_slice ? 8u : 0u;
  op.d = clear_stencil;
  for (int c = 0; c < 4; c++) {
    op.words[6 + c] = Bits(clear_color[c]);
  }
  op.words[10] = Bits(clear_z);
  Put(op);
}

void Chain::ResolveRect(uint32_t flags, const int32_t rect[4], uint32_t destination,
                        bool level_or_slice, const float clear_color[4], float clear_z,
                        uint32_t clear_stencil) {
  PassOp op{PassOpKind::kResolve};
  op.a = flags;
  op.b = destination;
  op.c = (level_or_slice ? 8u : 0u) | 1u;
  op.d = clear_stencil;
  for (int c = 0; c < 4; c++) {
    op.words[c] = uint32_t(rect[c]);
    op.words[6 + c] = Bits(clear_color[c]);
  }
  op.words[10] = Bits(clear_z);
  Put(op);
}

void Chain::SaveBound() { Put(PassOp{PassOpKind::kSaveBound}); }
void Chain::RestoreBound() { Put(PassOp{PassOpKind::kRestoreBound}); }

void Chain::BlendControl(uint32_t target, uint32_t value) {
  PassOp op{PassOpKind::kBlendControl};
  op.a = target;
  op.b = value;
  Put(op);
}

void Chain::BeginTiling(uint32_t width, uint32_t height, float clear) {
  PassOp op{PassOpKind::kBeginTiling};
  op.a = width;
  op.b = height;
  op.words[0] = Bits(clear);
  Put(op);
}

void Chain::EndTiling(uint32_t flags, uint32_t destination, float clear) {
  PassOp op{PassOpKind::kEndTiling};
  op.a = flags;
  op.b = destination;
  op.words[0] = Bits(clear);
  Put(op);
}

void Chain::MovieFrame(uint32_t movie) {
  PassOp op{PassOpKind::kMovieFrame};
  op.a = movie;
  Put(op);
}

bool Chain::empty() const { return ops_ == 0; }

bool MarkersFit(uint32_t command_list, uint32_t markers) {
  const schema::CommandList l(command_list);
  if (l.chunk_open() != 0 || schema::CommandListGlobals::open_chunks() != 0) {
    return false;
  }
  const uint32_t used = l.used();
  const uint32_t slots = markers * kMarkerSlots;
  return used + slots >= used && used + slots < l.capacity();
}

namespace {

// A chunk as the recorders' (its first slot: kind 5, inline last), command
// 7 with each list's marker vec4 (draws/draws.h: the list, the packet's
// serial), and the end.
std::optional<uint32_t> MarkerChunk(uint32_t command_list,
                                    std::initializer_list<uint32_t> our_lists) {
  if (!MarkersFit(command_list, uint32_t(our_lists.size()))) {
    return std::nullopt;
  }
  const uint32_t l = command_list;
  command_list::OpenChunk(l);
  auto slot = [&] { return command_list::AllocateSlots(l, 1); };
  const uint32_t chunk = slot();
  command_list::StoreU16(chunk + 2, 5);
  command_list::Store(chunk + 4, 0);
  for (const uint32_t our_list : our_lists) {
    uint32_t at = slot();
    command_list::Store(at + 0, 7);
    command_list::Store(at + 4, 1);
    command_list::Store(at + 8, kMarkerCommand);
    at = slot();
    command_list::Store(at + 0, our_list);
    command_list::Store(at + 4, PacketSerial());
    command_list::Store(at + 8, 0);
    command_list::Store(at + 12, 0);
  }
  const uint32_t at = slot();
  command_list::Store(at + 0, 36);
  command_list::Store(at + 4, 0);
  command_list::Store(at + 8, 0);
  command_list::CloseChunk(l);
  return chunk;
}

// The screen block of the flat rectangles (draws/ui/ui.h's contract: the
// colored program's), made with the first.
uint32_t g_screen_block = 0;

}  // namespace

std::optional<uint32_t> Chain::Marker(uint32_t command_list) const {
  return MarkerChunk(command_list, {list_});
}

std::optional<uint32_t> Markers(uint32_t command_list, std::initializer_list<uint32_t> lists) {
  return MarkerChunk(command_list, lists);
}

void InlineMarker(uint32_t command_list, uint32_t list) {
  const uint32_t header = command_list::AllocateSlots(command_list, 1);
  command_list::Store(header + 0, 7);
  command_list::Store(header + 4, 1);
  command_list::Store(header + 8, kMarkerCommand);
  const uint32_t data = command_list::AllocateSlots(command_list, 1);
  const uint32_t words[4] = {list, PacketSerial(), 0, 0};
  command_list::StoreWords(data, words, 4);
}

namespace {

// The pending chain and the packet it was opened in.
std::optional<Chain> g_pending;
uint32_t g_pending_serial = 0;

}  // namespace

Chain& Pending() {
  if (!g_pending || g_pending_serial != PacketSerial()) {
    g_pending.emplace();
    g_pending_serial = PacketSerial();
  }
  return *g_pending;
}

void FlushPending(uint32_t command_list) {
  if (!g_pending || g_pending_serial != PacketSerial()) {
    g_pending.reset();
    return;
  }
  if (!g_pending->empty()) {
    InlineMarker(command_list, g_pending->list());
  }
  g_pending.reset();
}

std::optional<uint32_t> FlatRect(uint32_t command_list, const float corners[4][2], float z,
                                 uint32_t color, bool blend) {
  if (!MarkersFit(command_list, 2)) {
    return std::nullopt;
  }
  if (!g_screen_block) {
    g_screen_block = NewBlock();
    const float slots[4] = {2.0f / float(ui::kScreenWidth), 2.0f / float(ui::kScreenHeight),
                            0.5f, 0.0f};
    UpdateBlock(g_screen_block, slots, sizeof(slots), false);
  }
  // The drawer's 24-byte vertices (ui::vertex), the strip's four corners.
  struct V {
    float x, y, z;
    uint32_t color;
    float u, v;
  };
  static_assert(sizeof(V) == ui::vertex::kStride);
  V vertices[4];
  for (int i = 0; i < 4; i++) {
    vertices[i] = {corners[i][0], corners[i][1], z, color, 0.0f, 0.0f};
  }
  Draw d;
  d.program = Program::kUi;
  d.variant = ui::kColored;
  d.mesh = FrameMesh({reinterpret_cast<const uint8_t*>(vertices), sizeof(vertices)},
                     ui::vertex::kStride);
  d.vertex_count = 4;
  d.topology = uint8_t(gpu::Topology::kTriangleStrip);
  // The chunk's render states: cull 6 (a screen rectangle: drawn either
  // way), alpha test off, blend on with source alpha and one less it (360
  // factors 6, 7) or off; depth as at every UI draw, off.
  d.state.cull = uint8_t(gpu::CullMode::kNone);
  d.state.z_enable = d.state.z_write = 0;
  d.state.blend = blend ? 1 : 0;
  if (blend) {
    d.state.src_color = d.state.src_alpha = uint8_t(render::BlendFactor(6));
    d.state.dst_color = d.state.dst_alpha = uint8_t(render::BlendFactor(7));
    d.state.color_op = d.state.alpha_op = uint8_t(render::BlendOp(0));
  }
  d.blocks[0] = g_screen_block;
  const uint32_t list = OpenList(Target::kAny);
  Add(list, d);
  // Then the chunk's render states as a pass list, so the replay's draws
  // after it find them set as before (gone with the replay).
  Chain states;
  states.RenderState(56, 6);  // cull mode
  states.RenderState(96, 0);  // alpha test
  states.RenderState(60, blend ? 1 : 0);
  if (blend) {
    states.RenderState(72, 6);  // source blend
    states.RenderState(76, 7);  // destination blend
  }
  return MarkerChunk(command_list, {list, states.list()});
}

}  // namespace draws::frame
