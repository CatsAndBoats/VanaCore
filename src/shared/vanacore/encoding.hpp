#pragma once

#include <windows.h>

#include <string>
#include <string_view>

// Text between UTF-16 and bytes: UTF-8 unless a code page is given (CP_ACP, 932). The game and VanaCore App use these (the App
// is C++17). What can't be converted comes out as the code page's stand-in (UTF-8: U+FFFD). Text in the game's own code page,
// with its icons and colours, is gametext.hpp's.
namespace vanacore::encoding {

// The whole of `text`, NULs in it too, and nothing after it
inline std::wstring wide(std::string_view text, UINT page = CP_UTF8)
{
    const int size = text.empty() ? 0 : MultiByteToWideChar(page, 0, text.data(), static_cast<int>(text.size()), nullptr, 0);
    std::wstring out(static_cast<std::size_t>(size > 0 ? size : 0), L'\0');
    if (size > 0)
        MultiByteToWideChar(page, 0, text.data(), static_cast<int>(text.size()), &out[0], size);
    return out;
}

inline std::string narrow(std::wstring_view text, UINT page = CP_UTF8)
{
    const int size = text.empty() ? 0 : WideCharToMultiByte(page, 0, text.data(), static_cast<int>(text.size()), nullptr, 0, nullptr, nullptr);
    std::string out(static_cast<std::size_t>(size > 0 ? size : 0), '\0');
    if (size > 0)
        WideCharToMultiByte(page, 0, text.data(), static_cast<int>(text.size()), &out[0], size, nullptr, nullptr);
    return out;
}

// Up to its NUL; null: ""
inline std::wstring wide(const char* text, UINT page = CP_UTF8)
{
    return text != nullptr ? wide(std::string_view(text), page) : std::wstring();
}

inline std::string narrow(const wchar_t* text, UINT page = CP_UTF8)
{
    return text != nullptr ? narrow(std::wstring_view(text), page) : std::string();
}

// Windows' ANSI code page, up to the text's NUL
inline std::string ansi(const std::wstring& text) { return narrow(text.c_str(), CP_ACP); }
inline std::wstring from_ansi(const char* text) { return wide(text, CP_ACP); }

// `text` in ASCII, a '?' for each character that isn't
inline std::string ascii(std::wstring_view text)
{
    std::string out;
    for (const wchar_t c : text)
        out += c < 0x80 ? static_cast<char>(c) : '?';
    return out;
}

// The character `code`, in UTF-8, added to `out`
inline void append_utf8(std::string& out, unsigned long code)
{
    if (code < 0x80) {
        out += static_cast<char>(code);
    } else if (code < 0x800) {
        out += static_cast<char>(0xC0 | (code >> 6));
        out += static_cast<char>(0x80 | (code & 0x3F));
    } else if (code < 0x10000) {
        out += static_cast<char>(0xE0 | (code >> 12));
        out += static_cast<char>(0x80 | ((code >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (code & 0x3F));
    } else {
        out += static_cast<char>(0xF0 | (code >> 18));
        out += static_cast<char>(0x80 | ((code >> 12) & 0x3F));
        out += static_cast<char>(0x80 | ((code >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (code & 0x3F));
    }
}

} // namespace vanacore::encoding
