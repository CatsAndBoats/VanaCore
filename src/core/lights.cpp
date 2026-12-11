#include "lights.hpp"

#include <windows.h>

#include <lua.hpp>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>
#include <sstream>

#include "../gfx/vanacore_gfx.h"
#include "json.hpp"
#include "log.hpp"
#include "lua_api.hpp"

namespace vanacore::lights {
namespace {

constexpr unsigned kMost = 64;      // GFX_PLACED_LIGHTS
constexpr unsigned kFloats = 13;  // GFX_PLACED_FLOATS
constexpr unsigned kRoom = 0x10000; // zone_casters::kRoom: a Mog House's room as a zone

std::vector<Light> g_file;                         // lights.json's, for where the player is
std::map<std::string, std::vector<Light>> g_addons; // each addon's (vana.world.lights)
unsigned g_model = ~0u;                            // where the player is (place)
FILETIME g_stamp{};                                // lights.json's last write when it was read
ULONGLONG g_checked = 0;

// lights.json's then every addon's, in the addons' order, to the graphics layer: each where it is (x, height, y as the game draws),
// its reach, its colour, its intensity, its shadows' strength, its disc, its characters' shadows' reach, whether it's a copy
void send()
{
    float out[kMost * kFloats];
    unsigned n = 0;
    const auto add = [&out, &n](const std::vector<Light>& from) {
        for (const Light& l : from) {
            if (n == kMost)
                return;
            float* o = out + n++ * kFloats;
            o[0] = l.x, o[1] = l.z, o[2] = l.y, o[3] = l.radius;
            o[4] = l.r, o[5] = l.g, o[6] = l.b, o[7] = l.intensity;
            o[8] = l.shadows, o[9] = l.source_radius, o[10] = l.character_reach, o[11] = l.lamps ? 3.0f : l.flame ? 2.0f : l.copy ? 1.0f : 0.0f, o[12] = l.dim;
        }
    };
    add(g_file);
    for (const auto& [owner, list] : g_addons)
        add(list);
    vanacore_gfx_set_placed_lights(out, n);
}

float clamped(const json::Value& v, const char* key, float fallback, float least, float most)
{
    const json::Value* f = v.find(key);
    return f != nullptr && f->is_number() ? std::clamp(static_cast<float>(f->number), least, most) : fallback;
}

float shadow_setting(const json::Value& v, float missing = 0.0f)
{
    const json::Value* s = v.find("shadows");
    return s && s->is_bool() ? (s->boolean ? VANA_LAMP_SHADOW_ON : 0.0f) : clamped(v, "shadows", missing, 0.0f, 1.0f);
}

// One light as lights.json and vana.world.lights give it (the same fields). False with `error` (what is wrong with it)
bool read(const json::Value& v, Light& out, std::string& error)
{
    out = Light{};
    if (!v.is_object()) {
        error = "isn't an object";
        return false;
    }
    out.copy = v.get_bool("copy", false);
    out.flame = v.get_bool("flame", false);
    const bool borrows = out.copy || out.flame; // (takes its height and colour from what it finds when not given them)
    const json::Value *x = v.find("x"), *y = v.find("y"), *z = v.find("z");
    if (x == nullptr || !x->is_number() || y == nullptr || !y->is_number()) {
        error = "has no x and y";
        return false;
    }
    out.x = static_cast<float>(x->number), out.y = static_cast<float>(y->number);
    if (z != nullptr && z->is_number())
        out.z = static_cast<float>(z->number);
    else if (borrows)
        out.z = kNone;
    else {
        error = "has no z (only a copy or a flame takes its height)";
        return false;
    }
    out.radius = clamped(v, "radius", out.copy ? kNone : 10.0f, 0.5f, 60.0f);
    const std::string colour = v.get_string("color");
    if (!colour.empty()) {
        const char* hex = colour[0] == '#' ? colour.c_str() + 1 : colour.c_str();
        char* end = nullptr;
        const unsigned long rgb = std::strtoul(hex, &end, 16);
        if (end == hex || *end != '\0' || end - hex != 6) {
            error = "has a color that isn't '#RRGGBB'";
            return false;
        }
        out.r = static_cast<float>(rgb >> 16 & 0xFF) / 255.0f;
        out.g = static_cast<float>(rgb >> 8 & 0xFF) / 255.0f;
        out.b = static_cast<float>(rgb & 0xFF) / 255.0f;
    } else if (borrows)
        out.r = kNone;
    out.intensity = clamped(v, "intensity", 1.0f, 0.0f, 10.0f);
    out.dim = clamped(v, "dim", 1.0f, 0.0f, 10.0f);
    out.shadows = shadow_setting(v, out.flame ? VANA_FLAME_SHADOW_INHERIT : 0.0f);
    out.source_radius = clamped(v, "source_radius", -1.0f, 0.0f, 3.0f);
    out.character_reach = clamped(v, "character_reach", -1.0f, 0.0f, 60.0f);
    return true;
}

bool read_text(const std::wstring& path, std::string& out)
{
    std::ifstream f(path, std::ios::binary);
    if (!f)
        return false;
    std::ostringstream ss;
    ss << f.rdbuf();
    out = ss.str();
    return true;
}

// addons\vanacore\vana\data\lights.json, VanaCore's own: { "zones": { "245": { "name": "Lower Jeuno", "lights": [ { "x": -7.8,
// "y": -4.7, "z": -1.5, "radius": 8, "color": "#FFB060", "shadows": false }, ... ] } }, "rooms": { "288": { ... } } } - a zone's
// by its id, a Mog House room's by its number; "all" in either is every zone's or every room's. An entry may be the list alone.
// An entry's "lamps": { "intensity": 1.2, "radius": 1.25 } scales every one of the place's own lights and flames.
void read_file(const std::wstring& path, unsigned model)
{
    g_file.clear();
    std::string text, error;
    json::Value v;
    if (model == 0 || !read_text(path, text))
        return;
    if (!json::parse(text, v, error) || !v.is_object()) {
        log::write(L"Graphics: %ls isn't a JSON object (%hs): no placed lights from it", path.c_str(), error.c_str());
        return;
    }
    const bool room = model >= kRoom;
    const std::string id = std::to_string(room ? model - kRoom : model);
    const json::Value* places = v.find(room ? "rooms" : "zones");
    for (const std::string& key : {std::string("all"), id}) {
        const json::Value* at = places != nullptr && places->is_object() ? places->find(key) : nullptr;
        const json::Value* list = at != nullptr && at->is_object() ? at->find("lights") : at;
        const json::Value* lamps = at != nullptr && at->is_object() ? at->find("lamps") : nullptr;
        if (lamps != nullptr && lamps->is_object()) {
            Light l;
            l.lamps = true;
            l.shadows = shadow_setting(*lamps);
            l.intensity = clamped(*lamps, "intensity", 1.0f, 0.0f, 10.0f);
            l.radius = clamped(*lamps, "radius", 1.0f, 0.1f, 10.0f);
            g_file.push_back(l);
        }
        if (list == nullptr || !list->is_array())
            continue;
        for (std::size_t i = 0; i < list->array.size(); ++i) {
            Light l;
            if (read(list->array[i], l, error))
                g_file.push_back(l);
            else
                log::write(L"Graphics: data\\lights.json: %hs %hs's light %u %hs; left out", room ? "room" : "zone", key.c_str(),
                           static_cast<unsigned>(i + 1), error.c_str());
        }
    }
    log::write(L"Graphics: placed lights: %u for %hs %hs (data\\lights.json)", static_cast<unsigned>(g_file.size()),
               room ? "Mog House room" : "zone", id.c_str());
}

// the addon's list at index 1 into `out`; false with `error` (the list or an entry is wrong)
bool read_lua(lua_State* L, std::vector<Light>& out, char* error, std::size_t size)
{
    static const char* const kKeys[] = {"x", "y", "z", "radius", "color", "intensity", "shadows", "source_radius", "character_reach", "copy", "dim", "flame"};
    if (lua_isnoneornil(L, 1))
        return true;
    if (lua_type(L, 1) != LUA_TTABLE) {
        std::snprintf(error, size, "the list isn't a table");
        return false;
    }
    const int n = static_cast<int>(lua_objlen(L, 1));
    if (n > static_cast<int>(kMost)) {
        std::snprintf(error, size, "%d lights; %u at most", n, kMost);
        return false;
    }
    for (int i = 1; i <= n; ++i) {
        lua_rawgeti(L, 1, i);
        json::Value v = json::Value::make_object();
        for (const char* key : kKeys) {
            if (lua_type(L, -1) != LUA_TTABLE)
                break;
            lua_getfield(L, -1, key);
            if (lua_type(L, -1) == LUA_TNUMBER)
                v[key] = lua_tonumber(L, -1);
            else if (lua_type(L, -1) == LUA_TSTRING)
                v[key] = std::string(lua_tostring(L, -1));
            else if (lua_type(L, -1) == LUA_TBOOLEAN)
                v[key] = lua_toboolean(L, -1) != 0;
            lua_pop(L, 1);
        }
        const bool table = lua_type(L, -1) == LUA_TTABLE;
        lua_pop(L, 1);
        Light l;
        std::string why = "isn't a table";
        if (!table || !read(v, l, why)) {
            std::snprintf(error, size, "entry %d %s", i, why.c_str());
            return false;
        }
        out.push_back(l);
    }
    return true;
}

} // namespace

void set(const std::string& owner, const std::vector<Light>& lights)
{
    if (lights.empty())
        g_addons.erase(owner);
    else
        g_addons[owner] = lights;
    send();
}

void release(const std::string& owner)
{
    if (g_addons.erase(owner) != 0)
        send();
}

void place(unsigned model, const std::wstring& dir)
{
    const ULONGLONG now = GetTickCount64();
    if (model == g_model && now - g_checked < 1000)
        return;
    g_checked = now;
    const std::wstring path = dir + L"\\addons\\vanacore\\vana\\data\\lights.json";
    WIN32_FILE_ATTRIBUTE_DATA a{};
    const FILETIME stamp = GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &a) != 0 ? a.ftLastWriteTime : FILETIME{};
    if (model == g_model && CompareFileTime(&stamp, &g_stamp) == 0)
        return;
    g_model = model, g_stamp = stamp;
    read_file(path, model);
    send();
}

int lua_set(lua_State* L)
{
    char error[200] = {};
    {
        std::vector<Light> list;
        if (read_lua(L, list, error, sizeof error))
            set(lua_api::context(L).name, list);
    }
    if (error[0] != '\0')
        return luaL_error(L, "vana.world.lights: %s", error);
    return 0;
}

} // namespace vanacore::lights
