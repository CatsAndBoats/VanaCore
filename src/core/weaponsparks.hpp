#pragma once

#include "weaponparts.hpp"

// Sparks where a character's blow lands (vana.world.sparks, docs\addons\18-widgets.md). The server says a blow has hit before its
// swing is seen, so each burst waits for the blade: it flies as the blade comes nearest the target, or once its wait is over when
// no blade is seen to (a shot, a kick, a blade out of view). The sparks fall, and bounce off the ground the target stands on.
// Only used from the game's thread.
namespace vanacore::weaponsparks {

// vana.world.sparks(target, options) -> whether the target is there
int lua_sparks(lua_State* L);
// Any burst waiting or sparks flying
bool any();
// Whether a burst waits for this character's blade, by its target index
bool waiting(unsigned index);
// Where the blade in that hand (weaponparts::kMain, kSub) is this frame, and how fast its tip goes, yalms a second
void blade(unsigned index, int slot, const weaponparts::Vec& tip, const weaponparts::Vec& velocity, double now);
// Once a frame, as its first model is drawn: the sparks moved on and given to the renderer
void draw(double now);
void clear();

} // namespace vanacore::weaponsparks
