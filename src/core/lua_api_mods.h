// lua_api.cpp's: the Mods' graphics.* calls for Mass Birds and Living Sand. Included in its unnamed namespace, after the
// grass's (graphics_grass_reload), kept out of it for its length.

// graphics.birds_send([kind]): a MassBirds flock sent now, to try them (0 gulls, 1 a swarm, 2 geese, 3 birds of prey; none or -1
// any): 1 sent, 0 MassBirds is off or has no bird, -1 indoors. graphics.birds_count(): the birds in the sky now, and their flocks
int graphics_birds_send(lua_State* L)
{
    lua_pushinteger(L, vanacore_gfx_birds_send(lua_isnumber(L, 1) ? static_cast<int>(lua_tointeger(L, 1)) : -1));
    return 1;
}

int graphics_birds_count(lua_State* L)
{
    unsigned birds = 0, flocks = 0;
    vanacore_gfx_birds_count(&birds, &flocks);
    lua_pushinteger(L, static_cast<lua_Integer>(birds));
    lua_pushinteger(L, static_cast<lua_Integer>(flocks));
    return 2;
}

// graphics.sand_here(): true while Living Sand is on and the zone has sand ground (the /vana panel's "Sand here")
int graphics_sand_here(lua_State* L)
{
    lua_pushboolean(L, vanacore_gfx_sand_here() != 0);
    return 1;
}
