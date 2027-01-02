/* d3d8_water_snow.h: an include unit of d3d8_water.h (in its scope: water_frames, water_extent, g_water_as_is). What is water to the
 * settling snow, which lies on none of it nor on what is seen through it: the pixels of these draws are marked in the stencil
 * (gfx_d3d12_cmask.h stencil_mark). A river or a pond that is only painted on the zone's ground is no draw of its own: the zone's
 * roofs have those (d3d8_roofs.h, core/shelter.cpp). */
#pragma once

/* Whether a draw is the game's water to the snow: one of its water models (water_model's answer, d->water), or a see-through sheet that
 * is water by its name to the settling snow alone (Obj.water 2; core/water.cpp kWetNames): as level as a sheet of the ground's water
 * is (d3d8_water.h bake_build), and at least 4 yalms each way - not a splash, a glitter or a ripple, whose squares would clear the snow
 * behind them. (A tenth of its width up and down wasn't level enough: Lufaise Meadows' ponds are ground, pieces called ike_md_fl, and
 * those blended over their rims, two to three yalms high in 40, were bare of snow to their square edges, issue 114.) Asked only while
 * the snow lies (g_water_snow, snowfall_pass) */
static int g_water_snow;

/* A see-through piece that follows dry ground: not dead level, and every corner looked at on a floor that isn't water's. East
 * Sarutabaruta's sandy paths by its western lake are that, pieces 8 yalms square of the model lake_5_m (Yhoator Jungle's lake01 has
 * such ones too): water by their name, and bare of snow to their square edges. A water's sheet lies level, over its bed */
#define WET_LEVEL 0.05f
#define WET_GROUND 0.15f
#define WET_CORNERS 16u
static int water_on_ground(const GfxDraw* d, uint32_t nverts, const float* W, float rise)
{
    const GfxElem* e = &d->vs.el[GFX_R_POSITION];
    const uint32_t step = nverts > WET_CORNERS ? nverts / WET_CORNERS : 1;
    if (rise <= WET_LEVEL)
        return 0;
    for (uint32_t i = 0; i < nverts; i += step)
    {
        float v[3], p[3], dy;
        memcpy(v, (const uint8_t*)d->cpu[e->stream] + (size_t)i * g_dev.cur.stride[e->stream] + d->u.offset[GFX_R_POSITION], 12);
        for (int j = 0; j < 3; ++j)
            p[j] = v[0] * W[j] + v[1] * W[4 + j] + v[2] * W[8 + j] + W[12 + j];
        const int t = grass_floor_near(p, WET_GROUND, &dy);
        if (t < 0 || t == 8 || t == 9)
            return 0;
    }
    return 1;
}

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
    return dx >= 4.0f && dz >= 4.0f && hi[1] - lo[1] <= fmaxf(0.5f, 0.03f * fmaxf(dx, dz)) &&
           !water_on_ground(d, nverts, W, hi[1] - lo[1]);
}

/* Whether a draw is water for the settling snow, which lies on none (GfxDraw game_water): the game's, as it was told already, or
 * one made VanaCore's, in its place or kept for its pass (kept: water_draw's answer). 2: what's drawn over it (water_river) */
static uint8_t water_marked(const GfxDraw* d, int kept)
{
    return d->game_water == 2 ? 2 : (uint8_t)(d->game_water || d->fs.water || (kept == 2 && !g_water_as_is));
}
