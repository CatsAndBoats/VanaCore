/* gfx_sight (gfx.h): the game's visibility probes copied into staging textures, one each in turn, and told as the GPU gets past
 * them. An include unit of gfx_d3d11.c, after copy_level: it is no file of its own. */
#pragma once

#define SIGHTS 256u /* copies the GPU may still be on: some frames of the characters and doors checked in each */
static struct
{
    ID3D11Texture2D* tex[SIGHTS]; /* made as they're first wanted */
    DXGI_FORMAT fmt[SIGHTS];
    uint32_t ticket[SIGHTS];
    uint32_t in, out; /* the next slot to fill, and the oldest not told; they only go up */
} g_sight;

/* the finished ones told, oldest first */
static void sight_tell(void)
{
    for (; g_sight.out != g_sight.in; ++g_sight.out)
    {
        const uint32_t i = g_sight.out % SIGHTS;
        D3D11_MAPPED_SUBRESOURCE m;
        const HRESULT hr =
            ID3D11DeviceContext_Map(g_ctx, (ID3D11Resource*)g_sight.tex[i], 0, D3D11_MAP_READ, D3D11_MAP_FLAG_DO_NOT_WAIT, &m);
        if (hr == DXGI_ERROR_WAS_STILL_DRAWING)
            return;
        if (FAILED(hr))
            continue; /* (never told) */
        gfx_sight_told(g_sight.ticket[i], gfx_sight_lit((const uint8_t*)m.pData, m.RowPitch));
        ID3D11DeviceContext_Unmap(g_ctx, (ID3D11Resource*)g_sight.tex[i], 0);
    }
}

void gfx_sight(GfxTex* t, uint32_t face, uint32_t level, uint32_t ticket)
{
    if (!t || level >= t->levels || face >= t->faces || t->use == GFX_USE_DEPTH || t->block || t->conv || d3d_bpp(t->fmt) != 4)
        return;
    uint32_t w, h;
    level_size(t, level, &w, &h);
    if (w != GFX_SIGHT_N || h != GFX_SIGHT_N)
        return;
    sight_tell();
    if (g_sight.in - g_sight.out >= SIGHTS)
        return;
    const uint32_t i = g_sight.in % SIGHTS;
    if (g_sight.tex[i] && g_sight.fmt[i] != t->dxfmt)
        ID3D11Texture2D_Release(g_sight.tex[i]), g_sight.tex[i] = NULL;
    if (!g_sight.tex[i] && !(g_sight.tex[i] = staging(t, w, h)))
        return;
    copy_level(t, face, level, w, h, g_sight.tex[i]);
    g_sight.fmt[i] = t->dxfmt, g_sight.ticket[i] = ticket;
    ++g_sight.in;
}
