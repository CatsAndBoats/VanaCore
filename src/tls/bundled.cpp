// TLS 1.3 through the built-in Mbed TLS (tls_bundled.hpp)

#include <vanacore/tls_bundled.hpp>

#include "library.hpp"

#include <mbedtls/ssl.h>
#include <mbedtls/x509_crt.h>

#include <cstdio>
#include <cstring>
#include <mutex>
#include <vector>

#pragma comment(lib, "ws2_32.lib")
#pragma comment(lib, "bcrypt.lib") // Mbed TLS's randomness: BCryptGenRandom

namespace vanacore::tls {

namespace {

// Records go through State's buffers, and the socket is read and written outside the lock (library.hpp).
std::mutex& library_lock()
{
    return library::lock();
}

std::wstring code_text(int code)
{
    return library::code_text(code);
}

std::string narrow(const std::wstring& text)
{
    std::string out;
    out.reserve(text.size());
    for (const wchar_t c : text)
        out.push_back(c < 0x80 ? static_cast<char>(c) : '?');
    return out;
}

} // namespace

struct Bundled::State {
    SOCKET socket = INVALID_SOCKET;
    mbedtls_ssl_config config{};
    mbedtls_ssl_context ssl{};
    std::vector<unsigned char> in; // received, not yet taken by Mbed TLS
    size_t in_at = 0;
    std::vector<unsigned char> out; // Mbed TLS's records, not yet sent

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

    // Mbed TLS's send: kept for send_out
    static int give(void* self, const unsigned char* data, size_t size)
    {
        auto* state = static_cast<State*>(self);
        state->out.insert(state->out.end(), data, data + size);
        return static_cast<int>(size);
    }

    // Mbed TLS's receive: from what receive() got, else "wait for more"
    static int take(void* self, unsigned char* data, size_t size)
    {
        auto* state = static_cast<State*>(self);
        const size_t left = state->in.size() - state->in_at;
        if (left == 0)
            return MBEDTLS_ERR_SSL_WANT_READ;
        const size_t part = size < left ? size : left;
        std::memcpy(data, state->in.data() + state->in_at, part);
        state->in_at += part;
        if (state->in_at == state->in.size()) {
            state->in.clear();
            state->in_at = 0;
        }
        return static_cast<int>(part);
    }

    // Appends what the socket has to `in` (outside the lock); false when it's closed, timed out or failed
    bool receive()
    {
        char chunk[16384];
        const int received = recv(socket, chunk, sizeof(chunk), 0);
        if (received <= 0)
            return false;
        in.insert(in.end(), chunk, chunk + received);
        return true;
    }
};

Bundled::Bundled(std::unique_ptr<State> state) : state_(std::move(state)) {}

Bundled::~Bundled()
{
    const std::lock_guard<std::mutex> hold(library_lock());
    state_.reset();
}

bool Bundled::send_out()
{
    std::vector<unsigned char> sending;
    sending.swap(state_->out);
    const char* data = reinterpret_cast<const char*>(sending.data());
    size_t size = sending.size();
    while (size > 0) {
        const int sent = ::send(state_->socket, data, static_cast<int>(size), 0);
        if (sent <= 0)
            return false;
        data += sent;
        size -= static_cast<size_t>(sent);
    }
    return true;
}

std::unique_ptr<Bundled> Bundled::handshake(SOCKET socket, const std::wstring& host, std::wstring& error)
{
    auto state = std::make_unique<State>();
    state->socket = socket;
    {
        const std::lock_guard<std::mutex> hold(library_lock());
        const psa_status_t started = library::start();
        if (started != PSA_SUCCESS) {
            error = L"the built-in TLS wouldn't start (PSA " + std::to_wstring(started) + L")";
            return nullptr;
        }
        int result = mbedtls_ssl_config_defaults(&state->config, MBEDTLS_SSL_IS_CLIENT, MBEDTLS_SSL_TRANSPORT_STREAM,
                                                 MBEDTLS_SSL_PRESET_DEFAULT);
        if (result == 0) {
            // the key is the caller's to check (tls::Client::server_key), as with Windows' TLS
            mbedtls_ssl_conf_authmode(&state->config, MBEDTLS_SSL_VERIFY_NONE);
            mbedtls_ssl_conf_min_tls_version(&state->config, MBEDTLS_SSL_VERSION_TLS1_3);
            mbedtls_ssl_conf_max_tls_version(&state->config, MBEDTLS_SSL_VERSION_TLS1_3);
            result = mbedtls_ssl_setup(&state->ssl, &state->config);
        }
        if (result == 0)
            result = mbedtls_ssl_set_hostname(&state->ssl, narrow(host).c_str());
        if (result != 0) {
            error = L"the built-in TLS wouldn't start (" + code_text(result) + L")";
            return nullptr;
        }
        mbedtls_ssl_set_bio(&state->ssl, state.get(), &State::give, &State::take, nullptr);
    }
    std::unique_ptr<Bundled> client(new Bundled(std::move(state)));
    for (;;) {
        int result;
        {
            const std::lock_guard<std::mutex> hold(library_lock());
            result = mbedtls_ssl_handshake(&client->state_->ssl);
        }
        if (!client->send_out()) {
            error = L"couldn't send the TLS handshake";
            return nullptr;
        }
        if (result == 0)
            return client;
        if (result == MBEDTLS_ERR_SSL_WANT_WRITE)
            continue;
        if (result != MBEDTLS_ERR_SSL_WANT_READ) {
            error = L"the TLS 1.3 handshake failed (" + code_text(result) + L")";
            return nullptr;
        }
        if (!client->state_->receive()) {
            error = L"the connection closed during the TLS 1.3 handshake";
            return nullptr;
        }
    }
}

std::string Bundled::certificate() const
{
    const std::lock_guard<std::mutex> hold(library_lock());
    const mbedtls_x509_crt* const certificate = mbedtls_ssl_get_peer_cert(&state_->ssl);
    if (certificate == nullptr || certificate->raw.p == nullptr)
        return {};
    return std::string(reinterpret_cast<const char*>(certificate->raw.p), certificate->raw.len);
}

bool Bundled::write(const char* data, size_t size)
{
    {
        const std::lock_guard<std::mutex> hold(library_lock());
        while (size > 0) {
            const int written = mbedtls_ssl_write(&state_->ssl, reinterpret_cast<const unsigned char*>(data), size);
            if (written == MBEDTLS_ERR_SSL_RECEIVED_NEW_SESSION_TICKET)
                continue; // a ticket held back by a read (decrypt): handled by this call, which wrote nothing
            if (written <= 0)
                return false;
            data += written;
            size -= static_cast<size_t>(written);
        }
    }
    return send_out();
}

// Decrypts what's been received into `text`: Mbed TLS's last result, MBEDTLS_ERR_SSL_WANT_READ once it's all taken.
// A TLS 1.3 session ticket takes Mbed TLS two calls: the first reads it and says WANT_READ with the ticket held back,
// the next handles it (MBEDTLS_ERR_SSL_RECEIVED_NEW_SESSION_TICKET). So WANT_READ is "all taken" only from a call that
// took nothing from `in` and holds nothing back; stopping at the first left the ticket for write() to fail on, and what
// came after it unread in `in` with nothing to wake the relay (issue 76).
int Bundled::decrypt(std::string& text)
{
    bool idle = false; // the last call said WANT_READ and took nothing: at most one such call in a row
    for (;;) {
        const size_t left = state_->in.size() - state_->in_at;
        unsigned char chunk[16384];
        int result;
        bool held;
        {
            const std::lock_guard<std::mutex> hold(library_lock());
            result = mbedtls_ssl_read(&state_->ssl, chunk, sizeof(chunk));
            held = mbedtls_ssl_check_pending(&state_->ssl) != 0;
        }
        if (!state_->out.empty() && !send_out()) // its answers to the server's messages (a key update)
            return MBEDTLS_ERR_SSL_CONN_EOF;
        if (result > 0) {
            text.append(reinterpret_cast<const char*>(chunk), static_cast<size_t>(result));
        } else if (result == MBEDTLS_ERR_SSL_WANT_READ) {
            const bool took = state_->in.size() - state_->in_at != left;
            if (!took && (!held || idle))
                return result;
            idle = !took; // took nothing yet holds something: a ticket that came in the record before
            continue;
        } else if (result != MBEDTLS_ERR_SSL_RECEIVED_NEW_SESSION_TICKET) {
            return result;
        }
        idle = false;
    }
}

bool Bundled::read_some(std::string& text, std::wstring& error)
{
    const size_t had = text.size();
    for (int pass = 0; pass < 2; ++pass) {
        const int result = decrypt(text);
        if (result == 0 || result == MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY || result == MBEDTLS_ERR_SSL_CONN_EOF)
            return false; // closed
        if (result != MBEDTLS_ERR_SSL_WANT_READ) {
            error = L"TLS failed reading (" + code_text(result) + L")";
            return false;
        }
        if (pass == 1 || text.size() > had)
            return true;
        if (!state_->receive())
            return false;
    }
    return true;
}

} // namespace vanacore::tls
