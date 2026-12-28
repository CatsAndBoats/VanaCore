/* gfx_d3d12_glow.h: an include unit of gfx_d3d12.c (in its scope: g_fx, g_fxs, g_dev, g_serial, fx_draw), as gfx_d3d11_glow.h is
 * Direct3D 11's. VanaCore's glow round avatars and trusts (gfx_glow), and again over the grass (gfx_glow_over_grass) */
#pragma once

#include "gfx_glow_added.h" /* glow_added_level: the added light's blur */

/* VanaCore's glow ([graphics] glow=custom: d3d8.c glow_draw, in place of the game's): the character's picture
 * src, drawn alone by the game, blurred at a quarter of its size (its chain's level 2: a 9-tap gaussian across,
 * then down, its colour premultiplied) and laid over the target being drawn in the tint - one blended pass, where
 * the game laid its 256x256 copy down seven times */
static uint32_t g_glow_calls; /* the glow laid this frame (gfx_glow), for the toggle finder */
static float g_glow_alpha;

/* VanaCore's glow just blurred (glow[1], w x h; its uniforms u) into the frame's layer of them too (cleared at the frame's first),
 * for the grass drawn over them once the world is done: the glow is laid partway through it (gfx_glow_over_grass). away: how far off
 * the body starts and its middle is, into a second layer beside it (NULL: not known) */
static void glow_keep(uint32_t w, uint32_t h, const FxU* u, const float* away)
{
    const DXGI_FORMAT RGBA = DXGI_FORMAT_R16G16B16A16_FLOAT;
    if (!g_fx.glow_keep)
        return;
    if (g_fx.glow_kept.w != w || g_fx.glow_kept.h != h)
        g_fx.glow_kept_serial = 0;
    if (!fx_tex(&g_fx.glow_kept, RGBA, w, h) || !fx_tex(&g_fx.glow_far, RGBA, w, h))
        return;
    const float none[4] = { 0, 0, 0, 0 }, vp[4] = { 0, 0, (float)w, (float)h };
    FxU far_u = *u; /* the second layer's: the distances in place of the colour, at the glow's own alpha (fx_glowc) */
    far_u.glow[0] = away ? away[0] : 0.0f, far_u.glow[1] = away ? away[1] : 0.0f, far_u.glow2[2] = 1.0f;
    for (int k = 0; k < 2; ++k)
    {
        FxTex* to = k ? &g_fx.glow_far : &g_fx.glow_kept;
        fx_state(to, D3D12_RESOURCE_STATE_RENDER_TARGET);
        if (g_fx.glow_kept_serial != g_serial)
            ID3D12GraphicsCommandList_ClearRenderTargetView(list(), heap_cpu(&g_rtv, to->rtv), none, 0, NULL);
        fx_draw(heap_cpu(&g_rtv, to->rtv), w, h, g_fx.glow_keep, vp, k ? &far_u : u, &g_fx.glow[1].srv, 1, 0, 0);
        fx_state(to, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
    }
    g_fx.glow_kept_serial = g_serial;
}

void gfx_glow(GfxTex* src, const float tint[4], const float* away)
{
    BATCH_SETTLE();
    if (!g_dev || !src || !g_rt || src->type != GFX_TEX_2D || src->srv_mips < 0 || src->mips < 3 || !fx_ready())
    {
        static int said; /* why the glow is missing, once: it went quiet with DLSS on */
        if (src && src->type == GFX_TEX_2D && (src->srv_mips < 0 || src->mips < 3) && !said)
            said = 1, fprintf(stderr, "[recomp] gfx: the trusts' and avatars' glow (glow=custom) isn't drawn: the picture it's "
                "made from (%ux%u) has no mip chain\n", src->w, src->h);
        return;
    }
    int fmt = fx_by_fmt(g_rt->dxfmt);
    ID3D12PipelineState* mp = fx_mip_pso(src->dxfmt);
    const int added = tint[3] < 0.0f; /* light added, each in its own colour (gfx.h), its blur in textures of its own */
    const float size = added ? tint[0] : 1.0f; /* the added light's reach */
    if (fmt < 0 || !g_fx.by_fmt[fmt].glow || !g_fx.by_fmt[fmt].glowa || !mp)
        return;
    const int part_was = gpu_part_cur();
    gpu_part(GP_GLOW);
    g_glow_calls++, g_glow_alpha = tint[3];
    if (!src->scene) /* its chain, from the picture as it is now */
    {
        fx_mips(src, mp);
        src->scene = g_serial;
    }
    /* glow.size widens the blur's step; a step past the quality's limit (its taps then show as separate copies) is
     * halved instead, one level further down the chain, whose texels are already averaged; higher qualities also
     * blur again (glow.quality 0-3: step limit 2.5, 1.5, 1 and 0.75 texels, 1, 1, 2 and 3 rounds) */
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
    {
        gpu_part(part_was);
        return;
    }
    FxU u;
    memset(&u, 0, sizeof u);
    memcpy(u.glow, tint, sizeof u.glow);
    u.glow[3] = added ? -tint[3] * size : tint[3] * fmaxf(g_fxs.glow_strength, 0.0f);
    u.glow2[0] = (float)lv, u.glow2[1] = way.step[0], u.glow2[2] = added ? 0.0f : 1.0f; /* (the added light's alpha is where its weapon is) */
    fx_pass(&blur[0], FX_GLOWB, &u, &src->srv_mips, 1, 1, 0);
    u.glow2[0] = 0.0f, u.glow2[2] = 0.0f;
    fx_pass(&blur[1], FX_GLOWB, &u, &blur[0].srv, 1, 0, 1);
    for (int again = 1; again < way.rounds; ++again) /* more rounds: smoother, over its own result */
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
    tex_state(g_rt, D3D12_RESOURCE_STATE_RENDER_TARGET);
    float vp[4] = { 0, 0, (float)tw, (float)th };
    const int32_t in[2] = { blur[1].srv, src->srv_mips };
    fx_draw(target_view(g_rt, g_rt_face, g_rt_level), tw, th, added ? g_fx.by_fmt[fmt].glowa : g_fx.by_fmt[fmt].glow, vp, &u, in, added ? 2 : 1, 0, 0);
    gpu_part(part_was);
}

/* gfx.h: VanaCore's glow round avatars and trusts, laid partway through the world as the game lays its own (gfx_glow), again over the
 * grass drawn over it once the world was done: the frame's glows (glow_kept) where the grass covers the scene, its depth not the depth
 * before it (gfx_scene_world_depth). The tufts in front of Carbuncle ate its glow (2026-11-04); on the ones well in front of what
 * glows it isn't laid (fx_glowg) */
void gfx_glow_over_grass(GfxTex* color, GfxTex* depth, const float* lens)
{
    BATCH_SETTLE();
    if (!g_dev || !color || !depth || g_fx.glow_kept_serial != g_serial || g_fx.wdepth_glow != depth || g_fx.wdepth_serial != g_serial ||
        !g_fx.wdepth || g_fx.wdepth->srv < 0 || depth->srv < 0 || color->type != GFX_TEX_2D || !fx_ready())
        return;
    const int fmt = fx_by_fmt(color->dxfmt);
    if (fmt < 0 || !g_fx.by_fmt[fmt].glowg)
        return;
    const int part_was = gpu_part_cur();
    gpu_part(GP_GLOW);
    tex_state(depth, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
    tex_state(g_fx.wdepth, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
    tex_state(color, D3D12_RESOURCE_STATE_RENDER_TARGET);
    static FxU u; /* (it reads u.glow alone) */
    for (int k = 0; k < 4; ++k)
        u.glow[k] = lens ? lens[k] : 0.0f;
    const int32_t in[4] = { g_fx.glow_kept.srv, depth->srv, g_fx.wdepth->srv, g_fx.glow_far.srv };
    const float vp[4] = { 0, 0, (float)color->w, (float)color->h };
    fx_draw(target_view(color, 0, 0), color->w, color->h, g_fx.by_fmt[fmt].glowg, vp, &u, in, 4, 0, 0);
    gpu_part(part_was);
}
