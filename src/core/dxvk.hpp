#pragma once

// [graphics] dxvk.fixes (default 1): with renderer=d3d8 ("Original"), the game's Direct3D 8 is whichever d3d8.dll Windows
// finds first, and a player with DXVK's d3d8.dll and d3d9.dll in the game folder runs on DXVK without knowing it. There the
// game waits for the graphics card in four places, and one of them crashes. When the game's device is DXVK's (its code in
// a d3d8.dll, with d3d9.dll and vulkan-1.dll loaded), VanaCore takes those waits out:
//
// 1. The 16x16 visibility read-back (lamps' and effects' glare, characters, doors): the game copies a 16x16 sample to
//    system memory and locks it at once, which waits for everything queued before it. The copy goes to a surface of
//    VanaCore's own, read 3 frames later, and the game is handed that probe's own sample from then. A glare's brightness
//    follows about 4 frames late; a new effect's first answer is "not visible", a new character's or door's "visible".
// 2. The model vertex cache locked with flags 0: locked with DISCARD and filled from the game's own copy instead.
// 3. Texture creation: textures the game lets go of are kept (managed, 32 to 512 a side, at most 48 of a kind and 48 MB,
//    24 MB with [client] texture.uncompressed; none while the address space is over 80% used) and handed back to the
//    game's next request of that kind.
// 4. State blocks: DXVK's keep plain pointers to what they save, so one applied after the game let go of a buffer bound
//    freed memory (a crash in DXVK's SetIndices). Each block holds a reference on what it saves, with the counts the game
//    sees unchanged.
//
// With renderer=d3d9 on DXVK's d3d9.dll (VanaCore's translation, a d3d9.dll in the game folder), 1 and 2 are made the
// same way (the game's code); 3 and 4 are left out (its state blocks are Direct3D 9's, which hold what they save).
// Nothing changes on Windows' own Direct3D 8 or 9, or on VanaCore's own renderers. Read when the game makes its device:
// a change takes effect at the next start. xiperf's fixes (github.com/xirefined/xiperf, MIT), found and written up by
// petreman in VanaCore issue #53.
namespace vanacore::dxvk {

// [client] texture.uncompressed read again whenever vanacore.ini changes (the texture pool's budget)
void reload(const wchar_t* ini);

// The game made its Direct3D 8 device (overlay's CreateDevice hook): when it's DXVK's and [graphics] dxvk.fixes is on,
// the device's state-block and texture hooks go in.
void on_device(void* device, const wchar_t* ini);

// Once a frame on the game's thread (the overlay's Present): the game's code patched the first time (the read-back and
// the vertex cache's lock), the read-back samples of 3 frames ago taken in.
void on_frame();

// The fixes are in (the game's device is DXVK's and the setting on).
bool active();

} // namespace vanacore::dxvk
