#pragma once

// [client] singlemenu: the main menu as one list. The game's main menu has two pages, "menu    menuwind" (Status ...
// Map) and "menu    socialme" (Missions ... Log Out), flipped with Left / Right or the menu key; with this on, page 2's
// twelve items sit under page 1's in one column and there's no flip. None of the game's code is changed (configmenu.cpp's
// way): menuwind's layout is rebuilt with socialme's items after its own and registered in place of the game's, its frame
// a sprite of VanaCore's own with a well for each of the 24, and menuwind's handler gets a copy of its table of functions
// whose input runs a page-2 item through socialme's own input (as the game does, sounds and checks included) and drops the
// page flip. socialme's layout and handler are left as they are (but for Addons and the buttons that go there), for when the setting goes off.
// An addon's order of the buttons (sortorder.hpp's menu) makes it one list too, whatever the setting: in that order, as
// tall as what it doesn't hide.
// Buttons of the player's own and addons' ([client] mainmenu.add, gameui's 'main_menu'; menubuttons.hpp) go under the
// game's button each names, on its page, which grows for them; those that name none go after the game's items: in the one
// list after page 2's, else on page 1.
// Addons, VanaStore's button (/store), goes under Config while VanaStore is loaded and [client] mainmenu.addons is on: on
// page 2, or in the one list. Page 2 with any of these is socialme's layout rebuilt with them, and its handler's input run
// through a copy of its table.
namespace vanacore::singlemenu {

// `ini` (the session's vanacore.ini): [client] singlemenu, 0 (the default) for the game's two pages, 1 for one list.
// Read now, and again by reload whenever vanacore.ini changes; on_frame applies it.
void install(const wchar_t* ini);
void reload(const wchar_t* ini);

// Each frame, from Present, on the game's thread: twice a second, the one list put in once the game's menus are loaded
// (and again after it loads them again), or the game's put back when the setting is off. Either waits while the main
// menu is open.
void on_frame();

// The main menu in the game is the one list (page 2's items menuwind's 16 to 27), not the game's two pages
bool one_list();

} // namespace vanacore::singlemenu
