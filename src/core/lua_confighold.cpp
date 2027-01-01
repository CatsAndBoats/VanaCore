#include "lua_confighold.hpp"

#include <lua.hpp>
#include <windows.h>

#include <string>
#include <utility>
#include <vector>

#include <vanacore/encoding.hpp>

#include "ini.hpp"
#include "overlay.hpp"
#include "settings.hpp"

namespace vanacore::lua_confighold {
namespace {

using encoding::wide;

// The value at `at` as config.set writes it: as text, nil the key taken out
void read_value(lua_State* L, int at, ini::Change& change)
{
    change.gone = lua_isnoneornil(L, at);
    if (change.gone)
        return;
    lua_getglobal(L, "tostring");
    lua_pushvalue(L, at);
    lua_call(L, 1, 1);
    const char* text = lua_tostring(L, -1);
    change.value = wide(text != nullptr ? text : "");
    lua_pop(L, 1);
}

// The list at 1, each { section, key, value }. False: one of them isn't
bool read_list(lua_State* L, std::vector<ini::Change>& changes)
{
    luaL_checktype(L, 1, LUA_TTABLE);
    const int count = static_cast<int>(lua_objlen(L, 1));
    changes.reserve(static_cast<std::size_t>(count));
    for (int i = 1; i <= count; ++i) {
        lua_settop(L, 1);
        lua_rawgeti(L, 1, i);
        if (lua_istable(L, 2)) {
            lua_rawgeti(L, 2, 1);
            lua_rawgeti(L, 2, 2);
            lua_rawgeti(L, 2, 3);
        }
        if (lua_type(L, 3) != LUA_TSTRING || lua_type(L, 4) != LUA_TSTRING)
            return false;
        ini::Change change{wide(lua_tostring(L, 3)), wide(lua_tostring(L, 4)), std::wstring(), false};
        read_value(L, 5, change);
        changes.push_back(std::move(change));
    }
    return true;
}

// What a write came to, for Lua: the settings read again at the next frame when it was done
int done(lua_State* L, bool ok)
{
    if (ok)
        overlay::settings_changed();
    lua_pushboolean(L, ok ? 1 : 0);
    return 1;
}

int config_set_all(lua_State* L)
{
    std::vector<ini::Change> changes;
    return done(L, read_list(L, changes) && ini::set(settings::copy().empty() ? settings::file() : settings::copy(), changes));
}

int config_hold_all(lua_State* L)
{
    std::vector<ini::Change> changes;
    return done(L, read_list(L, changes) && ini::hold(changes));
}

int config_hold(lua_State* L)
{
    const char* section = luaL_checkstring(L, 1);
    const char* key = luaL_checkstring(L, 2);
    ini::Change change{wide(section), wide(key), std::wstring(), false};
    read_value(L, 3, change);
    return done(L, ini::hold(std::vector<ini::Change>{change}));
}

int config_release(lua_State* L)
{
    const int count = ini::release();
    if (count > 0)
        overlay::settings_changed();
    lua_pushinteger(L, count);
    return 1;
}

} // namespace

void add(lua_State* L)
{
    lua_pushcfunction(L, &config_set_all);
    lua_setfield(L, -2, "set_all");
    lua_pushcfunction(L, &config_hold);
    lua_setfield(L, -2, "hold");
    lua_pushcfunction(L, &config_hold_all);
    lua_setfield(L, -2, "hold_all");
    lua_pushcfunction(L, &config_release);
    lua_setfield(L, -2, "release");
}

} // namespace vanacore::lua_confighold
