#pragma once

namespace vanacore::shutdown {

// The game is closing: every addon's unload event (the last loaded first), then every plugin unloaded, as Ashita and
// Windower do when the game closes - so what they save as they go is saved. Once, at the first of: the game's window
// closing, FFXI's GameStart returning, ExitProcess. `why` says which, in the log. On the game's thread.
void run(const wchar_t* why);

// The same from the crash handler, as FFXI's teardown faults (it does on every /shutdown): on a thread of its own,
// waited for at most `wait_ms`, so a teardown that left a lock held can't keep the game from ending.
void run_bounded(const wchar_t* why, unsigned wait_ms);

// The game ended at once by VanaCore, without the game's own teardown (its window closed where /shutdown can't work): the
// game's own files saved as its logout saves them (gamesave: the macro book and set in use), run_bounded, then the
// process ends with exit code 0. On the game's thread.
[[noreturn]] void end_now(const wchar_t* why, unsigned wait_ms);

// The game's window has closed, so the process is to go: one still here `wait_ms` later (an addon or plugin that doesn't
// come back from its unload, the game's teardown waiting on something) is ended, exit code 0. A process left behind has no
// window, only a row in Task Manager, and holds VanaCore's files, so the launcher can't update them (a player's
// VanaCore.exe, 2026-12-11). A normal close takes about 2 s from here. Once; any thread.
void watch(unsigned wait_ms);

// The game's window is closing: watch(wait_ms), then run. On the game's thread.
void window_closing(unsigned wait_ms);

// VanaCore.exe as the game process, the game closed: what addons, plugins and VanaCore save is saved (run_bounded, where
// the window's closing hadn't), then the process ends here with `code`, not through ExitProcess. ExitProcess ends every
// other thread, then unloads every DLL, and a DLL that waits there on a lock one of those threads held waits for good:
// the same process left behind, past where watch can reach (its thread is one of the ended).
[[noreturn]] void finish(int code);

// ExitProcess, in every module but Windows' own, goes through run first. Call from VanaCoreInstall.
void install();

} // namespace vanacore::shutdown
