/* d3d8_ride_sky.h: an include unit of d3d8.c. The sky of a zone whose scenery goes past a ride that stands still (the monorail's:
 * graphics_rides.h, g_ride_zone). Where the train turns or climbs it is the scenery that turns and tilts round it, and the sky
 * stayed as it was: the clouds, the sun and the shadows went round with the train (2026-12-29).
 *
 * How far it has turned is read off the scenery itself: every stretch of the land, its trees and its track come with the same
 * turn, while the train's other carriages, its wheels and a train going by have each their own and are small (RIDE_LAND_LEAST).
 * So the turn most of a frame's land's vertices have is the scenery's (ride_sky_note), and the next frame's sky takes it (the
 * sky is drawn before the land). The game draws an effect with no view, the camera's turn in its world matrix (d3d8_ride_view.h):
 * the turn is what's left with the camera's taken out (ride_world). Read off the matrix as it is, the sky turned with the camera
 * and as often as not lay under the ground (Josh, 2026-12-29).
 *
 * The parts of the game's sky (sky.c sky_part) are drawn turned: its dome, whose matrices True Sky takes for its own (sky_hook),
 * its sun, moon and stars, its clouds. The light that shines from the sun or the moon turns as well (d3d8_build.h light_turn), and
 * what follows it: the shadows, the god rays, the water's glint (d3d8_sky_turn). */
#pragma once

#define RIDE_TURNS 8           /* the turns counted at a time: the least of them gives way to a new one */
#define RIDE_TURN_SAME 3e-4f   /* two matrices this near are one turn (each stretch's is its effect's own curve) */
#define RIDE_LAND_LEAST 30.0f  /* yalms from its middle to its farthest: a draw of the land's (99% of its vertices); a carriage's are under 24 */

static struct
{
    uint32_t frame; /* g_scene.frame the counts are of */
    struct
    {
        float m[9];
        uint32_t verts;
    } turn[RIDE_TURNS];
} g_ride_sky;

/* a new frame: the turn the last one's scenery had, for this one's sky. A frame with no scenery in it (a load) says nothing */
static void ride_sky_settle(void)
{
    int most = 0;
    for (int i = 1; i < RIDE_TURNS; ++i)
        most = g_ride_sky.turn[i].verts > g_ride_sky.turn[most].verts ? i : most;
    if (g_ride_sky.turn[most].verts)
        d3d8_sky_turn_set(g_ride_sky.turn[most].m);
    memset(&g_ride_sky, 0, sizeof g_ride_sky);
    g_ride_sky.frame = g_scene.frame;
}

/* the game's camera this frame: the scene's, once one of the zone's own draws or a character has said (scene_view), else the view as
 * the game last set it; NULL none yet */
static const float* ride_camera(void)
{
    if (g_scene.view_rank >= 3)
        return g_scene.s.view;
    return g_ride_view[15] != 0.0f ? g_ride_view : NULL;
}

/* the view the world is drawn with, for the sky about to be drawn behind it (sky_flush): the draw's own, or the camera's where that
 * draw is an effect with none */
static const float* ride_flush_view(void)
{
    const float *V = g_dev.cur.xf[2], *C = g_ride_zone && view_none(V) ? ride_camera() : NULL;
    return C ? C : V;
}

/* W, a draw's world matrix with no view, into out as the world has it but for its place, which is from the camera: the turn of the
 * camera C taken out (its inverse is its transpose) */
static void ride_world(float out[16], const float* W, const float* C)
{
    float back[16];
    for (int i = 0; i < 16; ++i)
        back[i] = i > 11 || (i & 3) == 3 ? (i == 15 ? 1.0f : 0.0f) : C[(i & 3) * 4 + (i >> 2)];
    mat_mul(out, W, back);
}

/* a solid piece of the scenery, or of anything else an effect moves, W its world matrix: its turn counted, by its vertices */
static void ride_sky_note(const float* W, uint32_t nverts)
{
    float m[9];
    for (int r = 0; r < 3; ++r)
    {
        const float* w = W + 4 * r;
        if (!(fabsf(w[0] * w[0] + w[1] * w[1] + w[2] * w[2] - 1.0f) < 0.002f)) /* (one that is scaled is no stretch of land) */
            return;
        memcpy(m + 3 * r, w, 12);
    }
    int at = 0;
    for (int i = 0; i < RIDE_TURNS; ++i)
    {
        float off = 0.0f;
        for (int k = 0; k < 9; ++k)
            off = fmaxf(off, fabsf(g_ride_sky.turn[i].m[k] - m[k]));
        if (g_ride_sky.turn[i].verts && off < RIDE_TURN_SAME)
        {
            g_ride_sky.turn[i].verts += nverts;
            return;
        }
        at = g_ride_sky.turn[i].verts < g_ride_sky.turn[at].verts ? i : at;
    }
    memcpy(g_ride_sky.turn[at].m, m, sizeof m), g_ride_sky.turn[at].verts = nverts;
}

/* w turned with the ride's sky, into out (a matrix that places something round the camera); w itself while nothing is turned */
static const float* ride_sky_world(float out[16], const float* w)
{
    if (!d3d8_sky_turned())
        return w;
    memcpy(out, w, 64);
    for (int r = 0; r < 4; ++r)
        d3d8_sky_turn(out + 4 * r);
    return out;
}

/* a part of the sky drawn turned: the turn goes between the draw's world and the camera's, C (its turn alone counts). By way of the
 * world-view matrix the draw has by now, which may be another size than the game's (moon_adjust) */
static void ride_sky_turn(GfxDraw* d, const float* C, const float* P)
{
    static const float I[16] = { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1 };
    float turn[16], back[16], turned[16], k[16], wv[16];
    memcpy(turn, C, sizeof turn);
    turn[12] = turn[13] = turn[14] = 0.0f;
    ride_world(back, I, C);
    mat_mul(k, ride_sky_world(turned, back), turn);
    mat_mul(wv, d->u.wv, k);
    memcpy(d->u.wv, wv, sizeof wv);
    mat_mul(d->u.wvp, wv, P);
    normal_matrix(d->u.wvit, wv);
    view_depth(d->u.wvit, P);
}

/* draw_packet's, once a draw's vertices are known */
static void ride_sky(GfxDraw* d, uint32_t prim, uint32_t nverts)
{
    if (!g_ride_zone)
    {
        if (d3d8_sky_turned())
            d3d8_sky_turn_set(NULL);
        return;
    }
    if (g_ride_sky.frame != g_scene.frame)
        ride_sky_settle();
    const float *V = g_dev.cur.xf[2], *W = g_dev.cur.xf[24], *C = V;
    if (d->vs.rhw || d->vs.prog || V[12] != 0.0f || V[13] != 0.0f || V[14] != 0.0f)
        return;
    float world[16];
    if (view_none(V)) /* an effect: placed in the camera's space */
    {
        C = ride_camera();
        if (!C)
            return;
        packed_walls_note(W, C); /* (a tunnel's walls, for the camera: d3d8_packed.h) */
        ride_world(world, W, C), W = world;
    }
    if (d->depth.zwrite)
    {
        float at[3], r;
        if ((d->fs.fog || d->vs.fog_vertex) && (W[12] != 0.0f || W[13] != 0.0f || W[14] != 0.0f) &&
            (!d->pipe.blend || (d->pipe.src == 2 && d->pipe.dst == 1)) && /* ONE, ZERO: moving_scenery's solid pieces */
            effect_world(d, nverts, at, &r) && r >= RIDE_LAND_LEAST)
            ride_sky_note(W, nverts);
    }
    else if (d3d8_sky_turned() && (g_sundisc_busy || (ride_piece(d, &g_dev.cur) != 2 && sky_part(d, prim, nverts, V, W))))
        ride_sky_turn(d, C, g_dev.cur.xf[3]);
}
