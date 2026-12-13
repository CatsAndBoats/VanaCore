#include "createload.hpp"

#include <windows.h>

#include <cstddef>
#include <cstdint>
#include <cstring>

#include "imports.hpp"
#include "log.hpp"
#include "scan.hpp"

namespace vanacore::createload {
namespace {

// The loading thread's callback for a file's memory (four alike, FUN_10252540 in retail's 2026-12 build): zone 1 not empty?
// Sleep(2), look again, and still not: no memory, so the loading thread asks again. Else zone 1 set, allocate, zone 0 set:
// cmp edx,eax; je +32h; push 2; call [Sleep]; lea eax,[esp+0Ch]; push 0; lea ecx,[esp+0Ch]; push eax; push ecx; push 0;
// push 0; push 1; call <zone's limits>
constexpr char kLoad[] = "3B D0 74 32 6A 02 FF 15 ?? ?? ?? ?? 8D 44 24 0C 6A 00 8D 4C 24 0C 50 51 6A 00 6A 00 6A 01 E8";
constexpr std::ptrdiff_t kSetZoneCall = 0x38; // where the je goes: push 1; call <set zone>

// set zone (zone): mov eax,[esp+4]; mov [zone],eax; ret
constexpr char kSetZone[] = "8B 44 24 04 A3 ?? ?? ?? ?? C3";
constexpr std::size_t kSetZonePrologue = 9;
// allocate (count, size, file, line): push ebx; push ebp; mov ebp,[esp+10h]; push esi; push edi; mov edi,[esp+14h];
// mov ebx,edi; imul ebx,ebp; mov esi,ebx; and esi,-10h; cmp esi,ebx; je; add esi,10h; test ebx,ebx
constexpr char kAllocate[] = "53 55 8B 6C 24 10 56 57 8B 7C 24 14 8B DF 0F AF DD 8B F3 83 E6 F0 3B F3 74 03 83 C6 10 85 DB";
constexpr std::size_t kAllocatePrologue = 6;
// resize (memory, size, file, line): push ecx; push ebx; push ebp; push esi; mov esi,[esp+14h]; test esi,esi; push edi;
// jne; pops; add esp,4; mov dword ptr [esp+4],1; jmp <allocate>
constexpr char kResize[] = "51 53 55 56 8B 74 24 14 85 F6 57 75 14 5F 5E 5D 5B 83 C4 04 C7 44 24 04 01 00 00 00 E9";
constexpr std::size_t kResizePrologue = 8;
// free (memory, file, line): mov edx,[esp+4]; push esi; test edx,edx; jne; mov eax,[esp+10h]; mov ecx,[esp+0Ch]; push eax;
// push ecx; push <message>; call
constexpr char kFree[] = "8B 54 24 04 56 85 D2 75 1B 8B 44 24 10 8B 4C 24 0C 50 51 68 ?? ?? ?? ?? E8";
constexpr std::size_t kFreePrologue = 5;

using SetZone = void(__cdecl*)(int zone);
using Allocate = void*(__cdecl*)(int count, int size, const char* file, int line);
using Resize = void*(__cdecl*)(void* memory, int size, const char* file, int line);
using Free = void*(__cdecl*)(void* memory, const char* file, int line);

bool g_tried = false;
SetZone g_set_zone = nullptr;
Allocate g_allocate = nullptr;
Resize g_resize = nullptr;
Free g_free = nullptr;

CRITICAL_SECTION g_lock;
bool g_scratch = false; // under g_lock: the thread that has it set a zone other than 0, and keeps the lock until it's back

struct Locked {
    Locked() { EnterCriticalSection(&g_lock); }
    ~Locked() { LeaveCriticalSection(&g_lock); }
    Locked(const Locked&) = delete;
    Locked& operator=(const Locked&) = delete;
};

void __cdecl set_zone_hook(int zone)
{
    const Locked locked;
    g_set_zone(zone);
    const bool scratch = zone != 0;
    if (scratch == g_scratch)
        return;
    g_scratch = scratch;
    if (scratch)
        EnterCriticalSection(&g_lock); // left as this thread sets zone 0
    else
        LeaveCriticalSection(&g_lock);
}

void* __cdecl allocate_hook(int count, int size, const char* file, int line)
{
    const Locked locked;
    return g_allocate(count, size, file, line);
}

void* __cdecl resize_hook(void* memory, int size, const char* file, int line)
{
    const Locked locked;
    return g_resize(memory, size, file, line);
}

void* __cdecl free_hook(void* memory, const char* file, int line)
{
    const Locked locked;
    return g_free(memory, file, line);
}

// The function that sets the zone, from the loading thread's call of it, or 0
std::uintptr_t find_set_zone(HMODULE game)
{
    const std::uintptr_t load = scan::find(game, kLoad);
    if (load == 0 || *reinterpret_cast<const std::uint8_t*>(load + kSetZoneCall) != 0xE8)
        return 0;
    std::int32_t rel = 0;
    std::memcpy(&rel, reinterpret_cast<const void*>(load + kSetZoneCall + 1), sizeof rel);
    const std::uintptr_t target = load + kSetZoneCall + 5 + rel;
    return scan::find(target, sizeof kSetZone / 3, kSetZone) == target ? target : 0;
}

void install(HMODULE game)
{
    const std::uintptr_t set_zone = find_set_zone(game);
    const std::uintptr_t allocate = scan::find(game, kAllocate);
    const std::uintptr_t resize = scan::find(game, kResize);
    const std::uintptr_t free = scan::find(game, kFree);
    if (set_zone == 0 || allocate == 0 || resize == 0 || free == 0) {
        log::write(L"Character creation: its file loading isn't as VanaCore knows it in FFXiMain.dll: left as it is");
        return;
    }
    InitializeCriticalSection(&g_lock);
    // Each hook is sound without the others: a lock round one function
    const bool hooked =
        imports::detour(reinterpret_cast<Allocate>(allocate), kAllocatePrologue, &allocate_hook, g_allocate) &&
        imports::detour(reinterpret_cast<Resize>(resize), kResizePrologue, &resize_hook, g_resize) &&
        imports::detour(reinterpret_cast<Free>(free), kFreePrologue, &free_hook, g_free) &&
        imports::detour(reinterpret_cast<SetZone>(set_zone), kSetZonePrologue, &set_zone_hook, g_set_zone);
    const auto base = reinterpret_cast<std::uintptr_t>(game);
    if (hooked)
        log::write(L"Character creation: the memory its files load into is kept to the loading thread (zone +0x%X, "
                   L"allocate +0x%X)",
                   static_cast<unsigned>(set_zone - base), static_cast<unsigned>(allocate - base));
    else
        log::write(L"Character creation: its file loading couldn't be hooked");
}

} // namespace

void on_frame()
{
    if (g_tried)
        return;
    const HMODULE game = GetModuleHandleW(L"FFXiMain.dll");
    if (game == nullptr)
        return;
    g_tried = true;
    install(game);
}

} // namespace vanacore::createload
