// /freecam's mouse (camera.cpp): its movement and wheel taken for fly_step(), and the button held for the turn: the cursor
// hidden and held where it went down, the drag ended when it's let go (fly_look, fly_wheel, fly_hold_point, fly_drag, fly_read,
// fly_move, fly_held). [camera] mouse.look (camera_mouselook.h) holds the mouse with the same.
// camera.cpp includes this inside its anonymous namespace, after the free camera's state; it is no file of its own.
#pragma once

// The mouse's movement while a button is held (counts from where the cursor is held, turned into yaw and tilt by fly_step())
void fly_look(long dx, long dy)
{
    g_fc_dx += dx;
    g_fc_dy += dy;
}

// The wheel's turn (120 a notch), the camera's speed
void fly_wheel(long dz)
{
    g_fc_dz += dz;
}

// Where the cursor is held for a drag that began at `at`: there, kept kFlyHoldEdge pixels in from its monitor's edges (so the
// mouse still turns the camera that way). Not the window's middle: a mouse movement already on its way when the cursor was
// taken there (Windows had worked out where it ends, from where the button went down, while VanaCore's mouse hook held it)
// landed back by `at`, and the camera turned by all of the way between: the jump on the first click (2026-11-12, seen with a
// breakpoint on SetCursorPos: the free camera's were the only calls)
constexpr LONG kFlyHoldEdge = 32;
POINT fly_hold_point(POINT at)
{
    MONITORINFO monitor{};
    monitor.cbSize = sizeof monitor;
    if (!GetMonitorInfoW(MonitorFromPoint(at, MONITOR_DEFAULTTONEAREST), &monitor))
        return at;
    const RECT& r = monitor.rcMonitor;
    if (r.right - r.left > kFlyHoldEdge * 2)
        at.x = std::min(std::max(at.x, r.left + kFlyHoldEdge), r.right - 1 - kFlyHoldEdge);
    if (r.bottom - r.top > kFlyHoldEdge * 2)
        at.y = std::min(std::max(at.y, r.top + kFlyHoldEdge), r.bottom - 1 - kFlyHoldEdge);
    return at;
}

// A button down or up for the turn. Down, the cursor is hidden at once and held where it went down (fly_hold_point: it's put back
// there after each movement, so the mouse turns the camera as far as it goes), and the window captures the mouse; up, it shows
// again there (the move makes Windows ask the window for its cursor), unless the game's gone to the background meanwhile
// (Alt+Tab): it's another program's cursor by then, and putting it back pulled it into the game's window
void fly_drag(bool down)
{
    if (!down)
        g_fc_buttons = 0;
    if (g_fc_drag.exchange(down) == down)
        return;
    const HWND window = window::handle();
    if (down) {
        g_fc_cursor_ok = GetCursorPos(&g_fc_cursor) != FALSE;
        SetCursor(nullptr);
        g_fc_centered = false;
        if (window != nullptr && g_fc_cursor_ok) {
            const POINT hold = fly_hold_point(g_fc_cursor);
            g_fc_center = hold;
            g_fc_centered = true;
            SetCapture(window);
            if (hold.x != g_fc_cursor.x || hold.y != g_fc_cursor.y)
                SetCursorPos(hold.x, hold.y);
            if (!GetCursorPos(&g_fc_rest))
                g_fc_rest = hold;
            g_fc_read = g_fc_rest;
        }
    } else {
        if (window != nullptr && GetCapture() == window)
            ReleaseCapture();
        if (g_fc_cursor_ok && !window::in_background())
            SetCursorPos(g_fc_cursor.x, g_fc_cursor.y);
        g_fc_cursor_ok = false;
    }
}

// The cursor's movement since it was last read, counted, and where it is now (`now`). It isn't put back here: that's fly_move's.
// Under Wine (X11) the cursor's place is as old as the last look at the X server's events, and putting it back drops the movement
// not looked at yet. Proton 9 hands over a waiting mouse message without looking, so all that came while the frame limit waited
// was lost: about half the turn, more or less of it as the scene took longer to draw. Asking for a key makes Wine look first
// (check_for_events); the key is one no keyboard has, as Windows forgets a press it has told of.
bool fly_read(POINT& now)
{
    if (!g_fc_centered)
        return false;
    GetAsyncKeyState(VK_NONAME);
    if (!GetCursorPos(&now))
        return false;
    fly_look(now.x - g_fc_read.x, now.y - g_fc_read.y);
    g_fc_read = now;
    return true;
}

// The mouse moved with a button held: how far the cursor has gone by now, not where the message says it was (messages that were
// queued before the cursor was put back find it there and add nothing), and the cursor put back. False once the game's window
// has gone behind another's: the cursor is that one's, and the turn is over
bool fly_move()
{
    if (window::in_background()) {
        fly_drag(false);
        return false;
    }
    POINT now{};
    if (fly_read(now) && (now.x != g_fc_rest.x || now.y != g_fc_rest.y)) {
        SetCursorPos(g_fc_center.x, g_fc_center.y);
        if (!GetCursorPos(&g_fc_rest))
            g_fc_rest = g_fc_center;
        g_fc_read = g_fc_rest;
    }
    return true;
}

// A button the turn's held with still down: Windows' left and right as the mouse's own are swapped for a left hand (the key state
// is the buttons as they are on the mouse, the messages as Windows swaps them)
bool fly_held()
{
    const unsigned buttons = g_fc_buttons.load();
    const bool swapped = GetSystemMetrics(SM_SWAPBUTTON) != 0;
    for (const unsigned bit : {1u, 2u})
        if ((buttons & bit) != 0 && (GetAsyncKeyState((bit == 1u) != swapped ? VK_LBUTTON : VK_RBUTTON) & 0x8000) != 0)
            return true;
    return false;
}
