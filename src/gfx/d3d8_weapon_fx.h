/* d3d8.c's light sabers, weapon trails and sparks (vana.world.saber, trail and sparks; core\weaponfx.cpp says where they are): an
 * include unit of d3d8.c, after d3d8_weapon_glow.h. It uses that file's statics and is no file of its own.
 *
 * The game's thread gives beams and trails for the frame being drawn (d3d8_weapon_beams, d3d8_weapon_trail). At the scene's end the
 * rods (a saber's hilt) are drawn into the world, solid, before its effects (weapon_fx_solid); what glows goes into the weapons' glow's
 * picture (weapon_fx_glow); and the light itself is laid after the effects (weapon_fx_lay), tested against the scene's depth and not
 * written to it. While frame generation makes frames it's drawn over the upscaler's output, as the weathers' particles are
 * (GfxDraw.fg_late): with the scene, a swing was moved with the ground behind it.
 *
 * Nothing is kept, made or drawn on a frame without any. */
#pragma once

#define WFX_BEAMS 2048   /* the most beams a frame */
#define WFX_ACROSS 2048  /* ... places along all its trails */
#define WFX_TRAILS 32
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
    struct { uint32_t from, n; float strength; } trails[WFX_TRAILS];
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

void d3d8_weapon_trail(const float* across, uint32_t count, float strength)
{
    const uint32_t room = WFX_ACROSS - g_wfx.nacross;
    count = count < room ? count : room;
    if (count < 2 || g_wfx.ntrails >= WFX_TRAILS)
        return;
    memcpy(g_wfx.across[g_wfx.nacross], across, count * sizeof g_wfx.across[0]);
    g_wfx.trails[g_wfx.ntrails].from = g_wfx.nacross, g_wfx.trails[g_wfx.ntrails].n = count, g_wfx.trails[g_wfx.ntrails].strength = strength;
    g_wfx.ntrails++, g_wfx.nacross += count;
}

static void weapon_fx_present(void) { g_wfx.nbeams = g_wfx.nacross = g_wfx.ntrails = 0; }

/* The strongest glow asked of the frame's beams and trails, 0 none */
static float weapon_fx_glow_most(void)
{
    float most = 0.0f;
    for (uint32_t i = 0; i < g_wfx.nbeams; ++i)
        most = gfx_maxf(most, g_wfx.beams[i][12]);
    for (uint32_t i = 0; i < g_wfx.ntrails; ++i)
        most = gfx_maxf(most, g_wfx.trails[i].strength);
    return most;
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

/* A rod, its sides shaded as if lit from above */
static void wfx_rod(const WfxEye* e, const float* m)
{
    float along[3] = { m[3] - m[0], m[4] - m[1], m[5] - m[2] }, x[3], y[3], rgba[2][4];
    if (wfx_unit(along) <= 1e-4f)
        return;
    const float any[3] = { fabsf(along[0]) < 0.8f ? 1.0f : 0.0f, 0.0f, fabsf(along[0]) < 0.8f ? 0.0f : 1.0f };
    wfx_cross(x, along, any), wfx_unit(x), wfx_cross(y, along, x);
    for (int k = 0; k < 2; ++k)
        wfx_rgba(rgba[k], m + 10 + k, 1.0f);
    for (int i = 0; i < 12; ++i)
    {
        float v[4][4], end[4];
        uint32_t ink[2] = { 0, 0 };
        for (int j = 0; j < 2; ++j)
        {
            const float t = 6.2831853f * (float)(i + j) / 12.0f, cx = cosf(t), cy = sinf(t);
            const float up = -(x[1] * cx + y[1] * cy), shade = 0.55f + 0.45f * up; /* (height runs down) */
            for (int k = 0; k < 2; ++k)
            {
                float lit[4] = { rgba[k][0] * e->light[0] * shade, rgba[k][1] * e->light[1] * shade, rgba[k][2] * e->light[2] * shade, 1.0f };
                ink[k] = wfx_ink(lit, 1.0f);
                wfx_at(v[k * 2 + j], m + k * 3, x, cx * m[6 + k], y, cy * m[6 + k], ink[k]);
            }
        }
        wfx_quad(v[0], v[1], v[3], v[2]);
        for (int k = 0; k < 2; ++k)
        {
            wfx_at(end, m + k * 3, x, 0.0f, NULL, 0.0f, ink[k]);
            wfx_quad(end, v[k * 2], v[k * 2 + 1], v[k * 2 + 1]);
        }
    }
}

/* A trail: a sheet from where the blade was to where it is, faint by the hand and bright at the tip */
static void wfx_trail(const WfxEye* e, const float (*a)[VANACORE_GFX_TRAIL_FLOATS], uint32_t n, float times)
{
    static const float AT[5] = { 0.0f, 0.4f, 0.8f, 0.97f, 1.02f }, INK[5] = { 0.0f, 0.22f, 0.65f, 1.0f, 0.0f };
    float was[5][4];
    for (uint32_t i = 0; i < n; ++i)
    {
        float now[5][4], rgba[4];
        const float blade[3] = { a[i][3] - a[i][0], a[i][4] - a[i][1], a[i][5] - a[i][2] };
        wfx_rgba(rgba, a[i] + 6, times);
        rgba[3] *= wfx_clear(e, a[i] + 3);
        for (int k = 0; k < 5; ++k)
            wfx_at(now[k], a[i], blade, AT[k], NULL, 0.0f, wfx_ink(rgba, INK[k]));
        for (int k = 0; i && k < 4; ++k)
            wfx_quad(was[k], was[k + 1], now[k + 1], now[k]);
        memcpy(was, now, sizeof was);
    }
}

/* ---- the draws ---- */

/* What's in g_wfx.out, drawn and emptied: solid (VANACORE_GFX_BEAM_ROD), laid over, or added */
static void wfx_draw(const GfxScene* s, int kind, int late)
{
    static const float I[16] = { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1 };
    static GfxDraw d;
    WfxVerts* const o = &g_wfx.out;
    memset(&d, 0, sizeof d);
    d.vs.el[GFX_R_POSITION] = (GfxElem){ 1, 0, GFX_FLOAT3, 0 };
    d.vs.el[GFX_R_DIFFUSE] = (GfxElem){ 1, 0, GFX_D3DCOLOR, 0 };
    d.u.offset[GFX_R_DIFFUSE] = 12, d.u.stride[0] = 16;
    d.fs.nstages = 1;
    d.fs.st[0] = (GfxStage){ 2 /* SELECTARG1 */, 0 /* DIFFUSE */, 0, 1, 2, 0, 0, 1, 1, 0, 0, 2 };
    if (kind == VANACORE_GFX_BEAM_ROD && s->fog[2] != 0.0f) /* (the light's is worked out in its colours: wfx_clear) */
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
    if (kind != VANACORE_GFX_BEAM_ROD)
        d.pipe.blend = 1, d.pipe.src = 5, d.pipe.dst = kind == VANACORE_GFX_BEAM_ADDED ? 2 : 6, d.pipe.op = 1;
    d.depth.zenable = 1, d.depth.zwrite = kind == VANACORE_GFX_BEAM_ROD, d.depth.zfunc = 4;
    d.cull = 1, d.fill = 3;
    /* a hilt is a piece of whoever holds it, and marked as one: as the world's, the settled snow lay white on it, and its own wearer's
     * shadow made it black */
    d.model = kind == VANACORE_GFX_BEAM_ROD ? 2 : 0;
    d.prim = GFX_TRIANGLELIST;
    d.fg_late = (uint8_t)late;
    for (uint32_t at = 0; at < o->n; at += WFX_PART)
    {
        const uint32_t n = o->n - at < WFX_PART ? o->n - at : WFX_PART;
        d.data[0] = o->v + (size_t)at * 4, d.size[0] = n * 16, d.count = n / 3;
        gfx_draw(&d);
    }
    o->n = 0;
}

/* At the scene's end, before its effects: the rods into the world */
static void weapon_fx_solid(GfxTex* color, GfxTex* depth, const GfxScene* s)
{
    int any = 0;
    for (uint32_t i = 0; i < g_wfx.nbeams; ++i)
        any |= (int)g_wfx.beams[i][8] == VANACORE_GFX_BEAM_ROD;
    if (!any || !color || !depth)
        return;
    const WfxEye e = wfx_eye(s);
    for (uint32_t i = 0; i < g_wfx.nbeams; ++i)
        if ((int)g_wfx.beams[i][8] == VANACORE_GFX_BEAM_ROD)
            wfx_rod(&e, g_wfx.beams[i]);
    gfx_set_targets(color, 0, 0, depth);
    wfx_draw(s, VANACORE_GFX_BEAM_ROD, 0);
}

/* What glows, into the weapons' glow's picture, which is being drawn (weapon_glow_fill): each as its share of the strongest */
static void weapon_fx_glow(const GfxScene* s, float most)
{
    if (weapon_fx_glow_most() <= 0.0f)
        return;
    const WfxEye e = wfx_eye(s);
    for (uint32_t i = 0; i < g_wfx.nbeams; ++i)
        if (g_wfx.beams[i][12] > 0.0f)
            wfx_beam(&e, g_wfx.beams[i], 0.5f, g_wfx.beams[i][12] / most);
    for (uint32_t i = 0; i < g_wfx.ntrails; ++i)
        if (g_wfx.trails[i].strength > 0.0f)
            wfx_trail(&e, &g_wfx.across[g_wfx.trails[i].from], g_wfx.trails[i].n, g_wfx.trails[i].strength / most);
    wfx_draw(s, VANACORE_GFX_BEAM_ADDED, 0);
}

/* After the scene's effects: the light over the scene, a saber's white middle over its own light */
static void weapon_fx_lay(GfxTex* color, GfxTex* depth, const GfxScene* s)
{
    if ((!g_wfx.nbeams && !g_wfx.ntrails) || !color || !depth)
        return;
    const int late = gfx_dlss_framegen_state(NULL, 0) == 2;
    const WfxEye e = wfx_eye(s);
    gfx_set_targets(color, 0, 0, depth);
    for (uint32_t i = 0; i < g_wfx.ntrails; ++i)
        wfx_trail(&e, &g_wfx.across[g_wfx.trails[i].from], g_wfx.trails[i].n, 1.0f);
    for (int kind = VANACORE_GFX_BEAM_ADDED; kind >= VANACORE_GFX_BEAM_OVER; --kind)
    {
        for (uint32_t i = 0; i < g_wfx.nbeams; ++i)
            if ((int)g_wfx.beams[i][8] == kind)
                wfx_beam(&e, g_wfx.beams[i], 1.0f, 1.0f);
        if (g_wfx.out.n)
            wfx_draw(s, kind, late);
    }
}
