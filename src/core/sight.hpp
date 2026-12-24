#pragma once

#include <cstdint>

// Which characters and doors the game's own visibility check finds hidden (behind a wall, on another floor), for what can be
// targeted. With VanaCore's renderer the check is answered "shows" for all of them, as reading it for real waits for the GPU
// (d3d8.c lock_rect), so everything in front of the camera could be targeted through walls. Its real answer comes here a few
// frames later; what's drawn doesn't change.

namespace vanacore::sight {

// On the game's thread, each frame, with VanaCore's renderer on. Puts its hooks in the first time.
void update();

// True when the last check of this actor, a moment ago, found nothing of it to see. One with no answer (not checked, off the
// screen, none back yet) isn't hidden: the game's own marks say so then.
bool hidden(std::uintptr_t actor);

} // namespace vanacore::sight
