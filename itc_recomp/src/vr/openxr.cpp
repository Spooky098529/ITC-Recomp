#include "vr/openxr.h"

#include <SDL3/SDL.h>

#define XR_NO_PROTOTYPES
#define XR_USE_GRAPHICS_API_VULKAN
#include <openxr/openxr.h>
#include <openxr/openxr_platform.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <mutex>
#include <sstream>

#include "base/flags.h"
#include "base/log.h"

ITC_FLAG_INT32(vr_scale, 100, "ITC",
               "With a headset: the size of the eyes' pictures, in percent of what it asks for");

namespace vr::xr {

namespace {

#define ITC_XR_FUNCTIONS(X)              \
  X(xrDestroyInstance)                   \
  X(xrGetInstanceProperties)             \
  X(xrGetSystem)                         \
  X(xrGetSystemProperties)               \
  X(xrResultToString)                    \
  X(xrPollEvent)                         \
  X(xrEnumerateViewConfigurationViews)   \
  X(xrEnumerateEnvironmentBlendModes)    \
  X(xrCreateSession)                     \
  X(xrDestroySession)                    \
  X(xrBeginSession)                      \
  X(xrEndSession)                        \
  X(xrCreateReferenceSpace)              \
  X(xrLocateSpace)                       \
  X(xrLocateViews)                       \
  X(xrEnumerateSwapchainFormats)         \
  X(xrCreateSwapchain)                   \
  X(xrEnumerateSwapchainImages)          \
  X(xrAcquireSwapchainImage)             \
  X(xrWaitSwapchainImage)                \
  X(xrReleaseSwapchainImage)             \
  X(xrWaitFrame)                         \
  X(xrBeginFrame)                        \
  X(xrEndFrame)                          \
  X(xrGetVulkanInstanceExtensionsKHR)    \
  X(xrGetVulkanDeviceExtensionsKHR)      \
  X(xrGetVulkanGraphicsDeviceKHR)        \
  X(xrGetVulkanGraphicsRequirementsKHR)
#define X(name) PFN_##name name = nullptr;
ITC_XR_FUNCTIONS(X)
#undef X

constexpr XrViewConfigurationType kStereo = XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;

XrInstance g_instance = XR_NULL_HANDLE;
XrSystemId g_system = XR_NULL_SYSTEM_ID;
XrSession g_session = XR_NULL_HANDLE;
XrSpace g_local = XR_NULL_HANDLE, g_view = XR_NULL_HANDLE;
// Images for the headset: the eyes' or the flat frame's, and the settings' panel's.
struct Chain {
  XrSwapchain handle = XR_NULL_HANDLE;
  std::vector<XrSwapchainImageVulkanKHR> images;
  VkExtent2D size{};
  bool acquired = false;  // the render thread's: an image is
};
Chain g_picture, g_panel;
int64_t g_format = 0;
bool g_panel_failed = false;
XrEnvironmentBlendMode g_blend = XR_ENVIRONMENT_BLEND_MODE_OPAQUE;
bool g_connected = false;
// The render thread's.
bool g_begun = false;     // a frame is
XrFrameState g_frame{XR_TYPE_FRAME_STATE};
// Any thread's: whether the session runs, and when the frame after the one being drawn is shown.
std::atomic<bool> g_running{false};
std::atomic<XrTime> g_next_time{0};
// Where "ahead" is: a place and a turn about the vertical, in the runtime's space.
std::mutex g_mutex;
bool g_has_ahead = false;
double g_ahead_yaw = 0.0, g_ahead_place[3] = {};

bool Good(XrResult result, const char* what) {
  if (XR_SUCCEEDED(result)) {
    return true;
  }
  char name[XR_MAX_RESULT_STRING_SIZE] = "?";
  if (g_instance && xrResultToString) {
    xrResultToString(g_instance, result, name);
  }
  // (A few of each run's: one that fails every frame would fill the log.)
  static std::atomic<int> logged{0};
  if (logged.fetch_add(1) < 50) {
    ITC_LOG_WARN("vr: {}: {} ({})", what, name, int(result));
  }
  return false;
}

std::vector<std::string> Words(const std::string& text) {
  std::istringstream in(text.c_str());  // (it counts its closing zero)
  std::vector<std::string> words;
  for (std::string word; in >> word;) {
    words.push_back(word);
  }
  return words;
}

template <typename F>
std::vector<std::string> Extensions(F ask) {
  uint32_t size = 0;
  if (!g_connected || !Good(ask(g_instance, g_system, 0, &size, nullptr), "Vulkan extensions")) {
    return {};
  }
  std::string text(size, '\0');
  if (!size || !Good(ask(g_instance, g_system, size, &size, text.data()), "Vulkan extensions")) {
    return {};
  }
  return Words(text);
}

// q turning v.
void Turn(const float q[4], const double v[3], double out[3]) {
  const double x = q[0], y = q[1], z = q[2], w = q[3];
  const double t[3] = {2 * (y * v[2] - z * v[1]), 2 * (z * v[0] - x * v[2]),
                       2 * (x * v[1] - y * v[0])};
  out[0] = v[0] + w * t[0] + y * t[2] - z * t[1];
  out[1] = v[1] + w * t[1] + z * t[0] - x * t[2];
  out[2] = v[2] + w * t[2] + x * t[1] - y * t[0];
}

// Yaw to the right, pitch up, roll to the right. (OpenXR: x right, y up, z back.)
Head HeadOf(const Pose& pose) {
  double right[3], up[3], ahead[3];
  Turn(pose.turn, (const double[3]){1, 0, 0}, right);
  Turn(pose.turn, (const double[3]){0, 1, 0}, up);
  Turn(pose.turn, (const double[3]){0, 0, -1}, ahead);
  Head head;
  head.yaw = std::atan2(ahead[0], -ahead[2]);
  head.pitch = std::asin(std::clamp(ahead[1], -1.0, 1.0));
  head.roll = std::atan2(-right[1], up[1]);
  head.place[0] = pose.place[0], head.place[1] = pose.place[1], head.place[2] = -pose.place[2];
  return head;
}

bool MakeChain(Chain& chain) {
  XrSwapchainCreateInfo info{XR_TYPE_SWAPCHAIN_CREATE_INFO};
  info.format = g_format;
  info.usageFlags = XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT | XR_SWAPCHAIN_USAGE_TRANSFER_DST_BIT |
                    XR_SWAPCHAIN_USAGE_SAMPLED_BIT;
  info.sampleCount = info.faceCount = info.arraySize = info.mipCount = 1;
  info.width = chain.size.width;
  info.height = chain.size.height;
  uint32_t count = 0;
  if (!Good(xrCreateSwapchain(g_session, &info, &chain.handle), "xrCreateSwapchain") ||
      !Good(xrEnumerateSwapchainImages(chain.handle, 0, &count, nullptr), "its images")) {
    return false;
  }
  chain.images.assign(count, {XR_TYPE_SWAPCHAIN_IMAGE_VULKAN_KHR});
  return Good(xrEnumerateSwapchainImages(
                  chain.handle, count, &count,
                  reinterpret_cast<XrSwapchainImageBaseHeader*>(chain.images.data())),
              "its images");
}

VkImage Acquire(Chain& chain) {
  if (!g_begun || !g_frame.shouldRender || chain.acquired) {
    return VK_NULL_HANDLE;
  }
  uint32_t index = 0;
  XrSwapchainImageAcquireInfo acquire{XR_TYPE_SWAPCHAIN_IMAGE_ACQUIRE_INFO};
  if (!Good(xrAcquireSwapchainImage(chain.handle, &acquire, &index), "xrAcquireSwapchainImage")) {
    return VK_NULL_HANDLE;
  }
  XrSwapchainImageWaitInfo wait{XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO};
  wait.timeout = XR_INFINITE_DURATION;
  if (!Good(xrWaitSwapchainImage(chain.handle, &wait), "xrWaitSwapchainImage")) {
    return VK_NULL_HANDLE;
  }
  chain.acquired = true;
  return chain.images[index].image;
}

// Gives the image back; whether there was one.
bool Release(Chain& chain) {
  if (!chain.acquired) {
    return false;
  }
  chain.acquired = false;
  XrSwapchainImageReleaseInfo release{XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO};
  return Good(xrReleaseSwapchainImage(chain.handle, &release), "xrReleaseSwapchainImage");
}

// All of an image on a rectangle facing where the head is when it looks ahead: `yaw` to the right of
// that, meters away, up and wide. (g_mutex held.)
XrCompositionLayerQuad Quad(const Chain& chain, double yaw, double away, double up, double wide) {
  yaw += g_ahead_yaw;
  XrCompositionLayerQuad quad{XR_TYPE_COMPOSITION_LAYER_QUAD};
  quad.space = g_local;
  quad.eyeVisibility = XR_EYE_VISIBILITY_BOTH;
  quad.subImage.swapchain = chain.handle;
  quad.subImage.imageRect = {{0, 0}, {int32_t(chain.size.width), int32_t(chain.size.height)}};
  quad.pose.orientation = {0.0f, float(std::sin(-yaw / 2)), 0.0f, float(std::cos(yaw / 2))};
  quad.pose.position = {float(g_ahead_place[0] + away * std::sin(yaw)), float(g_ahead_place[1] + up),
                        float(g_ahead_place[2] - away * std::cos(yaw))};
  quad.size = {float(wide), float(wide * chain.size.height / chain.size.width)};
  return quad;
}

void OnState(XrSessionState state) {
  static const char* const kNames[] = {"unknown", "idle",    "ready",    "synchronized", "visible",
                                       "focused", "stopping", "loss pending", "exiting"};
  ITC_LOG_INFO("vr: the headset's session: {}", unsigned(state) < 9 ? kNames[state] : "?");
  static XrSessionState before = XR_SESSION_STATE_UNKNOWN;
  if (state == XR_SESSION_STATE_VISIBLE && before == XR_SESSION_STATE_SYNCHRONIZED) {
    LookAhead();  // put on: until now it lay somewhere
  }
  before = state;
  if (state == XR_SESSION_STATE_READY) {
    XrSessionBeginInfo info{XR_TYPE_SESSION_BEGIN_INFO};
    info.primaryViewConfigurationType = kStereo;
    g_running = Good(xrBeginSession(g_session, &info), "xrBeginSession");
  } else if (state == XR_SESSION_STATE_STOPPING) {
    g_running = false;
    g_next_time = 0;
    Good(xrEndSession(g_session), "xrEndSession");
  } else if (state == XR_SESSION_STATE_EXITING || state == XR_SESSION_STATE_LOSS_PENDING) {
    g_running = false;  // the window goes on without it
    g_next_time = 0;
  }
}

void PollEvents() {
  XrEventDataBuffer event{XR_TYPE_EVENT_DATA_BUFFER};
  while (xrPollEvent(g_instance, &event) == XR_SUCCESS) {
    if (event.type == XR_TYPE_EVENT_DATA_SESSION_STATE_CHANGED) {
      OnState(reinterpret_cast<const XrEventDataSessionStateChanged&>(event).state);
    } else if (event.type == XR_TYPE_EVENT_DATA_REFERENCE_SPACE_CHANGE_PENDING) {
      LookAhead();  // the runtime's own recentering
    } else if (event.type == XR_TYPE_EVENT_DATA_INSTANCE_LOSS_PENDING) {
      ITC_LOG_WARN("vr: the headset's runtime is going away");
      g_running = false;
      g_next_time = 0;
    }
    event = {XR_TYPE_EVENT_DATA_BUFFER};
  }
}

}  // namespace

bool Connect() {
#ifdef _WIN32
  const char* const names[] = {"openxr_loader.dll"};
#else
  const char* const names[] = {"libopenxr_loader.so.1", "libopenxr_loader.so"};
#endif
  SDL_SharedObject* library = nullptr;
  for (const char* name : names) {
    if (!library) {
      library = SDL_LoadObject(name);
    }
  }
  auto get = library ? reinterpret_cast<PFN_xrGetInstanceProcAddr>(
                           SDL_LoadFunction(library, "xrGetInstanceProcAddr"))
                     : nullptr;
  PFN_xrCreateInstance create = nullptr;
  if (!get || XR_FAILED(get(XR_NULL_HANDLE, "xrCreateInstance",
                            reinterpret_cast<PFN_xrVoidFunction*>(&create)))) {
    ITC_LOG_INFO("vr: no OpenXR loader ({})", names[0]);
    return false;
  }
  const char* const extensions[] = {XR_KHR_VULKAN_ENABLE_EXTENSION_NAME};
  XrInstanceCreateInfo info{XR_TYPE_INSTANCE_CREATE_INFO};
  std::strcpy(info.applicationInfo.applicationName, "Import Tuner Challenge");
  info.applicationInfo.applicationVersion = 1;
  info.applicationInfo.apiVersion = XR_API_VERSION_1_0;
  info.enabledExtensionCount = 1;
  info.enabledExtensionNames = extensions;
  if (!Good(create(&info, &g_instance), "xrCreateInstance (is there an OpenXR runtime?)")) {
    g_instance = XR_NULL_HANDLE;
    return false;
  }
  bool all = true;
#define X(name)                                                                                    \
  all = XR_SUCCEEDED(get(g_instance, #name, reinterpret_cast<PFN_xrVoidFunction*>(&name))) && all;
  ITC_XR_FUNCTIONS(X)
#undef X
  if (!all) {
    ITC_LOG_WARN("vr: the OpenXR runtime lacks functions");
    return false;
  }
  XrInstanceProperties runtime{XR_TYPE_INSTANCE_PROPERTIES};
  xrGetInstanceProperties(g_instance, &runtime);
  XrSystemGetInfo system{XR_TYPE_SYSTEM_GET_INFO};
  system.formFactor = XR_FORM_FACTOR_HEAD_MOUNTED_DISPLAY;
  uint32_t count = 0;
  XrViewConfigurationView views[2] = {{XR_TYPE_VIEW_CONFIGURATION_VIEW},
                                      {XR_TYPE_VIEW_CONFIGURATION_VIEW}};
  XrSystemProperties properties{XR_TYPE_SYSTEM_PROPERTIES};
  if (!Good(xrGetSystem(g_instance, &system, &g_system), "xrGetSystem (is the headset on?)") ||
      !Good(xrGetSystemProperties(g_instance, g_system, &properties), "xrGetSystemProperties") ||
      !Good(xrEnumerateViewConfigurationViews(g_instance, g_system, kStereo, 2, &count, views),
            "xrEnumerateViewConfigurationViews")) {
    xrDestroyInstance(g_instance);
    g_instance = XR_NULL_HANDLE;
    return false;
  }
  // The frame keeps the game's shape: as large as each eye's picture needs both ways.
  const double asked = std::max(views[0].recommendedImageRectHeight / 9.0,
                                2.0 * views[0].recommendedImageRectWidth / 16.0);
  const double wanted = asked * std::clamp(ITC_FLAG(vr_scale), 25, 500) / 100.0;
  const double most = std::min(properties.graphicsProperties.maxSwapchainImageHeight / 9.0,
                               properties.graphicsProperties.maxSwapchainImageWidth / 16.0);
  const double unit = std::min(wanted, most);
  g_picture.size = {uint32_t(std::lround(unit * 16.0)), uint32_t(std::lround(unit * 9.0))};
  if (unit < wanted) {
    ITC_LOG_WARN("vr: --vr_scale={} is more than the headset's software takes ({}x{} for both eyes): "
                 "{:.0f}% instead", ITC_FLAG(vr_scale),
                 properties.graphicsProperties.maxSwapchainImageWidth,
                 properties.graphicsProperties.maxSwapchainImageHeight, unit / asked * 100.0);
  }
  ITC_LOG_INFO("vr: {} on {}: {}x{} an eye asked for, {}x{} drawn for both", properties.systemName,
               runtime.runtimeName, views[0].recommendedImageRectWidth,
               views[0].recommendedImageRectHeight, g_picture.size.width,
               g_picture.size.height);
  g_connected = true;
  return true;
}

bool Connected() { return g_connected; }

std::vector<std::string> InstanceExtensions() { return Extensions(xrGetVulkanInstanceExtensionsKHR); }
std::vector<std::string> DeviceExtensions() { return Extensions(xrGetVulkanDeviceExtensionsKHR); }

VkPhysicalDevice PickDevice(VkInstance instance) {
  VkPhysicalDevice device = VK_NULL_HANDLE;
  if (!g_connected || !Good(xrGetVulkanGraphicsDeviceKHR(g_instance, g_system, instance, &device),
                            "xrGetVulkanGraphicsDeviceKHR")) {
    return VK_NULL_HANDLE;
  }
  return device;
}

bool Open(VkInstance instance, VkPhysicalDevice physical_device, VkDevice device,
          uint32_t queue_family) {
  if (!g_connected) {
    return false;
  }
  g_connected = false;
  // (It has to be asked before a session is made.)
  XrGraphicsRequirementsVulkanKHR needs{XR_TYPE_GRAPHICS_REQUIREMENTS_VULKAN_KHR};
  Good(xrGetVulkanGraphicsRequirementsKHR(g_instance, g_system, &needs),
       "xrGetVulkanGraphicsRequirementsKHR");
  XrGraphicsBindingVulkanKHR binding{XR_TYPE_GRAPHICS_BINDING_VULKAN_KHR};
  binding.instance = instance;
  binding.physicalDevice = physical_device;
  binding.device = device;
  binding.queueFamilyIndex = queue_family;
  XrSessionCreateInfo info{XR_TYPE_SESSION_CREATE_INFO};
  info.next = &binding;
  info.systemId = g_system;
  if (!Good(xrCreateSession(g_instance, &info, &g_session), "xrCreateSession")) {
    return false;
  }
  XrReferenceSpaceCreateInfo space{XR_TYPE_REFERENCE_SPACE_CREATE_INFO};
  space.poseInReferenceSpace.orientation.w = 1.0f;
  space.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_LOCAL;
  bool good = Good(xrCreateReferenceSpace(g_session, &space, &g_local), "the local space");
  space.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_VIEW;
  good = good && Good(xrCreateReferenceSpace(g_session, &space, &g_view), "the view space");
  uint32_t count = 0;
  xrEnumerateEnvironmentBlendModes(g_instance, g_system, kStereo, 0, &count, nullptr);
  std::vector<XrEnvironmentBlendMode> blends(count);
  xrEnumerateEnvironmentBlendModes(g_instance, g_system, kStereo, count, &count, blends.data());
  if (!blends.empty()) {
    g_blend = blends[0];  // the runtime's favorite
  }
  // The picture's numbers are for a screen (sRGB's curve in them already): copied as they are into
  // an image that says so.
  xrEnumerateSwapchainFormats(g_session, 0, &count, nullptr);
  std::vector<int64_t> formats(count);
  xrEnumerateSwapchainFormats(g_session, count, &count, formats.data());
  for (int64_t format : {int64_t(VK_FORMAT_R8G8B8A8_UNORM), int64_t(VK_FORMAT_R8G8B8A8_SRGB)}) {
    if (std::find(formats.begin(), formats.end(), format) != formats.end()) {
      g_format = format;
    }
  }
  if (!g_format) {
    ITC_LOG_WARN("vr: the headset takes no 8-bit RGBA images");
    good = false;
  }
  good = good && MakeChain(g_picture);
  if (!good) {
    xrDestroySession(g_session);
    g_session = XR_NULL_HANDLE;
    return false;
  }
  ITC_LOG_INFO("vr: {} images of format {} for the headset", g_picture.images.size(), g_format);
  g_connected = true;
  return true;
}

VkExtent2D PictureSize() { return g_connected ? g_picture.size : VkExtent2D{}; }
VkExtent2D ImageSize() { return g_picture.size; }

void BeginFrame() {
  if (!g_connected || g_begun) {
    return;
  }
  PollEvents();
  if (!g_running) {
    return;
  }
  XrFrameWaitInfo wait{XR_TYPE_FRAME_WAIT_INFO};
  XrFrameState frame{XR_TYPE_FRAME_STATE};
  if (!Good(xrWaitFrame(g_session, &wait, &frame), "xrWaitFrame")) {
    return;
  }
  g_frame = frame;
  XrFrameBeginInfo begin{XR_TYPE_FRAME_BEGIN_INFO};
  g_begun = Good(xrBeginFrame(g_session, &begin), "xrBeginFrame");
  g_next_time = frame.predictedDisplayTime + frame.predictedDisplayPeriod;
}

VkImage NextImage() { return Acquire(g_picture); }

VkImage NextPanelImage(VkExtent2D size) {
  if (!g_begun || g_panel_failed) {
    return VK_NULL_HANDLE;
  }
  if (!g_panel.handle) {
    g_panel.size = size;
    g_panel_failed = !MakeChain(g_panel);
    if (g_panel_failed) {
      return VK_NULL_HANDLE;
    }
  }
  return Acquire(g_panel);
}

void EndFrame(const View& view) {
  if (!g_begun) {
    return;
  }
  g_begun = false;
  const bool drawn = Release(g_picture), settings = Release(g_panel);
  XrCompositionLayerProjectionView views[2] = {{XR_TYPE_COMPOSITION_LAYER_PROJECTION_VIEW},
                                               {XR_TYPE_COMPOSITION_LAYER_PROJECTION_VIEW}};
  XrCompositionLayerProjection eyes{XR_TYPE_COMPOSITION_LAYER_PROJECTION};
  XrCompositionLayerQuad screen, panel;
  const XrCompositionLayerBaseHeader* layers[2] = {};
  uint32_t count = 0;
  const int32_t half = int32_t(g_picture.size.width / 2), high = int32_t(g_picture.size.height);
  if (drawn && view.on && view.tracked) {
    // Where each eye was when this was drawn: the runtime makes up for the head's moves since.
    const Pose& p = view.pose;
    for (int i = 0; i < 2; i++) {
      const Eye& e = view.eyes[i];
      double aside[3];
      Turn(p.turn, (const double[3]){e.x, 0, 0}, aside);
      views[i].pose.orientation = {p.turn[0], p.turn[1], p.turn[2], p.turn[3]};
      views[i].pose.position = {float(p.place[0] + aside[0]), float(p.place[1] + aside[1]),
                                float(p.place[2] + aside[2])};
      views[i].fov = {-std::atan(e.left), std::atan(e.right), std::atan(e.up), -std::atan(e.down)};
      views[i].subImage.swapchain = g_picture.handle;
      views[i].subImage.imageRect = {{i * half, 0}, {half, high}};
    }
    eyes.space = g_local;
    eyes.viewCount = 2;
    eyes.views = views;
    layers[count++] = reinterpret_cast<const XrCompositionLayerBaseHeader*>(&eyes);
  }
  {
    std::lock_guard lock(g_mutex);
    if (drawn && !view.on && g_has_ahead) {
      const Screen at = ScreenPlace();
      screen = Quad(g_picture, 0.0, at.ahead, at.up, 2.0 * at.half);
      layers[count++] = reinterpret_cast<const XrCompositionLayerBaseHeader*>(&screen);
    }
    if (settings && g_has_ahead) {
      // To the left, so what's set can be seen beside it.
      panel = Quad(g_panel, -0.5, 0.9, -0.05, 0.5);
      layers[count++] = reinterpret_cast<const XrCompositionLayerBaseHeader*>(&panel);
    }
  }
  XrFrameEndInfo end{XR_TYPE_FRAME_END_INFO};
  end.displayTime = g_frame.predictedDisplayTime;
  end.environmentBlendMode = g_blend;
  end.layerCount = count;
  end.layers = layers;
  Good(xrEndFrame(g_session, &end), "xrEndFrame");
}

bool Locate(Head& head, Pose& pose, Eye eyes[2]) {
  const XrTime time = g_next_time;
  if (!g_running || !time) {
    return false;
  }
  constexpr XrSpaceLocationFlags kSeen =
      XR_SPACE_LOCATION_ORIENTATION_VALID_BIT | XR_SPACE_LOCATION_POSITION_VALID_BIT;
  XrSpaceLocation location{XR_TYPE_SPACE_LOCATION};
  if (!Good(xrLocateSpace(g_view, g_local, time, &location), "xrLocateSpace") ||
      (location.locationFlags & kSeen) != kSeen) {
    return false;
  }
  // The eyes from the head.
  XrViewLocateInfo info{XR_TYPE_VIEW_LOCATE_INFO};
  info.viewConfigurationType = kStereo;
  info.displayTime = time;
  info.space = g_view;
  XrViewState state{XR_TYPE_VIEW_STATE};
  XrView views[2] = {{XR_TYPE_VIEW}, {XR_TYPE_VIEW}};
  uint32_t count = 0;
  if (!Good(xrLocateViews(g_session, &info, &state, 2, &count, views), "xrLocateViews") ||
      count != 2 || !(state.viewStateFlags & XR_VIEW_STATE_ORIENTATION_VALID_BIT)) {
    return false;
  }
  const XrQuaternionf& q = location.pose.orientation;
  const XrVector3f& at = location.pose.position;
  pose = {{q.x, q.y, q.z, q.w}, {at.x, at.y, at.z}};
  for (int i = 0; i < 2; i++) {
    // Both eyes are drawn looking where the head does. A headset whose screens are turned outward
    // is given as much more to that side: what holds its picture's corners.
    const XrFovf& f = views[i].fov;
    const XrQuaternionf& turned = views[i].pose.orientation;
    const float turn[4] = {turned.x, turned.y, turned.z, turned.w};
    double low[2] = {1e9, 1e9}, high[2] = {-1e9, -1e9};
    for (int corner = 0; corner < 4; corner++) {
      const double from[3] = {std::tan(corner & 1 ? f.angleRight : f.angleLeft),
                              std::tan(corner & 2 ? f.angleUp : f.angleDown), -1.0};
      double to[3];
      Turn(turn, from, to);
      for (int k = 0; k < 2; k++) {
        low[k] = std::min(low[k], to[k] / -to[2]);
        high[k] = std::max(high[k], to[k] / -to[2]);
      }
    }
    eyes[i] = {views[i].pose.position.x, float(-low[0]), float(high[0]), float(high[1]),
               float(-low[1])};
  }
  static std::atomic<bool> logged{false};
  if (!logged.exchange(true)) {
    for (int i = 0; i < 2; i++) {
      ITC_LOG_INFO("vr: the {} eye: {:.1f} mm aside, sees {:.2f} left, {:.2f} right, {:.2f} up, "
                   "{:.2f} down; its screen is turned {:.1f} degrees",
                   i ? "right" : "left", eyes[i].x * 1000.0f, eyes[i].left, eyes[i].right,
                   eyes[i].up, eyes[i].down,
                   2.0 * std::acos(std::min(1.0, std::abs(double(views[i].pose.orientation.w)))) *
                       57.29577951);
    }
  }
  head = HeadOf(pose);
  std::lock_guard lock(g_mutex);
  if (!g_has_ahead) {
    g_has_ahead = true;
    g_ahead_yaw = head.yaw;
    std::copy_n(head.place, 3, g_ahead_place);
    g_ahead_place[2] = -g_ahead_place[2];  // (as the runtime has it: back)
  }
  const double x = head.place[0] - g_ahead_place[0], ahead = head.place[2] + g_ahead_place[2];
  const double s = std::sin(g_ahead_yaw), c = std::cos(g_ahead_yaw);
  head.place[0] = x * c - ahead * s;
  head.place[1] -= g_ahead_place[1];
  head.place[2] = x * s + ahead * c;
  head.yaw -= g_ahead_yaw;
  return true;
}

void LookAhead() {
  std::lock_guard lock(g_mutex);
  g_has_ahead = false;  // the next head located is
}

}  // namespace vr::xr
