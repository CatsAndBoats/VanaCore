// The boats' and the airships' zones, whose whole zone moves past a character who stands still. An include unit of graphics.cpp
// (inside its namespace), moved out of it for its length.

// The boats' zones (the Phanauet Channel barge, the Manaclipper, Ship bound for Selbina / Mhaura and their pirate versions, the
// Open sea routes to Al Zahbi / Mhaura, the Silver Sea routes to Nashmau / Al Zahbi): the character stands still and the whole
// zone slides and turns past them for the ride. The sun shadows keep the zone's pieces where they were last seen (gfx_sun_cache.h:
// the cache, and the copies of the trees that sway), so they took the coast going by as new pieces every frame and the game fell
// to 1-3 FPS (a stats recording on a ferry, 2026-10-29: 98% of the frame in sun_cache_update). The zone's shadows (sun_casters 0
// and 2) are left out there; characters keep theirs. A boat's zone DAT has two ZoneDefs (0x1C), the scenery and the boat, and a path;
// the airships' are the same.
bool g_ship_zone = false;
bool g_airship = false; // ... an airship's, whose draw distance stays Scenery's
bool g_throne_room = false;

// Whether a zone's model DAT (`dat`, its sections) is a boat's: two ZoneDefs (0x1C), the scenery and the boat, and a path (0x06).
// Every boat and airship of the game's has them and no other zone but the Ashu Talif's (60, kAshuTalif), so a server's own ride is
// known by its map, whatever its id. Unknown, its scenery went by as a still zone's does, and the pieces left undrawn for being
// hidden ([graphics] occl) came and went by the frame: the land outside flashed (a private server's monorail, zone 358,
// 2027-01-01: 2 frames in every 5)
constexpr unsigned kAshuTalif = 60; // not known to sail: as it was

bool ride_map(const std::vector<std::uint8_t>& dat)
{
    unsigned zonedefs = 0, paths = 0;
    for (std::size_t at = 0; dat.size() - at >= 16;) {
        std::uint32_t info = 0;
        std::memcpy(&info, dat.data() + at + 4, sizeof info);
        const std::size_t length = static_cast<std::size_t>(info >> 7 & 0x7FFFF) * 16;
        if (length < 16 || length > dat.size() - at)
            break;
        zonedefs += (info & 0x7F) == 0x1C, paths += (info & 0x7F) == 0x06;
        at += length;
    }
    return zonedefs == 2 && paths != 0;
}

bool ship_zone(unsigned zone)
{
    switch (zone) {
    case 1: case 3:                                // Phanauet Channel, Manaclipper
    case 46: case 47:                              // Open sea routes
    case 58: case 59:                              // Silver Sea routes
    case 220: case 221: case 227: case 228:        // Ship bound for Selbina / Mhaura, and with pirates
        return true;
    default:
        return false;
    }
}

// The zones whose land, track and trees are effects that move past a train standing still (the monorail's test ride, in GM Home's
// map: 210, and 49, which shares it), and those sun.moving.zones names in their place. The train is the zone's own there and
// casts as any zone does; the scenery casts as it moves (vanacore_gfx_set_moving_scenery), and VanaCore's water on its sea goes
// past with it. A map there without such effects draws as it did.
std::bitset<1024> g_moving_scenery_zones;
bool g_moving_scenery_casts = true;

// sun.moving=0: it casts nothing (Enable Monorail Shadows on the panel). sun.moving.zones: zone ids, anything between them; none in
// it, no zone's
void read_moving_scenery_zones()
{
    g_moving_scenery_casts = flag(L"sun.moving", true);
    const std::wstring list = read(L"graphics", L"sun.moving.zones", L"210, 49");
    std::bitset<1024> zones;
    for (const wchar_t* at = list.c_str(); *at;) {
        if (*at < L'0' || *at > L'9') {
            ++at;
            continue;
        }
        wchar_t* end = nullptr;
        const unsigned long zone = std::wcstoul(at, &end, 10);
        if (zone < zones.size())
            zones.set(zone);
        at = end;
    }
    g_moving_scenery_zones = zones;
}

// Zone 49 is a ride for sharing GM Home's map (210). Where a server has a map of its own there (a private server's Sel Phiner), it's none
bool shares_ride_map(unsigned zone)
{
    static unsigned looked = ~0u;
    static bool shares = true;
    if (zone != 49)
        return true;
    if (looked != zone) {
        const std::wstring own = dats::path(dats::zone_model(49)), home = dats::path(dats::zone_model(210));
        if (own.empty() || home.empty())
            return true; // the game's folder isn't known yet
        looked = zone, shares = own == home;
    }
    return shares;
}

// What vanacore_gfx_set_moving_scenery is to have in a zone: 0 none of these, 1 one whose scenery casts, 2 one whose doesn't
// (room_moves: in a Mog House, whose zone is the town's, its map says it's one: moghousemap::scenery_moves)
int moving_scenery(unsigned zone, bool in_mog_house, bool room_moves)
{
    if (in_mog_house ? !room_moves : zone >= g_moving_scenery_zones.size() || !g_moving_scenery_zones.test(zone) || !shares_ride_map(zone))
        return 0;
    return g_moving_scenery_casts ? 1 : 2;
}

// The airships: San d'Oria, Bastok, Windurst and Kazham to Jeuno
bool airship_zone(unsigned zone) { return zone >= 223 && zone <= 226; }
