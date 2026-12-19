#pragma once

// The game's own falling snow left out ([graphics] weather.snow.force=-1, VanaCam's Falling snow switched off in snow and
// blizzards). VanaCore's is weather.snow's; this is the zone's files'.
namespace vanacore::gamesnow {

// Each frame, on the game's thread: true keeps the game from making any more (what's in the air falls out)
void hide(bool on);

} // namespace vanacore::gamesnow
