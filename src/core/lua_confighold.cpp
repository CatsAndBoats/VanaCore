#include "lua_confighold.hpp"

#include <lua.hpp>
#include <windows.h>

#include <string>
#include <utility>
#include <vector>

#include "ini.hpp"
#include "overlay.hpp"
#include "settings.hpp"

namespace vanacore::lua_confighold {
namespace {

std::wstring widen(const char* text)
{
    const int length = MultiByteToWideChar(CP_UTF8, 0, text, -1, nullptr, 0);
    if (length <= 1)
        return {};
    std::wstring out(static_cast<size_t>(length - 1), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text, -1, out.data(), length);
    return out;
}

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
    change.value = widen(text != nullptr ? text : "");
    lua_pop(L, 1);
}

int config_set_all(lua_State* L)
{
    luaL_checktype(L, 1, LUA_TTABLE);
    const int count = static_cast<int>(lua_objlen(L, 1));
    std::vector<ini::Change> changes;
    changes.reserve(static_cast<std::size_t>(count));
    for (int i = 1; i <= count; ++i) {
        lua_settop(L, 1);
        lua_rawgeti(L, 1, i);
        if (lua_istable(L, 2)) {
            lua_rawgeti(L, 2, 1);
            lua_rawgeti(L, 2, 2);
            lua_rawgeti(L, 2, 3);
        }
        if (lua_type(L, 3) != LUA_TSTRING || lua_type(L, 4) != LUA_TSTRING) {
            lua_pushboolean(L, 0); // not { section, key, value }: nothing written
            return 1;
        }
        ini::Change change{widen(lua_tostring(L, 3)), widen(lua_tostring(L, 4)), std::wstring(), false};
        read_value(L, 5, change);
        changes.push_back(std::move(change));
    }
    const bool ok = ini::set(settings::copy().empty() ? settings::file() : settings::copy(), changes);
    if (ok)
        overlay::settings_changed(); // read again at the next frame
    lua_pushboolean(L, ok ? 1 : 0);
    return 1;
}

int config_hold(lua_State* L)
{
    const char* section = luaL_checkstring(L, 1);
    const char* key = luaL_checkstring(L, 2);
    ini::Change change{widen(section), widen(key), std::wstring(), false};
    read_value(L, 3, change);
    const bool ok = ini::hold(std::vector<ini::Change>{change});
    if (ok)
        overlay::settings_changed(); // read again at the next frame
    lua_pushboolean(L, ok ? 1 : 0);
    return 1;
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
    lua_pushcfunction(L, &config_release);
    lua_setfield(L, -2, "release");
}

} // namespace vanacore::lua_confighold
