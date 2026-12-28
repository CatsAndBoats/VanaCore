// The window's icons (the title bar's and Alt+Tab's, and the taskbar's) as VanaCore's, in place of the
// game's own (PlayOnline's on retail): VanaCore.Core.dll's own icon 1, the one VanaCore.exe and the App carry. overlay.cpp includes
// this inside its unnamed namespace. It is no file of its own.
#pragma once

HICON g_big_icon = nullptr;   // what load_icons made, kept so update_title can put them back
HICON g_small_icon = nullptr;

void load_icons()
{
    static bool tried = false;
    if (tried)
        return;
    tried = true;
    HMODULE self = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCWSTR>(&load_icons), &self);
    // Kept for the window's life (the process's): WM_SETICON doesn't copy them
    const auto load = [&](int size) {
        return static_cast<HICON>(LoadImageW(self, MAKEINTRESOURCEW(1), IMAGE_ICON, size, size, LR_DEFAULTCOLOR));
    };
    g_big_icon = load(GetSystemMetrics(SM_CXICON));
    g_small_icon = load(GetSystemMetrics(SM_CXSMICON));
    if (g_big_icon == nullptr && g_small_icon == nullptr)
        log::write(L"Overlay: couldn't load VanaCore's icon (error %lu); the window keeps the game's", GetLastError());
}

void set_icon(HWND window)
{
    load_icons();
    // Give taskbar consumers that query the window class the same fallback as WM_GETICON.
    if (g_big_icon != nullptr && !GetClassLongPtrW(window, GCLP_HICON))
        SetClassLongPtrW(window, GCLP_HICON, reinterpret_cast<LONG_PTR>(g_big_icon));
    if (g_small_icon != nullptr && !GetClassLongPtrW(window, GCLP_HICONSM))
        SetClassLongPtrW(window, GCLP_HICONSM, reinterpret_cast<LONG_PTR>(g_small_icon));
    if (g_big_icon != nullptr)
        SendMessageW(window, WM_SETICON, ICON_BIG, reinterpret_cast<LPARAM>(g_big_icon));
    if (g_small_icon != nullptr)
        SendMessageW(window, WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM>(g_small_icon));
}

// The icons are on the window before it's first seen: a taskbar or window switcher reads them as it appears, and may not
// look again until the title changes (the character's name, at login). The game registers its window's class with no icon,
// makes the window, gives it its own small icon and shows it (FFXiMain VA 0x1001646F to 0x10016614), all before the
// Direct3D device is made. So the class is registered with VanaCore's, and the window has them just before it's shown.
decltype(&RegisterClassA) g_register_class = nullptr;
decltype(&ShowWindow) g_show_window = nullptr;

ATOM WINAPI register_class(const WNDCLASSA* wanted)
{
    load_icons();
    if (wanted == nullptr || g_big_icon == nullptr)
        return g_register_class(wanted);
    WNDCLASSA changed = *wanted;
    changed.hIcon = g_big_icon;
    return g_register_class(&changed);
}

BOOL WINAPI show_window(HWND window, int command)
{
    if (command != SW_HIDE && !IsWindowVisible(window))
        set_icon(window);
    return g_show_window(window, command);
}
