// What 50 textures arriving in one frame cost on a Direct3D 9 driver, made
// new or into textures used before (docs/d3d9-backend.md, "Hitches while the
// course loads"). A scene of 1,000 draws at 60 fps; every 16 frames 50
// textures arrive one of several ways and are drawn. Counted: that frame's
// work and the four frames' after it, over a normal frame's, so what the
// driver puts off is in it. About 45 s; writes texture_test.txt beside itself.
// Built by hand for XP: the flags are in docs/d3d9-backend.md.

#define NOMINMAX
#include <windows.h>

#include <d3d9.h>
#include <mmsystem.h>
#include <stdio.h>

#include <algorithm>
#include <vector>

namespace {

constexpr int kArrive = 50, kDraws = 1000, kScene = 100, kFrames = 16, kCounted = 5, kEvents = 20;
constexpr int kPool = 3 * kArrive;

enum Way {
  kNothing,         // a control: only noise
  kMakeManaged,     // what the game does now
  kMakeUnfilled,    // made and drawn, no data
  kRefillManaged,   // reuse
  kMakeDefault,     // made in video memory, sent from a kept system memory copy
  kRefillDefault,   // reuse
  kWays
};
const char* const kNames[kWays] = {
    "nothing (control)",
    "NEW managed textures (the game now)",
    "NEW managed textures, not filled",
    "REUSED managed textures, refilled",
    "NEW video memory textures + UpdateTexture",
    "REUSED video memory textures + UpdateTexture",
};

struct Size {
  UINT side;
  D3DFORMAT format;
};
// About 55 KB each on average, as a piece of the course.
const Size kSizes[] = {{256, D3DFMT_DXT1}, {128, D3DFMT_DXT1}, {256, D3DFMT_DXT5},
                       {128, D3DFMT_DXT5}, {256, D3DFMT_DXT1}};
const Size& SizeOf(int i) { return kSizes[i % 5]; }

IDirect3DDevice9* g_device;
double g_ms;  // a counter tick

double Now() {
  LARGE_INTEGER t;
  QueryPerformanceCounter(&t);
  return double(t.QuadPart) * g_ms;
}

IDirect3DTexture9* Make(int i, D3DPOOL pool) {
  IDirect3DTexture9* t = nullptr;
  const Size& s = SizeOf(i);
  g_device->CreateTexture(s.side, s.side, 0, 0, s.format, pool, &t, nullptr);
  return t;
}

unsigned g_seed = 1;
void Fill(IDirect3DTexture9* t, int i) {
  if (!t) {
    return;
  }
  const Size& s = SizeOf(i);
  const UINT block = s.format == D3DFMT_DXT1 ? 8 : 16;
  for (DWORD level = 0; level < t->GetLevelCount(); level++) {
    const UINT blocks = std::max((s.side >> level) / 4, 1u);
    D3DLOCKED_RECT r;
    if (FAILED(t->LockRect(level, &r, nullptr, 0))) {
      continue;
    }
    for (UINT y = 0; y < blocks; y++) {
      unsigned* p = reinterpret_cast<unsigned*>(static_cast<char*>(r.pBits) + y * r.Pitch);
      for (UINT x = 0; x < blocks * block / 4; x++) {
        p[x] = g_seed = g_seed * 1664525 + 1013904223;
      }
    }
    t->UnlockRect(level);
  }
}

struct Vertex {
  float x, y, z, w, u, v;
};
void Draw(IDirect3DTexture9* t, int n) {
  const float x = float(n % 40) * 20, y = float(n / 40 % 25) * 20;
  const Vertex v[4] = {{x, y, 0.5f, 1, 0, 0}, {x + 18, y, 0.5f, 1, 1, 0},
                       {x, y + 18, 0.5f, 1, 0, 1}, {x + 18, y + 18, 0.5f, 1, 1, 1}};
  g_device->SetTexture(0, t);
  g_device->SetRenderState(D3DRS_ALPHABLENDENABLE, n & 1);
  g_device->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, v, sizeof(Vertex));
}

double Median(std::vector<double> v) {
  if (v.empty()) {
    return 0;
  }
  std::sort(v.begin(), v.end());
  return v[v.size() / 2];
}

LRESULT CALLBACK Proc(HWND w, UINT m, WPARAM a, LPARAM b) { return DefWindowProcA(w, m, a, b); }

}  // namespace

int WINAPI WinMain(HINSTANCE instance, HINSTANCE, LPSTR, int) {
  LARGE_INTEGER f;
  QueryPerformanceFrequency(&f);
  g_ms = 1000.0 / double(f.QuadPart);
  timeBeginPeriod(1);
  WNDCLASSA c = {};
  c.lpfnWndProc = Proc;
  c.hInstance = instance;
  c.lpszClassName = "texture_test";
  RegisterClassA(&c);
  HWND window = CreateWindowA("texture_test", "Texture test: about 45 seconds, leave it in front",
                              WS_OVERLAPPED | WS_CAPTION | WS_VISIBLE, 50, 50, 820, 560, nullptr,
                              nullptr, instance, nullptr);
  IDirect3D9* d3d = Direct3DCreate9(D3D_SDK_VERSION);
  D3DPRESENT_PARAMETERS p = {};
  p.Windowed = TRUE;
  p.SwapEffect = D3DSWAPEFFECT_DISCARD;
  p.BackBufferFormat = D3DFMT_UNKNOWN;
  p.hDeviceWindow = window;
  p.PresentationInterval = D3DPRESENT_INTERVAL_IMMEDIATE;
  if (!d3d || FAILED(d3d->CreateDevice(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, window,
                                       D3DCREATE_HARDWARE_VERTEXPROCESSING |
                                           D3DCREATE_FPU_PRESERVE,
                                       &p, &g_device))) {
    MessageBoxA(window, "Couldn't start Direct3D 9", "Texture test", MB_OK);
    return 1;
  }
  g_device->SetFVF(D3DFVF_XYZRHW | D3DFVF_TEX1);
  g_device->SetRenderState(D3DRS_LIGHTING, FALSE);
  g_device->SetSamplerState(0, D3DSAMP_MIPFILTER, D3DTEXF_LINEAR);

  IDirect3DTexture9 *scene[kScene], *managed[kPool], *video[kPool], *system[kPool];
  for (int i = 0; i < kScene; i++) {
    Fill(scene[i] = Make(i, D3DPOOL_MANAGED), i);
  }
  for (int i = 0; i < kPool; i++) {
    Fill(managed[i] = Make(i, D3DPOOL_MANAGED), i);
    Fill(system[i] = Make(i, D3DPOOL_SYSTEMMEM), i);
    video[i] = Make(i, D3DPOOL_DEFAULT);
    if (video[i] && system[i]) {
      g_device->UpdateTexture(system[i], video[i]);
    }
  }

  struct Result {
    std::vector<double> calls, first, total, release;
  } results[kWays];
  std::vector<double> normal, busy;
  IDirect3DTexture9* arrived[kArrive] = {};
  int next = 0, failed = 0;
  bool made = false, quit = false;
  auto frame = [&](int way) {  // its work in ms; way < 0: a normal one
    MSG m;
    while (PeekMessageA(&m, nullptr, 0, 0, PM_REMOVE)) {
      TranslateMessage(&m);
      DispatchMessageA(&m);
    }
    quit = quit || !IsWindow(window);
    const double start = Now();
    double calls = 0;
    g_device->Clear(0, nullptr, D3DCLEAR_TARGET, 0xFF203040, 1.0f, 0);
    g_device->BeginScene();
    if (way > kNothing) {
      for (int i = 0; i < kArrive; i++) {
        const int at = next + i;
        IDirect3DTexture9* t = nullptr;
        switch (way) {
          case kMakeManaged: Fill(t = Make(at, D3DPOOL_MANAGED), at); break;
          case kMakeUnfilled: t = Make(at, D3DPOOL_MANAGED); break;
          case kRefillManaged: Fill(t = managed[at], at); break;
          case kMakeDefault:
          case kRefillDefault:
            Fill(system[at], at);
            t = way == kMakeDefault ? Make(at, D3DPOOL_DEFAULT) : video[at];
            if (t && FAILED(g_device->UpdateTexture(system[at], t))) {
              failed++;
            }
            break;
        }
        failed += t == nullptr;
        arrived[i] = t;
      }
      made = way == kMakeManaged || way == kMakeUnfilled || way == kMakeDefault;
      next = (next + kArrive) % kPool;
      calls = Now() - start;
    }
    for (int n = 0; n < kDraws; n++) {
      Draw(arrived[0] && n % 20 == 0 ? arrived[n / 20 % kArrive] : scene[n % kScene], n);
    }
    g_device->EndScene();
    g_device->Present(nullptr, nullptr, nullptr, nullptr);
    const double work = Now() - start;
    if (way > kNothing) {
      results[way].calls.push_back(calls);
    }
    while (Now() - start < 16.6) {
      Sleep(1);
    }
    return work;
  };
  for (int i = 0; i < 120 && !quit; i++) {
    const double ms = frame(-1);
    if (i >= 60) {
      normal.push_back(ms);
    }
  }
  for (int e = 0; e < kEvents && !quit; e++) {
    for (int w = 0; w < kWays && !quit; w++) {
      const int way = (w + e) % kWays;
      std::vector<double> after;
      double first = 0, total = 0;
      for (int i = 0; i < kFrames; i++) {
        const double ms = frame(i == 0 ? way : -1);
        if (i < kCounted) {
          total += ms;
          first = i == 0 ? ms : first;
        } else {
          after.push_back(ms);
        }
      }
      const double base = Median(after);
      results[way].first.push_back(first - base);
      results[way].total.push_back(total - kCounted * base);
      normal.push_back(base);
      // The arrived let go, timed with the frame after (not in the counts).
      g_device->SetTexture(0, nullptr);
      if (made) {
        const double start = Now();
        for (IDirect3DTexture9*& t : arrived) {
          if (t) {
            t->Release();
          }
        }
        results[way].release.push_back(Now() - start);
        made = false;
      }
      std::fill(arrived, arrived + kArrive, nullptr);
      for (int i = 0; i < 3; i++) {
        frame(-1);
      }
    }
  }

  D3DADAPTER_IDENTIFIER9 id = {};
  d3d->GetAdapterIdentifier(D3DADAPTER_DEFAULT, 0, &id);
  char path[MAX_PATH];
  GetModuleFileNameA(nullptr, path, MAX_PATH);
  if (char* slash = strrchr(path, '\\')) {
    strcpy(slash + 1, "texture_test.txt");
  }
  FILE* out = fopen(path, "w");
  if (!out) {
    MessageBoxA(window, "Couldn't write texture_test.txt", "Texture test", MB_OK);
    return 1;
  }
  fprintf(out, "%s, driver %u.%u.%u.%u\n%d textures at once; a normal frame's work %.2f ms; "
          "failed calls %d%s\n\n",
          id.Description, HIWORD(id.DriverVersion.HighPart), LOWORD(id.DriverVersion.HighPart),
          HIWORD(id.DriverVersion.LowPart), LOWORD(id.DriverVersion.LowPart), kArrive,
          Median(normal), failed, quit ? "; STOPPED EARLY" : "");
  fprintf(out, "ms over a normal frame, median (worst)\n%-46s %18s %18s %18s %10s\n", "",
          "their own calls", "that frame", "with 4 after", "release");
  for (int w = 0; w < kWays; w++) {
    const Result& r = results[w];
    auto worst = [](const std::vector<double>& v) {
      return v.empty() ? 0.0 : *std::max_element(v.begin(), v.end());
    };
    fprintf(out, "%-46s %8.2f (%7.2f) %8.2f (%7.2f) %8.2f (%7.2f) %10.2f\n", kNames[w],
            Median(r.calls), worst(r.calls), Median(r.first), worst(r.first), Median(r.total),
            worst(r.total), Median(r.release));
  }
  fclose(out);
  MessageBoxA(window, "Done: the results are in texture_test.txt", "Texture test", MB_OK);
  return 0;
}
