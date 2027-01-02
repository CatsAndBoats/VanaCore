/* d3d8_packed.h: an include unit of d3d8.c. The game's models that hold packed ones (packed_mesh.h), drawn.
 *
 * The game makes a vertex buffer of such a model as of any other. As it's unlocked (packed_seen) its first bytes tell it, and it waits
 * to be unpacked: into a vertex and an index buffer of the graphics card's alone, a few milliseconds of them a frame after each Present
 * (packed_present), or at its first draw if that comes first. Its draw is then theirs (mesh_keep, draw_streams). On the CPU's side only
 * the vertices' box is kept, as 8 vertices: what looks at a draw's own vertices (how large it is, where it stands: GfxDraw.cpu) has the
 * same answer of them, and a draw with no indices of the CPU's (gfx_draw_boxed) is asked for no more. The packed bytes stay in the
 * game's buffer, for the device lost. One that can't be unpacked is not drawn: its bytes are no vertices. */
#pragma once

#include "packed_mesh.h"
#include "ride_walls.h"

#define PACKED_SLICE 6000000ull /* ns a frame spent on those waiting: a ride's whole map is some 400 ms */

enum { PACKED_NOT, PACKED_WAITS, PACKED_READY, PACKED_BAD }; /* Obj.packed_state */

typedef struct PackedMesh
{
    GfxBuf *verts, *corners;
    uint32_t tris;
    uint8_t box[8 * PACKED_STRIDE];
    uint32_t* walls; /* a tunnel's, for the camera (ride_walls.h): malloc'd; NULL none */
    uint32_t walls_size;
} PackedMesh;

static volatile long g_packed_waits;       /* how many wait */
static const PackedMesh* g_packed_mesh;    /* the draw being made is this one's (mesh_keep), NULL the game's own */
static struct
{
    uint32_t n, bad, quiet; /* quiet: the Presents since the last was unpacked */
    uint64_t packed, whole, ns;
} g_packed_did; /* since the last line in the log */

static void packed_state(Obj* b, int state)
{
    if ((b->packed_state == PACKED_WAITS) != (state == PACKED_WAITS))
        _InterlockedExchangeAdd(&g_packed_waits, state == PACKED_WAITS ? 1 : -1);
    b->packed_state = (uint8_t)state;
}

/* The draw being made is a tunnel's that brings its walls for the camera: where it is (ride_sky). W, C: ride_tunnel_at's */
static void packed_walls_note(const float* W, const float* C)
{
    const PackedMesh* p = g_packed_mesh;
    if (p && p->walls)
        ride_tunnel_at(p->walls, p->walls_size, W, C);
}

/* the card's buffers let go: the game's is written again or destroyed (again 0), or the device is lost (1: to be unpacked again) */
static void packed_drop(Obj* b, int again)
{
    const PackedMesh* p = b->packed;
    if (p)
    {
        gfx_thread_buf_wait(p->verts); /* (its box read by a draw still queued) */
        gfx_buf_destroy(p->verts), gfx_buf_destroy(p->corners);
        ride_tunnel_gone(p->walls);
        free(p->walls);
        free(b->packed);
        b->packed = NULL;
    }
    if (b->packed_state)
        packed_state(b, again && b->packed_state != PACKED_BAD ? PACKED_WAITS : PACKED_NOT);
}

/* Buffer_Unlock's: what the game wrote is a packed model */
static void packed_seen(Obj* b)
{
    if (b->kind != O_VB || (b->usage & USAGE_DYNAMIC) || !b->mem || b->size < 4 || rd32(b->mem) != PACKED_MAGIC)
        return;
    PackedHead h;
    packed_state(b, packed_head(GUEST_PTR(b->mem), b->size, &h) ? PACKED_WAITS : PACKED_BAD);
    g_packed_did.bad += b->packed_state == PACKED_BAD;
    b->water = 0; /* (VanaCore's water reads a sheet's own vertices: none is packed) */
}

/* the box's 8 corners as vertices of the model's */
static void packed_box(PackedMesh* p, const PackedHead* h)
{
    for (uint32_t i = 0; i < 8; ++i)
    {
        const float at[3] = { i & 1 ? h->hi[0] : h->lo[0], i & 2 ? h->hi[1] : h->lo[1], i & 4 ? h->hi[2] : h->lo[2] };
        memcpy(p->box + i * PACKED_STRIDE, at, sizeof at);
        memset(p->box + i * PACKED_STRIDE + 24, 0x80, 4);
    }
}

/* a tunnel's walls, kept on the CPU's side (short of memory, the camera goes without) */
static void packed_keep_walls(PackedMesh* p, const void* walls, uint32_t size)
{
    RideWalls w;
    if (!ride_walls(walls, size, &w) || !(p->walls = (uint32_t*)malloc(size)))
        return;
    memcpy(p->walls, walls, size), p->walls_size = size;
}

/* One that waits, unpacked onto the card; 0 when there's no room for it now: it still waits */
static int packed_load(Obj* b)
{
    PackedHead h;
    uint8_t* verts = NULL;
    uint32_t* corners = NULL;
    const uint64_t t0 = gfx_now_ns();
    PackedMesh* p = (PackedMesh*)calloc(1, sizeof *p);
    if (!p)
        return 0;
    int ok = packed_head(GUEST_PTR(b->mem), b->size, &h) ? 1 : -1;
    if (ok > 0)
    {
        p->verts = gfx_buf_create(h.verts * PACKED_STRIDE), p->corners = gfx_buf_create(h.tris * 12u);
        ok = p->verts && p->corners ? packed_unpack(GUEST_PTR(b->mem), &h, &verts, &corners) : 0;
    }
    if (ok <= 0)
    {
        gfx_buf_destroy(p->verts), gfx_buf_destroy(p->corners);
        free(p);
        if (ok < 0)
            packed_state(b, PACKED_BAD), g_packed_did.bad++;
        return ok < 0;
    }
    gfx_buf_upload(p->verts, verts, h.verts * PACKED_STRIDE);
    gfx_buf_upload(p->corners, corners, h.tris * 12u);
    free(verts), free(corners);
    p->tris = h.tris;
    packed_box(p, &h);
    packed_keep_walls(p, packed_walls(GUEST_PTR(b->mem), b->size, &h), h.walls);
    b->packed = p;
    packed_state(b, PACKED_READY);
    g_packed_did.n++, g_packed_did.packed += h.packed, g_packed_did.whole += (uint64_t)h.verts * PACKED_STRIDE + (uint64_t)h.tris * 12u;
    g_packed_did.ns += gfx_now_ns() - t0, g_packed_did.quiet = 0;
    return 1;
}

#define PACKED_QUIET 300 /* Presents */

/* Present's: some of those waiting, and once none has come for a while, a line in the log */
static void packed_present(void)
{
    ride_tunnels_present();
    const uint64_t t0 = g_packed_waits > 0 ? gfx_now_ns() : 0;
    for (uint32_t i = 1; i < g_nobjs && g_packed_waits > 0; ++i)
        if (OBJ_AT(i)->kind == O_VB && OBJ_AT(i)->packed_state == PACKED_WAITS &&
            (!packed_load(OBJ_AT(i)) || gfx_now_ns() - t0 > PACKED_SLICE))
            return;
    if ((!g_packed_did.n && !g_packed_did.bad) || ++g_packed_did.quiet < PACKED_QUIET)
        return;
    rt_log("[recomp] d3d8: %u packed models unpacked onto the graphics card in %u ms: %.1f MB, from %.1f MB of the game's (%u not readable)\n",
        g_packed_did.n, (uint32_t)(g_packed_did.ns / 1000000u), (double)g_packed_did.whole / 1048576.0,
        (double)g_packed_did.packed / 1048576.0, g_packed_did.bad);
    memset(&g_packed_did, 0, sizeof g_packed_did);
}

/* draw_packet's, once the draw is built: what of the bound model is drawn. 0 nothing; a packed one's list, or the game's own
 * (tall_keep: a giant tree's copy, its band alone) */
static int mesh_keep(GfxDraw* d, uint32_t* prim, uint32_t* count, uint32_t start, uint32_t* indices, uint32_t* index_size,
                     uint32_t up_data, uint32_t* n)
{
    g_packed_mesh = NULL;
    Obj* vb = up_data ? NULL : obj(g_dev.cur.stream[0]);
    if (!vb || !vb->packed_state)
        return tall_keep(d, prim, count, start, indices, index_size, up_data, n);
    const GfxElem* e = &d->vs.el[GFX_R_POSITION];
    if (start || g_dev.cur.stride[0] != PACKED_STRIDE || !e->used || e->stream || e->type != GFX_FLOAT3 || d->vs.rhw)
        return 0;
    if (vb->packed_state == PACKED_WAITS)
        packed_load(vb);
    if (!vb->packed)
        return 0;
    g_packed_mesh = vb->packed;
    *prim = GFX_TRIANGLELIST, *count = g_packed_mesh->tris, *indices = 0, *n = 8; /* (its box's corners) */
    return 1;
}

/* ... and its streams: set_streams' for the game's own */
static int draw_streams(GfxDraw* d, uint32_t first, uint32_t count, uint32_t up_data, uint32_t up_stride)
{
    const PackedMesh* p = g_packed_mesh;
    if (!p)
        return set_streams(d, first, count, up_data, up_stride);
    d->buf[0] = p->verts, d->buf_off[0] = 0, d->u.stride[0] = (int32_t)PACKED_STRIDE;
    d->cpu[0] = p->box, d->cpu_size[0] = sizeof p->box;
    d->ibuf = p->corners, d->ibuf_off = 0, d->index_size = 4, d->u.vofs = 0;
    return 1;
}
