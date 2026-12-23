// Opening files, folders and links (shellopen.hpp). ShellExecute called on the game's thread holds the game until the
// program is found and started, and starts it from inside the game: Windows' own thread for it, and every tool that
// hooks CreateProcess there, runs in the game's process. Windhawk's hook reads its arguments through a sign-extended
// pointer when the program is a 64-bit one, so it crashes the game if that thread's stack is above 2 GB, where a game
// this full puts it (/lac edit, 2026-12-23). So a thread of VanaCore's asks Explorer, which starts the program itself,
// as a double click does. Without Explorer (Wine, another shell) the thread calls ShellExecute.

#include <windows.h>

#include <ole2.h> // before the rest: WIN32_LEAN_AND_MEAN leaves it out of windows.h

#include <exdisp.h>
#include <shellapi.h>
#include <shldisp.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <wrl/client.h>

#include <thread>
#include <utility>

#include "log.hpp"
#include "shellopen.hpp"

namespace vanacore::shellopen {
namespace {

using Microsoft::WRL::ComPtr;

struct Text { // a BSTR
    explicit Text(const std::wstring& text) : value(SysAllocStringLen(text.data(), static_cast<UINT>(text.size()))) {}
    ~Text() { SysFreeString(value); }
    Text(const Text&) = delete;
    Text& operator=(const Text&) = delete;
    BSTR value;
};

// The Shell.Application object that lives in Explorer's process, by way of the desktop's view
HRESULT explorer(ComPtr<IShellDispatch2>& shell)
{
    ComPtr<IShellWindows> windows;
    HRESULT hr = CoCreateInstance(CLSID_ShellWindows, nullptr, CLSCTX_LOCAL_SERVER, IID_PPV_ARGS(&windows));
    if (FAILED(hr))
        return hr;
    VARIANT desktop{}, none{};
    desktop.vt = VT_I4;
    desktop.lVal = CSIDL_DESKTOP;
    long window = 0;
    ComPtr<IDispatch> found;
    hr = windows->FindWindowSW(&desktop, &none, SWC_DESKTOP, &window, SWFO_NEEDDISPATCH, &found);
    if (hr != S_OK || found == nullptr)
        return FAILED(hr) ? hr : E_FAIL;
    ComPtr<IServiceProvider> services;
    ComPtr<IShellBrowser> browser;
    ComPtr<IShellView> view;
    ComPtr<IDispatch> background, application;
    ComPtr<IShellFolderViewDual> folder;
    if (FAILED(hr = found.As(&services)) || FAILED(hr = services->QueryService(SID_STopLevelBrowser, IID_PPV_ARGS(&browser))) ||
        FAILED(hr = browser->QueryActiveShellView(&view)) ||
        FAILED(hr = view->GetItemObject(SVGIO_BACKGROUND, IID_PPV_ARGS(&background))) || FAILED(hr = background.As(&folder)) ||
        FAILED(hr = folder->get_Application(&application)))
        return hr;
    return application.As(&shell);
}

HRESULT ask_explorer(const std::wstring& file, const std::wstring& parameters)
{
    ComPtr<IShellDispatch2> shell;
    const HRESULT hr = explorer(shell);
    if (FAILED(hr))
        return hr;
    const Text name(file), given(parameters);
    VARIANT arguments{}, none{}, show{};
    arguments.vt = VT_BSTR;
    arguments.bstrVal = given.value;
    show.vt = VT_I4;
    show.lVal = SW_SHOWNORMAL;
    return shell->ShellExecute(name.value, arguments, none, none, show);
}

void run(const std::wstring& file, const std::wstring& parameters)
{
    const HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    const HRESULT asked = ask_explorer(file, parameters);
    if (SUCCEEDED(asked)) {
        log::write(L"Open: %ls, by Explorer", file.c_str());
    } else {
        const auto result = reinterpret_cast<INT_PTR>(ShellExecuteW(
            nullptr, L"open", file.c_str(), parameters.empty() ? nullptr : parameters.c_str(), nullptr, SW_SHOWNORMAL));
        log::write(L"Open: %ls: %ls (%Id; Explorer wasn't there to ask: 0x%08lX)", file.c_str(),
                   result > 32 ? L"ok" : L"failed", result, static_cast<unsigned long>(asked));
    }
    if (SUCCEEDED(com))
        CoUninitialize();
}

} // namespace

bool open(std::wstring file, std::wstring parameters)
{
    if (file.empty())
        return false;
    // Explorer's current folder isn't the game's: a file named from the game's folder goes to it by its full path
    if (GetFileAttributesW(file.c_str()) != INVALID_FILE_ATTRIBUTES) {
        wchar_t full[MAX_PATH * 4];
        const DWORD length = GetFullPathNameW(file.c_str(), static_cast<DWORD>(std::size(full)), full, nullptr);
        if (length > 0 && length < std::size(full))
            file.assign(full, length);
    } else if (file.size() > 2 && file[1] == L':') {
        log::write(L"Open: %ls isn't there", file.c_str());
        return false;
    }
    DWORD process = 0; // so the program's window may come to the front, over the game
    if (const HWND shell = GetShellWindow(); shell != nullptr && GetWindowThreadProcessId(shell, &process) != 0)
        AllowSetForegroundWindow(process);
    std::thread(run, std::move(file), std::move(parameters)).detach();
    return true;
}

} // namespace vanacore::shellopen
