/* VanaCore's glow round avatars and trusts in Direct3D 11 (gfx_d3d12.c's): gfx_glow, and gfx_glow_over_grass, which lays the frame's
 * glows again over VanaCore's grass. gfx_d3d11.c includes this after fx_draw, fx_pass and fx_tex, before gfx_scene_world_depth.
 * It is no file of its own. */
#pragma once

#include "gfx_glow_added.h" /* glow_added_level: the added light's blur */

/* VanaCore's glow just blurred (glow[1], w x h; its uniforms u) into the frame's layer of them too, premultiplied (glow2.w) over
 * what's there (cleared at the frame's first), for the grass drawn over them once the world is done: the glow is laid partway
 * through it (gfx_glow_over_grass). away: how far off the body starts and its middle is, into a second layer beside it (NULL: not
 * known) */
static void glow_keep(uint32_t w, uint32_t h, FxU* u, const float* away)
{
    if (!g_fx.ps[FX_GLOWG])
        return;
    if (g_fx.glow_kept.w != w || g_fx.glow_kept.h != h)
        g_fx.glow_kept_serial = 0;
    if (!fx_tex(&g_fx.glow_kept, DXGI_FORMAT_R16G16B16A16_FLOAT, w, h) || !fx_tex(&g_fx.glow_far, DXGI_FORMAT_R16G16B16A16_FLOAT, w, h))
        return;
    const float none[4] = { 0, 0, 0, 0 }, vp[4] = { 0, 0, (float)w, (float)h };
    if (g_fx.glow_kept_serial != g_serial)
        ID3D11DeviceContext_ClearRenderTargetView(g_ctx, g_fx.glow_kept.rtv, none),
            ID3D11DeviceContext_ClearRenderTargetView(g_ctx, g_fx.glow_far.rtv, none);
    u->glow2[3] = 1.0f, g_fx_blend = 2;
    fx_draw(g_fx.glow_kept.rtv, g_fx.ps[FX_GLOWC], vp, u, &g_fx.glow[1].srv, 1, 0, 0);
    FxU far_u = *u; /* the second layer's: the distances in place of the colour, at the glow's own alpha (fx_glowc) */
    far_u.glow[0] = away ? away[0] : 0.0f, far_u.glow[1] = away ? away[1] : 0.0f, far_u.glow2[2] = 1.0f;
    fx_draw(g_fx.glow_far.rtv, g_fx.ps[FX_GLOWC], vp, &far_u, &g_fx.glow[1].srv, 1, 0, 0);
    u->glow2[3] = 0.0f, g_fx_blend = 0;
    g_fx.glow_kept_serial = g_serial;
}

/* VanaCore's glow: gfx_d3d12.c's, the blur's chain made by GenerateMips */
void gfx_glow(GfxTex* src, const float tint[4], const float* away)
{
    if (!g_dev || !src || !g_rt || src->type != GFX_TEX_2D || !src->srv_mips || src->mips < 3 || !fx_ready() ||
        !g_fx.ps[FX_GLOWB] || !g_fx.ps[FX_GLOWC])
    {
        static int said; /* why the glow is missing, once */
        if (src && src->type == GFX_TEX_2D && (!src->srv_mips || src->mips < 3) && !said)
            said = 1, fprintf(stderr, "[recomp] gfx: the trusts' and avatars' glow (glow=custom) isn't drawn: the picture it's "
                "made from (%ux%u) has no mip chain\n", src->w, src->h);
        return;
    }
    const int added = tint[3] < 0.0f; /* light added, each in its own colour (gfx.h), its blur in textures of its own */
    const float size = added ? tint[0] : 1.0f; /* the added light's reach */
    if (!src->scene) /* its chain, from the picture as it is now */
    {
        ID3D11DeviceContext_GenerateMips(g_ctx, src->srv_mips);
        src->scene = g_serial;
    }
    /* glow.size widens the blur's step; past the quality's limit it's halved a level down the chain instead, and higher
     * qualities blur again (gfx_d3d12.c's) */
    static const float STEP_LIMIT[4] = { 2.5f, 1.5f, 1.0f, 0.75f };
    const int q = (int)fminf(fmaxf(g_fxs.glow_quality + 0.5f, 0.0f), 3.0f);
    float step = 1.5f * fminf(fmaxf(g_fxs.glow_size, 0.1f), 4.0f);
    uint32_t lv = 2;
    while (step > STEP_LIMIT[q] && lv < 6 && lv + 1 < (uint32_t)src->mips)
        lv++, step *= 0.5f;
    GlowAdded way = { lv, q == 0 ? 1 : q, { step, step, step, step } };
    if (added)
        way = glow_added_blur(src->h, (uint32_t)src->mips, q, size, (int)tint[1]), lv = way.level;
    FxTex* const blur = g_fx.glow + (added ? glow_added_pair(lv) : 0);
    const uint32_t w = (src->w >> lv) ? (src->w >> lv) : 1, h = (src->h >> lv) ? (src->h >> lv) : 1;
    const DXGI_FORMAT RGBA = DXGI_FORMAT_R16G16B16A16_FLOAT;
    if (!fx_tex(&blur[0], RGBA, w, h) || !fx_tex(&blur[1], RGBA, w, h))
        return;
    FxU u;
    memset(&u, 0, sizeof u);
    memcpy(u.glow, tint, sizeof u.glow);
    u.glow[3] = added ? -tint[3] * size : tint[3] * fmaxf(g_fxs.glow_strength, 0.0f);
    u.glow2[0] = (float)lv, u.glow2[1] = way.step[0], u.glow2[2] = added ? 0.0f : 1.0f; /* (the added light's alpha is where its weapon is) */
    fx_pass(&blur[0], FX_GLOWB, &u, &src->srv_mips, 1, 1, 0);
    u.glow2[0] = 0.0f, u.glow2[2] = 0.0f;
    fx_pass(&blur[1], FX_GLOWB, &u, &blur[0].srv, 1, 0, 1);
    for (int again = 1; again < way.rounds; ++again)
    {
        u.glow2[1] = way.step[again];
        fx_pass(&blur[0], FX_GLOWB, &u, &blur[1].srv, 1, 1, 0);
        fx_pass(&blur[1], FX_GLOWB, &u, &blur[0].srv, 1, 0, 1);
    }
    if (added)
        u.glow2[3] = -1.0f; /* (fx_glowc) */
    else
        glow_keep(w, h, &u, away);
    uint32_t tw, th;
    level_size(g_rt, g_rt_level, &tw, &th);
    float vp[4] = { 0, 0, (float)tw, (float)th };
    g_fx_blend = added ? 2 : 1;
    ID3D11ShaderResourceView* in[2] = { blur[1].srv, src->srv_mips };
    fx_draw((ID3D11RenderTargetView*)target_view(g_rt, g_rt_face, g_rt_level), g_fx.ps[FX_GLOWC], vp, &u, in, added ? 2 : 1, 0, 0);
    g_fx_blend = 0;
}

/* gfx.h: the glow again over the grass drawn over it (gfx_d3d12.c's): the frame's glows (glow_kept) where the grass covers the scene,
 * its depth not the depth before it (gfx_scene_world_depth) */
void gfx_glow_over_grass(GfxTex* color, GfxTex* depth, const float* lens)
{
    if (!g_dev || !color || !depth || g_fx.glow_kept_serial != g_serial || g_fx.wdepth_glow != depth || g_fx.wdepth_serial != g_serial ||
        !g_fx.wdepth || !g_fx.wdepth->srv || !depth->srv || !g_fx.glow_kept.srv || !g_fx.glow_far.srv || color->type != GFX_TEX_2D || !fx_ready() ||
        !g_fx.ps[FX_GLOWG])
        return;
    ID3D11ShaderResourceView* in[4] = { g_fx.glow_kept.srv, depth->srv, g_fx.wdepth->srv, g_fx.glow_far.srv };
    static FxU u; /* (it reads u.glow alone) */
    for (int k = 0; k < 4; ++k)
        u.glow[k] = lens ? lens[k] : 0.0f;
    const float vp[4] = { 0, 0, (float)color->w, (float)color->h };
    g_fx_blend = 2;
    fx_draw((ID3D11RenderTargetView*)target_view(color, 0, 0), g_fx.ps[FX_GLOWG], vp, &u, in, 4, 0, 0);
    g_fx_blend = 0;
}
