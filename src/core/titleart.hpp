#pragma once

#include <cstdint>

// [client] title.art=1 (the default): the key art on the title screen (CatsEyeXI's: the tiger, the crystal and the name) drawn
// by VanaCore instead of the game, moving: it floats and turns a little with the mouse, the crystal, the cracks in the rock
// and the tiger's eyes glow, the moogle hovers, a shine crosses the letters. The game's picture of it is left out as it's
// drawn, one picture of its window ("menu    titlwin"), and VanaCore's goes in the same place in the same order, so the
// menu, its text and the mouse are as they were. In its own shape: the game stretches it with its 4:3 interface.
// The game's stays wherever VanaCore's can't be drawn, and wherever the title screen's picture isn't the one VanaCore has
// (another season's art, another server's, retail's): the two are compared once (titleart.cpp, same_art).
namespace vanacore::titleart {

// `ini` (the settings file the game reads): [client] title.art.
void reload(const wchar_t* ini);
// Whether the menu picture drawing (itemslot.cpp's hook) is wanted for it.
bool active();
// From that hook, for each quad: true when it was the key art and VanaCore's was drawn in its place.
bool on_quad(const char* quad, int x, int y, float sx, float sy, std::uint32_t colour);
// Once a frame on the game's thread: its pictures let go a few seconds after the title screen is gone.
void on_frame();

} // namespace vanacore::titleart
