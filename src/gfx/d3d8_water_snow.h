/* d3d8_water_snow.h: an include unit of d3d8_water.h (in its scope: water_frames, water_extent, g_water_as_is). What is water to the
 * settling snow, which lies on none of it nor on what is seen through it: the pixels of these draws are marked in the stencil
 * (gfx_d3d12_cmask.h stencil_mark). A river or a pond that is only painted on the zone's ground is no draw of its own: the zone's
 * roofs have those (d3d8_roofs.h, core/shelter.cpp). */
#pragma once

/* Whether a draw is the game's water to the snow: one of its water models (water_model's answer, d->water), or a see-through sheet that
 * is water by its name to the settling snow alone (Obj.water 2; core/water.cpp kWetNames): level
 * or near it, and at least 4 yalms each way - not a splash, a glitter or a ripple, whose squares would clear the snow behind them.
 * Asked only while the snow lies (g_water_snow, snowfall_pass) */
static int g_water_snow;
static int water_named(const GfxDraw* d, uint32_t nverts, uint32_t up_data)
{
    const GfxElem* e = &d->vs.el[GFX_R_POSITION];
    if (d->water)
        return 1;
    if (!g_water_snow || up_data || d->vs.rhw || !d->pipe.blend || !d->depth.zenable || !e->used || e->stream >= GFX_NSTREAMS)
        return 0;
    const Obj* vb = obj(g_dev.cur.stream[e->stream]);
    float W[16], lo[3], hi[3];
    if (!vb || vb->kind != O_VB || vb->water != 2)
        return 0;
    water_frames(W);
    if (g_water_folded < 0 || !water_extent(d, nverts, W, lo, hi))
        return 0;
    const float dx = hi[0] - lo[0], dz = hi[2] - lo[2];
    return dx >= 4.0f && dz >= 4.0f && hi[1] - lo[1] <= fmaxf(0.5f, 0.1f * fmaxf(dx, dz));
}

/* Whether a draw is water for the settling snow, which lies on none (GfxDraw game_water): the game's, as it was told already, or
 * one made VanaCore's, in its place or kept for its pass (kept: water_draw's answer). 2: what's drawn over it (water_river) */
static uint8_t water_marked(const GfxDraw* d, int kept)
{
    return d->game_water == 2 ? 2 : (uint8_t)(d->game_water || d->fs.water || (kept == 2 && !g_water_as_is));
}
