#include "ownspace.hpp"

#include <imgui.h>
#include <imgui_internal.h>

#include <algorithm>
#include <cmath>
#include <iterator>
#include <unordered_set>

#include "gui.hpp"
#include "layout.hpp"
#include "mousespace.hpp"

namespace vanacore::ownspace {
namespace {

// One of ImGui's screen-wide lists as the scope began: what's drawn on it from there on is the addon's
struct ListMark {
    ImDrawList* list = nullptr;
    int vertices = 0, command = 0, clips = 0;
};

View g_view;
View g_screen; // the interface's size
bool g_on = false;
std::unordered_set<const ImGuiWindow*> g_windows; // the own addons' windows of the last whole frame
std::unordered_set<const ImGuiWindow*> g_begun;   // ... begun so far in this one

bool g_active = false; // in a scope
int g_from = 0;        // the first window begun in it (ImGuiContext::WindowsActiveCount)
ImVec2 g_display, g_viewport_size, g_viewport_work;
ImVec4 g_clip;
ListMark g_lists[2];

void scale_clip(ImDrawCmd& command)
{
    command.ClipRect = ImVec4(command.ClipRect.x * g_view.x, command.ClipRect.y * g_view.y, command.ClipRect.z * g_view.x,
                              command.ClipRect.w * g_view.y);
}

void scale_list(ImDrawList* list, int vertices, int command)
{
    for (int i = vertices; i < list->VtxBuffer.Size; ++i) {
        ImVec2& pos = list->VtxBuffer.Data[i].pos;
        pos = ImVec2(pos.x * g_view.x, pos.y * g_view.y);
    }
    for (int i = command; i < list->CmdBuffer.Size; ++i)
        scale_clip(list->CmdBuffer.Data[i]);
}

// What's drawn on `list` from here on in a command of its own, clipped to the interface's screen
ListMark mark(ImDrawList* list)
{
    ListMark m;
    m.list = list;
    m.clips = list->_ClipRectStack.Size;
    list->PushClipRect(ImVec2(0, 0), ImVec2(g_screen.x, g_screen.y), false);
    if (list->CmdBuffer.back().ElemCount != 0)
        list->AddDrawCmd();
    m.vertices = list->VtxBuffer.Size;
    m.command = list->CmdBuffer.Size - 1;
    return m;
}

void close(const ListMark& m)
{
    scale_list(m.list, m.vertices, m.command);
    while (m.list->_ClipRectStack.Size > std::max(m.clips, 1)) // (and one the addon pushed and left)
        m.list->PopClipRect();
}

void enter()
{
    ImGuiContext& g = *GImGui;
    // (the lists are made for the frame, at ImGui's own size, when first asked for)
    ImDrawList* background = ImGui::GetBackgroundDrawList();
    ImDrawList* foreground = ImGui::GetForegroundDrawList();
    ImGuiViewport* viewport = ImGui::GetMainViewport();
    const ImVec2 size(g_screen.x, g_screen.y);
    g_display = g.IO.DisplaySize;
    g_viewport_size = viewport->Size;
    g_viewport_work = viewport->WorkSize;
    g_clip = g.DrawListSharedData.ClipRectFullscreen;
    g.IO.DisplaySize = viewport->Size = viewport->WorkSize = size;
    g.DrawListSharedData.ClipRectFullscreen = ImVec4(0, 0, size.x, size.y);
    g_lists[0] = mark(background);
    g_lists[1] = mark(foreground);
    g_from = g.WindowsActiveCount;
    g_active = true;
}

void leave()
{
    ImGuiContext& g = *GImGui;
    g_active = false;
    layout::clip_end(); // (a window left open, its viewport widened)
    for (const ImGuiWindow* window : g.Windows)
        if (window->Active && window->BeginOrderWithinContext >= g_from)
            g_begun.insert(window);
    for (const ListMark& m : g_lists)
        close(m);
    ImGuiViewport* viewport = ImGui::GetMainViewport();
    g.IO.DisplaySize = g_display;
    viewport->Size = g_viewport_size;
    viewport->WorkSize = g_viewport_work;
    g.DrawListSharedData.ClipRectFullscreen = g_clip;
}

} // namespace

void begin_frame(float ui_w, float ui_h, float game_w, float game_h)
{
    g_screen = {ui_w, ui_h};
    g_view = {game_w / ui_w, game_h / ui_h};
    g_on = ui_w != game_w || ui_h != game_h;
    layout::own_screen(ui_w, ui_h, game_w, game_h);
}

bool on()
{
    return g_on;
}

View view()
{
    return g_view;
}

View screen()
{
    return g_screen;
}

bool has(const ImGuiWindow* window)
{
    if (!g_on || window == nullptr)
        return false;
    if (g_active && window->Active && window->BeginOrderWithinContext >= g_from)
        return true;
    return g_windows.count(window) != 0;
}

void end_frame()
{
    g_windows.swap(g_begun);
    g_begun.clear();
}

void apply()
{
    if (!g_on)
        return;
    for (const ImGuiWindow* window : g_windows)
        scale_list(window->DrawList, 0, 0);
}

Scope::Scope(bool own) : entered_(own && g_on && !g_active && GImGui != nullptr && gui::in_frame())
{
    if (!entered_)
        return;
    mouse_ = mousespace::depth();
    mousespace::enter({ImVec2(1.0f / g_view.x, 1.0f / g_view.y)});
    enter();
}

Scope::~Scope()
{
    if (!entered_)
        return;
    if (g_active)
        leave();
    mousespace::leave_to(mouse_); // (whatever window it left open)
}

Suspend::Suspend() : left_(g_active)
{
    if (!left_)
        return;
    leave();
    mouse_ = mousespace::depth();
    mousespace::enter({});
    ImGui::PushFont(nullptr, GImGui->FontSizeBase * std::sqrt(g_view.x * g_view.y));
}

Suspend::~Suspend()
{
    if (!left_)
        return;
    ImGui::PopFont();
    mousespace::leave_to(mouse_);
    enter();
}

} // namespace vanacore::ownspace
