// The morphed draws' per-draw morph as plain C++ (docs/functions/car-draw.md:
// XGSetVertexBufferHeader, WorkMem::AllocVertexBuffer,
// Model::QueueJobRelease and Model::MorphShape); see car_draw.h. Built with
// -ffp-model=strict (CMakeLists.txt): the release's key is the one float.

#include "car_draw/car_draw.h"

#include "base/log.h"
#include "guest.h"
#include "models/xpr.h"
#include "schema/car_draw.h"
#include "schema/frame_driver.h"
#include "schema/graphics_resources.h"
#include "schema/models.h"
#include "schema/second_set.h"
#include "scenery_lists/scenery_lists.h"
#include "second_set/morph.h"
#include "draws/draws.h"

#include <cstdlib>
#include <vector>

namespace car_draw {

namespace {

namespace sl = scenery_lists;

// The work memory: the current buffer's index, and per buffer (4i) the
// headers taken, the bytes used and the start; the capacity; the headers.
constexpr uint32_t kWorkIndex = schema::FrameDriverGlobals::work_buffer_address();
constexpr uint32_t kWorkHeaders = schema::FrameDriverGlobals::work_headers_used_address();
constexpr uint32_t kWorkUsed = schema::FrameDriverGlobals::work_bytes_used_address();
constexpr uint32_t kWorkStart = schema::FrameDriverGlobals::work_start_address();
constexpr uint32_t kWorkCapacity = schema::FrameDriverGlobals::work_capacity_address();
constexpr uint32_t kHeaderTable = 0x82957780;
constexpr uint32_t kHeadersPerBuffer = 1280;

uint32_t Load(uint32_t address) {
  return guest::LoadU32(address);
}
void Store(uint32_t address, uint32_t value) {
  guest::StoreU32(address, value);
}

// The frame `bytes` below `stack`, its back chain written (stwu's).
uint32_t Frame(uint32_t stack, uint32_t bytes) {
  const uint32_t frame = stack - bytes;
  Store(frame, stack);
  return frame;
}

// The bytes used once `bytes` more are taken: up by them, rounded up to 128.
uint32_t UsedAfter(uint32_t used, uint32_t bytes) {
  uint32_t after = used + bytes;
  const uint32_t over = after & 0x7F;
  if (over != 0) {
    after += 128 - over;
  }
  return after;
}

// Whether `bytes` and a header fit with `used` bytes and `headers` headers
// taken from the current buffer (the original's unsigned compares).
bool Fits(uint32_t bytes, uint32_t used, uint32_t headers) {
  return used + bytes < Load(kWorkCapacity) && headers < kHeadersPerBuffer;
}

}  // namespace

// --- XGSetVertexBufferHeader ---

uint32_t XgSetVertexBufferHeader(uint32_t length, uint32_t usage, uint32_t offset,
                                 uint32_t header, uint32_t stack) {
  ITC_NATIVE_RUNNING("sub_8235A688 XGSetVertexBufferHeader");
  Frame(stack, kXgVertexBufferHeaderFrame);
  // memset (sub_825A71D0) with 0: the same bytes.
  for (uint32_t i = 0; i < 32; i += 4) {
    Store(header + i, 0);
  }
  const schema::BufferHeader h(header);
  h.set_common(1);
  if ((usage & 0x4) != 0) {
    h.set_common(0x00200001);
  }
  if ((usage & 0x200) != 0) {
    h.set_common(h.common() | 0x00400000);
  }
  h.set_ref_count(1);
  const uint32_t kept = h.size() & 0x08000000;
  h.set_locked_base(0xFFFF0000);
  h.set_data(offset | 3);
  h.set_size((length & 0x03FFFFFC) | kept | 0x10000000 | 2);
  return header;
}

// --- WorkMem::AllocVertexBuffer ---

std::optional<uint32_t> WorkMemAllocVertexBuffer(uint32_t header_out,
                                                 uint32_t bytes, uint32_t stack) {
  ITC_NATIVE_RUNNING("sub_8258A9E8 WorkMem::AllocVertexBuffer");
  const uint32_t i4 = Load(kWorkIndex) << 2;
  const uint32_t headers = Load(kWorkHeaders + i4);
  const uint32_t used = Load(kWorkUsed + i4);
  if (!Fits(bytes, used, headers)) {
    return std::nullopt;
  }
  const uint32_t frame = Frame(stack, kAllocVertexBufferFrame);
  const uint32_t header =
      kHeaderTable + ((((Load(kWorkIndex) * 5) << 8) + headers) << 5);
  XgSetVertexBufferHeader(bytes, 0, used, header, frame);
  models::RelocateResource(header, Load(kWorkStart + i4));
  Store(kWorkHeaders + i4, Load(kWorkHeaders + i4) + 1);
  const uint32_t unrounded = bytes + Load(kWorkUsed + i4);
  Store(kWorkUsed + i4, unrounded);
  Store(kWorkUsed + i4, UsedAfter(unrounded, 0));
  Store(header_out, header);
  return Load(kWorkStart + i4) + used;
}

// --- Model::QueueJobRelease ---

namespace {

// Jobs released (waited for) and not yet deleted, by the packet they were
// released in (draws::PacketSerial): deleted at a later release, as the
// replay's release list deleted them after the frame.
struct Released {
  uint32_t job, serial;
};
std::vector<Released> g_released;

}  // namespace

std::optional<Left> ModelQueueJobRelease(const Calls& calls, uint32_t job,
                                         uint32_t stack) {
  ITC_NATIVE_RUNNING("sub_82594E88 Model::QueueJobRelease");
  const uint32_t frame = Frame(stack, kQueueJobReleaseFrame);
  // The job's slot at `offset` (r3 the job, r4 `r4`).
  auto slot = [&](uint32_t object, uint32_t offset, uint32_t lr, uint64_t r4) {
    const uint32_t function = Load(guest::VtableWord(object) + offset);
    const uint64_t regs[2] = {object, r4};
    return calls.call(function, regs, 2, frame, lr);
  };
  // The earlier frames' jobs deleted (slot 0 with r4 = 1).
  const uint32_t serial = draws::PacketSerial();
  std::erase_if(g_released, [&](const Released& r) {
    if (r.serial == serial) {
      return false;
    }
    slot(r.job, 0, 0x82591368, 1);
    return true;
  });
  // What command 22 (Command::DeferRelease) did in the replay, done here
  // (nothing recorded): unless released already (slot 2), waited for (slot
  // 1), marked (slot 3) and kept to delete.
  if ((slot(job, 8, 0x825917D0, 0) & 0xFF) == 0) {
    slot(job, 4, 0x825917FC, 0);
    slot(job, 12, 0x8259181C, 0);
    g_released.push_back({job, serial});
  }
  Left left;
  left.r3 = job;
  return left;
}

// --- Model::MorphShape ---

std::optional<Left> ModelMorphShape(const Calls& calls, uint32_t model,
                                    uint32_t morph, uint64_t shape_index, uint32_t stack) {
  ITC_NATIVE_RUNNING("sub_82595110 Model::MorphShape");
  const uint32_t shape = uint32_t(shape_index * schema::ModelShape::kSize +
                                  schema::Model(model).shapes().address);
  const schema::ModelShape s(shape);
  const uint32_t stream0 = s.skin_array_a();
  const uint32_t stream1 = s.skin_array_b();
  const uint32_t weights = s.skin().address;
  // Both allocations and the release checked before anything is done.
  {
    const uint32_t i4 = Load(kWorkIndex) << 2;
    const uint32_t headers = Load(kWorkHeaders + i4);
    const uint32_t used = Load(kWorkUsed + i4);
    const uint32_t bytes0 = Load(stream0 + 12);
    if (!Fits(bytes0, used, headers)) {
      return std::nullopt;
    }
    const uint32_t bytes1 = Load(stream1 + 12);
    if (bytes1 != 0 && !Fits(bytes1, UsedAfter(used, bytes0), headers + 1)) {
      return std::nullopt;
    }
  }
  const uint32_t frame = Frame(stack, kMorphShapeFrame);
  auto alloc = [&](uint32_t header_out, uint32_t bytes) {
    const auto memory = WorkMemAllocVertexBuffer(header_out, bytes, frame);
    if (!memory) {
      ITC_LOG_ERROR("car_draw: WorkMem::AllocVertexBuffer declined after its checks");
      std::abort();
    }
    return *memory;
  };
  Store(shape + 416, alloc(s.skinned_stream1_address(), Load(stream0 + 12)));
  const uint32_t bytes1 = Load(stream1 + 12);
  if (bytes1 == 0) {
    Store(shape + 424, 0);
  } else {
    Store(shape + 424, alloc(s.skinned_stream2_address(), bytes1));
  }
  const schema::Morph m(morph);
  m.set_out1(Load(shape + 416));
  m.set_out2(Load(shape + 424));
  // The blend done here, with or without the pool maker [0x8296B914] (whose
  // slot 1 made a job blending on a worker thread, waited for by the replay's
  // command 22): our car draws read the blended vertices at the draw
  // (draws/cars/cars.h), and nothing goes on the command list.
  Left left;
  const auto blend = second_set::MorphBlend(morph, frame);
  if (blend) {
    left.r3 = blend->r3;
  } else {
    const uint64_t regs[1] = {morph};
    calls.call(0x8258BD28, regs, 1, frame, 0x825951CC);
    left.in_ctx = true;
  }
  schema::SkinBlock(weights).set_object(0);
  s.set_skinned(1);
  return left;
}

}  // namespace car_draw
