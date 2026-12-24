/* gfx_sight (gfx.h): the game's visibility probes copied out in one readback buffer, a slot each in turn, and told as the GPU gets
 * past them. An include unit of gfx_d3d12.c, after queue_readback: it is no file of its own. */
#pragma once

#define SIGHTS 256u /* copies the GPU may still be on: some frames of the characters and doors checked in each */
#define SIGHT_BYTES (GFX_SIGHT_N * D3D12_TEXTURE_DATA_PITCH_ALIGNMENT)
static struct
{
    ID3D12Resource* buf;
    const uint8_t* cpu; /* it stays mapped */
    uint32_t in, out;   /* the next slot to fill, and the oldest not told; they only go up */
    uint32_t ticket[SIGHTS];
    uint64_t serial[SIGHTS]; /* the submission the copy is in */
} g_sight;

/* the finished ones told, oldest first */
static void sight_tell(void)
{
    if (g_sight.in == g_sight.out)
        return;
    const uint64_t done = completed();
    if (done == UINT64_MAX) /* the device is lost: nothing it wrote counts */
        return;
    for (; g_sight.out != g_sight.in && g_sight.serial[g_sight.out % SIGHTS] <= done; ++g_sight.out)
    {
        const uint32_t i = g_sight.out % SIGHTS;
        gfx_sight_told(g_sight.ticket[i], gfx_sight_lit(g_sight.cpu + (size_t)i * SIGHT_BYTES, D3D12_TEXTURE_DATA_PITCH_ALIGNMENT));
    }
}

static void sight_drop(void)
{
    if (g_sight.buf)
        ID3D12Resource_Release(g_sight.buf);
    memset(&g_sight, 0, sizeof g_sight);
}

void gfx_sight(GfxTex* t, uint32_t face, uint32_t level, uint32_t ticket)
{
    if (!g_dev || !t || level >= t->levels || face >= t->faces || t->use == GFX_USE_DEPTH || t->block || t->conv || t->texel != 4)
        return;
    uint32_t w, h;
    level_size(t, level, &w, &h);
    if (w != GFX_SIGHT_N || h != GFX_SIGHT_N)
        return;
    sight_tell();
    if (g_sight.in - g_sight.out >= SIGHTS)
        return;
    if (!g_sight.buf)
    {
        if (!(g_sight.buf = make_buffer((uint64_t)SIGHTS * SIGHT_BYTES, D3D12_HEAP_TYPE_READBACK, D3D12_RESOURCE_STATE_COPY_DEST)))
            return;
        if (FAILED(ID3D12Resource_Map(g_sight.buf, 0, NULL, (void**)&g_sight.cpu)))
        {
            sight_drop();
            return;
        }
    }
    BATCH_SETTLE(); /* (it may read what they draw into) */
    const uint32_t i = g_sight.in % SIGHTS;
    queue_readback(t, face, level, w, h, D3D12_TEXTURE_DATA_PITCH_ALIGNMENT, g_sight.buf, (uint64_t)i * SIGHT_BYTES);
    g_sight.ticket[i] = ticket, g_sight.serial[i] = pending();
    ++g_sight.in;
}
