#pragma once

struct lua_State;

// LuaSec's connection for addons: what ssl.wrap (src\core\lua\compat\https.lua) makes of an addon's own LuaSocket
// socket, TLS 1.2 and 1.3 through the built-in Mbed TLS (vanacore\tls_stream.hpp). Its methods are LuaSec 1.0.2's
// (Windower's ssl.dll), with LuaSocket's own buffer and timeouts (third_party\luasocket), so receive, send, settimeout
// and select behave as a LuaSocket socket's do. The server's certificate isn't checked: no certificate methods.
namespace vanacore::lua_tls {

int open(lua_State* L); // package.preload['vanacore.tls']: { create = function(settings, fd), SOCKET_INVALID }

} // namespace vanacore::lua_tls
