#pragma once

#include <windows.h>

#include <cstdint>
#include <cstring>
#include <cwchar>
#include <string>

#include "encoding.hpp"

// How a settings file (vanacore.ini, an account's, a server's server.ini) is locked, read, encoded and put back, for the two
// that write them: the game (src\core\ini.cpp) and VanaCore App (app\dll\ini_file.cpp, which is C++17). What each changes in
// the text, and how often it tries again, is its own.
namespace vanacore::settings_file {

// Another program has the file (or it may not be written): worth trying again
inline bool busy(DWORD error)
{
    return error == ERROR_SHARING_VIOLATION || error == ERROR_LOCK_VIOLATION || error == ERROR_ACCESS_DENIED;
}

// One named mutex per file, shared by every VanaCore process: Local\VanaCore.ini.<fnv1a of the lowercase path>. Held from
// the read to the write, so a game's change isn't lost to another game's or the App's. Waited for up to `wait` ms.
class Lock {
public:
    explicit Lock(const std::wstring& path, DWORD wait = 2000)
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
            const DWORD waited = WaitForSingleObject(mutex_, wait);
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
    bool held() const { return held_; }

private:
    HANDLE mutex_ = nullptr;
    bool held_ = false;
};

// The file's bytes: 0, or why not (ERROR_FILE_NOT_FOUND or ERROR_PATH_NOT_FOUND: it isn't there)
inline DWORD read(const std::wstring& path, std::string& bytes)
{
    constexpr LONGLONG kMost = 16 << 20;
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
        if (!ReadFile(file, &bytes[0], static_cast<DWORD>(bytes.size()), &got, nullptr))
            error = GetLastError();
        else if (got != bytes.size())
            error = ERROR_LOCK_VIOLATION; // (cut short as it was read: again)
    }
    CloseHandle(file);
    return error;
}

// All of an open file, from its start: 0, or why not. flush: on the disk before it's done
inline DWORD put(HANDLE file, const std::string& bytes, bool flush)
{
    DWORD written = 0;
    if (!bytes.empty() && !WriteFile(file, bytes.data(), static_cast<DWORD>(bytes.size()), &written, nullptr))
        return GetLastError();
    if (written != bytes.size())
        return ERROR_DISK_FULL;
    return SetEndOfFile(file) && (!flush || FlushFileBuffers(file)) ? 0 : GetLastError();
}

// A file made with `bytes` (`disposition`: CREATE_NEW or CREATE_ALWAYS): 0, or why not. `made`: it could be opened, so a
// failure is the writing's
inline DWORD make(const std::wstring& path, const std::string& bytes, DWORD disposition, bool flush, bool& made)
{
    const HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr, disposition, FILE_ATTRIBUTE_NORMAL, nullptr);
    made = false;
    if (file == INVALID_HANDLE_VALUE)
        return GetLastError();
    made = true;
    const DWORD error = put(file, bytes, flush);
    CloseHandle(file);
    return error;
}

// The new contents whole: a file beside it (`path` and `suffix`), put in its place, so a read meanwhile sees the old or the
// new, not half of each. 0, or why not, `path` as it was; `full` then: the new file couldn't be written whole (a full disk),
// so nothing may be written over the old one either.
// durable: on the disk before it's put in place, and put there as ReplaceFile does (the old one's attributes kept).
inline DWORD replace(const std::wstring& path, const std::string& bytes, const wchar_t* suffix, bool durable, bool& full)
{
    const std::wstring fresh = path + suffix;
    bool made = false;
    DWORD error = make(fresh, bytes, CREATE_ALWAYS, durable, made);
    full = made && error != 0;
    if (error == 0 && !(durable && ReplaceFileW(path.c_str(), fresh.c_str(), nullptr, REPLACEFILE_IGNORE_MERGE_ERRORS, nullptr, nullptr)) &&
        !MoveFileExW(fresh.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | (durable ? MOVEFILE_WRITE_THROUGH : 0)))
        error = GetLastError();
    if (made && error != 0)
        DeleteFileW(fresh.c_str());
    return error;
}

// The contents replaced where the file is, for one another program keeps open (no new file can be put in its place): under
// an exclusive lock of the whole file, taken before anything is written. Windows' profile functions lock the file while they
// read it, and an open that emptied it at once left it empty when their lock then refused the write: every setting was lost
// (2026-11-10). Refused now, the file is as it was. 0, or why not. `tries` at the lock: past the 20th, a sleep before each.
inline DWORD overwrite(const std::wstring& path, const std::string& bytes, bool flush, int tries = 100)
{
    const HANDLE file = CreateFileW(path.c_str(), GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                                    OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE)
        return GetLastError();
    // a profile function's read holds its lock for well under a millisecond: waited for, a little
    OVERLAPPED whole{};
    DWORD error = ERROR_LOCK_VIOLATION;
    for (int tried = 0; error == ERROR_LOCK_VIOLATION && tried < tries; ++tried) {
        if (tried > 0)
            Sleep(tried < 20 ? 0 : 1);
        error = LockFileEx(file, LOCKFILE_EXCLUSIVE_LOCK | LOCKFILE_FAIL_IMMEDIATELY, 0, MAXDWORD, MAXDWORD, &whole) ? 0 : GetLastError();
    }
    if (error == 0) {
        error = put(file, bytes, flush);
        UnlockFileEx(file, 0, MAXDWORD, MAXDWORD, &whole);
    }
    CloseHandle(file);
    return error;
}

// --- the text ----------------------------------------------------------------------------------------------------------

// How a file's bytes are text: by its byte order mark, else the ANSI code page (as Windows' profile functions read one)
enum class Encoding { utf16, utf8, ansi };

inline Encoding encoding_of(const std::string& bytes)
{
    if (bytes.compare(0, 2, "\xFF\xFE") == 0)
        return Encoding::utf16;
    return bytes.compare(0, 3, "\xEF\xBB\xBF") == 0 ? Encoding::utf8 : Encoding::ansi;
}

// The mark a file so encoded begins with ("" for ANSI)
inline const char* mark_of(Encoding encoding)
{
    return encoding == Encoding::utf16 ? "\xFF\xFE" : encoding == Encoding::utf8 ? "\xEF\xBB\xBF" : "";
}

// Text as the bytes of a file so encoded, without the mark
inline std::string encode(const std::wstring& text, Encoding encoding)
{
    if (encoding == Encoding::utf16)
        return std::string(reinterpret_cast<const char*>(text.data()), text.size() * sizeof(wchar_t));
    return vanacore::encoding::narrow(text, encoding == Encoding::utf8 ? CP_UTF8 : CP_ACP);
}

// A whole file's text, without its mark
inline std::wstring decode(const std::string& bytes)
{
    const Encoding encoding = encoding_of(bytes);
    const std::size_t skip = encoding == Encoding::utf16 ? 2 : encoding == Encoding::utf8 ? 3 : 0;
    const char* const from = bytes.data() + skip;
    const std::size_t count = bytes.size() - skip;
    if (encoding == Encoding::utf16) {
        std::wstring text(count / sizeof(wchar_t), L'\0');
        if (!text.empty())
            memcpy(&text[0], from, text.size() * sizeof(wchar_t));
        return text;
    }
    return vanacore::encoding::wide(std::string_view(from, count), encoding == Encoding::utf8 ? CP_UTF8 : CP_ACP);
}

} // namespace vanacore::settings_file
