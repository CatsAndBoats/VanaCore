#pragma once

// [client] priority=1: the game runs at Windows' "above normal" priority, in front and in the background. The game sets
// its own (FFXiMain.dll's SetPriorityClass import): normal while its window is active, idle while it isn't, so a game
// in the background gets the CPU only when nothing else wants it. Its main loop is one thread, which also makes the
// Direct3D calls; on a busy PC it waits its turn behind other programs even while the CPU as a whole looks idle. With 1
// the game's own changes are answered with above normal; 0 (the default) leaves them as the game makes them. A game
// started higher (high, real time) is left as it is. Set from inside the game's own process: no extra rights needed.
namespace vanacore::priority {

// `ini`: [client] priority read now, and again by reload whenever the settings change. install also hooks the game's
// own changes once FFXiMain.dll loads.
void install(const wchar_t* ini);
void reload(const wchar_t* ini);

} // namespace vanacore::priority
