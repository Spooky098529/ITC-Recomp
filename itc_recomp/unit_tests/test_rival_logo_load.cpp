// The rival logo's load (RivalLogo::LoadXpr sub_82211878 and its callback
// sub_822117B8, src/lifted/batch_012.cpp; docs/race-conditions.md, R5), the
// real functions copied by extract_lifted.py.
//
// The main thread queues the load; the loader thread runs the callback, which
// sets 0x10 (loaded) in the holder's flags. LoadXpr once changed the same
// flags after queuing: when the callback ran between its read and its write,
// 0x10 was lost, and the rival intro waited for it forever.
//
// The callback is run here at every point the loader could: as the load is
// queued, after each of LoadXpr's memory accesses from then on, and after it
// has returned.

#include "unit_tests/environment.h"
#include "unit_tests/framework.h"
#include "unit_tests/traced_memory.h"

#include "guest.h"
#include "lifted/entries.h"
#include "lifted/functions.h"
#include "memory/heap.h"

#include <cstdint>
#include <format>
#include <string>

namespace unit_tests {
namespace {

constexpr uint32_t kHolderBytes = 72;
constexpr uint32_t kXpr = 4, kFlags = 28, kTexture0 = 32, kTexture1 = 44;  // the holder's
constexpr uint32_t kSettingUp = 0x8, kLoaded = 0x10;                       // its flags
constexpr uint32_t kCallback = 0x822117B8;
constexpr uint32_t kArchive = 0x826A5134;  // the word LoadXpr passes as the archive
constexpr uint32_t kAsset = 0x1234;
constexpr uint32_t kTexture = 0x5000;      // GetTexture's answers: + the index
constexpr uint32_t kAfterReturn = 0xFFFFFFFFu;

struct Load {
  uint32_t holder = 0;
  uint32_t finish_after = 0;  // LoadXpr's accesses since queuing, or kAfterReturn
  uint32_t accesses = 0;
  int queued = 0;
  int finished = 0;
  lifted::Args request;
};
Load* g_load = nullptr;

// The loader thread's side: the request's callback, on a stack of its own.
void Finish() {
  g_load->finished++;
  const uint64_t stack = Frame() - 0x2000;
  lifted::f822117B8(stack, 0, 0, 0, uint32_t(g_load->request.r[3]), 0, 0, 0, 0.0);
}

void AfterLoadXprAccess() {
  if (g_load->queued == 0 || g_load->finished != 0) {
    return;
  }
  if (++g_load->accesses == g_load->finish_after) {
    Finish();
  }
}

// LoadXpr with the loader finishing at one point. False once that point is
// past LoadXpr's last access (nothing was finished).
bool RunWithLoaderAt(uint32_t finish_after, const std::string& when) {
  Load load;
  load.holder = memory::Alloc(kHolderBytes, 0);
  load.finish_after = finish_after;
  for (uint32_t i = 0; i < kHolderBytes; i += 4) {
    guest::StoreU32(load.holder + i, 0);
  }
  guest::StoreU32(load.holder + kFlags, 2);  // as RivalLogo::InitXpr leaves them
  g_load = &load;
  g_after_access = AfterLoadXprAccess;
  lifted::f82211878(Frame(), 0, load.holder, kAsset, 0);
  g_after_access = nullptr;
  const bool reached = load.finished != 0;
  if (finish_after == kAfterReturn) {
    Finish();
  }
  if (reached || finish_after == kAfterReturn) {
    CHECK_EQ(load.queued, 1, when + ": the load queued once");
    CHECK_EQ(load.finished, 1, when + ": the callback run once");
    CHECK_EQ(uint32_t(load.request.r[0]), kAsset, when + ": the asset asked for");
    CHECK_EQ(uint32_t(load.request.r[1]), guest::LoadU32(kArchive), when + ": the archive");
    CHECK_EQ(uint32_t(load.request.r[2]), kCallback, when + ": the callback");
    CHECK_EQ(uint32_t(load.request.r[3]), load.holder, when + ": the callback's argument");
    const uint32_t flags = guest::LoadU32(load.holder + kFlags);
    CHECK((flags & kLoaded) != 0, std::format("{}: loaded kept (flags {:#x})", when, flags));
    CHECK((flags & kSettingUp) == 0, std::format("{}: set-up over (flags {:#x})", when, flags));
    CHECK_EQ(guest::LoadU32(load.holder + kTexture0), kTexture + 0, when + ": texture 0");
    CHECK_EQ(guest::LoadU32(load.holder + kTexture1), kTexture + 1, when + ": texture 1");
  }
  g_load = nullptr;
  memory::Free(load.holder);
  return reached;
}

}  // namespace

TEST(rival_logo_loaded_is_never_lost) {
  RunWithLoaderAt(0, "the loader done as the load is queued");
  uint32_t points = 0;
  while (RunWithLoaderAt(points + 1,
                         std::format("the loader done {} accesses after queuing", points + 1))) {
    points++;
    if (points > 1000) {
      Fail("LoadXpr doesn't end", __FILE__, __LINE__);
      break;
    }
  }
  CHECK(points > 0, "LoadXpr's accesses after queuing are seen");
  RunWithLoaderAt(kAfterReturn, "the loader done after LoadXpr");
}

}  // namespace unit_tests

// --- What the two functions call ---

namespace lifted::entry {

// Archive::Load: the request kept, the loader free to run from here.
Result e8209DE48(const Args& args) {
  using namespace unit_tests;
  g_load->queued++;
  g_load->request = args;
  if (g_load->finish_after == 0) {
    Finish();
  }
  return {};
}

// XPR::Create, on the holder's XPR (+4).
Result e82596F68(const Args& args) {
  using namespace unit_tests;
  CHECK_EQ(uint32_t(args.r[0]), g_load->holder + kXpr, "XPR::Create's object");
  return {};
}

// XPR::GetTexture: r4 the index.
Result e82597118(const Args& args) {
  return {unit_tests::kTexture + uint32_t(args.r[1])};
}

// XMemSet.
Result e822962B0(const Args& args) {
  for (uint32_t i = 0; i < uint32_t(args.r[2]); i++) {
    guest::StoreU8(uint32_t(args.r[0]) + i, uint8_t(args.r[1]));
  }
  return {args.r[0]};
}

// Texture::GetLevelDesc: the size isn't looked at.
Result e822A5B78(const Args&) {
  return {};
}

}  // namespace lifted::entry
