#pragma once

// A One-Time Password as an authenticator app makes it (RFC 6238 as Square Enix's software token uses it: HMAC-SHA-1 over
// the 30-second step since 1970, six digits), from the key the token was set up with: what its QR code holds, which the
// set-up page also shows as letters and digits (base32). pollogin.cpp makes the code at PlayOnline's password prompt;
// VanaCore App's profile form checks a typed key with key_text before it's saved.

#include <windows.h>

#include <bcrypt.h>

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#pragma comment(lib, "bcrypt.lib")

namespace vanacore::totp {

// What was typed or pasted as a key, as its base32 letters alone (A to Z and 2 to 7, upper case): spaces, dashes and '='
// taken out, and of an otpauth:// link (a QR code read as text) its secret= alone. "" when it isn't a key: another
// character in it, or under 16 letters (80 bits, the shortest an authenticator's key is).
inline std::wstring key_text(std::wstring_view typed)
{
    std::wstring lower(typed);
    for (wchar_t& c : lower)
        c = c >= L'A' && c <= L'Z' ? static_cast<wchar_t>(c + 32) : c;
    if (const std::size_t at = lower.find(L"secret="); at != std::wstring::npos) {
        typed.remove_prefix(at + 7);
        typed = typed.substr(0, typed.find_first_of(L"&# "));
    }
    std::wstring key;
    for (wchar_t c : typed) {
        if (c == L' ' || c == L'\t' || c == L'-' || c == L'=')
            continue;
        if (c >= L'a' && c <= L'z')
            c = static_cast<wchar_t>(c - 32);
        if (!((c >= L'A' && c <= L'Z') || (c >= L'2' && c <= L'7')))
            return {};
        key.push_back(c);
    }
    return key.size() >= 16 ? key : std::wstring{};
}

// The key's bytes (base32, five bits a letter), from what was typed as key_text takes it; empty when that isn't a key
inline std::vector<std::uint8_t> key_bytes(std::wstring_view typed)
{
    std::vector<std::uint8_t> bytes;
    std::uint32_t bits = 0;
    int held = 0;
    for (const wchar_t c : key_text(typed)) {
        bits = (bits << 5) | static_cast<std::uint32_t>(c >= L'A' ? c - L'A' : c - L'2' + 26);
        held += 5;
        if (held >= 8) {
            held -= 8;
            bytes.push_back(static_cast<std::uint8_t>(bits >> held));
        }
    }
    SecureZeroMemory(&bits, sizeof bits);
    return bytes;
}

// The key's six digits at `unix_seconds` (seconds since 1970, UTC), and a 0 after them. False when Windows couldn't hash.
inline bool code(const std::vector<std::uint8_t>& key, std::uint64_t unix_seconds, char out[7])
{
    std::uint8_t step[8] = {}, mac[20] = {};
    std::uint64_t steps = unix_seconds / 30;
    for (int i = 7; i >= 0; --i, steps >>= 8)
        step[i] = static_cast<std::uint8_t>(steps);
    BCRYPT_ALG_HANDLE algorithm = nullptr;
    BCRYPT_HASH_HANDLE hash = nullptr;
    const bool made =
        !key.empty() && BCRYPT_SUCCESS(BCryptOpenAlgorithmProvider(&algorithm, BCRYPT_SHA1_ALGORITHM, nullptr, BCRYPT_ALG_HANDLE_HMAC_FLAG)) &&
        BCRYPT_SUCCESS(BCryptCreateHash(algorithm, &hash, nullptr, 0, const_cast<PUCHAR>(key.data()), static_cast<ULONG>(key.size()), 0)) &&
        BCRYPT_SUCCESS(BCryptHashData(hash, step, sizeof step, 0)) && BCRYPT_SUCCESS(BCryptFinishHash(hash, mac, sizeof mac, 0));
    if (hash != nullptr)
        BCryptDestroyHash(hash);
    if (algorithm != nullptr)
        BCryptCloseAlgorithmProvider(algorithm, 0);
    if (made) {
        const int at = mac[19] & 0xF;
        std::uint32_t value = (static_cast<std::uint32_t>(mac[at] & 0x7F) << 24) | (static_cast<std::uint32_t>(mac[at + 1]) << 16) |
                              (static_cast<std::uint32_t>(mac[at + 2]) << 8) | mac[at + 3];
        value %= 1000000;
        for (int i = 5; i >= 0; --i, value /= 10)
            out[i] = static_cast<char>('0' + value % 10);
        out[6] = '\0';
    }
    SecureZeroMemory(mac, sizeof mac);
    return made;
}

// The time now as code() takes it
inline std::uint64_t now()
{
    FILETIME time{};
    GetSystemTimeAsFileTime(&time);
    return (((static_cast<std::uint64_t>(time.dwHighDateTime) << 32) | time.dwLowDateTime) - 116444736000000000ULL) / 10000000ULL;
}

} // namespace vanacore::totp
