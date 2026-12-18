// A named stop: see unreached.h.

#include "base/unreached.h"

#include "base/log.h"

#include <cstdlib>

namespace base {

void Unreached(const char* what) {
  ITC_LOG_ERROR("{} was reached: it's never reached in play, and its body (which recorded into "
                "the 360 command list, gone) was taken out: stopping",
                what);
  std::abort();
}

}  // namespace base
