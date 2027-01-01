#include "moghousemap.hpp"

#include <cmath>
#include <cstring>

#include "dats.hpp"
#include "log.hpp"
#include "mem.hpp"
#include "packets.hpp"
#include "zone_casters.hpp"

namespace vanacore::moghousemap {
namespace {

using mem::value_at;

constexpr std::size_t kHeader = 0x1C; // the buffer's header

// 0x00E: what the update holds (0x0A: 0x01 the position, 0x20 the entity gone), the way it faces (0x0B), its x, height and z
constexpr std::uint16_t kEntity = 0x00E;
constexpr std::size_t kSent = 0x0A, kFacing = 0x0B, kX = 0x0C, kHeight = 0x10, kZ = 0x14, kPlaceEnd = 0x18;
constexpr std::uint8_t kPosition = 0x01, kGone = 0x20;

// The server's own spot for him, in every Mog House (LandSandBoat's npc_list); nobody else in one has it
constexpr float kServerX = 0.f, kServerZ = 1.5f, kClose = 0.01f;

// A DAT's sections: 16 bytes of header, the name first, then the type (7 bits) and the length in 16s (19 bits)
constexpr std::size_t kSection = 16;
constexpr std::uint32_t kCurve = 0x19;
constexpr char kMoogle[] = "mogl", kMoves[] = "mogs";
constexpr float kFarthest = 1000.f; // yalms: no room is that big

bool g_known = false; // whether the room he's in has been looked at
unsigned g_room = 0;  // that room
bool g_has = false;   // whether its map names a spot
Spot g_spot;

void look(unsigned room)
{
    if (g_known && g_room == room)
        return;
    g_known = true;
    g_room = room;
    std::vector<std::uint8_t> dat;
    const std::uint32_t file = zone_casters::model_file(zone_casters::kRoom + static_cast<int>(room));
    g_has = dats::read_without_models(file, dat) && spot(dat, g_spot);
    if (g_has)
        log::write(L"Mog House: its map (file %u) has the moogle at %.2f, %.2f, %.2f", file, g_spot.x, g_spot.height, g_spot.z);
}

// Where the curve called `name` has what it holds, `least` bytes or more of it; null without one
const std::uint8_t* curve(const std::vector<std::uint8_t>& dat, const char* name, std::size_t least)
{
    for (std::size_t at = 0; at + kSection <= dat.size();) {
        const auto info = value_at<std::uint32_t>(dat.data(), static_cast<std::ptrdiff_t>(at) + 4);
        const std::size_t length = static_cast<std::size_t>(info >> 7 & 0x7FFFF) * 16;
        if (length < kSection || length > dat.size() - at)
            return nullptr;
        if ((info & 0x7F) == kCurve && length >= kSection + least && std::memcmp(dat.data() + at, name, 4) == 0)
            return dat.data() + at + kSection;
        at += length;
    }
    return nullptr;
}

} // namespace

bool spot(const std::vector<std::uint8_t>& dat, Spot& out)
{
    float v[4];
    const std::uint8_t* held = curve(dat, kMoogle, sizeof v);
    if (held == nullptr)
        return false;
    std::memcpy(v, held, sizeof v);
    for (const float one : v)
        if (!std::isfinite(one) || std::fabs(one) > kFarthest)
            return false;
    out = {v[0], v[1], v[2], static_cast<std::uint8_t>(static_cast<int>(v[3]) & 0xFF)};
    return true;
}

bool scenery_moves(const std::vector<std::uint8_t>& dat)
{
    return curve(dat, kMoves, 0) != nullptr;
}

bool move(std::uint8_t* packet, std::size_t length, const Spot& to)
{
    if (length < kPlaceEnd || (packet[kSent] & kPosition) == 0 || (packet[kSent] & kGone) != 0 ||
        !(std::fabs(value_at<float>(packet, kX) - kServerX) < kClose) ||
        !(std::fabs(value_at<float>(packet, kZ) - kServerZ) < kClose))
        return false;
    packet[kFacing] = to.facing;
    std::memcpy(packet + kX, &to.x, sizeof to.x);
    std::memcpy(packet + kHeight, &to.height, sizeof to.height);
    std::memcpy(packet + kZ, &to.z, sizeof to.z);
    return true;
}

void on_received(std::uint8_t* buffer, std::size_t size)
{
    const unsigned room = packets::mog_house_room();
    if (room == 0 || buffer == nullptr) {
        g_known = false; // (the next time in, the map is looked at again)
        return;
    }
    for (std::size_t offset = kHeader; offset + 4 <= size;) {
        const auto head = value_at<std::uint16_t>(buffer, static_cast<std::ptrdiff_t>(offset));
        const std::size_t length = static_cast<std::size_t>(head >> 9) * 4;
        if (length < 4 || offset + length > size)
            break;
        if ((head & 0x1FF) == kEntity) {
            look(room);
            if (g_has)
                move(buffer + offset, length, g_spot);
        }
        offset += length;
    }
}

} // namespace vanacore::moghousemap
