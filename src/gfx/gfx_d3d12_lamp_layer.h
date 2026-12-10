/* gfx_d3d12_lamp_layer.h: the layer the point lights' light is worked out into (fx_lamp, gfx_d3d12_lamp_hlsl.h), and the sizes it
 * is worked out at. Part of gfx_d3d12.c (after gfx_d3d12_lamp_maps.h), Direct3D 12's. */
#pragma once

/* The light the lamps and the spells give, with its shadows (gfx_d3d12_lamp_hlsl.h), into g_el.ll[0], half the scene's size,
 * and no more than half the screen's each way: the scene is 3072x3072 by default, and at half its size the layer had more
 * texels than a 1920x1080 screen, each with up to 36 lights and 4 rays (Port Windurst, a laptop's GPU at 99%, 2026-12-09).
 * fx_lampb blurs it in 4 x 4 blocks anyway; ll_px and fx_elc read it at any size. `cols` their colours (fx_els). 0: it can't
 * be (no pipeline, no target) */
static int lamp_layer(FxU* u, GfxTex* depth, FxTex* cols, unsigned casts)
{
    static const float no_ambient[3] = { 0, 0, 0 };
    /* with sharp shadows (Softness 0) the screen's own size: at half of it a fireplace's chimney and grate bars came out in
     * coarse squares, a thick black band along every edge that shimmered as the camera came close (Josh, 2026-12-09) */
    const uint32_t div = g_fxs.sun_soft <= 0.0f ? 1u : 2u;
    uint32_t w = ((uint32_t)u->vp[2] + div - 1) / div, h = ((uint32_t)u->vp[3] + div - 1) / div;
    const uint32_t sw = (g_el.present_w + div - 1) / div, sh = (g_el.present_h + div - 1) / div;
    if (g_el.present_w && g_el.present_h)
        w = sw < w ? sw : w, h = sh < h ? sh : h;
    const DXGI_FORMAT RGBA = DXGI_FORMAT_R16G16B16A16_FLOAT;
    if (!g_fx.pso[FX_LAMP] || !g_fx.pso[FX_LAMPB] || w < 4 || h < 4 || !fx_tex(&g_el.ll[0], RGBA, w, h) || !fx_tex(&g_el.ll[1], RGBA, w, h) ||
        !rt_bind_view(list(), g_el.view, no_ambient, 0, casts > 0, 1))
        return 0;
    /* (u->llc3.x, the widest light's disc, pl_upload's: each light's as soft as the sun's shadows, pl_set) */
    if (u->llc2[2] > 0.0f)
        fx_state(&g_fx.cmask, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
    if (g_fx.wdepth && g_fx.wdepth_of == depth && g_fx.wdepth_serial == g_serial && g_fx.wdepth->srv >= 0) /* (before the grass) */
        depth = g_fx.wdepth;
    tex_state(depth, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
    lamp_maps(u);
    int32_t in[12] = { -1, -1, -1, -1, -1, -1, -1, -1, cols->srv, depth->srv, u->llc2[2] > 0.0f ? g_fx.cmask.srv : -1,
        u->lsm[0][0] > 0.0f ? g_fx.lampm.srv : -1 };
    /* By how far from the camera the surface is ([graphics.effects] elight_lamp_sharp, in world units; 0: every texel worked
     * out, as before): as fine as the screen up to that far, up to twice that laid between the texels of a step at half the
     * size each way (g_el.ll[2]), and beyond between those of one at a quarter (g_el.ll[3]). From the camera and not the player:
     * it is how large a thing is on the screen that says how fine its light need be. fx_lamp: u->llc2.x the distance from which
     * a step lays its texels between the step before's (input 0), -u->llc2.w - 1 the one under which a step before the last
     * works nothing out (a little short of where the next starts to read it, so the texels round that line are there). Not
     * with a light that has a disc: each texel's ray goes to its own point of it, and it is fx_lampb's blocks that make the
     * penumbra of them.
     * A lamp's light 40 yalms off cost as much a pixel as the one overhead (Josh's ask, 2026-12-10: sharp near, coarser by
     * distance). Lower Jeuno at night, 2560x1600, the two steps without the quarter: the layer's 9.0 ms were 8.6 from 20
     * yalms, 7.6 from 15, 6.6 from 10, 5.8 from 5, and 4.9 with all of it at half. */
    const float from = g_fxs.elight_lamp_sharp, beyond = 2.0f * from;
    const uint32_t cw = (w + 1) / 2, ch = (h + 1) / 2, qw = (cw + 1) / 2, qh = (ch + 1) / 2;
    if (from > 0.0f && !(u->llc3[0] > 0.0f) && cw >= 4 && ch >= 4 && fx_tex(&g_el.ll[2], RGBA, cw, ch))
    {
        if (qw >= 4 && qh >= 4 && fx_tex(&g_el.ll[3], RGBA, qw, qh))
        {
            u->llc3[1] = (float)qw, u->llc3[2] = (float)qh;
            u->llc2[3] = -1.0f - fmaxf(0.9f * beyond - 0.5f, 0.0f);
            fx_pass(&g_el.ll[3], FX_LAMP, u, in, 12, 0, 0);
            in[0] = g_el.ll[3].srv, u->llc2[0] = beyond;
        }
        u->llc3[1] = (float)cw, u->llc3[2] = (float)ch;
        u->llc2[3] = -1.0f - fmaxf(0.9f * from - 0.5f, 0.0f);
        fx_pass(&g_el.ll[2], FX_LAMP, u, in, 12, 0, 0);
        in[0] = g_el.ll[2].srv, u->llc2[0] = from;
    }
    u->llc2[3] = 0.0f; /* (the layer's own step gives the light; and the caller's to set after) */
    u->llc3[1] = (float)w, u->llc3[2] = (float)h;
    fx_pass(&g_el.ll[0], FX_LAMP, u, in, 12, 0, 0);
    u->llc2[0] = 0.0f; /* (fx_elc's own, el_run) */
    in[0] = g_el.ll[0].srv;
    fx_pass(&g_el.ll[1], FX_LAMPB, u, in, 10, 0, 0);
    in[0] = g_el.ll[1].srv;
    fx_pass(&g_el.ll[0], FX_LAMPB, u, in, 10, 1, 1);
    return 1;
}
