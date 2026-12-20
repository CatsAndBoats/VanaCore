#pragma once

// The treasure pool and the lots on it, for vana.game (docs/addons/04-game-data.md, "Treasure pool"). Part of lua_api.cpp.

// For a party member's table on the top of the stack: lots = { [pool slot 0-9] = their lot, or 'pass' }, only when there's one
// (18 members are read many times a frame).
void set_lots(lua_State* L, const std::int16_t (&lots)[10])
{
    bool any = false;
    for (int slot = 0; slot < 10; ++slot) {
        if (lots[slot] == 0)
            continue;
        if (!any)
            lua_newtable(L);
        any = true;
        if (lots[slot] == -1)
            lua_pushliteral(L, "pass");
        else
            lua_pushinteger(L, lots[slot]);
        lua_rawseti(L, -2, slot);
    }
    if (any)
        lua_setfield(L, -2, "lots");
}

// vana.game.treasure(): { [slot 0-9] = { item_id, timestamp, dropper_id, lot, lot_id, lot_index, lot_name } }, the lot's
// fields only once someone has lotted.
int game_treasure(lua_State* L)
{
    lua_newtable(L);
    ashita::PoolItem item{};
    for (uint32_t slot = 0; slot < 10; ++slot) {
        if (!ashita::pool_item(slot, item))
            continue;
        lua_createtable(L, 0, 7);
        set_number(L, "item_id", item.id);
        set_number(L, "timestamp", item.timestamp);
        set_number(L, "dropper_id", item.dropper_id);
        if (item.lot_id != 0) {
            set_number(L, "lot", item.lot);
            set_number(L, "lot_id", item.lot_id);
            set_number(L, "lot_index", item.lot_index);
            lua_pushstring(L, item.lot_name);
            lua_setfield(L, -2, "lot_name");
        }
        lua_rawseti(L, -2, static_cast<int>(slot));
    }
    return 1;
}
