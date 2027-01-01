#include "weaponglow.hpp"

#include <windows.h>

#include <lua.hpp>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <cwchar>
#include <map>

#include "../gfx/vanacore_gfx.h"
#include "game.hpp"
#include "imports.hpp"
#include "log.hpp"
#include "lua_api.hpp"
#include "portrait.hpp"
#include "scan.hpp"
#include "text.hpp"
#include "weaponfx.hpp"
#include "weaponparts.hpp"

namespace vanacore::weaponglow {
namespace {

using namespace weaponparts;

struct Look {
    Colour colour; // r under 0: each part in its texture's own
    float strength = 1, size = 1;
    float start = 0, finish = 1; // the part of a weapon in either hand that has it: 0 the end by the hand, 1 its tip
};
struct Glow {
    std::uint32_t id = 0; // whose: the server id the character had when it was asked for
    unsigned slots = 0;   // a bit each
    Look looks[kSlots];   // those slots'
    float resolution = 0; // 1 to 4 as asked, 0 the usual
};

using Glows = std::map<unsigned, Glow>; // by target index
std::map<std::string, Glows> g_addons;  // each addon's
Glows g_own;                            // VanaCore's own ([client] weaponglow, weaponglow.party), made anew each frame
bool g_self = false, g_party = false;
constexpr Look kOwn{{1.0f, 0.42f, 0.13f}, 1.5f, 1.0f}; // the look they have
Look g_self_look = kOwn;                               // the player's own character's, by its settings
const Look* g_now[kSlots]{};                           // the model being drawn's, NULL none
bool g_glows = false;                                  // whether it has any
int g_finer = 0;                                       // the blurs' level the renderer was last given
bool g_searched = false;

constexpr float kStrongest = 4.0f, kSmallest = 0.25f, kLargest = 3.0f;
constexpr int kUsual = 2; // the resolution without one asked for

// The game's draw of one mesh of a character (CatsEyeXI 0x1002DA20; retail's builds too, once in each): a thiscall on the mesh
// with 6 arguments, which skins it and makes all its draws. sub esp,50h; push ebx; push ebp; push esi; push edi; mov ebx,ecx;
// push 0; mov [esp+20h],ebx; call
constexpr char kDraw[] = "83 EC 50 53 55 56 57 8B D9 6A 00 89 5C 24 20 E8";
constexpr std::size_t kPrologue = 5; // sub esp,50h; push ebx; push ebp
constexpr std::uintptr_t kName = 0x20, kParent = 0x28; // a resource's name, and a handle to the directory it's in

struct Args { // passed on as they came: by value they lie on the stack as 6 of their own would
    std::uint32_t a[6];
};
using Draw = std::uint32_t(__fastcall*)(std::uintptr_t mesh, void* edx, Args args);
Draw g_draw = nullptr;

// Which piece of what's worn a mesh is. What's held says so in its own name in the DAT: the main hand's (a few hand-to-hand
// ones' too), the other hand's weapon, a shield, or a ranged weapon. A piece of armour, or a face with its hair, is in a directory
// of its file whose name starts with its place: 0 the body's, 1 the head's, 2 the hands', 3 the legs', 4 the feet's, 5 the
// face's, for every race. kSlots for anything else
int slot_of(std::uintptr_t mesh)
{
    char name[4];
    std::memcpy(name, reinterpret_cast<const void*>(mesh + kName), sizeof name);
    if (std::memcmp(name, "2hs ", 4) == 0)
        return kMain;
    if (std::memcmp(name, "wep", 3) == 0) {
        constexpr int kHeldBy[] = {kMain, kSub, kRanged, kShield};
        return name[3] >= '0' && name[3] <= '3' ? kHeldBy[name[3] - '0'] : name[3] == 's' ? kShield : kSlots;
    }
    const auto* const handle = *reinterpret_cast<const std::uintptr_t* const*>(mesh + kParent);
    const std::uintptr_t folder = handle != nullptr ? *handle : 0;
    const char place = folder != 0 && folder != mesh ? *reinterpret_cast<const char*>(folder + kName) : '\0';
    constexpr int kWorn[] = {kBody, kHead, kHands, kLegs, kFeet, kFace};
    return place >= '0' && place <= '5' ? kWorn[place - '0'] : kSlots;
}

// The mesh isn't drawn: as when the game itself finds nothing to draw in it, its two counts (the last arguments, pointers) 0
std::uint32_t undrawn(const Args& args)
{
    *reinterpret_cast<std::uint32_t*>(args.a[4]) = 0;
    *reinterpret_cast<std::uint32_t*>(args.a[5]) = 0;
    return 0;
}

// The look given to the renderer for the draws of this mesh, and which part of it has it
void light(std::uintptr_t mesh, int slot, const Look& look)
{
    vanacore_gfx_weapon_glow(look.colour.r, look.colour.g, look.colour.b, look.strength, look.size);
    Vec from, to;
    if (slot < kHeld && (look.start > 0.0f || look.finish < 1.0f) && weaponfx::part(mesh, slot, look.start, look.finish, from, to))
        vanacore_gfx_weapon_glow_part(from.x, from.y, from.z, to.x, to.y, to.z);
}

std::uint32_t __fastcall draw(std::uintptr_t mesh, void* edx, Args args)
{
    const int slot = g_glows || weaponfx::any() || portrait::is_drawing() ? slot_of(mesh) : kSlots;
    if (portrait::is_drawing())
        portrait::part(slot);
    const Look* const look = slot < kSlots ? g_now[slot] : nullptr;
    if (look != nullptr)
        light(mesh, slot, *look);
    if (slot < kHeld && weaponfx::held(mesh, slot, look != nullptr ? &look->colour : nullptr)) {
        if (look != nullptr)
            vanacore_gfx_weapon_glow(0, 0, 0, 0, 1);
        return undrawn(args); // (a light saber's in its place)
    }
    if (slot >= kHeld)
        weaponfx::flesh(mesh, slot);
    const std::uint32_t result = g_draw(mesh, edx, args);
    if (look != nullptr)
        vanacore_gfx_weapon_glow(0, 0, 0, 0, 1);
    return result;
}

void install()
{
    const HMODULE module = GetModuleHandleW(L"FFXiMain.dll");
    if (g_searched || module == nullptr)
        return;
    g_searched = true;
    const std::uintptr_t function = scan::find(module, kDraw);
    if (function == 0 || !imports::detour(reinterpret_cast<Draw>(function), kPrologue, &draw, g_draw))
        log::write(L"Graphics: the game's draw of a character's pieces wasn't found or couldn't be hooked: no glow on weapons, light sabers or trails");
    else if (!weaponfx::found(function))
        log::write(L"Graphics: the bones' matrices weren't found in the game's draw of a character's pieces: no light sabers or trails");
}

// The options table's colour (or its texture's own), strength, size and part; false when the colour isn't '#RRGGBB'
bool read_look(lua_State* L, int options, Look& look)
{
    read_number(L, options, "strength", 0.0f, kStrongest, look.strength);
    read_number(L, options, "size", kSmallest, kLargest, look.size);
    const bool ok = read_colour(L, options, "color", look.colour);
    read_part(L, options, look.start, look.finish);
    bool match = false;
    read_flag(L, options, "match", match);
    if (match)
        look.colour.r = -1.0f; // (vanacore_gfx_weapon_glow)
    return ok;
}

// The whole options table: a look for each of its pieces, or one for its slots
const char* read_glow(lua_State* L, int options, Glow& glow)
{
    const char* wrong = nullptr;
    read_number(L, options, "resolution", 1.0f, 4.0f, glow.resolution);
    const auto each = [&](int its, int slot) { return read_look(L, its, glow.looks[slot]) ? nullptr : "color isn't '#RRGGBB'"; };
    if (read_pieces(L, options, glow.slots, wrong, each))
        return wrong;
    glow.slots = read_slots(L, options, wrong);
    Look look;
    if (wrong == nullptr && !read_look(L, options, look))
        wrong = "color isn't '#RRGGBB'";
    std::fill(std::begin(glow.looks), std::end(glow.looks), look);
    return wrong;
}

// VanaCore's own glows: the player's character's, and the rest of the party's (slots 1 to 5)
void own_glows()
{
    g_own.clear();
    game::PartyVital members[18];
    if ((!g_self && !g_party) || !game::party_vitals(members))
        return;
    for (unsigned slot = 0; slot < 6; ++slot) {
        const game::PartyVital& member = members[slot];
        if (!member.active || member.target_index == 0 || !(slot == 0 ? g_self : g_party))
            continue;
        Glow glow;
        glow.slots = 1u << kMain | 1u << kSub | 1u << kRanged;
        std::fill(std::begin(glow.looks), std::end(glow.looks), slot == 0 ? g_self_look : kOwn);
        glow.id = member.id; // (drawing() checks it: a member in another zone has an index of that zone's)
        g_own[member.target_index] = glow;
    }
    if (!g_own.empty())
        install();
}

// One owner's glow on the entity about to be drawn put on the slots where it's stronger than what's there
void put(const Glows& glows, unsigned index, std::uint32_t id)
{
    const auto found = glows.find(index);
    if (found == glows.end() || found->second.id != id)
        return;
    const Glow& glow = found->second;
    for (int slot = 0; slot < kSlots; ++slot)
        if ((glow.slots >> slot & 1) != 0 && glow.looks[slot].strength > (g_now[slot] ? g_now[slot]->strength : 0.0f))
            g_now[slot] = &glow.looks[slot];
}

// The finest resolution anything on the screen asks for, to the renderer
void tell_resolution()
{
    int most = weaponfx::resolution();
    for (const auto& [owner, glows] : g_addons)
        for (const auto& [index, glow] : glows)
            most = std::max(most, static_cast<int>(glow.resolution));
    const int finer = most == 0 ? 0 : most - kUsual;
    if (finer != g_finer)
        vanacore_gfx_weapon_glow_finer(finer);
    g_finer = finer;
}

void clear(const std::string& owner, unsigned index)
{
    const auto found = g_addons.find(owner);
    if (found == g_addons.end())
        return;
    found->second.erase(index);
    if (found->second.empty())
        g_addons.erase(found);
}

} // namespace

int lua_glow(lua_State* L)
{
    if (lua_isnoneornil(L, 1) && lua_isnoneornil(L, 2)) {
        release(lua_api::context(L).name);
        return 0;
    }
    const auto asked = luaL_checkinteger(L, 1);
    const unsigned index = asked >= 0 ? static_cast<unsigned>(asked) : ~0u;
    Glow glow;
    if (!lua_isnoneornil(L, 2)) {
        luaL_checktype(L, 2, LUA_TTABLE);
        if (const char* const wrong = read_glow(L, 2, glow))
            return luaL_error(L, "vana.world.glow: %s", wrong);
    }
    const bool found = game::entity_id(index, glow.id);
    if (found && glow.slots != 0) {
        g_addons[lua_api::context(L).name][index] = glow;
        install();
    } else {
        clear(lua_api::context(L).name, index);
    }
    lua_pushboolean(L, found);
    return 1;
}

void release(const std::string& owner)
{
    g_addons.erase(owner);
    weaponfx::release(owner);
}

bool any()
{
    return !g_addons.empty() || !g_own.empty() || weaponfx::any();
}

bool hooked()
{
    return g_draw != nullptr;
}

void drawing(unsigned index, std::uint32_t id)
{
    std::fill(std::begin(g_now), std::end(g_now), nullptr);
    g_glows = false;
    if (id == 0) {
        weaponfx::drawn();
        return;
    }
    weaponfx::drawing(index, id);
    for (const auto& [owner, glows] : g_addons) // (two addons on one weapon: the stronger)
        put(glows, index, id);
    const Look* addons[kSlots];
    std::copy(std::begin(g_now), std::end(g_now), addons);
    put(g_own, index, id);
    for (int slot = 0; slot < kSlots; ++slot) { // an addon's before VanaCore's own, however faint
        if (addons[slot] != nullptr)
            g_now[slot] = addons[slot];
        g_glows = g_glows || g_now[slot] != nullptr;
    }
}

void reload(const wchar_t* ini)
{
    wchar_t text[32] = {};
    const auto times = [&](const wchar_t* key, float least, float most) { // 1 when it's not set, or not a number
        GetPrivateProfileStringW(L"client", key, L"", text, 32, ini);
        wchar_t* end = nullptr;
        const float value = std::wcstof(text, &end);
        return end != text && std::isfinite(value) ? std::clamp(value, least, most) : 1.0f;
    };
    g_self_look = kOwn;
    g_self_look.strength *= times(L"weaponglow.strength", 0.0f, 2.5f);
    g_self_look.size = times(L"weaponglow.size", kSmallest, kLargest);
    float colour[4] = {};
    GetPrivateProfileStringW(L"client", L"weaponglow.color", L"", text, 32, ini);
    if (text::parse_colour(text, colour))
        g_self_look.colour = {colour[0] / 255.0f, colour[1] / 255.0f, colour[2] / 255.0f};
    if (GetPrivateProfileIntW(L"client", L"weaponglow.match", 0, ini) != 0)
        g_self_look.colour.r = -1.0f; // (the weapon's texture's own: vanacore_gfx_weapon_glow)
    g_self = GetPrivateProfileIntW(L"client", L"weaponglow", 0, ini) != 0;
    g_party = GetPrivateProfileIntW(L"client", L"weaponglow.party", 0, ini) != 0;
}

void on_frame(const wchar_t* ini)
{
    static bool read = false;
    if (!read) {
        reload(ini);
        read = true;
    }
    own_glows();
    for (auto addon = g_addons.begin(); addon != g_addons.end();) {
        for (auto glow = addon->second.begin(); glow != addon->second.end();) {
            std::uint32_t id = 0;
            glow = game::entity_id(glow->first, id) && id == glow->second.id ? std::next(glow) : addon->second.erase(glow);
        }
        addon = addon->second.empty() ? g_addons.erase(addon) : std::next(addon);
    }
    weaponfx::on_frame();
    if (weaponfx::any() || portrait::any())
        install();
    tell_resolution();
}

} // namespace vanacore::weaponglow
