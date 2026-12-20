#pragma once

#include <windows.h>

// The game's hand cursors (hardware mouse: mousenor.ani and mousehit.ani in the game's folder, which it loads with
// LoadCursorFromFile) click where their file says, its hotspot. The game's own have it on the fingertip. Replacement
// cursor packs (larger, 32-bit hands) have been made with it left at the picture's top-left corner, (0,0), and the hand
// drawn further in (its fingertip at 8,7): every click then lands up and to the left of the fingertip, 8 pixels at
// Windows' 100% and 125%, 12 at 150% and 16 at 200%, where Windows loads cursors larger, and the hand can't be put on
// the screen's top or left edge. Such a file is loaded with its click point on the fingertip instead.
namespace vanacore::gamecursor {

// FFXiMain.dll as it loads (before the game loads its cursors): its LoadCursorFromFileA is taken.
void hook(HMODULE game);

} // namespace vanacore::gamecursor
