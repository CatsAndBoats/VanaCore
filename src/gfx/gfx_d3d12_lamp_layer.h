/* gfx_d3d12_lamp_layer.h: the layer the point lights' light is worked out into (fx_lamp, gfx_d3d12_lamp_hlsl.h), and the sizes it
 * is worked out at. Part of gfx_d3d12.c (after gfx_d3d12_lamp_maps.h), Direct3D 12's. */
#pragma once

/* Whether the layer is worked out at the screen's own size and not half of it: Softness Sharp, and a light that casts a shadow
 * (PointLight.shadow, pl_gather) now or in the last three seconds, so a spell's light coming and going doesn't have the targets
 * made anew each time. The screen's size is for a sharp shadow's edge (lamp_layer); light with no shadow in it is as smooth as
 * the surface, and half was its size up to 0.9.47. At the screen's size for every light, four times the texels, the layer was
 * most of what the lamps cost more from 0.9.48 (issue 57: 60 FPS to 30-40 with the lamps on) */
static int lamp_sharp_size(void)
{
    static uint64_t until;
    if (g_fxs.sun_soft > 0.0f)
        return 0;
    const uint64_t now = gfx_now_ns();
    for (uint32_t k = 0; k < GFX_POINT_LIGHTS; ++k)
        if (g_pl[k].reach > 0.0f && g_pl[k].shadow > 0.0f)
            until = now + 3000000000ull;
    return now < until;
}

static GfxTex* snap_depth_of(const GfxTex* depth); /* (gfx_d3d12_copies.h) */

/* What tells VanaCore's grass from the rest (gfx_d3d12_slight_hlsl.h tuft_at): the scene's depth before the grass into *world and
 * before VanaCore's water into *wet, readable; -1 where this scene has none. 1 with the first */
static int tuft_inputs(const GfxTex* depth, int32_t* world, int32_t* wet)
{
    *world = *wet = -1;
    if (!g_fx.wdepth || g_fx.wdepth_of != depth || g_fx.wdepth_serial != g_serial || g_fx.wdepth->srv < 0)
        return 0;
    GfxTex* snap = snap_depth_of(depth);
    tex_state(g_fx.wdepth, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
    *world = g_fx.wdepth->srv;
    if (snap)
        tex_state(snap, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE), *wet = snap->srv;
    return 1;
}

/* fx_elc's own of the grass: what tells it from the rest (inputs 9 and 11), and the light already in its picture (u.ltuft, w 1 with it
 * told). It isn't drawn into the surfaces' own colour (alb_replay), but its picture less that light is its own colour, and is lit by
 * the lamps as the ground's is. Lit by its picture instead, it took as much more of a lamp than the ground under it as the day was
 * bright, and stood out of the ground orange round every lamp (Northern San d'Oria in the morning, 2026-12-23) */
static void tuft_u(FxU* u, const GfxTex* depth, int32_t* in)
{
    grass_lit(u->ltuft);
    u->ltuft[3] = (float)tuft_inputs(depth, &in[9], &in[11]);
}

/* The light the lamps and the spells give, with its shadows (gfx_d3d12_lamp_hlsl.h), into g_el.ll[0], half the scene's size,
 * and no more than half the screen's each way: the scene is 3072x3072 by default, and at half its size the layer had more
 * texels than a 1920x1080 screen, each with up to 36 lights and 4 rays (Port Windurst, a laptop's GPU at 99%, 2026-12-09).
 * fx_lampb blurs it in 4 x 4 blocks anyway; ll_px and fx_elc read it at any size. `cols` their colours (fx_els). 0: it can't
 * be (no pipeline, no target) */
static int lamp_layer(FxU* u, GfxTex* depth, FxTex* cols, unsigned casts)
{
    static const float no_ambient[3] = { 0, 0, 0 };
    /* with sharp shadows (Softness 0) the screen's own size: at half of it a fireplace's chimney and grate bars came out in
     * coarse squares, a thick black band along every edge that shimmered as the camera came close (Josh, 2026-12-09). Only
     * while a light casts one (lamp_sharp_size) */
    const uint32_t div = lamp_sharp_size() ? 1u : 2u;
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
    /* the world's depth before VanaCore's grass (input 9: the grass casts nothing, and is no surface the light's normals or its
     * march read) and the depth with it (input 1; the same one with no grass this scene): a texel the grass covers is lit where
     * its blade is (fx_lamp). It took the light of what was behind it, and a lamp-lit wall showed through the tall blades in front
     * of it, in the shape of its light (Josh, 2026-12-16) */
    GfxTex* with = depth;
    int32_t world, wet;
    if (tuft_inputs(depth, &world, &wet)) /* (before the grass; input 2 the depth before VanaCore's water: tuft_at) */
        depth = g_fx.wdepth;
    tex_state(depth, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
    tex_state(with, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
    lamp_maps(u);
    int32_t in[12] = { -1, with->srv, wet, -1, -1, -1, -1, -1, cols->srv, depth->srv, u->llc2[2] > 0.0f ? g_fx.cmask.srv : -1,
        u->lsm[0][0] > 0.0f ? g_fx.lampm.srv : -1 };
    /* By how far from the camera the surface is ([graphics.effects] elight_lamp_sharp, in world units; 0: every texel worked
     * out, as before): as fine as the screen up to that far, and beyond laid between the texels of a step at half the size
     * each way (g_el.ll[2]). From the camera and not the player: it is how large a thing is on the screen that says how fine
     * its light need be. fx_lamp: u->llc2.x the distance from which a step lays its texels between the step before's (input
     * 0), -u->llc2.w - 1 the one under which a step before the last works nothing out (a little short of where the next
     * starts to read it, so the texels round that line are there). Not with a light that has a disc: each texel's ray goes
     * to its own point of it, and it is fx_lampb's blocks that make the penumbra of them.
     * A lamp's light 40 yalms off cost as much a pixel as the one overhead (Josh's ask, 2026-12-10: sharp near, coarser by
     * distance). Lower Jeuno at night, 2560x1600: the layer's 9.0 ms were 8.6 from 20 yalms, 7.6 from 15, 6.6 from 10, 5.8
     * from 5, and 4.9 with all of it at half.
     * A third step at a quarter, from twice as far, was taken out (2026-12-11): Lower Jeuno's lamp-lit shop fronts across
     * the square came out in blobs 4 pixels wide that ran over the awning's and the pillars' edges and slid as the camera
     * moved ("super fuzzy as I move", Josh). */
    const float from = g_fxs.elight_lamp_sharp;
    const uint32_t cw = (w + 1) / 2, ch = (h + 1) / 2;
    /* (not from a layer at half already: a step at a quarter is the one taken out, above) */
    if (div == 1u && from > 0.0f && !(u->llc3[0] > 0.0f) && cw >= 4 && ch >= 4 && fx_tex(&g_el.ll[2], RGBA, cw, ch))
    {
        u->llc2[0] = 0.0f; /* (every texel of this step that is worked out is its own) */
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
