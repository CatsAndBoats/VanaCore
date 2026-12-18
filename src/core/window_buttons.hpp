// Part of window.cpp (included once, in its unnamed namespace): the mouse buttons the game, or Windows, holds after every
// button came up.
#pragma once

std::atomic<unsigned> g_hook_missed{0}; // releases the mouse hook let through for Windows having had their press

// Windows has this button (MK_*) down. In the mouse hook, that's as it was before the click the hook is asked about. Left and
// right: either, with the two swapped (the key state is the mouse's own, the messages as Windows swaps them).
bool windows_has_down(unsigned button)
{
    const auto down = [](int key) { return (GetAsyncKeyState(key) & 0x8000) != 0; };
    switch (button) {
    case MK_LBUTTON:
    case MK_RBUTTON:
        if (GetSystemMetrics(SM_SWAPBUTTON) != 0)
            return down(VK_LBUTTON) || down(VK_RBUTTON);
        return down(button == MK_LBUTTON ? VK_LBUTTON : VK_RBUTTON);
    case MK_MBUTTON: return down(VK_MBUTTON);
    case MK_XBUTTON1: return down(VK_XBUTTON1);
    case MK_XBUTTON2: return down(VK_XBUTTON2);
    default: return false;
    }
}

// The mouse hook keeps a press over VanaCore's windows from Windows, then its release. Windows doesn't wait for a hook that's
// slow to answer (the PC busy compiling shaders, say): the click goes on without it. A press that got through that way and
// had its release taken left the button held for all of Windows, the game with it, until the next click; so did a release
// that got through, for the press after it. So a press starts its button afresh, and the release of a button Windows has
// down is always Windows' (true: let it go on; VanaCore's windows get it as the window's message).
bool hook_out_of_step(bool press, bool release, unsigned button)
{
    if (press) {
        g_ui_buttons &= ~button;
        g_capture_buttons &= ~button;
        return false;
    }
    if (!release || ((g_ui_buttons | g_capture_buttons) & button) == 0 || !windows_has_down(button))
        return false;
    g_ui_buttons &= ~button;
    g_capture_buttons &= ~button;
    ++g_hook_missed;
    return true;
}

// The hook takes a press or wheel turn over VanaCore's windows, and the release of a press it took
bool hook_takes(bool press, bool release, unsigned button, bool over)
{
    if (!release) {
        if (press && over)
            g_ui_buttons |= button;
        return over;
    }
    return (g_ui_buttons.fetch_and(~button) & button) != 0;
}

// The game takes its mouse buttons from its window's messages (it makes no DirectInput mouse): a button it holds, with
// every button up, got no release (a modal window closed on the double click's press, and the game synced the button
// held when its window came back; the release then went by). It's let go for it: the game's own window procedure gets
// the release, at the cursor. Enter did nothing, and walking or the camera stuck, until the next click.
void release_stuck()
{
    if (!g_unstick)
        return;
    for (int key : {VK_LBUTTON, VK_RBUTTON, VK_MBUTTON, VK_XBUTTON1, VK_XBUTTON2})
        if ((GetAsyncKeyState(key) & 0x8000) != 0)
            return;
    if (window::mouse_blocked())
        return;
    g_unstick = false;
    const unsigned held = hideui::game_mouse_buttons();
    if (held == 0)
        return;
    hideui::clear_game_mouse_buttons();
    g_game_down = 0;
    log::write(L"Window: the game held mouse button(s) %u after a modal window closed, with every button up: let go for it",
               held);
}

// window::let_go_lost_buttons: any other way a release got lost (let go over another window, or taken by ImGui or an addon).
// FFXiMain+0x15CAC0 puts a menu's cursor back on the row under the mouse every frame the left button is held.
void lost_buttons()
{
    // Long enough, and frames enough for the game's message loop to have run, that the release isn't still on its way
    constexpr ULONGLONG kLost = 300; // ms
    constexpr unsigned kFrames = 10;
    static ULONGLONG since = 0;
    static unsigned frames = 0;
    static unsigned missed = 0; // (said from here, not the hook: Windows waits on that)
    if (const unsigned now_missed = g_hook_missed; now_missed != missed && missed < 20) {
        missed = now_missed;
        log::write(L"Window: Windows sent a press over VanaCore's windows on without the mouse hook: its release let through (%u)",
                   missed);
    }
    const unsigned held = hideui::game_mouse_buttons();
    if (held == 0 || any_button_down()) {
        since = 0;
        frames = 0;
        return;
    }
    const ULONGLONG now = GetTickCount64();
    if (since == 0)
        since = now;
    if (++frames < kFrames || now - since < kLost)
        return;
    since = 0;
    frames = 0;
    hideui::clear_game_mouse_buttons();
    log::write(L"Window: the game held mouse button(s) %u with every button up: let go for it (%ls)", held,
               (g_game_down & held) != 0 ? L"it had the press, its release went elsewhere" : L"it was given no press");
    g_game_down = 0;
}
