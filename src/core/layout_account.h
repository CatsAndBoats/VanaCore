// Part of layout.cpp (included there, in its unnamed namespace). [addons] layout.account=1: where every addon's and plugin's
// windows and text and shapes are is kept in the account's settings file ([addons.layout], layout_saved.hpp) in place of
// config\layout.json, which every game shares and is left as it is. Two setups of one character (a laptop's, a TV's) then
// have their own, though an addon keeps its own places in one file for both.
//   - What the player moved is kept once it has been still for kStill, as is anything not kept yet; nothing else is.
//   - A window or group is put where it's kept as it first appears, and for kSettle after that if its addon moves it (its own
//     settings read late): wherever its addon has it now, it's drawn where this account has it.
//   - One that goes about by itself (a window at the target, a tooltip) isn't held to a place: it's kept as how far from its
//     addon's place the player moved it (Place::follows).
//   - One a click opens (a menu, a list over its button) isn't kept till the player moves it, and one that opens somewhere else
//     than it last did goes about by itself, as does one attached to another window (layout_attach.h: XIHQ's Armoury Chest). Kept where it first opened, XIHQ's Main Menu lists all went to one place, then,
//     each click taken for a move of the player's, off the screen (reported 2026-12-23).

constexpr ULONGLONG kStill = 3000;  // a move is kept once nothing has moved it for this long (ms)
constexpr ULONGLONG kSettle = 5000; // how long after it first appears its addon may still be placing it
constexpr ULONGLONG kLook = 250;    // how often what's on the screen is looked at
constexpr ULONGLONG kClick = 500;   // what appears this soon after a click, the click opened (ms)
constexpr float kNearby = 4.0f;     // this near where it's kept, it's there (pixels)
constexpr int kWanders = 3;         // moved by its addon this many times: it goes about by itself
constexpr int kPuts = 6;            // put back this many times as it settles: likewise

// What's seen of a window or group while the account's layout is on
struct Track {
    std::string owner;
    bool begun = false;    // it has appeared since it was last put in its place
    bool based = false;    // `now` is where it was at the last look
    bool sized = false;    // its size was put back
    bool by_player = false;
    bool clicked = false;  // a click opened it
    ULONGLONG settle = 0;  // until then it's put where it's kept
    ULONGLONG changed = 0; // when it last moved, to be kept (0: nothing to keep)
    int wandered = 0, put = 0;
    ULONGLONG put_at = 0;
    saved::Place now;
    std::vector<saved::Ref> refs; // a group's pieces, as this frame drew them
};

std::wstring g_account_ini;
saved::Places g_kept;                    // as the settings file has them
std::map<std::string, Track> g_tracks;
std::map<std::string, int> g_to_write;   // the places changed since they were written, and their keys
ULONGLONG g_write_at = 0;
bool g_apply = false;                    // g_kept is still to be put in g_entries (the screen's size known)
bool g_snapshot = false;                 // switched on just now: what's on the screen is kept as it is
ImVec2 g_account_screen, g_account_own;  // the game's screen, and the own addons', the places are for
ULONGLONG g_look_at = 0;
ULONGLONG g_player_until = 0;            // what moves until then, the player moved
ULONGLONG g_click_until = 0;             // what appears until then, a click opened
ImVec2 g_raw_mouse(-FLT_MAX, -FLT_MAX);
bool g_was_held = false, g_press_ours = false;
std::uint32_t g_character = 0;

saved::Place* kept_of(const std::string& name)
{
    const auto found = g_kept.find(name);
    return found != g_kept.end() ? &found->second : nullptr;
}

// A place for what's shown of it to be kept: not this window's own (its number boxes), nor one whose addon isn't known
bool keeps(const std::string& owner)
{
    return !owner.empty() && owner != "vanacore/vana";
}

bool same_owner(const std::string& a, const std::string& b)
{
    return _stricmp(a.c_str(), b.c_str()) == 0;
}

void begin_track(Track& t, const std::string& owner, ULONGLONG now)
{
    t.owner = owner;
    if (std::exchange(t.begun, true))
        return;
    t.settle = g_snapshot ? 0 : now + kSettle;
}

void change(Track& t, ULONGLONG now, bool by_player)
{
    t.changed = now;
    t.by_player = t.by_player || by_player;
    if (by_player)
        t.settle = 0;
}

void write_soon(const std::string& name, int id, ULONGLONG at)
{
    int& key = g_to_write[name];
    key = std::max(key, id);
    g_write_at = std::max(g_write_at, at);
}

// ---- Putting them in their places ---------------------------------------------------------------

// `name` as it's kept made its entry, for this screen
void apply_kept(const std::string& name, const saved::Place& kept)
{
    const saved::Place p = saved::fit(kept, g_account_screen.x, g_account_screen.y);
    const bool own = own_owner(p.owner);
    Entry e;
    e.owner = p.owner;
    const ImVec2 at = own ? from_file(ImVec2(p.x, p.y)) : ImVec2(p.x, p.y);
    const ImVec2 off = own ? from_file(ImVec2(p.dx, p.dy)) : ImVec2(p.dx, p.dy);
    e.x = at.x, e.y = at.y;
    e.objects = p.objects;
    e.placed = !p.objects && !p.follows;
    if (!e.placed)
        e.dx = off.x, e.dy = off.y;
    e.scale = p.scale;
    e.locked = p.locked, e.no_pointer = p.no_pointer;
    g_entries[name] = e;
    const auto seen = g_seen.find(name);
    if (seen != g_seen.end()) {
        seen->second.gave_valid = seen->second.echo = false;
        seen->second.move = e.placed;
    }
}

bool on_screen(const std::string& name)
{
    const auto named = [&](const Window& w) { return w.name == name; };
    return std::any_of(g_shown.begin(), g_shown.end(), named) || std::any_of(g_objects_shown.begin(), g_objects_shown.end(), named);
}

// It goes about by itself: as far from its addon's place as it was kept, no longer held to a place
void follow(const std::string& name, Track& t, ULONGLONG now)
{
    saved::Place* kept = kept_of(name);
    if (t.now.follows || (kept != nullptr && kept->follows))
        return;
    if (kept == nullptr) {
        t.now.follows = true;
        change(t, now, false);
        return;
    }
    kept->follows = true;
    t.now.follows = true;
    t.settle = 0;
    apply_kept(name, *kept);
    write_soon(name, kept->id, now + kStill);
    log::write(L"Layout: %hs moves \"%hs\" about by itself: it keeps its distance from there", t.owner.c_str(), name.c_str());
}

void wander(const std::string& name, Track& t, ULONGLONG now)
{
    if (++t.wandered >= kWanders)
        follow(name, t, now);
    else if (t.changed != 0)
        t.changed = now; // (kept once it's still)
}

// Put back where it's kept, its addon having moved it as it settles: too often, and it goes about by itself
bool put_too_often(Track& t, ULONGLONG now)
{
    if (now < t.put_at)
        return false;
    t.put_at = now + kLook;
    return ++t.put > kPuts;
}

// A group's pieces as this frame has them, and its offset made what puts them where they're kept
void account_objects(const ObjectGroup& group, Entry* e)
{
    if (!g_account || g_apply || !keeps(group.owner))
        return;
    const ULONGLONG now = GetTickCount64();
    Track& t = g_tracks[group.name];
    begin_track(t, group.owner, now);
    t.refs.clear();
    for (size_t i = 0; i < group.items.size() && i < saved::kRefs; ++i)
        t.refs.push_back({group.items[i].key, group.items[i].at_x + group.items[i].by_x, group.items[i].at_y + group.items[i].by_y});
    const saved::Place* kept = kept_of(group.name);
    float dx = 0, dy = 0;
    if (kept != nullptr && e != nullptr && !kept->follows && now < t.settle && now >= g_player_until &&
        saved::moved(t.refs, saved::fit(*kept, g_account_screen.x, g_account_screen.y).refs, dx, dy) &&
        !same(ImVec2(dx, dy), ImVec2(e->dx, e->dy))) {
        e->dx = dx, e->dy = dy;
        if (put_too_often(t, now))
            follow(group.name, t, now);
    }
    if (e != nullptr)
        for (saved::Ref& ref : t.refs)
            ref.x += e->dx, ref.y += e->dy;
}

// A window about to be begun: its size as it was kept, the first time it appears; and one its addon gives another place each
// time it appears (a menu at the mouse) goes about by itself
void account_window(const char* name, Seen& s, bool appearing)
{
    if (!g_account || g_apply || !keeps(s.owner))
        return;
    const ImGuiNextWindowData& next = GImGui->NextWindowData;
    const bool asks = (next.HasFlags & ImGuiNextWindowDataFlags_HasPos) != 0 && (next.PosCond & (ImGuiCond_Always | ImGuiCond_Appearing)) != 0;
    const bool elsewhere = asks && s.wanted && !same(next.PosVal, s.want);
    if (asks)
        s.wanted = true, s.want = next.PosVal;
    if (!appearing)
        return;
    const ULONGLONG now = GetTickCount64();
    Track& t = g_tracks[name];
    begin_track(t, s.owner, now);
    t.clicked = mouse_held() || now < g_click_until;
    t.based = false; // (where it opens isn't a move from where it was closed)
    if (!s.attached.to.empty() || (elsewhere && (t.clicked || now >= t.settle)))
        follow(name, t, now);
    else if (elsewhere)
        wander(name, t, now);
    const saved::Place* kept = kept_of(name);
    if (std::exchange(t.sized, true) || kept == nullptr || kept->size_w <= 0 || kept->size_h <= 0)
        return;
    if ((next.HasFlags & ImGuiNextWindowDataFlags_HasSize) != 0 && (next.SizeCond & ImGuiCond_Always) != 0)
        return; // (its addon's to say)
    const ImVec2 size(kept->size_w, kept->size_h);
    ImGui::SetNextWindowSize(own_owner(s.owner) ? from_file(size) : size, ImGuiCond_Always);
}

// ---- Looking at them ----------------------------------------------------------------------------

// Where window or group `w` is, as it would be kept
saved::Place place_now(const Window& w, const Track& t)
{
    saved::Place p;
    p.owner = w.owner;
    p.x = w.x - w.shift_x, p.y = w.y - w.shift_y, p.w = w.w, p.h = w.h;
    p.screen_w = g_account_screen.x, p.screen_h = g_account_screen.y;
    p.scale = w.scale;
    p.locked = w.locked, p.no_pointer = w.no_pointer;
    p.follows = t.now.follows;
    const Entry* e = entry_of(w.name);
    const bool own = own_owner(w.owner);
    if (e != nullptr && !e->placed) {
        const ImVec2 off = own ? to_file(ImVec2(e->dx, e->dy)) : ImVec2(e->dx, e->dy);
        p.dx = off.x, p.dy = off.y;
    }
    const auto seen = g_seen.find(w.name);
    if (w.name.find("##objects/") != std::string::npos || seen == g_seen.end() || seen->second.window == nullptr) {
        p.objects = true;
        p.refs = t.refs;
        return p;
    }
    const ImGuiWindow* window = seen->second.window;
    const ImVec2 at = own ? to_file(seen->second.pos) : seen->second.pos;
    p.x = at.x, p.y = at.y;
    if ((window->Flags & (ImGuiWindowFlags_NoResize | ImGuiWindowFlags_AlwaysAutoResize)) == 0) {
        const ImVec2 size = own ? to_file(window->SizeFull) : window->SizeFull;
        p.size_w = size.x, p.size_h = size.y;
    }
    return p;
}

bool has_moved(const saved::Place& was, const saved::Place& now)
{
    if (!now.objects)
        return !same(ImVec2(was.x, was.y), ImVec2(now.x, now.y));
    float dx = 0, dy = 0;
    return saved::moved(was.refs, now.refs, dx, dy) && !same(ImVec2(dx, dy), ImVec2(0, 0));
}

bool resized(const saved::Place& was, const saved::Place& now)
{
    return was.size_w > 0 && now.size_w > 0 && !same(ImVec2(was.size_w, was.size_h), ImVec2(now.size_w, now.size_h));
}

// A window its addon moved as it settles, put back where it's kept
void put_back(const std::string& name, Track& t, const saved::Place& kept, ULONGLONG now)
{
    const saved::Place to = saved::fit(kept, g_account_screen.x, g_account_screen.y);
    // (an own addon's place is a whole pixel of the interface's, which may be several of the game's)
    if (kept.follows || t.now.objects || (std::fabs(to.x - t.now.x) < kNearby && std::fabs(to.y - t.now.y) < kNearby))
        return;
    if (put_too_often(t, now))
        follow(name, t, now);
    else
        apply_kept(name, kept);
}

// Window or group `w` as this look finds it
void look(const Window& w, ULONGLONG now)
{
    if (!keeps(w.owner))
        return;
    Track& t = g_tracks[w.name];
    begin_track(t, w.owner, now);
    const auto seen = g_seen.find(w.name);
    if (seen != g_seen.end() && seen->second.move)
        return; // (moved at its next Begin)
    const saved::Place place = place_now(w, t);
    const saved::Place was = std::exchange(t.now, place);
    const saved::Place* kept = kept_of(w.name);
    const bool player = now < g_player_until;
    if (g_snapshot) {
        t.based = true;
        change(t, 1, true);
        return;
    }
    if (!std::exchange(t.based, true)) {
        if (kept == nullptr && !t.clicked)
            change(t, now, false);
        else if (kept != nullptr && now < t.settle)
            put_back(w.name, t, *kept, now);
        return;
    }
    const bool moved = has_moved(was, place);
    if (player && (moved || resized(was, place))) {
        change(t, now, true);
        t.wandered = 0;
    } else if (moved && now >= t.settle)
        wander(w.name, t, now);
    else if (moved && kept == nullptr && !t.clicked)
        change(t, now, false);
    else if (now < t.settle && kept != nullptr)
        put_back(w.name, t, *kept, now);
}

// ---- Keeping them -------------------------------------------------------------------------------

void keep(const std::string& name, Track& t, ULONGLONG now)
{
    const saved::Place* kept = kept_of(name);
    saved::Place p = t.now;
    p.id = kept != nullptr ? kept->id : 0;
    p.follows = p.follows || (kept != nullptr && kept->follows);
    if (p.objects && p.refs.empty() && kept != nullptr)
        p.refs = kept->refs;
    write_soon(name, p.id, now);
    g_kept[name] = std::move(p);
    t.changed = 0;
    t.by_player = false;
}

void write_kept()
{
    if (g_to_write.empty())
        return;
    if (!saved::store(g_account_ini, g_kept, g_to_write))
        log::write(L"Layout: the addons' places couldn't be written to the settings file");
    g_to_write.clear();
    g_write_at = 0;
}

// What the player moved kept at once, still or not (its addon is going, or the game)
void keep_moved(const std::string* owner)
{
    const ULONGLONG now = GetTickCount64();
    for (auto& [name, t] : g_tracks)
        if (t.changed != 0 && t.by_player && t.based && (owner == nullptr || same_owner(t.owner, *owner)))
            keep(name, t, now);
}

void keep_still(ULONGLONG now)
{
    if (mouse_held())
        return;
    for (auto& [name, t] : g_tracks)
        if (t.changed != 0 && t.based && now - t.changed >= kStill && (t.by_player || on_screen(name)))
            keep(name, t, now);
    if (now >= g_write_at)
        write_kept();
}

// A press on an addon's window or text and shapes: what moves while it's held, and just after, the player moved
void note_player(ULONGLONG now)
{
    const bool held = mouse_held();
    if (held && !g_was_held) {
        const ImGuiWindow* over = GImGui->HoveredWindow;
        g_press_ours = over != nullptr && over->RootWindow != nullptr && keeps(owner_of(over->RootWindow->Name));
        const auto under = [](const Window& w) {
            return !w.whole && keeps(w.owner) && g_raw_mouse.x >= w.x && g_raw_mouse.y >= w.y && g_raw_mouse.x < w.x + w.w &&
                   g_raw_mouse.y < w.y + w.h;
        };
        g_press_ours = g_press_ours || std::any_of(g_shown.begin(), g_shown.end(), under) ||
                       std::any_of(g_objects_shown.begin(), g_objects_shown.end(), under);
    }
    if (g_press_ours && (held || g_was_held))
        g_player_until = std::max(g_player_until, now + 1000);
    if (held)
        g_click_until = now + kClick;
    g_was_held = held;
}

// Another character is in: an addon loaded before it takes its own places for it now. None is (logged out): what was moved
// is kept.
void note_character(ULONGLONG now)
{
    const std::uint32_t character = game::local_player_id();
    if (character == 0)
        keep_moved(nullptr);
    else if (character != std::exchange(g_character, character))
        for (auto& [name, t] : g_tracks)
            if (t.changed == 0)
                t.settle = now + kSettle;
}

// ---- Each frame ---------------------------------------------------------------------------------

// Before anything is begun: the places put in for the screen there is now
void account_new_frame()
{
    if (GImGui == nullptr || !g_account || g_own_small)
        return;
    const ImVec2 screen = GImGui->IO.DisplaySize;
    if (screen.x <= 0 || screen.y <= 0)
        return;
    const bool another = !same(screen, g_account_screen), own = !same(g_own_screen, g_account_own);
    if (!g_apply && !another && !own)
        return;
    if (g_account_screen.x > 0)
        keep_moved(nullptr); // (as they were on the screen before)
    const bool first = std::exchange(g_apply, false);
    g_account_screen = screen;
    g_account_own = g_own_screen;
    const ULONGLONG now = GetTickCount64();
    for (auto& [name, t] : g_tracks) { // (the own addons' are where own_screen put them)
        t.based = false;
        if (t.begun && another && !g_snapshot)
            t.settle = now + kSettle;
    }
    if (first || another)
        for (const auto& [name, kept] : g_kept)
            if (first ? !(g_snapshot && on_screen(name)) : !own_owner(kept.owner))
                apply_kept(name, kept);
}

void account_end_frame()
{
    if (!g_account || g_own_small || g_apply)
        return;
    const ULONGLONG now = GetTickCount64();
    note_player(now);
    const bool settling = std::any_of(g_tracks.begin(), g_tracks.end(), [&](const auto& t) { return now < t.second.settle; });
    if (now < g_look_at && !settling && !g_snapshot)
        return;
    g_look_at = now + kLook;
    note_character(now);
    for (const std::vector<Window>* shown : {&g_shown, &g_objects_shown})
        for (const Window& w : *shown)
            look(w, now);
    g_snapshot = false;
    keep_still(now);
}

// Set from outside (the Layout page, the HUD Manager's boxes): the player's. One that isn't shown is kept as its entry has it.
void account_set(const std::string& name, bool forget = false)
{
    if (!g_account)
        return;
    const ULONGLONG now = GetTickCount64();
    g_player_until = std::max(g_player_until, now + 1000);
    const auto track = g_tracks.find(name);
    if (track != g_tracks.end())
        track->second.settle = 0;
    saved::Place* kept = kept_of(name);
    if (forget && kept != nullptr)
        kept->follows = false;
    if (forget && track != g_tracks.end())
        track->second.now.follows = false, track->second.wandered = track->second.put = 0;
    if (on_screen(name)) {
        if (track != g_tracks.end())
            change(track->second, now, true);
        return;
    }
    const Entry* e = entry_of(name);
    if (forget && kept != nullptr) {
        write_soon(name, kept->id, now + kStill);
        g_kept.erase(name);
        return;
    }
    if (kept == nullptr || e == nullptr)
        return;
    saved::Place p = saved::fit(*kept, g_account_screen.x, g_account_screen.y);
    const bool own = own_owner(e->owner);
    const ImVec2 at = own ? to_file(ImVec2(e->x, e->y)) : ImVec2(e->x, e->y);
    for (saved::Ref& ref : p.refs)
        ref.x += at.x - p.x, ref.y += at.y - p.y;
    p.x = at.x, p.y = at.y;
    p.dx = e->placed ? 0 : e->dx, p.dy = e->placed ? 0 : e->dy;
    p.scale = e->scale, p.locked = e->locked, p.no_pointer = e->no_pointer;
    *kept = std::move(p);
    write_soon(name, kept->id, now + kStill);
}

// ---- On and off ---------------------------------------------------------------------------------

// A window kept wholly off the screen isn't where the player put it (a menu of 0.9.84's: `clicked`): forgotten
void forget_off_screen()
{
    for (auto it = g_kept.begin(); it != g_kept.end();) {
        const saved::Place& p = it->second;
        const bool off = p.x >= p.screen_w || p.y >= p.screen_h || p.x + p.w <= 0 || p.y + p.h <= 0;
        if (p.objects || p.follows || own_owner(p.owner) || p.w <= 0 || p.h <= 0 || !off) {
            ++it;
            continue;
        }
        write_soon(it->first, p.id, 0);
        it = g_kept.erase(it);
    }
}

void account_on(bool running)
{
    saved::load(g_account_ini, g_kept);
    g_tracks.clear();
    g_to_write.clear();
    forget_off_screen();
    g_account = g_apply = true;
    g_snapshot = running;
    g_account_screen = ImVec2(0, 0);
    log::write(L"Layout: this account's own places for addons (%u kept)", static_cast<unsigned>(g_kept.size()));
}

// Back to config\layout.json's
void account_off()
{
    keep_moved(nullptr);
    write_kept();
    g_account = g_snapshot = false;
    g_tracks.clear();
    g_kept.clear();
    g_entries.clear();
    g_object_states.clear();
    load();
    for (auto& [name, e] : g_entries)
        if (own_owner(e.owner) && g_own_screen.x > 0) {
            const ImVec2 at = from_file(ImVec2(e.x, e.y)), off = from_file(ImVec2(e.dx, e.dy));
            e.x = at.x, e.y = at.y, e.dx = off.x, e.dy = off.y;
        }
    for (auto& [name, s] : g_seen) {
        const Entry* e = entry_of(name);
        s.gave_valid = s.echo = false;
        s.move = e != nullptr && e->placed;
    }
}

// An addon or plugin has unloaded: what the player moved of its is kept, and what it draws when it's loaded again is put in
// its place again
void account_unloaded(const std::string& owner)
{
    if (!g_account || owner.empty())
        return;
    keep_moved(&owner);
    for (auto it = g_tracks.begin(); it != g_tracks.end();) {
        if (!same_owner(it->second.owner, owner)) {
            ++it;
            continue;
        }
        if (const saved::Place* kept = kept_of(it->first))
            apply_kept(it->first, *kept);
        const auto seen = g_seen.find(it->first);
        if (seen != g_seen.end())
            seen->second.wanted = false;
        it = g_tracks.erase(it);
    }
}
