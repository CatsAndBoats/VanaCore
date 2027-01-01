// Another VanaCore for a package to go in. See addonpkg_elsewhere.hpp.

#include "addonpkg_elsewhere.hpp"

#include <shlobj.h>

#include <cwchar>
#include <string>

namespace vanacore::addonpkg {

namespace {

bool has_vanacore(const std::wstring& dir)
{
    for (const wchar_t* file : {L"\\VanaCore.exe", L"\\VanaCore.Core.dll"})
        if (GetFileAttributesW((dir + file).c_str()) == INVALID_FILE_ATTRIBUTES)
            return false;
    return true;
}

// The VanaCore folder `picked` means: itself, the VanaCore folder in it, or one it's inside (addons\vanacore picked, as Into
// shows it). Empty when there's none.
std::wstring vanacore_at(std::wstring picked)
{
    while (!picked.empty() && picked.back() == L'\\')
        picked.pop_back();
    if (has_vanacore(picked + L"\\VanaCore"))
        return picked + L"\\VanaCore";
    for (int up = 0; up < 4 && !picked.empty(); ++up) {
        if (has_vanacore(picked))
            return picked;
        const std::size_t slash = picked.find_last_of(L'\\');
        picked.resize(slash == std::wstring::npos ? 0 : slash);
    }
    return {};
}

// Windows' folder dialog, opened at `now`; empty when it's cancelled
std::wstring pick_folder(HWND owner, const std::wstring& now)
{
    IFileOpenDialog* dialog = nullptr;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog))))
        return {};
    FILEOPENDIALOGOPTIONS options = 0;
    dialog->GetOptions(&options);
    dialog->SetOptions(options | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST);
    dialog->SetTitle(L"Pick the VanaCore folder to install into");
    IShellItem* at = nullptr;
    if (SUCCEEDED(SHCreateItemFromParsingName(now.c_str(), nullptr, IID_PPV_ARGS(&at)))) {
        dialog->SetFolder(at);
        at->Release();
    }
    std::wstring picked;
    IShellItem* item = nullptr;
    wchar_t* path = nullptr;
    if (SUCCEEDED(dialog->Show(owner)) && SUCCEEDED(dialog->GetResult(&item)) &&
        SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path))) {
        picked = path;
        CoTaskMemFree(path);
    }
    if (item != nullptr)
        item->Release();
    dialog->Release();
    return picked;
}

} // namespace

std::wstring pick_install(HWND owner, const std::wstring& now)
{
    const std::wstring picked = pick_folder(owner, now);
    if (picked.empty())
        return {};
    const std::wstring dir = vanacore_at(picked);
    if (dir.empty())
        MessageBoxW(owner, L"There's no VanaCore in that folder. Pick the one VanaCore.exe is in.", L"VanaCore", MB_OK | MB_ICONINFORMATION);
    return dir;
}

std::string start_script(const std::wstring& install_dir)
{
    std::wstring ini = install_dir + L"\\vanacore.ini";
    wchar_t text[MAX_PATH] = {};
    GetPrivateProfileStringW(L"app", L"server", L"", text, MAX_PATH, ini.c_str());
    if (text[0] != L'\0' && std::wcspbrk(text, L"\\/:") == nullptr) {
        const std::wstring server = install_dir + L"\\servers\\" + text + L"\\vanacore.ini";
        if (GetFileAttributesW(server.c_str()) != INVALID_FILE_ATTRIBUTES)
            ini = server;
    }
    GetPrivateProfileStringW(L"addons", L"boot", L"", text, MAX_PATH, ini.c_str());
    const std::wstring name = text;
    const bool ok = name.size() > 4 && name.find_first_of(L"\\/:*?\"<>|") == std::wstring::npos &&
                    name.find(L"..") == std::wstring::npos && _wcsicmp(name.c_str() + name.size() - 4, L".txt") == 0;
    if (!ok)
        return "boot.txt";
    char narrow[MAX_PATH * 2] = {};
    WideCharToMultiByte(CP_ACP, 0, name.c_str(), -1, narrow, static_cast<int>(sizeof narrow), nullptr, nullptr);
    return narrow;
}

} // namespace vanacore::addonpkg
