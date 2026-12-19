// The collision of a ship that isn't in (camera.cpp). A dock's ferry or airship is an entity the server brings and takes away,
// but its collision, the planks and cabins you walk on once aboard, is in the zone's DAT, placed at the dock all the time with
// nothing drawn for it (zonefloor::ship_name). With no ship in, the camera ran into that unseen ship: at the Port Al Zahbi end of
// Aht Urhgan Whitegate it was pulled in to the character at the foot of the ramp. While the camera looks for what's in its way
// (ShipsPassed: the game's camera update, view_follow(), and VanaCore's own wall_ray()), such a ship's pieces are made ones the
// game's checks go past, and put back after, so walking and everything else meet them as ever. With the ship in they aren't
// touched: it's there to be seen, and stops the camera.
// Each dock has a gate besides, shut while no ship is in: a box across the jetty's end with nothing drawn for it (10 yalms wide and 10
// high at the Phanauet Channel barge's), which stopped the camera as the ship's collision did. The camera goes past it with its ship.
// How a check is made to go past one: a placement's matrix has the sub-area it's in at +0xBC, and the checks (the ray, the floor,
// the ceiling) leave out those of the sub-area that is loaded, as its own collision stands in for them.
// camera.cpp includes this inside its anonymous namespace, before camera_walls.h; it is no file of its own.
#pragma once

// The ray's function: add ecx,178h (the zone's collision in the object it's called on); jmp to the ray itself
constexpr std::uint8_t kShipRay[] = {0x81, 0xC1};
constexpr std::uint32_t kShipInnerMost = 0x1000;
// In that collision: the sub-area loaded (-1: none), the ZoneDef's data, its placements' count and their matrices
constexpr std::size_t kShipLoaded = 0x04, kShipData = 0x08, kShipCount = 0x64, kShipMatrices = 0x68;
constexpr std::size_t kShipRecords = 0x20, kShipRecord = 100, kShipRecordAt = 0x10; // a placement: its name (16), then its place
constexpr std::size_t kShipMatrix = 0xC0, kShipMatrixAt = 0x30, kShipMatrixArea = 0xBC;
constexpr std::uint32_t kShipCountMost = 20000; // the zones have up to 6,000 or so
constexpr unsigned kShipsMost = 32;             // Port Jeuno's four docks have 12
constexpr float kShipReach = 6.0f;              // a ship this near a piece's place is the one it's for (the cabins' places are 4 off)
// Its grid: cells of 4 yalms, 0,0 in the middle, each a pointer to a list: a head (its low 11 bits a count), that many pairs of a
// matrix and a mesh, and the next list, where the zone's doors are, their matrices not the placements'
constexpr std::size_t kShipAcross = 0x48, kShipDown = 0x4C, kShipCells = 0x60;
constexpr float kShipCell = 4.0f;
constexpr int kGateLists = 8;     // lists in one cell
constexpr float kGateNear = 1.0f;   // a door this near one of kDockGates is it
constexpr float kGateReach = 22.0f; // the gates are 13 to 21 from their ships' places, 34 or more from the next dock's
constexpr unsigned kGatesMost = 4;  // a zone's: Port Jeuno's
// The docks' gates: where each one's box is (x, z), from the zones' DATs. The doors, lifts and steps near them are left alone
struct DockGate {
    float x, z;
};
constexpr DockGate kDockGates[] = {
    {232.5f, -529.9f}, {-134.9f, 63.1f}, {-301.2f, 507.1f},                    // Carpenters' Landing: _02s, _02t, _02u
    {489.6f, 708.0f}, {-393.8f, -384.7f},                                      // Bibiki Bay: _04s, _04t
    {-11.7f, -144.4f}, {12.1f, 144.4f}, {12.2f, -104.5f},                      // Aht Urhgan Whitegate: _1es, _1et; Nashmau: _1hs
    {4.4f, 44.0f}, {-36.4f, -61.3f}, {231.1f, 73.2f},                          // Port San d'Oria, Port Bastok, Port Windurst: _6gs, _6ku, _6os
    {-84.5f, 117.0f}, {-53.6f, -116.9f}, {10.4f, -117.0f}, {-20.5f, 117.0f},   // Port Jeuno: _6us, _6ut, _6uu, _6uv
    {18.0f, -59.6f}, {8.3f, 1.8f}, {-4.1f, 16.1f},                             // Selbina, Mhaura, Kazham: _6ww, _6xw, _6ys
};
constexpr ULONGLONG kShipLook = 250;            // ms between looks for the ships
constexpr ULONGLONG kShipSearch = 5000;         // ... and for the pieces, in a zone with none found (or not all there yet)

struct ShipPiece {
    std::uint8_t* matrix; // the game's
    float at[3];          // its place, as found: checked before it's touched
    bool away;            // its ship isn't in
    bool passed;          // made one the checks go past, its sub-area kept:
    std::uint32_t area;
};
ShipPiece g_ships[kShipsMost];
unsigned g_ship_count = 0;
ShipPiece g_gates[kGatesMost]; // the gates of the ships that aren't in, found again at each look
unsigned g_gate_count = 0;
std::uint8_t* g_ship_zone = nullptr; // the collision they were found in, its data and matrices
std::uint32_t g_ship_data = 0, g_ship_matrices = 0;
ULONGLONG g_ship_looked = 0, g_ship_searched = 0;
int g_ship_depth = 0; // ShipsPassed within one

template <typename T>
T& ship_field(std::uint8_t* at, std::size_t offset)
{
    return *reinterpret_cast<T*>(at + offset);
}

// The zone's collision as the ray has it: nullptr with none, or the ray's function not as it was read
std::uint8_t* ship_zone()
{
    const auto* code = reinterpret_cast<const std::uint8_t*>(g_wall_ray);
    if (code == nullptr || g_wall_collision == nullptr || *g_wall_collision == nullptr || std::memcmp(code, kShipRay, sizeof kShipRay) != 0)
        return nullptr;
    std::uint32_t inner = 0;
    std::memcpy(&inner, code + sizeof kShipRay, sizeof inner);
    return inner < kShipInnerMost ? static_cast<std::uint8_t*>(*g_wall_collision) + inner : nullptr;
}

bool ship_same_place(const float* a, const float* b)
{
    return std::fabs(a[0] - b[0]) < 0.01f && std::fabs(a[1] - b[1]) < 0.01f && std::fabs(a[2] - b[2]) < 0.01f;
}

// The zone's ships' pieces: placements by a ship's name whose matrix is where the placement says
void find_ships(std::uint8_t* zone)
{
    g_ship_count = 0;
    g_ship_zone = zone;
    g_ship_data = ship_field<std::uint32_t>(zone, kShipData);
    g_ship_matrices = ship_field<std::uint32_t>(zone, kShipMatrices);
    const std::uint32_t count = ship_field<std::uint32_t>(zone, kShipCount);
    if (g_ship_data == 0 || g_ship_matrices == 0 || count > kShipCountMost)
        return;
    auto* const records = reinterpret_cast<std::uint8_t*>(g_ship_data) + kShipRecords;
    auto* const matrices = reinterpret_cast<std::uint8_t*>(g_ship_matrices);
    for (std::uint32_t i = 0; i < count && g_ship_count < kShipsMost; ++i) {
        std::uint8_t* const record = records + i * kShipRecord;
        std::uint8_t* const matrix = matrices + i * kShipMatrix;
        if (!zonefloor::ship_name(reinterpret_cast<const char*>(record)))
            continue;
        const float* const at = &ship_field<float>(record, kShipRecordAt);
        if (!ship_same_place(at, &ship_field<float>(matrix, kShipMatrixAt)))
            continue;
        ShipPiece& piece = g_ships[g_ship_count++];
        piece = {matrix, {at[0], at[1], at[2]}, false, false, 0};
    }
}

bool ship_near(const float* at, float x, float z, float reach)
{
    return (at[0] - x) * (at[0] - x) + (at[2] - z) * (at[2] - z) < reach * reach;
}

// Whether the dock gate at x, z is one of this zone's whose ship isn't in
bool gate_shut(float x, float z)
{
    bool found = false;
    for (unsigned i = 0; i < g_ship_count; ++i) {
        if (!ship_near(g_ships[i].at, x, z, kGateReach))
            continue;
        if (!g_ships[i].away)
            return false;
        found = true;
    }
    return found;
}

// A door's matrix: the gate at x, z if it's there
void note_gate(std::uint8_t* matrix, float x, float z)
{
    const float* const at = &ship_field<float>(matrix, kShipMatrixAt);
    if (g_gate_count == kGatesMost || !ship_near(at, x, z, kGateNear))
        return;
    for (unsigned i = 0; i < g_gate_count; ++i)
        if (g_gates[i].matrix == matrix)
            return;
    g_gates[g_gate_count++] = {matrix, {at[0], at[1], at[2]}, true, false, 0};
}

// The doors in one cell's lists (the first list is the placements')
void cell_gates(std::uint32_t list, float x, float z)
{
    for (int hop = 0; list != 0 && hop < kGateLists; ++hop) {
        auto* const at = reinterpret_cast<std::uint8_t*>(list);
        const std::uint32_t pairs = ship_field<std::uint32_t>(at, 0) & 0x7FF;
        for (std::uint32_t k = 0; hop != 0 && k < pairs; ++k)
            if (const std::uint32_t matrix = ship_field<std::uint32_t>(at, 4 + k * 8); matrix != 0)
                note_gate(reinterpret_cast<std::uint8_t*>(matrix), x, z);
        list = ship_field<std::uint32_t>(at, 4 + pairs * 8);
    }
}

// The gates of the ships that aren't in
void find_gates()
{
    g_gate_count = 0;
    __try {
        std::uint8_t* const zone = ship_zone();
        if (zone == nullptr || zone != g_ship_zone)
            return;
        const int across = ship_field<int>(zone, kShipAcross), down = ship_field<int>(zone, kShipDown);
        const auto* const cells = reinterpret_cast<const std::uint32_t*>(ship_field<std::uint32_t>(zone, kShipCells));
        if (cells == nullptr)
            return;
        for (const DockGate& gate : kDockGates) {
            if (!gate_shut(gate.x, gate.z))
                continue;
            const int cx = static_cast<int>(std::floor(gate.x / kShipCell)) + across / 2;
            const int cz = static_cast<int>(std::floor(gate.z / kShipCell)) + down / 2;
            for (int z = std::max(cz - 1, 0); z <= std::min(cz + 1, down - 1); ++z)
                for (int x = std::max(cx - 1, 0); x <= std::min(cx + 1, across - 1); ++x)
                    cell_gates(cells[z * across + x], gate.x, gate.z);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_gate_count = 0;
    }
}

// The pieces found again if the zone's collision isn't the one they're of
void ships_search(ULONGLONG now)
{
    __try {
        std::uint8_t* const zone = ship_zone();
        if (zone == nullptr) {
            g_ship_count = 0;
            g_ship_zone = nullptr;
            return;
        }
        const bool same = zone == g_ship_zone && ship_field<std::uint32_t>(zone, kShipData) == g_ship_data &&
                          ship_field<std::uint32_t>(zone, kShipMatrices) == g_ship_matrices;
        if (same && (g_ship_count != 0 || now - g_ship_searched < kShipSearch))
            return;
        g_ship_searched = now;
        find_ships(zone);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_ship_count = 0; // the zone's collision going away under it: looked for again
        g_ship_zone = nullptr;
    }
}

// on_frame's: which pieces' ships are in, four times a second
void ships_frame(bool world)
{
    const ULONGLONG now = GetTickCount64();
    if (now - g_ship_looked < kShipLook)
        return;
    g_ship_looked = now;
    const unsigned had = g_ship_count;
    if (world)
        ships_search(now);
    else
        g_ship_count = 0, g_ship_zone = nullptr;
    g_gate_count = 0;
    if (g_ship_count == 0)
        return;
    if (had == 0)
        log::write(L"Camera: this zone has a ship's collision at its docks (%u pieces); the camera goes past it while no ship is in",
                   g_ship_count);
    float in[16 * 3];
    const unsigned ships = game::ship_places(in, 16);
    for (unsigned i = 0; i < g_ship_count; ++i) {
        ShipPiece& piece = g_ships[i];
        piece.away = true;
        for (unsigned k = 0; k < ships; ++k) {
            const float dx = in[k * 3] - piece.at[0], dz = in[k * 3 + 2] - piece.at[2];
            if (dx * dx + dz * dz < kShipReach * kShipReach)
                piece.away = false;
        }
    }
    find_gates();
}

// One piece made one the game's checks go past (`on`), or put back; `same`: the zone's collision is still the one it's of
void ship_pass(ShipPiece& piece, std::uint8_t* zone, bool on, bool same)
{
    if (on && same && piece.away && ship_same_place(piece.at, &ship_field<float>(piece.matrix, kShipMatrixAt))) {
        piece.area = ship_field<std::uint32_t>(piece.matrix, kShipMatrixArea);
        ship_field<std::uint32_t>(piece.matrix, kShipMatrixArea) = ship_field<std::uint32_t>(zone, kShipLoaded);
        piece.passed = true;
    } else if (!on && piece.passed) {
        piece.passed = false;
        if (same)
            ship_field<std::uint32_t>(piece.matrix, kShipMatrixArea) = piece.area;
    }
}

// The pieces whose ship isn't in made ones the game's checks go past (`on`), or put back
void ships_pass(bool on)
{
    __try {
        std::uint8_t* const zone = ship_zone();
        // (found in another zone's: gone, their memory with it)
        const bool same = zone != nullptr && zone == g_ship_zone && ship_field<std::uint32_t>(zone, kShipData) == g_ship_data &&
                          ship_field<std::uint32_t>(zone, kShipMatrices) == g_ship_matrices;
        for (unsigned i = 0; i < g_ship_count; ++i)
            ship_pass(g_ships[i], zone, on, same);
        for (unsigned i = 0; i < g_gate_count; ++i)
            ship_pass(g_gates[i], zone, on, same);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_ship_count = g_gate_count = 0;
        g_ship_zone = nullptr;
    }
}

// While one stands, the camera's checks go past the ships that aren't in
struct ShipsPassed {
    ShipsPassed()
    {
        if (g_ship_depth++ == 0 && g_ship_count != 0)
            ships_pass(true);
    }
    ~ShipsPassed()
    {
        if (--g_ship_depth == 0 && g_ship_count != 0)
            ships_pass(false);
    }
    ShipsPassed(const ShipsPassed&) = delete;
    ShipsPassed& operator=(const ShipsPassed&) = delete;
};
