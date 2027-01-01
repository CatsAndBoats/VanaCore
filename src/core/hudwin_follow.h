/* The menus the main menu opens, put where the main menu was moved (mainmenu.move). hudwin.cpp includes this inside its
 * namespace, after its helpers' declarations and place, whose names it uses. It is no file of its own. */
#pragma once

// Window `window` is where the game puts a menu the main menu opens: for a layout of that slot (in_menu_slot), the slot in
// the area as it is now; for any other, the main menu's own place as last seen. That place is noted for a new window, and
// the main menu's is often made again at the last one's address, so once the interface's size had changed it was the old
// size's: no menu opened there matched it, and the second page stayed at the game's place (reported 2026-12-25)
bool at_menu_slot(char* window, const Window& menu)
{
    const int top = ref_at<short>(window, kWinFrame + 2), right = ref_at<short>(window, kWinFrame + 4);
    int area_left = 0, area_top = 0, area_w = 0, area_h = 0;
    const char* layout = ref_at<char*>(window, kWindowLayout);
    if (layout != nullptr && in_menu_slot(layout) && area(area_left, area_top, area_w, area_h) &&
        right == area_left + area_w - (kDesignW - kMenuSlotRight) && top == area_top + kMenuSlotTop)
        return true;
    return menu.seen_game && right == std::lround(menu.game_x) && top == std::lround(menu.game_y);
}

// A menu the main menu opens (its second page, Search, Map, Linkshell, ...): the game puts it where the main menu was, its
// right edge and top at the main menu's own, in the main menu's area. With mainmenu.move on, one there is moved by as much
// as the main menu is (once: moved, it's no longer at the game's place). A bigger window the game puts elsewhere is left
// alone. (The Status sub-menu is the table's, kFollow: place puts it with the main menu every frame instead.)
void follow_menu(char* window)
{
    Window* menu = window_named("mainmenu");
    if (menu == nullptr || !menu->move || ref_at<std::uint16_t>(window, kWinArea) != kMenuArea || !found() || g_manager == nullptr)
        return;
    const int left = ref_at<short>(window, kWinFrame), top = ref_at<short>(window, kWinFrame + 2);
    const int right = ref_at<short>(window, kWinFrame + 4), bottom = ref_at<short>(window, kWinFrame + 6);
    if (right - left <= 0 || bottom - top <= 0 || !at_menu_slot(window, *menu))
        return;
    const int menu_w = menu->seen_w > 0 ? menu->seen_w : menu->default_w;
    int menu_left = 0, menu_top = 0;
    if (!wanted(*menu, true, menu_w, menu->seen_h > 0 ? menu->seen_h : menu->default_h, menu_left, menu_top))
        return;
    // its right edge and top where the main menu's are
    int want_x = 0, want_y = 0;
    corner(*menu, menu_left + menu_w, menu_top, right - left, bottom - top, want_x, want_y);
    if (want_x == left && want_y == top)
        return;
    // (hudwin::place, which locate leaves alone: with the main menu in the top left 512 x 448, Menu Content took the menu on
    // by its own box's distance as well)
    hudwin::place(window, want_x, want_y);
    link_moved(window);
}
