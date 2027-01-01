// lua_api.cpp's: the Mods' graphics.* calls for Mass Birds, True Sky and Living Sand. Included in its unnamed namespace, after the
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

// graphics.sky_clouds(): True Sky's clouds as they're drawn now, as [graphics] sky.clouds.held takes them (graphics_sky.h
// hold_sky_clouds), for a moment kept and shown again (VanaCam); nil when they aren't on
int graphics_sky_clouds(lua_State* L)
{
    float c[5] = {};
    if (vanacore_gfx_sky_clouds(c) == 0) {
        lua_pushnil(L);
        return 1;
    }
    char text[96];
    std::snprintf(text, sizeof text, "%.3f %.3f %.3f %.3f %d", c[0], c[1], c[2], c[3], static_cast<int>(c[4]));
    lua_pushstring(L, text);
    return 1;
}

// graphics.relief_textures(): Stone Relief's downloaded textures: "none" (not downloaded), "unread", "reading" (being unpacked),
// "changed" (other files than the ones read) or "ready" (the /vana panel's Textures)
int graphics_relief_textures(lua_State* L)
{
    lua_pushstring(L, graphics::relief_textures());
    return 1;
}

// graphics.dat_mods(): whether a DAT mod switched on ([datmods]) is used: "on", "restart" (from the next start) or "renderer" (not
// with the one in use): pivot.hpp mods_state, for the /vana panel's DAT Mods
int graphics_dat_mods(lua_State* L)
{
    lua_pushstring(L, pivot::mods_state());
    return 1;
}

// graphics.sand_here(): true while Living Sand is on and the zone has sand ground (the /vana panel's "Sand here")
int graphics_sand_here(lua_State* L)
{
    lua_pushboolean(L, vanacore_gfx_sand_here() != 0);
    return 1;
}
