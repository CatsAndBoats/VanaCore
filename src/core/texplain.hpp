#pragma once

// [client] texture.uncompressed (default 0): the game's palette textures are made uncompressed, so zones, gear and NPCs
// load with shorter freezes and their textures are sharper, for more memory. FFXiMain's texture creation sends a palette
// texture that has a palette to its compressed path before it looks at texture_compression, and most of the game's
// textures are palette textures: D3DX then turns each into DXT3 (or DXT1, a 16-bit one) in software, on the game's
// thread, as it loads. With 1 the format that path asks D3DX for is the uncompressed path's (A8R8G8B8, or A1R5G5B5), so
// nothing is encoded. A texture then takes 4 times the memory (2 times, a 16-bit one), in a 32-bit game: while less than
// a fifth of the game's address space is free, textures are made compressed again, until a quarter is. Textures of
// 32x32 and smaller stay compressed at any setting: the item icons and slots, which itemrarity.cpp and itemslot.cpp read
// as DXT blocks. Only textures made after a change are made its way. The game's code is changed the first time the
// setting is 1, and stays so: at 0 the changed code asks for the formats the game's own did.
// A fix of xiperf's (github.com/xirefined/xiperf), found and written up by petreman in VanaCore issue #37.
namespace vanacore::texplain {

// [client] texture.uncompressed read again whenever vanacore.ini changes
void reload(const wchar_t* ini);

// Once a frame on the game's thread, with the settings file: reads [client] texture.uncompressed the first time, changes
// the game's texture creation the first time it's 1, then keeps the formats it asks for as the setting and the free
// address space say.
void on_frame(const wchar_t* ini);

} // namespace vanacore::texplain
