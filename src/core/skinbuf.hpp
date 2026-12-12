#pragma once

// [client] cpu.skin (default 1): with renderer=d3d8 or d3d9, characters' vertices are moved by their bones in ordinary
// memory and copied into the game's vertex buffers in one go. The game locks a character's two or four vertex buffers and
// its skinning writes each vertex straight into them, 12 bytes to each in two small stores. What Direct3D hands out there
// (Windows' or DXVK's) is usually write-combined memory, where small stores to several places at once are slow: with 100
// characters around it was about a fifth of the game's thread. The skinning, the locks and the unlocks stay the game's, and what
// ends up in the buffers is the same byte for byte. Nothing changes on VanaCore's own renderers (d3d12, d3d11): the memory
// they hand the game at a lock is ordinary already, and the copy would only cost. A fix of xiperf's
// (github.com/xirefined/xiperf, MIT), found and written up by petreman in VanaCore issue #64.
namespace vanacore::skinbuf {

// [client] cpu.skin read again whenever vanacore.ini changes
void reload(const wchar_t* ini);

// Once a frame on the game's thread, with the settings file: reads [client] cpu.skin the first time, and points the game's
// skinning call at VanaCore's the first time it's on with a renderer it's for.
void on_frame(const wchar_t* ini);

} // namespace vanacore::skinbuf
