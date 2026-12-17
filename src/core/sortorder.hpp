#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

// vana.sort (docs/addons/19-sorting.md): the orders addons give the game's own lists. An addon hands over a rank an id (an
// item's, a spell's, an ability's), or the main menu's buttons in order; the code that puts each list in order asks for the
// one in force: itemlist.cpp (the bags), menusort.cpp (Magic, Trusts and Abilities), singlemenu.cpp (the main menu).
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
constexpr int kMenuItems = 24;
constexpr int kMenuExtras = 8;
constexpr std::size_t kExtraName = 48;
struct Menu {
    std::array<std::uint8_t, kMenuItems + kMenuExtras> order{}; // each once, top to bottom; 0 after the last
    std::array<bool, kMenuItems + 1> hidden{};                  // by that number (the game's)
    std::array<std::array<char, kExtraName>, kMenuExtras> extras{};
    int shown() const; // how many of the game's aren't hidden
};

// One addon's order is in force at a time, a list: the first to ask. Another's is kept, and is in force when the first
// lets go. `key` is the addon's (gameui::key), `name` how it's shown to others. True when it's in force now; else `holder`
// names the addon whose is.
bool hold(List list, const std::string& key, const std::string& name, Order order, std::string& holder);
void free(List list, const std::string& key);
bool hold_menu(const std::string& key, const std::string& name, const Menu& menu, std::string& holder);
void free_menu(const std::string& key);

// The order in force, or null
const Order* order(List list);
const Menu* menu();
// Goes up each time the main menu's order in force changes
unsigned menu_version();
// The addon whose order is in force ("" when there's none)
std::string holder(List list);
std::string menu_holder();

// addons.cpp, as an addon goes (unloaded, crashed, reloading): its orders with it
void release(const std::string& key);

} // namespace vanacore::sortorder
