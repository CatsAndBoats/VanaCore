#include "prompt.hpp"

#include <windows.h>

#include <iterator>
#include <string>

#include "report.hpp"

namespace vanacore::prompt {
namespace {

HANDLE input()
{
    return GetStdHandle(STD_INPUT_HANDLE);
}

void write(const std::wstring& text)
{
    DWORD written = 0;
    WriteConsoleW(GetStdHandle(STD_OUTPUT_HANDLE), text.c_str(), static_cast<DWORD>(text.size()), &written, nullptr);
}

// The console window in front, or flashing in the taskbar if Windows won't let it be (the launcher has the focus)
void to_front()
{
    const HWND window = GetConsoleWindow();
    if (window == nullptr)
        return;
    if (IsIconic(window))
        ShowWindow(window, SW_RESTORE);
    if (!SetForegroundWindow(window)) {
        FLASHWINFO flash{sizeof(flash), window, FLASHW_ALL | FLASHW_TIMERNOFG, 0, 0};
        FlashWindowEx(&flash);
    }
}

bool g_quiet = false;
int g_start_show = SW_SHOWNORMAL; // STARTUPINFO's, while quiet

bool minimized(int show)
{
    return show == SW_SHOWMINIMIZED || show == SW_MINIMIZE || show == SW_SHOWMINNOACTIVE || show == SW_FORCEMINIMIZE;
}

bool given(HANDLE handle)
{
    return handle != nullptr && handle != INVALID_HANDLE_VALUE;
}

// The console's handles console_handles opened: the standard ones from then on, never closed
HANDLE g_console_out = nullptr;
HANDLE g_console_in = nullptr;

// The standard handles on the console just made or joined, where Windows didn't give them (it does to a program without any)
void console_handles()
{
    if (!given(GetStdHandle(STD_OUTPUT_HANDLE)) || !given(GetStdHandle(STD_ERROR_HANDLE))) {
        g_console_out = CreateFileW(L"CONOUT$", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                                    OPEN_EXISTING, 0, nullptr);
        SetStdHandle(STD_OUTPUT_HANDLE, g_console_out);
        SetStdHandle(STD_ERROR_HANDLE, g_console_out);
    }
    if (!given(input())) {
        g_console_in = CreateFileW(L"CONIN$", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                                   OPEN_EXISTING, 0, nullptr);
        SetStdHandle(STD_INPUT_HANDLE, g_console_in);
    }
}

// A console of VanaCore's own, made when it's first needed, with what was said before it on it
bool open_console()
{
    if (!AllocConsole())
        return false;
    console_handles();
    no_selection();
    out::replay();
    return true;
}

} // namespace

bool interactive()
{
    DWORD mode = 0;
    if (g_quiet && GetConsoleWindow() == nullptr && !given(input()))
        return true; // (reveal makes one)
    return GetConsoleWindow() != nullptr && GetConsoleMode(input(), &mode) != FALSE;
}

void join_parent_console()
{
    if (GetConsoleWindow() == nullptr && AttachConsole(ATTACH_PARENT_PROCESS))
        console_handles();
}

void no_selection()
{
    const HANDLE in = input();
    DWORD mode = 0;
    if (GetConsoleMode(in, &mode))
        SetConsoleMode(in, (mode & ~static_cast<DWORD>(ENABLE_QUICK_EDIT_MODE)) | ENABLE_EXTENDED_FLAGS);
}

void quiet_start()
{
    // A program that gave VanaCore its standard handles (a pipe, a file) reads what it says there, and asks nothing
    if (GetConsoleWindow() != nullptr || given(GetStdHandle(STD_OUTPUT_HANDLE)))
        return;
    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    GetStartupInfoW(&startup);
    const int show = (startup.dwFlags & STARTF_USESHOWWINDOW) != 0 ? startup.wShowWindow : SW_SHOWNORMAL;
    // No console yet: reveal makes one, as the start asked for it (minimized, else shown)
    g_quiet = true;
    g_start_show = minimized(show) ? show : SW_SHOWNORMAL;
}

bool quiet()
{
    return g_quiet;
}

int start_show()
{
    return g_quiet ? g_start_show : SW_SHOWNORMAL;
}

void reveal(bool as_started)
{
    if (!g_quiet)
        return;
    HWND window = GetConsoleWindow();
    bool made = false;
    if (window == nullptr) { // (the first)
        if (!open_console() || (window = GetConsoleWindow()) == nullptr)
            return;
        made = true;
    } else if (IsWindowVisible(window)) {
        return;
    }
    const bool taskbar = as_started && minimized(g_start_show);
    const int show = taskbar ? SW_SHOWMINNOACTIVE : SW_SHOWNORMAL;
    ShowWindow(window, show);
    if (made)
        ShowWindow(window, show); // (the process's first ShowWindow may be given the start's show in place of this one)
    if (!as_started)
        to_front();
}

Session::Session()
{
    reveal(); // (first: VanaCore has no console before it)
    DWORD mode = 0;
    if (GetConsoleMode(input(), &mode)) {
        mode_ = mode;
        restore_ = true;
        SetConsoleMode(input(), mode | ENABLE_QUICK_EDIT_MODE | ENABLE_EXTENDED_FLAGS | ENABLE_LINE_INPUT |
                                    ENABLE_ECHO_INPUT | ENABLE_PROCESSED_INPUT);
    }
    to_front();
}

Session::~Session()
{
    if (restore_)
        SetConsoleMode(input(), mode_ | ENABLE_EXTENDED_FLAGS);
}

bool line(const std::wstring& question, std::wstring& answer, bool hidden)
{
    answer.clear();
    reveal(); // (a quiet start's window, before anything is asked in it)
    DWORD mode = 0;
    if (!GetConsoleMode(input(), &mode))
        return false;
    FlushConsoleInputBuffer(input()); // keys pressed before the question
    write(L"  " + question + L" ");
    if (hidden)
        SetConsoleMode(input(), (mode & ~static_cast<DWORD>(ENABLE_ECHO_INPUT)) | ENABLE_LINE_INPUT);
    wchar_t chunk[256];
    bool read_any = false;
    for (;;) {
        DWORD got = 0;
        if (!ReadConsoleW(input(), chunk, static_cast<DWORD>(std::size(chunk)), &got, nullptr) || got == 0)
            break;
        read_any = true;
        answer.append(chunk, got);
        SecureZeroMemory(chunk, sizeof(chunk));
        if (answer.find(L'\n') != std::wstring::npos)
            break;
    }
    if (hidden) {
        SetConsoleMode(input(), mode);
        write(L"\r\n");
    }
    while (!answer.empty() && (answer.back() == L'\n' || answer.back() == L'\r'))
        answer.pop_back();
    return read_any;
}

bool yes(const std::wstring& question, bool fallback)
{
    std::wstring answer;
    for (;;) {
        if (!line(question + (fallback ? L" [Y/n]" : L" [y/N]"), answer))
            return false;
        if (answer.empty())
            return fallback;
        if (answer == L"y" || answer == L"Y" || _wcsicmp(answer.c_str(), L"yes") == 0)
            return true;
        if (answer == L"n" || answer == L"N" || _wcsicmp(answer.c_str(), L"no") == 0)
            return false;
    }
}

int pick(const std::wstring& title, std::initializer_list<const wchar_t*> options)
{
    out::show(stdout, title, out::kGreen);
    int number = 0;
    for (const wchar_t* option : options)
        write(L"    " + std::to_wstring(++number) + L") " + option + L"\r\n");
    std::wstring answer;
    for (;;) {
        if (!line(L"Your choice (1-" + std::to_wstring(number) + L"):", answer))
            return 0;
        const int chosen = _wtoi(answer.c_str());
        if (chosen >= 1 && chosen <= number)
            return chosen;
    }
}

bool new_password(const std::wstring& what, std::wstring& password)
{
    std::wstring again;
    for (;;) {
        if (!line(what + L":", password, true) || !line(what + L" again:", again, true))
            return false;
        const bool same = password == again;
        SecureZeroMemory(again.data(), again.size() * sizeof(wchar_t));
        if (same && !password.empty())
            return true;
        out::show(stderr, password.empty() ? L"The password can't be empty." : L"They aren't the same. Again:", out::kRed);
    }
}

} // namespace vanacore::prompt
