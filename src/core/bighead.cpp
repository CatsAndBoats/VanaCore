#include "bighead.hpp"
#include "bigweapons.hpp"
#include "bonescale.hpp"
#include "imports.hpp"
#include "log.hpp"
#include "scan.hpp"
#include "shieldback.hpp"
#include <cstdint>

namespace vanacore::bighead {
namespace {
using bonescale::Byte;
using BuildPose = char(__thiscall*)(Byte*, Byte*, unsigned, unsigned, unsigned, unsigned);
using Bone = int(__thiscall*)(Byte*, int);
BuildPose original;
Bone bone;
bool enabled, weapons, shields, tried; // [client] bighead, bigweapons, shieldback; the game's code was looked for
constexpr float kHeadScale = 2.2f;

// The completed KzObject pose has one row-vector 4x4 matrix per bone. Use
// EID_NECK from this model's attachment table, rather than a race-specific index.
void enlarge(Byte* object, Byte* actor)
{
    auto entity = *reinterpret_cast<Byte**>(actor + 0x70);
    if (!entity || entity[0xee] != 0 || entity[0xef] < 1 || entity[0xef] > 8 ||
        *reinterpret_cast<Byte**>(entity + 0xa0) != actor || *reinterpret_cast<Byte**>(actor + 0x6b8) != object)
        return;
    const bonescale::Pose pose(object);
    const int neck = bone(object, 3);
    if (neck <= 0 || neck >= pose.bones)
        return;
    const float pivot[] = {pose.matrices[neck][12], pose.matrices[neck][13], pose.matrices[neck][14]};
    bool selected[bonescale::kMostBones]{};
    for (int i = neck; i < pose.bones; ++i) {
        const int parent = pose.parent(i);
        selected[i] = i == neck || (parent < i && selected[parent]);
        if (selected[i])
            bonescale::scale(pose.matrices[i], pivot, kHeadScale);
    }
}

char __fastcall pose(Byte* object, void*, Byte* actor, unsigned a, unsigned b, unsigned c, unsigned d)
{
    const char built = original(object, actor, a, b, c, d);
    if (enabled && built && actor)
        enlarge(object, actor);
    if (shields && built)
        shieldback::carry(object, actor); // first: Big Weapons makes the shield big where it is
    if (weapons && built)
        bigweapons::enlarge(object);
    return built;
}
}

void reload(const wchar_t* ini)
{
    enabled = GetPrivateProfileIntW(L"client", L"bighead", 0, ini) != 0;
    weapons = GetPrivateProfileIntW(L"client", L"bigweapons", 0, ini) != 0;
    shields = GetPrivateProfileIntW(L"client", L"shieldback", 0, ini) != 0;
}

void on_frame(const wchar_t* ini)
{
    static bool initialized = false;
    if (!initialized) {
        reload(ini);
        initialized = true;
    }
    if (original)
        shieldback::on_frame(shields);
    if ((!enabled && !weapons && !shields) || tried)
        return;
    const HMODULE game = GetModuleHandleW(L"FFXiMain.dll");
    if (!game)
        return;
    tried = true;
    auto at = scan::find(game, "83 EC 14 53 55 56 8B 74 24 24 89 4C 24 0C 57 8B 06 8B CE FF 90 20 03 00 00");
    auto lookup = scan::find(game, "56 8B 74 24 08 56 83 C1 08 E8 ?? ?? ?? ?? 85 C0 75 04 5E C2 04 00");
    if (at && lookup) {
        bone = reinterpret_cast<Bone>(lookup);
        original = reinterpret_cast<BuildPose>(imports::detour(reinterpret_cast<void*>(at), 5, reinterpret_cast<void*>(&pose)));
    }
    if (!original)
        log::write(L"Big Head, Big Weapons, Shields on Back: this client's skeleton pose wasn't found");
}
}
