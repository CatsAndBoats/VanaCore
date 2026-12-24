// vana.game.target(), included by lua_api.cpp in its namespace.
#pragma once

// vana.game.target(): the main and sub target, the spot on the ground being aimed at, the lock and whether a menu is open
// (game::target), or nil when the game's target data can't be read.
int game_target(lua_State* L)
{
    game::Target target;
    if (!game::target(target)) {
        lua_pushnil(L);
        return 1;
    }
    lua_createtable(L, 0, 10);
    set_number(L, "index", target.index);
    set_number(L, "id", target.id);
    set_bool(L, "active", target.active);
    set_number(L, "sub_index", target.sub_index);
    set_number(L, "sub_id", target.sub_id);
    set_bool(L, "sub_active", target.sub_active);
    set_bool(L, "is_sub_target", target.is_sub_target);
    set_bool(L, "locked", target.locked);
    set_bool(L, "menu_open", target.menu_open);
    if (target.arrow) { // the spot on the ground being aimed at (nil: none)
        lua_createtable(L, 0, 3);
        set_number(L, "x", target.arrow_x);
        set_number(L, "y", target.arrow_y);
        set_number(L, "z", target.arrow_z);
        lua_setfield(L, -2, "arrow");
    }
    lua_createtable(L, 2, 0); // raw: the game's two entries as they are
    for (int slot = 0; slot < 2; ++slot) {
        lua_createtable(L, 0, 3);
        set_number(L, "index", target.raw_index[slot]);
        set_number(L, "id", target.raw_id[slot]);
        set_bool(L, "active", target.raw_active[slot]);
        lua_rawseti(L, -2, slot + 1);
    }
    lua_setfield(L, -2, "raw");
    return 1;
}
