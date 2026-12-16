#pragma once

// Portfix (/vana > Mods > Portfix): voetre's portfix (github.com/voetre/portfix, MIT), fixes for graphics the PC port
// draws wrong (black water, summon halos, metal shine, menu button rims, disintegrate, summon lighting, effect depth,
// night lighting, the menus' mouse position in a window), shipped as an Ashita plugin built from vekien/vana-portfix
// (its release check left out, its settings taken from VanaCore): plugins\mods\portfix.dll.
//
// [graphics] portfix (1 by default) loads it at the first frame, before scripts\boot.txt's plugins, each fix as its
// [graphics] portfix.<fix> says; its own /portfix commands still work, and say what they did in the chat log as
// portfix's. A fix VanaCore's own drawing does already stands down while that's on: water while the Water Shader is
// ([graphics] water=1), halos while the trust and avatar glow isn't the game's ([graphics] glow other than 256), shine
// while Shiny gear is ([graphics.effects] gear, Direct3D 12), the first two on Direct3D 12 and 11. The mouse fix is off
// by default: VanaCore answers the game's question about the window's frame itself (window.cpp). While it's on, another
// portfix (an Ashita install's) isn't loaded: /load portfix says why.
namespace vanacore::portfix {

// The settings read again whenever vanacore.ini changes: the fixes set as they say, the plugin loaded if it was off
void reload(const wchar_t* ini);

// Once a frame on the game's thread: at the first, the plugin loaded (with [graphics] portfix on)
void on_frame(const wchar_t* ini);

} // namespace vanacore::portfix
