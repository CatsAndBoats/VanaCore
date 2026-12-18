#pragma once

#include <windows.h>

#include <cwchar>
#include <string>

// Steam's game ids, handed on to VanaCore.exe's administrator start. Steam puts
// them in the environment of the program it starts, and pol.exe inherits them, where the core reads them (steam.cpp: Steam's overlay and playtime). The copy Windows
// starts with administrator rights doesn't inherit the environment, so they go on its command line as
// --steam-env <name>=<digits>, which it puts back in its own environment and takes off its arguments as it starts.
namespace vanacore::steam_env {

inline constexpr const wchar_t* kNames[] = {L"SteamGameId", L"SteamAppId", L"SteamOverlayGameId"};
inline constexpr wchar_t kOption[] = L"--steam-env";

inline bool is_id(const std::wstring& value)
{
    if (value.empty() || value.size() > 20)
        return false;
    for (const wchar_t c : value)
        if (c < L'0' || c > L'9')
            return false;
    return true;
}

// " --steam-env SteamGameId=230330 ..." for those in this process's environment; "" without them
inline std::wstring arguments()
{
    std::wstring text;
    for (const wchar_t* name : kNames) {
        wchar_t value[32] = {};
        const DWORD length = GetEnvironmentVariableW(name, value, 32);
        if (length > 0 && length < 32 && is_id(value))
            text += std::wstring(L" ") + kOption + L" " + name + L"=" + value;
    }
    return text;
}

// Takes every --steam-env pair off argv (argc goes down), setting those that are Steam's ids
inline void take(int& argc, wchar_t** argv)
{
    int kept = 1;
    for (int i = 1; i < argc; ++i) {
        if (_wcsicmp(argv[i], kOption) != 0 || i + 1 >= argc) {
            argv[kept++] = argv[i];
            continue;
        }
        const std::wstring pair = argv[++i];
        const size_t equals = pair.find(L'=');
        if (equals == std::wstring::npos)
            continue;
        const std::wstring name = pair.substr(0, equals);
        const std::wstring value = pair.substr(equals + 1);
        for (const wchar_t* known : kNames)
            if (name == known && is_id(value))
                SetEnvironmentVariableW(known, value.c_str());
    }
    argc = kept;
    argv[argc] = nullptr;
}

} // namespace vanacore::steam_env
