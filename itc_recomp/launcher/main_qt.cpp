// itcconfig: the settings window (docs/archived_docs/launcher.md), Linux's, in Qt (the
// Win32 one is main_win32.cpp). It edits itc.toml next
// to it (video, input and key bindings), and its "Save config and launch"
// button writes the file, with first_time_launch = false, and starts itc.
// itc starts it in its own place while itc.toml has first_time_launch = true
// (src/app/main.cpp). Arguments after "--" are passed on to itc.

#include "config_file.h"
#include "key_names.h"
#if defined(ITC_MODDING_ENABLED)
#include "mod_list.h"
#endif
#include "settings.h"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QDesktopServices>
#include <QDialog>
#include <QDir>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QHeaderView>
#include <QLineEdit>
#include <QMessageBox>
#include <QProcess>
#include <QPushButton>
#include <QRegularExpressionValidator>
#include <QScrollArea>
#include <QSlider>
#include <QSpinBox>
#include <QTabWidget>
#include <QTreeWidget>
#include <QUrl>
#include <QVBoxLayout>
#include <QWidget>

#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace launcher {
namespace {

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
        QString("Press a key for <b>%1</b>").arg(action.toHtmlEscaped()) +
        (with_modifiers ? "<br>(Ctrl, Alt, Shift combinations work)" : ""));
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
      status_->setText("Unknown key");
      return;
    }
    // Commas separate keys in itc.toml, so a key named with one can't be listed.
    if (name.find(',') != std::string::npos) {
      status_->setText("That key can't be bound");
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
#if defined(ITC_ENHANCED_RENDERING)
    const int ray_tracing = tabs->addTab(RayTracingTab(), "Ray tracing");
#endif
    tabs->addTab(InputTab(), "Input");
    tabs->addTab(KeybindingTab(), "Keybinding");
    tabs->addTab(GameOptionsTab(), "Game options");
    tabs->addTab(MultiplayerTab(), "Multiplayer");
#if defined(ITC_MODDING_ENABLED)
    tabs->addTab(ModsTab(), "Mods");
#endif

#if defined(ITC_ENHANCED_RENDERING)
    // The ray tracing renderer's tab only with it (the upscaling and
    // ambient occlusion with the enhanced one), and
    // what it replaces only without.
    const auto show_renderers = [this, tabs, ray_tracing] {
      const bool on = renderer_->currentData().toString() == kRayTracingRenderer;
      const bool enhanced = renderer_->currentData().toString() == kEnhancedRenderer;
      tabs->setTabVisible(ray_tracing, on || enhanced);
      show_headset_(renderer_->currentData().toString() == kVrRenderer);
      tabs->setTabText(ray_tracing, enhanced ? "Enhancements" : "Ray tracing");
      for (QWidget* widget : rays_only_) {
        widget->setVisible(!enhanced);
      }
      occlusion_->setVisible(enhanced);
      lighting_->setVisible(enhanced);
      blur_->setVisible(enhanced);
      motion_blur_->setVisible(!enhanced);
      motion_blur_mode_->setVisible(enhanced);
      motion_blur_label_->setVisible(enhanced);
      motion_blur_mode_->setCurrentIndex(motion_blur_mode_->findData(
          motion_blur_->isChecked() ? FromStd(motion_blur_style_) : QString("off")));
      for (QWidget* widget : replaced_by_rays_) {
        widget->setVisible(!on);
      }
      // An upscaler smooths edges itself.
      const bool upscaled = (on || enhanced) && upscaler_->currentData().toString() != "off";
      msaa_->setVisible(!upscaled);
      msaa_label_->setVisible(!upscaled);
      upscaler_quality_->setEnabled(upscaled);
    };
    show_renderers();
    connect(renderer_, &QComboBox::currentIndexChanged, this, show_renderers);
    connect(upscaler_, &QComboBox::currentIndexChanged, this, show_renderers);
#endif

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
  QCheckBox* Check(const char* key, const char* text, bool fallback) {
    auto* box = new QCheckBox(text);
    box->setChecked(GetBool(key, fallback));
    saves_.push_back([this, key, box] { config_.SetBool("", key, box->isChecked()); });
    return box;
  }

  // A box for a top-level string; spaces around it aren't kept.
  void AddText(QFormLayout* form, const TextSpec& spec) {
    auto* box = new QLineEdit(FromStd(GetString("", spec.key, "")));
    box->setPlaceholderText(spec.hint);
    box->setMaxLength(spec.most);
    box->setValidator(new QRegularExpressionValidator(QRegularExpression("[ -~]*"), box));
    saves_.push_back([this, key = spec.key, box] {
      config_.SetString("", key, box->text().trimmed().toStdString());
    });
    form->addRow(spec.label, box);
  }

  // A list of choices for a top-level string: {value, text} pairs.
  QComboBox* Choice(const char* key, const char* fallback, std::span<const ChoiceSpec> choices) {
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

  // A slider for a top-level whole number, its value beside it.
  void AddSlider(QFormLayout* form, const SliderSpec& spec) {
    auto* slider = new QSlider(Qt::Horizontal);
    // In steps, so a drag lands on round numbers. A value of the file's between or past
    // them stays unless the slider is moved.
    slider->setRange(spec.least / spec.step, spec.most / spec.step);
    slider->setPageStep(1);
    auto value = std::make_shared<int>(GetInt(spec.key, spec.fallback));
    const auto position = [spec](int v) { return spec.most_is_all && v <= 0 ? spec.most / spec.step : v / spec.step; };
    slider->setValue(position(*value));
    auto* number = new QLabel;
    number->setMinimumWidth(48);
    number->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    const auto show = [number, value, spec] {
      number->setText(spec.most_is_all && *value <= 0 ? QString("All") : QString::number(*value) + spec.unit);
    };
    show();
    connect(slider, &QSlider::valueChanged, this, [value, show, spec](int at) {
      *value = spec.most_is_all && at * spec.step >= spec.most ? 0 : at * spec.step;
      show();
    });
    auto* row = new QWidget;
    auto* layout = new QHBoxLayout(row);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(slider);
    layout->addWidget(number);
    form->addRow(spec.label, row);
    slider_resets_.push_back([slider, value, show, position, fallback = spec.fallback] {
      slider->setValue(position(fallback));
      *value = fallback;
      show();
    });
    saves_.push_back([this, key = spec.key, value] { config_.SetInt("", key, *value); });
  }

#if defined(ITC_ENHANCED_RENDERING)
  QWidget* RayTracingTab() {
    auto* page = new QWidget;
    auto* layout = new QVBoxLayout(page);
    auto* upscaling = new QGroupBox("Upscaling");
    auto* form = new QFormLayout(upscaling);
    upscaler_ = Choice("upscaler", "off", kUpscalerChoices);
    upscaler_quality_ = Choice("upscaler_quality", "quality", kUpscalerQualityChoices);
    form->addRow("Upscaler", upscaler_);
    form->addRow("Quality", upscaler_quality_);
    AddSlider(form, kSharpnessSlider);
    slider_resets_.push_back([this] {
      upscaler_->setCurrentIndex(upscaler_->findData("off"));
      upscaler_quality_->setCurrentIndex(upscaler_quality_->findData("quality"));
    });
    layout->addWidget(upscaling);
    auto* tweaks = new QGroupBox("Tweaks");
    form = new QFormLayout(tweaks);
    QCheckBox* precise = Check(kPreciseCheck.key, kPreciseCheck.label, true);
    form->addRow("", precise);
    slider_resets_.push_back([precise] { precise->setChecked(true); });
    QCheckBox* rate = Check(kRateCheck.key, kRateCheck.label, false);
    form->addRow("", rate);
    rays_only_.push_back(rate);
    slider_resets_.push_back([rate] { rate->setChecked(false); });
    AddSlider(form, kRateSlider);
    for (const auto role : {QFormLayout::LabelRole, QFormLayout::FieldRole}) {
      rays_only_.push_back(form->itemAt(form->rowCount() - 1, role)->widget());
    }
    layout->addWidget(tweaks);
    occlusion_ = new QGroupBox("Ambient occlusion");
    form = new QFormLayout(occlusion_);
    const size_t resets = slider_resets_.size();
    form->addRow("", Check("ao", "Enabled", false));
    for (const SliderSpec& spec : kOcclusionSliders) {
      AddSlider(form, spec);
    }
    slider_resets_.resize(resets);  // (the button is the ray tracing's)
    layout->addWidget(occlusion_);
    lighting_ = new QGroupBox("Lighting");
    form = new QFormLayout(lighting_);
    for (const CheckSpec& spec : kLightingChecks) {
      form->addRow("", Check(spec.key, spec.label, false));
    }
    for (const SliderSpec& spec : kLightingSliders) {
      AddSlider(form, spec);
    }
    slider_resets_.resize(resets);
    layout->addWidget(lighting_);
    blur_ = new QGroupBox("Motion blur");
    form = new QFormLayout(blur_);
    AddSlider(form, kMotionBlurSlider);
    slider_resets_.resize(resets);
    layout->addWidget(blur_);
    auto* rays = new QGroupBox("Rays (more: smoother, and slower)");
    form = new QFormLayout(rays);
    QCheckBox* denoiser = Check("rt_denoise", "Denoiser", true);
    form->addRow("", denoiser);
    slider_resets_.push_back([denoiser] { denoiser->setChecked(true); });
    for (const auto& [key, label] : {std::pair{"rt_car_reflections", "Car reflections"},
                                     std::pair{"rt_wing_mirrors", "Wing mirrors"}}) {
      QComboBox* box = Choice(key, "rt", kCarReflectionChoices);
      form->addRow(label, box);
      slider_resets_.push_back([box] { box->setCurrentIndex(box->findData("rt")); });
    }
    for (const SliderSpec& spec : kRayCountSliders) {
      AddSlider(form, spec);
    }
    for (const CheckSpec& spec : kRayCheapChecks) {
      QCheckBox* box = Check(spec.key, spec.label, false);
      form->addRow("", box);
      slider_resets_.push_back([box] { box->setChecked(false); });
    }
    layout->addWidget(rays);
    rays_only_.push_back(rays);
    auto* light = new QGroupBox("Light");
    form = new QFormLayout(light);
    for (const SliderSpec& spec : kRayLightSliders) {
      AddSlider(form, spec);
    }
    for (const CheckSpec& spec : kRayLookChecks) {
      QCheckBox* box = Check(spec.key, spec.label, false);
      form->addRow("", box);
      slider_resets_.push_back([box] { box->setChecked(false); });
    }
    layout->addWidget(light);
    rays_only_.push_back(light);
    auto* reset = new QPushButton("Reset to defaults");
    rays_only_.push_back(reset);  // (it resets what's hidden too)
    connect(reset, &QPushButton::clicked, this, [this] {
      for (const auto& one : slider_resets_) {
        one();
      }
    });
    auto* bottom = new QHBoxLayout;
    bottom->addWidget(reset);
    bottom->addStretch();
    layout->addLayout(bottom);
    layout->addStretch();
    return page;
  }
#endif

  // A setting's row that the ray tracing renderer makes of no use: hidden with it. (What's
  // hidden keeps its value.)
  void ReplacedByRays(QFormLayout* form, const char* label, QWidget* field) {
    form->addRow(label, field);
    replaced_by_rays_.push_back(field);
    if (QWidget* text = form->labelForField(field)) {
      replaced_by_rays_.push_back(text);
    }
  }

  QWidget* VideoTab() {
    auto* page = new QWidget;
    auto* layout = new QVBoxLayout(page);

    // Display.
    auto* display = new QGroupBox("Display");
    auto* form = new QFormLayout(display);
    auto* resolution = new QComboBox;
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
    // An older itc.toml's 0 and 0 (the game's 1280x720 window, but the
    // screen's resolution in fullscreen) shows, and is saved, as 1280x720.
    if (width->value() == 0 && height->value() == 0) {
      width->setValue(kResolutions[0].width);
      height->setValue(kResolutions[0].height);
    }
    int index = custom_index;
    for (int i = 0; i < int(std::size(kResolutions)); i++) {
      if (width->value() == kResolutions[i].width && height->value() == kResolutions[i].height) {
        index = i;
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
      if (i != custom_index) {
        width->setValue(kResolutions[i].width);
        height->setValue(kResolutions[i].height);
      }
    });
    saves_.push_back([this, width, height] {
      config_.SetInt("", "width", width->value());
      config_.SetInt("", "height", height->value());
    });
    form->addRow("Resolution", resolution);
    form->addRow("", custom);
#if defined(ITC_ENHANCED_RENDERING)
    // With the VR renderer the headset's in its place (the window's stays as it was).
    const size_t resets = slider_resets_.size();
    const int row = form->rowCount();
    AddSlider(form, kHeadsetScaleSlider);
    slider_resets_.resize(resets);  // (the button is the ray tracing's)
    QWidget* headset = form->itemAt(row, QFormLayout::FieldRole)->widget();
    QCheckBox* interior = Check(kFullInteriorCheck.key, kFullInteriorCheck.label, false);
    form->addRow("", interior);
    QCheckBox* wheel = Check(kSteeringWheelCheck.key, kSteeringWheelCheck.label, true);
    form->addRow("", wheel);
    show_headset_ = [=](bool on) {
      headset->setVisible(on);
      interior->setVisible(on);
      wheel->setVisible(on);
      form->labelForField(headset)->setVisible(on);
      resolution->setVisible(!on);
      form->labelForField(resolution)->setVisible(!on);
      custom->setVisible(!on && resolution->currentIndex() == custom_index);
    };
#endif
    form->addRow("", Check("fullscreen", "Fullscreen", false));
#ifdef _WIN32
    // exclusive_fullscreen as a list. Windows only: there it takes the
    // API's exclusive fullscreen.
    auto* fullscreen_mode = new QComboBox;
    fullscreen_mode->addItem("Borderless");
    fullscreen_mode->addItem("Exclusive");
    fullscreen_mode->setCurrentIndex(GetBool("exclusive_fullscreen", false) ? 1 : 0);
    saves_.push_back([this, fullscreen_mode] {
      config_.SetBool("", "exclusive_fullscreen", fullscreen_mode->currentIndex() == 1);
    });
    form->addRow("Fullscreen mode", fullscreen_mode);
#endif
    form->addRow("", Check("fill_screen", "Unlock aspect ratio", true));
    form->addRow("Race HUD", Choice("hud_position", "edges", kHudPositionChoices));
    form->addRow("", Check("capture_mouse", "Capture mouse", false));
    form->addRow("", Check("vsync", "Vsync", false));
    layout->addWidget(display);

    // Frame rate.
    auto* rate = new QGroupBox("Frame rate");
    form = new QFormLayout(rate);
    // Unlock FPS is delta time (the race simulation stepped every frame);
    // without it races run at the game's 30 Hz whatever the cap, so the cap
    // is greyed out.
    QCheckBox* unlock = Check("delta_time", "Unlock FPS", false);
    form->addRow("", unlock);
    auto* max_fps = new QSpinBox;
    max_fps->setRange(0, 1000);
    max_fps->setSpecialValueText("Unlimited");
    max_fps->setValue(GetInt("max_fps", 144));
    saves_.push_back([this, max_fps] { config_.SetInt("", "max_fps", max_fps->value()); });
    form->addRow("Frame rate cap", max_fps);
    max_fps->setEnabled(unlock->isChecked());
    QObject::connect(unlock, &QCheckBox::toggled, max_fps, &QWidget::setEnabled);
    layout->addWidget(rate);

    // Picture.
    auto* picture = new QGroupBox("Picture");
    form = new QFormLayout(picture);
#ifdef _WIN32
    QComboBox* renderer = renderer_ = Choice("renderer", "vulkan", kRendererChoices);
    form->addRow("Renderer", renderer);
    // D3D11's submit thread (d3d11_submit_thread), greyed out on Vulkan.
    QCheckBox* threaded = Check("d3d11_submit_thread", "D3D11 Threaded Rendering", true);
    form->addRow("", threaded);
    const auto enable_threaded = [renderer, threaded] {
      threaded->setEnabled(renderer->currentData().toString() == "d3d11");
    };
    enable_threaded();
    QObject::connect(renderer, &QComboBox::currentIndexChanged, threaded, enable_threaded);
#else
#if defined(ITC_ENHANCED_RENDERING)
    renderer_ = Choice("renderer", "vulkan", kLinuxRendererChoices);
    form->addRow("Renderer", renderer_);
#endif
#endif
    msaa_ = Choice("msaa", "game", kMsaaChoices);
    form->addRow("Anti-aliasing", msaa_);
    msaa_label_ = form->labelForField(msaa_);
    form->addRow("Texture filtering",
                 Choice("texture_filtering", "16x", kTextureFilteringChoices));
    form->addRow("Texture quality", Choice("texture_quality", "high", kTextureQualityChoices));
    form->addRow("Xbox 360 gamma",
                 Choice("xbox_gamma", "off", kGammaChoices));
    QCheckBox* motion_blur = Check("motion_blur", "Motion blur", true);
    form->addRow("", motion_blur);
#if defined(ITC_ENHANCED_RENDERING)
    // With the enhanced renderer a list in its place, which sets it and the style.
    motion_blur_ = motion_blur;
    motion_blur_style_ = GetString("", "motion_blur_style", "original") == "per_object"
                             ? "per_object" : "original";
    motion_blur_mode_ = new QComboBox;
    for (const auto& [value, text] : kMotionBlurModes) {
      motion_blur_mode_->addItem(text, QString(value));
    }
    form->addRow("Motion blur", motion_blur_mode_);
    motion_blur_label_ = form->labelForField(motion_blur_mode_);
    QObject::connect(motion_blur_mode_, &QComboBox::activated, this, [this] {
      const std::string mode = motion_blur_mode_->currentData().toString().toStdString();
      motion_blur_->setChecked(mode != "off");
      if (mode != "off") {
        motion_blur_style_ = mode;
      }
    });
    saves_.push_back([this] { config_.SetString("", "motion_blur_style", motion_blur_style_); });
#endif
    form->addRow("", Check("light_trails", "Light trails", true));
    form->addRow("", Check("car_light_trails", "Car light trails", true));
    ReplacedByRays(form, "", Check("light_bloom", "Light bloom", true));
    form->addRow("", Check("hdr", "HDR", true));
    form->addRow("", Check("car_reflections", "Car reflections", true));
    form->addRow("", Check("hud_mirror", "Rear-view mirror", true));
    ReplacedByRays(form, "Reflection rate", Choice("reflection_rate", "full", kReflectionRateChoices));
    ReplacedByRays(form, "Shadow resolution",
                   Choice("shadow_resolution", "default", kShadowResolutionChoices));
    form->addRow("Reflection resolution",
                 Choice("reflection_resolution", "default", kTargetResolutionChoices));
    form->addRow("HUD and menu filter",
                 Choice("ui_sprite_filter", "bilinear", kUiSpriteFilterChoices));
    form->addRow("", Check("filter_ui_sprites", "Filter all HUD and menu elements", true));
    layout->addWidget(picture);
    layout->addStretch();
    return page;
  }

  QWidget* GameOptionsTab() {
    auto* page = new QWidget;
    auto* layout = new QVBoxLayout(page);
    auto* group = new QGroupBox("Game tweaks");
    auto* form = new QFormLayout(group);
    form->addRow("", Check("smooth_chase_camera", "Smooth chase camera", false));
    form->addRow("", Check("apply_saved_volumes", "Fix game volume loading", false));
    form->addRow("", Check("still_parked_rims", "Fix parked cars' blurred wheels", false));
    form->addRow("", Check("replay_filters", "Replay color filters", true));
    const size_t resets = slider_resets_.size();
    AddSlider(form, kSceneryDistanceSlider);
    slider_resets_.resize(resets);  // (the button is the ray tracing's)
    form->addRow("Log level", Choice("log_level", "off", kLogLevelChoices));
    layout->addWidget(group);
    auto* loading = new QGroupBox("Loading");
    auto* loading_form = new QFormLayout(loading);
    loading_form->addRow("", Check("asset_cache", kAssetCacheLabel, false));
    layout->addWidget(loading);
    layout->addStretch();
    return page;
  }

  QWidget* MultiplayerTab() {
    auto* page = new QWidget;
    auto* layout = new QVBoxLayout(page);
    auto* group = new QGroupBox("Multiplayer");
    auto* form = new QFormLayout(group);
    AddText(form, kServerText);
    AddText(form, kPlayerNameText);
    form->addRow("Flag", Choice("player_flag", "", kPlayerFlagChoices));
    form->addRow("", new QLabel(kMultiplayerNote));
    layout->addWidget(group);
    layout->addStretch();
    return page;
  }

#if defined(ITC_MODDING_ENABLED)
  // The mods (mod_list.h): the list's order is the load order.
  QWidget* ModsTab() {
    auto* page = new QWidget;
    auto* layout = new QVBoxLayout(page);
    QCheckBox* enable = Check("enable_mods", "Enable mods", false);
    layout->addWidget(enable);
    enum Column { kOrder, kTitle, kVersion, kAuthor, kFile };
    auto* list = new QTreeWidget;
    list->setHeaderLabels({"Load order", "Mod", "Version", "Author", "File"});
    list->setRootIsDecorated(false);
    list->setUniformRowHeights(true);
    list->setAllColumnsShowFocus(true);
    list->header()->setSectionsMovable(false);
    list->setDragDropMode(QAbstractItemView::InternalMove);
    layout->addWidget(list, 1);
    auto* details = new QLabel;
    details->setWordWrap(true);
    details->setTextFormat(Qt::PlainText);  // (a mod's own words)
    details->setAlignment(Qt::AlignTop);
    details->setMinimumHeight(2 * details->fontMetrics().lineSpacing());
    layout->addWidget(details);
    auto* buttons = new QHBoxLayout;
    auto* up = new QPushButton("Move up");
    auto* down = new QPushButton("Move down");
    auto* refresh = new QPushButton("Refresh");
    auto* open = new QPushButton("Open mods folder");
    buttons->addWidget(up);
    buttons->addWidget(down);
    buttons->addStretch();
    buttons->addWidget(refresh);
    buttons->addWidget(open);
    layout->addLayout(buttons);

    // Each row holds its mod's file name and its details.
    constexpr int kName = Qt::UserRole, kDetails = Qt::UserRole + 1;
    const auto setting = [list] {
      std::vector<ModEntry> mods;
      for (int i = 0; i < list->topLevelItemCount(); i++) {
        const QTreeWidgetItem* item = list->topLevelItem(i);
        ModEntry& mod = mods.emplace_back();
        mod.name = item->data(0, kName).toString().toStdString();
        mod.enabled = item->checkState(kOrder) == Qt::Checked;
      }
      return ModsSetting(mods);
    };
    const auto show = [=] {
      const int row = list->indexOfTopLevelItem(list->currentItem()), count = list->topLevelItemCount();
      const bool on = enable->isChecked();
      for (int i = 0; i < count; i++) {
        list->topLevelItem(i)->setText(kOrder, QString::number(i + 1));
      }
      list->setEnabled(on);
      up->setEnabled(on && row > 0);
      down->setEnabled(on && row >= 0 && row < count - 1);
      details->setText(row >= 0 ? list->topLevelItem(row)->data(0, kDetails).toString()
                                : QString(count ? "" : kModsNone));
    };
    const auto fill = [=, this](const std::string& enabled) {
      const QString selected =
          list->currentItem() ? list->currentItem()->data(0, kName).toString() : QString();
      list->clear();
      for (const ModEntry& mod : ListMods(folder_, enabled)) {
        auto* item = new QTreeWidgetItem(list);
        item->setText(kTitle, FromStd(mod.title) + (mod.missing ? " (missing)" : mod.unknown_game ? " (unknown game)" : ""));
        item->setText(kVersion, FromStd(mod.version));
        item->setText(kAuthor, FromStd(mod.author));
        item->setText(kFile, FromStd(ModFile(mod)));
        QFont italic = list->font();
        italic.setItalic(true);
        item->setFont(kFile, italic);
        // (Dropped between the rows, not on one.)
        item->setFlags((item->flags() | Qt::ItemIsUserCheckable) & ~Qt::ItemIsDropEnabled);
        item->setCheckState(kOrder, mod.enabled ? Qt::Checked : Qt::Unchecked);
        item->setData(0, kName, FromStd(mod.name));
        item->setData(0, kDetails, FromStd(ModDetails(mod)));
        if (FromStd(mod.name) == selected) {
          list->setCurrentItem(item);
        }
      }
      if (!list->currentItem() && list->topLevelItemCount()) {
        list->setCurrentItem(list->topLevelItem(0));
      }
      show();
      for (int i = 0; i < list->columnCount(); i++) {
        list->resizeColumnToContents(i);
      }
    };
    const auto move = [=](int by) {
      const int row = list->indexOfTopLevelItem(list->currentItem());
      if (row >= 0 && row + by >= 0 && row + by < list->topLevelItemCount()) {
        QTreeWidgetItem* item = list->takeTopLevelItem(row);
        list->insertTopLevelItem(row + by, item);
        list->setCurrentItem(item);
      }
    };
    fill(GetString("", "mods", ""));
    connect(enable, &QCheckBox::toggled, this, show);
    connect(list, &QTreeWidget::currentItemChanged, this, show);
    // (A row dragged is taken out and put back in: the numbers wait until that's done.)
    connect(list->model(), &QAbstractItemModel::rowsInserted, this, show, Qt::QueuedConnection);
    connect(up, &QPushButton::clicked, this, [move] { move(-1); });
    connect(down, &QPushButton::clicked, this, [move] { move(1); });
    connect(refresh, &QPushButton::clicked, this, [fill, setting] { fill(setting()); });
    connect(open, &QPushButton::clicked, this, [this] {
      QDesktopServices::openUrl(QUrl::fromLocalFile(FromStd(ModsFolder(folder_).string())));
    });
    saves_.push_back([this, setting] { config_.SetString("", "mods", setting()); });
    return page;
  }
#endif

  QWidget* InputTab() {
    auto* page = new QWidget;
    auto* layout = new QVBoxLayout(page);
    auto* group = new QGroupBox("Player 1");
    auto* form = new QFormLayout(group);
    form->addRow("Controls", Choice("input_type", "gamepad", kInputChoices));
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
        "Click a key, then press the new one.");
    note->setWordWrap(true);
    layout->addWidget(note);
    layout->addWidget(BindingGroup("Menus", "keyboard_menu", kMenuBindings,
                                   int(std::size(kMenuBindings)), false));
    layout->addWidget(BindingGroup("Racing", "keyboard_race", kRaceBindings,
                                   int(std::size(kRaceBindings)), false));
    layout->addWidget(BindingGroup("Hotkeys", "hotkeys", kHotkeyBindings,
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
  QComboBox* renderer_ = nullptr;
  QComboBox* upscaler_ = nullptr;
  QComboBox* upscaler_quality_ = nullptr;
  QComboBox* msaa_ = nullptr;
  QWidget* msaa_label_ = nullptr;
  std::function<void(bool)> show_headset_;  // its resolution in the window's place, or not
  std::vector<QWidget*> replaced_by_rays_;
  std::vector<QWidget*> rays_only_;  // of the ray tracing tab
  QGroupBox* lighting_ = nullptr;
  QGroupBox* occlusion_ = nullptr;   // there with the enhanced renderer only
  QGroupBox* blur_ = nullptr;        // this too
  QCheckBox* motion_blur_ = nullptr;
  QComboBox* motion_blur_mode_ = nullptr;  // in its place with the enhanced renderer
  QWidget* motion_blur_label_ = nullptr;
  std::string motion_blur_style_;
  std::vector<std::function<void()>> slider_resets_;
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
