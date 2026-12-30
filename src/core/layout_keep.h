// Part of layout.cpp (included there, in its unnamed namespace). A window kept for a bigger screen than this one (a character
// on a 4K screen, another on a 1080p one, both from config\layout.json and config\imgui.ini) is brought onto this one by ImGui
// as it's begun. That isn't a move of the player's: the files keep the place it had, for the screen it was put on, till the
// player moves it here. Until 2026-12-30 it was written as one, so starting the game on the smaller screen lost the places.

bool g_begin_free = false; // the window being begun goes where it was: neither its addon nor VanaCore puts it anywhere
ImVec2 g_begin_at;         // ... which is here

// Its addon's SetNextWindowPos counts at this Begin
bool pos_asked(const ImGuiWindow* window, bool appearing, bool from_file)
{
    const ImGuiNextWindowData& next = GImGui->NextWindowData;
    if ((next.HasFlags & ImGuiNextWindowDataFlags_HasPos) == 0)
        return false;
    if ((next.PosCond & ImGuiCond_Always) != 0 || (appearing && (next.PosCond & ImGuiCond_Appearing) != 0))
        return true;
    return window != nullptr ? (window->SetWindowPosAllowFlags & next.PosCond) != 0 : !from_file;
}

// The mouse moves or resizes it, or presses something in it
bool in_hand(const ImGuiWindow* window)
{
    const ImGuiContext& g = *GImGui;
    return (g.MovingWindow != nullptr && g.MovingWindow->RootWindow == window) ||
           (g.ActiveId != 0 && g.ActiveIdWindow != nullptr && g.ActiveIdWindow->RootWindow == window);
}

// Window `name` about to be begun (`window`: ImGui's, null before its first), VanaCore having put it nowhere
void note_free(const char* name, const ImGuiWindow* window, bool appearing)
{
    const ImGuiWindowSettings* settings = window == nullptr ? ImGui::FindWindowSettingsByID(ImHashStr(name)) : nullptr;
    if (pos_asked(window, appearing, settings != nullptr) || (window == nullptr ? settings == nullptr : in_hand(window)))
        return;
    g_begin_free = true;
    g_begin_at = window != nullptr ? window->Pos : ImVec2(settings->Pos.x, settings->Pos.y);
}

// ... and begun: moved by ImGui alone, it was brought onto the screen
void note_brought(Seen& s, ImVec2 now)
{
    const auto apart = [](ImVec2 a, ImVec2 b) { return std::fabs(a.x - b.x) > 1.0f || std::fabs(a.y - b.y) > 1.0f; };
    const bool was = s.brought && !apart(g_begin_free ? g_begin_at : now, s.brought_to);
    if (std::exchange(g_begin_free, false) && apart(g_begin_at, now)) {
        s.kept_at = was ? s.kept_at : g_begin_at; // (brought further in: the place it was put is still the first)
        s.brought_to = now;
        s.brought = true;
    } else {
        s.brought = was;
    }
}
