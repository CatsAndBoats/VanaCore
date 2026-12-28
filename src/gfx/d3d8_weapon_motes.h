/* What an element on a weapon is made of, and the trails to match them (vana.world.element, core\weaponelements.cpp, and
 * vana.world.trail's ice, wind, stone, lightning, water, light and shadow): an include unit of d3d8_weapon_fx.h, after
 * d3d8_weapon_trails.h. It uses their statics and is no file of its own.
 *
 * A mote is one small picture, turned to the camera or standing along a line, from a strip of eight made here (wfx_mote_at). As a
 * trail's pictures are, it's worn away by its vertices' alpha. */
#pragma once

#define WFX_MOTES 4096 /* the most a frame */

static struct
{
    float mote[WFX_MOTES][VANACORE_GFX_MOTE_FLOATS];
    uint32_t n;
} g_wmote;

void d3d8_weapon_motes(const float* motes, uint32_t count)
{
    const uint32_t room = WFX_MOTES - g_wmote.n;
    count = count < room ? count : room;
    memcpy(g_wmote.mote[g_wmote.n], motes, count * sizeof g_wmote.mote[0]);
    g_wmote.n += count;
}

static uint32_t* wfx_motes(void) { return &g_wmote.n; }
static float wfx_motes_most(void)
{
    float most = 0.0f;
    for (uint32_t i = 0; i < g_wmote.n; ++i)
        most = gfx_maxf(most, g_wmote.mote[i][13]);
    return most;
}

static void wfx_mote_corners(const WfxEye* e, const float* m, float x[3], float y[3])
{
    if (m[3] != 0.0f || m[4] != 0.0f || m[5] != 0.0f)
    {
        const float to[3] = { e->eye[0] - m[0], e->eye[1] - m[1], e->eye[2] - m[2] };
        memcpy(y, m + 3, 12);
        wfx_cross(x, y, to);
        if (wfx_unit(x) < 1e-6f) /* (looked at along it) */
            memcpy(x, e->right, 12);
        for (int c = 0; c < 3; ++c)
            x[c] *= m[6];
        return;
    }
    const float cs = cosf(m[8]) * m[6], sn = sinf(m[8]) * m[6];
    for (int c = 0; c < 3; ++c)
        x[c] = e->right[c] * cs + e->up[c] * sn, y[c] = (e->up[c] * cs - e->right[c] * sn) * m[7];
}

#include "d3d8_weapon_veils.h" /* the fire, the mist and the rest that aren't small pictures */

/* One into g_wtrail; over what's behind it it's lit as the world is */
static void wfx_mote(const WfxEye* e, const float* m, float times)
{
    float x[3], y[3], rgba[4], v[4][6];
    const int over = (int)m[10] == VANACORE_GFX_BEAM_OVER;
    const float clear = wfx_clear(e, m), cell = m[9];
    wfx_mote_corners(e, m, x, y);
    wfx_rgba(rgba, m + 12, over ? 1.0f : times * clear);
    for (int c = 0; over && c < 3; ++c)
        rgba[c] *= e->light[c];
    rgba[3] = 1.0f;
    /* (a little nearer than it is: on a blade's flat side it's in front of it, not half inside) */
    float near_[3] = { e->eye[0] - m[0], e->eye[1] - m[1], e->eye[2] - m[2] };
    const float nearer = gfx_minf(0.045f, 0.3f * wfx_unit(near_));
    const uint32_t ink = wfx_ink(rgba, saturate_f(over ? 1.0f - (1.0f - m[11]) * clear : m[11]));
    for (int k = 0; k < 4; ++k)
    {
        const float u = k == 1 || k == 2 ? 1.0f : 0.0f, w = k > 1 ? 1.0f : 0.0f;
        float p[3];
        for (int c = 0; c < 3; ++c)
            p[c] = m[c] + near_[c] * nearer + x[c] * (u * 2.0f - 1.0f);
        wfx_at(v[k], p, y, 1.0f - 2.0f * w, NULL, 0.0f, ink);
        v[k][4] = (cell + 0.01f + 0.98f * u) / (float)VANACORE_GFX_MOTES, v[k][5] = 0.01f + 0.98f * w;
    }
    wfx_patch(v[0], v[1], v[2], v[3]);
}

/* ---- the pictures: x and y 0 to 1, y down; how much is there, and how bright ---- */

static float wfx_dist(float x, float y) { return sqrtf(x * x + y * y); }

/* (a flame's is a picture of its own: d3d8_weapon_veils.h) */
static void wfx_mote_none(float x, float y, float o[2]) { (void)x, (void)y, o[0] = o[1] = 0.0f; }
static void wfx_mote_puff(float x, float y, float o[2])
{
    const float n = 0.6f * wfx_noise(32, x * 4.0f, y * 4.0f, 64) + 0.4f * wfx_noise(33, x * 9.0f, y * 9.0f, 64);
    const float left = saturate_f(1.0f - wfx_dist(x - 0.5f, y - 0.5f) * 2.1f);
    o[0] = 0.26f * left * left * (3.0f - 2.0f * left) * saturate_f(0.35f + 1.3f * n);
    o[1] = 0.75f + 0.5f * n;
}
/* A crystal: long, six-sided, its left face the lit one, a bright edge between */
static void wfx_mote_shard(float x, float y, float o[2])
{
    const float at = fabsf(x - 0.5f), wide = y < 0.30f ? 0.36f * y / 0.30f : 0.36f - 0.10f * (y - 0.30f);
    const float ridge = fabsf(x - (0.56f - 0.05f * y)), rim = saturate_f((at - wide + 0.08f) / 0.05f);
    o[0] = saturate_f((wide - at) * 18.0f) * 0.25f * (0.80f - 0.25f * y + 0.4f * rim) * saturate_f((1.0f - y) * 1.9f); /* (clear at its foot, where it comes out of the piece) */
    o[1] = (x < 0.56f - 0.05f * y ? 1.12f : 0.70f) + 0.40f * saturate_f(1.0f - ridge / 0.05f) + 0.32f * rim - 0.20f * y;
}
static void wfx_mote_drop(float x, float y, float o[2])
{
    const float up = saturate_f(1.0f - y), wide = up > 0.42f ? 0.40f * powf(saturate_f((1.0f - up) / 0.58f), 1.25f) : 0.40f * sqrtf(saturate_f(1.0f - (0.42f - up) * (0.42f - up) / 0.1764f));
    const float at = fabsf(x - 0.5f), shine = saturate_f(1.0f - wfx_dist(x - 0.38f, (y - 0.55f) * 0.7f) / 0.11f), under = saturate_f(1.0f - wfx_dist((x - 0.56f) * 0.8f, y - 0.82f) / 0.20f);
    o[0] = saturate_f((wide - at) * 16.0f) * (0.17f + 0.10f * saturate_f(at / (wide + 0.01f))) + 0.7f * shine;
    o[1] = 0.70f + 1.3f * shine + 0.55f * under;
}
static void wfx_mote_rock(float x, float y, float o[2])
{
    const float dx = x - 0.5f, dy = y - 0.5f, turn = atan2f(dy, dx) / 6.2831853f + 0.5f;
    const float side = floorf(turn * 7.0f), mid = (side + 0.5f) / 7.0f * 6.2831853f - 3.14159265f;
    const float off = dx * cosf(mid) + dy * sinf(mid), far_ = 0.33f + 0.10f * wfx_chance((uint32_t)side, 40);
    const float inner = saturate_f((far_ * 0.55f - off) * 30.0f), n = wfx_noise(41, x * 14.0f, y * 14.0f, 64);
    o[0] = saturate_f((far_ - off) * 22.0f);
    o[1] = (0.85f - 0.42f * sinf(mid + 0.6f)) * (1.0f - inner) + 1.12f * inner + 0.30f * (n - 0.5f);
}
/* A spark with four rays */
static void wfx_mote_glint(float x, float y, float o[2])
{
    const float dx = fabsf(x - 0.5f) * 2.0f, dy = fabsf(y - 0.5f) * 2.0f, d = wfx_dist(dx, dy);
    const float rays = saturate_f(1.0f - dx) * powf(saturate_f(1.0f - dy * (7.0f + 14.0f * dx)), 2.0f) + saturate_f(1.0f - dy) * powf(saturate_f(1.0f - dx * (7.0f + 14.0f * dy)), 2.0f);
    const float core = powf(saturate_f(1.0f - d * 2.2f), 1.5f), halo = 0.035f * powf(saturate_f(1.0f - d), 2.0f);
    o[0] = saturate_f(0.20f * rays * rays + 0.30f * core + halo);
    o[1] = 1.0f + 0.9f * core;
}
static void wfx_mote_flake(float x, float y, float o[2])
{
    const float dx = (x - 0.5f) * 2.0f, dy = (y - 0.5f) * 2.0f, d = wfx_dist(dx, dy);
    float best = 1.0f;
    for (int i = 0; i < 6; ++i)
    {
        const float a = (float)i * 1.0471976f, along = dx * cosf(a) + dy * sinf(a), off = fabsf(dy * cosf(a) - dx * sinf(a));
        if (along < 0.0f || along > 0.92f)
            continue;
        best = gfx_minf(best, off / 0.06f);
        for (int k = 0; k < 2; ++k) /* its side arms */
        {
            const float from = 0.38f + 0.27f * (float)k, t = along - from;
            if (t > 0.0f && t < 0.24f - 0.08f * (float)k)
                best = gfx_minf(best, fabsf(off - t * 1.1f) / 0.055f);
        }
    }
    o[0] = 0.26f * saturate_f(1.3f - best) + 0.05f * saturate_f(1.0f - d);
    o[1] = 1.4f;
}
static void wfx_mote_leaf(float x, float y, float o[2])
{
    const float wide = 0.34f * sinf(3.14159265f * saturate_f(y * 0.94f + 0.03f)) * (1.15f - 0.4f * y), at = x - 0.5f - 0.06f * sinf(y * 5.0f);
    const float vein = saturate_f(1.0f - fabsf(at) / 0.03f) + 0.5f * saturate_f(1.0f - fabsf(sinf((y * 9.0f + fabsf(at) * 9.0f) * 3.14159265f)) / 0.18f);
    o[0] = saturate_f((wide - fabsf(at)) * 20.0f);
    o[1] = (at < 0.0f ? 1.0f : 0.72f) + 0.30f * vein;
}
static void wfx_mote_at(float x, float y, float o[2])
{
    static void (*const KIND[VANACORE_GFX_MOTES])(float, float, float*) = { wfx_mote_none, wfx_mote_puff, wfx_mote_shard, wfx_mote_drop, wfx_mote_rock, wfx_mote_glint, wfx_mote_flake, wfx_mote_leaf };
    const float cell = x * (float)VANACORE_GFX_MOTES;
    const int which = (int)cell < VANACORE_GFX_MOTES ? (int)cell : VANACORE_GFX_MOTES - 1;
    const float in = cell - (float)which;
    KIND[which](in, y, o);
    o[0] *= saturate_f(gfx_minf(gfx_minf(in, 1.0f - in), gfx_minf(y, 1.0f - y)) * 24.0f); /* (nothing at a cell's edge) */
}

/* ---- the trails' pictures: x along the way, 0 to 1 and round again, y across the blade ---- */

/* The nearest of a scatter of points, px of them along x and py across: how far to the line between it and the next, and which */
static float wfx_cells(uint32_t seed, float x, float y, int px, int py, float from[2], uint32_t* which)
{
    const float gx = x * (float)px, gy = y * (float)py;
    float near_ = 9.0f, next = 9.0f;
    for (int i = 0; i < 9; ++i)
    {
        const int cx = (int)floorf(gx) + i % 3 - 1, cy = (int)floorf(gy) + i / 3 - 1;
        const uint32_t id = (uint32_t)(((cx % px + px) % px) + (cy + 2) * 97);
        const float dx = (float)cx + 0.15f + 0.7f * wfx_chance(id, seed) - gx, dy = (float)cy + 0.15f + 0.7f * wfx_chance(id, seed + 1u) - gy, d = wfx_dist(dx, dy);
        if (d < near_)
            next = near_, near_ = d, *which = id, from[0] = dx, from[1] = dy;
        else if (d < next)
            next = d;
    }
    return next - near_;
}

/* Ice, cracked: each piece goes whole, at its own time */
static void wfx_ice_at(float x, float y, float o[2])
{
    float from[2] = { 0.0f, 0.0f };
    uint32_t id = 0;
    const float edge = wfx_cells(50, x + 0.02f * (wfx_noise(52, x * 9.0f, y * 5.0f, 9) - 0.5f), y, 15, 5, from, &id);
    o[0] = (0.24f + 0.76f * wfx_chance(id, 53)) * saturate_f((1.0f - y) * 20.0f + 0.6f);
    o[1] = 0.22f + 0.45f * wfx_chance(id, 54) + 0.20f * from[1] + 1.3f * powf(saturate_f(1.0f - edge / 0.13f), 2.0f);
}
static void wfx_wisp_at(float x, float y, float o[2])
{
    const float bend = 0.030f * sinf(6.2831853f * x * 2.0f) + 0.012f * sinf(6.2831853f * x * 5.0f + 1.0f);
    const float hairs = wfx_noise(55, x * 3.0f, (y + bend) * 34.0f, 3), fine = wfx_noise(56, x * 5.0f, (y + bend) * 62.0f, 5);
    o[0] = 0.80f * saturate_f((0.62f * hairs + 0.38f * fine - 0.38f) / 0.34f) * saturate_f(2.0f * wfx_noise(57, x * 5.0f, y * 7.0f, 5)) * saturate_f((1.0f - y) * 16.0f) * saturate_f(y * 3.0f);
    o[1] = 0.55f + 0.6f * y;
}
static void wfx_stone_at(float x, float y, float o[2])
{
    float from[2] = { 0.0f, 0.0f };
    uint32_t id = 0;
    const float edge = wfx_cells(60, x, y, 13, 6, from, &id), here = wfx_chance(id, 62), turn = 6.2831853f * wfx_chance(id, 63);
    o[0] = here < 0.30f + 0.45f * y ? saturate_f((edge - 0.16f - 0.45f * wfx_chance(id, 64)) * 9.0f) * (0.45f + 0.55f * wfx_chance(id, 65)) : 0.0f;
    o[1] = 0.80f + 0.75f * from[1] + 0.35f * (from[0] * cosf(turn) + from[1] * sinf(turn) > 0.0f ? 1.0f : -0.6f) + 0.3f * (wfx_noise(66, x * 60.0f, y * 24.0f, 60) - 0.5f);
}
/* Foam and the light on water: the lines between the cells, bent, thickest at the tip */
static void wfx_foam_at(float x, float y, float o[2])
{
    float from[2];
    uint32_t id = 0;
    /* (cells drawn out along the way: it runs) */
    const float bend = 0.16f * (wfx_noise(72, x * 5.0f, y * 4.0f, 5) - 0.5f) + 0.05f * (wfx_noise(74, x * 13.0f, y * 9.0f, 13) - 0.5f), edge = wfx_cells(70, x, y + bend, 3, 9, from, &id);
    const float line = powf(saturate_f(1.0f - edge / 0.42f), 3.0f) * saturate_f(1.8f * wfx_noise(75, x * 9.0f, y * 8.0f, 9)), tip = saturate_f((y - 0.80f) / 0.14f) * wfx_noise(73, x * 26.0f, y * 12.0f, 26);
    o[0] = saturate_f(0.75f * line * (0.4f + 0.6f * y) + 1.1f * tip) * saturate_f((1.0f - y) * 24.0f);
    o[1] = 0.8f + 0.7f * tip;
}

/* ---- the trails ---- */

/* A picture's sheet: how much of the way it takes, how it's worn from the hand's side, at first and by its end, how white it starts, how
 * bright, and how far it has fallen by its end, yalms */
typedef struct WfxSheet
{
    int picture, over;
    float along, hand, worn0, worn1, white, bright, falls;
} WfxSheet;

static void wfx_picture_sheet(const WfxEye* e, const WfxSheet* sheet, const float (*a)[VANACORE_GFX_TRAIL_FLOATS], uint32_t n, float times)
{
    enum { LANES = 6 };
    float was[LANES][6];
    for (uint32_t i = 0; i < n; ++i)
    {
        WfxAcross at;
        float now[LANES][6], ink[4];
        wfx_across(&at, e, a[i], times);
        const float young = 1.0f - at.age;
        wfx_whiter(ink, at.rgba, sheet->white * young, sheet->bright * (sheet->over ? 1.0f : (0.35f + 0.65f * young) * sqrtf(at.rgba[3])));
        for (int c = 0; sheet->over && c < 3; ++c)
            ink[c] *= e->light[c];
        for (int k = 0; k < LANES; ++k)
        {
            const float y = (float)k / (float)(LANES - 1);
            const float worn = sheet->worn0 + (sheet->worn1 - sheet->worn0) * at.age + (1.0f - y) * sheet->hand + 0.8f * (1.0f - at.rgba[3]);
            const float rgba[4] = { ink[0], ink[1], ink[2], 1.0f };
            wfx_at(now[k], at.grip, at.blade, y, NULL, 0.0f, wfx_ink(rgba, saturate_f(worn)));
            now[k][1] += sheet->falls * at.age * at.age;
            now[k][4] = at.way / sheet->along, now[k][5] = y;
        }
        for (int k = 0; i && k + 1 < LANES; ++k)
            wfx_patch(was[k], was[k + 1], now[k + 1], now[k]);
        memcpy(was, now, sizeof was);
    }
}

/* Lightning along the way: jagged lines from place to place, others each few moments of its age */
static void wfx_bolts(const WfxEye* e, const float (*a)[VANACORE_GFX_TRAIL_FLOATS], uint32_t n, float times)
{
    for (uint32_t line = 0; line < 4; ++line)
    {
        float was[3] = { 0.0f }, last = -1.0f;
        uint32_t ink0 = 0, fine0 = 0;
        for (uint32_t i = 0; i < n; ++i)
        {
            WfxAcross at;
            float ink[4], p[3], m[VANACORE_GFX_BEAM_FLOATS] = { 0 };
            wfx_across(&at, e, a[i], times);
            if (last >= 0.0f && fabsf(last - at.way) < 0.085f && i + 1 < n)
                continue;
            const uint32_t id = (uint32_t)(int32_t)floorf(at.way * 12.0f) * 8u + line, again = (uint32_t)(at.age * 7.0f);
            const float base = line == 0 ? 0.97f : 0.25f + 0.24f * (float)line, y = base + (line == 0 ? 0.08f : 0.24f) * (wfx_chance(id, 80 + again) - 0.5f);
            const float left = (1.0f - at.age) * (wfx_chance(id / 32u * 8u + line, 90 + again) < 0.78f - 0.35f * at.age ? 1.0f : 0.12f);
            for (int c = 0; c < 3; ++c)
                p[c] = at.grip[c] + at.blade[c] * y + 0.05f * (wfx_chance(id, 100 + again * 3u + (uint32_t)c) - 0.5f);
            wfx_whiter(ink, at.rgba, 0.15f, 1.0f);
            const uint32_t wide = wfx_ink(ink, 0.40f * left);
            wfx_whiter(ink, at.rgba, 0.80f, 1.0f);
            const uint32_t fine = wfx_ink(ink, left);
            memcpy(m, was, 12), memcpy(m + 3, p, 12);
            m[6] = m[7] = 0.030f;
            memcpy(m + 10, &ink0, 4), memcpy(m + 11, &wide, 4);
            if (last >= 0.0f)
                wfx_beam(e, m, 1.0f, 1.0f);
            m[6] = m[7] = line == 0 ? 0.008f : 0.005f, m[9] = 0.4f;
            memcpy(m + 10, &fine0, 4), memcpy(m + 11, &fine, 4);
            if (last >= 0.0f)
                wfx_beam(e, m, 1.0f, 1.0f);
            memcpy(was, p, 12), ink0 = wide, fine0 = fine, last = at.way;
        }
    }
}

/* Water: what's behind it, bent */
static void wfx_lens(const WfxEye* e, const float* wvp, const float (*a)[VANACORE_GFX_TRAIL_FLOATS], uint32_t n)
{
    float was[WFX_LANES][6];
    for (uint32_t i = 0; i < n; ++i)
    {
        WfxAcross at;
        float now[WFX_LANES][6], ink[4];
        wfx_across(&at, e, a[i], 1.0f);
        const float top = gfx_maxf(at.rgba[0], gfx_maxf(at.rgba[1], gfx_maxf(at.rgba[2], 0.01f)));
        for (int c = 0; c < 3; ++c)
            ink[c] = 0.50f + 0.50f * at.rgba[c] / top;
        ink[3] = at.rgba[3];
        for (int k = 0; k < WFX_LANES; ++k)
        {
            const float y = (float)k / (float)(WFX_LANES - 1), ripple = at.way * 9.0f;
            wfx_at(now[k], at.grip, at.blade, y, NULL, 0.0f, wfx_ink(ink, 0.95f * powf(1.0f - at.age, 0.6f) * saturate_f(y * 4.0f)));
            const float w = gfx_maxf(now[k][0] * wvp[3] + now[k][1] * wvp[7] + now[k][2] * wvp[11] + wvp[15], 0.05f);
            const float sx = (now[k][0] * wvp[0] + now[k][1] * wvp[4] + now[k][2] * wvp[8] + wvp[12]) / w, sy = (now[k][0] * wvp[1] + now[k][1] * wvp[5] + now[k][2] * wvp[9] + wvp[13]) / w;
            now[k][4] = 0.5f + 0.5f * sx + 0.035f / w * 2.0f * sinf(ripple + y * 8.0f), now[k][5] = 0.5f - 0.5f * sy + 0.035f / w * 2.0f * cosf(ripple * 0.8f - y * 10.0f);
        }
        for (int k = 0; i && k + 1 < WFX_LANES; ++k)
            wfx_patch(was[k], was[k + 1], now[k + 1], now[k]);
        memcpy(was, now, sizeof was);
    }
}

/* ---- what each style of trail is made of ---- */

typedef struct WfxMade
{
    WfxBody body;        /* what it's made of, under the rest */
    WfxSheet under, lit; /* a picture laid over the scene, and one of light (along 0: none) */
    const WfxLook* look; /* plain light, `share` of it */
    float share, stars;
    float ribbon; /* yalms to a whole picture of a ribbon's (0: none), and which */
    int ribbon_of;
} WfxMade;
static const WfxLook WFX_VEIL = { 5, { 0.0f, 0.4f, 0.8f, 0.97f, 1.02f }, { 0.0f, 0.22f, 0.60f, 1.0f, 0.0f }, { 0.0f }, 1.3f };
static const WfxLook WFX_DAWN = { 6, { 0.0f, 0.3f, 0.7f, 0.93f, 0.99f, 1.03f }, { 0.0f, 0.16f, 0.40f, 0.75f, 1.0f, 0.0f }, { 0.2f, 0.2f, 0.35f, 0.7f, 0.85f, 0.3f }, 1.3f };
static const WfxMade WFX_MADE[VANACORE_GFX_TRAIL_STYLES] = {
    [VANACORE_GFX_TRAIL_SOFT] = { .look = &WFX_SOFT, .share = 1.0f },
    [VANACORE_GFX_TRAIL_EDGE] = { .look = &WFX_EDGE, .share = 1.0f },
    [VANACORE_GFX_TRAIL_STARS] = { .look = &WFX_SOFT, .share = 0.35f, .stars = 1.0f },
    [VANACORE_GFX_TRAIL_MIRROR] = { .look = &WFX_RIM, .share = 1.0f },
    [VANACORE_GFX_TRAIL_FLAME] = { .body = { WFX_BLAZE, 0, 2.6f, 0.95f, 0.58f, 1.0f } },
    [VANACORE_GFX_TRAIL_ICE] = { .body = { WFX_MIST, 0, 2.6f, 0.45f, 0.36f, 0.7f }, .lit = { WFX_ICE, 0, 2.6f, 0.50f, 0.02f, 1.0f, 0.45f, 0.95f, 0.05f }, .look = &WFX_VEIL, .share = 0.30f, .stars = 0.35f },
    [VANACORE_GFX_TRAIL_WIND] = { .body = { WFX_MIST, 0, 4.0f, 0.42f, 0.36f, 0.9f }, .lit = { WFX_WISPS, 0, 4.0f, 0.10f, 0.06f, 0.95f, 0.45f, 1.0f, 0.0f }, .look = &WFX_VEIL, .share = 0.36f },
    [VANACORE_GFX_TRAIL_STONE] = { .body = { WFX_MIST, 1, 4.0f, 0.75f, 0.50f, 0.8f }, .under = { WFX_STONES, 1, 2.6f, 0.10f, 0.02f, 0.85f, 0.0f, 0.62f, 0.45f }, .look = &WFX_VEIL, .share = 0.60f },
    [VANACORE_GFX_TRAIL_LIGHTNING] = { .body = { WFX_ARCS, 0, 2.6f, 0.80f, 0.50f, 0.8f }, .look = &WFX_VEIL, .share = 0.40f },
    [VANACORE_GFX_TRAIL_WATER] = { .body = { WFX_FLOW, 0, 2.6f, 0.60f, 0.44f, 0.8f }, .lit = { WFX_FOAM, 0, 2.6f, 0.05f, 0.05f, 0.80f, 0.55f, 0.80f, 0.06f }, .look = &WFX_VEIL, .share = 0.25f },
    [VANACORE_GFX_TRAIL_STREAM] = { .ribbon = 0.9f, .ribbon_of = WFX_FLOW },
    [VANACORE_GFX_TRAIL_BREEZE] = { .ribbon = 2.4f, .ribbon_of = WFX_WISPS },
    [VANACORE_GFX_TRAIL_LIGHT] = { .body = { WFX_RAYS, 0, 4.0f, 0.50f, 0.46f, 0.8f }, .lit = { WFX_STROKES, 0, 4.0f, 0.20f, 0.10f, 0.95f, 0.6f, 0.45f, 0.0f }, .look = &WFX_DAWN, .share = 0.55f, .stars = 0.7f },
    [VANACORE_GFX_TRAIL_SHADOW] = { .body = { WFX_BLAZE, 0, 2.6f, 0.75f, 0.34f, 1.0f }, .under = { WFX_FLAMES, 1, 2.6f, 0.75f, 0.05f, 1.0f, 0.0f, 0.07f, 0.0f }, .lit = { WFX_FLAMES, 0, 2.6f, 0.95f, 0.36f, 1.0f, 0.2f, 0.50f, 0.0f },
                                    .look = &WFX_EDGE, .share = 0.40f },
};
