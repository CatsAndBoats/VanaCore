#include "lua_x509.hpp"

#include <lua.hpp>

#include <cstring>
#include <new>
#include <string>
#include <vector>

namespace vanacore::lua_x509 {
namespace {

using tls::Certificate;

constexpr const char* kCertificate = "SSL:Certificate"; // LuaSec's name for it
constexpr const char* kAltNames = "2.5.29.17";          // subjectAltName, as LuaSec keys it
constexpr const char* kAltNamesName = "X509v3 Subject Alternative Name";

enum class Encode { Ai5, Utf8 }; // setencode: the stored bytes, or UTF-8

// The userdata: the certificate (null once closed) and how its strings come out
struct Box {
    std::shared_ptr<const Certificate> certificate;
    Encode encode = Encode::Ai5;
};

Box* box(lua_State* L, int index)
{
    return static_cast<Box*>(luaL_checkudata(L, index, kCertificate));
}

const Certificate& certificate(lua_State* L, int index)
{
    const Box* b = box(L, index);
    if (!b->certificate)
        luaL_error(L, "the certificate is closed");
    return *b->certificate;
}

// One character as UTF-8, as OpenSSL writes each of a string's characters (a surrogate on its own too)
void append_utf8(std::string& out, unsigned long code)
{
    if (code < 0x80) {
        out += static_cast<char>(code);
        return;
    }
    const int more = code < 0x800 ? 1 : code < 0x10000 ? 2 : 3; // bytes after the first
    constexpr unsigned char kFirst[] = {0x00, 0xC0, 0xE0, 0xF0};
    out += static_cast<char>(kFirst[more] | ((code >> (6 * more)) & (0x3F >> more)));
    for (int shift = 6 * (more - 1); shift >= 0; shift -= 6)
        out += static_cast<char>(0x80 | ((code >> shift) & 0x3F));
}

// A string of type `tag` as UTF-8, as OpenSSL's ASN1_STRING_to_UTF8 makes it; false for a type it doesn't take
bool to_utf8(const std::string& raw, int tag, std::string& out)
{
    size_t width = 0;
    switch (tag) {
    case 12: // UTF8String
        out = raw;
        return true;
    case 18: // NumericString, PrintableString, T61String, IA5String, UTCTime, GeneralizedTime, VisibleString: a byte each
    case 19:
    case 20:
    case 22:
    case 23:
    case 24:
    case 26:
        width = 1;
        break;
    case 28: // UniversalString
        width = 4;
        break;
    case 30: // BMPString
        width = 2;
        break;
    default:
        return false;
    }
    if (raw.size() % width != 0)
        return false;
    for (size_t i = 0; i < raw.size(); i += width) {
        unsigned long code = 0;
        for (size_t k = 0; k < width; ++k)
            code = (code << 8) | static_cast<unsigned char>(raw[i + k]);
        append_utf8(out, code);
    }
    return true;
}

void push_value(lua_State* L, const std::string& raw, int tag, Encode encode)
{
    std::string utf8;
    if (encode == Encode::Ai5)
        lua_pushlstring(L, raw.data(), raw.size());
    else if (to_utf8(raw, tag, utf8))
        lua_pushlstring(L, utf8.data(), utf8.size());
    else
        lua_pushnil(L);
}

void push_string(lua_State* L, const std::string& text)
{
    lua_pushlstring(L, text.data(), text.size());
}

// LuaSec's name list: { { oid = , name = , value = }, ... }
int push_name(lua_State* L, const std::vector<Certificate::Part>& parts, Encode encode)
{
    lua_createtable(L, static_cast<int>(parts.size()), 0);
    int i = 0;
    for (const Certificate::Part& part : parts) {
        lua_createtable(L, 0, 3);
        push_string(L, part.oid);
        lua_setfield(L, -2, "oid");
        push_string(L, part.name);
        lua_setfield(L, -2, "name");
        push_value(L, part.value, part.tag, encode);
        lua_setfield(L, -2, "value");
        lua_rawseti(L, -2, ++i);
    }
    return 1;
}

// t[key], made if it isn't there (t at the top); true if made
bool push_subtable(lua_State* L, const std::string& key)
{
    push_string(L, key);
    lua_rawget(L, -2);
    if (!lua_isnil(L, -1))
        return false;
    lua_pop(L, 1);
    lua_newtable(L);
    push_string(L, key);
    lua_pushvalue(L, -2);
    lua_rawset(L, -4);
    return true;
}

void append(lua_State* L)
{
    lua_rawseti(L, -2, static_cast<int>(lua_objlen(L, -2)) + 1);
}

int meth_subject(lua_State* L)
{
    const Box* b = box(L, 1);
    return push_name(L, certificate(L, 1).subject(), b->encode);
}

int meth_issuer(lua_State* L)
{
    const Box* b = box(L, 1);
    return push_name(L, certificate(L, 1).issuer(), b->encode);
}

// { ['2.5.29.17'] = { name = 'X509v3 Subject Alternative Name', dNSName = { ... }, iPAddress = { ... }, ... } }
int meth_extensions(lua_State* L)
{
    const Box* b = box(L, 1);
    const Certificate& cert = certificate(L, 1);
    lua_newtable(L);
    std::vector<Certificate::AltName> names;
    if (!cert.alt_names(names))
        return 1;
    push_subtable(L, kAltNames);
    lua_pushstring(L, kAltNamesName);
    lua_setfield(L, -2, "name");
    for (const Certificate::AltName& name : names) {
        const bool made = push_subtable(L, name.kind);
        if (made && !name.name.empty()) { // an otherName's table carries its type's name
            push_string(L, name.name);
            lua_setfield(L, -2, "name");
        }
        if (name.kind == "iPAddress")
            push_string(L, name.value);
        else
            push_value(L, name.value, name.tag, b->encode);
        append(L);
        lua_pop(L, 1);
    }
    lua_pop(L, 1);
    return 1;
}

int meth_digest(lua_State* L)
{
    const Certificate& cert = certificate(L, 1);
    const char* algorithm = luaL_optstring(L, 2, "sha1");
    std::string hex;
    if (!cert.digest(algorithm, hex)) {
        lua_pushnil(L);
        lua_pushfstring(L, "digest algorithm not supported (%s)", algorithm);
        return 2;
    }
    push_string(L, hex);
    return 1;
}

int meth_setencode(lua_State* L)
{
    Box* b = box(L, 1);
    const char* encode = luaL_checkstring(L, 2);
    bool known = true;
    if (std::strncmp(encode, "ai5", 3) == 0)
        b->encode = Encode::Ai5;
    else if (std::strncmp(encode, "utf8", 4) == 0)
        b->encode = Encode::Utf8;
    else
        known = false;
    lua_pushboolean(L, known ? 1 : 0);
    return 1;
}

int meth_getsignaturename(lua_State* L)
{
    push_string(L, certificate(L, 1).signature_name());
    return 1;
}

int meth_notbefore(lua_State* L)
{
    push_string(L, certificate(L, 1).not_before());
    return 1;
}

int meth_notafter(lua_State* L)
{
    push_string(L, certificate(L, 1).not_after());
    return 1;
}

int meth_validat(lua_State* L)
{
    const Certificate& cert = certificate(L, 1);
    const auto when = static_cast<long long>(luaL_checknumber(L, 2));
    lua_pushboolean(L, cert.valid_at(when) ? 1 : 0);
    return 1;
}

int meth_serial(lua_State* L)
{
    push_string(L, certificate(L, 1).serial());
    return 1;
}

int meth_pem(lua_State* L)
{
    push_string(L, certificate(L, 1).pem());
    return 1;
}

int meth_pubkey(lua_State* L)
{
    const Certificate& cert = certificate(L, 1);
    std::string pem, type;
    int bits = 0;
    if (!cert.public_key(pem, type, bits)) {
        lua_pushnil(L);
        return 1;
    }
    push_string(L, pem);
    push_string(L, type);
    lua_pushinteger(L, bits);
    return 3;
}

// issuer:issued(subject, intermediate, ...): true, or nil and OpenSSL's reason
int meth_issued(lua_State* L)
{
    const Certificate& issuer = certificate(L, 1);
    const Certificate& subject = certificate(L, 2);
    const int top = lua_gettop(L);
    for (int i = 3; i <= top; ++i) // all checked before anything's made that an error would leave behind
        certificate(L, i);
    std::vector<const Certificate*> between;
    for (int i = 3; i <= top; ++i)
        between.push_back(box(L, i)->certificate.get());
    const std::string reason = subject.issued_by(issuer, between);
    if (reason.empty()) {
        lua_pushboolean(L, 1);
        return 1;
    }
    lua_pushnil(L);
    push_string(L, reason);
    return 2;
}

int meth_close(lua_State* L)
{
    box(L, 1)->certificate.reset();
    return 0;
}

int meth_tostring(lua_State* L)
{
    lua_pushfstring(L, "X509 certificate: %p", static_cast<const void*>(box(L, 1)->certificate.get())); // closed: null
    return 1;
}

} // namespace

void open(lua_State* L)
{
    if (luaL_newmetatable(L, kCertificate) == 0) {
        lua_pop(L, 1);
        return;
    }
    lua_newtable(L); // __index
    const luaL_Reg methods[] = {
        {"digest", meth_digest},         {"extensions", meth_extensions},
        {"getsignaturename", meth_getsignaturename}, {"issued", meth_issued},
        {"issuer", meth_issuer},         {"notafter", meth_notafter},
        {"notbefore", meth_notbefore},   {"pem", meth_pem},
        {"pubkey", meth_pubkey},         {"serial", meth_serial},
        {"setencode", meth_setencode},   {"subject", meth_subject},
        {"validat", meth_validat},
    };
    for (const luaL_Reg& method : methods) {
        lua_pushcfunction(L, method.func);
        lua_setfield(L, -2, method.name);
    }
    lua_setfield(L, -2, "__index");
    lua_pushcfunction(L, meth_close);
    lua_setfield(L, -2, "__gc");
    lua_pushcfunction(L, meth_close);
    lua_setfield(L, -2, "__close");
    lua_pushcfunction(L, meth_tostring);
    lua_setfield(L, -2, "__tostring");
    lua_pop(L, 1);
}

void push(lua_State* L, std::shared_ptr<const tls::Certificate> certificate)
{
    void* memory = lua_newuserdata(L, sizeof(Box));
    new (memory) Box{std::move(certificate), Encode::Ai5}; // __gc lets go of it (Lua frees the memory)
    luaL_getmetatable(L, kCertificate);
    lua_setmetatable(L, -2);
}

int load(lua_State* L)
{
    size_t size = 0;
    const char* text = luaL_checklstring(L, 1, &size);
    std::shared_ptr<const Certificate> cert = Certificate::from_pem(std::string(text, size));
    if (cert)
        push(L, std::move(cert));
    else
        lua_pushnil(L);
    return 1;
}

} // namespace vanacore::lua_x509
