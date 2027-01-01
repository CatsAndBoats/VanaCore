#include "layout.hpp"

#include <windows.h>

#include <imgui.h>
#include <imgui_internal.h>

#include <algorithm>
#include <map>
#include <set>
#include <string>

namespace vanacore::layout {

// A window on a viewport of its own (the second screen, [client] imgui.viewports): the layout layer leaves it alone
// (its own place and size are ImGui's and the OS window's, kept in imgui.ini), so nothing here pins, clamps or scales it.
bool detached_window(const ImGuiWindow* window)
{
    if (GImGui == nullptr || window == nullptr || window->Viewport == nullptr)
        return false;
    if ((GImGui->IO.ConfigFlags & ImGuiConfigFlags_ViewportsEnable) == 0)
        return false;
    const ImGuiViewport* main_vp = ImGui::GetMainViewport();
    return main_vp != nullptr && window->Viewport != main_vp;
}

float g_screen_bar = 44.0f;              // where the second screen's bar ends (units)
void screen_bar(float height) { g_screen_bar = height; }
ImGuiID g_screen_vp = 0;                 // the second screen's viewport (0: none yet)
std::set<std::string> g_screen_names;    // the windows assigned to it
std::map<std::string, ImVec2> g_screen_pos; // where each sits on it (global units)
std::map<std::string, ImVec2> g_last_main; // where each last rested in the game

void screen_viewport(ImGuiID id) { g_screen_vp = id; }
ImGuiID screen_viewport() { return g_screen_vp; }
void screen_remember_pos(const char* name, float x, float y)
{
    if (name != nullptr && *name != '\0')
        g_screen_pos[name] = ImVec2(x, y);
}
bool screen_pos_of(const std::string& name, float& x, float& y)
{
    const auto found = g_screen_pos.find(name);
    if (found == g_screen_pos.end())
        return false;
    x = found->second.x, y = found->second.y;
    return true;
}
void main_remember_pos(const char* name, float x, float y)
{
    if (name != nullptr && *name != '\0')
        g_last_main[name] = ImVec2(x, y);
}
bool screen_allows_pos(const char* name, float x, float y)
{
    if (!screen_is(name) || g_screen_vp == 0 || GImGui == nullptr)
        return true;
    for (const ImGuiViewport* v : GImGui->Viewports)
        if (v != nullptr && v->ID == g_screen_vp)
            return x >= v->Pos.x - 8.0f && y >= v->Pos.y - 8.0f && x < v->Pos.x + v->Size.x - 32.0f && y < v->Pos.y + v->Size.y - 24.0f;
    return true;
}
void* current_viewport()
{
    return GImGui != nullptr && GImGui->CurrentWindow != nullptr ? static_cast<void*>(GImGui->CurrentWindow->Viewport) : nullptr;
}
void screen_set(const char* name, bool on)
{
    if (name == nullptr || *name == '\0')
        return;
    if (on)
        g_screen_names.insert(name);
    else
        g_screen_names.erase(name);
}
bool screen_is(const char* name) { return name != nullptr && g_screen_names.count(name) != 0; }
const std::set<std::string>& screen_names() { return g_screen_names; }
bool last_main_pos(const std::string& name, float& x, float& y)
{
    const auto found = g_last_main.find(name);
    if (found == g_last_main.end())
        return false;
    x = found->second.x, y = found->second.y;
    return true;
}

bool viewports_before_begin(const char* name, ImGuiWindow* first)
{
    if (name == nullptr || GImGui == nullptr || (GImGui->IO.ConfigFlags & ImGuiConfigFlags_ViewportsEnable) == 0)
        return false;
    if ((GImGui->IO.ConfigFlags & ImGuiConfigFlags_ViewportsEnable) != 0) {
        if (g_screen_vp != 0 && g_screen_names.count(name) != 0) {
            // on the second screen: its viewport, its place as its addon puts it, in the game's own units; the layout
            // leaves it alone. What is outside the screen's canvas (a narrower window now, or the addon's place in the
            // game) is brought inside: it can't be dragged or drawn past the screen
            ImGui::SetNextWindowViewport(g_screen_vp);
            const ImGuiViewport* svp = nullptr;
            for (const ImGuiViewport* v : GImGui->Viewports)
                if (v != nullptr && v->ID == g_screen_vp)
                    svp = v;
            if (svp != nullptr) {
                ImGuiNextWindowData& next = GImGui->NextWindowData;
                ImVec2 target;
                bool have = false;
                if ((next.HasFlags & ImGuiNextWindowDataFlags_HasPos) != 0 && (next.PosCond & ImGuiCond_Always) != 0) {
                    target = next.PosVal;
                    have = true;
                } else if (first != nullptr) {
                    target = first->Pos;
                    have = true;
                }
                if (have) {
                    const ImVec2 sz = first != nullptr ? first->Size : ImVec2(0.0f, 0.0f);
                    const float min_y = g_screen_bar + 4.0f;
                    const float max_x = std::max(0.0f, svp->Size.x - (sz.x > 0.0f ? std::min(sz.x, svp->Size.x) : 120.0f));
                    const float room_y = svp->Size.y - min_y;
                    const float max_y = min_y + std::max(0.0f, room_y - (sz.y > 0.0f ? std::min(sz.y, room_y) : 80.0f));
                    const ImVec2 cl(std::min(std::max(target.x, 0.0f), max_x), std::min(std::max(target.y, min_y), max_y));
                    if (cl.x != target.x || cl.y != target.y)
                        ImGui::SetNextWindowPos(cl, ImGuiCond_Always);
                }
            }
            return true;
        }
        // in the game: pinned there (dragging moves a window about the game, it never leaves by itself)
        ImGui::SetNextWindowViewport(GImGui->Viewports[0]->ID);
        if (first != nullptr) {
            const ImGuiWindow* moving = GImGui->MovingWindow != nullptr ? GImGui->MovingWindow->RootWindowDockTree : nullptr;
            if (moving != first)
                g_last_main[name] = ImVec2(first->Pos.x, first->Pos.y);
        }
    }
    return false;
}

} // namespace vanacore::layout
