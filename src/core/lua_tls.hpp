#pragma once

struct lua_State;

// LuaSec's connection for addons: what ssl.wrap (src\core\lua\compat\https.lua) makes of an addon's own LuaSocket
// socket, TLS 1.2 and 1.3 through the built-in Mbed TLS (vanacore\tls_stream.hpp). Its methods are LuaSec 1.0.2's
// (Windower's ssl.dll), with LuaSocket's own buffer and timeouts (third_party\luasocket), so receive, send, settimeout
// and select behave as a LuaSocket socket's do. The server's certificates are LuaSec's objects (lua_x509.hpp), checked
// against the addon's CA certificates as LuaSec's are, but one that fails never stops the connection: the log says so.
namespace vanacore::lua_tls {

// package.preload['vanacore.tls']: { create = function(settings, fd), x509_load = function(pem), SOCKET_INVALID }
int open(lua_State* L);

} // namespace vanacore::lua_tls
