#pragma once

// [client] priority=1: the game runs at Windows' "above normal" priority instead of "normal" (0, the default). The
// game's work is mostly one thread, its main loop, which also makes the Direct3D calls; on a busy PC it waits its turn
// behind every other normal program even while the CPU as a whole looks idle. Above normal puts it first. Set from
// inside the game's own process, which needs no extra rights. A game already started higher (high, real time) is left
// as it is; 0 again puts back the class the game had before.
namespace vanacore::priority {

// `ini`: [client] priority read now, and again by reload whenever the settings change.
void install(const wchar_t* ini);
void reload(const wchar_t* ini);

} // namespace vanacore::priority
