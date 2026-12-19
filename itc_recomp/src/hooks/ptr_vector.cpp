// std::vector<T*>'s push_back and insert (src/models/ptr_vector.h): their
// entries.

#include "hooks/native_entry.h"
#include "lifted/originals.h"

#include "hooks/models.h"
#include "models/ptr_vector.h"

#include <optional>

// PtrVector::PushBack: r3 = the vector, r4 = the value's address. The
// original where it must allocate without hooks::ModelsNativeLifetime, or
// where TextureProvider::InsertN refuses.
ITC_NATIVE_ENTRY_ALWAYS(82591540) {
  if (const auto r3 = models::PtrVectorPushBack(ctx.r3.u32, ctx.r4.u32, ctx.r1.u32,
                                                hooks::ModelsNativeLifetime())) {
    ctx.r3.u64 = *r3;
    return;
  }
  lifted::original::c82591540(ctx);
}

// PtrVector::Insert: r3 the answer's address (returned), r4 the vector, r5
// where, r6 the value's address; the original where InsertN refuses, or
// where PushBack's entry wouldn't allocate (hooks::ModelsNativeLifetime).
ITC_DIRECT_ENTRY(825911C8) {
  const std::optional<uint32_t> answer =
      hooks::ModelsNativeLifetime()
          ? models::PtrVectorInsert(ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, ctx.r6.u32)
          : std::nullopt;
  if (!answer) {
    lifted::original::c825911C8(ctx);
    return;
  }
  ctx.r3.u64 = *answer;
}
