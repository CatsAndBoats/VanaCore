#include "footprints.hpp"

#include <windows.h>

#include <deque>
#include <map>
#include <unordered_map>

#include "footground.hpp"
#include "footmotes.hpp"
#include "game.hpp"
#include "image.hpp"
#include "lua_api.hpp"
#include "weaponbody.hpp"
#include "weaponparts.hpp"

namespace vanacore::footprints {
namespace {

using namespace weaponparts;
using footmotes::Print;

constexpr const char* kShapes[VANACORE_GFX_PRINT_RING] = {"boots", "feet", "paws", "chocobo", "claws", "hooves", "hearts",
                                                          "stars", "flowers", "skulls", "snowflakes", "notes", "crystals", "moons"};
constexpr std::size_t kMostEach = 160, kMostAll = 900; // prints on the ground, a character's and everyone's
constexpr float kEach = 0.022f; // seconds between two looks at a foot: closer, and what's a still pose and what's a still foot is a guess
constexpr float kClosest = 0.12f; // a foot put down again no farther than this from its last print is on that one still

struct Look {
    std::uint32_t id = 0; // whose: the server id the character had when it was asked for
    int picture = VANACORE_GFX_PRINT_BOOT;
    Colour colour = {0.35f, 0.75f, 1.0f};
    bool rainbow = false, paint = false;
    float size = 1, strength = 1, life = 8;
    int effect = footmotes::kNone;
};
std::map<std::string, std::map<unsigned, Look>> g_asked; // each addon's, by target index

// ---- a player's own pictures ----

struct Own {
    std::string path;
    double used = 0;
};
Own g_own[VANACORE_GFX_PRINTS_OWN];
double g_now = 0;

// A PNG's size from its first bytes, before any of it is decoded; false when it isn't one, or it's too large to
bool is_small_png(const std::string& path)
{
    std::uint8_t head[24] = {};
    std::FILE* file = nullptr;
    if (fopen_s(&file, path.c_str(), "rb") != 0 || file == nullptr)
        return false;
    const bool whole = std::fread(head, 1, sizeof head, file) == sizeof head;
    std::fclose(file);
    constexpr std::uint8_t kPng[8] = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
    const auto number = [&](int at) { return static_cast<unsigned>(head[at]) << 24 | static_cast<unsigned>(head[at + 1]) << 16 | static_cast<unsigned>(head[at + 2]) << 8 | head[at + 3]; };
    return whole && std::memcmp(head, kPng, sizeof kPng) == 0 && number(16) - 1 < 2048 && number(20) - 1 < 2048;
}

// The picture fitted into the renderer's square, its own shape kept, clear round it
std::vector<unsigned> fitted(const image::Pixels& from)
{
    constexpr int kSize = VANACORE_GFX_PRINT_SIZE;
    std::vector<unsigned> out(static_cast<std::size_t>(kSize) * kSize);
    const float each = static_cast<float>(std::max(from.width, from.height)) / static_cast<float>(kSize - 8); // (a clear edge, for its smaller sizes)
    const float left = 0.5f * (static_cast<float>(from.width) - each * kSize), top = 0.5f * (static_cast<float>(from.height) - each * kSize);
    float mean[4] = {0, 0, 0, 1e-6f};
    const auto part = [&](int at, float start, int most, int& a, int& b) {
        a = static_cast<int>(std::floor(start + each * static_cast<float>(at))), b = std::max(a + 1, static_cast<int>(std::floor(start + each * static_cast<float>(at + 1))));
        return b > 0 && a < most;
    };
    for (int pass = 0; pass < 2; ++pass) // (what's clear takes the picture's mean colour: it shows at its edge from far off)
        for (int i = 0; i < kSize * kSize; ++i) {
            int x0 = 0, x1 = 0, y0 = 0, y1 = 0;
            float sum[4] = {};
            if (part(i % kSize, left, from.width, x0, x1) && part(i / kSize, top, from.height, y0, y1))
                for (int y = std::max(y0, 0); y < std::min(y1, from.height); ++y)
                    for (int x = std::max(x0, 0); x < std::min(x1, from.width); ++x) {
                        const std::uint32_t p = from.argb[static_cast<std::size_t>(y) * static_cast<std::size_t>(from.width) + static_cast<std::size_t>(x)];
                        const float a = static_cast<float>(p >> 24);
                        for (int c = 0; c < 3; ++c)
                            sum[c] += a * static_cast<float>(p >> (16 - 8 * c) & 0xFF);
                        sum[3] += a;
                    }
            for (int c = 0; pass == 0 && c < 4; ++c)
                mean[c] += sum[c];
            if (pass == 0)
                continue;
            const float* const ink = sum[3] > 0 ? sum : mean;
            const float all = static_cast<float>(std::max((x1 - x0) * (y1 - y0), 1));
            out[static_cast<std::size_t>(i)] = static_cast<unsigned>(std::min(255.0f, sum[3] / all + 0.5f)) << 24 | static_cast<unsigned>(ink[0] / ink[3]) << 16 |
                                               static_cast<unsigned>(ink[1] / ink[3]) << 8 | static_cast<unsigned>(ink[2] / ink[3]);
        }
    return out;
}

// The renderer's place for the picture in that file, loaded the first time; below 0 when it can't be
int own_picture(const std::string& path)
{
    Own* oldest = &g_own[0];
    for (Own& one : g_own) {
        if (one.path == path) {
            one.used = g_now;
            return static_cast<int>(&one - g_own);
        }
        if (one.used < oldest->used)
            oldest = &one;
    }
    image::Pixels pixels;
    wchar_t wide[MAX_PATH * 2] = {}; // (as vana.fs takes paths)
    MultiByteToWideChar(CP_ACP, 0, path.c_str(), -1, wide, MAX_PATH * 2 - 1);
    if (!is_small_png(path) || !image::decode_file(wide, pixels) || pixels.width <= 0 || pixels.height <= 0)
        return -1;
    const int slot = static_cast<int>(oldest - g_own);
    vanacore_gfx_print_picture(static_cast<unsigned>(slot), fitted(pixels).data());
    *oldest = {path, g_now};
    return slot;
}

// ---- the prints on the ground ----

std::map<unsigned, std::deque<Print>> g_prints; // by target index, oldest first
std::size_t g_all = 0;

// ---- the feet ----

struct Foot {
    std::vector<Vec> points; // of its mesh, as they stood the last time
    std::vector<std::uint16_t> sole; // which of them its sole is: what was near the ground when most of it was
    bool up = false;         // it has been lifted, or swung, since its last print
    bool known = false;      // it has stood once, all of its sole down: from then on what its sole is is known
    double landed = 0;
    float slowest = 0;
    bool settling = false;   // its last print goes with it still: it has only just come down
    float length = 0;        // heel to toe, by that sole
    float aside = 0;         // how far it is to the character's right, over a while
};
struct Walker {
    std::uint32_t id = 0;
    Foot feet[2];
    Vec root;
    double at = 0;
    float speed = 0; // over the ground
    float hue = 0;
};
std::unordered_map<unsigned, Walker> g_walkers;

// The model being drawn, and its feet: a pair is one mesh and its mirror image
unsigned g_index = 0;
const Look* g_look = nullptr;
Vec g_root;
weaponbody::Body g_soles[2];

float level(const Vec& a) { return std::sqrt(a.x * a.x + a.z * a.z); }

// How fast the part of it nearest the ground goes over it, yalms a second: what stands still does, however the rest of it turns
float sliding(const Foot& foot, const std::vector<Vec>& points, float lowest, float dt)
{
    Vec sum;
    float n = 0;
    for (std::size_t i = 0; i < points.size() && points.size() == foot.points.size(); ++i)
        if (points[i].y > lowest - 0.05f)
            sum = sum + (points[i] - foot.points[i]), ++n;
    return n > 0 && dt > 1e-4f ? level(sum) / (n * dt) : 0.0f;
}

struct Sole {
    Vec middle, ahead;
    float length = 0;
};
// Where the sole is and which way it points: the long way of those points, toes to the character's front
Sole sole_of(const std::vector<Vec>& points, const std::vector<std::uint16_t>& which, const Vec& front)
{
    Vec mean;
    float xx = 0, xz = 0, zz = 0;
    for (const std::uint16_t i : which)
        mean = mean + points[i];
    mean = mean * (1 / std::max(static_cast<float>(which.size()), 1.0f));
    for (const std::uint16_t i : which) {
        const Vec to = points[i] - mean;
        xx += to.x * to.x, xz += to.x * to.z, zz += to.z * to.z;
    }
    const float turn = 0.5f * std::atan2(2 * xz, xx - zz), wide = 0.5f * (xx + zz), apart = std::sqrt(0.25f * (xx - zz) * (xx - zz) + xz * xz);
    Sole sole;
    sole.ahead = {std::cos(turn), 0, std::sin(turn)};
    if (dot(sole.ahead, front) < 0)
        sole.ahead = sole.ahead * -1.0f;
    if (wide + apart < 1.5f * (wide - apart) || dot(sole.ahead, front) < 0.5f) // (as wide as it's long, or across it: no foot stands so)
        sole.ahead = front;
    float least = 1e9f, most = -1e9f;
    for (const std::uint16_t i : which) {
        const float along = dot(points[i] - mean, sole.ahead);
        least = std::min(least, along), most = std::max(most, along);
    }
    sole.middle = mean + sole.ahead * (0.5f * (least + most));
    sole.length = std::max(most - least, 0.0f);
    return sole;
}

// What's near the ground of it now is its sole, when that's more of it than was before. Its boot changed: found anew
Sole learn(Foot& foot, const std::vector<Vec>& points, float lowest, const Vec& front, bool down)
{
    static std::vector<std::uint16_t> low;
    if (foot.points.size() != points.size())
        foot.sole.clear(), foot.length = 0, foot.known = false;
    if (down || foot.sole.empty()) {
        low.clear();
        for (std::size_t i = 0; i < points.size(); ++i)
            if (points[i].y > lowest - 0.07f)
                low.push_back(static_cast<std::uint16_t>(i));
        const Sole now = sole_of(points, low, front);
        if (foot.sole.empty() || (now.length > foot.length * 1.02f && now.length < 0.9f))
            foot.sole = low, foot.length = down ? now.length : 0;
    }
    return sole_of(points, foot.sole, front);
}

// Pictures that look the same way round for both feet
bool either(int picture)
{
    return picture >= VANACORE_GFX_PRINT_NOTE;
}

void put(Print& print, const Foot& foot, const Sole& sole, const Look& look)
{
    Vec right = {-sole.ahead.z, 0, sole.ahead.x};
    if (!either(look.picture) && foot.aside < 0) // the left foot's: its big toe is to the right
        right = right * -1.0f;
    print.square = {{sole.middle.x, g_root.y, sole.middle.z}, sole.ahead, right, 0.5f * 1.12f * std::max(foot.length, 0.12f) * look.size};
    footground::lay(print.square, print.cuts);
}

Colour hue(float at)
{
    const auto part = [&](float off) { return std::clamp(std::fabs(std::fmod(at + off, 1.0f) * 6 - 3) - 1, 0.0f, 1.0f); };
    return {part(0), part(2.0f / 3), part(1.0f / 3)};
}

void land(Walker& walker, int side, const Sole& sole, const Look& look)
{
    Foot& foot = walker.feet[side];
    std::deque<Print>& all = g_prints[g_index];
    foot.up = false, foot.settling = true, foot.landed = g_now, foot.slowest = 1e9f;
    for (Print& print : all) // where it stood already?
        if (print.side == side && g_now < print.ends && level(print.square.middle - sole.middle) < kClosest * std::max(look.size, 1.0f) && dot(print.square.ahead, sole.ahead) > 0.85f) {
            print.ends = g_now + look.life, foot.settling = false;
            if (g_now - print.stepped > 0.6)
                print.stepped = g_now;
            return;
        }
    Print print;
    print.side = side, print.picture = look.picture, print.effect = look.effect, print.paint = look.paint;
    print.strength = look.strength, print.colour = look.rainbow ? hue(walker.hue) : look.colour;
    print.born = print.stepped = g_now, print.ends = g_now + look.life;
    static unsigned seed = 0;
    print.seed = ++seed;
    walker.hue = std::fmod(walker.hue + 0.085f, 1.0f);
    put(print, foot, sole, look);
    all.push_back(std::move(print)), ++g_all;
    if (all.size() > kMostEach)
        all.pop_front(), --g_all;
}

void step(Walker& walker, int side, const Vec& front, float dt, const Look& look)
{
    Foot& foot = walker.feet[side];
    weaponbody::Body& body = g_soles[side];
    body.done();
    if (body.empty()) {
        foot.points.clear();
        return;
    }
    const std::vector<Vec>& points = body.points();
    const float lowest = body.bottom(), high = g_root.y - lowest, slides = sliding(foot, points, lowest, dt);
    const bool goes = walker.speed > 0.5f, known = points.size() == foot.points.size();
    const bool down = known && high < 0.045f && slides < std::max(0.75f * walker.speed, 0.6f);
    const Sole sole = learn(foot, points, lowest, front, down);
    const Vec off = sole.middle - g_root;
    const float aside = off.z * front.x - off.x * front.z;
    foot.aside = known ? foot.aside + (aside - foot.aside) * 0.05f : aside;
    if (high > 0.07f || (goes && known && slides > 0.95f * walker.speed))
        foot.up = true, foot.settling = false, foot.known = foot.known || foot.length > 0;
    if (down && foot.up && foot.known)
        land(walker, side, sole, look);
    if (foot.settling && !g_prints[g_index].empty()) {
        // (it comes down on its heel, sliding: its print goes with it till it's flat and still)
        const bool on = down && g_now - foot.landed < 0.18 && slides <= foot.slowest + 0.5f;
        foot.slowest = std::min(foot.slowest, slides), foot.settling = on;
        std::deque<Print>& all = g_prints[g_index];
        const auto print = std::find_if(all.rbegin(), all.rend(), [&](const Print& one) { return one.side == side; });
        if (on && print != all.rend())
            put(*print, foot, sole, look);
    }
    foot.points = points;
}

// ---- given to the renderer ----

std::vector<float> g_out;

void show(const Print& print, float shows)
{
    const float strength = print.strength, share = shows * std::min(strength, 1.0f);
    const float k = print.paint ? 1.0f : std::max(strength, 1.0f), glow = print.paint ? -1.0f : 0.75f * strength * shows;
    const std::uint32_t colour = ink({print.colour.r * k, print.colour.g * k, print.colour.b * k}, share);
    for (const footground::Cut& cut : print.cuts)
        footmotes::triangle(cut, colour, print.picture, glow, g_out);
}

// How much of it there is: it comes at once, and goes over its last third
float shows(const Print& print)
{
    const double left = print.ends - g_now, whole = print.ends - print.born;
    const float in = std::clamp(static_cast<float>((g_now - print.born) / 0.07), 0.0f, 1.0f), out = std::clamp(static_cast<float>(left / std::max(0.35 * whole, 0.3)), 0.0f, 1.0f);
    return in * out * (2 - out);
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

// options[key] as one of those names; as it was when it isn't there. False when it's none of them
template <std::size_t N>
bool read_name(lua_State* L, const char* key, const char* const (&names)[N], int& value)
{
    lua_getfield(L, 2, key);
    const bool is = !lua_isnil(L, -1);
    const char* const asked = lua_type(L, -1) == LUA_TSTRING ? lua_tostring(L, -1) : "";
    const auto one = std::find_if(std::begin(names), std::end(names), [&](const char* name) { return std::strcmp(name, asked) == 0; });
    if (is && one != std::end(names))
        value = static_cast<int>(one - std::begin(names));
    lua_pop(L, 1);
    return !is || one != std::end(names);
}

const char* read(lua_State* L, Look& look)
{
    const char* wrong = nullptr;
    if (!read_colour(L, 2, "color", look.colour))
        wrong = "color isn't '#RRGGBB'";
    if (!read_name(L, "shape", kShapes, look.picture))
        wrong = "shape isn't one there is";
    if (!read_name(L, "effect", footmotes::kNames, look.effect))
        wrong = "effect isn't one there is";
    read_flag(L, 2, "rainbow", look.rainbow);
    read_flag(L, 2, "paint", look.paint);
    read_number(L, 2, "size", 0.25f, 4, look.size);
    read_number(L, 2, "strength", 0, 3, look.strength);
    read_number(L, 2, "life", 1, 60, look.life);
    lua_getfield(L, 2, "picture");
    if (wrong == nullptr && lua_type(L, -1) == LUA_TSTRING) {
        const int own = own_picture(lua_tostring(L, -1));
        look.picture = own >= 0 ? VANACORE_GFX_PRINTS + own : look.picture;
        if (own < 0)
            wrong = "picture isn't a PNG that can be read, 2048 pixels or less each way";
    }
    lua_pop(L, 1);
    return wrong;
}

// Those of one who isn't asked for any more: gone in a moment, and not at a stroke
void let_go(unsigned index)
{
    if (const auto one = g_prints.find(index); one != g_prints.end())
        for (Print& print : one->second)
            print.ends = std::min(print.ends, g_now + 0.6);
}

void forget()
{
    g_prints.clear(), g_walkers.clear();
    g_all = 0;
}

int g_zone = 0;
bool g_moves = false;

} // namespace

int lua_footprints(lua_State* L)
{
    const std::string& owner = lua_api::context(L).name;
    if (lua_isnoneornil(L, 1) && lua_isnoneornil(L, 2)) {
        release(owner);
        return 0;
    }
    const auto number = luaL_checkinteger(L, 1);
    const unsigned index = number >= 0 ? static_cast<unsigned>(number) : ~0u;
    Look look;
    const bool asks = !lua_isnoneornil(L, 2);
    if (asks) {
        luaL_checktype(L, 2, LUA_TTABLE);
        if (const char* const wrong = read(L, look))
            return luaL_error(L, "vana.world.footprints: %s", wrong);
    }
    const bool is = there(index, look.id);
    if (is && asks) {
        g_asked[owner][index] = look;
    } else if (const auto one = g_asked.find(owner); one != g_asked.end()) {
        if (one->second.erase(index) != 0)
            let_go(index);
        if (one->second.empty())
            g_asked.erase(one);
    }
    lua_pushboolean(L, is);
    return 1;
}

void release(const std::string& owner)
{
    const auto one = g_asked.find(owner);
    if (one == g_asked.end())
        return;
    for (const auto& [index, look] : one->second)
        let_go(index);
    g_asked.erase(one);
}

bool any()
{
    return !g_asked.empty() || g_all != 0;
}

void ground(int zone, bool moves)
{
    if (zone != g_zone || moves != g_moves)
        forget();
    g_zone = zone, g_moves = moves;
    footground::update(any() && !moves ? zone : 0);
}

void drawing(unsigned index, std::uint32_t id)
{
    g_index = index, g_look = nullptr;
    g_soles[0].clear(), g_soles[1].clear();
    for (const auto& [owner, all] : g_asked) // (two addons on one character: the first)
        if (const auto one = all.find(index); g_look == nullptr && !g_moves && one != all.end() && one->second.id == id)
            g_look = &one->second;
}

bool wants(int slot)
{
    return g_look != nullptr && slot == kFeet;
}

void feet(std::uintptr_t mesh, const float (*matrices)[16])
{
    g_root = {matrices[0][12], matrices[0][13], matrices[0][14]};
    g_soles[0].add_side(mesh, matrices, false);
    g_soles[1].add_side(mesh, matrices, true);
}

void drawn(double now)
{
    game::Entity entity;
    if (g_look == nullptr || (g_soles[0].empty() && g_soles[1].empty()) || !game::entity(g_index, entity))
        return;
    g_now = now;
    if (const Vec at = {entity.x, entity.z, entity.y}; !(length(g_root - at) < 1.5f)) // (where the model stands, or, if that isn't as known, its owner)
        g_root = at;
    Walker& walker = g_walkers[g_index];
    const float dt = static_cast<float>(now - walker.at);
    if (walker.id == g_look->id && dt < kEach)
        return;
    if (walker.id != g_look->id || !(dt < 0.3f) || length(walker.root - g_root) > 4.0f) {
        const float at = walker.id == g_look->id ? walker.hue : 0;
        walker = {}, walker.hue = at;
    } else if (dt > 1e-4f) {
        walker.speed += (std::min(level(g_root - walker.root) / dt, 30.0f) - walker.speed) * std::min(1.0f, dt * 15);
    }
    walker.id = g_look->id, walker.at = now, walker.root = g_root;
    const Vec front = {std::cos(entity.heading), 0, -std::sin(entity.heading)};
    for (int side = 0; side < 2; ++side)
        step(walker, side, front, dt, *g_look);
    g_look = nullptr;
}

void draw()
{
    if (g_all == 0)
        return;
    const double now = g_now;
    int motes = 0;
    for (auto one = g_prints.begin(); one != g_prints.end();) {
        std::deque<Print>& all = one->second;
        for (auto print = all.begin(); print != all.end();)
            if (now >= print->ends)
                print = all.erase(print), --g_all;
            else
                ++print;
        for (auto print = all.rbegin(); print != all.rend(); ++print) { // (the newest first: they've the motes, if there are too many)
            const float much = shows(*print);
            show(*print, much);
            motes += footmotes::show(*print, now, much, motes, g_out);
        }
        one = all.empty() ? g_prints.erase(one) : std::next(one);
    }
    if (!g_out.empty())
        vanacore_gfx_prints(g_out.data(), static_cast<unsigned>(g_out.size() / VANACORE_GFX_PRINT_FLOATS));
    g_out.clear();
    footmotes::send();
    while (g_all > kMostAll && !g_prints.empty()) { // (the longest trail's oldest)
        const auto most = std::max_element(g_prints.begin(), g_prints.end(), [](const auto& a, const auto& b) { return a.second.size() < b.second.size(); });
        most->second.pop_front(), --g_all;
    }
}

void on_frame(double now)
{
    g_now = now;
    for (auto addon = g_asked.begin(); addon != g_asked.end();) {
        for (auto one = addon->second.begin(); one != addon->second.end();) {
            std::uint32_t id = 0;
            one = there(one->first, id) && id == one->second.id ? std::next(one) : addon->second.erase(one);
        }
        addon = addon->second.empty() ? g_asked.erase(addon) : std::next(addon);
    }
    for (auto walker = g_walkers.begin(); walker != g_walkers.end();)
        walker = now - walker->second.at > 2.0 ? g_walkers.erase(walker) : std::next(walker);
}

} // namespace vanacore::footprints
