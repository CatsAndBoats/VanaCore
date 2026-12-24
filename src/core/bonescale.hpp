#pragma once

#include <cstdint>

// A character's posed skeleton (the game's KzObject): what Big Head and Big Weapons scale, and Shields on Back moves
namespace vanacore::bonescale {

using Byte = unsigned char;
using Matrix = float[16]; // row vectors: the axes in the first three rows, where the bone is in the last

constexpr int kMostBones = 256;

struct Pose {
    Byte* skeleton = nullptr; // the bones: 0x1E bytes each from +0x34, the parent's index first
    Matrix* matrices = nullptr;
    int bones = 0;

    explicit Pose(Byte* object)
    {
        auto handle = *reinterpret_cast<Byte***>(object + 0xc);
        skeleton = handle ? *handle : nullptr;
        matrices = *reinterpret_cast<Matrix**>(object + 0x14); // skeleton controller (+8), its matrix buffer (+0xc)
        if (skeleton && matrices)
            bones = *reinterpret_cast<std::uint16_t*>(skeleton + 0x32);
        if (bones > kMostBones)
            bones = 0;
    }

    int parent(int bone) const { return skeleton[0x34 + bone * 0x1e]; }
};

// The attachment table comes after the bones: its count, then 0x1A bytes each, the bone first
inline int attachment(const Pose& pose, int index)
{
    const Byte* table = pose.skeleton + 0x34 + pose.bones * 0x1e;
    if (index >= *reinterpret_cast<const std::uint16_t*>(table))
        return -1;
    return *reinterpret_cast<const std::uint16_t*>(table + 4 + index * 0x1a);
}
constexpr int kNeck = 3, kLeftHand = 126, kRightHand = 127;

// The players' skeletons (NPCs in players' gear have them too), known by the bone count and the hands' bones, with what the
// attachment table leaves out: the shield's bone, the ranged weapon's, and how big the race's motions make its shield
struct Player {
    int bones, left, right, shield, ranged;
    float shield_size;
};
inline constexpr Player kPlayers[] = {
    {94, 85, 68, 87, 89, 1.0f},    // Hume male
    {97, 52, 67, 54, 78, 0.81f},   // Hume female
    {99, 66, 52, 68, 72, 1.15f},   // Elvaan male
    {99, 93, 79, 94, 26, 1.0f},    // Elvaan female
    {93, 27, 41, 28, 45, 0.6f},    // Tarutaru
    {108, 63, 78, 65, 89, 0.81f},  // Mithra
    {107, 72, 59, 74, 102, 1.35f}, // Galka
};

inline const Player* player(const Pose& pose)
{
    const int left = attachment(pose, kLeftHand), right = attachment(pose, kRightHand);
    for (const Player& p : kPlayers)
        if (p.bones == pose.bones && p.left == left && p.right == right)
            return &p;
    return nullptr;
}

// Makes a bone `scale` times as big, `pivot` staying where it is
inline void scale(Matrix& bone, const float (&pivot)[3], float scale)
{
    for (int axis = 0; axis < 3; ++axis) {
        for (int row = 0; row < 3; ++row)
            bone[row * 4 + axis] *= scale;
        bone[12 + axis] = pivot[axis] + (bone[12 + axis] - pivot[axis]) * scale;
    }
}

}
