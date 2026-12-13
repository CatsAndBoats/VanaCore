#include "menusort.hpp"

#include <windows.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <utility>
#include <vector>

#include "asm_text.hpp"
#include "log.hpp"
#include "scan.hpp"
#include "sortorder.hpp"

namespace vanacore::menusort {
namespace {

// The game lists spells and abilities the same way. It keeps an order of the character's own (KaMagicIndex, and one like
// it for abilities: their ids as the menus' Rearrange left them, then how many; saved with the character's settings). A
// list being made walks that order and writes a row for each one of the category: 8 bytes, the first four its place in the
// order, not its id. Everything after goes by the row's place: its drawing, its choosing, Rearrange. Then the making tells
// the list how many rows there are, and puts the cursor on the row of the one chosen last.
//
// So the rows are put in the addon's order between the two: only the list on screen changes, the character's own order is
// as it was. (spelllist.cpp's spells.autosort sorts that order itself.) A row moved by Rearrange while an addon's order is
// in force moves in the character's order, and shows there once the addon lets go.

// KaMenuMagicSel::Create (FUN_1022aa60, spelllist.cpp's): sub esp,28h ... mov ecx,[<the order>]; push ebp; push esi; call.
// Only as far as that call: spelllist.cpp points it at its own.
constexpr char kMagicMake[] = "83 EC 28 53 57 8B F9 89 7C 24 1C C7 47 6C 00 00 00 00 8B 1D ?? ?? ?? ?? 85 DB 89 5C 24 24 0F 84 "
                              "?? ?? ?? ?? 8B 0D ?? ?? ?? ?? 55 56 E8";
// The abilities' (FUN_10222580): sub esp,1Ch; push ebp; push edi; mov edi,ecx; xor ebp,ebp; mov [edi+68h],ebp ... the same
constexpr char kAbilityMake[] = "83 EC 1C 55 57 8B F9 33 ED 89 6F 68 A1 ?? ?? ?? ?? 3B C5 89 44 24 18 0F 84 ?? ?? ?? ?? 8B 0D "
                                "?? ?? ?? ?? 53 56 E8";
// In them: the list's setting up given how many there are (mov <reg>,[eax+<the count>])
constexpr char kMagicCount[] = "6A 0C 6A 00 8B CF 8B A8 ?? ?? ?? ?? 55 68";
constexpr char kAbilityCount[] = "6A 0C 55 8B CF 8B B0 ?? ?? ?? ?? 56 68";
// ... the walk's start (mov dword ptr [esp+..],<the first id>)
constexpr char kMagicIds[] = "C7 44 24 1C ?? ?? ?? ?? EB 04 8B 5C 24 2C";
constexpr char kAbilityIds[] = "C7 44 24 14 ?? ?? ?? ?? 8B 15 ?? ?? ?? ?? 8B 44 24 14";
constexpr std::ptrdiff_t kIdsAt = 4;
// ... and its end: push 0; push <rows>; mov ecx,edi; call (how many rows: FUN_10220140, ret 8); ...; cmp <row>,-1; je;
// push <row>; mov ecx,edi; call (the cursor: FUN_10220250, ret 4)
constexpr char kMagicEnd[] = "6A 00 52 8B CF E8 ?? ?? ?? ?? BB 01 00 00 00 83 FE FF 89 5F 58 74 08 56 8B CF E8";
constexpr char kAbilityEnd[] = "6A 00 55 8B CF E8 ?? ?? ?? ?? 8B 44 24 1C C7 47 58 01 00 00 00 83 F8 FF 74 08 50 8B CF E8";
constexpr std::ptrdiff_t kRowsCall = 5;
constexpr std::size_t kMakeLength = 0x260;

// The list: its window +8 (0 while it's closed), its rows +20h, the cursor's +30h, how many +40h, the room for them +44h
constexpr std::ptrdiff_t kWindowAt = 8, kRowsAt = 0x20, kCursorAt = 0x30, kCountAt = 0x40, kRoomAt = 0x44;
constexpr int kMostIds = 0x1000; // the most an order holds (CatsEyeXI's cexislots.dll's; the game's own is 1024)

struct Row {
    std::uint32_t place = 0; // in the character's order
    std::uint32_t more = 0;  // cppcheck-suppress unusedStructMember ; the game's own, moved with its row
};

using SetRows = void(__fastcall*)(char* list, void* edx, int rows, int zero);
using SetRow = void(__fastcall*)(char* list, void* edx, int row);

// One of the two kinds of list
struct Kind {
    sortorder::List list_id = sortorder::List::magic;
    const wchar_t* name = nullptr;
    const char *make = nullptr, *count = nullptr, *ids = nullptr, *end = nullptr;
    std::ptrdiff_t index_at = 0, count_at = 0, cursor_call = 0; // in their patterns
    void (*point_calls)(std::uintptr_t end) = nullptr;
    bool tried = false;
    char** index = nullptr;             // the global holding the character's order
    std::uintptr_t count_operand = 0;   // the code saying where in it the count is
    std::uintptr_t ids_operand = 0;     // ... and the ids (read each time: cexislots.dll rewrites them, spelllist.cpp's notes)
    SetRows set_rows = nullptr;         // the game's
    SetRow set_row = nullptr;
    std::vector<int> now_at;            // the list being made: where each row went
    char* list = nullptr;               // the one made last, and the character's order then: the game frees the two together,
    const char* made_with = nullptr;    // and clears the global, so the list is there while that holds the same
};

template <typename T> T read(const void* at)
{
    T value{};
    std::memcpy(&value, at, sizeof value);
    return value;
}

// The rows put in the addon's order: by rank, what has none last, the rest of the way by their places, as the game has them
// (all of them, with no order in force)
void sort_rows(Kind& kind, const char* list, int rows)
{
    kind.now_at.clear();
    const sortorder::Order* order = sortorder::order(kind.list_id);
    const char* index = *kind.index;
    auto* first = read<Row*>(list + kRowsAt);
    if (index == nullptr || first == nullptr || rows < 2 || rows > read<int>(list + kRoomAt))
        return;
    const auto ids_at = read<std::int32_t>(reinterpret_cast<const void*>(kind.ids_operand));
    const auto count = read<int>(index + read<std::int32_t>(reinterpret_cast<const void*>(kind.count_operand)));
    if (count < rows || count > kMostIds)
        return;
    struct Ranked {
        int rank = 0, was = 0;
        Row row;
    };
    std::vector<Ranked> sorted;
    sorted.reserve(static_cast<std::size_t>(rows));
    for (int i = 0; i < rows; ++i) {
        if (first[i].place >= static_cast<std::uint32_t>(count))
            return; // not a place in the order: not the rows VanaCore knows
        const auto id = read<std::uint16_t>(index + ids_at + 2 * static_cast<std::ptrdiff_t>(first[i].place));
        const int rank = order != nullptr ? order->ranks[id] : 0;
        sorted.push_back({rank != 0 ? rank : static_cast<int>(sortorder::kIds), i, first[i]});
    }
    std::stable_sort(sorted.begin(), sorted.end(),
                     [](const Ranked& a, const Ranked& b) { return a.rank != b.rank ? a.rank < b.rank : a.row.place < b.row.place; });
    kind.now_at.resize(static_cast<std::size_t>(rows));
    for (int i = 0; i < rows; ++i) {
        const Ranked& one = sorted[static_cast<std::size_t>(i)];
        first[i] = one.row;
        kind.now_at[static_cast<std::size_t>(one.was)] = i;
    }
}

void hook_magic(std::uintptr_t end);
void hook_abilities(std::uintptr_t end);

Kind g_magic{sortorder::List::magic, L"Magic", kMagicMake, kMagicCount, kMagicIds, kMagicEnd, 0x26, 8, 26, &hook_magic};
Kind g_abilities{sortorder::List::abilities, L"Abilities", kAbilityMake, kAbilityCount, kAbilityIds, kAbilityEnd, 0x1F, 7, 29, &hook_abilities};

// In place of the making's two calls: the rows sorted first, and the cursor put where its row went
template <Kind& kind> void __fastcall rows_hook(char* list, void* edx, int rows, int zero)
{
    kind.list = list;
    kind.made_with = *kind.index;
    kind.now_at.clear();
    if (sortorder::order(kind.list_id) != nullptr)
        sort_rows(kind, list, rows);
    kind.set_rows(list, edx, rows, zero);
}

template <Kind& kind> void __fastcall row_hook(char* list, void* edx, int row)
{
    const bool moved = row >= 0 && row < static_cast<int>(kind.now_at.size());
    kind.set_row(list, edx, moved ? kind.now_at[static_cast<std::size_t>(row)] : row);
}

// The kind's list, if it's open: its rows sorted where they are, and the cursor moved with its row
bool sort_open(Kind& kind)
{
    char* list = kind.list;
    if (list == nullptr || kind.made_with == nullptr || *kind.index != kind.made_with || read<char*>(list + kWindowAt) == nullptr)
        return false;
    sort_rows(kind, list, read<int>(list + kCountAt));
    const int row = read<int>(list + kCursorAt);
    if (row >= 0 && row < static_cast<int>(kind.now_at.size()))
        kind.set_row(list, nullptr, kind.now_at[static_cast<std::size_t>(row)]);
    return true;
}

template <Kind& kind> void point_calls(std::uintptr_t end)
{
    asm_text::branch(end + kRowsCall, 0xE8, reinterpret_cast<std::uintptr_t>(&rows_hook<kind>), 0);
    asm_text::branch(end + static_cast<std::uintptr_t>(kind.cursor_call), 0xE8, reinterpret_cast<std::uintptr_t>(&row_hook<kind>), 0);
}

void hook_magic(std::uintptr_t end) { point_calls<g_magic>(end); }
void hook_abilities(std::uintptr_t end) { point_calls<g_abilities>(end); }

std::uintptr_t call_target(std::uintptr_t call)
{
    return call + 5 + read<std::int32_t>(reinterpret_cast<const void*>(call + 1));
}

void install(Kind& kind)
{
    const HMODULE game = GetModuleHandleW(L"FFXiMain.dll");
    if (game == nullptr)
        return;
    kind.tried = true;
    const std::uintptr_t make = scan::find(game, kind.make);
    const std::uintptr_t count = make != 0 ? scan::find(make, kMakeLength, kind.count) : 0;
    const std::uintptr_t ids = make != 0 ? scan::find(make, kMakeLength, kind.ids) : 0;
    const std::uintptr_t end = make != 0 ? scan::find(make, kMakeLength, kind.end) : 0;
    if (count == 0 || ids == 0 || end == 0) {
        log::write(L"Menu sort: the game's making of the %ls list wasn't found in FFXiMain.dll (%d%d%d%d): it can't be sorted", kind.name,
                   make != 0, count != 0, ids != 0, end != 0);
        return;
    }
    kind.index = reinterpret_cast<char**>(scan::operand(make, kind.index_at));
    kind.count_operand = count + static_cast<std::uintptr_t>(kind.count_at);
    kind.ids_operand = ids + kIdsAt;
    kind.set_rows = reinterpret_cast<SetRows>(call_target(end + kRowsCall));
    kind.set_row = reinterpret_cast<SetRow>(call_target(end + static_cast<std::uintptr_t>(kind.cursor_call)));
    kind.point_calls(end);
    log::write(L"Menu sort: the game's %ls list hooked at +0x%X", kind.name,
               static_cast<unsigned>(end - reinterpret_cast<std::uintptr_t>(game)));
}

} // namespace

void on_frame()
{
    // (both at any list's order: one that's open as its own is first given is known, for sort_now)
    if (sortorder::order(sortorder::List::items) == nullptr && sortorder::order(sortorder::List::magic) == nullptr &&
        sortorder::order(sortorder::List::abilities) == nullptr)
        return;
    for (Kind* kind : {&g_magic, &g_abilities})
        if (!kind->tried)
            install(*kind);
}

bool sort_now()
{
    const bool magic = sort_open(g_magic);
    return sort_open(g_abilities) || magic;
}

} // namespace vanacore::menusort
