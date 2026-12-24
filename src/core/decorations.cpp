#include "decorations.hpp"

#include <cstring>

namespace vanacore::decorations {
namespace {

constexpr std::size_t kHeader = 0x1C; // the buffer's header

// 0x00E: the entity's id (0x04, its zone in bits 12 to 23), what the update holds (0x0A: 0x01 the position, 0x20 the entity
// gone), its height (0x10: up is smaller), the GroundFlag (0x18's bit 15), the kind of look (0x30: 0 a model of its own),
// the model (0x32) and the name (0x34; the decorations' is five spaces).
constexpr std::uint16_t kEntity = 0x00E;
constexpr std::size_t kId = 0x04, kSent = 0x0A, kHeight = 0x10, kFlags = 0x18, kLook = 0x30, kModel = 0x32, kName = 0x34;
constexpr std::uint8_t kPosition = 0x01, kGone = 0x20;
constexpr std::uint16_t kGroundFlag = 0x8000;
constexpr char kBlank[] = "     ";

// The decorations' models, and how much lower than they are the server sends Bastok's
constexpr std::uint16_t kFirstModel = 0x4D9, kLastModel = 0x4E0;
constexpr float kLowered = 1.75f;

// CatsEyeXI's own holiday event puts up more (its holiday_event script): the same kind of entity, named one space, on the
// ground already. Nothing else it makes has these models, so they count in any zone: the New Year's pines, its trees, the
// Starlight Celebration's and their lit kind, the dancing Tarutaru and each nation's holiday tree.
struct Models {
    std::uint16_t first, last;
};
constexpr Models kHoliday[] = {{734, 737},   {763, 768},   {1240, 1248}, {1273, 1275}, {1283, 1283},
                               {1285, 1287}, {1304, 1305}, {1390, 1392}};

bool holiday_model(std::uint16_t model)
{
    for (const Models& models : kHoliday)
        if (model >= models.first && model <= models.last)
            return true;
    return false;
}

template <typename T>
T at(const std::uint8_t* packet, std::size_t offset)
{
    T value;
    std::memcpy(&value, packet + offset, sizeof(value));
    return value;
}

// Bastok Mines, Bastok Markets, Port Bastok
bool bastok(unsigned zone)
{
    return zone >= 234 && zone <= 236;
}

// Southern and Northern San d'Oria, Bastok's, Windurst Waters and Walls, Port Windurst, Windurst Woods
bool decorated(unsigned zone)
{
    return zone == 230 || zone == 231 || bastok(zone) || (zone >= 238 && zone <= 241);
}

// Whether the name is there and only spaces
bool blank_name(const std::uint8_t* packet, std::size_t length)
{
    std::size_t end = kName;
    while (end < length && packet[end] == ' ')
        ++end;
    return end > kName && end < length && packet[end] == 0;
}

unsigned zone_of(const std::uint8_t* packet)
{
    return (at<std::uint32_t>(packet, kId) >> 12) & 0xFFF;
}

// One of the Starlight Celebration's
bool starlight(const std::uint8_t* packet, std::size_t length)
{
    if (length < kName + sizeof(kBlank) || !decorated(zone_of(packet)) || at<std::uint16_t>(packet, kLook) != 0)
        return false;
    const auto model = at<std::uint16_t>(packet, kModel);
    return model >= kFirstModel && model <= kLastModel && std::memcmp(packet + kName, kBlank, sizeof(kBlank)) == 0;
}

// One of CatsEyeXI's holiday event's
bool holiday(const std::uint8_t* packet, std::size_t length)
{
    return length > kName && at<std::uint16_t>(packet, kLook) == 0 &&
           holiday_model(at<std::uint16_t>(packet, kModel)) && blank_name(packet, length);
}

// The decorations there are, their server ids by their index: known from the first update with the model and the name, as
// most have neither
constexpr std::size_t kIndex = 0x08;
constexpr unsigned kEntities = 0x900;
std::uint32_t g_placed[kEntities];

void note(const std::uint8_t* packet, std::size_t length)
{
    const unsigned index = length > kSent ? at<std::uint16_t>(packet, kIndex) : kEntities;
    if (index >= kEntities)
        return;
    const auto id = at<std::uint32_t>(packet, kId);
    if ((packet[kSent] & kGone) == 0 && decoration(packet, length))
        g_placed[index] = id;
    else if ((packet[kSent] & kGone) != 0 || g_placed[index] != id)
        g_placed[index] = 0;
}

void on_entity(std::uint8_t* packet, std::size_t length)
{
    note(packet, length);
    if (!starlight(packet, length) || (packet[kSent] & kPosition) == 0 || (packet[kSent] & kGone) != 0)
        return;
    const auto flags = at<std::uint16_t>(packet, kFlags);
    if ((flags & kGroundFlag) != 0)
        return;
    const auto kept = static_cast<std::uint16_t>(flags | kGroundFlag);
    std::memcpy(packet + kFlags, &kept, sizeof(kept));
    if (bastok(zone_of(packet))) {
        const float height = at<float>(packet, kHeight) - kLowered;
        std::memcpy(packet + kHeight, &height, sizeof(height));
    }
}

} // namespace

bool decoration(const std::uint8_t* packet, std::size_t length)
{
    return starlight(packet, length) || holiday(packet, length);
}

bool placed(std::uint32_t id)
{
    if (id == 0)
        return false;
    for (const std::uint32_t one : g_placed)
        if (one == id)
            return true;
    return false;
}

void on_received(std::uint8_t* buffer, std::size_t size)
{
    if (buffer == nullptr)
        return;
    for (std::size_t offset = kHeader; offset + 4 <= size;) {
        const auto head = at<std::uint16_t>(buffer, offset);
        const std::size_t length = static_cast<std::size_t>(head >> 9) * 4;
        if (length < 4 || offset + length > size)
            break;
        if ((head & 0x1FF) == kEntity)
            on_entity(buffer + offset, length);
        offset += length;
    }
}

} // namespace vanacore::decorations
