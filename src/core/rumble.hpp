#pragma once

#include <windows.h>

struct lua_State;

// The controller's rumble: the game's own on the controllers it can't rumble itself, and VanaCore's (vana.gamepad.rumble,
// which /vana > Client > Gamepads > Custom Rumble plays).
//
// The game asks for rumble itself: effects with a rumble generator in them, a fish on the line's among them, add to its pad
// object's motor strength each frame. It has it only while its Force feedback switch is on (gamepad.mode's second), and
// sends it to a controller it reads through XInput, or to a DirectInput one with a force feedback driver. A PlayStation
// controller has none, nor has an Xbox one read through DirectInput: those get it from here.
//
// An Xbox-style controller is rumbled through XInput; a DualShock 4, DualSense or DualSense Edge on its USB cable (or a
// DualShock 4 on Sony's USB adapter) by its own report. Over Bluetooth a PlayStation controller isn't: a report sent to it
// there changes the reports it sends, and DirectInput (the game) stops hearing it until it's connected again.
namespace vanacore::rumble {

// Once a frame on the game's thread: the game's rumble step hooked the first time (once FFXiMain.dll is unpacked).
void on_frame();

// Both motors at `strength` (0 to 1) for `seconds` (2 at most), over what's playing if that's weaker or ends sooner. False
// when no controller may be used: gamepads disabled, or the game in the background with "works while inactive" off.
bool play(float strength, float seconds);

// xinputdll.dll's XInputSetState_ as the game found it, and what it gets in its place: the game's rumble with VanaCore's
// over it, so that neither ends the other's.
FARPROC wrap_set_state(FARPROC game);

// vana.gamepad.rumble, into the table on top of the stack
void add_lua(lua_State* L);

} // namespace vanacore::rumble
