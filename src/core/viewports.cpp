#include "viewports.hpp"

#include <imgui.h>
#include <imgui_internal.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

#include "../gfx/vanacore_gfx.h"
#include "gui.hpp"
#include "imgui_legacy.hpp"
#include "layout.hpp"
#include "log.hpp"

namespace vanacore::gui {

// (defined here, used by gui.cpp too)
std::string g_ini_file;

bool g_viewports_asked = false;   // [client] imgui.viewports=1
bool g_viewports = false;         // on: the renderer is Direct3D 12, its device up
bool g_viewports_decided = false;
int g_vp_wait = 0;                // frames waited for the renderer's device
float g_vp_unit_x = 1.0f, g_vp_unit_y = 1.0f; // ImGui units in one client pixel of any of the windows
POINT g_vp_origin{0, 0};          // the main window's client origin on screen (physical pixels)
HWND g_vp_main = nullptr;         // the game's window (begin_frame)
ULONGLONG g_vp_monitors_at = 0;

namespace vp_detail {

// ---- The second screen's platform layer: its window, the panels shown in it, and the state gui.cpp keeps each frame --
// [client] imgui.viewports=1, Direct3D 12 or Direct3D 11. ImGui's units stay the game's pixels anchored at the main
// window's client origin (the main viewport's Pos is (0, 0)), so addon positions and the mouse are as they always were;
// a secondary window's client pixels are those units times g_vp_unit (the game's pixels in one client pixel).

void vp_decide(ImGuiIO& io);      // (viewport_win32 code at the end of this file)
void vp_frame_geometry(HWND window, unsigned game_w, unsigned game_h);
void vp_monitors_maybe();
void vp_frame_hovered();
const char* const kVpScreenName = "VanaCore Second Screen##vp screen"; // the second screen's one window
void vp_screen_frame();           // it, its scale and panel controls, the panels assigned to it
bool g_vp_screen_loaded = false;  // its panels read from config\viewports.ini
ULONGLONG g_vp_save_due = 0;      // (WM_EXITSIZEMOVE: write its place and size at the next frame)
struct VpScreenPx { int x = 0, y = 0, w = 0, h = 0; }; // the screen's OS window: outer x,y (desktop px); client w,h (px)
VpScreenPx g_screen_px;
bool g_screen_px_set = false;
// the second screen's own window: its ImGui space is the game's plane 0,0..DisplaySize, drawn into its own client pixels
bool vp_is_screen(const ImGuiViewport* vp)
{
    if (vp == nullptr)
        return false;
    const ImGuiWindow* w = reinterpret_cast<const ImGuiViewportP*>(vp)->Window;
    return w != nullptr && w->Name != nullptr && std::strcmp(w->Name, kVpScreenName) == 0;
}
void vp_screen_read_px();
void vp_screen_default_px();
float vp_dpi_ratio_for(ImGuiViewport* vp);
// The screen's canvas is as big as its window holds: client pixels at the game's pixels-per-unit on this monitor (the
// game's own pixels times the DPI ratio), so its shape is the window's shape and one unit is the same size to the eye
// everywhere. The game's plane is 0,0..DisplaySize; a window of the game's shape holds exactly that, a taller one more.
float vp_screen_px_per_unit(ImGuiViewport* vp)
{
    RECT mc{};
    if (g_vp_main == nullptr || !GetClientRect(g_vp_main, &mc) || mc.right <= 0)
        return 1.0f;
    const ImVec2 d = ImGui::GetIO().DisplaySize;
    float base = d.x > 0.0f ? static_cast<float>(mc.right) / d.x : 1.0f;
    if (vp != nullptr && vp_is_screen(vp))
        base *= vp_dpi_ratio_for(vp);
    return base > 0.05f ? base : 1.0f;
}

// client pixels <-> units for a canvas of dw x dh units: one scale (the canvas has the window's shape)
void vp_screen_fit(int cw, int ch, float dw, float dh, float& scale, float& off_x, float& off_y)
{
    scale = dw > 0.0f && dh > 0.0f ? std::min(static_cast<float>(cw) / dw, static_cast<float>(ch) / dh) : 1.0f;
    off_x = (static_cast<float>(cw) - dw * scale) * 0.5f;
    off_y = (static_cast<float>(ch) - dh * scale) * 0.5f;
}
bool vp_mouse_units(ImVec2& out); // the mouse in a secondary window's units, when it's over one

bool vp_detached(const ImGuiWindow* window)
{
    return g_viewports && window != nullptr && window->Viewport != nullptr && window->Viewport != ImGui::GetMainViewport();
}

ImGuiContext* gui_ctx() { return static_cast<ImGuiContext*>(context()); }


const wchar_t* const kVpClass = L"VanaCoreImGuiViewport";

ImVec2 vp_to_units(POINT screen)
{
    return ImVec2((static_cast<float>(screen.x) - static_cast<float>(g_vp_origin.x)) * g_vp_unit_x,
                  (static_cast<float>(screen.y) - static_cast<float>(g_vp_origin.y)) * g_vp_unit_y);
}

POINT vp_from_units(ImVec2 units)
{
    POINT p{};
    p.x = static_cast<LONG>(std::lround(units.x / g_vp_unit_x + static_cast<float>(g_vp_origin.x)));
    p.y = static_cast<LONG>(std::lround(units.y / g_vp_unit_y + static_cast<float>(g_vp_origin.y)));
    return p;
}

std::wstring utf16(const char* text)
{
    if (text == nullptr || *text == '\0')
        return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, text, -1, nullptr, 0);
    if (n <= 1)
        return {};
    std::wstring out(static_cast<size_t>(n - 1), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text, -1, out.data(), n);
    return out;
}

// config\viewports.ini, beside imgui.ini: the second screen's window (wx,wy,ww,wh), background (bg) and panels
std::wstring vp_scales_ini()
{
    const size_t slash = g_ini_file.find_last_of("\\/");
    if (slash == std::string::npos)
        return std::wstring(L"viewports.ini");
    return utf16(g_ini_file.substr(0, slash + 1).c_str()) + L"viewports.ini";
}

void vp_style_of(ImGuiViewport* vp, DWORD* style, DWORD* ex)
{
    DWORD s = WS_OVERLAPPEDWINDOW, e = WS_EX_APPWINDOW;
    if ((vp->Flags & ImGuiViewportFlags_NoDecoration) != 0)
        s = WS_POPUP;
    if ((vp->Flags & ImGuiViewportFlags_NoTaskBarIcon) != 0)
        e = (e & ~WS_EX_APPWINDOW) | WS_EX_TOOLWINDOW;
    if ((vp->Flags & ImGuiViewportFlags_TopMost) != 0)
        e |= WS_EX_TOPMOST;
    *style = s, *ex = e;
}

ImVec2 vp_client_abs(ImGuiViewport* vp, LPARAM lparam)
{
    const float x = static_cast<float>(static_cast<short>(LOWORD(lparam)));
    const float y = static_cast<float>(static_cast<short>(HIWORD(lparam)));
    if (vp_is_screen(vp)) {
        RECT cr{};
        if (GetClientRect(static_cast<HWND>(vp->PlatformHandleRaw), &cr) && cr.right > 0 && cr.bottom > 0) {
            float k = 1.0f, ox = 0.0f, oy = 0.0f;
            vp_screen_fit(cr.right, cr.bottom, vp->Size.x, vp->Size.y, k, ox, oy);
            return ImVec2((x - ox) / k, (y - oy) / k);
        }
        return ImVec2(0.0f, 0.0f);
    }
    return ImVec2(vp->Pos.x + x * g_vp_unit_x, vp->Pos.y + y * g_vp_unit_y);
}

bool vp_is_main(const ImGuiViewport* vp)
{
    const ImGuiViewport* main_vp = ImGui::GetMainViewport();
    return vp == nullptr || (main_vp != nullptr && (vp == main_vp || vp->ID == main_vp->ID));
}

void vp_platform_create(ImGuiViewport* vp)
{
    DWORD style = 0, ex = 0;
    vp_style_of(vp, &style, &ex);
    if (vp_is_screen(vp)) {
        // its own window: where and how big the player left it, in pixels (its scale is its own size)
        if (!g_screen_px_set) {
            vp_screen_read_px();
            if (!g_screen_px_set)
                vp_screen_default_px();
        }
        RECT r{0, 0, g_screen_px.w, g_screen_px.h};
        AdjustWindowRectEx(&r, style, FALSE, ex);
        HWND hwnd = CreateWindowExW(ex, kVpClass, L"", style, g_screen_px.x, g_screen_px.y, r.right - r.left, r.bottom - r.top,
                                    nullptr, nullptr, GetModuleHandleW(nullptr), vp);
        if (hwnd == nullptr)
            log::write(L"ImGui viewports: could not make the second screen's window");
        vp->PlatformHandle = hwnd;
        vp->PlatformHandleRaw = hwnd;
        return;
    }
    RECT r{0, 0, static_cast<LONG>(std::lround(vp->Size.x / g_vp_unit_x)), static_cast<LONG>(std::lround(vp->Size.y / g_vp_unit_y))};
    if (r.right < 48)
        r.right = 48;
    if (r.bottom < 24)
        r.bottom = 24;
    AdjustWindowRectEx(&r, style, FALSE, ex);
    const POINT pos = vp_from_units(vp->Pos);
    HWND hwnd = CreateWindowExW(ex, kVpClass, L"", style, pos.x + r.left, pos.y + r.top, r.right - r.left, r.bottom - r.top,
                                nullptr, nullptr, GetModuleHandleW(nullptr), vp);
    if (hwnd == nullptr)
        log::write(L"ImGui viewports: could not make a window for a detached addon window");
    vp->PlatformHandle = hwnd;
    vp->PlatformHandleRaw = hwnd;
}

void vp_platform_destroy(ImGuiViewport* vp)
{
    HWND hwnd = static_cast<HWND>(vp->PlatformHandleRaw);
    if (hwnd != nullptr) {
        vanacore_gfx_viewport_forget(hwnd);
        DestroyWindow(hwnd);
    }
    vp->PlatformHandle = nullptr;
    vp->PlatformHandleRaw = nullptr;
}

void vp_platform_show(ImGuiViewport* vp)
{
    HWND hwnd = static_cast<HWND>(vp->PlatformHandleRaw);
    if (hwnd == nullptr)
        return;
    const bool focus = (vp->Flags & ImGuiViewportFlags_NoFocusOnAppearing) == 0;
    ShowWindow(hwnd, focus ? SW_SHOWNORMAL : SW_SHOWNOACTIVATE);
}

void vp_platform_set_pos(ImGuiViewport* vp, ImVec2 pos)
{
    HWND hwnd = static_cast<HWND>(vp->PlatformHandleRaw);
    if (hwnd == nullptr || vp_is_main(vp) || vp_is_screen(vp))
        return; // (the screen's OS window is moved by the player, not by ImGui's mirror coordinates)
    const DWORD style = static_cast<DWORD>(GetWindowLongPtrW(hwnd, GWL_STYLE));
    const DWORD ex = static_cast<DWORD>(GetWindowLongPtrW(hwnd, GWL_EXSTYLE));
    RECT r{0, 0, 0, 0};
    AdjustWindowRectEx(&r, style, FALSE, ex);
    const POINT at = vp_from_units(pos);
    SetWindowPos(hwnd, nullptr, at.x + r.left, at.y + r.top, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
}

ImVec2 vp_platform_get_pos(ImGuiViewport* vp)
{
    if (vp_is_main(vp) || vp->PlatformHandleRaw == nullptr || vp_is_screen(vp))
        return ImVec2(0.0f, 0.0f); // (the screen is a mirror plane at the game's origin)
    POINT p{0, 0};
    if (!ClientToScreen(static_cast<HWND>(vp->PlatformHandleRaw), &p))
        return ImVec2(0.0f, 0.0f);
    return vp_to_units(p);
}

void vp_platform_set_size(ImGuiViewport* vp, ImVec2 size)
{
    HWND hwnd = static_cast<HWND>(vp->PlatformHandleRaw);
    if (hwnd == nullptr || vp_is_main(vp) || vp_is_screen(vp))
        return; // (the screen's pixels are its own size: vp_screen_set_client_px changes it)
    const DWORD style = static_cast<DWORD>(GetWindowLongPtrW(hwnd, GWL_STYLE));
    const DWORD ex = static_cast<DWORD>(GetWindowLongPtrW(hwnd, GWL_EXSTYLE));
    RECT r{0, 0, static_cast<LONG>(std::lround(size.x / g_vp_unit_x)), static_cast<LONG>(std::lround(size.y / g_vp_unit_y))};
    if (r.right < 16)
        r.right = 16;
    if (r.bottom < 8)
        r.bottom = 8;
    AdjustWindowRectEx(&r, style, FALSE, ex);
    SetWindowPos(hwnd, nullptr, 0, 0, r.right - r.left, r.bottom - r.top, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
}

UINT vp_dpi_of(HWND hwnd)
{
    using Fn = UINT(WINAPI*)(HWND);
    static const Fn fn = reinterpret_cast<Fn>(reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"user32.dll"), "GetDpiForWindow")));
    return fn != nullptr && hwnd != nullptr ? fn(hwnd) : 96u;
}

// The second screen's scale that makes its text and controls the same size to the eye as the game's: pixels per unit
// raised by the monitor's DPI over the game's.
float vp_dpi_ratio_for(ImGuiViewport* vp)
{
    const float dpi = static_cast<float>(vp_dpi_of(static_cast<HWND>(vp->PlatformHandleRaw)));
    const float main_dpi = static_cast<float>(vp_dpi_of(g_vp_main));
    const float r = dpi / (main_dpi > 0.0f ? main_dpi : 96.0f);
    if (r < 0.5f || r > 3.0f)
        return 1.0f;
    return std::fabs(r - 1.0f) < 0.02f ? 1.0f : r;
}

ImVec2 vp_platform_get_size(ImGuiViewport* vp)
{
    if (vp_is_screen(vp)) {
        // the canvas: as many units as the window holds at the game's pixel size on this monitor
        RECT cr{};
        HWND hwnd = static_cast<HWND>(vp->PlatformHandleRaw);
        if (hwnd != nullptr && GetClientRect(hwnd, &cr) && cr.right > 0 && cr.bottom > 0) {
            const float k = vp_screen_px_per_unit(vp);
            return ImVec2(static_cast<float>(cr.right) / k, static_cast<float>(cr.bottom) / k);
        }
        return ImGui::GetIO().DisplaySize;
    }
    HWND hwnd = static_cast<HWND>(vp->PlatformHandleRaw);
    if (hwnd == nullptr)
        return ImVec2(0.0f, 0.0f);
    RECT cr{};
    if (!GetClientRect(hwnd, &cr))
        return ImVec2(0.0f, 0.0f);
    return ImVec2(static_cast<float>(cr.right) * g_vp_unit_x, static_cast<float>(cr.bottom) * g_vp_unit_y);
}

ImVec2 vp_platform_get_fb_scale(ImGuiViewport*) { return ImVec2(1.0f, 1.0f); }

void vp_platform_set_focus(ImGuiViewport* vp)
{
    HWND hwnd = static_cast<HWND>(vp->PlatformHandleRaw);
    if (hwnd != nullptr) {
        BringWindowToTop(hwnd);
        SetForegroundWindow(hwnd);
        SetFocus(hwnd);
    }
}

bool vp_platform_get_focus(ImGuiViewport* vp)
{
    HWND hwnd = vp_is_main(vp) ? g_vp_main : static_cast<HWND>(vp->PlatformHandleRaw);
    return hwnd != nullptr && GetForegroundWindow() == hwnd;
}

bool vp_platform_get_minimized(ImGuiViewport* vp)
{
    HWND hwnd = vp_is_main(vp) ? g_vp_main : static_cast<HWND>(vp->PlatformHandleRaw);
    return hwnd != nullptr && IsIconic(hwnd);
}

void vp_platform_set_title(ImGuiViewport* vp, const char* title)
{
    HWND hwnd = static_cast<HWND>(vp->PlatformHandleRaw);
    if (hwnd != nullptr && !vp_is_main(vp)) {
        std::string text(title != nullptr ? title : "");
        const size_t hash = text.find("##");
        if (hash != std::string::npos)
            text.resize(hash);
        const std::wstring wide = utf16(text.c_str());
        SetWindowTextW(hwnd, wide.c_str());
    }
}

void vp_platform_set_alpha(ImGuiViewport* vp, float alpha)
{
    // no layered windows: a flip-model swap chain's window goes blank in one (Vanamaps fades its windows out and in)
    (void)vp, (void)alpha;
}

void vp_platform_update(ImGuiViewport* vp)
{
    // the style follows the viewport's flags (popups and tooltips have no frame, windows do)
    HWND hwnd = static_cast<HWND>(vp->PlatformHandleRaw);
    if (hwnd == nullptr || vp_is_main(vp))
        return;
    DWORD style = 0, ex = 0;
    vp_style_of(vp, &style, &ex);
    const LONG_PTR have_style = GetWindowLongPtrW(hwnd, GWL_STYLE);
    const LONG_PTR have_ex = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
    const DWORD keep_style = WS_OVERLAPPEDWINDOW | WS_POPUP;
    if ((static_cast<DWORD>(have_style) & keep_style) != (style & keep_style) ||
        (static_cast<DWORD>(have_ex) & (WS_EX_APPWINDOW | WS_EX_TOOLWINDOW | WS_EX_TOPMOST)) != ex) {
        SetWindowLongPtrW(hwnd, GWL_STYLE, (have_style & ~static_cast<LONG_PTR>(keep_style)) | style);
        SetWindowLongPtrW(hwnd, GWL_EXSTYLE, ex);
        SetWindowPos(hwnd, (ex & WS_EX_TOPMOST) != 0 ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_FRAMECHANGED);
    }
}

float vp_platform_dpi(ImGuiViewport*) { return 1.0f; }
ImVec4 vp_platform_insets(ImGuiViewport*) { return ImVec4(0.0f, 0.0f, 0.0f, 0.0f); }

bool vp_mouse_button(HWND hwnd, ImGuiViewport* vp, ImGuiIO& io, UINT message, UINT wparam_unused, LPARAM lparam)
{
    (void)wparam_unused;
    const bool down = message == WM_LBUTTONDOWN || message == WM_RBUTTONDOWN || message == WM_MBUTTONDOWN || message == WM_XBUTTONDOWN ||
                      message == WM_LBUTTONDBLCLK || message == WM_RBUTTONDBLCLK || message == WM_MBUTTONDBLCLK || message == WM_XBUTTONDBLCLK;
    const bool up = message == WM_LBUTTONUP || message == WM_RBUTTONUP || message == WM_MBUTTONUP || message == WM_XBUTTONUP;
    if (!down && !up)
        return false;
    const int button = message == WM_LBUTTONDOWN || message == WM_LBUTTONDBLCLK || message == WM_LBUTTONUP ? 0
                     : message == WM_RBUTTONDOWN || message == WM_RBUTTONDBLCLK || message == WM_RBUTTONUP ? 1
                     : message == WM_MBUTTONDOWN || message == WM_MBUTTONDBLCLK || message == WM_MBUTTONUP ? 2 : 3;
    const ImVec2 p = vp_client_abs(vp, lparam);
    if (up && GetCapture() == hwnd)
        ReleaseCapture();
    io.AddMousePosEvent(p.x, p.y);
    io.AddMouseViewportEvent(vp->ID);
    io.AddMouseButtonEvent(button, down);
    // a drag that leaves the window (ImGui's resize grip, a slider, the title bar) keeps its mouse: without this the
    // release went to whatever window was under the cursor and ImGui held the drag (the resize) forever
    if (down && GetCapture() != hwnd)
        SetCapture(hwnd);
    return true;
}

bool vp_mouse_wheel(HWND hwnd, ImGuiViewport* vp, ImGuiIO& io, UINT message, WPARAM wparam, LPARAM lparam)
{
    if (message != WM_MOUSEWHEEL && message != WM_MOUSEHWHEEL)
        return false;
    POINT sp{};
    sp.x = static_cast<LONG>(static_cast<short>(LOWORD(lparam)));
    sp.y = static_cast<LONG>(static_cast<short>(HIWORD(lparam)));
    ScreenToClient(hwnd, &sp);
    const ImVec2 p = vp_client_abs(vp, MAKELPARAM(static_cast<short>(sp.x), static_cast<short>(sp.y)));
    io.AddMousePosEvent(p.x, p.y);
    io.AddMouseViewportEvent(vp->ID);
    const float wheel = static_cast<float>(static_cast<short>(HIWORD(wparam))) / static_cast<float>(WHEEL_DELTA);
    if (message == WM_MOUSEWHEEL)
        io.AddMouseWheelEvent(0.0f, wheel);
    else
        io.AddMouseWheelEvent(-wheel, 0.0f);
    return true;
}

bool vp_key_message(HWND hwnd, ImGuiIO& io, UINT message, WPARAM wparam, LPARAM lparam)
{
    const bool down = message == WM_KEYDOWN || message == WM_SYSKEYDOWN;
    if (down || message == WM_KEYUP || message == WM_SYSKEYUP) {
        // While ImGui isn't taking the keyboard, the game's own key handling needs these (its chat line's Enter is
        // acted on in its window procedure, which this window's procedure was standing in for): hand them to the
        // game's window, whose hooks feed both ImGui and the game exactly as when it is in front
        if (!wants_keyboard() && g_vp_main != nullptr && PostMessageW(g_vp_main, message, wparam, lparam)) {
            UpdateWindow(hwnd);
            return true;
        }
        vp_key_event(io, wparam, lparam, down);
        return true;
    }
    if (message == WM_CHAR) {
        io.AddInputCharacterUTF16(static_cast<ImWchar16>(wparam));
        return true;
    }
    return false;
}

LRESULT CALLBACK vp_window_proc(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam)
{
    if (message == WM_NCCREATE) {
        const CREATESTRUCTW* cs = reinterpret_cast<const CREATESTRUCTW*>(lparam);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, cs != nullptr ? reinterpret_cast<LONG_PTR>(cs->lpCreateParams) : 0);
        return DefWindowProcW(hwnd, message, wparam, lparam);
    }
    ImGuiViewport* vp = reinterpret_cast<ImGuiViewport*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (vp == nullptr || gui_ctx() == nullptr)
        return DefWindowProcW(hwnd, message, wparam, lparam);
    switch (message) {
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: { PAINTSTRUCT ps{}; BeginPaint(hwnd, &ps); EndPaint(hwnd, &ps); return 0; }
    case WM_CLOSE: vp->PlatformRequestClose = true; return 0;
    case WM_SIZE: vp->PlatformRequestResize = true; return 0;
    case WM_MOVE: vp->PlatformRequestMove = true; return 0;
    case WM_EXITSIZEMOVE: g_vp_save_due = GetTickCount64(); return 0;
    case WM_MOUSEMOVE: {
        const ImVec2 p = vp_client_abs(vp, lparam);
        ImGuiIO& io = gui_ctx()->IO;
        io.AddMousePosEvent(p.x, p.y);
        io.AddMouseViewportEvent(vp->ID);
        return 0;
    }
    case WM_CAPTURECHANGED: {
        // the drag lost its mouse to something else: ImGui is told every button is up, or it would keep dragging
        ImGuiIO& io = gui_ctx()->IO;
        for (int b = 0; b < 3; ++b)
            io.AddMouseButtonEvent(b, false);
        return 0;
    }
    default: break;
    }
    ImGuiIO& io = gui_ctx()->IO;
    if (vp_mouse_button(hwnd, vp, io, message, static_cast<UINT>(wparam), lparam) || vp_mouse_wheel(hwnd, vp, io, message, wparam, lparam) ||
        vp_key_message(hwnd, io, message, wparam, lparam))
        return 0;
    switch (message) {
    case WM_NCHITTEST: if ((vp->Flags & ImGuiViewportFlags_NoInputs) != 0) return HTTRANSPARENT; break;
    case WM_MOUSEACTIVATE: if ((vp->Flags & ImGuiViewportFlags_NoFocusOnClick) != 0) return MA_NOACTIVATE; break;
    default: break;
    }
    return DefWindowProcW(hwnd, message, wparam, lparam);
}

void vp_platform_install()
{
    static bool installed = false;
    if (installed)
        return;
    installed = true;
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof wc;
    wc.style = CS_DBLCLKS;
    wc.lpfnWndProc = &vp_window_proc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = kVpClass;
    if (RegisterClassExW(&wc) == 0)
        log::write(L"ImGui viewports: could not register the window class");
    ImGuiPlatformIO& pio = ImGui::GetPlatformIO();
    pio.Platform_CreateWindow = &vp_platform_create;
    pio.Platform_DestroyWindow = &vp_platform_destroy;
    pio.Platform_ShowWindow = &vp_platform_show;
    pio.Platform_SetWindowPos = &vp_platform_set_pos;
    pio.Platform_GetWindowPos = &vp_platform_get_pos;
    pio.Platform_SetWindowSize = &vp_platform_set_size;
    pio.Platform_GetWindowSize = &vp_platform_get_size;
    pio.Platform_GetWindowFramebufferScale = &vp_platform_get_fb_scale;
    pio.Platform_SetWindowFocus = &vp_platform_set_focus;
    pio.Platform_GetWindowFocus = &vp_platform_get_focus;
    pio.Platform_GetWindowMinimized = &vp_platform_get_minimized;
    pio.Platform_SetWindowTitle = &vp_platform_set_title;
    pio.Platform_SetWindowAlpha = &vp_platform_set_alpha;
    pio.Platform_UpdateWindow = &vp_platform_update;
    pio.Platform_GetWindowDpiScale = &vp_platform_dpi;
    pio.Platform_GetWindowWorkAreaInsets = &vp_platform_insets;
}

BOOL CALLBACK vp_monitor_enum(HMONITOR monitor, HDC, LPRECT, LPARAM param)
{
    MONITORINFO info{};
    info.cbSize = sizeof info;
    if (!GetMonitorInfoW(monitor, &info))
        return TRUE;
    ImGuiPlatformIO& pio = *reinterpret_cast<ImGuiPlatformIO*>(param);
    ImGuiPlatformMonitor m{};
    const POINT mpos{info.rcMonitor.left, info.rcMonitor.top};
    const POINT wpos{info.rcWork.left, info.rcWork.top};
    m.MainPos = vp_to_units(mpos);
    m.MainSize = ImVec2(static_cast<float>(info.rcMonitor.right - info.rcMonitor.left) * g_vp_unit_x,
                        static_cast<float>(info.rcMonitor.bottom - info.rcMonitor.top) * g_vp_unit_y);
    m.WorkPos = vp_to_units(wpos);
    m.WorkSize = ImVec2(static_cast<float>(info.rcWork.right - info.rcWork.left) * g_vp_unit_x,
                        static_cast<float>(info.rcWork.bottom - info.rcWork.top) * g_vp_unit_y);
    m.DpiScale = 1.0f;
    m.PlatformHandle = monitor;
    pio.Monitors.push_back(m);
    return TRUE;
}

void vp_monitors_update()
{
    ImGuiPlatformIO& pio = ImGui::GetPlatformIO();
    pio.Monitors.resize(0);
    EnumDisplayMonitors(nullptr, nullptr, &vp_monitor_enum, reinterpret_cast<LPARAM>(&pio));
    if (pio.Monitors.Size == 0) {
        ImGuiPlatformMonitor m{};
        m.MainPos = ImVec2(0.0f, 0.0f);
        m.MainSize = ImGui::GetIO().DisplaySize;
        m.WorkPos = m.MainPos;
        m.WorkSize = m.MainSize;
        m.DpiScale = 1.0f;
        pio.Monitors.push_back(m);
    }
}

void vp_frame_geometry(HWND window, unsigned game_w, unsigned game_h)
{
    if (window == nullptr)
        return;
    RECT cr{};
    POINT org{0, 0};
    if (!GetClientRect(window, &cr) || cr.right <= 0 || cr.bottom <= 0 || !ClientToScreen(window, &org))
        return;
    g_vp_main = window;
    g_vp_origin = org;
    g_vp_unit_x = static_cast<float>(game_w) / static_cast<float>(cr.right);
    g_vp_unit_y = static_cast<float>(game_h) / static_cast<float>(cr.bottom);
}

void vp_monitors_maybe()
{
    const ULONGLONG now = GetTickCount64();
    if (g_vp_monitors_at != 0 && now - g_vp_monitors_at < 500)
        return;
    g_vp_monitors_at = now;
    vp_monitors_update();
}

// The mouse over one of the windows of their own (a secondary viewport), in that viewport's units: its scale is how
// many pixels its units are drawn at, so client pixels there go to units by dividing by it. False: not over one.
bool vp_mouse_units(ImVec2& out)
{
    if (!g_viewports || gui_ctx() == nullptr)
        return false;
    POINT cur{};
    if (!GetCursorPos(&cur))
        return false;
    HWND at = WindowFromPoint(cur);
    if (at == nullptr)
        return false;
    at = GetAncestor(at, GA_ROOT);
    if (at == nullptr || at == g_vp_main)
        return false;
    ImGuiViewport* vp = ImGui::FindViewportByPlatformHandle(at);
    if (vp == nullptr)
        return false;
    POINT local = cur;
    if (!ScreenToClient(at, &local))
        return false;
    if (vp_is_screen(vp)) {
        RECT cr{};
        if (!GetClientRect(at, &cr) || cr.right <= 0 || cr.bottom <= 0)
            return false;
        float k = 1.0f, ox = 0.0f, oy = 0.0f;
        vp_screen_fit(cr.right, cr.bottom, vp->Size.x, vp->Size.y, k, ox, oy);
        out = ImVec2((static_cast<float>(local.x) - ox) / k, (static_cast<float>(local.y) - oy) / k);
        return true;
    }
    out = ImVec2(vp->Pos.x + static_cast<float>(local.x) * g_vp_unit_x,
                 vp->Pos.y + static_cast<float>(local.y) * g_vp_unit_y);
    return true;
}

void vp_frame_hovered()
{
    if (g_vp_main == nullptr)
        return;
    POINT cur{};
    if (!GetCursorPos(&cur))
        return;
    HWND at = WindowFromPoint(cur);
    if (at != nullptr)
        at = GetAncestor(at, GA_ROOT);
    ImGuiID hovered = 0;
    if (at != nullptr) {
        if (at == g_vp_main) {
            hovered = ImGui::GetMainViewport()->ID;
        } else {
            ImGuiViewport* found = ImGui::FindViewportByPlatformHandle(at);
            if (found != nullptr)
                hovered = found->ID;
        }
    }
    ImGui::GetIO().AddMouseViewportEvent(hovered);
}

void vp_decide(ImGuiIO& io)
{
    if (g_viewports || g_viewports_decided)
        return;
    if (!g_viewports_asked) {
        g_viewports_decided = true;
        return;
    }
    if (vanacore_gfx_viewports_ready() == 0) {
        if (++g_vp_wait < 300)
            return; // wait for the renderer's device (a few seconds)
        g_viewports_decided = true;
        log::write(L"ImGui viewports: off (the renderer is not Direct3D 12 or 11, or its device is not up)");
        return;
    }
    vp_platform_install();
    io.ConfigFlags |= ImGuiConfigFlags_ViewportsEnable;
    io.BackendFlags |= ImGuiBackendFlags_PlatformHasViewports | ImGuiBackendFlags_RendererHasViewports | ImGuiBackendFlags_HasMouseHoveredViewport;
    io.ConfigViewportsNoDecoration = false;   // a native Windows frame: move and resize it like any window
    io.ConfigViewportsNoDefaultParent = true; // a top-level window of its own: its own taskbar button and Alt-Tab entry
    io.ConfigViewportsNoTaskBarIcon = false;
    g_viewports = true;
    g_viewports_decided = true;
    log::write(L"ImGui viewports: on ([client] imgui.viewports=1): the second screen can open an addon's window on another monitor");
}

// ---- The second screen ([client] imgui.viewports=1): one window of its own, on another monitor, that an addon's window
// can be assigned to. It holds its own viewport (one OS window, one swapchain, one place and scale), so panels in it are
// ordinary ImGui windows there: ImGui moves, resizes, overlaps and focuses them; nothing per-panel leaves the game's view.
void vp_screen_save_px()
{
    if (!g_screen_px_set)
        return;
    const std::wstring ini = vp_scales_ini();
    wchar_t v[32] = {};
    swprintf(v, 32, L"%d", g_screen_px.x); WritePrivateProfileStringW(L"screen", L"wx", v, ini.c_str());
    swprintf(v, 32, L"%d", g_screen_px.y); WritePrivateProfileStringW(L"screen", L"wy", v, ini.c_str());
    swprintf(v, 32, L"%d", g_screen_px.w); WritePrivateProfileStringW(L"screen", L"ww", v, ini.c_str());
    swprintf(v, 32, L"%d", g_screen_px.h); WritePrivateProfileStringW(L"screen", L"wh", v, ini.c_str());
}

void vp_screen_read_px()
{
    wchar_t bx[16] = {}, by[16] = {}, bw[16] = {}, bh[16] = {};
    const std::wstring ini = vp_scales_ini();
    GetPrivateProfileStringW(L"screen", L"wx", L"", bx, 16, ini.c_str());
    GetPrivateProfileStringW(L"screen", L"wy", L"", by, 16, ini.c_str());
    GetPrivateProfileStringW(L"screen", L"ww", L"", bw, 16, ini.c_str());
    GetPrivateProfileStringW(L"screen", L"wh", L"", bh, 16, ini.c_str());
    if (bx[0] == L'\0' || by[0] == L'\0' || bw[0] == L'\0' || bh[0] == L'\0')
        return;
    const int w = _wtoi(bw), h = _wtoi(bh);
    if (w < 160 || h < 120)
        return;
    g_screen_px = {static_cast<int>(_wtoi(bx)), static_cast<int>(_wtoi(by)), w, h};
    g_screen_px_set = true;
}

// the window's real rectangle now (after the player moved or resized it)
void vp_screen_remember_px()
{
    const ImGuiWindow* host = GImGui != nullptr ? ImGui::FindWindowByName(kVpScreenName) : nullptr;
    ImGuiViewport* vp = host != nullptr ? host->Viewport : nullptr;
    if (vp == nullptr || !vp_is_screen(vp) || vp->PlatformHandleRaw == nullptr)
        return;
    HWND hwnd = static_cast<HWND>(vp->PlatformHandleRaw);
    RECT outer{}, client{};
    if (GetWindowRect(hwnd, &outer) && GetClientRect(hwnd, &client) && client.right >= 160 && client.bottom >= 120) {
        g_screen_px = {outer.left, outer.top, static_cast<int>(client.right), static_cast<int>(client.bottom)};
        g_screen_px_set = true;
    }
}

UINT vp_monitor_dpi(HMONITOR mon)
{
    if (mon == nullptr)
        return 96u;
    using Fn = HRESULT(WINAPI*)(HMONITOR, int, UINT*, UINT*);
    static const Fn fn = reinterpret_cast<Fn>(reinterpret_cast<void*>(GetProcAddress(LoadLibraryW(L"shcore.dll"), "GetDpiForMonitor")));
    UINT dx = 96, dy = 96;
    if (fn != nullptr && SUCCEEDED(fn(mon, 0, &dx, &dy)) && dx >= 48)
        return dx;
    return g_vp_main != nullptr ? vp_dpi_of(g_vp_main) : 96u;
}

BOOL CALLBACK vp_other_monitor(HMONITOR mon, HDC, LPRECT, LPARAM lp)
{
    const HMONITOR game_mon = g_vp_main != nullptr ? MonitorFromWindow(g_vp_main, MONITOR_DEFAULTTONEAREST) : nullptr;
    if (mon == game_mon)
        return TRUE;
    *reinterpret_cast<HMONITOR*>(lp) = mon;
    return FALSE;
}

// first time: the other monitor, client pixels the game's own times the DPI ratio (same apparent size), centred there
void vp_screen_default_px()
{
    HMONITOR mon = nullptr;
    EnumDisplayMonitors(nullptr, nullptr, &vp_other_monitor, reinterpret_cast<LPARAM>(&mon));
    if (mon == nullptr && g_vp_main != nullptr)
        mon = MonitorFromWindow(g_vp_main, MONITOR_DEFAULTTONEAREST);
    RECT work{0, 0, 1280, 720};
    MONITORINFO mi{};
    mi.cbSize = sizeof mi;
    if (mon != nullptr && GetMonitorInfoW(mon, &mi))
        work = mi.rcWork;
    RECT game{0, 0, 1280, 720};
    if (g_vp_main != nullptr)
        GetClientRect(g_vp_main, &game);
    const float main_dpi = g_vp_main != nullptr ? static_cast<float>(vp_dpi_of(g_vp_main)) : 96.0f;
    float ratio = static_cast<float>(vp_monitor_dpi(mon)) / (main_dpi > 0.0f ? main_dpi : 96.0f);
    if (!(ratio >= 0.5f && ratio <= 3.0f))
        ratio = 1.0f;
    int cw = static_cast<int>(std::lround(static_cast<float>(game.right - game.left) * ratio));
    int ch = static_cast<int>(std::lround(static_cast<float>(game.bottom - game.top) * ratio));
    const int work_w = static_cast<int>(work.right - work.left), work_h = static_cast<int>(work.bottom - work.top);
    if (cw > work_w) cw = work_w;
    if (ch > work_h) ch = work_h;
    if (cw < 320) cw = 320;
    if (ch < 240) ch = 240;
    RECT outer{0, 0, cw, ch};
    AdjustWindowRectEx(&outer, WS_OVERLAPPEDWINDOW, FALSE, WS_EX_APPWINDOW);
    const int ow = static_cast<int>(outer.right - outer.left), oh = static_cast<int>(outer.bottom - outer.top);
    g_screen_px = {static_cast<int>(work.left + (work_w - ow) / 2), static_cast<int>(work.top + (work_h - oh) / 2), cw, ch};
    g_screen_px_set = true;
}

// put the window's client at w x h pixels (its scale: how many pixels one of the game's units is); a maximized window
// is restored first, SetWindowPos sizes don't take there
bool vp_screen_set_client_px(int w, int h)
{
    const ImGuiWindow* host = GImGui != nullptr ? ImGui::FindWindowByName(kVpScreenName) : nullptr;
    ImGuiViewport* vp = host != nullptr ? host->Viewport : nullptr;
    if (vp == nullptr || !vp_is_screen(vp) || vp->PlatformHandleRaw == nullptr)
        return false;
    HWND hwnd = static_cast<HWND>(vp->PlatformHandleRaw);
    if (w < 320) w = 320;
    if (h < 240) h = 240;
    if (IsZoomed(hwnd))
        ShowWindow(hwnd, SW_RESTORE);
    if (IsIconic(hwnd))
        ShowWindow(hwnd, SW_SHOWNOACTIVATE);
    RECT outer{0, 0, w, h};
    AdjustWindowRectEx(&outer, WS_OVERLAPPEDWINDOW, FALSE, WS_EX_APPWINDOW);
    int ow = static_cast<int>(outer.right - outer.left), oh = static_cast<int>(outer.bottom - outer.top);
    RECT cur{};
    GetWindowRect(hwnd, &cur);
    HMONITOR mon = MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi{};
    mi.cbSize = sizeof mi;
    if (mon != nullptr && GetMonitorInfoW(mon, &mi)) {
        const RECT& wk = mi.rcWork;
        // bigger than this monitor: as big as it fits, same shape (never a window larger than the screen)
        const int work_w = static_cast<int>(wk.right - wk.left), work_h = static_cast<int>(wk.bottom - wk.top);
        if (ow > work_w || oh > work_h) {
            const float f = std::min(static_cast<float>(work_w) / static_cast<float>(ow), static_cast<float>(work_h) / static_cast<float>(oh));
            w = static_cast<int>(std::lround(w * f));
            h = static_cast<int>(std::lround(h * f));
            outer = RECT{0, 0, w, h};
            AdjustWindowRectEx(&outer, WS_OVERLAPPEDWINDOW, FALSE, WS_EX_APPWINDOW);
            ow = static_cast<int>(outer.right - outer.left), oh = static_cast<int>(outer.bottom - outer.top);
        }
        if (cur.left + ow > wk.right) cur.left = wk.right - ow;
        if (cur.top + oh > wk.bottom) cur.top = wk.bottom - oh;
        if (cur.left < wk.left) cur.left = wk.left;
        if (cur.top < wk.top) cur.top = wk.top;
    }
    SetWindowPos(hwnd, nullptr, cur.left, cur.top, ow, oh, SWP_NOZORDER | SWP_NOACTIVATE);
    RECT c{};
    if (GetClientRect(hwnd, &c)) {
        g_screen_px = {static_cast<int>(cur.left), static_cast<int>(cur.top), static_cast<int>(c.right), static_cast<int>(c.bottom)};
        g_screen_px_set = true;
        vp_screen_save_px();
    }
    return true;
}

void vp_screen_save_panels()
{
    const std::wstring ini = vp_scales_ini();
    wchar_t key[24] = {};
    for (int i = 0; i < 32; ++i) {
        swprintf(key, 24, L"panel%d", i); WritePrivateProfileStringW(L"screen", key, nullptr, ini.c_str());
        swprintf(key, 24, L"spos%d", i);  WritePrivateProfileStringW(L"screen", key, nullptr, ini.c_str());
        swprintf(key, 24, L"mpos%d", i);  WritePrivateProfileStringW(L"screen", key, nullptr, ini.c_str());
    }
    int i = 0;
    for (const std::string& n : layout::screen_names()) {
        if (i >= 32)
            break;
        swprintf(key, 24, L"panel%d", i++);
        WritePrivateProfileStringW(L"screen", key, utf16(n.c_str()).c_str(), ini.c_str());
    }
}

ImVec4 g_vp_screen_bg = ImVec4(0.070f, 0.074f, 0.086f, 1.0f); // [screen] bg in config\viewports.ini ("r,g,b" 0-255)

void vp_screen_load_bg()
{
    wchar_t val[64] = {};
    GetPrivateProfileStringW(L"screen", L"bg", L"", val, 64, vp_scales_ini().c_str());
    int r = 0, g = 0, b = 0;
    if (swscanf_s(val, L"%d,%d,%d", &r, &g, &b) == 3) {
        const auto c = [](int v) { return static_cast<float>(v < 0 ? 0 : v > 255 ? 255 : v) / 255.0f; };
        g_vp_screen_bg = ImVec4(c(r), c(g), c(b), 1.0f);
    }
}

void vp_screen_save_bg()
{
    const auto c = [](float v) { const int i = static_cast<int>(std::lround(v * 255.0f)); return i < 0 ? 0 : i > 255 ? 255 : i; };
    wchar_t val[48] = {};
    swprintf(val, 48, L"%d,%d,%d", c(g_vp_screen_bg.x), c(g_vp_screen_bg.y), c(g_vp_screen_bg.z));
    WritePrivateProfileStringW(L"screen", L"bg", val, vp_scales_ini().c_str());
}

void vp_screen_load_panels()
{
    const std::wstring ini = vp_scales_ini();
    wchar_t key[24] = {};
    for (int i = 0; i < 32; ++i) {
        swprintf(key, 24, L"panel%d", i);
        wchar_t val[200] = {};
        GetPrivateProfileStringW(L"screen", key, L"", val, 200, ini.c_str());
        if (val[0] == L'\0')
            break;
        char utf8[512] = {};
        WideCharToMultiByte(CP_UTF8, 0, val, -1, utf8, static_cast<int>(sizeof utf8), nullptr, nullptr);
        layout::screen_set(utf8, true);
    }
}

// What to show for a window's name: what's before its "##", or the rest when the whole name is hidden ("##vanamaps" as
// "vanamaps"): an ImGui label starting with "##" draws nothing and is zero wide, so such a row couldn't be clicked.
std::string vp_shown_name(const char* name)
{
    if (name == nullptr)
        return {};
    const std::string full(name);
    const size_t hash = full.find("##");
    if (hash == std::string::npos)
        return full;
    std::string before = full.substr(0, hash);
    if (!before.empty())
        return before;
    std::string after = full.substr(hash + 2);
    return after.empty() ? full : after;
}

struct VpChip
{
    const std::string* nm;
    std::string label;
    float w, x, y;
};

float vp_bar_layout(std::vector<VpChip>& chips, const ImVec2& bar_at, float right, float bar_h, float row_h, float gap)
{
    const float back_w = ImGui::CalcTextSize("back").x + ImGui::GetStyle().FramePadding.x * 2.0f;
    for (const std::string& nm : layout::screen_names()) {
        if (ImGui::FindWindowByName(nm.c_str()) == nullptr)
            continue;
        const std::string shown = vp_shown_name(nm.c_str());
        char label[64] = {};
        std::snprintf(label, sizeof label, "%.22s%s", shown.c_str(), shown.size() > 22 ? "..." : "");
        chips.push_back({&nm, label, back_w + gap + ImGui::CalcTextSize(label).x, 0.0f, 0.0f});
    }
    float cx = bar_at.x, cy = bar_at.y + bar_h + 2.0f;
    for (VpChip& c : chips) {
        if (cx > bar_at.x && cx + c.w > right) {
            cx = bar_at.x;
            cy += row_h;
        }
        c.x = cx, c.y = cy;
        cx += c.w + gap;
    }
    return chips.empty() ? bar_at.y + bar_h : cy + row_h;
}

void vp_bar_chips(const std::vector<VpChip>& chips)
{
    for (const VpChip& c : chips) {
        ImGui::SetCursorScreenPos(ImVec2(c.x, c.y));
        ImGui::PushID(c.nm->c_str());
        if (ImGui::Button("back")) {
            layout::screen_set(c.nm->c_str(), false);
            float lx = 0.0f, ly = 0.0f;
            if (layout::last_main_pos(*c.nm, lx, ly)) {
                if (ImGuiWindow* w = ImGui::FindWindowByName(c.nm->c_str()))
                    w->Pos = ImVec2(lx, ly);
            }
            vp_screen_save_panels();
        }
        ImGui::SameLine();
        ImGui::TextUnformatted(c.label.c_str());
        ImGui::PopID();
    }
}

void vp_bg_popup()
{
    if (!ImGui::BeginPopup("##vp_bg"))
        return;
    ImGui::TextUnformatted("Second screen background");
    float rgbf[3] = {g_vp_screen_bg.x, g_vp_screen_bg.y, g_vp_screen_bg.z};
    if (ImGui::ColorEdit3("##vp_bg_color", rgbf, ImGuiColorEditFlags_DisplayRGB | ImGuiColorEditFlags_Uint8)) {
        g_vp_screen_bg = ImVec4(rgbf[0], rgbf[1], rgbf[2], 1.0f);
        vp_screen_save_bg();
    }
    ImGui::TextDisabled("kept in config\\viewports.ini  [screen] bg");
    ImGui::EndPopup();
}

void vp_add_panel_popup(ImGuiWindow* me, ImGuiViewport* vp, const ImVec2& display, float seat_y)
{
    const float row = ImGui::GetTextLineHeight() + 16.0f;
    for (ImGuiWindow* w : GImGui->Windows) {
        // (this runs before the addons' Begin calls this frame: a window's Active is last frame's WasActive)
        if (w == nullptr || (!w->Active && !w->WasActive) || w->Hidden || w->Name == nullptr || w->Name[0] == '\0')
            continue;
        if (w->IsFallbackWindow || (w->Flags & ImGuiWindowFlags_ChildWindow) != 0 || w == me)
            continue;
        if (std::strcmp(w->Name, kVpScreenName) == 0 || std::strncmp(w->Name, "##vp ", 5) == 0 || std::strcmp(w->Name, "Debug##Default") == 0)
            continue;
        if (layout::screen_is(w->Name))
            continue;
        const std::string shown = vp_shown_name(w->Name);
        ImGui::PushID(w->Name);
        if (ImGui::Selectable(shown.c_str(), false, 0, ImVec2(0.0f, row))) {
            layout::screen_set(w->Name, true);
            // a window whose place is outside the canvas: bring it in
            const ImVec2 canvas = vp != nullptr ? vp->Size : display;
            if (w->Pos.x < 0.0f || w->Pos.y < 0.0f || w->Pos.x > canvas.x - 80.0f || w->Pos.y > canvas.y - 60.0f)
                w->Pos = ImVec2(48.0f, seat_y);
            vp_screen_save_panels();
        }
        ImGui::PopID();
    }
    ImGui::EndPopup();
}

void vp_screen_base_px(int& base_w, int& base_h, float& ratio, ImGuiViewport* vp);

void vp_scale_controls(ImGuiViewport* vp, ImGuiWindow* me, const ImVec2& display, float seat_y)
{
    int base_w = 1280, base_h = 720;
    float ratio = 1.0f;
    vp_screen_base_px(base_w, base_h, ratio, vp);
    char pct[24] = {};
    std::snprintf(pct, sizeof pct, "%d%%", g_screen_px.w > 0 ? static_cast<int>(std::lround(100.0 * g_screen_px.w / base_w)) : 100);
    if (ImGui::Button("-"))
        vp_screen_set_client_px(g_screen_px.w * 10 / 11, g_screen_px.h * 10 / 11);
    ImGui::SameLine();
    if (ImGui::Button(pct))
        vp_screen_set_client_px(base_w, base_h); // 100%: the game's text size on this monitor
    ImGui::SameLine();
    if (ImGui::Button("+"))
        vp_screen_set_client_px(g_screen_px.w * 11 / 10, g_screen_px.h * 11 / 10);
    ImGui::SameLine();
    if (ImGui::Button("match DPI")) {
        vp_screen_set_client_px(base_w, base_h);
        log::write(L"ImGui viewports: second screen DPI ratio %.2f (dpi %u / %u): client %dx%d", ratio,
                   vp_dpi_of(static_cast<HWND>(vp->PlatformHandleRaw)), vp_dpi_of(g_vp_main), g_screen_px.w, g_screen_px.h);
    }
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("100%: the game's text size on this monitor (its pixels times this monitor's DPI over the game's); the window keeps its own shape and holds more or less of the plane");
    ImGui::SameLine();
    if (ImGui::Button("background..."))
        ImGui::OpenPopup("##vp_bg");
    vp_bg_popup();
    ImGui::SameLine();
    if (ImGui::Button("add panel..."))
        ImGui::OpenPopup("##vp_add_panel");
    ImGui::SetNextWindowSizeConstraints(ImVec2(340.0f, 0.0f), ImVec2(700.0f, 1800.0f));
    if (ImGui::BeginPopup("##vp_add_panel"))
        vp_add_panel_popup(me, vp, display, seat_y);
}

void vp_screen_base_px(int& base_w, int& base_h, float& ratio, ImGuiViewport* vp)
{
    RECT mainc{};
    if (g_vp_main != nullptr)
        GetClientRect(g_vp_main, &mainc);
    ratio = vp_dpi_ratio_for(vp);
    base_w = mainc.right > 0 ? static_cast<int>(std::lround(mainc.right * ratio)) : 1280;
    base_h = mainc.bottom > 0 ? static_cast<int>(std::lround(mainc.bottom * ratio)) : 720;
}

void vp_screen_bar(ImGuiViewportP* vp, ImGuiWindow* me, const ImVec2& display);

void vp_screen_host_window()
{
    if (!g_viewports || GImGui == nullptr)
        return;
    if (!g_vp_screen_loaded) {
        g_vp_screen_loaded = true;
        vp_screen_load_panels();
        vp_screen_load_bg();
    }
    if (g_vp_save_due != 0) {
        g_vp_save_due = 0;
        vp_screen_remember_px();
        vp_screen_save_px();
    }
    const ImVec2 display = ImGui::GetIO().DisplaySize;
    if (display.x <= 0.0f || display.y <= 0.0f)
        return;
    ImGuiWindow* host = ImGui::FindWindowByName(kVpScreenName);
    if (layout::screen_viewport() != 0 &&
        (host == nullptr || host->Viewport == nullptr || host->Viewport == ImGui::GetMainViewport() || host->Viewport->ID != layout::screen_viewport()))
        layout::screen_viewport(0); // gone: make it again
    const bool creating = layout::screen_viewport() == 0;
    if (!creating && host != nullptr && host != GImGui->CurrentWindow)
        ImGui::BringWindowToDisplayBack(host); // (the plane-covering host stays under every panel: old ones too)
    if (creating) {
        // first frame outside the game's plane, so ImGui gives it a viewport of its own; from then on it covers the plane
        // (0,0)..DisplaySize in that viewport, drawn into its own window at its own pixel size
        ImGui::SetNextWindowPos(ImVec2(display.x + 64.0f, 64.0f), ImGuiCond_Always);
        ImGui::SetNextWindowSize(ImVec2(480.0f, 320.0f), ImGuiCond_Always);
    } else {
        ImVec2 canvas = display;
        for (const ImGuiViewport* v : GImGui->Viewports)
            if (v != nullptr && v->ID == layout::screen_viewport() && v->Size.x > 0.0f && v->Size.y > 0.0f)
                canvas = v->Size;
        ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f), ImGuiCond_Always);
        ImGui::SetNextWindowSize(canvas, ImGuiCond_Always);
        ImGui::SetNextWindowViewport(layout::screen_viewport());
    }
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(6.0f, 5.0f));
    ImGui::PushStyleColor(ImGuiCol_WindowBg, g_vp_screen_bg);
    if (ImGui::Begin(kVpScreenName, nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize |
                                              ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoScrollbar |
                                              ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav |
                                              ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoBringToFrontOnFocus)) {
        ImGuiWindow* me = GImGui->CurrentWindow;
        ImGuiViewportP* vp = me != nullptr ? me->Viewport : nullptr;
        if (creating && vp != nullptr && vp != ImGui::GetMainViewport()) {
            layout::screen_viewport(vp->ID);
            log::write(L"ImGui viewports: the second screen is open (viewport %08X)", static_cast<unsigned>(vp->ID));
        }
        if (vp != nullptr && vp != ImGui::GetMainViewport() && layout::screen_viewport() == vp->ID)
            vp_screen_bar(vp, me, display);
    }
    ImGui::End();
    ImGui::PopStyleColor();
    ImGui::PopStyleVar();
}

void vp_screen_bar(ImGuiViewportP* vp, ImGuiWindow* me, const ImVec2& display)
{
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(12.0f, 9.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(9.0f, 8.0f));
    ImDrawList* bar = ImGui::GetWindowDrawList();
    const ImVec2 bar_at = ImGui::GetCursorScreenPos();
    const float right = bar_at.x + ImGui::GetContentRegionAvail().x;
    const float bar_h = ImGui::GetFrameHeight() + 3.0f;
    const float row_h = ImGui::GetFrameHeight() + 4.0f;
    const float gap = ImGui::GetStyle().ItemSpacing.x;
    std::vector<VpChip> chips;
    const float chips_bottom = vp_bar_layout(chips, bar_at, right, bar_h, row_h, gap);
    layout::screen_bar(chips_bottom);
    const auto lift = [](float v) { const float w = v * 1.35f + 0.035f; return w > 1.0f ? 1.0f : w; };
    bar->AddRectFilled(bar_at, ImVec2(right, chips_bottom),
                       ImGui::ColorConvertFloat4ToU32(ImVec4(lift(g_vp_screen_bg.x), lift(g_vp_screen_bg.y), lift(g_vp_screen_bg.z), 1.0f)));
    vp_scale_controls(vp, me, display, chips_bottom - bar_at.y + 12.0f);
    vp_bar_chips(chips);
    ImGui::PopStyleVar(2);
}

void vp_screen_panel_viewports()
{
    if (layout::screen_viewport() == 0)
        return;
    ImGuiViewportP* svp = nullptr;
    for (ImGuiViewport* v : GImGui->Viewports)
        if (v != nullptr && v->ID == layout::screen_viewport())
            svp = static_cast<ImGuiViewportP*>(v);
    if (svp == nullptr)
        return;
    // every assigned panel lives in the screen's viewport (whether or not its addon's Begin goes through the layout layer)
    for (const std::string& nm : layout::screen_names()) {
        ImGuiWindow* w = ImGui::FindWindowByName(nm.c_str());
        if (w != nullptr && (w->Active || w->WasActive) && w->Viewport != nullptr && w->Viewport != svp)
            ImGui::SetWindowViewport(w, svp);
    }
}

void vp_screen_frame()
{
    vp_screen_host_window();
    vp_screen_panel_viewports();
}

void present_viewports()
{
    if (!g_viewports || gui_ctx() == nullptr || vanacore_gfx_viewports_ready() == 0)
        return;
    ImGuiPlatformIO& pio = ImGui::GetPlatformIO();
    for (int i = 1; i < pio.Viewports.Size; ++i) {
        ImGuiViewport* vp = pio.Viewports[i];
        if (vp == nullptr || vp->PlatformHandleRaw == nullptr || (vp->Flags & ImGuiViewportFlags_IsMinimized) != 0)
            continue;
        HWND hwnd = static_cast<HWND>(vp->PlatformHandleRaw);
        RECT cr{};
        if (!IsWindow(hwnd) || !GetClientRect(hwnd, &cr) || cr.right <= 0 || cr.bottom <= 0)
            continue;
        const uint32_t cw = static_cast<uint32_t>(cr.right), ch = static_cast<uint32_t>(cr.bottom);
        VanaVpDraw out{};
        out.clear[0] = g_vp_screen_bg.x, out.clear[1] = g_vp_screen_bg.y, out.clear[2] = g_vp_screen_bg.z, out.clear[3] = 1.0f;
        std::vector<VanaVpVert> verts;
        std::vector<uint16_t> idx;
        std::vector<VanaVpCmd> cmds;
        const ImDrawData* dd = vp->DrawData;
        if (dd != nullptr && dd->Valid && dd->CmdListsCount > 0 && dd->DisplaySize.x > 0.0f && dd->DisplaySize.y > 0.0f) {
            const ImVec2 dp = dd->DisplayPos;
            // the screen keeps the game's shape: one scale for both axes, centred, bars beside it when the window is
            // another shape (a turned monitor)
            float sx = static_cast<float>(cw) / dd->DisplaySize.x, sy = static_cast<float>(ch) / dd->DisplaySize.y;
            float ox = 0.0f, oy = 0.0f;
            if (vp_is_screen(vp)) {
                sx = std::min(sx, sy);
                sy = sx;
                ox = (static_cast<float>(cw) - dd->DisplaySize.x * sx) * 0.5f;
                oy = (static_cast<float>(ch) - dd->DisplaySize.y * sy) * 0.5f;
            }
            verts.reserve(static_cast<size_t>(dd->TotalVtxCount));
            idx.reserve(static_cast<size_t>(dd->TotalIdxCount));
            for (int n = 0; n < dd->CmdListsCount; ++n) {
                const ImDrawList* list = dd->CmdLists[n];
                const uint32_t vbase = static_cast<uint32_t>(verts.size()), ibase = static_cast<uint32_t>(idx.size());
                for (int v = 0; v < list->VtxBuffer.Size; ++v) {
                    const ImDrawVert& from = list->VtxBuffer.Data[v];
                    VanaVpVert o{};
                    const float lx = (from.pos.x - dp.x) * sx + ox, ly = (from.pos.y - dp.y) * sy + oy;
                    o.x = lx / static_cast<float>(cw) * 2.0f - 1.0f;
                    o.y = 1.0f - ly / static_cast<float>(ch) * 2.0f;
                    o.u = from.uv.x, o.v = from.uv.y;
                    o.r = static_cast<float>(from.col & 0xFF) / 255.0f;
                    o.g = static_cast<float>((from.col >> 8) & 0xFF) / 255.0f;
                    o.b = static_cast<float>((from.col >> 16) & 0xFF) / 255.0f;
                    o.a = static_cast<float>((from.col >> 24) & 0xFF) / 255.0f;
                    verts.push_back(o);
                }
                for (int k = 0; k < list->IdxBuffer.Size; ++k)
                    idx.push_back(static_cast<uint16_t>(list->IdxBuffer.Data[k]));
                for (const ImDrawCmd& cmd : list->CmdBuffer) {
                    if (cmd.UserCallback != nullptr || cmd.ElemCount == 0)
                        continue;
                    const ImTextureID id = cmd.TexRef._TexData != nullptr ? cmd.TexRef._TexData->TexID : cmd.TexRef._TexID;
                    if (id == 0 || id == ImTextureID_Invalid)
                        continue;
                    void* tex = vanacore_gfx_texture_gpu(reinterpret_cast<void*>(static_cast<std::uintptr_t>(id)));
                    if (tex == nullptr)
                        continue;
                    VanaVpCmd c{};
                    c.clip[0] = (cmd.ClipRect.x - dp.x) * sx + ox;
                    c.clip[1] = (cmd.ClipRect.y - dp.y) * sy + oy;
                    c.clip[2] = (cmd.ClipRect.z - dp.x) * sx + ox;
                    c.clip[3] = (cmd.ClipRect.w - dp.y) * sy + oy;
                    c.idx_offset = ibase + cmd.IdxOffset;
                    c.elem_count = cmd.ElemCount;
                    c.vtx_offset = vbase + cmd.VtxOffset;
                    c.tex = tex;
                    cmds.push_back(c);
                }
            }
        }
        out.verts = verts.empty() ? nullptr : verts.data();
        out.nverts = static_cast<uint32_t>(verts.size());
        out.vtx_stride = sizeof(VanaVpVert);
        out.indices = idx.empty() ? nullptr : idx.data();
        out.nindices = static_cast<uint32_t>(idx.size());
        out.cmds = cmds.empty() ? nullptr : cmds.data();
        out.ncmds = static_cast<uint32_t>(cmds.size());
        vanacore_gfx_viewport_present(&out, static_cast<void*>(hwnd), cw, ch);
    }
}

// Turning [client] imgui.viewports off while the game runs: close the screen and put every panel back in the game,
// where it last rested there; the saved panel list (config\viewports.ini) stays, so turning it on again brings them
// back. Called at the start of a frame (begin_frame), before NewFrame.
void vp_screen_teardown()
{
    ImGuiViewport* main_vp = ImGui::GetMainViewport();
    const ImGuiID sid = layout::screen_viewport();
    ImGuiViewportP* svp = nullptr;
    for (ImGuiViewport* v : GImGui->Viewports)
        if (v != nullptr && ((sid != 0 && v->ID == sid) || vp_is_screen(v)))
            svp = static_cast<ImGuiViewportP*>(v);
    const std::set<std::string> names = layout::screen_names();
    for (const std::string& nm : names) {
        const char* name = nm.c_str();
        if (ImGuiWindow* w = ImGui::FindWindowByName(name)) {
            float lx = 0.0f, ly = 0.0f;
            if (layout::last_main_pos(nm, lx, ly))
                w->Pos = ImVec2(lx, ly);
            if (main_vp != nullptr && w->Viewport != nullptr && w->Viewport != main_vp)
                ImGui::SetWindowViewport(w, static_cast<ImGuiViewportP*>(main_vp));
        }
        layout::screen_set(name, false);
    }
    ImGuiWindow* host = ImGui::FindWindowByName(kVpScreenName);
    if (host != nullptr && main_vp != nullptr && host->Viewport != nullptr && host->Viewport != main_vp)
        ImGui::SetWindowViewport(host, static_cast<ImGuiViewportP*>(main_vp));
    if (svp != nullptr && svp->PlatformWindowCreated)
        ImGui::DestroyPlatformWindow(svp);
    layout::screen_viewport(0);
    g_vp_screen_loaded = false;
    g_vp_save_due = 0;
}

void vp_live_impl(ImGuiIO& io)
{
    if (!g_viewports || g_viewports_asked)
        return;
    vp_screen_teardown();
    g_viewports = false;
    g_viewports_decided = true;
    io.ConfigFlags &= ~ImGuiConfigFlags_ViewportsEnable;
    io.BackendFlags &= ~(ImGuiBackendFlags_PlatformHasViewports | ImGuiBackendFlags_RendererHasViewports |
                         ImGuiBackendFlags_HasMouseHoveredViewport);
    log::write(L"ImGui viewports: off ([client] imgui.viewports=0): the second screen is closed, its panels are back in the game");
}

// [client] imgui.viewports was read again after vanacore.ini changed (/vana, the launcher): on applies from the
// next frame (vp_decide), off from the next frame's start (vp_live_impl). Any thread that may change the ini.
void viewports_reload(const wchar_t* ini)
{
    if (ini == nullptr || gui_ctx() == nullptr)
        return;
    const bool asked = GetPrivateProfileIntW(L"client", L"imgui.viewports", 0, ini) != 0;
    if (asked == g_viewports_asked)
        return;
    g_viewports_asked = asked;
    if (asked) {
        g_viewports_decided = false;
        g_vp_wait = 0;
    }
}

} // namespace vp_detail

bool vp_detached(const ImGuiWindow* window) { return vp_detail::vp_detached(window); }
void vp_decide(ImGuiIO& io) { vp_detail::vp_decide(io); }
void vp_frame_geometry(HWND window, unsigned game_w, unsigned game_h) { vp_detail::vp_frame_geometry(window, game_w, game_h); }
void vp_monitors_maybe() { vp_detail::vp_monitors_maybe(); }
void vp_frame_hovered() { vp_detail::vp_frame_hovered(); }
bool vp_mouse_units(ImVec2& out) { return vp_detail::vp_mouse_units(out); }
void vp_screen_frame() { vp_detail::vp_screen_frame(); }
void present_viewports() { vp_detail::present_viewports(); }
void vp_live(ImGuiIO& io) { vp_detail::vp_live_impl(io); }
void viewports_reload(const wchar_t* ini) { vp_detail::viewports_reload(ini); }

} // namespace vanacore::gui
