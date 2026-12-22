// The XPR object (see xpr.h), store for store as the recompiled functions.

#include <array>
#include <vector>
#include "memory/heap.h"
#include "native/textures.h"
#include "models/xpr.h"

#include "base/log.h"
#include "c_runtime/strings.h"
#include "guest.h"
#include "graphics/resources.h"
#include "models/memory_blocks.h"
#include "models/object_words.h"
#include "native/buffers.h"
#include "schema/graphics_resources.h"
#include "schema/models.h"

#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>
#include <unordered_map>

namespace models {

namespace {

// The XPR objects' tables by address (xpr.h), for every thread (XPR::Create
// runs on the loaders' threads too). Never destroyed: a provider's copy
// points into it until the process ends.
struct XprTables {
  std::mutex mutex;
  std::unordered_map<uint32_t, std::unique_ptr<XprTable>> tables;
};

XprTables& Tables() {
  static XprTables* const tables = new XprTables;
  return *tables;
}

// A put-off free refused after the checks.
void Require(bool done, const char* what) {
  if (!done) {
    ITC_LOG_ERROR("XPR: {} refused after its checks", what);
    std::abort();
  }
}

}  // namespace

const XprTable* XprTableFor(uint32_t xpr) {
  XprTables& t = Tables();
  std::lock_guard lock(t.mutex);
  std::unique_ptr<XprTable>& table = t.tables[xpr];
  if (!table) {
    table = std::make_unique<XprTable>();
  }
  return table.get();
}

void XprTableForget(uint32_t xpr) {
  XprTables& t = Tables();
  std::lock_guard lock(t.mutex);
  const auto it = t.tables.find(xpr);
  if (it == t.tables.end()) {
    return;
  }
  XprTable& table = *it->second;
  table.entries_.store(nullptr, std::memory_order_release);
  if (table.owned_) {
    table.retired_ = std::move(table.owned_);
  }
}

void XprTablePublish(uint32_t xpr, std::unique_ptr<XprEntries> entries) {
  XprTables& t = Tables();
  std::lock_guard lock(t.mutex);
  std::unique_ptr<XprTable>& slot = t.tables[xpr];
  if (!slot) {
    slot = std::make_unique<XprTable>();
  }
  XprTable& table = *slot;
  table.entries_.store(nullptr, std::memory_order_release);
  if (table.owned_) {
    table.retired_ = std::move(table.owned_);
  }
  table.owned_ = std::move(entries);
  table.entries_.store(table.owned_.get(), std::memory_order_release);
}

void XprConstruct(uint32_t xpr) {
  ITC_NATIVE_RUNNING("sub_82596E68 XPR::XPR");
  XprTableForget(xpr);
  const schema::XPR x(xpr);
  x.set_header_block(0u);
  x.set_header_size(0u);
  x.set_data_block(0u);
  x.set_data_size(0u);
  x.set_records(0u);
  x.set_record_count(0u);
}

std::optional<uint32_t> XprRelease(uint32_t xpr) {
  ITC_NATIVE_RUNNING("sub_825970A8 XPR::Release");
  // Dropped first: where the original runs instead, it zeroes the fields.
  XprTableForget(xpr);
  // Room for both blocks' nodes, checked before anything changes.
  if (!PendingFreesHaveRoom(2)) {
    return std::nullopt;
  }
  const schema::XPR x(xpr);
  const uint32_t header = x.header_block();
  if (header != 0) {
    Require(FreeLater(header), "Memory::FreeLater");
  }
  const uint32_t data = x.data_block();
  x.set_header_block(0u);
  x.set_header_size(0u);
  uint32_t r3 = data;
  if (data != 0) {
    native::TextureCache_XprReleased(data);
    Require(FreePhysicalLater(data, kXprDataAttributes), "Memory::FreePhysicalLater");
    r3 = kMemoryBlocksLock;
  }
  x.set_data_block(0u);
  x.set_data_size(0u);
  x.set_records(0u);
  x.set_record_count(0u);
  return r3;
}

uint64_t XprGetTexture(const ObjectWords& x, uint32_t index) {
  ITC_NATIVE_RUNNING("sub_82597118 XPR::GetTexture");
  if (index >= x.U32(20)) {  // record_count
    index = 0;
  }
  const schema::XprRecord record(x.U32(16) + (index << 4));  // records
  return uint64_t(record.header_offset()) + x.U32(0);        // header_block
}

uint64_t XprGetTexture(uint32_t xpr, uint32_t index) {
  // Per draw, on an XPR embedded in a host owner: its words found once
  // (object_words.h), read in the same order.
  return XprGetTexture(ObjectWords(xpr, schema::XPR::kSize), index);
}

uint64_t XprFindTexture(uint32_t xpr, uint32_t name) {
  ITC_NATIVE_RUNNING("sub_82596E88 XPR::FindTexture");
  // The XPR's words found once (nothing between the reads stores: _stricmp
  // only reads), read in the original's order.
  const ObjectWords x(xpr, schema::XPR::kSize);
  if (x.U32(16) == 0 || name == 0) {  // records
    return 0;
  }
  if (x.U32(20) == 0) {  // record_count (an unsigned compare: ble)
    return 0;
  }
  uint32_t index = 0;
  uint32_t offset = 0;
  do {
    const schema::XprRecord record(offset + x.U32(16));
    if (c_runtime::Stricmp(name, record.name()) == 0) {
      const uint32_t records = x.U32(16);
      const uint32_t header = x.U32(0);  // header_block
      const schema::XprRecord found(((index << 4) & 0xFFFFFFF0u) + records);
      return uint64_t(found.header_offset()) + header;
    }
    index++;
    offset += 16;
  } while (index < x.U32(20));
  return 0;
}

std::optional<uint32_t> XprDestruct(uint32_t xpr) {
  ITC_NATIVE_RUNNING("sub_82597148 XPR::~XPR");
  return XprRelease(xpr);
}

namespace {

// The upper 20 bits moved by `by`, the low 12 kept.
uint32_t Moved(uint32_t word, uint32_t by) {
  return (((word & 0xFFFFF000u) + by) & 0xFFFFF000u) | (word & 0xFFFu);
}

}  // namespace

uint32_t RelocateTexture(uint32_t header, uint32_t base_address,
                         uint32_t mip_address) {
  ITC_NATIVE_RUNNING("sub_8235A990 TextureHeader::Relocate");
  const schema::TextureHeader t(header);
  t.set_fetch_format(Moved(t.fetch_format(), base_address));
  const uint32_t levels = ((t.fetch_mip_range() >> 6) & 0xF) + 1;
  if (levels > 1) {
    t.set_fetch_mips(Moved(t.fetch_mips(), mip_address));
  }
  return levels;
}

uint32_t RelocateResource(uint32_t resource, uint32_t address) {
  ITC_NATIVE_RUNNING("sub_8235A9F8 Resource::Relocate");
  const uint32_t type = graphics::ResourceType(resource);
  const int32_t kind = int32_t(type);
  const schema::ResourceHeader r(resource);
  if (kind == 1) {
    const uint32_t word = r.data();
    r.set_data((((word & ~3u) + address) & ~3u) | (word & 3u));
  } else if (kind == 2 || kind == 8) {
    r.set_data(r.data() + address);
  } else if (kind == 3 || (kind > 8 && type - 17 <= 3)) {
    const uint32_t mip = (r.fetch_mips() & 0xFFFFF000u) != 0 ? address : 0;
    return RelocateTexture(resource, address, mip);
  }
  return type;
}

namespace {

constexpr uint32_t kTextureTag = 0x54580000;  // 'TX'
constexpr uint32_t kNotXpr2 = 0x80004005;

// The message without its line end.
std::string TrimmedMessage(const char* host) {
  std::string text(host, strnlen(host, 256));
  while (!text.empty() && (text.back() == '\n' || text.back() == '\r')) {
    text.pop_back();
  }
  return text;
}

void DebugMessage(uint32_t text) {
  const char* host = reinterpret_cast<const char*>(guest::Pointer(text));
  ITC_LOG_WARN("XPR::Create: the game's debug message: {}", TrimmedMessage(host));
}

// XPR::GetTexture's answers for every record of the XPR just made, as it
// reads them (records +4 plus the header block, 64-bit): none for no records
// (the original reads record 0 of none) or no header block.
void PublishTable(uint32_t xpr) {
  constexpr uint32_t kMaxRecords = 1u << 20;
  const schema::XPR x(xpr);
  const uint32_t count = x.record_count();
  const uint32_t records = x.records().address;
  const uint32_t header = x.header_block();
  if (count == 0 || count > kMaxRecords || records == 0 || header == 0) {
    return;
  }
  auto entries = std::make_unique<XprEntries>();
  entries->count = count;
  entries->headers = std::make_unique<uint64_t[]>(count);
  for (uint32_t i = 0; i < count; i++) {
    const schema::XprRecord record(records + schema::XprRecord::kSize * i);
    entries->headers[i] = uint64_t(record.header_offset()) + header;
  }
  XprTablePublish(xpr, std::move(entries));
}

}  // namespace

std::optional<uint32_t> XprCreate(uint32_t xpr, uint32_t file) {
  ITC_NATIVE_RUNNING("sub_82596F68 XPR::Create");
  if (!native::Buffers_NativeMemcpy()) {
    return std::nullopt;
  }
  const schema::XPR x(xpr);
  const schema::Xpr2File f(file);
  // The asset cache's (src/archive/asset_cache.h): its textures converted.
  const bool converted = f.magic() == native::kConvertedXprMagic;
  if (f.magic() != native::kXpr2Magic && !converted) {  // nothing written: the table left as it is
    DebugMessage(0x8206CE20);
    return kNotXpr2;
  }
  const uint32_t contents = file + schema::Xpr2File::kSize;
  XprTableForget(xpr);
  x.set_header_size(f.header_size());
  const uint32_t data_bytes = f.data_size();
  const uint32_t header_bytes = x.header_size();
  x.set_data_size(data_bytes);
  x.set_header_block(AllocVirtual(header_bytes));
  const uint32_t data = [&] {
    memory::PhysicalTag tag("XPR textures");
    return AllocPhysical(x.data_size(), kXprDataAllocation);
  }();
  x.set_data_block(data);
  if (data == 0) {
    DebugMessage(0x8206CDFC);
  }
  Require(native::Buffers_Memcpy(x.header_block(), contents, x.header_size(), 0x82597000),
          "memcpy");
  Require(native::Buffers_Memcpy(x.data_block(), x.header_size() + contents,
                                 x.data_size(), 0x82597014),
          "memcpy");
  const uint32_t header = x.header_block();
  // The header block's +0: the record count (an XprRecord's +0 in the schema,
  // which joins the block with its records).
  x.set_record_count(schema::XprRecord(header).type());
  x.set_records(header + 4);
  // Each texture's fetch constant (its header's +28, six words), for the
  // renderer, which uploads them and gives the data's pages back
  // (docs/archived_docs/pc-renderer.md, step 2b): only when every record is a texture.
  std::vector<std::array<uint32_t, 6>> fetches;
  std::vector<uint64_t> fingerprints;  // the asset cache's, taken out of the headers
  bool textures_only = true;
  for (uint32_t i = 0; i < x.record_count(); i++) {
    schema::XprRecord record(x.records().address + schema::XprRecord::kSize * i);
    record.set_name(record.name() + x.header_block());
    record = schema::XprRecord(x.records().address + schema::XprRecord::kSize * i);
    if ((record.type() & 0xFFFF0000u) == kTextureTag) {
      const uint32_t to = x.data_block();
      const uint32_t texture = record.header_offset() + x.header_block();
      if (converted) {
        const uint32_t at = texture + native::kXprFingerprintAt;
        fingerprints.push_back(uint64_t(guest::LoadU32(at)) << 32 | guest::LoadU32(at + 4));
        guest::StoreU32(at, native::kXprFingerprintWas);
        guest::StoreU32(at + 4, native::kXprFingerprintWas);
      }
      RelocateTexture(texture, to, to);
      std::array<uint32_t, 6>& fetch = fetches.emplace_back();
      for (uint32_t w = 0; w < 6; w++) {
        fetch[w] = guest::LoadU32(texture + 28 + 4 * w);
      }
    } else {
      textures_only = false;
    }
  }
  if (textures_only && !fetches.empty() && x.data_block() != 0) {
    native::TextureCache_XprLoaded(x.data_block(), x.data_size(), std::move(fetches), converted,
                                   fingerprints);
  }
  PublishTable(xpr);
  return 0;
}

}  // namespace models
