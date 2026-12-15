#include "lua_tls.hpp"

#include <vanacore/tls_stream.hpp> // winsock2.h first

#include "log.hpp"
#include "lua_x509.hpp"

#include <lua.hpp>
#include <ws2tcpip.h>

#include <atomic>
#include <memory>
#include <string>
#include <vector>

#pragma warning(push)
#pragma warning(disable : 4068) // LuaSocket's #pragma GCC visibility
extern "C" {
#include "../../third_party/luasocket/src/buffer.h"
#include "../../third_party/luasocket/src/socket.h"
}
#pragma warning(pop)

namespace vanacore::lua_tls {
namespace {

using tls::Stream;

constexpr const char* kConnection = "SSL:Connection"; // LuaSec's name for it
constexpr int kTls = -100;                            // an io failure the TLS says the reason for (LuaSec's LSEC_IO_SSL)
constexpr int kWaitRead = 1;                          // LuaSocket's WAITFD_R and WAITFD_W (wsocket.c)
constexpr int kWaitWrite = 2;

enum class State { New, Connected, Closed };

// The userdata, as LuaSec's p_ssl: the socket, LuaSocket's io, buffer and timeout over it, and the TLS
struct Connection {
    t_socket sock;
    t_io io;
    t_buffer buf;
    t_timeout tm;
    Stream* stream; // owned; null once closed
    State state;
    int last;          // the Stream result behind kTls
    bool verify_peer;  // the addon asked for the server's certificate to be checked (verify 'peer')
    bool keep_going;   // ... and for its connection to go on whatever the check found (verifyext 'lsec_continue')
    bool list_reasons; // getpeerverification lists the reasons by depth (verifyext 'lsec_continue' or 'lsec_ignore_purpose')
};

// A check failing when an addon asked for one: LuaSec (OpenSSL) refuses the connection at the handshake, VanaCore lets
// it carry on (an addon that asks getpeerverification still learns), and says so in its log. A few lines a session.
void log_unchecked(Stream& stream)
{
    static std::atomic<int> lines{0};
    constexpr int kMostLines = 20;
    const int line = ++lines;
    if (line > kMostLines)
        return;
    const std::string host = stream.host().empty() ? "the server" : stream.host();
    const std::string problem = stream.ca_problem().empty() ? "" : "; " + stream.ca_problem();
    log::write(L"ssl.wrap: %hs's certificate didn't check out (%hs%hs). The addon asked for it to be checked (verify "
               L"'peer'), which LuaSec would refuse the connection for; VanaCore lets it carry on.%hs",
               host.c_str(), stream.certificate_reason().c_str(), problem.c_str(),
               line == kMostLines ? " (no more of these lines this session)" : "");
}

Connection* check(lua_State* L)
{
    return static_cast<Connection*>(luaL_checkudata(L, 1, kConnection));
}

// What a Stream call coming to `result` means to the io: IO_DONE, a failure, or `again` once the socket is ready (waits
// for it as long as `tm` lets, as LuaSec does)
int settle(Connection* c, int result, p_timeout tm, bool& again)
{
    again = false;
    c->last = result;
    switch (result) {
    case Stream::Done:
        return IO_DONE;
    case Stream::WantRead:
    case Stream::WantWrite: {
        const int waited = socket_waitfd(&c->sock, result == Stream::WantRead ? kWaitRead : kWaitWrite, tm);
        if (waited == IO_TIMEOUT)
            return kTls; // "wantread", "wantwrite"
        again = waited == IO_DONE;
        return waited;
    }
    case Stream::Closed:
        return IO_CLOSED;
    case Stream::SocketError: {
        const int code = c->stream->socket_error();
        return code > 0 ? code : IO_UNKNOWN;
    }
    default:
        return kTls;
    }
}

int io_send(void* ctx, const char* data, size_t count, size_t* sent, p_timeout tm)
{
    auto* c = static_cast<Connection*>(ctx);
    *sent = 0;
    if (c->state != State::Connected)
        return IO_CLOSED;
    for (;;) {
        bool again;
        const int done = settle(c, c->stream->write(data, count, *sent), tm, again);
        if (!again)
            return done;
    }
}

int io_recv(void* ctx, char* data, size_t count, size_t* got, p_timeout tm)
{
    auto* c = static_cast<Connection*>(ctx);
    *got = 0;
    if (c->state != State::Connected)
        return IO_CLOSED;
    for (;;) {
        bool again;
        const int done = settle(c, c->stream->read(data, count, *got), tm, again);
        if (!again)
            return done;
    }
}

// cppcheck-suppress constParameterCallback ; LuaSocket's p_error takes a void*
const char* io_error(void* ctx, int err)
{
    const auto* c = static_cast<const Connection*>(ctx);
    if (err != kTls)
        return socket_strerror(err);
    if (c->last == Stream::WantRead)
        return "wantread";
    if (c->last == Stream::WantWrite)
        return "wantwrite";
    return c->stream != nullptr ? c->stream->error().c_str() : "closed";
}

int meth_dohandshake(lua_State* L)
{
    Connection* c = check(L);
    int err = IO_CLOSED;
    if (c->stream != nullptr) {
        timeout_markstart(&c->tm);
        bool again = true;
        while (again)
            err = settle(c, c->stream->handshake(), &c->tm, again);
        if (err == IO_DONE && c->state != State::Connected) {
            c->state = State::Connected;
            if (c->verify_peer && !c->keep_going && !c->stream->certificate_check().empty())
                log_unchecked(*c->stream);
        }
    }
    if (err == IO_DONE) {
        lua_pushboolean(L, 1);
        return 1;
    }
    lua_pushboolean(L, 0);
    lua_pushstring(L, io_error(c, err));
    return 2;
}

int meth_receive(lua_State* L)
{
    return buffer_meth_receive(L, &check(L)->buf);
}

int meth_send(lua_State* L)
{
    return buffer_meth_send(L, &check(L)->buf);
}

int meth_settimeout(lua_State* L)
{
    return timeout_meth_settimeout(L, &check(L)->tm);
}

int meth_getstats(lua_State* L)
{
    return buffer_meth_getstats(L, &check(L)->buf);
}

int meth_setstats(lua_State* L)
{
    return buffer_meth_setstats(L, &check(L)->buf);
}

int meth_getfd(lua_State* L)
{
    // as LuaSec's (and LuaSocket's): an int, so a closed one is -1
    lua_pushnumber(L, static_cast<lua_Number>(static_cast<int>(check(L)->sock)));
    return 1;
}

int meth_dirty(lua_State* L)
{
    Connection* c = check(L);
    lua_pushboolean(L, !buffer_isempty(&c->buf) || (c->stream != nullptr && c->stream->pending()));
    return 1;
}

int meth_want(lua_State* L)
{
    const Connection* c = check(L);
    const char* want = "nothing";
    if (c->stream != nullptr && c->last == Stream::WantRead)
        want = "read";
    else if (c->stream != nullptr && c->last == Stream::WantWrite)
        want = "write";
    lua_pushstring(L, want);
    return 1;
}

int meth_sni(lua_State* L)
{
    Connection* c = check(L);
    const char* host = luaL_checkstring(L, 2);
    if (c->stream != nullptr)
        c->stream->set_host(host);
    return 0;
}

int meth_getalpn(lua_State* L)
{
    const Connection* c = check(L);
    const std::string alpn = c->stream != nullptr ? c->stream->alpn() : std::string();
    if (alpn.empty())
        lua_pushnil(L);
    else
        lua_pushlstring(L, alpn.data(), alpn.size());
    return 1;
}

// LuaSec's for a client: no server name of its own
int meth_getsniname(lua_State* L)
{
    check(L);
    lua_pushnil(L);
    return 1;
}

// Whether the server's certificate checked out against the CA certificates given: true, or false and OpenSSL's reason
// (with lsec_continue or lsec_ignore_purpose, its reasons by depth: { [depth + 1] = { reason, ... } }), as LuaSec's
int meth_getpeerverification(lua_State* L)
{
    const Connection* c = check(L);
    if (c->state != State::Connected || c->stream == nullptr) {
        lua_pushboolean(L, 0);
        lua_pushstring(L, "closed");
        return 2;
    }
    const std::vector<tls::Failure>& failures = c->stream->certificate_check();
    if (failures.empty()) {
        lua_pushboolean(L, 1);
        return 1;
    }
    lua_pushboolean(L, 0);
    if (c->list_reasons) {
        lua_newtable(L);
        for (const tls::Failure& failure : failures) {
            lua_createtable(L, static_cast<int>(failure.reasons.size()), 0);
            int i = 0;
            for (const std::string& reason : failure.reasons) {
                lua_pushlstring(L, reason.data(), reason.size());
                lua_rawseti(L, -2, ++i);
            }
            lua_rawseti(L, -2, failure.depth + 1);
        }
    } else {
        const std::string reason = c->stream->certificate_reason();
        lua_pushlstring(L, reason.data(), reason.size());
    }
    return 2;
}

// The server's certificates as it sent them: getpeercertificate(n) the nth (1, its own, by default), getpeerchain()
// all of them. nil and "closed" before the handshake or after close.
bool push_peer(lua_State* L, const Connection* c, std::vector<std::string>& chain)
{
    if (c->state != State::Connected || c->stream == nullptr) {
        lua_pushnil(L);
        lua_pushstring(L, "closed");
        return false;
    }
    chain = c->stream->peer_certificates();
    return true;
}

void push_certificate(lua_State* L, const std::string& der)
{
    std::shared_ptr<const tls::Certificate> cert =
        tls::Certificate::from_der(reinterpret_cast<const unsigned char*>(der.data()), der.size());
    if (cert)
        lua_x509::push(L, std::move(cert));
    else
        lua_pushnil(L);
}

int meth_getpeercertificate(lua_State* L)
{
    const Connection* c = check(L);
    const lua_Integer n = luaL_optinteger(L, 2, 1);
    std::vector<std::string> chain;
    if (!push_peer(L, c, chain))
        return 2;
    if (n < 1) {
        lua_pushnil(L);
        lua_pushstring(L, "invalid certificate index");
        return 2;
    }
    if (static_cast<size_t>(n) > chain.size())
        lua_pushnil(L);
    else
        push_certificate(L, chain[static_cast<size_t>(n) - 1]);
    return 1;
}

int meth_getpeerchain(lua_State* L)
{
    const Connection* c = check(L);
    std::vector<std::string> chain;
    if (!push_peer(L, c, chain))
        return 2;
    lua_createtable(L, static_cast<int>(chain.size()), 0);
    int i = 0;
    for (const std::string& der : chain) {
        push_certificate(L, der);
        lua_rawseti(L, -2, ++i);
    }
    return 1;
}

int meth_info(lua_State* L)
{
    const Connection* c = check(L);
    if (c->state != State::Connected || c->stream == nullptr) {
        lua_pushnil(L);
        lua_pushstring(L, "closed");
        return 2;
    }
    const char* field = luaL_optstring(L, 2, nullptr);
    lua_createtable(L, 0, 5);
    const int bits = c->stream->cipher_bits();
    lua_pushinteger(L, bits);
    lua_setfield(L, -2, "bits");
    lua_pushinteger(L, bits);
    lua_setfield(L, -2, "algbits");
    lua_pushstring(L, c->stream->cipher().c_str());
    lua_setfield(L, -2, "cipher");
    lua_pushstring(L, c->stream->version().c_str());
    lua_setfield(L, -2, "protocol");
    lua_pushboolean(L, 0);
    lua_setfield(L, -2, "export");
    if (field != nullptr)
        lua_getfield(L, -1, field); // info('compression') is nil: no compression
    return 1;
}

// LuaSec's methods VanaCore hasn't (an upvalue names it): nil and why
int not_here(lua_State* L)
{
    check(L);
    lua_pushnil(L);
    lua_pushvalue(L, lua_upvalueindex(1));
    return 2;
}

int meth_close(lua_State* L)
{
    Connection* c = check(L);
    if (c->stream != nullptr) {
        c->stream->close_notify();
        delete c->stream;
        c->stream = nullptr;
    }
    if (c->sock != SOCKET_INVALID)
        socket_destroy(&c->sock);
    c->state = State::Closed;
    return 0;
}

int meth_tostring(lua_State* L)
{
    const Connection* c = check(L);
    lua_pushfstring(L, "SSL connection: %p%s", static_cast<const void*>(c), c->state == State::Closed ? " (closed)" : "");
    return 1;
}

void set_function(lua_State* L, const char* name, lua_CFunction function)
{
    lua_pushcfunction(L, function);
    lua_setfield(L, -2, name);
}

void register_connection(lua_State* L)
{
    if (luaL_newmetatable(L, kConnection) == 0) {
        lua_pop(L, 1);
        return;
    }
    lua_newtable(L); // __index
    const luaL_Reg methods[] = {
        {"close", meth_close},           {"dirty", meth_dirty},
        {"dohandshake", meth_dohandshake}, {"getalpn", meth_getalpn},
        {"getfd", meth_getfd},           {"getpeercertificate", meth_getpeercertificate},
        {"getpeerchain", meth_getpeerchain}, {"getpeerverification", meth_getpeerverification},
        {"getsniname", meth_getsniname}, {"getstats", meth_getstats},
        {"info", meth_info},             {"receive", meth_receive},
        {"send", meth_send},             {"setstats", meth_setstats},
        {"settimeout", meth_settimeout}, {"sni", meth_sni},
        {"want", meth_want},
    };
    for (const luaL_Reg& method : methods)
        set_function(L, method.name, method.func);
    for (const char* name : {"getlocalcertificate", "getlocalchain", "getfinished", "getpeerfinished",
                             "exportkeyingmaterial", "setdane", "settlsa"}) {
        lua_pushfstring(L, "%s isn't available in VanaCore", name);
        lua_pushcclosure(L, not_here, 1);
        lua_setfield(L, -2, name);
    }
    lua_setfield(L, -2, "__index");
    set_function(L, "__gc", meth_close);
    set_function(L, "__close", meth_close);
    set_function(L, "__tostring", meth_tostring);
    lua_pop(L, 1);
}

int optional_number(lua_State* L, int table, const char* name, int otherwise)
{
    lua_getfield(L, table, name);
    const int value = lua_isnumber(L, -1) ? static_cast<int>(lua_tointeger(L, -1)) : otherwise;
    lua_pop(L, 1);
    return value;
}

bool optional_flag(lua_State* L, int table, const char* name)
{
    lua_getfield(L, table, name);
    const bool value = lua_toboolean(L, -1) != 0;
    lua_pop(L, 1);
    return value;
}

std::string optional_string(lua_State* L, int table, const char* name)
{
    lua_getfield(L, table, name);
    size_t size = 0;
    const char* text = lua_type(L, -1) == LUA_TSTRING ? lua_tolstring(L, -1, &size) : nullptr;
    std::string value = text != nullptr ? std::string(text, size) : std::string();
    lua_pop(L, 1);
    return value;
}

// create(settings, fd): settings as compat\https.lua's newcontext makes them ({ min = 12, max = 13, alpn = { ... },
// verify = true, keep_going = , list_reasons = , ignore_purpose = , ca = <PEM>, capath = , ca_problem = });
// the connection takes the socket `fd` (ssl.wrap then takes it from the LuaSocket socket). nil and why if it can't.
int create(lua_State* L)
{
    luaL_checktype(L, 1, LUA_TTABLE);
    const lua_Number number = luaL_checknumber(L, 2);
    if (number < 0) { // a closed socket's
        lua_pushnil(L);
        lua_pushstring(L, "closed");
        return 2;
    }
    const auto fd = static_cast<t_socket>(number);
    Stream::Options options;
    options.min_version = optional_number(L, 1, "min", 12);
    options.max_version = optional_number(L, 1, "max", 13);
    options.ca = optional_string(L, 1, "ca");
    options.ca_dir = optional_string(L, 1, "capath");
    options.ca_problem = optional_string(L, 1, "ca_problem");
    options.ignore_purpose = optional_flag(L, 1, "ignore_purpose");
    const bool verify_peer = optional_flag(L, 1, "verify");
    const bool keep_going = optional_flag(L, 1, "keep_going");
    const bool list_reasons = optional_flag(L, 1, "list_reasons");
    lua_getfield(L, 1, "alpn");
    if (lua_istable(L, -1)) {
        for (int i = 1;; ++i) {
            lua_rawgeti(L, -1, i);
            const char* name = lua_tostring(L, -1);
            lua_pop(L, 1);
            if (name == nullptr)
                break;
            options.alpn.emplace_back(name);
        }
    }
    lua_pop(L, 1);

    // the userdata first, closed, so a failure leaves the addon's socket as it was
    auto* c = static_cast<Connection*>(lua_newuserdata(L, sizeof(Connection)));
    *c = Connection{};
    c->sock = SOCKET_INVALID;
    c->state = State::Closed;
    luaL_getmetatable(L, kConnection);
    lua_setmetatable(L, -2);
    std::string error;
    std::unique_ptr<Stream> stream = Stream::create(fd, options, error);
    if (!stream) {
        lua_pushnil(L);
        lua_pushstring(L, error.c_str());
        return 2;
    }
    c->sock = fd;
    socket_setnonblocking(&c->sock);
    c->stream = stream.release();
    c->state = State::New;
    c->last = Stream::Done;
    c->verify_peer = verify_peer;
    c->keep_going = keep_going;
    c->list_reasons = list_reasons;
    io_init(&c->io, &io_send, &io_recv, &io_error, c);
    timeout_init(&c->tm, -1, -1);
    buffer_init(&c->buf, &c->io, &c->tm);
    return 1;
}

} // namespace

int open(lua_State* L)
{
    register_connection(L);
    lua_x509::open(L);
    lua_createtable(L, 0, 3);
    set_function(L, "create", create);
    set_function(L, "x509_load", lua_x509::load); // ssl.x509.load
    lua_pushnumber(L, static_cast<lua_Number>(SOCKET_INVALID));
    lua_setfield(L, -2, "SOCKET_INVALID");
    return 1;
}

} // namespace vanacore::lua_tls
