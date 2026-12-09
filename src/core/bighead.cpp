#include "bighead.hpp"
#include "imports.hpp"
#include "log.hpp"
#include "scan.hpp"
#include <cstdint>

namespace vanacore::bighead {
namespace {
using Byte = unsigned char;
using Pose = char(__thiscall*)(Byte*, Byte*, unsigned, unsigned, unsigned, unsigned);
using Bone = int(__thiscall*)(Byte*, int);
Pose original;
Bone bone;
bool enabled, tried;
constexpr float kHeadScale = 2.2f;

// The completed KzObject pose has one row-vector 4x4 matrix per bone. Use
// EID_NECK from this model's attachment table, rather than a race-specific index.
void enlarge(Byte* object, Byte* actor)
{
    auto entity = *reinterpret_cast<Byte**>(actor + 0x70);
    if (!entity || entity[0xee] != 0 || entity[0xef] < 1 || entity[0xef] > 8 ||
        *reinterpret_cast<Byte**>(entity + 0xa0) != actor || *reinterpret_cast<Byte**>(actor + 0x6b8) != object)
        return;
    auto handle = *reinterpret_cast<Byte***>(object + 0xc);
    Byte* sk = handle ? *handle : nullptr;
    auto matrices = *reinterpret_cast<float (**)[16]>(object + 0x14); // skeleton controller (+8), its matrix buffer (+0xc)
    if (!sk || !matrices)
        return;
    const int count = *reinterpret_cast<unsigned short*>(sk + 0x32);
    const int neck = bone(object, 3);
    if (neck <= 0 || neck >= count || count > 256)
        return;
    const float pivot[] = {matrices[neck][12], matrices[neck][13], matrices[neck][14]};
    bool selected[256]{};
    for (int i = neck; i < count; ++i) {
        const int parent = sk[0x34 + i * 0x1e];
        selected[i] = i == neck || (parent < i && selected[parent]);
        if (!selected[i])
            continue;
        for (int axis = 0; axis < 3; ++axis) {
            for (int row = 0; row < 3; ++row)
                matrices[i][row * 4 + axis] *= kHeadScale;
            float& pos = matrices[i][12 + axis];
            pos = pivot[axis] + (pos - pivot[axis]) * kHeadScale;
        }
    }
}

char __fastcall pose(Byte* object, void*, Byte* actor, unsigned a, unsigned b, unsigned c, unsigned d)
{
    const char built = original(object, actor, a, b, c, d);
    if (enabled && built && actor)
        enlarge(object, actor);
    return built;
}
}

void reload(const wchar_t* ini)
{
    enabled = GetPrivateProfileIntW(L"client", L"bighead", 0, ini) != 0;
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
    auto at = scan::find(game, "83 EC 14 53 55 56 8B 74 24 24 89 4C 24 0C 57 8B 06 8B CE FF 90 20 03 00 00");
    auto lookup = scan::find(game, "56 8B 74 24 08 56 83 C1 08 E8 ?? ?? ?? ?? 85 C0 75 04 5E C2 04 00");
    if (at && lookup) {
        bone = reinterpret_cast<Bone>(lookup);
        original = reinterpret_cast<Pose>(imports::detour(reinterpret_cast<void*>(at), 5, reinterpret_cast<void*>(&pose)));
    }
    if (!original)
        log::write(L"Big Head: this client's skeleton pose wasn't found");
}
}
