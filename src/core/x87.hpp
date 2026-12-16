#pragma once

#include <cstdint>

// [client] cpu.x87: the game's x87 floating-point code run as SSE2, converted in memory by third_party/x87sse. Rosetta,
// which runs a 32-bit game on an Apple silicon Mac, emulates x87 in software, tens of times slower than SSE. 0 off (the
// default), 1 on, results as x87 gives them, 2 on and faster, values held as floats. Changes while the game runs.
namespace vanacore::x87 {

// [client] cpu.x87 read again whenever vanacore.ini changes
void reload(const wchar_t* ini);

// Once a frame on the game's thread, with the settings file
void on_frame(const wchar_t* ini);

// The game's own code back for half a second, from the game's thread: before a setting changes or an addon or plugin
// loads or unloads, as any of them may look for the game's code, patch it, or free code it calls. The functions patched
// meanwhile stay the game's.
void pause();

// A hook's caller (_ReturnAddress()) as the place in the game's own code: while the game runs converted code, the call
// comes from the copy, which lies in no module. From any thread; any other address comes back as it is.
std::uintptr_t caller(const void* return_address);

} // namespace vanacore::x87
