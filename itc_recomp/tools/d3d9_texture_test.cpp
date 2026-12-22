// What 50 textures arriving at once cost on a Direct3D 9 driver, made new or
// into textures used before, by several kinds and ways of filling
// (docs/d3d9-backend.md, "Hitches while the course loads"). A scene of 1,000
// draws at 60 fps; every 25 frames 50 textures arrive and are drawn. Counted:
// that frame's work and the 11 frames' after it, over a normal frame's, so
// what the driver puts off is in it. About a minute; writes texture_test.txt
// beside itself. Built by hand for XP: the command is in docs/d3d9-backend.md.

#define NOMINMAX
#include <windows.h>

#include <d3d9.h>
#include <mmsystem.h>
#include <stdio.h>

#include <algorithm>
#include <vector>

namespace {

constexpr int kArrive = 50, kDraws = 1000, kScene = 100, kFrames = 22, kCounted = 12, kEvents = 10;
constexpr int kPool = 3 * kArrive;

constexpr int kAtlasSide = 2048, kCell = 256;

enum Way {
  kNothing,          // a control: only noise
  kMakeManaged,      // what the game does now
  kRefillManaged,    // reuse
  kRefillUndrawn,    // no draw uses them for as long as is counted
  kRefillTopOnly,    // the first level alone
  kRefillDynamic,    // dynamic textures, discarded
  kRefillVideo,      // UpdateTexture from system memory
  kRefillSurfaces,   // the same, an UpdateSurface a level
  kAtlasManaged,     // 50 cells of one big texture
  kAtlasVideo,       // the same through one UpdateTexture
  kTenAFrame,        // kRefillManaged over 5 frames
  kFiveAFrame,       // over 10
  kWays
};
const char* const kNames[kWays] = {
    "nothing (control)",
    "NEW managed (the game now)",
    "REUSED managed",
    "REUSED managed, not drawn",
    "REUSED managed, top level only",
    "REUSED dynamic",
    "REUSED video memory, UpdateTexture",
    "REUSED video memory, UpdateSurface",
    "ONE BIG managed texture, 50 parts",
    "ONE BIG video texture, 50 parts",
    "REUSED managed, 10 a frame",
    "REUSED managed, 5 a frame",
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

IDirect3DTexture9* Make(int i, D3DPOOL pool, DWORD usage = 0) {
  IDirect3DTexture9* t = nullptr;
  const Size& s = SizeOf(i);
  g_device->CreateTexture(s.side, s.side, 0, usage, s.format, pool, &t, nullptr);
  return t;
}

unsigned g_seed = 1;
int g_failed[kWays];
void FillLevel(IDirect3DTexture9* t, DWORD level, UINT blocks, UINT block, const RECT* rect,
               DWORD flags, int way) {
  D3DLOCKED_RECT r;
  if (FAILED(t->LockRect(level, &r, rect, flags))) {
    g_failed[way]++;
    return;
  }
  for (UINT y = 0; y < blocks; y++) {
    unsigned* p = reinterpret_cast<unsigned*>(static_cast<char*>(r.pBits) + y * r.Pitch);
    for (UINT x = 0; x < blocks * block / 4; x++) {
      p[x] = g_seed = g_seed * 1664525 + 1013904223;
    }
  }
  t->UnlockRect(level);
}
void Fill(IDirect3DTexture9* t, int i, int way = 0, bool dynamic = false, bool top_only = false) {
  if (!t) {
    g_failed[way]++;
    return;
  }
  const Size& s = SizeOf(i);
  const DWORD levels = top_only ? 1 : t->GetLevelCount();
  for (DWORD level = 0; level < levels; level++) {
    FillLevel(t, level, std::max((s.side >> level) / 4, 1u), s.format == D3DFMT_DXT1 ? 8 : 16,
              nullptr, dynamic && level == 0 ? D3DLOCK_DISCARD : 0, way);
  }
}
// A 256x256 cell of a big DXT1 texture, its levels down to a block.
void FillCell(IDirect3DTexture9* t, int cell, int way) {
  if (!t) {
    g_failed[way]++;
    return;
  }
  const int x = cell % (kAtlasSide / kCell) * kCell, y = cell / (kAtlasSide / kCell) * kCell;
  for (DWORD level = 0; kCell >> level >= 4; level++) {
    const RECT rect = {x >> level, y >> level, (x + kCell) >> level, (y + kCell) >> level};
    FillLevel(t, level, UINT(kCell >> level) / 4, 8, &rect, 0, way);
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
  HWND window = CreateWindowA("texture_test", "Texture test: about a minute, leave it in front",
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

  IDirect3DTexture9 *scene[kScene], *managed[kPool], *video[kPool], *system[kPool],
      *dynamic[kPool], *atlas[3], *atlas_system[3], *atlas_video[3];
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
    Fill(dynamic[i] = Make(i, D3DPOOL_DEFAULT, D3DUSAGE_DYNAMIC), i, 0, true);
  }
  for (int i = 0; i < 3; i++) {
    atlas[i] = atlas_system[i] = atlas_video[i] = nullptr;
    g_device->CreateTexture(kAtlasSide, kAtlasSide, 7, 0, D3DFMT_DXT1, D3DPOOL_MANAGED, &atlas[i],
                            nullptr);
    g_device->CreateTexture(kAtlasSide, kAtlasSide, 7, 0, D3DFMT_DXT1, D3DPOOL_SYSTEMMEM,
                            &atlas_system[i], nullptr);
    g_device->CreateTexture(kAtlasSide, kAtlasSide, 7, 0, D3DFMT_DXT1, D3DPOOL_DEFAULT,
                            &atlas_video[i], nullptr);
    for (int cell = 0; cell < 64; cell++) {
      FillCell(atlas[i], cell, 0);
      FillCell(atlas_system[i], cell, 0);
    }
    if (atlas_system[i] && atlas_video[i]) {
      g_device->UpdateTexture(atlas_system[i], atlas_video[i]);
    }
  }
  g_failed[0] = 0;

  struct Result {
    std::vector<double> calls, peak, total, release;
  } results[kWays];
  std::vector<double> normal, busy;
  IDirect3DTexture9* arrived[kArrive] = {};
  int next = 0;
  bool made = false, quit = false;
  double last_calls = 0;
  // Its work in ms; way < 0: a normal one. Textures [from, to) arrive.
  auto frame = [&](int way, int from = 0, int to = kArrive) {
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
      const int big = next / kArrive;
      for (int i = from; i < to; i++) {
        const int at = next + i;
        IDirect3DTexture9* t = nullptr;
        switch (way) {
          case kMakeManaged: Fill(t = Make(at, D3DPOOL_MANAGED), at, way); break;
          case kRefillManaged:
          case kTenAFrame:
          case kFiveAFrame: Fill(t = managed[at], at, way); break;
          case kRefillUndrawn: Fill(managed[at], at, way); break;
          case kRefillTopOnly: Fill(t = managed[at], at, way, false, true); break;
          case kRefillDynamic: Fill(t = dynamic[at], at, way, true); break;
          case kRefillVideo:
          case kRefillSurfaces:
            Fill(system[at], at, way);
            t = video[at];
            if (!t || !system[at]) {
              g_failed[way]++;
            } else if (way == kRefillVideo) {
              g_failed[way] += FAILED(g_device->UpdateTexture(system[at], t));
            } else {
              for (DWORD level = 0; level < t->GetLevelCount(); level++) {
                IDirect3DSurface9 *source = nullptr, *dest = nullptr;
                system[at]->GetSurfaceLevel(level, &source);
                t->GetSurfaceLevel(level, &dest);
                g_failed[way] += FAILED(g_device->UpdateSurface(source, nullptr, dest, nullptr));
                source->Release();
                dest->Release();
              }
            }
            break;
          case kAtlasManaged: FillCell(t = atlas[big], i, way); break;
          case kAtlasVideo:
            FillCell(atlas_system[big], i, way);
            t = atlas_video[big];
            if (i == to - 1 && t && atlas_system[big]) {
              g_failed[way] += FAILED(g_device->UpdateTexture(atlas_system[big], t));
            }
            break;
        }
        arrived[i] = t;
      }
      made = way == kMakeManaged;
      if (to == kArrive) {
        next = (next + kArrive) % kPool;
      }
      calls = Now() - start;
    }
    for (int n = 0; n < kDraws; n++) {
      IDirect3DTexture9* const t = n % 20 == 0 ? arrived[n / 20 % kArrive] : nullptr;
      Draw(t ? t : scene[n % kScene], n);
    }
    g_device->EndScene();
    g_device->Present(nullptr, nullptr, nullptr, nullptr);
    const double work = Now() - start;
    last_calls = calls;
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
      double peak = 0, total = 0, calls = 0;
      const int step = way == kTenAFrame ? 10 : way == kFiveAFrame ? 5 : kArrive;
      for (int i = 0; i < kFrames; i++) {
        const bool now = i * step < kArrive;
        const double ms = frame(now ? way : -1, i * step, (i + 1) * step);
        calls += last_calls;
        if (i < kCounted) {
          total += ms;
          peak = std::max(peak, ms);
        } else {
          after.push_back(ms);
        }
      }
      const double base = Median(after);
      results[way].calls.push_back(calls);
      results[way].peak.push_back(peak - base);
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
  fprintf(out, "%s, driver %u.%u.%u.%u\n%d textures at once; a normal frame's work %.2f ms"
          "%s\n\n",
          id.Description, HIWORD(id.DriverVersion.HighPart), LOWORD(id.DriverVersion.HighPart),
          HIWORD(id.DriverVersion.LowPart), LOWORD(id.DriverVersion.LowPart), kArrive,
          Median(normal), quit ? "; STOPPED EARLY" : "");
  fprintf(out, "ms over a normal frame, median (worst)\n%-36s %18s %18s %18s %10s %6s\n", "",
          "their own calls", "slowest frame", "all 12 frames", "release", "failed");
  for (int w = 0; w < kWays; w++) {
    const Result& r = results[w];
    auto worst = [](const std::vector<double>& v) {
      return v.empty() ? 0.0 : *std::max_element(v.begin(), v.end());
    };
    fprintf(out, "%-36s %8.2f (%7.2f) %8.2f (%7.2f) %8.2f (%7.2f) %10.2f %6d\n", kNames[w],
            Median(r.calls), worst(r.calls), Median(r.peak), worst(r.peak), Median(r.total),
            worst(r.total), Median(r.release), g_failed[w]);
  }
  fclose(out);
  MessageBoxA(window, "Done: the results are in texture_test.txt", "Texture test", MB_OK);
  return 0;
}
