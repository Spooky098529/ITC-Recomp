// itcconfig: the settings window (docs/archived_docs/launcher.md), Windows', in plain
// Win32 (Windows 7 and later; the Qt one, main_qt.cpp, is Linux's). It
// edits itc.toml next to it (video, input and key bindings), and its "Save
// config and launch" button writes the file, with first_time_launch = false,
// and starts itc.exe. itc.exe starts it while itc.toml has first_time_launch
// = true (src/app/main.cpp). Arguments after "--" are passed on to itc.exe.

#include "config_file.h"
#include "key_names.h"
#if defined(ITC_MODDING_ENABLED)
#include "mod_list.h"
#endif
#include "settings.h"

#define NOMINMAX
#include <windows.h>
#include <commctrl.h>
#include <shellapi.h>

#include <algorithm>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace launcher {
namespace {

std::wstring Widen(const std::string& text) {
  if (text.empty()) {
    return {};
  }
  const int size = MultiByteToWideChar(CP_UTF8, 0, text.data(), int(text.size()), nullptr, 0);
  std::wstring out(size_t(size), L'\0');
  MultiByteToWideChar(CP_UTF8, 0, text.data(), int(text.size()), out.data(), size);
  return out;
}

// One argument quoted for a command line, as the C runtime's parser reads it.
std::wstring QuoteArgument(const std::wstring& argument) {
  if (!argument.empty() && argument.find_first_of(L" \t\"") == std::wstring::npos) {
    return argument;
  }
  std::wstring out = L"\"";
  size_t backslashes = 0;
  for (const wchar_t c : argument) {
    if (c == L'\\') {
      backslashes++;
      continue;
    }
    if (c == L'"') {
      out.append(backslashes * 2 + 1, L'\\');
    } else {
      out.append(backslashes, L'\\');
    }
    backslashes = 0;
    out += c;
  }
  out.append(backslashes * 2, L'\\');
  return out + L"\"";
}

const wchar_t kWindowClass[] = L"ItcConfigWindow";
const wchar_t kPageClass[] = L"ItcConfigPage";
const wchar_t kPromptClass[] = L"ItcConfigPrompt";
const wchar_t kTitle[] = L"Import Tuner Challenge: settings";

// Sizes at 96 dpi, scaled to the screen's.
constexpr int kClientWidth = 760;
constexpr int kClientHeight = 600;
constexpr int kMargin = 10;
constexpr int kRow = 27;

HINSTANCE g_instance;
HFONT g_font;
int g_dpi = 96;

int Scale(int value) {
  return MulDiv(value, g_dpi, 96);
}

HWND Make(const wchar_t* window_class, const std::wstring& text, DWORD style, int x, int y,
          int width, int height, HWND parent, int id = 0, DWORD ex_style = 0) {
  HWND hwnd = CreateWindowExW(ex_style, window_class, text.c_str(), WS_CHILD | WS_VISIBLE | style,
                              Scale(x), Scale(y), Scale(width), Scale(height), parent,
                              reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), g_instance,
                              nullptr);
  SendMessageW(hwnd, WM_SETFONT, reinterpret_cast<WPARAM>(g_font), TRUE);
  return hwnd;
}

// ---- The key prompt ----

struct PromptState {
  bool with_modifiers = false;
  bool done = false;
  bool accepted = false;
  std::string key;
  HWND status = nullptr;
};

constexpr int kPromptClear = 1;
constexpr int kPromptCancel = 2;

LRESULT CALLBACK PromptProc(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam) {
  auto* state = reinterpret_cast<PromptState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
  switch (message) {
    case WM_COMMAND:
      if (state && LOWORD(wparam) == kPromptClear) {
        state->key.clear();
        state->accepted = true;
        state->done = true;
      } else if (state && LOWORD(wparam) == kPromptCancel) {
        state->done = true;
      }
      return 0;
    case WM_CLOSE:
      if (state) {
        state->done = true;
      }
      return 0;
    case WM_CTLCOLORSTATIC:
      SetBkMode(reinterpret_cast<HDC>(wparam), TRANSPARENT);
      return reinterpret_cast<LRESULT>(GetSysColorBrush(COLOR_WINDOW));
  }
  return DefWindowProcW(hwnd, message, wparam, lparam);
}

void OnPromptKey(PromptState& state, const MSG& msg) {
  if (msg.lParam & (1 << 30)) {
    return;  // held down: a repeat
  }
  uint32_t scan = (uint32_t(msg.lParam) >> 16) & 0xFF;
  if (scan == 0) {
    scan = MapVirtualKeyW(UINT(msg.wParam), MAPVK_VK_TO_VSC);
  }
  const uint32_t code = scan | ((msg.lParam & (1 << 24)) ? 0x100 : 0);
  // A hotkey's Ctrl, Alt or Shift waits for the key it goes with.
  if (state.with_modifiers && IsModifier(code)) {
    return;
  }
  const std::string name = KeyName(code);
  if (name.empty()) {
    SetWindowTextW(state.status, L"Unknown key");
    return;
  }
  // Commas separate keys in itc.toml, so a key named with one can't be listed.
  if (name.find(',') != std::string::npos) {
    SetWindowTextW(state.status, L"That key can't be bound");
    return;
  }
  std::string prefix;
  if (state.with_modifiers) {
    if (GetKeyState(VK_CONTROL) < 0) prefix += "Ctrl+";
    if (GetKeyState(VK_MENU) < 0) prefix += "Alt+";
    if (GetKeyState(VK_SHIFT) < 0) prefix += "Shift+";
  }
  state.key = prefix + name;
  state.accepted = true;
  state.done = true;
}

// Asks for a key and waits for it: its name ("Left Shift", "Alt+Return"),
// empty when cleared, nullopt when cancelled. Every key is taken (Escape,
// Tab and Alt too, which bindings use), so its buttons are mouse only.
std::optional<std::string> PromptKey(HWND owner, const std::string& action, bool with_modifiers) {
  PromptState state;
  state.with_modifiers = with_modifiers;
  const int width = 320, height = 130;
  RECT frame = {0, 0, Scale(width), Scale(height)};
  AdjustWindowRectEx(&frame, WS_POPUP | WS_CAPTION | WS_SYSMENU, FALSE, WS_EX_DLGMODALFRAME);
  RECT owner_rect;
  GetWindowRect(owner, &owner_rect);
  const int frame_width = frame.right - frame.left, frame_height = frame.bottom - frame.top;
  HWND hwnd = CreateWindowExW(
      WS_EX_DLGMODALFRAME, kPromptClass, L"Press a key", WS_POPUP | WS_CAPTION | WS_SYSMENU,
      (owner_rect.left + owner_rect.right - frame_width) / 2,
      (owner_rect.top + owner_rect.bottom - frame_height) / 2, frame_width, frame_height, owner,
      nullptr, g_instance, nullptr);
  SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(&state));
  std::wstring text = L"Press a key for " + Widen(action);
  if (with_modifiers) {
    text += L"\n(Ctrl, Alt, Shift combinations work)";
  }
  Make(L"STATIC", text, SS_CENTER, kMargin, 12, width - 2 * kMargin, 36, hwnd);
  state.status = Make(L"STATIC", L"", SS_CENTER, kMargin, 52, width - 2 * kMargin, 20, hwnd);
  Make(L"BUTTON", L"Clear", BS_PUSHBUTTON, width / 2 - 110, 88, 100, 28, hwnd, kPromptClear);
  Make(L"BUTTON", L"Cancel", BS_PUSHBUTTON, width / 2 + 10, 88, 100, 28, hwnd, kPromptCancel);

  EnableWindow(owner, FALSE);
  ShowWindow(hwnd, SW_SHOW);
  SetFocus(hwnd);
  MSG msg;
  while (!state.done) {
    const BOOL got = GetMessageW(&msg, nullptr, 0, 0);
    if (got <= 0) {
      if (got == 0) {
        PostQuitMessage(int(msg.wParam));
      }
      break;
    }
    switch (msg.message) {
      case WM_KEYDOWN:
      case WM_SYSKEYDOWN:
        OnPromptKey(state, msg);
        continue;
      case WM_KEYUP:
      case WM_SYSKEYUP:
      case WM_CHAR:
      case WM_SYSCHAR:
      case WM_DEADCHAR:
      case WM_SYSDEADCHAR:
        continue;  // none reach the windows (no menu on Alt, no beeps)
    }
    DispatchMessageW(&msg);
  }
  // The owner first, so the focus goes back to it and not to another program.
  EnableWindow(owner, TRUE);
  DestroyWindow(hwnd);
  SetForegroundWindow(owner);
  if (!state.accepted) {
    return std::nullopt;
  }
  return state.key;
}

// ---- The window ----

class Window {
 public:
  Window(std::filesystem::path folder, std::vector<std::wstring> itc_arguments)
      : folder_(std::move(folder)), itc_arguments_(std::move(itc_arguments)) {}

  bool Create() {
    RECT frame = {0, 0, Scale(kClientWidth), Scale(kClientHeight)};
    const DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    AdjustWindowRectEx(&frame, style, FALSE, 0);
    hwnd_ = CreateWindowExW(0, kWindowClass, kTitle, style, CW_USEDEFAULT, CW_USEDEFAULT,
                            frame.right - frame.left, frame.bottom - frame.top, nullptr, nullptr,
                            g_instance, this);
    if (!hwnd_) {
      return false;
    }
    std::string error;
    if (!config_.Load(folder_ / "itc.toml", &error)) {
      MessageBoxW(hwnd_, Widen(error).c_str(), L"itcconfig", MB_ICONWARNING);
    }

    tab_ = Make(WC_TABCONTROLW, L"", WS_CLIPSIBLINGS | WS_TABSTOP, kMargin, kMargin,
                kClientWidth - 2 * kMargin, kClientHeight - 2 * kMargin - 44, hwnd_);
    AddTab(0, L"Video", 0);
    AddTab(1, L"Input", 1);
    AddTab(2, L"Keybinding", 2);
    AddTab(3, L"Game options", 3);
    AddTab(4, L"Multiplayer", kMultiplayerPage);
#if defined(ITC_MODDING_ENABLED)
    AddTab(5, L"Mods", kModsPage);
#endif
    // The pages over the tab control's display area.
    RECT area;
    GetClientRect(tab_, &area);
    SendMessageW(tab_, TCM_ADJUSTRECT, FALSE, reinterpret_cast<LPARAM>(&area));
    MapWindowPoints(tab_, hwnd_, reinterpret_cast<POINT*>(&area), 2);
    for (HWND& page : pages_) {
      page = CreateWindowExW(WS_EX_CONTROLPARENT, kPageClass, L"", WS_CHILD | WS_VSCROLL,
                             area.left, area.top,
                             area.right - area.left, area.bottom - area.top, hwnd_, nullptr,
                             g_instance, this);
      SetWindowPos(page, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE);
    }
    VideoPage(pages_[0]);
    InputPage(pages_[1]);
    KeybindingPage(pages_[2]);
    GameOptionsPage(pages_[3]);
    MultiplayerPage(pages_[kMultiplayerPage]);
#if defined(ITC_ENHANCED_RENDERING)
    RayTracingPage(pages_[kRayTracingPage]);
    ShowForRenderer();
#endif
#if defined(ITC_MODDING_ENABLED)
    ModsPage(pages_[kModsPage]);
#endif
    for (HWND page : pages_) {
      SetUpScroll(page);
    }
    ShowPage(0);

    const int button_width = 190;
    HWND save = Make(L"BUTTON", L"Save config and launch", BS_DEFPUSHBUTTON | WS_TABSTOP,
                     kClientWidth - kMargin - button_width, kClientHeight - kMargin - 30,
                     button_width, 30, hwnd_, IDOK);
    (void)save;
    ShowWindow(hwnd_, SW_SHOW);
    return true;
  }

  HWND hwnd() const { return hwnd_; }

  static LRESULT CALLBACK WindowProc(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam) {
    if (message == WM_NCCREATE) {
      const auto* create = reinterpret_cast<CREATESTRUCTW*>(lparam);
      SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(create->lpCreateParams));
    }
    auto* self = reinterpret_cast<Window*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    switch (message) {
      case WM_COMMAND:
        if (self) {
          if (LOWORD(wparam) == IDOK) {
            self->SaveAndLaunch();
          } else {
            self->OnCommand(LOWORD(wparam), HIWORD(wparam));
          }
        }
        return 0;
      case WM_NOTIFY: {
        const auto* header = reinterpret_cast<NMHDR*>(lparam);
        if (self && header->hwndFrom == self->tab_ && header->code == TCN_SELCHANGE) {
          self->ShowPage(int(SendMessageW(self->tab_, TCM_GETCURSEL, 0, 0)));
        }
        return 0;
      }
      case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, message, wparam, lparam);
  }

  // The mods' list draws itself, with its files (the last column) in italics.
  static LRESULT DrawModsList(const NMLVCUSTOMDRAW* draw) {
    static const HFONT italic = [] {
      LOGFONTW font = {};
      GetObjectW(g_font, sizeof(font), &font);
      font.lfItalic = TRUE;
      return CreateFontIndirectW(&font);
    }();
    switch (draw->nmcd.dwDrawStage) {
      case CDDS_PREPAINT:
        return CDRF_NOTIFYITEMDRAW;
      case CDDS_ITEMPREPAINT:
        return CDRF_NOTIFYSUBITEMDRAW;
      case CDDS_ITEMPREPAINT | CDDS_SUBITEM:
        SelectObject(draw->nmcd.hdc, draw->iSubItem == kModsFileColumn ? italic : g_font);
        return CDRF_NEWFONT;
    }
    return CDRF_DODEFAULT;
  }

  // The pages pass their controls' commands up, and paint them on their own
  // background (the tab control's area).
  static LRESULT CALLBACK PageProc(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam) {
    if (message == WM_NCCREATE) {
      const auto* create = reinterpret_cast<CREATESTRUCTW*>(lparam);
      SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(create->lpCreateParams));
    }
    auto* self = reinterpret_cast<Window*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    switch (message) {
      case WM_COMMAND:
        if (self) {
          self->OnCommand(LOWORD(wparam), HIWORD(wparam));
        }
        return 0;
      case WM_NOTIFY: {  // the mods' list's
        const auto* header = reinterpret_cast<NMHDR*>(lparam);
        if (self && header->code == LVN_ITEMCHANGED) {
          self->OnCommand(int(header->idFrom), 0);
        }
        if (self && self->mods_list_ && header->hwndFrom == self->mods_list_ &&
            header->code == NM_CUSTOMDRAW) {
          return DrawModsList(reinterpret_cast<const NMLVCUSTOMDRAW*>(lparam));
        }
        return 0;
      }
      case WM_HSCROLL:  // a slider's
        if (self && lparam) {
          self->OnCommand(GetDlgCtrlID(reinterpret_cast<HWND>(lparam)), LOWORD(wparam));
        }
        return 0;
      case WM_CTLCOLORSTATIC:
      case WM_CTLCOLORBTN:
        SetBkMode(reinterpret_cast<HDC>(wparam), TRANSPARENT);
        return reinterpret_cast<LRESULT>(GetSysColorBrush(COLOR_WINDOW));
      case WM_VSCROLL: {
        SCROLLINFO info = {sizeof(info), SIF_ALL};
        GetScrollInfo(hwnd, SB_VERT, &info);
        int position = info.nPos;
        switch (LOWORD(wparam)) {
          case SB_LINEUP: position -= Scale(kRow); break;
          case SB_LINEDOWN: position += Scale(kRow); break;
          case SB_PAGEUP: position -= int(info.nPage); break;
          case SB_PAGEDOWN: position += int(info.nPage); break;
          case SB_THUMBTRACK:
          case SB_THUMBPOSITION: position = info.nTrackPos; break;
          case SB_TOP: position = 0; break;
          case SB_BOTTOM: position = info.nMax; break;
        }
        ScrollTo(hwnd, position);
        return 0;
      }
      case WM_MOUSEWHEEL: {
        SCROLLINFO info = {sizeof(info), SIF_POS};
        GetScrollInfo(hwnd, SB_VERT, &info);
        const int delta = GET_WHEEL_DELTA_WPARAM(wparam);
        ScrollTo(hwnd, info.nPos - delta * 3 * Scale(kRow) / WHEEL_DELTA);
        return 0;
      }
    }
    return DefWindowProcW(hwnd, message, wparam, lparam);
  }

 private:
  // The scroll bar's range: the page's controls' lowest edge (the bar hides
  // while they fit).
  static void SetUpScroll(HWND page) {
    RECT client;
    GetClientRect(page, &client);
    int bottom = 0;
    for (HWND child = GetWindow(page, GW_CHILD); child; child = GetWindow(child, GW_HWNDNEXT)) {
      if (!(GetWindowLongPtrW(child, GWL_STYLE) & WS_VISIBLE)) {
        continue;
      }
      RECT rect;
      GetWindowRect(child, &rect);
      MapWindowPoints(nullptr, page, reinterpret_cast<POINT*>(&rect), 2);
      // A drop-down list's window is its open height; its box is ~23 high.
      wchar_t name[32];
      GetClassNameW(child, name, 32);
      if (lstrcmpiW(name, WC_COMBOBOXW) == 0) {
        rect.bottom = rect.top + Scale(23);
      }
      bottom = std::max(bottom, int(rect.bottom));
    }
    SCROLLINFO info = {sizeof(info), SIF_RANGE | SIF_PAGE | SIF_POS};
    info.nMin = 0;
    info.nMax = bottom + Scale(kMargin);
    info.nPage = UINT(client.bottom);
    info.nPos = 0;
    SetScrollInfo(page, SB_VERT, &info, TRUE);
  }

  // Scrolls the page's controls to `position` (clamped to the range).
  static void ScrollTo(HWND page, int position) {
    SCROLLINFO info = {sizeof(info), SIF_ALL};
    GetScrollInfo(page, SB_VERT, &info);
    const int last = std::max(0, info.nMax - int(info.nPage) + 1);
    position = std::clamp(position, 0, last);
    const int dy = info.nPos - position;
    if (dy == 0) {
      return;
    }
    info.fMask = SIF_POS;
    info.nPos = position;
    SetScrollInfo(page, SB_VERT, &info, TRUE);
    ScrollWindowEx(page, 0, dy, nullptr, nullptr, nullptr, nullptr,
                   SW_SCROLLCHILDREN | SW_INVALIDATE | SW_ERASE);
  }

  void ShowPage(int index) {
    for (int i = 0; i < kPages; i++) {
      ShowWindow(pages_[i], index >= 0 && size_t(index) < tab_pages_.size() && i == tab_pages_[index]
                                ? SW_SHOW : SW_HIDE);
    }
  }

  // A tab at `index` for a page (its number in pages_).
  void AddTab(int index, const wchar_t* name, int page) {
    TCITEMW item = {};
    item.mask = TCIF_TEXT;
    item.pszText = const_cast<wchar_t*>(name);
    SendMessageW(tab_, TCM_INSERTITEMW, index, reinterpret_cast<LPARAM>(&item));
    tab_pages_.insert(tab_pages_.begin() + index, page);
  }

  int NextId() { return next_id_++; }

  void OnCommand(int id, int code) {
    if (auto it = handlers_.find(id); it != handlers_.end()) {
      it->second(code);
    }
  }

  std::string GetString(const char* table, const char* key, const char* fallback) const {
    return config_.Get(table, key).value_or(fallback);
  }
  bool GetBool(const char* key, bool fallback) const {
    const auto value = config_.Get("", key);
    return value ? *value == "true" : fallback;
  }
  int GetInt(const char* key, int fallback) const {
    const auto value = config_.Get("", key);
    if (!value) {
      return fallback;
    }
    try {
      return std::stoi(*value);
    } catch (...) {
      return fallback;
    }
  }

  // A group box behind the controls in its rectangle.
  HWND Group(HWND page, const wchar_t* title, int x, int y, int width, int height) {
    HWND box = Make(L"BUTTON", title, BS_GROUPBOX | WS_CLIPSIBLINGS, x, y, width, height, page);
    SetWindowPos(box, HWND_BOTTOM, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE);
    return box;
  }

  HWND Label(HWND page, const char* text, int x, int y, int width = 130) {
    return Make(L"STATIC", Widen(text), SS_LEFT, x, y + 4, width, 20, page);
  }

  HWND Check(HWND page, const char* key, const char* text, bool fallback, int x, int y) {
    HWND box = Make(L"BUTTON", Widen(text), BS_AUTOCHECKBOX | WS_TABSTOP, x, y, 300, 22, page,
                    NextId());
    SendMessageW(box, BM_SETCHECK, GetBool(key, fallback) ? BST_CHECKED : BST_UNCHECKED, 0);
    saves_.push_back([this, key, box] {
      config_.SetBool("", key, SendMessageW(box, BM_GETCHECK, 0, 0) == BST_CHECKED);
    });
    return box;
  }

  // A box for a top-level string of plain ASCII; spaces around it aren't kept.
  void Text(HWND page, const TextSpec& spec, int x, int y) {
    Label(page, spec.label, x + 12, y);
    HWND edit = Make(L"EDIT", Widen(GetString("", spec.key, "")), ES_AUTOHSCROLL | WS_TABSTOP,
                     x + 150, y, 260, 23, page, NextId(), WS_EX_CLIENTEDGE);
    SendMessageW(edit, EM_LIMITTEXT, WPARAM(spec.most), 0);
    // Gray, in the box while it's empty.
    SendMessageW(edit, EM_SETCUEBANNER, FALSE, reinterpret_cast<LPARAM>(Widen(spec.hint).c_str()));
    const auto typed = [edit] {
      std::wstring text(size_t(GetWindowTextLengthW(edit)) + 1, L'\0');
      text.resize(size_t(GetWindowTextW(edit, text.data(), int(text.size()))));
      return text;
    };
    handlers_[GetDlgCtrlID(edit)] = [edit, typed](int code) {
      if (code != EN_CHANGE) {
        return;
      }
      std::wstring text = typed();
      if (std::erase_if(text, [](wchar_t c) { return c < L' ' || c > L'~'; }) != 0) {
        DWORD caret = 0;
        SendMessageW(edit, EM_GETSEL, 0, reinterpret_cast<LPARAM>(&caret));
        SetWindowTextW(edit, text.c_str());
        SendMessageW(edit, EM_SETSEL, caret ? caret - 1 : 0, caret ? caret - 1 : 0);
      }
    };
    saves_.push_back([this, key = spec.key, typed] {
      const std::wstring text = typed();
      const size_t from = text.find_first_not_of(L' ');
      std::string value;
      if (from != std::wstring::npos) {
        for (const wchar_t c : text.substr(from, text.find_last_not_of(L' ') - from + 1)) {
          value += char(c);
        }
      }
      config_.SetString("", key, value);
    });
  }

  HWND Combo(HWND page, int x, int y, int width) {
    return Make(WC_COMBOBOXW, L"", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, x, y, width, 200,
                page, NextId());
  }

  // Returns the list; its items are `choices` in order, then the current
  // value if the list doesn't have it.
  HWND Choice(HWND page, const char* key, const char* fallback,
              std::span<const ChoiceSpec> choices, int x, int y, int width = 200) {
    HWND box = Combo(page, x, y, width);
    // The values, by item; one the list doesn't have stays as it is.
    auto values = std::make_shared<std::vector<std::string>>();
    const std::string current = GetString("", key, fallback);
    int selected = -1;
    for (const ChoiceSpec& choice : choices) {
      SendMessageW(box, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(Widen(choice.label).c_str()));
      if (current == choice.value) {
        selected = int(values->size());
      }
      values->push_back(choice.value);
    }
    if (selected < 0) {
      SendMessageW(box, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(Widen(current).c_str()));
      selected = int(values->size());
      values->push_back(current);
    }
    SendMessageW(box, CB_SETCURSEL, selected, 0);
    saves_.push_back([this, key, box, values] {
      const LRESULT index = SendMessageW(box, CB_GETCURSEL, 0, 0);
      if (index >= 0 && size_t(index) < values->size()) {
        config_.SetString("", key, (*values)[size_t(index)]);
      }
    });
    return box;
  }

  // A number box: an edit with arrows. Returns the arrows (UDM_GETPOS32).
  HWND Number(HWND page, int x, int y, int width, int low, int high, int value) {
    HWND edit = Make(L"EDIT", L"", ES_NUMBER | ES_LEFT | WS_TABSTOP, x, y, width, 23, page,
                     NextId(), WS_EX_CLIENTEDGE);
    HWND arrows = Make(UPDOWN_CLASSW, L"",
                       UDS_SETBUDDYINT | UDS_ALIGNRIGHT | UDS_ARROWKEYS | UDS_NOTHOUSANDS, 0, 0,
                       0, 0, page, NextId());
    SendMessageW(arrows, UDM_SETBUDDY, reinterpret_cast<WPARAM>(edit), 0);
    SendMessageW(arrows, UDM_SETRANGE32, low, high);
    SendMessageW(arrows, UDM_SETPOS32, 0, value);
    return arrows;
  }

  static int NumberValue(HWND arrows) {
    return int(SendMessageW(arrows, UDM_GETPOS32, 0, 0));
  }

  // The wheel scrolls the page, not the slider last touched.
  static LRESULT CALLBACK SliderProc(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam,
                                     UINT_PTR, DWORD_PTR) {
    if (message == WM_MOUSEWHEEL) {
      return SendMessageW(GetParent(hwnd), message, wparam, lparam);
    }
    return DefSubclassProc(hwnd, message, wparam, lparam);
  }

  // A slider for a top-level whole number, its value beside it; its controls.
  std::vector<HWND> AddSlider(HWND page, const SliderSpec& spec, int x, int y) {
    HWND label = Label(page, spec.label, x + 12, y, 190);
    HWND slider = Make(TRACKBAR_CLASSW, L"", TBS_HORZ | TBS_NOTICKS | WS_TABSTOP, x + 206, y, 340, 24,
                       page, NextId());
    HWND number = Make(L"STATIC", L"", SS_RIGHT, x + 552, y + 4, 60, 20, page);
    SetWindowSubclass(slider, SliderProc, 0, 0);
    // In steps, so a drag lands on round numbers. A value of the file's between or past
    // them stays unless the slider is moved.
    SendMessageW(slider, TBM_SETRANGEMIN, FALSE, spec.least / spec.step);
    SendMessageW(slider, TBM_SETRANGEMAX, FALSE, spec.most / spec.step);
    SendMessageW(slider, TBM_SETPAGESIZE, 0, 1);
    auto value = std::make_shared<int>(GetInt(spec.key, spec.fallback));
    auto last = std::make_shared<int>(0);  // where the slider was
    const auto set = [slider, number, value, last, spec](int to) {
      *value = to;
      SendMessageW(slider, TBM_SETPOS, TRUE,
                   spec.most_is_all && to <= 0 ? spec.most / spec.step : to / spec.step);
      *last = int(SendMessageW(slider, TBM_GETPOS, 0, 0));
      SetWindowTextW(number, spec.most_is_all && to <= 0
                                 ? L"All" : (std::to_wstring(to) + Widen(spec.unit)).c_str());
    };
    set(*value);
    handlers_[GetDlgCtrlID(slider)] = [slider, last, set, spec](int) {
      const int at = int(SendMessageW(slider, TBM_GETPOS, 0, 0));
      if (at != *last) {
        set(spec.most_is_all && at * spec.step >= spec.most ? 0 : at * spec.step);
      }
    };
    resets_.push_back([set, fallback = spec.fallback] { set(fallback); });
    saves_.push_back([this, key = spec.key, value] { config_.SetInt("", key, *value); });
    return {label, slider, number};
  }

#if defined(ITC_ENHANCED_RENDERING)
  // Whether a list made from `choices` has the one with this value picked.
  static bool Picked(HWND box, std::span<const ChoiceSpec> choices, std::string_view value) {
    const LRESULT index = SendMessageW(box, CB_GETCURSEL, 0, 0);
    return index >= 0 && size_t(index) < choices.size() && choices[size_t(index)].value == value;
  }

  void AddRayCheck(HWND page, const CheckSpec& spec, bool fallback, int x, int y) {
    HWND box = Check(page, spec.key, spec.label, fallback, x + 206, y);
    resets_.push_back([box, fallback] {
      SendMessageW(box, BM_SETCHECK, fallback ? BST_CHECKED : BST_UNCHECKED, 0);
    });
  }

  static bool Among(const std::vector<HWND>& controls, HWND one) {
    return std::find(controls.begin(), controls.end(), one) != controls.end();
  }

  void RayTracingPage(HWND page) {
    const int x = kMargin, width = kClientWidth - 4 * kMargin - 4;
    int y = kMargin;
    Group(page, L"Upscaling", x, y, width, 3 * kRow + 28);
    y += 22;
    Label(page, "Upscaler", x + 12, y);
    upscaler_ = Choice(page, "upscaler", "off", kUpscalerChoices, x + 206, y, 260);
    y += kRow;
    Label(page, "Quality", x + 12, y);
    upscaler_quality_ = Choice(page, "upscaler_quality", "quality", kUpscalerQualityChoices, x + 206, y, 260);
    y += kRow;
    AddSlider(page, kSharpnessSlider, x, y);
    handlers_[GetDlgCtrlID(upscaler_)] = [this](int code) {
      if (code == CBN_SELCHANGE) {
        ShowForRenderer();
      }
    };
    resets_.push_back([this] {
      const auto pick = [](HWND box, std::span<const ChoiceSpec> choices, std::string_view value) {
        for (size_t i = 0; i < choices.size(); i++) {
          if (choices[i].value == value) {
            SendMessageW(box, CB_SETCURSEL, i, 0);
          }
        }
      };
      pick(upscaler_, kUpscalerChoices, "off");
      pick(upscaler_quality_, kUpscalerQualityChoices, "quality");
      ShowForRenderer();
    });
    y += kRow + 20;
    upscaling_only_.clear();
    for (HWND child = GetWindow(page, GW_CHILD); child; child = GetWindow(child, GW_HWNDNEXT)) {
      upscaling_only_.push_back(child);
    }
    // (Two in one place: the ray tracing's has two rows more.)
    Group(page, L"Tweaks", x, y, width, kRow + 28);
    HWND ray_tweaks = Group(page, L"Tweaks", x, y, width, 3 * kRow + 28);
    y += 22;
    HWND precise = Check(page, kPreciseCheck.key, kPreciseCheck.label, true, x + 206, y);
    resets_.push_back([precise] { SendMessageW(precise, BM_SETCHECK, BST_CHECKED, 0); });
    upscaling_only_.push_back(precise);
    y += kRow + 20;
    // (Where the rays' group is, which isn't shown with it.)
    int row = y + 22;
    const size_t resets = resets_.size();
    Group(page, L"Ambient occlusion", x, y, width,
          int(1 + std::size(kOcclusionSliders)) * kRow + 28);
    Check(page, "ao", "Enabled", false, x + 206, row);
    for (const SliderSpec& spec : kOcclusionSliders) {
      row += kRow;
      AddSlider(page, spec, x, row);
    }
    row += kRow + 20;
    Group(page, L"Lighting", x, row, width, int(std::size(kLightingChecks) + std::size(kLightingSliders)) * kRow + 28);
    row += 22;
    for (const CheckSpec& spec : kLightingChecks) {
      Check(page, spec.key, spec.label, false, x + 206, row);
      row += kRow;
    }
    for (const SliderSpec& spec : kLightingSliders) {
      AddSlider(page, spec, x, row);
      row += kRow;
    }
    row += 20;
    Group(page, L"Motion blur", x, row, width, kRow + 28);
    row += 22;
    AddSlider(page, kMotionBlurSlider, x, row);
    resets_.resize(resets);  // (the button is the ray tracing's)
    occlusion_only_.clear();
    for (HWND child = GetWindow(page, GW_CHILD); child; child = GetWindow(child, GW_HWNDNEXT)) {
      if (child != ray_tweaks && !Among(upscaling_only_, child)) {
        occlusion_only_.push_back(child);
      }
    }
    AddRayCheck(page, kRateCheck, false, x, y - 20);
    AddSlider(page, kRateSlider, x, y - 20 + kRow);
    y += 2 * kRow;
    Group(page, L"Rays (more: smoother, and slower)", x, y, width,
          int(3 + std::size(kRayCountSliders) + std::size(kRayCheapChecks)) * kRow + 28);
    y += 22;
    AddRayCheck(page, {"rt_denoise", "Denoiser"}, true, x, y);
    y += kRow;
    for (const auto& [key, label] : {std::pair{"rt_car_reflections", "Car reflections"},
                                     std::pair{"rt_wing_mirrors", "Wing mirrors"}}) {
      Label(page, label, x + 12, y);
      HWND box = Choice(page, key, "rt", kCarReflectionChoices, x + 206, y, 260);
      resets_.push_back([box] {
        for (size_t i = 0; i < std::size(kCarReflectionChoices); i++) {
          if (std::string_view(kCarReflectionChoices[i].value) == "rt") {
            SendMessageW(box, CB_SETCURSEL, i, 0);
          }
        }
      });
      y += kRow;
    }
    for (const SliderSpec& spec : kRayCountSliders) {
      AddSlider(page, spec, x, y);
      y += kRow;
    }
    for (const CheckSpec& spec : kRayCheapChecks) {
      AddRayCheck(page, spec, false, x, y);
      y += kRow;
    }
    y += 20;
    Group(page, L"Light", x, y, width,
          int(std::size(kRayLightSliders) + std::size(kRayLookChecks)) * kRow + 28);
    y += 22;
    for (const SliderSpec& spec : kRayLightSliders) {
      AddSlider(page, spec, x, y);
      y += kRow;
    }
    for (const CheckSpec& spec : kRayLookChecks) {
      AddRayCheck(page, spec, false, x, y);
      y += kRow;
    }
    y += 20;
    HWND reset = Make(L"BUTTON", L"Reset to defaults", BS_PUSHBUTTON | WS_TABSTOP, x, y, 150, 28, page,
                      NextId());
    handlers_[GetDlgCtrlID(reset)] = [this](int code) {
      if (code == BN_CLICKED) {
        for (const auto& one : resets_) {
          one();
        }
      }
    };
  }

  // A row of the video page's that's hidden at times: those below it move up.
  struct Row {
    std::vector<HWND> controls;
    int below;  // where the next row starts, in pixels
    bool hidden = false;
  };

  std::function<void(bool)> show_headset_;  // its resolution in the window's place, or not

  // The ray tracing renderer's tab only with it (the upscaling and ambient
  // occlusion with the enhanced one), and
  // what it replaces only without. (What's hidden keeps its value.)
  void ShowForRenderer() {
    const bool on = Picked(renderer_, kRendererChoices, kRayTracingRenderer);
    const bool has_tab = std::find(tab_pages_.begin(), tab_pages_.end(), kRayTracingPage) != tab_pages_.end();
    const bool enhanced = Picked(renderer_, kRendererChoices, kEnhancedRenderer);
    if ((on || enhanced) && !has_tab) {
      AddTab(1, L"Ray tracing", kRayTracingPage);
    } else if (!on && !enhanced && has_tab) {
      SendMessageW(tab_, TCM_DELETEITEM, 1, 0);
      tab_pages_.erase(tab_pages_.begin() + 1);
    }
    if (on || enhanced) {
      TCITEMW item = {};
      item.mask = TCIF_TEXT;
      item.pszText = const_cast<wchar_t*>(enhanced ? L"Enhancements" : L"Ray tracing");
      SendMessageW(tab_, TCM_SETITEMW, 1, reinterpret_cast<LPARAM>(&item));
      HWND page = pages_[kRayTracingPage];
      ScrollTo(page, 0);
      for (HWND child = GetWindow(page, GW_CHILD); child; child = GetWindow(child, GW_HWNDNEXT)) {
        const bool shown = Among(upscaling_only_, child) || on != Among(occlusion_only_, child);
        ShowWindow(child, shown ? SW_SHOW : SW_HIDE);
      }
      SetUpScroll(page);
    }
    // An upscaler smooths edges itself: no anti-aliasing (the first row).
    const bool upscaled = (on || enhanced) && !Picked(upscaler_, kUpscalerChoices, "off");
    EnableWindow(upscaler_quality_, upscaled);
    show_headset_(Picked(renderer_, kRendererChoices, kVrRenderer));
    for (size_t i = 0; i < rows_.size(); i++) {
      rows_[i].hidden = i == 0 ? upscaled : on;
    }
    LayOutVideoPage();
    ShowWindow(motion_blur_, enhanced ? SW_HIDE : SW_SHOW);
    ShowWindow(motion_blur_label_, enhanced ? SW_SHOW : SW_HIDE);
    ShowWindow(motion_blur_mode_, enhanced ? SW_SHOW : SW_HIDE);
    const bool blurred = SendMessageW(motion_blur_, BM_GETCHECK, 0, 0) == BST_CHECKED;
    SendMessageW(motion_blur_mode_, CB_SETCURSEL, blurred ? motion_blur_style_ : 0, 0);
  }

  void LayOutVideoPage() {
    HWND page = pages_[0];
    SCROLLINFO info = {sizeof(info), SIF_POS};
    GetScrollInfo(page, SB_VERT, &info);
    ScrollTo(page, 0);
    if (video_places_.empty()) {
      for (HWND child = GetWindow(page, GW_CHILD); child; child = GetWindow(child, GW_HWNDNEXT)) {
        RECT rect;
        GetWindowRect(child, &rect);
        MapWindowPoints(nullptr, page, reinterpret_cast<POINT*>(&rect), 2);
        video_places_.push_back({child, rect});
      }
    }
    for (const auto& [control, rect] : video_places_) {
      int above = 0, inside = 0;
      for (const Row& row : rows_) {
        if (row.hidden) {
          (rect.top >= row.below ? above : inside)++;
        }
      }
      wchar_t name[32];
      GetClassNameW(control, name, 32);
      const bool group = lstrcmpiW(name, L"Button") == 0 &&
                         (GetWindowLongPtrW(control, GWL_STYLE) & BS_TYPEMASK) == BS_GROUPBOX &&
                         !rows_.empty() && rect.bottom >= rows_.back().below;  // the rows' own
      SetWindowPos(control, nullptr, rect.left, rect.top - above * Scale(kRow), rect.right - rect.left,
                   rect.bottom - rect.top - inside * Scale(kRow),
                   SWP_NOZORDER | SWP_NOACTIVATE | (group ? 0 : SWP_NOSIZE));
    }
    for (const Row& row : rows_) {
      for (HWND control : row.controls) {
        ShowWindow(control, row.hidden ? SW_HIDE : SW_SHOW);
      }
    }
    SetUpScroll(page);
    ScrollTo(page, info.nPos);
    InvalidateRect(page, nullptr, TRUE);
  }
#endif

  // Marks a row of the video page's (at `y`) as one the ray tracing renderer hides; the first
  // is the anti-aliasing's.
  void HiddenWithRays([[maybe_unused]] std::vector<HWND> controls, [[maybe_unused]] int y) {
#if defined(ITC_ENHANCED_RENDERING)
    rows_.push_back({std::move(controls), Scale(y + kRow)});
#endif
  }

  void VideoPage(HWND page) {
    const int x = kMargin, width = kClientWidth - 4 * kMargin - 4;
    const int field = x + 150;  // the fields' column
    int y = kMargin;

    // Display.
    Group(page, L"Display", x, y, width, 8 * kRow + 28);
    y += 22;
    [[maybe_unused]] HWND resolution_label = Label(page, "Resolution", x + 12, y);
#if defined(ITC_ENHANCED_RENDERING)
    const size_t resets = resets_.size();
    const std::vector<HWND> headset = AddSlider(page, kHeadsetScaleSlider, x, y);
    resets_.resize(resets);  // (the button is the ray tracing's)
#endif
    HWND resolution = Combo(page, field, y, 200);
    for (const Resolution& r : kResolutions) {
      SendMessageW(resolution, CB_ADDSTRING, 0,
                   reinterpret_cast<LPARAM>(
                       (std::to_wstring(r.width) + L"x" + std::to_wstring(r.height)).c_str()));
    }
    SendMessageW(resolution, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Custom"));
    const int custom_index = int(std::size(kResolutions));
    // An older itc.toml's 0 and 0 (the game's 1280x720 window, but the
    // screen's resolution in fullscreen) shows, and is saved, as 1280x720.
    int width_value = GetInt("width", 0), height_value = GetInt("height", 0);
    if (width_value == 0 && height_value == 0) {
      width_value = kResolutions[0].width;
      height_value = kResolutions[0].height;
    }
    int index = custom_index;
    for (int i = 0; i < int(std::size(kResolutions)); i++) {
      if (width_value == kResolutions[i].width && height_value == kResolutions[i].height) {
        index = i;
      }
    }
    SendMessageW(resolution, CB_SETCURSEL, index, 0);
    y += kRow;
    HWND width_box = Number(page, field, y, 80, 0, 16384, width_value);
    HWND x_label = Make(L"STATIC", L"x", SS_CENTER, field + 82, y + 4, 16, 20, page);
    HWND height_box = Number(page, field + 100, y, 80, 0, 16384, height_value);
    const auto show_custom = [=](bool show) {
      const int command = show ? SW_SHOW : SW_HIDE;
      for (HWND arrows : {width_box, height_box}) {
        ShowWindow(arrows, command);
        ShowWindow(reinterpret_cast<HWND>(SendMessageW(arrows, UDM_GETBUDDY, 0, 0)), command);
      }
      ShowWindow(x_label, command);
    };
    show_custom(index == custom_index);
#if defined(ITC_ENHANCED_RENDERING)
    HWND interior = Check(page, kFullInteriorCheck.key, kFullInteriorCheck.label, false, field, y);
    // (Narrower, for the next beside it.)
    SetWindowPos(interior, nullptr, 0, 0, Scale(145), Scale(22),
                 SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    HWND wheel = Check(page, kSteeringWheelCheck.key, kSteeringWheelCheck.label, true, field + 150, y);
    // With the VR renderer the headset's in its place (the window's stays as it was).
    show_headset_ = [=](bool on) {
      for (HWND control : headset) {
        ShowWindow(control, on ? SW_SHOW : SW_HIDE);
      }
      ShowWindow(interior, on ? SW_SHOW : SW_HIDE);
      ShowWindow(wheel, on ? SW_SHOW : SW_HIDE);
      ShowWindow(resolution_label, on ? SW_HIDE : SW_SHOW);
      ShowWindow(resolution, on ? SW_HIDE : SW_SHOW);
      show_custom(!on && SendMessageW(resolution, CB_GETCURSEL, 0, 0) == custom_index);
    };
#endif
    handlers_[GetDlgCtrlID(resolution)] = [=](int code) {
      if (code != CBN_SELCHANGE) {
        return;
      }
      const int i = int(SendMessageW(resolution, CB_GETCURSEL, 0, 0));
      show_custom(i == custom_index);
      if (i != custom_index) {
        SendMessageW(width_box, UDM_SETPOS32, 0, kResolutions[i].width);
        SendMessageW(height_box, UDM_SETPOS32, 0, kResolutions[i].height);
      }
    };
    saves_.push_back([this, width_box, height_box] {
      config_.SetInt("", "width", NumberValue(width_box));
      config_.SetInt("", "height", NumberValue(height_box));
    });
    y += kRow;
    Check(page, "fullscreen", "Fullscreen", false, field, y);
    y += kRow;
    // exclusive_fullscreen as a list.
    Label(page, "Fullscreen mode", x + 12, y);
    HWND fullscreen_mode = Combo(page, field, y, 200);
    SendMessageW(fullscreen_mode, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Borderless"));
    SendMessageW(fullscreen_mode, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Exclusive"));
    SendMessageW(fullscreen_mode, CB_SETCURSEL, GetBool("exclusive_fullscreen", false) ? 1 : 0,
                 0);
    saves_.push_back([this, fullscreen_mode] {
      config_.SetBool("", "exclusive_fullscreen",
                      SendMessageW(fullscreen_mode, CB_GETCURSEL, 0, 0) == 1);
    });
    y += kRow;
    Check(page, "fill_screen", "Unlock aspect ratio", true, field, y);
    y += kRow;
    Label(page, "Race HUD", x + 12, y);
    Choice(page, "hud_position", "edges", kHudPositionChoices, field, y);
    y += kRow;
    Check(page, "capture_mouse", "Capture mouse", false, field, y);
    y += kRow;
    Check(page, "vsync", "Vsync", false, field, y);
    y += kRow + 20;

    // Frame rate.
    // Unlock FPS is delta time (the race simulation stepped every frame);
    // without it races run at the game's 30 Hz whatever the cap, so the cap
    // is greyed out.
    Group(page, L"Frame rate", x, y, width, 2 * kRow + 28);
    y += 22;
    HWND unlock = Check(page, "delta_time", "Unlock FPS", false, field, y);
    y += kRow;
    Label(page, "Frame rate cap", x + 12, y);
    HWND max_fps = Number(page, field, y, 80, 0, 1000, GetInt("max_fps", 144));
    HWND unlimited = Make(L"STATIC", L"0: unlimited", SS_LEFT, field + 90, y + 4, 120, 20, page);
    saves_.push_back([this, max_fps] { config_.SetInt("", "max_fps", NumberValue(max_fps)); });
    const auto enable_cap = [unlock, max_fps, unlimited] {
      const BOOL on = SendMessageW(unlock, BM_GETCHECK, 0, 0) == BST_CHECKED;
      EnableWindow(max_fps, on);  // the arrows, and their edit box
      EnableWindow(reinterpret_cast<HWND>(SendMessageW(max_fps, UDM_GETBUDDY, 0, 0)), on);
      EnableWindow(unlimited, on);
    };
    enable_cap();
    handlers_[GetDlgCtrlID(unlock)] = [enable_cap](int code) {
      if (code == BN_CLICKED) {
        enable_cap();
      }
    };
    y += kRow + 20;

    // Picture.
#if defined(ITC_WIN_X86)
    Group(page, L"Picture", x, y, width, 17 * kRow + 28);  // no D3D11 row
#else
    Group(page, L"Picture", x, y, width, 18 * kRow + 28);
#endif
    y += 22;
    Label(page, "Renderer", x + 12, y);
    HWND renderer = Choice(page, "renderer", kDefaultRenderer, kRendererChoices, field, y);
#if defined(ITC_ENHANCED_RENDERING)
    renderer_ = renderer;
#endif
    y += kRow;
#if !defined(ITC_WIN_X86)
    // D3D11's submit thread (d3d11_submit_thread), greyed out on Vulkan.
    HWND threaded = Check(page, "d3d11_submit_thread", "D3D11 Threaded Rendering", true, field, y);
    const auto enable_threaded = [renderer, threaded] {
      const LRESULT index = SendMessageW(renderer, CB_GETCURSEL, 0, 0);
      EnableWindow(threaded, index >= 0 && size_t(index) < std::size(kRendererChoices) &&
                                 std::string_view(kRendererChoices[index].value) == "d3d11");
    };
    enable_threaded();
    handlers_[GetDlgCtrlID(renderer)] = [=, this](int code) {
      if (code == CBN_SELCHANGE) {
        enable_threaded();
#if defined(ITC_ENHANCED_RENDERING)
        ShowForRenderer();
#endif
      }
    };
    y += kRow;
#endif
    HiddenWithRays({Label(page, "Anti-aliasing", x + 12, y),
                    Choice(page, "msaa", "game", kMsaaChoices, field, y)}, y);
    y += kRow;
    Label(page, "Texture filtering", x + 12, y);
    Choice(page, "texture_filtering", "16x", kTextureFilteringChoices, field, y);
    y += kRow;
    Label(page, "Texture quality", x + 12, y);
    Choice(page, "texture_quality", "high", kTextureQualityChoices, field, y);
    y += kRow;
    Label(page, "Xbox 360 gamma", x + 12, y);
    Choice(page, "xbox_gamma", "off", kGammaChoices, field, y);
    y += kRow;
    [[maybe_unused]] HWND motion_blur = Check(page, "motion_blur", "Motion blur", true, field, y);
#if defined(ITC_ENHANCED_RENDERING)
    // With the enhanced renderer a list in its place, which sets it and the style.
    motion_blur_ = motion_blur;
    motion_blur_style_ = GetString("", "motion_blur_style", "original") == "per_object" ? 2 : 1;
    motion_blur_label_ = Label(page, "Motion blur", x + 12, y);
    motion_blur_mode_ = Combo(page, field, y, 200);
    for (const ChoiceSpec& mode : kMotionBlurModes) {
      SendMessageW(motion_blur_mode_, CB_ADDSTRING, 0,
                   reinterpret_cast<LPARAM>(Widen(mode.label).c_str()));
    }
    handlers_[GetDlgCtrlID(motion_blur_mode_)] = [this](int code) {
      if (code == CBN_SELCHANGE) {
        const int mode = int(SendMessageW(motion_blur_mode_, CB_GETCURSEL, 0, 0));
        SendMessageW(motion_blur_, BM_SETCHECK, mode > 0 ? BST_CHECKED : BST_UNCHECKED, 0);
        if (mode > 0) {
          motion_blur_style_ = mode;
        }
      }
    };
    saves_.push_back([this] {
      config_.SetString("", "motion_blur_style", kMotionBlurModes[motion_blur_style_].value);
    });
#endif
    y += kRow;
    Check(page, "light_trails", "Light trails", true, field, y);
    y += kRow;
    Check(page, "car_light_trails", "Car light trails", true, field, y);
    y += kRow;
    HiddenWithRays({Check(page, "light_bloom", "Light bloom", true, field, y)}, y);
    y += kRow;
    Check(page, "hdr", "HDR", true, field, y);
    y += kRow;
    Check(page, "car_reflections", "Car reflections", true, field, y);
    y += kRow;
    Check(page, "hud_mirror", "Rear-view mirror", true, field, y);
    y += kRow;
    HiddenWithRays({Label(page, "Reflection rate", x + 12, y),
                    Choice(page, "reflection_rate", "full", kReflectionRateChoices, field, y)}, y);
    y += kRow;
    HiddenWithRays({Label(page, "Shadow resolution", x + 12, y),
                    Choice(page, "shadow_resolution", "default", kShadowResolutionChoices, field, y)}, y);
    y += kRow;
    Label(page, "Reflection resolution", x + 12, y, 136);
    Choice(page, "reflection_resolution", "default", kTargetResolutionChoices, field, y);
    y += kRow;
    Label(page, "HUD and menu filter", x + 12, y);
    Choice(page, "ui_sprite_filter", "bilinear", kUiSpriteFilterChoices, field, y);
    y += kRow;
    Check(page, "filter_ui_sprites", "Filter all HUD and menu elements", true, field, y);
  }

  void GameOptionsPage(HWND page) {
    const int x = kMargin, width = kClientWidth - 4 * kMargin - 4;
    int y = kMargin;
    Group(page, L"Game tweaks", x, y, width, 6 * kRow + 28);
    y += 22;
    Check(page, "smooth_chase_camera", "Smooth chase camera", false, x + 150, y);
    y += kRow;
    Check(page, "apply_saved_volumes", "Fix game volume loading", false, x + 150, y);
    y += kRow;
    Check(page, "still_parked_rims", "Fix parked cars' blurred wheels", false, x + 150, y);
    y += kRow;
    Check(page, "replay_filters", "Replay color filters", true, x + 150, y);
    y += kRow;
    const size_t resets = resets_.size();
    AddSlider(page, kSceneryDistanceSlider, x, y);
    resets_.resize(resets);  // (the button is the ray tracing's)
    y += kRow;
    Label(page, "Log level", x + 12, y);
    Choice(page, "log_level", "off", kLogLevelChoices, x + 150, y);
    y += kRow + 20;
    Group(page, L"Loading", x, y, width, kRow + 28);
    y += 22;
    Check(page, "asset_cache", kAssetCacheLabel, false, x + 150, y);
  }

  void MultiplayerPage(HWND page) {
    const int x = kMargin, width = kClientWidth - 4 * kMargin - 4;
    int y = kMargin;
    Group(page, L"Multiplayer", x, y, width, 3 * kRow + 28);
    y += 22;
    Text(page, kServerText, x, y);
    y += kRow;
    Text(page, kPlayerNameText, x, y);
    y += kRow;
    Label(page, "Flag", x + 12, y);
    Choice(page, "player_flag", "", kPlayerFlagChoices, x + 150, y);
  }

#if defined(ITC_MODDING_ENABLED)
  // The mods (mod_list.h): the list's order is the load order.
  void ModsPage(HWND page) {
    const int x = kMargin, width = kClientWidth - 4 * kMargin - 4;
    int y = kMargin;
    HWND enable = Check(page, "enable_mods", "Enable mods", false, x, y);
    y += kRow;
    const int list_height = 326;
    HWND list = Make(WC_LISTVIEWW, L"", LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS |
                         LVS_NOSORTHEADER | WS_TABSTOP,
                     x, y, width, list_height, page, NextId(), WS_EX_CLIENTEDGE);
    SendMessageW(list, LVM_SETEXTENDEDLISTVIEWSTYLE, 0, LVS_EX_CHECKBOXES | LVS_EX_FULLROWSELECT);
    const std::pair<const wchar_t*, int> columns[] = {
        {L"Load order", 80}, {L"Mod", 220}, {L"Version", 60}, {L"Author", 110}, {L"File", 190}};
    mods_list_ = list;
    for (int i = 0; i < int(std::size(columns)); i++) {
      LVCOLUMNW column = {};
      column.mask = LVCF_TEXT | LVCF_WIDTH;
      column.pszText = const_cast<wchar_t*>(columns[i].first);
      column.cx = Scale(columns[i].second);
      SendMessageW(list, LVM_INSERTCOLUMNW, i, reinterpret_cast<LPARAM>(&column));
    }
    y += list_height + 6;
    HWND details = Make(L"STATIC", L"", SS_LEFT | SS_NOPREFIX, x, y, width, 52, page);
    y += 58;
    const auto button = [&](const wchar_t* text, int at, int wide) {
      return Make(L"BUTTON", text, BS_PUSHBUTTON | WS_TABSTOP, at, y, wide, 28, page, NextId());
    };
    HWND up = button(L"Move up", x, 100);
    HWND down = button(L"Move down", x + 106, 100);
    HWND refresh = button(L"Refresh", x + width - 256, 100);
    HWND open = button(L"Open mods folder", x + width - 150, 150);

    // While the rows are put in, their changes aren't the player's.
    auto filling = std::make_shared<bool>(false);
    const auto selected = [list] {
      return int(SendMessageW(list, LVM_GETNEXTITEM, WPARAM(-1), LVNI_SELECTED));
    };
    const auto show = [=, this] {
      const int row = selected(), count = int(mods_.size());
      const bool on = SendMessageW(enable, BM_GETCHECK, 0, 0) == BST_CHECKED;
      EnableWindow(list, on);
      EnableWindow(up, on && row > 0);
      EnableWindow(down, on && row >= 0 && row < count - 1);
      const std::wstring text = row >= 0 && row < count ? Widen(ModDetails(mods_[size_t(row)]))
                                                        : count ? L"" : Widen(kModsNone);
      // (Set only when it changes, or it flickers.)
      wchar_t now[1024];
      GetWindowTextW(details, now, int(std::size(now)));
      if (text != now) {
        SetWindowTextW(details, text.c_str());
      }
    };
    const auto fill = [=, this](int row) {
      *filling = true;
      SendMessageW(list, LVM_DELETEALLITEMS, 0, 0);
      for (int i = 0; i < int(mods_.size()); i++) {
        const ModEntry& mod = mods_[size_t(i)];
        const std::wstring texts[] = {std::to_wstring(i + 1),
                                      Widen(mod.title) + (mod.missing        ? L" (missing)"
                                                          : mod.unknown_game ? L" (unknown game)"
                                                                             : L""),
                                      Widen(mod.version), Widen(mod.author), Widen(ModFile(mod))};
        for (int k = 0; k < int(std::size(texts)); k++) {
          LVITEMW item = {};
          item.mask = LVIF_TEXT;
          item.iItem = i;
          item.iSubItem = k;
          item.pszText = const_cast<wchar_t*>(texts[k].c_str());
          SendMessageW(list, k ? LVM_SETITEMW : LVM_INSERTITEMW, 0, reinterpret_cast<LPARAM>(&item));
        }
        LVITEMW state = {};
        state.stateMask = LVIS_STATEIMAGEMASK | LVIS_SELECTED | LVIS_FOCUSED;
        state.state = INDEXTOSTATEIMAGEMASK(mod.enabled ? 2 : 1) |
                      (i == row ? LVIS_SELECTED | LVIS_FOCUSED : 0);
        SendMessageW(list, LVM_SETITEMSTATE, WPARAM(i), reinterpret_cast<LPARAM>(&state));
      }
      if (row >= 0) {
        SendMessageW(list, LVM_ENSUREVISIBLE, WPARAM(row), FALSE);
      }
      *filling = false;
      show();
    };
    handlers_[GetDlgCtrlID(list)] = [=, this](int) {
      if (*filling) {
        return;
      }
      for (size_t i = 0; i < mods_.size(); i++) {
        const LRESULT state = SendMessageW(list, LVM_GETITEMSTATE, i, LVIS_STATEIMAGEMASK);
        mods_[i].enabled = (state & LVIS_STATEIMAGEMASK) == INDEXTOSTATEIMAGEMASK(2);
      }
      show();
    };
    handlers_[GetDlgCtrlID(enable)] = [show](int code) {
      if (code == BN_CLICKED) {
        show();
      }
    };
    const auto move = [=, this](int by) {
      const int row = selected(), to = row + by;
      if (row >= 0 && to >= 0 && to < int(mods_.size())) {
        std::swap(mods_[size_t(row)], mods_[size_t(to)]);
        fill(to);
      }
    };
    handlers_[GetDlgCtrlID(up)] = [move](int code) {
      if (code == BN_CLICKED) {
        move(-1);
      }
    };
    handlers_[GetDlgCtrlID(down)] = [move](int code) {
      if (code == BN_CLICKED) {
        move(1);
      }
    };
    handlers_[GetDlgCtrlID(refresh)] = [=, this](int code) {
      if (code == BN_CLICKED) {
        const int row = selected();
        const std::string name = row >= 0 ? mods_[size_t(row)].name : "";
        mods_ = ListMods(folder_, ModsSetting(mods_));
        int at = mods_.empty() ? -1 : 0;
        for (size_t i = 0; i < mods_.size(); i++) {
          if (mods_[i].name == name) {
            at = int(i);
          }
        }
        fill(at);
      }
    };
    handlers_[GetDlgCtrlID(open)] = [this](int code) {
      if (code == BN_CLICKED) {
        ShellExecuteW(hwnd_, L"open", ModsFolder(folder_).wstring().c_str(), nullptr, nullptr,
                      SW_SHOWNORMAL);
      }
    };
    mods_ = ListMods(folder_, GetString("", "mods", ""));
    fill(mods_.empty() ? -1 : 0);
    saves_.push_back([this] { config_.SetString("", "mods", ModsSetting(mods_)); });
  }
#endif

  void InputPage(HWND page) {
    const int x = kMargin, width = kClientWidth - 4 * kMargin - 4;
    int y = kMargin;
    Group(page, L"Player 1", x, y, width, kRow + 28);
    y += 22;
    Label(page, "Controls", x + 12, y);
    Choice(page, "input_type", "gamepad", kInputChoices, x + 150, y);
  }

  // A group of bindings; returns the y below it.
  int BindingGroup(HWND page, const wchar_t* title, const char* table,
                   std::span<const BindingSpec> specs, bool with_modifiers, int x, int y) {
    const int label_width = 120, button_width = 95;
    const int width = 12 + label_width + kSlots * (button_width + 6) + 6;
    Group(page, title, x, y, width, int(specs.size()) * kRow + 28);
    y += 22;
    for (const BindingSpec& spec : specs) {
      // The keys, the slots' and any the file lists beyond them.
      auto keys = std::make_shared<std::vector<std::string>>(
          SplitKeys(GetString(table, spec.key, spec.keys)));
      if (keys->size() < size_t(kSlots)) {
        keys->resize(kSlots);
      }
      Label(page, spec.label, x + 12, y, label_width);
      for (int slot = 0; slot < kSlots; slot++) {
        const std::string& key = (*keys)[size_t(slot)];
        HWND button = Make(L"BUTTON", key.empty() ? L"(none)" : Widen(key),
                           BS_PUSHBUTTON | WS_TABSTOP,
                           x + 12 + label_width + slot * (button_width + 6), y, button_width, 24,
                           page, NextId());
        const std::string label = spec.label;
        handlers_[GetDlgCtrlID(button)] = [this, button, keys, slot, label,
                                           with_modifiers](int code) {
          if (code != BN_CLICKED) {
            return;
          }
          if (auto key = PromptKey(hwnd_, label, with_modifiers)) {
            (*keys)[size_t(slot)] = *key;
            SetWindowTextW(button, key->empty() ? L"(none)" : Widen(*key).c_str());
          }
        };
      }
      saves_.push_back([this, table, key = spec.key, keys] {
        config_.SetString(table, key, JoinKeys(*keys));
      });
      y += kRow;
    }
    return y + 16;
  }

  void KeybindingPage(HWND page) {
    const int x = kMargin;
    int y = kMargin;
    Make(L"STATIC", L"Click a key, then press the new one.", SS_LEFT, x, y, 400, 20, page);
    y += 26;
    // Two columns: the menus, then the race and the hotkeys.
    BindingGroup(page, L"Menus", "keyboard_menu", kMenuBindings, false, x, y);
    const int right = x + 352;
    const int below = BindingGroup(page, L"Racing", "keyboard_race", kRaceBindings, false, right, y);
    BindingGroup(page, L"Hotkeys", "hotkeys", kHotkeyBindings, true, right, below);
  }

  void SaveAndLaunch() {
    for (const auto& save : saves_) {
      save();
    }
    config_.SetBool("", "first_time_launch", false);
    std::string error;
    if (!config_.Save(folder_ / "itc.toml", &error)) {
      MessageBoxW(hwnd_, (L"The settings weren't saved: " + Widen(error)).c_str(), L"itcconfig",
                  MB_ICONERROR);
      return;
    }
    const std::wstring itc = (folder_ / "itc.exe").wstring();
    std::wstring command = QuoteArgument(itc);
    for (const std::wstring& argument : itc_arguments_) {
      command += L" " + QuoteArgument(argument);
    }
    // Last, so it wins over a --first_time_launch=true passed on from
    // itc.exe's command line (which would bring this window back).
    command += L" --first_time_launch=false";
    STARTUPINFOW startup = {};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION process = {};
    if (!CreateProcessW(itc.c_str(), command.data(), nullptr, nullptr, FALSE, 0, nullptr,
                        folder_.wstring().c_str(), &startup, &process)) {
      MessageBoxW(hwnd_, (L"The settings were saved, but " + itc + L" didn't start.").c_str(),
                  L"itcconfig", MB_ICONERROR);
      return;
    }
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    DestroyWindow(hwnd_);
  }

  std::filesystem::path folder_;
  std::vector<std::wstring> itc_arguments_;
  ConfigFile config_;
  HWND hwnd_ = nullptr;
  HWND tab_ = nullptr;
  std::vector<std::function<void()>> resets_;  // the sliders' and ray tracing page's defaults
  static constexpr int kMultiplayerPage = 4;
#if defined(ITC_ENHANCED_RENDERING)
  static constexpr int kRayTracingPage = 5, kModsPage = 6;
  HWND renderer_ = nullptr, upscaler_ = nullptr, upscaler_quality_ = nullptr;
  HWND motion_blur_ = nullptr;  // and in its place with the enhanced renderer:
  HWND motion_blur_label_ = nullptr, motion_blur_mode_ = nullptr;
  int motion_blur_style_ = 1;  // of kMotionBlurModes
  std::vector<HWND> upscaling_only_;  // the ray tracing page's that the enhanced renderer has too
  std::vector<HWND> occlusion_only_;  // and those that only it has
  std::vector<Row> rows_;
  // The video page's controls where they are with every row shown.
  std::vector<std::pair<HWND, RECT>> video_places_;
#else
  static constexpr int kModsPage = 5;
#endif
#if defined(ITC_MODDING_ENABLED)
  static constexpr int kPages = kModsPage + 1;
  std::vector<ModEntry> mods_;  // the list's rows
#else
  static constexpr int kPages = kModsPage;
#endif
  HWND pages_[kPages] = {};
  std::vector<int> tab_pages_;  // each tab's page
  int next_id_ = 1000;
  // Each control's command handler, by id.
  std::map<int, std::function<void(int)>> handlers_;
  static constexpr int kModsFileColumn = 4;
  HWND mods_list_ = nullptr;
  // Each setting's write into config_, run by SaveAndLaunch.
  std::vector<std::function<void()>> saves_;
};

void RegisterClasses() {
  WNDCLASSEXW window = {};
  window.cbSize = sizeof(window);
  window.lpfnWndProc = Window::WindowProc;
  window.hInstance = g_instance;
  window.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512))  /* IDC_ARROW */;
  window.hIcon = LoadIconW(nullptr, MAKEINTRESOURCEW(32512))  /* IDI_APPLICATION */;
  window.hbrBackground = GetSysColorBrush(COLOR_BTNFACE);
  window.lpszClassName = kWindowClass;
  RegisterClassExW(&window);

  WNDCLASSEXW page = window;
  page.lpfnWndProc = Window::PageProc;
  page.hIcon = nullptr;
  page.hbrBackground = GetSysColorBrush(COLOR_WINDOW);
  page.lpszClassName = kPageClass;
  RegisterClassExW(&page);

  WNDCLASSEXW prompt = window;
  prompt.lpfnWndProc = PromptProc;
  prompt.hbrBackground = GetSysColorBrush(COLOR_WINDOW);
  prompt.lpszClassName = kPromptClass;
  RegisterClassExW(&prompt);
}

}  // namespace
}  // namespace launcher

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int) {
  using namespace launcher;
  g_instance = instance;
  INITCOMMONCONTROLSEX controls = {sizeof(controls),
                                   ICC_TAB_CLASSES | ICC_UPDOWN_CLASS | ICC_BAR_CLASSES | ICC_LISTVIEW_CLASSES |
                                       ICC_STANDARD_CLASSES};
  InitCommonControlsEx(&controls);

  // The screen's dpi (the manifest declares the program dpi-aware) and the
  // system's dialog font.
  HDC screen = GetDC(nullptr);
  g_dpi = GetDeviceCaps(screen, LOGPIXELSY);
  ReleaseDC(nullptr, screen);
  NONCLIENTMETRICSW metrics = {};
  metrics.cbSize = sizeof(metrics);
  SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof(metrics), &metrics, 0);
  g_font = CreateFontIndirectW(&metrics.lfMessageFont);

  // What follows "--" is itc.exe's (itc.exe passes its own arguments on that way).
  std::vector<std::wstring> itc_arguments;
  int count = 0;
  if (wchar_t** arguments = CommandLineToArgvW(GetCommandLineW(), &count)) {
    bool after = false;
    for (int i = 1; i < count; i++) {
      if (after) {
        itc_arguments.emplace_back(arguments[i]);
      } else if (std::wstring_view(arguments[i]) == L"--") {
        after = true;
      }
    }
    LocalFree(arguments);
  }

  wchar_t module[MAX_PATH * 4];
  const DWORD length = GetModuleFileNameW(nullptr, module, DWORD(std::size(module)));
  const std::filesystem::path folder = std::filesystem::path(std::wstring(module, length)).parent_path();

  RegisterClasses();
  Window window(folder, std::move(itc_arguments));
  if (!window.Create()) {
    return 1;
  }
  MSG msg;
  while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
    if (IsDialogMessageW(window.hwnd(), &msg)) {
      continue;
    }
    TranslateMessage(&msg);
    DispatchMessageW(&msg);
  }
  return int(msg.wParam);
}
