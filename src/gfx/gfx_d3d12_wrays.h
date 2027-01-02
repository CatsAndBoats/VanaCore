/* gfx_d3d12_wrays.h: an include unit of gfx_d3d12.c (after gfx_d3d12_rt.h). What VanaCore's own water mirrors, ray traced
 * (GfxFsKey.water GFX_WATER_RAYS: gfx_hlsl_water_rays.h, d3d8_water_rays.h), as the floors' reflections are: the tree of the zone's
 * meshes and the kept sky map, bound for the water's draws into their target. */
#pragma once

/* Before such a draw, its two root views (rt_words). Their words are written once a frame and view, not for each of the water's
 * draws: a zone has hundreds of textures to list. Word 19 is the sky map's heap slot + 2 here (0: none, or the last zone's), there
 * with no tree too. 0: nothing to bind, the draw isn't made */
/* a window's panes (GfxFsKey.glass 2, gfx_hlsl.c emit_glass) trace what they mirror through the same tree: there with the lamps'
 * shadows or any reflections on (gfx_scene_floors_wanted), built with the zone */
static int glass_rays_ready(void)
{
    return g_fxs.fx != 0.0f && g_fxs.refl_rt >= 2.0f && g_rtx.bvh[1] != NULL;
}

static int water_rays_bind(ID3D12GraphicsCommandList* l, const GfxDraw* d)
{
    static struct
    {
        uint64_t serial;
        GfxBuf* tree;
        float view[16];
        D3D12_GPU_VIRTUAL_ADDRESS at[2];
    } kept;
    const float* view = d->u.texm[4]; /* (the scene's: d3d8_water_light.h water_shade) */
    if (kept.serial != g_serial || kept.tree != g_rtx.bvh[1] || memcmp(kept.view, view, sizeof kept.view))
    {
        FxTex* map = &g_skymap[g_skymap_i];
        uint32_t sky = 0;
        if (g_skymap_ok && !g_skykeep.fresh && map->res && map->srv >= 0)
            fx_state(map, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE), sky = (uint32_t)map->srv + 2;
        kept.serial = 0;
        uint32_t* words = rt_words(kept.at, view, d->u.ambient, sky, g_rtx.bvh[1] != NULL, 1);
        if (!words)
            return 0;
        words[19] = sky;
        kept.serial = g_serial, kept.tree = g_rtx.bvh[1];
        memcpy(kept.view, view, sizeof kept.view);
    }
    ID3D12GraphicsCommandList_SetGraphicsRootShaderResourceView(l, ROOT_RT, kept.at[0]);
    ID3D12GraphicsCommandList_SetGraphicsRootShaderResourceView(l, ROOT_RTV, kept.at[1]);
    return 1;
}
