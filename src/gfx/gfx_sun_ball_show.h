/* The Debug view's 38, Characters in the sun maps: each moving caster's ball (gfx_sun_ball.h) where the camera sees it, and the
 * map that drew its shadow - the sharp one, the middle one, the far one, or none (left out of all: past their sides, or nothing
 * drew them). The /vana Lua draws them over the picture (debug.lua, vana.graphics.sun_balls). gfx_d3d12.c and gfx_d3d11.c include
 * this after gfx_sun_ball.h. It is no file of its own.
 *
 * Each frame's casters are recorded with ball_map BALL_NONE; a map that draws one (sun_draw) sets its own number there when
 * it's inner to the one there (ball_drawn: the sharp map is drawn first, so the lowest number is the innermost map that drew it).
 * g_ball_which names the map being drawn: BALL_NONE outside the moving casters' maps (the characters' own map, the layers).
 * Nothing is kept unless the view is picked. */
#pragma once

enum { BALL_SHARP, BALL_MIDDLE, BALL_FAR, BALL_NONE };
#define BALL_SHOW_MAX 4096 /* (a crowd's parts: some 2,400 at Lower Jeuno's home point) */

static int g_ball_which = BALL_NONE;

/* what the Lua reads: each ball's centre and radii on the screen (-1..1, y up) and its map; written by the render thread */
static struct
{
    SRWLOCK lock;
    float b[BALL_SHOW_MAX][5];
    int n;
    ULONGLONG at; /* (GetTickCount64 when taken: none read past a quarter second, a frame with no sun maps) */
} g_ball_show = { SRWLOCK_INIT };

static int ball_show_on(void)
{
    return (int)g_fxs.debug == 38;
}

/* a caster drawn into the map g_ball_which names */
static void ball_drawn(Caster* c)
{
    if (c->has_ball && g_ball_which < (int)c->ball_map)
        c->ball_map = (uint8_t)g_ball_which;
}

/* this frame's balls kept for the Lua (n casters; invP the camera's inverse projection: its x and y scale) */
static void ball_show_take(const Caster* cs, uint32_t n, const float* invP)
{
    if (!ball_show_on())
        return;
    const float sx = fabsf(invP[0]), sy = fabsf(invP[5]);
    AcquireSRWLockExclusive(&g_ball_show.lock);
    int k = 0;
    for (uint32_t i = 0; i < n && k < BALL_SHOW_MAX; ++i)
    {
        const Caster* c = &cs[i];
        const float w = c->ball[3];
        if (!c->has_ball || !(w > 0.05f) || !(sx > 1e-6f) || !(sy > 1e-6f))
            continue;
        float* b = g_ball_show.b[k];
        b[0] = c->ball[0] / w, b[1] = c->ball[1] / w;
        b[2] = c->ball_r / (sx * w), b[3] = c->ball_r / (sy * w);
        b[4] = (float)c->ball_map;
        k += gfx_finite(b[0]) && gfx_finite(b[1]) && gfx_finite(b[2]) && gfx_finite(b[3]);
    }
    g_ball_show.n = k, g_ball_show.at = GetTickCount64();
    ReleaseSRWLockExclusive(&g_ball_show.lock);
}

/* the balls kept, five floats each (x, y, x radius, y radius, map), at most max; how many */
static int ball_show_read(float* out, int max)
{
    AcquireSRWLockShared(&g_ball_show.lock);
    const int n = GetTickCount64() - g_ball_show.at > 250u ? 0 : g_ball_show.n < max ? g_ball_show.n : max;
    if (n > 0)
        memcpy(out, g_ball_show.b, (size_t)n * sizeof g_ball_show.b[0]);
    ReleaseSRWLockShared(&g_ball_show.lock);
    return n > 0 ? n : 0;
}
