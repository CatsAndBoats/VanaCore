/* Draws alike sent as one ([graphics.effects] charbatch; gfx_dispatch.c includes this once, before quads_flush).
 *
 * Why: FFXI draws a character a few triangles at a time - a draw for each run of triangles of each material of each mesh of
 * each piece of gear - and sets the same state again before each. Lower Jeuno's home point (2026-12-12): 1,785 of the frame's
 * 3,833 draws the characters', 54 triangles apiece, many of them alike in everything but which triangles: the same buffers,
 * textures, material, lights and transforms. A back end's cost a draw - the pipeline, the
 * bindings, the uniforms' copy, the vertices' upload, the caster kept for the sun's maps and drawn again into each - is the
 * same for 5 triangles as for 5,000, and each of those draws uploaded its own span of the mesh's vertices, most of them the
 * span before's again.
 *
 * What: an indexed triangle list handed over by gfx_draw_run is kept, not drawn. A later one joins it when it's the same
 * draw but for its indices and its span of the same buffers: its indices go after the kept ones' (where they follow them in
 * the game's memory, nothing is copied), the span grows to hold both. Anything else - a draw by gfx_draw, any other call here
 * (quads_flush) - sends what's kept first, in the order it came.
 *
 * RUN_SLOTS draws are kept at once, because the game draws a mesh's runs of triangles in turn with its mirrored half's (a
 * body is modelled as one side; the other is the same runs from a second vertex buffer): A B A B, never two alike in a row
 * (with one kept, 1,306 draws a frame went out as 1,253). That puts a later A before an earlier B, so only draws whose
 * order doesn't show are kept beside one another (run_free: opaque, tested against the depth and written to it). A blended
 * one is kept alone and joined only by the very next draw, so the back end sees those in the game's order.
 *
 * A kept draw reads the game's memory when it's sent, not when it came: gfx_draw_run is for draws from buffers that stay as
 * they are till then (d3d8_runs.h run_draw: the bound vertex and index buffers' own memory; a lock of any buffer sends what's
 * kept, gfx_kept_flush), never for memory a draw brought with it. */
#pragma once

#include "gfx_bytes.h"

#define RUN_MAX_INDICES (1u << 20) /* a kept draw's indices at most */

#define RUN_SLOTS 8                 /* draws kept at once */

static int g_runs_on = 1; /* [graphics.effects] charbatch: on by default */
typedef struct Run
{
    GfxDraw d;      /* the first draw's, its span and count grown as the others join */
    uint32_t n;     /* draws kept in it */
    uint32_t need;  /* the uniforms' bytes the draw reads (run_need) */
    uint32_t nidx;  /* its indices so far */
    int copied;     /* they're in bytes (0: still where the first draw's are, the others' after them there) */
    uint8_t* bytes;
    uint32_t cap;
} Run;
static Run g_run[RUN_SLOTS]; /* the kept draws, in the order their first came */
static uint32_t g_run_n;     /* how many are kept, 0 none */
static int g_run_free;       /* they're draws whose order doesn't show (run_free); 0 one alone, whose does */
static uint32_t g_runs_kept, g_runs_sent; /* this frame's: draws kept, the draws they went out as */
/* why a draw wasn't joined, counted since the start (read with a debugger; nothing prints them): every kept draw of another
 * state, one of another buffer or span, RUN_SLOTS kept already */
static uint32_t g_runs_new, g_runs_apart, g_runs_full, g_runs_ordered; /* (... and draws kept whose order shows) */

static void quads_flush(void);

/* the uniforms' bytes a draw reads (d3d8.c build_draw fills no more; gfx_d3d12_batch.h batch_need) */
static uint32_t run_need(const GfxDraw* d)
{
    if (d->fs.prog)
        return sizeof(GfxU);
    if (d->vs.prog)
        return offsetof(GfxU, psc);
    return (uint32_t)(offsetof(GfxU, light) + (size_t)d->vs.nlights * sizeof(GfxLight));
}

/* A draw that can be kept: a list of triangles through indices, its vertices where the CPU has them (cpu) and nowhere else */
static int run_shaped(const GfxDraw* d)
{
    if (d->prim != GFX_TRIANGLELIST || !d->indices || !d->count || d->count > RUN_MAX_INDICES / 3 ||
        (d->index_size != 2 && d->index_size != 4) || d->vertex_start || d->ninst || d->text_shadow)
        return 0;
    for (int s = 0; s < GFX_NSTREAMS; ++s)
        if (d->data[s] && (d->buf[s] || d->data[s] != d->cpu[s] || d->size[s] != d->cpu_size[s]))
            return 0;
    return 1;
}

/* A draw whose place among the others doesn't show in the picture: opaque, tested against the depth nearer-wins and written
 * to it (the nearest of them is what's left at a pixel, whichever came first; at the very same depth it's the later one, but
 * the game draws no opaque part of a character twice over itself in another state: none of 1,783 in a frame), its stencil unread and either left or set
 * (D3DCMP_LESS 2, LESSEQUAL 4, ALWAYS 8; D3DSTENCILOP_KEEP 1, REPLACE 3) */
static int run_free(const GfxDraw* d)
{
    const GfxDepthKey* z = &d->depth;
    if (d->pipe.blend || !z->zenable || !z->zwrite || (z->zfunc != 2 && z->zfunc != 4))
        return 0;
    return !z->stencil || (z->sfunc == 8 && z->sfail == 1 && z->szfail == 1 && (z->spass == 1 || z->spass == 3));
}

/* The same draw but for its indices (indices, ibuf, ibuf_off: a static index buffer is where the game keeps them, and whether a
 * draw is handed it turns on where in it they start, d3d8.c draw_packet), its count and its span of the buffers (data, size,
 * cpu, cpu_size, buf_off, u.vofs). The
 * keys are zeroed then filled, the samplers padded by hand, GfxU all numbers (gfx.h): byte compares hold. From tex to vp is
 * every binding and flag a draw carries, the caster pass's piece among them */
static int run_same(const GfxDraw* a, const GfxDraw* b, uint32_t need)
{
    return a->cull == b->cull && gfx_bytes_same(a->tex, b->tex, offsetof(GfxDraw, data) - offsetof(GfxDraw, tex)) &&
        gfx_bytes_same(&a->vs, &b->vs, sizeof a->vs) && gfx_bytes_same(&a->fs, &b->fs, sizeof a->fs) &&
        !memcmp(&a->pipe, &b->pipe, sizeof a->pipe) && !memcmp(&a->depth, &b->depth, sizeof a->depth) &&
        a->vs_tokens == b->vs_tokens && a->ps_tokens == b->ps_tokens && !memcmp(a->buf, b->buf, sizeof a->buf) &&
        a->index_size == b->index_size && !memcmp(a->anchor, b->anchor, sizeof a->anchor) &&
        a->text_alpha == b->text_alpha && gfx_bytes_same(&a->u, &b->u, offsetof(GfxU, vofs)) &&
        gfx_bytes_same(a->u.pad0, b->u.pad0, need - offsetof(GfxU, pad0));
}

/* where vertex 0 of stream s would be: the same in two draws from one buffer bound the same way (u.vofs is minus the
 * draw's first vertex, d3d8.c draw_packet) */
static uintptr_t run_base(const GfxDraw* d, int s)
{
    return (uintptr_t)d->cpu[s] + (uintptr_t)((intptr_t)d->u.vofs * (intptr_t)d->u.stride[s]);
}

/* room in r for `bytes` of indices; 0 none (the draw is kept on its own) */
static int run_room(Run* r, uint32_t bytes)
{
    if (bytes <= r->cap)
        return 1;
    uint32_t cap = r->cap ? r->cap : 16384;
    while (cap < bytes)
        cap *= 2;
    uint8_t* p = (uint8_t*)realloc(r->bytes, cap);
    if (!p)
        return 0;
    r->bytes = p, r->cap = cap;
    return 1;
}

/* d joined to the kept draw r: 1 done; 0 it isn't the same draw, -1 it's from another buffer or span, or its indices can't
 * follow r's (nothing changed). The buffers first: a mesh's other half is the same draw but for its buffer, every other draw of a
 * character's, and was found out after its every byte had been compared */
static int run_join(Run* r, const GfxDraw* d)
{
    GfxDraw* k = &r->d;
    if (r->nidx + 3 * d->count > RUN_MAX_INDICES)
        return -1;
    for (int s = 0; s < GFX_NSTREAMS; ++s)
    {
        if (!k->cpu[s] != !d->cpu[s] || !k->data[s] != !d->data[s])
            return -1;
        if (!k->cpu[s])
            continue;
        if (run_base(k, s) != run_base(d, s))
            return -1;
        /* a static buffer's: the same place in it too (it is, with the base the same: held to all the same) */
        const int64_t stride = k->u.stride[s];
        if (k->buf[s] && (int64_t)k->buf_off[s] + k->u.vofs * stride != (int64_t)d->buf_off[s] + d->u.vofs * stride)
            return -1;
    }
    if (!run_same(k, d, r->need))
        return 0;
    const uint32_t have = r->nidx * k->index_size, add = 3 * d->count * k->index_size;
    /* its indices right after the kept ones in the game's memory (and in the same static buffer, where the kept draw is drawn
     * from one): nothing is copied. Else both are copied and the draw is one with its indices brought along, as a draw from
     * a buffer the game rewrites is: the back end uploads them, and takes it for a caster that moves (a character is) */
    const int follows = !r->copied && (const uint8_t*)d->indices == (const uint8_t*)k->indices + have &&
        (!k->ibuf || (d->ibuf == k->ibuf && d->ibuf_off == k->ibuf_off + have));
    if (!follows)
    {
        if (!run_room(r, have + add))
            return -1;
        if (!r->copied)
            memcpy(r->bytes, k->indices, have), r->copied = 1, k->ibuf = NULL, k->ibuf_off = 0;
        memcpy(r->bytes + have, d->indices, add);
    }
    for (int s = 0; s < GFX_NSTREAMS; ++s)
    {
        if (!k->cpu[s])
            continue;
        const uint8_t *a0 = (const uint8_t*)k->cpu[s], *a1 = a0 + k->cpu_size[s];
        const uint8_t *b0 = (const uint8_t*)d->cpu[s], *b1 = b0 + d->cpu_size[s];
        const uint8_t *lo = b0 < a0 ? b0 : a0, *hi = b1 > a1 ? b1 : a1;
        k->cpu[s] = lo, k->cpu_size[s] = (uint32_t)(hi - lo);
        if (k->data[s])
            k->data[s] = lo, k->size[s] = (uint32_t)(hi - lo);
        if (k->buf[s] && d->buf_off[s] < k->buf_off[s])
            k->buf_off[s] = d->buf_off[s];
    }
    if (d->u.vofs > k->u.vofs) /* (minus the first vertex: the greater is the earlier one) */
        k->u.vofs = d->u.vofs;
    r->nidx += 3 * d->count;
    r->n++;
    return 1;
}

/* the kept draws, sent in the order their first came */
static void run_flush(void)
{
    const uint32_t n = g_run_n;
    g_run_n = 0;
    for (uint32_t i = 0; i < n; ++i)
    {
        Run* r = &g_run[i];
        g_runs_kept += r->n, g_runs_sent++;
        r->d.count = r->nidx / 3;
        if (r->copied)
            r->d.indices = r->bytes;
        g_backend->draw(&r->d);
    }
}

/* d kept (1), joined to a kept draw or the first of a new one; 0 not one to keep: the caller draws it */
static int run_take(const GfxDraw* d)
{
    if (!g_runs_on || !run_shaped(d))
        return 0;
    const int loose = run_free(d);
    g_runs_ordered += !loose;
    if (g_run_n && loose == g_run_free)
    {
        /* (one whose order shows: the draw before it alone, the only one kept) */
        int apart = 0;
        for (uint32_t i = 0; i < g_run_n; ++i)
        {
            const int j = run_join(&g_run[i], d);
            if (j > 0)
                return 1;
            apart |= j < 0;
        }
        if (apart)
            ++g_runs_apart;
        else
            ++g_runs_new;
    }
    if (!loose || !g_run_free || g_run_n == RUN_SLOTS)
    {
        g_runs_full += g_run_n == RUN_SLOTS;
        quads_flush();
    }
    else if (!g_run_n)
        quads_flush(); /* the interface's quads and glyphs kept before it go first */
    Run* r = &g_run[g_run_n++];
    g_run_free = loose;
    /* (as build_draw fills it: the uniforms up to the ones the draw reads, gfx.h) */
    r->need = run_need(d);
    memcpy(&r->d, d, offsetof(GfxDraw, u) + r->need);
    gfx_bytes_copy(r->d.tex, d->tex, sizeof(GfxDraw) - offsetof(GfxDraw, tex));
    r->n = 1, r->nidx = 3 * d->count, r->copied = 0;
    return 1;
}

/* A frame's end: the counts, and a line in the log now and then while draws are being joined (five a session at most) */
static void runs_frame(void)
{
    static uint32_t frames, kept, sent, said;
    kept += g_runs_kept, sent += g_runs_sent;
    g_runs_kept = g_runs_sent = 0;
    if (++frames < 3600)
        return;
    if (kept > sent && said < 5)
    {
        rt_log("[recomp] gfx: charbatch: %u of the characters' draws a frame sent as %u\n", kept / frames, sent / frames);
        ++said;
    }
    frames = kept = sent = 0;
}
