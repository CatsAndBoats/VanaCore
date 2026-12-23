#pragma once

#include <string>

// Opening a file, folder or web address in the player's own program for it (an addon's file in the editor, a link in the
// browser), without holding the game up or starting that program from inside the game.
namespace vanacore::shellopen {

// Has Windows open `file` (a path, a program or an http(s) address) with `parameters`. Returns at once: true when it was
// handed over, false for a full path with nothing there. What goes wrong after that is in the log.
bool open(std::wstring file, std::wstring parameters = {});

} // namespace vanacore::shellopen
