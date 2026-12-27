#include "weaponglow.hpp"

#include <windows.h>

#include <lua.hpp>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <cwchar>
#include <map>

#include "../gfx/vanacore_gfx.h"
#include "game.hpp"
#include "imports.hpp"
#include "log.hpp"
#include "lua_api.hpp"
#include "scan.hpp"
#include "text.hpp"

namespace vanacore::weaponglow {
namespace {

enum Slot { kMain, kSub, kShield, kRanged, kSlots };
constexpr const char* kSlotNames[kSlots] = {"main", "sub", "shield", "ranged"};

struct Glow {
    std::uint32_t id = 0; // whose: the server id the character had when it was asked for
    unsigned slots = 0;   // a bit each
    float r = 1, g = 1, b = 1, strength = 1, size = 1;
};

using Glows = std::map<unsigned, Glow>; // by target index
std::map<std::string, Glows> g_addons;  // each addon's
Glows g_own;                            // VanaCore's own ([client] weaponglow, weaponglow.party), made anew each frame
bool g_self = false, g_party = false;
constexpr Glow kOwn{0, 1u << kMain | 1u << kSub | 1u << kRanged, 1.0f, 0.42f, 0.13f, 1.5f, 1.0f}; // the look they have
Glow g_self_look = kOwn;                // the player's own character's, by its settings
const Glow* g_now[kSlots]{};                              // the model being drawn's, NULL none
bool g_searched = false;

// The game's draw of one mesh of a character (CatsEyeXI 0x1002DA20; retail's builds too, once in each): a thiscall on the mesh
// with 6 arguments, which skins it and makes all its draws. sub esp,50h; push ebx; push ebp; push esi; push edi; mov ebx,ecx;
// push 0; mov [esp+20h],ebx; call
constexpr char kDraw[] = "83 EC 50 53 55 56 57 8B D9 6A 00 89 5C 24 20 E8";
constexpr std::size_t kPrologue = 5; // sub esp,50h; push ebx; push ebp
constexpr std::uintptr_t kName = 0x20;

struct Args { // passed on as they came: by value they lie on the stack as 6 of their own would
    std::uint32_t a[6];
};
using Draw = std::uint32_t(__fastcall*)(std::uintptr_t mesh, void* edx, Args args);
Draw g_draw = nullptr;

// Which hand's a mesh is, by its name in the DAT: the main hand's (a few hand-to-hand ones' too), the other hand's weapon, a
// shield, or a ranged weapon; kSlots for anything else (a body, a face)
int slot_of(std::uintptr_t mesh)
{
    char name[4];
    std::memcpy(name, reinterpret_cast<const void*>(mesh + kName), sizeof name);
    if (std::memcmp(name, "2hs ", 4) == 0)
        return kMain;
    if (std::memcmp(name, "wep", 3) != 0)
        return kSlots;
    switch (name[3]) {
    case '0':
        return kMain;
    case '1':
        return kSub;
    case '2':
        return kRanged;
    case '3':
    case 's':
        return kShield;
    default:
        return kSlots;
    }
}

std::uint32_t __fastcall draw(std::uintptr_t mesh, void* edx, Args args)
{
    const int slot = g_now[kMain] || g_now[kSub] || g_now[kShield] || g_now[kRanged] ? slot_of(mesh) : kSlots;
    const Glow* const glow = slot < kSlots ? g_now[slot] : nullptr;
    if (glow != nullptr)
        vanacore_gfx_weapon_glow(glow->r, glow->g, glow->b, glow->strength, glow->size);
    const std::uint32_t result = g_draw(mesh, edx, args);
    if (glow != nullptr)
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
        log::write(L"Graphics: the game's draw of a character's pieces wasn't found or couldn't be hooked: no glow on weapons");
}

bool there(unsigned index, std::uint32_t& id)
{
    game::Entity entity;
    if (!game::entity(index, entity))
        return false;
    id = entity.id;
    return true;
}

// The slots an options table names, main and sub without any; the name that isn't one in `wrong`
unsigned read_slots(lua_State* L, int options, const char*& wrong)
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
        const char* const name = lua_type(L, -1) == LUA_TSTRING ? lua_tostring(L, -1) : "";
        int slot = 0;
        while (slot < kSlots && std::strcmp(name, kSlotNames[slot]) != 0)
            ++slot;
        if (slot < kSlots)
            slots |= 1u << slot;
        else
            wrong = "a slot isn't 'main', 'sub', 'shield' or 'ranged'";
        lua_pop(L, 1);
    }
    lua_pop(L, 1);
    return slots;
}

// The options table's colour and strength; false when the colour isn't '#RRGGBB'
bool read_look(lua_State* L, int options, Glow& glow)
{
    lua_getfield(L, options, "strength");
    if (lua_type(L, -1) == LUA_TNUMBER) {
        const float asked = static_cast<float>(lua_tonumber(L, -1));
        glow.strength = asked > 0.0f ? std::min(asked, 4.0f) : 0.0f; // (a NaN is 0)
    }
    lua_pop(L, 1);
    lua_getfield(L, options, "color");
    bool ok = lua_isnil(L, -1) != 0;
    if (lua_type(L, -1) == LUA_TSTRING) {
        const char* hex = lua_tostring(L, -1);
        hex += *hex == '#';
        char* end = nullptr;
        const unsigned long rgb = std::strtoul(hex, &end, 16);
        ok = end - hex == 6 && *end == '\0';
        glow.r = static_cast<float>(rgb >> 16 & 0xFF) / 255.0f;
        glow.g = static_cast<float>(rgb >> 8 & 0xFF) / 255.0f;
        glow.b = static_cast<float>(rgb & 0xFF) / 255.0f;
    }
    lua_pop(L, 1);
    return ok;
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
        Glow glow = slot == 0 ? g_self_look : kOwn;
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
        if ((glow.slots >> slot & 1) != 0 && glow.strength > (g_now[slot] ? g_now[slot]->strength : 0.0f))
            g_now[slot] = &glow;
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
        const char* wrong = nullptr;
        glow.slots = read_slots(L, 2, wrong);
        if (wrong == nullptr && !read_look(L, 2, glow))
            wrong = "color isn't '#RRGGBB'";
        if (wrong != nullptr)
            return luaL_error(L, "vana.world.glow: %s", wrong);
    }
    const bool found = there(index, glow.id);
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
}

bool any()
{
    return !g_addons.empty() || !g_own.empty();
}

void drawing(unsigned index, std::uint32_t id)
{
    std::fill(std::begin(g_now), std::end(g_now), nullptr);
    if (id == 0)
        return;
    for (const auto& [owner, glows] : g_addons) // (two addons on one weapon: the stronger)
        put(glows, index, id);
    const Glow* const addons[kSlots] = {g_now[kMain], g_now[kSub], g_now[kShield], g_now[kRanged]};
    put(g_own, index, id);
    for (int slot = 0; slot < kSlots; ++slot) // an addon's before VanaCore's own, however faint
        if (addons[slot] != nullptr)
            g_now[slot] = addons[slot];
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
    g_self_look.size = times(L"weaponglow.size", 0.25f, 3.0f);
    float colour[4] = {};
    GetPrivateProfileStringW(L"client", L"weaponglow.color", L"", text, 32, ini);
    if (text::parse_colour(text, colour))
        g_self_look.r = colour[0] / 255.0f, g_self_look.g = colour[1] / 255.0f, g_self_look.b = colour[2] / 255.0f;
    if (GetPrivateProfileIntW(L"client", L"weaponglow.match", 0, ini) != 0)
        g_self_look.r = -1.0f; // (the weapon's texture's own: vanacore_gfx_weapon_glow)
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
            glow = there(glow->first, id) && id == glow->second.id ? std::next(glow) : addon->second.erase(glow);
        }
        addon = addon->second.empty() ? g_addons.erase(addon) : std::next(addon);
    }
}

} // namespace vanacore::weaponglow
