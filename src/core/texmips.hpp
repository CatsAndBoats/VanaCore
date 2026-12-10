#pragma once

#include <windows.h>

// The game's DXT textures' smaller levels (their mipmaps), made by VanaCore in place of D3DX's software encoder.
//
// A DAT's texture that carries DXT blocks (type 0xA1, "1TXD"/"3TXD") is made a DXT1 or DXT3 texture whose first level is
// the DAT's blocks as they are (D3DX's LoadSurfaceFromMemory copies them: texture packs' hashes are those bytes). Each
// smaller level is then made from the one above it by D3DX's LoadSurfaceFromSurface with its box filter, which decodes
// the level, filters it, and DXT-encodes the result again with its own x87 encoder, on the game's thread, as zones, gear
// and NPCs load (FFXiMain.dll's texture fill, VA 0x1003A708 in the CatsEyeXI build). VanaCore's call there makes the
// same levels: the box filter from the level above as it was before it was encoded (no encoding error carried down),
// and a fast block encoder (principal-axis endpoints, one least-squares step, DXT1's transparency as D3DX has it).
// Anything else that call is given goes on to D3DX as before.

namespace vanacore::texmips {

// FFXiMain.dll has loaded: VanaCore's call in place of D3DX's for its DXT levels
void install(HMODULE game);

} // namespace vanacore::texmips
