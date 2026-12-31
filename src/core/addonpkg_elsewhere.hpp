#pragma once
#include <windows.h>

#include <string>

// Another VanaCore for a package to go in: the pencil beside Into, in the window outside the game (addonpkg_win.cpp) and in
// the game's prompt (addonpkg_lua.cpp, addons\vanacore\vana\install.lua).
namespace vanacore::addonpkg {
// Windows' folder dialog, opened at `now`, for a VanaCore to install into: its folder, the one that holds it or one inside it
// can be picked. Its folder; empty when it's cancelled or there's no VanaCore there (a message says so).
std::wstring pick_install(HWND owner, const std::wstring& now);
// The boot script the next game from `install_dir` runs, a file name under scripts\: the one its settings file names
// ([addons] boot=), which is servers\<id>\vanacore.ini when the VanaCore App has a private server picked ([app] server=),
// else boot.txt (addon_boot.h's boot_name, for a VanaCore with no game running)
std::string start_script(const std::wstring& install_dir);
} // namespace vanacore::addonpkg
