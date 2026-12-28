#include "weaponfx.hpp"

#include <windows.h>

#include <deque>
#include <map>
#include <unordered_map>

#include "game.hpp"
#include "log.hpp"
#include "lua_api.hpp"
#include "weaponparts.hpp"
#include "weaponsparks.hpp"

namespace vanacore::weaponfx {
namespace {

using namespace weaponparts;

struct Trail {
    std::uint32_t id = 0; // whose: the server id the character had when it was asked for
    unsigned slots = 0;   // a bit each, of the hands
    Colour from, to;      // as it starts, and as it fades
    float length = 1.1f, time = 0.3f, strength = 1;
};
struct Saber {
    std::uint32_t id = 0;
    unsigned slots = 0;
    Colour colour[kHeld]; // each hand's
    float length = 1.1f, width = 1, strength = 1.5f, resolution = 2;
    bool hilt = true, lit = true;
};
struct Asked { // by target index
    std::map<unsigned, Trail> trails;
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
    Vec along;
    float reach = 0;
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

// The vertex farthest from the hand is the tip. A weapon lies along one of its bone's axes: that axis, when the tip is near it, so an
// axe's head or a scythe's blade doesn't tilt it
void measure(std::uintptr_t mesh, Shape& shape)
{
    __try {
        const auto flags = *reinterpret_cast<const std::uint16_t*>(mesh + kFlags);
        const unsigned count = **reinterpret_cast<const std::uint16_t* const*>(mesh + kCounts);
        const unsigned first = **reinterpret_cast<const std::uint16_t* const*>(mesh + kReferences) & 0x7Fu;
        shape.bone = (flags & kBonesListed) != 0 ? (*reinterpret_cast<const std::uint16_t* const*>(mesh + kBones))[first] : first;
        const auto* at = static_cast<const std::uint8_t*>(shape.vertices);
        const std::size_t stride = (flags & kNoNormals) != 0 ? 12 : 24;
        for (unsigned i = 0; i < count; ++i, at += stride) {
            Vec v;
            std::memcpy(&v, at, sizeof v);
            if (const float l = length(v); l > shape.reach && l < 12.0f)
                shape.reach = l, shape.along = v;
        }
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
    float reach = 0; // its own length: of a weapon's several meshes the longest is it
};

bool place(const Shape& shape, Held& out)
{
    __try {
        const float(*const matrices)[16] = g_matrices != nullptr ? *g_matrices : nullptr;
        if (matrices == nullptr)
            return false;
        const float* const m = matrices[shape.bone];
        const Vec a = shape.along;
        out.grip = {m[12], m[13], m[14]};
        out.along = {a.x * m[0] + a.y * m[4] + a.z * m[8], a.x * m[1] + a.y * m[5] + a.z * m[9], a.x * m[2] + a.y * m[6] + a.z * m[10]};
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
    out.reach = shape.reach;
    const float l = length(out.along), far_ = length(out.grip);
    return l > 0.05f && l < 20.0f && far_ < 1e5f; // (a NaN is neither)
}

// ---- the blades followed ----

struct Across { // where a blade was: its end by the hand and its tip
    Vec grip, tip;
    double at = 0;
    float bright = 0; // how much of a trail it leaves there: none while it's carried, all of it in a swing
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
    const auto put = [&](const Vec& grip, const Vec& tip, double at, float bright) {
        const float age = std::clamp(static_cast<float>((g_now - at) / trail.time), 0.0f, 1.0f);
        const float alpha = bright * (1.0f - age) * std::sqrt(1.0f - age) * std::min(trail.strength, 1.0f);
        shows = shows || alpha > 0.01f;
        float one[VANACORE_GFX_TRAIL_FLOATS] = {grip.x, grip.y, grip.z, tip.x, tip.y, tip.z};
        put_ink(one[6], ink(mix(trail.from, trail.to, age), alpha));
        across.insert(across.end(), std::begin(one), std::end(one));
    };
    for (std::size_t i = 0; i + 1 < n && across.size() < kMostAcross * VANACORE_GFX_TRAIL_FLOATS; ++i) {
        const Across &b = blade.path[i], &c = blade.path[i + 1], &a = i > 0 ? blade.path[i - 1] : b, &d = i + 2 < n ? blade.path[i + 2] : c;
        const int parts = n > 90 ? 1 : std::clamp(static_cast<int>(length(b.tip - c.tip) / 0.09f) + 1, 1, 10);
        for (int k = 0; k < parts; ++k) {
            const float t = static_cast<float>(k) / static_cast<float>(parts);
            put(curve(a.grip, b.grip, c.grip, d.grip, t), curve(a.tip, b.tip, c.tip, d.tip, t), b.at + (c.at - b.at) * t, b.bright + (c.bright - b.bright) * t);
        }
    }
    if (n < 2 || !shows)
        return;
    put(blade.path.back().grip, blade.path.back().tip, blade.path.back().at, blade.path.back().bright);
    vanacore_gfx_trail(across.data(), static_cast<unsigned>(across.size() / VANACORE_GFX_TRAIL_FLOATS), 0.5f * trail.strength);
}

// far_: how far from the hand the blade's tip is
void follow(Blade& blade, const Held& held, const Trail& trail, float far_, bool fresh)
{
    if (fresh)
        blade.path.clear();
    blade.path.push_front({held.grip + held.along * (0.12f * far_), held.grip + held.along * far_, g_now, blade.bright});
    while (blade.path.size() > kMostPath || g_now - blade.path.back().at > trail.time)
        blade.path.pop_back();
    send_trail(blade, trail);
}

constexpr float kBladeFrom = 0.13f; // where a light saber's blade starts, yalms from the hand

void light(Blade& blade, const Held& held, const Saber& saber, int slot, float dt)
{
    constexpr Colour kMetal{0.62f, 0.64f, 0.68f}, kGrip{0.12f, 0.12f, 0.14f};
    const Vec yalm = held.along;
    const float w = saber.width * length(yalm);
    blade.light = std::clamp(blade.light + (saber.lit ? dt : -dt) / 0.28f, 0.0f, 1.0f);
    if (saber.hilt) {
        g_beams.add({held.grip - yalm * 0.11f, held.grip + yalm * 0.10f, 0.021f * w, 0.021f * w, VANACORE_GFX_BEAM_ROD, 0, ink(kGrip, 1), ink(kGrip, 1), 0});
        g_beams.add({held.grip - yalm * 0.13f, held.grip - yalm * 0.10f, 0.026f * w, 0.026f * w, VANACORE_GFX_BEAM_ROD, 0, ink(kMetal, 1), ink(kMetal, 1), 0});
        g_beams.add({held.grip + yalm * 0.09f, held.grip + yalm * 0.14f, 0.025f * w, 0.029f * w, VANACORE_GFX_BEAM_ROD, 0, ink(kMetal, 1), ink(kMetal, 1), 0});
    }
    if (blade.light <= 0.0f)
        return;
    const Colour colour = saber.colour[slot];
    const float flicker = 0.96f + 0.04f * static_cast<float>(std::sin(g_now * 61.0) * std::sin(g_now * 23.0 + slot));
    const Vec from = held.grip + yalm * kBladeFrom, to = from + yalm * (saber.length * blade.light);
    g_beams.add({from, to, 0.085f * w, 0.075f * w, VANACORE_GFX_BEAM_ADDED, 0.1f, ink(colour, 0.85f * flicker), ink(colour, 0.85f * flicker), saber.strength * flicker});
    const std::uint32_t core = ink(mix(colour, {}, 0.88f), 1);
    g_beams.add({from, to, 0.026f * w, 0.021f * w, VANACORE_GFX_BEAM_OVER, 0.5f, core, core, 0});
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
    const Trail* const trail = asked(&Asked::trails, slot);
    const Saber* const saber = asked(&Asked::sabers, slot);
    const Vec tip = held.along * (saber != nullptr ? kBladeFrom + saber->length : std::clamp(held.reach, 0.4f, 2.5f));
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
    if (trail != nullptr && (saber == nullptr || saber->lit))
        follow(blade, held, *trail, saber != nullptr ? kBladeFrom + saber->length : trail->length, fresh);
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

const char* read(lua_State* L, Trail& trail)
{
    const char* wrong = nullptr;
    trail.slots = read_slots(L, 2, wrong);
    if (!read_colour(L, 2, "color", trail.from))
        wrong = "color isn't '#RRGGBB'";
    trail.to = trail.from;
    if (!read_colour(L, 2, "color2", trail.to))
        wrong = "color2 isn't '#RRGGBB'";
    read_number(L, 2, "length", 0.1f, 5, trail.length);
    read_number(L, 2, "time", 0.05f, 2, trail.time);
    read_number(L, 2, "strength", 0, 4, trail.strength);
    return wrong;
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
    read_number(L, 2, "length", 0.2f, 5, saber.length);
    read_number(L, 2, "width", 0.25f, 4, saber.width);
    read_number(L, 2, "strength", 0, 4, saber.strength);
    read_number(L, 2, "resolution", 1, 4, saber.resolution);
    read_flag(L, 2, "hilt", saber.hilt);
    read_flag(L, 2, "lit", saber.lit);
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
    return !g_asked.empty() || weaponsparks::any();
}

void drawing(unsigned index, std::uint32_t id)
{
    g_index = index, g_id = id;
    for (Held& held : g_held)
        held.reach = 0;
    if (g_sparked != g_frame && weaponsparks::any()) {
        g_sparked = g_frame;
        weaponsparks::draw(g_now);
    }
    g_struck = g_matrices != nullptr && weaponsparks::struck(index);
}

void flesh(std::uintptr_t mesh)
{
    if (g_struck && g_id != 0)
        weaponsparks::flesh(g_index, mesh, *g_matrices);
}

void drawn()
{
    for (int slot = 0; g_id != 0 && slot < kHeld; ++slot)
        if (g_held[slot].reach > 0.0f)
            hold(slot);
    g_beams.send();
    if (g_struck)
        weaponsparks::standing(g_index, g_now);
    g_id = 0, g_struck = false;
}

bool held(std::uintptr_t mesh, int slot)
{
    if (g_id == 0 || slot >= kHeld || g_matrices == nullptr)
        return false;
    const bool saber = asked(&Asked::sabers, slot) != nullptr;
    if (!saber && asked(&Asked::trails, slot) == nullptr && !weaponsparks::waiting(g_index))
        return false;
    const Shape* const shape = shape_of(mesh);
    Held held;
    if (shape == nullptr || !place(*shape, held))
        return false; // (drawn as it is)
    if (held.reach > g_held[slot].reach)
        g_held[slot] = held;
    return saber;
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
    for (auto one = g_asked.begin(); one != g_asked.end();) {
        drop_gone(one->second.trails);
        drop_gone(one->second.sabers);
        one = one->second.trails.empty() && one->second.sabers.empty() ? g_asked.erase(one) : std::next(one);
    }
    for (auto blade = g_blades.begin(); blade != g_blades.end();)
        blade = g_now - blade->second.at > 2.0 ? g_blades.erase(blade) : std::next(blade);
    if (g_now - g_measured > 3.0) // (another model may be loaded where one was)
        g_shapes.clear(), g_measured = g_now;
}

} // namespace vanacore::weaponfx
