/* gfx_d3d12.c's, included once there (in its scope: g_mo, mo_find, mo_occurrence, mo_stood, g_dlss): what moved in the world since the
 * frame before, for the moving things' mask (mask_draw), and the motion of a ride's scenery for DLSS, FSR and frame generation.
 *
 * On a ride whose carriage stands still (a boat, an airship, a private server's train) the whole land goes past it, each piece through
 * the same movement. The upscaler and frame generation were told the camera's motion alone: the land stood still. At a train's 20
 * yalms a second what's near the track was given a place some 20 pixels from where it had been, every frame, and the frames made
 * between the game's showed it there: the land outside flickered (a private server's train, FSR 4 with frame generation, 2027-01-02).
 *
 * The movement is read off the land. A piece with no other like it is surely the same one the frame before, so its two transforms
 * say how this frame's view goes to the frame before's picture (MrWay.m), and every such piece of the land says the same. When most of
 * what moved agrees, and it's many pieces, that's the land's motion, exactly (mr_motion). Fewer, or each its own way (a lift, a
 * door, a gull), is no ride, and nothing changes. A pixel takes it only where the mask's mark says so:
 *   1 moved, or a character or a plant: the camera's motion, masked (as with no ride)
 *   2 to 5 a piece that gave way 0 to 3: the land's if that way won
 *   6 a piece with others like it, which the frame before's can't be told apart by: the land's
 *   7 the land's trees and bushes: the land's, and still masked, as they sway */
#pragma once

#define MR_WAYS 4
#define MR_ALIKE 6.0f
#define MR_PLANT 7.0f

typedef struct MrWay
{
    float m[16];     /* this frame's view space to the frame before's clip space, as what moved this way was */
    uint32_t pieces; /* how many did */
} MrWay;
static struct
{
    uint64_t serial, on; /* the frame `way` is of; the last one whose scenery moved as one */
    MrWay way[MR_WAYS];
    uint32_t n, moved; /* the ways found, and the pieces that moved, each the only one like it */
    float step;        /* how far the land went past the camera that frame, yalms */
} g_mr;

static int mr_riding(void) { return g_mr.on && g_mr.on + 1 == g_serial; }

static void mr_frame(void)
{
    if (g_mr.serial != g_serial)
        g_mr.serial = g_serial, g_mr.n = g_mr.moved = 0;
}

/* how far apart two places in the frame before's clip space are, yalms */
static float mr_apart(const float a[4], const float b[4])
{
    const float* P = g_dlss.prev_proj;
    if (P[0] == 0.0f || P[5] == 0.0f || P[11] == 0.0f)
        return 1e9f;
    const float z = (a[3] - b[3]) / P[11];
    const float x = (a[0] - b[0] - z * P[8]) / P[0], y = (a[1] - b[1] - z * P[9]) / P[5];
    return sqrtf(x * x + y * y + z * z);
}

/* d's place in the frame before by `way`, against the one it had */
static int mr_same(const GfxDraw* d, const MrWay* way, const float was[16])
{
    float t[16];
    mat_mul(t, d->u.wv, way->m);
    for (int i = 0; i < 12; ++i)
        if (!((i & 3) == 2 || fabsf(t[i] - was[i]) <= 0.002f)) /* (not clip z: w says it) */
            return 0;
    return mr_apart(t + 12, was + 12) <= 0.01f + 0.0005f * fabsf(was[15]);
}

/* the only piece like it moved: the way it went, one more piece's. Its mark */
static float mr_way(const GfxDraw* d, const float was[16])
{
    float inv[16];
    ++g_mr.moved;
    for (uint32_t i = 0; i < g_mr.n; ++i)
        if (mr_same(d, &g_mr.way[i], was))
            return ++g_mr.way[i].pieces, 2.0f + (float)i;
    if (g_mr.n >= MR_WAYS || !mat_inverse(inv, d->u.wv))
        return 1.0f;
    MrWay* way = &g_mr.way[g_mr.n];
    mat_mul(way->m, inv, was);
    way->pieces = 1;
    return 2.0f + (float)g_mr.n++;
}

/* the way most pieces went so far this frame */
static const MrWay* mr_most(void)
{
    const MrWay* most = NULL;
    for (uint32_t i = 0; i < g_mr.n; ++i)
        most = !most || g_mr.way[i].pieces > most->pieces ? &g_mr.way[i] : most;
    return most;
}

/* what d draws, apart from where it stands */
static uint64_t mr_kind(const GfxDraw* d)
{
    const int ps = d->vs.el[GFX_R_POSITION].stream;
    const GfxBuf* b = d->buf[ps];
    struct
    {
        const void *tex, *buf, *ibuf;
        uint32_t buf_off, count, prim, vstart, index_size, ibuf_off;
    } id;
    memset(&id, 0, sizeof id);
    id.tex = d->tex[0], id.buf = b, id.ibuf = d->ibuf;
    id.buf_off = b ? d->buf_off[ps] : 0, id.count = d->count, id.prim = d->prim, id.vstart = d->vertex_start;
    id.index_size = d->index_size, id.ibuf_off = d->ibuf_off;
    return mo_hash(&id, sizeof id, 0xCBF29CE484222325ull);
}

static const MoEntry* mr_before(uint64_t kind, uint32_t occ)
{
    return mo_find(g_mo.cur ^ 1, mo_hash(&occ, sizeof occ, kind) | 1, 0);
}

/* An object placed by a world matrix (anchor), drawn from a buffer the game keeps: its mark if it stood elsewhere the frame before, else
 * 0 (mask_draw, with the moving things' own motion not asked for: mo_draw's tables are this pass's alone then). By the draw's kind
 * (what it draws) and which of the frame's draws like it it is, as mo_draw finds a draw; one not found (new in view), or whose
 * kind stood just here under another occurrence (the draw order changed), didn't move - but on a ride, one not found is the land's:
 * of a carriage come into view there's no history to fetch wrongly. A wrong match marks a still thing for a frame, which only
 * softens it there: nothing like a wrong motion */
static float mask_moved(const GfxDraw* d)
{
    if (!mo_frame())
        return 0.0f;
    mr_frame();
    const uint64_t kind = mr_kind(d);
    const uint32_t occ = mo_occurrence(kind);
    const MoEntry* was = mr_before(kind, occ);
    MoEntry* now = mo_find(g_mo.cur, mo_hash(&occ, sizeof occ, kind) | 1, 1);
    if (now)
    {
        memcpy(now->wvp, d->u.wvp, sizeof now->wvp);
        memcpy(now->anchor, d->anchor, sizeof now->anchor);
        mo_stand(kind, d->anchor);
        g_mo.kept++;
    }
    if (!was)
        return mr_riding() && !mo_stood(kind, d->anchor) ? MR_ALIKE : 0.0f;
    if (was->anchor[3] == 0.0f)
        return 0.0f;
    const float dx = d->anchor[0] - was->anchor[0], dy = d->anchor[1] - was->anchor[1], dz = d->anchor[2] - was->anchor[2];
    if (dx * dx + dy * dy + dz * dz == 0.0f || mo_stood(kind, d->anchor))
        return 0.0f;
    if (occ || mr_before(kind, 1))
        return MR_ALIKE;
    return d->vs.prog ? 1.0f : mr_way(d, was->wvp); /* (a shader's transform isn't u.wv) */
}

/* A plant, or a character: MR_PLANT for one that goes by with a ride's land, else 1. By its first vertex, as its shader makes it: near
 * where the land's way has it the frame before, nearer than half of what the land went (a carriage's curtain stood still). Nothing
 * is looked for with no ride */
static float mr_plant(const GfxDraw* d, int prog)
{
    float c[4];
    if (!prog || !mr_riding() || !mo_frame())
        return 1.0f;
    mr_frame();
    const uint64_t kind = mr_kind(d);
    const uint32_t occ = mo_occurrence(kind);
    MoEntry* now = mo_find(g_mo.cur, mo_hash(&occ, sizeof occ, kind) | 1, 1);
    if (!now)
        return 1.0f;
    memset(now->anchor, 0, sizeof now->anchor);
    now->has_clip = (uint8_t)gfx_draw_clip0(d, now->clip0);
    const MrWay* way = mr_most();
    const float* P = g_dlss.prev_proj;
    if (!now->has_clip || !way || way->pieces < 3 || P[0] == 0.0f || P[5] == 0.0f || P[11] == 0.0f)
        return 1.0f;
    const float z = now->clip0[3] / P[11], x = (now->clip0[0] - z * P[8]) / P[0], y = (now->clip0[1] - z * P[9]) / P[5];
    for (int k = 0; k < 4; ++k)
        c[k] = x * way->m[k] + y * way->m[4 + k] + z * way->m[8 + k] + way->m[12 + k];
    for (uint32_t i = 0; i < 17; ++i) /* (itself, then those before and after it: one ahead of it came into view or left) */
    {
        const uint32_t by = (i + 1) / 2, at = i & 1 ? occ + by : occ - by;
        const MoEntry* was = at <= occ + 8 ? mr_before(kind, at) : NULL; /* (not under 0) */
        if (was && was->has_clip && mr_apart(c, was->clip0) < 0.5f * g_mr.step)
            return MR_PLANT;
    }
    return 1.0f;
}

/* This frame's scenery's motion into m (view space to the frame before's clip space, as u.reproj), when it moved as one: the mark of
 * the pieces that gave it, 0 when it didn't. vinv this frame's view undone; the camera of the frame before still in g_dlss. Once it has,
 * fewer pieces keep it: coming and going from frame to frame it would flicker */
static float mr_motion(float m[16], const float* vinv)
{
    const MrWay* way = g_mr.serial == g_serial ? mr_most() : NULL;
    const int was = mr_riding();
    if (!way || way->pieces < (was ? 3u : 6u) || way->pieces * 10 < g_mr.moved * (was ? 4u : 6u))
        return 0.0f;
    float t[16], cam[16];
    mat_mul(t, vinv, g_dlss.prev_view);
    mat_mul(cam, t, g_dlss.prev_proj);
    memcpy(m, way->m, sizeof way->m);
    g_mr.step = mr_apart(way->m + 12, cam + 12), g_mr.on = g_serial;
    return 2.0f + (float)(way - g_mr.way);
}
