#include "crowd.hpp"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>

#include "camera.hpp"
#include "log.hpp"
#include "scan.hpp"
#include "window.hpp"

namespace vanacore::crowd {
namespace {

// The game's crowd system (PS2 client: PutDisplayList; FFXiMain.dll VA 0x10095710). Every frame each character is put
// in one of 1,024 lists by its distance from the player, and the lists are walked nearest first, giving a model
// (ObjectNew) to: the player's pet and a few flagged ones; NPCs and the like (they never count against the limit);
// party members, the target and players right beside you; then whoever is nearest, until the count reaches the limit.
// The rest have their models deleted: in a crowd of 90, forty people aren't there at all. The limit is a variable the
// game only reads (its DISPOBJMAX; the PS2 client lowered it when memory ran short), 50, with 130 in the Mog House:
//
//   mov al,[in the Mog House]; test al,al; jz +6; mov eax,82h; ret; mov eax,[limit]; cmp eax,1; jge +5; mov eax,1; ret
//
// Each model past the party's is about a tenth of a millisecond of a frame, the game's animation of it and its draws
// (Lower Jeuno by the auction house, 2026-12-04: 50 models 19.0 ms, 30 18.0, 15 14.8; 89, everyone there, 21.9).
constexpr char kLimit[] = "A0 ?? ?? ?? ?? 84 C0 74 06 B8 82 00 00 00 C3 A1 ?? ?? ?? ?? 83 F8 01 7D 05 B8 01 00 00 00 C3";
constexpr std::ptrdiff_t kLimitAt = 16;
constexpr int kGame = 50; // the game's own

// Its other limit, on the models drawn in a frame: its Config's number of characters shown (id 3Ch, 25 to 50). Each frame, as
// it sorts them by distance from the camera, it sets the count to 0 and reads the limit (FUN_10082b80); then a model of more
// than one mesh past that many, nearest first, isn't drawn (FUN_100cbb30), an NPC as much as a player, its name left standing
// over nothing. Enough for what the server sends of the 50 yalms round the player, not for a free camera over a whole city's
// recorded NPCs (Northern San d'Oria at Christmas, 2026-12-20: the far trees and guards gone), nor for a crowd over 50:
//
//   push 3Ch; mov [count],0; call <the config's value>; mov esi,[first]; add esp,4; test esi,esi; mov [limit],eax;
//   mov [...],0; je (on the test: the flags are kept)
constexpr char kDraws[] = "6A 3C C7 05 ?? ?? ?? ?? 00 00 00 00 E8 ?? ?? ?? ?? 8B 35 ?? ?? ?? ?? 83 C4 04 85 F6 A3 ?? ?? ?? ?? "
                          "C7 05 ?? ?? ?? ?? 00 00 00 00 0F 84";
constexpr std::ptrdiff_t kDrawnAt = 4, kMostStore = 28, kMostAt = 29; // the count's address; the limit's store (5 bytes), its address
constexpr int kAll = 0x7FFFFFFF;

// crowd.fps: the frames of the last half second, by their middle one (a model loading, a zone line: one long frame says
// nothing). Over the rate's frame time by a twenty-fifth: fewer, by what the overrun is in models. At it or under:
// one more. Between the two nothing moves, so the farthest character isn't shown and hidden by turns.
constexpr int kFewest = 10;
constexpr double kWindow = 0.5;   // seconds
constexpr double kModelMs = 0.12; // a model's part of a frame, for the step down
constexpr int kFrames = 256;

bool g_searched = false;
std::int32_t* g_var = nullptr; // the game's limit
int g_written = kGame;
int g_held = kGame; // crowd.fps: the limit it has come to
LONGLONG g_last = 0, g_window = 0;
double g_ms_per_tick = 0.0;
float g_frames[kFrames];
int g_count = 0;
LONGLONG g_said = 0;
bool g_draws_searched = false;
std::uintptr_t g_draws = 0;           // kDraws' match; 0 not found
bool g_draws_hooked = false;          // ... or tried
std::int32_t* g_most_drawn = nullptr; // the game's limit on the models drawn in a frame
int g_fly_most = 0;                   // ... and the free camera's, an addon's (fly_models()); 0 none

void find()
{
    const HMODULE game = GetModuleHandleW(L"FFXiMain.dll");
    if (game == nullptr)
        return;
    g_searched = true;
    const std::uintptr_t site = scan::find(game, kLimit);
    auto* var = reinterpret_cast<std::int32_t*>(scan::operand(site, kLimitAt));
    MEMORY_BASIC_INFORMATION page{};
    if (var == nullptr || VirtualQuery(var, &page, sizeof(page)) == 0 || page.AllocationBase != static_cast<void*>(game) ||
        (page.Protect & (PAGE_READWRITE | PAGE_WRITECOPY | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY)) == 0) {
        log::write(L"Graphics: couldn't find the game's limit on characters shown at once; it stays the game's own "
                   L"([graphics] crowd)");
        return;
    }
    if (*var != kGame) { // someone else's value there: theirs
        log::write(L"Graphics: the game's limit on characters shown at once is %d, not its own %d: left as it is "
                   L"([graphics] crowd)", static_cast<int>(*var), kGame);
        return;
    }
    g_var = var;
    LARGE_INTEGER frequency;
    QueryPerformanceFrequency(&frequency);
    g_ms_per_tick = 1000.0 / static_cast<double>(frequency.QuadPart);
}

// The limit the game is about to set for this frame, or ours: the free camera's own (none unless an addon set one), whatever
// [graphics] crowd says; none for a crowd over the game's own (the limit on models above has held that already)
int __cdecl most_drawn(int game)
{
    if (camera::fly_on())
        return g_fly_most > 0 ? g_fly_most : kAll;
    return g_written > kGame ? kAll : game;
}

// In place of the game's store of the limit (eax): the registers and flags as they were
__declspec(naked) void most_drawn_entry()
{
    __asm {
        pushfd
        pushad
        push eax
        call most_drawn
        add esp, 4
        mov ecx, g_most_drawn
        mov [ecx], eax
        popad
        popfd
        ret
    }
}

std::uintptr_t find_draws()
{
    const HMODULE game = GetModuleHandleW(L"FFXiMain.dll");
    if (!g_draws_searched && game != nullptr) {
        g_draws_searched = true;
        g_draws = scan::find(game, kDraws);
    }
    return g_draws;
}

void hook_draws()
{
    const std::uintptr_t site = find_draws();
    if (!g_draws_searched)
        return; // FFXiMain.dll isn't there yet
    g_draws_hooked = true;
    const std::uintptr_t at = site + kMostStore;
    DWORD protect = 0;
    if (site == 0 || !VirtualProtect(reinterpret_cast<void*>(at), 5, PAGE_EXECUTE_READWRITE, &protect)) {
        log::write(L"Graphics: couldn't lift the game's limit on models drawn in a frame: the free camera and a crowd over %d "
                   L"show the nearest alone", kGame);
        return;
    }
    g_most_drawn = reinterpret_cast<std::int32_t*>(scan::operand(site, kMostAt));
    std::uint8_t call[5] = {0xE8};
    const auto by = static_cast<std::int32_t>(reinterpret_cast<std::uintptr_t>(&most_drawn_entry) - (at + sizeof call));
    std::memcpy(call + 1, &by, sizeof by);
    std::memcpy(reinterpret_cast<void*>(at), call, sizeof call);
    VirtualProtect(reinterpret_cast<void*>(at), sizeof call, protect, &protect);
    FlushInstructionCache(GetCurrentProcess(), reinterpret_cast<void*>(at), sizeof call);
    log::write(L"Graphics: the game's limit on models drawn in a frame is lifted with the free camera on or [graphics] crowd "
               L"over %d", kGame);
}

// crowd.fps: `limit` or fewer, by the frame times
int held(const Settings& settings, LONGLONG now)
{
    const int most = settings.limit;
    if (settings.fps <= 0) {
        g_count = 0, g_window = 0;
        return g_held = most;
    }
    g_held = std::clamp(g_held, std::min(kFewest, most), most);
    const double ms = g_last != 0 ? static_cast<double>(now - g_last) * g_ms_per_tick : 0.0;
    if (window::in_background() || g_window == 0) { // (the background's frame rate is fps.background's, not the scene's)
        g_count = 0, g_window = now;
        return g_held;
    }
    if (g_count < kFrames)
        g_frames[g_count++] = static_cast<float>(ms);
    if (static_cast<double>(now - g_window) * g_ms_per_tick < kWindow * 1000.0 || g_count < 8)
        return g_held;
    std::nth_element(g_frames, g_frames + g_count / 2, g_frames + g_count);
    const double middle = g_frames[g_count / 2], target = 1000.0 / settings.fps;
    g_count = 0, g_window = now;
    if (middle > target * 1.04)
        g_held -= std::clamp(static_cast<int>(std::ceil((middle - target * 1.02) / kModelMs)), 1, 8);
    else if (middle <= target * 1.005)
        g_held += 1;
    return g_held = std::clamp(g_held, std::min(kFewest, most), most);
}

} // namespace

std::int32_t* models_drawn()
{
    return reinterpret_cast<std::int32_t*>(scan::operand(find_draws(), kDrawnAt));
}

int fly_models(int most)
{
    if (most >= 0 && camera::fly_on())
        g_fly_most = most;
    return g_fly_most;
}

void apply(const Settings& settings)
{
    if (!camera::fly_on())
        g_fly_most = 0;
    if (!g_draws_hooked && (camera::fly_on() || settings.limit > kGame))
        hook_draws();
    if (!g_searched) {
        if (settings.limit == kGame && settings.fps <= 0)
            return; // the game's own: nothing looked for
        find();
    }
    if (g_var == nullptr)
        return;
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    const int limit = held(settings, now.QuadPart);
    g_last = now.QuadPart;
    if (limit == g_written)
        return;
    *g_var = limit;
    // a line when a setting changed it, and one in ten seconds at most while crowd.fps moves it
    const bool by_rate = settings.fps > 0 && limit != settings.limit;
    if (!by_rate || g_said == 0 || static_cast<double>(now.QuadPart - g_said) * g_ms_per_tick > 10000.0) {
        if (by_rate)
            log::write(L"Graphics: at most %d characters shown at once, of %d, to hold %d FPS ([graphics] crowd.fps)", limit,
                       settings.limit, settings.fps);
        else
            log::write(L"Graphics: at most %d characters shown at once%ls ([graphics] crowd)", limit,
                       limit == kGame ? L", the game's own" : L"");
        g_said = by_rate ? now.QuadPart : 0;
    }
    g_written = limit;
}

} // namespace vanacore::crowd
