#pragma once

#include <lua.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "../gfx/vanacore_gfx.h"

// What the glow on characters' weapons and armour (weaponglow.cpp), the light sabers and trails (weaponfx.cpp) and the sparks
// (weaponsparks.cpp) share: the pieces a character wears, points in the world, beams of light for the renderer, and reading the
// options of their vana.world functions
namespace vanacore::weaponparts {

enum Slot { kMain, kSub, kShield, kRanged, kFace, kHead, kBody, kHands, kLegs, kFeet, kSlots };
constexpr const char* kSlotNames[kSlots] = {"main", "sub", "shield", "ranged", "face", "head", "body", "hands", "legs", "feet"};
constexpr int kHeld = 2; // main and sub: the hands a blade is held in

inline int slot_named(const char* name)
{
    int slot = 0;
    while (slot < kSlots && std::strcmp(name, kSlotNames[slot]) != 0)
        ++slot;
    return slot;
}

struct Vec {
    float x = 0, y = 0, z = 0; // as the game draws it: y is the height, down
};
inline Vec operator+(const Vec& a, const Vec& b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline Vec operator-(const Vec& a, const Vec& b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline Vec operator*(const Vec& a, float k) { return {a.x * k, a.y * k, a.z * k}; }
inline float length(const Vec& a) { return std::sqrt(a.x * a.x + a.y * a.y + a.z * a.z); }
inline float dot(const Vec& a, const Vec& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline Vec cross(const Vec& a, const Vec& b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline Vec unit(const Vec& a)
{
    const float l = length(a);
    return l > 1e-6f ? a * (1.0f / l) : Vec{0, -1, 0};
}

struct Colour {
    float r = 1, g = 1, b = 1;
};
inline Colour mix(const Colour& a, const Colour& b, float k) { return {a.r + (b.r - a.r) * k, a.g + (b.g - a.g) * k, a.b + (b.b - a.b) * k}; }
// ... and how much of it, 0xAARRGGBB. The renderer takes its bits among floats (put_ink), and it's never a float by itself: a 32-bit
// build returns those through the x87, which changes the bits of a NaN, as a whole colour's are
inline std::uint32_t ink(const Colour& c, float alpha)
{
    const auto part = [](float v) { return static_cast<std::uint32_t>(std::clamp(v, 0.0f, 1.0f) * 255.0f + 0.5f); };
    return part(alpha) << 24 | part(c.r) << 16 | part(c.g) << 8 | part(c.b);
}
inline void put_ink(float& to, std::uint32_t ink)
{
    std::memcpy(&to, &ink, sizeof to);
}

// A beam or rod as vanacore_gfx_beams takes it
struct Beam {
    Vec from, to;
    float r0 = 0, r1 = 0;     // its radius at each
    int kind = VANACORE_GFX_BEAM_ADDED;
    float whole = 0;          // how much of it from the middle out doesn't fade
    std::uint32_t ink0 = 0, ink1 = 0; // its colour at each: ink()
    float glow = 0;
};

// Beams gathered for one call of vanacore_gfx_beams
class Beams {
public:
    void add(const Beam& b)
    {
        float beam[VANACORE_GFX_BEAM_FLOATS] = {b.from.x, b.from.y, b.from.z, b.to.x, b.to.y, b.to.z, b.r0, b.r1, static_cast<float>(b.kind), b.whole, 0, 0, b.glow};
        put_ink(beam[10], b.ink0), put_ink(beam[11], b.ink1);
        all_.insert(all_.end(), std::begin(beam), std::end(beam));
    }
    void send()
    {
        if (!all_.empty())
            vanacore_gfx_beams(all_.data(), static_cast<unsigned>(all_.size() / VANACORE_GFX_BEAM_FLOATS));
        all_.clear();
    }

private:
    std::vector<float> all_;
};

// ---- options ----

// options[key] as a colour, '#RRGGBB'; as it was when it isn't there. False when it's something else
inline bool read_colour(lua_State* L, int options, const char* key, Colour& colour)
{
    lua_getfield(L, options, key);
    bool ok = lua_isnil(L, -1) != 0;
    if (lua_type(L, -1) == LUA_TSTRING) {
        const char* hex = lua_tostring(L, -1);
        hex += *hex == '#';
        char* end = nullptr;
        const unsigned long rgb = std::strtoul(hex, &end, 16);
        ok = end - hex == 6 && *end == '\0';
        if (ok)
            colour = {static_cast<float>(rgb >> 16 & 0xFF) / 255.0f, static_cast<float>(rgb >> 8 & 0xFF) / 255.0f, static_cast<float>(rgb & 0xFF) / 255.0f};
    }
    lua_pop(L, 1);
    return ok;
}

// options[key] as a number from least to most (a NaN is least); as it was when it isn't one
inline void read_number(lua_State* L, int options, const char* key, float least, float most, float& value)
{
    lua_getfield(L, options, key);
    if (lua_type(L, -1) == LUA_TNUMBER) {
        const float asked = static_cast<float>(lua_tonumber(L, -1));
        value = asked > least ? std::min(asked, most) : least;
    }
    lua_pop(L, 1);
}

inline void read_flag(lua_State* L, int options, const char* key, bool& value)
{
    lua_getfield(L, options, key);
    if (!lua_isnil(L, -1))
        value = lua_toboolean(L, -1) != 0;
    lua_pop(L, 1);
}

// options' `start` and `finish`: the part of what's held that has it, from 0, the end by the hand, to 1, its tip. As they were when they
// aren't there; the end is at least kShortest past the start
constexpr float kShortest = 0.05f;
inline void read_part(lua_State* L, int options, float& start, float& finish)
{
    read_number(L, options, "start", 0, 1 - kShortest, start);
    read_number(L, options, "finish", kShortest, 1, finish);
    finish = std::max(finish, start + kShortest);
}

// The slots an options table names, a bit each, main and sub without any; what's wrong with them in `wrong`
inline unsigned read_slots(lua_State* L, int options, const char*& wrong)
{
    unsigned slots = 0;
    lua_getfield(L, options, "slots");
    if (lua_isnil(L, -1))
        slots = 1u << kMain | 1u << kSub;
    else if (lua_type(L, -1) != LUA_TTABLE)
        wrong = "slots isn't a list";
    const int n = lua_type(L, -1) == LUA_TTABLE ? static_cast<int>(lua_objlen(L, -1)) : 0;
    for (int i = 1; i <= n && wrong == nullptr; ++i) {
        lua_rawgeti(L, -1, i);
        const int slot = lua_type(L, -1) == LUA_TSTRING ? slot_named(lua_tostring(L, -1)) : kSlots;
        if (slot < kSlots)
            slots |= 1u << slot;
        else
            wrong = "a slot isn't 'main', 'sub', 'shield', 'ranged', 'face', 'head', 'body', 'hands', 'legs' or 'feet'";
        lua_pop(L, 1);
    }
    lua_pop(L, 1);
    return slots;
}

// The options table's `pieces`, a table of its own for each piece: read(its place on the stack, slot) says what's wrong with one, or
// NULL. False without any
template <typename Read>
bool read_pieces(lua_State* L, int options, unsigned& slots, const char*& wrong, const Read& read)
{
    lua_getfield(L, options, "pieces");
    const bool given = !lua_isnil(L, -1);
    if (given && lua_type(L, -1) != LUA_TTABLE)
        wrong = "pieces isn't a table";
    for (int slot = 0; given && wrong == nullptr && slot < kSlots; ++slot) {
        lua_getfield(L, -1, kSlotNames[slot]);
        if (lua_type(L, -1) == LUA_TTABLE) {
            slots |= 1u << slot;
            wrong = read(lua_gettop(L), slot);
        }
        lua_pop(L, 1);
    }
    lua_pop(L, 1);
    return given;
}

} // namespace vanacore::weaponparts
