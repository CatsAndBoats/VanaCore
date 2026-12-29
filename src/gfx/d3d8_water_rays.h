/* d3d8_water_rays.h: an include unit of d3d8_water.h (in its scope: g_water_set, g_scene, gfx_draw). What VanaCore's water mirrors,
 * ray traced (gfx_hlsl_water_rays.h): the pass's water drawn first into a target of its own, the mirror's size (water.mirror.scale of
 * the viewport), a ray a pixel, and that target then in stage 0 of the water's own draws. Rays at the size of the scene, in the
 * water's own pixel function, would be four times as many at the default half, each the floor's reflections' cost again.
 *   The mirror stays (d3d8_water_mirror.h): it has the characters and the game's own light, and costs no rays where it has the
 * picture. The rays are for what it hasn't: the sky off the screen, and the zone in every level of water but its one. Where the
 * back end has no tree and no sky map (gfx_water_rays_ready: Direct3D 11, Reflections' Method under Ray Tracing), nothing is drawn */
#pragma once

static struct
{
    GfxTex *tex, *depth; /* the target and its own depth, w by h */
    uint32_t w, h;
    int drawing; /* the water's draws go into it (water_tris_draw) */
    int ready;   /* it has this pass's water: bound by water_mirror_bind */
} g_wrays;

static void water_rays_free(void)
{
    gfx_tex_destroy(g_wrays.tex), gfx_tex_destroy(g_wrays.depth);
    memset(&g_wrays, 0, sizeof g_wrays);
}

/* The target for a viewport's size, cleared and bound, the draws from here on going into it till water_rays_end; 0: no rays */
static int water_rays_begin(const uint32_t vp[6])
{
    g_wrays.ready = 0;
    if (!gfx_water_rays_ready() || !(g_water_mirror > 0.0f) || !g_water_set.pass || g_water_set.view ||
        ride_sea_now()) /* (a ride's land is in no ray's world) */
        return 0;
    const float share = fminf(fmaxf(g_water_set.mirror_scale, 0.1f), 1.0f);
    const uint32_t w = (uint32_t)fmaxf((float)vp[2] * share, 64.0f), h = (uint32_t)fmaxf((float)vp[3] * share, 64.0f);
    if (!vp[2] || !vp[3] || w > 16384 || h > 16384)
        return 0;
    if (!g_wrays.tex || g_wrays.w != w || g_wrays.h != h)
    {
        water_rays_free();
        g_wrays.tex = gfx_tex_create(GFX_TEX_2D, 21 /* D3DFMT_A8R8G8B8 */, w, h, 1, GFX_USE_RT);
        g_wrays.depth = gfx_tex_create(GFX_TEX_2D, 75 /* D3DFMT_D24S8 */, w, h, 1, GFX_USE_DEPTH);
        if (!g_wrays.tex || !g_wrays.depth)
        {
            water_rays_free();
            return 0;
        }
        g_wrays.w = w, g_wrays.h = h;
    }
    const uint32_t whole[6] = { 0, 0, w, h, 0, 0x3F800000u /* 1.0f */ };
    gfx_set_targets(g_wrays.tex, 0, 0, g_wrays.depth);
    gfx_clear(0, NULL, 3 /* D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER */, 0, 1.0f, 0, whole);
    g_wrays.drawing = 1;
    return 1;
}

/* (the caller binds the scene's targets again) */
static void water_rays_end(void)
{
    g_wrays.drawing = 0, g_wrays.ready = 1;
}

/* One of the water's draws into the target: as it is, but for its pixel function (GFX_WATER_RAYS), over the whole target, opaque and
 * with the depth, so the nearest of two waters has the pixel. u.vp stays the scene's viewport, which the pixel function finds the
 * scene's depth by; texture matrix 1's bytes 0-2 are the reach (water.mirror.reach, 0 all of it) and the target's size */
static void water_rays_draw(const GfxDraw* from)
{
    if (from->fs.water < 2) /* (not over the scene's copies) */
        return;
    static GfxDraw d; /* (a GfxDraw is several kilobytes: not on the stack) */
    d = *from;
    d.fs.water = GFX_WATER_RAYS;
    d.vp[0] = d.vp[1] = 0, d.vp[2] = g_wrays.w, d.vp[3] = g_wrays.h;
    for (int i = 0; i < 6; ++i)
        if (i < 3 || i > 3) /* the mirror, the colour copy's sampler and the depth copy are all it reads */
            d.tex[i] = NULL, memset(&d.fs.st[i], 0, sizeof d.fs.st[i]);
    float* m = d.u.texm[1];
    m[0] = g_water_set.mirror_reach > 0.0f ? g_water_set.mirror_reach : 1000.0f, m[1] = (float)g_wrays.w, m[2] = (float)g_wrays.h;
    d.pipe.blend = 0, d.pipe.write_mask = 0xF;
    d.depth.zenable = 1, d.depth.zwrite = 1, d.depth.zfunc = 4; /* LESSEQUAL */
    d.depth.stencil = 0;
    d.game_water = 0;
    d.caster = 0, d.sought = 0, d.piece = 0, d.piece_draw = 0; /* (a late draw's: nothing for the sun's maps) */
    gfx_draw(&d);
}

/* ... and on a draw of the water's own, in stage 0 (water_mirror_bind) */
static void water_rays_bind(GfxDraw* d)
{
    d->tex[0] = g_wrays.tex;
    d->fs.st[0].tex = 1, d->fs.st[0].ncoord = 2;
    d->samp[0] = (GfxSampler){ 3, 3, 3, 1, 1, 0, 1, 0, 0, 0, { 0, 0 }, 0 }; /* CLAMP, POINT (read texel by texel) */
}
