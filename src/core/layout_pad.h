// Part of layout.cpp (included there, in its unnamed namespace). What an addon draws over its windows for a gamepad, on ImGui's
// foreground list and outside any window's Begin and End (XIHQ's: the hand at the element it's on and the frame round that, B on
// the window's close button, the buttons' names on its bottom edge, the element's tooltip beside it). It has their places from
// inside the window, in the window's own pixels, so over one drawn scaled they stood off to the side (found 2026-12-23). Each is
// known by where it is on that window, and drawn where the window's scale takes it. The tooltip keeps its size, as one at the
// mouse has. What's at the mouse (the addon's pointer) is on the screen already.

// What an addon's call drew on the foreground list this frame: vertices from, to
struct Over {
    std::string owner;
    int from = 0, to = 0;
};
std::vector<Over> g_over;

// One thing drawn: a shape with what's drawn on it, a picture in several pieces
struct Drawn {
    ImRect box;
    int from = 0, to = 0; // vertices
    bool moved = false;
};

float pad_unit()
{
    return std::max(0.5f, GImGui->IO.DisplaySize.y / 1080.0f);
}
bool is_small(const ImRect& box) // the hand, a button's badge
{
    return std::max(box.GetWidth(), box.GetHeight()) <= 75 * pad_unit();
}
ImVec2 fingertip(const ImRect& hand)
{
    return ImVec2(hand.Min.x + hand.GetWidth() * 0.8f, hand.Min.y + hand.GetHeight() * 0.46f);
}

// `piece` is drawn on `box`, or is the next piece of the same picture: touching it, an edge of it in line
bool part_of(const ImRect& box, const ImRect& piece)
{
    const float near_by = 3 * pad_unit();
    ImRect grown = box;
    grown.Expand(near_by);
    if (grown.Contains(piece))
        return true;
    const auto level = [](float a, float b) { return std::fabs(a - b) <= 0.6f; };
    grown = box;
    grown.Expand(0.6f);
    const bool in_row = level(box.Min.y, piece.Min.y) && level(box.Max.y, piece.Max.y);
    const bool in_column = level(box.Min.x, piece.Min.x) || level(box.Max.x, piece.Max.x);
    return grown.Overlaps(piece) && (in_row || (in_column && level(box.Max.y, piece.Min.y)));
}

// What `over` drew but in its windows and in calls inside it, a triangle at a time put together
std::vector<Drawn> drawn_over(const ImDrawList* list, const Over& over, const std::vector<ImVec2>& taken)
{
    std::vector<Drawn> all;
    for (const ImDrawCmd& command : list->CmdBuffer)
        for (unsigned i = command.IdxOffset; i + 2 < command.IdxOffset + command.ElemCount; i += 3) {
            ImRect box(FLT_MAX, FLT_MAX, -FLT_MAX, -FLT_MAX);
            int from = INT_MAX, to = 0;
            for (unsigned corner = 0; corner < 3; ++corner) {
                const int vertex = static_cast<int>(list->IdxBuffer[static_cast<int>(i + corner)] + command.VtxOffset);
                from = std::min(from, vertex);
                to = std::max(to, vertex + 1);
                if (vertex < list->VtxBuffer.Size)
                    box.Add(list->VtxBuffer[vertex].pos);
            }
            const auto in = [&](const ImVec2& t) { return from >= static_cast<int>(t.x) && from < static_cast<int>(t.y); };
            if (from < over.from || to > over.to || std::any_of(taken.begin(), taken.end(), in))
                continue;
            // (a shape's triangles share its vertices)
            if (!all.empty() && (from < all.back().to || part_of(all.back().box, box))) {
                all.back().box.Add(box);
                all.back().to = std::max(all.back().to, to);
            } else {
                all.push_back({box, from, to});
            }
        }
    return all;
}

// The addon's pointer, drawn last, off the end of `all`
void leave_pointer(std::vector<Drawn>& all)
{
    ImRect box(g_opener.mouse, g_opener.mouse);
    std::size_t keep = all.size();
    for (std::size_t i = all.size(); i-- > 0;) {
        ImRect one = all[i].box;
        box.Add(one);
        if (!is_small(box))
            break;
        one.Expand(2);
        if (one.Contains(g_opener.mouse))
            keep = i;
    }
    all.resize(keep);
}

void put_over(ImDrawList* list, Drawn& d, const Scaled& by)
{
    scale_vertices(list, d.from, d.to, by);
    d.moved = true;
}

// The tooltip among what's drawn before `first`, beside `raw` (the window, or what the hand is on) as its addon has it: put
// beside that as it's drawn, at its own size, with what's under it (the buttons its foot names)
void put_tooltip(ImDrawList* list, std::vector<Drawn>& all, std::size_t first, const ImRect& raw, const Scaled& by, float level)
{
    const float unit = pad_unit();
    const ImVec2 screen = GImGui->IO.DisplaySize;
    for (std::size_t i = 0; i < first; ++i) {
        const ImRect box = all[i].box;
        const float after = box.Min.x - raw.Max.x, before = raw.Min.x - box.Max.x;
        const bool right = after >= -1 && after <= 36 * unit, left = before >= -1 && before <= 36 * unit;
        const bool no_room = box.Min.x <= 1 || box.Max.x >= screen.x - 1, low = box.Max.y >= screen.y - 40 * unit;
        if (is_small(box) || box.GetHeight() < 30 * unit || !(right || left || no_room) ||
            !(low || (box.Min.y >= raw.Min.y - 2 && box.Min.y <= raw.Max.y)))
            continue;
        const ImVec2 a = drawn_at(by, raw.Min), b = drawn_at(by, raw.Max);
        const float gap = (right ? std::max(after, 0.0f) : left ? std::max(before, 0.0f) : 10 * unit) * by.scale;
        const float at_right = b.x + gap, at_left = a.x - gap - box.GetWidth();
        const bool fits_right = at_right + box.GetWidth() <= screen.x, fits_left = at_left >= 0;
        float x = (fits_right && (right || !fits_left)) || !fits_left ? at_right : at_left;
        x = std::max(0.0f, std::min(x, screen.x - box.GetWidth()));
        float foot = box.Max.y;
        std::size_t end = i + 1;
        for (; end < first && all[end].box.Min.y >= box.Max.y - 1 && all[end].box.Max.y <= box.Max.y + 30 * unit; ++end)
            foot = std::max(foot, all[end].box.Max.y);
        float y = drawn_at(by, ImVec2(0, low ? level : box.Min.y)).y;
        y = std::max(0.0f, std::min(y, screen.y - (foot - box.Min.y)));
        const Scaled moved{nullptr, box.Min, 1.0f, ImVec2(x, y)};
        for (; i < end; ++i)
            put_over(list, all[i], moved);
        return;
    }
}

// The gamepad is in a window: ImGui's keyboard focus is there (in a menu of it, that's the one, and it the other)
bool put_on_focused(ImDrawList* list, std::vector<Drawn>& all, const std::string& owner)
{
    const ImGuiContext& g = *GImGui;
    if ((g.IO.ConfigFlags & ImGuiConfigFlags_NavEnableKeyboard) == 0 || g.NavWindow == nullptr)
        return false;
    const auto focused = g_seen.find(g.NavWindow->RootWindow->Name);
    if (focused == g_seen.end() || focused->second.owner != owner || !drawn_now(focused->second, g.FrameCount))
        return false;
    const Seen* windows[2] = {&focused->second, nullptr};
    const auto under = g_seen.find(focused->second.attached.to);
    if (under != g_seen.end() && !focused->second.attached.docked && drawn_now(under->second, g.FrameCount))
        windows[1] = &under->second;
    const float unit = pad_unit();
    const ImRect item = ImGui::WindowRectRelToAbs(g.NavWindow, g.NavWindow->NavRectRel[g.NavLayer]);
    // the buttons' names were found, or B and the hand apart from it: a hand alone may be on another window
    bool sure = false;
    ImRect small_one(FLT_MAX, FLT_MAX, -FLT_MAX, -FLT_MAX);
    const auto on = [&](const Seen& s, const Drawn& d) {
        ImRect window(s.pos, ImVec2(s.pos.x + s.size.x, s.pos.y + s.size.y));
        const float middle = d.box.GetCenter().x - window.GetCenter().x, edge = d.box.Min.y - window.Max.y;
        if (std::fabs(middle) <= 2 && edge >= -40 * unit && edge <= 12 * unit && !is_small(d.box)) {
            sure = true; // the buttons' names
            return true;
        }
        const ImVec2 a(d.box.Min.x - item.Min.x, d.box.Min.y - item.Min.y), b(d.box.Max.x - item.Max.x, d.box.Max.y - item.Max.y);
        window.Expand(4);
        if (std::max({std::fabs(a.x), std::fabs(a.y), std::fabs(b.x), std::fabs(b.y)}) <= 10 * unit && window.Contains(item.GetCenter()))
            return true; // the frame round it
        const bool small = is_small(d.box) && (window.Contains(d.box.GetCenter()) || window.Contains(fingertip(d.box)));
        if (small && small_one.Min.x == FLT_MAX)
            small_one = d.box;
        else if (small && !small_one.Overlaps(d.box))
            sure = true;
        return small;
    };
    std::vector<const Seen*> whose(all.size(), nullptr);
    for (std::size_t i = 0; i < all.size(); ++i)
        for (const Seen* s : windows)
            if (whose[i] == nullptr && s != nullptr && on(*s, all[i]))
                whose[i] = s;
    if (!sure)
        return false;
    const Seen& s = windows[1] != nullptr ? *windows[1] : *windows[0]; // (beside the window, a menu of it open too)
    if (const Scaled* by = scaled_of(s.window))
        put_tooltip(list, all, all.size(), ImRect(s.pos, ImVec2(s.pos.x + s.size.x, s.pos.y + s.size.y)), *by, item.Min.y);
    for (std::size_t i = 0; i < all.size(); ++i)
        if (const Scaled* by = whose[i] != nullptr && !all[i].moved ? scaled_of(whose[i]->window) : nullptr)
            put_over(list, all[i], *by);
    return true;
}

// The gamepad is on something in a window ImGui's focus isn't on (XIHQ's Select, going over its HUD): in the window the hand points into
void put_by_hand(ImDrawList* list, std::vector<Drawn>& all, const std::string& owner)
{
    const auto hand = std::find_if(all.rbegin(), all.rend(), [](const Drawn& d) { return is_small(d.box); });
    if (hand == all.rend())
        return;
    const ImVec2 tip = fingertip(hand->box);
    const Seen* in = nullptr;
    for (const auto& [name, s] : g_seen) {
        ImRect window(s.pos, ImVec2(s.pos.x + s.size.x, s.pos.y + s.size.y));
        window.Expand(2);
        if (s.owner == owner && drawn_now(s, GImGui->FrameCount) && window.Contains(tip) &&
            (in == nullptr || s.size.x * s.size.y < in->size.x * in->size.y))
            in = &s;
    }
    const Scaled* by = in != nullptr ? scaled_of(in->window) : nullptr;
    if (by == nullptr)
        return;
    const std::size_t at = all.size() - 1 - static_cast<std::size_t>(hand - all.rbegin());
    ImRect thing(ImVec2(tip.x, tip.y), ImVec2(tip.x, tip.y)); // what it's on: the frame round it says how big
    std::size_t first = at;
    if (at > 0 && all[at - 1].box.Contains(tip)) {
        first = at - 1;
        thing = all[first].box;
    } else {
        thing.Max.x = std::min(in->pos.x + in->size.x, tip.x + 64 * pad_unit());
        thing.Min.y = in->pos.y;
        thing.Max.y = in->pos.y + in->size.y;
    }
    // (not framed, it's as wide as the tooltip's place says)
    for (std::size_t i = 0; i < first && first == at; ++i)
        if (!is_small(all[i].box) && all[i].box.Min.x > tip.x && all[i].box.Min.x <= in->pos.x + in->size.x + 36 * pad_unit())
            thing.Max.x = all[i].box.Min.x - 10 * pad_unit();
        else if (!is_small(all[i].box) && all[i].box.Max.x < tip.x && all[i].box.Max.x >= in->pos.x - 36 * pad_unit())
            thing.Min.x = all[i].box.Max.x + 10 * pad_unit();
    put_tooltip(list, all, first, thing, *by, thing.Min.y);
    for (std::size_t i = first; i <= at; ++i)
        put_over(list, all[i], *by);
}

// Once the frame's windows are drawn at their scale
void scale_over_windows()
{
    const std::vector<Over> over = std::exchange(g_over, {});
    if (g_scaled.empty() || over.empty())
        return;
    // the gamepad was used since the mouse was
    const bool pad = gamepad::idle_seconds() * 1000 < static_cast<double>(GetTickCount64() - g_opener.moved);
    if (!pad && (GImGui->IO.ConfigFlags & ImGuiConfigFlags_NavEnableKeyboard) == 0)
        return;
    ImDrawList* list = ImGui::GetForegroundDrawList();
    std::vector<ImVec2> taken; // vertices from, to: what the windows drew, then the calls before
    for (const auto& [name, s] : g_seen)
        if (s.drawn_frame == GImGui->FrameCount)
            for (const Segment& segment : s.drawn)
                if (segment.list == list)
                    taken.emplace_back(static_cast<float>(segment.from), static_cast<float>(segment.to));
    for (const Over& one : over) {
        if (!own_owner(one.owner) && one.to > one.from) {
            std::vector<Drawn> all = drawn_over(list, one, taken);
            leave_pointer(all);
            if (!put_on_focused(list, all, one.owner) && pad)
                put_by_hand(list, all, one.owner);
        }
        taken.emplace_back(static_cast<float>(one.from), static_cast<float>(one.to));
    }
}
