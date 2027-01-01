#include "layout.hpp"

#include <windows.h>

#include <imgui.h>
#include <imgui_internal.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cwchar>
#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "game.hpp"
#include "gamepad.hpp"
#include "gui.hpp"
#include "json.hpp"
#include "layout_saved.hpp"
#include "log.hpp"
#include "mousespace.hpp"
#include "ownspace.hpp"

namespace vanacore::layout {
namespace {

// What's set for a window (config\layout.json).
struct Entry {
    std::string owner;    // who drew it when it was last seen
    float x = 0, y = 0;   // where it was last seen; a placed one goes back there as it appears
    bool placed = false;  // ImGui places it: put at x, y as it appears, and kept where it's dragged to
    float dx = 0, dy = 0; // its addon places it every frame: added to that
    float scale = 1;
    bool objects = false; // its addon's fonts and primitives, not an ImGui window (x, y: where they were drawn, dx, dy with it)
    bool locked = false;     // the mouse can't drag or resize it (set_flags)
    bool no_pointer = false; // the mouse goes through it
};

// A stretch of one of ImGui's screen-wide draw lists (foreground, background) a window drew on.
struct Segment {
    ImDrawList* list;
    int from, to; // vertices
};

// What a window its addon puts by where another of its windows is, is kept against (layout_attach.h)
struct Attached {
    std::string to;      // that window (empty: none)
    bool docked = false; // beside it; else a click in it opened this one
    bool right = false, up = false; // kept by its right edge, by its bottom one
    ImVec2 off{};        // its corner from that one's, as their addon has them
    ImVec2 asked{}, size{}; // where its addon puts it, and how big
    float scale = 1;     // what that one is drawn at
    ImVec2 shift{};      // how far from where its addon puts it, it's drawn
    int lost = 0;        // frames it hasn't been beside it
};

// What's seen of a window while the game runs.
struct Seen {
    std::string owner;
    int frame = -10;        // the last frame it was begun in
    int appeared = -10;     // the frame it appeared in
    int placed_frame = -10; // the last frame its addon placed it (SetNextWindowPos or SetWindowPos, ImGuiCond_Always)
    bool pinned = false;    // ... and the frame before too: its addon places it every frame
    int dragged_frame = -10; // the last frame its addon placed it by dragging it itself (layout_drag.h)
    ImVec2 asked{}, gave{}; // where its addon put it on its last placed frame, and where it went with the offset
    bool gave_valid = false;
    bool echo = false;      // last frame its addon asked for where it went the frame before (see addon_places)
    bool move = false;      // set() moved it: put at its entry's x, y at its next Begin
    bool menu = false;      // a list or menu, open where its addon puts it whatever place it has here (opens_as_menu)
    int focus_frame = -10;  // the last frame its addon asked for the focus (SetNextWindowFocus)
    ImVec2 pos{}, size{};   // as the last frame it was drawn in ended
    ImGuiWindow* window = nullptr; // ImGui's, once begun
    ImVec2 anchor{}, anchor_pos{}, anchor_size{}; // an own addon's: its place as a share of its screen, and for which (own_screen)
    ImVec2 shift{};                // how far the addon scale moves it in from the screen's edge as it's drawn (edge_shift)
    int drawn_frame = -10;         // the frame `drawn` is for
    std::vector<Segment> drawn;    // what it drew on the foreground and background lists, between its Begin and End
    ImVec2 want{};                 // where its addon last asked for it, as it appeared or every frame (layout_account.h)
    bool wanted = false;
    bool brought = false;          // ImGui brought it onto the screen, to `brought_to`, from where it's kept (layout_keep.h)
    ImVec2 brought_to{}, kept_at{};
    Attached attached;
};

// A window between its Begin and End: where the foreground and background lists were as it began (or as a window begun
// inside it ended).
struct Open {
    ImGuiWindow* window = nullptr;
    Seen* seen = nullptr;
    int fg = 0, bg = 0;
    float scale = 1; // what it's drawn at (widen_viewport while what's inside it is begun)
    ImVec2 low;  // ... and the point of its own pixels at the screen's top left (shown_from)
    std::size_t mouse = 0; // mousespace::depth() before it
};

// A window drawn at a scale this frame: its top-left corner (where the scale is from), its scale, and where that corner
// is drawn (its own place, but for the addon scale's shift at the screen's edge).
struct Scaled {
    ImGuiWindow* window = nullptr;
    ImVec2 origin;
    float scale = 1.0f;
    ImVec2 at;
};

std::wstring g_file;
std::map<std::string, Entry> g_entries;
std::map<std::string, Seen> g_seen;
std::vector<Window> g_shown; // the windows the last frame drew
std::vector<Window> g_objects_shown; // the owners' fonts and primitives the last frame drew (objects()), every source's
std::map<int, std::vector<Window>> g_objects_by_source; // ... by objects()'s source
std::map<int, std::map<std::string, objectscale::State>> g_object_states; // ... and what each is scaled from, by name
std::vector<Open> g_open;
std::vector<Scaled> g_scaled;           // as the last frame ended
ImGuiWindow* g_mouse_window = nullptr;  // the scaled window ImGui was given the mouse in the pixels of, this frame
ImGuiWindow* g_hovered = nullptr;       // the window under the mouse as the windows are drawn
ImGuiWindow* g_held = nullptr;          // the scaled window a press began in: the mouse stays in its pixels until let go
bool g_held_own = false;                // ... or an own addon's window (ownspace.hpp)
bool g_mouse_own = false;               // ImGui was given the mouse in the own addons' pixels, this frame
ImVec2 g_move_shift;                    // its own pixels less the screen's at the press (mouse_in: while it's dragged)
bool g_set_hovered = false;             // after_new_frame puts g_hovered in place of ImGui's
bool g_dirty = false;
ULONGLONG g_changed = 0;
std::string g_highlight;
int g_highlight_frame = -10;
float g_own_scale = 1.0f; // the scale of the windows VanaCore's C++ draws, back to its interface's size (set_own_scale)
float g_addon_scale = 1.0f; // [addons] windows.scale: every addon's and plugin's windows and objects, times their own scale

// VanaCore's own ImGui windows: its addons' ("vanacore/keybinds"), and those its C++ draws (/vana stats and graph)
bool own_owner(const std::string& owner)
{
    return owner.rfind("vanacore/", 0) == 0;
}

bool own_window(const ImGuiWindow* window)
{
    const std::string_view name = window->Name;
    return name.rfind("VanaCore ", 0) == 0 || name.find("###vana_") != std::string_view::npos;
}

bool own_window_name(const char* name)
{
    const std::string_view text = name;
    return text.rfind("VanaCore ", 0) == 0 || text.find("###vana_") != std::string_view::npos;
}

constexpr float kSmallestScreen = 320.0f; // under it the game's window is minimized, or on its way
ImVec2 g_own_screen{};                    // the size the own addons' windows are placed for
bool g_own_small = false;                 // the screen is under that now: where they're pushed to isn't kept

bool g_account = false; // [addons] layout.account: the account's own places, not layout.json's (layout_account.h)

constexpr ULONGLONG kSaveDelayMs = 500;
constexpr ImGuiWindowFlags kNotTopLevel = ImGuiWindowFlags_ChildWindow | ImGuiWindowFlags_Tooltip | ImGuiWindowFlags_Popup;

bool same(ImVec2 a, ImVec2 b)
{
    return std::fabs(a.x - b.x) < 0.5f && std::fabs(a.y - b.y) < 0.5f;
}

#include "layout_shared.h"
#include "layout_own.h"

// `parts` of window `name` changed here, for layout.json
void touch(const std::string& name, unsigned parts)
{
    g_touched[name] |= parts;
    g_dirty = true;
    g_changed = GetTickCount64();
}

Entry* entry_of(const std::string& name)
{
    const auto found = g_entries.find(name);
    return found != g_entries.end() ? &found->second : nullptr;
}

#include "layout_drag.h"
#include "layout_keep.h"

// What a window's entry adds to its addon's flags at its Begin (set_flags): locked, NoMove and NoResize; no pointer
// events, NoInputs (no mouse, no keyboard or gamepad navigation, never focused by it)
int flags_of(const Entry* e)
{
    if (e == nullptr || e->objects)
        return 0;
    return (e->locked ? ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize : 0) | (e->no_pointer ? ImGuiWindowFlags_NoInputs : 0);
}

// A window with no pointer events: its child windows let the mouse through too (ImGui's don't take NoMouseInputs from the
// window they're in), set as this frame drew them for the next frame's search for the window under the mouse and for
// gui.cpp's publish (where the game keeps the mouse). Their Begin puts their own flags back each frame.
void no_pointer_children()
{
    for (ImGuiWindow* window : GImGui->Windows) {
        if (!window->Active || (window->Flags & ImGuiWindowFlags_ChildWindow) == 0 || window->RootWindow == nullptr)
            continue;
        if ((window->RootWindow->Flags & ImGuiWindowFlags_NoMouseInputs) == 0)
            continue;
        const Entry* e = entry_of(window->RootWindow->Name);
        if (e != nullptr && e->no_pointer)
            window->Flags |= ImGuiWindowFlags_NoInputs;
    }
}

// ---- Scale --------------------------------------------------------------------------------------

// The addon scale's part of what's `size` big (its own scale in it) on a `screen` big screen. Made bigger, it's never more
// than fits: a tall window's last buttons would be off the screen. What covers the screen (an overlay that draws over the
// world, marks on its edges) is left as it is: scaled, nothing on it would be where it belongs.
float addon_scale_for(ImVec2 size, ImVec2 screen)
{
    if (g_addon_scale == 1 || size.x <= 0 || size.y <= 0 || screen.x <= 0 || screen.y <= 0)
        return g_addon_scale;
    if (g_addon_scale > 1)
        return std::clamp(std::min(screen.x / size.x, screen.y / size.y), 1.0f, g_addon_scale);
    return size.x >= screen.x * 0.95f && size.y >= screen.y * 0.95f ? 1.0f : g_addon_scale;
}

// The /vana window and the HUD Manager (and the rest the vana addon draws) have a scale of their own (Window scale)
bool takes_addon_scale(const std::string& owner)
{
    return owner != "vanacore/vana";
}

ImVec2 screen_of(const std::string& owner)
{
    if (!own_owner(owner))
        return GImGui->IO.DisplaySize;
    const ownspace::View screen = ownspace::screen();
    return ImVec2(screen.x, screen.y);
}

// What a window is drawn at: its own scale times the addon scale
float scale_of(const Seen& s, const Entry* e, const ImGuiWindow* window)
{
    const float own = e != nullptr ? e->scale : 1.0f;
    if (own == 1 && !s.attached.to.empty())
        return s.attached.scale;
    if (g_addon_scale == 1 || !takes_addon_scale(s.owner))
        return own;
    const ImVec2 size = window != nullptr ? ImVec2(window->Size.x * own, window->Size.y * own) : ImVec2(0, 0);
    return own * addon_scale_for(size, screen_of(s.owner));
}

// One way across or down: how far something at `at`, `was` long before the addon scale and `now` with it, is moved so that
// growing doesn't take it off the screen's far edge (no further off than it was)
float edge_shift(float at, float was, float now, float screen)
{
    if (now <= was || screen <= 0)
        return 0;
    return std::min(0.0f, screen - now + std::max(0.0f, at + was - screen) - at);
}
ImVec2 edge_shift(ImVec2 at, ImVec2 size, float own, float scale, ImVec2 screen)
{
    return ImVec2(edge_shift(at.x, size.x * own, size.x * scale, screen.x), edge_shift(at.y, size.y * own, size.y * scale, screen.y));
}

// "Text and shapes##objects/windower/bars", all of an addon's, has "HP##objects/windower/bars/hp" for a part
bool part_of(const std::string& name, const std::string& whole)
{
    const size_t at = whole.find("##objects/windower/");
    return at != std::string::npos && name.size() > whole.size() - at && name.find(whole.substr(at) + "/") != std::string::npos;
}

// A group's objects scaled anew from where they are, as it's moved or scaled here (and its parts', which are where it has them)
void forget_objects(const std::string& name)
{
    for (auto& each : g_object_states)
        std::erase_if(each.second, [&](const auto& state) { return state.first == name || part_of(state.first, name); });
}

// A mouse button is down, as ImGui last took the buttons
bool mouse_held()
{
    bool held = false;
    for (const bool down : GImGui->IO.MouseDown)
        held = held || down;
    return held;
}

#include "layout_attach.h"

// A window's shift this frame. While the mouse holds it, the one it had at the press: worked out again, a window resized
// at the edge would move from under the mouse, which would resize it again. One being dragged is put where it's drawn
// instead (from the next frame: its place goes with the mouse's), so it follows the mouse and stays where it's let go.
ImVec2 shift_of(Seen& s, const Entry* e, float scale)
{
    if (!s.attached.to.empty()) { // (moves as the other one does)
        follow_attached(s, e);
        return s.shift = s.attached.shift;
    }
    if (g_held != s.window || !mouse_held())
        return s.shift = edge_shift(s.pos, s.size, e != nullptr ? e->scale : 1.0f, scale, screen_of(s.owner));
    const ImGuiWindow* moving = GImGui->MovingWindow;
    const bool dragged = moving != nullptr && moving->RootWindow == s.window && ImGui::IsMouseDragging(ImGuiMouseButton_Left);
    if (!dragged || s.pinned) // (only clicked, or its addon places it: the mouse doesn't move it)
        return s.shift;
    g_move_shift = ImVec2(g_move_shift.x + s.shift.x, g_move_shift.y + s.shift.y);
    return std::exchange(s.shift, ImVec2(0, 0));
}

const Scaled* scaled_of(const ImGuiWindow* window)
{
    for (const Scaled& s : g_scaled)
        if (s.window == window && window != nullptr)
            return &s;
    return nullptr;
}

// The scaled window `window` is drawn as part of: itself, or the one it's a child window of; for a popup, the window it
// was opened from; for a tooltip (at the mouse), the one it was begun in, whose mouse it's at. Null: none.
const Scaled* scale_of_window(const ImGuiWindow* window)
{
    for (int depth = 0; window != nullptr && depth < 8; ++depth) {
        const ImGuiWindow* root = window->RootWindow;
        if (const Scaled* s = scaled_of(root))
            return s;
        if ((root->Flags & ImGuiWindowFlags_Tooltip) != 0)
            window = root->ParentWindowInBeginStack;
        else if ((root->Flags & ImGuiWindowFlags_Popup) != 0)
            window = root->ParentWindow;
        else
            return nullptr;
    }
    return nullptr;
}

// What's between a window's own pixels and where it's drawn: the scaled window it's part of (null: none), then an own
// addon's interface pixels put on the game's (ownspace.hpp).
struct Place {
    const Scaled* scaled = nullptr;
    bool own = false;
};
Place place_of(const ImGuiWindow* window)
{
    return {scale_of_window(window), ownspace::has(window)};
}

// An own addon's point (the interface's pixels) in the game's, and back
ImVec2 from_own(ImVec2 p)
{
    const ownspace::View v = ownspace::view();
    return ImVec2(p.x * v.x, p.y * v.y);
}
ImVec2 to_own(ImVec2 p)
{
    const ownspace::View v = ownspace::view();
    return ImVec2(p.x / v.x, p.y / v.y);
}

// A point in a scaled window's own pixels to where it's drawn, and back.
ImVec2 drawn_at(const Scaled& s, ImVec2 p)
{
    return ImVec2(s.at.x + (p.x - s.origin.x) * s.scale, s.at.y + (p.y - s.origin.y) * s.scale);
}
ImVec2 own_at(const Scaled& s, ImVec2 p)
{
    return ImVec2(s.origin.x + (p.x - s.at.x) / s.scale, s.origin.y + (p.y - s.at.y) / s.scale);
}

ImVec2 drawn_at(const Place& in, ImVec2 p)
{
    if (in.scaled != nullptr)
        p = drawn_at(*in.scaled, p);
    return in.own ? from_own(p) : p;
}
ImVec2 own_at(const Place& in, ImVec2 p)
{
    if (in.own)
        p = to_own(p);
    return in.scaled != nullptr ? own_at(*in.scaled, p) : p;
}

// The mouse as ImGui is to see it in the window at `in`. While ImGui drags that window (its title, its body) the mouse
// keeps the shift it had at the press, so the window follows it pixel for pixel: in own_at's pixels, from the corner the
// window moved to the frame before, each frame's move came back bigger (1 / scale) and the window jumped about. The same
// for one its addon drags itself (g_carried).
ImVec2 mouse_in(const Place& in, ImVec2 mouse)
{
    if (in.own)
        mouse = to_own(mouse);
    if (in.scaled == nullptr)
        return mouse;
    const ImGuiWindow* moving = GImGui->MovingWindow;
    if (in.scaled->window == g_carried || (moving != nullptr && moving->RootWindow == in.scaled->window))
        return ImVec2(mouse.x + g_move_shift.x, mouse.y + g_move_shift.y);
    const ImVec2 at = own_at(*in.scaled, mouse);
    g_move_shift = ImVec2(at.x - mouse.x, at.y - mouse.y);
    return at;
}

void scale_vertices(ImDrawList* list, int from, int to, const Scaled& s)
{
    to = std::min(to, list->VtxBuffer.Size);
    for (int i = std::max(0, from); i < to; ++i)
        list->VtxBuffer.Data[i].pos = drawn_at(s, list->VtxBuffer.Data[i].pos);
}

// A window's whole draw list, its clipping with it.
void scale_list(ImDrawList* list, const Scaled& s)
{
    scale_vertices(list, 0, list->VtxBuffer.Size, s);
    for (ImDrawCmd& command : list->CmdBuffer) {
        const ImVec2 a = drawn_at(s, ImVec2(command.ClipRect.x, command.ClipRect.y));
        const ImVec2 b = drawn_at(s, ImVec2(command.ClipRect.z, command.ClipRect.w));
        command.ClipRect = ImVec4(a.x, a.y, b.x, b.y);
    }
}

// What the open window drew on the foreground and background lists since it began (or a window inside it ended).
void close_segment(const Open& open)
{
    ImDrawList* fg = ImGui::GetForegroundDrawList();
    ImDrawList* bg = ImGui::GetBackgroundDrawList();
    if (fg->VtxBuffer.Size > open.fg)
        open.seen->drawn.push_back({fg, open.fg, fg->VtxBuffer.Size});
    if (bg->VtxBuffer.Size > open.bg)
        open.seen->drawn.push_back({bg, open.bg, bg->VtxBuffer.Size});
}

// An own addon's point as it's kept in the files, in the game's pixels, and back: from_own and to_own with the screen its
// windows are placed for (own_screen), which a minimized window's isn't
ownspace::View g_kept_view;
ImVec2 to_file(ImVec2 p)
{
    return ImVec2(p.x * g_kept_view.x, p.y * g_kept_view.y);
}
ImVec2 from_file(ImVec2 p)
{
    return ImVec2(p.x / g_kept_view.x, p.y / g_kept_view.y);
}

// To the nearest pixel. ImGui cuts a place down to a whole one, which moved an own addon's window up and left by a pixel or
// more at every start with a game bigger than the interface.
ImVec2 whole(ImVec2 p)
{
    return ImVec2(std::round(p.x), std::round(p.y));
}

// ---- config\layout.json -------------------------------------------------------------------------

void load()
{
    g_touched.clear();
    const SharedLock lock;
    std::string text, error;
    const Read read = read_shared(g_file, text);
    if (read == Read::Refused)
        log::write(L"Layout: %ls couldn't be read: windows are where their addons put them", g_file.c_str());
    if (read != Read::Ok)
        return;
    Lines lines;
    if (!layout_lines(text, lines, error)) {
        log::write(L"Layout: %ls isn't JSON (%hs): nothing in it used", g_file.c_str(), error.c_str());
        return;
    }
    for (const auto& [name, value] : lines) {
        Entry e;
        e.owner = value.get_string("owner");
        e.x = static_cast<float>(value.get_number("x"));
        e.y = static_cast<float>(value.get_number("y"));
        e.placed = value.get_bool("placed");
        e.dx = static_cast<float>(value.get_number("dx"));
        e.dy = static_cast<float>(value.get_number("dy"));
        e.scale = std::clamp(static_cast<float>(value.get_number("scale", 1)), 0.25f, 4.0f);
        e.objects = value.get_bool("objects");
        e.locked = value.get_bool("locked");
        e.no_pointer = value.get_bool("no_pointer");
        g_entries[name] = e;
    }
    log::write(L"Layout: %u window(s) from %ls", static_cast<unsigned>(g_entries.size()), g_file.c_str());
}

// This game's windows as layout.json has them
Lines own_lines()
{
    Lines lines;
    for (const auto& [name, e] : g_entries) {
        json::Value v = json::Value::make_object();
        v["owner"] = e.owner;
        // (an own addon's too in the game's pixels, the same whatever size the game's window is: own_screen puts them back)
        const bool own = own_owner(e.owner);
        const ImVec2 at = own ? to_file(ImVec2(e.x, e.y)) : ImVec2(e.x, e.y);
        const ImVec2 moved = own ? to_file(ImVec2(e.dx, e.dy)) : ImVec2(e.dx, e.dy);
        v["x"] = std::round(at.x);
        v["y"] = std::round(at.y);
        v["placed"] = e.placed;
        v["dx"] = std::round(moved.x);
        v["dy"] = std::round(moved.y);
        v["scale"] = std::round(e.scale * 1000) / 1000;
        if (e.objects)
            v["objects"] = true;
        if (e.locked)
            v["locked"] = true;
        if (e.no_pointer)
            v["no_pointer"] = true;
        lines[name] = std::move(v);
    }
    return lines;
}

// What changed here, into the file as it is now (layout_shared.h). A window to a line, so it reads (and diffs) as a list.
void save()
{
    g_dirty = false;
    const std::map<std::string, unsigned> touched = std::exchange(g_touched, {});
    if (g_file.empty() || g_account)
        return;
    const SharedLock lock;
    std::string text, error;
    const Read read = read_shared(g_file, text);
    if (read == Read::Refused) { // not written over unread: tried again
        for (const auto& [name, parts] : touched)
            touch(name, parts);
        return;
    }
    Lines lines;
    if (read == Read::Ok && layout_lines(text, lines, error))
        merge_lines(lines, own_lines(), touched);
    else
        lines = own_lines();
    text = "{\n  \"windows\": {";
    bool first = true;
    for (const auto& [name, v] : lines) {
        text += first ? "\n    " : ",\n    ";
        text += json::dump(json::Value(name)) + ": " + json::dump(v);
        first = false;
    }
    text += first ? "}\n}\n" : "\n  }\n}\n";
    const std::wstring temporary = g_file + L".writing";
    FILE* f = nullptr;
    if (_wfopen_s(&f, temporary.c_str(), L"wb") != 0 || f == nullptr) {
        log::write(L"Layout: %ls couldn't be written", g_file.c_str());
        return;
    }
    const bool ok = fwrite(text.data(), 1, text.size(), f) == text.size();
    fclose(f);
    if (!ok || !MoveFileExW(temporary.c_str(), g_file.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        DeleteFileW(temporary.c_str());
        log::write(L"Layout: %ls couldn't be written", g_file.c_str());
    }
}

// ---- Placing ------------------------------------------------------------------------------------

// Its addon places window `name` this frame, its top-left at `top_left` (`raw` what it gave ImGui, a pivot not taken
// off): how far to move it from there.
ImVec2 addon_places(const std::string& name, Seen& s, Entry* e, ImVec2 top_left, ImVec2 raw)
{
    const int frame = GImGui->FrameCount;
    if (s.placed_frame < frame - 1)
        s.gave_valid = s.echo = false;
    s.pinned = s.placed_frame >= frame - 1;
    s.placed_frame = frame;
    if (e == nullptr)
        return ImVec2(0, 0);
    // its addon drags it, from where it's drawn: it goes there, whatever offset it had is in that already. Made an offset
    // from where its addon puts it, or its offset added again, it fell behind the mouse or ran ahead of it.
    if (addon_drags(name, s, top_left, raw)) {
        s.dragged_frame = frame;
        if (!e->placed && (e->dx != 0 || e->dy != 0)) {
            e->dx = e->dy = 0;
            touch(name, kPlace);
        }
        s.gave_valid = s.echo = false;
        return ImVec2(0, 0);
    }
    if (e->placed && s.pinned) {
        // it places it every frame: where it was set is kept as an offset from where its addon puts it
        e->placed = false;
        e->dx = e->x - top_left.x;
        e->dy = e->y - top_left.y;
        s.gave_valid = s.echo = false;
        touch(name, kPlace);
    }
    if (e->placed || (e->dx == 0 && e->dy == 0)) {
        s.gave_valid = false;
        return ImVec2(0, 0);
    }
    // it asks for where it went last frame: it may have read that back to keep as its own place. Left there for a frame;
    // asked for again the next, it has (the offset goes), else it was only moving (what it's anchored to moved by as much)
    if (s.echo) {
        s.echo = false;
        if (same(raw, s.asked)) {
            log::write(L"Layout: %hs keeps \"%hs\" where it was moved to: its offset is taken off", s.owner.c_str(), name.c_str());
            e->dx = e->dy = 0;
            s.gave_valid = false;
            touch(name, kPlace);
            return ImVec2(0, 0);
        }
    } else if (s.gave_valid && same(raw, s.gave) && !same(raw, s.asked)) {
        s.echo = true;
        s.asked = s.gave = raw;
        return ImVec2(0, 0);
    }
    s.asked = raw;
    s.gave = ImVec2(raw.x + e->dx, raw.y + e->dy);
    s.gave_valid = true;
    return ImVec2(e->dx, e->dy);
}

// ---- The account's own layout ([addons] layout.account) -----------------------------------------
#include "layout_account.h"

// ---- The mouse ----------------------------------------------------------------------------------

// The window under the mouse as the last frame drew them, front first: ImGui's own search (FindHoveredWindow), each window
// looked at in its own pixels (`in`: what's between those and the screen's).
ImGuiWindow* window_under(ImVec2 mouse, Place& in)
{
    ImGuiContext& g = *GImGui;
    const ImVec2 padding = g.Style.TouchExtraPadding;
    const ImVec2 padding_edges = g.IO.ConfigWindowsResizeFromEdges ? ImMax(padding, ImVec2(4.0f, 4.0f)) : padding;
    in = {};
    for (int i = g.Windows.Size - 1; i >= 0; --i) {
        ImGuiWindow* window = g.Windows[i];
        if (!window->Active || window->Hidden || (window->Flags & ImGuiWindowFlags_NoMouseInputs) != 0)
            continue;
        const Place at = place_of(window);
        ImRect box(window->OuterRectClipped);
        const bool edges = (window->Flags & (ImGuiWindowFlags_ChildWindow | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_AlwaysAutoResize)) == 0;
        box.Expand(edges ? padding_edges : padding);
        if (box.Contains(own_at(at, mouse))) {
            in = at;
            return window;
        }
    }
    return nullptr;
}

} // namespace

void install(const wchar_t* install_dir, const wchar_t* settings)
{
    std::wstring dir = install_dir != nullptr ? install_dir : L"";
    if (dir.empty())
        return;
    if (dir.back() != L'\\')
        dir += L'\\';
    CreateDirectoryW((dir + L"config").c_str(), nullptr);
    choose_files(dir, settings != nullptr ? settings : L"");
    load();
}

const std::wstring& file() { return g_file; }
const std::wstring& imgui_file() { return g_ini; }

void before_new_frame(float& x, float& y)
{
    g_mouse_window = g_hovered = nullptr;
    g_mouse_own = g_set_hovered = false;
    const ImVec2 mouse(x, y);
    g_raw_mouse = mouse;
    if (GImGui == nullptr || (g_scaled.empty() && !ownspace::on()) || !ImGui::IsMousePosValid(&mouse)) {
        g_held = nullptr;
        g_held_own = false;
        note_mouse(mouse, GImGui != nullptr && mouse_held());
        return;
    }
    const bool held = mouse_held();
    Place in;
    g_hovered = window_under(mouse, in);
    // a press stays in the window it began in (a drag, a slider) until it's let go
    if (held) {
        in = {scaled_of(g_held), g_held_own && ownspace::on()};
    } else {
        g_held = in.scaled != nullptr ? in.scaled->window : nullptr;
        g_held_own = in.own;
    }
    const ImVec2 at = mouse_in(in, mouse);
    note_mouse(at, held);
    x = at.x;
    y = at.y;
    g_mouse_window = in.scaled != nullptr ? in.scaled->window : nullptr;
    g_mouse_own = in.own;
    g_set_hovered = !held;
}

void mouse_at(float& x, float& y)
{
    if (GImGui == nullptr || (g_scaled.empty() && !ownspace::on()))
        return;
    Place in;
    if (mouse_held())
        in = {scaled_of(g_held), g_held_own && ownspace::on()}; // as before_new_frame: a press stays in the window it began in
    else
        window_under(ImVec2(x, y), in);
    const ImVec2 at = mouse_in(in, ImVec2(x, y));
    x = at.x;
    y = at.y;
}

namespace {
// The mouse in the pixels of `window` (null: one not begun before), begun now by an own addon or not
mousespace::Space space_of(const ImGuiWindow* window, bool own)
{
    mousespace::Space space;
    if (window != nullptr && window == g_mouse_window) {
        space.given = true;
        return space;
    }
    if (own && ownspace::on())
        space.scale = to_own(ImVec2(1, 1));
    if (const Scaled* s = scaled_of(window)) {
        space.scale = ImVec2(space.scale.x / s->scale, space.scale.y / s->scale);
        space.shift = own_at(*s, ImVec2(0, 0));
    }
    return space;
}

// Where the mouse ImGui has now is on the screen: where it was given for this frame, or, ImGui having held that back (a click
// between: it takes them in turn), from the pixels it has it in
ImVec2 mouse_on_screen()
{
    const ImVec2 has = ImGui::GetIO().MousePos;
    if (!ImGui::IsMousePosValid(&has) || same(has, ImFloor(g_mouse_was[0])))
        return ImGui::IsMousePosValid(&g_raw_mouse) ? ImFloor(g_raw_mouse) : has;
    const Scaled* s = scaled_of(g_mouse_window);
    return ImFloor(drawn_at(Place{s, g_mouse_own}, has));
}

std::size_t g_own_mouse = 0;     // mousespace::depth() before the C++ window clip_begin was for
std::size_t g_pending_mouse = 0; // ... before the addon's window being begun
} // namespace

void after_new_frame()
{
    account_new_frame();
    if (GImGui != nullptr) {
        const ImVec2 mouse = mouse_on_screen();
        mousespace::begin_frame(!g_scaled.empty() || ownspace::on(), mouse);
        note_opener(mouse);
    }
    if (!g_set_hovered || GImGui == nullptr)
        return;
    // ImGui looked for the window under the mouse with it in one window's pixels: the one drawn there is the one. Not when
    // ImGui found none (a modal popup, a press that began outside its windows), or a window is being moved.
    ImGuiContext& g = *GImGui;
    if (g.MovingWindow != nullptr || g.HoveredWindow == nullptr)
        return;
    g.HoveredWindow = g.HoveredWindowUnderMovingWindow = g_hovered;
}

namespace {
#include "layout_clip.h"
} // namespace

namespace {
#include "layout_ini.h"

// One way across or down: a place as a share of the screen's room for a window `size` long (0 at its left or top edge, 1
// at its right or bottom one), and back. A window about as big as the screen: a share of the screen.
float room(float size, float screen)
{
    return screen - size > screen * 0.1f ? screen - size : screen;
}
ImVec2 share(ImVec2 pos, ImVec2 size)
{
    const ownspace::View screen = ownspace::screen();
    return ImVec2(pos.x / room(size.x, screen.x), pos.y / room(size.y, screen.y));
}

// An own addon's window shown: its share of the screen noted when it isn't where own_screen put it
void note_anchor(Seen& s, float scale)
{
    const ImVec2 size(s.size.x * scale, s.size.y * scale);
    if (same(s.anchor_pos, s.pos) && same(s.anchor_size, size))
        return;
    s.anchor = share(s.pos, size);
    s.anchor_pos = s.pos;
    s.anchor_size = size;
}
} // namespace

void own_screen(float w, float h, float game_w, float game_h)
{
    const bool was_small = std::exchange(g_own_small, w < kSmallestScreen || h < kSmallestScreen);
    if (GImGui == nullptr || g_own_small)
        return;
    g_kept_view = {game_w / w, game_h / h};
    if (g_write_windows == nullptr)
        if (ImGuiSettingsHandler* handler = ImGui::FindSettingsHandler("Window")) {
            std::string text;
            read_shared(g_ini, text);
            g_ini_base = window_blocks(text);
            g_write_windows = std::exchange(handler->WriteAllFn, &save_ini);
        }
    if (g_own_screen.x == 0)
        g_own_screen = ImVec2(game_w, game_h); // (layout.json's are in the game's pixels)
    if (!was_small && g_own_screen.x == w && g_own_screen.y == h)
        return;
    const ImVec2 by(w / g_own_screen.x, h / g_own_screen.y);
    g_own_screen = ImVec2(w, h);
    for (auto& [name, e] : g_entries)
        if (own_owner(e.owner)) {
            e.x *= by.x;
            e.y *= by.y;
            e.dx *= by.x;
            e.dy *= by.y;
        }
    for (auto& [name, s] : g_seen) {
        if (s.window == nullptr || !own_owner(s.owner) || s.anchor_size.x <= 0)
            continue;
        s.gave_valid = s.echo = false;
        if (std::exchange(s.brought, false)) { // (back to its own place, to be brought in from there if this screen is too small too)
            ImGui::SetWindowPos(s.window, whole(ImVec2(s.kept_at.x * by.x, s.kept_at.y * by.y)));
            s.pos = s.window->Pos;
            continue;
        }
        ImGui::SetWindowPos(s.window, ImVec2(s.anchor.x * room(s.anchor_size.x, w), s.anchor.y * room(s.anchor_size.y, h)));
        s.pos = s.anchor_pos = s.window->Pos;
        if (Entry* e = entry_of(name); e != nullptr && !s.move) {
            e->x = s.pos.x;
            e->y = s.pos.y;
        }
    }
}

namespace {

// A window whose addon asks for the focus at every Begin, to stay in front (Balloon's, with its Always on top), is only
// brought to the front while another window is in use: a button pressed, a text box typed in, a drop-down or menu open
// (which stays over it). Taking the focus, ImGui lets go of what's pressed in another window and closes its drop-downs: no
// button of any window worked while a balloon was up (an addon's in a cutscene, reported 2026-12-20). One that asks for it
// once, as it opens, has it.
void yield_focus(Seen& s, int frame)
{
    const ImGuiContext& g = *GImGui;
    if ((g.NextWindowData.HasFlags & ImGuiNextWindowDataFlags_HasFocus) == 0)
        return;
    const bool again = s.focus_frame >= frame - 1 && s.window != nullptr;
    s.focus_frame = frame;
    if (!again)
        return;
    const bool popup = std::any_of(g.OpenPopupStack.begin(), g.OpenPopupStack.end(), [&](const ImGuiPopupData& open) {
        return open.Window == nullptr || open.Window->RootWindowPopupTree != s.window;
    });
    const bool pressed = g.ActiveId != 0 && g.ActiveIdWindow != nullptr && g.ActiveIdWindow->RootWindow != s.window;
    if (!popup && !pressed)
        return;
    GImGui->NextWindowData.HasFlags &= ~ImGuiNextWindowDataFlags_HasFocus;
    if (!popup && (s.window->Flags & ImGuiWindowFlags_NoBringToFrontOnFocus) == 0)
        ImGui::BringWindowToDisplayFront(s.window);
}

// Where its addon puts the window it's about to begin, every frame (`places`: it does), its pivot taken off
ImVec2 placed_at(const ImGuiWindow* window, bool& places)
{
    const ImGuiNextWindowData& next = GImGui->NextWindowData;
    places = (next.HasFlags & ImGuiNextWindowDataFlags_HasPos) != 0 && (next.PosCond & ImGuiCond_Always) != 0;
    const ImVec2 size = window != nullptr ? window->Size : ImVec2(0, 0);
    return ImVec2(next.PosVal.x - size.x * next.PosPivotVal.x, next.PosVal.y - size.y * next.PosPivotVal.y);
}

// How big it will be
ImVec2 next_size(const ImGuiWindow* window)
{
    const ImGuiNextWindowData& next = GImGui->NextWindowData;
    if ((next.HasFlags & ImGuiNextWindowDataFlags_HasSize) != 0 && (window == nullptr || (next.SizeCond & ImGuiCond_Always) != 0) &&
        next.SizeVal.x > 0 && next.SizeVal.y > 0)
        return next.SizeVal;
    return window != nullptr ? window->Size : ImVec2(0, 0);
}

} // namespace

// A window on a viewport of its own (dragged out of the game, [client] imgui.viewports): the layout layer leaves it alone
// (its own place and size are ImGui's and the OS window's, kept in imgui.ini), so nothing here pins, clamps or scales it.
static bool detached_window(const ImGuiWindow* window)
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

int before_begin(const char* name, const std::string& owner)
{
    if (name == nullptr || GImGui == nullptr)
        return 0;
    ImGuiWindow* first = ImGui::FindWindowByName(name);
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
            return 0;
        }
        // in the game: pinned there (dragging moves a window about the game, it never leaves by itself)
        ImGui::SetNextWindowViewport(GImGui->Viewports[0]->ID);
        if (first != nullptr) {
            const ImGuiWindow* moving = GImGui->MovingWindow != nullptr ? GImGui->MovingWindow->RootWindowDockTree : nullptr;
            if (moving != first)
                g_last_main[name] = ImVec2(first->Pos.x, first->Pos.y);
        }
    }
    if (detached_window(first))
        return 0;
    restore_clip(); // (an End-less Begin before)
    own_padding();
    ImGuiContext& g = *GImGui;
    const int frame = g.FrameCount;
    Seen& s = g_seen[name];
    if (!owner.empty())
        s.owner = owner;
    ImGuiWindow* window = ImGui::FindWindowByName(name);
    g_pending_mouse = mousespace::depth();
    if (window == nullptr || (window->Flags & kNotTopLevel) == 0)
        mousespace::enter(space_of(window, own_owner(s.owner)));
    yield_focus(s, frame);
    addon_padding(own_owner(s.owner) || own_window_name(name));
    if (s.frame == frame)
        return flags_of(entry_of(name)); // begun again this frame: what it draws is added to the window as it is
    const bool appearing = s.frame != frame - 1;
    s.frame = frame;
    if (appearing)
        s.appeared = frame;
    if (window == nullptr && ownspace::on() && own_owner(s.owner))
        settings_to_own(name);
    bool addon_placed = false;
    const ImVec2 top_left = placed_at(window, addon_placed);
    attach(s, entry_of(name), addon_placed, top_left, next_size(window), appearing);
    if (appearing)
        s.menu = opens_as_menu(s, addon_placed, top_left, next_size(window));
    account_window(name, s, appearing);
    Entry* e = entry_of(name);
    const bool move = std::exchange(s.move, false);
    Entry* place = s.menu ? nullptr : e; // what's set for where it goes

    // its place: what its addon gives moved by the offset; a placed one put back where it was set as it appears (or at
    // once, moved from the Layout tab), unless its addon places it every frame
    if (addon_placed) {
        ImGuiNextWindowData& next = g.NextWindowData;
        const ImVec2 d = addon_places(name, s, place, top_left, next.PosVal);
        next.PosVal.x += d.x;
        next.PosVal.y += d.y;
    } else if (s.placed_frame < frame - 1) {
        s.gave_valid = false;
        s.pinned = false;
        if (place != nullptr && !place->placed && !appearing && window != nullptr) {
            // its addon stopped placing it: ImGui does now, from where it is
            place->placed = true;
            place->x = window->Pos.x;
            place->y = window->Pos.y;
            place->dx = place->dy = 0;
            touch(name, kPlace);
        }
    }
    g_begin_free = false;
    if (place != nullptr && place->placed && (appearing || move) && !(addon_placed && s.pinned))
        ImGui::SetNextWindowPos(whole(ImVec2(place->x, place->y)), ImGuiCond_Always);
    else
        note_free(name, window, appearing);
    const float scale = scale_of(s, e, window);
    const ImVec2 moved = place != nullptr ? ImVec2(place->dx, place->dy) : ImVec2(0, 0);
    widen_clip(name, scale, shown_from(s, ImVec2(top_left.x + moved.x, top_left.y + moved.y), scale));
    return flags_of(e);
}

void clip_begin(const char* name)
{
    g_own_mouse = mousespace::depth();
    if (name == nullptr || GImGui == nullptr || !own_window_name(name))
        return;
    mousespace::enter(space_of(ImGui::FindWindowByName(name), false));
    widen_clip(name, g_own_scale);
}

void own_end()
{
    mousespace::leave_to(g_own_mouse);
}

void clip_end()
{
    restore_clip();
}

void after_begin()
{
    restore_clip();
    own_padding();
    if (GImGui == nullptr)
        return;
    ImGuiWindow* window = GImGui->CurrentWindow;
    if (detached_window(window))
        return;
    const auto found = window != nullptr && (window->Flags & kNotTopLevel) == 0 ? g_seen.find(window->Name) : g_seen.end();
    if (found == g_seen.end()) {
        mousespace::leave_to(g_pending_mouse); // (as what it was begun in has it)
        if (!g_open.empty())
            widen_viewport(g_open.back().scale, g_open.back().low); // inside the window it was begun in, as that one is
        return;
    }
    Seen& s = found->second;
    s.window = window;
    if (s.drawn_frame != GImGui->FrameCount) { // (its first Begin this frame)
        note_brought(s, window->Pos);
        s.drawn_frame = GImGui->FrameCount;
        s.drawn.clear();
    }
    // begun inside another window: what that one drew is up to here
    if (!g_open.empty())
        close_segment(g_open.back());
    const float scale = scale_of(s, entry_of(found->first), window);
    const ImVec2 low = shown_from(s, window->Pos, scale);
    g_open.push_back({window, &s, ImGui::GetForegroundDrawList()->VtxBuffer.Size, ImGui::GetBackgroundDrawList()->VtxBuffer.Size, scale, low,
                      g_pending_mouse});
    // what's begun inside it (its drop-down lists, popups and tooltips) clipped as it is
    widen_viewport(scale, low);
}

void before_end()
{
    if (GImGui == nullptr || g_open.empty() || g_open.back().window != GImGui->CurrentWindow)
        return;
    restore_clip();
    close_segment(g_open.back());
    mousespace::leave_to(g_open.back().mouse);
    g_open.pop_back();
    if (!g_open.empty()) { // back in the window it was begun inside
        g_open.back().fg = ImGui::GetForegroundDrawList()->VtxBuffer.Size;
        g_open.back().bg = ImGui::GetBackgroundDrawList()->VtxBuffer.Size;
        widen_viewport(g_open.back().scale, g_open.back().low);
    }
}

void window_pos(const char* name, float& x, float& y, int cond)
{
    if (GImGui == nullptr || (cond != 0 && (cond & ImGuiCond_Always) == 0))
        return;
    ImGuiWindow* window = name != nullptr ? ImGui::FindWindowByName(name) : GImGui->CurrentWindow;
    if (window == nullptr || (window->Flags & kNotTopLevel) != 0 || detached_window(window))
        return;
    const auto found = g_seen.find(window->Name);
    if (found == g_seen.end())
        return;
    const ImVec2 d = addon_places(found->first, found->second, entry_of(found->first), ImVec2(x, y), ImVec2(x, y));
    x += d.x;
    y += d.y;
}

namespace {
bool drawn_now(const Seen& s, int frame)
{
    return s.frame == frame && s.window != nullptr && (s.window->Flags & kNotTopLevel) == 0;
}

// A window's entry as this frame has it: where it is, and whose
void keep_seen(const std::string& name, Entry& e, const Seen& s, int frame)
{
    if (!(e.placed && s.brought) && !same(ImVec2(e.x, e.y), s.pos)) {
        e.x = s.pos.x;
        e.y = s.pos.y;
        // a placed one dragged (not where its addon put it this frame, unless it drags it itself): kept there
        if (e.placed && (s.placed_frame != frame || s.dragged_frame == frame))
            touch(name, kPlace);
    }
    if (e.owner != s.owner && !s.owner.empty()) {
        e.owner = s.owner;
        touch(name, kOwner);
    }
}

// Every window this frame drew: where it is now, then how far from there it's drawn, those attached to another after it (and
// one attached to one of those after that)
void place_shown(int frame)
{
    for (auto& [name, s] : g_seen) {
        if (!drawn_now(s, frame))
            continue;
        note_carried(s.window, s.window == g_held && mouse_held(), s.pos, s.window->Pos);
        s.pos = s.window->Pos;
        s.size = s.window->Size;
    }
    for (int depth = 0; depth < 3; ++depth)
        for (auto& [name, s] : g_seen) {
            if (!drawn_now(s, frame) || (depth == 0) != s.attached.to.empty())
                continue;
            const Entry* e = entry_of(name);
            shift_of(s, e, scale_of(s, e, s.window));
        }
}

#include "layout_pad.h"
} // namespace

int drawn_over_all()
{
    return GImGui != nullptr && gui::in_frame() && !g_scaled.empty() ? ImGui::GetForegroundDrawList()->VtxBuffer.Size : -1;
}

void drew_over_all(const std::string& owner, int from)
{
    const int to = from >= 0 ? drawn_over_all() : -1;
    if (to > from)
        g_over.push_back({owner, from, to});
}

void end_frame()
{
    if (GImGui == nullptr)
        return;
    restore_clip();
    mousespace::end_frame();
    ownspace::end_frame();
    ImGuiContext& g = *GImGui;
    const int frame = g.FrameCount;
    // a window its addon didn't end (ImGui ends it at the frame's end): what it drew up to now
    while (!g_open.empty()) {
        close_segment(g_open.back());
        g_open.pop_back();
    }
    g_scaled.clear();
    g_shown.clear();
    place_shown(frame);
    g_pressed = pressed_window();
    for (auto& [name, s] : g_seen) {
        if (!drawn_now(s, frame))
            continue;
        const bool own = own_owner(s.owner);
        Entry* e = entry_of(name);
        const float scale = scale_of(s, e, s.window);
        if (own && !g_own_small)
            note_anchor(s, scale);
        if (e != nullptr && !s.move && !(own && g_own_small)) // (a move set after its Begin this frame happens at the next)
            keep_seen(name, *e, s, frame);
        const ImVec2 shift = s.shift;
        const ImVec2 drawn(s.pos.x + shift.x, s.pos.y + shift.y);
        if (scale != 1 || shift.x != 0 || shift.y != 0 || g_held == s.window) // (held: the mouse keeps its shift, mouse_in)
            g_scaled.push_back({s.window, s.pos, scale, drawn});
        Window w;
        w.name = name;
        w.owner = s.owner;
        const ImVec2 at = own ? from_own(drawn) : drawn, size = own ? from_own(s.size) : s.size;
        w.x = at.x;
        w.y = at.y;
        w.w = size.x * scale;
        w.h = size.y * scale;
        w.scale = e != nullptr ? e->scale : 1.0f;
        w.shown = true;
        w.pinned = s.pinned;
        w.saved = e != nullptr;
        w.locked = e != nullptr && e->locked;
        w.no_pointer = e != nullptr && e->no_pointer;
        g_shown.push_back(std::move(w));
    }
    no_pointer_children();
    // VanaCore's own windows its C++ draws (not begun through before_begin): at its interface's size too
    if (g_own_scale != 1)
        for (ImGuiWindow* window : g.Windows)
            if (window->Active && (window->Flags & kNotTopLevel) == 0 && own_window(window) &&
                g_seen.find(window->Name) == g_seen.end())
                g_scaled.push_back({window, window->Pos, g_own_scale, window->Pos});
    // drawn at their scale: each window that's part of a scaled one (itself, its child windows, its popups and a tooltip
    // at the mouse over it), from that one's top-left corner, and what each scaled one drew on the screen-wide lists
    if (!g_scaled.empty()) {
        for (ImGuiWindow* window : g.Windows)
            if (window->Active)
                if (const Scaled* s = scale_of_window(window))
                    scale_list(window->DrawList, *s);
        for (const auto& [name, s] : g_seen)
            if (s.frame == frame && s.drawn_frame == frame)
                if (const Scaled* scaled = scaled_of(s.window)) {
                    Scaled by = *scaled;
                    if (own_owner(s.owner)) { // (what an own addon drew there is on the game's pixels already: ownspace::Scope)
                        by.origin = from_own(by.origin);
                        by.at = from_own(by.at);
                    }
                    for (const Segment& segment : s.drawn)
                        scale_vertices(segment.list, segment.from, segment.to, by);
                }
    }
    scale_over_windows();
    ownspace::apply();
    // the Layout tab's outline, round the window as it's drawn
    if (g_highlight_frame >= frame - 1) {
        for (const std::vector<Window>* shown : {&g_shown, &g_objects_shown}) {
            for (const Window& w : *shown) {
                if (w.name != g_highlight)
                    continue;
                ImDrawList* draw = ImGui::GetForegroundDrawList();
                const ImVec2 a(w.x - 2, w.y - 2), b(w.x + w.w + 2, w.y + w.h + 2);
                draw->AddRectFilled(a, b, IM_COL32(122, 162, 247, 40));
                draw->AddRect(a, b, IM_COL32(122, 162, 247, 255), 0, 0, 3.0f);
            }
        }
    }
    account_end_frame();
    if (g_dirty && GetTickCount64() - g_changed >= kSaveDelayMs)
        save();
}

void visual_rect(const ImGuiWindow* window, float& x0, float& y0, float& x1, float& y1)
{
    if (detached_window(window))
        return;
    const Place in = place_of(window);
    if (in.scaled == nullptr && !in.own)
        return;
    const ImVec2 a = drawn_at(in, ImVec2(x0, y0)), b = drawn_at(in, ImVec2(x1, y1));
    x0 = a.x;
    y0 = a.y;
    x1 = b.x;
    y1 = b.y;
}

bool drawing_scale(const std::string& owner, float x, float y, float& offset_x, float& offset_y, float& scale)
{
    if (g_scaled.empty() || owner.empty())
        return false;
    const Scaled* best = nullptr;
    float best_area = 0;
    for (const auto& [name, s] : g_seen) {
        if (s.owner != owner || x < s.pos.x || y < s.pos.y || x >= s.pos.x + s.size.x || y >= s.pos.y + s.size.y)
            continue;
        const Scaled* scaled = scaled_of(s.window); // (drawn scaled in the last frame)
        const float area = s.size.x * s.size.y;
        if (scaled != nullptr && (best == nullptr || area < best_area)) {
            best = scaled;
            best_area = area;
        }
    }
    if (best == nullptr)
        return false;
    offset_x = best->at.x - best->origin.x * best->scale;
    offset_y = best->at.y - best->origin.y * best->scale;
    scale = best->scale;
    return true;
}

std::vector<objectscale::Placed> objects(std::vector<ObjectGroup> groups, int source)
{
    std::vector<Window>& shown = g_objects_by_source[source];
    shown.clear();
    std::map<std::string, objectscale::State> states; // (a group that isn't drawn this frame: its state goes)
    states.swap(g_object_states[source]);
    std::vector<objectscale::Placed> placed;
    placed.reserve(groups.size());
    for (ObjectGroup& g : groups) {
        if (g.items.empty()) {
            placed.emplace_back();
            continue;
        }
        // the top-left corner of everything the owner has on the screen, where its objects put it
        float x = g.items.front().box.x0, y = g.items.front().box.y0;
        for (const objectscale::Item& item : g.items)
            x = std::min(x, item.box.x0), y = std::min(y, item.box.y0);
        Entry* e = entry_of(g.name);
        account_objects(g, e);
        objectscale::Setting setting;
        if (e != nullptr) {
            e->objects = true;
            setting.dx = e->dx, setting.dy = e->dy, setting.own = e->scale;
            e->x = x + e->dx; // where it is drawn, for when it isn't
            e->y = y + e->dy;
            if (e->owner != g.owner) {
                e->owner = g.owner;
                touch(g.name, kOwner);
            }
        }
        const bool addon = GImGui != nullptr && !g.rest && takes_addon_scale(g.owner);
        const ImVec2 screen = GImGui != nullptr ? GImGui->IO.DisplaySize : ImVec2(0, 0); // (objects are in the game's pixels, whoever's)
        setting.screen_w = screen.x, setting.screen_h = screen.y;
        setting.addon = [&](float w, float h) { return addon ? addon_scale_for(ImVec2(w, h), screen) : 1.0f; };
        objectscale::State& state = g_object_states[source][g.name];
        const auto was = states.find(g.name);
        if (was != states.end())
            state = std::move(was->second);
        placed.push_back(objectscale::place(state, std::move(g.items), setting));
        const objectscale::Rect all = placed.back().drawn_box();
        Window w;
        w.scale = setting.own;
        w.shift_x = all.x0 - (x + setting.dx);
        w.shift_y = all.y0 - (y + setting.dy);
        w.name = g.name;
        w.owner = g.owner;
        w.x = all.x0;
        w.y = all.y0;
        w.w = all.x1 - all.x0;
        w.h = all.y1 - all.y0;
        w.shown = true;
        w.saved = e != nullptr;
        w.whole = g.whole;
        shown.push_back(std::move(w));
    }
    g_objects_shown.clear();
    for (const auto& each : g_objects_by_source)
        g_objects_shown.insert(g_objects_shown.end(), each.second.begin(), each.second.end());
    return placed;
}

std::vector<Window> windows()
{
    std::vector<Window> out = g_shown;
    out.insert(out.end(), g_objects_shown.begin(), g_objects_shown.end());
    for (const auto& [name, e] : g_entries) {
        const auto named = [&](const Window& w) { return w.name == name; };
        if (std::any_of(g_shown.begin(), g_shown.end(), named) || std::any_of(g_objects_shown.begin(), g_objects_shown.end(), named))
            continue;
        Window w;
        w.name = name;
        w.owner = e.owner;
        const ImVec2 at = own_owner(e.owner) ? from_own(ImVec2(e.x, e.y)) : ImVec2(e.x, e.y);
        w.x = at.x;
        w.y = at.y;
        w.scale = e.scale;
        w.pinned = !e.objects && !e.placed && (e.dx != 0 || e.dy != 0);
        w.saved = true;
        w.locked = e.locked;
        w.no_pointer = e.no_pointer;
        out.push_back(std::move(w));
    }
    for (Window& w : out) // (one that isn't shown, by the parts it has a place for)
        w.whole = w.whole || std::any_of(out.begin(), out.end(), [&](const Window& other) { return part_of(other.name, w.name); });
    return out;
}

void set(const std::string& name, const float* x, const float* y, const float* scale)
{
    if (name.empty())
        return;
    const unsigned changed = g_entries.find(name) == g_entries.end() ? static_cast<unsigned>(kWhole)
                                                                     : (x != nullptr || y != nullptr ? kPlace : 0u) | (scale != nullptr ? kScale : 0u);
    // An owner's fonts and primitives: moved by an offset from where they're drawn (x, y there are where they are now)
    const auto drawn = std::find_if(g_objects_shown.begin(), g_objects_shown.end(), [&](const Window& w) { return w.name == name; });
    const bool objects = drawn != g_objects_shown.end() || (entry_of(name) != nullptr && entry_of(name)->objects);
    if (objects) {
        const bool created = g_entries.find(name) == g_entries.end();
        Entry& e = g_entries[name];
        e.objects = true;
        if (created && drawn != g_objects_shown.end()) {
            e.owner = drawn->owner;
            e.x = drawn->x - drawn->shift_x;
            e.y = drawn->y - drawn->shift_y;
        }
        // (e.x, e.y) is where its objects are drawn: e.x - e.dx where they'd be without the offset
        if (x != nullptr) {
            e.dx = *x - (e.x - e.dx);
            e.x = *x;
        }
        if (y != nullptr) {
            e.dy = *y - (e.y - e.dy);
            e.y = *y;
        }
        if (scale != nullptr && std::isfinite(*scale))
            e.scale = std::clamp(*scale, 0.25f, 4.0f);
        forget_objects(name);
        touch(name, changed);
        account_set(name);
        return;
    }
    const auto seen = g_seen.find(name);
    Seen* s = seen != g_seen.end() ? &seen->second : nullptr;
    const bool shown = s != nullptr && GImGui != nullptr && s->frame >= GImGui->FrameCount - 1;
    const bool created = g_entries.find(name) == g_entries.end();
    Entry& e = g_entries[name];
    if (created && shown) {
        e.x = s->pos.x;
        e.y = s->pos.y;
        e.placed = true; // made an offset at its Begin if its addon places it every frame
    }
    if (s != nullptr && !s->owner.empty())
        e.owner = s->owner;
    if (x != nullptr || y != nullptr) {
        const ImVec2 to(x != nullptr ? *x : 0.0f, y != nullptr ? *y : 0.0f);
        const ImVec2 at = own_owner(e.owner) ? to_own(to) : to; // (given in the game's pixels)
        // (one attached to another window is drawn that far from where it's put)
        const ImVec2 off = s != nullptr && shown && !s->attached.to.empty() ? s->attached.shift : ImVec2(0, 0);
        e.x = x != nullptr ? at.x - off.x : e.x;
        e.y = y != nullptr ? at.y - off.y : e.y;
        e.placed = true;
        e.dx = e.dy = 0;
        if (s != nullptr) {
            s->move = true;
            s->brought = false;
            s->shift = ImVec2(0, 0); // (dragged by its box: drawn where the box is)
        }
    }
    if (scale != nullptr && std::isfinite(*scale))
        e.scale = std::clamp(*scale, 0.25f, 4.0f);
    touch(name, changed);
    account_set(name);
}

void set_flags(const std::string& name, const bool* locked, const bool* no_pointer)
{
    if (name.empty() || (locked == nullptr && no_pointer == nullptr))
        return;
    const auto objects = [&](const Window& w) { return w.name == name; };
    const Entry* had = entry_of(name);
    if ((had != nullptr && had->objects) || std::any_of(g_objects_shown.begin(), g_objects_shown.end(), objects))
        return; // (text and shapes aren't an ImGui window)
    const auto seen = g_seen.find(name);
    const Seen* s = seen != g_seen.end() ? &seen->second : nullptr;
    if (had == nullptr && s == nullptr)
        return; // not seen since the game started, nor in layout.json
    const bool shown = s != nullptr && GImGui != nullptr && s->frame >= GImGui->FrameCount - 1;
    const bool created = had == nullptr;
    Entry& e = g_entries[name];
    if (created && shown) { // made as set() makes one: where it is now
        e.x = s->pos.x;
        e.y = s->pos.y;
        e.placed = true;
    }
    if (s != nullptr && !s->owner.empty())
        e.owner = s->owner;
    if (locked != nullptr)
        e.locked = *locked;
    if (no_pointer != nullptr)
        e.no_pointer = *no_pointer;
    touch(name, created ? kWhole : kFlags);
    account_set(name);
}

void reset(const std::string& name)
{
    const auto found = g_entries.find(name);
    if (found == g_entries.end())
        return;
    account_set(name, true);
    forget_objects(name);
    const Entry& was = found->second;
    if (was.locked || was.no_pointer) {
        // its lock and no pointer events stay (not its place: the Scale slider's reset is this too). Not placed, no offset:
        // one its addon places goes back there, another stays where it is (made placed there at its next Begin)
        Entry kept;
        kept.owner = was.owner;
        kept.x = was.x;
        kept.y = was.y;
        kept.locked = was.locked;
        kept.no_pointer = was.no_pointer;
        found->second = kept;
    } else {
        g_entries.erase(found);
    }
    touch(name, kWhole);
}

void highlight(const std::string& name)
{
    g_highlight = name;
    g_highlight_frame = GImGui != nullptr ? GImGui->FrameCount : 0;
}

void set_own_scale(float scale)
{
    g_own_scale = std::isfinite(scale) && scale > 0 ? scale : 1.0f;
}

float addon_scale()
{
    return g_addon_scale;
}

void set_addon_scale(float scale)
{
    g_addon_scale = std::isfinite(scale) && scale > 0 ? std::clamp(scale, 0.25f, 4.0f) : 1.0f;
}

void reload(const wchar_t* ini)
{
    wchar_t text[32] = L"";
    GetPrivateProfileStringW(L"addons", L"windows.scale", L"1", text, 32, ini);
    set_addon_scale(std::wcstof(text, nullptr));
    // [addons] layout.account: the account's own places, from the settings file or (switched on as the game runs) those there now
    const bool running = !std::exchange(g_account_ini, std::wstring(ini)).empty();
    if (const bool on = GetPrivateProfileIntW(L"addons", L"layout.account", 0, ini) != 0; on != g_account) {
        if (on) {
            if (g_dirty)
                save();
            account_on(running);
        } else {
            account_off();
        }
    }
}

bool account()
{
    return g_account;
}

void player_moves()
{
    g_player_until = std::max(g_player_until, GetTickCount64() + 3000);
}

void unloaded(const std::string& owner)
{
    account_unloaded(owner);
}

void shutdown()
{
    if (g_account)
        keep_moved(nullptr);
    write_kept();
}

void mouse_for(const std::string& owner, int& x, int& y)
{
    if (GImGui == nullptr || g_scaled.empty())
        return;
    Place in;
    const ImVec2 mouse(static_cast<float>(x), static_cast<float>(y));
    const ImGuiWindow* window = window_under(mouse, in);
    if (window == nullptr || in.scaled == nullptr)
        return;
    const auto found = g_seen.find(in.scaled->window->Name);
    if (found == g_seen.end() || found->second.owner != owner || found->second.attached.to.empty() || found->second.attached.docked)
        return;
    const ImVec2 at = own_at(in, mouse);
    x = static_cast<int>(std::lround(at.x));
    y = static_cast<int>(std::lround(at.y));
}

std::string owner_of(const std::string& name)
{
    const auto seen = g_seen.find(name);
    return seen != g_seen.end() ? seen->second.owner : std::string();
}

} // namespace vanacore::layout
