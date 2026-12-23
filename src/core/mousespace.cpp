#include "mousespace.hpp"

#include <algorithm>
#include <iterator>
#include <vector>

namespace vanacore::mousespace {
namespace {

// The mouse as ImGui's io has it
struct Mouse {
    ImVec2 pos, prev, delta;
    ImVec2 clicked[ImGuiMouseButton_COUNT];
};

bool g_split = false;
Mouse g_given;              // as ImGui had it at NewFrame
Mouse g_screen;             // on the screen
Mouse g_now;                // as it was last put in io: what's different there, an addon changed
std::vector<Mouse> g_outer; // what io had before each enter

Mouse read()
{
    const ImGuiIO& io = ImGui::GetIO();
    Mouse m;
    m.pos = io.MousePos;
    m.prev = io.MousePosPrev;
    m.delta = io.MouseDelta;
    std::copy(std::begin(io.MouseClickedPos), std::end(io.MouseClickedPos), std::begin(m.clicked));
    return m;
}

void write(const Mouse& m)
{
    ImGuiIO& io = ImGui::GetIO();
    io.MousePos = m.pos;
    io.MousePosPrev = m.prev;
    io.MouseDelta = m.delta;
    std::copy(std::begin(m.clicked), std::end(m.clicked), std::begin(io.MouseClickedPos));
    g_now = m;
}

// ImGui::ResetMouseDragDelta called since io was last written: the drag starts again from where the mouse is, in everyone's
// pixels. Put back as it was, an addon that drags its own window by how far the mouse went since the last frame (XIHQ) moved
// it by the whole way since the press, every frame, and it shot off (reported 2026-12-23).
void take_resets()
{
    const ImGuiIO& io = ImGui::GetIO();
    for (int i = 0; i < ImGuiMouseButton_COUNT; ++i) {
        if (io.MouseClickedPos[i].x == g_now.clicked[i].x && io.MouseClickedPos[i].y == g_now.clicked[i].y)
            continue;
        g_given.clicked[i] = g_given.pos;
        g_screen.clicked[i] = g_screen.pos;
        g_now.clicked[i] = g_now.pos;
        for (Mouse& m : g_outer)
            m.clicked[i] = m.pos;
    }
}

// A mouse place (none: as it is)
ImVec2 in(const Space& space, ImVec2 p)
{
    return ImGui::IsMousePosValid(&p) ? ImVec2(p.x * space.scale.x + space.shift.x, p.y * space.scale.y + space.shift.y) : p;
}

} // namespace

void begin_frame(bool split, ImVec2 at)
{
    g_outer.clear();
    g_given = read();
    g_split = split;
    if (!split) {
        g_screen = g_given;
        return;
    }
    const ImGuiIO& io = ImGui::GetIO();
    g_screen.prev = g_screen.pos;
    g_screen.pos = at;
    const bool moved = ImGui::IsMousePosValid(&g_screen.pos) && ImGui::IsMousePosValid(&g_screen.prev);
    g_screen.delta = moved ? ImVec2(at.x - g_screen.prev.x, at.y - g_screen.prev.y) : ImVec2(0, 0);
    for (int i = 0; i < ImGuiMouseButton_COUNT; ++i)
        if (io.MouseClicked[i])
            g_screen.clicked[i] = at;
    write(g_screen);
}

void end_frame()
{
    if (g_split) {
        take_resets();
        write(g_given);
    }
    g_split = false;
    g_outer.clear();
}

void enter(const Space& space)
{
    if (!g_split)
        return;
    take_resets();
    g_outer.push_back(g_now);
    if (space.given) {
        write(g_given);
        return;
    }
    Mouse m;
    m.pos = in(space, g_screen.pos);
    m.prev = in(space, g_screen.prev);
    m.delta = ImVec2(g_screen.delta.x * space.scale.x, g_screen.delta.y * space.scale.y);
    for (int i = 0; i < ImGuiMouseButton_COUNT; ++i)
        m.clicked[i] = in(space, g_screen.clicked[i]);
    write(m);
}

std::size_t depth()
{
    return g_outer.size();
}

void leave_to(std::size_t depth)
{
    if (!g_split || g_outer.size() <= depth)
        return;
    take_resets();
    write(g_outer[depth]);
    g_outer.resize(depth);
}

ImVec2 on_screen()
{
    return g_screen.pos;
}

} // namespace vanacore::mousespace
