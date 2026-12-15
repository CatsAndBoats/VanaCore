#pragma once

struct lua_State;

// The modules built into VanaCore.Core.dll that addons require, set in package.preload: LuaSocket's C half
// ('socket.core', 'mime.core'), LuaSQLite3 ('sqlite3', lua_sqlite.hpp) and LuaSec's connection ('vanacore.tls',
// lua_tls.hpp).
namespace vanacore::lua_preload {

void builtins(lua_State* L); // the package table on the stack (lua_api::open), left there

} // namespace vanacore::lua_preload
