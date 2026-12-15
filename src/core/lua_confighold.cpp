#include "lua_confighold.hpp"

#include <lua.hpp>
#include <windows.h>

#include <string>
#include <vector>

#include "ini.hpp"
#include "overlay.hpp"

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

int config_hold(lua_State* L)
{
    const char* section = luaL_checkstring(L, 1);
    const char* key = luaL_checkstring(L, 2);
    ini::Change change{widen(section), widen(key), std::wstring(), lua_isnoneornil(L, 3)};
    if (!change.gone) {
        lua_getglobal(L, "tostring");
        lua_pushvalue(L, 3);
        lua_call(L, 1, 1);
        const char* text = lua_tostring(L, -1);
        change.value = widen(text != nullptr ? text : "");
        lua_pop(L, 1);
    }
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
    lua_pushcfunction(L, &config_hold);
    lua_setfield(L, -2, "hold");
    lua_pushcfunction(L, &config_release);
    lua_setfield(L, -2, "release");
}

} // namespace vanacore::lua_confighold
