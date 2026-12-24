#include "sight.hpp"

#include <windows.h>

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <unordered_map>

#include "../gfx/vanacore_gfx.h"
#include "log.hpp"
#include "scan.hpp"

namespace vanacore::sight {
namespace {

// The check (FUN_1006C090, a thiscall on the actor's probe, 9 arguments): the actor's box on the screen drawn into 16x16 pixels
// where it's nearer than the scene's depth, and those counted, 0 with none. With 0 a character (FUN_100CBB30, every fourth frame)
// or a door (0x100AC3A0, every frame) is marked at actor+0xB2 and not drawn, and the target check (distance.cpp kTargetable)
// refuses what's marked. A box off the screen is 0 with no pixels drawn or read. dxvk.cpp and modelcasters.cpp point the same
// calls at their own: whatever the call goes to when this comes in is called on to.
//   characters: lea ecx,[esi+8F0h]; call; cmp eax,ebp; mov [esi+9F4h],eax
//   doors: lea ecx,[esi+88Ch]; call; test eax,eax; je
constexpr char kCharacterCall[] = "8D 8E F0 08 00 00 E8 ?? ?? ?? ?? 3B C5 89 86 F4 09 00 00";
constexpr char kDoorCall[] = "8D 8E 8C 08 00 00 E8 ?? ?? ?? ?? 85 C0 0F 84";
constexpr std::uintptr_t kCallRel = 7, kCharacterProbe = 0x8F0, kDoorProbe = 0x88C;
constexpr std::uintptr_t kEntity = 0x70, kServerId = 0x78; // the actor's entity, and that one's id

// An answer counts for this many frames: the game checks a character every fourth, and one it has stopped checking (too near the
// camera, or always drawn) shows
constexpr unsigned kFresh = 16;
constexpr unsigned kForget = 600;     // an actor not answered for this long is let go of
constexpr std::size_t kPending = 1024; // checks whose answers may still come

struct CheckArgs { // the check's 9, passed on as they came: by value they lie on the stack as 9 of their own would
    std::uint32_t a[9];
};
using Check = int(__fastcall*)(std::uintptr_t probe, void* edx, CheckArgs args);

struct Asked {
    unsigned ticket = 0;
    std::uintptr_t actor = 0;
    std::uint32_t id = 0;
};
struct Answer {
    std::uint32_t id = 0; // whose: another entity's model may come to lie at the same address
    unsigned ticket = 0;
    unsigned frame = 0;
    bool shows = true;
};

// Only touched on the game's thread.
bool g_searched = false;
Check g_character = nullptr, g_door = nullptr;
unsigned g_frame = 0, g_ticket = 0;
Asked g_asked[kPending];
std::unordered_map<std::uintptr_t, Answer> g_answers;

std::uint32_t owner(std::uintptr_t actor)
{
    const auto entity = *reinterpret_cast<const std::uintptr_t*>(actor + kEntity);
    return entity != 0 ? *reinterpret_cast<const std::uint32_t*>(entity + kServerId) : 0;
}

// The answers back since the last time
void collect()
{
    unsigned told[64];
    for (unsigned n; (n = vanacore_gfx_sight_answers(told, static_cast<unsigned>(std::size(told)))) != 0;)
        for (unsigned i = 0; i < n; ++i) {
            const unsigned ticket = told[i] >> 1;
            Asked& asked = g_asked[ticket % kPending];
            if (asked.ticket != ticket || asked.actor == 0)
                continue;
            g_answers[asked.actor] = {asked.id, ticket, g_frame, (told[i] & 1) != 0};
            asked.actor = 0;
        }
}

int ask(Check check, std::uintptr_t actor, std::uintptr_t probe, void* edx, const CheckArgs& args)
{
    g_ticket = g_ticket % 0x7FFFFFFF + 1;
    vanacore_gfx_sight(g_ticket);
    const int seen = check(probe, edx, args);
    if (vanacore_gfx_sight(0) != 0)
        g_asked[g_ticket % kPending] = {g_ticket, actor, owner(actor)};
    else // off the screen, or the game read the real answer itself ([graphics] probe=gpu): its own mark stands
        g_answers.erase(actor);
    return seen;
}

// cppcheck-suppress passedByValueCallback ; the game passes them on the stack
int __fastcall character(std::uintptr_t probe, void* edx, CheckArgs args)
{
    return ask(g_character, probe - kCharacterProbe, probe, edx, args);
}

// cppcheck-suppress passedByValueCallback ; the game passes them on the stack
int __fastcall door(std::uintptr_t probe, void* edx, CheckArgs args)
{
    return ask(g_door, probe - kDoorProbe, probe, edx, args);
}

bool take_call(HMODULE game, const char* pattern, Check ours, Check& theirs)
{
    const std::uintptr_t call = scan::find(game, pattern);
    if (call == 0)
        return false;
    const std::uintptr_t rel = call + kCallRel, next = rel + 4;
    std::int32_t by = 0;
    std::memcpy(&by, reinterpret_cast<const void*>(rel), 4);
    theirs = reinterpret_cast<Check>(next + by);
    by = static_cast<std::int32_t>(reinterpret_cast<std::uintptr_t>(ours) - next);
    return scan::write_code(rel, &by, 4);
}

void install()
{
    const HMODULE game = GetModuleHandleW(L"FFXiMain.dll");
    if (game == nullptr)
        return;
    g_searched = true;
    const bool characters = take_call(game, kCharacterCall, &character, g_character);
    const bool doors = take_call(game, kDoorCall, &door, g_door);
    if (!characters || !doors)
        log::write(L"Graphics: the game's visibility check of its %ls wasn't found or couldn't be changed: they can be targeted "
                   L"through walls",
                   characters ? L"doors" : doors ? L"characters" : L"characters and doors");
}

} // namespace

void update()
{
    ++g_frame;
    if (!g_searched)
        install();
    collect();
    if (g_frame % 256 != 0)
        return;
    for (auto at = g_answers.begin(); at != g_answers.end();)
        at = g_frame - at->second.frame > kForget ? g_answers.erase(at) : std::next(at);
}

bool hidden(std::uintptr_t actor)
{
    if (actor == 0 || g_answers.empty())
        return false;
    const auto at = g_answers.find(actor);
    return at != g_answers.end() && !at->second.shows && g_frame - at->second.frame <= kFresh && at->second.id == owner(actor);
}

} // namespace vanacore::sight
