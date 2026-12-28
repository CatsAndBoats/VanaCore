/* d3d8.c's light sabers, weapon trails and sparks (vana.world.saber, trail and sparks; core\weaponfx.cpp says where they are): an
 * include unit of d3d8.c, after d3d8_weapon_glow.h. It uses that file's statics and is no file of its own.
 *
 * The game's thread gives beams and trails for the frame being drawn (d3d8_weapon_beams, d3d8_weapon_trail). At the scene's end the
 * light sabers' hilts are drawn into the world, solid, before its effects (weapon_fx_solid); what glows goes into the weapons' glow's
 * picture (weapon_fx_glow); and the light itself is laid after the effects (weapon_fx_lay), tested against the scene's depth and not
 * written to it. While frame generation makes frames it's drawn over the upscaler's output, as the weathers' particles are
 * (GfxDraw.fg_late): with the scene, a swing was moved with the ground behind it.
 *
 * Nothing is kept, made or drawn on a frame without any. */
#pragma once

#define WFX_BEAMS 2048   /* the most beams a frame */
#define WFX_ACROSS 6144  /* ... places along all its trails */
#define WFX_TRAILS 160
#define WFX_PART 49152u  /* the most vertices to a draw (threes) */

typedef struct WfxVerts
{
    float* v; /* x, height, y and a D3DCOLOR's bits */
    uint32_t n, cap;
} WfxVerts;

static struct
{
    float beams[WFX_BEAMS][VANACORE_GFX_BEAM_FLOATS];
    float across[WFX_ACROSS][VANACORE_GFX_TRAIL_FLOATS];
    struct { uint32_t from, n; float strength; int style; } trails[WFX_TRAILS];
    uint32_t nbeams, nacross, ntrails;
    WfxVerts out;
} g_wfx;

void d3d8_weapon_beams(const float* beams, uint32_t count)
{
    const uint32_t room = WFX_BEAMS - g_wfx.nbeams;
    count = count < room ? count : room;
    memcpy(g_wfx.beams[g_wfx.nbeams], beams, count * sizeof g_wfx.beams[0]);
    g_wfx.nbeams += count;
}

void d3d8_weapon_trail(const float* across, uint32_t count, float strength, int own, int style)
{
    const uint32_t room = WFX_ACROSS - g_wfx.nacross;
    count = count < room ? count : room;
    if (count < 2 || g_wfx.ntrails >= WFX_TRAILS)
        return;
    memcpy(g_wfx.across[g_wfx.nacross], across, count * sizeof g_wfx.across[0]);
    for (uint32_t i = 0; own && i < count; ++i)
    {
        uint32_t ink; /* (0xAARRGGBB, never a float by itself: weaponparts.hpp's put_ink) */
        memcpy(&ink, &g_wfx.across[g_wfx.nacross + i][6], sizeof ink);
        ink = (ink & 0xFF000000u) | weapon_own_ink(own, ink & 0xFFFFFFu);
        memcpy(&g_wfx.across[g_wfx.nacross + i][6], &ink, sizeof ink);
    }
    g_wfx.trails[g_wfx.ntrails].from = g_wfx.nacross, g_wfx.trails[g_wfx.ntrails].n = count, g_wfx.trails[g_wfx.ntrails].strength = strength, g_wfx.trails[g_wfx.ntrails].style = style;
    g_wfx.ntrails++, g_wfx.nacross += count;
}

static uint32_t *wfx_motes(void), *wfx_hilts(void), *wfx_prints(void); /* d3d8_weapon_motes.h, _hilts.h, d3d8_prints.h: how many the frame has */

/* The frame's are done with; whether there were any */
static int weapon_fx_present(void)
{
    const int any = g_wfx.nbeams || g_wfx.ntrails || *wfx_motes() || *wfx_hilts() || *wfx_prints();
    g_wfx.nbeams = g_wfx.nacross = g_wfx.ntrails = *wfx_motes() = *wfx_hilts() = *wfx_prints() = 0;
    return any;
}
static float wfx_motes_most(void), wfx_prints_most(void);

/* The strongest glow asked of the frame's beams and trails, 0 none */
static float weapon_fx_glow_most(void)
{
    float most = 0.0f;
    for (uint32_t i = 0; i < g_wfx.nbeams; ++i)
        most = gfx_maxf(most, g_wfx.beams[i][12]);
    for (uint32_t i = 0; i < g_wfx.ntrails; ++i)
        most = gfx_maxf(most, g_wfx.trails[i].strength);
    return gfx_maxf(gfx_maxf(most, wfx_motes_most()), wfx_prints_most());
}

/* ---- the camera ---- */

typedef struct WfxEye
{
    float eye[3], right[3], up[3], ahead[3];
    float pixel;          /* how big a pixel is a yalm away */
    float fog0, fog1;     /* the fog's start and end, fog1 0 without */
    float light[3];       /* on what is solid */
} WfxEye;

static float wfx_dot(const float* a, const float* b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
static float wfx_unit(float* a)
{
    const float l = sqrtf(wfx_dot(a, a));
    for (int c = 0; l > 1e-6f && c < 3; ++c)
        a[c] /= l;
    return l;
}
static void wfx_cross(float* o, const float* a, const float* b)
{
    o[0] = a[1] * b[2] - a[2] * b[1], o[1] = a[2] * b[0] - a[0] * b[2], o[2] = a[0] * b[1] - a[1] * b[0];
}

static WfxEye wfx_eye(const GfxScene* s)
{
    WfxEye e;
    memset(&e, 0, sizeof e);
    for (int c = 0; c < 3; ++c)
        e.right[c] = s->view[c * 4], e.up[c] = s->view[c * 4 + 1], e.ahead[c] = s->view[c * 4 + 2];
    for (int c = 0; c < 3; ++c)
        e.eye[c] = -(s->view[12] * e.right[c] + s->view[13] * e.up[c] + s->view[14] * e.ahead[c]);
    const float tall = fabsf(s->proj[5]) * (float)s->vp[3];
    e.pixel = tall > 1.0f ? 2.0f / tall : 0.001f;
    if (s->fog[2] != 0.0f && s->fog[1] > s->fog[0])
        e.fog0 = s->fog[0], e.fog1 = s->fog[1];
    wx_light(s, e.light);
    return e;
}

/* How much of a light at p is left through the fog */
static float wfx_clear(const WfxEye* e, const float* p)
{
    const float to[3] = { p[0] - e->eye[0], p[1] - e->eye[1], p[2] - e->eye[2] };
    return e->fog1 > 0.0f ? saturate_f((e->fog1 - wfx_dot(to, e->ahead)) / (e->fog1 - e->fog0)) : 1.0f;
}

/* ---- the shapes ---- */

/* (a colour is never a float by itself: a 32-bit build returns those through the x87, which changes the bits of a NaN, as a whole
 * one's are. Copied, not converted, where it lies among floats) */
static uint32_t wfx_ink(const float rgba[4], float a)
{
    const float c[3] = { rgba[0], rgba[1], rgba[2] };
    return (uint32_t)(saturate_f(rgba[3] * a) * 255.0f + 0.5f) << 24 | (uint32_t)(saturate_f(c[0]) * 255.0f) << 16 |
               (uint32_t)(saturate_f(c[1]) * 255.0f) << 8 | (uint32_t)(saturate_f(c[2]) * 255.0f);
}
static void wfx_rgba(float o[4], const float* bits, float times)
{
    uint32_t c;
    memcpy(&c, bits, sizeof c);
    o[0] = (float)(c >> 16 & 0xFF) / 255.0f * times, o[1] = (float)(c >> 8 & 0xFF) / 255.0f * times, o[2] = (float)(c & 0xFF) / 255.0f * times;
    o[3] = (float)(c >> 24) / 255.0f;
}

/* Room for n more vertices; NULL without the memory */
static float* wfx_room(uint32_t n)
{
    WfxVerts* o = &g_wfx.out;
    if (o->n + n > o->cap)
    {
        const uint32_t cap = (o->n + n) * 2 + 4096;
        float* v = (float*)realloc(o->v, (size_t)cap * 16);
        if (!v)
            return NULL;
        o->v = v, o->cap = cap;
    }
    float* at = o->v + (size_t)o->n * 4;
    o->n += n;
    return at;
}

/* a, b, c, d in order round it, each x, height, y, colour */
static void wfx_quad(const float* a, const float* b, const float* c, const float* d)
{
    float* v = wfx_room(6);
    if (!v)
        return;
    memcpy(v, a, 16), memcpy(v + 4, b, 16), memcpy(v + 8, c, 16);
    memcpy(v + 12, a, 16), memcpy(v + 16, c, 16), memcpy(v + 20, d, 16);
}
static void wfx_at(float* o, const float* p, const float* x, float kx, const float* y, float ky, uint32_t ink)
{
    for (int c = 0; c < 3; ++c)
        o[c] = p[c] + x[c] * kx + (y ? y[c] * ky : 0.0f);
    memcpy(o + 3, &ink, sizeof ink);
}

/* A round end facing the camera: from `side` round by `out` to the other side, whole to `in` of r and gone at r */
static void wfx_cap(const float* p, const float* side, const float* out, float r, float in, const float rgba[4], int parts)
{
    const uint32_t whole = wfx_ink(rgba, 1.0f), gone = wfx_ink(rgba, 0.0f);
    float mid[4], a[4], b[4], a1[4], b1[4];
    wfx_at(mid, p, side, 0.0f, NULL, 0.0f, whole);
    for (int i = 0; i < parts; ++i)
    {
        const float t0 = 3.14159265f * (float)i / (float)parts, t1 = 3.14159265f * (float)(i + 1) / (float)parts;
        const float x0 = cosf(t0) * r, y0 = sinf(t0) * r, x1 = cosf(t1) * r, y1 = sinf(t1) * r;
        wfx_at(a, p, side, x0 * in, out, y0 * in, whole), wfx_at(b, p, side, x1 * in, out, y1 * in, whole);
        wfx_at(a1, p, side, x0, out, y0, gone), wfx_at(b1, p, side, x1, out, y1, gone);
        if (in > 0.0f)
            wfx_quad(mid, a, b, b);
        wfx_quad(a, a1, b1, b);
    }
}

/* One of the light's beams, turned to the camera: `wide` times its radius, its colours times `times` */
static void wfx_beam(const WfxEye* e, const float* m, float wide, float times)
{
    float along[3] = { m[3] - m[0], m[4] - m[1], m[5] - m[2] }, side[2][3], out[2][3], rgba[2][4], r[2];
    const float len = wfx_unit(along), in = saturate_f(m[9]);
    if (len <= 1e-4f)
        memcpy(along, e->up, sizeof along);
    for (int k = 0; k < 2; ++k)
    {
        float to[3] = { e->eye[0] - m[k * 3], e->eye[1] - m[k * 3 + 1], e->eye[2] - m[k * 3 + 2] };
        const float far_ = wfx_unit(to), least = 0.7f * far_ * e->pixel;
        wfx_cross(side[k], along, to);
        if (wfx_unit(side[k]) < 1e-3f) /* (looked at along it) */
            memcpy(side[k], e->right, sizeof side[k]);
        wfx_cross(out[k], to, side[k]);
        wfx_rgba(rgba[k], m + 10 + k, times);
        r[k] = m[6 + k] * wide;
        rgba[k][3] *= wfx_clear(e, m + k * 3);
        if (r[k] < least) /* never under a pixel or so: fainter in its place */
            rgba[k][3] *= gfx_maxf(r[k] / least, 0.2f), r[k] = least;
    }
    const float across[4] = { -1.0f, -in, in, 1.0f };
    for (int i = 0; len > 1e-4f && i < 3; ++i)
    {
        float v[4][4];
        if (i == 1 && in <= 0.0f)
            continue;
        for (int k = 0; k < 2; ++k)
            for (int j = 0; j < 2; ++j)
                wfx_at(v[k * 2 + j], m + k * 3, side[k], across[i + j] * r[k], NULL, 0.0f, wfx_ink(rgba[k], i + j == 0 || i + j == 3 ? 0.0f : 1.0f));
        wfx_quad(v[0], v[1], v[3], v[2]);
    }
    if (len > 8.0f * r[1] && r[1] < 0.013f)
        return; /* (a spark's streak: its ends don't show) */
    for (int c = 0; c < 3; ++c)
        out[0][c] = -out[0][c];
    wfx_cap(m, side[0], out[0], r[0], in, rgba[0], 8);
    wfx_cap(m + 3, side[1], out[1], r[1], in, rgba[1], 8);
}

#include "d3d8_weapon_hilts.h"  /* light sabers' hilts */
#include "d3d8_weapon_blades.h" /* energy weapons' blades */
#include "d3d8_weapon_trails.h" /* the kinds of trail */
#include "d3d8_weapon_motes.h"  /* the elements on a weapon, and their trails */
static GfxDraw* wfx_made(const GfxScene* s, int kind, int late);
static void wfx_send(GfxDraw* d, const float* v, uint32_t count, uint32_t floats);
#include "d3d8_prints.h"        /* footprints */

/* ---- the draws ---- */

/* A draw of what's here, its vertices to come: solid (VANACORE_GFX_BEAM_SOLID), laid over, or added */
static GfxDraw* wfx_made(const GfxScene* s, int kind, int late)
{
    static const float I[16] = { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1 };
    static GfxDraw d;
    memset(&d, 0, sizeof d);
    d.vs.el[GFX_R_POSITION] = (GfxElem){ 1, 0, GFX_FLOAT3, 0 };
    d.vs.el[GFX_R_DIFFUSE] = (GfxElem){ 1, 0, GFX_D3DCOLOR, 0 };
    d.u.offset[GFX_R_DIFFUSE] = 12, d.u.stride[0] = 16;
    d.fs.nstages = 1;
    d.fs.st[0] = (GfxStage){ 2 /* SELECTARG1 */, 0 /* DIFFUSE */, 0, 1, 2, 0, 0, 1, 1, 0, 0, 2 };
    if (kind == VANACORE_GFX_BEAM_SOLID && s->fog[2] != 0.0f) /* (the light's is worked out in its colours: wfx_clear) */
        d.fs.fog = 3, d.u.params[2] = s->fog[0], d.u.params[3] = s->fog[1];
    memcpy(d.u.fogcolor, s->fogcolor, sizeof d.u.fogcolor);
    for (int i = 0; i < 4; ++i)
        d.u.vp[i] = (float)s->vp[i], d.u.mat_d[i] = d.u.tfactor[i] = 1.0f;
    float jit[2];
    if (!late && gfx_dlss_jitter(jit)) /* as the world's draws are moved, and so its depth */
        memcpy(&d.u.pad0[0], &jit[0], 4), memcpy(&d.u.pad0[1], &jit[1], 4);
    memcpy(d.vp, s->vp, sizeof d.vp);
    mat_mul(d.u.wvp, s->view, s->proj);
    memcpy(d.u.wv, s->view, 64), memcpy(d.u.wvit, I, 64);
    d.pipe.write_mask = 0x7;
    if (kind != VANACORE_GFX_BEAM_SOLID)
        d.pipe.blend = 1, d.pipe.src = 5, d.pipe.dst = kind == VANACORE_GFX_BEAM_ADDED ? 2 : 6, d.pipe.op = 1;
    d.depth.zenable = 1, d.depth.zwrite = kind == VANACORE_GFX_BEAM_SOLID, d.depth.zfunc = 4;
    d.cull = 1, d.fill = 3;
    /* a hilt is a piece of whoever holds it, and marked as one: as the world's, the settled snow lay white on it, and its own wearer's
     * shadow made it black */
    d.model = kind == VANACORE_GFX_BEAM_SOLID ? 2 : 0;
    d.prim = GFX_TRIANGLELIST;
    d.fg_late = (uint8_t)late;
    return &d;
}
static void wfx_send(GfxDraw* d, const float* v, uint32_t count, uint32_t floats)
{
    d->u.stride[0] = floats * 4;
    for (uint32_t at = 0; at < count; at += WFX_PART)
    {
        const uint32_t n = count - at < WFX_PART ? count - at : WFX_PART;
        d->data[0] = v + (size_t)at * floats, d->size[0] = n * floats * 4, d->count = n / 3;
        gfx_draw(d);
    }
}
/* What's in g_wfx.out, drawn and emptied */
static void wfx_draw(const GfxScene* s, int kind, int late)
{
    if (g_wfx.out.n)
        wfx_send(wfx_made(s, kind, late), g_wfx.out.v, g_wfx.out.n, 4);
    g_wfx.out.n = 0;
}
/* ... and in g_wtrail: with one of the pictures, eaten away by the vertices' alpha, its light added or `over` what's behind, or with the
 * scene's own, laid over */
/* How: laid OVER it, not added; BRIGHT: twice as bright again; HALF as sharp; SHOWS: with a second colour, whose alpha is how much
 * of it shows (WFX_VEIL_FLOATS a corner); the SCENE's own. A fire is laid over, bright as it is, or in daylight it'd be pink on the sky
 * and white on snow; into the glow's picture it's added */
enum { WFX_OVER = 1, WFX_BRIGHT = 2, WFX_HALF = 4, WFX_SHOWS = 8, WFX_SCENE = 16, WFX_VEILED = WFX_BRIGHT | WFX_HALF | WFX_SHOWS };
static void wfx_worn(const GfxScene* s, GfxTex* picture, int how, int late)
{
    if (g_wtrail.n && picture)
    {
        const int scene = how & WFX_SCENE, shows = how & WFX_SHOWS;
        GfxDraw* d = wfx_made(s, (how & (WFX_OVER | WFX_SCENE)) ? VANACORE_GFX_BEAM_OVER : VANACORE_GFX_BEAM_ADDED, late);
        d->vs.el[GFX_R_TEXCOORD0] = (GfxElem){ 1, 0, GFX_FLOAT2, 0 };
        d->u.offset[GFX_R_TEXCOORD0] = 16, d->vs.ntex = 1;
        if (shows)
            d->vs.el[GFX_R_SPECULAR] = (GfxElem){ 1, 0, GFX_D3DCOLOR, 0 }, d->u.offset[GFX_R_SPECULAR] = 24;
        d->tex[0] = picture;
        d->samp[0].addr_u = scene ? 3 : 1, d->samp[0].addr_v = d->samp[0].addr_w = 3; /* WRAP along the way, else CLAMP */
        d->samp[0].mag = d->samp[0].min = 2, d->samp[0].mip = scene ? 0 : 2;          /* LINEAR */
        d->samp[0].max_aniso = 1;
        GfxStage* st = d->fs.st;
        st[0].tex = 1, st[0].ncoord = 2;
        st[0].cop = scene ? 4 : (how & WFX_BRIGHT) ? 6 : 5, st[0].ca1 = 2, st[0].ca2 = 0; /* MODULATE, 4X or 2X: TEXTURE, DIFFUSE */
        if (!scene)
        {
            st[0].aop = 10, st[0].aa1 = 2, st[0].aa2 = 0; /* SUBTRACT: TEXTURE less DIFFUSE */
            st[1] = st[0], st[1].tex = 0;
            st[1].cop = 2, st[1].ca1 = 1;                 /* SELECTARG1: CURRENT */
            st[1].aop = (how & WFX_HALF) ? 5 : 6, st[1].aa1 = 1, st[1].aa2 = shows ? 4 : 3; /* MODULATE2X or 4X: CURRENT, SPECULAR or TFACTOR (1) */
            d->fs.nstages = 2;
        }
        wfx_send(d, g_wtrail.v, g_wtrail.n, shows ? WFX_VEIL_FLOATS : 6);
    }
    g_wtrail.n = 0;
}

/* One trail's part of a pass: first what's laid over the scene, then the light added to it. Into the glow's picture there's no scene, and
 * the light alone. What's plain light is left in g_wfx.out for the caller to draw */
static void wfx_trail(const GfxScene* s, const WfxEye* e, uint32_t i, int pass, float glow, GfxTex* scene, int late)
{
    const float times = glow > 0.0f ? g_wfx.trails[i].strength / glow : 1.0f;
    const int style = g_wfx.trails[i].style;
    const WfxMade* made = &WFX_MADE[style];
    const float (*a)[VANACORE_GFX_TRAIL_FLOATS] = &g_wfx.across[g_wfx.trails[i].from];
    const uint32_t n = g_wfx.trails[i].n;
    float wvp[16];
    mat_mul(wvp, s->view, s->proj);
    if (pass == 0)
    {
        if (scene && style == VANACORE_GFX_TRAIL_MIRROR)
            wfx_sheet(e, style, wvp, a, n, times, 1.0f);
        if (scene && style == VANACORE_GFX_TRAIL_WATER)
            wfx_lens(e, wvp, a, n);
        wfx_worn(s, scene, WFX_SCENE, late);
        if (made->under.along > 0.0f)
            wfx_picture_sheet(e, &made->under, a, n, 1.0f), wfx_worn(s, wfx_picture(made->under.picture), WFX_OVER, late);
        return;
    }
    if (made->body.along > 0.0f && !(made->body.over && glow > 0.0f))
        wfx_body(e, &made->body, a, n, times), wfx_worn(s, wfx_picture(made->body.picture), WFX_VEILED | (glow > 0.0f ? 0 : WFX_OVER), late);
    const int flame = style == VANACORE_GFX_TRAIL_FLAME;
    if (flame || style == VANACORE_GFX_TRAIL_BRUSH)
        wfx_sheet(e, style, wvp, a, n, times, 1.0f), wfx_worn(s, wfx_picture(flame ? WFX_FLAMES : WFX_STROKES), !flame ? 0 : glow > 0.0f ? WFX_BRIGHT : WFX_BRIGHT | WFX_OVER, late);
    if (made->ribbon > 0.0f)
        wfx_ribbon(e, a, n, times, made->ribbon), wfx_worn(s, wfx_picture(made->ribbon_of), WFX_VEILED | (glow > 0.0f ? 0 : WFX_OVER), late);
    if (made->lit.along > 0.0f)
        wfx_picture_sheet(e, &made->lit, a, n, times), wfx_worn(s, wfx_picture(made->lit.picture), 0, late);
    if (made->stars > 0.0f)
        wfx_stars(e, a, n, times, made->stars);
    if (made->look)
        wfx_light_trail(e, made->look, a, n, times, made->share);
    if (style == VANACORE_GFX_TRAIL_LIGHTNING)
        wfx_bolts(e, a, n, times);
}

/* The frame's trails: over the scene, or into the glow's picture (`glow`: the strongest glow asked for) */
static void wfx_trails(const GfxScene* s, const WfxEye* e, float glow, GfxTex* scene, int late)
{
    for (int pass = glow > 0.0f ? 1 : 0; pass < 2; ++pass)
        for (uint32_t i = 0; i < g_wfx.ntrails; ++i)
            if ((glow <= 0.0f || g_wfx.trails[i].strength > 0.0f) && g_wfx.trails[i].style != VANACORE_GFX_TRAIL_ENERGY)
                wfx_trail(s, e, i, pass, glow, scene, late);
}

/* The frame's motes: those laid over the scene and then those of light, or into the glow's picture as their share of the strongest */
static void wfx_mote_draws(const GfxScene* s, const WfxEye* e, float glow, int late)
{
    for (int part = glow > 0.0f ? 2 : 0; part < 4; ++part) /* (over, light; and of each the veils last) */
    {
        const int lit = part > 1;
        if (part & 1)
        {
            for (int kind = 0; kind < (int)(sizeof WFX_VEILS / sizeof WFX_VEILS[0]); ++kind)
            {
                wfx_veils(e, kind, lit, glow);
                if (g_wtrail.n)
                    wfx_worn(s, wfx_picture(WFX_VEILS[kind].picture), WFX_VEILED | (glow > 0.0f ? 0 : WFX_OVER), late);
            }
            continue;
        }
        for (uint32_t i = 0; i < g_wmote.n; ++i)
        {
            const float* m = g_wmote.mote[i];
            if (((int)m[10] == VANACORE_GFX_BEAM_OVER) == !lit && wfx_veil_kind(m) < 0 && (glow <= 0.0f || m[13] > 0.0f))
                wfx_mote(e, m, glow > 0.0f ? m[13] / glow : 1.0f);
        }
        if (g_wtrail.n)
            wfx_worn(s, wfx_picture(WFX_MOTE), lit ? 0 : WFX_OVER, late);
    }
}

/* A copy of the scene as it is now, for the mirrors and the water: NULL without any this frame, or when there's no making one */
static GfxTex* grab_scene(const Obj* from); /* d3d8_grab.h */
static GfxTex* wfx_scene_copy(void)
{
    int any = 0;
    for (uint32_t i = 0; i < g_wfx.ntrails; ++i)
        any |= g_wfx.trails[i].style == VANACORE_GFX_TRAIL_MIRROR || g_wfx.trails[i].style == VANACORE_GFX_TRAIL_WATER;
    const Obj* from = any ? obj(g_scene_obj) : NULL;
    return from && from->gpu == g_scene.rt ? grab_scene(from) : NULL;
}

/* At the scene's end, before its effects: the hilts into the world, and the footprints of paint */
static void weapon_fx_solid(GfxTex* color, GfxTex* depth, const GfxScene* s)
{
    if ((!g_whilt.n && !g_wprint.n) || !color || !depth)
        return;
    const WfxEye e = wfx_eye(s);
    for (uint32_t i = 0; i < g_whilt.n; ++i)
        wfx_hilt(&e, g_whilt.hilt[i]);
    gfx_set_targets(color, 0, 0, depth);
    wfx_draw(s, VANACORE_GFX_BEAM_SOLID, 0);
    wfx_print_draws(s, &e, WFX_PRINTS_PAINT, 0.0f, 0);
}

/* What glows, into the weapons' glow's picture, which is being drawn (weapon_glow_fill): each as its share of the strongest */
static void weapon_fx_glow(const GfxScene* s, float most)
{
    if (weapon_fx_glow_most() <= 0.0f)
        return;
    const WfxEye e = wfx_eye(s);
    wfx_print_draws(s, &e, WFX_PRINTS_LIT, most, 0);
    for (uint32_t i = 0; i < g_wfx.nbeams; ++i)
        if (g_wfx.beams[i][12] > 0.0f)
            wfx_beam(&e, g_wfx.beams[i], 0.5f, g_wfx.beams[i][12] / most);
    wfx_trails(s, &e, most, NULL, 0);
    wfx_mote_draws(s, &e, most, 0);
    wfx_blades(&e, 1, most);
    wfx_draw(s, VANACORE_GFX_BEAM_ADDED, 0);
}

/* After the scene's effects: the light over the scene, a saber's white middle over its own light */
static void weapon_fx_lay(GfxTex* color, GfxTex* depth, const GfxScene* s)
{
    if ((!g_wfx.nbeams && !g_wfx.ntrails && !g_wmote.n && !g_wprint.n) || !color || !depth)
        return;
    const int late = gfx_dlss_framegen_state(NULL, 0) == 2;
    const WfxEye e = wfx_eye(s);
    GfxTex* const scene = wfx_scene_copy();
    gfx_set_targets(color, 0, 0, depth);
    wfx_print_draws(s, &e, WFX_PRINTS_UNDER, 0.0f, late);
    wfx_print_draws(s, &e, WFX_PRINTS_LIT, 0.0f, late);
    wfx_trails(s, &e, 0.0f, scene, late);
    wfx_mote_draws(s, &e, 0.0f, late);
    for (int kind = VANACORE_GFX_BEAM_ADDED; kind >= VANACORE_GFX_BEAM_OVER; --kind)
    {
        for (uint32_t i = 0; i < g_wfx.nbeams; ++i)
            if ((int)g_wfx.beams[i][8] == kind)
                wfx_beam(&e, g_wfx.beams[i], 1.0f, 1.0f);
        wfx_blades(&e, kind == VANACORE_GFX_BEAM_ADDED, 0.0f);
        if (g_wfx.out.n)
            wfx_draw(s, kind, late);
    }
}
