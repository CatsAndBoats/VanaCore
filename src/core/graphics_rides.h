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

// What vanacore_gfx_set_moving_scenery is to have in a zone: 0 none of these, 1 one whose scenery casts, 2 one whose doesn't
int moving_scenery(unsigned zone)
{
    if (zone >= g_moving_scenery_zones.size() || !g_moving_scenery_zones.test(zone))
        return 0;
    return g_moving_scenery_casts ? 1 : 2;
}

// The airships: San d'Oria, Bastok, Windurst and Kazham to Jeuno
bool airship_zone(unsigned zone) { return zone >= 223 && zone <= 226; }
