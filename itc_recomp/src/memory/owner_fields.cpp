// owner_fields::BuildClasses (memory/owner_fields.h).
#include "memory/owner_fields.h"

#include <algorithm>
#include <memory>
#include <mutex>
#include <unordered_map>

namespace owner_fields {

// As memory/host_copy.cpp's BuildExactTable (the same classes from the same
// layout), kept by the layout's address.
const Classes& BuildClasses(const memory::Layout& layout) {
  static std::mutex mutex;
  static std::unordered_map<const memory::Layout*, std::unique_ptr<Classes>> tables;
  std::lock_guard lock(mutex);
  std::unique_ptr<Classes>& table = tables[&layout];
  if (!table) {
    table = std::make_unique<Classes>();
    table->layout = &layout;
    uint32_t end = 0;
    for (uint32_t i = 0; i < layout.count; i++) {
      end = std::max(end, layout.fields[i].offset + layout.fields[i].width);
    }
    std::vector<uint8_t> covers(end, 0);  // how many fields cover each byte
    for (uint32_t i = 0; i < layout.count; i++) {
      const memory::LayoutField& f = layout.fields[i];
      for (uint32_t b = 0; b < f.width; b++) {
        covers[f.offset + b] = uint8_t(std::min(covers[f.offset + b] + 1, 2));
      }
    }
    table->at.assign(end, 0);
    for (uint32_t i = 0; i < layout.count; i++) {
      const memory::LayoutField& f = layout.fields[i];
      bool alone = f.width <= 8;
      for (uint32_t b = 0; b < f.width && alone; b++) {
        alone = covers[f.offset + b] == 1;
      }
      for (uint32_t b = 0; b < f.width; b++) {
        table->at[f.offset + b] = !alone ? kMixed : b == 0 ? uint8_t(f.width) : kInside;
      }
    }
  }
  return *table;
}

}  // namespace owner_fields
