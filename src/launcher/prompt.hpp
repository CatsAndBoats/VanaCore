#pragma once

#include <initializer_list>
#include <string>

// Questions for the player in VanaCore.exe's console (a one-time password, xiloader's menus). VanaCore.exe is a windowed
// program: it makes its console when it's first needed, and brings it to the front to ask.
namespace vanacore::prompt {

// True if there's a console the player can type in (not a redirected or missing one)
bool interactive();

// Mouse selection off in VanaCore's console: a click starts a text selection ("Select" in its title), which freezes every
// write to the console until a key is pressed, and VanaCore.exe would then never print or exit
void no_selection();

// VanaCore.exe starts with no console: it makes one (shown, or minimized if it was started minimized) the first time it
// has something for the player (reveal), with what it said before on it. Not when the program starting it gave it its
// standard handles (a pipe, a file): what it says goes there, and it asks nothing. Call it before anything else.
void quiet_start();

// VanaCore.exe as the game's process (its own login): on the console of the VanaCore.exe that started it, when that has one
// (attached=1, or it asked something)
void join_parent_console();

// True after quiet_start(): the console's made when it's needed
bool quiet();

// How the window was asked to start, for a copy of VanaCore.exe started in its place (SW_SHOWNORMAL unless quiet)
int start_show();

// The console made and shown: `as_started` for what's to be watched (attached=1's log, a bootloader's or another program's
// lines: a minimized start's on the taskbar), else in front, for a question or an error. Nothing when VanaCore wasn't
// quiet, or once it's shown.
void reveal(bool as_started = false);

// While one lives, the console takes typing and mouse selection (main.cpp turns selection off for the game's sake: a
// click would freeze the console's output), and the window is brought to the front
class Session {
public:
    Session();
    ~Session();
    Session(const Session&) = delete;
    Session& operator=(const Session&) = delete;

private:
    unsigned long mode_ = 0;
    bool restore_ = false;
};

// Asks `question` and reads the line typed (`hidden`: not shown as it's typed, for a password); false if nothing can be
// read (no console, or it was closed). The answer has no line end.
bool line(const std::wstring& question, std::wstring& answer, bool hidden = false);

// A yes or no question; Enter alone is `fallback`. False when the console can't be read.
bool yes(const std::wstring& question, bool fallback);

// A numbered menu under `title`; the number picked (1 on), or 0 if nothing can be read
int pick(const std::wstring& title, std::initializer_list<const wchar_t*> options);

// The same password asked twice (`what`: "Password", "New password") until both match; false if nothing can be read
bool new_password(const std::wstring& what, std::wstring& password);

} // namespace vanacore::prompt
