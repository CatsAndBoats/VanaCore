#pragma once

#include <cstdint>

// A character's posed skeleton (the game's KzObject): what Big Head and Big Weapons scale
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
