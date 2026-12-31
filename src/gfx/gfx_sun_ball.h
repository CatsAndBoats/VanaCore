/* A moving caster's bounds: gfx_d3d12.c and gfx_d3d11.c include this before they record their casters. It is no file of its own.
 *
 * The sun's maps keep no place for what moves - characters' parts, effects' models, made again each frame - so none of it was
 * ever culled: every one went into the far map, the middle one and the sharp one alike, wherever it stood. In a crowd that was
 * most of the maps' work: Lower Jeuno's home point, about 2,200 of the scene's 2,400 draws a crowd's, some 7,400 drawn again
 * into the maps a frame, half a microsecond each on the render thread (2026-12-11). A ball round each one lets every map cull it
 * by its own footprint, and the wider maps leave out what a map inside them covers (gfx_sun_inner.h). */
#pragma once

#include "gfx_bytes.h"

/* vertices looked at for a ball: spread evenly over the draw's, the last among them */
#define BALL_SAMPLES 32

/* the largest scale of a draw's world-view transform (a row's or a column's length: the view is rigid, so the world's), or 0 */
static float ball_scale(const float* m)
{
    float most = 0.0f;
    for (int i = 0; i < 3; ++i)
    {
        const float row = m[i * 4] * m[i * 4] + m[i * 4 + 1] * m[i * 4 + 1] + m[i * 4 + 2] * m[i * 4 + 2];
        const float col = m[i] * m[i] + m[4 + i] * m[4 + i] + m[8 + i] * m[8 + i];
        if (row > most)
            most = row;
        if (col > most)
            most = col;
    }
    most = sqrtf(most);
    return gfx_finite(most) ? most : 0.0f;
}

/* the least and the greatest of the positions looked at for a ball: up to BALL_SAMPLES of the n at p, stride bytes apart, every
 * step-th and the last. Compared in line: the CRT's fminf and fmaxf are calls MSVC doesn't inline, some 200 of them a draw and a
 * crowd's 2,200 draws a frame, 1.7 ms of the render thread (Lower Jeuno, 2026-12-12). A NaN is left out, as theirs left it (minps and
 * maxps give their second value when either is one) */
static void ball_box(const uint8_t* p, uint32_t n, uint32_t stride, uint32_t step, float lo[3], float hi[3])
{
#ifdef GFX_BYTES_SSE
    __m128 a = _mm_set1_ps(1e30f), b = _mm_set1_ps(-1e30f);
#endif
    for (uint32_t i = 0;; i += step)
    {
        const uint32_t v = i < n ? i : n - 1u;
        const uint8_t* at = p + (size_t)v * stride;
#ifdef GFX_BYTES_SSE
        /* (12 bytes, no more: the last vertex may be the last of the game's memory) */
        const __m128 q = _mm_movelh_ps(_mm_castsi128_ps(_mm_loadl_epi64((const __m128i*)at)), _mm_load_ss((const float*)(at + 8)));
        a = _mm_min_ps(q, a), b = _mm_max_ps(q, b);
#else
        float q[3];
        memcpy(q, at, sizeof q);
        for (int j = 0; j < 3; ++j)
        {
            if (q[j] < lo[j])
                lo[j] = q[j];
            if (q[j] > hi[j])
                hi[j] = q[j];
        }
#endif
        if (v == n - 1u)
            break;
    }
#ifdef GFX_BYTES_SSE
    float t[4];
    _mm_storeu_ps(t, a), memcpy(lo, t, 12);
    _mm_storeu_ps(t, b), memcpy(hi, t, 12);
#endif
}

/* The box of every vertex of a model the game keeps in a buffer of its own and an effect moves whole (GfxDraw.mover: a ride's land and
 * track, a door), found once and kept: by where it lies and how many it has, and four of its vertices, since a freed buffer's place is
 * used again. A ride's land is one draw of 26,000 vertices and 680 yalms: the 32 looked at of it missed 30 yalms of its edge, and it
 * went out of the water's mirror and the sun's maps while that edge was in the picture (2026-12-30) */
#define BALL_KEPT 4096u /* (a power of two; a ride has some 3,600 draws. Two that share a place find theirs again each time) */
static struct { const uint8_t* p; uint32_t n, stride, sum; float lo[3], hi[3]; } g_ball_kept[BALL_KEPT];

static void ball_box_kept(const uint8_t* p, uint32_t n, uint32_t stride, float lo[3], float hi[3])
{
    uint32_t sum = 2166136261u;
    for (uint32_t i = 0; i < 4u; ++i)
    {
        uint32_t w[3];
        memcpy(w, p + (size_t)((uint64_t)(n - 1u) * i / 3u) * stride, sizeof w);
        for (int j = 0; j < 3; ++j)
            sum = (sum ^ w[j]) * 16777619u;
    }
    const uint32_t at = (uint32_t)(((uintptr_t)p >> 4) * 2654435761u) >> 20;
    if (g_ball_kept[at].p != p || g_ball_kept[at].n != n || g_ball_kept[at].stride != stride || g_ball_kept[at].sum != sum)
    {
        ball_box(p, n, stride, 1u, lo, hi);
        g_ball_kept[at].p = p, g_ball_kept[at].n = n, g_ball_kept[at].stride = stride, g_ball_kept[at].sum = sum;
        memcpy(g_ball_kept[at].lo, lo, 12), memcpy(g_ball_kept[at].hi, hi, 12);
        return;
    }
    memcpy(lo, g_ball_kept[at].lo, 12), memcpy(hi, g_ball_kept[at].hi, 12);
}

/* The ball of a fixed-function draw's vertices (ball: its centre through the draw's own transform, clip space, as caster_at takes
 * a fixed caster's first vertex; *radius in world units, a tenth and a quarter unit spare for the vertices between the ones looked
 * at). 0 where there's none: a vertex shader's (it would have to be run for each vertex looked at), no position the CPU has, a
 * transform with no size. Both back ends' (gfx_d3d12.c, gfx_d3d11.c caster_ball) */
static int draw_ball(const GfxDraw* d, float ball[4], float* radius)
{
    const GfxElem* pe = &d->vs.el[GFX_R_POSITION];
    if (d->vs.prog || d->vs.rhw || !pe->used || pe->stream >= GFX_NSTREAMS || (pe->type != GFX_FLOAT3 && pe->type != GFX_FLOAT4))
        return 0;
    const uint8_t* p = (const uint8_t*)d->cpu[pe->stream];
    const uint32_t bytes = d->cpu_size[pe->stream], stride = (uint32_t)d->u.stride[pe->stream];
    const int32_t at = d->u.offset[GFX_R_POSITION];
    if (!p || !stride || at < 0 || bytes < (uint32_t)at + 12u)
        return 0;
    const float scale = ball_scale(d->u.wv);
    if (!(scale > 1e-4f))
        return 0;
    const uint32_t n = (bytes - (uint32_t)at - 12u) / stride + 1u, step = n > BALL_SAMPLES ? n / BALL_SAMPLES : 1u;
    float lo[3] = { 1e30f, 1e30f, 1e30f }, hi[3] = { -1e30f, -1e30f, -1e30f };
    if (d->mover && step > 1u)
        ball_box_kept(p + at, n, stride, lo, hi);
    else
        ball_box(p + at, n, stride, step, lo, hi);
    float o[3], r2 = 0.0f;
    for (int j = 0; j < 3; ++j)
        o[j] = 0.5f * (lo[j] + hi[j]), r2 += 0.25f * (hi[j] - lo[j]) * (hi[j] - lo[j]);
    const float r = sqrtf(r2) * scale;
    if (!gfx_finite(o[0]) || !gfx_finite(o[1]) || !gfx_finite(o[2]) || !gfx_finite(r))
        return 0;
    const float* m = d->u.wvp; /* the fixed function's mul(u.wvp, P), as clip_eval runs it */
    for (int j = 0; j < 4; ++j)
        ball[j] = o[0] * m[j] + o[1] * m[4 + j] + o[2] * m[8 + j] + m[12 + j];
    *radius = r * 1.1f + 0.25f;
    return 1;
}

/* a caster's ball's centre in the world, from this frame's camera (as caster_at a fixed caster's first vertex); 0 none */
static int ball_at(const Caster* c, const float* clip_world, float at[3])
{
    if (!c->has_ball)
        return 0;
    float w[4];
    for (int j = 0; j < 4; ++j)
        w[j] = c->ball[0] * clip_world[j] + c->ball[1] * clip_world[4 + j] + c->ball[2] * clip_world[8 + j] + c->ball[3] * clip_world[12 + j];
    if (!(fabsf(w[3]) > 1e-20f))
        return 0;
    for (int j = 0; j < 3; ++j)
        at[j] = w[j] / w[3];
    return gfx_finite(at[0]) && gfx_finite(at[1]) && gfx_finite(at[2]);
}

/* What a moving caster's image in the water's mirror is culled by (mirror_view, mirror_unseen; gfx_d3d12_mirror.h,
 * gfx_d3d11_mirror.h): the scene's view's four sides (planes in the world, each its normal into the view and its offset) and the
 * water's level */
typedef struct
{
    float side[4][4];
    float level;
} MirrorView;

/* the sides of the scene's view (vp: its view times its projection, row vectors; clip x = -w..w, y the same) */
static void mirror_view(MirrorView* mv, const float* vp, float level)
{
    for (int i = 0; i < 4; ++i)
    {
        const int c = i >> 1;
        const float sg = (i & 1) ? -1.0f : 1.0f; /* w + x, w - x, w + y, w - y */
        float* p = mv->side[i];
        for (int j = 0; j < 4; ++j)
            p[j] = vp[j * 4 + 3] + sg * vp[j * 4 + c];
        const float n = sqrtf(p[0] * p[0] + p[1] * p[1] + p[2] * p[2]);
        for (int j = 0; j < 4; ++j)
            p[j] = n > 1e-20f ? p[j] / n : 0.0f;
    }
    mv->level = level;
}

/* A moving caster (with its ball) the mirror can't show: wholly under the water, or its image - the ball mirrored about the
 * level - past a side of the camera's view. The mirror is drawn through the camera mirrored, into a target the water reads at
 * its own pixel's place (moved by the waves, but clamped inside it), so nothing past the view's sides is ever read. It drew the
 * whole crowd round the camera again, the half behind it too (Lower Jeuno's home point, about 1.9 ms of the render thread,
 * 2026-12-11). The zone's casters stand where their first vertex is, no bound: those go by the reach alone */
static int mirror_unseen(const Caster* cs, const float* clip_world, const MirrorView* mv)
{
    float at[3];
    if (!ball_at(cs, clip_world, at))
        return 0;
    const float r = cs->ball_r;
    if (at[1] - r > mv->level) /* (the world's up is -y: past the level, under the water) */
        return 1;
    const float im[3] = { at[0], 2.0f * mv->level - at[1], at[2] };
    for (int i = 0; i < 4; ++i)
        if (im[0] * mv->side[i][0] + im[1] * mv->side[i][1] + im[2] * mv->side[i][2] + mv->side[i][3] < -r)
            return 1;
    return 0;
}

#define MIRROR_SLACK 60.0f /* a caster with no ball stands where its first vertex is: this much farther than the reach it may still reach in */
static int caster_at(const Caster* c, const float* clip_world, float at[3]); /* gfx_sun_cache.h, gfx_d3d11_suncells.h */

/* 1: a caster lies wholly past the mirror's reach (0: no reach, everything's drawn) of cam: its ball, else its first vertex. By the
 * first vertex alone a ride's land was out of the water until the train came near that one corner of it, up to 660 yalms from the
 * shore beside the train: its islands had no reflection, and then all at once did (2026-12-30) */
static int mirror_far(const Caster* cs, const float* clip_world, const float cam[3], float reach)
{
    float at[3], r = cs->ball_r;
    if (!(reach > 0.0f))
        return 0;
    if (!ball_at(cs, clip_world, at))
    {
        if (!caster_at(cs, clip_world, at))
            return 0;
        r = MIRROR_SLACK;
    }
    const float dx = at[0] - cam[0], dy = at[1] - cam[1], dz = at[2] - cam[2];
    return dx * dx + dy * dy + dz * dz > (reach + r) * (reach + r);
}
