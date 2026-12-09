#include "priority.hpp"

#include <windows.h>

#include "log.hpp"

namespace vanacore::priority {
namespace {

DWORD g_was = 0;     // the class the game had before anything here changed it (0: not read yet)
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

} // namespace

void reload(const wchar_t* ini)
{
    const int wanted = ini != nullptr && ini[0] != L'\0' && GetPrivateProfileIntW(L"client", L"priority", 0, ini) != 0 ? 1 : 0;
    if (wanted == g_applied)
        return;
    const bool first = g_applied < 0;
    g_applied = wanted;
    const HANDLE self = GetCurrentProcess();
    if (g_was == 0)
        g_was = GetPriorityClass(self);
    if (g_was == 0 || above(g_was) || (first && wanted == 0))
        return; // (not known, already higher, or nothing changed yet to put back)
    const DWORD to = wanted != 0 ? ABOVE_NORMAL_PRIORITY_CLASS : g_was;
    if (!SetPriorityClass(self, to)) {
        log::write(L"Client: the game's priority couldn't be set to %ls (error %lu) ([client] priority)", name(to), GetLastError());
        return;
    }
    log::write(L"Client: the game's priority is %ls ([client] priority=%d; it was %ls)", name(GetPriorityClass(self)), wanted,
               name(g_was));
}

void install(const wchar_t* ini)
{
    reload(ini);
}

} // namespace vanacore::priority
