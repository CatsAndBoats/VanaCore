// The /vana Debug window's own functions on vana.graphics (addons\vanacore\vana\debug.lua): lua_api.cpp includes this among its
// graphics functions, in its namespace. It is no file of its own.
#pragma once

// graphics.dlss_crash_test(kind): the DLSS helper fails at its next frame as kind says - 'crash' (an access violation),
// 'thread' (one on another thread), 'cpp' (an unhandled C++ exception), 'fastfail' (Windows ends it on the spot) or 'hang'
// (it stops answering) - to try what a real crash leaves (the /vana debug window's DLSS crash tests). True, or false and why
int graphics_dlss_crash_test(lua_State* L)
{
    static constexpr const char* kKinds[] = {"crash", "thread", "cpp", "fastfail", "hang"};
    const char* kind = luaL_checkstring(L, 1);
    int code = 0;
    for (int i = 0; i < 5; ++i)
        if (std::strcmp(kind, kKinds[i]) == 0)
            code = i + 1;
    if (code == 0)
        return luaL_error(L, "graphics.dlss_crash_test: '%s' isn't crash, thread, cpp, fastfail or hang", kind);
    std::string why;
    const bool ok = graphics::dlss_crash_test(code, why);
    lua_pushboolean(L, ok ? 1 : 0);
    lua_pushstring(L, why.c_str());
    return 2;
}

// graphics.sun_balls(): the Debug view's 38 - each character's and effect's ball where the camera sees it, and the sun map that
// drew its shadow - as one flat list, five numbers each: x and y (-1..1, y up), the x and y radius, the map (0 the sharp one,
// 1 the middle one, 2 the far one, 3 none). Empty with the view off or no maps drawn (vanacore_gfx_sun_balls)
int graphics_sun_balls(lua_State* L)
{
    static float balls[4096 * 5]; // gfx_sun_ball_show.h's BALL_SHOW_MAX
    const int n = vanacore_gfx_sun_balls(balls, 4096);
    lua_createtable(L, n * 5, 0);
    for (int i = 0; i < n * 5; ++i) {
        lua_pushnumber(L, balls[i]);
        lua_rawseti(L, -2, i + 1);
    }
    return 1;
}
