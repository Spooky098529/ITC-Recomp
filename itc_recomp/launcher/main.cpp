// itcconfig: the settings window (docs/launcher.md). It edits itc.toml next
// to it (video, input and key bindings), and its "Save config and launch"
// button writes the file, with first_time_launch = false, and starts itc.
// itc starts it in its own place while itc.toml has first_time_launch = true
// (src/app/main.cpp). Arguments after "--" are passed on to itc.

#include "config_file.h"
#include "key_names.h"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QDialog>
#include <QDir>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QMessageBox>
#include <QProcess>
#include <QPushButton>
#include <QScrollArea>
#include <QSpinBox>
#include <QTabWidget>
#include <QVBoxLayout>
#include <QWidget>

#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace launcher {
namespace {

// ---- The settings ----

// A key binding setting: [table] key, its label and its default (as the
// game's own tables have it: src/input/keyboard.cpp, src/app/hotkeys.cpp).
struct BindingSpec {
  const char* key;
  const char* label;
  const char* keys;
};

constexpr BindingSpec kMenuBindings[] = {
    {"up", "Up", "Up, W"},
    {"down", "Down", "Down, S"},
    {"left", "Left", "Left, A"},
    {"right", "Right", "Right, D"},
    {"confirm", "Confirm (A)", "Return, Space"},
    {"back", "Back (B)", "Escape, Backspace"},
    {"option_1", "Option 1 (X)", "X"},
    {"option_2", "Option 2 (Y)", "Y"},
    {"previous_page", "Previous page (LB)", "Q"},
    {"next_page", "Next page (RB)", "E"},
    {"jump_first", "Jump to first (LT)", "Home, Z"},
    {"jump_last", "Jump to last (RT)", "End, C"},
    {"pause", "Pause (Start)", "Tab"},
    {"move_up", "Move up (left stick)", "I"},
    {"move_down", "Move down (left stick)", "K"},
    {"move_left", "Move left (left stick)", "J"},
    {"move_right", "Move right (left stick)", "L"},
};

constexpr BindingSpec kRaceBindings[] = {
    {"steer_left", "Steer left", "A, Left"},
    {"steer_right", "Steer right", "D, Right"},
    {"accel", "Accelerate", "W, Up"},
    {"brake", "Brake", "S, Down"},
    {"hand_brake", "Hand brake", "Space"},
    {"nitro", "Nitro", "Left Shift"},
    {"shift_up", "Shift up", "E"},
    {"shift_down", "Shift down", "Q"},
    {"view_change", "Change view", "V"},
    {"back_view", "Look back", "B"},
    {"swing_left", "Look left", "Z"},
    {"swing_right", "Look right", "X"},
    {"horn", "Horn", "H"},
    {"passing", "Flash headlights", "F"},
    {"pause", "Pause", "Escape, P"},
};

constexpr BindingSpec kHotkeyBindings[] = {
    {"toggle_fullscreen", "Toggle fullscreen", "F11, Alt+Return"},
    {"quit", "Quit", "Ctrl+Q"},
};

// Each binding shows this many keys (the file may list more: kept).
constexpr int kSlots = 2;

struct Resolution {
  int width;
  int height;
};
constexpr Resolution kResolutions[] = {
    {1280, 720}, {1600, 900}, {1920, 1080}, {2560, 1440}, {3840, 2160},
};

std::vector<std::string> SplitKeys(const std::string& text) {
  std::vector<std::string> keys;
  size_t begin = 0;
  while (begin <= text.size()) {
    size_t end = text.find(',', begin);
    if (end == std::string::npos) {
      end = text.size();
    }
    size_t a = begin, b = end;
    while (a < b && text[a] == ' ') a++;
    while (b > a && text[b - 1] == ' ') b--;
    if (b > a) {
      keys.push_back(text.substr(a, b - a));
    }
    begin = end + 1;
  }
  return keys;
}

std::string JoinKeys(const std::vector<std::string>& keys) {
  std::string text;
  for (const std::string& key : keys) {
    if (key.empty()) {
      continue;
    }
    if (!text.empty()) {
      text += ", ";
    }
    text += key;
  }
  return text;
}

QString FromStd(const std::string& text) {
  return QString::fromStdString(text);
}

// ---- The key prompt ----

// Asks for a key and waits for it. Every key is taken (Escape and Tab
// too, which the game's bindings use), so the dialog's buttons are mouse only.
class KeyPrompt : public QDialog {
 public:
  KeyPrompt(QWidget* parent, const QString& action, bool with_modifiers)
      : QDialog(parent), with_modifiers_(with_modifiers) {
    setWindowTitle("Press a key");
    auto* layout = new QVBoxLayout(this);
    auto* text = new QLabel(
        QString("Press a key for <b>%1</b>.").arg(action.toHtmlEscaped()) +
        (with_modifiers ? "<br>Hold Ctrl, Alt or Shift with it for a combination." : ""));
    text->setAlignment(Qt::AlignCenter);
    layout->addWidget(text);
    status_ = new QLabel;
    status_->setAlignment(Qt::AlignCenter);
    layout->addWidget(status_);
    auto* buttons = new QHBoxLayout;
    auto* clear = new QPushButton("Clear");
    auto* cancel = new QPushButton("Cancel");
    for (QPushButton* button : {clear, cancel}) {
      button->setFocusPolicy(Qt::NoFocus);
      button->setAutoDefault(false);
      buttons->addWidget(button);
    }
    layout->addLayout(buttons);
    connect(clear, &QPushButton::clicked, this, [this] {
      key_.clear();
      accept();
    });
    connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
    setMinimumWidth(320);
  }

  // The key's name ("Left Shift", "Alt+Return"), empty when cleared.
  const std::string& key() const { return key_; }

 protected:
  void showEvent(QShowEvent* event) override {
    QDialog::showEvent(event);
    grabKeyboard();
  }
  void done(int result) override {
    releaseKeyboard();
    QDialog::done(result);
  }
  // Key presses are caught here, before Qt's own use of Tab and Escape.
  bool event(QEvent* event) override {
    if (event->type() == QEvent::KeyPress) {
      OnKey(static_cast<QKeyEvent*>(event));
      return true;
    }
    if (event->type() == QEvent::ShortcutOverride || event->type() == QEvent::KeyRelease) {
      event->accept();
      return true;
    }
    return QDialog::event(event);
  }

 private:
  void OnKey(QKeyEvent* event) {
    if (event->isAutoRepeat()) {
      return;
    }
    const uint32_t code = event->nativeScanCode();
    // A hotkey's Ctrl, Alt or Shift waits for the key it goes with.
    if (with_modifiers_ && IsModifier(code)) {
      return;
    }
    const std::string name = KeyName(code);
    if (name.empty()) {
      status_->setText("That key has no name the game knows; try another.");
      return;
    }
    // Commas separate keys in itc.toml, so a key named with one can't be listed.
    if (name.find(',') != std::string::npos) {
      status_->setText("That key can't be bound; try another.");
      return;
    }
    std::string prefix;
    if (with_modifiers_) {
      const Qt::KeyboardModifiers mods = event->modifiers();
      if (mods & Qt::ControlModifier) prefix += "Ctrl+";
      if (mods & Qt::AltModifier) prefix += "Alt+";
      if (mods & Qt::ShiftModifier) prefix += "Shift+";
    }
    key_ = prefix + name;
    accept();
  }

  bool with_modifiers_;
  QLabel* status_;
  std::string key_;
};

// ---- The window ----

class Window : public QWidget {
 public:
  Window(std::filesystem::path folder, QStringList itc_arguments)
      : folder_(std::move(folder)), itc_arguments_(std::move(itc_arguments)) {
    setWindowTitle("Import Tuner Challenge: settings");
    std::string error;
    if (!config_.Load(ConfigPath(), &error)) {
      QMessageBox::warning(this, "itcconfig", FromStd(error));
    }

    auto* tabs = new QTabWidget;
    tabs->addTab(VideoTab(), "Video");
    tabs->addTab(InputTab(), "Input");
    tabs->addTab(KeybindingTab(), "Keybinding");

    auto* save = new QPushButton("Save config and launch");
    save->setDefault(true);
    connect(save, &QPushButton::clicked, this, [this] { SaveAndLaunch(); });
    auto* bottom = new QHBoxLayout;
    bottom->addStretch();
    bottom->addWidget(save);

    auto* layout = new QVBoxLayout(this);
    layout->addWidget(tabs);
    layout->addLayout(bottom);
    resize(560, 640);
  }

 private:
  std::filesystem::path ConfigPath() const { return folder_ / "itc.toml"; }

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

  // A check box for a top-level boolean.
  QCheckBox* Check(const char* key, const char* text, bool fallback, const char* tip) {
    auto* box = new QCheckBox(text);
    box->setChecked(GetBool(key, fallback));
    box->setToolTip(tip);
    saves_.push_back([this, key, box] { config_.SetBool("", key, box->isChecked()); });
    return box;
  }

  // A list of choices for a top-level string: {value, text} pairs.
  QComboBox* Choice(const char* key, const char* fallback,
                    std::initializer_list<std::pair<const char*, const char*>> choices) {
    auto* box = new QComboBox;
    const std::string current = GetString("", key, fallback);
    for (const auto& [value, text] : choices) {
      box->addItem(text, QString(value));
      if (current == value) {
        box->setCurrentIndex(box->count() - 1);
      }
    }
    // A value the list doesn't have stays as it is.
    if (box->findData(FromStd(current)) < 0) {
      box->addItem(FromStd(current), FromStd(current));
      box->setCurrentIndex(box->count() - 1);
    }
    saves_.push_back([this, key, box] {
      config_.SetString("", key, box->currentData().toString().toStdString());
    });
    return box;
  }

  QWidget* VideoTab() {
    auto* page = new QWidget;
    auto* layout = new QVBoxLayout(page);

    // Display.
    auto* display = new QGroupBox("Display");
    auto* form = new QFormLayout(display);
    auto* resolution = new QComboBox;
    resolution->addItem("Default (1280x720 window, as on the console)");
    for (const Resolution& r : kResolutions) {
      resolution->addItem(QString("%1x%2").arg(r.width).arg(r.height));
    }
    resolution->addItem("Custom");
    const int custom_index = resolution->count() - 1;
    auto* width = new QSpinBox;
    auto* height = new QSpinBox;
    for (QSpinBox* box : {width, height}) {
      box->setRange(0, 16384);
      box->setSpecialValueText("Auto (16:9)");
    }
    width->setValue(GetInt("width", 0));
    height->setValue(GetInt("height", 0));
    int index = custom_index;
    if (width->value() == 0 && height->value() == 0) {
      index = 0;
    }
    for (int i = 0; i < int(std::size(kResolutions)); i++) {
      if (width->value() == kResolutions[i].width && height->value() == kResolutions[i].height) {
        index = i + 1;
      }
    }
    resolution->setCurrentIndex(index);
    auto* custom = new QWidget;
    auto* custom_layout = new QHBoxLayout(custom);
    custom_layout->setContentsMargins(0, 0, 0, 0);
    custom_layout->addWidget(width);
    custom_layout->addWidget(new QLabel("x"));
    custom_layout->addWidget(height);
    custom->setVisible(index == custom_index);
    connect(resolution, &QComboBox::currentIndexChanged, this, [=](int i) {
      custom->setVisible(i == custom_index);
      if (i == 0) {
        width->setValue(0);
        height->setValue(0);
      } else if (i != custom_index) {
        width->setValue(kResolutions[i - 1].width);
        height->setValue(kResolutions[i - 1].height);
      }
    });
    resolution->setToolTip(
        "The window's size (or, fullscreen, the resolution drawn and scaled to the screen). "
        "The game is drawn at the largest 16:9 size that fits; other shapes get black bars.");
    saves_.push_back([this, width, height] {
      config_.SetInt("", "width", width->value());
      config_.SetInt("", "height", height->value());
    });
    form->addRow("Resolution", resolution);
    form->addRow("", custom);
    form->addRow("", Check("fullscreen", "Fullscreen", false,
                           "Fill the screen (borderless). With the default resolution, drawn "
                           "at the screen's resolution."));
    form->addRow("", Check("vsync", "Vsync", false,
                           "Each frame waits for its own screen refresh. Try it if races look "
                           "like they drop to 30 fps for a few seconds at a time."));
    layout->addWidget(display);

    // Frame rate.
    auto* rate = new QGroupBox("Frame rate");
    form = new QFormLayout(rate);
    auto* max_fps = new QSpinBox;
    max_fps->setRange(0, 1000);
    max_fps->setSpecialValueText("Unlimited");
    max_fps->setValue(GetInt("max_fps", 144));
    saves_.push_back([this, max_fps] { config_.SetInt("", "max_fps", max_fps->value()); });
    form->addRow("Frame rate cap", max_fps);
    form->addRow("", Check("interpolate_draw_state", "Frame interpolation (experimental)", true,
                           "Races are drawn up to the frame rate cap, each frame blended "
                           "between the game's 30 Hz ticks. Off (with a cap of 30) for the "
                           "original 30 fps. Menus stay at 30 fps."));
    form->addRow("", Check("force_even_frame_pace", "Even frame pacing", false,
                           "Times the frames between ticks from when the last was shown. Try "
                           "it if races microstutter on a slower CPU."));
    layout->addWidget(rate);

    // Picture.
    auto* picture = new QGroupBox("Picture");
    form = new QFormLayout(picture);
#ifdef _WIN32
    form->addRow("Renderer", Choice("renderer", "vulkan",
                                    {{"vulkan", "Vulkan"}, {"d3d11", "Direct3D 11"}}));
#endif
    form->addRow("Anti-aliasing",
                 Choice("msaa", "game",
                        {{"game", "As the game does it (2x 3D view, 4x the rest)"},
                         {"off", "Off"},
                         {"2x", "2x MSAA"},
                         {"4x", "4x MSAA"},
                         {"8x", "8x MSAA"}}));
    form->addRow("Xbox 360 gamma",
                 Choice("xbox_gamma", "off",
                        {{"off", "Off (as made for a PC monitor)"},
                         {"hdtv", "HDTV (darker mid-tones and shadows)"},
                         {"power", "Power (lighter shadows)"}}));
    form->addRow("", Check("motion_blur", "Motion blur", true,
                           "The game's blur of the picture at speed."));
    form->addRow("", Check("car_reflections", "Car reflections", true,
                           "Reflections on every car's paint, windows and wheels, and the "
                           "wing mirrors. Off on slower PCs."));
    form->addRow("", Check("hud_mirror", "Rear-view mirror", true,
                           "The rear-view mirror in the in-car views. Off on slower PCs."));
    layout->addWidget(picture);
    layout->addStretch();
    return page;
  }

  QWidget* InputTab() {
    auto* page = new QWidget;
    auto* layout = new QVBoxLayout(page);
    auto* group = new QGroupBox("Player 1");
    auto* form = new QFormLayout(group);
    form->addRow("Controls", Choice("input_type", "gamepad",
                                    {{"gamepad", "Gamepad"}, {"keyboard", "Keyboard"}}));
    auto* note = new QLabel(
        "Gamepad: player 1 plays with a controller.\n"
        "Keyboard: player 1 plays with the keyboard alone, by the keys on the "
        "Keybinding tab; controllers aren't read for player 1.\n\n"
        "The hotkeys work either way.");
    note->setWordWrap(true);
    form->addRow(note);
    layout->addWidget(group);
    layout->addStretch();
    return page;
  }

  QGroupBox* BindingGroup(const char* title, const char* table, const BindingSpec* specs,
                          int count, bool with_modifiers) {
    auto* group = new QGroupBox(title);
    auto* form = new QFormLayout(group);
    for (int i = 0; i < count; i++) {
      const BindingSpec& spec = specs[i];
      // The keys, the slots' and any the file lists beyond them.
      auto keys = std::make_shared<std::vector<std::string>>(
          SplitKeys(GetString(table, spec.key, spec.keys)));
      if (keys->size() < kSlots) {
        keys->resize(kSlots);
      }
      auto* row = new QWidget;
      auto* row_layout = new QHBoxLayout(row);
      row_layout->setContentsMargins(0, 0, 0, 0);
      for (int slot = 0; slot < kSlots; slot++) {
        auto* button = new QPushButton;
        button->setMinimumWidth(130);
        const auto show = [button, keys, slot] {
          const std::string& key = (*keys)[size_t(slot)];
          button->setText(key.empty() ? "(none)" : FromStd(key));
        };
        show();
        const QString label = spec.label;
        connect(button, &QPushButton::clicked, this, [=, this] {
          KeyPrompt prompt(this, label, with_modifiers);
          if (prompt.exec() == QDialog::Accepted) {
            (*keys)[size_t(slot)] = prompt.key();
            show();
          }
        });
        row_layout->addWidget(button);
      }
      row_layout->addStretch();
      form->addRow(spec.label, row);
      saves_.push_back([this, table, key = spec.key, keys] {
        config_.SetString(table, key, JoinKeys(*keys));
      });
    }
    return group;
  }

  QWidget* KeybindingTab() {
    auto* page = new QWidget;
    auto* layout = new QVBoxLayout(page);
    auto* note = new QLabel(
        "Click a key, then press the key to use for it. Menu and race keys are used "
        "with Controls set to Keyboard on the Input tab.");
    note->setWordWrap(true);
    layout->addWidget(note);
    layout->addWidget(BindingGroup("Menus", "keyboard_menu", kMenuBindings,
                                   int(std::size(kMenuBindings)), false));
    layout->addWidget(BindingGroup("Racing", "keyboard_race", kRaceBindings,
                                   int(std::size(kRaceBindings)), false));
    layout->addWidget(BindingGroup("Hotkeys (keyboard or gamepad)", "hotkeys", kHotkeyBindings,
                                   int(std::size(kHotkeyBindings)), true));
    layout->addStretch();
    auto* scroll = new QScrollArea;
    scroll->setWidget(page);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    return scroll;
  }

  void SaveAndLaunch() {
    for (const auto& save : saves_) {
      save();
    }
    config_.SetBool("", "first_time_launch", false);
    std::string error;
    if (!config_.Save(ConfigPath(), &error)) {
      QMessageBox::critical(this, "itcconfig", "The settings weren't saved: " + FromStd(error));
      return;
    }
    const QString itc = FromStd((folder_ / "itc").string());
    // Last, so it wins over a --first_time_launch=true passed on from itc's
    // command line (which would bring this window back).
    const QStringList arguments = itc_arguments_ + QStringList{"--first_time_launch=false"};
    if (!QProcess::startDetached(itc, arguments, FromStd(folder_.string()))) {
      QMessageBox::critical(this, "itcconfig",
                            "The settings were saved, but " + itc + " didn't start.");
      return;
    }
    close();
  }

  std::filesystem::path folder_;
  QStringList itc_arguments_;
  ConfigFile config_;
  // Each setting's write into config_, run by SaveAndLaunch.
  std::vector<std::function<void()>> saves_;
};

}  // namespace
}  // namespace launcher

int main(int argc, char* argv[]) {
  QApplication app(argc, argv);
  QApplication::setApplicationName("itcconfig");
  // What follows "--" is itc's (itc passes its own arguments on that way).
  QStringList itc_arguments;
  const QStringList arguments = QCoreApplication::arguments();
  if (const qsizetype dash = arguments.indexOf("--"); dash >= 0) {
    itc_arguments = arguments.mid(dash + 1);
  }
  const std::filesystem::path folder =
      std::filesystem::path(QCoreApplication::applicationDirPath().toStdString());
  launcher::Window window(folder, itc_arguments);
  window.show();
  return app.exec();
}
