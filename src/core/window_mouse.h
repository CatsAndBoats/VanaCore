// Part of window.cpp (included once, in its unnamed namespace): the mouse's part of the window procedure, run as the game's
// message loop takes a mouse message from the queue (loop_mouse) or as another loop dispatches it (procedure).
#pragma once

// A mouse message loop_mouse handled as the game's loop took it from the queue, on its way to the window procedure
struct Asked {
    bool on = false;
    UINT message = 0;
    WPARAM wparam = 0;
    LPARAM lparam = 0;
};
Asked g_asked;

constexpr WPARAM kHeld = MK_LBUTTON | MK_RBUTTON | MK_MBUTTON | MK_XBUTTON1 | MK_XBUTTON2;

// A modal window over the game, or vana.window.block_mouse: true when the message is kept from the game for it
bool modal_keeps(HWND window, UINT message, WPARAM wparam, LPARAM lparam, bool press, bool release)
{
    // let go off the game (over the title bar after a double click on it, or outside the window): the mouse over it again
    // with no button held ends the wait, so the next press is the game's
    if (g_after_modal && message == WM_MOUSEMOVE && (wparam & kHeld) == 0)
        g_after_modal = false;
    // A modal window over the game just closed (input::modal_quiet, g_after_modal): no press reaches the game, nor
    // VanaCore's windows. A release always does: the game holds a button until its release comes, whatever it was told
    // of the press (release_stuck), and a release of a button it doesn't hold does nothing.
    if (press && input::modal_quiet())
        return true;
    if (g_after_modal && press) {
        if ((wparam & kHeld) == 0)
            g_after_modal = false;
        return true;
    }
    if (release && g_after_modal && (wparam & kHeld) == 0)
        g_after_modal = false;
    // vana.window.block_mouse (the Import and Export windows): no button, press or release, reaches the game. ImGui still
    // has them (the window's own buttons); the game is told every button is up when it ends (release_stuck).
    if ((press || release) && window::mouse_blocked()) {
        g_unstick = true;
        mouse(window, message, wparam, lparam);
        return true;
    }
    return false;
}

// The game gets a release only for a press it got (see g_game_down): it toggles, and a lone release is a press. True when
// the message is kept from the game for it.
bool lone_release(UINT message, bool release)
{
    if (message < WM_LBUTTONDOWN || message > WM_XBUTTONDBLCLK || message == WM_MOUSEWHEEL || message == WM_MOUSEHWHEEL)
        return false;
    const unsigned bit = game_bit(message);
    if (!release) {
        g_game_down |= bit;
        return false;
    }
    if ((g_game_down & bit) == 0)
        return true;
    g_game_down &= ~bit;
    return false;
}

LRESULT CALLBACK procedure(HWND window, UINT message, WPARAM wparam, LPARAM lparam);

// [camera] mouse.look has the message. A click it held back goes to the game now, both halves, past everything that was asked
// already (g_asked).
bool look_has(HWND window, UINT message, WPARAM wparam, LPARAM lparam)
{
    if (!camera::look_mouse(message, wparam, lparam))
        return false;
    camera::Click click;
    if (camera::look_click(click)) {
        g_asked = {true, click.press, click.press_wparam, click.press_lparam};
        procedure(window, click.press, click.press_wparam, click.press_lparam);
        g_asked = {true, click.release, click.release_wparam, click.release_lparam};
        procedure(window, click.release, click.release_wparam, click.release_lparam);
    }
    return true;
}

// The mouse's part of the window procedure, for a message in WM_MOUSEFIRST..WM_MOUSELAST: false when VanaCore keeps it from
// the game, with what the window procedure returns for it in `result`; true when it goes on to the game, with `wparam` as
// the game is to have it.
bool mouse_message(HWND window, UINT message, WPARAM& wparam, LPARAM lparam, LRESULT& result)
{
    result = 0;
    const bool release = message == WM_LBUTTONUP || message == WM_RBUTTONUP || message == WM_MBUTTONUP || message == WM_XBUTTONUP;
    const bool press = message >= WM_LBUTTONDOWN && message <= WM_MOUSELAST && message != WM_MOUSEWHEEL &&
                       message != WM_MOUSEHWHEEL && !release;
    if (modal_keeps(window, message, wparam, lparam, press, release))
        return false;
    if (message == WM_MOUSEMOVE || release)
        release_stuck();
    // /freecam's or mouse.look's turn (a button held): the movement is the camera's before VanaCore's windows', the cursor stays
    // hidden, and the release ends it and still goes on to them (ImGui had the press; without it, no window took the mouse again)
    const bool fly_release =
        (message == WM_RBUTTONUP || message == WM_LBUTTONUP) && camera::fly_dragging() && camera::fly_mouse(message, wparam);
    if (message == WM_MOUSEMOVE && camera::fly_dragging() && camera::fly_mouse(message, wparam))
        return false;
    if (mouse(window, message, wparam, lparam) || fly_release)
        return false;
    // /freecam: the wheel (the camera's speed), the buttons and the mouse's movement while one's held (the camera's turn) are
    // the free camera's; the game doesn't zoom, turn its camera or cancel with them
    if (camera::fly_mouse(message, wparam))
        return false;
    // Mouse binds (/bind mbutton ...): a press nothing above took, and a release whose press the game didn't get (one it
    // got is its own, or the button sticks held). The game doesn't see it, nor its DirectInput mouse the press.
    if ((press || (release && (g_game_down & game_bit(message)) == 0)) && binds::on_mouse(message, wparam)) {
        if (press)
            input::mouse_taken(true, false);
        mousediag::on_taken(message, "a key bind", GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam));
        result = message == WM_XBUTTONDOWN || message == WM_XBUTTONUP || message == WM_XBUTTONDBLCLK ? TRUE : 0;
        return false;
    }
    if (look_has(window, message, wparam, lparam) || lone_release(message, release))
        return false;
    if (g_let_go && (message == WM_LBUTTONUP || message == WM_LBUTTONDOWN || (message == WM_MOUSEMOVE && (wparam & MK_LBUTTON) == 0)))
        g_let_go = false;
    // dragging in VanaCore's window, or a press mouse.look holds back: the game sees no button held
    if (message == WM_MOUSEMOVE && (g_captured || g_let_go || camera::look_holds()))
        wparam &= ~kHeld;
    return true;
}
