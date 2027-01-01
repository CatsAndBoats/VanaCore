#include "gui.hpp"

#include <imgui.h>
#include <imgui_internal.h>

#include <algorithm>
#include <atomic>
#include <cfloat>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <unordered_map>
#include <mutex>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <vanacore/encoding.hpp>
#include <vanacore/files.hpp>

#include "addonbox.hpp"
#include "backdrop.hpp"
#include "../gfx/vanacore_gfx.h"
#include "camera.hpp"
#include "cutscene.hpp"
#include "d3d8.hpp"
#include "hideui.hpp"
#include "imgui_legacy.hpp"
#include "layout.hpp"
#include "mapwin.hpp"
#include "log.hpp"
#include "mousespace.hpp"
#include "ownspace.hpp"

// ImGui's failed checks (imconfig.h): logged once each, then ImGui carries on as Ashita's does.
void vanacore_imgui_assert(const char* expression, const char* file, int line)
{
    static std::mutex lock;
    static std::set<std::string> seen;
    const char* name = std::strrchr(file, '\\');
    char where[512];
    std::snprintf(where, sizeof where, "%s:%d: %s", name != nullptr ? name + 1 : file, line, expression);
    {
        const std::lock_guard guard(lock);
        if (seen.size() >= 64 || !seen.insert(where).second)
            return;
    }
    vanacore::log::write(L"ImGui: check failed (a plugin or addon used it wrongly?): %hs", where);
}

namespace vanacore::gui {
namespace {

using files::is_file;
using d3d8::call;
namespace slot = d3d8::slot;

std::wstring g_install;     // VanaCore's folder, trailing backslash
std::wstring g_settings;    // the settings file the game reads ([client] imgui.font)
std::string g_ini_file;     // config\imgui.ini or the account's own (layout_own.h), UTF-8 (ImGui keeps the pointer)
ImGuiContext* g_context = nullptr;
bool g_visible = true;
bool g_in_frame = false;

// Drawn and taking the mouse and keyboard: visible (IGuiManager's), and the game's interface not hidden by the player
// ([ui] hide.key, the game's own key). Hidden by an addon (Balloon's cinematic mode) its ImGui windows stay up, as Ashita
// has them: Balloon's balloon is one, and went at once in every cutscene and most NPC talks (reported 2026-12-08)
bool shown()
{
    return g_visible && !hideui::hidden_by_player();
}

void* g_device = nullptr;
bool g_fonts_added = false;     // the atlas's fonts are in (Ashita's, or ImGui's own if those failed)
bool g_texture_failed = false;  // a texture couldn't be made on this device: logged once

LARGE_INTEGER g_frequency{};
LARGE_INTEGER g_last{};
int g_cursor = ImGuiMouseCursor_Arrow; // the cursor shape last set

// The mouse's buttons and keys, from messages, through ImGui's input queue (a press and its release
// inside one frame still reads as a click).
constexpr int kButtons = 5;
unsigned g_taken = 0;           // presses ImGui took (over its windows), not yet let go
unsigned g_taken_own = 0;       // ... those over VanaCore's own (own_at)
bool g_last_own = false;        // the last message on_mouse took was over one of those (taken_by_own)
std::string g_taken_owner[kButtons]; // ... whose window each was over (owner_at)
std::string g_last_owner;       // whose window the last message on_mouse took was over (taken_by)
bool g_keys_taken[256] = {};    // key presses ImGui took: their releases are its too
BYTE g_lead = 0;                // the first byte of a double-byte character (an ANSI window's WM_CHAR)

// What the mouse hook and DirectInput see (any thread): where ImGui's windows take the mouse.
SRWLOCK g_rects_lock = SRWLOCK_INIT;
std::vector<RECT> g_rects;
std::vector<std::string> g_rects_owner; // whose each of g_rects is (owner_of_window)
bool g_capture_all = false; // a popup is open: a click anywhere is ImGui's (it closes the popup)
std::string g_capture_owner; // ... whose
std::vector<RECT> g_covered; // the game's windows drawn over ImGui's (set_covered): the mouse there is the game's
std::vector<RECT> g_rects_own; // those of g_rects that are VanaCore's own windows', which are over the game's (draw_own_over)
std::vector<bool> g_rects_front; // each of g_rects: VanaCore's own (its windows, take_mouse's), over addons' boxes for the mouse (own_at)
std::vector<RECT> g_taken_rects; // take_mouse's this frame (game thread), published with the windows'
std::atomic<bool> g_wants_keyboard{false};
std::atomic<int> g_gamepad_frames{0}; // frames left of vana.gamepad.nav(true)
std::atomic<bool> g_nav_hidden{false}; // the window it moves in is hidden by a cutscene: the controller is the game's

// ---- ImGui viewports: a window dragged out of the game, in a window of its own on any monitor ---------------------
// [client] imgui.viewports=1, Direct3D 12's renderer only. ImGui's units stay the game's pixels anchored at the main
// window's client origin (the main viewport's Pos is (0, 0)), so addon positions and the mouse are as they always were;
// a secondary window's client pixels are those units times g_vp_unit (the game's pixels in one client pixel).
bool g_viewports_asked = false;   // [client] imgui.viewports=1
bool g_viewports = false;         // on: the renderer is Direct3D 12, its device up
bool g_viewports_decided = false;
int g_vp_wait = 0;                // frames waited for the renderer's device
float g_vp_unit_x = 1.0f, g_vp_unit_y = 1.0f; // ImGui units in one client pixel of any of the windows
POINT g_vp_origin{0, 0};          // the main window's client origin on screen (physical pixels)
HWND g_vp_main = nullptr;         // the game's window (begin_frame)
ULONGLONG g_vp_monitors_at = 0;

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

// (x, y), in the game's pixels, over a game window drawn over ImGui's and not over one of VanaCore's own there. The lock held.
bool over_game_window(float x, float y)
{
    const auto in = [&](const RECT& r) { return x >= r.left && x < r.right && y >= r.top && y < r.bottom; };
    return std::any_of(g_covered.begin(), g_covered.end(), in) && std::none_of(g_rects_own.begin(), g_rects_own.end(), in);
}

// ... with no popup open. Takes the lock.
bool covered(float x, float y)
{
    AcquireSRWLockShared(&g_rects_lock);
    const bool over = !g_capture_all && over_game_window(x, y);
    ReleaseSRWLockShared(&g_rects_lock);
    return over;
}

// The game's pixels to an interface pixel, each way (begin_frame): ImGui's space over the interface's, which the mouse
// messages and what's drawn are in. 1 when they're the same size. Any thread.
std::atomic<float> g_game_per_ui_x{1.0f};
std::atomic<float> g_game_per_ui_y{1.0f};

// ImGui's own IME placement (the composition window at the text box), given the box in the window's client pixels rather
// than ImGui's, which are the game's.
void (*g_default_ime)(ImGuiContext*, ImGuiViewport*, ImGuiPlatformImeData*) = nullptr;

void set_ime_data(ImGuiContext* context, ImGuiViewport* viewport, ImGuiPlatformImeData* data)
{
    ImGuiPlatformImeData scaled = *data;
    if (g_viewports && viewport != nullptr && viewport->ID != ImGui::GetMainViewport()->ID) {
        // a secondary window: ImGui's units to its client pixels (the default handler takes viewport -> Pos off again)
        const float ux = g_vp_unit_x > 0 ? g_vp_unit_x : 1.0f, uy = g_vp_unit_y > 0 ? g_vp_unit_y : 1.0f;
        scaled.InputPos = ImVec2(viewport->Pos.x + (data->InputPos.x - viewport->Pos.x) / ux,
                                 viewport->Pos.y + (data->InputPos.y - viewport->Pos.y) / uy);
        scaled.InputLineHeight = data->InputLineHeight / uy;
        if (g_default_ime != nullptr)
            g_default_ime(context, viewport, &scaled);
        return;
    }
    RECT client{};
    const HWND window = static_cast<HWND>(viewport->PlatformHandleRaw);
    const ImVec2 size = context->IO.DisplaySize;
    // the text box as it's drawn (an own addon's window, or a scaled one)
    if (context->ActiveIdWindow != nullptr) {
        ImVec2 end(data->InputPos.x, data->InputPos.y + data->InputLineHeight);
        layout::visual_rect(context->ActiveIdWindow, scaled.InputPos.x, scaled.InputPos.y, end.x, end.y);
        scaled.InputLineHeight = end.y - scaled.InputPos.y;
    }
    if (window != nullptr && size.x > 0 && size.y > 0 && GetClientRect(window, &client)) {
        const float sx = static_cast<float>(client.right) / size.x, sy = static_cast<float>(client.bottom) / size.y;
        scaled.InputPos = ImVec2(scaled.InputPos.x * sx, scaled.InputPos.y * sy);
        scaled.InputLineHeight *= sy;
    }
    g_default_ime(context, viewport, &scaled);
}

using encoding::narrow;

// [client] imgui.font as the settings file has it: the file the text draws in instead of Agave ("" is Agave).
std::wstring font_setting()
{
    wchar_t value[MAX_PATH] = {};
    if (!g_settings.empty())
        GetPrivateProfileStringW(L"client", L"imgui.font", L"", value, MAX_PATH, g_settings.c_str());
    return value;
}

// The font file a [client] imgui.font names: a full path as it is, else a file name looked for in fonts\imgui\, fonts\, the
// fonts Windows installs for one user and Windows' own. "" when it isn't there.
std::wstring find_font(const std::wstring& name)
{
    if (name.find(L':') != std::wstring::npos || name.compare(0, 2, L"\\\\") == 0)
        return is_file(name) ? name : std::wstring();
    std::vector<std::wstring> folders = {g_install + L"fonts\\imgui\\", g_install + L"fonts\\"};
    wchar_t path[MAX_PATH] = {};
    const DWORD own = GetEnvironmentVariableW(L"LOCALAPPDATA", path, MAX_PATH);
    if (own > 0 && own < MAX_PATH)
        folders.push_back(std::wstring(path) + L"\\Microsoft\\Windows\\Fonts\\");
    const UINT windows = GetWindowsDirectoryW(path, MAX_PATH);
    if (windows > 0 && windows < MAX_PATH)
        folders.push_back(std::wstring(path) + L"\\Fonts\\");
    for (const std::wstring& folder : folders) {
        if (is_file(folder + name))
            return folder + name;
    }
    return {};
}

// Ashita's fonts (GuiManager::PrepareFonts): Agave at 18 (the default), 24 and 32 px, each with Font
// Awesome 6's regular, brands and solid icons merged in, in that order (the first to have a
// character draws it), set 4 px apart from the text and 1 px lower. Not oversampled as Ashita's are:
// with every glyph on whole pixels it changes nothing but the texture's size. Each font draws at any
// size (ImGui 1.92 bakes glyphs as they're needed). [client] imgui.font puts another font in Agave's place (the icons
// stay), as a file name or a full path.
void add_fonts(ImGuiIO& io)
{
    static const ImWchar kIcons[] = {0xE005, 0xF8FF, 0};
    static const ImWchar kBrands[] = {0xE007, 0xF8E8, 0};
    const std::wstring folder = g_install + L"fonts\\imgui\\";
    const std::wstring agave = folder + L"Agave-Regular.ttf";
    struct Icons {
        const wchar_t* file;
        const ImWchar* ranges;
    };
    const Icons icons[] = {{L"fa-regular-400.ttf", kIcons}, {L"fa-brands-400.ttf", kBrands}, {L"fa-solid-900.ttf", kIcons}};
    // the text font at each size with the icons merged in; false when it can't be added (nothing is)
    const auto add_set = [&](const std::wstring& text) {
        std::wstring stem = text.substr(text.find_last_of(L'\\') + 1);
        stem.erase(std::min(stem.rfind(L'.'), stem.size())); // the extension off (none: all of it stays)
        std::replace(stem.begin(), stem.end(), L'-', L'_'); // Agave-Regular.ttf: "Agave_Regular, 18px", as Ashita's
        for (const float size : {18.0f, 24.0f, 32.0f}) {
            ImFontConfig config;
            config.PixelSnapH = true;
            config.OversampleH = 1; // snapped to whole pixels: more would only grow the texture (3x)
            std::snprintf(config.Name, sizeof config.Name, "%s, %.0fpx", narrow(stem).c_str(), size);
            if (io.Fonts->AddFontFromFileTTF(narrow(text).c_str(), size, &config) == nullptr) {
                if (size == 18.0f)
                    return false;
                continue;
            }
            for (const Icons& set : icons) {
                const std::wstring file = folder + set.file;
                if (!is_file(file))
                    continue;
                ImFontConfig merge;
                merge.MergeMode = true;
                merge.PixelSnapH = true;
                merge.OversampleH = 1;
                merge.GlyphExtraAdvanceX = 4.0f;
                merge.GlyphOffset = ImVec2(0.0f, 1.0f);
                io.Fonts->AddFontFromFileTTF(narrow(file).c_str(), size, &merge, set.ranges);
            }
        }
        return true;
    };
    bool added = false;
    const std::wstring setting = font_setting();
    if (!setting.empty()) {
        const std::wstring chosen = find_font(setting);
        added = !chosen.empty() && add_set(chosen);
        if (added)
            log::write(L"ImGui: font %ls ([client] imgui.font=%ls)", chosen.c_str(), setting.c_str());
        else
            log::write(L"ImGui: [client] imgui.font=%ls isn't a font file that can be loaded: Agave instead", setting.c_str());
    }
    if (!added && is_file(agave))
        add_set(agave);
    if (io.Fonts->Fonts.empty()) {
        log::write(L"ImGui: no %ls: ImGui's own font (ProggyClean) instead", agave.c_str());
        io.Fonts->AddFontDefault();
    }
    g_fonts_added = true;
}

// ---- Textures, as ImGui asks for them (the font atlas: ImGuiBackendFlags_RendererHasTextures) -----

// ImGui's RGBA pixels (a rectangle of the texture) into Direct3D's A8R8G8B8 (B, G, R, A).
void copy_pixels(ImTextureData& tex, int x, int y, int w, int h, BYTE* to, int pitch)
{
    for (int row = 0; row < h; ++row) {
        const auto* from = static_cast<const std::uint32_t*>(tex.GetPixelsAt(x, y + row));
        auto* out = reinterpret_cast<std::uint32_t*>(to + row * pitch);
        for (int col = 0; col < w; ++col) {
            const std::uint32_t c = from[col];
            out[col] = (c & 0xFF00FF00u) | ((c & 0x00FF0000u) >> 16) | ((c & 0x000000FFu) << 16);
        }
    }
}

void* texture_of(const ImTextureData& tex)
{
    return reinterpret_cast<void*>(static_cast<std::uintptr_t>(tex.TexID));
}

void update_texture(void* device, ImTextureData* tex)
{
    if (tex->Status == ImTextureStatus_WantCreate) {
        void* texture = nullptr;
        if (tex->Format != ImTextureFormat_RGBA32 ||
            FAILED(call(device, slot::CreateTexture, static_cast<UINT>(tex->Width), static_cast<UINT>(tex->Height), 1u, DWORD{0},
                        d3d8::kFormatA8R8G8B8, d3d8::kPoolManaged, &texture))) {
            if (!std::exchange(g_texture_failed, true))
                log::write(L"ImGui: couldn't make a %dx%d texture", tex->Width, tex->Height);
            return; // asked for again next frame
        }
        d3d8::LockedRect locked{};
        if (SUCCEEDED(call(texture, slot::TextureLockRect, 0u, &locked, static_cast<const RECT*>(nullptr), DWORD{0}))) {
            copy_pixels(*tex, 0, 0, tex->Width, tex->Height, static_cast<BYTE*>(locked.bits), locked.pitch);
            call(texture, slot::TextureUnlockRect, 0u);
        }
        tex->SetTexID(static_cast<ImTextureID>(reinterpret_cast<std::uintptr_t>(texture)));
        tex->SetStatus(ImTextureStatus_OK);
    } else if (tex->Status == ImTextureStatus_WantUpdates) {
        void* texture = texture_of(*tex);
        const RECT area{tex->UpdateRect.x, tex->UpdateRect.y, tex->UpdateRect.x + tex->UpdateRect.w, tex->UpdateRect.y + tex->UpdateRect.h};
        d3d8::LockedRect locked{};
        if (texture != nullptr && SUCCEEDED(call(texture, slot::TextureLockRect, 0u, &locked, &area, DWORD{0}))) {
            for (const ImTextureRect& r : tex->Updates)
                copy_pixels(*tex, r.x, r.y, r.w, r.h,
                            static_cast<BYTE*>(locked.bits) + (r.y - area.top) * locked.pitch + (r.x - area.left) * 4, locked.pitch);
            call(texture, slot::TextureUnlockRect, 0u);
        }
        tex->SetStatus(ImTextureStatus_OK);
    } else if (tex->Status == ImTextureStatus_WantDestroy) {
        if (void* texture = texture_of(*tex))
            call<ULONG>(texture, slot::Release);
        tex->SetTexID(ImTextureID_Invalid);
        tex->SetStatus(ImTextureStatus_Destroyed); // made again on the next device, if it's still used
    }
}

// Every texture ImGui made: gone with the device.
void release_textures()
{
    if (g_context == nullptr)
        return;
    for (ImTextureData* tex : ImGui::GetPlatformIO().Textures) {
        if (tex->RefCount != 1 || tex->TexID == ImTextureID_Invalid)
            continue;
        tex->SetStatus(ImTextureStatus_WantDestroy);
        update_texture(nullptr, tex);
    }
}

// Where the mouse is, in interface pixels (the window's client area may be another size).
ImVec2 mouse_position(HWND window, unsigned width, unsigned height)
{
    POINT at{};
    RECT client{};
    if (window == nullptr || !GetCursorPos(&at) || !ScreenToClient(window, &at) || !GetClientRect(window, &client) ||
        client.right <= 0 || client.bottom <= 0)
        return ImVec2(-FLT_MAX, -FLT_MAX);
    return ImVec2(static_cast<float>(at.x) * static_cast<float>(width) / static_cast<float>(client.right),
                  static_cast<float>(at.y) * static_cast<float>(height) / static_cast<float>(client.bottom));
}

// ImGui asked for the mouse to move (io.WantSetMousePos): interface pixels back to the screen's.
void set_mouse_position(HWND window, ImVec2 at, unsigned width, unsigned height)
{
    RECT client{};
    if (window == nullptr || width == 0 || height == 0 || !GetClientRect(window, &client))
        return;
    POINT to{static_cast<LONG>(at.x * static_cast<float>(client.right) / static_cast<float>(width)),
             static_cast<LONG>(at.y * static_cast<float>(client.bottom) / static_cast<float>(height))};
    if (ClientToScreen(window, &to))
        SetCursorPos(to.x, to.y);
}

// ImGui's cursor shapes (resize arrows, the text beam) over its windows, as Ashita sets them. None while the mouse turns the
// camera (hideui.cpp has it hidden).
void update_cursor(const ImGuiIO& io)
{
    if (camera::fly_dragging())
        return;
    const int cursor = io.MouseDrawCursor ? ImGuiMouseCursor_None : ImGui::GetMouseCursor();
    if (cursor == g_cursor || (io.ConfigFlags & ImGuiConfigFlags_NoMouseCursorChange) != 0)
        return;
    g_cursor = cursor;
    LPCWSTR shape = IDC_ARROW;
    switch (cursor) {
    case ImGuiMouseCursor_TextInput: shape = IDC_IBEAM; break;
    case ImGuiMouseCursor_ResizeAll: shape = IDC_SIZEALL; break;
    case ImGuiMouseCursor_ResizeEW: shape = IDC_SIZEWE; break;
    case ImGuiMouseCursor_ResizeNS: shape = IDC_SIZENS; break;
    case ImGuiMouseCursor_ResizeNESW: shape = IDC_SIZENESW; break;
    case ImGuiMouseCursor_ResizeNWSE: shape = IDC_SIZENWSE; break;
    case ImGuiMouseCursor_Hand: shape = IDC_HAND; break;
    case ImGuiMouseCursor_NotAllowed: shape = IDC_NO; break;
    default: break;
    }
    SetCursor(cursor == ImGuiMouseCursor_None ? nullptr : LoadCursorW(nullptr, shape));
}

// Who `window` is ("ashita/fancychat", layout::owner_of): a child, popup or menu by the top-level window it's part of
std::string owner_of_window(const ImGuiWindow* window)
{
    const ImGuiWindow* top = window->RootWindowPopupTree != nullptr ? window->RootWindowPopupTree : window;
    return layout::owner_of(top->Name);
}

// The popup open on top is one a cutscene has hidden (hide_addon_windows): a modal one would keep the mouse and keyboard
bool popup_hidden()
{
    const ImVector<ImGuiPopupData>& popups = g_context->OpenPopupStack;
    return cutscene::hiding() && popups.Size > 0 && popups.back().Window != nullptr && popups.back().Window->Hidden;
}

bool own_window(const ImGuiWindow* window); // (below, with the windows' order)

// Where ImGui's windows take the mouse, for the mouse hook and DirectInput (window.cpp, input.cpp):
// each shown window's rectangle (with its resizing edges), unless it lets the mouse through.
void publish()
{
    std::vector<RECT> rects, own;
    std::vector<std::string> owners;
    std::vector<bool> front;
    bool capture_all = false;
    std::string capture_owner;
    if (shown()) {
        const ImGuiContext& g = *g_context;
        for (const ImGuiWindow* window : g.Windows) {
            if (!window->Active || window->Hidden || (window->Flags & ImGuiWindowFlags_NoMouseInputs) != 0 || vp_detached(window))
                continue;
            const float edge = (window->Flags & ImGuiWindowFlags_NoResize) == 0 && g.IO.ConfigWindowsResizeFromEdges ? 4.0f : 0.0f;
            ImRect r = window->Rect();
            layout::visual_rect(window, r.Min.x, r.Min.y, r.Max.x, r.Max.y); // as it's drawn (Addons > Layout's scale)
            rects.push_back({static_cast<LONG>(r.Min.x - edge), static_cast<LONG>(r.Min.y - edge),
                             static_cast<LONG>(r.Max.x + edge + 1), static_cast<LONG>(r.Max.y + edge + 1)});
            owners.push_back(owner_of_window(window));
            front.push_back(own_window(window->RootWindow));
            if (front.back())
                own.push_back(rects.back());
        }
        for (const RECT& r : g_taken_rects) {
            rects.push_back(r);
            owners.emplace_back();
            front.push_back(true);
        }
        capture_all = g.OpenPopupStack.Size > 0 && g.IO.WantCaptureMouse && !popup_hidden();
        if (capture_all && g.OpenPopupStack.back().Window != nullptr)
            capture_owner = owner_of_window(g.OpenPopupStack.back().Window);
    }
    AcquireSRWLockExclusive(&g_rects_lock);
    g_rects.swap(rects);
    g_rects_own.swap(own);
    g_rects_owner.swap(owners);
    g_rects_front.swap(front);
    g_capture_all = capture_all;
    g_capture_owner.swap(capture_owner);
    ReleaseSRWLockExclusive(&g_rects_lock);
    g_wants_keyboard = shown() && !popup_hidden() && (g_context->IO.WantCaptureKeyboard || g_context->IO.WantTextInput);
    g_taken_rects.clear();
}

// The errors ImGui recovers from (a Begin without its End, a style pushed and never popped, an
// item used wrongly): each kind logged once, not shown on the screen and not asserted.
void recovery_log(ImGuiContext*, void*, const char* message)
{
    static std::set<std::string> seen;
    const char* window = GImGui != nullptr && GImGui->CurrentWindow != nullptr ? GImGui->CurrentWindow->Name : nullptr;
    char text[512];
    std::snprintf(text, sizeof text, "%s%s%s", message != nullptr ? message : "?", window != nullptr ? " (in window " : "",
                  window != nullptr ? window : "");
    if (seen.size() < 32 && seen.insert(text).second)
        log::write(L"ImGui: recovered (a plugin or addon used it wrongly): %hs%hs", text, window != nullptr ? ")" : "");
}

// ---- Drawing, on Direct3D 8 --------------------------------------------------------------------
// Pre-transformed vertices (XYZRHW) in the target's pixels, so the viewport is the clip rectangle
// (Direct3D 8 has no scissor test): each draw command gets its own.

struct Vertex {
    float x, y, z, rhw;
    DWORD colour;
    float u, v;
};
std::vector<Vertex> g_vertices;

void set_state(void* device)
{
    const auto render_state = [&](DWORD type, DWORD value) { call(device, slot::SetRenderState, type, value); };
    render_state(d3d8::rs::AlphaBlendEnable, TRUE);
    render_state(d3d8::rs::SrcBlend, d3d8::kBlendSrcAlpha);
    render_state(d3d8::rs::DestBlend, d3d8::kBlendInvSrcAlpha);
    const auto stage_state = [&](DWORD type, DWORD value) { call(device, slot::SetTextureStageState, DWORD{0}, type, value); };
    stage_state(d3d8::tss::ColorOp, d3d8::kTopModulate);
    stage_state(d3d8::tss::ColorArg1, d3d8::kTaTexture);
    stage_state(d3d8::tss::ColorArg2, d3d8::kTaDiffuse);
    stage_state(d3d8::tss::AlphaOp, d3d8::kTopModulate);
    stage_state(d3d8::tss::AlphaArg1, d3d8::kTaTexture);
    stage_state(d3d8::tss::AlphaArg2, d3d8::kTaDiffuse);
    stage_state(d3d8::tss::MagFilter, d3d8::kFilterLinear);
    stage_state(d3d8::tss::MinFilter, d3d8::kFilterLinear);
    call(device, slot::SetVertexShader, d3d8::kFvfXyzRhwDiffuseTex1);
}

// Back to what text::begin set, for VanaCore's own drawing after ImGui's.
void reset_state(void* device, unsigned width, unsigned height)
{
    const auto stage_state = [&](DWORD type, DWORD value) { call(device, slot::SetTextureStageState, DWORD{0}, type, value); };
    stage_state(d3d8::tss::ColorOp, d3d8::kTopSelectArg1);
    stage_state(d3d8::tss::ColorArg1, d3d8::kTaTexture);
    stage_state(d3d8::tss::AlphaOp, d3d8::kTopSelectArg1);
    stage_state(d3d8::tss::AlphaArg1, d3d8::kTaTexture);
    stage_state(d3d8::tss::MagFilter, d3d8::kFilterPoint);
    stage_state(d3d8::tss::MinFilter, d3d8::kFilterPoint);
    call(device, slot::SetVertexShader, d3d8::kFvfXyzRhwTex1);
    const d3d8::Viewport viewport{0, 0, width, height, 0.0f, 1.0f};
    call(device, slot::SetViewport, &viewport);
}

// The texture a draw command uses: the font atlas's (made by update_texture), or an addon's or a plugin's own
// IDirect3DTexture8. Null when the atlas's hasn't been made.
void* texture_of(const ImDrawCmd& command)
{
    const ImTextureID id = command.TexRef._TexData != nullptr ? command.TexRef._TexData->TexID : command.TexRef._TexID;
    return reinterpret_cast<void*>(static_cast<std::uintptr_t>(id));
}

// `list`'s vertices into g_vertices, times `scale`
void make_vertices(const ImDrawList& list, ImVec2 scale)
{
    g_vertices.resize(static_cast<size_t>(list.VtxBuffer.Size));
    for (int i = 0; i < list.VtxBuffer.Size; ++i) {
        const ImDrawVert& from = list.VtxBuffer.Data[i];
        const std::uint32_t c = from.col; // ABGR to ARGB
        // -0.5: Direct3D 8's pixel centres sit on whole coordinates
        g_vertices[i] = {from.pos.x * scale.x - 0.5f, from.pos.y * scale.y - 0.5f, 0.0f, 1.0f,
                         (c & 0xFF00FF00u) | ((c & 0x00FF0000u) >> 16) | ((c & 0x000000FFu) << 16), from.uv.x, from.uv.y};
    }
}

// One of ImGui's lists (the game's pixels) onto the interface: positions and clip rectangles times `scale` (its pixels to a
// game pixel), and only inside `boxes` (the interface's pixels, none over another, or what's see-through is drawn twice).
void draw_list(void* device, const ImDrawList& list, ImVec2 scale, const std::vector<RECT>& boxes)
{
    g_vertices.clear(); // (made at the first command that draws)
    for (const ImDrawCmd& command : list.CmdBuffer) {
        if (command.UserCallback != nullptr) {
            if (command.UserCallback == ImDrawCallback_ResetRenderState)
                set_state(device);
            else
                command.UserCallback(&list, &command);
            continue;
        }
        void* texture = texture_of(command);
        if (command.ElemCount < 3 || texture == nullptr || command.VtxOffset >= static_cast<unsigned>(list.VtxBuffer.Size))
            continue;
        for (const RECT& box : boxes) {
            const float left = std::max(static_cast<float>(box.left), std::floor(command.ClipRect.x * scale.x));
            const float top = std::max(static_cast<float>(box.top), std::floor(command.ClipRect.y * scale.y));
            const float right = std::min(static_cast<float>(box.right), std::ceil(command.ClipRect.z * scale.x));
            const float bottom = std::min(static_cast<float>(box.bottom), std::ceil(command.ClipRect.w * scale.y));
            if (right - left < 1.0f || bottom - top < 1.0f)
                continue;
            if (g_vertices.empty())
                make_vertices(list, scale);
            const d3d8::Viewport clip{static_cast<DWORD>(left), static_cast<DWORD>(top), static_cast<DWORD>(right - left),
                                      static_cast<DWORD>(bottom - top), 0.0f, 1.0f};
            call(device, slot::SetViewport, &clip);
            call(device, slot::SetTexture, DWORD{0}, texture);
            // the command's vertices from VtxOffset (DrawIndexedPrimitiveUP has no base vertex)
            call(device, slot::DrawIndexedPrimitiveUP, d3d8::kTriangleList, 0u,
                 static_cast<UINT>(list.VtxBuffer.Size - static_cast<int>(command.VtxOffset)), static_cast<UINT>(command.ElemCount / 3),
                 static_cast<const void*>(list.IdxBuffer.Data + command.IdxOffset), d3d8::kFormatIndex16,
                 static_cast<const void*>(g_vertices.data() + command.VtxOffset), static_cast<UINT>(sizeof(Vertex)));
        }
    }
}

// ImGui's draw data (the game's pixels) onto the `width` x `height` interface, `scale` its pixels to a game pixel.
void render(void* device, const ImDrawData& data, unsigned width, unsigned height, ImVec2 scale)
{
    if (data.Textures != nullptr)
        for (ImTextureData* tex : *data.Textures)
            if (tex->Status != ImTextureStatus_OK)
                update_texture(device, tex);
    set_state(device);
    const std::vector<RECT> whole{{0, 0, static_cast<LONG>(width), static_cast<LONG>(height)}};
    for (int n = 0; n < data.CmdListsCount; ++n) {
        backdrop::before_list(data.CmdLists[n]); // (a window with a blurred backdrop: what's drawn before it goes into the layer the blur is of)
        draw_list(device, *data.CmdLists[n], scale, whole);
    }
    call(device, slot::SetTexture, DWORD{0}, static_cast<void*>(nullptr));
    reset_state(device, width, height);
}

// `boxes` cut up so none is over another
std::vector<RECT> cut_apart(const std::vector<RECT>& boxes)
{
    std::vector<RECT> out;
    for (const RECT& box : boxes) {
        std::vector<RECT> left{box}; // what the ones before leave of it
        for (const RECT& taken : out) {
            std::vector<RECT> rest;
            for (const RECT& r : left) {
                RECT meet{};
                if (!IntersectRect(&meet, &r, &taken)) {
                    rest.push_back(r);
                    continue;
                }
                const RECT around[] = {{r.left, r.top, r.right, meet.top}, {r.left, meet.bottom, r.right, r.bottom},
                                       {r.left, meet.top, meet.left, meet.bottom}, {meet.right, meet.top, r.right, meet.bottom}};
                for (const RECT& piece : around)
                    if (!IsRectEmpty(&piece))
                        rest.push_back(piece);
            }
            left.swap(rest);
        }
        out.insert(out.end(), left.begin(), left.end());
    }
    return out;
}

int button_of(int type)
{
    switch (type + WM_MOUSEFIRST) {
    case WM_LBUTTONDOWN: case WM_LBUTTONUP: case WM_LBUTTONDBLCLK: return 0;
    case WM_RBUTTONDOWN: case WM_RBUTTONUP: case WM_RBUTTONDBLCLK: return 1;
    case WM_MBUTTONDOWN: case WM_MBUTTONUP: case WM_MBUTTONDBLCLK: return 2;
    case WM_XBUTTONDOWN: case WM_XBUTTONUP: case WM_XBUTTONDBLCLK: return 3;
    default: return -1;
    }
}

bool vk_down(int vk)
{
    return (GetKeyState(vk) & 0x8000) != 0;
}

// A key message's key as ImGui's (imgui_impl_win32's mapping): by its virtual key, else (punctuation, which moves
// with the keyboard's layout) by its scan code. Shift, Ctrl and Alt are their left and right keys (key_event).
ImGuiKey key_of(WPARAM vk, LPARAM lparam)
{
    if (vk == VK_RETURN && (HIWORD(lparam) & KF_EXTENDED) != 0)
        return ImGuiKey_KeypadEnter;
    if (vk == VK_SHIFT || vk == VK_CONTROL || vk == VK_MENU)
        return ImGuiKey_None;
    switch (LOBYTE(HIWORD(lparam))) {
    case 41: return ImGuiKey_GraveAccent;
    case 12: return ImGuiKey_Minus;
    case 13: return ImGuiKey_Equal;
    case 26: return ImGuiKey_LeftBracket;
    case 27: return ImGuiKey_RightBracket;
    case 86: return ImGuiKey_Oem102;
    case 43: return ImGuiKey_Backslash;
    case 39: return ImGuiKey_Semicolon;
    case 40: return ImGuiKey_Apostrophe;
    case 51: return ImGuiKey_Comma;
    case 52: return ImGuiKey_Period;
    case 53: return ImGuiKey_Slash;
    default: return imgui_legacy::vk_key(static_cast<int>(vk));
    }
}

void add_key(ImGuiIO& io, ImGuiKey key, bool down, int vk, int scancode)
{
    io.AddKeyEvent(key, down);
    io.SetKeyEventNativeData(key, vk, scancode); // GetKeyIndex and the legacy key numbers still work
}

void update_modifiers(ImGuiIO& io)
{
    io.AddKeyEvent(ImGuiMod_Ctrl, vk_down(VK_CONTROL));
    io.AddKeyEvent(ImGuiMod_Shift, vk_down(VK_SHIFT));
    io.AddKeyEvent(ImGuiMod_Alt, vk_down(VK_MENU));
    io.AddKeyEvent(ImGuiMod_Super, false);
}

// The Win32 key code a key's state is read from (vk_down): each side's own for Shift, Ctrl and Alt (key_vk gives the
// code for either side), or 0 for a key Windows has no code for (the mouse buttons and wheel, a gamepad).
int state_vk(ImGuiKey key)
{
    switch (key) {
    case ImGuiKey_LeftShift: return VK_LSHIFT;
    case ImGuiKey_RightShift: return VK_RSHIFT;
    case ImGuiKey_LeftCtrl: return VK_LCONTROL;
    case ImGuiKey_RightCtrl: return VK_RCONTROL;
    case ImGuiKey_LeftAlt: return VK_LMENU;
    case ImGuiKey_RightAlt: return VK_RMENU;
    default: return imgui_legacy::key_vk(key);
    }
}

// A key ImGui holds down that Windows says is up is released: its key up never reached the game's window, so ImGui
// would keep it pressed, and repeating, until the key is pressed again. Windows may not send the first released
// Shift's key up when both were held; under CrossOver a macOS app switch with a key or Alt down loses the key up,
// and a Left Arrow stuck that way makes every text box type backwards (the repeat pulls the caret back each frame,
// so each character goes in before the last). A key named by its scan code (key_of) is read at its US layout code.
void release_stale_keys(ImGuiIO& io)
{
    for (int k = ImGuiKey_NamedKey_BEGIN; k < ImGuiKey_NamedKey_END; ++k) {
        const ImGuiKey key = static_cast<ImGuiKey>(k);
        if (!ImGui::IsKeyDown(key))
            continue;
        const int vk = state_vk(key);
        if (vk != 0 && !vk_down(vk))
            add_key(io, key, false, vk, -1);
    }
}

// The window a window's popups (a dropdown, a menu) belong to: a popup is named for its kind, not its window.
const ImGuiWindow* popup_root(const ImGuiWindow* window)
{
    return window->RootWindowPopupTree != nullptr ? window->RootWindowPopupTree : window;
}

// VanaCore's own: "VanaCore..." or an id of "##vana_..." / "###vana" (the /vana window, the HUD Manager, key binds, their
// popups). Not any id starting "##vana": VanaMaps' minimap ("##vanamaps_bare") was taken for one of VanaCore's, so the game's
// main menu stayed under it (VanaCore's own windows keep game windows under them) and it was raised over other addons'
// windows (reported 2026-12-15).
bool own_window(const ImGuiWindow* window)
{
    const std::string_view name = popup_root(window)->Name;
    if (name.rfind("VanaCore", 0) == 0)
        return true;
    for (std::size_t at = name.find("##vana"); at != std::string_view::npos; at = name.find("##vana", at + 1)) {
        const std::size_t after = at + 6;
        if (after == name.size() || name[after] == '_')
            return true;
    }
    return false;
}

// The window a window belongs to for the order: a popup's opener. A popup begun outside its window's Begin/End (most
// Ashita addons: BeginPopup after End) has the implicit Debug window as its RootWindowPopupTree, not the window it
// opened from, so an open popup is taken to be the window that had the focus when it was opened (RestoreNavWindow).
const ImGuiWindow* order_root(const ImGuiWindow* window)
{
    const ImGuiContext& g = *GImGui;
    for (int depth = 0; depth < 8 && (window->Flags & ImGuiWindowFlags_Popup) != 0; ++depth) {
        const ImGuiWindow* opener = nullptr;
        for (const ImGuiPopupData& popup : g.OpenPopupStack)
            if (popup.Window == window)
                opener = popup.RestoreNavWindow;
        if (opener == nullptr || opener == window)
            break;
        window = opener->RootWindow != nullptr ? opener->RootWindow : opener;
    }
    return popup_root(window);
}

ImGuiID g_picked_addon = 0; // the addon's or plugin's window the player last clicked, over VanaCore's until one of its is

// VanaCore's own windows (/vana, its stats and graphs, its popups) over every addon's and plugin's window that raises
// itself (opens or focuses itself), so they're put back at the front, in the order they were, before the frame is
// drawn (and the next frame's mouse finds them first). A popup is VanaCore's when the window it opened from is, and
// stays over that window in the order. The one addon window the player clicked comes back over them, with its popups,
// until a click lands on one of VanaCore's windows (or it closes).
void raise_own_windows()
{
    ImGuiContext& g = *GImGui;
    if (g.HoveredWindow != nullptr) {
        for (int button = 0; button < ImGuiMouseButton_COUNT; ++button) {
            if (!g.IO.MouseClicked[button])
                continue;
            const ImGuiWindow* root = order_root(g.HoveredWindow->RootWindow);
            g_picked_addon = own_window(root) ? 0 : root->ID;
            break;
        }
    }
    // a window ImGui gave the focus (one opening, as a window of its own, from a click in the picked one: Sidekick's
    // settings) is the picked one from then, or it stays under the window it opened from (reported 2026-11-18)
    static ImGuiID focused = 0;
    const ImGuiID now = g.NavWindow != nullptr ? order_root(g.NavWindow->RootWindow)->ID : 0;
    if (now != focused) {
        focused = now;
        if (now != 0 && !own_window(order_root(g.NavWindow->RootWindow)))
            g_picked_addon = now;
    }
    std::vector<ImGuiWindow*> own;
    std::vector<ImGuiWindow*> picked;
    for (ImGuiWindow* window : g.Windows) {
        if (!window->Active || (window->Flags & (ImGuiWindowFlags_ChildWindow | ImGuiWindowFlags_Tooltip)) != 0 || vp_detached(window))
            continue;
        if (own_window(window))
            own.push_back(window);
        else if (g_picked_addon != 0 && order_root(window)->ID == g_picked_addon && (window->Flags & ImGuiWindowFlags_Popup) == 0)
            picked.push_back(window);
    }
    // its open popups after it, in the order they were opened: always over the window they opened from (reported
    // 2026-11-17: YGO's gear list and export prompt, begun after its End, were raised under its window every frame)
    for (const ImGuiPopupData& popup : g.OpenPopupStack)
        if (popup.Window != nullptr && popup.Window->Active && g_picked_addon != 0 && !own_window(popup.Window) &&
            order_root(popup.Window)->ID == g_picked_addon && !vp_detached(popup.Window))
            picked.push_back(popup.Window);
    if (g_picked_addon != 0 && picked.empty())
        g_picked_addon = 0; // closed
    for (ImGuiWindow* window : own)
        ImGui::BringWindowToDisplayFront(window);
    for (ImGuiWindow* window : picked)
        ImGui::BringWindowToDisplayFront(window);
}

// While a cutscene hides addons ([addons] hide.cutscenes): every window but VanaCore's own and those of the addons left up
// isn't drawn this frame and takes no mouse, and a text box in one lets go of the keyboard, so the cutscene's keys are the
// game's. Each one's next Begin shows it again.
void hide_addon_windows()
{
    g_nav_hidden = false;
    if (!cutscene::hiding())
        return;
    const ImGuiContext& g = *GImGui;
    for (ImGuiWindow* window : g.Windows) {
        if (!window->Active || window->Hidden)
            continue;
        if (vp_detached(window))
            continue; // (a window of its own: hidden with the game's interface, not with a cutscene)
        const ImGuiWindow* root = order_root(window->RootWindow != nullptr ? window->RootWindow : window);
        if (!own_window(root) && cutscene::hides(layout::owner_of(root->Name)))
            window->Hidden = true;
    }
    if (g.ActiveIdWindow != nullptr && g.ActiveIdWindow->Hidden)
        ImGui::ClearActiveID();
    g_nav_hidden = g.NavWindow != nullptr && g.NavWindow->Hidden;
}

// An open modal popup (the addon package prompt, a preset's dialog) last of all, with what's begun inside it, over every
// other window: ImGui gives nothing else the mouse while it's up. raise_own_windows put VanaCore's windows and the picked
// addon's over it, and where one of them covered it no click landed on either (reported 2026-12-13: VanaCam over the
// update prompt).
void raise_modal()
{
    ImGuiWindow* modal = ImGui::GetTopMostPopupModal();
    if (modal == nullptr || !modal->Active)
        return;
    std::vector<ImGuiWindow*> front; // in the order they were
    for (ImGuiWindow* window : GImGui->Windows)
        if (window->Active && (window->Flags & (ImGuiWindowFlags_ChildWindow | ImGuiWindowFlags_Tooltip)) == 0 &&
            ImGui::IsWindowWithinBeginStackOf(window, modal))
            front.push_back(window);
    for (ImGuiWindow* window : front)
        ImGui::BringWindowToDisplayFront(window);
}

} // namespace

void install(const wchar_t* install_dir, const wchar_t* settings_ini)
{
    g_settings = settings_ini != nullptr ? settings_ini : L"";
    g_install = install_dir != nullptr ? install_dir : L"";
    if (!g_install.empty() && g_install.back() != L'\\')
        g_install += L'\\';
    IMGUI_CHECKVERSION();
    g_context = ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    // as Ashita: its backends' names, ImGui's cursor shapes and mouse moves, textures made as ImGui asks
    io.BackendPlatformName = "vanacore_imgui_impl_ffxi";
    io.BackendRendererName = "vanacore_imgui_impl_dx8";
    io.BackendFlags |= ImGuiBackendFlags_HasMouseCursors | ImGuiBackendFlags_HasSetMousePos |
                       ImGuiBackendFlags_RendererHasVtxOffset | ImGuiBackendFlags_RendererHasTextures |
                       ImGuiBackendFlags_HasGamepad;
    g_ini_file = narrow(layout::imgui_file().empty() ? g_install + L"config\\imgui.ini" : layout::imgui_file());
    CreateDirectoryW((g_install + L"config").c_str(), nullptr);
    io.IniFilename = g_ini_file.c_str();
    // what goes wrong is logged (recovery_log), not drawn over the game or asserted
    io.ConfigErrorRecovery = true;
    io.ConfigErrorRecoveryEnableAssert = false;
    io.ConfigErrorRecoveryEnableDebugLog = false;
    io.ConfigErrorRecoveryEnableTooltip = false;
    io.ConfigDebugHighlightIdConflicts = false;
    g_context->ErrorCallback = &recovery_log;
    ImGuiPlatformIO& platform = ImGui::GetPlatformIO();
    if (platform.Platform_SetImeDataFn != nullptr) {
        g_default_ime = platform.Platform_SetImeDataFn;
        platform.Platform_SetImeDataFn = &set_ime_data;
    }
    QueryPerformanceFrequency(&g_frequency);
    {
        wchar_t value[16] = {};
        GetPrivateProfileStringW(L"client", L"imgui.viewports", L"", value, 16, g_settings.c_str());
        g_viewports_asked = _wtoi(value) != 0;
    }
    log::write(L"ImGui %hs: for Ashita plugins and addons (settings in %hs)", ImGui::GetVersion(), g_ini_file.c_str());
}

void begin_frame(void* device, HWND window, unsigned width, unsigned height, unsigned game_width, unsigned game_height)
{
    if (g_context == nullptr || g_in_frame || width == 0 || height == 0)
        return;
    // ImGui in the game's pixels, as Ashita's: the interface's scaled to them
    if (game_width == 0 || game_height == 0)
        game_width = width, game_height = height;
    const float game_per_ui_x = static_cast<float>(game_width) / static_cast<float>(width);
    const float game_per_ui_y = static_cast<float>(game_height) / static_cast<float>(height);
    g_game_per_ui_x = game_per_ui_x;
    g_game_per_ui_y = game_per_ui_y;
    layout::set_own_scale(std::sqrt(game_per_ui_x * game_per_ui_y));
    ownspace::begin_frame(static_cast<float>(width), static_cast<float>(height), static_cast<float>(game_width),
                          static_cast<float>(game_height)); // VanaCore's addons: in the interface's pixels
    width = game_width;
    height = game_height;
    if (g_viewports)
        vp_frame_geometry(window, width, height);
    ImGuiIO& io = ImGui::GetIO();
    if (device != g_device) {
        release();
        g_device = device;
    }
    if (!g_viewports_decided)
        vp_decide(io);
    if (g_viewports)
        io.ConfigFlags |= ImGuiConfigFlags_ViewportsEnable; // (a plugin may have written ConfigFlags without it)
    // the IME's window, placed at the text box being typed in
    ImGui::GetMainViewport()->PlatformHandle = ImGui::GetMainViewport()->PlatformHandleRaw = window;
    if (!g_fonts_added)
        add_fonts(io);

    io.DisplaySize = ImVec2(static_cast<float>(width), static_cast<float>(height));
    LARGE_INTEGER now{};
    QueryPerformanceCounter(&now);
    io.DeltaTime = g_last.QuadPart != 0 && now.QuadPart > g_last.QuadPart
                       ? static_cast<float>(now.QuadPart - g_last.QuadPart) / static_cast<float>(g_frequency.QuadPart)
                       : 1.0f / 60.0f;
    g_last = now;
    update_modifiers(io);
    release_stale_keys(io);
    if (io.WantSetMousePos)
        set_mouse_position(window, io.MousePos, width, height);
    ImVec2 mouse = mouse_position(window, width, height);
    // over a game window drawn over ImGui's (raise.cpp), none of ImGui's is under it; not while it holds a press (a drag)
    // Nor while the mouse turns the camera ([camera] mouse.look, /freecam): it isn't on the screen then, so a pointer an addon
    // draws at it (XIHQ's), or ImGui's own, goes with Windows'
    if (camera::fly_dragging() || (g_taken == 0 && covered(mouse.x, mouse.y)))
        mouse = ImVec2(-FLT_MAX, -FLT_MAX);
    const ImVec2 on_screen = mouse; // (the HUD Manager's Addon View boxes are where they're drawn)
    // Over a window of its own (the second screen), the mouse in that window's units: its scale is pixels per unit, so
    // the game-window conversion above (right for the game's own pixels) put every hover at the wrong place there
    {
        ImVec2 in_vp(0.0f, 0.0f);
        if (vp_mouse_units(in_vp))
            mouse = in_vp;
    }
    layout::before_new_frame(mouse.x, mouse.y); // over a scaled window: in its own pixels
    io.AddMousePosEvent(mouse.x, mouse.y);
    update_cursor(io);

    {
        // the controller navigates an addon's window while it has it (vana.gamepad.nav)
        ImGuiIO& nav_io = ImGui::GetIO();
        if (wants_gamepad())
            nav_io.ConfigFlags |= ImGuiConfigFlags_NavEnableGamepad;
        else
            nav_io.ConfigFlags &= ~ImGuiConfigFlags_NavEnableGamepad;
    }
    // ImGui keeps a window it places (not one its addon places each frame) this much on the screen; its 19 px default
    // left /vana stats at x 2541 on a 2560-wide screen, opened but a sliver. A 20th of the screen's height (80 px at
    // 1600, 54 at 1080) shows a window's title bar to drag it back. Set each frame: an addon may have set the style.
    // VanaCore's own windows only: an addon's or plugin's Begin has ImGui's 19 px (layout.cpp addon_padding).
    {
        const float keep = std::max(48.0f, std::floor(static_cast<float>(height) / 20.0f));
        ImGui::GetStyle().DisplayWindowPadding = ImVec2(keep, keep);
    }
    if (g_viewports) {
        vp_monitors_maybe();
        vp_frame_hovered();
    }
    ImGui::NewFrame();
    if (g_viewports)
        vp_screen_frame();
    layout::after_new_frame();
    addonbox::after_new_frame(on_screen.x, on_screen.y); // over an addon's box (Addon View), its window doesn't have the mouse
    if (g_gamepad_frames > 0)
        --g_gamepad_frames;
    g_in_frame = true;
}

void end_frame()
{
    if (!g_in_frame)
        return;
    mapwin::gui_frame(); // [client] map.*: Shift + drag on the map's box, and its border
    layout::end_frame(); // addons' and plugins' windows drawn at their scale, and the Layout tab's outline
    addonbox::end_frame(); // the HUD Manager's Addon View: a box over each, in its window's draw list
    raise_own_windows();
    raise_modal();
    hide_addon_windows();
    ImGui::EndFrame(); // (anything left open is closed first: recovery_log)
    // ImGui's own pointer (io.MouseDrawCursor), which it draws now, where the mouse is on the screen
    ImGuiIO& io = ImGui::GetIO();
    const ImVec2 mouse = std::exchange(io.MousePos, mousespace::on_screen());
    ImGui::Render();
    io.MousePos = mouse;
    if (g_viewports)
        ImGui::UpdatePlatformWindows();
    g_in_frame = false;
    publish();
}

void draw(void* device, unsigned width, unsigned height)
{
    if (g_context == nullptr || !shown() || device != g_device)
        return;
    const ImDrawData* data = ImGui::GetDrawData();
    if (data == nullptr || !data->Valid || data->CmdListsCount == 0 || data->DisplaySize.x <= 0 || data->DisplaySize.y <= 0)
        return;
    render(device, *data, width, height,
           ImVec2(static_cast<float>(width) / data->DisplaySize.x, static_cast<float>(height) / data->DisplaySize.y));
}

void draw_own_over(void* device, unsigned width, unsigned height, const std::vector<RECT>& boxes)
{
    if (g_context == nullptr || !shown() || device != g_device || boxes.empty())
        return;
    const ImDrawData* data = ImGui::GetDrawData();
    if (data == nullptr || !data->Valid || data->DisplaySize.x <= 0 || data->DisplaySize.y <= 0)
        return;
    const ImGuiContext& g = *g_context;
    // a tooltip is the window's under the mouse
    const bool own_tooltip = g.HoveredWindow != nullptr && own_window(g.HoveredWindow->RootWindow);
    const auto is_own = [&](const ImDrawList* list) {
        for (const ImGuiWindow* window : g.Windows)
            if (window->DrawList == list)
                return (window->RootWindow->Flags & ImGuiWindowFlags_Tooltip) != 0 ? own_tooltip : own_window(window->RootWindow);
        return false;
    };
    const ImVec2 scale(static_cast<float>(width) / data->DisplaySize.x, static_cast<float>(height) / data->DisplaySize.y);
    const std::vector<RECT> apart = cut_apart(boxes);
    set_state(device);
    for (int n = 0; n < data->CmdListsCount; ++n)
        if (is_own(data->CmdLists[n]))
            draw_list(device, *data->CmdLists[n], scale, apart);
    call(device, slot::SetTexture, DWORD{0}, static_cast<void*>(nullptr));
    reset_state(device, width, height);
}

void release()
{
    release_textures();
    g_texture_failed = false;
    g_device = nullptr;
}

void* context()
{
    return g_context;
}

bool in_frame()
{
    return g_in_frame;
}

// (from XI on Anything, rubymatrix/xi-on-anything 11d85de: each addon's frame recovered on its own)
namespace {
ImGuiErrorRecoveryState g_addon_state;
bool g_addon_saved = false;
} // namespace

void addon_frame_begin()
{
    g_addon_saved = g_in_frame && ImGui::GetCurrentContext() != nullptr;
    if (g_addon_saved)
        ImGui::ErrorRecoveryStoreState(&g_addon_state);
}

void addon_frame_end()
{
    if (g_addon_saved && g_in_frame && ImGui::GetCurrentContext() != nullptr)
        ImGui::ErrorRecoveryTryToRecoverState(&g_addon_state); // what it left open is logged (recovery_log)
    g_addon_saved = false;
}

bool visible()
{
    return g_visible;
}

void set_visible(bool visible)
{
    g_visible = visible;
}

bool on_mouse(int type, int x, int y, int delta)
{
    if (g_context == nullptr)
        return false;
    ImGuiIO& io = ImGui::GetIO();
    const UINT message = static_cast<UINT>(type) + WM_MOUSEFIRST;
    std::string owner;
    const bool over = blocks_mouse(x, y, &owner);
    // Set the pointer to where this click or wheel turn happened, before its button/wheel event, so ImGui evaluates it
    // at this position and not the one from the frame before. x and y are interface pixels (in_ui), ImGui's the game's,
    // the space begin_frame feeds each frame. Without this, a click after a fast move hits whatever was under the old
    // position. Over a game window drawn over ImGui's, nowhere ImGui has a window (as begin_frame has it). Over a scaled
    // window (VanaCore's own when the game's pixels aren't the interface's, Addons > Layout's scale), in its own pixels as
    // begin_frame has it: unscaled, a press on the /vana window missed its buttons and dragged the window instead.
    float game_x = static_cast<float>(x) * g_game_per_ui_x, game_y = static_cast<float>(y) * g_game_per_ui_y;
    if (g_taken == 0 && covered(game_x, game_y)) {
        io.AddMousePosEvent(-FLT_MAX, -FLT_MAX);
    } else {
        layout::mouse_at(game_x, game_y);
        io.AddMousePosEvent(game_x, game_y);
    }
    if (message == WM_MOUSEWHEEL || message == WM_MOUSEHWHEEL) {
        if (!over)
            return false;
        g_last_owner = owner;
        g_last_own = own_at(x, y);
        const float wheel = static_cast<float>(delta) / WHEEL_DELTA;
        if (message == WM_MOUSEWHEEL)
            io.AddMouseWheelEvent(0.0f, wheel);
        else
            io.AddMouseWheelEvent(-wheel, 0.0f);
        return true;
    }
    const int button = button_of(type);
    if (button < 0 || button >= kButtons)
        return false;
    const bool press = message == WM_LBUTTONDOWN || message == WM_RBUTTONDOWN || message == WM_MBUTTONDOWN ||
                       message == WM_XBUTTONDOWN || message == WM_LBUTTONDBLCLK || message == WM_RBUTTONDBLCLK ||
                       message == WM_MBUTTONDBLCLK || message == WM_XBUTTONDBLCLK;
    // ImGui sees every press (one outside its windows closes its popups), but takes only those over them
    io.AddMouseButtonEvent(button, press);
    if (press) {
        if (over) {
            g_taken |= 1u << button;
            g_taken_owner[button] = owner;
            g_last_owner = owner;
            g_last_own = own_at(x, y);
            g_taken_own = g_last_own ? g_taken_own | 1u << button : g_taken_own & ~(1u << button);
        }
        return over;
    }
    const bool taken = (g_taken & (1u << button)) != 0;
    if (taken) {
        g_last_owner = g_taken_owner[button];
        g_last_own = (g_taken_own & (1u << button)) != 0;
    }
    g_taken &= ~(1u << button);
    return taken;
}

// A key's ImGuiKey events, as imgui_impl_win32 sends them (Shift, Ctrl and Alt as their left and right keys too).
static void key_event(ImGuiIO& io, WPARAM wparam, LPARAM lparam, bool down)
{
    update_modifiers(io);
    const int vk = static_cast<int>(wparam);
    const int scancode = LOBYTE(HIWORD(lparam));
    const ImGuiKey key = key_of(wparam, lparam);
    if (key == ImGuiKey_PrintScreen && !down) // Windows sends no key down for it
        add_key(io, key, true, vk, scancode);
    if (key != ImGuiKey_None)
        add_key(io, key, down, vk, scancode);
    const auto sides = [&](int left_vk, ImGuiKey left, int right_vk, ImGuiKey right) {
        if (vk_down(left_vk) == down)
            add_key(io, left, down, left_vk, scancode);
        if (vk_down(right_vk) == down)
            add_key(io, right, down, right_vk, scancode);
    };
    if (vk == VK_SHIFT)
        sides(VK_LSHIFT, ImGuiKey_LeftShift, VK_RSHIFT, ImGuiKey_RightShift);
    else if (vk == VK_CONTROL)
        sides(VK_LCONTROL, ImGuiKey_LeftCtrl, VK_RCONTROL, ImGuiKey_RightCtrl);
    else if (vk == VK_MENU)
        sides(VK_LMENU, ImGuiKey_LeftAlt, VK_RMENU, ImGuiKey_RightAlt);
}

bool on_key(UINT message, WPARAM wparam, LPARAM lparam)
{
    if (g_context == nullptr)
        return false;
    ImGuiIO& io = ImGui::GetIO();
    const bool wants = g_wants_keyboard;
    switch (message) {
    case WM_KEYDOWN:
    case WM_SYSKEYDOWN:
        if (wparam < 256) {
            key_event(io, wparam, lparam, true);
            g_keys_taken[wparam] = wants;
        }
        return wants;
    case WM_KEYUP:
    case WM_SYSKEYUP:
        if (wparam < 256) {
            key_event(io, wparam, lparam, false);
            const bool taken = g_keys_taken[wparam];
            g_keys_taken[wparam] = false;
            return taken;
        }
        return false;
    case WM_CHAR: {
        if (!wants)
            return false;
        // The game's window is an ANSI one: characters come in its code page, a double-byte one in
        // two messages.
        const BYTE byte = static_cast<BYTE>(wparam);
        if (wparam > 0xFF) {
            io.AddInputCharacterUTF16(static_cast<ImWchar16>(wparam));
            return true;
        }
        char bytes[2] = {static_cast<char>(byte), 0};
        int count = 1;
        if (g_lead != 0) {
            bytes[0] = static_cast<char>(g_lead);
            bytes[1] = static_cast<char>(byte);
            count = 2;
            g_lead = 0;
        } else if (IsDBCSLeadByte(byte)) {
            g_lead = byte;
            return true;
        }
        wchar_t wide[2] = {};
        const int n = MultiByteToWideChar(CP_ACP, 0, bytes, count, wide, 2);
        for (int i = 0; i < n; ++i)
            io.AddInputCharacterUTF16(static_cast<ImWchar16>(wide[i]));
        return true;
    }
    default:
        return false;
    }
}

bool blocks_mouse(int ui_x, int ui_y)
{
    return blocks_mouse(ui_x, ui_y, nullptr);
}

bool blocks_mouse(int ui_x, int ui_y, std::string* owner)
{
    // the windows' rectangles are ImGui's, in the game's pixels
    const float x = static_cast<float>(ui_x) * g_game_per_ui_x, y = static_cast<float>(ui_y) * g_game_per_ui_y;
    bool over = false;
    AcquireSRWLockShared(&g_rects_lock);
    over = g_capture_all;
    if (owner != nullptr)
        *owner = g_capture_all ? g_capture_owner : std::string();
    // a game window drawn over ImGui's has the mouse there
    const bool game = !over && over_game_window(x, y);
    // back to front: whose window is there is the last one's, on top
    for (size_t i = 0; !g_capture_all && !game && i < g_rects.size() && (owner != nullptr || !over); ++i) {
        const RECT& r = g_rects[i];
        if (x >= r.left && x < r.right && y >= r.top && y < r.bottom) {
            over = true;
            if (owner != nullptr)
                *owner = g_rects_owner[i];
        }
    }
    ReleaseSRWLockShared(&g_rects_lock);
    return over;
}

bool own_at(int ui_x, int ui_y)
{
    const float x = static_cast<float>(ui_x) * g_game_per_ui_x, y = static_cast<float>(ui_y) * g_game_per_ui_y;
    bool own = false;
    AcquireSRWLockShared(&g_rects_lock);
    for (size_t i = g_rects.size(); i-- > 0;) { // front first
        const RECT& r = g_rects[i];
        if (x >= r.left && x < r.right && y >= r.top && y < r.bottom) {
            own = g_rects_front[i];
            break;
        }
    }
    ReleaseSRWLockShared(&g_rects_lock);
    return own;
}

void take_mouse(float x0, float y0, float x1, float y1)
{
    if (g_in_frame)
        g_taken_rects.push_back({static_cast<LONG>(std::floor(x0)), static_cast<LONG>(std::floor(y0)),
                                 static_cast<LONG>(std::ceil(x1)), static_cast<LONG>(std::ceil(y1))});
}

const std::string& taken_by()
{
    return g_last_owner;
}

bool taken_by_own()
{
    return g_last_own;
}

void set_covered(const std::vector<RECT>& rects)
{
    if (rects.empty() && g_covered.empty()) // the game's thread is the only one that changes it
        return;
    AcquireSRWLockExclusive(&g_rects_lock);
    g_covered = rects;
    ReleaseSRWLockExclusive(&g_rects_lock);
}

bool game_window_at(float x, float y)
{
    return covered(x, y);
}

void shown_windows(const char* prefix, std::vector<RECT>& out)
{
    if (g_context == nullptr || prefix == nullptr || !shown())
        return;
    const size_t length = std::strlen(prefix);
    const ImGuiContext& g = *g_context;
    for (const ImGuiWindow* window : g.Windows) {
        // the last frame's: Active until the next frame begins, then WasActive
        const bool was_shown = g_in_frame ? window->WasActive : window->Active;
        if (!was_shown || window->Hidden || window->Name == nullptr || std::strncmp(window->Name, prefix, length) != 0 || vp_detached(window))
            continue;
        ImRect r = window->Rect();
        layout::visual_rect(window, r.Min.x, r.Min.y, r.Max.x, r.Max.y); // as it's drawn (Addons > Layout's scale)
        out.push_back({static_cast<LONG>(std::floor(r.Min.x)), static_cast<LONG>(std::floor(r.Min.y)),
                       static_cast<LONG>(std::ceil(r.Max.x)), static_cast<LONG>(std::ceil(r.Max.y))});
    }
}

void shown_windows_of(const std::vector<std::string>& owners, std::vector<RECT>& out)
{
    if (g_context == nullptr || owners.empty() || !shown())
        return;
    const ImGuiContext& g = *g_context;
    for (const ImGuiWindow* window : g.Windows) {
        const bool was_shown = g_in_frame ? window->WasActive : window->Active;
        if (!was_shown || window->Hidden || window->Name == nullptr || (window->Flags & ImGuiWindowFlags_ChildWindow) != 0 || vp_detached(window))
            continue;
        const std::string owner = owner_of_window(window);
        if (std::find(owners.begin(), owners.end(), owner) == owners.end())
            continue;
        ImRect r = window->Rect();
        layout::visual_rect(window, r.Min.x, r.Min.y, r.Max.x, r.Max.y); // as it's drawn (Addons > Layout's scale)
        out.push_back({static_cast<LONG>(std::floor(r.Min.x)), static_cast<LONG>(std::floor(r.Min.y)),
                       static_cast<LONG>(std::ceil(r.Max.x)), static_cast<LONG>(std::ceil(r.Max.y))});
    }
}

bool wants_keyboard()
{
    return g_wants_keyboard;
}

void gamepad_key(int key, bool down, float analog)
{
    if (g_context == nullptr)
        return;
    ImGuiIO& io = g_context->IO;
    if (analog >= 0.0f)
        io.AddKeyAnalogEvent(static_cast<ImGuiKey>(key), down, analog);
    else
        io.AddKeyEvent(static_cast<ImGuiKey>(key), down);
}

void want_gamepad(bool on)
{
    g_gamepad_frames = on ? 2 : 0;
}

bool wants_gamepad()
{
    return g_gamepad_frames > 0 && !g_nav_hidden && shown();
}

// ---- ImGui viewports: the windows of their own --------------------------------------------------------------------
namespace {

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

LRESULT CALLBACK vp_window_proc(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam)
{
    if (message == WM_NCCREATE) {
        const CREATESTRUCTW* cs = reinterpret_cast<const CREATESTRUCTW*>(lparam);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, cs != nullptr ? reinterpret_cast<LONG_PTR>(cs->lpCreateParams) : 0);
        return DefWindowProcW(hwnd, message, wparam, lparam);
    }
    ImGuiViewport* vp = reinterpret_cast<ImGuiViewport*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (vp != nullptr && g_context != nullptr) {
        switch (message) {
        case WM_ERASEBKGND: return 1;
        case WM_PAINT: { PAINTSTRUCT ps{}; BeginPaint(hwnd, &ps); EndPaint(hwnd, &ps); return 0; }
        case WM_CLOSE: vp->PlatformRequestClose = true; return 0;
        case WM_SIZE: vp->PlatformRequestResize = true; return 0;
        case WM_MOVE: vp->PlatformRequestMove = true; return 0;
        case WM_EXITSIZEMOVE: g_vp_save_due = GetTickCount64(); return 0;
        default: break;
        }
        ImGuiIO& io = g_context->IO;
        switch (message) {
        case WM_MOUSEMOVE: {
            const ImVec2 p = vp_client_abs(vp, lparam);
            io.AddMousePosEvent(p.x, p.y);
            io.AddMouseViewportEvent(vp->ID);
            return 0;
        }
        case WM_LBUTTONDOWN: case WM_RBUTTONDOWN: case WM_MBUTTONDOWN: case WM_XBUTTONDOWN:
        case WM_LBUTTONDBLCLK: case WM_RBUTTONDBLCLK: case WM_MBUTTONDBLCLK: case WM_XBUTTONDBLCLK: {
            const int button = (message == WM_LBUTTONDOWN || message == WM_LBUTTONDBLCLK || message == WM_LBUTTONUP) ? 0
                             : (message == WM_RBUTTONDOWN || message == WM_RBUTTONDBLCLK || message == WM_RBUTTONUP) ? 1
                             : (message == WM_MBUTTONDOWN || message == WM_MBUTTONDBLCLK || message == WM_MBUTTONUP) ? 2 : 3;
            const ImVec2 p = vp_client_abs(vp, lparam);
            io.AddMousePosEvent(p.x, p.y);
            io.AddMouseViewportEvent(vp->ID);
            io.AddMouseButtonEvent(button, true);
            // a drag that leaves the window (ImGui's resize grip, a slider, the title bar) keeps its mouse: without this the
            // release went to whatever window was under the cursor and ImGui held the drag (the resize) forever
            if (GetCapture() != hwnd)
                SetCapture(hwnd);
            return 0;
        }
        case WM_LBUTTONUP: case WM_RBUTTONUP: case WM_MBUTTONUP: case WM_XBUTTONUP: {
            const int button = message == WM_LBUTTONUP ? 0 : message == WM_RBUTTONUP ? 1 : message == WM_MBUTTONUP ? 2 : 3;
            const ImVec2 p = vp_client_abs(vp, lparam);
            if (GetCapture() == hwnd)
                ReleaseCapture();
            io.AddMousePosEvent(p.x, p.y);
            io.AddMouseButtonEvent(button, false);
            return 0;
        }
        case WM_CAPTURECHANGED: {
            // the drag lost its mouse to something else: ImGui is told every button is up, or it would keep dragging
            for (int b = 0; b < 3; ++b)
                io.AddMouseButtonEvent(b, false);
            return 0;
        }
        case WM_MOUSEWHEEL: case WM_MOUSEHWHEEL: {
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
            return 0;
        }
        case WM_KEYDOWN: case WM_SYSKEYDOWN: case WM_KEYUP: case WM_SYSKEYUP: {
            // While ImGui isn't taking the keyboard, the game's own key handling needs these (its chat line's Enter
            // is acted on in its window procedure, which this window's procedure was standing in for): hand them to
            // the game's window, whose hooks feed both ImGui and the game exactly as when it is in front
            if (!g_wants_keyboard && g_vp_main != nullptr && PostMessageW(g_vp_main, message, wparam, lparam)) {
                UpdateWindow(hwnd);
                return 0;
            }
            key_event(io, wparam, lparam, message == WM_KEYDOWN || message == WM_SYSKEYDOWN);
            return 0;
        }
        case WM_CHAR: io.AddInputCharacterUTF16(static_cast<ImWchar16>(wparam)); return 0;
        case WM_NCHITTEST: if ((vp->Flags & ImGuiViewportFlags_NoInputs) != 0) return HTTRANSPARENT; break;
        case WM_MOUSEACTIVATE: if ((vp->Flags & ImGuiViewportFlags_NoFocusOnClick) != 0) return MA_NOACTIVATE; break;
        default: break;
        }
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
    if (!g_viewports || g_context == nullptr)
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
        log::write(L"ImGui viewports: off (the renderer is not Direct3D 12, or its device is not up)");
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
    log::write(L"ImGui viewports: on ([client] imgui.viewports=1): drag an addon's window out of the game onto any monitor");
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

void vp_screen_frame()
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
        if (vp != nullptr && vp != ImGui::GetMainViewport() && layout::screen_viewport() == vp->ID) {
            // bigger controls: a 30px-tall bar button and popup rows you can hit without aiming
            ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(12.0f, 9.0f));
            ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(9.0f, 8.0f));
            ImDrawList* bar = ImGui::GetWindowDrawList();
            const ImVec2 bar_at = ImGui::GetCursorScreenPos();
            const float content_w = ImGui::GetContentRegionAvail().x;
            const float right = bar_at.x + content_w;
            const float bar_h = ImGui::GetFrameHeight() + 3.0f;
            const float row_h = ImGui::GetFrameHeight() + 4.0f;
            const float gap = ImGui::GetStyle().ItemSpacing.x;

            // the panels' chips, wrapped into as many rows as the bar's width needs (a narrow window's bar grows down)
            struct VpChip { const std::string* nm; std::string label; float w; float x; float y; };
            std::vector<VpChip> chips;
            {
                const float back_w = ImGui::CalcTextSize("back").x + ImGui::GetStyle().FramePadding.x * 2.0f;
                for (const std::string& nm : layout::screen_names()) {
                    if (ImGui::FindWindowByName(nm.c_str()) == nullptr)
                        continue;
                    const std::string shown = vp_shown_name(nm.c_str());
                    char label[64] = {};
                    std::snprintf(label, sizeof label, "%.22s%s", shown.c_str(), shown.size() > 22 ? "..." : "");
                    VpChip c{&nm, label, 0.0f, 0.0f, 0.0f};
                    c.w = back_w + gap + ImGui::CalcTextSize(label).x;
                    chips.push_back(c);
                }
            }
            float chips_bottom = bar_at.y + bar_h;
            {
                float cx = bar_at.x, cy = bar_at.y + bar_h + 2.0f;
                for (VpChip& c : chips) {
                    if (cx > bar_at.x && cx + c.w > right) {
                        cx = bar_at.x;
                        cy += row_h;
                    }
                    c.x = cx, c.y = cy;
                    cx += c.w + gap;
                }
                if (!chips.empty())
                    chips_bottom = cy + row_h;
            }
            layout::screen_bar(chips_bottom);

            const auto lift = [](float v) { const float w = v * 1.35f + 0.035f; return w > 1.0f ? 1.0f : w; };
            bar->AddRectFilled(bar_at, ImVec2(right, chips_bottom),
                               ImGui::ColorConvertFloat4ToU32(ImVec4(lift(g_vp_screen_bg.x), lift(g_vp_screen_bg.y), lift(g_vp_screen_bg.z), 1.0f)));
            RECT mainc{};
            if (g_vp_main != nullptr)
                GetClientRect(g_vp_main, &mainc);
            const float ratio = vp_dpi_ratio_for(vp);
            const int base_w = mainc.right > 0 ? static_cast<int>(std::lround(mainc.right * ratio)) : 1280;
            const int base_h = mainc.bottom > 0 ? static_cast<int>(std::lround(mainc.bottom * ratio)) : 720;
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
            if (ImGui::BeginPopup("##vp_bg")) {
                ImGui::TextUnformatted("Second screen background");
                float rgbf[3] = {g_vp_screen_bg.x, g_vp_screen_bg.y, g_vp_screen_bg.z};
                if (ImGui::ColorEdit3("##vp_bg_color", rgbf, ImGuiColorEditFlags_DisplayRGB | ImGuiColorEditFlags_Uint8)) {
                    g_vp_screen_bg = ImVec4(rgbf[0], rgbf[1], rgbf[2], 1.0f);
                    vp_screen_save_bg();
                }
                ImGui::TextDisabled("kept in config\\viewports.ini  [screen] bg");
                ImGui::EndPopup();
            }
            ImGui::SameLine();
            if (ImGui::Button("add panel..."))
                ImGui::OpenPopup("##vp_add_panel");
            ImGui::SetNextWindowSizeConstraints(ImVec2(340.0f, 0.0f), ImVec2(700.0f, 1800.0f));
            if (ImGui::BeginPopup("##vp_add_panel")) {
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
                            w->Pos = ImVec2(48.0f, chips_bottom - bar_at.y + 12.0f);
                        vp_screen_save_panels();
                    }
                    ImGui::PopID();
                }
                ImGui::EndPopup();
            }
            // the panels' chips, each with its way back into the game, in their wrapped rows
            for (VpChip& c : chips) {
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
            ImGui::PopStyleVar(2);
        }
    }
    ImGui::End();
    ImGui::PopStyleColor();
    ImGui::PopStyleVar();
    // every assigned panel lives in the screen's viewport (whether or not its addon's Begin goes through the layout layer)
    if (layout::screen_viewport() != 0) {
        ImGuiViewportP* svp = nullptr;
        for (ImGuiViewport* v : GImGui->Viewports)
            if (v != nullptr && v->ID == layout::screen_viewport())
                svp = static_cast<ImGuiViewportP*>(v);
        if (svp != nullptr) {
            for (const std::string& nm : layout::screen_names()) {
                ImGuiWindow* w = ImGui::FindWindowByName(nm.c_str());
                if (w != nullptr && (w->Active || w->WasActive) && w->Viewport != nullptr && w->Viewport != svp)
                    ImGui::SetWindowViewport(w, svp);
            }
        }
    }
}

} // namespace

void present_viewports()
{
    if (!g_viewports || g_context == nullptr || vanacore_gfx_viewports_ready() == 0)
        return;
    const bool visible = shown();
    (void)visible; // (the second screen draws whether the game's interface is hidden or not)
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

} // namespace vanacore::gui
