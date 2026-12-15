#pragma once

// LuaSec's certificate object ("SSL:Certificate": subject, issuer, extensions, digest, pem, ...) for addons, over the
// built-in TLS's certificates (vanacore/tls_cert.hpp): what a connection's getpeercertificate and ssl.x509.load give.

#include <vanacore/tls_cert.hpp>

#include <memory>

struct lua_State;

namespace vanacore::lua_x509 {

// Makes the metatable, if this Lua hasn't it yet
void open(lua_State* L);

// Pushes the certificate as LuaSec's object (open() first)
void push(lua_State* L, std::shared_ptr<const tls::Certificate> certificate);

// ssl.x509.load(pem): the first certificate in the text, or nil
int load(lua_State* L);

} // namespace vanacore::lua_x509
