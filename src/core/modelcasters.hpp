#pragma once

// The shadows of the models the camera doesn't see: characters, NPCs, monsters and the event's trees just off the view's side or
// behind the camera, whose sun's shadow falls into it. The game draws no model that's off screen, and the sun's shadows are drawn
// from what it drew, so a shadow on the ground in plain view went the frame its model left the picture (issue #100).
//
// And whose model each draw is of, told to the renderer as the game draws it (vanacore_gfx_set_model): sinking into snow
// ([graphics] snow.sink) lowers the whole of a model by it, a Morbol mount's far tentacles too.

namespace vanacore::modelcasters {

// On the game's thread, each frame. Puts its hooks in the first time the characters cast the sun's shadows, or snow trails are on.
void update();

} // namespace vanacore::modelcasters
