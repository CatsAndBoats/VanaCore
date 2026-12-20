// lua_api.cpp's: vana.clients, the games running on this PC. Included in its unnamed namespace, kept out of it for its length.

// clients.list(): the games running on this PC, { { pid =, name = the character ('' before it's in the world), self = this
// game, main = the Main }, ... }.
int clients_list(lua_State* L)
{
    const std::vector<clients::Client> list = clients::list();
    lua_createtable(L, static_cast<int>(list.size()), 0);
    int index = 0;
    for (const clients::Client& client : list) {
        lua_createtable(L, 0, 4);
        lua_pushinteger(L, static_cast<lua_Integer>(client.pid));
        lua_setfield(L, -2, "pid");
        set_string(L, "name", narrow(client.name));
        lua_pushboolean(L, client.self);
        lua_setfield(L, -2, "self");
        lua_pushboolean(L, client.main);
        lua_setfield(L, -2, "main");
        lua_rawseti(L, -2, ++index);
    }
    return 1;
}

// clients.set_main(name): that character is the Main ([characters] main in vanacore.ini); nil or '' for none. True if it
// was written.
int clients_set_main(lua_State* L)
{
    const std::wstring name = widen(luaL_optstring(L, 1, ""));
    lua_pushboolean(L, clients::set_main(name));
    return 1;
}

// clients.copy(): the Main's settings to every other game running (they take them up within a second). The number of games
// they went to, or nil and why.
int clients_copy(lua_State* L)
{
    std::wstring why;
    const int sent = clients::copy_main_to_alts(why);
    if (sent < 0) {
        lua_pushnil(L);
        const std::string text = narrow(why);
        lua_pushlstring(L, text.data(), text.size());
        return 2;
    }
    lua_pushinteger(L, sent);
    return 1;
}

// clients.front(pid): that game's window in front (from this game while it's in front). True if it is now.
int clients_front(lua_State* L)
{
    lua_pushboolean(L, window::front_process(static_cast<unsigned long>(luaL_checkinteger(L, 1))));
    return 1;
}

// clients.place(pid): that game's window on the screen, { x, y, width, height, minimized, covering = full screen, sizable =
// its edges can be dragged }, nil when it has none. clients.place(pid, x, y[, width, height]): the window put there and kept
// for its character ([window] position=last); full screen, the monitor there covered. True if it was asked to move.
int clients_place(lua_State* L)
{
    const auto pid = static_cast<unsigned long>(luaL_checkinteger(L, 1));
    if (lua_gettop(L) > 1) {
        const LONG x = static_cast<LONG>(luaL_checknumber(L, 2)), y = static_cast<LONG>(luaL_checknumber(L, 3));
        const LONG width = static_cast<LONG>(luaL_optnumber(L, 4, 0)), height = static_cast<LONG>(luaL_optnumber(L, 5, 0));
        lua_pushboolean(L, window::place_game(pid, RECT{x, y, x + width, y + height}));
        return 1;
    }
    window::GamePlace place;
    if (!window::game_place(pid, place)) {
        lua_pushnil(L);
        return 1;
    }
    const auto rect = [L](const RECT& at) {
        set_number(L, "x", at.left);
        set_number(L, "y", at.top);
        set_number(L, "width", at.right - at.left);
        set_number(L, "height", at.bottom - at.top);
    };
    lua_createtable(L, 0, 8);
    rect(place.shown);
    if (place.maximized) {
        lua_createtable(L, 0, 4);
        rect(place.restored);
        lua_setfield(L, -2, "restored");
    }
    set_bool(L, "minimized", place.minimized);
    set_bool(L, "covering", place.covering);
    set_bool(L, "sizable", place.sizable);
    return 1;
}

// clients.locked(fn): fn() with the character list (characters.lua's file) held, so no other game reads or writes it
// meanwhile. True once fn has run, false if another game held it for two seconds (fn isn't run); fn's error is raised.
int clients_locked(lua_State* L)
{
    luaL_checktype(L, 1, LUA_TFUNCTION);
    bool held = false, failed = false;
    {
        const clients::ListLock lock;
        held = lock.held();
        if (held) {
            lua_pushvalue(L, 1);
            failed = lua_pcall(L, 0, 0, 0) != 0;
        }
    }
    if (failed)
        return lua_error(L); // (once the lock is let go: an error jumps past destructors)
    lua_pushboolean(L, held);
    return 1;
}
