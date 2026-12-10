#include "priority.hpp"

#include <windows.h>

#include "imports.hpp"
#include "log.hpp"

namespace vanacore::priority {
namespace {

decltype(&::SetPriorityClass) g_set_priority = nullptr; // FFXiMain.dll's import, as it was
DWORD g_was = 0;     // the class the game's process started with (0: not read yet)
DWORD g_game = 0;    // the class the game itself last asked for (0: none yet)
int g_applied = -1;  // the [client] priority last applied (-1: none yet)

const wchar_t* name(DWORD priority_class)
{
    switch (priority_class) {
    case IDLE_PRIORITY_CLASS: return L"idle";
    case BELOW_NORMAL_PRIORITY_CLASS: return L"below normal";
    case NORMAL_PRIORITY_CLASS: return L"normal";
    case ABOVE_NORMAL_PRIORITY_CLASS: return L"above normal";
    case HIGH_PRIORITY_CLASS: return L"high";
    case REALTIME_PRIORITY_CLASS: return L"real time";
    default: return L"unknown";
    }
}

// Higher than above normal already: left alone
bool above(DWORD priority_class)
{
    return priority_class == HIGH_PRIORITY_CLASS || priority_class == REALTIME_PRIORITY_CLASS;
}

bool set(DWORD priority_class)
{
    const auto call = g_set_priority != nullptr ? g_set_priority : &::SetPriorityClass;
    return call(GetCurrentProcess(), priority_class) != FALSE;
}

// The class the game's process should have now: above normal while [client] priority=1 (unless it started higher),
// else what the game last asked for, or what it started with
DWORD wanted_class()
{
    if (g_applied == 1 && !above(g_was))
        return ABOVE_NORMAL_PRIORITY_CLASS;
    return g_game != 0 ? g_game : g_was;
}

// The game sets its own class: normal at the start and while its window is active, idle while it isn't
// (FFXiMain.dll's window procedure, as the window is switched to or from). With [client] priority=1 it stays above normal instead.
BOOL WINAPI set_priority_class(HANDLE process, DWORD priority_class)
{
    if (process != GetCurrentProcess() && GetProcessId(process) != GetCurrentProcessId())
        return g_set_priority(process, priority_class);
    g_game = priority_class;
    if (g_applied != 1 || above(g_was))
        return g_set_priority(process, priority_class);
    return g_set_priority(process, ABOVE_NORMAL_PRIORITY_CLASS);
}

void on_game(HMODULE module)
{
    if (!imports::hook(module, "KERNEL32.dll", "SetPriorityClass", &set_priority_class, g_set_priority))
        log::write(L"Client: the game's own priority changes (idle in the background) couldn't be hooked; [client] priority "
                   L"holds only until the game's window is next switched to or from");
}

} // namespace

void reload(const wchar_t* ini)
{
    const int wanted = ini != nullptr && ini[0] != L'\0' && GetPrivateProfileIntW(L"client", L"priority", 0, ini) != 0 ? 1 : 0;
    if (wanted == g_applied)
        return;
    const bool first = g_applied < 0;
    g_applied = wanted;
    if (g_was == 0)
        g_was = GetPriorityClass(GetCurrentProcess());
    if (g_was == 0 || (first && wanted == 0))
        return; // (not known, or nothing changed yet to put back)
    const DWORD to = wanted_class();
    if (to == 0 || !set(to)) {
        log::write(L"Client: the game's priority couldn't be set to %ls (error %lu) ([client] priority)", name(to), GetLastError());
        return;
    }
    log::write(L"Client: the game's priority is %ls ([client] priority=%d; it started %ls)",
               name(GetPriorityClass(GetCurrentProcess())), wanted, name(g_was));
}

void install(const wchar_t* ini)
{
    imports::when_loaded(L"FFXiMain.dll", &on_game);
    reload(ini);
}

} // namespace vanacore::priority
