// The DAT mods' switches ([datmods] <id>=1 in a settings file: src\core\pivot_mods.h), for the Settings tab's Disable DAT Mods:
// a mod that crashes the game can keep a player from /vana and VanaStore, where each is switched on and off.
#pragma once

#include <string>
#include <vector>

namespace vcapp::dat_mods {

// Every mod switched on in the settings files `inis` switched off in them, from the game's next start; the mods themselves
// stay. How many there were, or -1: a file couldn't be read or written (the rest are done)
int disable(const std::vector<std::wstring>& inis);

} // namespace vcapp::dat_mods
