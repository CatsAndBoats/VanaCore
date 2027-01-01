// vana.game.options() and set_options(): the game's own options (game_config.hpp), included by lua_api.cpp in its namespace.
#pragma once

// vana.game.options() -> { [number] = value, ... }: what the game's own Config menu sets for the character (its cnf.dat:
// text colours, windows, camera...), or nil when the game's table isn't there or no character is in (its config isn't
// loaded yet).
int game_options(lua_State* L)
{
    std::vector<game_config::Option> options;
    if (game::local_player_id() == 0 || !game_config::player_options(options)) {
        lua_pushnil(L);
        return 1;
    }
    lua_createtable(L, 0, static_cast<int>(options.size()));
    for (const game_config::Option& option : options) {
        lua_pushinteger(L, option.value);
        lua_rawseti(L, -2, option.number);
    }
    return 1;
}

// vana.game.set_options({ [number] = value, ... }) -> how many changed, or nil and why. Set as the Config menu sets them;
// the game saves them at logout. A number that isn't one of options()'s is left out.
int game_set_options(lua_State* L)
{
    luaL_checktype(L, 1, LUA_TTABLE);
    std::vector<game_config::Option> options;
    lua_pushnil(L);
    while (lua_next(L, 1) != 0) {
        if (lua_type(L, -2) == LUA_TNUMBER && lua_type(L, -1) == LUA_TNUMBER)
            options.push_back({static_cast<int>(lua_tointeger(L, -2)), static_cast<int>(lua_tointeger(L, -1))});
        lua_pop(L, 1);
    }
    const int changed = game::local_player_id() == 0 ? -1 : game_config::set_player_options(options);
    if (changed < 0) {
        lua_pushnil(L);
        lua_pushliteral(L, "no character is logged in");
        return 2;
    }
    lua_pushinteger(L, changed);
    return 1;
}
