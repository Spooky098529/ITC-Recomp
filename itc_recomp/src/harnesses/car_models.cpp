// The car models (src/car_models/, docs/functions/car-models.md) against the
// recompiled functions. Each case fills a block of guest memory with random
// bytes, writes its inputs, runs the original and the register steps
// (hooks/car_models.h) from the same inputs, and compares the block and r3.
// None of these functions loads or stores a float, so everything is
// compared exactly.

#include "harness.h"
#include "car_model_inputs.h"
#include "pending_frees.h"
#include "scene_pools_take.h"

#include "base/flags.h"
#include "base/log.h"
#include "car_models/car_model.h"
#include "car_models/decals.h"
#include "car_models/file_loaded.h"
#include "car_models/load_slots.h"
#include "car_models/parts.h"
#include "car_models/plate.h"
#include "car_models/raster.h"
#include "car_models/scene_fill.h"
#include "car_models/tga.h"
#include "car_models/vinyl.h"
#include "graphics/resources.h"
#include "hooks/archive.h"
#include "hooks/car_models.h"
#include "hooks/scene_models.h"
#include "hooks/stand_models.h"
#include "hooks/heap.h"
#include "hooks/models.h"
#include "models/memory_blocks.h"
#include "models/xpr.h"
#include "memory/c_runtime_heap.h"
#include "scene_loaders/objects.h"
#include "scene_loaders/pools.h"
#include "scene_models/scene_models.h"
#include "memory/heap.h"
#include "texture_compression/compress_surface.h"
#include "texture_compression/dxt45.h"

#include <fmt/format.h>

#include <algorithm>
#include <bit>
#include <cstring>
#include <functional>
#include <limits>
#include <optional>
#include <mutex>
#include <string>
#include <vector>

ITC_FLAG_DECLARE(bool, native_scene_loaders);
ITC_FLAG_DECLARE(bool, native_car_models);
ITC_FLAG_DECLARE(bool, native_texture_compression);

namespace harness {

namespace {

constexpr uint32_t kBlockBytes = 0x4000;
constexpr uint32_t kMarker = 0x50414745;  // a word that held the case's pages

void Put(uint8_t* base, uint32_t address, uint32_t value) {
  guest::StoreU32(base, address, value);
}

void RandomBytes(uint8_t* base, uint32_t address, uint32_t bytes, Random& r) {
  for (uint32_t i = 0; i < bytes; i += 4) {
    Put(base, address + i, uint32_t(r.Next()));
  }
}

// One case through both versions: the block filled from `seed`, `setup(v,
// t)` writing the inputs and registers (from its own generator seeded the
// same for both), the function run, the block and r3 kept.
void Case(Context& h, Results& results, uint32_t block, uint64_t seed,
          const std::function<void(int, PPCContext&, Random&)>& setup,
          const std::function<void(int, Outputs&)>& take, GuestFunction recompiled,
          GuestFunction native, const std::string& what) {
  Outputs out[2];
  for (int v = 0; v < 2; v++) {
    Random r(seed);
    RandomBytes(h.base, block, kBlockBytes, r);
    PPCContext t = CallContext(h);
    setup(v, t, r);
    (v == 0 ? recompiled : native)(t, h.base);
    if (take) {
      take(v, out[v]);
    }
    out[v].Bytes(Read(h.base, block, kBlockBytes));
    out[v].Word(t.r3.u32);
    out[v].Word(uint32_t(t.r3.u64 >> 32));
  }
  results.Check(out[0], out[1], what);
}

// sub_820C3CE0's register steps (its adapter removed: its only caller,
// CarModel::OnFileLoaded, is native): r4 = where the buffer's address is;
// r3 VirtualFree's, r4 = 0, r5 = MEM_RELEASE; the original where the word
// isn't the layer's pages.
void NativeFreePagesAt(PPCContext& ctx, uint8_t* base) {
  if (const auto r3 = car_models::FreePagesAt(base, ctx.r4.u32)) {
    ctx.r3.u64 = *r3;
    ctx.r4.u64 = 0;
    ctx.r5.u64 = 0x8000;
    return;
  }
  __imp__sub_820C3CE0(ctx, base);
}

// CarInterior::LoadParts' register steps (its adapter removed: its only
// caller, CarInterior::Load, is native): r3 = the object, r4 = the first
// id, r5 = the stride, r6 = the offset; r3 the last LoadShared's.
void NativeInteriorLoadParts(PPCContext& ctx, uint8_t* base) {
  ctx.r3.u64 = car_models::InteriorLoadParts(base, ctx.r3.u32, ctx.r4.u32, ctx.r5.u32,
                                             ctx.r6.u32, hooks::NativeArchiveLoad(base));
}

// The team emblem's, CarModel::LoadDecals' and the deferred release's
// register steps (their adapters removed: their callers in play are
// native): r4 = the block, r3 the id or -1 (r11, r0, r12 and ctr as the
// original's jump table leaves them); r3 = the car model, r3 = 1; r3 = the
// set (left), r4 to r7 the record's words.
void NativeTeamEmblem(PPCContext& ctx, uint8_t* base) {
  ctx.r11.s64 = ctx.r4.s64 - 18;
  if (ctx.r11.u32 <= 26) {
    ctx.r0.u64 = guest::LoadU8(base, 0x82004F60 + ctx.r11.u32);
    ctx.r12.s64 = int64_t(int32_t(0x820D3D2Cu)) + int64_t(ctx.r0.u64);
    ctx.ctr.u64 = ctx.r12.u64;
  }
  ctx.r3.s64 = car_models::TeamEmblem(ctx.r4.u32);
}
void NativeLoadDecals(PPCContext& ctx, uint8_t* base) {
  ctx.r3.u64 = car_models::CarModelLoadDecals(base, ctx.r3.u32, hooks::NativeArchiveLoad(base));
}
void NativeDeferRelease(PPCContext& ctx, uint8_t* base) {
  car_models::DeferRelease(base, ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, ctx.r6.u32, ctx.r7.u32);
}

void Slots(Context& h, uint32_t block) {
  {
    Results results("LoadSlot::Reset (sub_820D0730)");
    for (int c = 0; c < 16; c++) {
      Case(
          h, results, block, h.random.Next(),
          [&](int, PPCContext& t, Random& r) { t.r3.u64 = block + 4 * r.Below(64); }, nullptr,
          __imp__sub_820D0730, ITC_CONTEXT_FN(hooks::CarModelsLoadSlotReset), fmt::format("case {}", c));
    }
    results.Report();
  }
  {
    // The buffer: none, or pages the allocation layer gives each side (the
    // word left compared as a marker while it's still the case's pages, and
    // whether they're still pages); shared or not.
    Results results("LoadSlot::ReleaseBuffer (sub_820D0758)");
    for (int c = 0; c < 32; c++) {
      uint32_t pages[2] = {0, 0};
      uint32_t slot = 0;
      Case(
          h, results, block, h.random.Next(),
          [&](int v, PPCContext& t, Random& r) {
            slot = block + 4 * r.Below(64);
            const bool shared = c % 4 >= 2 && r.Below(4) != 0;
            const bool buffer = c % 2 == 1 || r.Below(4) == 0;
            Put(h.base, slot + 12, shared ? (r.Below(2) ? 1 : uint32_t(r.Next()) | 1) : 0);
            pages[v] = buffer ? memory::AllocPages(1 + r.Below(0x8000), 4096) : 0;
            Put(h.base, slot + 16, pages[v]);
            t.r3.u64 = slot;
          },
          [&](int v, Outputs& out) {
            const uint32_t word = guest::LoadU32(h.base, slot + 16);
            if (pages[v] != 0 && word == pages[v]) {
              Put(h.base, slot + 16, kMarker);
            }
            const bool still = pages[v] != 0 && memory::IsPages(pages[v]);
            out.Word(still);
            if (still) {
              memory::FreePages(pages[v]);
            }
          },
          __imp__sub_820D0758, ITC_CONTEXT_FN(hooks::CarModelsLoadSlotReleaseBuffer), fmt::format("case {}", c));
    }
    results.Report();
  }
  {
    // sub_820C3CE0: the word at r4 pages the allocation layer gives each
    // side (compared as a marker while it still holds them, and whether
    // they're still pages), or 0 now and then; r3 random (not read).
    Results results("FreePagesAt (sub_820C3CE0)");
    for (int c = 0; c < 16; c++) {
      uint32_t pages[2] = {0, 0};
      uint32_t at = 0;
      Case(
          h, results, block, h.random.Next(),
          [&](int v, PPCContext& t, Random& r) {
            at = block + 4 * r.Below(64);
            pages[v] = c % 8 == 7 ? 0 : memory::AllocPages(1 + r.Below(0x8000), 4096);
            Put(h.base, at, pages[v]);
            t.r3.u64 = uint32_t(r.Next());
            t.r4.u64 = at;
          },
          [&](int v, Outputs& out) {
            if (pages[v] != 0 && guest::LoadU32(h.base, at) == pages[v]) {
              Put(h.base, at, kMarker);
            }
            const bool still = pages[v] != 0 && memory::IsPages(pages[v]);
            out.Word(still);
            if (still) {
              memory::FreePages(pages[v]);
            }
          },
          __imp__sub_820C3CE0, ITC_CONTEXT_FN(NativeFreePagesAt), fmt::format("case {}", c));
    }
    results.Report();
  }
}

void DeferReleases(Context& h, uint32_t block) {
  Results results("DeferRelease (sub_820C3F50)");
  for (int c = 0; c < 64; c++) {
    Case(
        h, results, block, h.random.Next(),
        [&](int, PPCContext& t, Random& r) {
          const uint32_t set = block + 16 * r.Below(4);
          const uint32_t records = block + 0x100;
          // Counts: small mostly (up to 4 x 6 records), now and then ones
          // whose 4 x sum is 0 or negative as a signed word.
          uint32_t a = r.Below(4), b = r.Below(4);
          if (c % 8 == 7) {
            const uint32_t odd[] = {0x40000000u, 0x30000000u, 0xFFFFFFFFu, 0x80000000u};
            a = odd[r.Below(4)];
            b = r.Below(2);
          }
          Put(h.base, set + 40, a);
          Put(h.base, set + 12, b);
          Put(h.base, set + 52, records);
          // The records' states: in use mostly, now and then free.
          const uint32_t count = 4 * ((a + b) & 0x3FFFFFFFu);
          const uint32_t shown = count < 48 ? count : 48;
          for (uint32_t i = 0; i < shown; i++) {
            Put(h.base, records + 20 * i + 16, r.Below(5) == 0 ? 0 : 1 + r.Below(3));
          }
          t.r3.u64 = set;
          t.r4.u64 = r.Next();
          t.r5.u64 = r.Next();
          t.r6.u64 = r.Next();
          t.r7.u64 = r.Next();
        },
        nullptr, __imp__sub_820C3F50, ITC_CONTEXT_FN(NativeDeferRelease), fmt::format("case {}", c));
  }
  results.Report();
}

// CarModel::Release: the car model's inputs as for its reset
// (car_model_inputs.h), with the three slots' buffers (pages each side
// allocates, shared or not) and the set its sheets are put off into (+7256:
// records at random states, as DeferRelease's cases). The recompiled side
// with --native_car_models and --native_scene_loaders off. Compared as the
// resets are (harnesses/scene_loaders.cpp), the pages by whether they're
// still alive.
void Releases(Context& h, uint32_t block) {
  namespace cmi = car_model_inputs;
  namespace sl = scene_loaders;
  if (!hooks::ModelsHostLock()) {
    ITC_LOG_WARN("harness: car_models: --native_models was off at start-up: CarModel::Release's "
                 "cases skipped");
    return;
  }
  std::lock_guard<std::recursive_mutex> lock(models::MemoryBlocksMutex());
  const uint32_t scratch = block + 0x100;
  const uint32_t car = block + 0x1000;
  const uint32_t loads = car + sl::kCarModelLoads;
  const uint32_t set = block + 0x3000;
  const uint32_t records = set + 0x100;
  const uint32_t saved_set = guest::LoadU32(h.base, sl::kFirstSet);
  Results results("CarModel::Release (sub_820D4508, on the game's list)");
  for (int c = 0; c < 48; c++) {
    const uint64_t seed = h.random.Next();
    const cmi::Plan plan = cmi::MakePlan(h.random);
    const uint32_t first_set = uint32_t(h.random.Next());
    const uint32_t a = h.random.Below(3), b = h.random.Below(3);
    Outputs out[2];
    for (int v = 0; v < 2; v++) {
      Random bytes(seed);
      RandomBytes(h.base, block, kBlockBytes, bytes);
      cmi::Held held;
      cmi::Write(h.base, loads, scratch, plan, true, held);
      Put(h.base, car + sl::kCarModelSet, set);
      Put(h.base, set + 40, a);
      Put(h.base, set + 12, b);
      Put(h.base, set + 52, records);
      for (uint32_t i = 0; i < 4 * (a + b); i++) {
        Put(h.base, records + 20 * i + 16, bytes.Below(4) == 0 ? 0 : 2);
      }
      Put(h.base, sl::kFirstSet, first_set);
      const pending_frees::ListState was = pending_frees::SaveList(h.base);
      PPCContext t = CallContext(h);
      t.r1.u64 &= ~0xFull;
      t.r3.u64 = car;
      ITC_FLAG(native_scene_loaders) = v == 1;
      ITC_FLAG(native_car_models) = v == 1;
      (v == 0 ? __imp__sub_820D4508 : ITC_CONTEXT_FN(hooks::CarModelsCarModelRelease))(t, h.base);
      ITC_FLAG(native_scene_loaders) = true;
      ITC_FLAG(native_car_models) = true;
      pending_frees::TakeAddedNodes(h.base, was, out[v]);
      cmi::Take(h.base, loads, held, out[v]);
      out[v].Bytes(Read(h.base, block, kBlockBytes));
      out[v].Word(guest::LoadU32(h.base, sl::kFirstSet));
      out[v].Word(t.r3.u32);
      out[v].Word(uint32_t(t.r3.u64 >> 32));
    }
    results.Check(out[0], out[1], fmt::format("case {}", c));
  }
  results.Report();
  Put(h.base, sl::kFirstSet, saved_set);
}

// The vinyl sheet's texture (car_models/vinyl.h). Each side allocates its
// own headers and data, so the words that hold one of a side's allocations
// are compared as which allocation and the offset into it.
struct Known {
  uint32_t address;
  uint32_t bytes;
};

void Address(Outputs& out, uint32_t value, const std::vector<Known>& known) {
  for (uint32_t i = 0; i < known.size(); i++) {
    if (known[i].address != 0 && value - known[i].address < known[i].bytes) {
      out.Word(1 + i);
      out.Word(value - known[i].address);
      return;
    }
  }
  out.Word(0);
  out.Word(value);
}

void Addresses(Outputs& out, uint8_t* base, uint32_t address, uint32_t bytes,
               const std::vector<Known>& known) {
  for (uint32_t i = 0; i < bytes; i += 4) {
    Address(out, guest::LoadU32(base, address + i), known);
  }
}

// A texture's data bytes as Texture::Create sizes it (XGSetTextureHeader's
// answer, with no header written).
uint32_t TextureBytes(uint8_t* base, uint32_t format, uint32_t width, uint32_t height) {
  return graphics::XGSetTextureHeader(base, width, height, 1, 2, format, 0, 0, 0, 0, 0, 0);
}

uint32_t TextureSize(Random& r) {
  switch (r.Below(4)) {
    case 0:
      return 1u << (2 + r.Below(7));  // 4 to 256
    case 1:
      return 4 * (1 + r.Below(64));
    case 2:
      return 1 + r.Below(64);
    default:
      return 1 + r.Below(512);
  }
}

// Texture::Create: the sheet's and the vinyl's formats and others, sizes 1
// to 512 and 1,024; the two words it writes anywhere in the block. The
// block (the two words as allocations), r3, the header (its addresses as
// allocations), the data and its frame's stack words.
void TextureCreates(Context& h, uint32_t block) {
  namespace cm = car_models;
  Results results("Texture::Create (sub_820ECF08)");
  static constexpr uint32_t kFormats[] = {cm::kSheetFormat, cm::kVinylFormat, 0x18280186,
                                          0x1A200052, 0x1A22AAA6};
  for (int c = 0; c < 40; c++) {
    const uint64_t seed = h.random.Next();
    const uint32_t format = kFormats[h.random.Below(std::size(kFormats))];
    const uint32_t width = c == 0 ? 1024 : TextureSize(h.random);
    const uint32_t height = c == 0 ? 1024 : TextureSize(h.random);
    const uint32_t header_out = block + 4 * h.random.Below(32);
    const uint32_t data_out = block + 128 + 4 * h.random.Below(32);
    const uint32_t bytes = TextureBytes(h.base, format, width, height);
    Outputs out[2];
    for (int v = 0; v < 2; v++) {
      Random r(seed);
      RandomBytes(h.base, block, kBlockBytes, r);
      PPCContext t = CallContext(h);
      const uint32_t frame = t.r1.u32 - cm::kTextureCreateFrameBytes;
      RandomBytes(h.base, frame, cm::kTextureCreateFrameBytes, r);
      t.r3.u64 = format;
      t.r4.u64 = width;
      t.r5.u64 = height;
      t.r6.u64 = header_out;
      t.r7.u64 = data_out;
      (v == 0 ? __imp__sub_820ECF08 : ITC_CONTEXT_FN(hooks::CarModelsTextureCreate))(t, h.base);
      const uint32_t header = guest::LoadU32(h.base, header_out);
      const uint32_t data = guest::LoadU32(h.base, data_out);
      const std::vector<Known> known = {{header, 52}, {data, bytes}};
      out[v].Word(t.r3.u32);
      out[v].Word(uint32_t(t.r3.u64 >> 32));
      Addresses(out[v], h.base, block, 256, known);
      out[v].Bytes(Read(h.base, block + 256, kBlockBytes - 256));
      Addresses(out[v], h.base, header, 52, known);
      out[v].Bytes(Read(h.base, data, bytes));
      Addresses(out[v], h.base, frame + 84, 28, known);
      memory::FreePages(header);
      memory::FreePhysical(data);
    }
    results.Check(out[0], out[1], fmt::format("case {}: {:08X} {} x {}", c, format, width,
                                              height));
  }
  results.Report();
}

// Texture::Free: a header (the layer's pages or none; a heap block in the
// layer's range would only log VirtualFree's error on both sides) and data
// (physical memory or none) at two words anywhere in the block. The block, r3 (the data's address as an
// allocation) and whether the header's pages are still alive.
void TextureFrees(Context& h, uint32_t block) {
  Results results("Texture::Free (sub_820ECFC8)");
  for (int c = 0; c < 48; c++) {
    const uint64_t seed = h.random.Next();
    const bool has_header = h.random.Below(6) != 0;
    const bool has_data = h.random.Below(4) != 0;
    const uint32_t data_bytes = 1 + h.random.Below(0x10000);
    const uint32_t header_in = block + 4 * h.random.Below(32);
    const uint32_t data_in = block + 128 + 4 * h.random.Below(32);
    Outputs out[2];
    for (int v = 0; v < 2; v++) {
      Random r(seed);
      RandomBytes(h.base, block, kBlockBytes, r);
      const uint32_t header = has_header ? memory::AllocPages(52, 4096) : 0;
      const uint32_t data =
          has_data ? memory::AllocPhysical(data_bytes, 0, 0xFFFFFFFF, 0, 0x404) : 0;
      Put(h.base, header_in, header);
      Put(h.base, data_in, data);
      PPCContext t = CallContext(h);
      t.r3.u64 = header_in;
      t.r4.u64 = data_in;
      (v == 0 ? __imp__sub_820ECFC8 : ITC_CONTEXT_FN(hooks::CarModelsTextureFree))(t, h.base);
      const std::vector<Known> known = {{header, 52}, {data, data_bytes}};
      Address(out[v], t.r3.u32, known);
      out[v].Word(uint32_t(t.r3.u64 >> 32));
      Addresses(out[v], h.base, block, 256, known);
      out[v].Bytes(Read(h.base, block + 256, kBlockBytes - 256));
      const bool alive = header != 0 && memory::IsPages(header);
      out[v].Word(alive);
      if (alive) {
        memory::FreePages(header);
      }
    }
    results.Check(out[0], out[1], fmt::format("case {}: header {}, data {}", c, has_header,
                                              has_data));
  }
  results.Report();
}

// Vinyl::Compress's register steps (its adapter is gone: only
// CarModel::OnDecalLoaded's native version calls it).
void NativeVinylCompress(PPCContext& sdk, uint8_t* base) {
  lifted::RegsScope scope(sdk);
  lifted::Regs& ctx = scope.regs;
  ctx.fpscr.disableFlushMode();
  ctx.r3.u64 = hooks::CarModelsVinylCompressAt(ctx, base, ctx.r3.u32, ctx.r4.u32, ctx.r5.u32,
                                               ctx.r6.u32);
}

// Vinyl::Compress: a sheet (Texture::Create's plain C++, A8R8G8B8, its data
// random bytes) of sizes 1 to 512, and once the game's 1,024 x 1,024; its
// two words anywhere in the block. The recompiled side with
// --native_car_models and --native_texture_compression off. The block (the
// words as allocations), r3, the new texture's header and data (its DXT5
// blocks), whether the sheet's header is still alive, the frame's stack
// words (+20 to +208: the five words XGCompressSurface saves there, its
// stack arguments and the locals, the addresses as allocations), the alpha
// reference (a float) and the premultiplied switch. Texture::Create's frame
// isn't compared here (TextureCreates does): XGCompressSurface's original
// saves its registers over it, which its plain C++ doesn't (its harness
// compares its locals only).
void VinylCompresses(Context& h, uint32_t block) {
  namespace cm = car_models;
  namespace tc = texture_compression;
  Results results("Vinyl::Compress (sub_820ED090)");
  const uint32_t saved_alpha = guest::LoadU32(h.base, tc::kAlphaReference);
  const uint32_t saved_premultiplied = guest::LoadU32(h.base, tc::kPremultiplied);
  for (int c = 0; c < 24; c++) {
    const uint64_t seed = h.random.Next();
    const uint32_t width = c == 0 ? 1024 : TextureSize(h.random);
    const uint32_t height = c == 0 ? 1024 : TextureSize(h.random);
    const uint32_t header_in = block + 4 * h.random.Below(32);
    const uint32_t data_in = block + 128 + 4 * h.random.Below(32);
    const uint32_t sheet_bytes = TextureBytes(h.base, cm::kSheetFormat, width, height);
    const uint32_t vinyl_bytes = TextureBytes(h.base, cm::kVinylFormat, width, height);
    Outputs out[2];
    for (int v = 0; v < 2; v++) {
      Random r(seed);
      RandomBytes(h.base, block, kBlockBytes, r);
      PPCContext t = CallContext(h);
      const uint32_t frame = t.r1.u32 - cm::kVinylCompressFrameBytes;
      RandomBytes(h.base, frame - cm::kTextureCreateFrameBytes,
                  cm::kVinylCompressFrameBytes + cm::kTextureCreateFrameBytes, r);
      guest::StoreU32(h.base, tc::kAlphaReference, uint32_t(r.Next()));
      guest::StoreU32(h.base, tc::kPremultiplied, r.Below(2));
      cm::TextureCreate(h.base, cm::kSheetFormat, width, height, header_in, data_in, t.r1.u32);
      const uint32_t sheet = guest::LoadU32(h.base, header_in);
      const uint32_t sheet_data = guest::LoadU32(h.base, data_in);
      RandomBytes(h.base, sheet_data, sheet_bytes & ~3u, r);
      RandomBytes(h.base, frame - cm::kTextureCreateFrameBytes, cm::kTextureCreateFrameBytes, r);
      t.r3.u64 = width;
      t.r4.u64 = height;
      t.r5.u64 = header_in;
      t.r6.u64 = data_in;
      ITC_FLAG(native_car_models) = v == 1;
      ITC_FLAG(native_texture_compression) = v == 1;
      (v == 0 ? __imp__sub_820ED090 : ITC_CONTEXT_FN(NativeVinylCompress))(t, h.base);
      ITC_FLAG(native_car_models) = true;
      ITC_FLAG(native_texture_compression) = true;
      const uint32_t header = guest::LoadU32(h.base, header_in);
      const uint32_t data = guest::LoadU32(h.base, data_in);
      // The sheet's data in the other view (Surface::LockRect's flag 0x10).
      const std::vector<Known> known = {{header, 52},
                                        {data, vinyl_bytes},
                                        {sheet, 52},
                                        {sheet_data, sheet_bytes},
                                        {sheet_data - 0x40000000u, sheet_bytes}};
      Address(out[v], t.r3.u32, known);
      out[v].Word(uint32_t(t.r3.u64 >> 32));
      Addresses(out[v], h.base, block, 256, known);
      out[v].Bytes(Read(h.base, block + 256, kBlockBytes - 256));
      Addresses(out[v], h.base, header, 52, known);
      out[v].Bytes(Read(h.base, data, vinyl_bytes));
      out[v].Word(memory::IsPages(sheet));
      Addresses(out[v], h.base, frame + 20, 208 - 20, known);
      out[v].Float(guest::LoadU32(h.base, tc::kAlphaReference));
      out[v].Word(guest::LoadU32(h.base, tc::kPremultiplied));
      memory::FreePages(header);
      memory::FreePhysical(data);
    }
    results.Check(out[0], out[1], fmt::format("case {}: {} x {}", c, width, height));
  }
  guest::StoreU32(h.base, tc::kAlphaReference, saved_alpha);
  guest::StoreU32(h.base, tc::kPremultiplied, saved_premultiplied);
  results.Report();
}

// CarModel::MakePlate (sub_820ED6D0, with sub_820C4DD8 and sub_820ED630):
// the scene's second set pointed at a stand-in whose five images (TGA
// headers at +3732 + 20j, pixels at +3656 + 4j, random) have sizes whose
// cells fit the 300 x 150 background (image 1); the struct's words: W1 a
// number 0 to 100, W2 to W4 a cell 0 to 9 or 38 (none), W5 to W11 0 to 36
// or 37 (none). The recompiled side with --native_car_models off. The
// block's four words and the textures' headers (addresses as allocations),
// both textures' data, the frame (+20 up to its saved registers) and the
// caller's frame words the struct is spilled into, and r3.
void PlateCases(Context& h, uint32_t block) {
  namespace cm = car_models;
  Results results("CarModel::MakePlate (sub_820ED6D0)");
  const uint32_t saved_scene = guest::LoadU32(h.base, cm::kSceneSet);
  const uint32_t set_block = memory::Alloc(4096, 0);
  const uint32_t set = set_block - 3600;  // +3656 to +4072 in the block
  static constexpr uint32_t kJ[5] = {0, 4, 7, 11, 15};
  for (int c = 0; c < 12; c++) {
    Random& g = h.random;
    uint32_t w[5], hh[5];
    w[0] = 30 + g.Below(35);
    hh[0] = 6 * (33 + g.Below(13));
    w[1] = 300;
    hh[1] = 150;
    w[2] = 1521 + g.Below(20);
    hh[2] = 1 + g.Below(80);
    w[3] = 12 * (1 + g.Below(60));
    hh[3] = 10 * (1 + g.Below(10));
    w[4] = 10 * (1 + g.Below(25));
    hh[4] = 1 + g.Below(100);
    uint32_t pixels[5];
    for (int k = 0; k < 5; k++) {
      const uint32_t bytes = w[k] * hh[k] * 4;
      pixels[k] = memory::Alloc(bytes, 0);
      RandomBytes(h.base, pixels[k], bytes, g);
    }
    uint32_t words[12];
    words[0] = uint32_t(g.Next());
    words[1] = g.Below(101);
    for (int k = 2; k < 5; k++) words[k] = g.Below(4) == 0 ? 38 : g.Below(10);
    for (int k = 5; k < 12; k++) words[k] = g.Below(4) == 0 ? 37 : g.Below(37);
    const uint64_t seed = g.Next();
    Outputs out[2];
    for (int v = 0; v < 2; v++) {
      Random r(seed);
      RandomBytes(h.base, block, kBlockBytes, r);
      RandomBytes(h.base, set_block, 4096, r);
      for (int k = 0; k < 5; k++) {
        const uint32_t header = set + 3732 + 20 * kJ[k];
        guest::StoreU16(h.base, header + 14, uint16_t(w[k]));
        guest::StoreU16(h.base, header + 16, uint16_t(hh[k]));
        Put(h.base, set + 3656 + 4 * kJ[k], pixels[k]);
      }
      guest::StoreU32(h.base, cm::kSceneSet, set);
      PPCContext t = CallContext(h);
      t.r1.u64 &= ~0xFull;
      const uint32_t stack = t.r1.u32;
      const uint32_t frame = stack - cm::kPlateFrameBytes;
      RandomBytes(h.base, frame - 512, cm::kPlateFrameBytes + 512 + 96, r);
      for (int k = 8; k < 12; k++) Put(h.base, stack + 48 + 4 * k, words[k]);
      t.r3.u64 = block;
      t.r4.u64 = block + 4;
      t.r5.u64 = block + 8;
      t.r6.u64 = block + 12;
      t.r7.u64 = (uint64_t(words[0]) << 32) | words[1];
      t.r8.u64 = (uint64_t(words[2]) << 32) | words[3];
      t.r9.u64 = (uint64_t(words[4]) << 32) | words[5];
      t.r10.u64 = (uint64_t(words[6]) << 32) | words[7];
      ITC_FLAG(native_car_models) = v == 1;
      (v == 0 ? __imp__sub_820ED6D0 : ITC_CONTEXT_FN(hooks::CarModelsMakePlate))(t, h.base);
      ITC_FLAG(native_car_models) = true;
      const uint32_t bytes = TextureBytes(h.base, cm::kSheetFormat, 300, 150);
      const uint32_t header_a = guest::LoadU32(h.base, block), data_a = guest::LoadU32(h.base, block + 4);
      const uint32_t header_b = guest::LoadU32(h.base, block + 8), data_b = guest::LoadU32(h.base, block + 12);
      const std::vector<Known> known = {{header_a, 52},
                                        {data_a, bytes},
                                        {header_b, 52},
                                        {data_b, bytes},
                                        {data_a - 0x40000000u, bytes},
                                        {data_a + 0x40000000u, bytes},
                                        {frame, cm::kPlateFrameBytes}};
      Address(out[v], t.r3.u32, known);
      out[v].Word(uint32_t(t.r3.u64 >> 32));
      Addresses(out[v], h.base, block, 16, known);
      out[v].Bytes(Read(h.base, block + 16, kBlockBytes - 16));
      Addresses(out[v], h.base, header_a, 52, known);
      Addresses(out[v], h.base, header_b, 52, known);
      out[v].Bytes(Read(h.base, data_a, bytes));
      out[v].Bytes(Read(h.base, data_b, bytes));
      Addresses(out[v], h.base, frame + 20, 792 - 20, known);
      out[v].Bytes(Read(h.base, stack + 48, 48));
      memory::FreePages(header_a);
      memory::FreePages(header_b);
      memory::FreePhysical(data_a);
      memory::FreePhysical(data_b);
    }
    for (int k = 0; k < 5; k++) memory::Free(pixels[k]);
    results.Check(out[0], out[1], fmt::format("case {}", c));
  }
  memory::Free(set_block);
  guest::StoreU32(h.base, cm::kSceneSet, saved_scene);
  results.Report();
}

// The file-loaded callbacks' register steps without the flag.
void NativeOnFileLoaded(PPCContext& ctx, uint8_t* base) { hooks::CarModelsOnFileLoaded(ctx, base); }
void NativeOnFileLoadedB(PPCContext& ctx, uint8_t* base) {
  hooks::CarModelsOnFileLoadedB(ctx, base);
}

// An XPR block XPR::Create made, given back (models' memory blocks: the
// header virtual, the data physical).
void FreeXprBlocks(uint8_t* base, uint32_t xpr) {
  const uint32_t header = guest::LoadU32(base, xpr + 0);
  const uint32_t data = guest::LoadU32(base, xpr + 8);
  if (header != 0) memory::FreePages(header - models::kBlockHeaderBytes);
  if (data != 0) memory::crt::XMemFree(data - models::kBlockHeaderBytes, models::kXprDataAllocation);
}

// A C string in guest memory (64 characters at most).
std::string ReadString(uint8_t* base, uint32_t address) {
  std::string text;
  for (uint32_t i = 0; i < 64; i++) {
    const char ch = char(guest::LoadU8(base, address + i));
    if (ch == 0) break;
    text += ch;
  }
  return text;
}

// A small float (eighths from -4 to 4).
uint32_t SmallFloat(Random& r) {
  return std::bit_cast<uint32_t>(float(int32_t(r.Below(65)) - 32) / 8.0f);
}

// CarModel::OnFileLoaded and OnFileLoadedB (sub_820D47A8, sub_820D4F80):
// a car model (8 KB, random bytes, its float fields small floats) with its
// block 0 to 44, and a request that's its node file's (a node file of 1 to
// 8 nodes named from the seven names and others, their parents, types,
// sources and matrices; the skeleton's arrays none), its first or second
// texture set's (an XPR2 of 0 to 8 records, some named as the callback
// looks for; set a's in the layer's pages, freed; set b's at r4), or
// neither. The provider's slot +16 a stand-in (sub_822A8C18) in the
// block, the accessory word 0 or a matrix in the block; for the first
// texture set the plate's images as MakePlate's cases. The recompiled side
// with --native_car_models off. The block (the allocations as which and
// where), the skeleton's arrays and the XPR's blocks by their contents, the
// plate's textures, the frame (+80 up to the saved registers), r3.
void FileLoadedCases(Context& h) {
  namespace cm = car_models;
  if (!hooks::ModelsNativeLifetime()) {
    ITC_LOG_WARN("harness: car_models: the file-loaded callbacks skipped (models' lifetime "
                 "not native)");
    return;
  }
  const uint32_t saved_scene = guest::LoadU32(h.base, cm::kSceneSet);
  constexpr uint32_t kCarBytes = 8192;
  const uint32_t car_block = memory::Alloc(kCarBytes, 0);
  const uint32_t file_block = memory::Alloc(4096, 0);
  const uint32_t set_block = memory::Alloc(4096, 0);
  const uint32_t set = set_block - 3600;
  static constexpr uint32_t kJ[5] = {0, 4, 7, 11, 15};
  static const char* kNodeNames[] = {"tire_fl", "tire_fr", "tire_rl", "tire_rr",
                                     "seat_L",  "seat_R",  "acce_null", "body", "tire"};
  for (int which = 0; which < 2; which++) {
    const bool a = which == 0;
    Results results(a ? "CarModel::OnFileLoaded (sub_820D47A8)"
                      : "CarModel::OnFileLoadedB (sub_820D4F80)");
    for (int c = 0; c < 40; c++) {
      Random& g = h.random;
      const uint32_t path = c % 4;  // node file, texture set 0, 1, neither
      const uint32_t block = g.Below(45);
      // The plate's images (as MakePlate's cases).
      uint32_t w[5] = {30 + g.Below(35), 300, 1521 + g.Below(20), 12 * (1 + g.Below(60)),
                       10 * (1 + g.Below(25))};
      uint32_t hh[5] = {6 * (33 + g.Below(13)), 150, 1 + g.Below(80), 10 * (1 + g.Below(10)),
                        1 + g.Below(100)};
      uint32_t pixels[5] = {};
      if (path == 1) {
        for (int k = 0; k < 5; k++) {
          pixels[k] = memory::Alloc(w[k] * hh[k] * 4, 0);
          RandomBytes(h.base, pixels[k], w[k] * hh[k] * 4, g);
        }
      }
      uint32_t words[12];
      words[0] = uint32_t(g.Next());
      words[1] = g.Below(101);
      for (int k = 2; k < 5; k++) words[k] = g.Below(4) == 0 ? 38 : g.Below(10);
      for (int k = 5; k < 12; k++) words[k] = g.Below(4) == 0 ? 37 : g.Below(37);
      // The XPR2's records: names the callback looks for or others.
      const std::string car_name =
          ReadString(h.base, guest::LoadU32(h.base, 0x826018C8 + 4 * block));
      const std::string suffix = a ? "_inte_off" : "_inte_on";
      const uint32_t records = g.Below(9);
      std::vector<std::string> names;
      for (uint32_t i = 0; i < records; i++) {
        const uint32_t k = g.Below(8);
        names.push_back(k == 0   ? car_name + suffix
                        : k < 6  ? car_name + suffix + "_0" + std::to_string(k)
                        : k == 6 ? std::string("other")
                                 : car_name);
      }
      // The node file's nodes.
      const uint32_t nodes = 1 + g.Below(8);
      const uint32_t bones = g.Below(nodes + 1);
      const uint32_t first_bone = g.Below(nodes - bones + 1);
      std::vector<uint32_t> node_names(nodes), parents(nodes), types(nodes);
      for (uint32_t n = 0; n < nodes; n++) {
        node_names[n] = c % 8 == 0 ? (n < 7 ? n : 7) : g.Below(9);
        parents[n] = n == 0 || g.Below(4) == 0 ? 0xFFFFFFFFu : g.Below(n);
        static const uint32_t kTypes[] = {0, 1, 2, 3, 4, 5, 0x80, 0x81, 32};
        types[n] = kTypes[g.Below(std::size(kTypes))];
      }
      const bool accessory = g.Below(2) == 0;
      const uint64_t seed = g.Next();
      Outputs out[2];
      for (int v = 0; v < 2; v++) {
        Random r(seed);
        const uint32_t car = car_block;
        RandomBytes(h.base, car, kCarBytes, r);
        for (uint32_t at = 6720; at < 7260; at += 4) Put(h.base, car + at, SmallFloat(r));
        for (uint32_t at = 3776; at < 3840; at += 4) Put(h.base, car + at, SmallFloat(r));
        Put(h.base, car + 32, block);
        Put(h.base, car + 3724, r.Below(2) == 0 ? 0 : 2);
        for (uint32_t off : {128u, 132u, 136u, 144u, 176u}) Put(h.base, car + 3760 + off, 0);
        Put(h.base, car + 7200, accessory ? car + 7400 : 0);
        for (uint32_t k = 0; k < 12; k++) Put(h.base, car + 3664 + 4 * k, words[k]);
        // The providers' vtable: slot +16 stores r4 and r5 at r3 + 60.
        for (uint32_t i = 0; i < 2; i++) Put(h.base, car + 4048 + 20 * i, car + 7800);
        Put(h.base, car + 7816, 0x822A8C18);
        // The requests: distinct serials.
        Put(h.base, car + 3732, 0x1000);
        Put(h.base, car + 3956, 0x2000);
        Put(h.base, car + 3980, 0x3000);
        const uint32_t request = path == 0 ? 0x1000 : path == 1 ? 0x2000 : path == 2 ? 0x3000
                                                                                       : 0x4000;
        // The node file.
        const uint32_t file = file_block;
        RandomBytes(h.base, file, 4096, r);
        Put(h.base, file + 4, nodes);
        Put(h.base, file + 8, bones);
        Put(h.base, file + 12, first_bone);
        const uint32_t kRecords = 256, kSources = 1536, kMatrices = 1920, kTail = 2432;
        Put(h.base, file + 16, kRecords);
        Put(h.base, file + 20, kSources);
        Put(h.base, file + 24, kSources + 128);
        Put(h.base, file + 28, kSources + 256);
        Put(h.base, file + 32, kTail + 64);
        Put(h.base, file + 36, kMatrices);
        Put(h.base, file + 40, kTail + 128);
        Put(h.base, file + 44, kTail);
        Put(h.base, file + 48, kTail + 192);
        for (uint32_t n = 0; n < nodes; n++) {
          const uint32_t record = file + kRecords + 160 * n;
          const char* nm = kNodeNames[node_names[n]];
          for (uint32_t k = 0; k <= std::strlen(nm); k++) {
            guest::StoreU8(h.base, record + k, uint8_t(nm[k]));
          }
          Put(h.base, record + 92, parents[n]);
          Put(h.base, record + 132, types[n]);
        }
        for (uint32_t at = kSources; at < kTail; at += 4) Put(h.base, file + at, SmallFloat(r));
        Put(h.base, car + 3744, file);
        // The XPR2: set a's in pages (freed), set b's in the file block.
        const uint32_t names_at = 4 + 16 * records;
        uint32_t header_bytes = names_at;
        for (const auto& n : names) header_bytes += uint32_t(n.size()) + 1;
        header_bytes = (header_bytes + 3) & ~3u;
        const uint32_t data_bytes = 64;
        const uint32_t xpr_bytes = 12 + header_bytes + data_bytes;
        const uint32_t xpr_file = a ? memory::AllocPages(xpr_bytes, 4096) : file_block + 2560;
        RandomBytes(h.base, xpr_file, xpr_bytes & ~3u, r);
        Put(h.base, xpr_file + 0, 0x58505232);
        Put(h.base, xpr_file + 4, header_bytes);
        Put(h.base, xpr_file + 8, data_bytes);
        Put(h.base, xpr_file + 12, records);
        uint32_t name_at = names_at;
        for (uint32_t i = 0; i < records; i++) {
          const uint32_t record = xpr_file + 16 + 16 * i;
          Put(h.base, record + 0, 0x56420000u | (guest::LoadU32(h.base, record) & 0xFFFF));
          Put(h.base, record + 12, name_at);
          for (uint32_t k = 0; k <= names[i].size(); k++) {
            guest::StoreU8(h.base, xpr_file + 12 + name_at + k,
                           k < names[i].size() ? uint8_t(names[i][k]) : 0);
          }
          name_at += uint32_t(names[i].size()) + 1;
        }
        for (uint32_t i = 0; i < 2; i++) {
          Put(h.base, car + 3968 + 24 * i, a && path == 1 + i ? xpr_file : 0);
        }
        // The plate's images.
        RandomBytes(h.base, set_block, 4096, r);
        for (int k = 0; k < 5; k++) {
          const uint32_t header = set + 3732 + 20 * kJ[k];
          guest::StoreU16(h.base, header + 14, uint16_t(w[k]));
          guest::StoreU16(h.base, header + 16, uint16_t(hh[k]));
          Put(h.base, set + 3656 + 4 * kJ[k], pixels[k]);
        }
        guest::StoreU32(h.base, cm::kSceneSet, set);
        PPCContext t = CallContext(h);
        t.r1.u64 &= ~0xFull;
        const uint32_t stack = t.r1.u32;
        const uint32_t frame = stack - cm::kFileLoadedFrameBytes;
        RandomBytes(h.base, frame - 1024, cm::kFileLoadedFrameBytes + 1024, r);
        t.r3.u64 = request;
        t.r4.u64 = a ? uint32_t(r.Next()) : xpr_file;
        t.r6.u64 = car;
        ITC_FLAG(native_car_models) = v == 1;
        (v == 0 ? (a ? __imp__sub_820D47A8 : __imp__sub_820D4F80)
                : (a ? ITC_CONTEXT_FN(NativeOnFileLoaded) : ITC_CONTEXT_FN(NativeOnFileLoadedB)))(t, h.base);
        ITC_FLAG(native_car_models) = true;
        // The allocations.
        const uint32_t texture_bytes = TextureBytes(h.base, cm::kSheetFormat, 300, 150);
        std::vector<Known> known;
        for (uint32_t k = 0; k < 4; k++) {
          known.push_back({guest::LoadU32(h.base, car + 6700 + 4 * k), k % 2 ? texture_bytes : 52});
        }
        for (uint32_t i = 0; i < 2; i++) {
          known.push_back({guest::LoadU32(h.base, car + 4000 + 24 * i), header_bytes});
          known.push_back({guest::LoadU32(h.base, car + 4008 + 24 * i), data_bytes});
        }
        const uint32_t sk = car + 3760;
        const std::vector<std::pair<uint32_t, uint32_t>> arrays = {
            {128, 20}, {136, 16 + 144 * nodes}, {132, 16 + 64 * nodes}, {144, 16 + 64 * bones},
            {176, 16 * nodes}};
        for (const auto& [offset, bytes] : arrays) {
          const uint32_t at = guest::LoadU32(h.base, sk + offset);
          const uint32_t header = offset == 128 || offset == 176 ? 0 : 16;
          known.push_back({at == 0 ? 0 : at - header, bytes});
        }
        known.push_back({frame, cm::kFileLoadedFrameBytes});
        known.push_back({xpr_file, xpr_bytes});
        known.push_back({file, 4096});
        // r3 isn't compared: the archive's finish, their only caller, doesn't
        // read it (the original leaves its last callee's).
        Addresses(out[v], h.base, car, kCarBytes, known);
        for (const auto& [offset, bytes] : arrays) {
          const uint32_t at = guest::LoadU32(h.base, sk + offset);
          const uint32_t header = offset == 128 || offset == 176 ? 0 : 16;
          if (at != 0) {
            Addresses(out[v], h.base, at - header, bytes, known);
            memory::crt::OperatorDeleteArray(at - header);
          }
        }
        for (uint32_t i = 0; i < 2; i++) {
          const uint32_t xpr = car + 4000 + 24 * i;
          if (path == 1 + i) {
            Addresses(out[v], h.base, guest::LoadU32(h.base, xpr + 0), header_bytes, known);
            out[v].Bytes(Read(h.base, guest::LoadU32(h.base, xpr + 8), data_bytes));
            FreeXprBlocks(h.base, xpr);
          }
        }
        if (path == 1) {
          for (uint32_t k = 0; k < 4; k += 2) {
            const uint32_t header = guest::LoadU32(h.base, car + 6700 + 4 * k);
            const uint32_t data = guest::LoadU32(h.base, car + 6704 + 4 * k);
            Addresses(out[v], h.base, header, 52, known);
            out[v].Bytes(Read(h.base, data, texture_bytes));
            memory::FreePages(header);
            memory::FreePhysical(data);
          }
        }
        Addresses(out[v], h.base, frame + 80, cm::kFileLoadedFrameBytes - 80 - 136, known);
        const bool alive = a && memory::IsPages(xpr_file);
        out[v].Word(alive);
        if (alive) memory::FreePages(xpr_file);
      }
      for (int k = 0; k < 5; k++) {
        if (pixels[k] != 0) memory::Free(pixels[k]);
      }
      results.Check(out[0], out[1], fmt::format("case {} (path {})", c, path));
    }
    results.Report();
  }
  memory::Free(car_block);
  memory::Free(file_block);
  memory::Free(set_block);
  guest::StoreU32(h.base, cm::kSceneSet, saved_scene);
}

// The decals' TGA header's clear: a header anywhere in the block.
void TgaHeaderClears(Context& h, uint32_t block) {
  Results results("TgaHeader::Clear (sub_820EEBC0)");
  for (int c = 0; c < 16; c++) {
    Case(
        h, results, block, h.random.Next(),
        [&](int, PPCContext& t, Random& r) { t.r3.u64 = block + r.Below(0x200); }, nullptr,
        __imp__sub_820EEBC0, ITC_CONTEXT_FN(hooks::CarModelsTgaHeaderClear), fmt::format("case {}", c));
  }
  results.Report();
}

// TGA::CreateImage: a file (the layer's pages, as the archive's loads give
// them) of an uncompressed 24- or 32-bit image, its header's other bytes and
// its pixels random; sizes 0 to 128 mostly, a 1,024 x 1,024 layer of each
// depth and decal sizes (256 and 512). The header out, the buffer's word
// and the pixels' word apart in the block's first 256 bytes. The
// recompiled side with --native_car_models off. The block (the words as
// allocations), r3, the ARGB pixels, whether they're still pages, whether
// the file is, and the frame's +80 to +160 (the reader; the addresses as
// allocations, with the frame's own).
void TgaCreateImages(Context& h, uint32_t block) {
  namespace cm = car_models;
  Results results("TGA::CreateImage (sub_820ED020)");
  for (int c = 0; c < 40; c++) {
    const uint64_t seed = h.random.Next();
    const uint32_t bits = c % 2 == 0 ? 32 : 24;
    uint32_t width = 1 + h.random.Below(64), height = 1 + h.random.Below(64);
    if (c < 2) {
      width = height = 1024;
    } else if (c < 6) {
      width = c < 4 ? 256 : 512;
      height = h.random.Below(2) ? width : width / 2;
    } else if (c == 6) {
      width = 0;
    } else if (c == 7) {
      height = 0;
    } else if (c % 5 == 0) {
      width = 1 + h.random.Below(128);
      height = 1 + h.random.Below(128);
    }
    const uint32_t size = 18 + width * height * (bits / 8);
    const uint32_t buffer = memory::AllocPages(size, 4096);
    {
      Random r(seed ^ 0x5447);
      RandomBytes(h.base, buffer, (size + 3) & ~3u, r);
    }
    guest::StoreU8(h.base, buffer + 2, 2);
    guest::StoreU8(h.base, buffer + 12, uint8_t(width));
    guest::StoreU8(h.base, buffer + 13, uint8_t(width >> 8));
    guest::StoreU8(h.base, buffer + 14, uint8_t(height));
    guest::StoreU8(h.base, buffer + 15, uint8_t(height >> 8));
    guest::StoreU8(h.base, buffer + 16, uint8_t(bits));
    const uint32_t header_out = block + 128 + h.random.Below(128 - 20);
    const uint32_t buffer_at = block + 4 * h.random.Below(32);
    uint32_t pixels_out = block + 4 * h.random.Below(32);
    while (pixels_out == buffer_at) {
      pixels_out = block + 4 * h.random.Below(32);
    }
    Outputs out[2];
    for (int v = 0; v < 2; v++) {
      Random r(seed);
      RandomBytes(h.base, block, kBlockBytes, r);
      PPCContext t = CallContext(h);
      const uint32_t frame = t.r1.u32 - cm::kTgaCreateImageFrameBytes;
      RandomBytes(h.base, frame, cm::kTgaCreateImageFrameBytes, r);
      Put(h.base, buffer_at, buffer);
      t.r3.u64 = header_out;
      t.r4.u64 = size;
      t.r5.u64 = buffer_at;
      t.r6.u64 = pixels_out;
      ITC_FLAG(native_car_models) = v == 1;
      (v == 0 ? __imp__sub_820ED020 : ITC_CONTEXT_FN(hooks::CarModelsTgaCreateImage))(t, h.base);
      ITC_FLAG(native_car_models) = true;
      const uint32_t pixels = guest::LoadU32(h.base, pixels_out);
      const uint32_t bytes = width * height * 4;
      const std::vector<Known> known = {{pixels, bytes ? bytes : 1}, {buffer, size},
                                        {frame, cm::kTgaCreateImageFrameBytes}};
      out[v].Word(t.r3.u32);
      out[v].Word(uint32_t(t.r3.u64 >> 32));
      Addresses(out[v], h.base, block, 256, known);
      out[v].Bytes(Read(h.base, block + 256, kBlockBytes - 256));
      if (bytes != 0) {
        out[v].Bytes(Read(h.base, pixels, bytes));
      }
      Addresses(out[v], h.base, frame + 80, 80, known);
      const bool alive = pixels != 0 && memory::IsPages(pixels);
      out[v].Word(alive);
      out[v].Word(memory::IsPages(buffer));
      if (alive) {
        memory::FreePages(pixels);
      }
    }
    memory::FreePages(buffer);
    results.Check(out[0], out[1], fmt::format("case {}: {} bits, {} x {}", c, bits, width,
                                              height));
  }
  results.Report();
}

// The decals' rasterizer (car_models/raster.h). Its inner functions have no
// adapters (only their native callers reach them): their register steps are
// here. Each group's recompiled side runs with --native_car_models off.
void NativeSampleTexel(PPCContext& ctx, uint8_t* base) {
  ctx.fpscr.disableFlushMode();
  ctx.r3.u64 =
      car_models::SampleTexel(base, ctx.r3.u32, ctx.f1.f64, ctx.f2.f64, ctx.r1.u32 - 80);
}
void NativeBlendPixel(PPCContext& ctx, uint8_t* base) {
  ctx.fpscr.disableFlushMode();
  car_models::BlendPixel(base, ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, ctx.r6.s32, ctx.r7.s32,
                         ctx.r8.u32, ctx.r1.u32);
}
void NativeDrawSpan(PPCContext& ctx, uint8_t* base) {
  ctx.fpscr.disableFlushMode();
  car_models::DrawSpan(base, ctx.r3.u32, ctx.r4.u32, ctx.r5.s32, ctx.r6.s32, ctx.r7.s32,
                       ctx.r8.u32, ctx.r9.u32, ctx.r10.u32, ctx.r1.u32);
}
void NativeDrawTriangle(PPCContext& ctx, uint8_t* base) {
  ctx.fpscr.disableFlushMode();
  car_models::DrawTriangle(base, ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, ctx.r6.u32, ctx.r7.u32,
                           ctx.r8.u32, ctx.r1.u32);
}
void NativeDecalCorner(PPCContext& ctx, uint8_t* base) {
  ctx.fpscr.disableFlushMode();
  car_models::DecalCorner(base, ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, ctx.r6.u32, ctx.r8.u32,
                          ctx.f1.f64);
}

// A float for a texel or a position: mostly within `range`; `odd` ones out
// of it. Texels (kind 0) also get NaNs, -infinity and negatives (they clamp
// to the image; +infinity would read past it, as the original would);
// positions (kind 1) only finite values a little out (an infinite or NaN row
// would make the triangle's row loops run 2^31 times, in both); anything
// (kind 2) any value.
float RasterFloat(Random& r, float range, bool odd, int kind = 0) {
  if (odd) {
    switch (kind == 1 ? 3 + r.Below(5) : r.Below(8)) {
      case 0:
        return std::numeric_limits<float>::quiet_NaN();
      case 1:
        return -std::numeric_limits<float>::infinity();
      case 2:
        return kind == 2 ? std::numeric_limits<float>::infinity() : range + 5.5f;
      case 3:
        return -float(r.Below(1u << 10)) / 7.0f;
      case 4:
        return kind == 2 ? 3.0e9f : range * 3;
      default:
        return range * 2 * float(r.Below(1u << 20)) / float(1u << 20) - range / 2;
    }
  }
  return range * float(r.Below(1u << 20)) / float(1u << 20);
}

void PutFloat(uint8_t* base, uint32_t address, float value) {
  guest::StoreFloat(base, address, value);
}

// The small rasterizer cases' layout in the block: the image (16 bytes),
// the region (12), the canvas word, the texel's floats, the vertices, the
// image's pixels and the canvas's.
constexpr uint32_t kImage = 0, kRegion = 16, kCanvas = 32, kUv = 48, kVertices = 64;
constexpr uint32_t kImagePixels = 0x400, kCanvasPixels = 0x1000;

struct RasterSizes {
  uint32_t image_w, image_h, image_pitch;
  uint32_t canvas_w, canvas_h, canvas_pitch;
};

RasterSizes MakeRasterSizes(Random& r) {
  RasterSizes z;
  z.image_w = 1 + r.Below(12);
  z.image_h = 1 + r.Below(12);
  z.image_pitch = 4 * (z.image_w + r.Below(4));
  z.canvas_w = 1 + r.Below(24);
  z.canvas_h = 1 + r.Below(24);
  z.canvas_pitch = 4 * (z.canvas_w + r.Below(8));
  return z;
}

// The structures written over the block's random bytes. Pixels: random,
// with alphas of 0, 255 and others.
void PutRaster(uint8_t* base, uint32_t block, const RasterSizes& z, Random& r) {
  Put(base, block + kImage + 0, block + kImagePixels);
  Put(base, block + kImage + 4, z.image_w);
  Put(base, block + kImage + 8, z.image_h);
  Put(base, block + kImage + 12, z.image_pitch);
  Put(base, block + kRegion + 0, z.canvas_w);
  Put(base, block + kRegion + 4, z.canvas_h);
  Put(base, block + kRegion + 8, z.canvas_pitch);
  Put(base, block + kCanvas, block + kCanvasPixels);
  for (uint32_t i = 0; i < z.image_pitch * z.image_h; i += 4) {
    uint32_t pixel = uint32_t(r.Next());
    switch (r.Below(4)) {
      case 0:
        pixel &= 0x00FFFFFF;
        break;
      case 1:
        pixel |= 0xFF000000;
        break;
      default:
        break;
    }
    Put(base, block + kImagePixels + i, pixel);
  }
}

void TexelCases(Context& h, uint32_t block) {
  Results results("SoftRaster::SampleTexel (sub_820ED2A0)");
  for (int c = 0; c < 400; c++) {
    const uint64_t seed = h.random.Next();
    Outputs out[2];
    for (int v = 0; v < 2; v++) {
      Random r(seed);
      RandomBytes(h.base, block, kBlockBytes, r);
      const RasterSizes z = MakeRasterSizes(r);
      PutRaster(h.base, block, z, r);
      PPCContext t = CallContext(h);
      RandomBytes(h.base, t.r1.u32 - 80, 16, r);
      t.r3.u64 = block + kImage;
      t.f1.f64 = double(RasterFloat(r, float(z.image_w), c % 4 == 3));
      t.f2.f64 = double(RasterFloat(r, float(z.image_h), c % 4 == 3));
      ITC_FLAG(native_car_models) = v == 1;
      (v == 0 ? __imp__sub_820ED2A0 : ITC_CONTEXT_FN(NativeSampleTexel))(t, h.base);
      ITC_FLAG(native_car_models) = true;
      out[v].Word(t.r3.u32);
      out[v].Bytes(Read(h.base, t.r1.u32 - 80, 16));
    }
    results.Check(out[0], out[1], fmt::format("case {}", c));
  }
  results.Report();
}

void BlendCases(Context& h, uint32_t block) {
  Results results("SoftRaster::BlendPixel (sub_820ED498)");
  for (int c = 0; c < 200; c++) {
    const uint64_t seed = h.random.Next();
    Outputs out[2];
    for (int v = 0; v < 2; v++) {
      Random r(seed);
      RandomBytes(h.base, block, kBlockBytes, r);
      const RasterSizes z = MakeRasterSizes(r);
      PutRaster(h.base, block, z, r);
      PPCContext t = CallContext(h);
      const uint32_t frame = t.r1.u32 - car_models::kBlendPixelFrameBytes;
      RandomBytes(h.base, frame - 80, 16, r);
      PutFloat(h.base, block + kUv, RasterFloat(r, float(z.image_w), c % 8 == 7));
      PutFloat(h.base, block + kUv + 4, RasterFloat(r, float(z.image_h), c % 8 == 7));
      t.r3.u64 = block + kImage;
      t.r4.u64 = block + kCanvas;
      t.r5.u64 = block + kRegion;
      t.r6.u64 = r.Below(z.canvas_w);
      t.r7.u64 = r.Below(z.canvas_h);
      t.r8.u64 = block + kUv;
      ITC_FLAG(native_car_models) = v == 1;
      (v == 0 ? __imp__sub_820ED498 : ITC_CONTEXT_FN(NativeBlendPixel))(t, h.base);
      ITC_FLAG(native_car_models) = true;
      out[v].Bytes(Read(h.base, block, kBlockBytes));
      out[v].Bytes(Read(h.base, frame - 80, 16));
    }
    results.Check(out[0], out[1], fmt::format("case {}", c));
  }
  results.Report();
}

void SpanCases(Context& h, uint32_t block) {
  namespace cm = car_models;
  Results results("SoftRaster::DrawSpan (sub_820EDE00)");
  for (int c = 0; c < 300; c++) {
    const uint64_t seed = h.random.Next();
    Outputs out[2];
    for (int v = 0; v < 2; v++) {
      Random r(seed);
      RandomBytes(h.base, block, kBlockBytes, r);
      const RasterSizes z = MakeRasterSizes(r);
      PutRaster(h.base, block, z, r);
      PPCContext t = CallContext(h);
      const uint32_t frame = t.r1.u32 - cm::kDrawSpanFrameBytes;
      const uint32_t low = frame - cm::kBlendPixelFrameBytes - 80;
      RandomBytes(h.base, low, t.r1.u32 + 96 - low, r);
      const bool odd = c % 8 == 7;
      for (uint32_t end = 0; end < 2; end++) {
        PutFloat(h.base, block + kVertices + 16 * end, RasterFloat(r, float(z.image_w), odd));
        PutFloat(h.base, block + kVertices + 16 * end + 4,
                 RasterFloat(r, float(z.image_h), odd));
      }
      Put(h.base, t.r1.u32 + 84, r.Below(2) ? 0x80000000u : 0);
      t.r3.u64 = block + kCanvas;
      t.r4.u64 = block + kRegion;
      t.r5.u64 = uint32_t(int32_t(r.Below(z.canvas_w + 16)) - 8);
      t.r6.u64 = uint32_t(int32_t(r.Below(z.canvas_w + 16)) - 8);
      t.r7.u64 = uint32_t(int32_t(r.Below(z.canvas_h + 4)) - 2);
      t.r8.u64 = block + kVertices;
      t.r9.u64 = block + kVertices + 16;
      t.r10.u64 = block + kImage;
      ITC_FLAG(native_car_models) = v == 1;
      (v == 0 ? __imp__sub_820EDE00 : ITC_CONTEXT_FN(NativeDrawSpan))(t, h.base);
      ITC_FLAG(native_car_models) = true;
      out[v].Bytes(Read(h.base, block, kBlockBytes));
      out[v].Bytes(Read(h.base, frame + 80, 64));
      out[v].Bytes(Read(h.base, low, 16));
    }
    results.Check(out[0], out[1], fmt::format("case {}", c));
  }
  results.Report();
}

void TriangleCases(Context& h, uint32_t block) {
  namespace cm = car_models;
  Results results("SoftRaster::DrawTriangle (sub_820EE0C8)");
  for (int c = 0; c < 300; c++) {
    const uint64_t seed = h.random.Next();
    Outputs out[2];
    for (int v = 0; v < 2; v++) {
      Random r(seed);
      RandomBytes(h.base, block, kBlockBytes, r);
      const RasterSizes z = MakeRasterSizes(r);
      PutRaster(h.base, block, z, r);
      PPCContext t = CallContext(h);
      const uint32_t frame = t.r1.u32 - cm::kDrawTriangleFrameBytes;
      const uint32_t span = frame - cm::kDrawSpanFrameBytes;
      const uint32_t low = span - cm::kBlendPixelFrameBytes - 80;
      RandomBytes(h.base, low, t.r1.u32 - low, r);
      const bool odd = c % 16 == 15;
      for (uint32_t i = 0; i < 3; i++) {
        const uint32_t p = block + kVertices + 16 * i, uv = block + kVertices + 48 + 16 * i;
        PutFloat(h.base, p, RasterFloat(r, float(z.canvas_w + 8), odd, 1) - 4);
        PutFloat(h.base, p + 4, RasterFloat(r, float(z.canvas_h + 8), odd, 1) - 4);
        PutFloat(h.base, uv, RasterFloat(r, float(z.image_w), false));
        PutFloat(h.base, uv + 4, RasterFloat(r, float(z.image_h), false));
      }
      t.r3.u64 = block + kCanvas;
      t.r4.u64 = block + kRegion;
      t.r5.u64 = block + kVertices;
      t.r6.u64 = block + kVertices + 48;
      t.r7.u64 = block + kImage;
      t.r8.u64 = r.Below(2) ? uint32_t(r.Next()) : 0;
      ITC_FLAG(native_car_models) = v == 1;
      (v == 0 ? __imp__sub_820EE0C8 : ITC_CONTEXT_FN(NativeDrawTriangle))(t, h.base);
      ITC_FLAG(native_car_models) = true;
      out[v].Bytes(Read(h.base, block, kBlockBytes));
      out[v].Bytes(Read(h.base, frame + 84, 240 - 84));
      out[v].Bytes(Read(h.base, span + 80, 64));
      out[v].Bytes(Read(h.base, low, 16));
    }
    results.Check(out[0], out[1], fmt::format("case {}", c));
  }
  results.Report();
}

void CornerCases(Context& h, uint32_t block) {
  Results results("Vinyl::DecalCorner (sub_820ED1E8)");
  for (int c = 0; c < 200; c++) {
    const uint64_t seed = h.random.Next();
    Outputs out[2];
    for (int v = 0; v < 2; v++) {
      Random r(seed);
      RandomBytes(h.base, block, 256, r);
      PPCContext t = CallContext(h);
      const bool odd = c % 8 == 7;
      for (uint32_t i = 0; i < 8; i++) {
        PutFloat(h.base, block + 4 * i, RasterFloat(r, 512.0f, odd, 2));
      }
      const bool same = r.Below(2) != 0;
      t.r3.u64 = same ? block : block + 64;
      t.r4.u64 = block;
      t.r5.u64 = block + 8;
      t.r6.u64 = block + 16;
      t.r8.u64 = block + 24;
      t.f1.f64 = double(odd ? RasterFloat(r, 7.0f, true, 2) : RasterFloat(r, 12.0f, false) - 6);
      ITC_FLAG(native_car_models) = v == 1;
      (v == 0 ? __imp__sub_820ED1E8 : ITC_CONTEXT_FN(NativeDecalCorner))(t, h.base);
      ITC_FLAG(native_car_models) = true;
      out[v].Floats(h.base, block, 2);
      out[v].Floats(h.base, block + 64, 2);
      out[v].Bytes(Read(h.base, block + 8, 56));
    }
    results.Check(out[0], out[1], fmt::format("case {}", c));
  }
  results.Report();
}

// Vinyl::DrawDecal: decals as the game's (an image of 16 to 256 pixels a
// side, now and then 512 and the 1,024 x 1,024 layer over the whole sheet,
// region 9, as the game's, random ARGB with clear and opaque pixels) into a
// 1,024 x 1,024 sheet of random pixels: a region 0 to 9, mirrored or not, a scale from 0.25 to 2.25, an offset
// around the region, a rotation (now and then far out). The recompiled side
// with --native_car_models off. The whole sheet, r3, the caller's frame
// (+32 to +144: the registers spilled), the frame's +80 to +272 and the
// frames under it (the triangle's +84 to +240, the span's +80 to +144, the
// texel's words).
void DecalCases(Context& h) {
  namespace cm = car_models;
  Results results("Vinyl::DrawDecal (sub_820EE638)");
  const uint32_t sheet_width = guest::LoadU32(h.base, cm::kVinylSheetWidth);
  const uint32_t sheet_bytes = sheet_width * sheet_width * 4;
  const uint32_t sheet = memory::AllocPages(sheet_bytes, 4096);
  const uint32_t image = memory::AllocPages(1024 * 1024 * 4, 4096);
  for (int c = 0; c < 32; c++) {
    const uint64_t seed = h.random.Next();
    uint32_t w = 16 + h.random.Below(241), hh = 16 + h.random.Below(241);
    if (c == 0) {
      w = hh = 1024;
    } else if (c < 4) {
      w = 512;
      hh = c == 1 ? 512 : 256;
    }
    const uint32_t region = c == 0 ? 9 : h.random.Below(10);
    Outputs out[2];
    for (int v = 0; v < 2; v++) {
      Random r(seed);
      for (uint32_t i = 0; i < sheet_bytes; i += 4) {
        Put(h.base, sheet + i, uint32_t(r.Next()));
      }
      for (uint32_t i = 0; i < w * hh * 4; i += 4) {
        uint32_t pixel = uint32_t(r.Next());
        pixel = r.Below(3) == 0 ? pixel & 0x00FFFFFF : r.Below(2) ? pixel | 0xFF000000 : pixel;
        Put(h.base, image + i, pixel);
      }
      PPCContext t = CallContext(h);
      const uint32_t s = t.r1.u32;
      const uint32_t frame = s - cm::kDrawDecalFrameBytes;
      const uint32_t triangle = frame - cm::kDrawTriangleFrameBytes;
      const uint32_t span = triangle - cm::kDrawSpanFrameBytes;
      const uint32_t low = span - cm::kBlendPixelFrameBytes - 80;
      RandomBytes(h.base, low, s + 160 - low, r);
      // The caller's frame: the scale, the pixels and the sheet.
      const float scale = c == 0 ? 1.0f : 0.25f + float(r.Below(1000)) / 500.0f;
      PutFloat(h.base, s + 96, scale);
      PutFloat(h.base, s + 100, r.Below(4) == 0 ? scale * 0.5f : scale);
      Put(h.base, s + 116, image);
      Put(h.base, s + 124, 0);
      Put(h.base, s + 132, sheet);
      // The TGA header's 20 bytes: the width and height at +14 and +16
      // (big-endian u16s, as the reader leaves them).
      uint8_t header[24] = {};
      for (uint32_t i = 0; i < 20; i++) {
        header[i] = uint8_t(r.Next());
      }
      header[14] = uint8_t(w >> 8);
      header[15] = uint8_t(w);
      header[16] = uint8_t(hh >> 8);
      header[17] = uint8_t(hh);
      auto word64 = [&](uint32_t at) {
        uint64_t value = 0;
        for (uint32_t i = 0; i < 8; i++) {
          value = value << 8 | header[at + i];
        }
        return value;
      };
      t.r3.u64 = region;
      t.r4.u64 = r.Below(2) ? 1 + r.Below(4) : 0;
      t.r5.u64 = word64(0);
      t.r6.u64 = word64(8);
      t.r7.u64 = word64(16) & 0xFFFFFFFF00000000ull;
      const float offset_x = c == 0 ? 0.0f : float(int32_t(r.Below(600)) - 300);
      const float offset_y = c == 0 ? 0.0f : float(int32_t(r.Below(600)) - 300);
      t.r8.u64 = uint64_t(std::bit_cast<uint32_t>(offset_x)) << 32 |
                 std::bit_cast<uint32_t>(offset_y);
      t.r9.u64 = r.Next();
      t.f1.f64 = c == 0 ? 0.0 : double(float(int32_t(r.Below(2000)) - 1000) / 100.0f);
      if (c % 8 == 7) {
        t.f1.f64 = double(float(int32_t(r.Below(2000000)) - 1000000));
      }
      ITC_FLAG(native_car_models) = v == 1;
      (v == 0 ? __imp__sub_820EE638 : ITC_CONTEXT_FN(hooks::CarModelsDrawDecal))(t, h.base);
      ITC_FLAG(native_car_models) = true;
      out[v].Word(t.r3.u32);
      out[v].Bytes(Read(h.base, sheet, sheet_bytes));
      out[v].Bytes(Read(h.base, s + 32, 112));
      out[v].Bytes(Read(h.base, frame + 80, 272 - 80));
      out[v].Bytes(Read(h.base, triangle + 84, 240 - 84));
      out[v].Bytes(Read(h.base, span + 80, 64));
      out[v].Bytes(Read(h.base, low, 16));
    }
    results.Check(out[0], out[1], fmt::format("case {}: region {}, {} x {}", c, region, w, hh));
  }
  memory::FreePages(sheet);
  memory::FreePages(image);
  results.Report();
}

// A TGA file as the archive gives it (the layer's pages): uncompressed 24-
// or 32-bit, `w` x `h`, its other header bytes and pixels random (alphas 0,
// 255 and others).
uint32_t MakeTga(uint8_t* base, uint32_t w, uint32_t hh, uint32_t bits, Random& r,
                 uint32_t* size) {
  *size = 18 + w * hh * (bits / 8);
  const uint32_t buffer = memory::AllocPages(*size, 4096);
  RandomBytes(base, buffer, (*size + 3) & ~3u, r);
  guest::StoreU8(base, buffer + 2, 2);
  guest::StoreU8(base, buffer + 12, uint8_t(w));
  guest::StoreU8(base, buffer + 13, uint8_t(w >> 8));
  guest::StoreU8(base, buffer + 14, uint8_t(hh));
  guest::StoreU8(base, buffer + 15, uint8_t(hh >> 8));
  guest::StoreU8(base, buffer + 16, uint8_t(bits));
  if (bits == 32) {
    for (uint32_t i = 0; i < w * hh; i++) {
      const uint32_t at = buffer + 18 + 4 * i + 3;
      const uint32_t pick = r.Below(4);
      guest::StoreU8(base, at, pick == 0 ? 0 : pick == 1 ? 255 : guest::LoadU8(base, at));
    }
  }
  return buffer;
}

// CarModel::OnDecalLoaded: a car model's slots and records as the game
// leaves them (car_models/decals.h): layers and stickers arrived (state 3)
// or not (0, 1, 2), each arrived one with its TGA (16 to 96 pixels a side,
// now and then the 1,024 x 1,024 layer), the request's slot asked (1) or
// loading (2), records with regions 0 to 8, mirrors, offsets, scales and
// rotations; a second half slot loading now and then (no compression then),
// else the sheet compressed (a few cases: the recompiled side's compression
// is slow). The sheet (Texture::Create's plain C++) of random pixels. The
// recompiled side with --native_car_models and --native_texture_compression
// off. The car model's 8 KB (its words holding a side's allocations as
// which allocation), r3, the sheet's pixels or, compressed, the new
// texture's header and data, whether each file and the sheet are still
// pages, and DrawDecals' frame (+96 to +272; the pixels' words, freed, as
// whether set). The TGA headers' +3 and +9 in the frame are in a group of
// their own, expected to differ: the reader never writes them, so they're
// whatever the stack held there, and the original callees before them
// (Vinyl::DrawDecal's, the previous decal's) saved their registers over
// that stack, which their plain C++ doesn't (the stack leftovers of
// docs/archived_docs/loops/expected-differences.md). Nothing reads them: DrawDecal reads
// only the header's width and height.
void DecalLoadCases(Context& h) {
  namespace cm = car_models;
  namespace tc = texture_compression;
  Results results("CarModel::OnDecalLoaded (sub_820D5750)");
  constexpr uint32_t kCarBytes = 8192;
  const uint32_t allocation = memory::Alloc(kCarBytes + 16, 0);
  const uint32_t car = (allocation + 15) & ~15u;
  const uint32_t sheet_width = guest::LoadU32(h.base, cm::kVinylSheetWidth);
  const uint32_t sheet_bytes = TextureBytes(h.base, cm::kSheetFormat, sheet_width, sheet_width);
  const uint32_t vinyl_bytes = TextureBytes(h.base, cm::kVinylFormat, sheet_width, sheet_width);
  const uint32_t saved_alpha = guest::LoadU32(h.base, tc::kAlphaReference);
  const uint32_t saved_premultiplied = guest::LoadU32(h.base, tc::kPremultiplied);
  Results expected("CarModel::OnDecalLoaded (sub_820D5750), the TGA headers' unwritten bytes "
                   "(expected to differ)");
  // The frame's words holding a header's +3 and +9 (the copy at +192 and
  // the second at +224), and those bytes' masks.
  static constexpr std::pair<uint32_t, uint32_t> kHeaderLeftovers[] = {
      {192, 0x000000FFu}, {200, 0x00FF0000u}, {224, 0x000000FFu}, {232, 0x00FF0000u}};
  int compressed_cases = 0;
  for (int c = 0; c < 16; c++) {
    const uint64_t seed = h.random.Next();
    const bool compress = c % 6 == 1;
    Outputs out[2], leftovers[2];
    for (int v = 0; v < 2; v++) {
      Random r(seed);
      RandomBytes(h.base, car, kCarBytes, r);
      PPCContext t = CallContext(h);
      const uint32_t s = t.r1.u32;
      const uint32_t frame = s - cm::kOnDecalLoadedFrameBytes - cm::kDrawDecalsFrameBytes;
      RandomBytes(h.base, frame - 1024, s + 64 - (frame - 1024), r);
      std::vector<Known> known;
      std::vector<uint32_t> files;
      // The sheet.
      cm::TextureCreate(h.base, cm::kSheetFormat, sheet_width, sheet_width,
                        car + cm::kSheetHeader, car + cm::kSheetData, frame);
      const uint32_t sheet = guest::LoadU32(h.base, car + cm::kSheetHeader);
      const uint32_t sheet_data = guest::LoadU32(h.base, car + cm::kSheetData);
      for (uint32_t i = 0; i < sheet_bytes; i += 4) {
        Put(h.base, sheet_data + i, uint32_t(r.Next()));
      }
      known.push_back({sheet, 52});
      known.push_back({sheet_data, sheet_bytes});
      known.push_back({sheet_data - 0x40000000u, sheet_bytes});
      Put(h.base, car + 216, r.Below(9));
      // The records: offsets, a rotation, a scale; the stickers' region and
      // mirror.
      auto record = [&](uint32_t at, bool sticker) {
        PutFloat(h.base, at + (sticker ? 16 : 0), float(int32_t(r.Below(400)) - 200));
        PutFloat(h.base, at + (sticker ? 20 : 4), float(int32_t(r.Below(400)) - 200));
        PutFloat(h.base, at + (sticker ? 32 : 16), float(int32_t(r.Below(700)) - 350) / 100.0f);
        const float scale = 0.5f + float(r.Below(100)) / 100.0f;
        PutFloat(h.base, at + (sticker ? 48 : 32), scale);
        PutFloat(h.base, at + (sticker ? 52 : 36), scale);
        if (sticker) {
          Put(h.base, at + 4, r.Below(3) == 0 ? 1 : 0);
          Put(h.base, at + 8, r.Below(9));
        }
      };
      for (uint32_t i = 0; i < 6; i++) {
        record(car + 224 + 64 * i, false);
      }
      static constexpr uint32_t kGroups[8] = {1360, 976, 1744, 2128, 3280, 2896, 2512, 592};
      for (uint32_t g = 0; g < 8; g++) {
        for (uint32_t k = 0; k < 6; k++) {
          record(car + kGroups[g] + 64 * k, true);
        }
      }
      // The slots.
      const uint32_t request = uint32_t(r.Next()) | 1;
      const uint32_t chosen = r.Below(4) == 0 ? r.Below(6) : 6 + r.Below(48);
      for (uint32_t n = 0; n < 54; n++) {
        const uint32_t slot =
            n < 6 ? car + cm::kLayerSlots + 48 * n : car + cm::kStickerSlots + 48 * (n - 6);
        Put(h.base, slot + 4, n == chosen ? request : uint32_t(r.Next()) & ~1u);
        Put(h.base, slot + 44, 0);
        const bool arrived = n == chosen || r.Below(6) == 0;
        // Compress cases leave no slot loading (state 2), so the call
        // reaches ClearCorner and the compress.
        Put(h.base, slot + 20,
            n == chosen ? 1 + r.Below(2) : arrived ? 3 : r.Below(compress ? 2 : 3));
        Put(h.base, slot + 12, 0);
        if (!arrived) {
          continue;
        }
        const bool layer = n < 6 && r.Below(8) == 0;
        uint32_t size = 0;
        const uint32_t w = layer ? 1024 : 16 + r.Below(81), hh = layer ? 1024 : 16 + r.Below(81);
        const uint32_t file = MakeTga(h.base, w, hh, r.Below(2) ? 32 : 24, r, &size);
        Put(h.base, slot + 8, size);
        Put(h.base, slot + 16, file);
        known.push_back({file, size});
        files.push_back(file);
      }
      if (!compress) {
        const uint32_t n = r.Below(54);
        const uint32_t slot =
            n < 6 ? car + cm::kLayerSlots + 48 * n : car + cm::kStickerSlots + 48 * (n - 6);
        Put(h.base, slot + 44, 2);
      }
      Put(h.base, car + 6692, uint32_t(r.Next()));
      Put(h.base, car + 6696, uint32_t(r.Next()));
      guest::StoreU32(h.base, tc::kAlphaReference, uint32_t(r.Next()));
      guest::StoreU32(h.base, tc::kPremultiplied, r.Below(2));
      t.r3.u64 = request;
      t.r6.u64 = car;
      ITC_FLAG(native_car_models) = v == 1;
      ITC_FLAG(native_texture_compression) = v == 1;
      (v == 0 ? __imp__sub_820D5750 : ITC_CONTEXT_FN(hooks::CarModelsOnDecalLoaded))(t, h.base);
      ITC_FLAG(native_car_models) = true;
      ITC_FLAG(native_texture_compression) = true;
      const uint32_t header = guest::LoadU32(h.base, car + cm::kSheetHeader);
      const uint32_t data = guest::LoadU32(h.base, car + cm::kSheetData);
      const bool compressed = header != sheet;
      compressed_cases += v == 1 && compressed;
      if (compressed) {
        known.push_back({header, 52});
        known.push_back({data, vinyl_bytes});
      }
      Address(out[v], t.r3.u32, known);
      out[v].Word(compressed);
      Addresses(out[v], h.base, car, kCarBytes, known);
      if (compressed) {
        Addresses(out[v], h.base, header, 52, known);
        out[v].Bytes(Read(h.base, data, vinyl_bytes));
      } else {
        out[v].Bytes(Read(h.base, sheet_data, sheet_bytes));
      }
      for (uint32_t file : files) {
        // The new sheet's header may take a freed file's pages.
        const bool alive = memory::IsPages(file) && !(compressed && file == header);
        out[v].Word(alive);
        if (alive) {
          memory::FreePages(file);
        }
      }
      out[v].Word(memory::IsPages(sheet));
      for (uint32_t at = 96; at < 272; at += 4) {
        uint32_t word = guest::LoadU32(h.base, frame + at);
        // The TGA headers' +3 and +9 (the reader never writes them: what
        // the stack held under TGA::CreateImage's frame, where the original
        // callees before it saved their registers), in their own group.
        for (const auto& [header, unwritten] : kHeaderLeftovers) {
          if (at == header) {
            leftovers[v].Word(word & unwritten);
            word &= ~unwritten;
          }
        }
        if (at == 116 || at == 144) {
          out[v].Word(word != 0);
        } else {
          Address(out[v], word, known);
        }
      }
      if (compressed) {
        memory::FreePages(header);
        memory::FreePhysical(data);
      } else {
        memory::FreePages(sheet);
        memory::FreePhysical(sheet_data);
      }
    }
    results.Check(out[0], out[1], fmt::format("case {}{}", c, compress ? " (compressed)" : ""));
    expected.Check(leftovers[0], leftovers[1], fmt::format("case {}", c));
  }
  guest::StoreU32(h.base, tc::kAlphaReference, saved_alpha);
  guest::StoreU32(h.base, tc::kPremultiplied, saved_premultiplied);
  memory::Free(allocation);
  ITC_LOG_INFO("harness: car_models: OnDecalLoaded compressed the sheet in {} of 16 cases",
               compressed_cases);
  results.Report();
  expected.Report();
}

void Rasterizer(Context& h, uint32_t block) {
  TexelCases(h, block);
  BlendCases(h, block);
  SpanCases(h, block);
  TriangleCases(h, block);
  CornerCases(h, block);
  if (hooks::NativeHeapActive()) {
    DecalCases(h);
  }
}

// A guest word put back when it goes out of scope (the scene's second set,
// pointed at the case's block).
class SavedWord {
 public:
  SavedWord(uint8_t* base, uint32_t address)
      : base_(base), address_(address), value_(guest::LoadU32(base, address)) {}
  ~SavedWord() { guest::StoreU32(base_, address_, value_); }
  SavedWord(const SavedWord&) = delete;
  SavedWord& operator=(const SavedWord&) = delete;

 private:
  uint8_t* base_;
  uint32_t address_;
  uint32_t value_;
};

// An asset id for the loads: the sets' own (a and b, both files, blocks 0 to
// 44), a decal's, or any below BUILD_CRS's first.
uint32_t LoadId(Random& r) {
  const uint32_t block = r.Below(45);
  switch (r.Below(6)) {
    case 0: return 893 + 226 * block;
    case 1: return 891 + 226 * block;
    case 2: return 11063 + 197 * block;
    case 3: return 11061 + 197 * block;
    case 4: return 163 + r.Below(400);
    default: return r.Below(23011);
  }
}

// Pages a load took (the layer's): compared as whether they're pages, then
// freed; other words exactly. Each word of `addresses` that held pages gets
// kMarker, and the recorded calls' destinations the same.
void TakePages(uint8_t* base, const std::vector<uint32_t>& addresses, const ArchiveLoads& loads,
               Outputs& out) {
  std::vector<uint32_t> freed;
  const auto pages = [&](uint32_t value) {
    return value != 0 && (memory::IsPages(value) ||
                          std::find(freed.begin(), freed.end(), value) != freed.end());
  };
  std::vector<uint32_t> calls = loads.calls();
  for (uint32_t address : addresses) {
    const uint32_t value = guest::LoadU32(base, address);
    if (pages(value)) {
      for (size_t k = 1; k < calls.size(); k += 6) {
        if (calls[k] == value) {
          calls[k] = kMarker;
        }
      }
      if (memory::IsPages(value)) {
        memory::FreePages(value);
        freed.push_back(value);
      }
      guest::StoreU32(base, address, kMarker);
    }
  }
  out.Word(uint32_t(calls.size()));
  for (uint32_t word : calls) {
    out.Word(word);
  }
}

std::vector<int64_t> Serials(Random& r) {
  std::vector<int64_t> serials;
  for (int i = 0; i < 2; i++) {
    serials.push_back(r.Below(8) == 0 ? -1 : int64_t(r.Below(0x7FFFFFFF)));
  }
  return serials;
}

void DecalRecords(uint8_t* base, uint32_t records, Random& r, bool none);

// The rims' and brakes' register steps (their adapters removed: their only
// caller, the wheels' set-up, is native): r3 = the wheels (left).
void NativeWheelsRims(PPCContext& ctx, uint8_t* base) { car_models::WheelsRims(base, ctx.r3.u32); }
void NativeWheelsBrakes(PPCContext& ctx, uint8_t* base) {
  car_models::WheelsBrakes(base, ctx.r3.u32);
}

// The wheels' fields the rims and brakes read: the car's block ([+24] +
// 32: -3 to 50, now and then any), the wheel numbers (+44, +60: -1 or 0 to
// 40), traffic (+28 = 3 now and then) with its wheel ([[+3264]]: 0 to 30).
// `fields` is where +28 to +63 go (the wheels, or the set-up copied there).
void WheelFields(uint8_t* base, uint32_t wheels, uint32_t fields, uint32_t car, uint32_t traffic,
                 Random& r) {
  Put(base, wheels + 24, car);
  Put(base, car + 32, r.Below(8) == 0 ? uint32_t(r.Next()) : uint32_t(int32_t(r.Below(54)) - 3));
  Put(base, fields + 0, r.Below(4) == 0 ? 3 : r.Below(5));
  Put(base, fields + 16, r.Below(2) ? 0xFFFFFFFFu : r.Below(41));
  Put(base, fields + 32, r.Below(2) ? 0xFFFFFFFFu : r.Below(41));
  Put(base, wheels + 3264, traffic);
  Put(base, traffic, r.Below(31));
}

// CarModel::LoadSetA and LoadSetB's register steps (their adapters removed:
// their only caller, LoadExterior, is native): r3 = the car model; r3 as
// the original leaves it.
void NativeLoadSetA(PPCContext& ctx, uint8_t* base) {
  ctx.r3.s64 = car_models::CarModelLoadSetA(base, ctx.r3.u32, hooks::NativeArchiveLoad(base));
}
void NativeLoadSetB(PPCContext& ctx, uint8_t* base) {
  ctx.r3.s64 = car_models::CarModelLoadSetB(base, ctx.r3.u32, ctx.r13.u32,
                                            hooks::NativeArchiveLoad(base));
}

// LoadSlot::LoadShared and Load, CarModel::LoadSetA and LoadSetB, with
// Archive::Load's calls recorded (answered with random serials, -1 now and
// then) and the scene's second set pointed at the block (its shared buffer
// and size random, the size now and then below or at the asset's).
void Loads(Context& h, uint32_t block) {
  SavedWord scene(h.base, car_models::kSceneSet);
  const uint32_t set = block + 0x2000 - car_models::kSharedBuffer;
  const auto run = [&](Results& results, int cases, GuestFunction recompiled,
                       GuestFunction native,
                       const std::function<void(PPCContext&, Random&)>& setup,
                       const std::vector<uint32_t>& page_words, const char* what,
                       const std::function<void(const PPCContext&, Outputs&)>& extra = nullptr) {
    for (int c = 0; c < cases; c++) {
      const uint64_t seed = h.random.Next();
      Outputs out[2];
      for (int v = 0; v < 2; v++) {
        Random r(seed);
        RandomBytes(h.base, block, kBlockBytes, r);
        guest::StoreU32(h.base, car_models::kSceneSet, set);
        PPCContext t = CallContext(h);
        setup(t, r);
        std::optional<ArchiveLoads> loads;
        loads.emplace(Serials(r));
        (v == 0 ? recompiled : native)(t, h.base);
        // r3 may be pages (LoadSetA's last AllocPages): compared as a marker.
        const uint32_t r3 = t.r3.u32;
        const bool r3_pages = r3 != 0 && memory::IsPages(r3);
        TakePages(h.base, page_words, *loads, out[v]);
        if (extra) {
          extra(t, out[v]);
        }
        out[v].Bytes(Read(h.base, block, kBlockBytes));
        out[v].Word(r3_pages ? kMarker : r3);
        out[v].Word(uint32_t(t.r3.u64 >> 32));
      }
      results.Check(out[0], out[1], fmt::format("{} case {}", what, c));
    }
  };
  const uint32_t slot = block + 0x40;
  const auto shared = [&](PPCContext& t, Random& r) {
    const uint32_t id = LoadId(r);
    const uint32_t size = archive::AssetSize(h.base, id);
    guest::StoreU32(h.base, set + car_models::kSharedBuffer, uint32_t(r.Next()));
    uint32_t capacity;
    switch (r.Below(4)) {
      case 0: capacity = size; break;
      case 1: capacity = size - 1; break;
      case 2: capacity = size + 1 + r.Below(0x10000); break;
      default: capacity = r.Below(2) ? 0x200000 : uint32_t(r.Next()); break;
    }
    guest::StoreU32(h.base, set + car_models::kSharedBufferSize, capacity);
    t.r3.u64 = slot;
    t.r4.u64 = id;
    t.r5.u64 = uint32_t(r.Next());
    t.r6.u64 = uint32_t(r.Next());
  };
  {
    Results results("LoadSlot::LoadShared (sub_820D0860)");
    run(results, 48, __imp__sub_820D0860, ITC_CONTEXT_FN(hooks::CarModelsLoadSlotLoadShared), shared, {},
        "shared");
    results.Report();
  }
  {
    Results results("CarModel::LoadDecals (sub_820D5B50)");
    run(results, 24, __imp__sub_820D5B50, ITC_CONTEXT_FN(NativeLoadDecals),
        [&](PPCContext& t, Random& r) {
          DecalRecords(h.base, block + 0x100 + 208, r, r.Below(5) == 0);
          guest::StoreU32(h.base, set + car_models::kSharedBufferSize,
                          r.Below(4) == 0 ? r.Below(0x10000) : 0x200000);
          t.r3.u64 = block + 0x100;
        },
        {}, "decals");
    results.Report();
  }
  {
    // A scene model with its car model at +24 (both in the block).
    Results results("CarModel::SetVinylTextures (sub_820D5F88)");
    run(results, 16, __imp__sub_820D5F88, ITC_CONTEXT_FN(hooks::CarModelsSetVinylTextures),
        [&](PPCContext& t, Random& r) {
          const uint32_t scene_model = block + 0x40 + 4 * r.Below(16);
          guest::StoreU32(h.base, scene_model + 24, block + 0x1000 + 4 * r.Below(256));
          t.r3.u64 = scene_model;
        },
        {}, "vinyl textures");
    results.Report();
  }
  {
    Results rims("Wheels::Rims (sub_820D8BA8)");
    Results brakes("Wheels::Brakes (sub_820D8C50)");
    for (int c = 0; c < 64; c++) {
      Case(
          h, c % 2 ? brakes : rims, block, h.random.Next(),
          [&](int, PPCContext& t, Random& r) {
            WheelFields(h.base, block, block + 28, block + 0x3E00, block + 0x3D00, r);
            t.r3.u64 = block;
          },
          nullptr, c % 2 ? __imp__sub_820D8C50 : __imp__sub_820D8BA8,
          c % 2 ? ITC_CONTEXT_FN(NativeWheelsBrakes) : ITC_CONTEXT_FN(NativeWheelsRims),
          fmt::format("case {}", c));
    }
    rims.Report();
    brakes.Report();
  }
  {
    // The set-up (random, the fields above and the tires' +144, +148 in it)
    // copied over the wheels; rims or brakes by [[+3268] + 8].
    Results results("Wheels::SetUp (sub_820D9110)");
    const uint32_t wheels = block + 0x100;
    const uint32_t setup = block + 0x3000;
    run(results, 32, __imp__sub_820D9110, ITC_CONTEXT_FN(hooks::CarModelsWheelsSetUp),
        [&](PPCContext& t, Random& r) {
          WheelFields(h.base, wheels, setup, block + 0x3E00, block + 0x3D00, r);
          Put(h.base, setup + 116, r.Below(2) ? 0 : r.Below(3));
          Put(h.base, setup + 120, r.Below(2) ? 0 : r.Below(3));
          Put(h.base, wheels + 3268, block + 0x3F00);
          Put(h.base, block + 0x3F08, r.Below(2) ? 0 : 1 + r.Below(3));
          guest::StoreU32(h.base, set + car_models::kSharedBufferSize,
                          r.Below(4) == 0 ? r.Below(0x10000) : 0x200000);
          t.r3.u64 = wheels;
          t.r4.u64 = setup;
        },
        {}, "wheels");
    results.Report();
  }
  if (!hooks::NativeHeapActive()) {
    ITC_LOG_WARN("harness: car_models: --native_heap is off: the loads' cases skipped");
    return;
  }
  {
    Results results("LoadSlot::Load (sub_820D07C8)");
    run(results, 32, __imp__sub_820D07C8, ITC_CONTEXT_FN(hooks::CarModelsLoadSlotLoad), shared, {slot + 16},
        "own");
    results.Report();
  }
  {
    // CarInterior::LoadSetCBody: the set-up (random, the five parts' numbers
    // small) copied over the object; the car's block 0 to 44, larger now and
    // then, and every fourth case one whose node file is empty (sprintf's
    // path; its text in the frame compared).
    uint32_t empty_block = 0;
    for (uint32_t b = 45; b < 4000 && empty_block == 0; b++) {
      if (archive::AssetSize(h.base, 19928 + 55 * b) == 0) {
        empty_block = b;
      }
    }
    if (empty_block == 0) {
      ITC_LOG_WARN("harness: car_models: no block with an empty node file: no sprintf cases");
    }
    Results results("CarInterior::LoadSetCBody (sub_820D67E8)");
    const uint32_t object = block + 0x100;
    const uint32_t setup = block + 0x3000;
    int c = 0;
    run(results, 32, __imp__sub_820D67E8, ITC_CONTEXT_FN(hooks::CarModelsCockpitLoadSetC),
        [&](PPCContext& t, Random& r) {
          Put(h.base, object + 24, block + 0x3E00);
          const bool empty = empty_block != 0 && (c++ / 2) % 4 == 3;
          Put(h.base, block + 0x3E20,
              empty ? empty_block : r.Below(6) == 0 ? 45 + r.Below(100) : r.Below(45));
          for (uint32_t i = 0; i < 5; i++) {
            Put(h.base, setup + 4 * i, r.Below(4));
          }
          guest::StoreU32(h.base, set + car_models::kSharedBufferSize,
                          r.Below(4) == 0 ? r.Below(0x10000) : 0x200000);
          RandomBytes(h.base, t.r1.u32 - 1152 + 80, 128, r);
          t.r3.u64 = object;
          t.r4.u64 = setup;
        },
        {object + 192}, "cockpit",
        [&](const PPCContext& t, Outputs& out) {
          out.Bytes(Read(h.base, t.r1.u32 - 1152 + 80, 128));
        });
    results.Report();
  }
  {
    // CarInterior::LoadParts: the three calls CarInterior::Load makes, and
    // random ones.
    static constexpr uint32_t kCalls[3][3] = {{891, 226, 219}, {11061, 197, 190}, {19926, 55, 49}};
    Results results("CarInterior::LoadParts (sub_820D7730)");
    const uint32_t object = block + 0x100;
    run(results, 24, __imp__sub_820D7730, ITC_CONTEXT_FN(NativeInteriorLoadParts),
        [&](PPCContext& t, Random& r) {
          Put(h.base, object + 24, block + 0x3E00);
          Put(h.base, block + 0x3E20,
              r.Below(6) == 0 ? uint32_t(r.Next()) : r.Below(45));
          const uint32_t k = r.Below(4);
          t.r3.u64 = object;
          t.r4.u64 = k < 3 ? kCalls[k][0] : r.Below(20000);
          t.r5.u64 = k < 3 ? kCalls[k][1] : uint32_t(r.Next());
          t.r6.u64 = k < 3 ? kCalls[k][2] : r.Below(300);
          guest::StoreU32(h.base, set + car_models::kSharedBufferSize,
                          r.Below(4) == 0 ? r.Below(0x10000) : 0x200000);
        },
        {}, "interior parts");
    results.Report();
  }
  {
    // CarInterior::Load: the model set 0, 1 or another, the cockpit flag
    // set or not; the accessories' set ([0x826C5510]) a stand-in in the
    // block whose slot +4 is sub_822A8C18 (r4, r5 stored at r3 + 60, + 64,
    // r3 left: the stand-in, whose +808 the set a calls clear).
    SavedWord accessories(h.base, scene_models::kAccessories);
    Results results("CarInterior::Load (sub_820D79B0)");
    const uint32_t object = block + 0x100;
    const uint32_t setup = block + 0x3000;
    const uint32_t stand_in = block + 0x3800;
    int c = 0;
    run(results, 32, __imp__sub_820D79B0, ITC_CONTEXT_FN(hooks::CarModelsInteriorLoad),
        [&](PPCContext& t, Random& r) {
          guest::StoreU32(h.base, scene_models::kAccessories, stand_in);
          Put(h.base, stand_in, block + 0x3C00);
          Put(h.base, block + 0x3C04, 0x822A8C18);
          Put(h.base, object + 24, block + 0x3E00);
          Put(h.base, block + 0x3E20,
              r.Below(6) == 0 ? uint32_t(r.Next()) : r.Below(45));
          Put(h.base, object + 3092, block + 0x3E40);
          const uint32_t k = (c++ / 2) % 4;  // the setup runs once a side
          Put(h.base, block + 0x3E48, k < 2 ? k : k == 2 ? 2 + r.Below(4) : uint32_t(r.Next()));
          if (r.Below(2) == 0) {
            Put(h.base, object + 3088, 0);
          }
          guest::StoreU32(h.base, set + car_models::kSharedBufferSize,
                          r.Below(4) == 0 ? r.Below(0x10000) : 0x200000);
          t.r3.u64 = object;
          t.r4.u64 = setup;
        },
        {}, "interior");
    results.Report();
  }
  const uint32_t car = block + 0x100;
  const auto car_model = [&](PPCContext& t, Random& r) {
    // Blocks 0 to 44 (the game's), now and then a larger one.
    guest::StoreU32(h.base, car + 32, r.Below(8) == 0 ? 45 + r.Below(200) : r.Below(45));
    guest::StoreU32(h.base, set + car_models::kSharedBuffer, uint32_t(r.Next()));
    t.r3.u64 = car;
  };
  {
    Results results("CarModel::LoadSetA (sub_820D59D8)");
    run(results, 24, __imp__sub_820D59D8, ITC_CONTEXT_FN(NativeLoadSetA), car_model,
        {car + 3744, car + 3968}, "set a");
    results.Report();
  }
  {
    Results results("CarModel::LoadSetB (sub_820D5AC0)");
    run(results, 24, __imp__sub_820D5AC0, ITC_CONTEXT_FN(NativeLoadSetB), car_model, {car + 3744},
        "set b");
    results.Report();
  }
}

// The team emblem: blocks around 18 to 44 and any; r3, and r11, r0, r12 and
// ctr as the jump table leaves them (the same values in before).
void TeamEmblems(Context& h) {
  Results results("TeamEmblem (sub_820D3CF8)");
  for (int c = 0; c < 96; c++) {
    const uint32_t block = c < 64 ? uint32_t(c - 10) : uint32_t(h.random.Next());
    Outputs out[2];
    for (int v = 0; v < 2; v++) {
      PPCContext t = CallContext(h);
      t.r0.u64 = t.r11.u64 = t.r12.u64 = t.ctr.u64 = 0xCDCDCDCDCDCDCDCDull;
      t.r3.u64 = 0x1234;
      t.r4.u64 = block;
      t.r5.u64 = 0x5678;
      (v == 0 ? __imp__sub_820D3CF8 : ITC_CONTEXT_FN(NativeTeamEmblem))(t, h.base);
      for (const uint64_t word : {t.r3.u64, t.r11.u64, t.r0.u64, t.r12.u64, t.ctr.u64}) {
        out[v].Word(uint32_t(word));
        out[v].Word(uint32_t(word >> 32));
      }
    }
    results.Check(out[0], out[1], fmt::format("block {}", int32_t(block)));
  }
  results.Report();
}

// A car model's decal records: each of the six layers and 48 stickers a
// negative index now and then (all of them in `none`), else a small one;
// the stickers' +8 now and then 9 (the index taken as it is).
void DecalRecords(uint8_t* base, uint32_t records, Random& r, bool none) {
  for (uint32_t i = 0; i < 6; i++) {
    Put(base, records + 64 * i,
        none || r.Below(3) == 0 ? uint32_t(-1 - int32_t(r.Below(4))) : r.Below(26));
  }
  for (uint32_t k = 0; k < 48; k++) {
    const uint32_t record = records + 384 + 64 * k;
    Put(base, record, none || r.Below(2) == 0 ? uint32_t(-1 - int32_t(r.Below(4))) : r.Below(300));
    if (r.Below(3) == 0) {
      Put(base, record + 8, 9);
    }
  }
}

// CarModel::LoadExterior: the set-up (random, its block, set kind and decal
// records written) copied into a car model; Archive::Load's calls recorded.
// The block, the frame words Texture::Create leaves, the sheet's header and
// data, and the calls, with the case's allocations (the sheet's header and
// data, the set's pages) compared by role, then freed.
void Exteriors(Context& h, uint32_t block) {
  namespace cm = car_models;
  SavedWord scene(h.base, cm::kSceneSet);
  const uint32_t set = block + 0x2000 - cm::kSharedBuffer;
  const uint32_t car = block + 0x100;
  const uint32_t setup = block + 0x2100;
  const uint32_t kind = block + 0x3F00;
  Results results("CarModel::LoadExterior (sub_820D5EC8)");
  for (int c = 0; c < 12; c++) {
    const uint64_t seed = h.random.Next();
    Outputs out[2];
    for (int v = 0; v < 2; v++) {
      Random r(seed);
      RandomBytes(h.base, block, kBlockBytes, r);
      guest::StoreU32(h.base, cm::kSceneSet, set);
      guest::StoreU32(h.base, set + cm::kSharedBuffer, uint32_t(r.Next()));
      guest::StoreU32(h.base, set + cm::kSharedBufferSize, 0x200000);
      Put(h.base, setup, r.Below(6) == 0 ? 45 + r.Below(100) : r.Below(45));
      DecalRecords(h.base, setup + 176 + 384, r, c == 3);  // the stickers' groups from +592
      DecalRecords(h.base, setup + 176, r, c == 3);        // the layers at +208 last
      Put(h.base, car + 7256, kind);
      Put(h.base, kind + 8, c % 4 == 2 ? 2 + r.Below(4) : c % 2);
      PPCContext t = CallContext(h);
      const uint32_t frame = t.r1.u32 - 112 - cm::kTextureCreateFrameBytes;
      RandomBytes(h.base, frame, cm::kTextureCreateFrameBytes, r);
      std::optional<ArchiveLoads> loads;
      loads.emplace(std::vector<int64_t>{1, 2, -1, 4});
      t.r3.u64 = car;
      t.r4.u64 = setup;
      (v == 0 ? __imp__sub_820D5EC8 : ITC_CONTEXT_FN(hooks::CarModelsLoadExterior))(t, h.base);
      const uint32_t header = guest::LoadU32(h.base, car + 6684);
      const uint32_t data = guest::LoadU32(h.base, car + 6688);
      const uint32_t bytes =
          TextureBytes(h.base, cm::kSheetFormat, guest::LoadU32(h.base, cm::kVinylSheetWidth),
                       guest::LoadU32(h.base, cm::kVinylSheetWidth + 4));
      std::vector<Known> known = {{header, 52}, {data, bytes}};
      for (const uint32_t at : {car + 3744, car + 3968}) {
        const uint32_t pages = guest::LoadU32(h.base, at);
        if (memory::IsPages(pages)) {
          known.push_back({pages, 1});
        }
      }
      out[v].Word(t.r3.u32);
      out[v].Word(uint32_t(t.r3.u64 >> 32));
      Addresses(out[v], h.base, block, kBlockBytes, known);
      Addresses(out[v], h.base, header, 52, known);
      out[v].Bytes(Read(h.base, data, bytes));
      // Texture::Create's frame isn't compared here (TextureCreates does):
      // the later callees' originals (LoadDecals', LoadSetA's) save their
      // registers over it, which their plain C++ doesn't.
      out[v].Word(uint32_t(loads->calls().size()));
      for (const uint32_t word : loads->calls()) {
        Address(out[v], word, known);
      }
      loads.reset();
      memory::FreePages(header);
      memory::FreePhysical(data);
      for (size_t k = 2; k < known.size(); k++) {
        memory::FreePages(known[k].address);
      }
    }
    results.Check(out[0], out[1], fmt::format("case {}", c));
  }
  results.Report();
}

// CarModel::ReloadDecals: a car model in the block (its block 0 to 44,
// larger now and then; its decal records random, none now and then; +3724
// never 1), its first pool set ([+7256]) in the block with a record list
// of 4 x (1 to 3) records, some free. The block (the new sheet's words as
// allocations), the sheet's header and data, Texture::Create's stack
// words, the loads asked for and r3.
void ReloadDecalCases(Context& h, uint32_t block) {
  namespace cm = car_models;
  SavedWord scene(h.base, cm::kSceneSet);
  const uint32_t set = block + 0x2000 - cm::kSharedBuffer;
  const uint32_t car = block + 0x100;
  const uint32_t first_set = block + 0x3F00;
  const uint32_t records = block + 0x3E00;
  Results results("CarModel::ReloadDecals (sub_820D5D20)");
  for (int c = 0; c < 16; c++) {
    const uint64_t seed = h.random.Next();
    Outputs out[2];
    for (int v = 0; v < 2; v++) {
      Random r(seed);
      RandomBytes(h.base, block, kBlockBytes, r);
      guest::StoreU32(h.base, cm::kSceneSet, set);
      guest::StoreU32(h.base, set + cm::kSharedBuffer, uint32_t(r.Next()));
      guest::StoreU32(h.base, set + cm::kSharedBufferSize, 0x200000);
      Put(h.base, car + 32, r.Below(6) == 0 ? 45 + r.Below(100) : r.Below(45));
      Put(h.base, car + 3724, r.Below(2) == 0 ? 0 : 2 + r.Below(4));
      DecalRecords(h.base, car + 592, r, c == 3);
      DecalRecords(h.base, car + 208, r, c == 3);
      Put(h.base, car + 7256, first_set);
      Put(h.base, first_set + 40, 1);
      Put(h.base, first_set + 12, r.Below(3));
      Put(h.base, first_set + 52, records);
      for (uint32_t i = 0; i < 12; i++) {
        Put(h.base, records + 20 * i + 16, r.Below(3) == 0 ? 0 : 2);
      }
      PPCContext t = CallContext(h);
      const uint32_t frame = t.r1.u32 - 320 - cm::kTextureCreateFrameBytes;
      RandomBytes(h.base, frame, cm::kTextureCreateFrameBytes, r);
      std::optional<ArchiveLoads> loads;
      loads.emplace(std::vector<int64_t>{1, 2, -1, 4});
      t.r3.u64 = car;
      // (The callees' adapters on for both sides, as LoadExterior's cases:
      // their originals save registers into the frames below, which their
      // plain C++ doesn't; their own cases compare them.)
      (v == 0 ? __imp__sub_820D5D20 : ITC_CONTEXT_FN(hooks::CarModelsReloadDecals))(t, h.base);
      const uint32_t header = guest::LoadU32(h.base, car + 6684);
      const uint32_t data = guest::LoadU32(h.base, car + 6688);
      const uint32_t bytes =
          TextureBytes(h.base, cm::kSheetFormat, guest::LoadU32(h.base, cm::kVinylSheetWidth),
                       guest::LoadU32(h.base, cm::kVinylSheetWidth + 4));
      const std::vector<Known> known = {{header, 52}, {data, bytes}};
      out[v].Word(t.r3.u32);
      out[v].Word(uint32_t(t.r3.u64 >> 32));
      Addresses(out[v], h.base, block, kBlockBytes, known);
      Addresses(out[v], h.base, header, 52, known);
      out[v].Bytes(Read(h.base, data, bytes));
      // Texture::Create's frame isn't compared here (TextureCreates does):
      // the later callees' originals (LoadDecals', LoadSetA's) save their
      // registers over it, which their plain C++ doesn't.
      out[v].Word(uint32_t(loads->calls().size()));
      for (const uint32_t word : loads->calls()) {
        Address(out[v], word, known);
      }
      loads.reset();
      memory::FreePages(header);
      memory::FreePhysical(data);
    }
    results.Check(out[0], out[1], fmt::format("case {}", c));
  }
  results.Report();
}

// SceneModel::ReloadDecals (scene_models/apply.cpp): a scene model in a
// block of its own, ready (+5036) or not, traffic (+32 3) now and then, its
// car model (+5048, its +24 the car model above, laid as ReloadDecalCases
// lays it but through the scene model's car record at +48, which
// CarModel::SetRecord copies over the car model's +32). The block, the
// scene model, the sheet's header and data, the loads asked for and r3.
void SceneReloadDecalCases(Context& h, uint32_t block) {
  namespace cm = car_models;
  const uint32_t allocation = memory::Alloc(0x1400 + 16, 0);
  if (allocation == 0) {
    ITC_LOG_WARN("harness: car_models: no block for SceneModel::ReloadDecals");
    return;
  }
  const uint32_t model = (allocation + 15) & ~15u;
  const uint32_t scene_car = model + 0x13C0;
  SavedWord scene(h.base, cm::kSceneSet);
  const uint32_t set = block + 0x2000 - cm::kSharedBuffer;
  const uint32_t car = block + 0x100;
  const uint32_t first_set = block + 0x3F00;
  const uint32_t records = block + 0x3E00;
  Results results("SceneModel::ReloadDecals (sub_820D9D48)");
  for (int c = 0; c < 24; c++) {
    const uint64_t seed = h.random.Next();
    Outputs out[2];
    for (int v = 0; v < 2; v++) {
      Random r(seed);
      RandomBytes(h.base, block, kBlockBytes, r);
      RandomBytes(h.base, model, 0x1400, r);
      guest::StoreU32(h.base, cm::kSceneSet, set);
      guest::StoreU32(h.base, set + cm::kSharedBuffer, uint32_t(r.Next()));
      guest::StoreU32(h.base, set + cm::kSharedBufferSize, 0x200000);
      const uint32_t record = model + 48;  // copied to car + 32
      Put(h.base, record + 0, r.Below(6) == 0 ? 45 + r.Below(100) : r.Below(45));
      Put(h.base, record + 3724 - 32, r.Below(2) == 0 ? 0 : 2 + r.Below(4));
      DecalRecords(h.base, record + 592 - 32, r, c == 3);
      DecalRecords(h.base, record + 208 - 32, r, c == 3);
      Put(h.base, car + 7256, first_set);
      Put(h.base, first_set + 40, 1);
      Put(h.base, first_set + 12, r.Below(3));
      Put(h.base, first_set + 52, records);
      for (uint32_t i = 0; i < 12; i++) {
        Put(h.base, records + 20 * i + 16, r.Below(3) == 0 ? 0 : 2);
      }
      Put(h.base, model + 5036, r.Below(4) == 0 ? 0 : 1);
      Put(h.base, model + 32, r.Below(5) == 0 ? 3 : r.Below(3));
      Put(h.base, model + 5048, scene_car);
      Put(h.base, scene_car + 24, car);
      const uint32_t old_header = guest::LoadU32(h.base, car + 6684);
      PPCContext t = CallContext(h);
      std::optional<ArchiveLoads> loads;
      loads.emplace(std::vector<int64_t>{1, 2, -1, 4});
      t.r3.u64 = model;
      (v == 0 ? __imp__sub_820D9D48 : ITC_CONTEXT_FN(hooks::SceneModelsReloadDecals))(t, h.base);
      const uint32_t header = guest::LoadU32(h.base, car + 6684);
      const bool made = header != old_header;
      const uint32_t data = guest::LoadU32(h.base, car + 6688);
      const uint32_t bytes =
          TextureBytes(h.base, cm::kSheetFormat, guest::LoadU32(h.base, cm::kVinylSheetWidth),
                       guest::LoadU32(h.base, cm::kVinylSheetWidth + 4));
      std::vector<Known> known;
      if (made) {
        known = {{header, 52}, {data, bytes}};
      }
      out[v].Word(t.r3.u32);
      out[v].Word(uint32_t(t.r3.u64 >> 32));
      Addresses(out[v], h.base, block, kBlockBytes, known);
      Addresses(out[v], h.base, model, 0x1400, known);
      if (made) {
        Addresses(out[v], h.base, header, 52, known);
        out[v].Bytes(Read(h.base, data, bytes));
      }
      out[v].Word(uint32_t(loads->calls().size()));
      for (const uint32_t word : loads->calls()) {
        Address(out[v], word, known);
      }
      loads.reset();
      if (made) {
        memory::FreePages(header);
        memory::FreePhysical(data);
      }
    }
    results.Check(out[0], out[1], fmt::format("case {}", c));
  }
  results.Report();
  memory::Free(allocation);
}

// CarScene::SetUp: a scene in a block of random bytes ([0x826C2E44] at it),
// its second set's lists empty or holding one node in the block, its first
// set in the block (the lists empty), a record of small counts (now and then
// negative ones, outside the two that size the first set's records; the
// parts at most one), its own load buffer now and then, r5 random; the
// stack below r1 random alike. Archive::Load's calls recorded (the part
// files' pages as markers). Compared: the calls, the part files' pages
// (then freed), each first-set object's providers (TakeProvider), the
// block, the first set's records' pages and each object of both sets with
// the pointers into the case's pages made offsets, r3 the same way, the
// paint palette (put back); then all freed. A random generator of its own.
void SceneSetUpCases(Context& h) {
  namespace pt = scene_pools_take;
  namespace sl = scene_loaders;
  if (!hooks::CarModelsSceneSetUpNative()) {
    ITC_LOG_WARN("harness: car_models: the allocation layer, the archive's queue, the models' "
                 "lifetime or memcpy isn't native: CarScene::SetUp's cases skipped");
    return;
  }
  std::lock_guard<std::recursive_mutex> lock(models::MemoryBlocksMutex());
  constexpr uint32_t kBytes = 0x2000, kStack = 0x1000;
  constexpr uint32_t kPalette = 0x826C5110, kPaletteBytes = 1024;
  constexpr uint32_t kOwn[] = {452, 4112, 1152, 1176, 1200, 1224};
  const uint32_t allocation = memory::Alloc(kBytes + 16, 0);
  if (allocation == 0) {
    ITC_LOG_WARN("harness: car_models: no block for CarScene::SetUp");
    return;
  }
  const uint32_t block = (allocation + 15) & ~15u;
  const uint32_t scene = block + 0x100, set = block + 0x1780, record = block + 0x1880;
  const uint32_t nodes = block + 0x1900;
  SavedWord saved_scene(h.base, car_models::kSceneSet);
  SavedWord saved_set(h.base, sl::kFirstSet);
  Random random(0x53435355);
  Results results("CarScene::SetUp (sub_820C8DE8)");
  for (int c = 0; c < 24; c++) {
    const uint64_t seed = random.Next();
    Outputs out[2];
    for (int v = 0; v < 2; v++) {
      Random r(seed);
      const std::vector<uint8_t> palette = Read(h.base, kPalette, kPaletteBytes);
      PPCContext t = CallContext(h);
      t.r1.u64 &= ~0xFull;
      RandomBytes(h.base, block, kBytes, r);
      RandomBytes(h.base, t.r1.u32 - kStack, kStack, r);
      Put(h.base, car_models::kSceneSet, scene);
      Put(h.base, sl::kFirstSet, uint32_t(r.Next()));
      Put(h.base, scene + 5040, set);
      for (uint32_t pool = 0; pool < 8; pool++) {
        const uint32_t list = scene + 4944 + 12 * pool, node = nodes + 16 * pool;
        const bool one = r.Below(6) == 0;
        Put(h.base, list + 0, one ? node : 0);
        Put(h.base, list + 4, one ? node : 0);
        Put(h.base, list + 8, one ? 1 : 0);
        Put(h.base, node + 4, list);
        Put(h.base, node + 8, 0);
        Put(h.base, node + 12, 0);
      }
      for (uint32_t pool = 0; pool < 7; pool++) {
        for (uint32_t w = 0; w < 3; w++) {
          Put(h.base, set + 56 + 12 * pool + 4 * w, 0);
        }
      }
      for (const uint32_t at : kOwn) {
        Put(h.base, scene + at + 16, 0);
      }
      const uint32_t sets[] = {0, 0, 1, 1, 2, uint32_t(r.Next())};
      Put(h.base, record + 0, sets[r.Below(6)]);
      for (uint32_t k = 1; k < 9; k++) {
        const uint32_t small[] = {0, 0, 1, 1, 2};
        uint32_t count = small[r.Below(5)];
        if (k == 2) {
          count = r.Below(2);  // the car parts: at most one (106,016 bytes)
        } else if (k != 1 && k != 8 && r.Below(8) == 0) {
          count = 0x80000000u | r.Below(3);  // negative
        }
        Put(h.base, record + 4 * k, count);
      }
      const bool own_buffer = r.Below(4) == 0;
      Put(h.base, record + 36, own_buffer ? block + 0x1C00 : 0);
      Put(h.base, record + 40, own_buffer ? r.Below(0x20000) : uint32_t(r.Next()));
      std::vector<int64_t> serials;
      for (int k = 0; k < 64; k++) {
        serials.push_back(r.Below(8) == 0 ? -1 : int64_t(r.Below(0x7FFFFFFF)));
      }
      std::optional<ArchiveLoads> loads;
      loads.emplace(serials);
      t.r3.u64 = scene;
      t.r4.u64 = record;
      t.r5.u64 = r.Next();
      if (v == 0) {
        ITC_FLAG(native_car_models) = false;
        __imp__sub_820C8DE8(t, h.base);
        ITC_FLAG(native_car_models) = true;
      } else {
        hooks::CarModelsSceneSetUp(t, h.base);
      }
      std::vector<uint32_t> calls = loads->calls();
      loads.reset();
      for (uint32_t& w : calls) {
        if (w != 0 && memory::IsPages(w)) {
          w = kMarker;
        }
      }
      out[v].Word(uint32_t(calls.size()));
      for (const uint32_t w : calls) {
        out[v].Word(w);
      }
      for (const uint32_t at : kOwn) {
        const uint32_t pages = guest::LoadU32(h.base, scene + at + 16);
        if (pages != 0 && memory::IsPages(pages)) {
          out[v].Word(kMarker);
          memory::FreePages(pages);
          Put(h.base, scene + at + 16, kMarker);
        } else {
          out[v].Word(pages);
        }
      }
      // The objects of both sets along their lists (past a node already
      // there), and the first set's records.
      std::vector<pt::PageRegion> regions;
      struct Object {
        uint32_t address, bytes;
        int first_pool;  // -1 for the second set's
      };
      std::vector<Object> objects;
      const uint32_t records = guest::LoadU32(h.base, set + 52);
      const bool records_pages = records != 0 && memory::IsPages(records);
      regions.push_back({records, 80 * (guest::LoadU32(h.base, set + 12) +
                                        guest::LoadU32(h.base, set + 40))});
      auto walk = [&](uint32_t list, uint32_t bytes, int first_pool) {
        for (uint32_t node = guest::LoadU32(h.base, list + 0), n = 0; node != 0 && n < 16;
             node = guest::LoadU32(h.base, node + 8), n++) {
          if (memory::IsPages(node)) {
            objects.push_back({node, bytes, first_pool});
            regions.push_back({node, bytes});
          }
        }
      };
      for (uint32_t pool = 0; pool < 8; pool++) {
        walk(scene + 4944 + 12 * pool, car_models::kSecondSetBytes[pool], -1);
      }
      for (uint32_t pool = 0; pool < 7; pool++) {
        walk(set + 56 + 12 * pool, sl::kPoolObjectBytes[pool], int(pool));
      }
      out[v].Word(uint32_t(objects.size()));
      for (const Object& o : objects) {
        if (o.first_pool >= 0) {
          for (const uint32_t offset : pt::PoolProviders(uint32_t(o.first_pool))) {
            pt::TakeProvider(h.base, o.address + offset, out[v]);
          }
        }
      }
      out[v].Bytes(pt::Normalized(h.base, regions, block, kBytes));
      if (records_pages) {
        out[v].Bytes(pt::Normalized(h.base, regions, records, regions[0].bytes));
      }
      for (const Object& o : objects) {
        out[v].Bytes(pt::Normalized(h.base, regions, o.address, o.bytes));
      }
      uint32_t r3 = t.r3.u32;
      for (size_t k = 0; k < regions.size(); k++) {
        if (r3 >= regions[k].start && r3 - regions[k].start < regions[k].bytes + 16) {
          r3 = 0xB0000000u + (uint32_t(k) << 20) + (r3 - regions[k].start);
          break;
        }
      }
      out[v].Word(r3);
      out[v].Word(uint32_t(t.r3.u64 >> 32));
      out[v].Bytes(Read(h.base, kPalette, kPaletteBytes));
      Write(h.base, kPalette, palette.data(), kPaletteBytes);
      for (const Object& o : objects) {
        memory::FreePages(o.address);
      }
      if (records_pages) {
        memory::FreePages(records);
      }
    }
    results.Check(out[0], out[1], fmt::format("case {}", c));
  }
  results.Report();
  memory::Free(allocation);
}

void Vinyls(Context& h, uint32_t block) {
  TgaHeaderClears(h, block);
  Rasterizer(h, block);
  if (!hooks::NativeHeapActive()) {
    ITC_LOG_WARN("harness: car_models: --native_heap is off: the vinyl's cases skipped");
    return;
  }
  TgaCreateImages(h, block);
  TextureCreates(h, block);
  TextureFrees(h, block);
  VinylCompresses(h, block);
  PlateCases(h, block);
  FileLoadedCases(h);
  DecalLoadCases(h);
}

}  // namespace

// ScenePools::SetUp with its loaders (CarParts::Load with LoadSetA and
// LoadSetB, pool 4's sub_820D6B48, TrafficCar::Load) and the wheels'
// set-up: a 112 KB block of random bytes holding the first set of pools
// (one node in each pool's list, the index 0 to 2: past the end gives the
// node), the object (in use, or now and then not), its car ([+24], block 0
// to 44), its scene set ([+106000] and [+576], +8 0, 1 or 2), the record
// (small words; 13 for CarParts' slot 4 now and then; the traffic car's
// number now and then one whose asset is empty, for sprintf's path), the
// scene's shared load buffer ([0x826C2E44], its size random); pools 0 to 3
// only not in use (their set-ups have their own cases), pools 1, 4, 5, 6
// and 7 also in use. Archive::Load's calls recorded; the allocations
// (LoadSlot::Load's pages, Texture::Create's header and data) compared as
// which allocation, their contents and then freed; the block, the sprintf
// text and Texture::Create's frame words, r3 compared. A random generator
// of its own.
void ScenePoolsSetUps(Context& h) {
  namespace cm = car_models;
  constexpr uint32_t kBytes = 0x1C000;
  const uint32_t allocation = memory::Alloc(kBytes + 16, 0);
  if (allocation == 0) {
    ITC_LOG_WARN("harness: car_models: no block for ScenePools::SetUp");
    return;
  }
  const uint32_t block = (allocation + 15) & ~15u;
  SavedWord scene(h.base, cm::kSceneSet);
  const uint32_t pools = block + 0x100, car = block + 0x200, sets = block + 0x300;
  const uint32_t object = block + 0x1000, record = block + 0x8000;
  const uint32_t shared = block + 0x18000 - cm::kSharedBuffer;
  uint32_t empty_number = 0xFFFFFFFFu;
  for (uint32_t n = 0; n < 2000 && empty_number == 0xFFFFFFFFu; n++) {
    if (archive::AssetSize(h.base, 22529 + n) == 0) {
      empty_number = n;
    }
  }
  Random random(0x53455455);
  Results results(
      "ScenePools::SetUp (sub_820C4338) with CarParts::Load (sub_820D7510, LoadSetA "
      "sub_820D7090, LoadSetB sub_820D70F0), sub_820D6B48 and TrafficCar::Load (sub_820D8A08)");
  for (int c = 0; c < 160; c++) {
    const uint64_t seed = random.Next();
    const uint32_t pool = random.Below(8);
    const bool in_use = pool == 1 || pool >= 4 ? random.Below(6) != 0 : false;
    Outputs out[2];
    for (int v = 0; v < 2; v++) {
      Random r(seed);
      RandomBytes(h.base, block, kBytes, r);
      PPCContext t = CallContext(h);
      const uint32_t traffic_frame = t.r1.u32 - 112 - 1136;
      const uint32_t texture_frame = traffic_frame - cm::kTextureCreateFrameBytes;
      RandomBytes(h.base, traffic_frame + 80, 128, r);
      RandomBytes(h.base, texture_frame, cm::kTextureCreateFrameBytes, r);
      Put(h.base, cm::kSceneSet, shared);
      Put(h.base, shared + cm::kSharedBufferSize,
          r.Below(4) == 0 ? r.Below(0x10000) : 0x200000);
      for (uint32_t p = 0; p < 8; p++) {
        Put(h.base, pools + 56 + 12 * p, object);
      }
      Put(h.base, object + 8, 0);
      Put(h.base, object + 16, in_use ? 3 : r.Below(3));
      Put(h.base, object + 24, car);
      Put(h.base, car + 32, r.Below(45));
      Put(h.base, object + 106000, sets);
      Put(h.base, object + 576, sets);
      Put(h.base, sets + 8, r.Below(3));
      for (uint32_t i = 0; i < 15; i++) {
        Put(h.base, record + 4 * i, r.Below(4));
      }
      if (r.Below(3) == 0) {
        Put(h.base, record + 16, 13);
      }
      if (empty_number != 0xFFFFFFFFu && r.Below(3) == 0) {
        Put(h.base, record, empty_number);
      }
      if (pool == 5) {
        WheelFields(h.base, object, record, block + 0x3E00, block + 0x3D00, r);
        Put(h.base, object + 3268, block + 0x3F00);
        Put(h.base, block + 0x3F08, r.Below(2) ? 0 : 1 + r.Below(3));
      }
      t.r3.u64 = pools;
      t.r4.u64 = pool;
      t.r5.u64 = r.Below(3);
      t.r6.u64 = record;
      std::optional<ArchiveLoads> loads;
      loads.emplace(Serials(r));
      (v == 0 ? __imp__sub_820C4338 : ITC_CONTEXT_FN(hooks::ScenePoolsSetUp))(t, h.base);
      // The traffic car's allocations.
      const uint32_t header = guest::LoadU32(h.base, object + 3728);
      const uint32_t data = guest::LoadU32(h.base, object + 3732);
      const bool textured = pool == 6 && in_use;
      const std::vector<Known> known = {{textured ? header : 0, 52},
                                        {textured ? data : 0, 1024}};
      if (textured) {
        Address(out[v], header, known);
        Address(out[v], data, known);
        Addresses(out[v], h.base, header, 52, known);
        out[v].Bytes(Read(h.base, data, 1024));
        Addresses(out[v], h.base, texture_frame + 84, 28, known);
        Put(h.base, object + 3728, kMarker);
        Put(h.base, object + 3732, kMarker);
        memory::FreePages(header);
        memory::FreePhysical(data);
      }
      TakePages(h.base, {object + 3744 + 16}, *loads, out[v]);
      out[v].Bytes(Read(h.base, block, kBytes));
      out[v].Bytes(Read(h.base, traffic_frame + 80, 128));
      out[v].Word(t.r3.u32);
      out[v].Word(uint32_t(t.r3.u64 >> 32));
    }
    results.Check(out[0], out[1], fmt::format("case {} pool {}{}", c, pool,
                                              in_use ? "" : " (not in use)"));
  }
  results.Report();
  memory::Free(allocation);
}

// The second set's set-ups (SceneCarModel::SetUp, SceneParts::SetUp, pool
// 4's, SceneInterior::SetUp (with CarInterior::Load's world as its own
// cases make it), SceneTraffic::SetUp and the wheels'): a 192 KB block of random bytes
// holding the first set of pools ([0x826C2E40] pointed at it: each pool's
// list one node, the first-set object, free (claimed, then set up) or in
// use (the claim fails, GetA answers it anyway: List::At's past-the-end
// node); for pool 0 neither, so its claim fails and nothing loads),
// its car ([+24], block 0 to 44), its scene sets, the wheels' fields, the
// second-set object (its car model [+24] with that car at +24; for a
// traffic car's wheels now and then none, the record's +68 (the copy's
// +100) 0 or not, +16776 a traffic index 0 to 4),
// and the record (small words; the type 3 now and then; the wheel numbers
// -1, 190 or small). Archive::Load's calls recorded; the traffic car's
// allocations as in ScenePools::SetUp's cases; the block and r3 compared.
void SecondSetUps(Context& h) {
  namespace cm = car_models;
  constexpr uint32_t kBytes = 0x30000;
  const uint32_t allocation = memory::Alloc(kBytes + 16, 0);
  if (allocation == 0) {
    ITC_LOG_WARN("harness: car_models: no block for the second set's set-ups");
    return;
  }
  const uint32_t block = (allocation + 15) & ~15u;
  SavedWord scene(h.base, cm::kSceneSet);
  SavedWord first_set(h.base, cm::kFirstSet);
  SavedWord accessories(h.base, scene_models::kAccessories);
  const uint32_t pools = block + 0x100, car = block + 0x200, sets = block + 0x300;
  const uint32_t first = block + 0x1000, shared = block + 0x1B000 - cm::kSharedBuffer;
  const uint32_t object = block + 0x1C000, record = block + 0x22000;
  const uint32_t car_model = block + 0x24000, traffic = block + 0x24100;
  struct SetUp {
    const char* name;
    uint32_t pool;
    GuestFunction recompiled;
    std::optional<uint32_t> (*native)(uint8_t*, uint32_t, uint32_t, uint32_t,
                                      const cm::SecondSetUps&);
  };
  const SetUp setups[] = {
      {"SceneCarModel::SetUp (sub_820DB818)", 0, __imp__sub_820DB818, cm::SceneCarModelSetUp},
      {"SceneParts::SetUp (sub_820DF1D0)", 1, __imp__sub_820DF1D0, cm::ScenePartsSetUp},
      {"ScenePool4::SetUp (sub_820DCAA0)", 4, __imp__sub_820DCAA0, cm::ScenePool4SetUp},
      {"SceneInterior::SetUp (sub_820E37F0)", 3, __imp__sub_820E37F0, cm::SceneInteriorSetUp},
      {"SceneTraffic::SetUp (sub_820E5998)", 6, __imp__sub_820E5998, cm::SceneTrafficSetUp},
      {"SceneWheels::SetUp (sub_820E70C0)", 5, __imp__sub_820E70C0, cm::SceneWheelsSetUp},
  };
  uint32_t empty_number = 0xFFFFFFFFu;
  for (uint32_t n = 0; n < 2000 && empty_number == 0xFFFFFFFFu; n++) {
    if (archive::AssetSize(h.base, 22529 + n) == 0) {
      empty_number = n;
    }
  }
  Random random(0x32534554);
  for (const SetUp& setup : setups) {
    Results results(setup.name);
    for (int c = 0; c < 40; c++) {
      const uint64_t seed = random.Next();
      Outputs out[2];
      for (int v = 0; v < 2; v++) {
        Random r(seed);
        RandomBytes(h.base, block, kBytes, r);
        PPCContext t = CallContext(h);
        const uint32_t traffic_frame = t.r1.u32 - 128 - 112 - 1136;
        const uint32_t texture_frame = traffic_frame - cm::kTextureCreateFrameBytes;
        RandomBytes(h.base, traffic_frame + 80, 128, r);
        RandomBytes(h.base, texture_frame, cm::kTextureCreateFrameBytes, r);
        Put(h.base, cm::kSceneSet, shared);
        Put(h.base, cm::kFirstSet, pools);
        Put(h.base, shared + cm::kSharedBufferSize,
            r.Below(4) == 0 ? r.Below(0x10000) : 0x200000);
        for (uint32_t p = 0; p < 8; p++) {
          Put(h.base, pools + 56 + 12 * p, first);
          Put(h.base, pools + 56 + 12 * p + 8, 1);
        }
        Put(h.base, first + 8, 0);
        // Not free and not in use only for pool 0: the others store through
        // GetA's answer, 0 then (as the originals would).
        Put(h.base, first + 16, setup.pool == 0 ? 1 + r.Below(2) : (r.Below(4) == 0 ? 3 : 0));
        Put(h.base, first + 24, car);
        Put(h.base, car + 32, r.Below(45));
        Put(h.base, first + 106000, sets);
        Put(h.base, first + 576, sets);
        Put(h.base, sets + 8, r.Below(3));
        for (uint32_t i = 0; i < 39; i++) {
          Put(h.base, record + 4 * i, r.Below(4));
        }
        if (r.Below(3) == 0) {
          Put(h.base, record + 16, 13);
        }
        if (setup.pool == 6 && empty_number != 0xFFFFFFFFu && r.Below(3) == 0) {
          Put(h.base, record, empty_number);
        }
        if (setup.pool == 5) {
          Put(h.base, record + 0, r.Below(4) == 0 ? 3 : r.Below(5));
          const uint32_t wheels[3] = {0xFFFFFFFFu, 190, r.Below(41)};
          Put(h.base, record + 16, wheels[r.Below(3)]);
          Put(h.base, record + 32,
              r.Below(2) ? guest::LoadU32(h.base, record + 16) : wheels[r.Below(3)]);
          Put(h.base, first + 3268, block + 0x3F00);
          Put(h.base, block + 0x3F08, r.Below(2) ? 0 : 1 + r.Below(3));
          Put(h.base, record + 68, r.Below(3) == 0 ? 1 : 0);  // the copy's +100
          Put(h.base, object + 16776, traffic);
          Put(h.base, traffic, r.Below(5));
        }
        // No car model only for a traffic car's wheels (type 3, +100 0): the
        // others read the block through it.
        const bool traffic_wheels = setup.pool == 5 && guest::LoadU32(h.base, record) == 3 &&
                                    guest::LoadU32(h.base, record + 68) == 0;
        Put(h.base, object + 24, traffic_wheels && r.Below(2) == 0 ? 0 : car_model);
        if (setup.pool == 3) {
          // CarInterior::Load's world as its own cases make it: the
          // accessories' set a stand-in whose slot +4 is sub_822A8C18, the
          // model set 0, 1 or another, the cockpit flags.
          const uint32_t stand_in = block + 0x24200;
          guest::StoreU32(h.base, scene_models::kAccessories, stand_in);
          Put(h.base, stand_in, block + 0x24600);
          Put(h.base, block + 0x24604, 0x822A8C18);
          Put(h.base, first + 3092, block + 0x24700);
          const uint32_t k = r.Below(4);
          Put(h.base, block + 0x24708, k < 2 ? k : k == 2 ? 2 + r.Below(4) : uint32_t(r.Next()));
          Put(h.base, first + 3088, r.Below(2) == 0 ? 0 : 1);
          Put(h.base, object + 11656, r.Below(2) == 0 ? 0 : 1 + r.Below(3));
        }
        Put(h.base, car_model + 24, car);
        t.r3.u64 = object;
        t.r4.u64 = record;
        std::optional<ArchiveLoads> loads;
        loads.emplace(Serials(r));
        if (v == 0) {
          setup.recompiled(t, h.base);
        } else {
          harness::OnView(t, [&](lifted::Regs& regs) {
            return hooks::SecondSetUp(regs, h.base, setup.native, setup.recompiled);
          });
        }
        const uint32_t header = guest::LoadU32(h.base, first + 3728);
        const uint32_t data = guest::LoadU32(h.base, first + 3732);
        const bool textured = setup.pool == 6 && guest::LoadU32(h.base, first + 16) == 3;
        const std::vector<Known> known = {{textured ? header : 0, 52},
                                          {textured ? data : 0, 1024}};
        if (textured) {
          Address(out[v], header, known);
          Address(out[v], data, known);
          Addresses(out[v], h.base, header, 52, known);
          out[v].Bytes(Read(h.base, data, 1024));
          Put(h.base, first + 3728, kMarker);
          Put(h.base, first + 3732, kMarker);
          memory::FreePages(header);
          memory::FreePhysical(data);
        }
        TakePages(h.base, {first + 3744 + 16}, *loads, out[v]);
        out[v].Bytes(Read(h.base, block, kBytes));
        out[v].Bytes(Read(h.base, traffic_frame + 80, 128));
        out[v].Word(t.r3.u32);
        out[v].Word(uint32_t(t.r3.u64 >> 32));
      }
      results.Check(out[0], out[1], fmt::format("case {}", c));
    }
    results.Report();
  }
  memory::Free(allocation);
}

// ScenePools::SetUpB (with SceneCockpit::SetUp and SceneModel::SetUp, which
// only it calls) and SceneModel::Build: a 320 KB block of random bytes
// holding the second set (the scene, [0x826C2E44] pointed at it: its +4 0 or
// 1, each pool's list one node, its own object, free or in use), the first
// set ([0x826C2E40]: each pool's list one node, its own object free or in
// use, 12 KB apart, with the worlds the set-ups' own cases give them: pool
// 0's car model loads its exterior (its kind, the car record's decal
// records), pool 3's CarInterior::Load with the accessories' stand-in, pool
// 5's wheel fields), a 4,244-byte scene model record (the kind 0 to 3, the
// car's block, the parts record's +44 0 to 9: 3 and 4 run the original
// both ways, the seats, the wheels' numbers), the scene model (its slot 0
// to 5, +5044 0 or not, the record copied in for Build's cases), the slots'
// sound globals pointed at two buffers of the case's and the game mode 5 or
// not. Archive::Load's calls recorded. The block, the buffers' ends, the
// sound globals, the loads and r3 compared, the allocations the first set's
// loads make (the exterior's sheet, the traffic car's texture, the load
// slots' pages) as which allocation and the offset into it, then freed. A
// random generator of its own.
void SetUpBCases(Context& h) {
  namespace cm = car_models;
  constexpr uint32_t kBytes = 0x50000;
  constexpr uint32_t kBufferA = 0x6B080, kBufferB = 0x5D2D0;
  const uint32_t allocation = memory::Alloc(kBytes + 16, 0);
  const uint32_t sounds = memory::Alloc(kBufferA + kBufferB + 16, 0);
  if (allocation == 0 || sounds == 0) {
    ITC_LOG_WARN("harness: car_models: no block for ScenePools::SetUpB");
    return;
  }
  const uint32_t block = (allocation + 15) & ~15u;
  const uint32_t buffer_a = (sounds + 15) & ~15u, buffer_b = buffer_a + kBufferA;
  SavedWord scene_word(h.base, cm::kSceneSet);
  SavedWord first_word(h.base, cm::kFirstSet);
  SavedWord accessories(h.base, scene_models::kAccessories);
  constexpr uint32_t kGameMode = 0x826032DC;
  SavedWord game_mode(h.base, kGameMode);
  // The sound globals of slots 0 to 7.
  struct Global {
    uint32_t address, bytes;
  };
  static constexpr Global kGlobals[] = {{0x826D8350, 8},  {0x826D8390, 32}, {0x826D83AC, 32},
                                        {0x826D8374, 32}, {0x826D8358, 32}, {0x826C5C48, 32},
                                        {0x826C5C64, 32}};
  std::vector<std::vector<uint8_t>> kept;
  for (const Global& g : kGlobals) kept.push_back(Read(h.base, g.address, g.bytes));
  const uint32_t scene = block + 0x100, first_set = block + 0x1800, car = block + 0x1900;
  const uint32_t sets = block + 0x1A00, kind_at = block + 0x1C00, interior_k = block + 0x1D00;
  const uint32_t stand_in = block + 0x1E00, wheel_fields = block + 0x1F00;
  const uint32_t traffic_word = block + 0x1F80;
  const uint32_t first0 = block + 0x2000;  // first-set objects, 0x3000 apart
  static constexpr uint32_t kSecond[8] = {0x30000, 0x32000, 0x3C000, 0x3E000,
                                          0x41000, 0x42000, 0x47000, 0x4A000};
  const uint32_t record = block + 0x4C000;
  // Each pool's record within the scene model record.
  static constexpr uint32_t kRecordOf[8] = {16, 3712, 3892, 3772, 4192, 4036, 16, 0};
  Random random(0x5345545550420000ull);
  // Besides SetUpB and Build (which 0 and 1), the second wheels' claim in
  // this world (stand_models.cpp's plain C++, stand-models.md): which 2
  // SceneModel::AddSecondWheels on the scene model, 3
  // GarageStage::AddSecondWheels on a stand whose stage holds it (pool 7's
  // object, in use), 4 TuningScreen::StepSecondWheels (the holder through
  // [0x826D83E0], the screen's +25244 0 to 3; the model not ready, +5036
  // 0, so SceneModel::ApplyWheelPaint, whose cases are load_poll's, does
  // nothing); the model's +5032 clear or set, its car record (+48) copied
  // in, its car model (+5048) pool 0's (none for traffic).
  constexpr uint32_t kHolderGlobal = 0x826D83E0;
  SavedWord holder_global(h.base, kHolderGlobal);
  const uint32_t holder = block + 0x4E000, holder_word = block + 0x4E040;
  const uint32_t stage = block + 0x4E100, screen = block + 0x4E800 - 25244;
  static const char* const kNames[5] = {
      "ScenePools::SetUpB (sub_820C5B28) with SceneCockpit::SetUp (sub_820DBE80) and "
      "SceneModel::SetUp (sub_820DB458)",
      "SceneModel::Build (sub_820D9870)", "SceneModel::AddSecondWheels (sub_820D9E00)",
      "GarageStage::AddSecondWheels (sub_82179998)",
      "TuningScreen::StepSecondWheels (sub_821CC890)"};
  for (int which = 0; which < 5; which++) {
    Results results(kNames[which]);
    for (int c = 0; c < (which == 0 ? 300 : which == 1 ? 120 : 48); c++) {
      const uint64_t seed = random.Next();
      Outputs out[2];
      std::string what;
      for (int v = 0; v < 2; v++) {
        Random r(seed);
        RandomBytes(h.base, block, kBytes, r);
        // Pool 7 (SceneModel::SetUp, the set-up in play) a third of the time.
        const uint32_t pool = which >= 2             ? 5
                              : which == 1           ? 7
                              : r.Below(12) == 0     ? 8 + r.Below(3)
                              : r.Below(3) == 0      ? 7
                                                     : r.Below(7);
        const uint32_t second = block + kSecond[std::min(pool, 7u)];
        // The second set.
        Put(h.base, cm::kSceneSet, scene);
        Put(h.base, cm::kFirstSet, first_set);
        Put(h.base, scene + 4, r.Below(2));
        Put(h.base, scene + cm::kSharedBuffer, uint32_t(r.Next()));
        Put(h.base, scene + cm::kSharedBufferSize, 0x200000);
        for (uint32_t p = 0; p < 8; p++) {
          const uint32_t object = block + kSecond[p];
          Put(h.base, scene + 4944 + 12 * p, object);
          Put(h.base, scene + 4944 + 12 * p + 8, 1);
          Put(h.base, object + 8, 0);
          Put(h.base, object + 16, r.Below(3) == 0 ? 3 : 0);
          Put(h.base, object + 24, p == 0 ? first0 : block + kSecond[0]);
        }
        if (which == 0 && r.Below(8) != 0) {
          Put(h.base, second + 16, 3);  // the pool's object in use: set up
        }
        Put(h.base, block + kSecond[3] + 11656, r.Below(2) == 0 ? 0 : 1 + r.Below(3));
        Put(h.base, block + kSecond[5] + 16776, traffic_word);
        Put(h.base, traffic_word, r.Below(5));
        // The first set.
        for (uint32_t p = 0; p < 8; p++) {
          const uint32_t object = first0 + 0x3000 * std::min(p, 6u);
          Put(h.base, first_set + 56 + 12 * p, object);
          Put(h.base, first_set + 56 + 12 * p + 8, 1);
          if (p > 6) continue;
          Put(h.base, object + 8, 0);
          Put(h.base, object + 16, r.Below(4) == 0 ? 3 : 0);
          Put(h.base, object + 24, car);
          Put(h.base, object + 106000, sets);
          Put(h.base, object + 576, sets);
        }
        Put(h.base, car + 32, r.Below(45));
        Put(h.base, first0 + 32, r.Below(45));  // the car model's block until it loads
        Put(h.base, sets + 8, r.Below(3));
        Put(h.base, first0 + 7256, kind_at);
        Put(h.base, kind_at + 8, r.Below(6));
        guest::StoreU32(h.base, scene_models::kAccessories, stand_in);
        Put(h.base, stand_in, stand_in + 0x80);
        Put(h.base, stand_in + 0x84, 0x822A8C18);
        const uint32_t first3 = first0 + 0x3000 * 3, first5 = first0 + 0x3000 * 5;
        Put(h.base, first3 + 3092, interior_k);
        const uint32_t k = r.Below(4);
        Put(h.base, interior_k + 8, k < 2 ? k : k == 2 ? 2 + r.Below(4) : uint32_t(r.Next()));
        Put(h.base, first3 + 3088, r.Below(2));
        Put(h.base, first5 + 3268, wheel_fields);
        Put(h.base, wheel_fields + 8, r.Below(2) ? 0 : 1 + r.Below(3));
        // The scene model record.
        const uint32_t kind = r.Below(8) == 0 ? r.Below(6) : r.Below(4);
        Put(h.base, record, kind);
        const uint32_t car_record = record + 16;
        Put(h.base, car_record, kind == 3 ? r.Below(5) : r.Below(45));
        DecalRecords(h.base, car_record + 176 + 384, r, false);
        DecalRecords(h.base, car_record + 176, r, false);
        for (uint32_t i = 3712; i < 4244; i += 4) Put(h.base, record + i, r.Below(4));
        Put(h.base, record + 3756, r.Below(10));  // the parts record's +44
        Put(h.base, record + 3732, r.Below(9));   // the seats (+3764 in the model)
        Put(h.base, record + 3752, r.Below(7));   // the model's +3784
        Put(h.base, record + 4036, r.Below(4) == 0 ? 3 : r.Below(5));
        const uint32_t wheels[3] = {0xFFFFFFFFu, 190, r.Below(41)};
        Put(h.base, record + 4052, wheels[r.Below(3)]);
        Put(h.base, record + 4068, wheels[r.Below(3)]);
        Put(h.base, record + 4104, r.Below(3) == 0 ? 1 : 0);
        if (kind == 3) {
          // A traffic car's wheels: type 3, the copy's +100 0 (their table
          // entry by the traffic index, no car model read).
          Put(h.base, record + 4036, 3);
          Put(h.base, record + 4104, 0);
        }
        // The scene model.
        const uint32_t model = block + kSecond[7];
        Put(h.base, model + 5116, scene);
        Put(h.base, model + 20, r.Below(6));
        Put(h.base, model + 5044, r.Below(3) == 0 ? 1 + r.Below(3) : 0);
        if (which == 1) {
          Write(h.base, model + 32, Read(h.base, record, 4244).data(), 4244);
          // A traffic car's wheels have no car model.
          Put(h.base, block + kSecond[5] + 24, kind == 3 ? 0 : block + kSecond[0]);
        }
        if (which >= 2) {
          Write(h.base, model + 32, Read(h.base, record, 4244).data(), 4244);
          Put(h.base, model + 5048, kind == 3 ? 0 : block + kSecond[0]);
          Put(h.base, model + 5032, r.Below(4) == 0 ? 1 : 0);
          Put(h.base, model + 5036, 0);
          Put(h.base, model + 16, 3);
          Put(h.base, holder, stage);
          Put(h.base, holder_word, holder);
          Put(h.base, kHolderGlobal, holder_word);
          Put(h.base, stage + 8, 0);
          Put(h.base, screen + 25244, r.Below(4));
        }
        // The sound globals and buffers.
        for (uint32_t i = 0; i < 8; i++) {
          Put(h.base, 0x826D8374 + 4 * i, buffer_a);
          Put(h.base, 0x826D8358 + 4 * i, buffer_b);
        }
        RandomBytes(h.base, buffer_a, 256, r);
        RandomBytes(h.base, buffer_a + kBufferA - 256, 256, r);
        RandomBytes(h.base, buffer_b, 256, r);
        RandomBytes(h.base, buffer_b + kBufferB - 256, 256, r);
        Put(h.base, kGameMode, r.Below(4) == 0 ? 5 : r.Below(8));
        std::vector<int64_t> serials;
        for (int i = 0; i < 32; i++) serials.push_back(int64_t(r.Below(0x7FFFFFFF)));
        std::optional<ArchiveLoads> loads;
        loads.emplace(serials);
        PPCContext t = CallContext(h);
        if (which == 0) {
          t.r3.u64 = scene;
          t.r4.u64 = pool;
          t.r5.u64 = r.Below(4) == 0 ? 1 : 0;
          t.r6.u64 = pool > 7 ? record : record + kRecordOf[pool];
          (v == 0 ? __imp__sub_820C5B28 : ITC_CONTEXT_FN(hooks::ScenePoolsSetUpB))(t, h.base);
        } else if (which == 1) {
          t.r3.u64 = model;
          (v == 0 ? __imp__sub_820D9870 : ITC_CONTEXT_FN(hooks::SceneModelBuild))(t, h.base);
        } else if (which == 2) {
          t.r3.u64 = model;
          (v == 0 ? __imp__sub_820D9E00 : ITC_CONTEXT_FN(hooks::StandModelsSceneAddSecondWheels))(t, h.base);
        } else if (which == 3) {
          t.r3.u64 = holder;
          (v == 0 ? __imp__sub_82179998 : ITC_CONTEXT_FN(hooks::StandModelsAddSecondWheels))(t, h.base);
        } else {
          t.r3.u64 = screen;
          (v == 0 ? __imp__sub_821CC890 : ITC_CONTEXT_FN(hooks::StandModelsStepSecondWheels))(t, h.base);
        }
        what = fmt::format("case {} pool {} kind {} scene +4 {}", c, pool, kind,
                           guest::LoadU32(h.base, scene + 4));
        // The first set's allocations: the exterior's sheet, the traffic
        // car's texture, the load slots' pages.
        std::vector<Known> known;
        std::vector<uint32_t> pages, physical;
        const auto texture = [&](uint32_t header_at, uint32_t data_bytes) {
          const uint32_t header = guest::LoadU32(h.base, header_at);
          if (header == 0 || !memory::IsPages(header)) return;
          known.push_back({header, 52});
          pages.push_back(header);
          const uint32_t data = guest::LoadU32(h.base, header_at + 4);
          known.push_back({data, data_bytes});
          physical.push_back(data);
        };
        texture(first0 + 6684,
                TextureBytes(h.base, cm::kSheetFormat, guest::LoadU32(h.base, cm::kVinylSheetWidth),
                             guest::LoadU32(h.base, cm::kVinylSheetWidth + 4)));
        texture(first0 + 0x3000 * 6 + 3728, 1024);
        for (uint32_t p = 0; p < 7; p++) {
          for (uint32_t at : {192u, 3744u, 3760u, 3968u}) {
            const uint32_t word = guest::LoadU32(h.base, first0 + 0x3000 * p + at);
            if (word != 0 && memory::IsPages(word) &&
                std::find(pages.begin(), pages.end(), word) == pages.end()) {
              known.push_back({word, 1});
              pages.push_back(word);
            }
          }
        }
        Addresses(out[v], h.base, block, kBytes, known);
        for (size_t i = 0; i + 1 < known.size(); i++) {
          if (known[i].bytes == 52) {
            Addresses(out[v], h.base, known[i].address, 52, known);
            out[v].Bytes(Read(h.base, known[i + 1].address, known[i + 1].bytes));
          }
        }
        out[v].Word(uint32_t(loads->calls().size()));
        for (const uint32_t word : loads->calls()) Address(out[v], word, known);
        loads.reset();
        for (const uint32_t at : {buffer_a, buffer_a + kBufferA - 256, buffer_b,
                                  buffer_b + kBufferB - 256}) {
          out[v].Bytes(Read(h.base, at, 256));
        }
        for (const Global& g : kGlobals) out[v].Bytes(Read(h.base, g.address, g.bytes));
        out[v].Word(t.r3.u32);
        out[v].Word(uint32_t(t.r3.u64 >> 32));
        for (const uint32_t a : pages) memory::FreePages(a);
        for (const uint32_t a : physical) memory::FreePhysical(a);
        for (size_t i = 0; i < std::size(kGlobals); i++) {
          Write(h.base, kGlobals[i].address, kept[i].data(), kGlobals[i].bytes);
        }
      }
      results.Check(out[0], out[1], what);
    }
    results.Report();
  }
  memory::Free(sounds);
  memory::Free(allocation);
}

void CarModels(Context& h) {
  const uint32_t allocation = memory::Alloc(kBlockBytes + 16, 0);
  const uint32_t block = (allocation + 15) & ~15u;
  Slots(h, block);
  TeamEmblems(h);
  Loads(h, block);
  if (hooks::NativeHeapActive()) {
    Exteriors(h, block);
    ReloadDecalCases(h, block);
    SceneReloadDecalCases(h, block);
  }
  DeferReleases(h, block);
  Releases(h, block);
  Vinyls(h, block);
  memory::Free(allocation);
  if (hooks::NativeHeapActive()) {
    ScenePoolsSetUps(h);
    SecondSetUps(h);
    SetUpBCases(h);
    SceneSetUpCases(h);
  }
}

}  // namespace harness
