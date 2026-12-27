#pragma once

#include <string>
#include <vector>

// Package Support Files: what support usually asks for, in one zip (the launcher's Package Support Files' VanaCore part, laid
// out the same): logs\ (never the chat logs; the stats .csv/.txt only from the last 3 days; no crash dumps), the boot
// scripts (scripts\*.txt), each settings file with its login lines (user, password) left out and, unless it's switched off,
// what Windows' own logs say of the last days (windows-events.txt, support_events.hpp). The VanaCore App's Logs tab
// (app\dll\home_profiles.cpp) and the game's /logs window (console_logging.cpp) make it. Any thread.
namespace vanacore::support {

// Writes `zip` (any one there before is replaced once this one is whole) from VanaCore's folder `dir` and the settings files
// `settings` (full paths; one that isn't there is passed over), with Windows' events if `events` (up to 5 seconds more). A
// file is read a megabyte at a time: the game is a 32-bit process with little room to spare. False with `error`, in words
// for a player.
bool package(const std::wstring& dir, const std::vector<std::wstring>& settings, bool events, const std::wstring& zip, std::wstring& error);

// The settings files in VanaCore's folder `dir`, full paths: vanacore.ini, every account's and Retail profile's beside it
// (vanacore.<...>.ini) and each private server's (servers\<id>\). Not the example's, nor the /vana window's presets.
std::vector<std::wstring> settings_in(const std::wstring& dir);

// [logging] support.events in the settings file `ini`: Windows' events go in the support files (the App's Settings has the
// switch). On unless it's 0.
bool events_wanted(const std::wstring& ini);

} // namespace vanacore::support
