/* The veils of an element on a weapon (vana.world.element): the fire, dark's too, the cold and the dust that roll off it, the water
 * that runs down it, the light and the lightning that stand round it. An include unit of d3d8_weapon_motes.h. It uses its statics and
 * is no file of its own.
 *
 * A veil is no picture of a flame or a puff, which has an edge that shows where it was put. Each is a strip of one long picture that
 * runs along it without end, soft on both sides, narrow and nearly clear at its foot, which is on the piece, whole above that and
 * eaten away more the farther it goes, so many of them side by side are one body that comes off the whole piece. Its colour goes by
 * how far along it is alone. */
#pragma once

#define WFX_VEIL_ROWS 12
#define WFX_VEIL_LANES 5
#define WFX_VEIL_FLOATS 7 /* a corner: as wfx_patch's, and a second D3DCOLOR's bits, whose alpha is how much of it shows */

static float wfx_smooth(float from, float to, float x)
{
    const float t = saturate_f((x - from) / (to - from));
    return t * t * (3.0f - 2.0f * t);
}

/* ---- the pictures: x along the veil, 0 to 1 and round again, y across it ---- */

static void wfx_fire_at(float x, float y, float o[2])
{
    const float bend = 0.34f * (wfx_noise(201, x * 4.0f, y * 1.6f, 4) - 0.5f) + 0.12f * (wfx_noise(202, x * 11.0f, y * 3.0f, 11) - 0.5f), at = y + bend;
    const float n = 0.58f * wfx_noise(203, x * 4.0f, at * 4.2f + 7.0f, 4) + 0.29f * wfx_noise(204, x * 9.0f, at * 8.5f + 7.0f, 9) + 0.13f * wfx_noise(205, x * 20.0f, at * 17.0f + 7.0f, 20);
    o[0] = saturate_f(0.5f + 1.25f * (n - 0.5f));
    o[1] = 0.80f + 1.0f * (n - 0.5f);
}
/* Mist: as wide as it's long, and slow to turn */
static void wfx_mist_at(float x, float y, float o[2])
{
    const float bend = 0.5f * (wfx_noise(211, x * 5.0f, y * 1.4f, 5) - 0.5f), at = y + bend;
    const float n = 0.60f * wfx_noise(212, x * 6.0f, at * 1.9f + 3.0f, 6) + 0.28f * wfx_noise(213, x * 13.0f, at * 4.0f + 3.0f, 13) + 0.12f * wfx_noise(214, x * 29.0f, at * 9.0f + 3.0f, 29);
    o[0] = saturate_f(0.5f + 1.1f * (n - 0.5f));
    o[1] = 0.86f + 0.7f * (n - 0.5f);
}
/* Water running: long threads of it, bright along their crests */
static void wfx_flow_at(float x, float y, float o[2])
{
    const float at = y + 0.22f * (wfx_noise(221, x * 5.0f, y * 1.5f, 5) - 0.5f), n = 0.6f * wfx_noise(222, x * 3.0f, at * 6.0f + 5.0f, 3) + 0.4f * wfx_noise(223, x * 8.0f, at * 12.0f + 5.0f, 8);
    const float crest = powf(saturate_f(1.0f - fabsf(wfx_noise(224, x * 4.0f, at * 7.0f + 9.0f, 4) - 0.5f) * 5.0f), 3.0f) * wfx_noise(225, x * 11.0f, at * 4.0f, 11);
    o[0] = saturate_f(0.42f + 0.9f * (n - 0.5f) + 0.5f * crest);
    o[1] = 0.62f + 0.5f * (n - 0.5f) + 1.3f * crest;
}
/* Rays: even along them, each its own brightness */
static void wfx_ray_at(float x, float y, float o[2])
{
    const float n = 0.62f * wfx_noise(231, x * 2.0f, y * 5.0f + 2.0f, 2) + 0.38f * wfx_noise(232, x * 3.0f, y * 12.0f + 2.0f, 3), slow = wfx_noise(233, x * 5.0f, y * 2.0f, 5);
    o[0] = saturate_f(0.46f + 1.2f * (n - 0.5f) + 0.25f * (slow - 0.5f));
    o[1] = 0.80f + 0.9f * (n - 0.5f);
}
/* Lightning's: fine threads that part and meet on a faint light */
static void wfx_arc_at(float x, float y, float o[2])
{
    const float at = y + 0.30f * (wfx_noise(241, x * 7.0f, y * 2.0f, 7) - 0.5f) + 0.16f * (wfx_noise(242, x * 19.0f, y * 5.0f, 19) - 0.5f);
    const float a = powf(saturate_f(1.0f - fabsf(wfx_noise(243, x * 5.0f, at * 4.0f + 6.0f, 5) - 0.5f) * 7.0f), 2.0f), b = powf(saturate_f(1.0f - fabsf(wfx_noise(244, x * 9.0f, at * 7.0f + 6.0f, 9) - 0.5f) * 8.0f), 2.0f);
    o[0] = saturate_f(0.24f + 0.16f * wfx_noise(245, x * 6.0f, y * 3.0f, 6) + 0.6f * a + 0.35f * b);
    o[1] = 0.45f + 1.2f * a + 0.6f * b;
}

/* ---- the kinds ---- */

typedef struct WfxVeil
{
    int picture;
    float long_;                     /* yalms to a whole picture */
    float foot, opens, taper;        /* how wide its foot is, of its width; how far along it's whole; how much narrower its end is (below 0: wider) */
    float shows, full, ends;         /* how much of it there is at the most; how far along that is; and where it starts to go again, 1: not at all */
    float torn, edge, sway;          /* how far it's worn away by its end, by its sides, and how far it sways, of its width */
    float deep[3], bright[2];        /* its colour: how deep (1 as it is) at its foot, more by its end, and more by the piece; how much dimmer by its end, and by the piece */
} WfxVeil;
/* (each of a fire's three lights goes at its own pace: what's least goes first, as its green does, and leaves red) */
static const WfxVeil WFX_VEILS[] = {
    { WFX_BLAZE, 1.15f, 0.45f, 0.28f, 0.35f, 0.86f, 0.64f, 1.0f, 1.0f, 0.50f, 0.35f, { 0.34f, 2.2f, 0.75f }, { 0.40f, 0.35f } },
    { WFX_MIST, 0.95f, 0.55f, 0.45f, -0.35f, 0.62f, 0.42f, 0.45f, 0.62f, 0.62f, 0.30f, { 0.55f, 0.7f, 0.2f }, { 0.25f, 0.0f } },
    { WFX_FLOW, 0.70f, 0.60f, 0.22f, 0.45f, 0.80f, 0.34f, 0.62f, 0.55f, 0.45f, 0.16f, { 0.60f, 0.7f, 0.0f }, { 0.10f, 0.0f } },
    { WFX_RAYS, 1.60f, 0.40f, 0.40f, -0.15f, 0.46f, 0.44f, 0.34f, 0.42f, 0.62f, 0.05f, { 0.50f, 1.1f, -0.20f }, { 0.10f, 0.0f } },
    { WFX_ARCS, 0.55f, 0.55f, 0.30f, 0.20f, 0.80f, 0.36f, 0.45f, 0.50f, 0.55f, 0.25f, { 0.45f, 0.9f, 0.0f }, { 0.15f, 0.0f } },
};
static int wfx_veil_kind(const float* m) /* below 0: a picture */
{
    const int which = (int)m[9];
    return which == VANACORE_GFX_MOTE_FLAME ? 0 : which >= VANACORE_GFX_MOTE_MIST ? which - VANACORE_GFX_MOTE_MIST + 1 : -1;
}

/* What's the same for every veil of a kind and a colour, along its rows: how far along each is, how wide, its colour, how far it's worn
 * away along its middle, and how much of it shows. Into the glow's picture, which is blurred, in fewer parts */
typedef struct WfxRamp
{
    const WfxVeil* veil;
    int rows, lanes;
    float t[WFX_VEIL_ROWS], worn[WFX_VEIL_ROWS], shows[WFX_VEIL_ROWS], wide[WFX_VEIL_ROWS], ink[WFX_VEIL_ROWS][4];
} WfxRamp;

static void wfx_ramp(WfxRamp* o, const WfxVeil* v, const WfxEye* e, const float* m, float times, int glow)
{
    const int over = (int)m[10] == VANACORE_GFX_BEAM_OVER;
    float rgba[4];
    wfx_rgba(rgba, m + 12, 1.0f);
    const float top = gfx_maxf(rgba[0], gfx_maxf(rgba[1], gfx_maxf(rgba[2], 0.004f)));
    o->veil = v, o->rows = glow ? WFX_VEIL_ROWS / 2 : WFX_VEIL_ROWS, o->lanes = glow ? 3 : WFX_VEIL_LANES;
    for (int r = 0; r < o->rows; ++r)
    {
        const float even = (float)r / (float)(o->rows - 1), t = even * (0.45f + 0.55f * even), warm = 1.0f - wfx_smooth(0.0f, 0.32f, t); /* (more rows by its foot) */
        const float deep = v->deep[0] + v->deep[1] * t + v->deep[2] * warm, bright = (1.0f - v->bright[0] * t - v->bright[1] * warm) * times;
        for (int c = 0; c < 3; ++c)
            o->ink[r][c] = over ? rgba[c] * e->light[c] : top * powf(rgba[c] / top, deep) * bright;
        o->ink[r][3] = 1.0f, o->t[r] = t;
        o->worn[r] = v->torn * (0.10f * wfx_smooth(0.05f, 0.25f, t) + 0.56f * powf(saturate_f((t - 0.16f) / 0.84f), 1.3f)); /* (never torn by its foot: it'd hang in the air) */
        o->shows[r] = v->shows * (0.23f * wfx_smooth(0.0f, 0.22f * v->full, t) + 0.77f * wfx_smooth(0.06f * v->full, v->full, t)) * (1.0f - wfx_smooth(v->ends, 1.001f, v->ends < 1.0f ? t : 0.0f));
        o->wide[r] = (v->foot + (1.0f - v->foot) * wfx_smooth(0.0f, v->opens, t)) * (1.0f - v->taper * t);
    }
}

static void wfx_veil_corner(const float* a)
{
    if ((g_wtrail.n + 1) * WFX_VEIL_FLOATS > g_wtrail.cap * 6)
    {
        const uint32_t cap = g_wtrail.cap * 2 + 6144;
        float* v = (float*)realloc(g_wtrail.v, (size_t)cap * 24);
        if (!v)
            return;
        g_wtrail.v = v, g_wtrail.cap = cap;
    }
    memcpy(g_wtrail.v + (size_t)g_wtrail.n++ * WFX_VEIL_FLOATS, a, WFX_VEIL_FLOATS * 4);
}
/* Between two rows of a soft sheet, and how much of it shows at a corner */
static void wfx_veil_row(const float (*was)[WFX_VEIL_FLOATS], const float (*now)[WFX_VEIL_FLOATS], int lanes)
{
    for (int k = 0; k + 1 < lanes; ++k)
    {
        const float* const corner[6] = { was[k], was[k + 1], now[k + 1], was[k], now[k + 1], now[k] };
        for (int i = 0; i < 6; ++i)
            wfx_veil_corner(corner[i]);
    }
}
static void wfx_veil_shows(float* corner, float shows)
{
    const uint32_t bits = (uint32_t)(saturate_f(shows) * 255.0f + 0.5f) << 24;
    memcpy(corner + 6, &bits, sizeof bits);
}

/* One into g_wtrail. m: its foot; its way, all its length, bent as it leans; half its width; 0; how far its picture has run along it, in
 * pictures, below 0: the other way round; and, where another mote is worn, how much of it there isn't */
static void wfx_veil(const WfxEye* e, const float* m, const WfxRamp* ramp)
{
    float was[WFX_VEIL_LANES][WFX_VEIL_FLOATS], x[3], near_[3] = { e->eye[0] - m[0], e->eye[1] - m[1], e->eye[2] - m[2] };
    const float run = fabsf(m[8]), left = (1.0f - m[11]) * wfx_clear(e, m), long_ = sqrtf(m[3] * m[3] + m[4] * m[4] + m[5] * m[5]) / ramp->veil->long_;
    wfx_cross(x, m + 3, near_);
    if (wfx_unit(x) < 1e-6f)
        memcpy(x, e->right, 12);
    const float nearer = gfx_minf(0.06f, 0.3f * wfx_unit(near_));
    for (int r = 0; r < ramp->rows; ++r)
    {
        const float t = ramp->t[r], leans = t * sqrtf(t), wide = m[6] * ramp->wide[r], sway = ramp->veil->sway * t * m[6] * sinf(6.2831853f * (run * 1.3f - t * 0.9f));
        float now[WFX_VEIL_LANES][WFX_VEIL_FLOATS], p[3];
        for (int c = 0; c < 3; ++c)
            p[c] = m[c] + near_[c] * nearer + (c == 1 ? m[4] * t : m[3 + c] * leans) + x[c] * sway;
        for (int k = 0; k < ramp->lanes; ++k)
        {
            const float s = (float)k / (float)(ramp->lanes - 1) * 2.0f - 1.0f;
            wfx_at(now[k], p, x, s * wide, NULL, 0.0f, wfx_ink(ramp->ink[r], saturate_f(ramp->worn[r] + ramp->veil->edge * s * s)));
            wfx_veil_shows(now[k], ramp->shows[r] * left);
            now[k][4] = t * long_ - run, now[k][5] = 0.5f + (m[8] < 0.0f ? -0.47f : 0.47f) * s;
        }
        if (r)
            wfx_veil_row(was, now, ramp->lanes);
        memcpy(was, now, sizeof was);
    }
}

/* The frame's veils of a kind, those of light or those over the scene: from the lowest up, so the pale light by the piece is before the
 * red ends of those that come from under it */
static int wfx_lower(const void* a, const void* b)
{
    const float ya = g_wmote.mote[*(const uint16_t*)a][1], yb = g_wmote.mote[*(const uint16_t*)b][1]; /* (height runs down) */
    return (ya < yb) - (ya > yb);
}
static void wfx_veils(const WfxEye* e, int kind, int lit, float glow)
{
    static uint16_t order[WFX_MOTES];
    WfxRamp ramp;
    const float* last = NULL;
    uint32_t n = 0;
    for (uint32_t i = 0; i < g_wmote.n; ++i)
    {
        const float* m = g_wmote.mote[i];
        if (wfx_veil_kind(m) == kind && ((int)m[10] == VANACORE_GFX_BEAM_OVER) == !lit && (glow <= 0.0f || m[13] > 0.0f))
            order[n++] = (uint16_t)i;
    }
    qsort(order, n, sizeof order[0], wfx_lower);
    for (uint32_t i = 0; i < n; ++i)
    {
        const float* m = g_wmote.mote[order[i]];
        if (!last || memcmp(last + 12, m + 12, 8) != 0) /* (its colour and its glow) */
            wfx_ramp(&ramp, &WFX_VEILS[kind], e, m, glow > 0.0f ? m[13] / glow : 1.0f, glow > 0.0f);
        wfx_veil(e, last = m, &ramp);
    }
}

/* A trail's body of the same stuff as its element's: clear by the hand, whole by the tip and soft past it, deeper in colour and worn away
 * as it ages. along: yalms of the way to a whole picture (0: none) */
typedef struct WfxBody
{
    int picture, over;
    float along, shows, bright, torn;
} WfxBody;

static void wfx_body(const WfxEye* e, const WfxBody* body, const float (*a)[VANACORE_GFX_TRAIL_FLOATS], uint32_t n, float times)
{
    enum { LANES = 8 };
    static const float AT[LANES] = { 0.0f, 0.22f, 0.44f, 0.64f, 0.80f, 0.92f, 1.0f, 1.07f };
    float was[LANES][WFX_VEIL_FLOATS];
    for (uint32_t i = 0; i < n; ++i)
    {
        WfxAcross at;
        float now[LANES][WFX_VEIL_FLOATS], ink[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
        wfx_across(&at, e, a[i], times);
        const float top = gfx_maxf(at.rgba[0], gfx_maxf(at.rgba[1], gfx_maxf(at.rgba[2], 0.004f))), left = body->shows * at.rgba[3] * powf(1.0f - at.age, 0.8f);
        for (int k = 0; k < LANES; ++k)
        {
            const float y = AT[k], deep = 0.45f + 1.3f * at.age + 0.9f * (1.0f - y);
            for (int c = 0; c < 3; ++c)
                ink[c] = body->bright * (body->over ? at.rgba[c] * e->light[c] : top * powf(at.rgba[c] / top, gfx_maxf(deep, 0.3f)));
            wfx_at(now[k], at.grip, at.blade, y, NULL, 0.0f, wfx_ink(ink, saturate_f(body->torn * (0.75f * at.age + 0.30f * (1.0f - y)))));
            wfx_veil_shows(now[k], left * wfx_smooth(0.0f, 0.85f, y) * (1.0f - wfx_smooth(0.94f, 1.07f, y)));
            now[k][4] = at.way / body->along, now[k][5] = 0.03f + 0.94f * saturate_f(y / 1.07f);
        }
        if (i)
            wfx_veil_row(was, now, LANES);
        memcpy(was, now, sizeof was);
    }
}

/* A ribbon round a piece (VANACORE_GFX_TRAIL_BREEZE and _STREAM): a trail's places, soft at both its sides, and as much of it there as
 * their alpha says */
static void wfx_ribbon(const WfxEye* e, const float (*a)[VANACORE_GFX_TRAIL_FLOATS], uint32_t n, float times, float long_)
{
    enum { LANES = 7 };
    float was[LANES][WFX_VEIL_FLOATS];
    for (uint32_t i = 0; i < n; ++i)
    {
        WfxAcross at;
        float now[LANES][WFX_VEIL_FLOATS];
        wfx_across(&at, e, a[i], times);
        const float ink[4] = { at.rgba[0], at.rgba[1], at.rgba[2], 1.0f };
        for (int k = 0; k < LANES; ++k)
        {
            const float y = (float)k / (float)(LANES - 1), s = 2.0f * y - 1.0f;
            wfx_at(now[k], at.grip, at.blade, y, NULL, 0.0f, wfx_ink(ink, 0.30f * at.age));
            wfx_veil_shows(now[k], at.rgba[3] * (1.0f - s * s) * (1.0f - 0.35f * s * s));
            now[k][4] = at.way / long_, now[k][5] = 0.03f + 0.94f * y;
        }
        if (i)
            wfx_veil_row(was, now, LANES);
        memcpy(was, now, sizeof was);
    }
}
