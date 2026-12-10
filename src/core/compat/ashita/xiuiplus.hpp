#pragma once

#include <string>
#include <vector>

// XIUI+ (the Ashita plugin XIUIplus) draws its whole interface itself, every element in one plugin's drawing (its party
// list, chat, target bar, minimap, buffs, action bars ...), so Addons > Layout and the HUD Manager's Addon View had it as
// one box over the whole screen. Its own layout says where each element is: [layout.<id>] in config\XIUIplus\settings.ini
// (x, y, width, height, in the pixels of the screen [layout.viewport] gives), what its own editor (/xiuiplus edit) moves.
// plugin_move.cpp splits its drawing by these (each draw with the element it's in), so each is moved and scaled on its own.
// The file is read again, off the game thread, when it changes (looked at once a second): XIUI+ writes it as its elements
// are moved in its editor. An element XIUI+ has switched off (enabled=0 in its own section) is left out: it's never drawn,
// and its place would take what's drawn in it. A settings file not there, or one without [layout.*] sections, leaves the
// one box.
namespace vanacore::xiuiplus {

// A running plugin with [chat] or [chat2] enabled in its saved settings. Game thread.
bool custom_chat_active();
bool loaded(); // cached running state, independent of which chat windows are enabled

struct Part {
    std::string key;  // its id in XIUI+'s layout ("party", "chat2", "world.time")
    std::string name; // as XIUI+'s editor names it ("Party", "Chat 2", "World Info: Time")
    float x0 = 0, y0 = 0, x1 = 0, y1 = 0; // where XIUI+ puts it, in the game's pixels
    int kind = 0; // 0 an element; 1 one of its editor's windows (its config window and action editors): no element is
                  // grown into it, and it's never a box of its own
};

// XIUI+'s elements, in the game's pixels (`width` x `height`, the game's screen): empty for another plugin, before its
// settings are read, or with no screen size yet. Game thread.
const std::vector<Part>& parts(const std::string& owner, unsigned width, unsigned height);

// XIUI+'s "Keep menus above chat" ([game_hud] menus_above_chat, on by default): every frame it lifts a game menu its chat
// windows would cover to 2 above the highest of them, from wherever the menu was put (its native_menu_controller's
// UpdateChatShifts). How far up it would lift the window `left`..`right`, `top`..`bottom`, in the interface's units
// (the window manager's resolution, `width` x `height`), from XIUI+'s settings file: 0 while it wouldn't, or the plugin
// isn't loaded or has crashed. Put that much higher, XIUI+ leaves the window where it is. Game thread
int chat_lift(unsigned width, unsigned height, int left, int top, int right, int bottom);

// XIUI+ asks whether a game menu is open by walking the game's window manager itself (its native_menu_controller's
// UpdateMenuVisibility, at its Present and again in its guard inside the game's window draw), and while one is, numpad +
// (and F in its compact layouts) goes to the game instead of focusing its chat, and only "/" starts its chat. The Chat
// Filters hold windows ("menu    spoolmsg" and "menu    splmsg2", there for good while a channel is on Hold, empty
// nearly always) pass its test for a menu and aren't on its list of windows it leaves out, so with a channel on Hold
// it saw a menu open all the time (reported 2026-12-09). Made around the game's draw of a window (chat.cpp's
// ctrl_draw_hook) and the plugins' Present (host.cpp): while it lasts, the hold windows' layout names start "Menu"
// instead of "menu", which XIUI+ doesn't count, and they're put back as it ends. Not the hold window being drawn itself
// (`drawing`), so its own draw sees its name. Nothing while XIUI+ isn't loaded or has crashed. Game thread
class HoldMask {
public:
    explicit HoldMask(const void* drawing = nullptr);
    ~HoldMask();
    HoldMask(const HoldMask&) = delete;
    HoldMask& operator=(const HoldMask&) = delete;

private:
    char* names_[2] = {};
};

} // namespace vanacore::xiuiplus
