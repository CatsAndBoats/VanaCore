/* d3d8_water_shore.h: an include unit of d3d8_water.h (in its scope: g_dev, g_scene, g_water_set, obj, pixels_of, surface_gpu). The
 * scene's depth as it was before its characters, for the water's shores: the shore's foam and the water's soft edge are laid where
 * the ground comes up through it, told by the scene's depth (gfx_hlsl_water.h emit_water_shore). By the pass's own copy, which has
 * the characters in it, each one standing in the water was a bank: ragged patches of foam in the body's shape round it, and the
 * water thinned to nothing beside it. The game draws its characters after its zone, so the depth is copied at the first of
 * them (water_shore_take), and bound with the pass's copies (water_shore_bind). What the water is seen through and what hides
 * it is still read from the pass's copy, characters and all */
#pragma once

static struct
{
    GfxTex* tex;
    uint32_t w, h, fmt;
    const GfxTex* rt; /* the scene's target it was taken in, and the frame */
    uint32_t frame;
    uint32_t pass;    /* the frame the water last asked for it in: none is taken where no water is drawn */
} g_wshore;

static void water_shore_free(void)
{
    gfx_tex_destroy(g_wshore.tex);
    memset(&g_wshore, 0, sizeof g_wshore);
}

/* From draw_packet, before a character's draw that scene_char counted goes out: the depth copied at the frame's first */
static void water_shore_take(const GfxDraw* d)
{
    if (!d->is_char || g_scene.chars != 1 || g_wshore.frame == g_scene.frame || g_wshore.pass + 1 < g_scene.frame || !g_wshore.pass)
        return;
    uint32_t f, l;
    const Obj *rs = obj(g_dev.rt), *zs = obj(g_dev.ds);
    const Obj *ro = rs ? pixels_of(rs) : NULL, *zo = zs ? pixels_of(zs) : NULL;
    GfxTex* z = zs ? surface_gpu(zs, &f, &l) : NULL;
    if (!ro || !zo || !z || f || l)
        return;
    const uint32_t w = zo->pw ? zo->pw : zo->width, h = zo->ph ? zo->ph : zo->height;
    /* (a depth surface larger than its target: the back end draws with one of its own in its place) */
    if (w != (ro->pw ? ro->pw : ro->width) || h != (ro->ph ? ro->ph : ro->height))
        return;
    if (!g_wshore.tex || g_wshore.w != w || g_wshore.h != h || g_wshore.fmt != zo->format)
    {
        gfx_tex_destroy(g_wshore.tex);
        g_wshore.tex = gfx_tex_create(GFX_TEX_2D, zo->format, w, h, 1, GFX_USE_DEPTH);
        g_wshore.w = w, g_wshore.h = h, g_wshore.fmt = zo->format;
    }
    if (!g_wshore.tex)
        return;
    gfx_copy(z, 0, 0, 0, 0, w, h, g_wshore.tex, 0, 0, 0, 0);
    g_wshore.rt = surface_gpu(rs, &f, &l), g_wshore.frame = g_scene.frame;
}

/* On a draw of the pass's (its depth copy in stage 7), after all else is bound: that depth in a stage it has free, told from the
 * others by its ncoord (WATER_SHORE_COORD). Stage 4 but for the sea, whose cascades have that: the rays' stage or the rain's when
 * there are none; with both, the sky's, which the rays have a picture of too. No character drawn this frame, or none that a copy was
 * taken for: the pass's own copy, so the pixel function is the same one */
static void water_shore_bind(GfxDraw* d)
{
    if (!d->tex[7] || d->fs.water < 2)
        return;
    g_wshore.pass = g_scene.frame;
    const int i = !d->fs.st[4].tex || d->fs.st[4].ncoord == WATER_SHORE_COORD ? 4 : !d->fs.st[0].tex ? 0 : !d->fs.st[2].tex ? 2 : 1;
    /* (a late draw's frame may be the one after: water_keep. A ride's land is drawn after the characters, and isn't in it) */
    const int have = g_wshore.tex && !ride_sea_now() && (g_wshore.frame == g_scene.frame || g_wshore.frame + 1 == g_scene.frame) &&
        g_wshore.w == (uint32_t)d->u.texm[6][9] && g_wshore.h == (uint32_t)d->u.texm[6][10];
    d->tex[i] = have ? g_wshore.tex : d->tex[7];
    d->fs.st[i].tex = 1, d->fs.st[i].ncoord = WATER_SHORE_COORD;
    d->samp[i] = d->samp[7]; /* CLAMP, POINT */
}
