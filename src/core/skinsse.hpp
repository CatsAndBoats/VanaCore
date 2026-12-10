#pragma once

// [client] cpu.sse (default 1): the game moves characters' vertices by their bones with its own SSE code on every CPU
// with SSE, not only on Intel ones. The game picks its SSE or x87 code for that from a table of the CPU's features it
// fills at start-up, and it reads the SSE bit only for an Intel CPU (and one other vendor): on an AMD CPU it looks only for
// 3DNow!, which today's AMD CPUs don't have, so every one of them skins with the x87 code, a large part of the game
// thread's time where many characters are in view. With this on, VanaCore sets the table's SSE entry when the CPU has SSE,
// once the game has filled it: the game then takes the same code as on an Intel CPU. No code is changed. Off puts back
// what the game found. Nothing changes on an Intel CPU (the entry is already set). A fix of xiperf's
// (github.com/xirefined/xiperf), found and written up by petreman in VanaCore issue #38.
namespace vanacore::skinsse {

// [client] cpu.sse read again whenever vanacore.ini changes
void reload(const wchar_t* ini);

// Once a frame on the game's thread, with the settings file: reads [client] cpu.sse the first time, finds the game's
// feature table the first time it's wanted (once FFXiMain.dll is unpacked and has filled it), then keeps its SSE entry
// as the setting says.
void on_frame(const wchar_t* ini);

} // namespace vanacore::skinsse
