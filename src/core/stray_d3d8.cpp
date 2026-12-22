#include "stray_d3d8.hpp"

#include <windows.h>

#include <algorithm>
#include <filesystem>
#include <iterator>
#include <string>
#include <string_view>
#include <system_error>

#include "client.hpp"
#include "log.hpp"

namespace vanacore::stray_d3d8 {
namespace {

HMODULE g_windows_d3d8 = nullptr; // Windows' own, kept loaded: the game's import is bound to it when FFXiMain.dll loads

// The d3d8.dll beside the FFXiMain.dll [client] ffxi= names (a private server's; game_files.cpp loads it from there), or
// empty; retail's is always the registered one
std::wstring in_client_folder(const wchar_t* ini, const wchar_t* install_dir)
{
    wchar_t value[MAX_PATH] = {};
    GetPrivateProfileStringW(L"client", L"ffxi", L"", value, MAX_PATH, ini);
    if (value[0] == L'\0' || client::retail())
        return {};
    const std::filesystem::path folder = std::filesystem::path(install_dir) / value;
    std::error_code error;
    return std::filesystem::is_directory(folder, error) ? (folder / L"d3d8.dll").lexically_normal().wstring() : std::wstring();
}

// The d3d8.dll beside the FFXiMain.dll Windows has registered (retail's), or empty
std::wstring in_registered_folder()
{
    wchar_t dll[MAX_PATH] = {};
    DWORD size = sizeof(dll);
    // GameMain, game_files.cpp's kClasses
    if (RegGetValueW(HKEY_CLASSES_ROOT, L"CLSID\\{1027DC46-750D-4B1F-8834-1D25B8BEBAB8}\\InprocServer32", nullptr, RRF_RT_REG_SZ,
                     nullptr, dll, &size) != ERROR_SUCCESS)
        return {};
    return (std::filesystem::path(dll).parent_path() / L"d3d8.dll").wstring();
}

bool exists(const std::wstring& path)
{
    return !path.empty() && GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES;
}

// DXVK's (and D8VK's) d3d8.dll: its version information says "DXVK". Read as data: none of its code runs.
bool is_dxvk(const std::wstring& path)
{
    const HMODULE file = LoadLibraryExW(path.c_str(), nullptr, LOAD_LIBRARY_AS_DATAFILE | LOAD_LIBRARY_AS_IMAGE_RESOURCE);
    if (file == nullptr)
        return false;
    bool found = false;
    if (const HRSRC version = FindResourceW(file, MAKEINTRESOURCEW(VS_VERSION_INFO), RT_VERSION)) {
        const HGLOBAL loaded = LoadResource(file, version);
        if (const auto* text = loaded != nullptr ? static_cast<const wchar_t*>(LockResource(loaded)) : nullptr)
            found = std::wstring_view(text, SizeofResource(file, version) / sizeof(wchar_t)).find(L"DXVK") != std::wstring_view::npos;
    }
    FreeLibrary(file);
    return found;
}

// renderer=d3d8, or one that isn't known: the game draws with the d3d8.dll it's given (graphics.cpp's install)
bool own_renderer(const wchar_t* ini)
{
    wchar_t renderer[16] = {};
    GetPrivateProfileStringW(L"graphics", L"renderer", L"d3d8", renderer, static_cast<DWORD>(std::size(renderer)), ini);
    return _wcsicmp(renderer, L"d3d12") != 0 && _wcsicmp(renderer, L"d3d11") != 0 && _wcsicmp(renderer, L"d3d9") != 0;
}

} // namespace

void install(const wchar_t* ini, const wchar_t* install_dir)
{
    const std::wstring places[] = {in_client_folder(ini, install_dir), in_registered_folder()};
    // the first is the one the game runs from; the registered one's only when there's no first (game_files.cpp)
    const auto game = std::find_if(std::begin(places), std::end(places), [](const std::wstring& path) { return !path.empty(); });
    if (game == std::end(places) || !exists(*game))
        return;
    if (GetPrivateProfileIntW(L"graphics", L"d3d8.ignore", 1, ini) == 0) {
        log::write(L"Graphics: %ls is loaded into the game ([graphics] d3d8.ignore=0)", game->c_str());
        return;
    }
    if (own_renderer(ini) && is_dxvk(*game)) {
        log::write(L"Graphics: %ls is DXVK's: the game draws with it (renderer=d3d8)", game->c_str());
        return;
    }
    wchar_t system[MAX_PATH] = {}; // SysWOW64 for the 32-bit game, through WOW64's redirection
    const UINT length = GetSystemDirectoryW(system, MAX_PATH);
    if (length == 0 || length >= MAX_PATH)
        return;
    g_windows_d3d8 = LoadLibraryExW((std::wstring(system) + L"\\d3d8.dll").c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
    if (g_windows_d3d8 != nullptr)
        log::write(L"Graphics: %ls isn't loaded: the game has Windows' own ([graphics] d3d8.ignore=1)", game->c_str());
    else
        log::write(L"Graphics: Windows' own d3d8.dll didn't load (error %lu): %ls is loaded into the game", GetLastError(), game->c_str());
}

} // namespace vanacore::stray_d3d8
