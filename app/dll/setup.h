#pragma once
// A server's own launcher's install, found on this PC from what the server directory says about it (directory.h: Setup), and
// what VanaCore reads in it: its FINAL FANTASY XI and its Pivot overlay. Read only: nothing in the install is changed or copied.

#include <string>

#include "directory.h"

namespace vcapp {

// The first `name` (a file, or a folder with `folder`) under `root`, a level at a time down to `depth` (so a game's folder is
// found before its ROM folders are walked), looking in 4000 folders at most; "" when there's none
std::wstring find_under(const std::wstring& root, const wchar_t* name, int depth, bool folder = false);

namespace setup {

struct Found {
    std::wstring ffxi;       // its FINAL FANTASY XI folder, "" when it wasn't found
    std::wstring pivot_root; // the folder its overlay is in (made by its launcher: it may not be there yet)
    bool overlay = false;    // the overlay is there, with game files in it
};

// What's in `root` (the launcher's game folder, or one around it)
Found look(const directory::Setup& how, const std::wstring& root);
// The same, where the launcher's settings say the game is, else where it usually puts it
Found find(const directory::Setup& how);
// The launcher's .exe: where its installer puts it, else where Windows' list of installed programs has it; "" when it isn't installed
std::wstring launcher(const directory::Setup& how);

} // namespace setup
} // namespace vcapp
