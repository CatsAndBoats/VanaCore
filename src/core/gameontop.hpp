#pragma once

// The game's windows over the ImGui windows of fancychat's chat and of the addons that ask (vana.ui.game_on_top, the
// plugin API's game_on_top): each frame, where those windows are; each game window as it's drawn, laid over everything
// (raise.cpp) when it meets one. [client] menus.ontop=0 turns it off (chat.cpp reads it, with the window draw it hooks).
// Everything here runs on the game's thread.
namespace vanacore::gameontop {

// Once a frame, before the game draws its windows: the windows to lay game windows over, as the last ImGui frame drew
// them; none while `enabled` is false (menus.ontop=0, or the windows can't go on top) or the HUD Manager's boxes are up.
void find(bool enabled);

// True while there's any window a game window could go over this frame.
bool any();

// A game window just drawn, at `rect` (the interface's units: left, top, right, bottom); `chat`: one of the game's chat
// windows, which fancychat stands for and keeps closed, so they don't go over fancychat's. Laid over everything if it meets
// one of the windows. VanaCore's own (/vana, the HUD Manager) stay over it (gui::draw_own_over).
void window(const short rect[4], bool chat);

} // namespace vanacore::gameontop
