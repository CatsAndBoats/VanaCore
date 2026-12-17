#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

// [client] cpu.x87: the game's x87 floating-point code run as SSE2, converted in memory by third_party/x87sse. Rosetta,
// which runs a 32-bit game on an Apple silicon Mac, emulates x87 in software, tens of times slower than SSE. 0 off (the
// default), 1 on, results as x87 gives them, 2 on and faster, values held as floats. Changes while the game runs.
//
// A converted function starts with a jump to its copy, so whatever looks for the game's code, hooks it or patches it goes
// through here: scan::find searches the code without those jumps (as_it_was) and says what it found (found), and what is
// about to be written to is the game's own again (release). With the setting off each costs one comparison, but for found:
// that one takes a lock and looks through the places found before, once for each search that finds something.
namespace vanacore::x87 {

// [client] cpu.x87 read again whenever vanacore.ini changes
void reload(const wchar_t* ini);

// Once a frame on the game's thread, with the settings file
void on_frame(const wchar_t* ini);

// The game's own code back for half a second, from the game's thread: before a plugin or an addon loads or unloads, as it
// may look for the game's code with a search of its own, or free code the game calls. The functions patched meanwhile stay
// the game's.
void pause();

// The functions with any of these bytes in their code are the game's own from here on, at once: before they're written to
// or copied. Any thread; nothing for an address outside FFXiMain.dll.
void release(const void* address, std::size_t size);

// scan::find's: the code from `begin` for `size` bytes as it is without the converter's jumps: `begin` itself when none is
// there, else a copy of it in `copy`
const std::uint8_t* as_it_was(const std::uint8_t* begin, std::size_t size, std::vector<std::uint8_t>& copy);

// ... and a place it found, which may be hooked or patched next, or later: a function whose first five bytes (the jump's) are
// among these stays the game's. Those found before the code is converted count too.
void found(std::uintptr_t address, std::size_t size);

// A hook's caller (_ReturnAddress()) as the place in the game's own code: while the game runs converted code, the call
// comes from the copy, which lies in no module. From any thread; any other address comes back as it is.
std::uintptr_t caller(const void* return_address);

} // namespace vanacore::x87
