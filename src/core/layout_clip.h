// Part of layout.cpp (included there, in its unnamed namespace): what ImGui clips a window's drawing to as it's begun.

// A scaled window's own pixels the display holds. ImGui keeps a window's drawing inside the display in the pixels it is
// begun in; one drawn smaller (its scale below 1: the game's pixels fewer than the interface's, or set so in the Layout
// tab) shows display / scale of its own pixels, so ImGui would cut it off short. Its Begin is made with the viewport that
// big instead (widen_clip, restore_clip after), and its place kept on the screen as ImGui would with the display it has.
ImVec2 g_clip_pos, g_clip_size, g_clip_work_pos, g_clip_work;
bool g_clip_widened = false;

void restore_clip()
{
    if (!g_clip_widened || GImGui == nullptr)
        return;
    g_clip_widened = false;
    ImGuiViewport* viewport = ImGui::GetMainViewport();
    viewport->Pos = g_clip_pos;
    viewport->Size = g_clip_size;
    viewport->WorkPos = g_clip_work_pos;
    viewport->WorkSize = g_clip_work;
}

// Attached window `s` (layout_attach.h), its corner at `pos`: the point of its own pixels at the screen's top left. One drawn
// on the screen may be off it where its addon has it.
ImVec2 shown_from(const Seen& s, ImVec2 pos, float scale)
{
    if (s.attached.to.empty() || !(scale > 0.0f))
        return ImVec2(0, 0);
    const ImVec2 at(pos.x + s.attached.shift.x, pos.y + s.attached.shift.y);
    return ImVec2(pos.x - at.x / scale, pos.y - at.y / scale);
}

// The viewport as big as the display and the display / `scale` from `low` on together (a scale below 1, or an attached
// window: shown_from), else as it is
void widen_viewport(float scale, ImVec2 low)
{
    restore_clip();
    if (GImGui == nullptr || !(scale > 0.0f) || (scale >= 1.0f && low.x == 0 && low.y == 0))
        return;
    ImGuiViewport* viewport = ImGui::GetMainViewport();
    g_clip_pos = viewport->Pos;
    g_clip_size = viewport->Size;
    g_clip_work_pos = viewport->WorkPos;
    g_clip_work = viewport->WorkSize;
    const ImVec2 size = viewport->Size, less(std::min(0.0f, low.x), std::min(0.0f, low.y));
    const ImVec2 more(std::max(0.0f, low.x + size.x / scale - size.x), std::max(0.0f, low.y + size.y / scale - size.y));
    const ImVec2 grown(more.x - less.x, more.y - less.y);
    viewport->Pos = ImVec2(g_clip_pos.x + less.x, g_clip_pos.y + less.y);
    viewport->WorkPos = ImVec2(g_clip_work_pos.x + less.x, g_clip_work_pos.y + less.y);
    viewport->Size = ImVec2(size.x + grown.x, size.y + grown.y);
    viewport->WorkSize = ImVec2(g_clip_work.x + grown.x, g_clip_work.y + grown.y);
    g_clip_widened = true;
}

// An addon's or plugin's window is kept on the screen by ImGui's own margin, not VanaCore's (gui.cpp begin_frame: a
// 20th of the screen's height, for its own windows): FancyChat's input bar sat under the chat, nearer the screen's
// bottom than that (reported 2026-11-18, Crescelius). Swapped for its Begin, put back after it.
ImVec2 g_own_padding;
bool g_padding_swapped = false;

void addon_padding(bool own)
{
    if (own || g_padding_swapped)
        return;
    ImGuiStyle& style = GImGui->Style;
    g_own_padding = style.DisplayWindowPadding;
    style.DisplayWindowPadding = ImGuiStyle().DisplayWindowPadding;
    g_padding_swapped = true;
}

void own_padding()
{
    if (g_padding_swapped && GImGui != nullptr)
        GImGui->Style.DisplayWindowPadding = g_own_padding;
    g_padding_swapped = false;
}

// Window `name`'s Begin at `scale`: kept on the screen, then the viewport widened (an attached one's: its addon places it)
void widen_clip(const char* name, float scale, ImVec2 low = ImVec2(0, 0))
{
    if (GImGui == nullptr || name == nullptr || !(scale > 0.0f))
        return;
    if (scale >= 1.0f) {
        widen_viewport(scale, low);
        return;
    }
    const ImGuiContext& g = *GImGui;
    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    const ImGuiWindow* window = ImGui::FindWindowByName(name);
    // not placed by its addon this frame: kept on the screen (what ImGui does with a window as it is begun, which
    // would take the widened viewport for the screen)
    if (window != nullptr && window->WasActive && (g.NextWindowData.HasFlags & ImGuiNextWindowDataFlags_HasPos) == 0) {
        const ImVec2 pad = ImMax(g.Style.DisplayWindowPadding, g.Style.DisplaySafeAreaPadding);
        const ImVec2 size(window->Size.x * scale, window->Size.y * scale);
        const ImVec2 least(viewport->WorkPos.x + pad.x - size.x, viewport->WorkPos.y + pad.y - size.y);
        const ImVec2 high(viewport->WorkPos.x + viewport->WorkSize.x - pad.x, viewport->WorkPos.y + viewport->WorkSize.y - pad.y);
        const ImVec2 kept(ImClamp(window->Pos.x, least.x, std::max(least.x, high.x)), ImClamp(window->Pos.y, least.y, std::max(least.y, high.y)));
        if (!same(kept, window->Pos))
            ImGui::SetNextWindowPos(kept, ImGuiCond_Always);
    }
    widen_viewport(scale, low);
}
