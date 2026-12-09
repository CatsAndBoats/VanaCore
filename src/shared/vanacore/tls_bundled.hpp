#pragma once

// TLS 1.3 through the Mbed TLS built into VanaCore (third_party\mbedtls, the VanaCore.Tls library), for a server that
// takes nothing older than 1.3 on a Windows whose own TLS (Schannel) has no 1.3: Windows 10 and older. tls.hpp's
// connect() turns to it only once Windows' own handshakes have failed. Include winsock2.h before windows.h, as tls.hpp
// does.

#include <winsock2.h>

#include <cstddef>
#include <memory>
#include <string>

namespace vanacore::tls {

// One TLS 1.3 connection over a socket that's already connected, as a client. The server's certificate isn't checked
// here (LandSandBoat's is self-signed): certificate() gives it to the caller. One thread at a time per connection;
// several connections on several threads are fine.
class Bundled {
public:
    Bundled(const Bundled&) = delete;
    Bundled& operator=(const Bundled&) = delete;
    ~Bundled();

    // Runs the handshake over `socket`, offering TLS 1.3 alone; null, with the reason in `error`, if it fails. The
    // socket's timeouts bound each receive. The socket stays the caller's.
    static std::unique_ptr<Bundled> handshake(SOCKET socket, const std::wstring& host, std::wstring& error);

    // The server's certificate (DER), empty if it presented none
    std::string certificate() const;

    // Sends `size` bytes
    bool write(const char* data, size_t size);

    // Appends to `text` what the server has sent: everything already received, else one receive's worth (which can be
    // nothing yet). False once the connection ends or fails (the reason in `error`, empty for a plain close).
    bool read_some(std::string& text, std::wstring& error);

private:
    struct State;
    explicit Bundled(std::unique_ptr<State> state);
    bool send_out();
    int decrypt(std::string& text);
    std::unique_ptr<State> state_;
};

} // namespace vanacore::tls
