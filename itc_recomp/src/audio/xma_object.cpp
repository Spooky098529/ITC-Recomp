// The XMA object's plain C++ (audio/xma_object.h).

#include "audio/xma_object.h"

#include "guest.h"

#include "audio/xma_stream.h"
#include "schema/audio.h"

#include "base/flags.h"
#include "base/log.h"
#include "memory/heap.h"

#include <algorithm>
#include <chrono>
#include <memory>
#include <mutex>
#include <unordered_map>
#include <vector>

ITC_FLAG_BOOL(log_xma, false, "ITC",
              "Log each XMA sound's start, loop and end (B2's native XMA layer)");

namespace audio::xma_object {

namespace {

// How far decoding keeps ahead of the read position, built up a little per
// Unlock (once a voice update, ~118 a second): each call decodes at most
// kDecodeStepMs of sound, so a sound's start (SetInputBuffer, on the audio
// thread) decodes only kStartDecodeMs instead of the whole second at once,
// which on a slow CPU held up the mixer long enough for a silence fill. At
// 20 ms a call the second ahead is built up in about half a second of play.
constexpr uint32_t kDecodeAheadSeconds = 1;
constexpr uint32_t kStartDecodeMs = 80;
constexpr uint32_t kDecodeStepMs = 20;
constexpr uint32_t kBothInUse = 0x80070005;
constexpr uint32_t kOutOfMemory = 0x8007000E;

struct StreamState {
  uint32_t sample_rate = 0;
  uint32_t ring_samples = 0;  // the output ring's size the voice asked for: the "ready" cap
  uint32_t channels = 0;
  uint32_t input = 0;    // the sound's data (guest), 0 when none
  uint32_t pending = 0;  // a second sound given while one plays (not seen in play)
  uint32_t pending_size = 0;
  uint32_t buffer = 0;  // the decoded samples (guest, our allocation layer)
  uint32_t consumed = 0;
  audio::xma::Stream stream;
};

// Decodes at once whatever a read needs (the ring size the voice asked for,
// the most "ready" ever answers) that isn't decoded yet; nothing to do while
// Unlock keeps ahead.
void DecodeForRead(StreamState& s) {
  s.stream.DecodeAhead(s.ring_samples);
}

struct Object {
  std::mutex mutex;
  bool contexts_made = false;
  std::vector<std::unique_ptr<StreamState>> streams;
};

std::mutex g_objects_mutex;
std::unordered_map<uint32_t, std::shared_ptr<Object>> g_objects;

// The SDK's system heap before E2: our allocation layer, cleared as fresh
// pages were.
uint32_t SystemAlloc(uint32_t bytes) {
  return memory::Alloc(bytes, memory::kHeapZeroMemory);
}

std::shared_ptr<Object> Find(uint32_t handle) {
  std::lock_guard lock(g_objects_mutex);
  auto it = g_objects.find(handle);
  return it == g_objects.end() ? nullptr : it->second;
}

void FreeBuffer(StreamState& s) {
  s.stream.End();
  if (s.buffer) {
    memory::Free(s.buffer);
    s.buffer = 0;
  }
  s.input = 0;
}

void Reset(StreamState& s) {
  FreeBuffer(s);
  s.pending = s.pending_size = 0;
  s.consumed = 0;
}

bool Start(StreamState& s, uint32_t data, uint32_t size) {
  FreeBuffer(s);
  const uint8_t* host = guest::Pointer(data);  // a blob's bytes too (E5 step 5)
  const uint32_t samples = audio::xma::Stream::BufferSamples(host, size);
  const uint32_t bytes = std::max(samples, 1u) * s.channels * 2;
  s.buffer = SystemAlloc(bytes);
  if (!s.buffer) {
    ITC_LOG_ERROR("xma: no memory for {} bytes ({} samples)", bytes, samples);
    return false;
  }
  if (!s.stream.Begin(host, size, s.channels, s.sample_rate, guest::Pointer(s.buffer))) {
    ITC_LOG_ERROR("xma: couldn't start the decoder ({} channels, {} Hz)", s.channels,
                  s.sample_rate);
    FreeBuffer(s);
    return false;
  }
  s.input = data;
  // Only the first mix frames' worth now (and at least a full ring for the
  // first read); Unlock builds up the rest a step a call.
  const auto t0 = std::chrono::steady_clock::now();
  s.stream.DecodeAhead(std::max(s.ring_samples, s.sample_rate * kStartDecodeMs / 1000));
  const double ms =
      std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
  if (ITC_FLAG(log_xma)) {
    ITC_LOG_INFO("xma: start: data {:08X}, {} bytes, {} channels, {} Hz, {} samples, buffer {:08X}",
                 data, size, s.channels, s.sample_rate, samples, s.buffer);
  }
  // On a slow CPU, the time the start held up the audio thread.
  if (ITC_FLAG(log_xma) || ms >= 2.0) {
    ITC_LOG_INFO("xma: start decoded {} samples in {:.2f} ms", s.stream.decoded(), ms);
  }
  return true;
}

// The stream's sound is still playing (its input "valid" to the voice).
bool Valid(const StreamState& s) {
  return s.input && s.stream.playing();
}

// Moves to a second sound once the first has played out.
void Advance(StreamState& s) {
  if (s.input && !s.stream.playing()) {
    if (ITC_FLAG(log_xma)) {
      ITC_LOG_INFO("xma: end: data {:08X} after {} samples", s.input, s.consumed);
    }
    FreeBuffer(s);
    if (s.pending) {
      const uint32_t data = s.pending, size = s.pending_size;
      s.pending = s.pending_size = 0;
      Start(s, data, size);
    }
  }
}

// `f(state)` on stream `index` of the object `handle` under its lock, or
// `none` for a handle or stream that isn't ours.
template <typename R, typename F>
R OnStream(uint32_t handle, uint32_t index, R none, F f) {
  auto object = Find(handle);
  if (!object) {
    ITC_LOG_ERROR("xma: unknown object {:08X}", handle);
    return none;
  }
  std::lock_guard lock(object->mutex);
  if (index >= object->streams.size()) {
    ITC_LOG_ERROR("xma: no stream {} in {:08X}", index, handle);
    return none;
  }
  return f(*object->streams[index]);
}

uint32_t ReadAddress(const StreamState& s) {
  return s.buffer + s.stream.position() * s.channels * 2;
}

}  // namespace

uint32_t Create(uint32_t count, uint32_t descriptions, uint32_t flags, uint32_t out) {
  auto object = std::make_shared<Object>();
  object->contexts_made = !(flags & 1);
  for (uint32_t i = 0; i < count; i++) {
    auto s = std::make_unique<StreamState>();
    const schema::XmaStreamDescription d(descriptions + schema::XmaStreamDescription::kSize * i);
    s->sample_rate = d.sample_rate();
    s->ring_samples = d.ring_samples();
    s->channels = d.channels();
    object->streams.push_back(std::move(s));
  }
  const uint32_t handle = SystemAlloc(16);
  if (!handle) {
    return kOutOfMemory;
  }
  {
    std::lock_guard lock(g_objects_mutex);
    g_objects[handle] = std::move(object);
  }
  schema::XmaObjectOut(out).set_object(handle);
  return 0;
}

void Destroy(uint32_t handle) {
  std::shared_ptr<Object> object;
  {
    std::lock_guard lock(g_objects_mutex);
    auto it = g_objects.find(handle);
    if (it != g_objects.end()) {
      object = std::move(it->second);
      g_objects.erase(it);
    }
  }
  if (object) {
    std::lock_guard lock(object->mutex);
    for (auto& s : object->streams) {
      Reset(*s);
    }
    memory::Free(handle);
  }
}

void SetContextsMade(uint32_t handle, bool made) {
  if (auto object = Find(handle)) {
    std::lock_guard lock(object->mutex);
    object->contexts_made = made;
  }
}

bool ContextsMade(uint32_t handle) {
  auto object = Find(handle);
  return object && object->contexts_made;
}

uint32_t SetInputBuffer(uint32_t handle, uint32_t stream, uint32_t data, uint32_t size) {
  return OnStream(handle, stream, kBothInUse, [&](StreamState& s) -> uint32_t {
    if (!s.input) {
      return Start(s, data, size) ? 0 : kBothInUse;
    }
    if (s.pending) {
      return kBothInUse;
    }
    ITC_LOG_WARN("xma: a second sound ({:08X}) given while {:08X} plays", data, s.input);
    s.pending = data;
    s.pending_size = size;
    return 0;
  });
}

bool InputValid(uint32_t handle, uint32_t stream, uint32_t address) {
  return OnStream(handle, stream, false, [&](StreamState& s) {
    return (Valid(s) && s.input == address) || s.pending == address;
  });
}

bool HasFreeInput(uint32_t handle, uint32_t stream) {
  return OnStream(handle, stream, false,
                  [&](StreamState& s) { return !(Valid(s) && s.pending); });
}

bool Idle(uint32_t handle, uint32_t stream) {
  return OnStream(handle, stream, true, [&](StreamState& s) { return !Valid(s) && !s.pending; });
}

uint32_t Ready(uint32_t handle, uint32_t stream) {
  return OnStream(handle, stream, 0u, [&](StreamState& s) -> uint32_t {
    if (!s.input) {
      return 0;
    }
    DecodeForRead(s);
    return s.stream.Ready(s.ring_samples);
  });
}

uint32_t ReadPosition(uint32_t handle, uint32_t stream, uint32_t* address) {
  return OnStream(handle, stream, 0u, [&](StreamState& s) -> uint32_t {
    *address = ReadAddress(s);
    if (!s.input) {
      return 0;
    }
    DecodeForRead(s);
    return s.stream.Contiguous(s.ring_samples);
  });
}

uint32_t Take(uint32_t handle, uint32_t stream, uint32_t count, uint32_t* address) {
  return OnStream(handle, stream, 0u, [&](StreamState& s) -> uint32_t {
    *address = ReadAddress(s);
    if (!s.input) {
      return 0;
    }
    DecodeForRead(s);
    const uint32_t loop_end = s.stream.loop_end();
    const uint32_t before = s.stream.position();
    const uint32_t taken = s.stream.Consume(std::min(count, s.ring_samples));
    if (ITC_FLAG(log_xma) && s.stream.position() < before + taken && loop_end) {
      ITC_LOG_INFO("xma: loop: data {:08X} at {} back to {}", s.input, before + taken,
                   s.stream.position());
    }
    s.consumed += taken;
    return taken;
  });
}

uint32_t Consumed(uint32_t handle, uint32_t stream) {
  return OnStream(handle, stream, 0u, [&](StreamState& s) { return s.consumed; });
}

void ResetStream(uint32_t handle, uint32_t stream) {
  OnStream(handle, stream, 0, [&](StreamState& s) {
    if (ITC_FLAG(log_xma) && s.input) {
      ITC_LOG_INFO("xma: reset: data {:08X} after {} samples", s.input, s.consumed);
    }
    Reset(s);
    return 0;
  });
}

void SetLoop(uint32_t handle, uint32_t stream, uint32_t start_bit, uint32_t end_bit,
             uint32_t end_subframe, uint32_t skip_subframes, uint32_t count) {
  start_bit &= 0x3FFFFFF;
  end_bit &= 0x3FFFFFF;
  end_subframe &= 3;
  skip_subframes &= 7;
  count &= 0xFF;
  OnStream(handle, stream, 0, [&](StreamState& s) {
    s.stream.SetLoop(start_bit, end_bit, skip_subframes, end_subframe, count);
    if (ITC_FLAG(log_xma)) {
      ITC_LOG_INFO("xma: loop data: data {:08X}: bits {} to {}, skip {}, end subframe {}, "
                   "count {}: samples {} to {}",
                   s.input, start_bit, end_bit, skip_subframes, end_subframe, count,
                   s.stream.loop_start(), s.stream.loop_end());
    }
    return 0;
  });
}

void SetStart(uint32_t handle, uint32_t stream, uint32_t bit, uint32_t skip) {
  bit &= 0x3FFFFFF;
  skip &= 7;
  OnStream(handle, stream, 0, [&](StreamState& s) {
    s.stream.SetStart(bit, skip);
    return 0;
  });
}

void Unlock(uint32_t handle) {
  if (auto object = Find(handle)) {
    std::lock_guard lock(object->mutex);
    for (auto& s : object->streams) {
      Advance(*s);
      s->stream.DecodeAhead(s->sample_rate * kDecodeAheadSeconds,
                            s->sample_rate * kDecodeStepMs / 1000);
    }
  }
}

}  // namespace audio::xma_object
