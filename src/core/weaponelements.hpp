#pragma once

#include <cstdint>
#include <string>

#include "weaponparts.hpp"

struct lua_State;

// An element on what a character holds or wears (vana.world.element, docs\addons\18-widgets.md): flames up a blade, ice grown on it,
// water dripping off it, all the time and not only in a swing. weaponfx.cpp says which of the game's meshes is about to be drawn; its
// triangles are read as they stand that frame (weaponbody.cpp), so whatever its shape, the element sits on it. What an element is made
// of (weaponmotes.hpp) goes to the renderer as small pictures and beams of light (src\gfx\d3d8_weapon_motes.h). Only this player's
// game shows it. Only used from the game's thread.
namespace vanacore::weaponelements {

// vana.world.element(index, options) -> whether that character is there; no options takes this addon's off it, and no index all of
// this addon's
int lua_element(lua_State* L);
// `owner`'s gone (the addon unloaded)
void release(const std::string& owner);
// Anything asked for
bool any();

// The model about to be drawn is this entity's; then each piece of it that has one (piece(), or rod() where a light saber is drawn in
// its place), and drawn() after it
void drawing(unsigned index, std::uint32_t id);
bool wants(int slot);
void piece(std::uintptr_t mesh, int slot, const float (*matrices)[16]);
void rod(int slot, const weaponparts::Vec& from, const weaponparts::Vec& to, float radius);
void drawn(double now);
// Each frame: those of characters who have gone are dropped
void on_frame(double now);

} // namespace vanacore::weaponelements
