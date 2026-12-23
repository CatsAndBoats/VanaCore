// Part of layout.cpp (included there, in its unnamed namespace). A window its addon drags itself, by a title bar of its own
// (XIHQ's windows: each frame it's put where ImGui says it is plus how far the mouse went) and not by ImGui's. ImGui says
// nothing of that drag, so it's known by its going as far as the mouse does while the press is in it.

const ImGuiWindow* g_carried = nullptr; // the held scaled window, once its addon moves it with the mouse (note_carried)
ImVec2 g_press_at, g_mouse_was[3];      // the mouse as ImGui was given it: at the press, and in this frame and the two before

// The mouse as ImGui is given it this frame; `held`: a button was down already
void note_mouse(ImVec2 at, bool held)
{
    if (!held) {
        g_press_at = at;
        g_carried = nullptr;
    }
    g_mouse_was[2] = g_mouse_was[1];
    g_mouse_was[1] = g_mouse_was[0];
    g_mouse_was[0] = at;
}

// `went` is what's between two places of the mouse, to a pixel
bool as_far(ImVec2 went, ImVec2 from, ImVec2 to)
{
    return !same(from, to) && std::fabs(to.x - from.x - went.x) <= 1.0f && std::fabs(to.y - from.y - went.y) <= 1.0f;
}

// Scaled window `window`, which the mouse holds (`held`), went from `was` to `now`: as far as the mouse did, since the press or
// in a frame (this one's or the last's: an addon may place it at its next Begin), and its addon drags it (mouse_in). One that
// moves otherwise while a button in it is held isn't dragged: the mouse stays where it's drawn.
void note_carried(const ImGuiWindow* window, bool held, ImVec2 was, ImVec2 now)
{
    const ImVec2 went(now.x - was.x, now.y - was.y);
    if (!held || g_carried != nullptr || std::max(std::fabs(went.x), std::fabs(went.y)) < 2.0f)
        return;
    if (as_far(went, g_press_at, g_mouse_was[0]) || as_far(went, g_press_at, g_mouse_was[1]) ||
        as_far(went, g_mouse_was[1], g_mouse_was[0]) || as_far(went, g_mouse_was[2], g_mouse_was[1]))
        g_carried = window;
}

// `went` is some of the way between two places of the mouse, or all of it (stopped at the screen's edge: less)
bool on_the_way(ImVec2 went, ImVec2 from, ImVec2 to)
{
    const auto within = [](float part, float whole) {
        return part >= std::min(0.0f, whole) - 1.0f && part <= std::max(0.0f, whole) + 1.0f;
    };
    return within(went.x, to.x - from.x) && within(went.y, to.y - from.y);
}

// The window with what the mouse presses in it (null: none), and that as the last frame ended: a press let go in a window drawn
// before the one it moves is over when that one is begun
const ImGuiWindow* g_pressed = nullptr;
const ImGuiWindow* pressed_window()
{
    const ImGuiContext& g = *GImGui;
    return g.ActiveId != 0 && g.ActiveIdSource == ImGuiInputSource_Mouse && g.ActiveIdWindow != nullptr ? g.ActiveIdWindow->RootWindow : nullptr;
}

bool held_by_docked(const std::string& name, const ImGuiWindow* held); // layout_attach.h

// The mouse is pressed in window `name` (or in one docked to it, whose title bar moves both: XIHQ's Armoury Chest), and its
// addon puts it at `top_left` (`raw` as it gave it: addon_places): from where it is now, along with the mouse. Not one that asks
// for the place it asked for before, or that with the mouse's move: it keeps its own place, and doesn't read back where it's drawn.
bool addon_drags(const std::string& name, const Seen& s, ImVec2 top_left, ImVec2 raw)
{
    if (s.window == nullptr || !s.attached.to.empty()) // (an attached one goes where the other does)
        return false;
    const ImGuiWindow* pressed = pressed_window();
    if (pressed == nullptr)
        pressed = g_pressed;
    if (pressed != s.window && !held_by_docked(name, pressed))
        return false;
    if (s.gave_valid) {
        const ImVec2 asked(raw.x - s.asked.x, raw.y - s.asked.y);
        if (same(raw, s.asked) || as_far(asked, g_mouse_was[1], g_mouse_was[0]) || as_far(asked, g_mouse_was[2], g_mouse_was[1]))
            return false;
    }
    const ImVec2 went(top_left.x - s.pos.x, top_left.y - s.pos.y);
    return on_the_way(went, g_mouse_was[1], g_mouse_was[0]) || on_the_way(went, g_mouse_was[2], g_mouse_was[1]);
}
