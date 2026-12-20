#pragma once

// The shadows of the models the camera doesn't see: characters, NPCs, monsters and the event's trees just off the view's side or
// behind the camera, whose sun's shadow falls into it. The game draws no model that's off screen, and the sun's shadows are drawn
// from what it drew, so a shadow on the ground in plain view went the frame its model left the picture (issue #100).

namespace vanacore::modelcasters {

// On the game's thread, each frame. Puts its hooks in the first time the characters cast the sun's shadows.
void update();

} // namespace vanacore::modelcasters
