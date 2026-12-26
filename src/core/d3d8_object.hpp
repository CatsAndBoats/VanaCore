#pragma once

#include <windows.h>

namespace vanacore::d3d8 {

// Windows' IDirect3D8 (`real`, whose reference is taken over) in an object of VanaCore's own, for the game to hold: each
// call goes to `real`. Windower's Hook.dll gives the game its own too (Direct3D8Wrapper), and code written for Windower
// counts on it: Sage's d3d8scene.dll looks through the game's objects for a texture of d3d8.dll's, takes the first thing
// whose vtable is in d3d8.dll for one, and calls its slot 3. That's GetDevice of a texture, but RegisterSoftwareDevice of
// d3d8.dll's own IDirect3D8, which runs what it's given as code: the game crashed.
void* wrap_direct3d(void* real);

// A DLL an addon loaded (package.loadlib, ffi.load): while VanaCore's own Direct3D 8 draws the game (renderer=d3d12, d3d11
// or d3d9), its GetModuleHandle("d3d8.dll") finds none. Windows' d3d8.dll is still in the game, but none of the game's
// objects are its. Sage's search (above) never met a texture there, went on through 32 KB of whatever lies past the game's
// renderer every half second for some four minutes, and called the first thing that happened to look like one.
void addon_library(HMODULE module);

} // namespace vanacore::d3d8
