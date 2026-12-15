// TLS over an addon's own non-blocking socket, through the built-in Mbed TLS (tls_stream.hpp)

#include <vanacore/tls_stream.hpp>

#include "library.hpp"

#include <mbedtls/error.h>
#include <mbedtls/net_sockets.h>
#include <mbedtls/ssl.h>
#include <mbedtls/ssl_ciphersuites.h>

#include <mutex>

namespace vanacore::tls {

struct Stream::State {
    SOCKET socket = INVALID_SOCKET;
    mbedtls_ssl_config config{};
    mbedtls_ssl_context ssl{};
    std::vector<std::string> alpn;
    std::vector<const char*> alpn_list; // alpn's, null-ended, as Mbed TLS keeps it
    int wsa = 0;                        // Windows' code for the socket's last failure
    bool connected = false;

    State()
    {
        mbedtls_ssl_config_init(&config);
        mbedtls_ssl_init(&ssl);
    }

    ~State()
    {
        mbedtls_ssl_free(&ssl);
        mbedtls_ssl_config_free(&config);
    }

    // Mbed TLS's send and receive, straight to the socket: it's non-blocking, so neither waits under the lock
    static int send(void* self, const unsigned char* data, size_t size)
    {
        auto* state = static_cast<State*>(self);
        const int sent = ::send(state->socket, reinterpret_cast<const char*>(data), static_cast<int>(size), 0);
        if (sent >= 0)
            return sent;
        state->wsa = WSAGetLastError();
        return state->wsa == WSAEWOULDBLOCK ? MBEDTLS_ERR_SSL_WANT_WRITE : MBEDTLS_ERR_NET_SEND_FAILED;
    }

    static int receive(void* self, unsigned char* data, size_t size)
    {
        auto* state = static_cast<State*>(self);
        const int received = ::recv(state->socket, reinterpret_cast<char*>(data), static_cast<int>(size), 0);
        if (received >= 0)
            return received; // 0: the server closed it
        state->wsa = WSAGetLastError();
        return state->wsa == WSAEWOULDBLOCK ? MBEDTLS_ERR_SSL_WANT_READ : MBEDTLS_ERR_NET_RECV_FAILED;
    }

    int configure(const Options& options)
    {
        int result = mbedtls_ssl_config_defaults(&config, MBEDTLS_SSL_IS_CLIENT, MBEDTLS_SSL_TRANSPORT_STREAM,
                                                 MBEDTLS_SSL_PRESET_DEFAULT);
        if (result != 0)
            return result;
        mbedtls_ssl_conf_authmode(&config, MBEDTLS_SSL_VERIFY_NONE);
        mbedtls_ssl_conf_min_tls_version(&config, options.min_version == 13 ? MBEDTLS_SSL_VERSION_TLS1_3
                                                                             : MBEDTLS_SSL_VERSION_TLS1_2);
        mbedtls_ssl_conf_max_tls_version(&config, options.max_version == 12 ? MBEDTLS_SSL_VERSION_TLS1_2
                                                                             : MBEDTLS_SSL_VERSION_TLS1_3);
        if (!options.alpn.empty()) {
            alpn = options.alpn;
            for (const std::string& name : alpn)
                alpn_list.push_back(name.c_str());
            alpn_list.push_back(nullptr);
            result = mbedtls_ssl_conf_alpn_protocols(&config, alpn_list.data());
            if (result != 0)
                return result;
        }
        result = mbedtls_ssl_setup(&ssl, &config);
        if (result == 0)
            mbedtls_ssl_set_bio(&ssl, this, &State::send, &State::receive, nullptr);
        return result;
    }
};

namespace {

std::string mbedtls_text(int code)
{
    char text[200] = "";
    mbedtls_strerror(code, text, sizeof(text));
    return text[0] != '\0' ? std::string(text) : "Mbed TLS error -0x" + std::to_string(-code);
}

} // namespace

Stream::Stream(std::unique_ptr<State> state) : state_(std::move(state)) {}

Stream::~Stream()
{
    const std::lock_guard<std::mutex> hold(library::lock());
    state_.reset();
}

std::unique_ptr<Stream> Stream::create(SOCKET socket, const Options& options, std::string& error)
{
    auto state = std::make_unique<State>();
    state->socket = socket;
    const std::lock_guard<std::mutex> hold(library::lock());
    const psa_status_t started = library::start();
    if (started != PSA_SUCCESS) {
        error = "the built-in TLS wouldn't start (PSA " + std::to_string(started) + ")";
        return nullptr;
    }
    const int result = state->configure(options);
    if (result != 0) {
        error = "the built-in TLS wouldn't start (" + mbedtls_text(result) + ")";
        return nullptr;
    }
    return std::unique_ptr<Stream>(new Stream(std::move(state)));
}

// A result of Mbed TLS's as a Result (error_ set for Failed)
int Stream::outcome(int code)
{
    switch (code) {
    case MBEDTLS_ERR_SSL_WANT_READ:
        return WantRead;
    case MBEDTLS_ERR_SSL_WANT_WRITE:
        return WantWrite;
    case MBEDTLS_ERR_SSL_CONN_EOF:
    case MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY:
        return Closed;
    case MBEDTLS_ERR_NET_SEND_FAILED:
    case MBEDTLS_ERR_NET_RECV_FAILED:
        return SocketError;
    default:
        error_ = mbedtls_text(code);
        return Failed;
    }
}

void Stream::set_host(const std::string& host)
{
    const std::lock_guard<std::mutex> hold(library::lock());
    if (!state_->connected)
        mbedtls_ssl_set_hostname(&state_->ssl, host.c_str());
}

int Stream::handshake()
{
    const std::lock_guard<std::mutex> hold(library::lock());
    if (state_->connected)
        return Done;
    const int result = mbedtls_ssl_handshake(&state_->ssl);
    if (result != 0)
        return outcome(result);
    state_->connected = true;
    return Done;
}

int Stream::read(char* data, size_t size, size_t& got)
{
    got = 0;
    const std::lock_guard<std::mutex> hold(library::lock());
    for (;;) {
        const int result = mbedtls_ssl_read(&state_->ssl, reinterpret_cast<unsigned char*>(data), size);
        if (result > 0) {
            got = static_cast<size_t>(result);
            return Done;
        }
        if (result == 0)
            return Closed;
        if (result != MBEDTLS_ERR_SSL_RECEIVED_NEW_SESSION_TICKET) // TLS 1.3's tickets: read on
            return outcome(result);
    }
}

int Stream::write(const char* data, size_t size, size_t& sent)
{
    sent = 0;
    const std::lock_guard<std::mutex> hold(library::lock());
    int result = mbedtls_ssl_write(&state_->ssl, reinterpret_cast<const unsigned char*>(data), size);
    if (result == MBEDTLS_ERR_SSL_RECEIVED_NEW_SESSION_TICKET) // TLS 1.3's ticket, held back by a read (bundled.cpp)
        result = mbedtls_ssl_write(&state_->ssl, reinterpret_cast<const unsigned char*>(data), size);
    if (result < 0)
        return outcome(result);
    sent = static_cast<size_t>(result);
    return Done;
}

void Stream::close_notify()
{
    const std::lock_guard<std::mutex> hold(library::lock());
    if (state_->connected)
        mbedtls_ssl_close_notify(&state_->ssl);
    state_->connected = false;
}

bool Stream::connected() const
{
    return state_->connected;
}

bool Stream::pending() const
{
    const std::lock_guard<std::mutex> hold(library::lock());
    return mbedtls_ssl_get_bytes_avail(&state_->ssl) > 0;
}

std::string Stream::version() const
{
    const std::lock_guard<std::mutex> hold(library::lock());
    return mbedtls_ssl_get_version(&state_->ssl);
}

std::string Stream::cipher() const
{
    const std::lock_guard<std::mutex> hold(library::lock());
    const char* name = mbedtls_ssl_get_ciphersuite(&state_->ssl);
    return name != nullptr ? name : "";
}

int Stream::cipher_bits() const
{
    const std::lock_guard<std::mutex> hold(library::lock());
    const mbedtls_ssl_ciphersuite_t* suite =
        mbedtls_ssl_ciphersuite_from_id(mbedtls_ssl_get_ciphersuite_id_from_ssl(&state_->ssl));
    return suite != nullptr ? static_cast<int>(mbedtls_ssl_ciphersuite_get_cipher_key_bitlen(suite)) : 0;
}

std::string Stream::alpn() const
{
    const std::lock_guard<std::mutex> hold(library::lock());
    const char* name = mbedtls_ssl_get_alpn_protocol(&state_->ssl);
    return name != nullptr ? name : "";
}

int Stream::socket_error() const
{
    return state_->wsa;
}

} // namespace vanacore::tls
