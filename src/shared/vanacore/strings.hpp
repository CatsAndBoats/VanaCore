#pragma once

#include <cctype>
#include <cstddef>
#include <cwctype>
#include <string>
#include <string_view>

// Text in lower case, a command's words and an addon's or plugin's name. The game and VanaCore App use these (the App is C++17).
namespace vanacore::strings {

inline std::string lower(std::string_view text)
{
    std::string out(text);
    for (char& c : out)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return out;
}

inline std::wstring lower(std::wstring_view text)
{
    std::wstring out(text);
    for (wchar_t& c : out)
        c = static_cast<wchar_t>(std::towlower(c));
    return out;
}

// A to Z only, whatever the C locale is (an addon can set it)
inline std::string lower_ascii(std::string_view text)
{
    std::string out(text);
    for (char& c : out)
        if (c >= 'A' && c <= 'Z')
            c = static_cast<char>(c - 'A' + 'a');
    return out;
}

// `text` without the spaces, tabs and carriage returns around it
inline std::wstring trimmed(const std::wstring& text)
{
    const std::size_t a = text.find_first_not_of(L" \t\r"), b = text.find_last_not_of(L" \t\r");
    return a == std::wstring::npos ? std::wstring() : text.substr(a, b - a + 1);
}

// The word of `line` at or after `at`, and `at` past it ("": there are no more)
inline std::string next_word(std::string_view line, std::size_t& at)
{
    while (at < line.size() && (line[at] == ' ' || line[at] == '\t'))
        ++at;
    const std::size_t start = at;
    while (at < line.size() && line[at] != ' ' && line[at] != '\t')
        ++at;
    return std::string(line.substr(start, at - start));
}

// `name` can be an addon's or a plugin's: a file name with nothing in it that leads elsewhere
inline bool valid_name(std::string_view name)
{
    if (name.empty() || name.size() > 64)
        return false;
    for (const char c : name)
        if (!std::isalnum(static_cast<unsigned char>(c)) && c != '_' && c != '-' && c != '.')
            return false;
    return name.find("..") == std::string_view::npos;
}

} // namespace vanacore::strings
