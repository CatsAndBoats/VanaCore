/* gfx_d3d12_many.h: an include unit of gfx_d3d12.c (in its scope: gfx_now_ns), no file of its own. A frame of very many effects.
 *
 * Each of the game's additive effects is drawn again for the light it gives (el_emit: once, and once more for a spell's on a
 * character, a lantern's or a dimmed one) and twice for the reflections (gfx_d3d12_rtfx.h). A boss's pillars are some 1,200 more
 * draws a frame, each over much of the screen, so what they cost the GPU is the pixels: a player's stats (2026-12-21, an RTX 5070,
 * DLSS from 1485x835), 50 fps to 10 at each pulse, "the game's interface draws, and the rest" 1.1 to 41 ms and the reflections'
 * lay-over 0.8 to 14.5. Drawn together since 2026-12-08 (gfx_d3d12_mobatch.h), the redraws no longer switched targets, but
 * covered as many pixels. Both copies are only read blurred or by a ray, so with more than FX_MANY of them in a frame they're
 * drawn at half their size each way, a quarter of the pixels, till FX_MANY_NS after the last such frame: the pulses come every
 * few seconds, and the targets aren't made again for each. */
#pragma once

#define FX_MANY 256
#define FX_MANY_NS 30000000000ull

static uint64_t g_fx_many_till; /* when the copies go back to their own size */

/* n effects were drawn again in a frame */
static void fx_many_note(uint32_t n)
{
    if (n > FX_MANY)
        g_fx_many_till = gfx_now_ns() + FX_MANY_NS;
}

/* The copies' size each way, of their own */
static float fx_many_scale(void) { return g_fx_many_till && gfx_now_ns() < g_fx_many_till ? 0.5f : 1.0f; }
