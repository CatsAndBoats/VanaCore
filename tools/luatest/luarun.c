#include <stdio.h>
#include "lua.h"
#include "lauxlib.h"
#include "lualib.h"

int luaopen_socket_core(lua_State* L);
int luaopen_mime_core(lua_State* L);
int luarun_tls(lua_State* L); /* luarun_tls.cpp */

/* Runs a Lua file with VanaCore's patched LuaJIT, LuaSocket's C half and ssl.wrap's TLS built in as in VanaCore.Core.dll:
   luarun file.lua [args...] (arg[1..] as given). */
int main(int argc, char** argv)
{
    if (argc < 2) {
        printf("luarun file.lua [args]\n");
        return 2;
    }
    lua_State* L = luaL_newstate();
    luaL_openlibs(L);
    lua_getglobal(L, "package");
    lua_getfield(L, -1, "preload");
    lua_pushcfunction(L, luaopen_socket_core);
    lua_setfield(L, -2, "socket.core");
    lua_pushcfunction(L, luaopen_mime_core);
    lua_setfield(L, -2, "mime.core");
    lua_pushcfunction(L, luarun_tls);
    lua_setfield(L, -2, "vanacore.tls");
    lua_pop(L, 2);
    lua_newtable(L);
    for (int i = 1; i < argc; ++i) {
        lua_pushstring(L, argv[i]);
        lua_rawseti(L, -2, i - 1);
    }
    lua_setglobal(L, "arg");
    int failed = luaL_dofile(L, argv[1]);
    if (failed)
        printf("%s\n", lua_tostring(L, -1));
    lua_close(L);
    return failed ? 1 : 0;
}
