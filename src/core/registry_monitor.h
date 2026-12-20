// registry.cpp's: the display the game's window opens on, and its resolution and work area, for auto resolutions.
// Included in its unnamed namespace, kept out of it for its length.

// The monitor the game's window opens on (read_settings, before the window is there): where [window] position puts it
// (x,y, or last's), else the main one. Windows' own exclusive full screen ([ffxi] mode=fullscreen) is the main one's.
HMONITOR g_start_monitor = nullptr;

HMONITOR start_monitor(const wchar_t* ini)
{
    const HMONITOR main = MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY);
    wchar_t text[128] = {};
    GetPrivateProfileStringW(L"ffxi", L"mode", L"", text, 128, ini);
    if (window::parse_mode(text) == 0)
        return main;
    GetPrivateProfileStringW(L"window", L"position", L"", text, 128, ini);
    std::wstring position(trim(text));
    if (_wcsicmp(position.c_str(), L"last") == 0) {
        GetPrivateProfileStringW(L"window", L"last", L"", text, 128, ini);
        position = trim(text);
    }
    POINT at{};
    wchar_t* end = nullptr;
    at.x = std::wcstol(position.c_str(), &end, 10);
    if (end == position.c_str())
        return main; // center, or nothing kept yet
    while (*end == L' ' || *end == L',')
        ++end;
    const wchar_t* const y = end;
    at.y = std::wcstol(y, &end, 10);
    if (end == y)
        return main;
    const HMONITOR monitor = MonitorFromPoint(at, MONITOR_DEFAULTTONULL); // (one since unplugged: the main one)
    return monitor != nullptr ? monitor : main;
}

// The resolution Windows has the monitor at that `window` is on (for nullptr the one it opens on, start_monitor), in real
// pixels whatever the display's scaling.
bool monitor_resolution(HWND window, long& width, long& height)
{
    const HMONITOR monitor = window != nullptr        ? MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST)
                             : g_start_monitor != nullptr ? g_start_monitor
                                                          : MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFOEXW info{};
    info.cbSize = sizeof info;
    DEVMODEW mode{};
    mode.dmSize = sizeof mode;
    if (GetMonitorInfoW(monitor, &info) && EnumDisplaySettingsW(info.szDevice, ENUM_CURRENT_SETTINGS, &mode) && mode.dmPelsWidth > 0 &&
        mode.dmPelsHeight > 0) {
        width = static_cast<long>(mode.dmPelsWidth), height = static_cast<long>(mode.dmPelsHeight);
        return true;
    }
    const HDC screen = GetDC(nullptr);
    width = GetDeviceCaps(screen, DESKTOPHORZRES), height = GetDeviceCaps(screen, DESKTOPVERTRES);
    ReleaseDC(nullptr, screen);
    return width > 0 && height > 0;
}

// The monitor's work area (the screen less the taskbar and anything docked like it), the same monitor as
// monitor_resolution's, in its real pixels whatever this thread's DPI awareness
bool work_area(HWND window, long& width, long& height)
{
    const HMONITOR monitor = window != nullptr        ? MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST)
                             : g_start_monitor != nullptr ? g_start_monitor
                                                          : MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO info{sizeof info};
    long screen_width = 0, screen_height = 0;
    if (!GetMonitorInfoW(monitor, &info) || !monitor_resolution(window, screen_width, screen_height))
        return false;
    const long across = info.rcMonitor.right - info.rcMonitor.left, down = info.rcMonitor.bottom - info.rcMonitor.top;
    if (across <= 0 || down <= 0)
        return false;
    width = std::max(1L, static_cast<long>(MulDiv(info.rcWork.right - info.rcWork.left, screen_width, across)));
    height = std::max(1L, static_cast<long>(MulDiv(info.rcWork.bottom - info.rcWork.top, screen_height, down)));
    return true;
}
