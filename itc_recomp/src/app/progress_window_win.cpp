// The progress window (progress_window.h) in plain Win32, Windows XP and later.

#define NOMINMAX
#include <windows.h>
#include <commctrl.h>

#include <algorithm>
#include <iterator>
#include <string>

#include "app/progress_window.h"

namespace app {

namespace {

constexpr wchar_t kClass[] = L"ItcProgressWindow";
constexpr int kWidth = 360, kHeight = 118, kMargin = 14;  // at 96 dpi
constexpr UINT_PTR kTimer = 1;

struct State {
  const ProgressWindow* window = nullptr;
  HWND bar = nullptr, percent = nullptr;
  int shown = -1;
  int result = -1;  // set once done
};

std::wstring Widen(const char* text) {
  return std::wstring(text, text + strlen(text));  // ASCII
}

LRESULT CALLBACK Proc(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam) {
  auto* state = reinterpret_cast<State*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
  if (state) {
    switch (message) {
      case WM_TIMER: {
        const int now = state->window->progress(state->window->user);
        if (now < 0) {
          state->result = 1;
        } else if (now != state->shown) {
          state->shown = now;
          SendMessageW(state->bar, PBM_SETPOS, WPARAM(now), 0);
          SetWindowTextW(state->percent, (std::to_wstring(now / 10) + L"%").c_str());
        }
        return 0;
      }
      case WM_COMMAND:
        if (LOWORD(wparam) == IDCANCEL) {
          state->result = 0;
        }
        return 0;
      case WM_CLOSE:
        state->result = 0;
        return 0;
    }
  }
  return DefWindowProcW(hwnd, message, wparam, lparam);
}

// The themed controls (common controls 6) for the windows made while one is
// alive: itc.exe has no manifest asking for them. shell32.dll's does.
class ThemedControls {
 public:
  ThemedControls() {
    wchar_t folder[MAX_PATH];
    const UINT length = GetSystemDirectoryW(folder, UINT(std::size(folder)));
    if (length != 0 && length < std::size(folder)) {
      ACTCTXW context = {};
      context.cbSize = sizeof(context);
      context.dwFlags = ACTCTX_FLAG_RESOURCE_NAME_VALID | ACTCTX_FLAG_ASSEMBLY_DIRECTORY_VALID;
      context.lpSource = L"shell32.dll";
      context.lpAssemblyDirectory = folder;
      context.lpResourceName = MAKEINTRESOURCEW(124);
      context_ = CreateActCtxW(&context);
      active_ = context_ != INVALID_HANDLE_VALUE && ActivateActCtx(context_, &cookie_);
    }
    // Loaded here, not imported, so it's the version the context asks for.
    if (HMODULE controls = LoadLibraryW(L"comctl32.dll")) {
      INITCOMMONCONTROLSEX classes = {sizeof(classes), ICC_PROGRESS_CLASS | ICC_STANDARD_CLASSES};
      if (auto* init = reinterpret_cast<BOOL(WINAPI*)(const INITCOMMONCONTROLSEX*)>(
              reinterpret_cast<void*>(GetProcAddress(controls, "InitCommonControlsEx")))) {
        init(&classes);
      }
    }
  }
  ~ThemedControls() {
    if (active_) {
      DeactivateActCtx(0, cookie_);
    }
    if (context_ != INVALID_HANDLE_VALUE) {
      ReleaseActCtx(context_);
    }
  }
  ThemedControls(const ThemedControls&) = delete;
  ThemedControls& operator=(const ThemedControls&) = delete;

 private:
  HANDLE context_ = INVALID_HANDLE_VALUE;
  ULONG_PTR cookie_ = 0;
  bool active_ = false;
};

}  // namespace

int ShowProgressWindow(const ProgressWindow& window, const std::filesystem::path&) {
  const HINSTANCE instance = GetModuleHandleW(nullptr);
  const ThemedControls themed;
  HDC screen = GetDC(nullptr);
  const int dpi = GetDeviceCaps(screen, LOGPIXELSY);
  ReleaseDC(nullptr, screen);
  auto scale = [&](int value) { return MulDiv(value, dpi, 96); };

  // The size XP knows: its structure ends before iPaddedBorderWidth.
  NONCLIENTMETRICSW metrics = {};
  metrics.cbSize = offsetof(NONCLIENTMETRICSW, lfMessageFont) + sizeof(metrics.lfMessageFont);
  HFONT font = SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, metrics.cbSize, &metrics, 0)
                   ? CreateFontIndirectW(&metrics.lfMessageFont)
                   : nullptr;

  WNDCLASSEXW window_class = {};
  window_class.cbSize = sizeof(window_class);
  window_class.lpfnWndProc = Proc;
  window_class.hInstance = instance;
  window_class.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));  // IDC_ARROW
  window_class.hIcon = LoadIconW(nullptr, MAKEINTRESOURCEW(32512));      // IDI_APPLICATION
  window_class.hbrBackground = GetSysColorBrush(COLOR_BTNFACE);
  window_class.lpszClassName = kClass;
  RegisterClassExW(&window_class);

  const DWORD style = WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
  RECT frame = {0, 0, scale(kWidth), scale(kHeight)};
  AdjustWindowRectEx(&frame, style, FALSE, 0);
  const int width = frame.right - frame.left, height = frame.bottom - frame.top;
  HWND hwnd = CreateWindowExW(0, kClass, Widen(window.title).c_str(), style,
                              (GetSystemMetrics(SM_CXSCREEN) - width) / 2,
                              (GetSystemMetrics(SM_CYSCREEN) - height) / 2, width, height, nullptr,
                              nullptr, instance, nullptr);
  State state;
  state.window = &window;
  if (hwnd) {
    auto make = [&](const wchar_t* control, const wchar_t* text, DWORD extra, int x, int y, int w,
                    int h, int id) {
      HWND child = CreateWindowExW(0, control, text, WS_CHILD | WS_VISIBLE | extra, scale(x),
                                   scale(y), scale(w), scale(h), hwnd,
                                   reinterpret_cast<HMENU>(INT_PTR(id)), instance, nullptr);
      if (font) {
        SendMessageW(child, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
      }
      return child;
    };
    const int inside = kWidth - 2 * kMargin;
    make(L"STATIC", Widen(window.text).c_str(), SS_LEFT, kMargin, 14, inside - 50, 18, 0);
    state.percent = make(L"STATIC", L"0%", SS_RIGHT, kWidth - kMargin - 50, 14, 50, 18, 0);
    state.bar = make(PROGRESS_CLASSW, L"", 0, kMargin, 38, inside, 20, 0);
    SendMessageW(state.bar, PBM_SETRANGE32, 0, 1000);
    make(L"BUTTON", L"Skip for now", BS_PUSHBUTTON | WS_TABSTOP, kWidth - kMargin - 110, 76, 110,
         28, IDCANCEL);
    SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(&state));
    ShowWindow(hwnd, SW_SHOW);
    SetForegroundWindow(hwnd);
    SetTimer(hwnd, kTimer, 50, nullptr);
    MSG msg;
    while (state.result < 0 && GetMessageW(&msg, nullptr, 0, 0) > 0) {
      if (!IsDialogMessageW(hwnd, &msg)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
      }
    }
    KillTimer(hwnd, kTimer);
    DestroyWindow(hwnd);
  }
  UnregisterClassW(kClass, instance);
  if (font) {
    DeleteObject(font);
  }
  return state.result;
}

}  // namespace app
