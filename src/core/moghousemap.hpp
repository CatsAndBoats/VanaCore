#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

// What a map put in a Mog House room's place (a mod) says of itself, in sections the game loads and never looks at: curves (0x19)
// known by their names. The game's own rooms have neither.
//
// "mogl", where the moogle stands. The server puts him at one and the same spot in every Mog House,
// which such a map may have a doorway at. The curve holds a spot of its own, four floats: x, height (up is smaller), z, and the way he faces
// (0 to 255, the packet's). The updates about him (0x00E) are then given that spot on their way to the game. Without
// one he is where the server has him. The server isn't told: it answers him to who stands
// within 6 yalms of its own spot, so a map's should be near it.
//
// "mogs", that its scenery is effects moving past a ride that stands still, as the monorail's: it's then lit, shaded and given
// its sea as in the zones of sun.moving.zones (graphics_rides.h), which go by the zone's id, and in a Mog House that's the town's.
namespace vanacore::moghousemap {

struct Spot {
    float x = 0, height = 0, z = 0;
    std::uint8_t facing = 0;
};

// The spot a model DAT names. False without one.
bool spot(const std::vector<std::uint8_t>& dat, Spot& out);

// Whether a model DAT says its scenery moves.
bool scenery_moves(const std::vector<std::uint8_t>& dat);

// Gives an entity's update (0x00E, `length` bytes) the spot if it's about the moogle at the server's own. False if it isn't.
bool move(std::uint8_t* packet, std::size_t length, const Spot& to);

// Each buffer as the game is about to get it, `size` bytes, its 28-byte header first: on the game's thread, once the packets'
// own look has been at it (packets::mog_house_room). Changed in place.
void on_received(std::uint8_t* buffer, std::size_t size);

} // namespace vanacore::moghousemap
