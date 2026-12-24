/* The visibility probes' answers (gfx_shared.h gfx_sight_told, gfx_sight_take): one thread adds, one takes. An include unit of
 * gfx_shared.c: it is no file of its own. */
#pragma once

#define SIGHT_TOLD 1024u /* a power of two */
static uint32_t g_sight_told[SIGHT_TOLD];
static volatile LONG g_sight_in, g_sight_out;

void gfx_sight_told(uint32_t ticket, int lit)
{
    const uint32_t in = (uint32_t)g_sight_in;
    if (in - (uint32_t)InterlockedCompareExchange(&g_sight_out, 0, 0) >= SIGHT_TOLD)
        return;
    g_sight_told[in & (SIGHT_TOLD - 1)] = ticket << 1 | (lit != 0);
    InterlockedExchange(&g_sight_in, (LONG)(in + 1));
}

uint32_t gfx_sight_take(uint32_t* out, uint32_t most)
{
    uint32_t at = (uint32_t)g_sight_out, n = 0;
    const uint32_t in = (uint32_t)InterlockedCompareExchange(&g_sight_in, 0, 0);
    while (at != in && n < most)
        out[n++] = g_sight_told[at++ & (SIGHT_TOLD - 1)];
    if (n)
        InterlockedExchange(&g_sight_out, (LONG)at);
    return n;
}

int gfx_sight_lit(const uint8_t* p, uint32_t row)
{
    for (uint32_t y = 0; y < GFX_SIGHT_N; y += 2)
        for (uint32_t x = 0; x < GFX_SIGHT_N; x += 2)
            if (p[y * row + 4 * x] & 0x80)
                return 1;
    return 0;
}
