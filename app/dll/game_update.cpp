// A server's game files against its launcher's list of them (game_update.h)
#include "game_update.h"

#include <windows.h>

#include <algorithm>
#include <set>

#include "../exe/json.h"
#include "net.h"

namespace vcapp::game_update {

namespace {

constexpr wchar_t kReceipt[] = L"\\.game-dats.json"; // the launcher's: the files it has installed
constexpr unsigned long long kMostFile = 256ull << 20;

// A list's path is one inside the overlay, of plain characters
bool plain(const std::string& path)
{
    return !path.empty() && path.front() != '/' && path.find("..") == std::string::npos &&
           std::all_of(path.begin(), path.end(), [](char c) {
               return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '/' || c == '.' || c == '_' || c == '-';
           });
}

// `size` bytes of a file (all of it, as it was just seen); "" when they can't be read
std::string read(const std::wstring& path, unsigned long long size)
{
    std::string data;
    const HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
                                    FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
    if (file == INVALID_HANDLE_VALUE)
        return data;
    DWORD got = 0;
    data.resize(static_cast<std::size_t>(size));
    if (!ReadFile(file, data.data(), static_cast<DWORD>(size), &got, nullptr) || got != size)
        data.clear();
    CloseHandle(file);
    return data;
}

enum class File { Same, Different, Unreadable };

// The file at `path` against the list's `entry` ({"size", "sha256"})
File compare(const std::wstring& path, const json::Value& entry, Cache& seen)
{
    WIN32_FILE_ATTRIBUTE_DATA found{};
    if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &found))
        return File::Different; // (not there)
    const unsigned long long size = (static_cast<unsigned long long>(found.nFileSizeHigh) << 32) | found.nFileSizeLow;
    const unsigned long long time = (static_cast<unsigned long long>(found.ftLastWriteTime.dwHighDateTime) << 32) | found.ftLastWriteTime.dwLowDateTime;
    if (static_cast<double>(size) != entry["size"].number)
        return File::Different;
    Seen& was = seen[path];
    if (was.sha256.empty() || was.size != size || was.time != time) {
        const std::string data = size <= kMostFile ? read(path, size) : std::string();
        was = {size, time, data.empty() ? std::string() : net::sha256_hex(data)};
    }
    return was.sha256.empty() ? File::Unreadable : was.sha256 == entry["sha256"].str() ? File::Same : File::Different;
}

// Every file of `files` the same: Current
Answer compare_all(const json::Value& files, const std::wstring& overlay, Cache& seen, const std::function<bool()>& going)
{
    for (const auto& [name, entry] : files.members) {
        if (!going() || !plain(name) || entry["sha256"].str().size() != 64)
            return Answer::Unknown;
        std::wstring path = overlay + L"\\" + net::wide(name);
        std::replace(path.begin(), path.end(), L'/', L'\\');
        const File file = compare(path, entry, seen);
        if (file != File::Same)
            return file == File::Different ? Answer::Waiting : Answer::Unknown;
    }
    return Answer::Current;
}

// The launcher installed a file that `names` hasn't (its update takes it out)
bool retired(const std::wstring& overlay, const std::set<std::string>& names)
{
    WIN32_FILE_ATTRIBUTE_DATA found{};
    json::Value receipt;
    if (!GetFileAttributesExW((overlay + kReceipt).c_str(), GetFileExInfoStandard, &found) || found.nFileSizeHigh != 0 || found.nFileSizeLow > (16u << 20) ||
        !json::parse(read(overlay + kReceipt, found.nFileSizeLow), receipt))
        return false;
    return std::any_of(receipt.items.begin(), receipt.items.end(), [&](const json::Value& name) { return names.count(name.str()) == 0; });
}

} // namespace

Answer check(const std::string& text, const std::string& profile, const std::wstring& overlay, Cache& seen, const std::function<bool()>& going)
{
    json::Value list;
    if (!json::parse(text, list))
        return Answer::Unknown;
    const double schema = list["schema"].number;
    const json::Value &shared = list["sharedFiles"], &rom10 = list["rom10Files"], &profiles = list["profiles"];
    if ((schema != 1 && schema != 2) || profiles.members.empty())
        return Answer::Unknown;
    // what every profile has
    std::set<std::string> names;
    for (const json::Value* files : {&shared, &rom10}) {
        const Answer answer = compare_all(*files, overlay, seen, going);
        if (answer != Answer::Current)
            return answer;
        for (const auto& file : files->members)
            names.insert(file.first);
    }
    // the profile's own: the server's, or any while that isn't known
    const bool known = std::any_of(profiles.members.begin(), profiles.members.end(), [&](const auto& p) { return p.first == profile; });
    Answer out = Answer::Waiting;
    for (const auto& [name, files] : profiles.members) {
        for (const auto& file : files.members)
            names.insert(file.first);
        if (out == Answer::Current || (known && name != profile))
            continue;
        out = compare_all(files, overlay, seen, going);
        if (out == Answer::Unknown)
            return out;
    }
    return out == Answer::Current && retired(overlay, names) ? Answer::Waiting : out;
}

} // namespace vcapp::game_update
