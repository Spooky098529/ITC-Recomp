// Dear ImGui's configuration (IMGUI_USER_CONFIG). Its current context is each
// thread's own: the mods' overlay (mods/overlay.cpp) is made on the game's main
// thread while the enhanced renderers' panel is made on the render thread.

#pragma once

#define IMGUI_DISABLE_DEMO_WINDOWS
#define IMGUI_DISABLE_DEBUG_TOOLS
// Nothing here takes text (and Windows XP lacks some of what these would import).
#define IMGUI_DISABLE_WIN32_DEFAULT_CLIPBOARD_FUNCTIONS
#define IMGUI_DISABLE_WIN32_DEFAULT_IME_FUNCTIONS
#define IMGUI_DISABLE_DEFAULT_SHELL_FUNCTIONS

struct ImGuiContext;
extern thread_local ImGuiContext* g_imgui_context;  // mods/imgui_context.cpp
#define GImGui g_imgui_context
