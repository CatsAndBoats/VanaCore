#pragma once

// What follows a menu button's box where VanaCore changes it (buttons.cpp): its label's room, the window's cursor and frame.
//
// The label's room: where a button's label may reach, told to True Font as each label is drawn (vanacore_gfx_button_room for
// the letters laid one by one, labeltext.cpp for the labels drawn whole), which draws a label that would run past it smaller.
// A font wider than the game's ran out of the box, "Mog Wardrobe 5" in Segoe UI (reported 2026-12-21).
//
// The cursor: the window draw (FUN_101173D0) draws its cursor's shape after its pieces, at a place worked out from the
// selected button's. With a flat button's box reaching buttons.padding.x left of the button, or its label moved left by
// buttons.text.x, the hand stood on the label's first letter: it's drawn as far left as the box's edge or the label went.
//
// The frame: the window draw draws its background and border (FUN_10233040, nine pieces stretched to the frame's size) at
// the window's own size, so flat boxes padded past it stood out of the border's top and bottom pieces. The frame is drawn
// that much larger on each side its buttons stand near, and a title on its top edge moved up with it. Only the drawing: the
// window's own place and size, which the mouse, the cursor and the windows placed by it go by, stay the game's.
namespace vanacore::buttonfit {

// The flat style of the window being drawn (buttons.cpp's Style): `flat` false for the game's bars, the rest then unused
struct Look {
    bool flat;
    int pad_x, pad_y; // buttons.padding.x, .y
    int text_x;       // buttons.text.x
};

// Around a game window's draw (buttons.cpp's enter_window and leave_window), nested
void enter_window(const void* window, const Look& look);
void leave_window();

// A flat button the cursor is on is being drawn in the window, at this scale across: its cursor goes with its box
void selected(float sx);

// `shape` is about to be drawn at x, y (the interface's units; `centred` the draw's own flag): the window's cursor moved
// left with the selected button's box or label, a title on the frame's top edge moved with the frame
void place(const void* shape, int& x, int& y, bool centred);

// Where the room for the label drawn next ends (the interface's units, across; 0 none): told to the graphics layer when it
// changes. room(): the last told.
void set_room(float right);
float room();

} // namespace vanacore::buttonfit
