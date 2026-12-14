// The XPR texture bundles' object (24 bytes: +0 the header block, +8 the
// data block, both memory blocks; docs/functions/models.md, "XPR::") as
// plain C++: its constructor, release and destructor. The blocks are freed
// through the put-off frees (models/memory_blocks.h), so the release runs
// natively only while --native_heap routes the game's heap to the
// allocation layer (its adapter's condition). Adapters: src/hooks/models.cpp.

#pragma once

#include <atomic>
#include <cstdint>
#include <memory>
#include <optional>

namespace memory {
class ObjectWords;
}

namespace models {

// --- An XPR's texture headers in host order ---
//
// XPR::GetTexture's answers for one XPR object, worked out once by XPR::Create
// (per record, the header block plus the record's +4, the 64-bit sum, the
// words swapped once at load)
// so the texture provider's getters (texture_provider.h) read them with
// plain loads. What the table answers is exactly what XPR::GetTexture reads
// while the XPR's fields and records are as Create left them: XPR::XPR,
// XPR::Release and XPR::~XPR (their plain C++ and their adapters' originals)
// drop the answers, and only the plain C++ Create makes them again. An XPR
// whose fields something else wrote (an original called around the
// adapters) must be dropped with XprTableForget, else it keeps answering.

struct XprEntries {
  uint32_t count = 0;                   // the record count (+20), not 0
  std::unique_ptr<uint64_t[]> headers;  // per record: the header block + its +4

  // XPR::GetTexture: an index not below the count gives record 0.
  uint64_t Texture(uint32_t index) const { return headers[index >= count ? 0 : index]; }
};

// One XPR object's table, kept by its address for the process (never freed
// or moved, so a texture provider's copy may point at it); its answers come
// and go with the XPR's life.
class XprTable {
 public:
  // The answers, or null where XPR::GetTexture must be read from the XPR's
  // words (no Create since the XPR was made, released or written around
  // the plain C++).
  [[gnu::always_inline]] const XprEntries* Entries() const {
    return entries_.load(std::memory_order_acquire);
  }

 private:
  friend void XprTablePublish(uint32_t xpr, std::unique_ptr<XprEntries> entries);
  friend void XprTableForget(uint32_t xpr);
  std::atomic<const XprEntries*> entries_{nullptr};
  // The answers published, and the ones before (kept one change longer for
  // a reader on another thread that loaded them just before the change).
  std::unique_ptr<XprEntries> owned_, retired_;
};

// The table kept for the XPR object at `xpr` (made, with no answers, the
// first time it's asked for). Takes a lock: once per change of a provider's
// slot, not per texture.
const XprTable* XprTableFor(uint32_t xpr);

// The answers for `xpr` dropped (a lookup under the tables' lock): for any
// writer of an XPR's fields other than the plain C++ below.
void XprTableForget(uint32_t xpr);

// The answers for `xpr` replaced (XPR::Create's plain C++).
void XprTablePublish(uint32_t xpr, std::unique_ptr<XprEntries> entries);

constexpr uint32_t kXprBytes = 24;
constexpr uint32_t kXprHeader = 0;
constexpr uint32_t kXprData = 8;
// The attributes the data block is freed with (XMemFree's, probably those
// it was allocated with).
constexpr uint32_t kXprDataAttributes = 0x807F0000;

// sub_82596E68 XPR::XPR: the six words = 0 (and the XPR's table's answers
// dropped).
void XprConstruct(uint32_t xpr);

// sub_825970A8 XPR::Release: the header block put off (Memory::FreeLater)
// when there is one, +0 and +4 = 0, the data block put off
// (FreePhysicalLater with kXprDataAttributes) when there is one, +8 to +20
// = 0 (and the XPR's table's answers dropped). Returns the original's r3
// (FreePhysicalLater's, or 0 with no data block); nullopt, with nothing done
// but the table's answers dropped, where the original must run (the pending
// frees can't take both blocks natively).
std::optional<uint32_t> XprRelease(uint32_t xpr);

// sub_82597148 XPR::~XPR: a jump to XPR::Release.
std::optional<uint32_t> XprDestruct(uint32_t xpr);

// sub_8235A990 TextureHeader::Relocate: `base_address` added to the upper
// 20 bits of the header's +0x20 (the low 12 kept), and when the header has
// more than one mip level (sub_822A5B68: ((+44 >> 6) & 0xF) + 1, merged
// here) `mip_address` to +0x30's the same way. Returns the level count (the
// r3 the original leaves).
uint32_t RelocateTexture(uint32_t header, uint32_t base_address,
                         uint32_t mip_address);

// sub_8235A9F8 Resource::Relocate (probably): by the resource's type
// (Resource::GetType): 1 `address` added to +24 above its low 2 bits; 2 and 8
// added to +24; 3 and 17-20 TextureHeader::Relocate with `address` for both
// (the mip address 0 when +48's upper 20 bits are 0); the others nothing.
// Returns the r3 the original leaves: the level count after a relocation,
// else the type.
uint32_t RelocateResource(uint32_t resource, uint32_t address);

// sub_82596F68 XPR::Create: `file` an XPR2 bundle; anything else gets the
// original's debug message (logged) and 0x80004005. Else +4 and +12 the
// file's header and data sizes, +0 the header block (Memory::AllocVirtual)
// and +8 the data block (Memory::AllocPhysical with kXprDataAllocation)
// with the bytes after the file's 12 copied in (memcpy, recorded for the
// renderer: native::Buffers_Memcpy), +20 the record count (the header's +0)
// and +16 the records (its +4): each record's +12 made a pointer into the
// header block, and a texture's (`TX` in its +0's upper half) header (its +4,
// in the header block) relocated to the data block (TextureHeader::Relocate).
// Returns 0, the XPR's table (XprTable) holding its records' texture headers
// when it has records. nullopt, with nothing done, where the original must
// run: --native_memcpy off. Only over the allocation layer with the memory
// blocks' host lock (the adapter's condition).
constexpr uint32_t kXprDataAllocation = 0xBC7F0000;
std::optional<uint32_t> XprCreate(uint32_t xpr, uint32_t file);

// sub_82597118 XPR::GetTexture: the `index`-th record's resource header,
// the header block (+0) plus the record's +4 (the records at +16, 16 bytes
// each); an index not below the count (+20) gives record 0. Any record
// type. A leaf: no stores. The sum is 64-bit, as the original's add of the
// two zero-extended words leaves r3 (a carry reaches bit 32).
uint64_t XprGetTexture(uint32_t xpr, uint32_t index);
// The same on the XPR's words already found (a model's XPR beside its
// texture provider: TextureProviderXprTexture finds the owner once).
uint64_t XprGetTexture(const memory::ObjectWords& xpr, uint32_t index);

// sub_82596E88 XPR::FindTexture: the first record whose name (+12, a
// pointer since XPR::Create) matches `name` by _stricmp
// (c_runtime::Stricmp), its resource header (the header block plus the
// record's +4; the sum 64-bit, as GetTexture's); 0 with no records (+16 0),
// a null `name`, no records counted (+20) or no match. A leaf but for
// _stricmp: no stores (the original's frame aside).
uint64_t XprFindTexture(uint32_t xpr, uint32_t name);

}  // namespace models
