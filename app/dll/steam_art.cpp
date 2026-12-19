// The App's pictures in a Steam library (steam_art.h). Steam keeps a user's shortcuts in
// userdata\<user>\config\shortcuts.vdf, each with the id Steam gave it, and takes pictures for them from grid\ beside it, by
// that id: <id>p (cover), <id> (wide), <id>_hero (the page's header), <id>_logo (laid over the header).
#include "steam_art.h"

#include <windows.h>

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iterator>
#include <thread>
#include <vector>

#include "net.h"

namespace vcapp::steam_art {

namespace {

struct Picture {
    const wchar_t *resource, *after, *extension; // its name is <id><after><extension>
};
constexpr Picture kPictures[] = {
    {L"STEAM_COVER", L"p", L".jpg"},
    {L"STEAM_WIDE", L"", L".jpg"},
    {L"STEAM_HERO", L"_hero", L".jpg"},
    {L"STEAM_LOGO", L"_logo", L".png"},
};

struct Shortcut {
    std::uint32_t id = 0;
    std::string exe; // as Steam has it: in quotes, UTF-8
};

// shortcuts.vdf: values, each a type byte, a name and what it holds; a list's end is a type byte of its own. A shortcut is a
// list in the list "shortcuts". Reading stops at anything else.
class Reader {
public:
    explicit Reader(const std::string& data) : data_(data) {}

    std::vector<Shortcut> shortcuts()
    {
        std::vector<Shortcut> out;
        int depth = 0;
        while (at_ < data_.size()) {
            const char type = data_[at_++];
            if (type == kEnd) {
                --depth;
                continue;
            }
            std::string name = text();
            std::transform(name.begin(), name.end(), name.begin(), [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c; });
            if (type == kList) {
                if (++depth == 2)
                    out.emplace_back();
            } else if (type == kText) {
                std::string value = text();
                if (depth == 2 && name == "exe")
                    out.back().exe = std::move(value);
            } else if (type == kNumber && data_.size() - at_ >= 4) {
                if (depth == 2 && name == "appid")
                    std::memcpy(&out.back().id, data_.data() + at_, 4);
                at_ += 4;
            } else {
                break;
            }
        }
        return out;
    }

private:
    static constexpr char kList = 0, kText = 1, kNumber = 2, kEnd = 8;

    std::string text()
    {
        const std::size_t end = std::min(data_.find('\0', at_), data_.size());
        std::string out = data_.substr(at_, end - at_);
        at_ = std::min(end + 1, data_.size());
        return out;
    }

    const std::string& data_;
    std::size_t at_ = 0;
};

std::string read(const std::wstring& path)
{
    std::ifstream file(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}

bool exists(const std::wstring& path)
{
    return GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES;
}

std::string resource(const wchar_t* name)
{
    HMODULE module = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCWSTR>(&resource), &module);
    const HRSRC found = FindResourceW(module, name, MAKEINTRESOURCEW(10)); // RT_RCDATA
    const HGLOBAL loaded = found != nullptr ? LoadResource(module, found) : nullptr;
    const void* bytes = loaded != nullptr ? LockResource(loaded) : nullptr;
    return bytes != nullptr ? std::string(static_cast<const char*>(bytes), SizeofResource(module, found)) : std::string();
}

bool ours(const Shortcut& shortcut, const std::wstring& dir)
{
    std::wstring exe = net::wide(shortcut.exe);
    exe.erase(std::remove(exe.begin(), exe.end(), L'"'), exe.end());
    return shortcut.id != 0 && (_wcsicmp(exe.c_str(), (dir + L"\\VanaCoreApp.exe").c_str()) == 0 ||
                                _wcsicmp(exe.c_str(), (dir + L"\\VanaCore.exe").c_str()) == 0);
}

// The pictures in `grid` for the shortcut `id` that aren't there, in any format Steam takes. False when one couldn't be written.
bool put(const std::wstring& grid, const std::wstring& id)
{
    CreateDirectoryW(grid.c_str(), nullptr);
    bool all = true;
    for (const Picture& picture : kPictures) {
        const std::wstring path = grid + L"\\" + id + picture.after;
        if (exists(path + L".png") || exists(path + L".jpg") || exists(path + L".jpeg") || exists(path + L".webp"))
            continue;
        const std::string data = resource(picture.resource);
        const std::wstring made = path + L".vanacore.tmp"; // (Steam, or an App closed half way, never has half a picture)
        if (data.empty() || !net::write_file(made, data) || !MoveFileExW(made.c_str(), (path + picture.extension).c_str(), 0)) {
            DeleteFileW(made.c_str());
            all = false;
        }
    }
    return all;
}

std::wstring steam_folder()
{
    wchar_t path[MAX_PATH] = {};
    DWORD size = sizeof path;
    if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\Valve\\Steam", L"SteamPath", RRF_RT_REG_SZ, nullptr, path, &size) != ERROR_SUCCESS)
        return {};
    std::wstring out = path;
    std::replace(out.begin(), out.end(), L'/', L'\\');
    return out;
}

} // namespace

void give(const std::wstring& steam, const std::wstring& dir)
{
    // the shortcuts that have had theirs, a line each (<user>/<id>)
    const std::wstring given_path = dir + L"\\cache\\steam_art.txt";
    std::string given = read(given_path);
    const std::size_t before = given.size();
    WIN32_FIND_DATAW user{};
    const HANDLE find = FindFirstFileW((steam + L"\\userdata\\*").c_str(), &user);
    if (find == INVALID_HANDLE_VALUE)
        return;
    do {
        if ((user.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == 0 || user.cFileName[0] < L'0' || user.cFileName[0] > L'9')
            continue;
        const std::wstring config = steam + L"\\userdata\\" + user.cFileName + L"\\config";
        const std::string data = read(config + L"\\shortcuts.vdf");
        for (const Shortcut& shortcut : Reader(data).shortcuts()) {
            if (!ours(shortcut, dir))
                continue;
            const std::string line = std::to_string(_wtoi64(user.cFileName)) + "/" + std::to_string(shortcut.id) + "\n";
            if (given.find(line) == std::string::npos && put(config + L"\\grid", std::to_wstring(shortcut.id)))
                given += line;
        }
    } while (FindNextFileW(find, &user));
    FindClose(find);
    if (given.size() != before) {
        CreateDirectoryW((dir + L"\\cache").c_str(), nullptr);
        net::write_file(given_path, given);
    }
}

void start(const std::wstring& dir)
{
    std::thread([dir] {
        const std::wstring steam = steam_folder();
        if (!steam.empty())
            give(steam, dir);
    }).detach();
}

} // namespace vcapp::steam_art
