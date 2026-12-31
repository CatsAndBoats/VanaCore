// gamewin.cpp's, inside its unnamed namespace after g_now: the players a window's list draws and their jobs
// (vana.gameui.window's `players`): /sea's results, the linkshell list and any other list that shows "BST75/SAM37".
//
// The game draws a player's jobs with two functions, each a picture for a job and one for each digit of a level. A list's
// column of type 0x10 (its lines' draw, FFXiMain's 0x101F3310) calls one of them for each line it shows:
// - 0x101C8E20, cdecl (x, y, the player, colour, parts): parts 1 the jobs and levels, 2 race, 4 nation, 8 rank.
// - 0x101C9170, cdecl (x, y, the player, colour): the other view the results turn to, its number by the main job not the level
//   at +0x22 (0x10208CA0 turns each line's +0x50 bit 1).
// The player: +0 0x40 when the server gave their jobs, +4 the name, +0x20 the main job, +0x21 the sub job, +0x22 and +0x23
// their levels, +0x30 the search's flags, 0x4000 of them /anon. Both draw no job without the first or with the second, and none
// of an id of 23 (Monstrosity) or more: what they don't draw isn't given here either.
constexpr char kJobs[] = "51 53 55 56 57 6A 03 E8 ?? ?? ?? ?? 83 C4 04 89 44 24 10 85 C0 75 0B 0F BF 44 24 18 5F 5E 5D 5B 59 C3 "
                         "8B 7C 24 28 66 8B 5C 24 1C 8B 74 24 18 83 E7 01";
constexpr char kJobsOther[] = "53 55 56 57 6A 03 E8 ?? ?? ?? ?? 8B D8 83 C4 04 85 DB 75 0A 0F BF 44 24 14 5F 5E 5D 5B C3 8B 03 "
                              "66 8B 6C 24 18 8B 74 24 14 8B 88 B4 00 00 00";
// ... and in each, its two tests and the main job's place, so that a build with other places for them is left alone
constexpr char kJobsTests[] = "8B 6C 24 20 F6 45 00 40 0F 84 ?? ?? ?? ?? 8B 45 30 F6 C4 40 0F 85 ?? ?? ?? ?? 85 FF 0F 84 ?? ?? ?? ?? 8A 45 20";
constexpr char kJobsOtherTests[] = "8B 7C 24 1C F6 07 40 0F 84 ?? ?? ?? ?? 8B 47 30 F6 C4 40 0F 85 ?? ?? ?? ?? 8A 47 20";
constexpr std::uintptr_t kJobsTestsAt = 0x52, kJobsOtherTestsAt = 0x49;
constexpr std::size_t kJobsPrologue = 5, kJobsOtherPrologue = 6; // (pushes)
using Jobs = int(__cdecl*)(int x, int y, const char* player, std::uint32_t colour, int parts);
using JobsOther = int(__cdecl*)(int x, int y, const char* player, std::uint32_t colour);
Jobs g_jobs = nullptr;
JobsOther g_jobs_other = nullptr;
bool g_jobs_searched = false;

// Every player of a list, not the lines on screen alone (the window's `all_players`). The search server's whole answer is kept by
// the game as it comes, a line made for each player, and the window draws the ten or so it's scrolled to. A list window's owner
// (the window's +0xC; the owner's +8 the window) is the game's list: its virtual draw, vtable +0x10, is 0x101F5180 for every kind
// of list; +0x20 how many lines it has so far (a short), +0x38 the lines, 0x54 bytes each. A line: a byte for each column's type,
// at +8 each column's colour and at +0x28 each column's value; the jobs' column is type 0x10, its value the player as above. A
// list of anything else (the auction house's, and the results' own heading) has no such column, so it gives no players.
constexpr char kListDraw[] = "83 EC 08 56 8B F1 8A 4E 46 8B 06 51 8B CE FF 50 54 66 83 7E 20 00 75 42";
// ... its walk over the lines (+0x38, 0x54 each) and a line's draw taking a column's value (+0x28) and type, for a build with
// other places
constexpr char kListLines[] = "8B 4E 38 57 56 03 CD E8 ?? ?? ?? ?? 0F BF 4E 16 47 3B F9 7C D3 0F BF 56 26 8B 44 24 14 03 DA 0F BF 4E 1C 40 83 C5 54";
constexpr char kListCell[] = "8B 5C BE 28 85 DB 0F 84 ?? ?? ?? ?? 0F BE 04 37 48 83 F8 ?? 0F 87";
constexpr std::uintptr_t kListLinesAt = 0x133;
constexpr std::ptrdiff_t kOwner = 0xC, kOwnerWindow = 8, kOwnerDraw = 0x10, kLineCount = 0x20, kLines = 0x38;
constexpr std::ptrdiff_t kLineSize = 0x54, kColumnValue = 0x28, kPlayerZone = 0x28;
constexpr int kColumns = 8, kMostLines = 4096;
constexpr std::uint8_t kJobsColumn = 0x10;
std::uintptr_t g_list_draw = 0;
bool g_list_searched = false;

constexpr int kEveryPart = 1 | 2 | 4 | 8;
constexpr int kFlagPart = 4;                      // the first draw's part that's the nation's flag alone, 8 right of its x
constexpr std::uint32_t kFlagColour = 0x80808080; // (it draws the flag in this whatever it's given)

constexpr std::ptrdiff_t kPlayerName = 4, kMainJob = 0x20, kSubJob = 0x21, kMainLevel = 0x22, kSubLevel = 0x23, kSearchFlags = 0x30;
constexpr std::uint8_t kJobsGiven = 0x40;
constexpr std::uint32_t kAnonymous = 0x4000;
constexpr std::uint8_t kJobsEnd = 23;                         // the first id with no picture (Monstrosity)
constexpr int kJobsWide = 0x55, kJobsOtherWide = 0x67, kJobsTall = 16; // what they take across, and a list's line
constexpr std::size_t kNameMost = 15, kMostPlayers = 64;

struct RawPlayer {
    char name[kNameMost + 1];
    std::uint8_t main_job, main_level, sub_job, sub_level;
};

// The draws are given a player made up on the stack too (a bazaar's seller, 0x101F3836), whose name is never filled in
bool on_stack(const void* at)
{
    const auto* tib = reinterpret_cast<const NT_TIB*>(NtCurrentTeb());
    return at >= tib->StackLimit && at < tib->StackBase;
}

bool read_player(const char* player, RawPlayer& out)
{
    out = {};
    __try {
        if (!on_stack(player))
            std::memcpy(out.name, player + kPlayerName, kNameMost);
        std::uint32_t flags = 0;
        std::memcpy(&flags, player + kSearchFlags, sizeof flags);
        if ((static_cast<std::uint8_t>(*player) & kJobsGiven) == 0 || (flags & kAnonymous) != 0)
            return true;
        const auto* bytes = reinterpret_cast<const std::uint8_t*>(player);
        if (bytes[kMainJob] != 0 && bytes[kMainJob] < kJobsEnd)
            out.main_job = bytes[kMainJob], out.main_level = bytes[kMainLevel];
        if (bytes[kSubJob] != 0 && bytes[kSubJob] < kJobsEnd)
            out.sub_job = bytes[kSubJob], out.sub_level = bytes[kSubLevel];
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void find_lists()
{
    const HMODULE game = GetModuleHandleW(L"FFXiMain.dll");
    if (g_list_searched || game == nullptr)
        return;
    g_list_searched = true;
    const std::uintptr_t draw = scan::find(game, kListDraw);
    if (draw != 0 && scan::find(game, kListLines) == draw + kListLinesAt && scan::find(game, kListCell) != 0)
        g_list_draw = draw;
    log::write(L"Game windows: the player lists' lines %ls (vana.gameui.window's all_players)", g_list_draw != 0 ? L"found" : L"NOT found");
}

struct RawList {
    const char* lines = nullptr;
    int count = 0;
};

// The lines of the list `window` shows; none for a window that's no list
RawList read_lines(const char* window)
{
    find_lists();
    RawList out;
    if (g_list_draw == 0)
        return out;
    __try {
        const char* owner = *reinterpret_cast<const char* const*>(window + kOwner);
        if (owner == nullptr || *reinterpret_cast<const char* const*>(owner + kOwnerWindow) != window)
            return out;
        const char* vtable = *reinterpret_cast<const char* const*>(owner);
        if (*reinterpret_cast<const std::uintptr_t*>(vtable + kOwnerDraw) != g_list_draw)
            return out;
        const char* lines = *reinterpret_cast<const char* const*>(owner + kLines);
        const int count = *reinterpret_cast<const short*>(owner + kLineCount);
        if (lines != nullptr && count > 0)
            out.lines = lines, out.count = std::min(count, kMostLines);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    return out;
}

// The player on one line of a list, and their zone; false for a line without one
bool read_line(const char* line, RawPlayer& out, std::uint16_t& zone)
{
    const char* player = nullptr;
    __try {
        for (int i = 0; i < kColumns && player == nullptr; ++i)
            if (static_cast<std::uint8_t>(line[i]) == kJobsColumn)
                player = *reinterpret_cast<const char* const*>(line + kColumnValue + i * 4);
        if (player == nullptr)
            return false;
        std::memcpy(&zone, player + kPlayerZone, sizeof zone);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
    return read_player(player, out);
}

std::vector<Listed> all_players(const char* window)
{
    std::vector<Listed> out;
    const RawList list = read_lines(window);
    for (int i = 0; i < list.count; ++i) {
        RawPlayer raw;
        std::uint16_t zone = 0;
        if (read_line(list.lines + i * kLineSize, raw, zone))
            out.push_back({raw.name, raw.main_job, raw.main_level, raw.sub_job, raw.sub_level, zone});
    }
    return out;
}

void keep_player(int x, int y, const char* player, int wide)
{
    RawPlayer raw;
    if (g_now == nullptr || player == nullptr || g_now->players.size() >= kMostPlayers || !read_player(player, raw))
        return;
    const int left = static_cast<short>(x), top = static_cast<short>(y);
    g_now->players.push_back({raw.name, {left, top, left + wide, top + kJobsTall}, raw.main_job, raw.main_level, raw.sub_job, raw.sub_level});
}

int __cdecl jobs_hook(int x, int y, const char* player, std::uint32_t colour, int parts)
{
    if ((parts & 1) != 0)
        keep_player(x, y, player, kJobsWide);
    if (int end = 0; (parts & kEveryPart) == kEveryPart && searchtext::jobs({x, y, player, colour, false}, end))
        return end; // (the search results' line, VanaCore's own text: searchtext.cpp)
    return g_jobs(x, y, player, colour, parts);
}

int __cdecl jobs_other_hook(int x, int y, const char* player, std::uint32_t colour)
{
    keep_player(x, y, player, kJobsOtherWide);
    if (int end = 0; searchtext::jobs({x, y, player, colour, true}, end))
        return end;
    return g_jobs_other(x, y, player, colour);
}

// The two draws hooked, the first time a window's draw is kept or the search results' is in True Font (the game's own thread,
// neither of them running)
void hook_jobs()
{
    const HMODULE game = GetModuleHandleW(L"FFXiMain.dll");
    if (g_jobs_searched || game == nullptr)
        return;
    g_jobs_searched = true;
    const std::uintptr_t jobs = scan::find(game, kJobs), other = scan::find(game, kJobsOther);
    const bool known = jobs != 0 && other != 0 && scan::find(game, kJobsTests) == jobs + kJobsTestsAt &&
                       scan::find(game, kJobsOtherTests) == other + kJobsOtherTestsAt;
    const bool hooked = known && imports::detour(reinterpret_cast<Jobs>(jobs), kJobsPrologue, &jobs_hook, g_jobs) &&
                        imports::detour(reinterpret_cast<JobsOther>(other), kJobsOtherPrologue, &jobs_other_hook, g_jobs_other);
    log::write(L"Game windows: the player lists' jobs %ls (vana.gameui.window's players)", hooked ? L"hooked" : L"NOT found");
}
