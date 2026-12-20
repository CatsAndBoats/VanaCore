#pragma once

// Windower's console commands for the game's keyboard and mouse, as Hook.dll has them (its command table, the handlers
// at 0x10044fa0 and 0x100445d8 in Windower 4's Hook.dll):
// - setkey <key> [down|up]: holds the key down in the game's keyboard (its DirectInput state reads) until it's set up
//   again; down when the second word is "down" or "1", or there's none. Keys by Windower's names (enter, numpadenter, f1,
//   lctrl, ...), either case. An addon that logs in by itself presses Enter at the title screen with it (AutoEnterKey).
// - keyboard_blockinput [1|true|0|...]: the game's keyboard reads nothing but the keys setkey holds; without a word it
//   switches. mouse_blockinput: the game gets no mouse.
// Typed (or from the /console line), each says what it did; from an addon, a script or a bind they're silent but their
// errors.

#include <windows.h>

#include <string>
#include <vector>

namespace vanacore::windower::keyboard {

// A command line's words, the first with its slashes (/setkey or //setkey, as Windower's console has them, and from an
// addon's send_command). True when it was one of these.
bool command(const std::vector<std::string>& parts, bool typed);

// A state read of the game's keyboard (GetDeviceState's 256 keys), before plugins' callbacks: the keys setkey holds
// pressed, and while the keyboard is blocked nothing else.
void on_state(void* keys, DWORD size);
// A buffered read (GetDeviceData's events), before plugins' callbacks: while the keyboard is blocked its presses go,
// its releases stay (a key held as the block began is let go in the game).
void on_data(DWORD object_size, void* data, DWORD* count);

// While blocked: the keyboard's key presses (their window messages, but Alt+F4) and the mouse's messages are kept from
// the game, after plugins' and addons' callbacks had them
bool keyboard_blocked();
bool mouse_blocked();

} // namespace vanacore::windower::keyboard
