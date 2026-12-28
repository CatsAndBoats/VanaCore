#pragma once

#include <cstdint>

#include "weaponparts.hpp"

// The shapes a light saber can have instead of its plain blade (vana.world.saber's `shape`): an axe, a scythe, a staff and so on, their
// edges made of light, on a metal shaft where such a weapon has one. weaponfx.cpp says where the hand is; what's to be seen goes to the
// renderer as energy blades (src\gfx\d3d8_weapon_blades.h) and the shafts and fittings beside the hilts (d3d8_weapon_hilts.h).
namespace vanacore::weaponshapes {

enum Shape { kPlain, kDagger, kSword, kGreatSword, kAxe, kGreatAxe, kScythe, kPolearm, kKatana, kGreatKatana, kClub, kStaff, kClaws, kShapes };
constexpr const char* kNames[kShapes] = {"default", "dagger", "sword", "greatsword", "axe", "greataxe", "scythe",
                                         "polearm", "katana", "greatkatana", "club", "staff", "claws"};
constexpr float kUsual = 1.1f; // the length asked for at which a shape has the size of the game's own such weapon

struct Frame { // the hand
    weaponparts::Vec grip, along; // where it is, and a yalm of what it holds
    weaponparts::Vec side;        // across that, 1 long: the edge faces across both
};
struct Look {
    weaponparts::Colour colour;
    float length = kUsual, width = 1, strength = 1; // as asked for
    float out = 1;                                  // how much of it is lit, 0 to 1
    float flicker = 1;
    bool metal = true;                              // its shaft and fittings; without them the shaft's of light
};

// How far from the hand such a shape's tip is, and where on the way there its edge starts, as a part of that (under 0: past the hand)
float reach(int shape, float length);
float edge(int shape);
// Whether it's held by a hilt
bool hilted(int shape);
// It, this frame. A slot's element is on it too (weaponelements::rod)
void show(int shape, int slot, const Frame& hand, const Look& look, weaponparts::Beams& beams);

} // namespace vanacore::weaponshapes
