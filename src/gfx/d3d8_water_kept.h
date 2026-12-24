/* d3d8_water_kept.h: an include unit of d3d8_water.h, just before water_keep (g_water_kept, water_copy_room). What the draws kept
 * for the water pass read, once they're kept. It is no file of its own. */
#pragma once

/* A draw kept for the pass reads the game's textures and buffers as they were when it was kept; the game may release them
 * before the scene ends (at a zone change, a settings reload: the kept draw's vertex buffer or shimmer texture gone), and
 * drawn then it handed Direct3D 11 freed views (DXMT's "pure virtual function called" trap on the pass's first draw, Yuhtunga
 * Jungle, three times). So d3d8.c's object release drops every kept draw that reads the object (count 0: gfx_draw skips it) */
static void water_kept_drop(const GfxTex* t, const GfxBuf* b)
{
    if (!t && !b)
        return;
    for (uint32_t i = 0; i < g_water_kept_n; ++i)
    {
        GfxDraw* d = &g_water_kept[i].d;
        int reads = 0;
        for (int j = 0; j < 8 && !reads; ++j)
            reads = t && d->tex[j] == t;
        for (int s = 0; s < GFX_NSTREAMS && !reads; ++s)
            reads = b && d->buf[s] == b;
        if (reads || (b && d->ibuf == b))
            d->count = 0;
    }
}

/* A kept draw's static streams and indices copied too (its vertices as the CPU has them now, d->cpu): the game writes some of its
 * "static" buffers again within a frame (d3d8.c Buffer_Lock marks them for upload, and the upload goes in command order), so a
 * kept draw read from the buffer at the scene's end drew whatever the game had put there since, through the tile's matrices:
 * thin stray triangles of water on the ground (Lower Jeuno's terrace, by the statue). Too large to copy: read from the buffer */
static void water_keep_static(WaterKept* k, const GfxDraw* d, uint32_t prim, uint32_t count)
{
    for (int s = 0; s < GFX_NSTREAMS; ++s)
    {
        if (!d->buf[s] || !d->cpu[s] || !d->cpu_size[s] || d->cpu_size[s] > WATER_KEEP_COPY)
            continue;
        void* v = water_copy_room(&k->copy[s], &k->copy_cap[s], d->cpu_size[s]);
        if (!v)
            continue;
        memcpy(v, d->cpu[s], d->cpu_size[s]);
        k->d.data[s] = v, k->d.size[s] = d->cpu_size[s];
        k->d.buf[s] = NULL, k->d.buf_off[s] = 0;
    }
    if (d->indices && d->ibuf)
    {
        const uint32_t n = water_prim_indices(prim, count) * (d->index_size ? d->index_size : 2);
        void* v = n <= WATER_KEEP_COPY ? water_copy_room(&k->icopy, &k->icopy_cap, n) : NULL;
        if (v)
            memcpy(v, d->indices, n), k->d.indices = v, k->d.ibuf = NULL, k->d.ibuf_off = 0;
    }
}
