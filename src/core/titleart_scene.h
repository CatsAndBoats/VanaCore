// The title art's scene (titleart.cpp's include, inside its namespace): how the picture's parts move and light up. Places are
// in the art's units, kArtW x kArtH from its top left. Every period divides kLoop, so the clock can go round.

constexpr float kArtW = 1024.0f, kArtH = 562.0f;
constexpr float kRoom = 64.0f; // units round the art its glow reaches into
constexpr float kLoop = 24.0f; // seconds
constexpr float kTurn = 6.2831853f;
constexpr int kAcross = 64, kDown = 44; // the mesh's cells
constexpr int kRoomCells = 4;           // ... of them in the room on each side: the art's edge is a line of the mesh
constexpr int kPoints = (kAcross + 1) * (kDown + 1);

float smooth(float from, float to, float x)
{
    const float t = std::clamp((x - from) / (to - from), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

float wave(float t, float period, float phase = 0.0f) { return std::sin(kTurn * (t / period + phase)); }

// A soft round part of the art: 1 in its middle, falling off over rx and ry
struct Part {
    float x, y, rx, ry;
    float at(float px, float py) const
    {
        const float dx = (px - x) / rx, dy = (py - y) / ry;
        return std::exp(-(dx * dx + dy * dy));
    }
};
constexpr Part kFarCrystal = {470, 110, 110, 100}, kTiger = {565, 190, 70, 80}, kName = {508, 480, 330, 70};
constexpr Part kMoogle = {792, 148, 30, 36}, kWyvern = {262, 150, 34, 26}, kTail = {440, 150, 34, 48}, kEars = {350, 345, 26, 20};
constexpr Part kCrystal = {470, 120, 150, 130}, kWater = {490, 340, 130, 45}, kEyes = {577, 175, 40, 16}, kOrb = {582, 268, 36, 30};
constexpr float kMiddle = 508.0f; // the island's, across

// A corner of the mesh: its place and how much of each part it is, worked out once
struct Point {
    float x, y;
    float depth; // -1 far to 1 near: how far it goes with the sway
    float moogle, wyvern, tail, ears, crystal, water, rock, eyes, orb;
};

// Where line `k` of `cells` is along `size` of the art and the room at both its ends
float line_at(int k, int cells, float size)
{
    if (k < kRoomCells)
        return kRoom * static_cast<float>(k - kRoomCells) / kRoomCells;
    if (k > cells - kRoomCells)
        return size + kRoom * static_cast<float>(k - (cells - kRoomCells)) / kRoomCells;
    return size * static_cast<float>(k - kRoomCells) / static_cast<float>(cells - 2 * kRoomCells);
}

void lay(std::vector<Point>& points)
{
    points.clear();
    points.reserve(kPoints);
    for (int j = 0; j <= kDown; ++j) {
        for (int i = 0; i <= kAcross; ++i) {
            Point p{};
            p.x = line_at(i, kAcross, kArtW);
            p.y = line_at(j, kDown, kArtH);
            p.depth = -kFarCrystal.at(p.x, p.y) + 0.45f * kTiger.at(p.x, p.y) + 0.35f * smooth(330, 430, p.y) + 0.5f * kName.at(p.x, p.y);
            p.moogle = kMoogle.at(p.x, p.y);
            p.wyvern = kWyvern.at(p.x, p.y);
            p.tail = kTail.at(p.x, p.y) * smooth(215, 130, p.y); // (its root stays on the tiger)
            p.ears = kEars.at(p.x, p.y);
            p.crystal = kCrystal.at(p.x, p.y);
            p.water = kWater.at(p.x, p.y);
            p.rock = smooth(375, 400, p.y);
            p.eyes = kEyes.at(p.x, p.y);
            p.orb = kOrb.at(p.x, p.y);
            points.push_back(p);
        }
    }
}

struct Sway {
    float x, y; // units, at depth 1
};

// Everything that's the same all over the art at `t`, worked out once a frame
struct Beat {
    float t;
    Sway sway;
    float bob, moogle_x, moogle_y, wyvern, tail_x, tail_y, ears, breath, eyes, orb;
};

Beat beat_at(float t, const Sway& sway)
{
    const float stare = std::max(0.0f, wave(t, 6));
    return {t, sway, 3.0f * wave(t, 6), 2.0f * wave(t, 6, 0.1f), 5.5f * wave(t, 3), 3.0f * wave(t, 2.4f, 0.3f),
            6.0f * wave(t, 4, 0.15f), 2.0f * wave(t, 4, 0.4f), -1.5f * std::max(0.0f, wave(t, 4, 0.6f)), 0.5f + 0.5f * wave(t, 4),
            0.35f + 0.9f * stare * stare, 0.65f + 0.25f * wave(t, 2) + 0.15f * wave(t, 0.75f)};
}

constexpr float kLeast = 0.004f; // less of a part than this is none

// How far a point of the art is off its place
void moved(const Point& p, const Beat& b, float& dx, float& dy)
{
    dx = p.depth * b.sway.x + p.moogle * b.moogle_x + p.tail * b.tail_x;
    if (p.water > kLeast)
        dx += p.water * 1.8f * std::sin(p.y * 0.1f + kTurn * b.t / 3);
    dy = p.depth * b.sway.y + b.bob + p.moogle * b.moogle_y + p.wyvern * b.wyvern + p.tail * b.tail_y + p.ears * b.ears;
}

// How bright the glow is there: 0 none to 2
float lit(const Point& p, const Beat& b)
{
    float light = 0.22f + p.eyes * b.eyes + p.orb * b.orb;
    if (p.crystal > kLeast)
        light += p.crystal * (0.35f + 0.75f * b.breath * (0.6f + 0.4f * std::sin(p.y * 0.03f + kTurn * b.t / 2)));
    if (p.rock > kLeast) { // out along the cracks
        const float run = std::max(0.0f, std::sin(std::fabs(p.x - kMiddle) * 0.013f - kTurn * b.t / 3)), cube = run * run * run;
        light += p.rock * (0.25f + 1.35f * cube * cube);
    }
    if (p.water > kLeast)
        light += p.water * (0.3f + 0.175f * std::sin(p.x * 0.05f + p.y * 0.09f + kTurn * b.t / 2));
    return std::clamp(light, 0.0f, 2.0f);
}

// The shine across the letters, every kShineEvery seconds: its brightness at a point (0 while there's none)
constexpr float kShineEvery = 6.0f, kShineTakes = 1.5f, kShineFrom = 180.0f, kShineAcross = 760.0f, kShineWide = 26.0f;
float shine(const Point& p, float t)
{
    const float now = std::fmod(t, kShineEvery);
    if (now >= kShineTakes)
        return 0.0f;
    const float off = (p.x + (p.y - 480.0f) * 0.45f - kShineFrom - now / kShineTakes * kShineAcross) / kShineWide;
    return 0.75f * std::exp(-off * off);
}

// A light on its own, over the art: a mote rising or a star's glint
struct Light {
    float x, y, size; // its middle and half its width
    float turn;       // radians
    float bright;     // 0 to 1
    bool star;
};
constexpr int kMotes = 46;

float mote_number(int i, int which) // 0 to 1, the same each time
{
    const float v = std::sin(static_cast<float>(i) * 12.9898f + static_cast<float>(which) * 78.233f) * 43758.547f;
    return v - std::floor(v);
}

Light mote(int i, float t)
{
    constexpr float kLives[] = {4, 6, 12};
    const float start = mote_number(i, 1), x = 90.0f + 840.0f * mote_number(i, 2);
    const float age = std::fmod(t / kLives[i % 3] + start, 1.0f);
    const float rise = 120.0f + 180.0f * mote_number(i, 3), side = 4.0f + 10.0f * mote_number(i, 4);
    const float up = std::sin(kTurn * 0.5f * age);
    return {x + side * std::sin(kTurn * (age * 2 + start)), 470.0f - std::fabs(x - kMiddle) * 0.12f - age * rise,
            6.0f + 8.0f * mote_number(i, 5), 0.0f, 0.75f * up * std::sqrt(std::max(0.0f, up)), false};
}

// The crystal's tip, and the gem as the shine gets to it
Light tip(float t, const Sway& sway)
{
    const float bright = 0.45f + 0.55f * std::max(0.0f, wave(t, 4, -0.05f));
    return {541.0f - 0.4f * sway.x, 40.0f - 0.4f * sway.y + 3.0f * wave(t, 6), 95.0f * (0.55f + 0.45f * bright),
            0.12f + 0.05f * wave(t, 12), 0.8f * bright, true};
}

Light gem(float t)
{
    const float bright = std::max(0.0f, 1.0f - std::fabs(std::fmod(t, kShineEvery) - 1.05f) / 0.45f);
    return {665.0f, 456.0f + 3.0f * wave(t, 6), 60.0f * bright, 0.3f, bright, true};
}
