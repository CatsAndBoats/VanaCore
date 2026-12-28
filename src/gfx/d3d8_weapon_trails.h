/* The kinds of trail a weapon can leave (vana.world.trail's style): an include unit of d3d8_weapon_fx.h, after its shapes. It uses that
 * file's statics and is no file of its own.
 *
 * A trail is a sheet from where the blade was to where it is: across it the blade, from the hand (0) to the tip (1), and along it how
 * far the tip has come (yalms). What's torn or brushed is a picture made here, once, laid along that way, so a stroke stays where the
 * blade left it, and it's eaten away as it ages: the picture's alpha less the vertex's, times 4 (wfx_worn). Nothing of a trail comes
 * from a file. */
#pragma once

#define WFX_LANES 9
#define WFX_PICTURE_W 256u /* a picture's size: along the way, which it repeats in, and across the blade */
#define WFX_PICTURE_H 64u
#define WFX_PICTURE_MOST 512u /* the motes' is wider (d3d8_weapon_motes.h) */
#define WFX_PICTURE_MIPS 5u
#define WFX_FLAME_LONG 2.6f /* yalms of the way to a whole picture: kRound (weaponfx.cpp) is a whole number of each */
#define WFX_BRUSH_LONG 4.0f
#define WFX_BRUSH_WIDE 1.2f /* a brush's strokes go this far, in blades: its outer one is past the tip */

/* A place along a trail as the core gives it, taken apart */
typedef struct WfxAcross
{
    const float *grip, *tip;
    float blade[3];
    float rgba[4]; /* its colour, and how much of a trail there is: the swing's speed, the fog */
    float way, age; /* how far the tip had come there, yalms; 0 new to 1 gone */
} WfxAcross;

static void wfx_across(WfxAcross* o, const WfxEye* e, const float* a, float times)
{
    o->grip = a, o->tip = a + 3;
    for (int c = 0; c < 3; ++c)
        o->blade[c] = a[3 + c] - a[c];
    wfx_rgba(o->rgba, a + 6, times);
    o->rgba[3] *= wfx_clear(e, a + 3);
    o->way = a[7], o->age = saturate_f(a[8]);
}

static void wfx_whiter(float o[4], const float rgba[4], float white, float bright)
{
    const float top = gfx_maxf(rgba[0], gfx_maxf(rgba[1], rgba[2]));
    for (int c = 0; c < 3; ++c)
        o[c] = (rgba[c] + (top - rgba[c]) * white) * bright;
    o[3] = rgba[3];
}

/* ---- plain light: Soft and Edge ---- */

typedef struct WfxLook
{
    int n;
    float at[WFX_LANES], ink[WFX_LANES], white[WFX_LANES]; /* along the blade: how bright, and how near white */
    float fade;                                            /* how it goes with its age: 1 evenly, more sooner */
} WfxLook;

/* faint by the hand and bright at the tip */
static const WfxLook WFX_SOFT = { 5, { 0.0f, 0.4f, 0.8f, 0.97f, 1.02f }, { 0.0f, 0.22f, 0.65f, 1.0f, 0.0f }, { 0.0f }, 1.5f };
/* a clear sheet as wide as the blade is long, with a thin bright rim */
static const WfxLook WFX_EDGE = { 7, { 0.0f, 0.05f, 0.6f, 0.955f, 0.985f, 1.0f, 1.012f }, { 0.0f, 0.10f, 0.20f, 0.36f, 1.0f, 1.0f, 0.0f },
                                  { 0.0f, 0.0f, 0.0f, 0.0f, 0.55f, 0.55f, 0.2f }, 0.9f };
/* ... that rim on a mirror, with a sheen along its middle */
static const WfxLook WFX_RIM = { 7, { 0.30f, 0.52f, 0.60f, 0.78f, 0.965f, 0.985f, 1.0f }, { 0.0f, 0.16f, 0.16f, 0.0f, 0.10f, 0.9f, 0.9f },
                                 { 0.8f, 0.8f, 0.8f, 0.8f, 0.6f, 0.6f, 0.6f }, 0.9f };

static void wfx_light_trail(const WfxEye* e, const WfxLook* look, const float (*a)[VANACORE_GFX_TRAIL_FLOATS], uint32_t n, float times, float share)
{
    float was[WFX_LANES][4];
    for (uint32_t i = 0; i < n; ++i)
    {
        WfxAcross at;
        float now[WFX_LANES][4], ink[4];
        wfx_across(&at, e, a[i], times);
        const float left = share * powf(1.0f - at.age, look->fade);
        for (int k = 0; k < look->n; ++k)
        {
            wfx_whiter(ink, at.rgba, look->white[k], 1.0f);
            wfx_at(now[k], at.grip, at.blade, look->at[k], NULL, 0.0f, wfx_ink(ink, look->ink[k] * left));
        }
        for (int k = 0; i && k + 1 < look->n; ++k)
            wfx_quad(was[k], was[k + 1], now[k + 1], now[k]);
        memcpy(was, now, sizeof was);
    }
}

/* ---- Stars: points of light left hanging along the way ---- */

static float wfx_chance(uint32_t n, uint32_t which) /* 0 to 1, the same each time */
{
    uint32_t h = n * 2654435761u ^ (which + 1u) * 1597334677u;
    h = (h ^ h >> 15) * 2246822519u, h = (h ^ h >> 13) * 3266489917u;
    return (float)((h ^ h >> 16) & 0xFFFFFF) / 16777215.0f;
}

static void wfx_star(const WfxEye* e, const WfxAcross* at, uint32_t id, float share)
{
    const float where = 1.06f - 0.75f * wfx_chance(id, 0) * wfx_chance(id, 1), big = wfx_chance(id, 2);
    const float shimmer = 0.62f + 0.38f * sinf(at->age * (9.0f + 10.0f * wfx_chance(id, 3)) + 6.2831853f * wfx_chance(id, 4));
    const float left = share * shimmer * (1.0f - at->age * at->age), r = (0.010f + 0.022f * big * big) * (1.0f - 0.4f * at->age);
    float m[VANACORE_GFX_BEAM_FLOATS] = { 0 }, ink[4], p[3];
    for (int c = 0; c < 3; ++c) /* (they drift apart a little, and down: the height runs down) */
        p[c] = at->grip[c] + at->blade[c] * where + (0.16f * (wfx_chance(id, 5 + (uint32_t)c) - 0.5f) + (c == 1 ? 0.10f : 0.0f)) * at->age;
    wfx_whiter(ink, at->rgba, 0.75f, 1.0f);
    uint32_t whole = wfx_ink(ink, left), none = wfx_ink(ink, 0.0f);
    memcpy(m, p, 12), memcpy(m + 3, p, 12);
    m[6] = m[7] = r, m[9] = 0.35f;
    memcpy(m + 10, &whole, 4), memcpy(m + 11, &whole, 4);
    wfx_beam(e, m, 1.0f, 1.0f);
    for (int k = 0; big > 0.62f && k < 4; ++k) /* the larger ones' four rays */
    {
        const float* way = k < 2 ? e->right : e->up;
        for (int c = 0; c < 3; ++c)
            m[3 + c] = p[c] + way[c] * (k & 1 ? -1.0f : 1.0f) * r * 5.5f * shimmer;
        m[6] = r * 0.32f, m[7] = r * 0.05f, m[9] = 0.0f;
        memcpy(m + 11, &none, 4);
        wfx_beam(e, m, 1.0f, 1.0f);
    }
}

static void wfx_stars(const WfxEye* e, const float (*a)[VANACORE_GFX_TRAIL_FLOATS], uint32_t n, float times, float share)
{
    const float apart = 0.052f; /* yalms of the way to a star: ROUND of them until the way starts again (weaponfx.cpp kRound) */
    enum { ROUND = 10000 };
    for (uint32_t i = 0; i + 1 < n; ++i)
    {
        const float to = a[i][7], from = a[i + 1][7];
        if (!(to > from) || to - from > 20.0f)
            continue;
        for (float id = ceilf(from / apart); id * apart < to; id += 1.0f)
        {
            const float t = (to - id * apart) / (to - from);
            float mid[VANACORE_GFX_TRAIL_FLOATS];
            for (int c = 0; c < VANACORE_GFX_TRAIL_FLOATS; ++c)
                mid[c] = a[i][c] + (a[i + 1][c] - a[i][c]) * t;
            memcpy(mid + 6, a[i] + 6, 4); /* (a colour's bits are no number to go between) */
            WfxAcross at;
            wfx_across(&at, e, mid, times);
            wfx_star(e, &at, (uint32_t)(((int32_t)id % ROUND + ROUND) % ROUND), share);
        }
    }
}

/* ---- the pictures ---- */

enum { WFX_FLAMES, WFX_STROKES, WFX_ICE, WFX_WISPS, WFX_STONES, WFX_FOAM, WFX_BLAZE, WFX_MIST, WFX_FLOW, WFX_RAYS, WFX_ARCS, WFX_MOTE, WFX_PICTURES };
static void wfx_ice_at(float x, float y, float o[2]), wfx_wisp_at(float x, float y, float o[2]), wfx_stone_at(float x, float y, float o[2]); /* d3d8_weapon_motes.h */
static void wfx_foam_at(float x, float y, float o[2]), wfx_mote_at(float x, float y, float o[2]);
static void wfx_fire_at(float x, float y, float o[2]), wfx_mist_at(float x, float y, float o[2]), wfx_flow_at(float x, float y, float o[2]); /* d3d8_weapon_veils.h */
static void wfx_ray_at(float x, float y, float o[2]), wfx_arc_at(float x, float y, float o[2]);
static struct
{
    GfxTex* tex[WFX_PICTURES];
    float* v; /* what's drawn with one: x, height, y, a D3DCOLOR's bits, and where in the picture */
    uint32_t n, cap;
} g_wtrail;

static float wfx_noise(uint32_t seed, float x, float y, int px) /* smooth, 0 to 1; the same again px along x */
{
    const float fx = floorf(x), fy = floorf(y);
    float t = x - fx, s = y - fy, v[4];
    for (int i = 0; i < 4; ++i)
    {
        const int cx = (((int)fx + (i & 1)) % px + px) % px, cy = (int)fy + (i >> 1);
        v[i] = wfx_chance((uint32_t)(cx + cy * 419 + 7), seed);
    }
    t = t * t * (3.0f - 2.0f * t), s = s * s * (3.0f - 2.0f * s);
    return (v[0] + (v[1] - v[0]) * t) * (1.0f - s) + (v[2] + (v[3] - v[2]) * t) * s;
}

/* How much of the picture is there (its alpha: what goes last) and how bright, at x along the way (0 to 1) and y across the blade */
static void wfx_flame_at(float x, float y, float o[2])
{
    /* (tongues: some four times as long, along the way, as they are wide) */
    const float bend = 0.16f * (wfx_noise(11, x * 5.0f, y * 2.0f, 5) - 0.5f);
    const float n = 0.50f * wfx_noise(1, x * 3.0f, (y + bend) * 7.0f, 3) + 0.28f * wfx_noise(2, x * 7.0f, (y + bend) * 15.0f, 7) +
                    0.15f * wfx_noise(3, x * 17.0f, (y + bend) * 27.0f, 17) + 0.07f * wfx_noise(4, x * 40.0f, (y + bend) * 44.0f, 40);
    o[0] = 0.27f + 0.73f * saturate_f((n - 0.22f) / 0.56f);
    const float hot = saturate_f((n - 0.25f) / 0.50f); /* (its thin edges are its colour, and its middle goes on to yellow and white) */
    o[1] = 0.40f + 1.30f * hot * hot + 0.25f * (wfx_noise(5, x * 7.0f, y * 9.0f, 7) - 0.5f);
}
static void wfx_stroke_at(float x, float y, float o[2])
{
    const float at = y * WFX_BRUSH_WIDE; /* in blades: the body to the tip, a gap, and a thin stroke past it */
    const float body = saturate_f((at - 0.10f) / 0.35f) * saturate_f((1.0f - at) / 0.03f);
    const float outer = saturate_f((at - 1.07f) / 0.02f) * saturate_f((1.17f - at) / 0.02f);
    const float hairs = 0.55f * wfx_noise(21, x * 3.0f, y * 58.0f, 3) + 0.45f * wfx_noise(22, x * 5.0f, y * 27.0f, 5);
    const float dry = wfx_noise(23, x * 9.0f, y * 34.0f, 9);
    o[0] = gfx_maxf(body, outer * 0.85f) * saturate_f(0.10f + 1.25f * (0.72f * hairs + 0.28f * dry));
    o[1] = 0.55f + 0.75f * wfx_noise(24, x * 2.0f, y * 41.0f, 2);
}

/* A picture into its texture, and each of its smaller ones, which are made in its place */
static void wfx_mips(GfxTex* t, uint32_t* px, uint32_t w, uint32_t h, uint32_t levels)
{
    for (uint32_t level = 0; level < levels; ++level)
    {
        gfx_tex_upload(t, 0, level, px, w * 4);
        w /= 2, h /= 2;
        for (uint32_t i = 0; i < w * h; ++i) /* (each four halved into one: it's read ahead of what's written) */
        {
            const uint32_t from = i / w * 4 * w + i % w * 2, p[4] = { px[from], px[from + 1], px[from + 2 * w], px[from + 2 * w + 1] };
            uint32_t mean = 0;
            for (int c = 0; c < 32; c += 8)
                mean |= ((p[0] >> c & 0xFF) + (p[1] >> c & 0xFF) + (p[2] >> c & 0xFF) + (p[3] >> c & 0xFF) + 2) / 4 << c;
            px[i] = mean;
        }
    }
}

static GfxTex* wfx_picture(int which)
{
    static void (*const AT[WFX_PICTURES])(float, float, float*) = { wfx_flame_at, wfx_stroke_at, wfx_ice_at, wfx_wisp_at, wfx_stone_at, wfx_foam_at,
                                                                               wfx_fire_at, wfx_mist_at, wfx_flow_at, wfx_ray_at, wfx_arc_at, wfx_mote_at };
    static uint32_t px[WFX_PICTURE_MOST * WFX_PICTURE_H];
    const uint32_t wide = which == WFX_MOTE ? WFX_PICTURE_MOST : WFX_PICTURE_W;
    GfxTex** t = &g_wtrail.tex[which];
    if (*t || !(*t = gfx_tex_create(GFX_TEX_2D, 21 /* D3DFMT_A8R8G8B8 */, wide, WFX_PICTURE_H, WFX_PICTURE_MIPS, GFX_USE_SAMPLE)))
        return *t;
    for (uint32_t i = 0; i < wide * WFX_PICTURE_H; ++i)
    {
        float o[2] = { 0.0f, 0.0f };
        const float x = ((float)(i % wide) + 0.5f) / (float)wide, y = ((float)(i / wide) + 0.5f) / (float)WFX_PICTURE_H;
        AT[which](x, y, o);
        px[i] = (uint32_t)(saturate_f(o[0]) * 255.0f + 0.5f) << 24 | (uint32_t)(saturate_f(o[1] * 0.5f) * 255.0f + 0.5f) * 0x010101u;
    }
    wfx_mips(*t, px, wide, WFX_PICTURE_H, WFX_PICTURE_MIPS);
    return *t;
}

static void wfx_prints_lost(void); /* d3d8_prints.h */
/* The device lost, or no trail for a while (weapon_glow_lost) */
static void weapon_trails_lost(void)
{
    wfx_prints_lost();
    for (int i = 0; i < WFX_PICTURES; ++i)
        gfx_tex_destroy(g_wtrail.tex[i]), g_wtrail.tex[i] = NULL;
    free(g_wtrail.v);
    g_wtrail.v = NULL, g_wtrail.n = g_wtrail.cap = 0;
}

/* Six floats a corner, in order round it */
static void wfx_patch(const float* a, const float* b, const float* c, const float* d)
{
    if (g_wtrail.n + 6 > g_wtrail.cap)
    {
        const uint32_t cap = g_wtrail.cap * 2 + 6144;
        float* v = (float*)realloc(g_wtrail.v, (size_t)cap * 24);
        if (!v)
            return;
        g_wtrail.v = v, g_wtrail.cap = cap;
    }
    const float* const corner[6] = { a, b, c, a, c, d };
    for (int i = 0; i < 6; ++i)
        memcpy(g_wtrail.v + (size_t)g_wtrail.n++ * 6, corner[i], 24);
}

/* ---- Flame, Brush and Mirror ---- */

/* The colour of a place on a flame, and how far it's eaten away (its alpha): from behind and from the hand's side, the tip's last */
static uint32_t wfx_flame_ink(const WfxAcross* at, float y, float share)
{
    float ink[4];
    const float young = 1.0f - at->age, hot = saturate_f(young * young * (y - 0.35f) * 1.5f);
    const float worn = y > 1.0f ? 1.0f : saturate_f(1.45f * at->age * (0.45f + 0.55f * at->age) + (1.0f - y) * (0.80f + 0.9f * at->age) - 0.10f + (1.0f - at->rgba[3]) * 0.8f);
    wfx_whiter(ink, at->rgba, 0.15f * hot, share * (0.30f + 0.30f * young) * sqrtf(at->rgba[3]));
    ink[3] = 1.0f;
    return wfx_ink(ink, worn);
}
static uint32_t wfx_stroke_ink(const WfxAcross* at, float share)
{
    float ink[4];
    const float young = 1.0f - at->age;
    wfx_whiter(ink, at->rgba, 0.35f * young * young, share * (0.35f + 0.65f * young) * sqrtf(at->rgba[3]));
    ink[3] = 1.0f;
    return wfx_ink(ink, saturate_f(0.12f + 0.80f * at->age + 0.6f * (1.0f - at->rgba[3])));
}
/* On a mirror: how much of it shows, nearly white */
static uint32_t wfx_mirror_ink(const WfxAcross* at, float y, float share)
{
    float ink[4];
    wfx_whiter(ink, at->rgba, 0.72f, 1.0f);
    return wfx_ink(ink, share * 0.92f * powf(1.0f - at->age, 0.8f) * saturate_f((y - 0.04f) * 4.0f));
}

/* Where on the screen what's seen in a mirror at p is, 0 to 1 each way: turned round both ways, so the ground's in it before the sky
 * and the sky before the ground */
static void wfx_mirrored(const float* m, const float* p, float y, float uv[2])
{
    const float w = gfx_maxf(p[0] * m[3] + p[1] * m[7] + p[2] * m[11] + m[15], 0.05f);
    const float sx = (p[0] * m[0] + p[1] * m[4] + p[2] * m[8] + m[12]) / w, sy = (p[0] * m[1] + p[1] * m[5] + p[2] * m[9] + m[13]) / w;
    uv[0] = 0.5f - 0.5f * sx * (0.85f + 0.15f * y), uv[1] = 0.5f + 0.5f * sy * 0.85f + 0.16f * (y - 0.5f);
}

static void wfx_sheet(const WfxEye* e, int style, const float* wvp, const float (*a)[VANACORE_GFX_TRAIL_FLOATS], uint32_t n, float times, float share)
{
    static const float FLAME[8] = { 0.0f, 0.2f, 0.4f, 0.6f, 0.78f, 0.92f, 1.0f, 1.015f };
    float was[WFX_LANES][6];
    const int lanes = style == VANACORE_GFX_TRAIL_FLAME ? 8 : style == VANACORE_GFX_TRAIL_BRUSH ? 4 : WFX_LANES;
    for (uint32_t i = 0; i < n; ++i)
    {
        WfxAcross at;
        float now[WFX_LANES][6];
        wfx_across(&at, e, a[i], times);
        for (int k = 0; k < lanes; ++k)
        {
            const float even = (float)k / (float)(lanes - 1);
            const float y = style == VANACORE_GFX_TRAIL_FLAME ? FLAME[k] : style == VANACORE_GFX_TRAIL_BRUSH ? WFX_BRUSH_WIDE * even : even;
            const uint32_t ink = style == VANACORE_GFX_TRAIL_FLAME ? wfx_flame_ink(&at, y, share)
                                 : style == VANACORE_GFX_TRAIL_BRUSH ? wfx_stroke_ink(&at, share) : wfx_mirror_ink(&at, y, share);
            wfx_at(now[k], at.grip, at.blade, y, NULL, 0.0f, ink);
            if (style == VANACORE_GFX_TRAIL_FLAME)
                now[k][4] = at.way / WFX_FLAME_LONG, now[k][5] = y * 0.97f;
            else if (style == VANACORE_GFX_TRAIL_BRUSH)
                now[k][4] = at.way / WFX_BRUSH_LONG, now[k][5] = even;
            else
                wfx_mirrored(wvp, now[k], y, now[k] + 4);
        }
        for (int k = 0; i && k + 1 < lanes; ++k)
            wfx_patch(was[k], was[k + 1], now[k + 1], now[k]);
        memcpy(was, now, sizeof was);
    }
}
