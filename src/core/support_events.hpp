#pragma once

#include <string>

// The support files' windows-events.txt (support.hpp): what Windows' own logs say of the last 7 days that can explain a
// crash, a freeze or a log that just stops: power losses and blue screens, starts, shutdowns and sleep, the graphics driver
// resetting, hardware and disk errors, heat, and the crashes of the game and VanaCore's programs. Read from the System and
// Application logs, which needs no administrator rights. Any thread.
namespace vanacore::support {

// The file's text (UTF-8), a line an event, newest first; what couldn't be read is said in it. Each line is made here from
// the few fields it needs, never Windows' own message: those have the user's and the PC's names, folders and other programs.
// Back within 5 seconds, with what was found by then, however slow Windows is.
std::string windows_events();

} // namespace vanacore::support
