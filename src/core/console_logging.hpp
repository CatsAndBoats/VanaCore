#pragma once

// The /logs window's (console.cpp) Logging and Package Support Files buttons. Logging opens the switches of /vana > Client >
// Developer > Logging (data.lua's; a switch added there goes here too): the same keys, so each shows what the other set.
// Package Support Files makes support\support-files.zip (support.hpp), as the VanaCore App's does, and shows it in Explorer.
// The game's thread.
namespace vanacore::console::logging {

void install(const wchar_t* install_dir, const wchar_t* settings_ini);
// How wide the two are with `gap` between them, and the two, from the cursor
float buttons_width(float gap);
void buttons(float gap);

} // namespace vanacore::console::logging
