// window.cpp's: where the window is kept for each character, and the place picked for it on a /vana window's map (Graphics >
// Display > Window, this game's or another's). Included in its unnamed namespace, kept out of it for its length.

bool g_in_world = false;  // a character is in the game, as poll() last saw it
bool g_placed = false;    // the window was put somewhere before a character logged in: the place is that character's
bool g_place_due = false; // a character logged in: the window goes to its place, once it isn't minimized
SIZE g_aside{};           // a lastsize too narrow to start at (set_narrow_aside), until a character logs in; 0,0 none

// "last" as this character's key: last.<character>
std::wstring own_key(const wchar_t* key)
{
    return std::wstring(key) + L"." + wide(g_character);
}

// A strip: taller than wide, and over twice as narrow for its height as the game's resolution (two games side by side are
// about twice, so theirs isn't one)
bool narrow(const Layout& layout)
{
    unsigned width = static_cast<unsigned>(layout.width), height = static_cast<unsigned>(layout.height);
    if (width == 0 || height == 0)
        ui::game_screen(width, height);
    return layout.kept_width != 0 && layout.kept_width < layout.kept_height &&
           9LL * layout.kept_width * height < 4LL * layout.kept_height * width;
}

// A window left as a strip at the side of the screen made every start one, the whole game squashed into it, whatever
// Resolution the launcher showed. The game starts at its Resolution instead. The size stays in the file until a character
// logs in: one whose own place has that size (Arrange windows' Main + side) goes back to it, else it's taken out.
void set_narrow_aside(Layout& layout)
{
    if (!g_applied && layout.resizable && narrow(layout)) {
        g_aside = {layout.kept_width, layout.kept_height};
        log::write(L"Window: %dx%d ([window] lastsize) is a strip: started at the game's resolution", layout.kept_width,
                   layout.kept_height);
    }
    if (g_aside.cx == 0)
        return;
    if (layout.kept_width == g_aside.cx && layout.kept_height == g_aside.cy)
        layout.kept_width = layout.kept_height = 0;
    else // another size, or none, since
        g_aside = {};
}

// No character's place has the strip's size: it goes
void drop_aside()
{
    if (std::exchange(g_aside, SIZE{}).cx != 0)
        ini::set(g_ini, L"window", L"lastsize", nullptr);
}

// Full screen: it covers its monitor and has no edges to drag (a borderless window sized to the whole monitor has them)
bool full_screen(HWND window)
{
    return covers_monitor(window) && (GetWindowLongW(window, GWL_STYLE) & WS_THICKFRAME) == 0;
}

// [window] position=last: where the window is now, in last and, for the character in the game, last.<character>
void remember()
{
    const HWND window = g_window;
    RECT frame{};
    if (window == nullptr || g_ini.empty() || IsIconic(window) || IsZoomed(window) || !GetWindowRect(window, &frame))
        return;
    const std::wstring at = std::to_wstring(frame.left) + L"," + std::to_wstring(frame.top);
    if (setting(L"position") == L"last" && setting(L"last") != at) {
        ini::set(g_ini, L"window", L"last", at.c_str());
        g_placed = g_placed || !g_in_world;
    }
    if (g_in_world && !g_character.empty() && wanted() == L"last" && setting(own_key(L"last")) != at)
        ini::set(g_ini, L"window", own_key(L"last").c_str(), at.c_str());
}

// The size the window's edges were dragged to as this character's too
void remember_own_size()
{
    if (!g_in_world || g_character.empty() || g_layout.kept_width == 0 || wanted() != L"last")
        return;
    const std::wstring size = std::to_wstring(g_layout.kept_width) + L"x" + std::to_wstring(g_layout.kept_height);
    if (setting(own_key(L"lastsize")) != size)
        ini::set(g_ini, L"window", own_key(L"lastsize").c_str(), size.c_str());
}

// [window] lastsize: the client size the window's edges were dragged to ([window] resizable), so the next start (and a
// change of mode or topmost) makes the window that size again; the /vana window's Resolution shows it. The game's own
// resolution ([ffxi] resolution.game) stays: one the size of a small window, stretched when the window is made larger
// (maximized, full screen), blurs everything. A move alone keeps nothing.
void remember_size()
{
    const HWND window = g_window;
    RECT client{};
    if (!g_applied || !g_layout.resizable || g_exclusive || window == nullptr || g_ini.empty() || IsIconic(window) ||
        IsZoomed(window) || full_screen(window) || !GetClientRect(window, &client) || client.right < 320 ||
        client.bottom < 240 || client.right > 16384 || client.bottom > 16384 ||
        (client.right == g_size_before.cx && client.bottom == g_size_before.cy))
        return;
    const std::wstring size = std::to_wstring(client.right) + L"x" + std::to_wstring(client.bottom);
    if (!ini::set(g_ini, L"window", L"lastsize", size.c_str()))
        return;
    g_aside = {};
    // the window is that size already: apply() has nothing to make again
    g_layout.kept_width = client.right, g_layout.kept_height = client.bottom;
    g_made = {client.right, client.bottom};
    remember_own_size();
    log::write(L"Window: dragged to %ldx%ld, which the next start keeps ([window] lastsize)", client.right, client.bottom);
}

// A Resolution was picked, which takes lastsize out: the character's own goes too
void forget_size()
{
    if (!g_character.empty() && !setting(own_key(L"lastsize")).empty())
        ini::set(g_ini, L"window", own_key(L"lastsize").c_str(), nullptr);
}

// The window was placed before its character logged in: that's the character's place now
void keep_place()
{
    remember();
    remember_own_size();
    drop_aside();
}

// A character logged in with position=last: the window to the place, and the size, it was left at for that character. One
// with none kept yet leaves the window where it is. lastsize gone means a Resolution was picked since (in the App, say), so
// the character's own size isn't used either.
void restore_place()
{
    const HWND window = g_window;
    POINT at{};
    const bool placed = parse_point(setting(own_key(L"last")), at);
    const std::wstring size = setting(own_key(L"lastsize")), now = setting(L"lastsize");
    if (!placed || size.empty())
        drop_aside();
    if (g_exclusive || IsZoomed(window) || !placed)
        return;
    const bool full = full_screen(window);
    if (!full && g_layout.resizable && !size.empty() && !now.empty() && (size != now || g_aside.cx != 0) &&
        (size == now || ini::set(g_ini, L"window", L"lastsize", size.c_str()))) {
        g_aside = {};
        apply(g_ini.c_str(), g_exclusive);
    }
    if (move_to(at, full))
        log::write(L"Window: at %ld,%ld ([window] %ls)", at.x, at.y, own_key(L"last").c_str());
}

// Where a minimized or maximized window comes back to, on the screen: Windows keeps it from the corner of its monitor's work
// area (what a taskbar at the top or the left leaves)
RECT normal_rect(HWND window)
{
    WINDOWPLACEMENT normal{sizeof normal};
    GetWindowPlacement(window, &normal);
    RECT rect = normal.rcNormalPosition;
    if (MONITORINFO on{sizeof on}; GetMonitorInfoW(MonitorFromRect(&rect, MONITOR_DEFAULTTONEAREST), &on))
        OffsetRect(&rect, on.rcWork.left - on.rcMonitor.left, on.rcWork.top - on.rcMonitor.top);
    return rect;
}

// The window as it's seen: Windows gives one whose edges can be dragged invisible borders at the sides and the bottom, which
// its rect counts. Minimized: where it would come back to.
RECT shown_rect(HWND window)
{
    static const auto get = reinterpret_cast<HRESULT(WINAPI*)(HWND, DWORD, PVOID, DWORD)>(
        GetProcAddress(LoadLibraryW(L"dwmapi.dll"), "DwmGetWindowAttribute"));
    RECT frame{}, shown{};
    if (IsIconic(window))
        return normal_rect(window);
    GetWindowRect(window, &frame);
    if (get == nullptr || FAILED(get(window, 9, &shown, sizeof shown))) // DWMWA_EXTENDED_FRAME_BOUNDS
        return frame;
    // (a game Windows scales, dpiaware=0, has its rect in other pixels than these: taken as it is)
    for (const LONG edge : {shown.left - frame.left, shown.top - frame.top, frame.right - shown.right, frame.bottom - shown.bottom})
        if (edge < 0 || edge > 40)
            return frame;
    return shown;
}

// The message a game's window is asked to move with: x and y in its WPARAM, width and height in its LPARAM, 16 bits each
UINT place_message()
{
    static const UINT message = RegisterWindowMessageW(L"VanaCore.PlaceWindow");
    return message;
}

// That message: the window put there (place_game), and from now on kept where it's left (position=last, the /vana window's
// Remembered) in place of a fixed place of the character's own. False for any other message.
bool take_place(UINT message, WPARAM wparam, LPARAM lparam)
{
    if (message < 0xC000 || message != place_message())
        return false;
    const HWND window = g_window;
    if (g_exclusive || !g_applied || g_ini.empty())
        return true;
    const POINT at{static_cast<short>(LOWORD(wparam)), static_cast<short>(HIWORD(wparam))};
    const int width = LOWORD(lparam), height = HIWORD(lparam);
    const bool full = full_screen(window);
    unfold(window);
    RECT frame{}, client{};
    GetWindowRect(window, &frame);
    GetClientRect(window, &client);
    g_size_before = {client.right, client.bottom};
    const RECT shown = shown_rect(window);
    const POINT corner{at.x - (shown.left - frame.left), at.y - (shown.top - frame.top)};
    const bool sized = !full && g_layout.resizable && width >= 320 && height >= 240;
    if (sized) {
        SetWindowPos(window, nullptr, corner.x, corner.y, width + (frame.right - frame.left) - (shown.right - shown.left),
                     height + (frame.bottom - frame.top) - (shown.bottom - shown.top), SWP_NOZORDER | SWP_NOACTIVATE);
        if (MonitorFromWindow(window, MONITOR_DEFAULTTONULL) == nullptr) // on no monitor: the middle of the main one
            centre(MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY), false);
    } else if (!move_to(full ? at : corner, full)) {
        return true;
    }
    if (g_in_world && !setting(L"position." + wide(g_character)).empty())
        ini::set(g_ini, L"window", (L"position." + wide(g_character)).c_str(), nullptr);
    if (setting(L"position") != L"last")
        ini::set(g_ini, L"window", L"position", L"last");
    g_position = wanted();
    g_place_due = false;
    g_placed = !g_in_world;
    remember();
    if (sized)
        remember_size();
    log::write(L"Window: put at %ld,%ld from the /vana window's map", at.x, at.y);
    return true;
}

// A running game's window: the one of the class this game's has (FFXI's), else its biggest visible top-level one
HWND window_of(unsigned long pid)
{
    if (pid == GetCurrentProcessId() && g_window != nullptr)
        return g_window;
    wchar_t own_class[64] = {};
    if (g_window != nullptr)
        GetClassNameW(g_window, own_class, 64);
    struct Find {
        DWORD pid = 0;
        const wchar_t* own_class = nullptr;
        HWND found = nullptr;
        bool same_class = false;
        long long area = -1;
    } find{pid, own_class};
    EnumWindows(
        [](HWND window, LPARAM param) -> BOOL {
            Find& find = *reinterpret_cast<Find*>(param);
            DWORD owner = 0;
            GetWindowThreadProcessId(window, &owner);
            if (owner != find.pid || !IsWindowVisible(window) || GetWindow(window, GW_OWNER) != nullptr)
                return TRUE;
            wchar_t name[64] = {};
            GetClassNameW(window, name, 64);
            const bool same_class = find.own_class[0] != L'\0' && std::wcscmp(name, find.own_class) == 0;
            RECT rect{};
            GetWindowRect(window, &rect);
            const long long area = static_cast<long long>(rect.right - rect.left) * (rect.bottom - rect.top);
            if ((same_class && !find.same_class) || (same_class == find.same_class && area > find.area)) {
                find.found = window;
                find.same_class = same_class;
                find.area = area;
            }
            return TRUE;
        },
        reinterpret_cast<LPARAM>(&find));
    return find.found;
}
