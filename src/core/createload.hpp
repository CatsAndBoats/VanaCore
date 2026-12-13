#pragma once

// Character creation's files load every time. The game's creation scene (its sqShape renderer, FFXiMain.dll) has an
// allocator of its own, with zones: the loading thread reads each file into zone 1, a scratch zone, and waits until the
// game's thread has freed that file before it reads the next. Which zone an allocation goes to is one global every thread
// shares, and there's no lock: while the loading thread has it on zone 1, anything the game's thread allocates for the
// model it has just loaded goes to zone 1 too, and is never freed. The zone is never empty again, so the loading thread
// waits for good: the scene stays black, and a race picked in the list freezes the game, which waits for the load. The
// longer the game's thread takes over a model, the likelier it is (issue 35: a Mac, Direct3D 11 through DXMT, every time).
//
// The allocator's four functions (zone set, allocate, resize, free) take one lock here, kept while the zone is the
// scratch one, so the loading thread's allocation is the only one that can land in it.
namespace vanacore::createload {

// Each frame, from overlay.cpp: hooks the allocator on the first one (the game's code is decrypted by then, and character
// creation, the only thing that uses it, isn't open yet). Nothing after that.
void on_frame();

} // namespace vanacore::createload
