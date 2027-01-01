#pragma once

#include <windows.h>

#include <cstddef>
#include <cwchar>
#include <string>

// Files and folders by path, and the module this code is in. The game, VanaCore.exe and VanaCore App use these (the App is C++17).
namespace vanacore::files {

inline bool exists(const std::wstring& path)
{
    return GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES;
}

inline bool is_file(const std::wstring& path)
{
    const DWORD attributes = GetFileAttributesW(path.c_str());
    return attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY) == 0;
}

inline bool is_folder(const std::wstring& path)
{
    const DWORD attributes = GetFileAttributesW(path.c_str());
    return attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
}

// When it was last written to; zero when it isn't there
inline FILETIME written_at(const std::wstring& path)
{
    WIN32_FILE_ATTRIBUTE_DATA data{};
    GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &data);
    return data.ftLastWriteTime;
}

// `path` without the slashes it ends in
inline std::wstring without_slash(std::wstring path)
{
    while (!path.empty() && (path.back() == L'\\' || path.back() == L'/'))
        path.pop_back();
    return path;
}

// The folder `path` is in; empty when it has no slash
inline std::wstring parent(const std::wstring& path)
{
    const std::size_t at = path.find_last_of(L"\\/");
    return at == std::wstring::npos ? std::wstring() : path.substr(0, at);
}

// `path` ends in `suffix` (L".ttf"), any case
inline bool ends_with(const std::wstring& path, const wchar_t* suffix)
{
    const std::size_t n = std::wcslen(suffix);
    return path.size() >= n && _wcsicmp(path.c_str() + path.size() - n, suffix) == 0;
}

// The DLL or .exe the code that calls this is built into
inline HMODULE this_module()
{
    HMODULE module = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCWSTR>(&this_module), &module);
    return module;
}

} // namespace vanacore::files
