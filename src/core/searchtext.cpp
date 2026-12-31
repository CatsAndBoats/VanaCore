#include "searchtext.hpp"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <iterator>
#include <string>
#include <vector>

#include "../gfx/vanacore_gfx.h"
#include "buttons.hpp"
#include "chatfont.hpp"
#include "gamewin.hpp"
#include "imports.hpp"
#include "listtext.hpp"
#include "log.hpp"
#include "scan.hpp"

namespace vanacore::searchtext {
namespace {

constexpr int kFont = VANA_FONT_SEARCH;
constexpr std::ptrdiff_t kRect = 0x3A; // a window's left, top, right and bottom (shorts, the interface's units)
// The text draw that cuts to a room (0x101C84B0, __cdecl: the room, x, y, the text, its colour; where it ended back): each letter
// a shape of the labels' sheet, its top at y, an ellipsis where the next would pass the room. The results' names (0x101F41E5),
// the party list's pet's (partylist.cpp points that call at itself) and some 30 others'. mov edx,[esp+10h]; sub esp,10h; test
// edx,edx; jne; movsx eax,word ptr [esp+18h]; add esp,10h; ret; push ebx; push ebp; push esi; push edi; push 0; call
constexpr char kRoomText[] = "8B 54 24 10 83 EC 10 85 D2 75 09 0F BF 44 24 18 83 C4 10 C3 53 55 56 57 6A 00 E8";
constexpr std::size_t kRoomPrologue = 7;
using RoomText = int(__cdecl*)(int room, int x, int y, const char* text, std::uint32_t colour);
RoomText g_room_text = nullptr;
bool g_searched = false;

// The labels' letters stand 10 below their draw's y (chatfont.cpp's kLabelSprites); a run's stand 14 below its own (its cell's)
constexpr int kLetterBase = 10, kRunBase = 14;
constexpr int kEdge = 6; // between the names' column and the areas' where these stay at the game's place
constexpr std::uint32_t kWhite = 0x80808080;
// The game's columns, from the window's left: a text left of the areas' (the title row's count) has room up to it, one in it up
// to the window's right edge. The small pictures some players have (6 apart), so far below their row's texts, and the room theirs
// are given between the names and the areas.
struct Place {
    int area, edge, icon, icons_most, icon_down;
    float icons_wide;
};
constexpr int kIconStep = 6;
// The search results' (up to five pictures, between the names and the areas), and the Link List's (0x101E35C0 fills a line, its
// columns at 0x1037D214, 3 in from the window: the pearl 1, the jobs 18, one picture 156, the name 160, the area 270; its right
// edge the scroll bar's, 356 of the window's 366: read live 2026-12-31). The pearl is left the game's, left of the row.
constexpr Place kPlaces[] = {{274, 6, 242, 5, 3, 32.0f}, {270, 12, 159, 1, 0, 6.0f}};
constexpr int kResults = 0, kLinkList = 1;

// Between the columns of a row, at the least (the interface's units), and what each grows by at the most where there's room over
// (what's left then goes before the areas). The flag's picture is 16 wide, drawn 8 in from where it's asked for.
constexpr float kGap = 7.0f, kRankGap = 4.0f, kGrow = 12.0f, kFlagWide = 16.0f;
constexpr int kFlagIn = 8;
// The words the game's pictures show ("menu    pname", the same in a game in Japanese), by job (1 to 22); the races in full (the
// pictures' are "Hum", "Elv", "Tar", "Mit", "Gal")
constexpr const char* kJobs[] = {"",    "WAR", "MNK", "WHM", "BLM", "RDM", "THF", "PLD", "DRK", "BST", "BRD", "RNG",
                                 "SAM", "NIN", "DRG", "SMN", "BLU", "COR", "PUP", "DNC", "SCH", "GEO", "RUN"};
constexpr int kJobsEnd = 23; // Monstrosity's: no picture, and no race with it
constexpr const char* kRaces[] = {"Hume", "Hume", "Hume", "Elvaan", "Elvaan", "Tarutaru", "Tarutaru", "Mithra", "Galka"};
constexpr int kRacesEnd = 9;
constexpr char kOpen[] = "[", kOpenMaster[] = "[M.", kClose[] = "]", kNoMaster[] = "--", kSlash[] = "/", kSpace[] = " ";
// What the two draws step on by, in all: the jobs, race, flag and rank (55h, 12h, 0Ch, 12h), or the other view's jobs, flag and
// rank (67h, 0Ch, 12h), which come to the same
constexpr int kStep = 0x55 + 0x12 + 0x0C + 0x12;
static_assert(kStep == 0x67 + 0x0C + 0x12);

// A player as the two draws read one (gamewin_players.h has the fields): nation at +1Ch, race +1Dh, rank +1Eh, the master level
// +24h with bit 0 of +25h when it's known
struct Player {
    bool given; // their jobs, race, flag and rank are the server's, and they aren't /anon
    std::uint8_t race, rank, main_job, sub_job, main_level, sub_level, master, master_known;
};

// What the game draws of the window, kept until it's all drawn (Window::finish): then each row is laid out whole, its columns as
// wide as the font's words in them are
struct Row {
    Line line;
    Player player;
};
struct Kept { // a name or an area (or another view's text in their places), as the game would draw it; `end`: where its room ends
    int x = 0, y = 0, end = 0;
    std::uint32_t colour = 0;
    bool area = false;
    std::string text;
};
struct Icon {
    void* shape;
    std::uint32_t at[5];
};
struct Now {
    bool on = false;
    int which = kResults; // the window's place in kPlaces
    bool pinned = false; // an area is left to the game (one in Japanese): the areas' column stays at its place
    short rect[4] = {};
    std::vector<Row> rows;
    std::vector<Kept> texts;
    std::vector<Icon> icons;
};
Now g_now = {};

const Place& place() { return kPlaces[g_now.which]; }

// The widest name and area seen since the window opened (in the font's own size), and whether a player had pictures: the columns
// don't move back and forth as the list is scrolled. Forgotten once the window hasn't been drawn a while, or the font changed.
struct Seen {
    DWORD when;
    float job, name, area;
    bool icons;
};
Seen g_seen[std::size(kPlaces)] = {};
constexpr DWORD kForget = 250;

// A row's columns, from its left (the interface's units), its words at `size` times the font's own size
struct Columns {
    float size;
    float job, level, slash, sub_job, sub_level, close, race, flag, rank, name, icons, area;
};

float wide(const char* text) { return std::max(0.0f, chatfont::text_width(kFont, text)); }

// The widest of the jobs' names
float widest_job()
{
    float job = 0.0f;
    for (const char* name : kJobs)
        job = std::max(job, wide(name));
    return job;
}

// "[SMN 75 / BLM 25]  Hume  (flag) 10  Name  (pictures)  Area" in `room`: the words' widths first, all made smaller by one factor
// where they're over it, then the gaps, wider where there's room over. `other`: the master levels' view, "[M." and no race.
Columns lay_out(float room, bool other)
{
    const Seen& seen = g_seen[g_now.which];
    float digit = 0.0f, race = 0.0f;
    for (char d[2] = "0"; d[0] <= '9'; ++d[0])
        digit = std::max(digit, wide(d));
    for (const char* name : kRaces)
        race = std::max(race, other ? 0.0f : wide(name));
    const float job = seen.job, space = wide(kSpace), level = other ? std::max(2.0f * digit, wide(kNoMaster)) : 2.0f * digit;
    const float open = wide(other ? kOpenMaster : kOpen), slash = wide(kSlash), close = wide(kClose);
    const float words = open + close + slash + 2.0f * (job + level) + 4.0f * space + race + 2.0f * digit + seen.name + seen.area;
    const float icons = seen.icons ? kGap + place().icons_wide : 0.0f;
    const float gaps = (other ? 3.0f : 4.0f) * kGap + kFlagWide + kRankGap + icons;
    Columns c = {};
    c.size = words > 0.0f ? std::clamp((room - gaps) / words, 0.1f, 1.0f) : 1.0f;
    const float s = c.size, over = std::max(0.0f, room - gaps - words * s), gap = kGap + std::min(kGrow, over / 4.0f);
    c.job = open * s;
    c.level = c.job + (job + space) * s;
    c.slash = c.level + (level + space) * s;
    c.sub_job = c.slash + (slash + space) * s;
    c.sub_level = c.sub_job + (job + space) * s;
    c.close = c.sub_level + level * s;
    const float jobs_end = c.close + close * s;
    c.race = jobs_end + gap;
    c.flag = other ? c.race : c.race + race * s + gap;
    c.rank = c.flag + kFlagWide + kRankGap;
    c.name = c.rank + 2.0f * digit * s + gap;
    c.area = room - seen.area * s;
    c.icons = c.area - icons;
    return c;
}

bool read_rect(const void* window, short (&rect)[4])
{
    __try {
        std::memcpy(rect, static_cast<const char*>(window) + kRect, sizeof rect);
        return rect[2] > rect[0] && rect[3] > rect[1];
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool read_player(const char* player, Player& out)
{
    __try {
        const auto* p = reinterpret_cast<const std::uint8_t*>(player);
        std::uint32_t flags = 0;
        std::memcpy(&flags, player + 0x30, sizeof flags);
        out = {(p[0] & 0x40) != 0 && (flags & 0x4000) == 0, p[0x1D], p[0x1E], p[0x20], p[0x21], p[0x22], p[0x23], p[0x24],
               static_cast<std::uint8_t>(p[0x25] & 1)};
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// `text` on a line whose letters' tops are at y: from x, at `size`; `room` where it must end by (x: no such place)
struct Word {
    float x, room;
    int y;
    std::uint32_t colour;
    float size;
};
void write(const char* text, const Word& w)
{
    listtext::Run run = {};
    run.area = kFont, run.index = listtext::run_window();
    run.x = w.x, run.end = w.room, run.y = w.y + kLetterBase - kRunBase;
    run.colour = w.colour, run.s = 1.0f, run.size = w.size;
    run.align = listtext::Align::Left;
    listtext::keep_run(run, std::wstring(text, text + std::strlen(text)));
}

bool plain(const char* text)
{
    if (text == nullptr || *text == '\0')
        return false;
    for (const char* c = text; *c != '\0'; ++c)
        if (*c < 0x20 || *c > 0x7E) // (a byte past 7Fh is below 0)
            return false;
    return true;
}

// `text` kept, its room ending at `room`: what vana.gameui.window reads of it kept too, as the game's letters would have given it
int take(int x, int y, const char* text, std::uint32_t colour, int room)
{
    gamewin::label(x, y, text, colour, false);
    g_now.texts.push_back({x, y, std::max(x, room), colour, x >= g_now.rect[0] + place().area, text});
    return x + static_cast<int>(std::lround(wide(text)));
}

int __cdecl room_text_hook(int room, int x, int y, const char* text, std::uint32_t colour)
{
    // (the game reads the room, x and y as shorts)
    if (g_now.on && plain(text) && listtext::run_window() >= 0)
        return take(static_cast<short>(x), static_cast<short>(y), text, colour, static_cast<short>(x) + static_cast<short>(room));
    return g_room_text(room, x, y, text, colour);
}

// The names' draw hooked, the first time the results' window is drawn in True Font (the game's own thread, it not running)
void hook()
{
    const HMODULE game = GetModuleHandleW(L"FFXiMain.dll");
    if (g_searched || game == nullptr)
        return;
    g_searched = true;
    const std::uintptr_t at = scan::find(game, kRoomText);
    const bool hooked = at != 0 && imports::detour(reinterpret_cast<RoomText>(at), kRoomPrologue, &room_text_hook, g_room_text);
    log::write(L"True Font: the search results' names' draw %ls", hooked ? L"hooked" : L"NOT found: the names are laid a letter at a time");
}

bool has_job(int job) { return job > 0 && job < kJobsEnd; }

const Row* row_at(int y)
{
    for (const Row& row : g_now.rows)
        if (row.line.y == y)
            return &row;
    return nullptr;
}

// The widest name and area of the rows, and whether they've pictures, into the window's g_seen
void see()
{
    Seen& seen = g_seen[g_now.which];
    const DWORD now = GetTickCount();
    const float job = widest_job();
    if (now - seen.when > kForget || job != seen.job)
        seen = {now, job, 0.0f, 0.0f, false};
    seen.when = now;
    for (const Kept& t : g_now.texts)
        if (row_at(t.y) != nullptr) {
            float& widest = t.area ? seen.area : seen.name;
            widest = std::max(widest, wide(t.text.c_str()));
        }
    seen.icons = seen.icons || !g_now.icons.empty();
}

// A player's row but for the name and area: "[SMN 75 / BLM 25]  Hume  (flag) 10"
void write_row(const Row& row, const Columns& c)
{
    const Line& line = row.line;
    const Player& p = row.player;
    const float left = static_cast<float>(line.x);
    const auto word = [&](const char* text, float x, std::uint32_t colour) {
        write(text, {left + x, left + x, line.y, colour, c.size});
    };
    word(line.other ? kOpenMaster : kOpen, 0.0f, kWhite);
    word(kSlash, c.slash, kWhite);
    word(kClose, c.close, kWhite);
    if (!p.given)
        return; // (the game draws its empty "[ / ]" alone)
    if (has_job(p.main_job)) {
        const std::string level = !line.other ? std::to_string(p.main_level) : p.master_known != 0 ? std::to_string(p.master) : kNoMaster;
        word(kJobs[p.main_job], c.job, line.colour);
        word(level.c_str(), c.level, line.colour);
    }
    if (has_job(p.sub_job)) {
        word(kJobs[p.sub_job], c.sub_job, line.colour);
        word(std::to_string(p.sub_level).c_str(), c.sub_level, line.colour);
    }
    if (!line.other && p.race < kRacesEnd && p.main_job != kJobsEnd && p.sub_job != kJobsEnd)
        word(kRaces[p.race], c.race, kWhite);
    gamewin::draw_flag(line.x + static_cast<int>(std::lround(c.flag)) - kFlagIn, line.y, line.player);
    word(std::to_string(std::max<int>(p.rank, 1)).c_str(), c.rank, kWhite);
}

} // namespace

Window::Window(const void* window, const char* layout)
{
    if (g_now.on || window == nullptr || !chatfont::search_window(layout) || !chatfont::area_on(kFont) || !read_rect(window, g_now.rect))
        return;
    hook();
    gamewin::hook_players();
    g_now.rows.clear(), g_now.texts.clear(), g_now.icons.clear();
    g_now.which = chatfont::link_list_window(layout) ? kLinkList : kResults;
    g_now.pinned = false;
    g_now.on = true;
    mine_ = true;
}

Window::~Window()
{
    if (mine_)
        g_now.on = false;
}

void Window::finish() const
{
    if (!mine_ || !g_now.on)
        return;
    g_now.on = false; // (what's drawn from here is ours: the flags and pictures at their new places)
    Columns c = {};
    int left = 0;
    if (!g_now.rows.empty()) {
        see();
        if (g_now.pinned)
            g_seen[g_now.which].area = 0.0f;
        const Line& first = g_now.rows.front().line;
        left = first.x;
        const int right = g_now.pinned ? g_now.rect[0] + place().area - kEdge : g_now.rect[2] - place().edge;
        c = lay_out(static_cast<float>(std::max(1, right - left)), first.other);
    }
    for (const Row& row : g_now.rows)
        write_row(row, c);
    for (const Kept& t : g_now.texts) {
        if (row_at(t.y) == nullptr || (t.area && g_now.pinned)) { // (the title row's count, a view with no players: the game's place)
            write(t.text.c_str(), {static_cast<float>(t.x), static_cast<float>(t.end), t.y, t.colour, 1.0f});
            continue;
        }
        const float x = static_cast<float>(left) + (t.area ? c.area : c.name);
        write(t.text.c_str(), {x, x, t.y, t.colour, c.size});
    }
    for (Icon& icon : g_now.icons) {
        icon.at[0] += static_cast<std::uint32_t>(left + static_cast<int>(std::lround(c.icons)) - g_now.rect[0] - place().icon);
        buttons::draw_plain(icon.shape, icon.at);
    }
}

bool text(int x, int y, const char* text, std::uint32_t colour, int& end)
{
    if (!g_now.on || listtext::run_window() < 0)
        return false;
    const int left = static_cast<short>(x), areas = g_now.rect[0] + place().area;
    if (!plain(text)) {
        g_now.pinned = g_now.pinned || (left >= areas && text != nullptr && *text != '\0');
        return false;
    }
    end = take(left, static_cast<short>(y), text, colour, left < areas ? areas : g_now.rect[2] - place().edge);
    return true;
}

bool jobs(const Line& at, int& end)
{
    Player p = {};
    if (!g_now.on || listtext::run_window() < 0 || at.player == nullptr || !read_player(at.player, p))
        return false;
    Line line = at;
    line.x = static_cast<short>(at.x), line.y = static_cast<short>(at.y);
    g_now.rows.push_back({line, p});
    end = line.x + (p.given ? kStep : 0);
    return true;
}

bool icon(void* shape, const std::uint32_t (&at)[5])
{
    if (!g_now.on)
        return false;
    const int x = static_cast<int>(at[0]) - g_now.rect[0] - place().icon, y = static_cast<int>(at[1]) - place().icon_down;
    if (x < 0 || x % kIconStep != 0 || x >= place().icons_most * kIconStep || row_at(y) == nullptr)
        return false;
    Icon kept = {shape, {}};
    std::copy(std::begin(at), std::end(at), kept.at);
    g_now.icons.push_back(kept);
    return true;
}

} // namespace vanacore::searchtext
