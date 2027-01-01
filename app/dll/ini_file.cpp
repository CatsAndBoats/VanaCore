#include "ini_file.h"

#include <windows.h>

#include <algorithm>
#include <cwchar>

#include "../../src/shared/vanacore/strings.hpp"
#include "../../src/shared/vanacore/settings_file.hpp" // (the game's own way of it: src\core\ini.cpp)

namespace vcapp::ini_file {

namespace {

using vanacore::strings::trimmed;

constexpr int kTries = 12;      // a write refused by another program is tried this often,
constexpr DWORD kTryEvery = 40; // this many ms apart

namespace file = vanacore::settings_file;
using file::Encoding;

bool missing(DWORD error)
{
    return error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND;
}

// --- the text ----------------------------------------------------------------------------------------------------------
// UTF-16 with its byte order mark, else bytes (the ANSI code page, as Windows' profile functions have it), here a wchar_t for
// each byte: only what's written is encoded, the rest goes back as it was. A file with UTF-8's mark is made UTF-16: Windows'
// profile functions, which the App reads with, don't know the mark, and miss a section on its first line.

std::wstring widened(const std::string& bytes)
{
    std::wstring text(bytes.size(), L'\0');
    std::transform(bytes.begin(), bytes.end(), text.begin(), [](char c) { return static_cast<wchar_t>(static_cast<unsigned char>(c)); });
    return text;
}

std::string bytes_of(const std::wstring& text, bool utf16)
{
    if (utf16)
        return file::mark_of(Encoding::utf16) + file::encode(text, Encoding::utf16);
    std::string bytes(text.size(), '\0');
    std::transform(text.begin(), text.end(), bytes.begin(), [](wchar_t c) { return static_cast<char>(static_cast<unsigned char>(c)); });
    return bytes;
}

// `text` as the file's lines have it
std::wstring encoded(const std::wstring& text, bool utf16)
{
    return utf16 ? text : widened(file::encode(text, Encoding::ansi));
}

bool same(const std::wstring& a, const std::wstring& b)
{
    return _wcsicmp(a.c_str(), b.c_str()) == 0;
}

using Lines = std::vector<std::wstring>; // each with the "\r\n" or "\n" that ends it

Lines lines_of(const std::wstring& text)
{
    Lines lines;
    for (std::size_t at = 0; at < text.size();) {
        const std::size_t end = std::min(text.find(L'\n', at), text.size() - 1);
        lines.push_back(text.substr(at, end + 1 - at));
        at = end + 1;
    }
    return lines;
}

std::wstring bare(const std::wstring& line)
{
    return trimmed(line.substr(0, line.find(L'\n')));
}

bool heading(const std::wstring& line, std::wstring& name)
{
    const std::wstring text = bare(line);
    const std::size_t close = text.empty() || text[0] != L'[' ? std::wstring::npos : text.find(L']');
    if (close == std::wstring::npos)
        return false;
    name = trimmed(text.substr(1, close - 1));
    return true;
}

// The key of a key=value line, "" for any other (a comment, a blank)
std::wstring key_of(const std::wstring& line)
{
    const std::wstring text = bare(line);
    const std::size_t equals = text.find(L'=');
    return equals == std::wstring::npos || text[0] == L';' ? std::wstring() : trimmed(text.substr(0, equals));
}

// Where the first section called `name` has its lines: false when there's none
bool find_section(const Lines& lines, const std::wstring& name, std::size_t& from, std::size_t& to)
{
    std::wstring is;
    for (from = 0; from < lines.size() && !(heading(lines[from], is) && same(is, name)); ++from)
        ;
    if (from == lines.size())
        return false;
    for (to = ++from; to < lines.size() && !heading(lines[to], is); ++to)
        ;
    return true;
}

void edit(Lines& lines, const Section& section, const std::wstring& newline, bool utf16)
{
    const std::wstring name = encoded(section.name, utf16);
    const auto line_of = [&](const Key& key) { return encoded(key.name + L"=" + key.value, utf16) + newline; };
    std::size_t from = 0, to = 0;
    if (!find_section(lines, name, from, to)) {
        if (std::all_of(section.keys.begin(), section.keys.end(), [](const Key& key) { return key.gone; }))
            return;
        if (!lines.empty() && lines.back().back() != L'\n')
            lines.back() += newline;
        if (!lines.empty() && !bare(lines.back()).empty())
            lines.push_back(newline);
        lines.push_back(L"[" + name + L"]" + newline);
        from = to = lines.size();
    }
    const auto at = [&](std::size_t i) { return lines.begin() + static_cast<std::ptrdiff_t>(i); };
    for (std::size_t i = to; section.whole && i-- > from;) {
        const std::wstring is = key_of(lines[i]);
        if (!is.empty() && std::none_of(section.keys.begin(), section.keys.end(), [&](const Key& key) { return !key.gone && same(encoded(key.name, utf16), is); }))
            lines.erase(at(i)), --to;
    }
    for (const Key& key : section.keys) {
        const std::wstring wanted = encoded(key.name, utf16);
        std::size_t first = from;
        while (first < to && !same(key_of(lines[first]), wanted))
            ++first;
        for (std::size_t i = to; i-- > first + (key.gone ? 0 : 1);) // (every other line of it: Windows would read the next)
            if (same(key_of(lines[i]), wanted))
                lines.erase(at(i)), --to;
        if (key.gone)
            continue;
        if (first < to) {
            if (bare(lines[first]) != bare(line_of(key)))
                lines[first] = line_of(key);
            continue;
        }
        std::size_t last = to; // after the section's last line that isn't blank
        while (last > from && bare(lines[last - 1]).empty())
            --last;
        if (last > 0 && lines[last - 1].back() != L'\n')
            lines[last - 1] += newline;
        lines.insert(at(last), line_of(key)), ++to;
    }
}

// One go: 0, or why not
DWORD write_once(const std::wstring& path, const std::vector<Section>& sections, bool in_place)
{
    std::string bytes;
    const DWORD error = file::read(path, bytes);
    if (error != 0 && !missing(error))
        return error;
    const bool utf16 = bytes.empty() || file::encoding_of(bytes) != Encoding::ansi;
    const std::wstring was = utf16 ? file::decode(bytes) : widened(bytes);
    const std::wstring newline = was.find(L'\n') != std::wstring::npos && was.find(L"\r\n") == std::wstring::npos ? L"\n" : L"\r\n";
    Lines lines = lines_of(was);
    for (const Section& section : sections)
        edit(lines, section, newline, utf16);
    std::wstring now;
    for (const std::wstring& line : lines)
        now += line;
    if (now == was)
        return 0;
    const std::string out = bytes_of(now, utf16);
    bool full = false;
    return in_place ? file::overwrite(path, out, true) : file::replace(path, out, L".saving", true, full);
}

} // namespace

bool readable(const std::wstring& path, unsigned long wait)
{
    std::string bytes;
    for (const ULONGLONG until = GetTickCount64() + wait;;) {
        const DWORD error = file::read(path, bytes);
        if (error == 0 || missing(error))
            return true;
        if (GetTickCount64() >= until)
            return false;
        Sleep(kTryEvery);
    }
}

bool write(const std::wstring& path, const std::vector<Section>& sections)
{
    const file::Lock lock(path); // (not to be had in its 2 seconds, a game that has frozen with it: written without)
    DWORD error = 0;
    for (int i = 0; i < kTries; ++i) {
        if (i > 0)
            Sleep(kTryEvery);
        error = write_once(path, sections, false);
        if (error == 0)
            return true;
        if (!file::busy(error))
            break;
    }
    if (file::busy(error)) // (never on a full disk: what's there would be written over in part)
        error = write_once(path, sections, true);
    SetLastError(error);
    return error == 0;
}

} // namespace vcapp::ini_file
