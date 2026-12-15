#pragma once

// TLS as a client over a socket that's already connected and non-blocking, through the Mbed TLS built into VanaCore
// (third_party\mbedtls, the VanaCore.Tls library): what LuaSec's ssl.wrap gives addons (src\core\lua_tls.cpp). No call
// waits: each does what the socket lets it and says what it's waiting for, as OpenSSL's do on a non-blocking socket.
// TLS 1.2 and 1.3. The server's certificate never stops a handshake: certificate_check() says how it fares against the
// CA certificates given. The socket stays the caller's. One thread at a time per stream; several streams on several
// threads are fine. Include winsock2.h before windows.h, as this does.

#include <winsock2.h>

#include <vanacore/tls_cert.hpp>

#include <cstddef>
#include <memory>
#include <string>
#include <vector>

namespace vanacore::tls {

class Stream {
public:
    // What a call came to
    enum Result {
        Done = 0,         // did what it was asked (read: `got` bytes, at least one)
        WantRead = -1,    // waits for the socket to have something to read
        WantWrite = -2,   // waits for the socket to take more
        Closed = -3,      // the connection ended (the server's close, or the socket's)
        SocketError = -4, // the socket failed: socket_error() is Windows' code
        Failed = -5,      // TLS failed: error() says why
    };

    struct Options {
        int min_version = 12; // 12 TLS 1.2, 13 TLS 1.3
        int max_version = 13;
        std::vector<std::string> alpn; // the protocols offered (ALPN), none for none
        std::string ca;                // CA certificates to check the server's against (PEM: an addon's cafile)
        std::string ca_dir;            // a folder of them (an addon's capath)
        std::string ca_problem;        // why the addon's CA certificates aren't here, if they aren't
        bool ignore_purpose = false;   // a certificate not meant for a TLS server still checks out (lsec_ignore_purpose)
    };

    Stream(const Stream&) = delete;
    Stream& operator=(const Stream&) = delete;
    ~Stream();

    // A stream over `socket`, nothing sent yet; null, with the reason in `error`, if Mbed TLS won't take the options
    static std::unique_ptr<Stream> create(SOCKET socket, const Options& options, std::string& error);

    // The server's name to send (SNI), before the handshake
    void set_host(const std::string& host);

    int handshake();
    int read(char* data, size_t size, size_t& got);
    // Mbed TLS's rule: after WantRead or WantWrite, call again with the same data
    int write(const char* data, size_t size, size_t& sent);
    // Tells the server the connection is closing (best effort: what the socket takes now)
    void close_notify();

    bool connected() const;
    bool pending() const; // read() has bytes already received
    std::string version() const; // "TLSv1.3"
    std::string cipher() const;  // Mbed TLS's name for it, "TLS1-3-AES-256-GCM-SHA384"
    int cipher_bits() const;
    std::string alpn() const; // the protocol the server chose, empty for none
    const std::string& host() const; // the name set_host gave, empty for none

    // The server's certificates as it sent them, its own first (DER each); none before the handshake
    std::vector<std::string> peer_certificates() const;
    // How the server's certificate fares against the CA certificates given, as LuaSec's OpenSSL checks it (the dates,
    // the chain to a CA given, that it's meant for a TLS server; not its names): each certificate of the chain that
    // failed, or none if it checked out. Checked the first time this is asked, after the handshake.
    const std::vector<Failure>& certificate_check();
    std::string certificate_reason(); // the one reason OpenSSL's verify result gives; empty if it checked out
    // Why the CA certificates given didn't count, if they didn't: Options::ca_problem, or none in them could be read
    const std::string& ca_problem() const;

    int socket_error() const;
    const std::string& error() const { return error_; }

private:
    struct State;
    explicit Stream(std::unique_ptr<State> state);
    int outcome(int code);
    std::unique_ptr<State> state_;
    std::string error_;
};

} // namespace vanacore::tls
