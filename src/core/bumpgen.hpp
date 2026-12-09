#pragma once

#include <windows.h>

// The game's normal-map generator for Bump Mapping, done faster. With Bump Mapping on, FFXiMain.dll turns each bump
// texture's 8-bit heights into a normal map as the zone loads (FFXiMain.dll+0x1DEB0 in CatsEyeXI's, +0x1E0A0 in
// retail's), in x87 code that calls the CRT's __ftol three times a texel (each saving and reloading the FPU's control
// word). This does the same sums in SSE single precision, which round as the game's x87 does under Direct3D 8's single
// precision (d3d8.c sets it, as D3D8 does), so the texels come out the same bit for bit.
namespace vanacore::bumpgen {

// Once, on the game's thread, after FFXiMain.dll is unpacked: sends the game's generator here when it's found as
// expected (its start, its two constants 127 and -255, its sum and its return). Left alone otherwise.
void install(HMODULE game);

} // namespace vanacore::bumpgen
