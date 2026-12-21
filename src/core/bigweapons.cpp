#include "bigweapons.hpp"
#include "bonescale.hpp"
#include <algorithm>
#include <cstdint>
#include <cstring>

namespace vanacore::bigweapons {
namespace {
using bonescale::Byte;
using bonescale::kMostBones;
using bonescale::Pose;

constexpr float kWeaponScale = 3.0f;

// A weapon's mesh hangs on bones of its own, not on the hand's: the game lays the grip bone over the hand (or the hip, the
// back), and the mesh is modelled round it, the grip at 0,0,0. So a grip bone made bigger where it is leaves the grip in the
// hand. In a player's skeleton (NPCs in players' gear have it too) the attachment table names the grips, 112 to 125; the
// shield's bone and the ranged weapon's aren't in it, so they're here, by the bone count and the hands' bones (126, 127).
struct Skeleton {
    int bones, left, right, shield, ranged;
};
constexpr Skeleton kPlayers[] = {
    {94, 85, 68, 87, 89},  // Hume male
    {97, 52, 67, 54, 78},  // Hume female
    {99, 66, 52, 68, 72},  // Elvaan male
    {99, 93, 79, 94, 26},  // Elvaan female
    {93, 27, 41, 28, 45},  // Tarutaru
    {108, 63, 78, 65, 89}, // Mithra
    {107, 72, 59, 74, 102} // Galka
};
constexpr int kFirstGrip = 112, kLastGrip = 125, kLeftHand = 126, kRightHand = 127;

struct Weapons {
    const Skeleton* player = nullptr;
    bool grip[kMostBones]{};   // a player's skeleton: the weapons' bones
    bool weapon[kMostBones]{}; // a weapon's mesh is on it
    bool body[kMostBones]{};   // so is the body's
    const Byte* shield = nullptr; // the shield's mesh
};

// The attachment table comes after the bones: its count, then 0x1A bytes each, the bone first
int attachment(const Pose& pose, int index)
{
    const Byte* table = pose.skeleton + 0x34 + pose.bones * 0x1e;
    if (index >= *reinterpret_cast<const std::uint16_t*>(table))
        return -1;
    return *reinterpret_cast<const std::uint16_t*>(table + 4 + index * 0x1a);
}

void find_grips(const Pose& pose, Weapons& found)
{
    const int left = attachment(pose, kLeftHand), right = attachment(pose, kRightHand);
    for (const Skeleton& s : kPlayers)
        if (s.bones == pose.bones && s.left == left && s.right == right)
            found.player = &s;
    if (!found.player)
        return;
    found.grip[found.player->shield] = found.grip[found.player->ranged] = true;
    for (int i = kFirstGrip; i <= kLastGrip; ++i)
        if (const int bone = attachment(pose, i); bone > 0 && bone < pose.bones)
            found.grip[bone] = true;
    // and what hangs on them (a bow's string and limbs): a parent comes before its children
    for (int i = 1; i < pose.bones; ++i)
        if (const int parent = pose.parent(i); parent < i && found.grip[parent])
            found.grip[i] = true;
}

// A monster's weapons are the meshes named wep0 (main hand), wep1 (off hand) and wep2 (ranged). From wep3 on they're whatever
// the model needed: shields, but bags and body armour as well.
bool named_weapon(const Byte* mesh)
{
    const char* name = reinterpret_cast<const char*>(mesh + 0x20);
    return std::memcmp(name, "wep", 3) == 0 && name[3] >= '0' && name[3] <= '2';
}

void sort_mesh(const Byte* mesh, const Pose& pose, Weapons& found)
{
    constexpr int kFewBones = 4; // a bow's; a mesh with more bends with the body
    const auto* list = *reinterpret_cast<const std::uint16_t* const*>(mesh + 0x3c);
    const int count = *reinterpret_cast<const std::uint16_t*>(mesh + 0x40);
    if (!list || count > kMostBones)
        return;
    int on_grips = 0;
    for (int i = 0; i < count; ++i)
        on_grips += list[i] < pose.bones && found.grip[list[i]];
    // some of the ranged weapons' lists name a body bone or two that they don't use
    const bool weapon = found.player ? on_grips > 0 && on_grips * 2 >= count : count <= kFewBones && named_weapon(mesh);
    if (!weapon && count <= kFewBones)
        return;
    for (int i = 0; i < count; ++i) {
        const int bone = list[i];
        if (bone >= pose.bones)
            continue;
        if (!weapon)
            found.body[bone] = true;
        else if (!found.player || found.grip[bone])
            found.weapon[bone] = true;
        if (weapon && found.player && bone == found.player->shield)
            found.shield = mesh;
    }
}

// A shield is strapped on: its bone is in the arm, its mesh in front of it. The point of the mesh nearest the bone stays put,
// or the shield would stand off the arm.
void shield_strap(const Byte* mesh, float (&strap)[3])
{
    const Byte* vertices = *reinterpret_cast<const Byte* const*>(mesh + 0x4e);
    const auto* counts = *reinterpret_cast<const std::uint16_t* const*>(mesh + 0x42);
    const int count = vertices && counts ? counts[0] : 0;
    const int size = (mesh[0x32] & 1) != 0 ? 12 : 24; // with no normals, or with
    if (count == 0)
        return;
    float low[3], high[3];
    std::memcpy(low, vertices, sizeof low);
    std::memcpy(high, vertices, sizeof high);
    for (int i = 1; i < count; ++i) {
        float at[3];
        std::memcpy(at, vertices + i * size, sizeof at);
        for (int axis = 0; axis < 3; ++axis) {
            low[axis] = std::min(low[axis], at[axis]);
            high[axis] = std::max(high[axis], at[axis]);
        }
    }
    for (int axis = 0; axis < 3; ++axis)
        strap[axis] = std::max(low[axis], std::min(0.0f, high[axis]));
}

void scale_weapon_bone(const Pose& pose, const Weapons& found, int bone)
{
    int root = bone;
    for (int up = pose.parent(root); up < root && found.weapon[up] && !found.body[up]; up = pose.parent(root))
        root = up;
    float held[3]{}; // in the root bone's own space
    if (found.shield && root == found.player->shield)
        shield_strap(found.shield, held);
    const auto& m = pose.matrices[root];
    float pivot[3];
    for (int axis = 0; axis < 3; ++axis)
        pivot[axis] = held[0] * m[axis] + held[1] * m[4 + axis] + held[2] * m[8 + axis] + m[12 + axis];
    bonescale::scale(pose.matrices[bone], pivot, kWeaponScale);
}
}

void enlarge(Byte* object)
{
    const Pose pose(object);
    if (pose.bones == 0)
        return;
    Weapons found;
    find_grips(pose, found);
    // the model's parts: the next at +4, its mesh's handle at +8
    for (Byte* part = *reinterpret_cast<Byte**>(object + 0x20); part; part = *reinterpret_cast<Byte**>(part + 4)) {
        auto handle = *reinterpret_cast<Byte***>(part + 8);
        if (handle && *handle)
            sort_mesh(*handle, pose, found);
    }
    // the children before the bone they turn round
    for (int i = pose.bones - 1; i > 0; --i)
        if (found.weapon[i] && !found.body[i])
            scale_weapon_bone(pose, found, i);
}
}
