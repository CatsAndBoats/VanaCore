#pragma once

// Your character walks and runs straight over ground that slopes to one side. The game turns the way you're going a little
// along such a slope every step, so auto-run and forward held drift off their line; here the step keeps its way and only
// climbs or drops with the ground.
namespace vanacore::walkline {

// Once a frame on the game's thread: finds the game's step over the ground the first time (once FFXiMain.dll is unpacked) and
// sends it through ours.
void on_frame();

} // namespace vanacore::walkline
