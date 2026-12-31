#pragma once

#include <cstdint>
#include <string>

struct lua_State;

// Light sabers in place of a character's weapons (vana.world.saber) and trails of light after them (vana.world.trail;
// docs\addons\18-widgets.md), and the blades the sparks wait for (weaponsparks.cpp). weaponglow.cpp hooks the game's draw of each
// piece a character wears and asks here about the ones held: a weapon's mesh hangs on one bone, whose matrix says where the hand is
// and which way the weapon points. What's to be seen goes to the renderer as beams and trails (src\gfx\d3d8_weapon_fx.h). Only this
// player's game shows it. Only used from the game's thread.
namespace vanacore::weaponparts {
struct Colour;
struct Vec;
}

namespace vanacore::weaponfx {

// vana.world.trail(index, options) and vana.world.saber(index, options) -> whether that character is there; no options takes this
// addon's off it, and no index all of this addon's
int lua_trail(lua_State* L);
int lua_saber(lua_State* L);
// `owner`'s gone (the addon unloaded)
void release(const std::string& owner);

// The game's draw of one mesh (weaponglow.cpp's hook): where its bones' matrices are is read out of it. False when it isn't as known
bool found(std::uintptr_t function);
// Anything asked for here, an element or sparks
bool any();
// The model about to be drawn is this entity's (its target index and server id), and drawn() after it
void drawing(unsigned index, std::uint32_t id);
void drawn();
// A piece held in a hand (weaponparts::kMain, kSub) is about to be drawn: true when it's not to be, a light saber in its place.
// glow: the colour it glows in (r under 0: its textures' own; the renderer has been told already), NULL when it doesn't
bool held(std::uintptr_t mesh, int slot, const weaponparts::Colour* glow);
// Where the part of a held piece about to be drawn from `start` to `finish` is (0 the end by the hand, 1 its tip), in the world. False
// when that isn't known
bool part(std::uintptr_t mesh, int slot, float start, float finish, weaponparts::Vec& from, weaponparts::Vec& to);
// A piece that isn't held is about to be drawn (kSlots: none known): its element's (weaponelements.cpp), and kept for the sparks when a
// blow is on its way to whose it is
void flesh(std::uintptr_t mesh, int slot);
// The finest resolution a light saber asks for (vana.world.glow's), 0 none
int resolution();
// Each frame: those of characters who have gone are dropped
void on_frame();

} // namespace vanacore::weaponfx
