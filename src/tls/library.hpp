#pragma once

// What the VanaCore.Tls library's connections share (bundled.cpp, stream.cpp): the lock every call into Mbed TLS holds,
// its start, and how its codes read. Not for outside the library.

#include <psa/crypto.h>

#include <cwchar>
#include <mutex>
#include <string>

namespace vanacore::tls::library {

// Mbed TLS is built without its threading layer, so every call into it holds this lock. None of them waits on the
// network: Bundled's records go through its buffers, and Stream's socket is non-blocking.
inline std::mutex& lock()
{
    static std::mutex held;
    return held;
}

// Mbed TLS's cryptography, started once (under lock()): PSA_SUCCESS, else why it wouldn't start
inline psa_status_t start()
{
    static const psa_status_t started = psa_crypto_init();
    return started;
}

inline std::wstring code_text(int code)
{
    wchar_t text[32];
    swprintf_s(text, L"Mbed TLS -0x%04X", static_cast<unsigned>(-code));
    return text;
}

} // namespace vanacore::tls::library
