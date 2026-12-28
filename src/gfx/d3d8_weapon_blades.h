/* d3d8_weapon_fx.h's energy blades (core\weaponshapes.cpp's axes, scythes and the rest): an include unit of it, after its beams. It uses
 * that file's statics and is no file of its own.
 *
 * A blade comes as a trail does, one style of it (VANACORE_GFX_TRAIL_ENERGY), a cut across it at a time from one end to the other: its
 * back and its edge, their colour, how thick it is and how far its light goes round it. Its outline is white, as a light saber's middle
 * is, and what's between is a pane of its colour. A thin one is white right across. Seen from the side, where it has no width, it's as
 * wide as it's thick. */
#pragma once

#define WFX_EDGE_WIDE 0.017f /* yalms: the white along each edge of one that's a yalm or two away */

/* A cut across a blade as it's seen: its two sides, and the way out from each */
typedef struct WfxCut
{
    float back[3], front[3], out[3]; /* out: from front; back's is the other way */
    float half, r, halo, rgba[4];
} WfxCut;

static WfxCut wfx_cut(const WfxEye* e, const float (*a)[VANACORE_GFX_TRAIL_FLOATS], uint32_t n, uint32_t i, float times)
{
    WfxCut o;
    const float *at = a[i], *was = a[i > 0 ? i - 1 : 0], *next = a[i + 1 < n ? i + 1 : n - 1];
    float along[3], to[3], across[3];
    for (int c = 0; c < 3; ++c)
    {
        o.back[c] = at[c], o.front[c] = at[3 + c];
        along[c] = next[c] + next[3 + c] - was[c] - was[3 + c];
        to[c] = e->eye[c] - 0.5f * (at[c] + at[3 + c]);
        across[c] = at[3 + c] - at[c];
    }
    const float off = wfx_unit(to), least = 0.7f * off * e->pixel;
    wfx_unit(along);
    wfx_cross(o.out, along, to);
    if (wfx_unit(o.out) < 1e-3f) /* (looked at along it) */
        memcpy(o.out, e->right, sizeof o.out);
    /* towards the edge; at a point, where it has no width, as its neighbour's is */
    float edge[3];
    for (int c = 0; c < 3; ++c)
        edge[c] = across[c] + 0.01f * (next[3 + c] - next[c] + was[3 + c] - was[c]);
    if (wfx_dot(o.out, edge) < 0.0f)
        for (int c = 0; c < 3; ++c)
            o.out[c] = -o.out[c];
    o.half = 0.5f * wfx_unit(across);
    o.r = gfx_maxf(at[7], least), o.halo = gfx_maxf(at[8], 2.0f * least);
    wfx_rgba(o.rgba, at + 6, times);
    o.rgba[3] *= wfx_clear(e, at);
    return o;
}

/* A place on a cut: `in` of the way from its back to its front, or past the nearer of the two by `past` */
static void wfx_on_cut(float o[4], const WfxCut* c, float in, float past, uint32_t ink)
{
    for (int k = 0; k < 3; ++k)
        o[k] = c->back[k] + (c->front[k] - c->back[k]) * in + c->out[k] * (in < 0.5f ? -past : past);
    memcpy(o + 3, &ink, sizeof ink);
}

/* A blade's white, with a little of its colour */
static void wfx_edge_ink(float o[4], const WfxCut* c)
{
    for (int k = 0; k < 3; ++k)
        o[k] = 0.12f * c->rgba[k] + 0.88f;
    o[3] = gfx_minf(c->rgba[3] * 1.18f, 1.0f);
}
/* How much of a pane there is between its edges: 0, it's too thin for one, to 1 */
static float wfx_pane_of(const WfxCut* c) { return saturate_f((c->half - WFX_EDGE_WIDE) / WFX_EDGE_WIDE); }

/* The light round it, added: its corners across, and how many */
#define WFX_HALO_ACROSS 7
static void wfx_halo_across(float o[][4], const WfxCut* c, float wide)
{
    static const float IN[WFX_HALO_ACROSS] = { 0, 0, 0, 0.5f, 1, 1, 1 }, PAST[WFX_HALO_ACROSS] = { 1, 0.35f, 0, 0, 0, 0.35f, 1 };
    const float shown[WFX_HALO_ACROSS] = { 0, 0.42f, 1, 1.0f - 0.55f * wfx_pane_of(c), 1, 0.42f, 0 }; /* (a pane's less in the middle) */
    for (int j = 0; j < WFX_HALO_ACROSS; ++j)
        wfx_on_cut(o[j], c, IN[j], j == 3 ? 0.0f : (0.5f * c->r + PAST[j] * c->halo) * wide, wfx_ink(c->rgba, shown[j]));
}
/* The blade itself, laid over */
#define WFX_PANE_ACROSS 8
static void wfx_pane_across(float o[][4], const WfxCut* c)
{
    const float edge = WFX_EDGE_WIDE, whole = wfx_pane_of(c);
    float white[4];
    wfx_edge_ink(white, c);
    const float pane[4] = { 0.55f * c->rgba[0] + 0.45f - 0.30f * whole, 0.55f * c->rgba[1] + 0.45f - 0.30f * whole, 0.55f * c->rgba[2] + 0.45f - 0.30f * whole, white[3] };
    const float in = c->half > 1e-5f ? gfx_minf(0.5f * edge / c->half, 0.5f) : 0.5f, soft = gfx_minf(1.9f * in, 0.5f);
    const uint32_t gone = wfx_ink(white, 0.0f), all = wfx_ink(white, 1.0f), mid = whole > 0.0f ? wfx_ink(pane, 1.0f - 0.62f * whole) : all;
    wfx_on_cut(o[0], c, 0, c->r, gone), wfx_on_cut(o[1], c, 0, 0.5f * c->r, all);
    wfx_on_cut(o[2], c, in - 1e-4f, 0, all), wfx_on_cut(o[3], c, soft - 1e-4f, 0, mid);
    wfx_on_cut(o[4], c, 1.0f - soft + 1e-4f, 0, mid), wfx_on_cut(o[5], c, 1.0f - in + 1e-4f, 0, all);
    wfx_on_cut(o[6], c, 1, 0.5f * c->r, all), wfx_on_cut(o[7], c, 1, c->r, gone);
}

/* Past the end of one, round: from its front round by where it was going to its back */
static void wfx_blade_end(const WfxEye* e, const WfxCut* c, const WfxCut* in, int lit, float wide)
{
    enum { PARTS = 8 };
    float out[3], to[3], back[3];
    for (int k = 0; k < 3; ++k)
    {
        const float mid = 0.5f * (c->back[k] + c->front[k]);
        to[k] = e->eye[k] - mid, back[k] = mid - 0.5f * (in->back[k] + in->front[k]);
    }
    wfx_unit(to);
    wfx_cross(out, to, c->out), wfx_unit(out);
    const float sign = wfx_dot(out, back) < 0.0f ? -1.0f : 1.0f;
    float white[4];
    wfx_edge_ink(white, c);
    /* rings of it, out from the cut's own ends: how far, and how much shows */
    const float far_[4] = { 0, lit ? 0.5f * c->r * wide : 0.5f * c->r, lit ? (0.5f * c->r + 0.35f * c->halo) * wide : c->r, lit ? (0.5f * c->r + c->halo) * wide : c->r };
    const float shown[4] = { 1, 1, lit ? 0.42f : 0.0f, 0 };
    float at[2][4][4];
    for (int i = 0; i <= PARTS + 1; ++i)
    {
        const int t = i > PARTS / 2 ? i - 1 : i; /* (a quarter round the front, straight over to the back, and a quarter round that) */
        const float w = 3.14159265f * (float)t / (float)PARTS, x = cosf(w), y = sinf(w) * sign;
        const float* p = i > PARTS / 2 ? c->back : c->front;
        for (int j = 0; j < 4; ++j)
        {
            const uint32_t ink = wfx_ink(lit ? c->rgba : white, shown[j]);
            wfx_at(at[i & 1][j], p, c->out, x * far_[j], out, y * far_[j], ink);
        }
        for (int j = 0; i > 0 && j < (lit ? 3 : 2); ++j)
            wfx_quad(at[0][j], at[1][j], at[1][j + 1], at[0][j + 1]);
    }
}

/* One blade's part: its light (`lit`), `wide` times as far, or itself */
static void wfx_blade(const WfxEye* e, const float (*a)[VANACORE_GFX_TRAIL_FLOATS], uint32_t n, int lit, float wide, float times)
{
    const int across = lit ? WFX_HALO_ACROSS : WFX_PANE_ACROSS;
    float at[2][WFX_PANE_ACROSS][4];
    WfxCut cut[2];
    for (uint32_t i = 0; i < n; ++i)
    {
        cut[i & 1] = wfx_cut(e, a, n, i, times);
        if (lit)
            wfx_halo_across(at[i & 1], &cut[i & 1], wide);
        else
            wfx_pane_across(at[i & 1], &cut[i & 1]);
        for (int j = 0; i > 0 && j + 1 < across; ++j)
            wfx_quad(at[0][j], at[1][j], at[1][j + 1], at[0][j + 1]);
        if (i == 1)
            wfx_blade_end(e, &cut[0], &cut[1], lit, wide);
        if (i > 0 && i + 1 == n)
            wfx_blade_end(e, &cut[i & 1], &cut[(i + 1) & 1], lit, wide);
    }
}

/* The frame's: their light or themselves; into the glow's picture (`glow`: the strongest asked for) their light alone */
static void wfx_blades(const WfxEye* e, int lit, float glow)
{
    for (uint32_t i = 0; i < g_wfx.ntrails; ++i)
        if (g_wfx.trails[i].style == VANACORE_GFX_TRAIL_ENERGY)
            wfx_blade(e, &g_wfx.across[g_wfx.trails[i].from], g_wfx.trails[i].n, lit, glow > 0.0f ? 0.5f : 1.0f, glow > 0.0f ? g_wfx.trails[i].strength / glow : 1.0f);
}
