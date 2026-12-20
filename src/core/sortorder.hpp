#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

// vana.sort (docs/addons/19-sorting.md): the orders addons give the game's own lists. An addon hands over a rank an id (an
// item's, a spell's, an ability's), or the main menu's or Action Menu's buttons in order; the code that puts each list in
// order asks for the one in force: itemlist.cpp (the bags), menusort.cpp (Magic, Trusts and Abilities), singlemenu.cpp (the
// main menu), menubuttons.cpp (the Action Menu).
// Display only: nothing goes to the server. All of it on the game's thread.
namespace vanacore::sortorder {

constexpr std::size_t kIds = 0x10000;

enum class List { items, magic, abilities };

struct Order {
    std::vector<std::uint16_t> ranks; // kIds of them, an id each: the lower first; 0 is unranked, after the rest
    bool by_name = false;             // (items) the same rank A-Z by name; else in the game's own order
};

// The main menu's buttons, by page 1's item ids (1 to 12) and page 2's plus 12 (13 to 24). Among them, the buttons the
// player and addons add (menubuttons.hpp) where the order names them: kMenuItems + 1 on, extras[n - kMenuItems - 1], each
// "addon:<name>" (that addon's button) or "button:<label>" (the player's), lowercase. One it names that isn't there is
// passed over; one there that it doesn't name goes last.
// kMenuNames: each one's name, by that number (gameui.cpp's names).
constexpr int kMenuItems = 24;
constexpr int kMenuExtras = 8;
constexpr const char* kMenuNames[kMenuItems] = {
    "status",     "equipment",     "magic",       "items",     "abilities",     "party",        "trade",     "search",
    "linkshell",  "synthesis",     "region_info", "map",       "missions",      "quests",       "key_items", "view_house",
    "set_bazaar", "macro_palette", "config",      "help_desk", "communication", "current_time", "shut_down", "log_out"};
constexpr std::size_t kExtraName = 48;
template <int Items> struct Buttons {
    static constexpr int kItems = Items;
    std::array<std::uint8_t, Items + kMenuExtras> order{}; // each once, top to bottom; 0 after the last
    std::array<bool, Items + 1> hidden{};                  // by that number (the game's)
    std::array<std::array<char, kExtraName>, kMenuExtras> extras{};
    // how many of the game's aren't hidden
    int shown() const { return Items - static_cast<int>(std::count(hidden.begin() + 1, hidden.end(), true)); }
};
using Menu = Buttons<kMenuItems>;

// The Action Menu's commands by number, 1 on, in the order the game puts them in whatever it shows (its lists for you, a
// monster, a player, a fellow ..., FFXiMain.dll's, read 2026-12-17, each keep this order): kActionNames, lua_sort.cpp's
// names. kActionOf: the number of each of the game's command ids (below 0x1C; menubuttons.cpp's notes), 0 for none.
// Among them, the buttons added to it, as the main menu's (extras).
constexpr int kActionItems = 22;
constexpr const char* kActionNames[kActionItems] = {
    "attack",  "chat",    "talk",          "dig",  "magic",  "abilities", "trust",    "items",  "disengage",  "call_for_help", "trade",
    "invite",  "dismiss", "treasure_pool", "fish", "search", "rook",      "release",  "dismount", "sprint", "join_party",  "check"};
constexpr std::uint8_t kActionOf[0x1C] = {0,  1,  10, 9,  2,  2, 3,  6,  5,  8,  22, 22, 14, 15,
                                          4,  19, 12, 13, 1,  11, 11, 1, 16, 17, 20, 7,  18, 21};
using Action = Buttons<kActionItems>;

// One addon's order is in force at a time, a list: the first to ask. Another's is kept, and is in force when the first
// lets go. `key` is the addon's (gameui::key), `name` how it's shown to others. True when it's in force now; else `holder`
// names the addon whose is.
bool hold(List list, const std::string& key, const std::string& name, Order order, std::string& holder);
void free(List list, const std::string& key);
bool hold_menu(const std::string& key, const std::string& name, const Menu& menu, std::string& holder);
void free_menu(const std::string& key);
bool hold_action(const std::string& key, const std::string& name, const Action& action, std::string& holder);
void free_action(const std::string& key);

// The order in force, or null
const Order* order(List list);
const Menu* menu();
const Action* action();
// Goes up each time the main menu's order in force changes
unsigned menu_version();
// The addon whose order is in force ("" when there's none)
std::string holder(List list);
std::string menu_holder();
std::string action_holder();

// addons.cpp, as an addon goes (unloaded, crashed, reloading): its orders with it
void release(const std::string& key);

} // namespace vanacore::sortorder
