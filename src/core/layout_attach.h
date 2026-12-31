// Part of layout.cpp (included there, in its unnamed namespace). A window its addon puts by where another of its windows is:
//   - docked to its side, tops level (XIHQ's Armoury Chest and Gear Set List, beside its Character window)
//   - opened by a click in it, at the mouse or under what was clicked (its right-click menus and drop-down lists), or by a
//     gamepad or a key, by what that was on
// Its addon works that place out in the other window's own pixels, as if that one were drawn at its own size. Drawn at a scale,
// its edge isn't there: the chest stood off to the side of a smaller Character window (reported 2026-12-23). So it's drawn where
// the other one's scale takes that place, and at that one's scale, unless it has one of its own. Its addon still has it where it
// put it: only the drawing is moved (Seen::shift), as it is for what grows in from the screen's edge.

constexpr float kDockGap = 40.0f;      // docked: this near the other's side at most
constexpr float kDockLevel = 2.0f;     // ... and its top this level with the other's
constexpr int kDockKeep = 30;          // ... still, when it hasn't been for this many frames (the other is a frame ahead, dragged)
constexpr ULONGLONG kOpenedBy = 500;   // what appears this soon after a click, the click opened (ms)

// The last press in a scaled window: where, in its pixels and on the screen, and until when what opens is its doing
struct Opener {
    std::string name;
    ImVec2 at, on_screen;
    ULONGLONG until = 0;
    ImVec2 mouse; // where that is on the screen this frame, clicked or not
    ULONGLONG moved = 0; // when it was last moved or clicked
};
Opener g_opener;

// Each frame, once ImGui has the mouse: `screen` is where that is as the windows are drawn
void note_opener(ImVec2 screen)
{
    const ImGuiIO& io = GImGui->IO;
    const ULONGLONG now = GetTickCount64();
    if (std::any_of(std::begin(io.MouseClicked), std::end(io.MouseClicked), [](bool clicked) { return clicked; }))
        g_opener = {g_held != nullptr ? g_held->Name : "", g_mouse_was[0], screen, now + kOpenedBy, screen, now};
    else if (mouse_held() && now < g_opener.until)
        g_opener.until = now + kOpenedBy; // (opened as it's let go)
    if (std::fabs(screen.x - g_opener.mouse.x) + std::fabs(screen.y - g_opener.mouse.y) > 6)
        g_opener.moved = now;
    g_opener.mouse = screen;
}

bool shown_now(const Seen& s)
{
    const int frame = GImGui->FrameCount;
    return s.window != nullptr && (s.frame == frame || s.frame == frame - 1);
}

// A window `size` big at `at` is docked to `to`; `right`: it's at its left, kept by its own right edge
bool docks(ImVec2 at, ImVec2 size, const Seen& to, bool later, bool& right)
{
    const ImVec2 pos = to.window->Pos, big = to.window->Size;
    if (size.x <= 0 || std::fabs(at.y - pos.y) > kDockLevel)
        return false;
    const float after = at.x - (pos.x + big.x), before = pos.x - (at.x + size.x);
    right = before >= -kDockLevel && before <= kDockGap;
    // (over its right half: resized, its addon may still dock to the size it had)
    return right || (after <= kDockGap && after >= (later ? big.x * -0.5f : -kDockLevel));
}

// The window that `s`, put at `at` by its addon every frame, is docked to: one that appeared no later (a HUD bar level with a
// window isn't docked to it) and that its addon leaves to the player to place
const std::string* docked_to(const Seen& s, ImVec2 at, ImVec2 size, bool& right)
{
    for (const auto& [name, to] : g_seen) {
        if (&to == &s || !shown_now(to) || to.appeared > s.appeared || !docks(at, size, to, to.appeared < s.appeared, right))
            continue;
        if (to.owner == s.owner && (to.window->Flags & kNotTopLevel) == 0 && !(to.pinned && to.placed_frame >= GImGui->FrameCount - 1))
            return &name;
    }
    return nullptr;
}

// A box is put by the point `p`: its edge is near it (one across the middle of the screen, over the click, isn't)
bool put_by(ImVec2 at, ImVec2 size, ImVec2 p)
{
    const float near_by = std::max(48.0f, GImGui->IO.DisplaySize.y * 0.05f);
    const float across = std::max(at.x - p.x, p.x - (at.x + size.x)), down = std::max(at.y - p.y, p.y - (at.y + size.y));
    const float out = std::max(across, down); // (inside it: less than 0)
    const ImVec2 screen = GImGui->IO.DisplaySize;
    if (out < 0 && at.x + size.x >= screen.x - 8 && at.y + size.y >= screen.y - 8)
        return true; // (kept on the screen at its bottom right corner, from the point)
    return out <= near_by && out >= -near_by / 2;
}

bool may_open(const Seen& s, const Seen& to)
{
    return &to != &s && to.owner == s.owner && shown_now(to);
}

// The click that opened `s` at `at` was in a scaled window of its addon's, and its place is in that one's pixels
bool opened_there(const Seen& s, ImVec2 at, ImVec2 size)
{
    const auto to = g_seen.find(g_opener.name);
    if (to == g_seen.end() || !may_open(s, to->second))
        return false;
    const auto by = [&](ImVec2 p) { return std::fabs(at.x - p.x) <= 3 && std::fabs(at.y - p.y) <= 3; };
    if (by(g_opener.on_screen) && !by(g_opener.at))
        return false; // (at the mouse on the screen)
    return put_by(at, size, g_opener.at);
}

ImVec2 own_at(const Scaled& s, ImVec2 p);
ImVec2 to_own(ImVec2 p);

// No click opened `s`: a gamepad's button or a key did, on what ImGui's keyboard focus is on (XIHQ's gamepad moves that, and
// opens a menu at its bottom right corner, a list under or over it). Or on what the focus isn't on (XIHQ's Select, going over
// its HUD): it's at the mouse in the pixels of a scaled window, or stands on one (its Main Menu bar's lists). Such a one takes
// the focus as it opens, which a HUD's bar over another doesn't. `anchor`: what it's by
const std::string* opened_unclicked(const Seen& s, ImVec2 at, ImVec2 size, ImVec2& anchor)
{
    const ImGuiContext& g = *GImGui;
    if ((g.NextWindowData.HasFlags & ImGuiNextWindowDataFlags_HasFocus) == 0)
        return nullptr;
    if (g.NavWindow != nullptr && g.NavId != 0) { // (its NavIdIsAlive is never set for an InvisibleButton, which XIHQ's all are)
        const auto to = g_seen.find(g.NavWindow->RootWindow->Name);
        const ImRect item = ImGui::WindowRectRelToAbs(g.NavWindow, g.NavWindow->NavRectRel[g.NavLayer]);
        if (to != g_seen.end() && may_open(s, to->second))
            for (const ImVec2 corner : {item.Max, ImVec2(item.Min.x, item.Max.y), item.Min})
                if (put_by(at, size, corner)) {
                    anchor = corner;
                    return &to->first;
                }
    }
    for (const Scaled& scaled : g_scaled) {
        const auto to = g_seen.find(scaled.window->Name);
        if (to == g_seen.end() || !may_open(s, to->second))
            continue;
        const ImVec2 mouse = own_at(scaled, g_opener.mouse), top = scaled.window->Pos;
        const float off = 1 + 1 / scaled.scale; // (whole pixels, on the screen and in the window's own)
        const bool at_mouse = std::fabs(at.x - mouse.x) <= off && std::fabs(at.y - mouse.y) <= off;
        const float over = top.y - (at.y + size.y);
        const bool stands = over >= -1 && over <= kDockGap / 2 && at.x >= top.x - 1 && at.x < top.x + scaled.window->Size.x;
        if (at_mouse || stands) {
            anchor = at_mouse ? mouse : ImVec2(at.x, top.y);
            return &to->first;
        }
    }
    return nullptr;
}

// One of VanaCore's own addons' lists or menus is opening (a drop-down's list, a right-click menu): its addon puts it at `at` every
// frame, by the click that opened it or what the keyboard focus is on, and it takes the focus. It's where it was opened, and a
// place set for it is of another time it was open (Seen::menu). They draw what's in it where they put it, so one moved from there
// had nothing in it but its shadow: VanaGlow's lists, once an imported preset had given one a place (reported 2026-12-31).
bool opens_as_menu(const Seen& s, bool places, ImVec2 at, ImVec2 size)
{
    if (!places || !own_owner(s.owner) || (GImGui->NextWindowData.HasFlags & ImGuiNextWindowDataFlags_HasFocus) == 0)
        return false;
    if (GetTickCount64() < g_opener.until && (put_by(at, size, g_opener.at) || put_by(at, size, to_own(g_opener.on_screen))))
        return true;
    ImVec2 anchor;
    return opened_unclicked(s, at, size, anchor) != nullptr;
}

// Where and how big `s` is drawn, by the window it's attached to: Attached::scale and shift
void follow_attached(Seen& s, const Entry* e)
{
    Attached& a = s.attached;
    const auto found = g_seen.find(a.to);
    if (found == g_seen.end())
        return;
    const Seen& to = found->second;
    a.scale = scale_of(to, entry_of(a.to), to.window);
    const float scale = scale_of(s, e, s.window);
    const ImVec2 size(a.size.x * scale, a.size.y * scale), screen = screen_of(s.owner);
    const ImVec2 corner(a.asked.x - a.off.x + to.shift.x, a.asked.y - a.off.y + to.shift.y); // the other one's, as drawn
    ImVec2 at(corner.x + a.off.x * a.scale, corner.y + a.off.y * a.scale);
    if (a.right)
        at.x += a.size.x * a.scale - size.x;
    if (a.up)
        at.y += a.size.y * a.scale - size.y;
    if (scale != 1 || !same(at, a.asked)) {
        const auto fits = [&](float x) { return x >= 0 && x + size.x <= screen.x; };
        if (a.docked && !fits(at.x) && to.window != nullptr) { // its addon chose the side by the sizes unscaled: the other one, then
            const float wide = to.window->Size.x, gap = a.right ? -a.off.x - a.size.x : a.off.x - wide;
            const float other = a.right ? corner.x + (wide + gap) * a.scale : corner.x - std::max(gap, 0.0f) * a.scale - size.x;
            if (fits(other))
                at.x = other;
        }
        at.x = std::max(0.0f, std::min(at.x, screen.x - size.x));
        if (!a.docked) // (docked, its top stays level)
            at.y = std::max(0.0f, std::min(at.y, screen.y - size.y));
    }
    a.shift = ImVec2(at.x - a.asked.x, at.y - a.asked.y);
}

// `s` is about to be begun, `size` big, put at `at` by its addon every frame (`places`): what it's attached to, if anything
void attach(Seen& s, const Entry* e, bool places, ImVec2 at, ImVec2 size, bool appearing)
{
    Attached& a = s.attached;
    if (appearing || !places)
        a = {};
    if (!places || own_owner(s.owner))
        return;
    const bool another = appearing || !same(at, a.asked);
    const bool fixed = s.window != nullptr && (s.window->Flags & ImGuiWindowFlags_NoMove) != 0; // (a menu: the player can't drag it)
    a.asked = at;
    a.size = size;
    const bool from_itself = s.window != nullptr && g_opener.name == s.window->Name; // (a menu's row: the next one's where it was)
    // (before the click: the slot that opens the chest is at Character's edge, by where the chest goes)
    if (a.to.empty() || (!a.docked && !fixed)) {
        bool right = false;
        if (const std::string* to = docked_to(s, at, size, right)) {
            a.to = *to;
            a.docked = true;
            a.right = right;
            a.up = false;
        }
    }
    if (another && (appearing || fixed) && !a.docked && !from_itself && GetTickCount64() < g_opener.until) {
        a.to.clear();
        if (opened_there(s, at, size)) {
            a.to = g_opener.name;
            a.right = false;
            a.up = at.y + size.y / 2 < g_opener.at.y; // over what was clicked: kept by its bottom
        }
    } else if (appearing && a.to.empty()) {
        ImVec2 anchor;
        if (const std::string* to = opened_unclicked(s, at, size, anchor)) {
            a.to = *to;
            a.right = false;
            a.up = at.y + size.y / 2 < anchor.y;
        }
    }
    if (a.to.empty())
        return;
    const auto to = g_seen.find(a.to);
    const bool shown = to != g_seen.end() && shown_now(to->second);
    if (!shown && a.docked) {
        a = {};
        return;
    }
    bool right = a.right;
    if (shown && (!a.docked || docks(at, size, to->second, true, right))) {
        a.off = ImVec2(at.x - to->second.window->Pos.x, at.y - to->second.window->Pos.y);
        a.right = right;
        a.lost = 0;
    } else if (a.docked && ++a.lost > kDockKeep) {
        a = {};
        return;
    }
    follow_attached(s, e);
}

// The other way round: the window the mouse holds is docked to `s`, so a drag of it is its addon moving `s`
bool held_by_docked(const std::string& name, const ImGuiWindow* held)
{
    const auto found = held != nullptr ? g_seen.find(held->Name) : g_seen.end();
    return found != g_seen.end() && found->second.attached.docked && found->second.attached.to == name;
}
