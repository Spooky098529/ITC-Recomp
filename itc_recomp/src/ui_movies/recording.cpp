// The UI movie library's command list helper: see ui_movies.h. Its
// recorders (sub_8259DAD0, sub_8259E098 and sub_8259D7B0's two chunks) no
// longer record: the quads are drawn by our renderer (draws/ui/), the resets
// dropped (hooks/ui_movies.cpp).

#include "ui_movies/ui_movies.h"

#include "schema/command_list.h"

#include <initializer_list>
#include <vector>

namespace ui_movies {

bool ChunksFit(uint32_t list, std::initializer_list<std::vector<uint32_t>> chunks) {
  const schema::CommandList l(list);
  bool open = l.chunk_open() != 0;
  uint32_t open_chunks = schema::CommandListGlobals::open_chunks();
  uint32_t used = l.used();
  const uint32_t limit = l.capacity();
  for (const std::vector<uint32_t>& allocations : chunks) {
    if (!open) {
      if (open_chunks != 0) {
        return false;
      }
      open = true;
      open_chunks++;
    }
    for (uint32_t count : allocations) {
      used += count;
      if (used >= limit) {
        return false;
      }
    }
    open = false;
    open_chunks--;
  }
  return true;
}

}  // namespace ui_movies
