/* gfx_d3d12.c's characters' mask: the stencil bit their draws write (CHAR_STENCIL), turned into a mask for the effects (its red;
 * its green the game's water's, WATER_STENCIL, and its blue its Bump Mapping's, BUMP_STENCIL, for the settling snow) (cmask_usable,
 * wmask_usable, stencil_mark, cmask_pass). An include unit of gfx_d3d12.c, moved out for its length as gfx_d3d12_sky.h was: it uses that
 * file's statics and is no file of its own. */
#pragma once

/* the rain's reflection on the characters (GfxScene.rain_sheen, the frame before's: the characters' draws, which write the bit,
 * come before this frame's is known), fx_ssr's u.rays.w */
static float g_fx_rain;
/* the settling snow this frame, the world's and the characters' together (gfx_scene_snow): told apart by the mask (fx_comp) */
static float g_fx_snow;

#ifdef VANACORE
/* Whether fx_ssr takes the characters' mask as its input 10: while the rain's reflection is on them (rain: u.rays[3]), and with the
 * ray-traced reflections (refl_rt 2), whose tree has no one in it: a reflection's hit on a character is the screen's at any height
 * (gfx_d3d12_rt_hlsl.h hchr; by its height above the floor alone, everyone's reflection was cut off at the knees) */
static int cmask_in_ssr(float rain)
{
    return rain > 0.0f || (refl_wanted() && g_fxs.refl_rt >= 2.0f);
}

/* Whether the composite takes the characters' mask as its input 10: Render visual 19, the rain's sheen on them, and the settling
 * snow, which lies on a character by its facing alone and on the world by a pattern laid in it (gfx_d3d12_snow_hlsl.h) */
static int cmask_in_comp(const FxU* u)
{
    return (int)g_fxs.debug == 19 || u->rays[3] > 0.0f || u->snow[0] + u->snow[1] > 0.0f;
}

/* The mask (made: this frame's was) as input 10 of the passes that lay a reflection over the scene, fx_refl and fx_zlate, while
 * snow lies on the world: the snow holds it back but on the characters and the water (gfx_d3d12_snow_hlsl.h snow_bare). -1 none */
static int32_t cmask_for_snow(int made, const FxU* u)
{
    return made && u->snow[0] > 0.0f ? g_fx.cmask.srv : -1;
}

/* Whether the characters are told from the world by the stencil (CHAR_STENCIL, written by their draws): something asks for it
 * (the rain's wet sheen on them, the occlusion's share on characters, ao_chars, its smoothing on them, ao_soft_chars, an aura's glow, the bounce light,
 * which is left off them, the sun's shadows, whose casters within half a unit a character leaves out (fx_ao g_minc), or Render
 * visual 19), the depth has a stencil the game doesn't use, and the mask's pipeline is there.
 * Else the share is on the characters' depth drawn again (sun_map_view), as it was, and the smoothing is left off (the
 * bounce light falls on characters then, as before). */
static int cmask_usable(const GfxTex* ds)
{
    return ds && ds->has_stencil && !ds->game_stencil &&
           ((g_fxs.ao > 0.0f && (g_fxs.ao_chars != 1.0f || g_fxs.ao_soft_chars > 0.0f)) || g_fxs.gi > 0.0f || g_aura_on ||
            g_fxs.sun > 0.0f || (int)g_fxs.debug == 19 || g_fx_rain > 0.0f || g_fx_snow > 0.0f || cmask_in_ssr(0.0f)) &&
           g_fx.state == 2 && g_fx.pso[FX_CMASK]; /* (a plain read: asked of every character's draw, twice with DLSS on) */
}

/* Whether the game's water marks the stencil (WATER_STENCIL, its draws: GfxDraw game_water) for the mask's green: while the
 * settling snow lies, which lies on none of it. Else its draws keep their pipelines as they were */
static int wmask_usable(const GfxTex* ds)
{
    return g_fx_snow > 0.0f && g_fx.cmask_zone[0] && cmask_usable(ds);
}

/* A draw of the game's or an addon's with the stencil on. In the 3D scene it's the game's to use, and that depth surface gets no bit
 * of ours again. After the scene (an addon's round map, a window cut to a shape), or flat on the screen, the mask has been made or
 * needn't wait: our bits are cleared from under it, so it finds the stencil as the game left it, and the scene keeps its marks. One
 * such draw used to end them for the session, on any surface: the settling snow then lay on NPCs, on the Starlight trees and on water */
static void game_stencil(const GfxDraw* d, GfxTex* ds)
{
    if (d->vs.rhw || g_fx.cmask_serial == g_serial)
    {
        if (ds->marked)
            ID3D12GraphicsCommandList_ClearDepthStencilView(list(), target_view(ds, 0, 0), D3D12_CLEAR_FLAG_STENCIL, 0.0f, 0, 0, NULL);
        ds->marked = 0;
        return;
    }
    if (!ds->game_stencil)
        fprintf(stderr, "[recomp] gfx: the game draws its scene with the stencil: the characters' share of the occlusion (ao_chars) stays on "
                        "their depth drawn again\n");
    ds->game_stencil = 1;
}

/* What a draw marks the stencil with (*ref) and the bits it writes there, 0 for a draw that marks nothing: a character, or whatever else
 * is a piece of an entity's model (GfxDraw model), its own bit (and the water's with it on a Christmas decoration, which takes no
 * snow: without it the snow of a player standing by one lay on its branches), the water its own - and a tuft of VanaCore's grass none - and a solid piece of the zone drawn by the game's Bump Mapping (its vertex and
 * pixel shaders, a normal among its vertices) its own, while the snow lies. Each clears the others' behind it, so the last drawn there
 * has the pixel, but for the characters' bit, which stays as it was */
static uint8_t stencil_mark(const GfxDraw* d, const GfxTex* ds, uint8_t* ref)
{
    *ref = 0;
    if ((d->is_char || d->model) && cmask_usable(ds))
        return *ref = d->model == 2 ? CHAR_STENCIL | WATER_STENCIL : CHAR_STENCIL, CHAR_STENCIL | WATER_STENCIL | BUMP_STENCIL;
    if (d->game_water && wmask_usable(ds))
        return *ref = d->game_water == 2 ? 0 : WATER_STENCIL, WATER_STENCIL | BUMP_STENCIL;
    if (d->vs.prog && d->fs.prog && d->caster && d->vs.el[GFX_R_NORMAL].used && g_fx.cmask_zone[1] && wmask_usable(ds))
        return *ref = BUMP_STENCIL, WATER_STENCIL | BUMP_STENCIL;
    return 0;
}

/* The characters' mask: into `to` (RGBA8, the scene's size) red where the scene's stencil has the characters' bit, which their
 * draws wrote (pipeline, d3d8.c is_character), green where it has the game's water's (wmask_usable), and blue where its Bump Mapping's. The depth-stencil is bound read-only and kept readable as a texture for the passes
 * after. Cleared first, so a frame with no character leaves none. */
static void cmask_pass(GfxTex* depth, FxTex* to)
{
    static int32_t dsv_slot = -1;
    static ID3D12Device* dsv_dev;
    if (dsv_slot < 0 || dsv_dev != g_dev)
        dsv_slot = heap_alloc(&g_dsv), dsv_dev = g_dev;
    if (dsv_slot < 0)
        return;
    D3D12_DEPTH_STENCIL_VIEW_DESC v;
    memset(&v, 0, sizeof v);
    v.Format = depth->dxfmt;
    v.ViewDimension = D3D12_DSV_DIMENSION_TEXTURE2D;
    v.Flags = D3D12_DSV_FLAG_READ_ONLY_DEPTH | D3D12_DSV_FLAG_READ_ONLY_STENCIL;
    D3D12_CPU_DESCRIPTOR_HANDLE dsv = heap_cpu(&g_dsv, dsv_slot);
    ID3D12Device_CreateDepthStencilView(g_dev, depth->res, &v, dsv);
    fx_state(to, D3D12_RESOURCE_STATE_RENDER_TARGET);
    const float none[4] = { 0, 0, 0, 1 };
    ID3D12GraphicsCommandList_ClearRenderTargetView(list(), heap_cpu(&g_rtv, to->rtv), none, 0, NULL);
    tex_state(depth, D3D12_RESOURCE_STATE_DEPTH_READ | D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
    float vp[4] = { 0, 0, (float)to->w, (float)to->h };
    g_fx_dsv = &dsv, g_fx_sref = CHAR_STENCIL;
    fx_draw(heap_cpu(&g_rtv, to->rtv), to->w, to->h, g_fx.pso[FX_CMASK], vp, NULL, NULL, 0, 0, 0);
    if (wmask_usable(depth)) /* the game's water, into green (the characters' are red) */
        g_fx_sref = WATER_STENCIL, fx_draw(heap_cpu(&g_rtv, to->rtv), to->w, to->h, g_fx.cmask_zone[0], vp, NULL, NULL, 0, 0, 0);
    if (g_fx.cmask_zone[1] && wmask_usable(depth)) /* ... and its Bump Mapping's pieces, into blue */
        g_fx_sref = BUMP_STENCIL, fx_draw(heap_cpu(&g_rtv, to->rtv), to->w, to->h, g_fx.cmask_zone[1], vp, NULL, NULL, 0, 0, 0);
    g_fx_dsv = NULL;
    fx_state(to, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
}

/* the stencil reference a draw writes or tests by, where its depth surface has one */
static void draw_stencil_ref(ID3D12GraphicsCommandList* l, const GfxDraw* d, GfxTex* ds)
{
    uint32_t sref = d->stencil_ref;
    int suse = ds && ds->has_stencil && d->depth.stencil;
    uint8_t ref;
    if (!d->depth.stencil && stencil_mark(d, ds, &ref)) /* its pipeline writes one of our bits (pipeline) */
        suse = 1, sref = ref, ds->marked = 1;
    if (suse && sref != g_drawn.stencil_ref)
        ID3D12GraphicsCommandList_OMSetStencilRef(l, sref), g_drawn.stencil_ref = sref;
}
#endif
