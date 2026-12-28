#pragma once

#include <cstdint>
#include <string>

struct lua_State;

// Footprints where a character's feet land (vana.world.footprints, docs\addons\18-widgets.md). Whether a foot is down is read from the
// model itself as the game draws it: the lowest of its sole, against where the character stands, and how fast that goes over the ground.
// So a print is where the foot is and as it points, in a walk, a run, a side step, a dance or a fight. It's cut to the zone's own
// collision, so it lies along slopes and steps. weaponfx.cpp says which of the game's meshes is about to be drawn; what's to be seen goes
// to the renderer as triangles (src\gfx\d3d8_prints.h) and motes. Only this player's game shows it. Only used from the game's thread.
namespace vanacore::footprints {

// vana.world.footprints(index, options) -> whether that character is there; no options takes this addon's off it, and no index all of
// this addon's
int lua_footprints(lua_State* L);
// `owner`'s gone (the addon unloaded)
void release(const std::string& owner);
// Any asked for, or still on the ground
bool any();

// Each frame: the zone the player is in, for its ground (0: none known, a Mog House), and whether the whole of it moves (a ship: no prints)
void ground(int zone, bool moves);
// The model about to be drawn is this entity's; then each mesh of its feet, and drawn() after it
void drawing(unsigned index, std::uint32_t id);
bool wants(int slot);
void feet(std::uintptr_t mesh, const float (*matrices)[16]);
void drawn(double now);
// Once a frame, before any of it is drawn: the prints there are, given to the renderer
void draw();
// Each frame: those of characters who have gone are dropped
void on_frame(double now);

} // namespace vanacore::footprints
