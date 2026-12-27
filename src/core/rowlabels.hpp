#pragma once

// Which label is on each row of the menus that make their rows from a list of the commands that apply now: the Action Menu
// ("menu    playermo") and Monstrosity's ("menu    mp_pmode"). Their layouts have the rows' places, with a label of some
// command on each (playermo's: Chat, Abilities, Magic, Items, Trade, Invite, Treasure, Check, Trust, Request), which the game
// never shows: the menu's handler lists the commands for the target, the party, the zone and what you're doing (on another
// player: Chat, Magic, Abilities, Trust, Items, Trade, Invite, ...), sets the window's count of rows to theirs and draws the
// first one's label on row 1, the next on row 2 ... The cursor and a choice go by those places too, so the layout's labels
// name the wrong rows (reported 2026-12-27: row 5 read "Trade" and opened Items, Trade was 6).
namespace vanacore::rowlabels {

// True when `window` (a window of the menu manager's, its layout's name the 16 characters `name`) is one of them: `shape`
// is then the button's shape drawn on row `row` (1 on), nullptr when no command is there. False for any other window, and
// when the game's code isn't as known.
bool listed(const void* window, const char (&name)[16], int row, const char*& shape);

} // namespace vanacore::rowlabels
