/* VanaCore's sky and the world's draws (an include unit of d3d8.c): the game's dome taken as it's drawn, and the
 * sky drawn before the world's first draw after it (sky.c) */

#ifdef VANACORE
/* VanaCore's sky in place of the game's dome (sky.c): a 3D draw scene_note counted into the world's scene (its count was `was`,
 * its target rt_was, before), with its place among them, and whether it's drawn round the camera (view and world matrices with
 * no translation). 1: one of the dome's strips, skipped; 2: the sky to be drawn before it (sky_flush); 0 nothing */
static int sky_hook(const GfxDraw* d, uint32_t prim, uint32_t nverts, uint32_t was, const GfxTex* rt_was)
{
    const float *V = g_dev.cur.xf[2], *W = g_dev.cur.xf[24];
    if (sky_hides(d, nverts, V, W)) /* the game's clouds, over the sky's pictures */
        return 1;
    if (g_scene.done || !(g_scene.draws == was + 1 || (g_scene.draws == 1 && g_scene.rt != rt_was)))
        return 0;
    const int round = V[12] == 0.0f && V[13] == 0.0f && V[14] == 0.0f && W[12] == 0.0f && W[13] == 0.0f && W[14] == 0.0f;
    const SkyCamera cam = { W, V, g_dev.cur.xf[3] };
    return sky_scene_draw(d, prim, nverts, g_scene.draws, round, &cam);
}

/* water_keep, and where it keeps the draw for later (VanaCore's water, drawn at the scene's end) the sky drawn now if it's due
 * before it. With the sea the only thing after the dome, nothing else would have it drawn */
static int water_keep_sky(GfxDraw* d, uint32_t prim, uint32_t count, int kind, uint32_t nverts, uint32_t was, const GfxTex* rt_was)
{
    if (!water_keep(d, prim, count, kind))
        return 0;
    if (sky_hook(d, prim, nverts, was, rt_was) == 2)
        apply_targets(), sky_flush(g_dev.cur.xf[2]);
    return 1;
}
#else
#define water_keep_sky(d, prim, count, kind, nverts, was, rt_was) water_keep(d, prim, count, kind)
#endif
