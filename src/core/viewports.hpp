#pragma once

#include <windows.h>

#include <imgui.h>

#include <string>

struct ImGuiWindow;

// The second screen's platform layer (src/core/viewports.cpp, [client] imgui.viewports=1): the window, its
// Direct3D swap chain and input, the panels shown in it, and the state gui.cpp keeps across frames.
namespace vanacore::gui {

extern bool g_viewports;          // on: the renderer has viewports (Direct3D 12 or 11)
extern bool g_viewports_asked;    // [client] imgui.viewports=1
extern bool g_viewports_decided;
extern float g_vp_unit_x, g_vp_unit_y; // ImGui units in one client pixel of a window
extern std::string g_ini_file;    // config\imgui.ini or the account's own (viewports.ini sits beside it)

bool vp_detached(const ImGuiWindow* window);
void vp_decide(ImGuiIO& io);
void vp_frame_geometry(HWND window, unsigned game_w, unsigned game_h);
void vp_monitors_maybe();
void vp_frame_hovered();
bool vp_mouse_units(ImVec2& out);
void vp_screen_frame();
void vp_key_event(ImGuiIO& io, WPARAM wparam, LPARAM lparam, bool down);
void vp_live(ImGuiIO& io);
void viewports_reload(const wchar_t* ini);

} // namespace vanacore::gui
