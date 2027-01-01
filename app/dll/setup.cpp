// Another launcher's install, found and read (setup.h)
#include "setup.h"

#include <windows.h>

#include <deque>
#include <utility>

#include "../../src/shared/vanacore/files.hpp"
#include "../exe/json.h"
#include "net.h"
#include "pivot_scan.h"

namespace vcapp {

using vanacore::files::exists;
using vanacore::files::is_folder;
using vanacore::files::parent;

namespace {

constexpr DWORD kMostSettings = 1u << 20; // a launcher's settings file's most

// A path of the directory's with its %APPDATA% and the like put in; "" when one of them isn't set
std::wstring expanded(const std::wstring& path)
{
    wchar_t out[1024] = {};
    const DWORD n = path.empty() ? 0 : ExpandEnvironmentStringsW(path.c_str(), out, 1024);
    return n == 0 || n > 1024 || wcschr(out, L'%') != nullptr ? std::wstring() : std::wstring(out);
}

std::string read_text(const std::wstring& path)
{
    const HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
                                    FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE)
        return {};
    std::string text;
    const DWORD size = GetFileSize(file, nullptr);
    DWORD got = 0;
    if (size != INVALID_FILE_SIZE && size <= kMostSettings) {
        text.resize(size);
        if (size > 0 && !ReadFile(file, text.data(), size, &got, nullptr))
            got = 0;
        text.resize(got);
    }
    CloseHandle(file);
    return text.compare(0, 3, "\xEF\xBB\xBF") == 0 ? text.substr(3) : text;
}

// The game folder in the launcher's own settings (a JSON file's text at `key`); "" when it says none. Nothing else is read
std::wstring folder_in_settings(const directory::Setup& how)
{
    json::Value settings;
    const std::string text = read_text(expanded(how.settings));
    if (text.empty() || !json::parse(text, settings))
        return {};
    return vanacore::files::without_slash(net::wide(settings[how.key.c_str()].str()));
}

// A program of that .exe's name in Windows' installed programs (each one's DisplayIcon is its .exe); "" when there's none
std::wstring installed_program(const std::wstring& exe)
{
    const std::pair<HKEY, REGSAM> places[] = {{HKEY_CURRENT_USER, 0}, {HKEY_LOCAL_MACHINE, KEY_WOW64_64KEY}, {HKEY_LOCAL_MACHINE, KEY_WOW64_32KEY}};
    for (const auto& [root, view] : places) {
        HKEY list = nullptr;
        if (RegOpenKeyExW(root, L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall", 0, KEY_READ | view, &list) != ERROR_SUCCESS)
            continue;
        std::wstring at;
        wchar_t name[256];
        for (DWORD i = 0, n = 256; at.empty() && RegEnumKeyExW(list, i, name, &n, nullptr, nullptr, nullptr, nullptr) == ERROR_SUCCESS; ++i, n = 256) {
            wchar_t icon[1024] = {};
            DWORD size = sizeof icon;
            if (RegGetValueW(list, name, L"DisplayIcon", RRF_RT_REG_SZ, nullptr, icon, &size) != ERROR_SUCCESS)
                continue;
            std::wstring path = icon; // ("C:\\...\\It.exe,0", in quotes or not)
            path.erase(path.find_last_not_of(L"0123456789-, ") + 1);
            if (path.size() > 1 && path.front() == L'"' && path.back() == L'"')
                path = path.substr(1, path.size() - 2);
            if (_wcsicmp(path.substr(path.find_last_of(L"\\/") + 1).c_str(), exe.c_str()) == 0 && vanacore::files::is_file(path))
                at = path;
        }
        RegCloseKey(list);
        if (!at.empty())
            return at;
    }
    return {};
}

} // namespace

std::wstring find_under(const std::wstring& root, const wchar_t* name, int depth, bool folder)
{
    std::deque<std::pair<std::wstring, int>> queue{{root, 0}};
    int looked = 0;
    while (!queue.empty() && looked++ < 4000) {
        const auto [at, level] = queue.front();
        queue.pop_front();
        const std::wstring here = at + L"\\" + name;
        if (folder ? is_folder(here) : exists(here) && !is_folder(here))
            return here;
        if (level >= depth)
            continue;
        WIN32_FIND_DATAW found{};
        const HANDLE find = FindFirstFileW((at + L"\\*").c_str(), &found);
        if (find == INVALID_HANDLE_VALUE)
            continue;
        do {
            const std::wstring sub = found.cFileName;
            if ((found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == 0 || sub == L"." || sub == L".." ||
                _wcsnicmp(sub.c_str(), L"ROM", 3) == 0 || _wcsicmp(sub.c_str(), L"sound") == 0 || _wcsicmp(sub.c_str(), L"node_modules") == 0 || sub[0] == L'.')
                continue;
            queue.push_back({at + L"\\" + sub, level + 1});
        } while (FindNextFileW(find, &found));
        FindClose(find);
    }
    return {};
}

namespace setup {

Found look(const directory::Setup& how, const std::wstring& root)
{
    Found out;
    const std::wstring main = root.empty() || !is_folder(root) ? std::wstring() : find_under(root, L"FFXiMain.dll", 4);
    if (main.empty())
        return out;
    out.ffxi = parent(main);
    // the overlays' folder: beside the game's SquareEnix, in the nearest folder above the client that has it
    std::wstring at = out.ffxi;
    for (int up = 0; up < 3 && out.pivot_root.empty(); ++up) {
        at = parent(at);
        if (at.size() < 3)
            break;
        if (is_folder(at + L"\\" + how.overlays))
            out.pivot_root = at + L"\\" + how.overlays;
    }
    if (out.pivot_root.empty()) // (not made yet: where it will be)
        out.pivot_root = root + L"\\" + how.overlays;
    for (const std::wstring& name : pivot_scan::find(out.pivot_root))
        out.overlay = out.overlay || _wcsicmp(name.c_str(), how.overlay.c_str()) == 0;
    return out;
}

Found find(const directory::Setup& how)
{
    Found out = look(how, folder_in_settings(how));
    return out.ffxi.empty() ? look(how, expanded(how.folder)) : out;
}

std::wstring launcher(const directory::Setup& how)
{
    if (how.launcher.empty())
        return {};
    const std::wstring usual = expanded(how.launcher);
    return vanacore::files::is_file(usual) ? usual : installed_program(how.launcher.substr(how.launcher.find_last_of(L'\\') + 1));
}

} // namespace setup
} // namespace vcapp
