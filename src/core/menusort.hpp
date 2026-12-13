#pragma once

// vana.sort.magic and vana.sort.abilities (sortorder.hpp): the game's Magic lists (Trusts too, they are spells to it) and
// its Abilities lists (weapon skills, job abilities, pet commands, traits) shown in the order an addon gives.
namespace vanacore::menusort {

// Once a frame on the game's thread: hooks the making of the lists the first time an addon holds an order for any (once
// FFXiMain.dll is unpacked).
void on_frame();

// vana.sort.now: the lists open now put in the order in force (the game's own with none), the cursor staying on what it's
// on. True when one was open.
bool sort_now();

} // namespace vanacore::menusort
