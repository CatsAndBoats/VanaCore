/* What build_draw works out of the game's state that's mostly as it was the draw before: the transforms, the lights, and the
 * vertices a draw's indices span. d3d8.c includes this before build_draw, after State, mat_mul, normal_matrix and xform. It is no
 * file of its own.
 *
 * Why (issue #60): the game sets the same state again before every few triangles of a character, so a crowd's 1,500 indexed draws
 * a frame had the same matrices multiplied and the same three lights turned into the camera's space each time - for each light of
 * each draw two square roots and cosines, calls into the library in a 32-bit build. Each is kept with what it was made from and
 * made again only when that differs, so what a draw gets is what it got before. */
#pragma once

#include "gfx_bytes.h"

/* The projection's part in a position's z and w, for the vertex function to work both out from the view-space z it has
 * (gfx_hlsl.c emit_view_depth), in the normal matrix's last column, which a normal (w 0) never reads: z's scale and its offset, then
 * w's. Left as normal_matrix makes it, w's scale 0, where z and w don't come from the view's z alone (an interface's or a
 * picture's own projection): those keep wvp's. */
static void view_depth(float* wvit, const float* proj)
{
    if (proj[11] == 0.0f || proj[2] != 0.0f || proj[6] != 0.0f || proj[3] != 0.0f || proj[7] != 0.0f)
        return;
    wvit[12] = proj[10], wvit[13] = proj[14], wvit[14] = proj[11], wvit[15] = proj[15];
}

/* the draw's transforms (GfxU's wvp, wv, wvit and texm): WORLD is D3DTS_WORLDMATRIX(0), index 24 here; a character's draws all have
 * the same three matrices, its vertices being in the world already */
static void draw_transforms(GfxDraw* d, const State* s)
{
    static float from[3][16], made[48]; /* the world, view and projection these came from */
    static int known;
    if (!known || !gfx_bytes_same(from[0], s->xf[24], 64) || !gfx_bytes_same(from[1], s->xf[2], 64) ||
        !gfx_bytes_same(from[2], s->xf[3], 64))
    {
        gfx_bytes_copy(from[0], s->xf[24], 64), gfx_bytes_copy(from[1], s->xf[2], 64), gfx_bytes_copy(from[2], s->xf[3], 64);
        mat_mul(made + 16, from[0], from[1]);
        mat_mul(made, made + 16, from[2]);
        normal_matrix(made + 32, made + 16);
        view_depth(made + 32, from[2]);
        known = 1;
    }
    gfx_bytes_copy(d->u.wvp, made, 64), gfx_bytes_copy(d->u.wv, made + 16, 64), gfx_bytes_copy(d->u.wvit, made + 32, 64);
    gfx_bytes_copy(d->u.texm, s->xf[16], sizeof d->u.texm); /* D3DTS_TEXTURE0 to 7 */
}

/* On a ride, where the sky turns with the scenery (d3d8_ride_sky.h), the sun's or the moon's light turns with it: dir, a
 * directional light's, is that one's when it shines from where the pick is (d3d8_sun_world), within 2 degrees as its votes are */
static void light_turn(float dir[3])
{
    float sun[3], col[4];
    if (!d3d8_sky_turned() || !d3d8_sun_world(sun, col))
        return;
    const float len = sqrtf(dir[0] * dir[0] + dir[1] * dir[1] + dir[2] * dir[2]);
    if (-(dir[0] * sun[0] + dir[1] * sun[1] + dir[2] * sun[2]) > 0.9995f * len)
        d3d8_sky_turn(dir);
}

/* a light of the game's as the shaders read it, in the camera's space; type: its D3DLIGHTTYPE.
 * D3DLIGHT8: Type, Diffuse, Specular, Ambient, Position, Direction, Range, Falloff, Attenuation0..2, Theta, Phi */
static void light_make(GfxLight* gl, const Light* l, uint32_t type, const float* view)
{
    float v[26];
    gfx_bytes_copy(v, l->v, sizeof v);
    memcpy(gl->diffuse, &v[1], 16);
    memcpy(gl->specular, &v[5], 16);
    memcpy(gl->ambient, &v[9], 16);
    xform(gl->pos, &v[13], 1.0f, view);
    gl->pos[3] = v[19];
    float dir[3];
    if (type == 3)
        light_turn(&v[16]);
    xform(dir, &v[16], 0.0f, view);
    float len = sqrtf(dir[0] * dir[0] + dir[1] * dir[1] + dir[2] * dir[2]);
    float k = len > 0 ? (type == 3 ? -1.0f : 1.0f) / len : 0.0f; /* directional: toward the light */
    gl->dir[0] = dir[0] * k, gl->dir[1] = dir[1] * k, gl->dir[2] = dir[2] * k, gl->dir[3] = v[20];
    gl->att[0] = v[21], gl->att[1] = v[22], gl->att[2] = v[23], gl->att[3] = 0.0f;
    gl->spot[0] = cosf(v[24] * 0.5f), gl->spot[1] = cosf(v[25] * 0.5f), gl->spot[2] = gl->spot[3] = 0.0f;
}

/* the draw's lights, the game's enabled ones in their order, GFX_NLIGHTS at most */
static void draw_lights(GfxDraw* d, const State* s)
{
    static struct
    {
        uint32_t v[26], view; /* the light and the view (by its number) it was made from */
        GfxLight made;
    } kept[MAX_LIGHTS];
    static float view[16]; /* the view last seen, and its number: 0 none */
    static uint32_t nview, turned; /* (made again, too, as a ride's sky turns) */
    if (!nview || turned != d3d8_sky_turned() || !gfx_bytes_same(view, s->xf[2], sizeof view))
        turned = d3d8_sky_turned(), gfx_bytes_copy(view, s->xf[2], sizeof view), nview = nview % 0xFFFFFFFFu + 1; /* (never 0 again) */
    int n = 0;
    for (int i = 0; i < g_light_top && n < GFX_NLIGHTS; ++i)
    {
        const Light* l = &s->light[i];
        const uint32_t type = l->v[0];
        if (!l->enabled || type < 1 || type > 3)
            continue;
        if (kept[i].view != nview || !gfx_bytes_same(kept[i].v, l->v, sizeof l->v))
        {
            light_make(&kept[i].made, l, type, view);
            gfx_bytes_copy(kept[i].v, l->v, sizeof l->v), kept[i].view = nview;
        }
        gfx_bytes_copy(&d->u.light[n], &kept[i].made, sizeof(GfxLight));
        if (type == 3)
            memcpy(g_sun_view, kept[i].made.dir, sizeof g_sun_view);
        d->vs.light_type[n++] = (uint8_t)type;
    }
    d->vs.nlights = (uint8_t)n;
}

/* the least and the greatest of n indices (size 2 or 4 bytes) at `indices`. A loop for each size: the compiler takes eight at a time
 * so, and one at a time through a size asked about at each (117 ns and 8 for a character's 162) */
static void index_range(uint32_t indices, uint32_t size, uint32_t n, uint32_t* lo, uint32_t* hi)
{
    uint32_t a = 0xFFFFFFFFu, b = 0;
    if (size == 4)
    {
        const uint32_t* p = (const uint32_t*)GUEST_PTR(indices);
        for (uint32_t i = 0; i < n; ++i)
            a = p[i] < a ? p[i] : a, b = p[i] > b ? p[i] : b;
    }
    else
    {
        const uint16_t* p = (const uint16_t*)GUEST_PTR(indices);
        for (uint32_t i = 0; i < n; ++i)
        {
            const uint32_t v = p[i];
            a = v < a ? v : a;
            b = v > b ? v : b;
        }
    }
    *lo = a, *hi = b;
}
