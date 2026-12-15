#include "lua_preload.hpp"

#include "lua_sqlite.hpp"
#include "lua_tls.hpp"

#include <lua.hpp>

extern "C" int luaopen_socket_core(lua_State* L);
extern "C" int luaopen_mime_core(lua_State* L);

namespace vanacore::lua_preload {

void builtins(lua_State* L)
{
    // LuaSocket's C half, built in (its Lua half is the addon's kind's libraries' socket.lua, mime.lua, socket\*.lua)
    lua_getfield(L, -1, "preload");
    lua_pushcfunction(L, &luaopen_socket_core);
    lua_setfield(L, -2, "socket.core");
    lua_pushcfunction(L, &luaopen_mime_core);
    lua_setfield(L, -2, "mime.core");
    // SQLite (lsqlite3), built in: Windower's Lua host has it (lua_sqlite.hpp)
    lua_pushcfunction(L, &lua_sqlite::open);
    lua_setfield(L, -2, "sqlite3");
    // LuaSec's connection, for ssl.wrap (compat\https.lua)
    lua_pushcfunction(L, &lua_tls::open);
    lua_setfield(L, -2, "vanacore.tls");
    lua_pop(L, 1);
}

} // namespace vanacore::lua_preload
