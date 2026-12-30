/* VanaCore's sky and the world's draws (an include unit of d3d8.c): the game's dome taken as it's drawn, and the
 * sky drawn before the world's first draw after it (sky.c) */

#ifdef VANACORE
#include "d3d8_ride_sky.h" /* ride_sky, ride_sky_world: the sky turned with a ride */

/* VanaCore's sky in place of the game's dome (sky.c): a 3D draw scene_note counted into the world's scene (its count was `was`,
 * its target rt_was, before), with its place among them, and whether it's drawn round the camera (view and world matrices with
 * no translation). 1: one of the dome's strips, skipped; 2: the sky to be drawn before it (sky_flush); 0 nothing */
static int sky_hook(const GfxDraw* d, uint32_t prim, uint32_t nverts, uint32_t was, const GfxTex* rt_was)
{
    const float *V = g_dev.cur.xf[2], *W = g_dev.cur.xf[24];
    /* the game's clouds, over the sky's pictures. Not a ride's trees: a stretch of them is as wide and as flat as a cloud layer, all
     * of it over its middle, and was taken for one - bare trunks, and trees one saw the sky through (2026-12-30) */
    if (ride_piece(d, &g_dev.cur) != 2 && sky_hides(d, nverts, V, W))
        return 1;
    if (g_scene.done || !(g_scene.draws == was + 1 || (g_scene.draws == 1 && g_scene.rt != rt_was)))
        return 0;
    const int round = V[12] == 0.0f && V[13] == 0.0f && V[14] == 0.0f && W[12] == 0.0f && W[13] == 0.0f && W[14] == 0.0f;
    float turned[16]; /* (a ride's sky: the draw's own matrices are turned already, d3d8_ride_sky.h) */
    const SkyCamera cam = { ride_sky_world(turned, W), V, g_dev.cur.xf[3] };
    return sky_scene_draw(d, prim, nverts, g_scene.draws, round, &cam);
}

/* water_keep, and where it keeps the draw for later (VanaCore's water, drawn at the scene's end) the sky drawn now if it's due
 * before it. With the sea the only thing after the dome, nothing else would have it drawn */
static int water_keep_sky(GfxDraw* d, uint32_t prim, uint32_t count, int kind, uint32_t nverts, uint32_t was, const GfxTex* rt_was)
{
    ride_sea_lay(d); /* (a ride's sea goes under its trees and glass: d3d8_water_ride.h) */
    if (!water_keep(d, prim, count, kind))
        return 0;
    if (sky_hook(d, prim, nverts, was, rt_was) == 2)
        apply_targets(), sky_flush(ride_flush_view());
    return 1;
}
#else
#define ride_sky(d, prim, nverts) ((void)0)
#define ride_flush_view() (g_dev.cur.xf[2])
#define water_keep_sky(d, prim, count, kind, nverts, was, rt_was) water_keep(d, prim, count, kind)
#endif
