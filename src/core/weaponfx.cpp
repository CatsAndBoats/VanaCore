#include "weaponfx.hpp"

#include <windows.h>

#include <deque>
#include <map>
#include <unordered_map>

#include "footprints.hpp"
#include "game.hpp"
#include "log.hpp"
#include "lua_api.hpp"
#include "weaponelements.hpp"
#include "weaponparts.hpp"
#include "weaponshapes.hpp"
#include "weaponsparks.hpp"

namespace vanacore::weaponfx {
namespace {

using namespace weaponparts;

struct Trail {
    Colour from, to;      // as it starts, and as it fades
    float length = 0;     // how far from the hand its tip is taken to be, yalms; 0 as far as the weapon's own
    float start = -1, finish = 1; // the part of the weapon that leaves it, 0 the end by the hand to 1 its tip; start under 0: from the hand
    float time = 0.3f, strength = 1;
    bool follow = false;  // in the weapon's glow's colour instead, or its light saber's, where it has one
    int style = VANACORE_GFX_TRAIL_SOFT;
    int own = 0;          // ... and that's its textures' own: the hand, for the renderer (vanacore_gfx_trail). Of the frame's copy alone
};
struct Trails {
    std::uint32_t id = 0; // whose: the server id the character had when it was asked for
    unsigned slots = 0;   // a bit each, of the hands
    Trail each[kHeld];    // those hands'
};
struct Saber { // an array: each hand's
    std::uint32_t id = 0;
    unsigned slots = 0;
    Colour colour[kHeld];
    float length[kHeld] = {1.1f, 1.1f}, width[kHeld] = {1, 1}, strength[kHeld] = {1.5f, 1.5f}, resolution = 2;
    int hilt[kHeld] = {VANACORE_GFX_HILT_CLASSIC, VANACORE_GFX_HILT_CLASSIC}; // under 0 none
    int shape[kHeld] = {weaponshapes::kPlain, weaponshapes::kPlain};
    bool lit[kHeld] = {true, true};
};
struct Asked { // by target index
    std::map<unsigned, Trails> trails;
    std::map<unsigned, Saber> sabers;
};
std::map<std::string, Asked> g_asked; // each addon's

// ---- where a blade is ----

// The game's draw of a mesh takes the pose's matrices, one to a bone, from a global right after its first call: mov eax,[it]
constexpr std::uintptr_t kTakesPose = 0x14;
constexpr std::uint8_t kMovEax = 0xA1;
float (**g_matrices)[16] = nullptr; // row vectors: the axes, and where the bone is in the last

// A mesh: which bones its vertices are on, how many hang on one alone, and its geometry, which has them (0x18 bytes each, a point
// and a normal; the points alone with kNoNormals)
constexpr std::uintptr_t kFlags = 0x32, kBones = 0x3C, kCounts = 0x42, kReferences = 0x48, kGeometry = 0x5E, kVertices = 0x6E;
constexpr std::uint16_t kBonesListed = 0x80, kNoNormals = 1;

struct Shape { // which way the weapon points from the hand and how far it reaches, on its bone
    const void* vertices = nullptr;
    Vec along, side; // ... and a way across it
    float reach = 0;
    float back = 0, tip = 0; // where on that way the weapon starts, under 0 behind the hand, and where it ends
    Vec lean;        // how far to the side of that way its point is, a curved blade's
    unsigned bone = 0;
};
std::unordered_map<std::uintptr_t, Shape> g_shapes; // by mesh, kept while its vertices are where they were
constexpr std::size_t kMostShapes = 256;

const void* vertices_of(std::uintptr_t mesh)
{
    __try {
        const auto geometry = *reinterpret_cast<const std::uintptr_t*>(mesh + kGeometry);
        return geometry != 0 ? *reinterpret_cast<const void* const*>(geometry + kVertices) : nullptr;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

// Which way the game's weapons lie on the hand's bone: down its z, but for a katana, held the other way, and what's worn on a fist, up
// its y. Those held in the middle reach as far behind the hand, some farther than their head does. 0: along neither
float lies(const Vec& least, const Vec& most, Vec& along)
{
    const float ahead = -least.z, behind = most.z, longer = std::max(ahead, behind), up = std::max(-least.y, most.y);
    if (longer < 0.45f && longer < 1.3f * up)
        return 0;
    const bool back = behind > ahead && ahead < 0.6f * behind;
    along = {0, 0, back ? 1.0f : -1.0f};
    return back ? behind : ahead;
}

struct Points { // a mesh's vertices on one bone
    const std::uint8_t* at;
    unsigned count;
    std::size_t stride;
    bool next(Vec& v)
    {
        for (; count > 0; --count, at += stride) {
            std::memcpy(&v, at, sizeof v);
            if (length(v) < 12.0f) {
                --count, at += stride;
                return true;
            }
        }
        return false;
    }
};

// Where along its way the weapon starts and ends. One that ends in a point has its line go there, off to the side as it may be (a great
// katana's is a good hand's width); a wide head, as an axe's, has it go up the shaft
void ends(const Points& points, Shape& shape)
{
    constexpr float kPoint = 0.06f; // as near together as a point's vertices are, yalms; and how much of the weapon is looked at for it
    Vec v, middle;
    for (Points all = points; all.next(v);)
        shape.back = std::min(shape.back, dot(v, shape.along)), shape.tip = std::max(shape.tip, dot(v, shape.along));
    const float from = shape.tip - kPoint * (shape.tip - shape.back);
    const auto aside = [&](const Vec& a) { return a - shape.along * dot(a, shape.along); };
    float n = 0, wide = 0;
    for (Points all = points; all.next(v);)
        if (dot(v, shape.along) >= from)
            middle = middle + aside(v), n += 1;
    middle = middle * (1 / std::max(n, 1.0f));
    for (Points all = points; all.next(v);)
        if (dot(v, shape.along) >= from)
            wide = std::max(wide, length(aside(v) - middle));
    if (wide < kPoint && shape.tip > 0.3f)
        shape.lean = middle;
}

// The vertex farthest from the hand is the tip of any other. One lies along one of its bone's axes: that axis, when the tip is near it
void measure(std::uintptr_t mesh, Shape& shape)
{
    Points points{};
    __try {
        const auto flags = *reinterpret_cast<const std::uint16_t*>(mesh + kFlags);
        const unsigned count = **reinterpret_cast<const std::uint16_t* const*>(mesh + kCounts);
        const unsigned first = **reinterpret_cast<const std::uint16_t* const*>(mesh + kReferences) & 0x7Fu;
        shape.bone = (flags & kBonesListed) != 0 ? (*reinterpret_cast<const std::uint16_t* const*>(mesh + kBones))[first] : first;
        points = {static_cast<const std::uint8_t*>(shape.vertices), count, (flags & kNoNormals) != 0 ? 12u : 24u};
        Vec v, least, most;
        for (Points all = points; all.next(v);) {
            const float l = length(v);
            least = {0, std::min(least.y, v.y), std::min(least.z, v.z)}, most = {0, std::max(most.y, v.y), std::max(most.z, v.z)};
            if (l > shape.reach)
                shape.reach = l, shape.along = v;
        }
        if (const float l = lies(least, most, shape.along); l > 0.0f)
            shape.reach = l;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        shape.reach = 0;
    }
    if (shape.reach <= 0.02f) {
        shape.reach = 0;
        return;
    }
    Vec along = unit(shape.along);
    for (float* const axis : {&along.x, &along.y, &along.z})
        if (std::fabs(*axis) > 0.75f) {
            const float way = *axis > 0.0f ? 1.0f : -1.0f;
            along = {};
            *axis = way;
            break;
        }
    shape.along = along;
    shape.side = unit(cross(along, std::fabs(along.y) < 0.8f ? Vec{0, 1, 0} : Vec{0, 0, 1}));
    __try {
        ends(points, shape);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        shape.reach = 0;
    }
}

const Shape* shape_of(std::uintptr_t mesh)
{
    const void* const vertices = vertices_of(mesh);
    if (vertices == nullptr)
        return nullptr;
    if (g_shapes.size() >= kMostShapes && g_shapes.find(mesh) == g_shapes.end())
        g_shapes.clear();
    Shape& shape = g_shapes[mesh];
    if (shape.vertices != vertices) {
        shape = {};
        shape.vertices = vertices;
        measure(mesh, shape);
    }
    return shape.reach > 0.0f ? &shape : nullptr;
}

struct Held { // a weapon this frame, in the world
    Vec grip, along; // where the hand is; a yalm of it, longer on a bone that's scaled up
    Vec side;        // across it, 1 long: it turns with the hand
    float reach = 0; // its own length: of a weapon's several meshes the longest is it
    float back = 0, tip = 0; // where it starts, under 0 behind the hand, and ends: all its meshes together
    Vec lean;        // its point from the end of `along`'s line
    // A place on it, so many yalms along from the hand
    Vec at(float yalms) const { return grip + along * yalms + lean * (tip > 0.0f ? std::clamp(yalms / tip, 0.0f, 1.0f) : 0.0f); }
};

bool place(const Shape& shape, Held& out)
{
    __try {
        const float(*const matrices)[16] = g_matrices != nullptr ? *g_matrices : nullptr;
        if (matrices == nullptr)
            return false;
        const float* const m = matrices[shape.bone];
        const auto turned = [m](const Vec& a) {
            return Vec{a.x * m[0] + a.y * m[4] + a.z * m[8], a.x * m[1] + a.y * m[5] + a.z * m[9], a.x * m[2] + a.y * m[6] + a.z * m[10]};
        };
        out.grip = {m[12], m[13], m[14]};
        out.along = turned(shape.along);
        const Vec way = unit(out.along), side = turned(shape.side);
        out.side = unit(side - way * dot(side, way));
        out.lean = turned(shape.lean);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
    out.reach = shape.reach, out.back = shape.back, out.tip = shape.tip;
    const float l = length(out.along), far_ = length(out.grip);
    return l > 0.05f && l < 20.0f && far_ < 1e5f; // (a NaN is neither)
}

// ---- the blades followed ----

struct Across { // where a blade was: its end by the hand and its tip
    Vec grip, tip;
    double at = 0;
    float bright = 0; // how much of a trail it leaves there: none while it's carried, all of it in a swing
    float way = 0;    // how far the tip has come, yalms: what's drawn along a trail stays where it was left by it
};
struct Blade {
    std::uint32_t id = 0;
    unsigned frame = 0;
    double at = 0;
    Vec grip, along;         // the hand, and its tip from there, the last time
    float light = 0;         // how far a light saber is out, 0 to 1
    float bright = 0;
    std::deque<Across> path; // newest first
};
std::map<unsigned, Blade> g_blades; // by target index times kHeld and the hand
constexpr std::size_t kMostPath = 256, kMostAcross = 224;
constexpr float kCarried = 1.8f, kSwung = 7.0f; // a tip's speed against the hand, yalms a second

unsigned g_frame = 0;
unsigned g_sparked = ~0u; // the frame whose sparks have been drawn
double g_now = 0;
double g_measured = 0; // when the shapes were last forgotten
unsigned g_index = 0;
std::uint32_t g_id = 0; // whose model is being drawn, 0 nobody's
Held g_held[kHeld];     // what it has in its hands
struct Glowing {
    bool is = false, own = false; // whether it glows; and the renderer has been asked for its textures' own colour
    Colour colour;
};
Glowing g_glowing[kHeld]; // ... and how those glow
struct Long { // where a held weapon starts and ends on its way from the hand, this frame and the one before (part())
    struct Ends {
        float back = 0, tip = 0;
    } now, before;
    unsigned frame = 0;
    std::uint32_t id = 0;
};
std::map<unsigned, Long> g_long; // by target index times kHeld and the hand
bool g_struck = false;  // whether a blow is on its way to it
Beams g_beams;

double seconds()
{
    static const double each = [] {
        LARGE_INTEGER rate;
        QueryPerformanceFrequency(&rate);
        return 1.0 / static_cast<double>(rate.QuadPart);
    }();
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    return static_cast<double>(now.QuadPart) * each;
}

// What the first addon that has one has on that hand of the character being drawn
template <typename Kind>
const Kind* asked(std::map<unsigned, Kind> Asked::*of, int slot)
{
    for (const auto& [owner, all] : g_asked) {
        const auto one = (all.*of).find(g_index);
        if (one != (all.*of).end() && one->second.id == g_id && (one->second.slots >> slot & 1) != 0)
            return &one->second;
    }
    return nullptr;
}
const Trail* trail_of(int slot)
{
    const Trails* const trails = asked(&Asked::trails, slot);
    return trails != nullptr ? &trails->each[slot] : nullptr;
}

// On the curve through p1 and p2, p0 before and p3 after them (Catmull and Rom's): a swing is an arc, seen at a few points
Vec curve(const Vec& p0, const Vec& p1, const Vec& p2, const Vec& p3, float t)
{
    const float t2 = t * t, t3 = t2 * t;
    return p0 * (-0.5f * t3 + t2 - 0.5f * t) + p1 * (1.5f * t3 - 2.5f * t2 + 1.0f) + p2 * (-1.5f * t3 + 2.0f * t2 + 0.5f * t) + p3 * (0.5f * t3 - 0.5f * t2);
}

void send_trail(const Blade& blade, const Trail& trail)
{
    static std::vector<float> across;
    across.clear();
    const std::size_t n = blade.path.size();
    bool shows = false;
    const auto put = [&](const Vec& grip, const Vec& tip, double at, float bright, float way) {
        const float age = std::clamp(static_cast<float>((g_now - at) / trail.time), 0.0f, 1.0f);
        const float alpha = bright * std::min(trail.strength, 1.0f);
        shows = shows || alpha * (1.0f - age) > 0.01f;
        float one[VANACORE_GFX_TRAIL_FLOATS] = {grip.x, grip.y, grip.z, tip.x, tip.y, tip.z, 0, way, age};
        put_ink(one[6], ink(mix(trail.from, trail.to, age), alpha));
        across.insert(across.end(), std::begin(one), std::end(one));
    };
    for (std::size_t i = 0; i + 1 < n && across.size() < kMostAcross * VANACORE_GFX_TRAIL_FLOATS; ++i) {
        const Across &b = blade.path[i], &c = blade.path[i + 1], &a = i > 0 ? blade.path[i - 1] : b, &d = i + 2 < n ? blade.path[i + 2] : c;
        const int parts = n > 90 ? 1 : std::clamp(static_cast<int>(length(b.tip - c.tip) / 0.09f) + 1, 1, 10);
        for (int k = 0; k < parts; ++k) {
            const float t = static_cast<float>(k) / static_cast<float>(parts);
            put(curve(a.grip, b.grip, c.grip, d.grip, t), curve(a.tip, b.tip, c.tip, d.tip, t), b.at + (c.at - b.at) * t, b.bright + (c.bright - b.bright) * t, b.way + (c.way - b.way) * t);
        }
    }
    if (n < 2 || !shows)
        return;
    put(blade.path.back().grip, blade.path.back().tip, blade.path.back().at, blade.path.back().bright, blade.path.back().way);
    vanacore_gfx_trail(across.data(), static_cast<unsigned>(across.size() / VANACORE_GFX_TRAIL_FLOATS), 0.5f * trail.strength, trail.own, trail.style);
}

// The trail in the colours it has this frame
Trail coloured(Trail trail, const Saber* saber, int slot)
{
    const Glowing& glow = g_glowing[slot];
    if (trail.follow && saber != nullptr)
        trail.from = trail.to = saber->colour[slot];
    else if (trail.follow && glow.is && glow.colour.r < 0.0f)
        trail.own = slot + 1;
    else if (trail.follow && glow.is)
        trail.from = trail.to = glow.colour;
    return trail;
}

constexpr float kRound = 520.0f; // the way starts again after this, a whole number of each picture's length (d3d8_weapon_trails.h)

// grip, tip: where the part of the blade that leaves it starts and ends
void follow(Blade& blade, const Trail& trail, const Vec& grip, const Vec& tip, bool fresh)
{
    if (fresh)
        blade.path.clear();
    const float way = blade.path.empty() ? 0.0f : std::fmod(blade.path.front().way, kRound) + length(tip - blade.path.front().tip);
    if (!blade.path.empty() && way < blade.path.front().way)
        for (Across& across : blade.path)
            across.way -= kRound;
    blade.path.push_front({grip, tip, g_now, blade.bright, way});
    while (blade.path.size() > kMostPath || g_now - blade.path.back().at > trail.time)
        blade.path.pop_back();
    send_trail(blade, trail);
}

constexpr float kBladeFrom = 0.13f; // where a light saber's blade starts, yalms from the hand

float reach(const Saber& saber, int slot)
{
    const int shape = saber.shape[slot];
    return shape == weaponshapes::kPlain ? kBladeFrom + saber.length[slot] : weaponshapes::reach(shape, saber.length[slot]);
}

// Its hilt, lit by as much of the blade as is out; one with a mouth to each side has a short blade there too
void hilt(const Blade& blade, const Held& held, const Saber& saber, int slot, float w, float flicker)
{
    constexpr float kArms = 0.086f, kArmFrom = 0.05f, kArm = 0.15f; // (d3d8_weapon_hilts.h's: along the hilt, and out from it)
    const int design = saber.hilt[slot];
    if (design < 0 || !weaponshapes::hilted(saber.shape[slot]))
        return;
    const Vec& a = held.along;
    float one[VANACORE_GFX_HILT_FLOATS] = {held.grip.x, held.grip.y, held.grip.z, a.x, a.y, a.z, held.side.x, held.side.y, held.side.z,
                                           saber.width[slot], static_cast<float>(design), 0, blade.light * flicker * std::min(saber.strength[slot], 1.5f) / 1.5f};
    put_ink(one[11], ink(saber.colour[slot], 1));
    vanacore_gfx_hilts(one, 1);
    if (design != VANACORE_GFX_HILT_CROSS || blade.light <= 0.0f)
        return;
    const Colour& colour = saber.colour[slot];
    const std::uint32_t core = ink(mix(colour, {}, 0.88f), 1), round = ink(colour, 0.85f * flicker);
    for (const float way : {-1.0f, 1.0f}) {
        const Vec out = cross(unit(a), held.side) * (way * w), from = held.grip + a * kArms + out * kArmFrom, to = from + out * (kArm * blade.light);
        g_beams.add({from, to, 0.055f * w, 0.040f * w, VANACORE_GFX_BEAM_ADDED, 0.1f, round, round, 0.7f * saber.strength[slot] * flicker});
        g_beams.add({from, to, 0.016f * w, 0.010f * w, VANACORE_GFX_BEAM_OVER, 0.5f, core, core, 0});
    }
}

void light(Blade& blade, const Held& held, const Saber& saber, int slot, float dt)
{
    const Vec yalm = held.along;
    const float w = saber.width[slot] * length(yalm);
    blade.light = std::clamp(blade.light + (saber.lit[slot] ? dt : -dt) / 0.28f, 0.0f, 1.0f);
    const float flicker = 0.96f + 0.04f * static_cast<float>(std::sin(g_now * 61.0) * std::sin(g_now * 23.0 + slot));
    hilt(blade, held, saber, slot, w, flicker);
    if (saber.shape[slot] != weaponshapes::kPlain) {
        weaponshapes::show(saber.shape[slot], slot, {held.grip, held.along, held.side},
                           {saber.colour[slot], saber.length[slot], saber.width[slot], saber.strength[slot], blade.light, flicker, saber.hilt[slot] >= 0}, g_beams);
        return;
    }
    if (blade.light <= 0.0f)
        return;
    weaponelements::rod(slot, held.grip + yalm * kBladeFrom, held.grip + yalm * (kBladeFrom + saber.length[slot] * blade.light), 0.02f * w);
    const Colour colour = saber.colour[slot];
    const Vec from = held.grip + yalm * kBladeFrom, to = from + yalm * (saber.length[slot] * blade.light);
    g_beams.add({from, to, 0.085f * w, 0.075f * w, VANACORE_GFX_BEAM_ADDED, 0.1f, ink(colour, 0.85f * flicker), ink(colour, 0.85f * flicker), saber.strength[slot] * flicker});
    const std::uint32_t core = ink(mix(colour, {}, 0.88f), 1);
    g_beams.add({from, to, 0.026f * w, 0.021f * w, VANACORE_GFX_BEAM_OVER, 0.5f, core, core, 0});
}

constexpr float kFromHand = 0.12f; // a trail from the hand starts this far along the way from there to the tip

// The part of the weapon in that hand that leaves its trail, or of the light saber's blade
void leave(Blade& blade, const Held& held, const Trail& trail, const Saber* saber, int slot, bool fresh)
{
    const float start = trail.start, finish = trail.finish;
    if (saber != nullptr) {
        const float tip = reach(*saber, slot), first = tip * (saber->shape[slot] != weaponshapes::kPlain ? weaponshapes::edge(saber->shape[slot]) : kFromHand);
        const auto at = [&](float part) { return held.grip + held.along * (first + part * (tip - first)); };
        follow(blade, trail, at(std::max(start, 0.0f)), at(finish), fresh);
        return;
    }
    Held own = held;
    own.tip = std::max(own.tip, 0.3f); // (what's worn on a fist hardly goes past it)
    if (trail.length > 0.0f)
        own.tip = trail.length, own.lean = {};
    const float whole = own.tip - own.back, to = own.back + finish * whole;
    const float from = start < 0.0f ? std::min(kFromHand * own.tip, to - kShortest * whole) : own.back + start * whole;
    follow(blade, trail, own.at(from), own.at(to), fresh);
}

// What's in that hand this frame: the blade followed, and what's asked for on it given to the renderer
void hold(int slot)
{
    const Held& held = g_held[slot];
    Blade& blade = g_blades[g_index * kHeld + static_cast<unsigned>(slot)];
    if (blade.frame == g_frame && blade.id == g_id)
        return; // (a model drawn again in the frame)
    const float dt = static_cast<float>(g_now - blade.at);
    const bool fresh = blade.id != g_id || dt > 0.25f || (!blade.path.empty() && length(blade.path.front().grip - held.grip) > 4.0f);
    if (fresh)
        blade = {};
    const Trail* const trail = trail_of(slot);
    const Saber* const saber = asked(&Asked::sabers, slot);
    const Vec tip = held.along * (saber != nullptr ? reach(*saber, slot) : std::clamp(held.reach, 0.4f, 2.5f));
    if (!fresh && dt > 1e-4f) {
        const Vec velocity = (tip - blade.along) * (1.0f / dt);
        const float bright = std::clamp((length(velocity) - kCarried) / (kSwung - kCarried), 0.0f, 1.0f);
        blade.bright += (bright - blade.bright) * std::min(1.0f, dt * 40.0f);
        weaponsparks::blade(g_index, slot, {blade.grip, blade.grip + blade.along, blade.at}, {held.grip, held.grip + tip, g_now}, dt);
    }
    if (saber != nullptr)
        light(blade, held, *saber, slot, fresh ? 0.0f : dt);
    else
        blade.light = 0;
    if (trail != nullptr && (saber == nullptr || saber->lit[slot]))
        leave(blade, held, coloured(*trail, saber, slot), saber, slot, fresh);
    else
        blade.path.clear();
    blade.id = g_id, blade.frame = g_frame, blade.at = g_now, blade.grip = held.grip, blade.along = tip;
}

// ---- asked for ----

bool there(unsigned index, std::uint32_t& id)
{
    game::Entity entity;
    if (!game::entity(index, entity))
        return false;
    id = entity.id;
    return true;
}

void tidy(const std::string& owner)
{
    const auto one = g_asked.find(owner);
    if (one != g_asked.end() && one->second.trails.empty() && one->second.sabers.empty())
        g_asked.erase(one);
}

const char* read_one(lua_State* L, int options, Trail& trail)
{
    const char* wrong = nullptr;
    if (!read_colour(L, options, "color", trail.from))
        wrong = "color isn't '#RRGGBB'";
    trail.to = trail.from;
    if (!read_colour(L, options, "color2", trail.to))
        wrong = "color2 isn't '#RRGGBB'";
    read_number(L, options, "length", 0.1f, 5, trail.length);
    read_part(L, options, trail.start, trail.finish);
    read_number(L, options, "time", 0.05f, 2, trail.time);
    read_number(L, options, "strength", 0, 4, trail.strength);
    read_flag(L, options, "follow", trail.follow);
    lua_getfield(L, options, "style");
    if (!lua_isnil(L, -1)) {
        constexpr const char* kStyles[VANACORE_GFX_TRAIL_STREAM] = {"soft", "edge", "flame", "brush", "stars", "mirror",
                                                                   "ice", "wind", "stone", "lightning", "water", "light", "shadow"};
        const char* const asked = lua_type(L, -1) == LUA_TSTRING ? lua_tostring(L, -1) : "";
        trail.style = static_cast<int>(std::find_if(std::begin(kStyles), std::end(kStyles), [&](const char* one) { return std::strcmp(one, asked) == 0; }) - kStyles);
        if (trail.style == VANACORE_GFX_TRAIL_STREAM)
            wrong = "style isn't one there is";
    }
    lua_pop(L, 1);
    return wrong;
}

// A trail of its own for each hand in `pieces`, or one for its slots
const char* read(lua_State* L, Trails& trails)
{
    const char* wrong = nullptr;
    Trail one;
    if (read_pieces(L, 2, trails.slots, wrong, [&](int its, int slot) { return read_one(L, its, slot < kHeld ? trails.each[slot] : one); }))
        return wrong;
    trails.slots = read_slots(L, 2, wrong);
    if (wrong == nullptr)
        wrong = read_one(L, 2, one);
    std::fill(std::begin(trails.each), std::end(trails.each), one);
    return wrong;
}

// options[key] as one of those names; as it was when it isn't there. False when it's none of them
template <std::size_t N>
bool read_name(lua_State* L, const char* key, const char* const (&names)[N], int& value)
{
    lua_getfield(L, 2, key);
    const bool is = !lua_isnil(L, -1);
    const char* const asked = lua_type(L, -1) == LUA_TSTRING ? lua_tostring(L, -1) : "";
    std::size_t i = 0;
    while (is && i < N && std::strcmp(names[i], asked) != 0)
        ++i;
    if (is && i < N)
        value = static_cast<int>(i);
    lua_pop(L, 1);
    return i < N;
}

// options[key] as a hilt: one's name, true for the first of them or false for none; as it was when it isn't there. False when it's no hilt
bool read_hilt(lua_State* L, const char* key, int& hilt)
{
    constexpr const char* kHilts[VANACORE_GFX_HILTS] = {"classic", "curved", "necked", "dark", "ancient", "cross"};
    lua_getfield(L, 2, key);
    const bool plain = lua_isboolean(L, -1);
    if (plain)
        hilt = lua_toboolean(L, -1) != 0 ? VANACORE_GFX_HILT_CLASSIC : -1;
    lua_pop(L, 1);
    return plain || read_name(L, key, kHilts, hilt);
}

const char* read(lua_State* L, Saber& saber)
{
    const char* wrong = nullptr;
    saber.slots = read_slots(L, 2, wrong);
    saber.colour[kMain] = {0.25f, 0.6f, 1.0f};
    if (!read_colour(L, 2, "color", saber.colour[kMain]))
        wrong = "color isn't '#RRGGBB'";
    saber.colour[kSub] = saber.colour[kMain];
    if (!read_colour(L, 2, "color2", saber.colour[kSub]))
        wrong = "color2 isn't '#RRGGBB'";
    const auto each = [L](const char* key, const char* other, float least, float most, float (&value)[kHeld]) {
        read_number(L, 2, key, least, most, value[kMain]);
        value[kSub] = value[kMain];
        read_number(L, 2, other, least, most, value[kSub]);
    };
    each("length", "length2", 0.2f, 5, saber.length);
    each("width", "width2", 0.25f, 4, saber.width);
    each("strength", "strength2", 0, 4, saber.strength);
    read_number(L, 2, "resolution", 1, 4, saber.resolution);
    bool known = read_hilt(L, "hilt", saber.hilt[kMain]);
    saber.hilt[kSub] = saber.hilt[kMain];
    known = read_hilt(L, "hilt2", saber.hilt[kSub]) && known;
    if (!known)
        wrong = "hilt isn't one there is";
    known = read_name(L, "shape", weaponshapes::kNames, saber.shape[kMain]);
    saber.shape[kSub] = saber.shape[kMain];
    known = read_name(L, "shape2", weaponshapes::kNames, saber.shape[kSub]) && known;
    if (!known)
        wrong = "shape isn't one there is";
    read_flag(L, 2, "lit", saber.lit[kMain]);
    saber.lit[kSub] = saber.lit[kMain];
    read_flag(L, 2, "lit2", saber.lit[kSub]);
    return wrong;
}

// The trail's or the saber's whole Lua function
template <typename Kind>
int ask(lua_State* L, std::map<unsigned, Kind> Asked::*of, const char* name)
{
    const std::string& owner = lua_api::context(L).name;
    if (lua_isnoneornil(L, 1) && lua_isnoneornil(L, 2)) {
        if (const auto one = g_asked.find(owner); one != g_asked.end())
            (one->second.*of).clear();
        tidy(owner);
        return 0;
    }
    const auto number = luaL_checkinteger(L, 1);
    const unsigned index = number >= 0 ? static_cast<unsigned>(number) : ~0u;
    Kind kind;
    if (!lua_isnoneornil(L, 2)) {
        luaL_checktype(L, 2, LUA_TTABLE);
        if (const char* const wrong = read(L, kind))
            return luaL_error(L, "vana.world.%s: %s", name, wrong);
    }
    const bool is = there(index, kind.id);
    kind.slots &= (1u << kHeld) - 1;
    if (is && kind.slots != 0) {
        (g_asked[owner].*of)[index] = kind;
    } else if (const auto one = g_asked.find(owner); one != g_asked.end()) {
        (one->second.*of).erase(index);
        tidy(owner);
    }
    lua_pushboolean(L, is);
    return 1;
}

template <typename Kind>
void drop_gone(std::map<unsigned, Kind>& all)
{
    for (auto one = all.begin(); one != all.end();) {
        std::uint32_t id = 0;
        one = there(one->first, id) && id == one->second.id ? std::next(one) : all.erase(one);
    }
}

} // namespace

int lua_trail(lua_State* L)
{
    return ask(L, &Asked::trails, "trail");
}

int lua_saber(lua_State* L)
{
    return ask(L, &Asked::sabers, "saber");
}

void release(const std::string& owner)
{
    g_asked.erase(owner);
    weaponelements::release(owner);
    footprints::release(owner);
}

bool found(std::uintptr_t function)
{
    if (*reinterpret_cast<const std::uint8_t*>(function + kTakesPose) != kMovEax)
        return false;
    std::memcpy(&g_matrices, reinterpret_cast<const void*>(function + kTakesPose + 1), sizeof g_matrices);
    return true;
}

bool any()
{
    return !g_asked.empty() || weaponelements::any() || weaponsparks::any() || footprints::any();
}

void drawing(unsigned index, std::uint32_t id)
{
    g_index = index, g_id = id;
    for (Held& held : g_held)
        held.reach = 0;
    for (Glowing& glow : g_glowing)
        glow = {};
    if (g_sparked != g_frame && weaponsparks::any()) {
        g_sparked = g_frame;
        weaponsparks::draw(g_now);
    }
    footprints::drawing(index, id);
    g_struck = g_matrices != nullptr && weaponsparks::struck(index);
    weaponelements::drawing(index, id);
}

void flesh(std::uintptr_t mesh, int slot)
{
    if (g_id != 0 && g_matrices != nullptr && weaponelements::wants(slot))
        weaponelements::piece(mesh, slot, *g_matrices);
    if (g_id != 0 && g_matrices != nullptr && footprints::wants(slot))
        footprints::feet(mesh, *g_matrices);
    if (g_struck && g_id != 0)
        weaponsparks::flesh(g_index, mesh, *g_matrices);
}

void drawn()
{
    for (int slot = 0; g_id != 0 && slot < kHeld; ++slot)
        if (g_held[slot].reach > 0.0f)
            hold(slot);
    weaponelements::drawn(g_now);
    footprints::drawn(g_now);
    g_beams.send();
    if (g_struck)
        weaponsparks::standing(g_index, g_now);
    g_id = 0, g_struck = false;
}

bool held(std::uintptr_t mesh, int slot, const Colour* glow)
{
    if (g_id == 0 || slot >= kHeld || g_matrices == nullptr)
        return false;
    const bool saber = asked(&Asked::sabers, slot) != nullptr;
    const Trail* const trail = trail_of(slot);
    if (!saber && weaponelements::wants(slot))
        weaponelements::piece(mesh, slot, *g_matrices);
    if (!saber && trail == nullptr && !weaponsparks::waiting(g_index))
        return false;
    const Shape* const shape = shape_of(mesh);
    Held held;
    if (shape == nullptr || !place(*shape, held))
        return false; // (drawn as it is)
    Held& longest = g_held[slot];
    if (longest.reach > 0.0f)
        held.back = std::min(held.back, longest.back), held.tip = std::max(held.tip, longest.tip);
    if (held.reach > longest.reach)
        longest = held;
    longest.back = held.back, longest.tip = held.tip;
    if (glow != nullptr)
        g_glowing[slot].is = true, g_glowing[slot].colour = *glow;
    if (!saber && trail != nullptr && trail->follow && glow != nullptr && glow->r < 0.0f) {
        vanacore_gfx_weapon_own(slot + 1, g_glowing[slot].own ? 1 : 0);
        g_glowing[slot].own = true;
    }
    return saber;
}

bool part(std::uintptr_t mesh, int slot, float start, float finish, Vec& from, Vec& to)
{
    if (g_id == 0 || slot >= kHeld || g_matrices == nullptr)
        return false;
    const Shape* const shape = shape_of(mesh);
    Held held;
    if (shape == nullptr || !place(*shape, held))
        return false;
    // A weapon of several meshes is as long as they are together: those drawn before this one, and the frame before's
    Long& all = g_long[g_index * kHeld + static_cast<unsigned>(slot)];
    if (all.frame != g_frame)
        all.before = all.frame + 1 == g_frame && all.id == g_id ? all.now : Long::Ends{}, all.now = {}, all.frame = g_frame, all.id = g_id;
    all.now = {std::min(all.now.back, held.back), std::max(all.now.tip, held.tip)};
    const float back = std::min(all.now.back, all.before.back), whole = std::max(all.now.tip, all.before.tip) - back;
    from = held.grip + held.along * (back + start * whole), to = held.grip + held.along * (back + finish * whole);
    return whole > 0.01f;
}

int resolution()
{
    float most = 0;
    for (const auto& [owner, all] : g_asked)
        for (const auto& [index, saber] : all.sabers)
            most = std::max(most, saber.resolution);
    return static_cast<int>(most);
}

void on_frame()
{
    ++g_frame;
    g_now = seconds();
    weaponelements::on_frame(g_now);
    footprints::on_frame(g_now);
    for (auto one = g_asked.begin(); one != g_asked.end();) {
        drop_gone(one->second.trails);
        drop_gone(one->second.sabers);
        one = one->second.trails.empty() && one->second.sabers.empty() ? g_asked.erase(one) : std::next(one);
    }
    for (auto blade = g_blades.begin(); blade != g_blades.end();)
        blade = g_now - blade->second.at > 2.0 ? g_blades.erase(blade) : std::next(blade);
    for (auto one = g_long.begin(); one != g_long.end();)
        one = g_frame - one->second.frame > 2 ? g_long.erase(one) : std::next(one);
    if (g_now - g_measured > 3.0) // (another model may be loaded where one was)
        g_shapes.clear(), g_measured = g_now;
}

} // namespace vanacore::weaponfx
