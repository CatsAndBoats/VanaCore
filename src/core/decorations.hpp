#pragma once

#include <cstddef>
#include <cstdint>

// The Starlight Celebration's decorations kept on the ground. LandSandBoat makes them as the event starts, and what it
// makes that way has no GroundFlag (0x00E): the game then moves each onto the collision it finds there, so the trees round
// Bastok's planters stood in the air on the planters' tops. And as they stood too high, it sends Bastok's 1.75 yalms lower
// than they are. Each such update gets the flag here, so the game keeps the height sent, and Bastok's their own height
// back. An update that has the flag (a server that's fixed) is left as it is.
namespace vanacore::decorations {

// Whether an entity's update (0x00E, `length` bytes) is about one of the decorations, the Starlight Celebration's or
// CatsEyeXI's own holiday event's, by its model and blank name (one without them isn't known for
// one). others.cpp leaves them out with it (hide.decorations).
bool decoration(const std::uint8_t* packet, std::size_t length);

// Whether the entity of this server id is one of them, as its updates had it: its model is drawn with no settling snow on it
// (modelcasters.cpp). On the game's thread.
bool placed(std::uint32_t id);

// Each buffer the game receives, `size` bytes, its 28-byte header first: on the game's thread, before the plugins see its
// packets. Changed in place.
void on_received(std::uint8_t* buffer, std::size_t size);

} // namespace vanacore::decorations
