/* packed_mesh.h: a model whose vertices and triangles are packed, and how they're unpacked. Plain memory in, plain memory out: the
 * device's part is d3d8_packed.h's.
 *
 * Why: the game keeps a map model (a DAT chunk of type 0x2E) as it is in the file, 36 bytes a vertex, and makes a vertex buffer of
 * it with a vertex for every corner of every triangle, 108 bytes a triangle. A ride's map (the monorail's) has three million
 * triangles: 190 MB of file, 154 MB of models and 320 MB of buffers, in a process with 4 GB of room for everything. Packed, the
 * same models are some 30 MB in the file and in the game, and the vertices and indices are the graphics card's alone.
 *
 * In the DAT such a model is a map model like any other, whose vertices are the packed bytes (36 of them each, in order) and whose
 * indices count them from 0: the buffer the game makes of it holds the packed bytes as they are. xi-tools writes them.
 *
 *   PackedHead, then `packed` bytes: a raw deflate stream of packed_raw(h) bytes, every number a byte at a time in planes (all the
 *   lowest bytes, then the next ones up):
 *     the corners' indices, each triangle's first ones, then the second, then the third: 3 planes each. Counted back from the first
 *       vertex no corner before has had (0: that one)
 *     the vertices by column: x, y, z in steps of `step` from `origin` (3 planes), the normal folded onto a square (two columns of
 *       2), u, v in steps of `uv_step` (4): each less the one before, its sign in its lowest bit. Then the colour's four bytes as
 *       the game keeps them (1 each), less the one before
 *   then, for a ride's tunnel, `walls` bytes of its walls for the camera (ride_walls.h), from the next multiple of 4 on */
#pragma once

#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

/* third_party\stb\stb_zlib.c */
extern int stbi_zlib_decode_noheader_buffer(char* obuffer, int olen, const char* ibuffer, int ilen);

#define PACKED_MAGIC 0x4B504356u /* "VCPK" */
#define PACKED_VERSION 1u
#define PACKED_STRIDE 36u       /* a vertex unpacked: place, normal, colour, u v, as the game's own map models' (FVF 0x152) */
#define PACKED_MOST 4000000u    /* vertices, or triangles, in one: more is no model */

typedef struct PackedHead
{
    uint32_t magic, version;
    uint32_t verts, tris;
    uint32_t packed;     /* the stream's bytes, after this */
    float step, uv_step;
    int32_t origin[3];   /* in steps */
    float lo[3], hi[3];  /* the vertices' box */
    uint32_t walls;      /* their bytes, 0 none */
    uint32_t pad;
} PackedHead;            /* 72 bytes: two vertices' */

static uint32_t packed_raw(const PackedHead* h) { return h->tris * 9u + h->verts * (9u + 4u + 8u + 4u); }

/* whether the buffer holds a packed model this reads, and its head */
static int packed_head(const void* data, uint32_t size, PackedHead* h)
{
    if (!data || size < sizeof *h)
        return 0;
    memcpy(h, data, sizeof *h);
    return h->magic == PACKED_MAGIC && h->version == PACKED_VERSION && h->verts && h->tris && h->verts <= PACKED_MOST &&
        h->tris <= PACKED_MOST && h->packed && h->packed <= size - sizeof *h;
}

/* where the model's walls are, h->walls bytes of them; NULL with none */
static const void* packed_walls(const void* data, uint32_t size, const PackedHead* h)
{
    const uint32_t at = (uint32_t)(sizeof *h + h->packed + 3u) & ~3u; /* (packed_head: the stream is in the buffer) */
    return h->walls && at <= size && h->walls <= size - at ? (const uint8_t*)data + at : NULL;
}

static uint32_t packed_plane3(const uint8_t* p, uint32_t n, uint32_t i) { return p[i] | (uint32_t)p[n + i] << 8 | (uint32_t)p[2 * n + i] << 16; }
static uint32_t packed_plane4(const uint8_t* p, uint32_t n, uint32_t i) { return packed_plane3(p, n, i) | (uint32_t)p[3 * n + i] << 24; }
static int32_t packed_sign(uint32_t z) { return (int32_t)(z >> 1) ^ -(int32_t)(z & 1u); }

/* the triangles' corners; 0 when one is no vertex of the model's */
static int packed_corners(const PackedHead* h, const uint8_t* raw, uint32_t* out)
{
    const uint32_t n = h->tris;
    uint32_t next = 0;
    for (uint32_t t = 0; t < n; ++t)
        for (uint32_t k = 0; k < 3; ++k)
        {
            const uint32_t back = packed_plane3(raw + (size_t)k * 3u * n, n, t);
            if (back > next || (!back && next >= h->verts))
                return 0;
            *out++ = next - back;
            next += !back;
        }
    return 1;
}

/* a normal from its two sides of the square it was folded onto (an octahedron's), in 127ths */
static void packed_normal(int32_t a, int32_t b, float out[3])
{
    float x = (float)a / 127.0f, y = (float)b / 127.0f, z = 1.0f - fabsf(x) - fabsf(y);
    if (z < 0.0f)
    {
        const float fold = x;
        x = (1.0f - fabsf(y)) * (x >= 0.0f ? 1.0f : -1.0f);
        y = (1.0f - fabsf(fold)) * (y >= 0.0f ? 1.0f : -1.0f);
    }
    const float l = sqrtf(x * x + y * y + z * z), s = l > 1e-9f ? 1.0f / l : 0.0f;
    out[0] = x * s, out[1] = y * s, out[2] = z * s;
}

static void packed_vertices(const PackedHead* h, const uint8_t* raw, uint8_t* out)
{
    const uint32_t n = h->verts;
    const uint8_t *place = raw, *normal = raw + 9u * (size_t)n, *uv = normal + 4u * (size_t)n, *colour = uv + 8u * (size_t)n;
    int32_t p[3] = { h->origin[0], h->origin[1], h->origin[2] }, m[2] = { 0, 0 }, w[2] = { 0, 0 };
    uint8_t c[4] = { 0, 0, 0, 0 };
    for (uint32_t i = 0; i < n; ++i, out += PACKED_STRIDE)
    {
        float f[6], t[2];
        for (uint32_t k = 0; k < 3; ++k)
            p[k] += packed_sign(packed_plane3(place + (size_t)k * 3u * n, n, i)), f[k] = (float)p[k] * h->step;
        for (uint32_t k = 0; k < 2; ++k)
        {
            const uint8_t* q = normal + (size_t)k * 2u * n;
            m[k] += packed_sign(q[i] | (uint32_t)q[n + i] << 8);
            w[k] += packed_sign(packed_plane4(uv + (size_t)k * 4u * n, n, i)), t[k] = (float)w[k] * h->uv_step;
        }
        packed_normal(m[0], m[1], f + 3);
        for (uint32_t k = 0; k < 4; ++k)
            c[k] = (uint8_t)(c[k] + colour[(size_t)k * n + i]);
        memcpy(out, f, 24), memcpy(out + 24, c, 4), memcpy(out + 28, t, 8);
    }
}

/* The model at `data` (packed_head's h): h->verts vertices of PACKED_STRIDE bytes and h->tris * 3 indices, each malloc'd, and 1.
 * With nothing to free: 0 when there's no room, -1 when the bytes are no such model's */
static int packed_unpack(const void* data, const PackedHead* h, uint8_t** verts, uint32_t** corners)
{
    const uint32_t size = packed_raw(h);
    uint8_t* raw = (uint8_t*)malloc(size);
    *verts = (uint8_t*)malloc((size_t)h->verts * PACKED_STRIDE);
    *corners = (uint32_t*)malloc((size_t)h->tris * 12u);
    int ok = raw && *verts && *corners;
    if (ok && (stbi_zlib_decode_noheader_buffer((char*)raw, (int)size, (const char*)data + sizeof *h, (int)h->packed) != (int)size ||
                  !packed_corners(h, raw, *corners)))
        ok = -1;
    if (ok > 0)
        packed_vertices(h, raw + (size_t)h->tris * 9u, *verts);
    else
        free(*verts), free(*corners), *verts = NULL, *corners = NULL;
    free(raw);
    return ok;
}
