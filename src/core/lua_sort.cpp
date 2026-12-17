#include "lua_sort.hpp"

#include <lua.hpp>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <string>
#include <utility>

#include "gameui.hpp"
#include "itemlist.hpp"
#include "lua_api.hpp"
#include "menusort.hpp"
#include "sortorder.hpp"

namespace vanacore::lua_sort {
namespace {

constexpr lua_Integer kMostRank = 0xFFFF;

// The lists that go by a rank an id: their names here (vana.sort.<name>), and what an id is
struct Ranked {
    const char* name;
    const char* id;
};
constexpr Ranked kRanked[] = {{"items", "item"}, {"magic", "spell"}, {"abilities", "ability"}}; // as sortorder::List

// The main menu's buttons by number (sortorder::Menu: page 1's item ids, then page 2's), under gameui.cpp's names
constexpr const char* kButtons[sortorder::kMenuItems] = {
    "status",    "equipment", "magic",     "items",      "abilities",  "party",         "trade",  "search",
    "linkshell", "synthesis", "region_info", "map",      "missions",   "quests",        "key_items", "view_house",
    "set_bazaar", "macro_palette", "config", "help_desk", "communication", "current_time", "shut_down", "log_out"};
// ... and as the game has them top to bottom, page 1 then page 2
constexpr int kGameOrder[sortorder::kMenuItems] = {1,  2,  3,  4,  10, 5,  6,  7,  8,  9,  11, 12,
                                                   13, 14, 15, 16, 17, 18, 19, 20, 22, 21, 23, 24};

// Every entry of the table at `index` an id and a rank. Raised from here, before there's any C++ object to leave behind
// (lua_api.cpp's top).
void check_ranks(lua_State* L, int index, const Ranked& list)
{
    for (lua_pushnil(L); lua_next(L, index) != 0; lua_pop(L, 1)) {
        if (lua_type(L, -2) != LUA_TNUMBER || lua_type(L, -1) != LUA_TNUMBER)
            luaL_error(L, "vana.sort.%s: the order must be { [%s id] = rank }, numbers both", list.name, list.id);
        const lua_Integer id = lua_tointeger(L, -2), rank = lua_tointeger(L, -1);
        if (id < 0 || id >= static_cast<lua_Integer>(sortorder::kIds))
            luaL_error(L, "vana.sort.%s: %d isn't an %s id (0 to 65535)", list.name, static_cast<int>(id), list.id);
        if (rank < 1 || rank > kMostRank)
            luaL_error(L, "vana.sort.%s: %s %d's rank must be 1 to 65535", list.name, list.id, static_cast<int>(id));
    }
}

// options.within: 'az' true, 'game' or left out false
bool check_within(lua_State* L, int index)
{
    if (lua_isnoneornil(L, index))
        return false;
    luaL_checktype(L, index, LUA_TTABLE);
    lua_getfield(L, index, "within");
    const char* within = lua_isnil(L, -1) ? "game" : lua_tostring(L, -1);
    const bool az = within != nullptr && std::strcmp(within, "az") == 0;
    if (within == nullptr || (!az && std::strcmp(within, "game") != 0))
        luaL_error(L, "vana.sort.items: options.within must be 'game' or 'az'");
    lua_pop(L, 1);
    return az;
}

// true, or false and 'held by <addon>'
int answer(lua_State* L, bool held, const char* holder)
{
    lua_pushboolean(L, held);
    if (held)
        return 1;
    lua_pushfstring(L, "held by %s", holder);
    return 2;
}

// sort.items(order[, options]), sort.magic(order), sort.abilities(order): that list in this order; nil: let go
template <sortorder::List list> int ranked(lua_State* L)
{
    const lua_api::Context& c = lua_api::context(L);
    if (lua_isnoneornil(L, 1)) {
        sortorder::free(list, gameui::key(c.source, c.name));
        return answer(L, true, "");
    }
    luaL_checktype(L, 1, LUA_TTABLE);
    const bool az = list == sortorder::List::items && check_within(L, 2);
    check_ranks(L, 1, kRanked[static_cast<int>(list)]);
    char holder[96] = {};
    bool held = false;
    {
        sortorder::Order order;
        order.by_name = az;
        order.ranks.resize(sortorder::kIds);
        for (lua_pushnil(L); lua_next(L, 1) != 0; lua_pop(L, 1))
            order.ranks[static_cast<std::size_t>(lua_tointeger(L, -2))] = static_cast<std::uint16_t>(lua_tointeger(L, -1));
        std::string by;
        held = sortorder::hold(list, gameui::key(c.source, c.name), c.name, std::move(order), by);
        std::snprintf(holder, sizeof holder, "%s", by.c_str());
    }
    return answer(L, held, holder);
}

// The button named at the top of the stack, 1 to 24
int button_at_top(lua_State* L)
{
    const char* name = lua_type(L, -1) == LUA_TSTRING ? lua_tostring(L, -1) : "";
    const auto* found = std::find_if(std::begin(kButtons), std::end(kButtons), [&](const char* b) { return std::strcmp(b, name) == 0; });
    if (found == std::end(kButtons))
        return luaL_error(L, "vana.sort.menu: '%s' isn't a main menu button (vana.sort.menu_items() lists them)", name);
    return static_cast<int>(found - std::begin(kButtons)) + 1;
}

// An added button's name at the top of the stack ("addon:<name>", "button:<label>"; sortorder.hpp's Menu), lowercase, into
// menu's next extra: its number in the order, or 0 when it isn't one (or there's no room for more)
int extra_at_top(lua_State* L, sortorder::Menu& menu, int& extras)
{
    const char* name = lua_type(L, -1) == LUA_TSTRING ? lua_tostring(L, -1) : "";
    const bool addon = std::strncmp(name, "addon:", 6) == 0, button = std::strncmp(name, "button:", 7) == 0;
    if ((!addon && !button) || extras == sortorder::kMenuExtras || std::strlen(name) >= sortorder::kExtraName)
        return 0;
    char* to = menu.extras[static_cast<std::size_t>(extras)].data();
    for (std::size_t i = 0; name[i] != '\0'; ++i)
        to[i] = static_cast<char>(std::tolower(static_cast<unsigned char>(name[i])));
    return sortorder::kMenuItems + 1 + extras++;
}

// sort.menu(order[, {hide = {...}}]): the main menu one list, its buttons in this order, with "addon:<name>" or
// "button:<label>" placing an added button among them; sort.menu(nil): let go
int menu(lua_State* L)
{
    const lua_api::Context& c = lua_api::context(L);
    if (lua_isnoneornil(L, 1)) {
        sortorder::free_menu(gameui::key(c.source, c.name));
        return answer(L, true, "");
    }
    luaL_checktype(L, 1, LUA_TTABLE);
    sortorder::Menu menu; // (nothing to let go of: an error can be raised past it)
    bool named[sortorder::kMenuItems + sortorder::kMenuExtras + 1] = {};
    std::size_t count = 0;
    int extras = 0;
    const auto add = [&](int number) {
        if (!named[number])
            menu.order[count++] = static_cast<std::uint8_t>(number);
        named[number] = true;
    };
    for (int i = 1, n = static_cast<int>(lua_objlen(L, 1)); i <= n; ++i, lua_pop(L, 1)) {
        lua_rawgeti(L, 1, i);
        const int extra = extra_at_top(L, menu, extras);
        add(extra != 0 ? extra : button_at_top(L));
    }
    for (const int number : kGameOrder) // what wasn't named after, in the game's order
        add(number);
    if (!lua_isnoneornil(L, 2)) {
        luaL_checktype(L, 2, LUA_TTABLE);
        lua_getfield(L, 2, "hide");
        if (!lua_isnil(L, -1)) {
            if (!lua_istable(L, -1))
                return luaL_error(L, "vana.sort.menu: options.hide must be a list of buttons");
            for (int i = 1, n = static_cast<int>(lua_objlen(L, -1)); i <= n; ++i, lua_pop(L, 1)) {
                lua_rawgeti(L, -1, i);
                menu.hidden[static_cast<std::size_t>(button_at_top(L))] = true;
            }
        }
        lua_pop(L, 1);
    }
    if (menu.shown() == 0)
        return luaL_error(L, "vana.sort.menu: one button at least must stay");
    char holder[96] = {};
    bool held = false;
    {
        std::string by;
        held = sortorder::hold_menu(gameui::key(c.source, c.name), c.name, menu, by);
        std::snprintf(holder, sizeof holder, "%s", by.c_str());
    }
    return answer(L, held, holder);
}

// sort.menu_items(): the buttons' names, in the game's order
int menu_items(lua_State* L)
{
    lua_createtable(L, sortorder::kMenuItems, 0);
    for (int i = 0; i < sortorder::kMenuItems; ++i) {
        lua_pushstring(L, kButtons[kGameOrder[i] - 1]);
        lua_rawseti(L, -2, i + 1);
    }
    return 1;
}

// sort.now(): the lists open now put in their order, without being opened again. True when one was open.
int now(lua_State* L)
{
    const bool bags = itemlist::sort_now();
    lua_pushboolean(L, menusort::sort_now() || bags);
    return 1;
}

// sort.held(list): the addon whose order the list is in, or nil
int held(lua_State* L)
{
    const char* list = luaL_checkstring(L, 1);
    const auto* found = std::find_if(std::begin(kRanked), std::end(kRanked), [&](const Ranked& r) { return std::strcmp(r.name, list) == 0; });
    const bool is_menu = std::strcmp(list, "menu") == 0;
    if (found == std::end(kRanked) && !is_menu)
        return luaL_error(L, "vana.sort.held: the list must be 'items', 'magic', 'abilities' or 'menu'");
    const std::string holder =
        is_menu ? sortorder::menu_holder() : sortorder::holder(static_cast<sortorder::List>(found - std::begin(kRanked)));
    if (holder.empty())
        lua_pushnil(L);
    else
        lua_pushlstring(L, holder.data(), holder.size());
    return 1;
}

} // namespace

void open(lua_State* L)
{
    constexpr luaL_Reg kFunctions[] = {{"items", &ranked<sortorder::List::items>},
                                       {"magic", &ranked<sortorder::List::magic>},
                                       {"abilities", &ranked<sortorder::List::abilities>},
                                       {"menu", &menu},
                                       {"menu_items", &menu_items},
                                       {"held", &held},
                                       {"now", &now}};
    lua_newtable(L);
    for (const luaL_Reg& f : kFunctions) {
        lua_pushcfunction(L, f.func);
        lua_setfield(L, -2, f.name);
    }
    lua_pushinteger(L, sortorder::kMenuExtras); // how many added buttons sort.menu places (none before it took them)
    lua_setfield(L, -2, "menu_extras");
    lua_setfield(L, -2, "sort");
}

} // namespace vanacore::lua_sort
