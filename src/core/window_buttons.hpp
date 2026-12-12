// Part of window.cpp (included once, in its unnamed namespace): the mouse buttons the game holds after every button came up.
#pragma once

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
