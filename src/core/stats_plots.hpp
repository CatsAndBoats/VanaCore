/* The window's two drawn plots: colour, stacked_bar (a bar of the parts of a time) and timeline_plot (the recording over
 * time). stats.cpp includes this inside its namespace, in the window's part after the report, after Node, Point and the
 * profile, whose names it uses. It is no file of its own. */
#pragma once

// ---- the plots ----------------------------------------------------------------------------------------------------------

// A part's colour, by its place among its parts: the /vana window's colours, then round the hues
ImU32 colour(int index, float alpha = 1.0f)
{
    static const unsigned kParts[] = {P::accent, P::amber, P::teal, P::rose, P::purple, P::green, P::cyan, P::yellow};
    if (index >= 0 && index < IM_ARRAYSIZE(kParts))
        return u32(kParts[index], alpha);
    return ImColor::HSV(std::fmod(static_cast<float>(index) * 0.137f, 1.0f), 0.45f, 0.9f, alpha);
}

// A bar of the parts of `total`, each its width and colour, with its name when the mouse is on it; `label` before it
void stacked_bar(const char* id, const char* label, const Node& root, double total)
{
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    const float label_w = S(42);
    const float width = ImGui::GetContentRegionAvail().x - label_w, height = S(12), row = S(20);
    const float top = origin.y + std::floor((row - height) * 0.5f), left = origin.x + label_w, radius = height * 0.5f;
    ImDrawList* list = ImGui::GetWindowDrawList();
    text_mid(list, origin.x, origin.y + row * 0.5f, label, P::faint, g_fonts.semi, kSmall - 1.0f);
    list->AddRectFilled(ImVec2(left, top), ImVec2(left + width, top + height), u32(P::well), radius);
    const ImVec2 mouse = ImGui::GetMousePos();
    const bool over_bar = ImGui::IsWindowHovered() && mouse.y >= top && mouse.y < top + height;
    // the parts that show, so the first and last take the bar's rounded ends
    int first = -1, last = -1, i = 0;
    for (const Node& part : root.children) {
        if (total > 0.0 && static_cast<float>(part.ms / total) * width >= 0.5f) {
            if (first < 0)
                first = i;
            last = i;
        }
        ++i;
    }
    float x = left;
    i = 0;
    for (const Node& part : root.children) {
        const float w = total > 0.0 ? std::min(static_cast<float>(part.ms / total) * width, left + width - x) : 0.0f;
        const bool hovered = over_bar && mouse.x >= x && mouse.x < x + w;
        if (w >= 0.5f) {
            const ImDrawFlags corners = (i == first ? ImDrawFlags_RoundCornersLeft : 0) | (i == last ? ImDrawFlags_RoundCornersRight : 0);
            const float gap = i == last || w < S(3) ? 0.0f : 1.0f; // a hairline between parts
            const float round = corners != 0 ? radius : 0.0f;
            const ImDrawFlags flags = corners != 0 ? corners : ImDrawFlags_RoundCornersNone;
            list->AddRectFilled(ImVec2(x, top), ImVec2(x + w - gap, top + height), colour(i), round, flags);
            if (hovered)
                list->AddRectFilled(ImVec2(x, top), ImVec2(x + w - gap, top + height), u32(P::white, 0.25f), round, flags);
        }
        if (hovered)
            ImGui::SetTooltip("%s\n%.2f ms (%.1f%%)", part.name.c_str(), part.ms, total > 0 ? 100.0 * part.ms / total : 0.0);
        x += w;
        ++i;
    }
    ImGui::PushID(id);
    ImGui::Dummy(ImVec2(label_w + width, row));
    ImGui::PopID();
}

// The recording over time: each look's average frame (blue) and its slowest (amber), with what a look was when the
// mouse is on it
void timeline_plot(const std::vector<Point>& points)
{
    if (points.size() < 2)
        return;
    const float width = ImGui::GetContentRegionAvail().x;
    const float height = S(64);
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    ImDrawList* list = ImGui::GetWindowDrawList();
    list->AddRectFilled(origin, ImVec2(origin.x + width, origin.y + height), u32(P::well), S(4));
    list->AddRect(origin, ImVec2(origin.x + width, origin.y + height), u32(P::well_edge), S(4));
    float top = 1.0f;
    for (const Point& p : points)
        top = std::max(top, p.worst_ms);
    top *= 1.1f;
    const float step = width / static_cast<float>(points.size() - 1);
    const auto y = [&](float ms) { return origin.y + height * (1.0f - std::min(ms / top, 1.0f)); };
    for (size_t i = 1; i < points.size(); ++i) {
        const float x0 = origin.x + step * static_cast<float>(i - 1), x1 = origin.x + step * static_cast<float>(i);
        list->AddLine(ImVec2(x0, y(points[i - 1].worst_ms)), ImVec2(x1, y(points[i].worst_ms)), u32(P::amber));
        list->AddLine(ImVec2(x0, y(points[i - 1].frame_ms)), ImVec2(x1, y(points[i].frame_ms)), u32(P::accent), 1.5f);
    }
    char scale[32];
    std::snprintf(scale, sizeof scale, "%.0f ms", top);
    text_mid(list, origin.x + S(6), origin.y + S(10), scale, P::dim, g_fonts.text, kSmall - 1.0f);
    ImGui::Dummy(ImVec2(width, height));
    if (ImGui::IsItemHovered()) {
        const float at = (ImGui::GetMousePos().x - origin.x) / step;
        const Point& p = points[static_cast<size_t>(std::clamp(at + 0.5f, 0.0f, static_cast<float>(points.size() - 1)))];
        ImGui::SetTooltip("%s into the recording\nframe %.2f ms (%.1f fps), the slowest %.1f ms%s", minutes(p.at, true).c_str(), p.frame_ms, p.fps,
                          p.worst_ms, p.slow > 0 ? ("\n" + std::to_string(p.slow) + " slow (over twice the average)").c_str() : "");
    }
    push_font(g_fonts.text, kSmall);
    ImGui::TextDisabled("Each look's frame (blue) and its slowest (amber), over the recording");
    ImGui::PopFont();
}
