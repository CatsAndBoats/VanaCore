#pragma once

// After a character is picked, the game's fade to black is left out, so the game logs in to the world 1 to 2 seconds
// sooner. It waits for the screen to be at full colour again, looking once every 60 frames, and the fade made it miss the
// first look (and, if it went on, the next). The wait was found and written up by petreman in VanaCore issue #93.
namespace vanacore::loginfade {

// Once a frame on the game's thread: finds the game's screen fades the first time (FFXiMain.dll unpacked), then, while
// the game goes from the character select to the world, keeps any of them from darkening the screen. Fades at any other
// time (cutscenes, zoning, logging out) are the game's own.
void on_frame();

} // namespace vanacore::loginfade
