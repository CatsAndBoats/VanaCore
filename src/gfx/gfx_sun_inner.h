/* What a map leaves out of its moving casters (characters, effects: each a ball, caster_ball in gfx_sun_ball.h): gfx_d3d12.c
 * includes this just before live_left_out, which asks it, after beyond_map and SunCascade. It is no file of its own.
 *
 * Two things, both by the ball's centre in the map and its radius:
 * - past the map's sides: its shadow falls along the light, where the map's x and y don't change, so a ball whose square on the
 *   map lies past them can't reach it. The zone's casters are culled by their first vertex (beyond_map, sun_cull: off by
 *   default, a building's first vertex past the line culled it whole); a ball has no such flaw.
 * - covered by the map inside it (g_sun_inner): fx_ao looks in the sharp map where a pixel lies inside its square (smapn3, from
 *   its fading edge's start in), in the middle one past that, in the far one past the middle one's (sun_cascades), so a mover
 *   whose square and shadow lie inside the inner map's square, where that map alone is looked in, is never looked for in this
 *   one. The far map drew the whole crowd round the player again, though nothing looked at it there.
 * The shadow reaches along the light from the ball as far as the ground under it: its height over the ground, at most the
 * ball's width, over the light's sine (the dusk clamp's 17 degrees at least), and SUN_INNER_DROP more for a step or a ledge
 * under it. A mover whose shadow could fall past the inner map's far end stays in this one. */
#pragma once

#define SUN_INNER_DROP 12.0f

/* the map inside the one being drawn (sun_map sets it for the middle map's and the far one's moving casters; k NULL: none):
 * its cascade (as drawn: its still layer's), its square this frame (sun_square's: the centre in its -1..1, the half-width), where
 * its fading edge starts (sun_look's: the sharp map's u.smapm2.z, else 0.8), and 1 over the light's sine */
static struct
{
    const SunCascade* k;
    float sq[3], start, rise;
} g_sun_inner;

static void sun_inner_set(const SunCascade* k, const float* sq, float start, const float* L)
{
    g_sun_inner.k = k;
    if (!k)
        return;
    memcpy(g_sun_inner.sq, sq, sizeof g_sun_inner.sq);
    g_sun_inner.start = start > 0.0f ? start : 0.8f;
    g_sun_inner.rise = 1.0f / fmaxf(L[1], 0.29f);
}

/* at in map k: x, y its -1..1, z world units from its sunward end */
static void ball_in_map(const SunCascade* k, const float at[3], float m[3])
{
    for (int j = 0; j < 3; ++j)
        m[j] = at[0] * k->S[j] + at[1] * k->S[4 + j] + at[2] * k->S[8 + j] + k->S[12 + j];
    m[2] *= k->range;
}

/* the ball (at, r) is looked for only in the inner map: its square and its shadow's inside where that map alone is looked in */
static int ball_covered(const float at[3], float r)
{
    const SunCascade* k = g_sun_inner.k;
    if (!k || !(k->across > 0.0f))
        return 0;
    float m[3];
    ball_in_map(k, at, m);
    const float run = 2.0f * r * g_sun_inner.rise + SUN_INNER_DROP; /* how far along the light its shadow may fall */
    const float pen = 1.0f + fmaxf(g_fxs.sun_soft, 0.0f) * run;   /* ... and its soft edge's width there */
    const float half = 0.5f * k->across * g_sun_inner.sq[2];       /* the square's half-width, world units */
    const float es = fmaxf(fabsf(m[0] - g_sun_inner.sq[0]), fabsf(m[1] - g_sun_inner.sq[1])) / g_sun_inner.sq[2];
    return es + (r + pen) / half <= g_sun_inner.start && m[2] - r >= 0.0f && m[2] + r + run < k->range;
}

/* a moving caster (with its ball) left out of map k: past its sides, or covered by the map inside it; counted */
static int ball_left_out(const Caster* c, const SunCascade* k, const float* clip_world)
{
    float at[3];
    if ((sun_gate() & SG_CULL) || !ball_at(c, clip_world, at))
        return 0;
    if (k->across > 0.0f) /* (0: the characters' own map, through the camera, which the game culls) */
    {
        float m[3];
        ball_in_map(k, at, m);
        const float edge = 1.0f + 2.0f * c->ball_r / k->across;
        if (fabsf(m[0]) > edge || fabsf(m[1]) > edge)
        {
            g_sst.movers_out++;
            return 1;
        }
    }
    if (ball_covered(at, c->ball_r))
    {
        g_sst.movers_in++;
        return 1;
    }
    return 0;
}
