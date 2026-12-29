#include "steam.hpp"

#include <windows.h>

#include <string>

#include "client.hpp" // retail
#include "log.hpp"

namespace vanacore::steam {
namespace {

// FINAL FANTASY XI's Steam edition, the id given where Steam gave none (retail.steam=1 outside Steam)
constexpr wchar_t kGameId[] = L"230330";

std::wstring variable(const wchar_t* name)
{
    wchar_t value[64] = {};
    const DWORD length = GetEnvironmentVariableW(name, value, 64);
    return length > 0 && length < 64 ? std::wstring(value, length) : std::wstring();
}

void set_if_missing(const wchar_t* name, const wchar_t* value)
{
    if (variable(name).empty())
        SetEnvironmentVariableW(name, value);
}

// Steam's folder, with backslashes; "" without Steam
std::wstring steam_folder()
{
    wchar_t path[MAX_PATH] = {};
    DWORD size = sizeof(path);
    if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\Valve\\Steam", L"SteamPath", RRF_RT_REG_SZ, nullptr, path, &size) !=
        ERROR_SUCCESS)
        return {};
    std::wstring folder = path;
    for (wchar_t& c : folder)
        if (c == L'/')
            c = L'\\';
    while (!folder.empty() && folder.back() == L'\\')
        folder.pop_back();
    return folder;
}

// Steam's DLLs, kept loaded until the process ends: Steam tracks the process by the first, the second has hooked the drawing
HMODULE g_client = nullptr;
HMODULE g_overlay = nullptr;

// Steam's own client, which stays loaded: LOAD_WITH_ALTERED_SEARCH_PATH, as the DLLs it needs are beside it
HMODULE load_client(const std::wstring& folder)
{
    if (g_client == nullptr)
        g_client = LoadLibraryExW((folder + L"\\steamclient.dll").c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
    return g_client;
}

// Proton: its Wine answers for steamclient.dll with its bridge to the Linux Steam, lsteamclient.dll, which it loads with it.
// Steam_CreateSteamPipe and Steam_ConnectToGlobalUser are only stubs there, and calling one ends the game (0x80000100).
// Other Wines (a Windows Steam in the same prefix) have no bridge, and Steam's own client works in them as on Windows.
bool proton_bridge(const std::wstring& folder)
{
    if (GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "wine_get_version") == nullptr)
        return false;
    return load_client(folder) != nullptr && GetModuleHandleW(L"lsteamclient.dll") != nullptr;
}

// Steam's count: a pipe to the Steam client and its signed-in user, through steamclient.dll's own exports (cdecl). Steam
// tracks the process from the connection until the process ends; there's nothing to close. "" when it's made, else why not.
std::wstring connect(const std::wstring& folder)
{
    if (load_client(folder) == nullptr)
        return L"steamclient.dll didn't load (error " + std::to_wstring(GetLastError()) + L")";
    using CreatePipe = int(__cdecl*)();
    using ConnectUser = int(__cdecl*)(int);
    const auto create_pipe = reinterpret_cast<CreatePipe>(GetProcAddress(g_client, "Steam_CreateSteamPipe"));
    const auto connect_user = reinterpret_cast<ConnectUser>(GetProcAddress(g_client, "Steam_ConnectToGlobalUser"));
    if (create_pipe == nullptr || connect_user == nullptr)
        return L"steamclient.dll has no Steam_CreateSteamPipe or Steam_ConnectToGlobalUser";
    const int pipe = create_pipe();
    if (pipe == 0)
        return L"Steam isn't running";
    if (connect_user(pipe) == 0)
        return L"nobody is signed in to Steam";
    return {};
}

} // namespace

void start(const wchar_t* ini)
{
    static bool started = false;
    if (started)
        return;
    started = true;
    if (!client::retail())
        return;
    const int setting = ini != nullptr && *ini != L'\0' ? GetPrivateProfileIntW(L"client", L"retail.steam", -1, ini) : -1;
    const std::wstring given = variable(L"SteamGameId");
    if (setting == 0 || (setting < 0 && given.empty()))
        return;
    const std::wstring folder = steam_folder();
    if (folder.empty()) {
        log::write(L"Steam: not installed (no SteamPath under HKCU\\Software\\Valve\\Steam), so no overlay or playtime");
        return;
    }
    if (proton_bridge(folder)) {
        log::write(L"Steam: Proton, where Steam itself follows the game and brings its overlay; nothing to add");
        return;
    }
    // The game's id, which the overlay reads from here (not steam_appid.txt); and Steam's Vulkan layer, for DXVK's d3d8
    const std::wstring id = given.empty() ? std::wstring(kGameId) : given;
    set_if_missing(L"SteamGameId", id.c_str());
    set_if_missing(L"SteamAppId", id.c_str());
    set_if_missing(L"SteamOverlayGameId", id.c_str());
    set_if_missing(L"ENABLE_VK_LAYER_VALVE_steam_overlay_1", L"1");
    // pol.exe is 32-bit: GameOverlayRenderer.dll, not ...64.dll. Nothing in it is called: it hooks as it loads.
    g_overlay = LoadLibraryW((folder + L"\\GameOverlayRenderer.dll").c_str());
    const DWORD overlay_error = g_overlay != nullptr ? 0 : GetLastError();
    const std::wstring refused = connect(folder);
    log::write(L"Steam: game %ls (%ls), overlay %ls, playtime %ls", id.c_str(),
               given.empty() ? L"retail.steam=1" : L"started by Steam",
               g_overlay != nullptr ? L"loaded" : (L"not loaded (error " + std::to_wstring(overlay_error) + L")").c_str(),
               refused.empty() ? L"counted" : (L"not counted: " + refused).c_str());
}

} // namespace vanacore::steam
