// Our own audio output (docs/archived_docs/native-audio.md).
//
// The game's XAudio mixes on the CPU (guest code) and hands 6-channel frames
// to a render driver. The SDK's driver runs the mixer on its Audio Worker
// thread, whose wait on 9 handles polls (WaitMultiple's trylock loop) and
// took ~80% of a core. Here the game's driver object calls ours instead:
// one guest thread runs each client's mixer whenever SDL has played a
// frame, waiting on a condition variable in between. The frames are
// converted for SDL with the SDK driver's numbers (audio/output_mix.h). XMA
// sounds are decoded by our own code (hooks/xma.cpp), so the SDK's XMA
// decoder isn't set up.
//
// Since E2 (step 5, docs/archived_docs/rexglue-removal.md) this is a class of its own,
// started from main(), not an audio system in the SDK's runtime (which
// isn't made any more); --native_audio=false (the SDK's driver) is gone.

#include "audio/native_audio.h"
#include "lifted/names.h"
#include "lifted/entries.h"
#include "lifted/originals.h"

#include "audio/output_mix.h"
#include "audio/render_driver.h"
#include "threads/threads.h"
#include "hooks/lifted_call.h"
#include "hooks/native_entry.h"
#include "memory/heap.h"
#include "memory/mapping.h"
#include "movies/player.h"
#include "schema/audio.h"

#include "guest.h"

#include "base/flags.h"
#include "base/log.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstring>
#include <deque>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>
#include "lifted/sdk.h"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

ITC_FLAG_BOOL(native_audio, true, "ITC",
              "Our own audio output (always on since E2: the SDK's render driver and Audio "
              "Worker are gone; false is ignored, with a warning)");
ITC_FLAG_BOOL(native_render_driver, true, "ITC",
              "Run the game's render driver's destructor (AudioRenderDriver::Destroy "
              "sub_824658C8, docs/functions/audio.md) natively inside its wrap instead of "
              "through the translated code (XAudioUnregisterRenderDriverClient through its "
              "import as the original; checked by --run_harnesses=audio_wraps)");

// The SDK's audio flags until A4, same names and defaults.
ITC_FLAG_BOOL(audio_mute, false, "Audio", "Mute audio output");
ITC_FLAG_INT32(audio_maxqframes, 8, "Audio",
               "Max buffered audio frames (range 4-64). Lower reduces latency but may cause "
               "stuttering.");

namespace native_audio {
namespace {

// A frame as the game's XAudio mixes it: 256 samples a channel, 6 channels
// one after another, floats in the host's byte order, at 48 kHz.
constexpr uint32_t kFrequency = 48000;
constexpr uint32_t kChannels = 6;
constexpr uint32_t kChannelSamples = 256;
constexpr uint32_t kFrameSamples = kChannels * kChannelSamples;

// Driver handles we give the game (kept at its driver object's +16).
constexpr uint32_t kHandleBase = 0x49540000;  // 'IT'
constexpr size_t kMaxClients = 8;

using Frame = std::array<float, kFrameSamples>;

#ifdef _WIN32
// Whether this is Windows 7 or later, by RtlGetVersion as the D3D11
// backend's WindowsAtLeast8 (GetVersionEx's answer depends on the manifest).
bool WindowsAtLeast7() {
  using RtlGetVersionFn = LONG(WINAPI*)(OSVERSIONINFOW*);
  OSVERSIONINFOW info{};
  info.dwOSVersionInfoSize = sizeof(info);
  const auto get = reinterpret_cast<RtlGetVersionFn>(
      reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "RtlGetVersion")));
  if (!get || get(&info) != 0) {
    return true;
  }
  return info.dwMajorVersion > 6 || (info.dwMajorVersion == 6 && info.dwMinorVersion >= 1);
}
#endif

class ItcAudioSystem;
ItcAudioSystem* g_system = nullptr;

struct Client {
  bool in_use = false;
  uint32_t callback = 0;
  // Guest word holding the callback's argument; the callback gets its
  // address, as from the SDK's driver.
  uint32_t wrapped_arg = 0;
  // Mixer calls allowed before SDL plays another frame (the SDK's
  // semaphore count).
  uint32_t credits = 0;
  std::deque<std::unique_ptr<Frame>> queued;
  std::vector<std::unique_ptr<Frame>> unused;
  SDL_AudioStream* stream = nullptr;
  int device_channels = 2;
  // Diagnostics, logged every 10 s.
  uint64_t frames_played = 0;
  uint64_t silence_fills = 0;
  uint64_t logged_frames_played = 0;
  uint64_t logged_silence_fills = 0;
  std::chrono::steady_clock::time_point logged_at = {};
};

class ItcAudioSystem {
 public:
  ItcAudioSystem() {
    queued_frames_limit_ = uint32_t(std::clamp<int32_t>(ITC_FLAG(audio_maxqframes), 4, 64));
  }

  // Our thread (no Audio Worker or XMA decoder: nothing uses them since B2).
  void Setup() {
    running_ = true;
    // One of our threads (E1, src/threads/): a guest stack and per-thread
    // block for the game's mixer callback, no SDK thread behind it.
    thread_ = threads::StartThread(128 * 1024, "native audio",
                                   [this](lifted::Args args) { ThreadMain(args); });
    g_system = this;
    ITC_LOG_INFO("native audio: started ({} frames queued at most)", queued_frames_limit_);
  }

  // Returns the driver handle, or 0. `object` is the game's driver object,
  // whose handle is set here.
  uint32_t Register(uint32_t callback, const schema::AudioRenderDriver& object) {
    const uint32_t callback_arg = object.callback_arg();
    size_t index = kMaxClients;
    {
      std::lock_guard<std::mutex> lock(mutex_);
      for (size_t i = 0; i < kMaxClients; i++) {
        if (!clients_[i].in_use) {
          index = i;
          break;
        }
      }
    }
    if (index == kMaxClients) {
      ITC_LOG_ERROR("native audio: no free client for callback {:08X}", callback);
      return 0;
    }
    Client& client = clients_[index];
    SDL_AudioStream* stream = nullptr;
    int device_channels = 2;
    if (!OpenStream(index, &stream, &device_channels)) {
      return 0;
    }
    const uint32_t wrapped_arg = memory::Alloc(4, 0);
    guest::StoreU32(wrapped_arg, callback_arg);
    {
      std::lock_guard<std::mutex> lock(mutex_);
      // Before the audio thread can run the client's mixer: Submit drops
      // frames without the handle, and with every credit spent on dropped
      // frames the mixer never ran again (no sound until a restart).
      object.set_handle(kHandleBase | uint32_t(index));
      client = {};
      client.in_use = true;
      client.callback = callback;
      client.wrapped_arg = wrapped_arg;
      client.credits = queued_frames_limit_;
      client.stream = stream;
      client.device_channels = device_channels;
    }
    ITC_LOG_INFO("native audio: client {} registered: callback {:08X}, argument {:08X}", index,
                 callback, callback_arg);
    // SDL starts asking for frames once the device is resumed.
    SDL_ResumeAudioDevice(SDL_GetAudioStreamDevice(stream));
    wake_.notify_all();
    return kHandleBase | uint32_t(index);
  }

  void Unregister(uint32_t handle) {
    size_t index = handle & 0xFFFF;
    if ((handle & 0xFFFF0000) != kHandleBase || index >= kMaxClients) {
      ITC_LOG_ERROR("native audio: unregistering unknown driver handle {:08X}", handle);
      return;
    }
    // Destroying the stream stops its SDL callback; do it outside our lock,
    // which that callback takes.
    SDL_AudioStream* stream;
    {
      std::lock_guard<std::mutex> lock(mutex_);
      stream = clients_[index].stream;
      clients_[index].stream = nullptr;
    }
    if (stream) {
      DestroyDeviceStream(stream);
      SDL_QuitSubSystem(SDL_INIT_AUDIO);
    }
    uint32_t wrapped_arg;
    {
      std::lock_guard<std::mutex> lock(mutex_);
      Client& client = clients_[index];
      ITC_LOG_INFO("native audio: client {} unregistered ({} frames played, {} silence fills)",
                   index, client.frames_played, client.silence_fills);
      wrapped_arg = client.wrapped_arg;
      client = {};
    }
    if (wrapped_arg) {
      memory::Free(wrapped_arg);
    }
  }

  void Submit(uint32_t handle, uint32_t samples) {
    size_t index = handle & 0xFFFF;
    if ((handle & 0xFFFF0000) != kHandleBase || index >= kMaxClients) {
      ITC_LOG_ERROR("native audio: frame for unknown driver handle {:08X}", handle);
      return;
    }
    const float* input = reinterpret_cast<const float*>(guest::Pointer(samples));
    std::lock_guard<std::mutex> lock(mutex_);
    Client& client = clients_[index];
    if (!client.in_use) {
      return;
    }
    std::unique_ptr<Frame> frame;
    if (client.unused.empty()) {
      frame = std::make_unique<Frame>();
    } else {
      frame = std::move(client.unused.back());
      client.unused.pop_back();
    }
    std::memcpy(frame->data(), input, sizeof(Frame));
    client.queued.push_back(std::move(frame));
  }

 private:
  // Runs the client's callback (XAudio::MixerCallback, sub_8245FBE0) with
  // r3 = `arg`, as the SDK's FunctionDispatcher::Execute did: the stack
  // padded by 176 bytes, the link register a marker; through our dispatch
  // table on our thread's stack and per-thread block (`thread`).
  void RunCallback(const lifted::Args& thread, uint32_t callback, uint64_t arg) {
    lifted::Args call;
    call.r1 = thread.r1 - (64 + 112);
    call.r13 = thread.r13;
    call.lr = 0xBCBCBCBC;
    call.r[0] = arg;
    lifted::Call(callback, call);
  }

  // Runs each client's mixer while it has credits. The mixer submits its
  // frame (Submit) before returning.
  void ThreadMain(const lifted::Args& thread) {
#ifdef _WIN32
    // Above the game's threads: it runs the game's whole mixer, and on a slow
    // CPU (an Athlon II, 2026-11-29) normal priority let the main and render
    // threads hold it past its queue (silence fills, heard as crackle).
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST);
#endif
    std::unique_lock<std::mutex> lock(mutex_);
    while (running_) {
      size_t index = kMaxClients;
      for (size_t i = 0; i < kMaxClients; i++) {
        if (clients_[i].in_use && clients_[i].credits) {
          index = i;
          break;
        }
      }
      if (index == kMaxClients) {
        wake_.wait(lock);
        continue;
      }
      Client& client = clients_[index];
      client.credits--;
      uint32_t callback = client.callback;
      uint64_t args[] = {client.wrapped_arg};
      lock.unlock();
      RunCallback(thread, callback, args[0]);
      lock.lock();
    }
  }

  // Opens the device on SDL's default driver; when that fails, once more on
  // DirectSound (Windows). Windows Vista's WASAPI refuses the resampling flags
  // SDL asks for when the device's rate isn't ours ("The parameter is
  // incorrect"); DirectSound plays there.
  bool OpenStream(size_t index, SDL_AudioStream** out_stream, int* out_channels) {
#ifdef _WIN32
    // Before Windows 7 (Vista), DirectSound from the start: the retry below
    // quits SDL's audio subsystem while the main thread's event pump may lock
    // it, a use-after-free that crashed there.
    if (SDL_WasInit(SDL_INIT_AUDIO) == 0 && !SDL_GetHint(SDL_HINT_AUDIO_DRIVER) &&
        !WindowsAtLeast7()) {
      ITC_LOG_INFO("native audio: Windows before 7, using SDL's DirectSound driver");
      SDL_SetHint(SDL_HINT_AUDIO_DRIVER, "directsound");
    }
#endif
    if (OpenStreamOnDriver(index, out_stream, out_channels)) {
      return true;
    }
#ifdef _WIN32
    // SDL picks its driver when the audio subsystem starts, so the switch
    // needs it fully stopped: only when no other client holds it.
    if (SDL_WasInit(SDL_INIT_AUDIO) == 0) {
      ITC_LOG_WARN("native audio: trying SDL's DirectSound driver");
      SDL_SetHint(SDL_HINT_AUDIO_DRIVER, "directsound");
      if (OpenStreamOnDriver(index, out_stream, out_channels)) {
        return true;
      }
    }
#endif
    return false;
  }

  // The output's stream on the default device, paused, as
  // SDL_OpenAudioDeviceStream makes it. The 32-bit (Windows XP) build opens
  // the device itself at 16 bits: SDL would ask DirectSound for float
  // samples like ours, which XP's drivers can take and play wrong (the
  // test PC's sounded blown out); SDL converts our float frames on the way.
  static SDL_AudioStream* OpenDeviceStream(const SDL_AudioSpec& spec, void* userdata) {
#if defined(ITC_WIN_X86)
    SDL_AudioSpec device_spec = spec;
    device_spec.format = SDL_AUDIO_S16;
    const SDL_AudioDeviceID device =
        SDL_OpenAudioDevice(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &device_spec);
    if (!device) {
      return nullptr;
    }
    SDL_PauseAudioDevice(device);
    SDL_AudioStream* stream = SDL_CreateAudioStream(&spec, &device_spec);
    if (!stream || !SDL_SetAudioStreamGetCallback(stream, StreamCallback, userdata) ||
        !SDL_BindAudioStream(device, stream)) {
      SDL_DestroyAudioStream(stream);
      SDL_CloseAudioDevice(device);
      return nullptr;
    }
    return stream;
#else
    return SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, StreamCallback,
                                     userdata);
#endif
  }

  // Undoes OpenDeviceStream (the 32-bit build's device is its own to close).
  static void DestroyDeviceStream(SDL_AudioStream* stream) {
#if defined(ITC_WIN_X86)
    const SDL_AudioDeviceID device = SDL_GetAudioStreamDevice(stream);
    SDL_DestroyAudioStream(stream);
    if (device) {
      SDL_CloseAudioDevice(device);
    }
#else
    SDL_DestroyAudioStream(stream);
#endif
  }

  bool OpenStreamOnDriver(size_t index, SDL_AudioStream** out_stream, int* out_channels) {
    if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) {
      ITC_LOG_ERROR("native audio: SDL_InitSubSystem(SDL_INIT_AUDIO) failed: {}", SDL_GetError());
      return false;
    }
    SDL_AudioSpec spec = {};
    spec.freq = kFrequency;
    spec.format = SDL_AUDIO_F32LE;
    spec.channels = kChannels;
    auto* userdata = reinterpret_cast<void*>(index);
    SDL_AudioStream* stream = OpenDeviceStream(spec, userdata);
    SDL_AudioSpec device_spec = {};
    if (stream && !SDL_GetAudioDeviceFormat(SDL_GetAudioStreamDevice(stream), &device_spec,
                                            nullptr)) {
      device_spec = spec;
    }
    // As the SDK's driver: stereo (or mono) devices get our stereo fold.
    if (stream && device_spec.channels <= 2) {
      DestroyDeviceStream(stream);
      spec.channels = 2;
      stream = OpenDeviceStream(spec, userdata);
    }
    if (!stream) {
      ITC_LOG_ERROR("native audio: SDL_OpenAudioDeviceStream failed: {}", SDL_GetError());
      SDL_QuitSubSystem(SDL_INIT_AUDIO);
      return false;
    }
    const char* name = SDL_GetAudioDeviceName(SDL_GetAudioStreamDevice(stream));
    // The device as opened (its sample format and buffer, as SDL hands them
    // to the driver).
    SDL_AudioSpec opened = device_spec;
    int buffer_frames = 0;
    SDL_GetAudioDeviceFormat(SDL_GetAudioStreamDevice(stream), &opened, &buffer_frames);
    ITC_LOG_INFO("native audio: endpoint '{}' ({}): {} ch, {} Hz, {}, {} frames a buffer; "
                 "submitting {} ch",
                 name ? name : "?", SDL_GetCurrentAudioDriver(), opened.channels, opened.freq,
                 SDL_GetAudioFormatName(opened.format), buffer_frames, spec.channels);
    *out_stream = stream;
    *out_channels = spec.channels;
    return true;
  }

  // SDL's audio thread: plays queued frames (silence when there are none)
  // and gives the mixer a credit for each frame played.
  static void StreamCallback(void* userdata, SDL_AudioStream* stream, int additional_amount,
                             int) {
    ItcAudioSystem* self = g_system;
    if (!self) {
      return;
    }
    size_t index = reinterpret_cast<size_t>(userdata);
    std::array<float, kFrameSamples> data;
    // A frame of silence, for a movie's sound where the mixer has none.
    static const Frame kSilence{};
    bool played = false;
    {
      std::lock_guard<std::mutex> lock(self->mutex_);
      Client& client = self->clients_[index];
      const int len = int(sizeof(float)) * int(kChannelSamples) * client.device_channels;
      while (additional_amount > 0) {
        // The playing movie's sound, if any, for this frame's time.
        std::array<float, 2 * kChannelSamples> movie{};
        movies::MixSoundingAudio(movie.data(), kChannelSamples);
        auto convert = [&](const Frame& frame) {
          if (ITC_FLAG(audio_mute)) {
            std::memset(data.data(), 0, len);
          } else if (client.device_channels == 6) {
            audio::ToInterleaved51(frame.data(), kChannelSamples, data.data(), movie.data());
          } else {
            audio::ToInterleavedStereo(frame.data(), kChannelSamples, data.data(), movie.data());
          }
        };
        if (client.queued.empty()) {
          convert(kSilence);
          client.silence_fills++;
        } else {
          std::unique_ptr<Frame> frame = std::move(client.queued.front());
          client.queued.pop_front();
          convert(*frame);
          client.unused.push_back(std::move(frame));
          client.credits++;
          client.frames_played++;
          played = true;
        }
        if (!SDL_PutAudioStreamData(stream, data.data(), len)) {
          ITC_LOG_ERROR("native audio: SDL_PutAudioStreamData failed: {}", SDL_GetError());
          break;
        }
        additional_amount -= len;
      }
      // Silence fills are frames the mixer didn't have ready in time: heard
      // as gaps or crackle.
      auto now = std::chrono::steady_clock::now();
      if (client.logged_at == std::chrono::steady_clock::time_point{}) {
        client.logged_at = now;
      } else if (now - client.logged_at >= std::chrono::seconds(10)) {
        ITC_LOG_INFO("native audio: client {}: {} frames played, {} silence fills in {:.1f} s; {} "
                     "queued",
                     index, client.frames_played - client.logged_frames_played,
                     client.silence_fills - client.logged_silence_fills,
                     std::chrono::duration<double>(now - client.logged_at).count(),
                     client.queued.size());
        client.logged_frames_played = client.frames_played;
        client.logged_silence_fills = client.silence_fills;
        client.logged_at = now;
      }
    }
    if (played) {
      self->wake_.notify_one();
    }
  }

  uint32_t queued_frames_limit_ = 8;
  std::thread thread_;
  bool running_ = false;
  std::mutex mutex_;
  std::condition_variable wake_;
  std::array<Client, kMaxClients> clients_;
};

bool IsOurHandle(uint32_t handle) {
  return (handle & 0xFFFF0000) == kHandleBase;
}

}  // namespace

void Start() {
  if (!ITC_FLAG(native_audio)) {
    ITC_LOG_WARN("native audio: --native_audio=false is ignored (the SDK's driver is gone)");
  }
  // Never destroyed: its thread may be inside the game's mixer when the
  // process ends (a host thread can't be terminated).
  static ItcAudioSystem* const system = new ItcAudioSystem;
  system->Setup();
}

}  // namespace native_audio

using native_audio::g_system;

// The game's render driver object (XAudio's): r3 = object; the callback's
// argument at +12, the driver handle at +16.

// Register: r4 = the mixer callback (0 only unregisters). Unregisters any
// earlier handle first. Returns 0 (S_OK).
ITC_NATIVE_ENTRY_ALWAYS(824657E0) {
  if (!g_system) {
    lifted::original::c824657E0(ctx);
    return;
  }
  const schema::AudioRenderDriver object(ctx.r3.u32);
  uint32_t callback = ctx.r4.u32;
  uint32_t handle = object.handle();
  if (handle) {
    g_system->Unregister(handle);
    object.set_handle(0);
  }
  ctx.r3.u64 = 0;
  if (callback) {
    handle = g_system->Register(callback, object);
    if (!handle) {
      ctx.r3.u64 = uint32_t(0x80004005);  // E_FAIL
    }
  }
}

// Submit: r4 = the mixed buffer; sub_8245F718 gives its descriptor, whose
// third word (+8) is the samples' address. Returns 0, or the descriptor's
// failure.
ITC_NATIVE_ENTRY_ALWAYS(82465870) {
  if (!g_system) {
    lifted::original::c82465870(ctx);
    return;
  }
  const schema::AudioRenderDriver object(ctx.r3.u32);
  guest::StackFrame frame(ctx, 112);
  ctx.r3.u64 = ctx.r4.u64;
  ctx.r4.u64 = frame.Local(80);
  lifted::Enter(ctx, game::XAudioBuffer::GetFormatThunk);
  if (ctx.r3.s32 < 0) {
    return;
  }
  g_system->Submit(object.handle(), guest::LoadU32(frame.Local(88)));
  ctx.r3.u64 = 0;
}

// Destructor: unregisters the handle at +16 if it's ours, so the game's
// destructor (which would call the kernel's XAudioUnregisterRenderDriverClient)
// sees none. The destructor's work: its plain C++ (audio/render_driver.h)
// with --native_render_driver, else the original.
ITC_NATIVE_ENTRY_ALWAYS(824658C8) {
  const schema::AudioRenderDriver object(ctx.r3.u32);
  uint32_t handle = object.handle();
  if (g_system && native_audio::IsOurHandle(handle)) {
    g_system->Unregister(handle);
    object.set_handle(0);
  }
  if (ITC_FLAG(native_render_driver)) {
    lifted_call::EnterR3<audio::RenderDriverDestroy>(ctx);
  } else {
    lifted::original::c824658C8(ctx);
  }
}
