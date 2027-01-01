/* gfx_d3d12_scene_passes.h: passes of gfx_scene_done's (gfx_d3d12.c, which includes it just before): bloom and the god rays, with the
 * targets they draw into, the occlusion and the shadows smoothed, and the softer shadows on characters. */

/* bloom's and the god rays' targets (w x h): made when first drawn, then kept (the rays go and come with the sun in view); without
 * room for them, that effect alone is left out */
static void glow_targets(FxU* u, uint32_t w, uint32_t h)
{
    const DXGI_FORMAT RGBA = DXGI_FORMAT_R16G16B16A16_FLOAT;
    const uint32_t w2 = (w + 1) / 2, h2 = (h + 1) / 2;
    if (u->bloom[1] > 0.0f && !(fx_tex(&g_fx.b1a, RGBA, w, h) && fx_tex(&g_fx.b1b, RGBA, w, h) && fx_tex(&g_fx.b2a, RGBA, w2, h2) &&
                                fx_tex(&g_fx.b2b, RGBA, w2, h2)))
        u->bloom[1] = 0.0f;
    if (u->rays[0] > 0.0f && !(fx_tex(&g_fx.ra, RGBA, w, h) && fx_tex(&g_fx.rb, RGBA, w, h)))
        u->rays[0] = 0.0f;
}

/* bloom, into b1a and b2a: the scene's bright parts, shaded by the occlusion and the shadows (ao) when they were drawn (fx_bright) */
static void bloom_passes(const FxU* u, const FxTex* ao)
{
    const int shaded = u->ao[1] > 0.0f || u->smap[0] > 0.0f;
    const int32_t in[2] = { g_fx.src.srv, ao->srv };
    gpu_part(GP_BLOOM_BRIGHT);
    fx_pass(&g_fx.b1a, FX_BRIGHT, u, in, shaded ? 2 : 1, 0, 0);
    gpu_part(GP_BLOOM_BLUR);
    fx_pass(&g_fx.b1b, FX_GAUSS, u, &g_fx.b1a.srv, 1, 2, 0);
    fx_pass(&g_fx.b1a, FX_GAUSS, u, &g_fx.b1b.srv, 1, 0, 2);
    gpu_part(GP_BLOOM_EIGHTH);
    fx_pass(&g_fx.b2a, FX_DOWN, u, &g_fx.b1a.srv, 1, 0, 0);
    fx_pass(&g_fx.b2b, FX_GAUSS, u, &g_fx.b2a.srv, 1, 2, 0);
    fx_pass(&g_fx.b2a, FX_GAUSS, u, &g_fx.b2b.srv, 1, 0, 2);
}

/* the god rays, into rb (they start from the clear sky between the clouds, sky) */
static void ray_passes(const FxU* u, int32_t depth, int32_t sky)
{
    const int32_t in[3] = { g_fx.src.srv, depth, sky };
    gpu_part(GP_RAYS_MASK);
    fx_pass(&g_fx.ra, FX_RAYMASK, u, in, 3, 0, 0);
    gpu_part(GP_RAYS);
    fx_pass(&g_fx.rb, FX_RAYS, u, &g_fx.ra.srv, 1, 0, 0);
    gpu_part(GP_RAYS_BLUR);
    fx_pass(&g_fx.ra, FX_GAUSS, u, &g_fx.rb.srv, 1, 1, 0);
    fx_pass(&g_fx.rb, FX_GAUSS, u, &g_fx.ra.srv, 1, 0, 1);
}

/* the occlusion and the shadows (ao0) smoothed, across and down. Not with no occlusion and hard shadows nothing smooths: fx_blur
 * would give back what it read */
static void ao_blur(const FxU* u, int32_t* in)
{
    if (u->ao[1] <= 0.0f && u->aoq[1] != 0.0f && u->smapn2[2] <= 0.0f && u->aoc[2] <= 0.0f && g_fxs.debug == 0.0f)
        return;
    fx_pass(&g_fx.ao1, FX_BLUR, u, in, 12, 1, 0);
    in[0] = g_fx.ao1.srv;
    fx_pass(&g_fx.ao0, FX_BLUR, u, in, 12, 0, 1);
}

/* sun_soft_chars: the shadows on characters softer than the rest (fx_blur, sun_char). The stencil tells which pixels are theirs
 * where it can (cmask_usable): their depth is drawn for it only where it can't. What char_depth is then (gfx_scene_done) */
static int soft_chars(const GfxTex* depth, const GfxScene* s, FxU* u)
{
    const int told = cmask_usable(depth), drawn = told ? -1 : sun_map_view(s);
    if (told || drawn > 0)
        chars_soft(u);
    return drawn;
}
