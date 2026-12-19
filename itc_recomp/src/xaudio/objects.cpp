// XAudio's factory objects as plain C++ (objects.h;
// docs/functions/xaudio-objects.md). Built with strict floating point and no
// contraction (CMakeLists.txt), so each rounding is the one written; the
// adapters turn the host's flush to zero off before float work, as the
// translated code does.

#include "xaudio/objects.h"
#include "base/flags.h"
#include "base/fmadds.h"

#include "base/log.h"
#include "c_runtime/math.h"
#include "c_runtime/strings.h"
#include "guest.h"
#include "memory/owner_fields.h"
#include "helpers/clock.h"
#include "schema/car_sounds.h"
#include "schema/xaudio.h"
#include "schema/xaudio_engine.h"
#include "schema/xaudio_objects.h"
#include "xaudio/engine.h"
#include "xaudio/resampler.h"
#include "xaudio/reverb_core.h"
#include "xaudio/kernels_native.h"

#include "base/float_mode.h"
#include "lifted/vector_helpers.h"
#include <simde/x86/sse4.1.h>

#include <bit>
#include <climits>
#include <cmath>
#include <cstring>
#include <memory>
#include <utility>

ITC_FLAG_BOOL(xaudio_accumulate_mixes, true, "Audio",
              "XAudio's mixing threads sum each stage's voices into their targets in a sum of "
              "their own, added into the target once at the stage's end (faster in itc-compat; "
              "changes the order of the float additions, so not bit for bit)");

namespace xaudio {

using schema::CodecBase;
using schema::CodecStateOut;
using schema::ConverterState;
using schema::FactoryInfoOut;
using schema::FactoryObjectOut;
using schema::FactorySizeOut;
using schema::I3dl2Reverb;
using schema::MatrixEntry;
using schema::MatrixLevel;
using schema::MatrixLevels;
using schema::MatrixVtable;
using schema::NativeReverbParams;
using schema::PacketEntry;
using schema::PacketList;
using schema::PacketLists;
using schema::PacketNode;
using schema::PcmCodec;
using schema::Reverb;
using schema::ReverbCore;
using schema::ReverbParameterData;
using schema::VolumeMeter;
using schema::XAudioCodec;
using schema::XAudioMatrix;
using schema::XAudioObject;
using schema::XAudioObjectDescriptor;
using schema::XAudioPacket;
using schema::XAudioRegionPacket;
using schema::XaudioObjectsGlobals;
using schema::XmaCodec;
using schema::XAudioBufferFormatOut;
using schema::XAudioBumpAllocator;

namespace {

using Fpscr = ::base::FloatMode;

Regs Args(std::initializer_list<uint64_t> r) {
  Regs regs;
  for (const uint64_t value : r) {
    regs.r[regs.count++] = value;
  }
  return regs;
}

// The call made at `sp` (a plain C++ function's own frame).
Regs At(uint32_t sp, Regs regs) {
  regs.sp = sp;
  return regs;
}

// The registers the original sets before calling a function whose plain
// C++ runs here instead.
void SetRegs(const GuestCall& call, Regs regs) { call(0, 0, regs); }

uint32_t Below(uint32_t frame, uint32_t bytes) {
  return FrameBelow(frame, bytes);
}

// The allocator's slot +20 (allocate `bytes`): its r3 in full.
uint64_t Allocate(uint32_t allocator, uint64_t bytes, uint32_t return_address,
                  uint32_t sp, const GuestCall& call) {
  call(XAudioBumpAllocator(allocator).vtable().allocate(), return_address,
       At(sp, Args({allocator, bytes})));
  return LastCallR3();
}

// memset (sub_825A71D0) with 0: the same bytes.
void Clear(uint32_t address, uint32_t bytes) {
  guest::ForEachHostPart(address, bytes, [](uint8_t* host, uint32_t, uint32_t part) {
    std::memset(host, 0, part);
  });
}

// memcpy's plain C++, or its original (at `sp`) where that refuses.
void Copy(uint32_t destination, uint32_t source, uint32_t size,
          uint32_t return_address, uint32_t sp, const GuestCall& call) {
  SetRegs(call, Args({destination, source, size}));
  if (!c_runtime::Memcpy(destination, source, size)) {
    call(kMemcpy, return_address, At(sp, Args({destination, source, size})));
  }
}

// A float word copied through a float register (lfs, then stfs): its bits,
// as the translated code leaves them (its conversions there fold away, a
// signaling NaN kept, seen in SetMatrix's harness cases).
void CopyFloat(uint32_t destination, uint32_t source) {
  guest::StoreU32(destination, guest::LoadU32(source));
}

}  // namespace

// --- Sizes ---

uint64_t PcmCodecSize(uint32_t descriptor, uint32_t out) {
  ITC_NATIVE_RUNNING("sub_8246D720 PcmCodec::Size");
  FactorySizeOut(out).set_size(
      XAudioObjectDescriptor(descriptor).packet_count() * 120u + 272u);
  return 0;
}

uint64_t XmaCodecSize(uint32_t descriptor, uint32_t out) {
  ITC_NATIVE_RUNNING("sub_8246B458 XmaCodec::Size");
  const XAudioObjectDescriptor d(descriptor);
  const uint32_t packets = d.packet_count();
  const uint32_t streams = d.format_channels();
  FactorySizeOut(out).set_size(packets * 120u + streams * 88u + 284u);
  return 0;
}

uint64_t CodecSize(uint32_t descriptor, uint32_t out) {
  ITC_NATIVE_RUNNING("sub_82466B78 XAudioCodec::Size");
  const uint8_t type = XAudioObjectDescriptor(descriptor).format_type();
  if (type <= 3) {
    return PcmCodecSize(descriptor, out);
  }
  if (type == 4) {
    return XmaCodecSize(descriptor, out);
  }
  return kENotImpl;
}

uint64_t MatrixSize(uint32_t descriptor, uint32_t out) {
  ITC_NATIVE_RUNNING("sub_82466840 XAudioMatrix::Size");
  const XAudioObjectDescriptor d(descriptor);
  const MatrixLevels matrix = d.matrix_default();
  uint32_t entries = d.matrix_entries();
  if (matrix) {
    // The larger of the two (the original keeps its own count only when
    // it's above the matrix's).
    const uint32_t count = matrix.count();
    if (entries <= count) {
      entries = count;
    }
  }
  FactorySizeOut(out).set_size(entries * 12u + 28u);
  return 0;
}

uint64_t ReverbSize(uint32_t out) {
  ITC_NATIVE_RUNNING("sub_82463B78 Reverb::Size");
  FactorySizeOut(out).set_size(Reverb::kSize);
  return 0;
}

uint64_t MeterSize(uint32_t descriptor, uint32_t out) {
  ITC_NATIVE_RUNNING("sub_825A60E0 VolumeMeter::Size");
  const XAudioObjectDescriptor d(descriptor);
  const int32_t a = int32_t(d.meter_history_length());
  const int32_t b = int32_t(d.meter_channels());
  const uint32_t product = uint32_t(int64_t(a) * int64_t(b));
  FactorySizeOut(out).set_size(product * 12u + 52u);
  return 0;
}

// --- Small accessors ---

uint64_t CodecGetInfo(uint32_t out) {
  ITC_NATIVE_RUNNING("sub_82466E80 XAudioCodec::GetInfo");
  const FactoryInfoOut info(out);
  info.set_info_byte(4);
  info.set_info_halfword(XaudioObjectsGlobals::codec_info_halfword());
  return 0;
}

uint64_t MatrixGetInfo(uint32_t out) {
  ITC_NATIVE_RUNNING("sub_82465BE0 XAudioMatrix::GetInfo");
  const FactoryInfoOut info(out);
  info.set_info_byte(6);
  info.set_info_halfword(0);
  return 0;
}

uint64_t MeterGetInfo(uint32_t out) {
  ITC_NATIVE_RUNNING("sub_825A5778 VolumeMeter::GetInfo");
  const FactoryInfoOut info(out);
  info.set_info_byte(1);
  info.set_info_halfword(1);
  return 0;
}

uint64_t CodecGetState(uint32_t codec, uint32_t out) {
  ITC_NATIVE_RUNNING("sub_8246A920 XAudioCodec::GetState");
  CodecStateOut(out).set_state(CodecBase(codec + 16).state());
  return 0;
}

uint64_t MatrixSetOverwrite(uint32_t matrix, uint32_t overwrite) {
  ITC_NATIVE_RUNNING("sub_82465C08 XAudioMatrix::SetOverwrite");
  XAudioMatrix(matrix).set_overwrite(uint8_t(overwrite));
  return 0;
}

void ReverbSetStereo(uint32_t core, uint32_t stereo) {
  ITC_NATIVE_RUNNING("sub_824679F8 ReverbCore::SetStereo");
  ReverbCore(core).set_stereo(stereo);
}

uint64_t ObjectRelease(uint32_t object, uint32_t frame, const GuestCall& call) {
  ITC_NATIVE_RUNNING("sub_8246CE70 XAudioObject::Release");
  const uint32_t inner = object + 4;
  const XAudioObject o(object);
  const uint64_t count = uint64_t(o.ref_count()) - 1;
  o.set_ref_count(uint32_t(count));
  if (uint32_t(count) != 0) {
    return count;
  }
  call(Method(inner, 12), 0x8246CEA4, At(frame, Args({inner})));
  return 0;
}

// --- The codecs' construction ---

void PacketListsInit(uint32_t lists) {
  ITC_NATIVE_RUNNING("sub_8246E1E0 PacketLists::Init");
  const PacketLists l(lists);
  l.set_queued_next(lists);
  l.set_queued_prev(lists);
  l.set_queued_node_offset(0);
  l.set_free_node_offset(0);
  l.set_free_next(l.free_next_address());
  l.set_free_prev(l.free_next_address());
}

uint64_t CodecBaseConstruct(uint64_t codec_base) {
  ITC_NATIVE_RUNNING("sub_82469920 CodecBase::CodecBase");
  const CodecBase b{uint32_t(codec_base)};
  b.set_vtable(kCodecBaseVtable);
  PacketListsInit(b.queued_next_address());
  return codec_base;
}

uint64_t CodecConstruct(uint64_t inner, uint32_t descriptor) {
  ITC_NATIVE_RUNNING("sub_82466BC8 XAudioCodec::Construct");
  const XAudioCodec c{uint32_t(inner)};
  c.set_vtable(kObjectBaseVtable);
  c.set_ref_count(1);
  c.set_owner(XAudioObjectDescriptor(descriptor).owner());
  CodecBaseConstruct(inner + 12);
  c.set_vtable(kCodecInnerVtable);
  c.set_base_vtable(kCodecInnerBaseVtable);
  return inner;
}

uint64_t PacketListsAlloc(uint64_t lists, uint32_t count, uint32_t allocator,
                          uint32_t frame, const GuestCall& call) {
  ITC_NATIVE_RUNNING("sub_8246E120 PacketLists::Alloc");
  const uint32_t n = count & 0xFF;
  if (n == 0) {
    return lists;
  }
  const PacketLists l{uint32_t(lists)};
  const uint64_t entries =
      Allocate(allocator, uint64_t(n) * PacketEntry::kSize, 0x8246E15C, frame, call);
  l.set_entries(uint32_t(entries));
  const uint32_t free_list = l.free_next_address();
  for (uint32_t i = 0, offset = 0; i < n; i++, offset += PacketEntry::kSize) {
    PacketNode node(l.entries().address + offset);
    node.set_next(node.address);
    node = PacketNode(l.entries().address + offset);
    node.set_prev(node.next());
    // The node at the list's offset (+8) into the entry, at the free list's
    // end.
    node = PacketNode(offset + l.free_node_offset() + l.entries().address);
    node.set_next(free_list);
    node.set_prev(l.free_prev());
    l.set_free_prev(node.address);
    PacketNode(node.prev()).set_next(node.address);
  }
  return entries;
}

uint64_t CodecBaseInit(uint32_t codec_base, uint32_t format, uint32_t count,
                       uint32_t allocator, uint32_t frame, const GuestCall& call) {
  ITC_NATIVE_RUNNING("sub_82469978 CodecBase::Init");
  const CodecBase b(codec_base);
  Copy(b.format_address(), format, 56, 0x8246999C, frame, call);
  CopyFloat(b.volume_address(), 0x82000A30);
  CopyFloat(b.frequency_ratio_address(), 0x82000A30);
  b.set_state(32);
  b.set_block_size(1);
  b.set_block_size_2(1);
  b.set_frames_played(0);
  SetRegs(call, Args({b.queued_next_address(), count, allocator}));
  return PacketListsAlloc(b.queued_next_address(), count, allocator,
                          Below(frame, 112), call);
}

uint64_t CodecInit(uint32_t inner, uint32_t descriptor, uint32_t allocator,
                   uint32_t sp, const GuestCall& call) {
  ITC_NATIVE_RUNNING("sub_82466960 XAudioCodec::Init");
  const XAudioCodec c(inner);
  const XAudioObjectDescriptor d(descriptor);
  c.set_packet_done_callback(d.packet_done_callback());
  c.set_loop_end_callback(d.loop_end_callback());
  const uint32_t extra = d.converter_flags();
  const uint32_t count = d.packet_count();
  SetRegs(call, Args({c.base_vtable_address(), d.format_type_address(), count, extra, allocator}));
  return CodecBaseInit(c.base_vtable_address(), d.format_type_address(), count, allocator,
                       Below(sp, 112), call);
}

uint64_t PcmCodecConstruct(uint64_t object, uint32_t descriptor,
                           uint32_t allocator, uint32_t frame, const GuestCall& call) {
  ITC_NATIVE_RUNNING("sub_8246D750 PcmCodec::PcmCodec");
  const PcmCodec c{uint32_t(object)};
  CodecConstruct(object + 4, descriptor);
  const ConverterState converter(c.converter_input_address());
  c.set_vtable(kPcmCodecVtable);
  c.set_inner_vtable(kPcmCodecInnerVtable);
  c.set_base_vtable(kPcmCodecBaseVtable);
  Clear(converter.address, 76);
  converter.set_kernel(0);
  SetRegs(call, Args({c.address + 4, descriptor, allocator}));
  CodecInit(c.address + 4, descriptor, allocator, frame, call);
  const uint32_t rate = c.sample_rate();
  const double ratio = double(c.frequency_ratio());
  const uint8_t extra = XAudioObjectDescriptor(descriptor).converter_flags();
  const uint8_t channels = c.channels();
  const uint8_t type = c.format_type();
  // The rate's word goes through the frame (std, lfd, fcfid).
  guest::StoreU32(frame + 80, 0);
  guest::StoreU32(frame + 84, rate);
  converter.set_flags(extra);
  uint32_t changed = converter.changed();
  converter.set_format(type);
  changed |= 1;
  converter.set_channels(channels);
  converter.set_changed(changed);
  changed |= 2;
  const double rate_float = double(float(double(int64_t(uint64_t(rate)))));
  const double product = double(float(rate_float * ratio));
  const int64_t fixed = std::isnan(product) ? INT64_MIN
                        : product > double(LLONG_MAX)
                            ? LLONG_MAX
                            : simde_mm_cvttsd_si64(simde_mm_load_sd(&product));
  converter.set_input_rate(uint32_t(fixed));
  converter.set_changed(changed);
  converter.set_output_rate(kSampleRate);
  const uint32_t table_type = converter.format();
  const uint32_t table_channels = converter.channels();
  const uint32_t bytes =
      guest::LoadU32(XaudioObjectsGlobals::sample_bytes_address() + table_type * 4);
  c.set_block_size_2(1);
  c.set_block_size(uint16_t(int64_t(int32_t(bytes)) * int64_t(int32_t(table_channels))));
  return object;
}

namespace {

// The XMA codec's block size (+192): max(1, (vctsxs(2^x x 16) + 15,
// saturating unsigned) >> 4) for x the float at `address` as lvlx loads it
// (its first lane), with the vector unit's flush to zero on and vexptefp as
// the translated code computes it.
uint32_t XmaBlockSize(uint32_t address) {
  const uint32_t csr = Fpscr::getcsr();
  Fpscr::setcsr(csr | uint32_t(Fpscr::FlushMask));
  simde__m128i v0 = simde_mm_set1_epi32(int(0xF));
  const simde__m128i v11 = simde_mm_set1_epi32(int(0x1));
  const simde__m128i line = simde_mm_load_si128(
      reinterpret_cast<const simde__m128i*>(guest::Pointer(address & ~0xFu)));
  const simde__m128i mask = simde_mm_load_si128(
      reinterpret_cast<const simde__m128i*>(&vector_helpers::VectorMaskL[(address & 0xF) * 16]));
  simde__m128 x = simde_mm_castsi128_ps(simde_mm_shuffle_epi8(line, mask));
  asm volatile("" : "+x"(x));
  simde__m128 n = simde_mm_round_ps(x, SIMDE_MM_FROUND_TO_NEG_INF | SIMDE_MM_FROUND_NO_EXC);
  simde__m128 f = simde_mm_sub_ps(x, n);
  simde__m128 p = simde_mm_set1_ps(1.8775767e-3f);
  p = simde_mm_add_ps(simde_mm_mul_ps(p, f), simde_mm_set1_ps(8.9893397e-3f));
  p = simde_mm_add_ps(simde_mm_mul_ps(p, f), simde_mm_set1_ps(5.5826318e-2f));
  p = simde_mm_add_ps(simde_mm_mul_ps(p, f), simde_mm_set1_ps(2.4015361e-1f));
  p = simde_mm_add_ps(simde_mm_mul_ps(p, f), simde_mm_set1_ps(6.9315308e-1f));
  p = simde_mm_add_ps(simde_mm_mul_ps(p, f), simde_mm_set1_ps(1.0f));
  const simde__m128i exp_bits = simde_mm_slli_epi32(
      simde_mm_add_epi32(simde_mm_cvttps_epi32(n), simde_mm_set1_epi32(127)), 23);
  simde__m128 e = simde_mm_mul_ps(p, simde_mm_castsi128_ps(exp_bits));
  simde__m128 scaled = simde_mm_mul_ps(e, simde_mm_set1_ps(16));
  asm volatile("" : "+x"(scaled));
  const simde__m128i fixed = vector_helpers::simde_mm_vctsxs(scaled);
  Fpscr::setcsr(csr);
  v0 = vector_helpers::simde_mm_adds_epu32(fixed, v0);
  v0 = simde_mm_srai_epi32(v0, 4);
  v0 = simde_mm_max_epi32(v0, v11);
  alignas(16) uint32_t lanes[4];
  simde_mm_store_si128(reinterpret_cast<simde__m128i*>(lanes), v0);
  // The first lane (the host's last: the translated code's lanes run
  // backward), splatted and stored by stvewx.
  return lanes[3];
}

}  // namespace

uint64_t XmaCodecConstruct(uint64_t object, uint32_t descriptor,
                           uint32_t allocator, uint32_t frame, const GuestCall& call) {
  ITC_NATIVE_RUNNING("sub_8246C1D0 XmaCodec::XmaCodec");
  const XmaCodec c{uint32_t(object)};
  const XAudioObjectDescriptor d(descriptor);
  CodecConstruct(object + 4, descriptor);
  c.set_xma_object(0);
  c.set_vtable(kXmaCodecVtable);
  c.set_inner_vtable(kXmaCodecInnerVtable);
  c.set_base_vtable(kXmaCodecBaseVtable);
  const uint8_t extra = d.converter_flags();
  c.set_submit_mode(0);
  c.set_converter_flags(extra);
  c.set_unknown_272(0);
  c.set_unknown_276(0);
  c.set_unknown_280(0);
  c.set_unknown_268(0);
  SetRegs(call, Args({c.address + 4, descriptor, allocator}));
  CodecInit(c.address + 4, descriptor, allocator, frame, call);
  const uint32_t streams = c.channels();
  // never above 0x2E8BA2E streams: a byte
  const uint64_t bytes = uint64_t(streams) * ConverterState::kSize;
  const uint64_t array = Allocate(allocator, bytes, 0x8246C27C, frame, call);
  uint32_t first = 0;
  if (uint32_t(array) != 0) {
    for (uint32_t i = 0, entry = uint32_t(array); i < streams; i++, entry += ConverterState::kSize) {
      SetRegs(call, Args({entry, 0, 76}));
      Clear(entry, 76);
      ConverterState(entry).set_kernel(0);
    }
    first = uint32_t(array);
  }
  c.set_streams(first);
  c.set_xma_block_size(XmaBlockSize(d.xma_block_scale_address()));
  Copy(c.format_copy_address(), c.format_address(), 56, 0x8246C308, frame, call);
  c.set_block_size(1);
  c.set_block_size_2(1);
  return object;
}

uint64_t PcmCodecCreate(uint32_t descriptor, uint32_t allocator, uint32_t out,
                        uint32_t frame, const GuestCall& call) {
  ITC_NATIVE_RUNNING("sub_8246DF78 PcmCodec::Create");
  const uint64_t object = Allocate(allocator, PcmCodec::kSize, 0x8246DFA8, frame, call);
  if (uint32_t(object) == 0) {
    return kEOutOfMemory;
  }
  SetRegs(call, Args({object, descriptor, allocator}));
  const uint64_t made =
      PcmCodecConstruct(object, descriptor, allocator, Below(frame, 144), call);
  if (uint32_t(made) == 0) {
    return kEOutOfMemory;
  }
  FactoryObjectOut(out).set_object(uint32_t(made));
  return 0;
}

uint64_t XmaCodecCreate(uint32_t descriptor, uint32_t allocator, uint32_t out,
                        uint32_t frame, const GuestCall& call) {
  ITC_NATIVE_RUNNING("sub_8246CDB0 XmaCodec::Create");
  const uint64_t object = Allocate(allocator, XmaCodec::kSize, 0x8246CDE0, frame, call);
  if (uint32_t(object) == 0) {
    return kEOutOfMemory;
  }
  SetRegs(call, Args({object, descriptor, allocator}));
  const uint64_t made =
      XmaCodecConstruct(object, descriptor, allocator, Below(frame, 160), call);
  const uint32_t codec = uint32_t(made);
  if (codec == 0) {
    return kEOutOfMemory;
  }
  // The XMA object's set-up (slot +120, sub_8246AEE0 in audio.md).
  call(Method(codec, 120), 0x8246CE24, At(frame, Args({made})));
  const uint64_t r3 = LastCallR3();
  if (int32_t(r3) >= 0) {
    FactoryObjectOut(out).set_object(codec);
    return r3;
  }
  call(Method(codec + 4, 12), 0x8246CE50, At(frame, Args({made + 4})));
  return r3;
}

uint64_t CodecCreate(uint32_t descriptor, uint32_t allocator, uint32_t out,
                     uint32_t sp, const GuestCall& call) {
  ITC_NATIVE_RUNNING("sub_82466BA0 XAudioCodec::Create");
  const uint8_t type = XAudioObjectDescriptor(descriptor).format_type();
  if (type <= 3) {
    return PcmCodecCreate(descriptor, allocator, out, Below(sp, 112), call);
  }
  if (type == 4) {
    return XmaCodecCreate(descriptor, allocator, out, Below(sp, 112), call);
  }
  return kENotImpl;
}

// --- The codecs' destruction ---

uint64_t PacketListNext(uint64_t list, uint64_t entry, uint32_t direction) {
  ITC_NATIVE_RUNNING("sub_82466EA0 PacketList::Next");
  const PacketList head{uint32_t(list)};
  const PacketNode node(uint32_t(entry) != 0 ? uint32_t(head.node_offset() + entry)
                                                   : head.address);
  const uint32_t next = int32_t(direction) != 0 ? node.next() : node.prev();
  if (head.address == next) {
    return 0;
  }
  return uint64_t(next) - uint64_t(head.node_offset());
}

uint64_t PacketListClear(uint32_t list) {
  ITC_NATIVE_RUNNING("sub_8246E060 PacketList::Clear");
  const PacketList head(list);
  uint64_t entry = PacketListNext(list, 0, 1);
  while (uint32_t(entry) != 0) {
    const PacketNode node{uint32_t(head.node_offset() + entry)};
    const uint32_t next = node.next();
    if (next != node.address) {
      PacketNode(next).set_prev(node.prev());
      PacketNode(node.prev()).set_next(node.next());
      node.set_prev(node.address);
      node.set_next(node.address);
    }
    entry = PacketListNext(list, 0, 1);
  }
  return entry;
}

uint64_t PacketListsClear(uint32_t lists) {
  ITC_NATIVE_RUNNING("sub_8246E0E8 PacketLists::Clear");
  const PacketLists l(lists);
  PacketListClear(l.free_next_address());
  return PacketListClear(l.queued_next_address());
}

uint64_t CodecBaseDestruct(uint32_t codec_base) {
  ITC_NATIVE_RUNNING("sub_82469960 CodecBase::~CodecBase");
  const CodecBase b(codec_base);
  b.set_vtable(kCodecBaseVtable);
  return PacketListsClear(b.queued_next_address());
}

uint64_t CodecDestruct(uint32_t inner) {
  ITC_NATIVE_RUNNING("sub_82466EE8 XAudioCodec::Destruct");
  const XAudioCodec c(inner);
  c.set_vtable(kCodecInnerVtable);
  c.set_base_vtable(kCodecInnerBaseVtable);
  const uint64_t r3 = CodecBaseDestruct(c.base_vtable_address());
  c.set_vtable(kRootVtable);
  return r3;
}

uint64_t PcmCodecDestroy(uint64_t object) {
  ITC_NATIVE_RUNNING("sub_8246CF50 PcmCodec::~PcmCodec");
  const PcmCodec c{uint32_t(object)};
  c.set_vtable(kPcmCodecVtable);
  c.set_inner_vtable(kPcmCodecInnerVtable);
  c.set_base_vtable(kPcmCodecBaseVtable);
  CodecDestruct(c.inner_vtable_address());
  return object;
}

uint64_t XmaCodecDestroy(uint64_t object, uint32_t frame, const GuestCall& call) {
  ITC_NATIVE_RUNNING("sub_8246AAD0 XmaCodec::~XmaCodec");
  call(kXmaRelease, 0x8246AAE8, At(frame, Args({object})));
  return object;
}

void MatrixDestruct(uint32_t matrix) {
  ITC_NATIVE_RUNNING("sub_82466418 XAudioMatrix::Destruct");
  const XAudioMatrix m(matrix);
  m.set_vtable(kMatrixVtable);
  m.set_inner_vtable(kMatrixInnerVtable);
  m.set_inner_vtable(kRootVtable);
}

// --- The matrix and the meter's construction ---

uint64_t MatrixCreate(uint32_t descriptor, uint32_t allocator, uint32_t out,
                      uint32_t frame, const GuestCall& call) {
  ITC_NATIVE_RUNNING("sub_82466888 XAudioMatrix::Create");
  const uint64_t object = Allocate(allocator, XAudioMatrix::kSize, 0x824668B8, frame, call);
  const uint32_t at = uint32_t(object);
  if (at == 0) {
    return kEOutOfMemory;
  }
  const XAudioMatrix m(at);
  const uint32_t inner = m.inner_vtable_address();
  m.set_inner_vtable(kObjectBaseVtable);
  m.set_ref_count(1);
  m.set_owner(XAudioObjectDescriptor(descriptor).owner());
  m.set_vtable(kMatrixVtable);
  m.set_inner_vtable(kMatrixInnerVtable);
  call(MatrixVtable(kMatrixVtable).init(), 0x82466914,
       At(frame, Args({object, descriptor, allocator})));
  const uint64_t r3 = LastCallR3();
  if (int32_t(r3) >= 0) {
    FactoryObjectOut(out).set_object(at);
    return r3;
  }
  call(Method(inner, 12), 0x82466950, At(frame, Args({uint64_t(inner)})));
  return r3;
}

uint64_t MeterCreate(uint32_t descriptor, uint32_t allocator, uint32_t out,
                     uint32_t frame, const GuestCall& call) {
  ITC_NATIVE_RUNNING("sub_825A6460 VolumeMeter::Create");
  const uint64_t object = Allocate(allocator, VolumeMeter::kSize, 0x825A6490, frame, call);
  uint64_t meter = 0;
  if (uint32_t(object) != 0) {
    const VolumeMeter m{uint32_t(object)};
    meter = object;
    m.set_ref_count(1);
    m.set_vtable(kMeterVtable);
    m.set_allocator(0);
    m.set_history_slot(0);
    m.set_threshold_sums(0);
    m.set_filled(0);
    m.set_class_id(0);
    m.set_owner(0);
    m.set_channels(0);
    m.set_history_length(0);
  }
  const uint32_t at = uint32_t(meter);
  call(Method(at, 28), 0x825A64F8, At(frame, Args({meter, descriptor, allocator})));
  FactoryObjectOut(out).set_object(at);
  return 0;
}

uint64_t MeterInit(uint32_t meter, uint32_t descriptor, uint32_t allocator,
                   uint32_t frame, const GuestCall& call) {
  ITC_NATIVE_RUNNING("sub_825A6138 VolumeMeter::Init");
  const VolumeMeter m(meter);
  const XAudioObjectDescriptor d(descriptor);
  m.set_class_id(d.class_id());
  m.set_owner(d.owner());
  m.set_channels(d.meter_channels());
  m.set_history_length(d.meter_history_length());
  m.set_allocator(allocator);
  const int32_t a = int32_t(d.meter_channels());
  const int32_t b = int32_t(d.meter_history_length());
  const uint32_t bytes = uint32_t(int64_t(b) * int64_t(a)) << 2;
  const uint32_t arrays[] = {m.threshold_sums_address(), m.peaks_address(), m.rms_address()};
  static constexpr uint32_t kReturns[] = {0x825A61A0, 0x825A61C8, 0x825A61F0};
  for (int i = 0; i < 3; i++) {
    const uint64_t array = Allocate(allocator, bytes, kReturns[i], frame, call);
    guest::StoreU32(arrays[i], uint32_t(array));
    SetRegs(call, Args({array, 0, bytes}));
    Clear(uint32_t(array), bytes);
  }
  return 0;
}

// --- The packet queue and the codecs' slots ---

namespace {

// The first entry of the list at `list` (its node less the head's offset),
// 0 when it's empty or the first entry is 0.
uint64_t FirstEntry(uint32_t list) {
  const PacketList head(list);
  const uint32_t next = head.next().address;
  if (next == list) {
    return 0;
  }
  return uint64_t(next) - uint64_t(head.node_offset());
}

// The node of `entry` (the list's offset into it) out of its list when it's
// in one, left pointing at itself.
void UnlinkEntry(uint32_t list, uint64_t entry) {
  const PacketNode node{uint32_t(PacketList(list).node_offset() + entry)};
  const uint32_t next = node.next();
  if (next == node.address) {
    return;
  }
  PacketNode(next).set_prev(node.prev());
  PacketNode(node.prev()).set_next(node.next());
  node.set_prev(node.address);
  node.set_next(node.address);
}

// The node of `entry` added at the end of the list at `list`.
void LinkEntryAtEnd(uint32_t list, uint64_t entry) {
  const PacketList head(list);
  const PacketNode node{uint32_t(head.node_offset() + entry)};
  node.set_next(list);
  node.set_prev(head.prev());
  head.set_prev(node.address);
  PacketNode(node.prev()).set_next(node.address);
}

uint64_t SetFlagsCall(uint32_t codec_base, uint32_t mask, uint32_t bits,
                      uint32_t return_address, uint32_t sp, const GuestCall& call) {
  call(Method(codec_base, 84), return_address, At(sp, Args({codec_base, mask, bits})));
  return LastCallR3();
}

// fctidz of a double, as the translated code computes it.
int64_t ToFixed(double value) {
  return std::isnan(value)             ? INT64_MIN
         : value > double(LLONG_MAX) ? LLONG_MAX
                                     : simde_mm_cvttsd_si64(simde_mm_load_sd(&value));
}

// The converter at `converter` given a rate times a ratio (both as the
// translated code has them: the rate's word through the frame at `frame`
// + 80, converted and rounded to float, the product rounded to float),
// stored by fctidz to +16.
void SetConverterRate(uint32_t converter, uint32_t frame, uint32_t rate,
                      double ratio) {
  guest::StoreU32(frame + 80, 0);
  guest::StoreU32(frame + 84, rate);
  const double rate_float = double(float(double(int64_t(uint64_t(rate)))));
  const double product = double(float(rate_float * ratio));
  ConverterState(converter).set_input_rate(uint32_t(ToFixed(product)));
}

double TwoToThe(double octaves) {
  return c_runtime::Pow(std::bit_cast<double>(uint64_t(guest::LoadU64(0x820056D8))), octaves);
}

}  // namespace

uint64_t CodecSetFlags(uint32_t codec_base, uint32_t mask, uint32_t bits,
                       uint32_t thread, const GuestCall& call) {
  ITC_NATIVE_RUNNING("sub_82467078 CodecBase::SetFlags");
  const CodecBase b(codec_base);
  SpinTake(thread, call);
  const uint8_t state = b.state();
  b.set_state(uint8_t((state & ~(mask & 0xFF)) | (bits & 0xFF)));
  SpinRelease(thread, call);
  return LastCallR3();
}

uint64_t CodecRetirePacket(uint32_t codec_base, uint64_t entry, uint32_t thread,
                           uint32_t frame, const GuestCall& call) {
  ITC_NATIVE_RUNNING("sub_8246A430 CodecBase::RetirePacket");
  const CodecBase b(codec_base);
  SpinTake(thread, call);
  if (uint32_t(entry) == 0) {
    entry = FirstEntry(b.queued_next_address());
    if (uint32_t(entry) == 0) {
      SpinRelease(thread, call);
      return 0;
    }
  }
  UnlinkEntry(b.queued_next_address(), entry);
  LinkEntryAtEnd(b.free_next_address(), entry);
  SetRegs(call, Args({b.packet_state_address(), 0, 48}));
  Clear(b.packet_state_address(), 48);
  PacketEntry(uint32_t(entry)).set_retired(0);
  SetFlagsCall(codec_base, 32, 32, 0x8246A5A0, frame, call);
  SpinRelease(thread, call);
  return entry;
}

uint64_t CodecCompletePacket(uint32_t codec_base, uint64_t entry, uint64_t result,
                             uint32_t thread, uint32_t frame, const GuestCall& call) {
  ITC_NATIVE_RUNNING("sub_824674D8 CodecBase::CompletePacket");
  SetRegs(call, Args({codec_base, entry}));
  const uint64_t done =
      CodecRetirePacket(codec_base, entry, thread, Below(frame, 128), call);
  const CodecBase b(codec_base);
  const uint32_t callback = b.packet_done_callback();
  if (uint32_t(done) != 0 && callback != 0) {
    guest::StoreU32(frame + 88, uint32_t(result));
    guest::StoreU32(frame + 80, b.codec_owner());
    guest::StoreU32(frame + 84, PacketEntry(uint32_t(done)).context());
    call(callback, 0x82467528, At(frame, Args({frame + 80})));
  }
  return done;
}

uint64_t CodecFlushPackets(uint32_t codec_base, uint32_t frame,
                           const GuestCall& call) {
  ITC_NATIVE_RUNNING("sub_824699E0 CodecBase::FlushPackets");
  const CodecBase b(codec_base);
  if ((b.state() & 1) != 0) {
    return 0xFFFFFFFF8000FFFFull;  // E_UNEXPECTED
  }
  while (call(Method(codec_base, 92), 0x82469A40,
              At(frame, Args({codec_base, 0, 0xFFFFFFFF80004004ull}))) != 0) {
  }
  SetFlagsCall(codec_base, 24, 0, 0x82469A64, frame, call);
  b.set_frames_played(0);
  return 0;
}

uint64_t CodecBaseSetFormat(uint32_t codec_base, uint32_t format, uint32_t extra,
                            uint32_t frame, const GuestCall& call) {
  ITC_NATIVE_RUNNING("sub_82469E58 CodecBase::SetFormat");
  const CodecBase b(codec_base);
  if ((b.state() & 1) != 0 || uint32_t(FirstEntry(b.queued_next_address())) != 0) {
    return 0xFFFFFFFF8000FFFFull;  // E_UNEXPECTED
  }
  Copy(b.format_address(), format, 56, 0x82469EB0, frame, call);
  b.set_format_extra(uint8_t(extra));
  Regs regs = At(frame, Args({codec_base}));
  regs.f1_set = true;
  regs.f1 = double(guest::LoadFloat(0x82000A30));
  call(Method(codec_base, 80), 0x82469ED0, regs);
  return LastCallR3();
}

uint64_t PcmCodecSetFormat(uint32_t codec, uint32_t format, uint32_t extra,
                           uint32_t frame, const GuestCall& call) {
  ITC_NATIVE_RUNNING("sub_8246CFA8 PcmCodec::SetFormat");
  SetRegs(call, Args({codec + 16}));
  const uint64_t r3 =
      CodecBaseSetFormat(codec + 16, format, extra, Below(frame, 112), call);
  if (int32_t(r3) < 0) {
    return r3;
  }
  const PcmCodec c(codec);
  const uint32_t type = c.converter_format();
  const uint32_t channels = c.converter_channels();
  const uint32_t bytes =
      guest::LoadU32(XaudioObjectsGlobals::sample_bytes_address() + type * 4);
  c.set_block_size_2(1);
  c.set_block_size(uint16_t(int64_t(int32_t(bytes)) * int64_t(int32_t(channels))));
  return r3;
}

uint64_t PcmCodecStart(uint32_t codec, uint32_t thread, uint32_t frame,
                       const GuestCall& call) {
  ITC_NATIVE_RUNNING("sub_8246D410 PcmCodec::Start");
  const uint32_t codec_base = codec + 16;
  SpinTake(thread, call);
  const uint8_t state = CodecBase(codec_base).state();
  if ((state & 1) == 0) {
    SetFlagsCall(codec_base, 3, 3, 0x8246D4AC, frame, call);
  } else if ((state & 4) != 0) {
    SetFlagsCall(codec_base, 6, 2, 0x8246D4AC, frame, call);
  }
  SpinRelease(thread, call);
  return 0;
}

uint64_t PcmCodecStop(uint32_t codec, uint32_t flags, uint32_t thread,
                      uint32_t frame, const GuestCall& call) {
  ITC_NATIVE_RUNNING("sub_8246D500 PcmCodec::Stop");
  const uint32_t codec_base = codec + 16;
  const CodecBase b(codec_base);
  SpinTake(thread, call);
  const uint8_t state = b.state();
  if ((state & 1) != 0) {
    if ((flags & 1) != 0 || (state & 18) != 0) {
      SetFlagsCall(codec_base, 87, 0, 0x8246D5D8, frame, call);
    } else if ((state & 4) == 0) {
      SetFlagsCall(codec_base, 4, 4, 0x8246D5AC, frame, call);
      b.set_fade_passes(XaudioObjectsGlobals::codec_info_halfword());
    }
  }
  SpinRelease(thread, call);
  return 0;
}

uint64_t CodecEndOfStream(uint32_t codec, uint32_t thread, uint32_t frame,
                          const GuestCall& call) {
  ITC_NATIVE_RUNNING("sub_8246D630 XAudioCodec::EndOfStream");
  const uint32_t codec_base = codec + 16;
  SpinTake(thread, call);
  if (uint32_t(FirstEntry(CodecBase(codec_base).queued_next_address())) != 0) {
    SetFlagsCall(codec_base, 8, 8, 0x8246D6C8, frame, call);
  }
  SpinRelease(thread, call);
  return 0;
}

uint64_t PcmCodecSetVolume(uint32_t codec, double volume, uint32_t thread,
                           const GuestCall& call) {
  ITC_NATIVE_RUNNING("sub_8246D008 PcmCodec::SetVolume");
  const PcmCodec c(codec);
  SpinTake(thread, call);
  c.set_volume(float(volume));
  c.set_converter_target_volume(float(volume));
  SpinRelease(thread, call);
  return 0;
}

uint64_t PcmCodecSetPitch(uint32_t codec, double octaves, uint32_t thread,
                          uint32_t frame, const GuestCall& call) {
  ITC_NATIVE_RUNNING("sub_8246D0C8 PcmCodec::SetPitch");
  const PcmCodec c(codec);
  SpinTake(thread, call);
  const double ratio = double(float(TwoToThe(octaves)));
  const uint32_t rate = c.sample_rate();
  const ConverterState converter(c.converter_input_address());
  c.set_frequency_ratio(float(ratio));
  const uint8_t channels = c.channels();
  const uint8_t type = c.format_type();
  const uint32_t changed = converter.changed();
  converter.set_channels(channels);
  converter.set_format(type);
  converter.set_changed(changed | 1);
  SetConverterRate(converter.address, frame, rate, ratio);
  SpinRelease(thread, call);
  return 0;
}

uint64_t PcmCodecSetFrequencyRatio(uint32_t codec, double ratio, uint32_t thread,
                                   uint32_t frame, const GuestCall& call) {
  ITC_NATIVE_RUNNING("sub_8246D1E0 PcmCodec::SetFrequencyRatio");
  const PcmCodec c(codec);
  SpinTake(thread, call);
  const ConverterState converter(c.converter_input_address());
  const uint32_t rate = c.sample_rate();
  c.set_frequency_ratio(float(ratio));
  const uint8_t type = c.format_type();
  const uint8_t channels = c.channels();
  const uint32_t changed = converter.changed();
  converter.set_format(type);
  converter.set_channels(channels);
  converter.set_changed(changed | 1);
  SetConverterRate(converter.address, frame, rate, ratio);
  SpinRelease(thread, call);
  return 0;
}

uint64_t XmaCodecSetVolume(uint32_t codec, double volume, uint32_t thread,
                           const GuestCall& call) {
  ITC_NATIVE_RUNNING("sub_8246AB48 XmaCodec::SetVolume");
  const XmaCodec c(codec);
  SpinTake(thread, call);
  c.set_volume(float(volume));
  for (uint32_t i = 0; i < c.channels(); i = (i + 1) & 0xFF) {
    CopyFloat(ConverterState(c.streams().address + ConverterState::kSize * i)
                  .target_volume_address(),
              c.volume_address());
  }
  SpinRelease(thread, call);
  return 0;
}

uint64_t XmaCodecSetPitch(uint32_t codec, double octaves, uint32_t thread,
                          uint32_t frame, const GuestCall& call) {
  ITC_NATIVE_RUNNING("sub_8246AC40 XmaCodec::SetPitch");
  const XmaCodec c(codec);
  SpinTake(thread, call);
  c.set_frequency_ratio(float(double(float(TwoToThe(octaves)))));
  for (uint32_t i = 0; i < c.channels(); i = (i + 1) & 0xFF) {
    const double ratio = double(c.frequency_ratio());
    const ConverterState converter(c.streams().address + ConverterState::kSize * i);
    // The format's streams, 8 bytes each: the rate, then the channels.
    const uint32_t rate = guest::LoadU32(c.sample_rate_address() + 8 * i);
    const uint32_t changed = converter.changed();
    const uint8_t channels = guest::LoadU8(c.stream_channels_address() + 8 * i);
    converter.set_format(1);
    converter.set_channels(channels);
    converter.set_changed(changed | 1);
    SetConverterRate(converter.address, frame, rate, ratio);
  }
  SpinRelease(thread, call);
  return 0;
}

uint64_t CodecOnSubmit(uint32_t codec_base, uint32_t entry, uint32_t flags,
                       uint32_t thread, uint32_t frame, const GuestCall& call) {
  ITC_NATIVE_RUNNING("sub_82469AF8 CodecBase::OnSubmit");
  const uint32_t mode = flags & 0xFF;
  const PacketEntry e(entry);
  // Each failed check releases one level of the spin lock (an assertion's
  // path, probably) and goes on.
  const auto fail = [&]() { SpinRelease(thread, call); };
  if ((mode & 0x10) == 0) {
    if (e.play_end() == 0) {
      e.set_play_end(e.length());
    }
    if (e.loop_count() != 0) {
      if (e.loop_start() >= e.length()) {
        fail();
      }
      if (e.loop_end() > e.length()) {
        fail();
      }
    }
    if (e.play_begin() >= e.length()) {
      fail();
    }
    if (e.play_end() > e.length()) {
      fail();
    }
  }
  if (e.loop_count() != 0 && (mode & 0x20) == 0) {
    if (e.loop_end() <= e.loop_start()) {
      fail();
    }
    if (e.play_begin() >= e.loop_end()) {
      fail();
    }
  }
  if (e.play_end() != 0) {
    const uint32_t limit = e.loop_count() != 0 ? e.loop_start() : e.play_begin();
    if (e.play_end() <= limit) {
      fail();
    }
  }
  SetFlagsCall(codec_base, 24, (mode & 1) != 0 ? 8 : 0, 0x82469E10, frame, call);
  if (uint32_t(FirstEntry(CodecBase(codec_base).free_next_address())) == 0) {
    SetFlagsCall(codec_base, 32, 0, 0x82469E4C, frame, call);
  }
  return 0;
}

namespace {

// The first free entry (+16) moved to the end of the queued list (+4) and
// given the next sequence number (+32, never 0), +117 to +119 cleared; 0
// when there's none.
uint32_t TakeFreeEntry(uint32_t codec_base) {
  const CodecBase b(codec_base);
  const uint32_t entry = uint32_t(FirstEntry(b.free_next_address()));
  if (entry == 0) {
    return 0;
  }
  const PacketEntry e(entry);
  UnlinkEntry(b.free_next_address(), entry);
  LinkEntryAtEnd(b.queued_next_address(), entry);
  uint32_t sequence = b.next_sequence() + 1;
  b.set_next_sequence(sequence);
  e.set_sequence(sequence);
  if (sequence == 0) {
    sequence = b.next_sequence() + 1;
    b.set_next_sequence(sequence);
    e.set_sequence(sequence);
  }
  e.set_begun(0);
  e.set_unknown_118(0);
  e.set_unknown_119(0);
  return entry;
}

// No free entry: two levels of the spin lock released (the original's
// path), E_OUTOFMEMORY.
uint64_t NoFreeEntry(uint32_t thread, const GuestCall& call) {
  SpinRelease(thread, call);
  SpinRelease(thread, call);
  return kEOutOfMemory;
}

}  // namespace

std::optional<uint64_t> CodecSubmitPacket(uint32_t codec_base, uint32_t packet,
                                          uint32_t flags, uint32_t thread, uint32_t frame,
                                          const GuestCall& call) {
  const CodecBase b(codec_base);
  if (b.block_size() == 0) {
    return std::nullopt;
  }
  ITC_NATIVE_RUNNING("sub_82469EF8 CodecBase::SubmitPacket");
  const XAudioPacket p(packet);
  SpinTake(thread, call);
  const uint32_t entry = TakeFreeEntry(codec_base);
  if (entry == 0) {
    return NoFreeEntry(thread, call);
  }
  const PacketEntry e(entry);
  e.set_data(p.data());
  const uint32_t block = b.block_size();
  e.set_length(p.size() / block);
  e.set_loop_count(p.loop_count());
  if ((flags & 0x20) != 0) {
    e.set_loop_start(0);
    e.set_loop_end(0);
    Copy(e.xma_region_address(), p.xma_region_address(), 72, 0x8246A054, frame, call);
  } else {
    e.set_loop_start(p.loop_start() / b.block_size());
    const uint32_t length = p.loop_length();
    if (length != 0) {
      const uint32_t blocks = length / b.block_size();
      e.set_loop_end(blocks + e.loop_start());
    } else {
      e.set_loop_end(e.length());
    }
  }
  e.set_play_begin(0);
  e.set_play_end(0);
  e.set_context(p.context());
  SetRegs(call, Args({codec_base, entry, flags}));
  const uint64_t r3 =
      CodecOnSubmit(codec_base, entry, flags, thread, Below(frame, 128), call);
  SpinRelease(thread, call);
  return r3;
}

std::optional<uint64_t> CodecSubmitRegion(uint32_t codec_base, uint32_t region,
                                          uint32_t flags, uint32_t thread, uint32_t frame,
                                          const GuestCall& call) {
  const CodecBase b(codec_base);
  if (b.block_size() == 0) {
    return std::nullopt;
  }
  ITC_NATIVE_RUNNING("sub_8246A1C0 CodecBase::SubmitRegion");
  const XAudioRegionPacket r(region);
  SpinTake(thread, call);
  const uint32_t entry = TakeFreeEntry(codec_base);
  if (entry == 0) {
    return NoFreeEntry(thread, call);
  }
  const PacketEntry e(entry);
  e.set_data(r.data());
  const uint32_t block = b.block_size();
  e.set_length(r.size() / block);
  e.set_loop_count(r.loop_count());
  e.set_loop_start(r.loop_start());
  e.set_loop_end(r.loop_end());
  e.set_play_begin(r.play_begin());
  e.set_play_end(r.play_end());
  e.set_context(r.context());
  SetRegs(call, Args({codec_base, entry, flags}));
  const uint64_t r3 =
      CodecOnSubmit(codec_base, entry, flags, thread, Below(frame, 128), call);
  SpinRelease(thread, call);
  return r3;
}

std::optional<uint64_t> XmaCodecSubmitRegion(uint32_t codec, uint32_t region,
                                             uint32_t flags, uint32_t thread, uint32_t frame,
                                             const GuestCall& call) {
  const XmaCodec c(codec);
  if (c.submit_mode() == 1) {
    ITC_NATIVE_RUNNING("sub_8246A860 XmaCodec::SubmitRegion");
    return kENotImpl;
  }
  if (c.block_size() == 0) {
    return std::nullopt;
  }
  ITC_NATIVE_RUNNING("sub_8246A860 XmaCodec::SubmitRegion");
  c.set_submit_mode(2);
  const uint32_t loops = XAudioRegionPacket(region).loop_count();
  uint32_t from = region;
  if (loops > 255 && int32_t(loops) != -1) {
    for (uint32_t i = 0; i < 32; i += 4) {
      guest::StoreU32(frame + 80 + i, guest::LoadU32(region + i));
    }
    guest::StoreU32(frame + 88, 0xFFFFFFFF);
    from = frame + 80;
  }
  const uint32_t mode = (flags & 0xFF) | 16;
  SetRegs(call, Args({c.base_vtable_address(), from, mode}));
  return CodecSubmitRegion(c.base_vtable_address(), from, mode, thread,
                           Below(frame, 144), call);
}

// --- The output matrix ---

namespace {

using Vec = simde__m128i;

// lvx and stvx (aligned down, the words byte-swapped and the lanes in the
// translated code's order) and lvlx, as the translated code does them.
#if defined(ITC_COMPAT_CPU)
// Windows' build for older CPUs (itc-compat): VectorMaskL's rows done
// directly with SSE2, inlined (as ppc_float.h's Lvx, Lvlx, Stvx), not through
// the general shuffle: a fifth of XAudio's threads there (2026-11-29).
[[gnu::always_inline]] inline Vec LoadAligned(uint32_t address) {
  return vector_helpers::ReverseBytesSse2(
      simde_mm_load_si128(reinterpret_cast<const Vec*>(guest::Pointer(address & ~0xFu))));
}
[[gnu::always_inline]] inline Vec LoadLeft(uint32_t address) {
  return vector_helpers::ShiftBytesUp(
      vector_helpers::ReverseBytesSse2(
          simde_mm_load_si128(reinterpret_cast<const Vec*>(guest::Pointer(address & ~0xFu)))),
      address & 0xFu);
}
[[gnu::always_inline]] inline void StoreAligned(uint32_t address, Vec value) {
  simde_mm_store_si128(reinterpret_cast<Vec*>(guest::Pointer(address & ~0xFu)),
                       vector_helpers::ReverseBytesSse2(value));
}
#else
Vec LoadAligned(uint32_t address) {
  return simde_mm_shuffle_epi8(
      simde_mm_load_si128(reinterpret_cast<const Vec*>(guest::Pointer(address & ~0xFu))),
      simde_mm_load_si128(reinterpret_cast<const Vec*>(vector_helpers::VectorMaskL)));
}
Vec LoadLeft(uint32_t address) {
  return simde_mm_shuffle_epi8(
      simde_mm_load_si128(reinterpret_cast<const Vec*>(guest::Pointer(address & ~0xFu))),
      simde_mm_load_si128(
          reinterpret_cast<const Vec*>(&vector_helpers::VectorMaskL[(address & 0xF) * 16])));
}
void StoreAligned(uint32_t address, Vec value) {
  simde_mm_store_si128(
      reinterpret_cast<Vec*>(guest::Pointer(address & ~0xFu)),
      simde_mm_shuffle_epi8(value,
                            simde_mm_load_si128(reinterpret_cast<const Vec*>(vector_helpers::VectorMaskL))));
}
#endif
// vspltw of the first lane.
Vec SplatFirst(Vec value) { return simde_mm_shuffle_epi32(value, 0xFF); }

// The vector unit's float operations with flush to zero on (the translated
// code's enableFlushMode before them); the operands in its order, each
// passed through an empty asm so nothing moves across the control word.
struct FlushToZero {  // MXCSR written only when it changes (ppc_float::Mode)
  FlushToZero() : csr(Fpscr::getcsr()) {
    if ((csr & Fpscr::FlushMask) != Fpscr::FlushMask) {
      Fpscr::setcsr(csr | uint32_t(Fpscr::FlushMask));
    }
  }
  ~FlushToZero() {
    if (Fpscr::getcsr() != csr) {
      Fpscr::setcsr(csr);
    }
  }
  uint32_t csr;
};
Vec Pin(Vec value) {
  asm volatile("" : "+x"(value));
  return value;
}
Vec Add(Vec a, Vec b) {
  return Pin(simde_mm_castps_si128(
      simde_mm_add_ps(simde_mm_castsi128_ps(Pin(a)), simde_mm_castsi128_ps(Pin(b)))));
}
Vec Mul(Vec a, Vec b) {
  return Pin(simde_mm_castps_si128(
      simde_mm_mul_ps(simde_mm_castsi128_ps(Pin(a)), simde_mm_castsi128_ps(Pin(b)))));
}
// vmaddfp as the translated code computes it: a x b, then + c.
Vec Madd(Vec a, Vec b, Vec c) { return Add(Mul(a, b), c); }

// The float word at `address` as lfs loads it.
double LoadSingle(uint32_t address) {
  return double(guest::LoadFloat(address));
}

}  // namespace

uint64_t MatrixInit(uint32_t matrix, uint32_t descriptor, uint32_t allocator,
                    uint32_t frame, const GuestCall& call) {
  ITC_NATIVE_RUNNING("sub_82465C30 XAudioMatrix::Init");
  const XAudioMatrix m(matrix);
  const XAudioObjectDescriptor d(descriptor);
  const MatrixLevels levels = d.matrix_default();
  uint32_t entries = d.matrix_entries();
  if (levels) {
    const uint32_t count = levels.count();
    if (entries <= count) {
      entries = count;
    }
  }
  m.set_entries_allowed(uint8_t(entries));
  if (entries != 0) {
    const uint64_t array =
        Allocate(allocator, entries * MatrixEntry::kSize, 0x82465CA4, frame, call);
    m.set_entries(uint32_t(array));
  }
  call(Method(matrix, 40), 0x82465CC0,
       At(frame, Args({matrix, d.matrix_default().address})));
  if (int32_t(LastCallR3()) < 0) {
    return LastCallR3();
  }
  call(Method(matrix, 32), 0x82465CE0, At(frame, Args({matrix, d.matrix_overwrite()})));
  return LastCallR3();
}

uint64_t MatrixSetMatrix(uint32_t matrix, uint32_t levels, uint32_t thread,
                         const GuestCall& call) {
  ITC_NATIVE_RUNNING("sub_82465E50 XAudioMatrix::SetMatrix");
  const XAudioMatrix m(matrix);
  const MatrixLevels given(levels);
  // The i-th level given and the i-th entry, each through its pointer as
  // the original reloads it.
  const auto level = [&](uint32_t i) {
    return MatrixLevel(given.levels().address + MatrixLevel::kSize * i);
  };
  const auto entry = [&](uint32_t i) {
    return MatrixEntry(m.entries().address + MatrixEntry::kSize * i);
  };
  SpinTake(thread, call);
  if (levels == 0) {
    m.set_entries_set(0);
    m.set_output_channels(0);
    SpinRelease(thread, call);
    return 0;
  }
  const uint8_t count = given.count();
  if (count > m.entries_allowed()) {
    SpinRelease(thread, call);
    return 0xFFFFFFFF80070057ull;  // E_INVALIDARG
  }
  m.set_entries_set(count);
  if (count != 0) {
    for (uint32_t i = 0; i < m.entries_set(); i++) {
      const MatrixLevel in = level(i);
      const MatrixEntry out = entry(i);
      out.set_input_channel(in.input_channel());
      entry(i).set_output_channel(level(i).output_channel());
      CopyFloat(entry(i).level_address(), level(i).level_address());
      CopyFloat(entry(i).target_level_address(), level(i).level_address());
    }
  }
  uint32_t highest = 0;
  const uint32_t set = m.entries_set();
  if (set != 0) {
    const uint32_t entries = m.entries().address;
    for (uint32_t i = 0; i < set; i++) {
      const uint32_t channel =
          MatrixEntry(entries + MatrixEntry::kSize * i).output_channel() + 1u;
      if (channel > highest) {
        highest = channel;
      }
    }
  }
  m.set_output_channels(uint8_t(highest));
  SpinRelease(thread, call);
  return 0;
}

namespace {

// A matrix's levels kept in a car sound (CarSound's +320 the reverb's, +328
// the output's: a count byte and a pointer to its +224 or +272 map of {channel
// byte, level float} pairs, the floats host-order members since wave C): the
// count and the map's bytes, found with one lookup. table is null for
// anything else (guest memory, a blob, another host type, a pointer elsewhere
// or a count past the map), which takes the view path as before.
struct CarSoundLevels {
  uint32_t count = 0;
  const uint8_t* table = nullptr;
};
// Whether the map of six {channel byte, level float} pairs at `lo` (hi =
// lo + 48) is laid out in `layout` as the car sound's schema has it since
// wave C: each pair's float a lone 4-byte member (the host's order) and
// nothing else covering the pair (its channel byte and padding no member,
// the same bytes in either order).
bool HostPairs(const memory::Layout& layout, uint32_t lo, uint32_t hi) {
  const owner_fields::Classes& c = owner_fields::ClassesFor(layout);
  for (uint32_t pair = lo; pair < hi; pair += 8) {
    for (uint32_t i = 0; i < 4; i++) {
      if (c.At(pair + i) != 0) {
        return false;
      }
    }
    if (c.At(pair + 4) != 4) {
      return false;
    }
  }
  return true;
}

// HostPairs, remembered: a layout is a constant table, so its answer for
// one range never changes. The car sounds ask it for the same few ranges
// (each sound's two maps) on every call of MatrixSetLevels; kept per thread
// by (layout, lo, hi), the same answer.
bool HostPairsKept(const memory::Layout& layout, uint32_t lo, uint32_t hi) {
  struct Kept {
    const memory::Layout* layout = nullptr;
    uint32_t lo = 0;
    uint32_t hi = 0;
    bool over = false;
  };
  constexpr uint32_t kSlots = 32;
  thread_local Kept kept[kSlots];
  Kept& k = kept[((lo >> 4) ^ (lo >> 9)) % kSlots];
  if (k.layout == &layout && k.lo == lo && k.hi == hi) [[likely]] {
    return k.over;
  }
  k = {&layout, lo, hi, HostPairs(layout, lo, hi)};
  return k.over;
}

// `width` bytes at `o` in `element` as memory::LoadOverlay reads them, classed
// inline the way owner_fields::Fields::Load does (a lone field of that width
// in the host's order, bytes no field covers in the guest's order, anything
// else through LoadOverlay itself): the overlay's call and table lookup went
// out of line twice per MatrixSetLevels.
uint64_t LoadClassed(const uint8_t* element, const memory::Layout& layout, uint32_t o,
                     uint32_t width) {
  const owner_fields::Classes& c = owner_fields::ClassesFor(layout);
  if (c.At(o) == width) {
    uint64_t v = 0;
    std::memcpy(&v, element + o, width);  // the host's order
    return v;
  }
  bool guest_bytes = true;
  for (uint32_t i = 0; i < width; i++) {
    guest_bytes = guest_bytes && c.At(o + i) == 0;
  }
  if (guest_bytes) {
    return owner_fields::LoadBig(element + o, width);
  }
  return memory::LoadOverlay(element, layout, o, width);
}

CarSoundLevels CarSoundLevelsAt(uint32_t levels) {
  memory::HandleInfo info;
  if (!memory::IsHandle(levels) || !memory::DescribeHandle(levels, &info) || !info.layout) {
    return {};
  }
  // A car sound on its own (CarSound) or one of the array's (CarSoundArray:
  // the sounds from +16, a CarSound's size each).
  constexpr uint32_t kSound = schema::CarSound::kSize;
  const uint32_t inside = info.offset % info.element;
  uint32_t field;
  if (info.layout == &schema::kCarSoundLayout) {
    field = inside % kSound;
  } else if (info.layout == &schema::kCarSoundArrayLayout && inside >= 16) {
    field = (inside - 16) % kSound;
  } else {
    return {};
  }
  if (field != 320 && field != 328) {
    return {};
  }
  const uint8_t* element = static_cast<const uint8_t*>(info.object) + (info.offset - inside);
  const memory::Layout& layout = *info.layout;
  const uint32_t sound = inside - field;  // the sound's offset in the element
  const uint32_t owner = levels - field;
  const uint32_t count = uint32_t(LoadClassed(element, layout, inside, 1));
  const uint32_t table = uint32_t(LoadClassed(element, layout, inside + 4, 4));
  if (count > 6) {
    return {};
  }
  for (const uint32_t map : {224u, 272u}) {
    if (table == owner + map) {
      if (!HostPairsKept(layout, sound + map, sound + map + 48)) {
        return {};
      }
      return {count, element + sound + map};
    }
  }
  return {};
}

}  // namespace

uint64_t MatrixSetLevels(uint32_t matrix, uint32_t levels, uint32_t now,
                         uint32_t thread, const GuestCall& call) {
  ITC_NATIVE_RUNNING("sub_82466188 XAudioMatrix::SetLevels");
  const XAudioMatrix m(matrix);
  const MatrixLevels given(levels);
  SpinTake(thread, call);
  if (const CarSoundLevels sound = CarSoundLevelsAt(levels); sound.table) {
    // The car sound's own levels (the race's busiest caller): its count and
    // map read from the host struct, the same values in the same order. Nothing
    // here writes the sound, so the count and table are read once.
    const uint32_t count = sound.count;
    // The matrix and its entries translated once where both are plain
    // memory and no entry's bytes cover the matrix's entry count (+16) or
    // entries pointer (+20): then the loop's stores can't change what it
    // reads from the matrix, so both are read once, the same values. Else
    // the matrix's words read on each pass, as below.
    const uint8_t* const mp = guest::PlainRange(matrix, XAudioMatrix::kSize);
    uint8_t* ep = nullptr;
    bool fast = false;
    uint32_t set = 0;
    if (mp != nullptr) {
      set = schema::host::LoadU8(mp + 16);
      if (set == 0) {
        fast = true;  // every index fails: nothing stored
      } else if ((ep = guest::PlainRange(schema::host::LoadU32(mp + 20), MatrixEntry::kSize * set))) {
        const uintptr_t lo = uintptr_t(ep), hi = lo + MatrixEntry::kSize * set;
        fast = hi <= uintptr_t(mp + 16) || lo >= uintptr_t(mp + 24);
      }
    }
    if (fast) {
      for (uint32_t i = 0; i < count; i = (i + 1) & 0xFF) {
        const uint8_t* level = sound.table + MatrixLevel::kSize * i;
        const uint32_t index = level[0];
        if (index >= set) {
          SpinRelease(thread, call);
          return 0xFFFFFFFF80070057ull;  // E_INVALIDARG
        }
        uint8_t* const entry = ep + MatrixEntry::kSize * index;
        uint32_t bits;
        std::memcpy(&bits, level + 4, 4);  // the host's order (a member)
        guest::StoreU32At(entry + 8, bits);  // the target level
        if ((now & 0xFF) != 0) {
          guest::StoreU32At(entry + 4, bits);  // the level
        }
      }
      SpinRelease(thread, call);
      return 0;
    }
    for (uint32_t i = 0; i < count; i = (i + 1) & 0xFF) {
      const uint8_t* level = sound.table + MatrixLevel::kSize * i;
      const uint32_t index = level[0];
      if (index >= m.entries_set()) {
        SpinRelease(thread, call);
        return 0xFFFFFFFF80070057ull;  // E_INVALIDARG
      }
      const MatrixEntry entry(m.entries().address + MatrixEntry::kSize * index);
      uint32_t bits;
      std::memcpy(&bits, level + 4, 4);  // the host's order (a member)
      guest::StoreU32(entry.target_level_address(), bits);
      if ((now & 0xFF) != 0) {
        guest::StoreU32(entry.level_address(), bits);
      }
    }
    SpinRelease(thread, call);
    return 0;
  }
  if (given.count() != 0) {
    for (uint32_t i = 0; i < given.count(); i = (i + 1) & 0xFF) {
      const uint32_t index =
          MatrixLevel(given.levels().address + MatrixLevel::kSize * i).input_channel();
      if (index >= m.entries_set()) {
        SpinRelease(thread, call);
        return 0xFFFFFFFF80070057ull;  // E_INVALIDARG
      }
      const MatrixLevel level(given.levels().address + MatrixLevel::kSize * i);
      const MatrixEntry entry(m.entries().address + MatrixEntry::kSize * level.input_channel());
      CopyFloat(entry.target_level_address(), level.level_address());
      if ((now & 0xFF) != 0) {
        CopyFloat(entry.level_address(), level.level_address());
      }
    }
  }
  SpinRelease(thread, call);
  return 0;
}

namespace {
uint64_t MatrixMixRampTranslated(uint64_t out, uint64_t in, uint32_t start, uint32_t step,
                                 uint32_t frames) {
  Vec v0 = LoadAligned(step);
  const uint32_t vectors = frames >> 2;
  FlushToZero flush;
  Vec v11 = Add(v0, v0);
  Vec v13 = LoadAligned(start);
  Vec v12 = Add(v13, v0);
  Vec v10 = Add(v11, v0);
  v0 = Add(v11, v11);
  v11 = Add(v13, v11);
  v10 = Add(v13, v10);
  if (vectors == 0) {
    return out;
  }
  uint32_t loops = ((vectors - 1) >> 2) + 1;
  uint32_t r10 = uint32_t(out) + 48;
  uint64_t r11 = in + 32;  // r3 is left at its last value less 32, in full
  const uint32_t r5 = uint32_t(out) - uint32_t(in);
  uint64_t r3_left = out;
  while (loops-- != 0) {
    const uint32_t r4 = uint32_t(r11) + 16;
    const Vec v1 = v10, v31 = v13, v30 = v12, v29 = v11;
    r3_left = r11 - 32;
    const uint32_t r8 = r10 - 48, r3 = uint32_t(r3_left), r7 = r10 - 32,
                   r6 = r5 + uint32_t(r11), r31 = uint32_t(r11) - 16;
    Vec v9 = LoadAligned(r10);
    Vec v7 = LoadAligned(r4);
    const Vec v4 = LoadAligned(r8);
    v9 = Madd(v7, v1, v9);
    Vec v6 = LoadAligned(r3);
    Vec v8 = LoadAligned(uint32_t(r11));
    v7 = Madd(v6, v31, v4);
    const Vec v3 = LoadAligned(r7);
    r11 += 64;
    const Vec v2 = LoadAligned(r6);
    v13 = Add(v13, v0);
    const Vec v5 = LoadAligned(r31);
    v8 = Madd(v8, v29, v2);
    v6 = Madd(v5, v30, v3);
    v12 = Add(v12, v0);
    v11 = Add(v11, v0);
    v10 = Add(v10, v0);
    StoreAligned(r10, v9);
    r10 += 64;
    StoreAligned(r8, v7);
    StoreAligned(r6, v8);
    StoreAligned(r7, v6);
  }
  return r3_left;
}
}  // namespace

// Native code (kernels_native.h), the translated one its fallback and
// --check_xaudio_kernels' reference.
uint64_t MatrixMixRamp(uint64_t out, uint64_t in, uint32_t start, uint32_t step,
                       uint32_t frames) {
  ITC_NATIVE_RUNNING("sub_82466310 XAudioMatrix::MixRamp");
  const uint32_t bytes = frames >= 4 ? ((((frames >> 2) - 1) >> 2) + 1) * 64 : 0;
  return kernels_native::Run(
      "XAudioMatrix::MixRamp", {{uint32_t(out), bytes != 0 ? bytes : 16}},
      [&] { return MatrixMixRampTranslated(out, in, start, step, frames); },
      [&] { return kernels_native::MatrixMixRamp(out, in, start, step, frames); });
}

namespace {

// The 4-float ramp vectors at the frame's +128 (the start: `first` x the
// constants at +160 + `level`) and +144 (the step, splatted), from the
// words at the frame's +84, +80 and +88, as the translated code makes them
// (the step's first splat stored at +144 and the level's at +128 before
// they're overwritten).
Vec RampVectors(uint32_t frame) {
  const Vec constants = LoadAligned(frame + 160);
  Vec v0 = SplatFirst(LoadLeft(frame + 84));
  StoreAligned(frame + 144, v0);
  const Vec v13 = SplatFirst(LoadLeft(frame + 80));
  {
    FlushToZero flush;
    v0 = Madd(v0, constants, v13);
  }
  StoreAligned(frame + 128, v13);
  StoreAligned(frame + 128, v0);
  StoreAligned(frame + 144, SplatFirst(LoadLeft(frame + 88)));
  return v0;
}

// The four constants (0x82000A34, 0x82000A30, 0x820021E8, 0x820021E4: the
// lanes' frame offsets 0 to 3, probably) to the frame's +160.
void RampConstants(uint32_t frame) {
  CopyFloat(frame + 160, 0x82000A34);
  CopyFloat(frame + 164, 0x82000A30);
  CopyFloat(frame + 168, 0x820021E8);
  CopyFloat(frame + 172, 0x820021E4);
}

void XMemSetCall(uint32_t destination, uint32_t bytes, uint32_t return_address,
                 uint32_t sp, const GuestCall& call) {
  SetRegs(call, Args({destination, 0, bytes}));
  c_runtime::XMemSet(destination, 0, bytes);
  (void)return_address;
  (void)sp;
}

void XMemCpyCall(uint32_t destination, uint32_t source, uint32_t bytes,
                 uint32_t return_address, uint32_t sp, const GuestCall& call) {
  SetRegs(call, Args({destination, source, bytes}));
  if (!c_runtime::XMemCpy(destination, source, bytes)) {
    call(0x82295890, return_address, At(sp, Args({destination, source, bytes})));
  }
}

// --xaudio_accumulate_mixes' sums: a processor's for each target it mixed
// into in this stage (its channel 0's guest address), one 256-float sum a
// channel.
struct StageSums {
  static constexpr uint32_t kTargets = 8, kChannels = 8;
  struct Target {
    uint32_t samples = 0;
    uint32_t used = 0;  // bit c: channel c has a sum
    alignas(16) float sums[kChannels][256];
  };
  bool active = false;
  uint32_t count = 0;
  // Mixes summed and mixes left to the original path, logged once.
  uint32_t summed = 0, not_summed = 0;
  Target targets[kTargets];
};

void CountSums(StageSums& sums, bool summed) {
  (summed ? sums.summed : sums.not_summed)++;
  if (sums.summed + sums.not_summed == 50000) {
    ITC_LOG_INFO("xaudio accumulate mixes: of a thread's first 50,000 mixes in stages, {} "
                 "summed, {} mixed as the original",
                 sums.summed, sums.not_summed);
  }
}
thread_local std::unique_ptr<StageSums> t_stage_sums;

// The thread's sums while it runs a stage with the flag on, else nullptr.
StageSums* ActiveSums() {
  StageSums* sums = t_stage_sums.get();
  return sums != nullptr && sums->active ? sums : nullptr;
}

StageSums::Target* PendingFor(StageSums& sums, uint32_t samples) {
  for (uint32_t t = 0; t < sums.count; t++) {
    if (sums.targets[t].samples == samples) {
      return &sums.targets[t];
    }
  }
  return nullptr;
}

// A target's sums added into it (the spin lock held).
void AddSums(StageSums::Target& target) {
  FlushToZero flush;  // the vector mode once, so AddSum's own sets don't write MXCSR
  for (uint32_t c = 0; c < StageSums::kChannels; c++) {
    if ((target.used & (1u << c)) == 0) {
      continue;
    }
    const uint32_t out = target.samples + (c << 10);
    if (uint8_t* bytes = guest::PlainRange(out, 1024)) {
      kernels_native::AddSum(bytes, target.sums[c]);
    } else {
      for (uint32_t k = 0; k < 256; k++) {
        guest::StoreFloat(out + 4 * k, guest::LoadFloat(out + 4 * k) + target.sums[c][k]);
      }
    }
  }
  target.used = 0;
}

void AddAllSums(StageSums& sums) {
  for (uint32_t t = 0; t < sums.count; t++) {
    AddSums(sums.targets[t]);
  }
  sums.count = 0;
}

// The thread's sums for a target (its channel 0's guest address), a new one
// when it has none yet (all of them added first when they're full).
StageSums::Target& SumsFor(StageSums& sums, uint32_t samples) {
  if (StageSums::Target* target = PendingFor(sums, samples)) {
    return *target;
  }
  if (sums.count == StageSums::kTargets) {
    AddAllSums(sums);
  }
  StageSums::Target& target = sums.targets[sums.count++];
  target.samples = samples;
  target.used = 0;
  return target;
}

// A ramp (MatrixMixRampInto's values) into a target's channel sum: set by
// the channel's first ramp in the stage, added to by the others.
void RampIntoSum(StageSums::Target& target, uint32_t channel, const uint8_t* in, uint32_t first,
                 uint32_t level, uint32_t step) {
  float* sum = target.sums[channel];
  if ((target.used & (1u << channel)) == 0) {
    target.used |= 1u << channel;
    kernels_native::MatrixMixRampSet(sum, in, first, level, step);
  } else {
    kernels_native::MatrixMixRampInto(sum, in, first, level, step);
  }
}

// Mix's entries summed into the thread's sums (the spin lock held on entry,
// released on return when it returns true): each entry's ramp worked out as
// the loop in Mix does (the same entries skipped) and its level set to its
// goal under the lock, the ramps run after it (the input is the processor's
// own buffer). False, with nothing done, when a channel isn't plain host
// memory or past the sums' channels.
bool MixIntoSums(StageSums& sums, const XAudioMatrix& m, uint32_t frame, uint32_t target_format,
                 uint32_t source_format, uint32_t thread, const GuestCall& call) {
  struct Ramp {
    const uint8_t* in;
    uint32_t channel, first, level, step;
  };
  constexpr uint32_t kMax = 32;
  Ramp ramps[kMax];
  uint32_t set[kMax];
  float goals[kMax];
  uint32_t count = 0;
  const uint32_t target_samples = XAudioBufferFormatOut(target_format).samples();
  const uint32_t target_channels = guest::LoadU8(frame + 97);
  const uint32_t source_samples = XAudioBufferFormatOut(source_format).samples();
  for (uint32_t i = 0; i < m.entries_set(); i++) {
    const MatrixEntry entry(m.entries().address + MatrixEntry::kSize * i);
    const uint32_t source_channels = guest::LoadU8(frame + 113);
    const uint32_t out_channel = entry.output_channel();
    const uint32_t in_channel = entry.input_channel();
    if (out_channel >= target_channels || in_channel >= source_channels) {
      continue;
    }
    const uint8_t* in = guest::PlainRange((in_channel << 10) + source_samples, 1024);
    if (count == kMax || out_channel >= StageSums::kChannels || in == nullptr ||
        ((uintptr_t(in) | target_samples) & 15) != 0 ||
        guest::PlainRange((out_channel << 10) + target_samples, 1024) == nullptr) {
      return false;
    }
    const double goal = double(entry.target_level());
    const double level = double(entry.level());
    const double difference = double(float(goal - level));
    const double first = double(float(difference * LoadSingle(0x82008058)));
    const double each = double(float(first * LoadSingle(0x820021F8)));
    ramps[count] = {in, out_channel, std::bit_cast<uint32_t>(float(first)),
                    std::bit_cast<uint32_t>(float(level)), std::bit_cast<uint32_t>(float(each))};
    set[count] = entry.address;
    goals[count] = float(goal);
    count++;
  }
  StageSums::Target& target = SumsFor(sums, target_samples);
  for (uint32_t e = 0; e < count; e++) {
    MatrixEntry(set[e]).set_level(goals[e]);
  }
  SpinRelease(thread, call);
  FlushToZero flush;  // the vector mode once, so the ramps' own sets don't write MXCSR
  for (uint32_t e = 0; e < count; e++) {
    const Ramp& r = ramps[e];
    RampIntoSum(target, r.channel, r.in, r.first, r.level, r.step);
  }
  return true;
}

// Mix's "ramp from 1" (no entries, not overwriting, another buffer: each
// channel the source has added as it is) into the thread's sums, under the
// same terms as MixIntoSums: the spin lock held on entry, released on return
// when it returns true; false, with nothing done, when a channel isn't plain
// host memory, 16-byte aligned, or past the sums' channels. The ramp from
// 1.0 by 0 is exact, so only the order of the additions changes.
bool CopyIntoSums(StageSums& sums, uint32_t frame, uint32_t target_format,
                  uint32_t source_format, uint32_t thread, const GuestCall& call) {
  const uint32_t target_samples = XAudioBufferFormatOut(target_format).samples();
  const uint32_t source_samples = XAudioBufferFormatOut(source_format).samples();
  const uint32_t target_channels = guest::LoadU8(frame + 97);
  const uint32_t source_channels = guest::LoadU8(frame + 113);
  // The original stops at the first channel the source doesn't have.
  const uint32_t channels = target_channels < source_channels ? target_channels : source_channels;
  if (channels == 0) {
    SpinRelease(thread, call);
    return true;
  }
  const uint8_t* in = guest::PlainRange(source_samples, channels << 10);
  if (channels > StageSums::kChannels || ((target_samples | source_samples) & 15) != 0 ||
      in == nullptr || guest::PlainRange(target_samples, channels << 10) == nullptr) {
    return false;
  }
  StageSums::Target& target = SumsFor(sums, target_samples);
  SpinRelease(thread, call);
  // first 0.0, level 1.0, step 0.0: the constants the original's ramp uses.
  const uint32_t zero = guest::LoadU32(0x82000A34), one = guest::LoadU32(0x82000A30);
  FlushToZero flush;
  for (uint32_t c = 0; c < channels; c++) {
    RampIntoSum(target, c, in + (c << 10), zero, one, zero);
  }
  return true;
}

}  // namespace

void BeginStageMixes() {
  if (!ITC_FLAG(xaudio_accumulate_mixes) || !kernels_native::On() ||
      kernels_native::Checking()) {
    return;
  }
  if (!t_stage_sums) {
    t_stage_sums = std::make_unique<StageSums>();
  }
  t_stage_sums->active = true;
  t_stage_sums->count = 0;
}

void EndStageMixes() {
  if (StageSums* sums = ActiveSums()) {
    AddAllSums(*sums);
    sums->active = false;
  }
}

uint64_t MatrixMix(uint32_t matrix, uint32_t source, uint32_t target,
                   uint32_t thread, uint32_t frame, const GuestCall& call) {
  ITC_NATIVE_RUNNING("sub_82466440 XAudioMatrix::Mix");
  const XAudioMatrix m(matrix);
  const uint32_t source_format = frame + 112, target_format = frame + 96;
  BufferGetFormat(source != 0 ? source - 8 : 0, source_format);
  const uint32_t target_buffer = target != 0 ? target - 8 : 0;
  BufferGetFormat(target_buffer, target_format);
  StageSums* const sums = ActiveSums();
  if (sums != nullptr && m.overwrite() != 0) {
    // Cleared or overwritten below: this stage's sums for it first.
    if (StageSums::Target* pending =
            PendingFor(*sums, XAudioBufferFormatOut(target_format).samples())) {
      SpinTake(thread, call);
      AddSums(*pending);
      SpinRelease(thread, call);
    }
  }
  if (m.overwrite() == 1) {
    guest::StoreU8(frame + 97, m.output_channels());
    uint64_t r3;
    if (const auto cleared = BufferClear(target_buffer, target_format, 1)) {
      r3 = uint64_t(int64_t(int32_t(*cleared)));  // as lis/ori leave the errors
    } else {
      call(0x8245F8E8, 0x824664C8, At(frame, Args({target_buffer, target_format, 1})));
      r3 = LastCallR3();
    }
    if (int32_t(r3) < 0) {
      return r3;
    }
  }
  SpinTake(thread, call);
  const uint32_t entries = m.entries_set();
  if (sums != nullptr) {
    if (entries != 0 && m.overwrite() == 0 &&
        MixIntoSums(*sums, m, frame, target_format, source_format, thread, call)) {
      CountSums(*sums, true);
      return 0;
    }
    if (entries == 0 && m.overwrite() == 0 && source != target &&
        CopyIntoSums(*sums, frame, target_format, source_format, thread, call)) {
      CountSums(*sums, true);
      return 0;
    }
    CountSums(*sums, false);
    // Mixed into as the original does: this stage's sums for it first.
    if (StageSums::Target* pending =
            PendingFor(*sums, XAudioBufferFormatOut(target_format).samples())) {
      AddSums(*pending);
    }
  }
  if (entries != 0) {
    for (uint32_t i = 0; i < m.entries_set(); i++) {
      const MatrixEntry entry(m.entries().address + MatrixEntry::kSize * i);
      const uint32_t target_samples = XAudioBufferFormatOut(target_format).samples();
      const uint32_t target_channels = guest::LoadU8(frame + 97);
      const uint32_t source_channels = guest::LoadU8(frame + 113);
      const uint32_t out_channel = entry.output_channel();
      const double goal = double(entry.target_level());
      const uint32_t in_channel = entry.input_channel();
      const uint32_t out = (out_channel << 10) + target_samples;
      const uint32_t in = (in_channel << 10) + XAudioBufferFormatOut(source_format).samples();
      if (out_channel >= target_channels) {
        continue;
      }
      if (in_channel >= source_channels) {
        if (m.overwrite() != 0) {
          XMemSetCall(out, 1024, 0x824666A4, frame, call);
        }
        continue;
      }
      const double level = double(entry.level());
      const double difference = double(float(goal - level));
      const bool overwrite = m.overwrite() != 0;
      const double first = double(float(difference * LoadSingle(0x82008058)));
      const double each = double(float(first * LoadSingle(0x820021F8)));
      // The ramp's start and steps as the original leaves them in its frame
      // (+80 the level, +84 the step a frame, +88 a vector's, the vectors at
      // +128 and +144) for MixRamp to read back.
      const auto ramp_in_frame = [&] {
        guest::StoreFloat(frame + 80, float(level));
        RampConstants(frame);
        guest::StoreFloat(frame + 84, float(first));
        guest::StoreFloat(frame + 88, float(each));
        return RampVectors(frame);
      };
      if (!overwrite) {
        // Native: the ramp from those values, the frame left out (nothing
        // reads it after).
        kernels_native::Run(
            "XAudioMatrix::Mix's ramp", {{out, 1024}},
            [&] {
              ramp_in_frame();
              return MatrixMixRampTranslated(out, in, frame + 128, frame + 144, 256);
            },
            [&] {
              return kernels_native::MatrixMixRampFrom(
                  out, in, std::bit_cast<uint32_t>(float(first)),
                  std::bit_cast<uint32_t>(float(level)), std::bit_cast<uint32_t>(float(each)),
                  256);
            });
        entry.set_level(float(goal));
        continue;
      }
      // Overwritten: out = in x the ramp. Native (the same floats, the frame
      // left out), else the translated loop.
      if (kernels_native::On() &&
          kernels_native::MatrixMixRampOver(out, in, std::bit_cast<uint32_t>(float(first)),
                                            std::bit_cast<uint32_t>(float(level)),
                                            std::bit_cast<uint32_t>(float(each)))) {
        entry.set_level(float(goal));
        continue;
      }
      Vec v0 = ramp_in_frame();
      {
        FlushToZero flush;
        for (uint32_t k = 0; k < 64; k++) {
          const Vec v12 = v0;
          Vec v13 = LoadAligned(in + 16 * k);
          v13 = Mul(v13, v12);
          const Vec v11 = LoadAligned(frame + 144);
          v0 = Add(v0, v11);
          StoreAligned(out + 16 * k, v13);
        }
      }
      entry.set_level(float(goal));
      StoreAligned(frame + 128, v0);
    }
  } else if (source != target && guest::LoadU8(frame + 97) != 0) {
    uint32_t offset = 0;
    for (uint32_t i = 0; i < guest::LoadU8(frame + 97); i++, offset += 1024) {
      const uint32_t out = offset + XAudioBufferFormatOut(target_format).samples();
      const uint32_t in = offset + XAudioBufferFormatOut(source_format).samples();
      const bool overwrite = m.overwrite() != 0;
      if (i >= guest::LoadU8(frame + 113)) {
        if (overwrite) {
          XMemSetCall(out, 1024, 0x824667B8, frame, call);
          continue;
        }
        break;
      }
      if (overwrite) {
        XMemCpyCall(out, in, 1024, 0x824667A0, frame, call);
        continue;
      }
      // A ramp from 1.0 by 0: each channel added as it is (native: from
      // those values, the frame left out).
      kernels_native::Run(
          "XAudioMatrix::Mix's ramp from 1", {{out, 1024}},
          [&] {
            RampConstants(frame);
            CopyFloat(frame + 88, 0x82000A30);
            CopyFloat(frame + 84, 0x82000A34);
            CopyFloat(frame + 80, 0x82000A34);
            const Vec constants = LoadAligned(frame + 160);
            Vec v0 = SplatFirst(LoadLeft(frame + 84));
            StoreAligned(frame + 144, v0);
            const Vec v13 = SplatFirst(LoadLeft(frame + 88));
            {
              FlushToZero flush;
              v0 = Madd(v0, constants, v13);
            }
            StoreAligned(frame + 128, v13);
            StoreAligned(frame + 128, v0);
            StoreAligned(frame + 144, SplatFirst(LoadLeft(frame + 80)));
            return MatrixMixRampTranslated(out, in, frame + 128, frame + 144, 256);
          },
          [&] {
            return kernels_native::MatrixMixRampFrom(out, in, guest::LoadU32(0x82000A34),
                                                     guest::LoadU32(0x82000A30),
                                                     guest::LoadU32(0x82000A34), 256);
          });
    }
  }
  SpinRelease(thread, call);
  return 0;
}

// --- The volume meter ---

namespace {

// The meter's sums four samples at a time: SSE2 on x86-64 (the byte swap by
// guest::SwapVector, pshufb on the main build and SSE2 shifts on compat),
// NEON on ARM64, four scalar lanes elsewhere.
#if defined(__SSE2__)
using F4 = __m128;
using U4 = __m128i;
inline F4 LoadBig4(const uint8_t* p) {
  return _mm_castsi128_ps(guest::SwapVector(_mm_loadu_si128(reinterpret_cast<const __m128i*>(p))));
}
inline F4 Splat4(float x) { return _mm_set1_ps(x); }
inline U4 ZeroU4() { return _mm_setzero_si128(); }
inline F4 Add4(F4 a, F4 b) { return _mm_add_ps(a, b); }
inline F4 Mul4(F4 a, F4 b) { return _mm_mul_ps(a, b); }
inline F4 Abs4(F4 x) { return _mm_and_ps(x, _mm_castsi128_ps(_mm_set1_epi32(0x7FFFFFFF))); }
// The original's peak step lane by lane: peak > x ? peak : x (maxps' rule,
// so x on a NaN).
inline F4 Peak4(F4 peak, F4 x) { return _mm_max_ps(peak, x); }
// Each lane's count +1 where x > t (false on a NaN).
inline U4 CountOver4(U4 count, F4 x, F4 t) {
  return _mm_sub_epi32(count, _mm_castps_si128(_mm_cmpgt_ps(x, t)));
}
inline void Store4(float* out, F4 v) { _mm_storeu_ps(out, v); }
inline void StoreU4(uint32_t* out, U4 v) { _mm_storeu_si128(reinterpret_cast<__m128i*>(out), v); }
#elif defined(__aarch64__)
using F4 = float32x4_t;
using U4 = uint32x4_t;
inline F4 LoadBig4(const uint8_t* p) { return vreinterpretq_f32_u8(vrev32q_u8(vld1q_u8(p))); }
inline F4 Splat4(float x) { return vdupq_n_f32(x); }
inline U4 ZeroU4() { return vdupq_n_u32(0); }
inline F4 Add4(F4 a, F4 b) { return vaddq_f32(a, b); }
inline F4 Mul4(F4 a, F4 b) { return vmulq_f32(a, b); }
inline F4 Abs4(F4 x) { return vabsq_f32(x); }
inline F4 Peak4(F4 peak, F4 x) { return vbslq_f32(vcgtq_f32(peak, x), peak, x); }
inline U4 CountOver4(U4 count, F4 x, F4 t) { return vsubq_u32(count, vcgtq_f32(x, t)); }
inline void Store4(float* out, F4 v) { vst1q_f32(out, v); }
inline void StoreU4(uint32_t* out, U4 v) { vst1q_u32(out, v); }
#else
struct F4 {
  float v[4];
};
struct U4 {
  uint32_t v[4];
};
inline F4 LoadBig4(const uint8_t* p) {
  F4 r;
  for (int i = 0; i < 4; i++) {
    uint32_t w;
    std::memcpy(&w, p + 4 * i, 4);
    r.v[i] = std::bit_cast<float>(__builtin_bswap32(w));
  }
  return r;
}
inline F4 Splat4(float x) { return {{x, x, x, x}}; }
inline U4 ZeroU4() { return {{0, 0, 0, 0}}; }
inline F4 Add4(F4 a, F4 b) {
  for (int i = 0; i < 4; i++) a.v[i] += b.v[i];
  return a;
}
inline F4 Mul4(F4 a, F4 b) {
  for (int i = 0; i < 4; i++) a.v[i] *= b.v[i];
  return a;
}
inline F4 Abs4(F4 x) {
  for (int i = 0; i < 4; i++) x.v[i] = std::fabs(x.v[i]);
  return x;
}
inline F4 Peak4(F4 peak, F4 x) {
  for (int i = 0; i < 4; i++) peak.v[i] = peak.v[i] > x.v[i] ? peak.v[i] : x.v[i];
  return peak;
}
inline U4 CountOver4(U4 count, F4 x, F4 t) {
  for (int i = 0; i < 4; i++) count.v[i] += x.v[i] > t.v[i] ? 1 : 0;
  return count;
}
inline void Store4(float* out, F4 v) { std::memcpy(out, v.v, 16); }
inline void StoreU4(uint32_t* out, U4 v) { std::memcpy(out, v.v, 16); }
#endif

// A peak vector's lanes folded with the original's rule (from 0, as each
// channel's peak starts), and a count vector's lanes added.
float PeakOf(F4 peaks) {
  float lanes[4];
  Store4(lanes, peaks);
  float peak = 0;
  for (const float x : lanes) {
    if (!(peak > x)) {
      peak = x;
    }
  }
  return peak;
}
uint32_t CountOf(U4 counts) {
  uint32_t lanes[4];
  StoreU4(lanes, counts);
  return lanes[0] + lanes[1] + lanes[2] + lanes[3];
}

// One channel's 256 samples (big-endian floats at `p`): the sum of squares,
// the peak magnitude and how many magnitudes are past the threshold. Four
// partial sums, so not the original's rounding.
struct MeterSums {
  float squares, peak;
  uint32_t past;
};
MeterSums MeterChannel(const uint8_t* p, float threshold) {
  const F4 t = Splat4(threshold);
  F4 squares[4] = {Splat4(0), Splat4(0), Splat4(0), Splat4(0)};
  F4 peaks[2] = {Splat4(0), Splat4(0)};
  U4 counts[2] = {ZeroU4(), ZeroU4()};
  for (uint32_t b = 0; b < 1024; b += 64) {
    for (int k = 0; k < 4; k++) {
      const F4 x = LoadBig4(p + b + 16 * k);
      const F4 magnitude = Abs4(x);
      squares[k] = Add4(squares[k], Mul4(x, x));
      peaks[k & 1] = Peak4(peaks[k & 1], magnitude);
      counts[k & 1] = CountOver4(counts[k & 1], magnitude, t);
    }
  }
  float lanes[4];
  Store4(lanes, Add4(Add4(squares[0], squares[1]), Add4(squares[2], squares[3])));
  return {(lanes[0] + lanes[1]) + (lanes[2] + lanes[3]), PeakOf(Peak4(peaks[0], peaks[1])),
          CountOf(counts[0]) + CountOf(counts[1])};
}

// The two fold-downs of a 6-channel buffer (channel 0's big-endian floats at
// `p`, 1,024 bytes a channel): left = front left + side x surround left +
// center x the center's scale, right the same with the right channels; each
// one's peak magnitude and how many magnitudes are past the threshold.
struct FoldDownSums {
  float peak_left, peak_right;
  uint32_t past_left, past_right;
};
FoldDownSums MeterFoldDowns(const uint8_t* p, float side, float center, float threshold) {
  const F4 t = Splat4(threshold), s = Splat4(side), cs = Splat4(center);
  F4 peak_left = Splat4(0), peak_right = Splat4(0);
  U4 past_left = ZeroU4(), past_right = ZeroU4();
  for (uint32_t b = 0; b < 1024; b += 16) {
    const F4 c = Mul4(LoadBig4(p + 2048 + b), cs);
    const F4 left = Abs4(Add4(Add4(Mul4(LoadBig4(p + 4096 + b), s), LoadBig4(p + b)), c));
    const F4 right = Abs4(Add4(Add4(Mul4(LoadBig4(p + 5120 + b), s), LoadBig4(p + 1024 + b)), c));
    peak_left = Peak4(peak_left, left);
    peak_right = Peak4(peak_right, right);
    past_left = CountOver4(past_left, left, t);
    past_right = CountOver4(past_right, right, t);
  }
  return {PeakOf(peak_left), PeakOf(peak_right), CountOf(past_left), CountOf(past_right)};
}

// The original adds the threshold once for each sample past it.
float ThresholdSum(uint32_t past, double threshold) { return float(double(past) * threshold); }

}  // namespace

uint64_t MeterProcess(uint32_t meter, uint32_t buffer, uint32_t frame) {
  ITC_NATIVE_RUNNING("sub_825A6210 VolumeMeter::Process");
  const VolumeMeter m(meter);
  BufferGetFormatThunk(buffer, frame + 80);
  const uint32_t meter_channels = m.channels();
  uint32_t channels = guest::LoadU8(frame + 81);
  if (channels >= meter_channels) {
    channels = meter_channels;
  }
  const double zero = LoadSingle(0x82000A34);
  const double threshold = double(XaudioObjectsGlobals::meter_threshold());
  double counted = zero;  // f10: also the second fold-down's sum
  uint32_t sample = 0;    // r8: runs on across the channels
  // The buffer's channels as host bytes (1,024 a channel), read four samples
  // at a time; else the translated loops below, a sample at a time.
  const uint32_t buffer_samples = XAudioBufferFormatOut(frame + 80).samples();
  const uint8_t* host = channels != 0 ? guest::PlainRange(buffer_samples, channels << 10) : nullptr;
  if (meter_channels != 0) {
    const double scale = LoadSingle(0x82008058);
    for (uint32_t c = 0; c < m.channels(); c = (c + 1) & 0xFF) {
      const uint32_t history = m.history_slot();
      const uint32_t length = m.history_length();
      double peak = counted, sum = counted, squares = counted;
      const uint32_t quotient = length != 0 ? history / length : 0;
      const uint32_t slot = history - uint32_t(int64_t(int32_t(quotient)) * int64_t(int32_t(length)));
      const uint32_t index =
          uint32_t(int64_t(int32_t(slot)) * int64_t(int32_t(m.channels()))) + c;
      if (c < channels && host != nullptr) {
        // sample runs from 0 across the channels: channel c's are at c x 256.
        const MeterSums s = MeterChannel(host + (c << 10), float(threshold));
        peak = s.peak;
        sum = ThresholdSum(s.past, threshold);
        squares = double(float(std::sqrt(double(float(double(s.squares) * scale)))));
        sample = (sample + 256) & 0xFFFF;
      } else if (c < channels) {
        const uint32_t samples = buffer_samples;
        for (uint32_t k = 0; k < 256; k++) {
          const uint32_t at = (sample & 0xFFFF) * 4 + samples;
          const double x = LoadSingle(at);
          const double magnitude = std::bit_cast<double>(std::bit_cast<uint64_t>(x) & ~(1ull << 63));
          squares = double(float(base::Fma(x, x, squares)));
          if (!(peak > magnitude)) {
            peak = magnitude;
          }
          const double again = std::bit_cast<double>(
              std::bit_cast<uint64_t>(LoadSingle(at)) & ~(1ull << 63));
          sample = (sample + 1) & 0xFFFF;
          if (again > threshold) {
            sum = double(float(sum + threshold));
          }
        }
        squares = double(float(std::sqrt(double(float(squares * scale)))));
      }
      guest::StoreFloat(m.rms() + index * 4, float(squares));
      guest::StoreFloat(index * 4 + m.threshold_sums().address, float(sum));
      guest::StoreFloat(index * 4 + m.peaks().address, float(peak));
    }
  }
  if (m.channels() == 8 && channels == 6 && host != nullptr) {
    const FoldDownSums f = MeterFoldDowns(host, float(LoadSingle(0x82001BE4)),
                                          float(LoadSingle(0x8200295C)), float(threshold));
    guest::StoreFloat(m.threshold_sums().values_address() + 24,
                      ThresholdSum(f.past_left, threshold));
    guest::StoreFloat(m.threshold_sums().values_address() + 28,
                      ThresholdSum(f.past_right, threshold));
    guest::StoreFloat(m.peaks().values_address() + 24, f.peak_left);
    guest::StoreFloat(m.peaks().values_address() + 28, f.peak_right);
  } else if (m.channels() == 8 && channels == 6) {
    const uint32_t samples = buffer_samples;
    double peak_left = counted, peak_right = counted, sum_left = counted;
    const double side = LoadSingle(0x82001BE4);
    const double center = LoadSingle(0x8200295C);
    const auto at = [&](uint32_t k) { return LoadSingle(samples + 4 * k); };
    const auto magnitude = [](double x) {
      return std::bit_cast<double>(std::bit_cast<uint64_t>(x) & ~(1ull << 63));
    };
    for (uint32_t i = 0; i < 256; i++) {
      const double c = double(float(at(i + 512) * center));
      double left = double(float(base::Fma(at(i + 1024), side, at(i))));
      double right = double(float(base::Fma(at(i + 1280), side, at(i + 256))));
      left = double(float(left + c));
      right = double(float(right + c));
      if (!(peak_left > magnitude(left))) {
        peak_left = magnitude(left);
      }
      if (!(peak_right > magnitude(right))) {
        peak_right = magnitude(right);
      }
      if (magnitude(left) > threshold) {
        sum_left = double(float(sum_left + threshold));
      }
      if (magnitude(right) > threshold) {
        counted = double(float(counted + threshold));
      }
    }
    // The fold-downs to slots 6 and 7 of the arrays' first words.
    guest::StoreFloat(m.threshold_sums().values_address() + 24, float(sum_left));
    guest::StoreFloat(m.threshold_sums().values_address() + 28, float(counted));
    guest::StoreFloat(m.peaks().values_address() + 24, float(peak_left));
    guest::StoreFloat(m.peaks().values_address() + 28, float(peak_right));
  }
  const uint32_t history = m.history_slot() + 1;
  m.set_history_slot(history);
  if (history == m.channels()) {
    m.set_filled(1);
  }
  return 0;
}

// --- The render driver's set-up and the reverb's small parts ---

uint32_t RenderDriverSetUpThunk(uint32_t driver, uint32_t descriptor, uint32_t* r4) {
  ITC_NATIVE_RUNNING("sub_824657C8 the render driver's set-up");
  *r4 = XAudioObjectDescriptor(descriptor).render_device();
  return Method(driver, 28);
}

void ReverbDestruct(uint32_t reverb) {
  ITC_NATIVE_RUNNING("sub_824656B8 Reverb::Destruct");
  const Reverb r(reverb);
  r.set_vtable(0x8204AAB0);
  r.set_inner_vtable(0x8204AA94);
  const uint32_t offset = r.core_vtable().base_offset();
  guest::StoreU32(offset + r.core_vtable_address(), 0x8204AA74);
  r.set_lines_vtable(0x8204A868);
  r.set_inner_vtable(kRootVtable);
}

void ReverbDefaults(uint32_t out) {
  ITC_NATIVE_RUNNING("sub_82467538 ReverbCore::Defaults");
  using G = XaudioObjectsGlobals;
  const NativeReverbParams p(out);
  CopyFloat(p.room_filter_freq_address(), G::reverb_default_room_filter_freq_address());
  p.set_reflections_delay(5);
  CopyFloat(p.decay_time_address(), G::reverb_default_decay_time_address());
  p.set_reverb_delay(5);
  p.set_position_left(6);
  CopyFloat(p.room_filter_main_address(), G::reverb_default_gain_address());
  p.set_position_right(6);
  CopyFloat(p.room_filter_hf_address(), G::reverb_default_gain_address());
  p.set_rear_delay(5);
  CopyFloat(p.reflections_gain_address(), G::reverb_default_gain_address());
  CopyFloat(p.reverb_gain_address(), G::reverb_default_gain_address());
  p.set_early_diffusion(8);
  CopyFloat(p.density_address(), G::reverb_default_density_address());
  p.set_late_diffusion(8);
  CopyFloat(p.room_size_address(), G::reverb_default_density_address());
  p.set_low_eq_gain(8);
  p.set_low_eq_cutoff(4);
  p.set_high_eq_gain(8);
  p.set_high_eq_cutoff(4);
}

uint32_t LargestPrimeBelow(uint32_t n) {
  ITC_NATIVE_RUNNING("sub_8246DFE8 LargestPrimeBelow");
  if (n <= 1) {
    return 1;
  }
  if (n >= 9973) {
    return 9973;
  }
  const uint32_t kPrimes = XaudioObjectsGlobals::primes_address();
  uint32_t low = 0, high = 1229, middle = 1;
  for (;;) {
    const uint32_t previous = middle;
    middle = (high + low) >> 1;
    const uint32_t prime = guest::LoadU32(kPrimes + 4 * middle);
    if (prime == n) {
      break;
    }
    if (prime > n) {
      high = middle - 1;
    } else {
      low = middle + 1;
    }
    if (middle == previous) {
      break;
    }
  }
  return guest::LoadU32(kPrimes + 4 * middle);
}

void FillDelayLine(uint32_t line, uint32_t groups) {
  switch (groups) {
    case 2048: ITC_NATIVE_RUNNING("sub_82467720 the reverb's delay line fill (2,048)"); break;
    case 64: ITC_NATIVE_RUNNING("sub_82467788 the reverb's delay line fill (64)"); break;
    case 16: ITC_NATIVE_RUNNING("sub_824677F0 the reverb's delay line fill (16)"); break;
    case 256: ITC_NATIVE_RUNNING("sub_82467858 the reverb's delay line fill (256)"); break;
    case 32: ITC_NATIVE_RUNNING("sub_824678C0 the reverb's delay line fill (32)"); break;
    case 128: ITC_NATIVE_RUNNING("sub_82467928 the reverb's delay line fill (128)"); break;
    case 512: ITC_NATIVE_RUNNING("sub_82467990 the reverb's delay line fill (512)"); break;
  }
  uint32_t at = line + 12;
  for (uint32_t i = 0; i < groups; i++, at += 32) {
    for (uint32_t k = 0; k < 8; k++) {
      CopyFloat(at - 4 + 4 * k, line + 4);
    }
  }
  guest::StoreU32(line, 0);
}

void FilterCoefficient(uint32_t filter) {
  ITC_NATIVE_RUNNING("sub_824675B8 ReverbCore::FilterCoefficient");
  const auto single = [&](uint32_t address) { return LoadSingle(address); };
  const auto dbl = [&](uint32_t address) {
    return std::bit_cast<double>(uint64_t(guest::LoadU64(address)));
  };
  const auto f = [](double x) { return double(float(x)); };
  using G = XaudioObjectsGlobals;
  const schema::ReverbLowPass lp(filter);
  double f0 = double(lp.level_b());
  double f13 = double(lp.level_a());
  const double f29 = f(f0 + f13);
  const double f26 = double(G::reverb_default_gain());
  f0 = double(G::reverb_default_decay_time());
  const double f28 = f29 < f26 ? f(f13 / f29) : f0;
  double f12 = f(f0 - f28);
  f13 = double(lp.frequency());
  f0 = f13 * G::two_pi();
  f13 = double(lp.rate());
  f12 = f(f12 * f29);
  double f31 = dbl(0x8200F728);
  f13 = f0 / f13;
  f0 = single(0x82001FBC);
  double f2 = f(f12 * f0);
  const double f27 = f(f13);
  double f1 = c_runtime::Pow(f31, f2);
  f1 = f(f1);
  const double f30 = dbl(0x820022B8);
  f1 = c_runtime::Pow(f1, f30);
  f0 = f1;
  f12 = f(f28 * f29);
  f1 = f31;
  f13 = single(0x82002204);
  f31 = f(f0);
  f2 = f(f12 * f13);
  f1 = c_runtime::Pow(f1, f2);
  f1 = f(f1);
  lp.set_gain(float(f1));
  f1 = c_runtime::Pow(f1, f30);
  const double limit = double(G::filter_limit());
  f0 = f(f1);
  lp.set_gain(float(f0));
  if (!(f31 < limit)) {
    lp.set_coefficient(float(f26));
    return;
  }
  f1 = c_runtime::Cos(f27);
  double f11 = f(f31 * f31);
  const double two = dbl(0x820056D8);
  f0 = dbl(0x82002250);
  f13 = f0 - f31;
  const double f10 = f(f13);
  f13 = f(f1);
  double f9 = f(f13 * f13);
  const double f8 = f(f13 * f31);
  f13 = f0 - f13;
  f9 = f0 - f9;
  f0 = f0 - f8;
  f13 = f13 * f31;
  f11 = f9 * f11;
  f13 = base::Fma(f13, two, -f11);
  f13 = std::sqrt(f13);
  f0 = f0 - f13;
  f0 = f(f0);
  f0 = f(f0 / f10);
  lp.set_coefficient(float(f0));
}

uint64_t ReverbSetParameters(uint32_t reverb, uint32_t kind, uint32_t data,
                             uint32_t thread, uint32_t frame, const GuestCall& call) {
  ITC_NATIVE_RUNNING("sub_82462148 Reverb::SetParameters");
  const uint32_t which = kind & 0xFF;
  if (which >= 3) {
    return 0xFFFFFFFF80070057ull;  // E_INVALIDARG
  }
  const Reverb r(reverb);
  const I3dl2Reverb core(r.core_vtable_address());
  const ReverbParameterData given(data);
  if (which == 2) {
    const double gain = LoadSingle(given.value_address());
    SpinTake(thread, call);
    SpinTake(thread, call);
    core.set_pending_gain(float(double(float(gain * LoadSingle(0x82002A0C)))));
    core.set_gain_changed(1);
  } else if (which == 1) {
    const uint32_t source = given.value();
    SpinTake(thread, call);
    SpinTake(thread, call);
    Copy(core.pending_i3dl2_address(), source, 48, 0x824622D8, frame, call);
    core.set_i3dl2_changed(1);
  } else {
    // The native parameters read into the frame over the defaults.
    const uint32_t source = given.value();
    const uint32_t local = frame + 80;
    SetRegs(call, Args({local}));
    ReverbDefaults(local);
    guest::StoreU32(local, guest::LoadU32(source));
    static constexpr uint8_t kBytes[] = {4, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 5};
    for (uint32_t i = 0; i < 12; i++) {
      guest::StoreU32(local + 4 + 4 * i, guest::LoadU8(source + kBytes[i]));
    }
    for (uint32_t i = 0; i < 6; i++) {
      CopyFloat(local + 52 + 4 * i, source + 16 + 4 * i);
    }
    guest::StoreFloat(local + 76,
                      float(double(float(LoadSingle(source + 40) *
                                         LoadSingle(0x82002A0C)))));
    guest::StoreFloat(local + 80,
                      float(double(float(LoadSingle(source + 44) *
                                         double(XaudioObjectsGlobals::reverb_room_size_scale())))));
    SpinTake(thread, call);
    SpinTake(thread, call);
    Copy(core.pending_reflections_delay_address(), local, NativeReverbParams::kSize,
         0x8246244C, frame, call);
    core.set_parameters_changed(1);
  }
  SpinRelease(thread, call);
  SpinRelease(thread, call);
  return 0;
}

namespace {

// fctiwz as the translated code computes it (the word stfiwx stores).
uint32_t ToWord(double value) {
  return std::isnan(value)            ? 0x80000000u
         : value >= double(INT_MAX) ? uint32_t(INT_MAX)
                                    : uint32_t(simde_mm_cvttsd_si32(simde_mm_load_sd(&value)));
}

// The decay HF ratio's log10 times the double at `scale`, by fctiwz through
// the frame's word at +80, to a step: 0 below -8, the step + 8 below 0,
// else 8.
uint32_t DecayStep(double log, uint32_t scale, uint32_t frame) {
  const double product =
      double(float(log)) * std::bit_cast<double>(uint64_t(guest::LoadU64(scale)));
  guest::StoreU32(frame + 80, ToWord(product));
  const int32_t step = int32_t(guest::LoadU32(frame + 80));
  return step < -8 ? 0u : step < 0 ? uint32_t(step + 8) : 8u;
}

}  // namespace

double I3dl2ToNative(uint32_t in, uint32_t out, uint32_t frame) {
  ITC_NATIVE_RUNNING("sub_82469418 I3dl2::ToNative");
  const auto f = [](double x) { return double(float(x)); };
  // A word through the frame (std, lfd, fcfid) and frsp: `bits` the 64 bits
  // stored.
  const auto integer = [&](uint64_t bits) {
    guest::StoreU64(frame + 80, bits);
    return f(double(int64_t(bits)));
  };
  const auto level = [&](uint32_t address) {
    return uint64_t(int64_t(int32_t(guest::LoadU32(address))));
  };
  using G = XaudioObjectsGlobals;
  // The 12 I3DL2 parameters at `in` (I3dl2Reverb's +4 on).
  const I3dl2Reverb i3dl2(in - 4);
  const NativeReverbParams o(out);
  o.set_rear_delay(G::reverb_default_rear_delay());
  o.set_position_left(G::reverb_default_position());
  o.set_position_right(G::reverb_default_position());
  o.set_position_matrix_left(G::reverb_default_position_matrix());
  o.set_position_matrix_right(G::reverb_default_position_matrix());
  CopyFloat(o.room_size_address(), G::reverb_default_density_address());
  double f0 = integer(level(i3dl2.room_address()));
  const double f31 = LoadSingle(0x8200222C);
  o.set_room_filter_main(float(f(f0 * f31)));
  const uint64_t room_hf = level(i3dl2.room_hf_address());
  o.set_low_eq_cutoff(4);
  o.set_high_eq_cutoff(6);
  f0 = integer(room_hf);
  const double f30 = LoadSingle(0x82000A30);
  o.set_room_filter_hf(float(f(f0 * f31)));
  double f1;
  if (!(double(i3dl2.decay_hf_ratio()) < f30)) {
    o.set_high_eq_gain(8);
    f1 = c_runtime::Log10(double(i3dl2.decay_hf_ratio()));
    o.set_low_eq_gain(DecayStep(f1, G::decay_scale_high_address(), frame));
    f0 = f(double(i3dl2.decay_time()) * double(i3dl2.decay_hf_ratio()));
    o.set_decay_time(float(f0));
  } else {
    o.set_low_eq_gain(8);
    f1 = c_runtime::Log10(double(i3dl2.decay_hf_ratio()));
    o.set_high_eq_gain(DecayStep(f1, G::decay_scale_low_address(), frame));
    CopyFloat(o.decay_time_address(), i3dl2.decay_time_address());
  }
  f0 = integer(level(i3dl2.reflections_address()));
  o.set_reflections_gain(float(f(f0 * f31)));
  // The reflections delay, clamped below the table's word less 1 and to at
  // least 1.
  const uint32_t reflections_limit = G::reverb_reflections_delay_limit();
  f0 = double(i3dl2.reflections_delay());
  double f13 = integer(reflections_limit);
  const double f12 = LoadSingle(0x82001BDC);
  f0 = f(f0 * f12);
  if (!(f0 < f13)) {
    f0 = f(f13 - f30);
  }
  if (!(f0 > f30)) {
    f0 = f30;
  }
  o.set_reflections_delay(uint32_t(ToFixed(f0)));
  f0 = integer(level(i3dl2.reverb_address()));
  o.set_reverb_gain(float(f(f0 * f31)));
  // The reverb delay, clamped below the table's word less 1 only.
  const uint32_t reverb_limit = G::reverb_reverb_delay_limit();
  f0 = f(double(i3dl2.reverb_delay()) * f12);
  f13 = integer(reverb_limit);
  if (!(f0 < f13)) {
    f0 = f(f13 - f30);
  }
  o.set_reverb_delay(uint32_t(ToFixed(f0)));
  // The diffusion, scaled.
  f0 = f(double(i3dl2.diffusion()) * LoadSingle(0x82002C4C));
  guest::StoreU32(frame + 80, uint32_t(ToFixed(f0)));
  const uint32_t diffusion = guest::LoadU32(frame + 80);
  o.set_early_diffusion(diffusion);
  o.set_late_diffusion(diffusion);
  CopyFloat(o.density_address(), i3dl2.density_address());
  CopyFloat(o.room_filter_freq_address(), i3dl2.hf_reference_address());
  return f1;
}

// --- The reverb's construction ---

uint64_t I3dl2ParamsConstruct(uint32_t object, uint32_t flag, uint32_t frame) {
  ITC_NATIVE_RUNNING("sub_82469848 I3dl2Params::I3dl2Params");
  const I3dl2Reverb o(object);
  guest::StoreU32(frame + 80, 0);
  if (flag != 0) {
    o.set_vtable(0x8204B948);
    // Standalone, its lines at +52.
    ReverbCoreInit(o.pending_reflections_delay_address());
  }
  const uint32_t offset = o.vtable().base_offset();
  guest::StoreU32(offset + object, 0x8204AA74);
  CopyFloat(o.room_rolloff_factor_address(), 0x82000A34);
  CopyFloat(o.decay_time_address(), 0x82000A30);
  o.set_room(-10000);
  o.set_room_hf(0);
  o.set_reflections(-10000);
  CopyFloat(o.decay_hf_ratio_address(), 0x82001BE4);
  o.set_reverb(-10000);
  CopyFloat(o.reflections_delay_address(), 0x82002FB0);
  CopyFloat(o.reverb_delay_address(), 0x8200256C);
  CopyFloat(o.diffusion_address(), 0x82002A0C);
  CopyFloat(o.density_address(), 0x82002A0C);
  CopyFloat(o.hf_reference_address(), 0x82001FCC);
  return object;
}

uint64_t ReverbConstruct(uint32_t reverb, uint32_t descriptor, uint32_t frame) {
  ITC_NATIVE_RUNNING("sub_82465608 Reverb::Reverb");
  const Reverb r(reverb);
  const I3dl2Reverb core(r.core_vtable_address());
  r.set_inner_vtable(kObjectBaseVtable);
  r.set_ref_count(1);
  r.set_owner(XAudioObjectDescriptor(descriptor).owner());
  r.set_vtable(0x8204AAB0);
  r.set_inner_vtable(0x8204AA94);
  guest::StoreU32(frame + 80, 0);
  core.set_vtable(0x8204AA8C);
  ReverbCoreInit(core.core_vtable_address());
  I3dl2ParamsConstruct(core.address, 0, Below(frame, 112));
  const uint32_t offset = core.vtable().base_offset();
  guest::StoreU32(offset + core.address, 0x8204AA88);
  ReverbDefaults(core.pending_reflections_delay_address());
  r.set_time_spent(0);
  r.set_passes(0);
  return reverb;
}

uint64_t ReverbCreate(uint32_t descriptor, uint32_t allocator, uint32_t out,
                      uint32_t frame, const GuestCall& call) {
  ITC_NATIVE_RUNNING("sub_82465710 Reverb::Create");
  const uint64_t object = Allocate(allocator, Reverb::kSize, 0x82465744, frame, call);
  if (uint32_t(object) == 0) {
    return kEOutOfMemory;
  }
  // Reverb::Reverb returns its r3 (the allocation's, all 64 bits).
  ReverbConstruct(uint32_t(object), descriptor, Below(frame, 128));
  const uint32_t reverb = uint32_t(object);
  call(Method(reverb, 28), 0x82465790, At(frame, Args({object, descriptor, allocator})));
  const uint64_t r3 = LastCallR3();
  if (int32_t(r3) >= 0) {
    FactoryObjectOut(out).set_object(reverb);
    return r3;
  }
  call(Method(reverb + 4, 12), 0x824657BC, At(frame, Args({object + 4})));
  return r3;
}

// --- The reverb's pass ---

uint64_t I3dl2SetParameter(uint32_t object, uint32_t index, uint32_t value,
                           uint32_t frame, const GuestCall& call) {
  ITC_NATIVE_RUNNING("sub_824696F0 I3dl2::SetParameter");
  const I3dl2Reverb o(object);
  if (index == 0) {
    Copy(o.room_address(), value, 48, 0x8246976C, frame, call);
  } else if (index <= 12) {
    // Words for room, room HF, reflections and reverb (1, 2, 6, 8); the
    // floats copied through f0 (lfs, stfs): their bits.
    guest::StoreU32(o.room_address() + 4 * (index - 1),
                    guest::LoadU32(value + 4 * (index - 1)));
  }
  const uint32_t native = frame + 80;
  ReverbDefaults(native);
  I3dl2ToNative(o.room_address(), native, Below(frame, 128));
  const uint32_t core = o.vtable().base_offset() + object;
  return ReverbCoreApply(core, native, Below(frame, 432), call);
}

uint64_t ReverbRun(uint64_t core64, uint32_t inputs, uint32_t outputs,
                   uint32_t thread, uint32_t frame, const GuestCall& call) {
  ITC_NATIVE_RUNNING("sub_82465258 Reverb::Run");
  const I3dl2Reverb core{uint32_t(core64)};
  const auto proper = [&] { return core.vtable().base_offset() + core64; };
  SpinTake(thread, call);
  if (core.gain_changed() != 0) {
    // ReverbCore::SetGain (sub_82467A00), merged: fmuls, stfs.
    const double gain =
        double(float(double(core.pending_gain()) * LoadSingle(0x8200222C)));
    ReverbCore(uint32_t(proper())).set_gain(float(gain));
  }
  if (core.parameters_changed() != 0) {
    ReverbCoreApply(uint32_t(proper()), core.pending_reflections_delay_address(),
                    Below(frame, 432), call);
  } else if (core.i3dl2_changed() != 0) {
    I3dl2SetParameter(core.address, 0, core.pending_i3dl2_address(), Below(frame, 192),
                      call);
  }
  core.set_gain_changed(0);
  core.set_parameters_changed(0);
  core.set_i3dl2_changed(0);
  SpinRelease(thread, call);
  return ReverbCoreProcess(proper(), inputs, outputs, frame);
}

uint64_t ReverbProcess(uint32_t reverb, uint32_t input, uint32_t output,
                       uint32_t thread, uint32_t frame, const GuestCall& call) {
  ITC_NATIVE_RUNNING("sub_82465428 Reverb::Process");
  // GetFormat's r3 (always 0: these errors aren't reached).
  for (const auto& [iface, out] : {std::pair{input, frame + 120}, std::pair{output, frame + 104}}) {
    const int32_t result = int32_t(BufferGetFormatThunk(iface, out));
    if (result < 0) {
      return uint64_t(int64_t(result));
    }
  }
  guest::StoreU8(frame + 104, 0);
  guest::StoreU8(frame + 105, 6);
  XAudioBufferFormatOut(frame + 104).set_sample_rate(48000);
  uint64_t cleared;
  if (const auto result = BufferClearThunk(output, frame + 104, 3)) {
    cleared = uint64_t(int64_t(int32_t(*result)));
  } else {
    call(kBufferClearThunk, 0x82465498, At(frame, Args({output, frame + 104, 3})));
    cleared = LastCallR3();
  }
  if (int32_t(cleared) < 0) {
    return cleared;
  }
  const uint32_t channels = guest::LoadU8(frame + 121);
  if (channels < 1) {
    return 0;
  }
  if (channels >= 3) {
    return 0xFFFFFFFF80070057ull;  // E_INVALIDARG
  }
  const Reverb r(reverb);
  const uint32_t core = r.core_vtable_address();
  ReverbSetStereo(r.core_vtable().base_offset() + reverb + 16, channels == 1 ? 1 : 0);
  const uint32_t in = XAudioBufferFormatOut(frame + 120).samples();
  guest::StoreU32(frame + 80, in);
  guest::StoreU32(frame + 84, in + 1024);
  const uint32_t out = XAudioBufferFormatOut(frame + 104).samples();
  guest::StoreU32(frame + 144, out);
  guest::StoreU32(frame + 148, out + 1024);
  guest::StoreU32(frame + 152, out + 2048);
  guest::StoreU32(frame + 156, out + 4096);
  guest::StoreU32(frame + 160, out + 5120);
  const auto counter = [&](uint32_t at) {
    const uint64_t count = helpers::PerformanceCounter();
    guest::StoreU64(at, count);
  };
  counter(frame + 88);
  ReverbRun(core, frame + 80, frame + 144, thread, Below(frame, 144), call);
  counter(frame + 96);
  const uint64_t total = uint64_t(r.time_spent()) - uint64_t(guest::LoadU64(frame + 88));
  const uint64_t runs = uint64_t(r.passes()) + 1;
  r.set_passes(runs);
  r.set_time_spent(total + uint64_t(guest::LoadU64(frame + 96)));
  return 0;
}

// --- The PCM codec's pass ---

namespace {

constexpr uint32_t kSetFlagsFunction = 0x82467078;       // CodecBase::SetFlags
constexpr uint32_t kCompletePacketFunction = 0x824674D8;  // CodecBase::CompletePacket
constexpr uint32_t kPcmCodecStopFunction = 0x8246D500;   // PcmCodec::Stop
constexpr uint32_t kBufferClearFunction = 0x8245F8E8;    // XAudioBuffer::Clear
constexpr uint32_t kFloatZero = 0x82000A34;              // the f31 constant

// The codec base's slot +84 (SetFlags): its plain C++ when it's the game's
// (in a frame of its own below `frame`), else the function through `call`.
void ProcessSetFlags(uint32_t codec_base, uint32_t mask, uint32_t bits,
                     uint32_t return_address, uint32_t thread, uint32_t frame,
                     const GuestCall& call) {
  const uint32_t target = Method(codec_base, 84);
  if (target == kSetFlagsFunction) {
    SetRegs(call, Args({codec_base, mask, bits}));
    Below(frame, 144);
    CodecSetFlags(codec_base, mask, bits, thread, call);
  } else {
    call(target, return_address, At(frame, Args({codec_base, mask, bits})));
  }
}

// The codec's slot +52 (Stop) with 1 (at once): as ProcessSetFlags.
void ProcessStop(uint32_t codec, uint32_t return_address, uint32_t thread,
                 uint32_t frame, const GuestCall& call) {
  const uint32_t target = Method(codec, 52);
  if (target == kPcmCodecStopFunction) {
    SetRegs(call, Args({codec, 1}));
    PcmCodecStop(codec, 1, thread, Below(frame, 128), call);
  } else {
    call(target, return_address, At(frame, Args({codec, 1})));
  }
}

// The rest of the converter's output zeroed (memset a channel every 1,024
// bytes from the frames written), as the original's loops.
void ZeroRest(uint32_t converter, const GuestCall& call) {
  const ConverterState c(converter);
  const uint32_t written = c.frames_written();
  const uint32_t left = c.output_frames() - written;
  uint32_t channels = c.channels();
  if (left == 0 || channels == 0) {
    return;
  }
  const uint32_t bytes = left << 2;
  uint32_t offset = written << 2;
  while (channels != 0) {
    const uint32_t at = c.output() + offset;
    SetRegs(call, Args({at, 0, bytes}));
    Clear(at, bytes);
    channels--;
    offset += 1024;
  }
}

}  // namespace

uint64_t PcmCodecProcess(uint32_t codec, uint64_t iface, uint32_t thread,
                         uint32_t frame, const GuestCall& call) {
  ITC_NATIVE_RUNNING("sub_8246D860 PcmCodec::Process");
  const PcmCodec c(codec);
  const uint32_t codec_base = c.base_vtable_address();
  const ConverterState converter(c.converter_input_address());
  const uint32_t format = frame + 80;
  const uint64_t buffer = uint32_t(iface) != 0 ? iface - 8 : 0;
  SpinTake(thread, call);
  uint64_t r29 = BufferGetFormat(uint32_t(buffer), format);
  if (int32_t(r29) >= 0) {
    guest::StoreU8(frame + 81, c.channels());
    if (const auto cleared = BufferClear(uint32_t(buffer), format, 1)) {
      r29 = uint64_t(int64_t(int32_t(*cleared)));  // as lis/ori leave the errors
    } else {
      call(kBufferClearFunction, 0x8246D904, At(frame, Args({buffer, format, 1})));
      r29 = LastCallR3();
    }
  }
  if (int32_t(r29) < 0) {
    SpinRelease(thread, call);
    if (r29 != 0) {
      return r29;
    }
  } else {
    converter.set_output(XAudioBufferFormatOut(format).samples());
    converter.set_output_frames(256);
    converter.set_frames_written(0);
    const uint8_t state = c.state();
    if ((state & 1) == 0 || (state & 0x10) != 0) {
      // Not playing, or starved: the output zeroed, 1.
      ZeroRest(converter.address, call);
      SpinRelease(thread, call);
      return 1;
    }
    if ((state & 2) != 0) {
      // Just started: the volume at once, the converter's ramp and kept
      // frames reset, bit 1 cleared.
      CopyFloat(converter.target_volume_address(), c.volume_address());
      CopyFloat(converter.volume_address(), converter.target_volume_address());
      for (uint32_t k = 0; k < 6; k++) {
        guest::StoreU32(converter.last_sample_0_address() + 4 * k, 0);
      }
      CopyFloat(converter.fraction_address(), kFloatZero);
      ProcessSetFlags(codec_base, 2, 0, 0x8246DA7C, thread, frame, call);
    }
    if ((c.state() & 4) != 0) {
      // Stopping: the volume halved a pass until the count runs out.
      const double volume = double(converter.target_volume());
      const uint32_t count = (uint32_t(c.fade_passes()) + 0xFFFF) & 0xFFFF;
      c.set_fade_passes(uint16_t(count));
      if (count != 0) {
        const double f0 =
            double(float(volume * double(XaudioObjectsGlobals::fade_step())));
        converter.set_target_volume(float(f0));
      } else {
        CopyFloat(converter.target_volume_address(), kFloatZero);
      }
    }
    SpinRelease(thread, call);
  }
  AddStat(6, 1);
  uint64_t entry = 0;
  for (;;) {
    uint64_t current = entry;
    if (uint32_t(entry) != 0 && converter.input_end() == converter.position()) {
      // The packet's region played.
      const PacketEntry e{uint32_t(entry)};
      const uint32_t loops = e.loop_count();
      if (loops == 0) {
        const uint32_t target = Method(codec_base, 92);
        if (target == kCompletePacketFunction) {
          SetRegs(call, Args({codec_base, entry, 0}));
          CodecCompletePacket(codec_base, entry, 0, thread, Below(frame, 128), call);
        } else {
          call(target, 0x8246DBDC, At(frame, Args({codec_base, entry, 0})));
        }
        current = 0;
      } else {
        if (loops != 0xFFFFFFFFu) {
          e.set_loop_count(loops - 1);
        }
        c.set_position(e.loop_start());
        const uint32_t callback = c.loop_end_callback();
        if (callback != 0) {
          guest::StoreU32(frame + 88, 0);
          guest::StoreU32(frame + 80, c.owner());
          guest::StoreU32(frame + 84, e.context());
          call(callback, 0x8246D9E4, At(frame, Args({frame + 80})));
        }
      }
    }
    if (converter.output_frames() == converter.frames_written()) {
      entry = 0;
    } else if (uint32_t(current) != 0) {
      entry = current;
    } else {
      // The first queued packet, started on its first pass.
      SpinTake(thread, call);
      const uint64_t first = FirstEntry(c.queued_next_address());
      const PacketEntry e{uint32_t(first)};
      if (uint32_t(first) != 0 && e.begun() == 0) {
        c.set_position(e.play_begin());
        e.set_begun(1);
      }
      SpinRelease(thread, call);
      entry = first;
    }
    if (uint32_t(entry) == 0) {
      break;
    }
    const PacketEntry packet{uint32_t(entry)};
    const uint32_t end = packet.loop_count() != 0 ? packet.loop_end() : packet.play_end();
    const uint32_t data = packet.data();
    const uint32_t position = c.position();
    converter.set_input_end(end);
    converter.set_input(data);
    converter.set_position(position < end ? position : end);
    const uint64_t used = ResamplerProcess(converter.address, Below(frame, 128), call);
    SpinTake(thread, call);
    if (position == c.position()) {
      c.set_position(uint32_t(used + position));
    }
    c.set_frames_played(uint32_t(c.frames_played() + used));
    SpinRelease(thread, call);
  }
  // Out of packets, or the output full: the rest zeroed; out of packets
  // with nothing queued, the end of stream's stop or starved.
  SpinTake(thread, call);
  CopyFloat(converter.volume_address(), converter.target_volume_address());
  const uint32_t written = converter.frames_written();
  if (converter.output_frames() - written != 0) {
    ZeroRest(converter.address, call);
    if ((c.state() & 8) == 0) {
      const PacketList head(c.queued_next_address());
      const uint32_t next = head.next().address;
      if (next == head.address || next - head.node_offset() == 0) {
        ProcessSetFlags(codec_base, 16, 16, 0x8246DEC0, thread, frame, call);
      }
    } else {
      ProcessStop(codec, 0x8246DEDC, thread, frame, call);
    }
  }
  const uint8_t state = c.state();
  if ((state & 4) != 0 && (c.fade_passes() == 0 || (state & 0x10) != 0)) {
    ProcessStop(codec, 0x8246DF1C, thread, frame, call);
  }
  SpinRelease(thread, call);
  return 0;
}


// --- Small slots (wave C; objects.h) ---

uint64_t FactorySize(uint32_t out, uint32_t size) {
  guest::StoreU32(schema::FactorySizeOut(out).size_address(), size);
  return 0;
}

uint64_t ObjectOwnerOut(uint32_t object, uint32_t out) {
  const uint32_t owner = guest::LoadU32(XAudioObject(object).owner_address());
  guest::StoreU32(schema::FactoryObjectOut(out).object_address(), owner);
  return 0;
}

void ObjectSelfOut(uint32_t object, uint32_t out) {
  guest::StoreU32(schema::FactoryObjectOut(out).object_address(), object);
}

uint64_t SubmixGetState(uint32_t voice, uint32_t out) {
  const uint8_t flags = guest::LoadU8(schema::XAudioSubmixVoice(voice).flags_address());
  guest::StoreU8(schema::XAudioByteOut(out).value_address(), flags);
  return 0;
}

uint64_t VoiceGetCallbackContext(uint32_t voice, uint32_t out) {
  const uint32_t context = guest::LoadU32(schema::XAudioVoice(voice).callback_context_address());
  guest::StoreU32(schema::XAudioWordOut(out).value_address(), context);
  return 0;
}

namespace {
// The effect entry of `index` (its low byte), or none past the count (+60).
std::optional<uint32_t> EffectEntryOf(uint32_t voice, uint64_t index, uint32_t* entries) {
  const uint32_t count = guest::LoadU8(schema::XAudioVoice(voice).effect_count_address());
  const uint32_t i = uint32_t(index) & 0xFF;
  if (i >= count) {
    return std::nullopt;
  }
  const uint32_t base = guest::LoadU32(voice + 36);
  if (entries) {
    *entries = base;
  }
  return (i << 3) + base;
}
constexpr uint64_t kInvalidArg = 0xFFFFFFFF80070057ull;  // lis/ori: sign-extended
}  // namespace

uint64_t VoiceGetEffectEnabled(uint32_t voice, uint64_t index, uint32_t out) {
  const auto entry = EffectEntryOf(voice, index, nullptr);
  if (!entry) {
    return kInvalidArg;
  }
  const uint8_t enabled = guest::LoadU8(*entry + 5);
  guest::StoreU8(schema::XAudioByteOut(out).value_address(), enabled);
  return 0;
}

uint64_t VoiceSetEffectEnabled(uint32_t voice, uint64_t index, uint64_t value) {
  const auto entry = EffectEntryOf(voice, index, nullptr);
  if (!entry) {
    return kInvalidArg;
  }
  guest::StoreU8(*entry + 5, uint8_t(value));
  return 0;
}

std::optional<uint32_t> VoiceEffectObject(uint32_t voice, uint64_t index, uint32_t* entries) {
  const auto entry = EffectEntryOf(voice, index, entries);
  if (!entry) {
    return std::nullopt;
  }
  return guest::LoadU32(*entry + 0);
}

void AllocatorReserve(uint32_t allocator, uint64_t bytes) {
  const uint32_t at = XAudioBumpAllocator(allocator).capacity_address();
  const uint32_t rounded = uint32_t(bytes + 3) & 0xFFFFFFFCu;
  guest::StoreU32(at, rounded + guest::LoadU32(at));
}

}  // namespace xaudio
