/* gfx_d3d12.c's copies of the scene for VanaCore's passes: its depth before the grass (gfx_scene_world_depth: the occlusion,
 * shadows and lines without it, and the grass's own lines) and its colour and depth for the water pass (gfx_scene_snapshot). An
 * include unit of gfx_d3d12.c, moved out for its length as gfx_d3d12_cmask.h was: it uses that file's statics and is no file of
 * its own. */
#pragma once

/* gfx.h: the scene's depth before the grass, copied whole (Direct3D copies depth no other way) for its occlusion, contact shadows,
 * sun's shadows on the tufts (fx_ao: else shaded as ground by their blades' angle, grey), lines without the grass and reflections */
void gfx_scene_world_depth(GfxTex* depth)
{
    BATCH_SETTLE();
    g_fx.wdepth_of = g_fx.wdepth_glow = NULL;
    int lines = 0;
#ifdef VANACORE
    lines = (g_fxs.outline > 0.0f && g_fxs.outline_nograss != 0.0f) || (int)g_fxs.debug == 26; /* ... and Render visual 26's grass */
#endif
    /* ... and VanaCore's glow laid again over the grass (gfx_glow_over_grass), which alone leaves the others as they were */
    const int others = (g_fxs.fx != 0.0f && (g_fxs.ao > 0.0f || refl_wanted() || g_fxs.sun > 0.0f || lines)) || mask_wanted() ||
        lamps_on() || g_fxs.elight_spell > 0.0f || g_fxs.player_light > 0.0f;
    if (!g_dev || !(others || g_fx.glow_kept_serial == g_serial) || !depth || depth->use != GFX_USE_DEPTH || depth->type != GFX_TEX_2D ||
        depth->srv < 0)
        return;
    if (!g_fx.wdepth || g_fx.wdepth->w != depth->w || g_fx.wdepth->h != depth->h || g_fx.wdepth->dxfmt != depth->dxfmt)
    {
        gfx_tex_destroy(g_fx.wdepth);
        g_fx.wdepth = gfx_tex_create(GFX_TEX_2D, depth->fmt, depth->w, depth->h, 1, GFX_USE_DEPTH);
    }
    if (!g_fx.wdepth || g_fx.wdepth->srv < 0)
        return;
    gfx_copy(depth, 0, 0, 0, 0, depth->w, depth->h, g_fx.wdepth, 0, 0, 0, 0);
    g_fx.wdepth_of = others ? depth : NULL, g_fx.wdepth_glow = depth, g_fx.wdepth_serial = g_serial;
}

/* gfx.h: the scene's colour and depth copied for VanaCore's water pass (d3d8_water.h water_pass). The depth is the one the target
 * was last drawn with (depth_seen: the scratch one of its size when the game's is larger), so the copy is what its world was
 * drawn against; the colour copy is a plain sampled texture of the target's format (gfx_copy wants the formats the same) */
static GfxTex *g_snap_color, *g_snap_depth;
static uint32_t g_snap_serial; /* the frame (g_serial) the copies were last taken in: fx_ao's water mask (GfxScene.water_noshadow) */
static GfxTex *g_snap2_color, *g_snap2_depth; /* gfx_scene_snapshot2's pair */
static int snap_take(GfxTex* color, GfxTex** keep_color, GfxTex** keep_depth, GfxTex** colour_copy, GfxTex** depth_copy, uint32_t* w, uint32_t* h)
{
    *colour_copy = *depth_copy = NULL, *w = *h = 0;
    if (!g_dev || !color || color->type != GFX_TEX_2D || color->use != GFX_USE_RT)
        return 0;
    GfxTex* depth = color->depth_seen;
    if (!depth || depth->use != GFX_USE_DEPTH || depth->type != GFX_TEX_2D || depth->w != color->w || depth->h != color->h || depth->srv < 0)
        return 0;
    if (!*keep_color || (*keep_color)->w != color->w || (*keep_color)->h != color->h || (*keep_color)->dxfmt != color->dxfmt)
    {
        gfx_tex_destroy(*keep_color);
        *keep_color = gfx_tex_create(GFX_TEX_2D, color->fmt, color->w, color->h, 1, GFX_USE_SAMPLE);
    }
    if (!*keep_depth || (*keep_depth)->w != depth->w || (*keep_depth)->h != depth->h || (*keep_depth)->dxfmt != depth->dxfmt)
    {
        gfx_tex_destroy(*keep_depth);
        *keep_depth = gfx_tex_create(GFX_TEX_2D, depth->fmt, depth->w, depth->h, 1, GFX_USE_DEPTH);
    }
    if (!*keep_color || !*keep_depth || (*keep_color)->srv < 0 || (*keep_depth)->srv < 0)
        return 0;
    gfx_copy(color, 0, 0, 0, 0, color->w, color->h, *keep_color, 0, 0, 0, 0);
    gfx_copy(depth, 0, 0, 0, 0, depth->w, depth->h, *keep_depth, 0, 0, 0, 0);
    *colour_copy = *keep_color, *depth_copy = *keep_depth, *w = color->w, *h = color->h;
    return 1;
}
/* the depth as it was before VanaCore's water this frame, of a scene whose depth is `depth`; NULL with no water pass this frame */
static GfxTex* snap_depth_of(const GfxTex* depth)
{
    return g_snap_depth && g_snap_serial == (uint32_t)g_serial && g_snap_depth->w == depth->w && g_snap_depth->h == depth->h &&
            g_snap_depth->srv >= 0
        ? g_snap_depth
        : NULL;
}
int gfx_scene_snapshot(GfxTex* color, GfxTex** colour_copy, GfxTex** depth_copy, uint32_t* w, uint32_t* h)
{
    if (!snap_take(color, &g_snap_color, &g_snap_depth, colour_copy, depth_copy, w, h))
        return 0;
    g_snap_serial = (uint32_t)g_serial;
    return 1;
}
/* gfx.h: a second pair of copies, for a pass that isn't the water's (Living Sand's): the first pair, and the frame it is of
 * (g_snap_serial), stay as the water pass left them */
int gfx_scene_snapshot2(GfxTex* color, GfxTex** colour_copy, GfxTex** depth_copy, uint32_t* w, uint32_t* h)
{
    return snap_take(color, &g_snap2_color, &g_snap2_depth, colour_copy, depth_copy, w, h);
}
/* gfx_thread.c's, on the game's thread: the bytes of src gfx_tex_upload reads for a whole level at pitch, as gfx_tex_upload_rect
 * reads them (the last row to its end, not the pitch's), 0 for none; from what a texture is made with, which doesn't change */
uint32_t gfx12_tex_upload_bytes(const GfxTex* t, uint32_t level, uint32_t pitch)
{
    if (!t || level >= t->levels || t->use == GFX_USE_DEPTH)
        return 0;
    uint32_t w, h, pw, ph;
    level_size(t, level, &w, &h);
    uint32_t rows = t->block ? (h + 3) / 4 : h, cols = t->block ? (w + 3) / 4 : w;
    if (t->block)
    {
        phys_size(t, level, &pw, &ph);
        cols = cols < (pw + 3) / 4 ? cols : (pw + 3) / 4, rows = rows < (ph + 3) / 4 ? rows : (ph + 3) / 4;
    }
    const uint32_t row = t->conv ? cols * 2 : t->block ? cols * t->block : cols * t->texel; /* (16-bit ones read as they are) */
    return rows ? pitch * (rows - 1) + row : 0;
}

/* gfx_thread.c's, on its thread, before a snapshot (which 0 the first pair, 1 the second) it answered for with the pair it had:
 * 1 when snap_take would take its copies into the pair it keeps for color, making none again and letting none go */
int gfx12_snap_stable(int which, const GfxTex* color)
{
    const GfxTex* kc = which ? g_snap2_color : g_snap_color;
    const GfxTex* kd = which ? g_snap2_depth : g_snap_depth;
    const GfxTex* depth = color ? color->depth_seen : NULL;
    return g_dev && kc && kd && depth && color->type == GFX_TEX_2D && color->use == GFX_USE_RT && depth->use == GFX_USE_DEPTH &&
        depth->type == GFX_TEX_2D && depth->w == color->w && depth->h == color->h && depth->srv >= 0 && kc->w == color->w &&
        kc->h == color->h && kc->dxfmt == color->dxfmt && kd->w == depth->w && kd->h == depth->h && kd->dxfmt == depth->dxfmt &&
        kc->srv >= 0 && kd->srv >= 0;
}
