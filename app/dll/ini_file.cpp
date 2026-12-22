#include "ini_file.h"

#include <windows.h>

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <cwchar>

namespace vcapp::ini_file {

namespace {

constexpr int kTries = 12;      // a write refused by another program is tried this often,
constexpr DWORD kTryEvery = 40; // this many ms apart
constexpr LONGLONG kMost = 16 << 20;

bool busy(DWORD error)
{
    return error == ERROR_SHARING_VIOLATION || error == ERROR_LOCK_VIOLATION || error == ERROR_ACCESS_DENIED;
}

// VanaCore's lock of a settings file (src\core\ini.cpp's FileLock, the same name): held from the read to the write, so a
// game's change isn't lost to the App's, nor the App's to a game's. Not to be had (2 seconds): written without it.
class Lock {
public:
    explicit Lock(const std::wstring& path)
    {
        std::uint32_t hash = 2166136261u;
        for (wchar_t c : path) {
            c = c == L'/' ? L'\\' : c >= L'A' && c <= L'Z' ? static_cast<wchar_t>(c - L'A' + L'a') : c;
            hash = (hash ^ (static_cast<std::uint32_t>(c) & 0xFF)) * 16777619u;
            hash = (hash ^ (static_cast<std::uint32_t>(c) >> 8)) * 16777619u;
        }
        wchar_t name[64];
        swprintf_s(name, L"Local\\VanaCore.ini.%08X", hash);
        mutex_ = CreateMutexW(nullptr, FALSE, name);
        if (mutex_ == nullptr) // (made by a game run as administrator)
            mutex_ = OpenMutexW(SYNCHRONIZE, FALSE, name);
        if (mutex_ != nullptr) {
            const DWORD waited = WaitForSingleObject(mutex_, 2000);
            held_ = waited == WAIT_OBJECT_0 || waited == WAIT_ABANDONED;
        }
    }
    ~Lock()
    {
        if (held_)
            ReleaseMutex(mutex_);
        if (mutex_ != nullptr)
            CloseHandle(mutex_);
    }
    Lock(const Lock&) = delete;
    Lock& operator=(const Lock&) = delete;

private:
    HANDLE mutex_ = nullptr;
    bool held_ = false;
};

// The file's bytes: 0, or why not (ERROR_FILE_NOT_FOUND or ERROR_PATH_NOT_FOUND: it isn't there)
DWORD read(const std::wstring& path, std::string& bytes)
{
    bytes.clear();
    const HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
                                    FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE)
        return GetLastError();
    LARGE_INTEGER size{};
    DWORD error = 0, got = 0;
    if (!GetFileSizeEx(file, &size)) {
        error = GetLastError();
    } else if (size.QuadPart > kMost) {
        error = ERROR_FILE_TOO_LARGE;
    } else if (size.QuadPart > 0) {
        bytes.resize(static_cast<std::size_t>(size.QuadPart));
        if (!ReadFile(file, bytes.data(), static_cast<DWORD>(bytes.size()), &got, nullptr))
            error = GetLastError();
        else if (got != bytes.size())
            error = ERROR_LOCK_VIOLATION; // (cut short as it was read: again)
    }
    CloseHandle(file);
    return error;
}

bool missing(DWORD error)
{
    return error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND;
}

DWORD put(HANDLE file, const std::string& bytes)
{
    DWORD written = 0;
    if (!bytes.empty() && !WriteFile(file, bytes.data(), static_cast<DWORD>(bytes.size()), &written, nullptr))
        return GetLastError();
    if (written != bytes.size())
        return ERROR_DISK_FULL;
    return SetEndOfFile(file) && FlushFileBuffers(file) ? 0 : GetLastError();
}

// A new file with `bytes`, on the disk before it's put in `path`'s place: 0, or why not (`path` is as it was)
DWORD replace(const std::wstring& path, const std::string& bytes)
{
    const std::wstring fresh = path + L".saving";
    const HANDLE file = CreateFileW(fresh.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE)
        return GetLastError();
    DWORD error = put(file, bytes);
    CloseHandle(file);
    if (error == 0 && !ReplaceFileW(path.c_str(), fresh.c_str(), nullptr, REPLACEFILE_IGNORE_MERGE_ERRORS, nullptr, nullptr) &&
        !MoveFileExW(fresh.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
        error = GetLastError();
    if (error != 0)
        DeleteFileW(fresh.c_str());
    return error;
}

// Written where it is, for a file another program keeps open but lets be written: locked whole before anything's changed
DWORD overwrite(const std::wstring& path, const std::string& bytes)
{
    const HANDLE file = CreateFileW(path.c_str(), GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                                    OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE)
        return GetLastError();
    OVERLAPPED whole{};
    DWORD error = LockFileEx(file, LOCKFILE_EXCLUSIVE_LOCK | LOCKFILE_FAIL_IMMEDIATELY, 0, MAXDWORD, MAXDWORD, &whole) ? 0 : GetLastError();
    if (error == 0) {
        error = put(file, bytes);
        UnlockFileEx(file, 0, MAXDWORD, MAXDWORD, &whole);
    }
    CloseHandle(file);
    return error;
}

// --- the text ----------------------------------------------------------------------------------------------------------
// UTF-16 with its byte order mark, else bytes (the ANSI code page, as Windows' profile functions have it), here a wchar_t for
// each byte: only what's written is encoded, the rest goes back as it was

bool wide(const std::string& bytes)
{
    return bytes.size() >= 2 && static_cast<unsigned char>(bytes[0]) == 0xFF && static_cast<unsigned char>(bytes[1]) == 0xFE;
}

std::wstring text_of(const std::string& bytes)
{
    if (!wide(bytes)) {
        std::wstring text(bytes.size(), L'\0');
        std::transform(bytes.begin(), bytes.end(), text.begin(), [](char c) { return static_cast<wchar_t>(static_cast<unsigned char>(c)); });
        return text;
    }
    std::wstring text((bytes.size() - 2) / 2, L'\0');
    std::memcpy(text.data(), bytes.data() + 2, text.size() * 2);
    return text;
}

std::string bytes_of(const std::wstring& text, bool utf16)
{
    if (!utf16) {
        std::string bytes(text.size(), '\0');
        std::transform(text.begin(), text.end(), bytes.begin(), [](wchar_t c) { return static_cast<char>(static_cast<unsigned char>(c)); });
        return bytes;
    }
    std::string bytes("\xFF\xFE", 2);
    bytes.append(reinterpret_cast<const char*>(text.data()), text.size() * 2);
    return bytes;
}

// `text` as the file's lines have it
std::wstring encoded(const std::wstring& text, bool utf16)
{
    if (utf16 || text.empty())
        return text;
    const int size = WideCharToMultiByte(CP_ACP, 0, text.c_str(), static_cast<int>(text.size()), nullptr, 0, nullptr, nullptr);
    std::string bytes(static_cast<std::size_t>(std::max(size, 0)), '\0');
    if (size > 0)
        WideCharToMultiByte(CP_ACP, 0, text.c_str(), static_cast<int>(text.size()), bytes.data(), size, nullptr, nullptr);
    return text_of(bytes);
}

std::wstring trimmed(const std::wstring& s)
{
    const std::size_t a = s.find_first_not_of(L" \t\r"), b = s.find_last_not_of(L" \t\r");
    return a == std::wstring::npos ? std::wstring() : s.substr(a, b - a + 1);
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
    const DWORD error = read(path, bytes);
    if (error != 0 && !missing(error))
        return error;
    const bool utf16 = bytes.empty() || wide(bytes);
    const std::wstring was = text_of(bytes);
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
    return in_place ? overwrite(path, out) : replace(path, out);
}

} // namespace

bool readable(const std::wstring& path, unsigned long wait)
{
    std::string bytes;
    for (const ULONGLONG until = GetTickCount64() + wait;;) {
        const DWORD error = read(path, bytes);
        if (error == 0 || missing(error))
            return true;
        if (GetTickCount64() >= until)
            return false;
        Sleep(kTryEvery);
    }
}

bool write(const std::wstring& path, const std::vector<Section>& sections)
{
    const Lock lock(path);
    DWORD error = 0;
    for (int i = 0; i < kTries; ++i) {
        if (i > 0)
            Sleep(kTryEvery);
        error = write_once(path, sections, false);
        if (error == 0)
            return true;
        if (!busy(error))
            break;
    }
    if (busy(error)) // (never on a full disk: what's there would be written over in part)
        error = write_once(path, sections, true);
    SetLastError(error);
    return error == 0;
}

} // namespace vcapp::ini_file
