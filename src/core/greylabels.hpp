#pragma once

// The labels of menu options that can't be chosen ("Use" on an item that can't be used, "Invite" with no one to invite), in
// grey where the game's are a blue (#8282FF). Every menu's: the colour is in the labels' own sprites, so it's changed there,
// once for each time the game loads its menus. No setting.
namespace vanacore::greylabels {

// Once a frame on the game's thread: the labels made grey once the menus are in, and again when they've been loaded again
void on_frame();

// Whether `quad` (a menu picture's: itemslot.cpp's) is a letter of a label made grey. buttons.cpp draws it in that grey
// whatever the labels' colours are ([client] buttons.text, buttons.selected.text, the game's gold under the cursor).
bool grey(const char* quad);

} // namespace vanacore::greylabels
