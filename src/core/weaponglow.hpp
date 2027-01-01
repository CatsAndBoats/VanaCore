#pragma once

#include <cstdint>
#include <string>

struct lua_State;

// A glow in an addon's colours on a character's weapons and armour (vana.world.glow, docs\addons\18-widgets.md). The game draws
// each piece a character wears with a function of its own, given the piece's mesh, whose name or directory says which piece it is
// (weaponparts.hpp's slots): the draws made in it are told to the renderer as glowing (vanacore_gfx_weapon_glow, src\gfx\d3d8_weapon_glow.h). Direct3D 12 and
// 11; only this player's game shows it. Light sabers and weapon trails (weaponfx.cpp) go by the same hook. Nothing is hooked until one is first asked for. Only used from the game's thread.
//
// VanaCore's own (/vana > Mods > ???), an orange on the main, sub and ranged weapons, where no addon has that weapon glowing:
//   [client] weaponglow=0         1: on the player's own character's, and its look alone:
//   [client] weaponglow.color=    #RRGGBB in the orange's place
//   [client] weaponglow.match=0   1: each part of the weapon in its texture's own colour instead
//   [client] weaponglow.strength=1, weaponglow.size=1   how strong and how far it reaches, times the usual (0 to 2.5, 0.25 to 3)
//   [client] weaponglow.party=0   1: on the other members' of the player's party, trusts too
namespace vanacore::weaponglow {

// vana.world.glow(index, options) -> whether that character is there; no options takes this addon's glow off it, and no index
// takes off all of this addon's
int lua_glow(lua_State* L);
// `owner`'s glows gone (the addon unloaded)
void release(const std::string& owner);

// The settings read again
void reload(const wchar_t* ini);
// Any glow asked for: modelcasters.cpp then says whose model is being drawn
bool any();
// Whether the game's draws of a character's pieces are heard of (portrait.cpp)
bool hooked();
// The model about to be drawn is this entity's (its target index and server id), and 0, 0 after it
void drawing(unsigned index, std::uint32_t id);
// Each frame: the glows of the characters that have gone (or whose index is another's now) are dropped, and VanaCore's own put on
// whoever is in the party now
void on_frame(const wchar_t* ini);

} // namespace vanacore::weaponglow
