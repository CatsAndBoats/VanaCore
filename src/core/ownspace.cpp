#include "ownspace.hpp"

#include <imgui.h>
#include <imgui_internal.h>

#include <algorithm>
#include <cmath>
#include <iterator>
#include <unordered_set>

#include "gui.hpp"
#include "layout.hpp"

namespace vanacore::ownspace {
namespace {

// The mouse as ImGui's io has it
struct Mouse {
    ImVec2 pos, prev, delta;
    ImVec2 clicked[ImGuiMouseButton_COUNT];
};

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

bool g_mouse_own = false; // ImGui's mouse this frame is in the interface's pixels
ImVec2 g_mouse_at;        // where it is in the game's
bool g_mouse_split = false; // after_new_frame has put each side's in g_outside and g_inside
Mouse g_given, g_outside, g_inside;

bool g_active = false; // in a scope
int g_from = 0;        // the first window begun in it (ImGuiContext::WindowsActiveCount)
ImVec2 g_display, g_viewport_size, g_viewport_work;
ImVec4 g_clip;
ListMark g_lists[2];

Mouse read_mouse()
{
    const ImGuiIO& io = ImGui::GetIO();
    Mouse m;
    m.pos = io.MousePos;
    m.prev = io.MousePosPrev;
    m.delta = io.MouseDelta;
    std::copy(std::begin(io.MouseClickedPos), std::end(io.MouseClickedPos), std::begin(m.clicked));
    return m;
}

void write_mouse(const Mouse& m)
{
    ImGuiIO& io = ImGui::GetIO();
    io.MousePos = m.pos;
    io.MousePosPrev = m.prev;
    io.MouseDelta = m.delta;
    std::copy(std::begin(m.clicked), std::end(m.clicked), std::begin(io.MouseClickedPos));
}

// A mouse place (none: as it is)
ImVec2 times(ImVec2 p, float x, float y)
{
    return ImGui::IsMousePosValid(&p) ? ImVec2(p.x * x, p.y * y) : p;
}

Mouse times(const Mouse& m, float x, float y)
{
    Mouse out;
    out.pos = times(m.pos, x, y);
    out.prev = times(m.prev, x, y);
    out.delta = ImVec2(m.delta.x * x, m.delta.y * y);
    for (int i = 0; i < ImGuiMouseButton_COUNT; ++i)
        out.clicked[i] = times(m.clicked[i], x, y);
    return out;
}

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
    if (g_mouse_split)
        write_mouse(g_inside);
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
    if (g_mouse_split)
        write_mouse(g_outside);
}

} // namespace

void begin_frame(float ui_w, float ui_h, float game_w, float game_h)
{
    g_screen = {ui_w, ui_h};
    g_view = {game_w / ui_w, game_h / ui_h};
    g_on = ui_w != game_w || ui_h != game_h;
    g_mouse_own = g_mouse_split = false;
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

void mouse(bool own, float x, float y)
{
    g_mouse_own = own;
    g_mouse_at = ImVec2(x, y);
}

void after_new_frame()
{
    if (!g_on)
        return;
    g_given = read_mouse();
    g_mouse_split = true;
    if (g_mouse_own) {
        g_inside = g_given;
        g_outside = times(g_given, g_view.x, g_view.y);
        g_outside.pos = g_mouse_at;
    } else {
        g_outside = g_given;
        g_inside = times(g_given, 1.0f / g_view.x, 1.0f / g_view.y);
    }
    write_mouse(g_outside);
}

void end_frame()
{
    if (g_mouse_split)
        write_mouse(g_given);
    g_mouse_split = false;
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
    if (entered_)
        enter();
}

Scope::~Scope()
{
    if (entered_ && g_active)
        leave();
}

Suspend::Suspend() : left_(g_active)
{
    if (!left_)
        return;
    leave();
    ImGui::PushFont(nullptr, GImGui->FontSizeBase * std::sqrt(g_view.x * g_view.y));
}

Suspend::~Suspend()
{
    if (!left_)
        return;
    ImGui::PopFont();
    enter();
}

} // namespace vanacore::ownspace
