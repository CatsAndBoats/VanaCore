#include "walkline.hpp"

#include <windows.h>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>

#include "log.hpp"
#include "scan.hpp"

namespace vanacore::walkline {
namespace {

// The player's step (CatsEyeXI FUN_100A6040, XiControlActor::StepControl in the PS2 client): the way
// asked for (the keys' by the camera, auto-run's, /follow's) is laid along the ground by crossing it with the ground's normal,
// twice: side = way x normal, way = normal x side, then put back to its length. What comes out is the way less its part along the
// normal, and on ground sloping to one side some of that part is sideways: 2 degrees off on a 15 degree slope crossed at 45, so
// auto-run drifts off its line. The second cross goes through along_ground(), which gives the one way along the ground that's
// straight over the way asked for, seen from above. The game's own code after it normalises that and puts the length back as
// before, so a step is as long as it was.
//   lea ecx,[esp+30h]; push eax; push ecx; call cross; lea edx,[esp+38h]; push edx; call normalise; mov edx,[esi]; add esp,10h;
//   lea eax,[esp+2Ch]; mov ecx,esi; push eax; call [edx+210h] (the normal); push eax; lea eax,[esp+20h]; push eax; call cross;
//   lea ecx,[esp+24h]; push ecx; call normalise
constexpr char kGround[] = "8D 4C 24 30 50 51 E8 ?? ?? ?? ?? 8D 54 24 38 52 E8 ?? ?? ?? ?? 8B 16 83 C4 10 8D 44 24 2C 8B CE 50 "
                           "FF 92 10 02 00 00 50 8D 44 24 20 50 E8 ?? ?? ?? ?? 8D 4C 24 24 51 E8";
constexpr std::ptrdiff_t kFirst = 6, kSecond = 45; // the two calls of cross (the second: +0xA6BD5, retail 2026-12 +0xA62C5)
constexpr float kFlatEnough = 0.3f; // the normal's up and down (of 1) from which the ground is ground: steeper is the game's own

using CrossFn = void(__cdecl*)(float* out, const float* a, const float* b);
CrossFn g_cross = nullptr; // the game's cross product
bool g_searched = false;

std::uintptr_t call_target(std::uintptr_t call)
{
    std::int32_t offset = 0;
    std::memcpy(&offset, reinterpret_cast<const void*>(call + 1), sizeof offset);
    return call + 5 + offset;
}

// normal x side into `way`, which still holds the way asked for (x, up and down, z), one long
void __cdecl along_ground(float* way, const float* normal, const float* side)
{
    const float x = way[0], z = way[2];
    if (!(std::fabs(normal[1]) > kFlatEnough) || !(x * x + z * z > 1e-6f)) {
        g_cross(way, normal, side);
        return;
    }
    way[1] = -(normal[0] * x + normal[2] * z) / normal[1]; // x and z stay: straight on
}

void find()
{
    const HMODULE game = GetModuleHandleW(L"FFXiMain.dll");
    if (game == nullptr)
        return;
    g_searched = true;
    const std::uintptr_t found = scan::find(game, kGround);
    const std::uintptr_t site = found + kSecond;
    if (found == 0 || call_target(found + kFirst) != call_target(site)) {
        log::write(L"Walk: the game's step over the ground wasn't found; running drifts sideways on slopes, as the game has it");
        return;
    }
    g_cross = reinterpret_cast<CrossFn>(call_target(site));
    const auto offset = static_cast<std::int32_t>(reinterpret_cast<std::uintptr_t>(&along_ground) - (site + 5));
    void* const at = reinterpret_cast<void*>(site + 1);
    const unsigned place = static_cast<unsigned>(site - reinterpret_cast<std::uintptr_t>(game));
    DWORD protect = 0;
    if (!VirtualProtect(at, sizeof offset, PAGE_EXECUTE_READWRITE, &protect)) {
        log::write(L"Walk: couldn't change the game's step over the ground at FFXiMain.dll+0x%X", place);
        return;
    }
    std::memcpy(at, &offset, sizeof offset);
    VirtualProtect(at, sizeof offset, protect, &protect);
    FlushInstructionCache(GetCurrentProcess(), at, sizeof offset);
    log::write(L"Walk: running keeps its line on ground that slopes to one side (FFXiMain.dll+0x%X)", place);
}

} // namespace

void on_frame()
{
    if (!g_searched)
        find();
}

} // namespace vanacore::walkline
