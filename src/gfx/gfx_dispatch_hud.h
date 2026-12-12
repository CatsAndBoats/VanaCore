/* A plugin's or an addon's interface sent as few draws ([graphics.effects] hudbatch; gfx_dispatch.c includes this once, after
 * gfx_dispatch_runs.h and before quads_flush, whose run_same and run_need it uses).
 *
 * Why: an interface drawn by a plugin is hundreds of small draws from memory it brings along (...UP): XIUI+ makes 700 to
 * 1,000 a frame, a shape or a line of text each, in three or four states in all (shapes, icons, letters, their outline) taken
 * in turn. A back end's cost a draw - the pipeline, the bindings, the uniforms' copy, the upload - is the same for two
 * triangles as for thousands: 2 to 3 ms of the render thread, 160 fps down to 100 (issue 59, 2026-12-12).
 *
 * What: such a draw (hud_shaped) is kept, its triangles as a list, in one of HUD_SLOTS lots, each lot one state. A later one
 * goes into the first lot of its state that has nothing under it in the lots after: drawn earlier than it came, it changes
 * no pixel. The first, not the last: so each element's layers fall in the same lots as every other's. With none it starts a
 * lot of its own at the end. So the picture is the one the draws would have made in their order.
 * Anything else the back end is asked sends the lots first, in order (quads_flush, gfx_draw). */
#pragma once
#include <emmintrin.h>

#define HUD_SLOTS 64              /* lots kept at once */
#define HUD_BOXES 128             /* the places kept of a lot's draws; past it the last one grows */
#define HUD_MAX_BYTES (512u << 10) /* a lot's vertices at most */

static int g_hud_on = 1; /* [graphics.effects] hudbatch: on by default */
typedef struct HudLot
{
    GfxDraw d;      /* the first draw's state */
    uint32_t need;  /* the uniforms' bytes it reads (run_need) */
    uint32_t nvert; /* its vertices so far, three a triangle */
    uint8_t* bytes;
    uint32_t cap;
    uint32_t nbox;
    uint32_t state;          /* which of the states kept it has (g_hud_first) */
    float all[4];            /* where they all are, and each: x0, y0, -x1, -y1, the right and bottom turned round so that */
    float box[HUD_BOXES][4]; /* growing is a minimum and lying over a compare (hud_over) */
} HudLot;
static HudLot g_hud[HUD_SLOTS];
static uint32_t g_hud_n;                  /* lots kept, 0 none */
static uint32_t g_hud_first[HUD_SLOTS];   /* the first lot of each state kept: a draw is compared with these alone */
static uint32_t g_hud_states;
static uint32_t g_hud_kept, g_hud_sent;   /* this frame's: draws kept, the draws they went out as */

static uint32_t hud_verts(const GfxDraw* d) { return d->prim == GFX_TRIANGLELIST ? 3 * d->count : d->count + 2; }

/* A draw that can be kept: flat on the screen, from memory it brought, touching neither depth nor stencil */
static int hud_shaped(const GfxDraw* d)
{
    if (!g_hud_on || !d->hud || !d->vs.rhw || d->vs.prog || d->vs.flat || d->fs.flat || d->fill != 3 || !d->count ||
        (d->prim != GFX_TRIANGLELIST && d->prim != GFX_TRIANGLESTRIP && d->prim != GFX_TRIANGLEFAN))
        return 0;
    if (d->indices || d->ibuf || d->vertex_start || d->u.vofs || d->ninst || d->caster || d->text_shadow || d->water ||
        d->sought || d->piece || d->depth.zenable || d->depth.zwrite || d->depth.stencil || !d->data[0] || d->buf[0])
        return 0;
    for (int s = 1; s < GFX_NSTREAMS; ++s)
        if (d->data[s] || d->buf[s])
            return 0;
    const uint32_t stride = (uint32_t)d->u.stride[0], off = (uint32_t)d->u.offset[GFX_R_POSITION];
    const GfxElem* pos = &d->vs.el[GFX_R_POSITION];
    return pos->used && !pos->stream && stride >= 16 && stride <= 256 && off + 8 <= stride &&
        d->count <= HUD_MAX_BYTES / (3 * stride) && d->size[0] >= hud_verts(d) * stride;
}

/* Where d is (HudLot.box's way); 0 when that isn't known (a NaN, an infinity) */
static int hud_box(const GfxDraw* d, __m128* box)
{
    const uint32_t stride = (uint32_t)d->u.stride[0], n = hud_verts(d);
    const uint8_t* p = (const uint8_t*)d->data[0] + d->u.offset[GFX_R_POSITION];
    const __m128 turn = _mm_castsi128_ps(_mm_set_epi32((int)0x80000000u, (int)0x80000000u, 0, 0));
    __m128 b = _mm_set1_ps(1e30f);
    for (uint32_t i = 0; i < n; ++i, p += stride)
    {
        float q[2];
        memcpy(q, p, sizeof q);
        if (!gfx_finite(q[0]) || !gfx_finite(q[1]))
            return 0;
        b = _mm_min_ps(b, _mm_xor_ps(_mm_set_ps(q[1], q[0], q[1], q[0]), turn));
    }
    *box = b;
    return 1;
}

/* Whether b lies over a draw in lot l. Two that only touch share no pixel (a pixel on an edge is one side's alone) */
static int hud_over(const HudLot* l, __m128 b)
{
    /* a.x0 < b.x1, a.y0 < b.y1, -a.x1 < -b.x0, -a.y1 < -b.y0 */
    const __m128 far_side = _mm_sub_ps(_mm_setzero_ps(), _mm_shuffle_ps(b, b, _MM_SHUFFLE(1, 0, 3, 2)));
    if (_mm_movemask_ps(_mm_cmplt_ps(_mm_loadu_ps(l->all), far_side)) != 15)
        return 0;
    for (uint32_t i = 0; i < l->nbox; ++i)
        if (_mm_movemask_ps(_mm_cmplt_ps(_mm_loadu_ps(l->box[i]), far_side)) == 15)
            return 1;
    return 0;
}

/* d's triangles put after lot l's; 0 no room, nothing changed */
static int hud_put(HudLot* l, const GfxDraw* d, __m128 b)
{
    const uint32_t stride = (uint32_t)d->u.stride[0], have = l->nvert * stride, add = 3 * d->count * stride;
    if (have + add > HUD_MAX_BYTES)
        return 0;
    if (have + add > l->cap)
    {
        uint32_t cap = l->cap ? l->cap : 16384;
        while (cap < have + add)
            cap *= 2;
        uint8_t* p = (uint8_t*)realloc(l->bytes, cap);
        if (!p)
            return 0;
        l->bytes = p, l->cap = cap;
    }
    uint8_t* out = l->bytes + have;
    const uint8_t* in = (const uint8_t*)d->data[0];
    if (d->prim == GFX_TRIANGLELIST)
        memcpy(out, in, add);
    else
        for (uint32_t i = 0; i < d->count; ++i)
        {
            /* a strip's every other triangle has its first two turned round, so it's wound the same way; a fan's all start
             * at its first vertex */
            const int fan = d->prim == GFX_TRIANGLEFAN;
            const uint32_t v[3] = { fan ? 0 : i + (i & 1), fan ? i + 1 : i + 1 - (i & 1), i + 2 };
            for (int k = 0; k < 3; ++k, out += stride)
                memcpy(out, in + (size_t)v[k] * stride, stride);
        }
    l->nvert += 3 * d->count;
    _mm_storeu_ps(l->all, l->nbox ? _mm_min_ps(_mm_loadu_ps(l->all), b) : b);
    if (l->nbox < HUD_BOXES)
        _mm_storeu_ps(l->box[l->nbox++], b);
    else
        _mm_storeu_ps(l->box[HUD_BOXES - 1], _mm_min_ps(_mm_loadu_ps(l->box[HUD_BOXES - 1]), b));
    return 1;
}

/* the lots, sent in their order */
static void hud_flush(void)
{
    const uint32_t n = g_hud_n;
    g_hud_n = 0;
    g_hud_sent += n;
    for (uint32_t i = 0; i < n; ++i)
    {
        HudLot* l = &g_hud[i];
        l->d.prim = GFX_TRIANGLELIST, l->d.count = l->nvert / 3;
        l->d.data[0] = l->bytes, l->d.size[0] = l->nvert * (uint32_t)l->d.u.stride[0];
        l->d.cpu[0] = l->bytes, l->d.cpu_size[0] = l->d.size[0];
        g_backend->draw(&l->d);
    }
}

/* Which of the states kept d has: its place in g_hud_first, g_hud_states for a new one */
static uint32_t hud_state(const GfxDraw* d)
{
    uint32_t i = 0;
    while (i < g_hud_states && !run_same(&g_hud[g_hud_first[i]].d, d, g_hud[g_hud_first[i]].need))
        ++i;
    return i;
}

/* d kept (1), in the lot of its state or the first of a new one; 0 not one to keep: the caller sends the lots and draws it */
static int hud_take(const GfxDraw* d)
{
    __m128 b;
    if (!hud_shaped(d) || !hud_box(d, &b))
        return 0;
    /* places compare only where the same pixels are the same numbers: one viewport and one mapping onto it for every lot (an
     * element moved or scaled in the HUD Manager has its own) */
    if (g_hud_n && (memcmp(g_hud[0].d.vp, d->vp, sizeof d->vp) || memcmp(g_hud[0].d.u.vp, d->u.vp, sizeof d->u.vp)))
        hud_flush();
    if (!g_hud_n)
        g_hud_states = 0;
    uint32_t state = hud_state(d);
    HudLot* in = NULL;
    for (uint32_t i = g_hud_n; i-- > 0;)
    {
        if (g_hud[i].state == state)
            in = &g_hud[i];
        if (hud_over(&g_hud[i], b))
            break; /* not before this one */
    }
    if (in && hud_put(in, d, b))
    {
        ++g_hud_kept;
        return 1;
    }
    if (g_hud_n == HUD_SLOTS)
        hud_flush(), state = g_hud_states = 0;
    if (!g_hud_n)
        quads_flush(); /* the quads, glyphs and characters' draws kept before it go first */
    HudLot* l = &g_hud[g_hud_n];
    l->nvert = l->nbox = 0;
    if (!hud_put(l, d, b))
        return 0;
    l->need = run_need(d);
    memcpy(&l->d, d, offsetof(GfxDraw, u) + l->need);
    memcpy(l->d.tex, d->tex, sizeof(GfxDraw) - offsetof(GfxDraw, tex));
    l->state = state;
    if (state == g_hud_states)
        g_hud_first[g_hud_states++] = g_hud_n;
    ++g_hud_n, ++g_hud_kept;
    return 1;
}

/* A frame's end: the counts, and a line in the log now and then while draws are being joined (three a session at most) */
static void hud_frame(void)
{
    static uint32_t frames, kept, sent, said;
    kept += g_hud_kept, sent += g_hud_sent;
    g_hud_kept = g_hud_sent = 0;
    if (++frames < 3600)
        return;
    if (kept > sent && said < 3)
    {
        rt_log("[recomp] gfx: hudbatch: %u of the plugins' and addons' draws a frame sent as %u\n", kept / frames, sent / frames);
        ++said;
    }
    frames = kept = sent = 0;
}
