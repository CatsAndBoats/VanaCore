#pragma once

#include <cstddef>
#include <cstdint>

// [client] castweapons: the player's weapons stay in their hands while they cast, where the game hides them.
namespace vanacore::castweapons {
void reload(const wchar_t* ini);
void on_frame(const wchar_t* ini);
// Each packet as it goes by, its header first
void on_packet(bool incoming, const std::uint8_t* packet, std::size_t length);
}
