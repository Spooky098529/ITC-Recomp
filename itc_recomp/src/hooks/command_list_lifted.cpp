// The lifted functions that wrote the command list's slots, made native over
// their dispatch entries now that the slots are host order
// (src/command_list/command_list.h, "The slots in host byte order"): a
// lifted (recompiled) function stores 360 order, so none may write a slot.
// Each body here is its lifted body (src/lifted/batch_*.cpp, written by
// tools/lift.py from generated/) step for step, with the same calls and the
// same registers passed on, and only the slot stores changed to the
// command_list helpers: words with command_list::Store, the chunk kinds'
// and the DrawVerticesUP item's halfwords with command_list::StoreU16 (the
// 360 layout's offsets). Everything else (the stack frames' back chains, the
// game objects read) stays as the lifted body has it.
//
// For these entries to run, the lifted functions must leave the batches'
// registration tables (as "Host-order plan, last pass" did for others: the
// registration lines taken out of the batch, `tools/lift.py reemit`, then
// `tools/entry_list.py` after a build): until then a batch registers the
// same address, and lifted::RegisterEntry keeps the first.
//
// Never seen in play, so the frame's paths are unchanged: Movie::OnTick
// runs while a movie plays, Accessory::RecordEntry from the native
// AccessoryDrawShape (src/hooks/render_queue.cpp), sub_821356B0 never ran
// (a post effect's record), DebugText's draw (sub_8258C3A8) never ran.

#include "hooks/native_entry.h"

#include "base/log.h"
#include "command_list/command_list.h"
#include "guest.h"
#include "lifted/entries.h"
#include "lifted/lifted.h"
#include "lifted/names.h"
#include "lifted/regs.h"
#include "lifted/sdk.h"
#include "schema/movies.h"

#include <cstdint>
#include <initializer_list>

namespace {

namespace cl = command_list;

// The lifted bodies' call arguments (LIFTED_ARGS in src/lifted/batch_*.cpp):
// every argument register, the return address and r31.
#define CL_LIFTED_ARGS(lr, r31)                                                    \
  lifted::Args {                                                                   \
    r1, r13, {r3, r4, r5, r6, r7, r8, r9, r10},                                    \
        {f1, f2, f3, f4, f5, f6, f7, f8, f9, f10, f11, f12, f13}, {}, uint32_t(lr), \
        uint32_t(r31)                                                              \
  }

// The 360-order float at a guest address, as a lifted lfs loads it.
double LoadSingle(uint32_t address) {
  lifted::ScalarFloatMode();
  lifted::Temp temp{};
  temp.u32 = guest::LoadU32(address);
  return double(temp.f32);
}

// sub_820AE688 Movie::OnTick (r3 = the movie): while the movie is in state 2
// or 3, records its frame: command 28 [28, the movie] in a chunk of its own,
// then a chunk head of kind 0 (singles) with the chunk's slot count less 1
// at +8, handed to the queue the framework's interface gives (slot 4, key
// 168, f1 = [0x82000A34]).
lifted::Result MovieOnTick(uint64_t r1, uint64_t r13, uint64_t r3, uint64_t r4, uint64_t r5,
                           uint64_t r6, uint64_t r7, uint64_t r8, uint64_t r9, uint64_t r10,
                           double f1) {
  ITC_NATIVE_RUNNING("sub_820AE688 Movie::OnTick");
  uint64_t r11 = 0, r28 = 0, r29 = 0, r30 = 0, r31 = 0, ctr = 0;
  const double f2 = 0.0, f3 = 0.0, f4 = 0.0, f5 = 0.0, f6 = 0.0, f7 = 0.0, f8 = 0.0, f9 = 0.0,
               f10 = 0.0, f11 = 0.0, f12 = 0.0, f13 = 0.0;
  // stwu r1,-128(r1)
  const uint32_t ea = uint32_t(r1) - 128;
  guest::StoreU32(ea, uint32_t(r1));
  r1 = (r1 & 0xFFFFFFFF00000000ull) | ea;
  r29 = r3;
  r11 = schema::Movie(uint32_t(r29)).state_bits();
  if (int32_t(r11) == 2 || int32_t(r11) == 3) {
    // The framework's interface's slot 3, its slot 1 (the command list) and
    // slot 2 (the queue).
    r3 = schema::Movie(uint32_t(r29)).framework_interface_bits();
    r11 = guest::LoadU32(lifted::VtableWord(uint32_t(r3)) + 12);
    ctr = r11;
    { const lifted::Result o = lifted::Call(uint32_t(ctr), CL_LIFTED_ARGS(0x820AE6C0, r31)); r3 = o.r3; f1 = o.f1; }
    r31 = r3;
    r11 = guest::LoadU32(lifted::VtableWord(uint32_t(r31)) + 4);
    ctr = r11;
    { const lifted::Result o = lifted::Call(uint32_t(ctr), CL_LIFTED_ARGS(0x820AE6D4, r31)); r3 = o.r3; f1 = o.f1; }
    r11 = lifted::VtableWord(uint32_t(r31));
    r30 = r3;
    r3 = r31;
    r11 = guest::LoadU32(uint32_t(r11) + 8);
    ctr = r11;
    { const lifted::Result o = lifted::Call(uint32_t(ctr), CL_LIFTED_ARGS(0x820AE6EC, r31)); r3 = o.r3; f1 = o.f1; }
    r28 = r3;
    r3 = r30;
    { const lifted::Result o = game::CommandList::OpenChunk(CL_LIFTED_ARGS(0x820AE6F8, r31)); r3 = o.r3; f1 = o.f1; }
    r4 = 1;
    r3 = r30;
    { const lifted::Result o = game::CommandList::AllocateSlots(CL_LIFTED_ARGS(0x820AE704, r31)); r3 = o.r3; f1 = o.f1; }
    r31 = r3;  // the chunk's head
    r4 = 1;
    r3 = r30;
    { const lifted::Result o = game::CommandList::AllocateSlots(CL_LIFTED_ARGS(0x820AE714, r31)); r3 = o.r3; f1 = o.f1; }
    r11 = r3;
    r10 = 28;
    r3 = r30;
    // Command 28: [28, the movie] (host order).
    cl::Store(uint32_t(r11) + 4, uint32_t(r29));
    cl::Store(uint32_t(r11) + 0, uint32_t(r10));
    { const lifted::Result o = game::CommandList::CloseChunk(CL_LIFTED_ARGS(0x820AE72C, r31)); r3 = o.r3; f1 = o.f1; }
    r29 = 0;
    r3 = r30;
    // The head: the kind halfwords +0 and +2 (0: singles), the link +4.
    cl::StoreU16(uint32_t(r31) + 0, uint16_t(r29));
    cl::StoreU16(uint32_t(r31) + 2, uint16_t(r29));
    cl::Store(uint32_t(r31) + 4, uint32_t(r29));
    { const lifted::Result o = game::CommandList::ChunkSlots(CL_LIFTED_ARGS(0x820AE744, r31)); r3 = o.r3; f1 = o.f1; }
    r11 = r3;
    cl::Store(uint32_t(r31) + 12, uint32_t(r29));
    r10 = uint64_t(int64_t(-2113929216));  // lis r10,-32256
    r11 = uint64_t(int64_t(r11) - 1);
    r5 = 168;
    r4 = r31;
    r3 = r28;
    f1 = LoadSingle(uint32_t(r10) + 2612);
    // The singles' count (+8): the chunk's slots less the head.
    cl::Store(uint32_t(r31) + 8, uint32_t(r11));
    r11 = guest::LoadU32(lifted::VtableWord(uint32_t(r28)) + 16);
    ctr = r11;
    { const lifted::Result o = lifted::Call(uint32_t(ctr), CL_LIFTED_ARGS(0x820AE778, r31)); r3 = o.r3; f1 = o.f1; }
  }
  return {r3, f1};
}

// sub_820EF4E8 Accessory::RecordEntry (r4, r5, r6: three chunks' first
// slots; the list [0x8296B918]): three chunk heads back to back, kinds 3, 3
// and 4 (out of line, the last one last) linking to r4, r5 and r6; r3 the
// first head.
lifted::Result AccessoryRecordEntry(uint64_t r1, uint64_t r13, uint64_t r4, uint64_t r5,
                                    uint64_t r6, uint64_t r7, uint64_t r8, uint64_t r9,
                                    double f1) {
  ITC_NATIVE_RUNNING("sub_820EF4E8 Accessory::RecordEntry");
  uint64_t r3 = 0, r10 = 0, r11 = 0, r26 = 0, r27 = 0, r28 = 0, r29 = 0, r30 = 0, r31 = 0;
  const double f2 = 0.0, f3 = 0.0, f4 = 0.0, f5 = 0.0, f6 = 0.0, f7 = 0.0, f8 = 0.0, f9 = 0.0,
               f10 = 0.0, f11 = 0.0, f12 = 0.0, f13 = 0.0;
  // stwu r1,-144(r1)
  const uint32_t ea = uint32_t(r1) - 144;
  guest::StoreU32(ea, uint32_t(r1));
  r1 = (r1 & 0xFFFFFFFF00000000ull) | ea;
  r31 = uint64_t(int64_t(-2104033280));  // lis r31,-32105
  r29 = r4;
  r28 = r5;
  r27 = r6;
  r3 = guest::LoadU32(uint32_t(r31) + -18152);
  { const lifted::Result o = game::CommandList::OpenChunk(CL_LIFTED_ARGS(0x820EF50C, r31)); r3 = o.r3; f1 = o.f1; }
  r4 = 1;
  r3 = guest::LoadU32(uint32_t(r31) + -18152);
  { const lifted::Result o = game::CommandList::AllocateSlots(CL_LIFTED_ARGS(0x820EF518, r31)); r3 = o.r3; f1 = o.f1; }
  r30 = r3;
  r26 = 3;
  r4 = 1;
  cl::Store(uint32_t(r30) + 4, uint32_t(r29));
  cl::StoreU16(uint32_t(r30) + 2, uint16_t(r26));
  r3 = guest::LoadU32(uint32_t(r31) + -18152);
  { const lifted::Result o = game::CommandList::AllocateSlots(CL_LIFTED_ARGS(0x820EF534, r31)); r3 = o.r3; f1 = o.f1; }
  r4 = 1;
  cl::StoreU16(uint32_t(r3) + 2, uint16_t(r26));
  cl::Store(uint32_t(r3) + 4, uint32_t(r28));
  r3 = guest::LoadU32(uint32_t(r31) + -18152);
  { const lifted::Result o = game::CommandList::AllocateSlots(CL_LIFTED_ARGS(0x820EF548, r31)); r3 = o.r3; f1 = o.f1; }
  r11 = 4;
  cl::Store(uint32_t(r3) + 4, uint32_t(r27));
  cl::StoreU16(uint32_t(r3) + 2, uint16_t(r11));
  r3 = guest::LoadU32(uint32_t(r31) + -18152);
  { const lifted::Result o = game::CommandList::CloseChunk(CL_LIFTED_ARGS(0x820EF55C, r31)); r3 = o.r3; f1 = o.f1; }
  r3 = r30;
  return {r3, f1};
}

// sub_821356B0 (a post effect's record, a slot of a vtable in the image's
// .rdata; never seen in play; r3 = the effect): one chunk of
// the effect's resolve, its states, the shared shader pair 7, its quad (in
// the effect's own vertex buffer: 360 order, outside the list) drawn by
// DrawVerticesUP, its end states and the end command 36, handed to the
// queue (slot 4, f1 = [0x82000A34], key the effect's +8); the effect's +40
// = 0.
lifted::Result PostEffect821356B0(uint64_t r1, uint64_t r13, uint64_t r3, uint64_t r4,
                                  uint64_t r5, uint64_t r6, uint64_t r7, uint64_t r8,
                                  uint64_t r9, uint64_t r10) {
  ITC_NATIVE_RUNNING("sub_821356B0 (a post effect's record)");
  uint64_t r11 = 0, r23 = 0, r24 = 0, r25 = 0, r26 = 0, r27 = 0, r28 = 0, r29 = 0, r30 = 0,
           r31 = 0, ctr = 0;
  double f1 = 0.0;
  const double f2 = 0.0, f3 = 0.0, f4 = 0.0, f5 = 0.0, f6 = 0.0, f7 = 0.0, f8 = 0.0, f9 = 0.0,
               f10 = 0.0, f11 = 0.0, f12 = 0.0, f13 = 0.0;
  // stwu r1,-160(r1)
  const uint32_t ea = uint32_t(r1) - 160;
  guest::StoreU32(ea, uint32_t(r1));
  r1 = (r1 & 0xFFFFFFFF00000000ull) | ea;
  r25 = uint64_t(int64_t(-2106851328));  // lis r25,-32148
  r28 = r3;
  r3 = guest::LoadU32(uint32_t(r25) + -21600);
  r11 = guest::LoadU32(lifted::VtableWord(uint32_t(r3)) + 32);
  ctr = r11;
  { const lifted::Result o = lifted::Call(uint32_t(ctr), CL_LIFTED_ARGS(0x821356D8, r31)); r3 = o.r3; f1 = o.f1; }
  r11 = guest::LoadU32(lifted::VtableWord(uint32_t(r3)) + 4);
  ctr = r11;
  { const lifted::Result o = lifted::Call(uint32_t(ctr), CL_LIFTED_ARGS(0x821356E8, r31)); r3 = o.r3; f1 = o.f1; }
  r31 = r3;  // the command list
  { const lifted::Result o = game::CommandList::OpenChunk(CL_LIFTED_ARGS(0x821356F0, r31)); r3 = o.r3; f1 = o.f1; }

  // One slot (allocated with r4 = 1 and r3 = the list, its address in r3).
  auto allocate = [&](uint32_t lr) {
    r4 = 1;
    r3 = r31;
    const lifted::Result o = game::CommandList::AllocateSlots(CL_LIFTED_ARGS(lr, r31));
    r3 = o.r3;
    f1 = o.f1;
    return uint32_t(r3);
  };
  // A command slot's words (host order), in the lifted body's store order.
  struct Word {
    uint32_t offset, value;
  };
  auto words = [&](uint32_t slot, std::initializer_list<Word> list) {
    for (const Word& w : list) {
      cl::Store(slot + w.offset, w.value);
    }
  };

  r4 = 1;
  r3 = r31;
  { const lifted::Result o = game::CommandList::AllocateSlots(CL_LIFTED_ARGS(0x821356FC, r31)); r3 = o.r3; f1 = o.f1; }
  r27 = r3;  // the chunk's head
  r11 = 5;
  r30 = 0;
  r8 = 0;
  r7 = 0;
  r6 = 0;
  cl::StoreU16(uint32_t(r27) + 2, uint16_t(r11));  // kind 5 (inline, last)
  r4 = r31;
  cl::Store(uint32_t(r27) + 4, uint32_t(r30));
  r3 = r28;
  r11 = guest::LoadU32(uint32_t(r28) + 8064);
  r5 = guest::LoadU32(uint32_t(r11) + 24);
  { const lifted::Result o = game::PostEffect::RecordResolve(CL_LIFTED_ARGS(0x82135730, r31)); r3 = o.r3; f1 = o.f1; }

  r29 = 1;
  r11 = allocate(0x8213573C);
  r10 = 29;
  words(uint32_t(r11), {{8, uint32_t(r30)}, {0, uint32_t(r10)}, {4, uint32_t(r29)}});
  r11 = allocate(0x82135760);
  r10 = 143;
  words(uint32_t(r11), {{0, uint32_t(r10)}});
  r11 = allocate(0x82135778);
  r10 = 10;
  words(uint32_t(r11), {{4, uint32_t(r29)}, {0, uint32_t(r10)}, {8, uint32_t(r30)}});
  r11 = allocate(0x82135798);
  r10 = uint64_t(int64_t(-2106851328));
  r4 = r31;
  r3 = r28;
  r10 = guest::LoadU32(uint32_t(r10) + 23996);
  words(uint32_t(r11), {{0, uint32_t(r10)}});
  { const lifted::Result o = game::PostEffect::RecordBeginStates(CL_LIFTED_ARGS(0x821357B4, r31)); r3 = o.r3; f1 = o.f1; }

  r11 = allocate(0x821357C0);
  r10 = 4;
  words(uint32_t(r11), {{4, uint32_t(r29)}, {0, uint32_t(r10)}, {8, uint32_t(r30)}});
  r11 = allocate(0x821357E0);
  cl::Store(uint32_t(r11) + 0, uint32_t(r30));
  r10 = guest::LoadU32(uint32_t(r28) + 8064);
  r10 = guest::LoadU32(uint32_t(r10) + 24);
  cl::Store(uint32_t(r11) + 4, uint32_t(r10));
  r11 = allocate(0x82135800);
  r26 = 2;
  r24 = 3;
  words(uint32_t(r11), {{8, uint32_t(r30)}, {0, uint32_t(r26)}, {4, uint32_t(r24)}});
  r11 = allocate(0x82135824);
  r10 = 20;
  words(uint32_t(r11), {{0, uint32_t(r30)}, {4, uint32_t(r10)}, {8, uint32_t(r29)}});
  r11 = allocate(0x82135844);
  r10 = 16;
  words(uint32_t(r11), {{0, uint32_t(r30)}, {4, uint32_t(r10)}, {8, uint32_t(r29)}});
  r11 = allocate(0x82135864);
  r10 = 24;
  words(uint32_t(r11), {{0, uint32_t(r30)}, {4, uint32_t(r10)}, {8, uint32_t(r26)}});
  r11 = allocate(0x82135884);
  words(uint32_t(r11), {{0, uint32_t(r29)}, {4, uint32_t(r29)}, {8, uint32_t(r30)}});
  r11 = allocate(0x821358A0);
  r10 = 60;
  words(uint32_t(r11), {{4, uint32_t(r30)}, {0, uint32_t(r10)}});
  r11 = allocate(0x821358BC);
  words(uint32_t(r11), {{0, uint32_t(r24)}, {4, uint32_t(r29)}, {8, uint32_t(r30)}});
  allocate(0x821358D8);
  r11 = 65536 | 1;
  cl::Store(uint32_t(r3) + 0, uint32_t(r30));
  cl::Store(uint32_t(r3) + 4, uint32_t(r11));
  r4 = 1;
  r11 = allocate(0x821358F4);
  r23 = 8;
  words(uint32_t(r11), {{4, uint32_t(r29)}, {0, uint32_t(r23)}, {8, uint32_t(r30)}});
  r26 = allocate(0x82135914);
  r3 = 7;
  { const lifted::Result o = lifted::entry::e825896D8(CL_LIFTED_ARGS(0x82135920, r31)); r3 = o.r3; f1 = o.f1; }
  r11 = r3;
  cl::Store(uint32_t(r26) + 0, uint32_t(r11));  // the shared vertex shader 7
  r11 = allocate(0x82135934);
  r10 = 9;
  words(uint32_t(r11), {{0, uint32_t(r10)}, {4, uint32_t(r29)}, {8, uint32_t(r30)}});
  r26 = allocate(0x82135954);
  r3 = 7;
  { const lifted::Result o = lifted::entry::e82589700(CL_LIFTED_ARGS(0x82135960, r31)); r3 = o.r3; f1 = o.f1; }
  cl::Store(uint32_t(r26) + 0, uint32_t(r3));  // the shared pixel shader 7

  // The quad's two sizes from the global [0x82E6D088]'s slot 7, slot 3
  // (+300, +296), then PostEffect::AddQuad into the effect's own buffer.
  r26 = uint64_t(int64_t(-2107179008));  // lis r26,-32153
  r3 = guest::LoadU32(uint32_t(r26) + -12152);
  r11 = guest::LoadU32(lifted::VtableWord(uint32_t(r3)) + 28);
  ctr = r11;
  { const lifted::Result o = lifted::Call(uint32_t(ctr), CL_LIFTED_ARGS(0x8213597C, r31)); r3 = o.r3; f1 = o.f1; }
  r11 = guest::LoadU32(lifted::VtableWord(uint32_t(r3)) + 12);
  ctr = r11;
  { const lifted::Result o = lifted::Call(uint32_t(ctr), CL_LIFTED_ARGS(0x8213598C, r31)); r3 = o.r3; f1 = o.f1; }
  r11 = r3;
  r3 = guest::LoadU32(uint32_t(r26) + -12152);
  r26 = guest::LoadU32(uint32_t(r11) + 300);
  r10 = guest::LoadU32(lifted::VtableWord(uint32_t(r3)) + 28);
  ctr = r10;
  { const lifted::Result o = lifted::Call(uint32_t(ctr), CL_LIFTED_ARGS(0x821359A8, r31)); r3 = o.r3; f1 = o.f1; }
  r11 = guest::LoadU32(lifted::VtableWord(uint32_t(r3)) + 12);
  ctr = r11;
  { const lifted::Result o = lifted::Call(uint32_t(ctr), CL_LIFTED_ARGS(0x821359B8, r31)); r3 = o.r3; f1 = o.f1; }
  r11 = r3;
  r10 = uint64_t(int64_t(-2113863680));  // lis r10,-32255
  r7 = 0;
  r5 = r26;
  r3 = r28;
  r4 = guest::LoadU32(uint32_t(r11) + 296);
  f1 = LoadSingle(uint32_t(r10) + -30676);
  { const lifted::Result o = game::PostEffect::AddQuad(CL_LIFTED_ARGS(0x821359D8, r31)); r3 = o.r3; f1 = o.f1; }
  r26 = r3;  // the quad's vertices (the effect's buffer, 360 order)

  r11 = allocate(0x821359E8);
  r10 = 19;
  words(uint32_t(r11), {{4, uint32_t(r29)}, {0, uint32_t(r10)}, {8, uint32_t(r30)}});
  // Command 19's item: [type 8, u16 count 3, u16 stride 40, the vertices].
  r11 = allocate(0x82135A08);
  r10 = 40;
  r4 = r31;
  r3 = r28;
  cl::Store(uint32_t(r11) + 0, uint32_t(r23));
  cl::StoreU16(uint32_t(r11) + 4, uint16_t(r24));
  cl::StoreU16(uint32_t(r11) + 6, uint16_t(r10));
  cl::Store(uint32_t(r11) + 8, uint32_t(r26));
  { const lifted::Result o = game::PostEffect::RecordEndStates(CL_LIFTED_ARGS(0x82135A2C, r31)); r3 = o.r3; f1 = o.f1; }

  r11 = allocate(0x82135A38);
  r10 = 36;  // the end
  r3 = r31;
  words(uint32_t(r11), {{4, uint32_t(r30)}, {0, uint32_t(r10)}, {8, uint32_t(r30)}});
  { const lifted::Result o = game::CommandList::CloseChunk(CL_LIFTED_ARGS(0x82135A54, r31)); r3 = o.r3; f1 = o.f1; }

  // The queue (the same global's slot 8, its slot 2), slot 4: Add(head,
  // the effect's +8, f1 = [0x82000A34]).
  r3 = guest::LoadU32(uint32_t(r25) + -21600);
  r11 = guest::LoadU32(lifted::VtableWord(uint32_t(r3)) + 32);
  ctr = r11;
  { const lifted::Result o = lifted::Call(uint32_t(ctr), CL_LIFTED_ARGS(0x82135A68, r31)); r3 = o.r3; f1 = o.f1; }
  r11 = guest::LoadU32(lifted::VtableWord(uint32_t(r3)) + 8);
  ctr = r11;
  { const lifted::Result o = lifted::Call(uint32_t(ctr), CL_LIFTED_ARGS(0x82135A78, r31)); r3 = o.r3; f1 = o.f1; }
  r11 = uint64_t(int64_t(-2113929216));  // lis r11,-32256
  r5 = guest::LoadU32(uint32_t(r28) + 8);
  r4 = r27;
  f1 = LoadSingle(uint32_t(r11) + 2612);
  r11 = guest::LoadU32(lifted::VtableWord(uint32_t(r3)) + 16);
  ctr = r11;
  { const lifted::Result o = lifted::Call(uint32_t(ctr), CL_LIFTED_ARGS(0x82135A98, r31)); r3 = o.r3; f1 = o.f1; }
  guest::StoreU32(uint32_t(r28) + 40, uint32_t(r30));
  return {r3, f1};
}

#undef CL_LIFTED_ARGS

}  // namespace

// The entries over the lifted functions' dispatch addresses (see the top:
// the batches must stop registering them).
ITC_NATIVE_ENTRY_ALWAYS(820AE688) {
  const lifted::Args a = ctx.ToArgs();
  ctx.Apply(MovieOnTick(a.r1, a.r13, a.r[0], a.r[1], a.r[2], a.r[3], a.r[4], a.r[5], a.r[6],
                        a.r[7], a.f[0]));
}

// Also called straight by the native AccessoryDrawShape
// (src/hooks/render_queue.cpp), which must call this entry
// (lifted::entry::e820EF4E8) instead of the lifted lifted::f820EF4E8.
ITC_NATIVE_ENTRY_ALWAYS(820EF4E8) {
  const lifted::Args a = ctx.ToArgs();
  ctx.Apply(AccessoryRecordEntry(a.r1, a.r13, a.r[1], a.r[2], a.r[3], a.r[4], a.r[5], a.r[6],
                                 a.f[0]));
}

ITC_NATIVE_ENTRY_ALWAYS(821356B0) {
  const lifted::Args a = ctx.ToArgs();
  ctx.Apply(PostEffect821356B0(a.r1, a.r13, a.r[0], a.r[1], a.r[2], a.r[3], a.r[4], a.r[5],
                               a.r[6], a.r[7]));
}

// sub_8258C3A8, DebugText's draw (from DebugText's vtable slot 1,
// sub_82090F88, a printf drawn with the debug font when its job's state is
// 3: never ran): it records its text's quads through the lifted
// sub_8258BFA0 and sub_8258C0B8 in 360 order. Not ported: the program
// stops, named, rather than break the frame. sub_82090F88 (lifted) calls it
// directly, so this takes over only once lift.py emits that call to this
// entry (entries.h lists it after tools/entry_list.py).
ITC_NATIVE_ENTRY_ALWAYS(8258C3A8) {
  command_list::HostOrderStop("DebugText's draw (sub_8258C3A8, lifted, never seen in play)");
}
