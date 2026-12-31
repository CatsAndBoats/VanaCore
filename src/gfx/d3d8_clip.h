/* d3d8.c's user clip planes (SetClipPlane, D3DRS_CLIPPLANEENABLE): an include unit of d3d8.c, in its scope; it is no file of
 * its own. The game sets none (it only ever writes 0 to the render state); an Ashita plugin may.
 *
 * Direct3D 8 takes a plane in world space for a fixed-function draw and in clip space for a vertex shader's, and keeps what's
 * on its positive side. The back ends' vertex functions clip in clip space alone (gfx_hlsl.c gfx_hlsl_vs_return), so a
 * fixed-function draw's planes are taken there first, through the inverse of its view and projection. */
#pragma once

#define MAX_CLIP_PLANES 8 /* CAPS8's MaxUserClipPlanes */

static int inv4(const float* m, float* o); /* d3d8_kerb.h */
static void mat_mul(float* r, const float* a, const float* b);

static void IDirect3DDevice8_SetClipPlane(Guest* g)
{
    if (ARG(1) >= MAX_CLIP_PLANES)
        RET(D3DERR_INVALIDCALL, 3);
    Mask* m;
    State* s = target(&m);
    memcpy(s->clip[ARG(1)], ARGP(2), 16);
    if (m)
        m->clip[ARG(1)] = 1;
    RET(D3D_OK, 3);
}

#ifdef VANACORE
static void IDirect3DDevice8_GetClipPlane(Guest* g)
{
    if (ARG(1) >= MAX_CLIP_PLANES)
        RET(D3DERR_INVALIDCALL, 3);
    memcpy(ARGP(2), g_dev.cur.clip[ARG(1)], 16);
    RET(D3D_OK, 3);
}
#endif

/* Plane p given to a draw, taken to clip space by the inverse of what takes its own space there: in texture matrices 6 and 7,
 * four planes to each, its numbers down row p % 4 as the shader sees it */
static void clip_plane_put(GfxDraw* d, int p, const float inv[16], const float plane[4])
{
    float* m = d->u.texm[6 + p / 4];
    for (int c = 0; c < 4; ++c)
        m[c * 4 + p % 4] = inv[c * 4] * plane[0] + inv[c * 4 + 1] * plane[1] + inv[c * 4 + 2] * plane[2] + inv[c * 4 + 3] * plane[3];
}

/* The enabled planes given to a draw. One that isn't enabled stays zeros, which clip nothing. Left out of a draw already transformed (XYZRHW), as
 * in Direct3D 8, and of one whose own stages 6 and 7 transform their coordinates. */
static void clip_planes(GfxDraw* d, const State* s)
{
    const uint32_t on = s->rs[136] ? s->rs[152] & 0xFF : 0; /* CLIPPING, CLIPPLANEENABLE */
    if (!on || d->vs.rhw || d->vs.ttf[6] || d->vs.ttf[7])
        return;
    float inv[16] = { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1 };
    if (!d->vs.prog)
    {
        float vp[16];
        mat_mul(vp, s->xf[2], s->xf[3]);
        if (!inv4(vp, inv))
            return;
    }
    memset(d->u.texm[6], 0, 2 * sizeof d->u.texm[6]);
    for (int p = 0; p < MAX_CLIP_PLANES; ++p)
    {
        if (!(on >> p & 1))
            continue;
        float plane[4];
        memcpy(plane, s->clip[p], sizeof plane);
        clip_plane_put(d, p, inv, plane);
    }
    d->vs.clip = 1;
}
