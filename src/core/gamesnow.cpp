#include "gamesnow.hpp"

#include <windows.h>

#include <cstddef>
#include <cstdint>

#include "imports.hpp"
#include "log.hpp"
#include "scan.hpp"

namespace vanacore::gamesnow {
namespace {

// The zone's files have the snow as effects in their weather's folder (weat > snow, bliz): some 20 generators, each throwing
// copies of one model, hit3 (the flakes) or, in a blizzard, smok (the snow blown along); every zone with snow in it has those
// two (read over all zones' files, 2026-12-18). The clouds and the sun in those folders are generators too, of other models.
// The model isn't the snow's alone (a dust storm's is hit3), so the folder is asked as well.
//
// A generator's turn each frame (FUN_10049500, thiscall; XIClient's CYyGenerator::Idle) does nothing for one switched off
// (byte +0xDC, bit 0) and answers 0. Ours answers the same for the snow's:
//   sub esp,4Ch; push ebx; push ebp; push esi; mov esi,ecx; push edi; mov byte [esp+13h],0; test byte [esi+0DCh],1
constexpr char kIdle[] = "83 EC 4C 53 55 56 8B F1 57 C6 44 24 13 00 F6 86 DC 00 00 00 01";
constexpr std::size_t kIdlePrologue = 5; // sub; push; push
// A resource's id and its folder (a pointer to the folder's pointer); a generator's script that makes a copy, and the model in it
constexpr std::uintptr_t kId = 0x20, kFolder = 0x28, kMake = 0xE4, kMakeModel = 0x0C;

constexpr std::uint32_t id(const char (&s)[5])
{
    return static_cast<std::uint32_t>(s[0]) | static_cast<std::uint32_t>(s[1]) << 8 | static_cast<std::uint32_t>(s[2]) << 16 |
           static_cast<std::uint32_t>(s[3]) << 24;
}

// The game's thiscall, called as a fastcall (edx unused)
using IdleFunction = std::uint32_t(__fastcall*)(std::uintptr_t generator, void* edx, std::uintptr_t element);
IdleFunction g_idle = nullptr; // the game's, through the detour's trampoline
bool g_searched = false;
bool g_hide = false;

bool snow(std::uintptr_t generator)
{
    if (generator == 0)
        return false;
    const auto make = *reinterpret_cast<const std::uintptr_t*>(generator + kMake);
    const auto folder_at = *reinterpret_cast<const std::uintptr_t*>(generator + kFolder);
    if (make == 0 || folder_at == 0)
        return false;
    const auto model = *reinterpret_cast<const std::uint32_t*>(make + kMakeModel);
    if (model != id("hit3") && model != id("smok"))
        return false;
    const auto folder = *reinterpret_cast<const std::uintptr_t*>(folder_at);
    if (folder == 0)
        return false;
    const auto name = *reinterpret_cast<const std::uint32_t*>(folder + kId);
    return name == id("snow") || name == id("bliz");
}

std::uint32_t __fastcall idle(std::uintptr_t generator, void* edx, std::uintptr_t element)
{
    return g_hide && snow(generator) ? 0 : g_idle(generator, edx, element);
}

} // namespace

void hide(bool on)
{
    if (on != g_hide)
        log::write(on ? L"Graphics: the game's own falling snow is left out ([graphics] weather.snow.force=-1)"
                      : L"Graphics: the game's own falling snow is back ([graphics] weather.snow.force)");
    g_hide = on;
    if (!on || g_searched)
        return;
    const HMODULE game = GetModuleHandleW(L"FFXiMain.dll");
    if (game == nullptr)
        return; // (asked again next frame)
    g_searched = true;
    const std::uintptr_t at = scan::find(game, kIdle);
    if (at == 0 || !imports::detour(reinterpret_cast<IdleFunction>(at), kIdlePrologue, &idle, g_idle))
        log::write(L"Graphics: couldn't find where the game makes its effects; its own snow stays ([graphics] weather.snow.force)");
}

} // namespace vanacore::gamesnow
