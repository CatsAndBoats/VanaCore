#pragma once

#include "weaponbody.hpp"
#include "weaponparts.hpp"

// Sparks where a character's blow lands (vana.world.sparks, docs\addons\18-widgets.md). The server says a blow has hit before its
// swing is seen, so each burst waits for the blade: its line is traced, all the way it goes between one frame and the next, against
// every triangle of the target's model, and the sparks fly from where it touches. When it doesn't (a shot, a kick, a swing that goes
// by, a blade out of view), they fly at the moment the motion itself says its blow lands, the one the damage is shown at.
// The sparks fall, and bounce off the ground the target stands on.
// Only used from the game's thread.
namespace vanacore::weaponsparks {

// vana.world.sparks(target, options) -> whether the target is there
int lua_sparks(lua_State* L);
// Any burst waiting or sparks flying
bool any();
// Whether a burst waits for this character's blade, by its target index
bool waiting(unsigned index);
struct Blade { // a weapon in a hand, in the world
    weaponparts::Vec grip, tip;
    double at = 0;
};
// Where the blade in that hand (weaponparts::kMain, kSub) was the last frame and is this one, dt seconds apart
void blade(unsigned index, int slot, const Blade& was, const Blade& is, float dt);
// Whether a blow is on its way to this character or monster; then each mesh of it as it's drawn, with the pose's matrices, and
// standing() once it's all drawn
bool struck(unsigned index);
void flesh(unsigned index, std::uintptr_t mesh, const float (*matrices)[16]);
void standing(unsigned index, double now);
// Once a frame, as its first model is drawn: the sparks moved on and given to the renderer
void draw(double now);
void clear();

} // namespace vanacore::weaponsparks
