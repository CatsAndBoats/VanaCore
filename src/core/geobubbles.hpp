#pragma once

// [graphics] hide.geobubbles: Geomancers' bubbles aren't drawn, anyone's: the one an Indi- spell puts round a character,
// and the one a Geo- spell puts round its luopan. The luopan itself stays, to be seen and targeted, and the spells work as
// they did: only the drawing is left out.
namespace vanacore::geobubbles {

// Whether they're hidden. Read by on_frame.
void set(bool hidden);

// Once a frame on the game's thread: hooks the two places in the game the first time it's wanted, once FFXiMain.dll is
// there. They stay hooked and do nothing while it's off.
void on_frame();

} // namespace vanacore::geobubbles
