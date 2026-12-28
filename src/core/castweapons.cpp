#include "castweapons.hpp"

#include <windows.h>

#include <atomic>
#include <cstring>

#include "game.hpp"
#include "imports.hpp"
#include "log.hpp"
#include "scan.hpp"

// An effect routine of the game's is a list of steps, and hiding a weapon is one of them (0x75, or 0xA3 to fade it). Every
// spell's chant and release, whatever the race, runs ROM/0/0.DAT's routine hwmg for that; a song runs hwso, or has the steps in
// its own (lc00, ls00 and on). Items and ranged attacks run the same routines, so the player's last action says which it is.
// A step left out leaves the weapon as it was: the game holds a drawn weapon in the hand for as long as they're engaged.
namespace vanacore::castweapons {
namespace {
using Byte = unsigned char;
using Step = int(__thiscall*)(Byte*);
using Caster = Byte*(__thiscall*)(Byte*);

constexpr std::ptrdiff_t kRoutine = 0x80, kStep = 0x88;                // of a running routine: its resource's handle, its next step
constexpr std::ptrdiff_t kName = 0x20;                                 // of a resource
constexpr std::ptrdiff_t kHides = 0x08, kWeapon = 0x0C;                // of the step: 0 shows it; which weapon
constexpr std::ptrdiff_t kEntity = 0x70, kActor = 0xA0, kServerId = 0x78; // an actor's entity; an entity's actor and id
constexpr Byte kHideWeapon = 0x75, kFadeWeapon = 0xA3;
constexpr int kOffHand = 1; // 0 the main hand; from 2 on the ranged weapon and others, hidden outside a cast too

constexpr std::uint16_t kAction = 0x028;
constexpr unsigned kMelee = 1, kCast = 4, kCastBegins = 8; // an action's category

bool enabled, tried; // the setting; the game's code was looked for
Step original;
Caster caster;
std::atomic<bool> casting; // the player's last action, but for melee, was a spell's

template <typename T>
T read(const Byte* at)
{
    T value;
    std::memcpy(&value, at, sizeof value);
    return value;
}

bool casting_routine(const Byte* task)
{
    const auto handle = read<const Byte* const*>(task + kRoutine);
    if (!handle || !*handle)
        return false;
    const char* name = reinterpret_cast<const char*>(*handle + kName);
    return std::memcmp(name, "hwmg", 4) == 0 || std::memcmp(name, "hwso", 4) == 0 || (name[0] == 'l' && (name[1] == 'c' || name[1] == 's') && name[2] >= '0' && name[2] <= '9');
}

bool players_own(Byte* task)
{
    const Byte* actor = caster(task);
    const Byte* entity = actor ? read<const Byte*>(actor + kEntity) : nullptr;
    if (!entity || read<const Byte*>(entity + kActor) != actor)
        return false;
    const std::uint32_t id = game::local_player_id();
    return id != 0 && read<std::uint32_t>(entity + kServerId) == id;
}

bool hides_weapon(const Byte* step)
{
    if (!step || (step[0] != kHideWeapon && step[0] != kFadeWeapon) || read<int>(step + kHides) == 0)
        return false;
    const int weapon = read<std::int16_t>(step + kWeapon);
    return weapon >= 0 && weapon <= kOffHand;
}

int __fastcall run_step(Byte* task, void*)
{
    if (enabled && casting && hides_weapon(read<const Byte*>(task + kStep)) && casting_routine(task) && players_own(task))
        return 0; // (as the game returns once it's hidden: on to the next step)
    return original(task);
}
}

void reload(const wchar_t* ini)
{
    enabled = GetPrivateProfileIntW(L"client", L"castweapons", 0, ini) != 0;
}

void on_frame(const wchar_t* ini)
{
    static bool initialized = false;
    if (!initialized) {
        reload(ini);
        initialized = true;
    }
    if (!enabled || tried)
        return;
    const HMODULE game = GetModuleHandleW(L"FFXiMain.dll");
    if (!game)
        return;
    tried = true;
    const auto at = scan::find(game, "81 EC ?? ?? 00 00 53 55 56 8B F1 57 8B 8E 88 00 00 00 8B 01 25 FF 00 00 00 8D 50 FE");
    // the step 0x75 itself, which begins by asking whose routine it is
    const auto hide = scan::find(game, "8B CE E8 ?? ?? ?? ?? 85 C0 0F 84 ?? ?? ?? ?? 8B CE E8 ?? ?? ?? ?? 8B CE 8B F8 E8 ?? ?? ?? ?? "
                                       "D9 54 24 ?? D8 1D ?? ?? ?? ?? 8B 8E 88 00 00 00 0F BF 59 0C");
    if (at && hide) {
        caster = reinterpret_cast<Caster>(hide + 7 + scan::operand(hide, 3));
        original = reinterpret_cast<Step>(imports::detour(reinterpret_cast<void*>(at), 6, reinterpret_cast<void*>(&run_step)));
    }
    if (!original)
        log::write(L"Weapons while casting: this client's effect routines weren't found");
}

void on_packet(bool incoming, const std::uint8_t* packet, std::size_t length)
{
    // 0x028 is bit-packed from its 5th byte: the actor at bit 40, the category's 4 bits at 82
    if (!incoming || length < 12 || (read<std::uint16_t>(packet) & 0x1FF) != kAction)
        return;
    const unsigned category = packet[10] >> 2 & 0xF;
    if (category == kMelee)
        return;
    const std::uint32_t id = game::local_player_id();
    if (id != 0 && read<std::uint32_t>(packet + 5) == id)
        casting = category == kCast || category == kCastBegins;
}
}
