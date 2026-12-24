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

// graphics.draw_rings(range): the draw distance's rings and the zone's pieces from above, `range` yalms each way from the
// camera, looked at again about 7 times a second while it's called - { own, world, objects, farthest, x, y, squares, map,
// zone = {drawn, left out, outside}, props = {...} }; map is squares * squares bytes, north up, each a distance::RingView::Piece.
// nil with no zone drawn in the last second
int graphics_draw_rings(lua_State* L)
{
    const auto* view = distance::ring_view(static_cast<float>(luaL_checknumber(L, 1)));
    if (view == nullptr)
        return 0;
    lua_newtable(L);
    set_number(L, "own", view->own);
    set_number(L, "world", view->world);
    set_number(L, "objects", view->objects);
    set_number(L, "farthest", view->farthest);
    set_number(L, "x", view->eye[0]);
    set_number(L, "y", view->eye[2]); // (as vana.game.entity has them: y north, z the height)
    set_number(L, "squares", distance::RingView::kSquares);
    lua_pushlstring(L, view->map, sizeof view->map);
    lua_setfield(L, -2, "map");
    for (int kind = 0; kind < 2; ++kind) {
        lua_createtable(L, 3, 0);
        for (int i = 0; i < 3; ++i) {
            lua_pushinteger(L, view->count[kind][i]);
            lua_rawseti(L, -2, i + 1);
        }
        lua_setfield(L, -2, kind == 0 ? "zone" : "props");
    }
    return 1;
}

// The Debug window's, on vana.graphics
void add_debug(lua_State* L)
{
    set_function(L, "dlss_crash_test", &graphics_dlss_crash_test);
    set_function(L, "sun_balls", &graphics_sun_balls);
    set_function(L, "draw_rings", &graphics_draw_rings);
}
