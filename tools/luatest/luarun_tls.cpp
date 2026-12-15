// luarun's 'vanacore.tls' (LuaSec's connection for ssl.wrap, src\core\lua_tls.cpp), as VanaCore.Core.dll preloads it
#include "../../src/core/lua_tls.hpp"

extern "C" int luarun_tls(lua_State* L)
{
    return vanacore::lua_tls::open(L);
}
