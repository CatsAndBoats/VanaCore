/* Room in the ground's tables for zones with more ground than they hold: reach_step, reach_fit and pieces_tidy. grass.c includes
 * this just after kept_sweep, after g, g_kept, g_build, kept_free, clampf, minf and SAY, whose names it uses. It is no file of its
 * own.
 *
 * The tables hold TRIMAX triangles of meshes (g.tris, as read from the game's buffers) and TRIMAX of pieces (g.wtris, meshes as they
 * stand in the world). When one ran out, everything was thrown away and read again. A zone whose ground in view was more than that
 * (a private server's: over half a million grass triangles) filled it again the next frame, and its grass grew and was wiped for as
 * long as it was looked at. Nothing grown is thrown away for room now:
 *
 *   - the meshes' triangles are needed only to make a piece. Out of room, they go (models_drop) and a mesh is read again when a new
 *     piece of it is wanted, and from then on only then (g.lazy), not at its first sight however far off;
 *   - the pieces out of reach go (pieces_tidy), with their kept tufts;
 *   - ground in reach that still doesn't fit brings the reach in (g.reach under grass.radius) to what does, the tufts at its edge
 *     shrinking as they do at the radius, and it goes out again where there's less ground. */
#pragma once

#define REACH_LEAST 8.0f   /* yalms: the reach is never brought in further */
#define REACH_PACE 0.5f    /* yalms a scene it moves, so the grass's edge never jumps */
#define REACH_LOOK 120     /* scenes between looks at whether it can go out again, or whether full tables have room now */
#define REACH_MORE 6.0f    /* pieces this far past the reach are kept ready (scene_one) */

/* how far a piece's nearest ground is from the player over the ground, at the least */
static float piece_far(const GInst* in, const float* focus)
{
    const float dx = in->ctr[0] - focus[0], dz = in->ctr[2] - focus[2];
    return sqrtf(dx * dx + dz * dz) - in->rad;
}

/* the triangles of the pieces within r of the player */
static uint32_t tris_within(const float* focus, float r)
{
    uint32_t n = 0;
    for (uint32_t i = 0; i < g.ninst; ++i)
        if (g.inst[i].n && piece_far(&g.inst[i], focus) <= r)
            n += g.inst[i].n;
    return n;
}

/* the farthest reach, up to the one now, whose pieces take no more than seven eighths of the table */
static float reach_fit(const float* focus)
{
    enum { STEPS = 128 };
    uint32_t at[STEPS + 1];
    memset(at, 0, sizeof at);
    const float per = (g.reach + REACH_MORE) / (float)STEPS;
    for (uint32_t i = 0; i < g.ninst; ++i)
    {
        const float d = piece_far(&g.inst[i], focus);
        if (g.inst[i].n && d <= g.reach + REACH_MORE)
            at[d <= 0.0f ? 0 : (int)(d / per)] += g.inst[i].n;
    }
    const uint32_t most = g.room / 8 * 7;
    uint32_t sum = 0;
    for (int k = 0; k <= STEPS; ++k)
        if ((sum += at[k]) > most)
            return maxf(REACH_LEAST, (float)k * per - REACH_MORE);
    return g.reach;
}

/* the pieces farther than r from the player let go, with their tufts, and the rest moved up in the tables */
static void pieces_tidy(const float* focus, float r)
{
    static uint16_t to[INSTMAX]; /* a piece's new place + 1, 0 for let go */
    uint32_t n = 0, tris = 0;
    const uint32_t was = g.ninst, tris_was = g.nwtris;
    for (uint32_t i = 0; i < g.ninst; ++i)
        to[i] = !g.inst[i].gone && piece_far(&g.inst[i], focus) <= r ? (uint16_t)++n : 0;
    for (uint32_t s = 0; s < g_kept.hi; ++s) /* (before the pieces move: kept_free takes a square from its piece's list) */
    {
        const GChunk* c = &g_kept.slot[s];
        if (c->stamp && (c->inst >= g.ninst || g.inst[c->inst].stamp != c->stamp || !to[c->inst]))
            kept_free(s);
    }
    if (g_build.active && build_chunk())
        g_build.inst = to[g_build.inst] - 1u;
    else
        g_build.active = 0;
    for (uint32_t s = 0; s < g_kept.hi; ++s)
        if (g_kept.slot[s].stamp)
            g_kept.slot[s].inst = to[g_kept.slot[s].inst] - 1u;
    for (uint32_t i = 0; i < g.nmesh; ++i)
        g.mesh[i].inst_head = 0;
    for (uint32_t i = 0; i < was; ++i)
    {
        if (!to[i])
            continue;
        GInst* in = &g.inst[to[i] - 1];
        if (in != &g.inst[i])
            *in = g.inst[i];
        if (in->first != tris && in->n) /* (the pieces' triangles lie in the order they were made) */
            memmove(&g.wtris[tris], &g.wtris[in->first], (size_t)in->n * sizeof *g.wtris);
        in->first = tris, tris += in->n;
        in->next = g.mesh[in->mesh].inst_head, g.mesh[in->mesh].inst_head = to[i];
    }
    g.ninst = n, g.nwtris = tris;
    SAY("[recomp] grass: the ground's table filled up (%u pieces, %u triangles): %u pieces (%u triangles) within %.0f kept\n", was, tris_was, n,
        tris, r);
}

/* the meshes' triangles let go, out of room for more (at a frame's start: the pieces wanted of them are made) */
static void models_drop(void)
{
    SAY("[recomp] grass: the meshes' table filled up (%u meshes, %u triangles): each read again when it's needed\n", g.nmesh, g.ntris);
    for (uint32_t i = 0; i < g.nmesh; ++i)
        g.mesh[i].read = 0;
    g.ntris = 0, g.unread = 0, g.lazy = 1;
}

/* once a scene, before its pieces are found: the reach moved toward what fits, and room made when the pieces' table is full */
static void reach_step(const float* focus)
{
    if (g.full == 1) /* just filled up */
        g.reach_to = reach_fit(focus), g.full = 2;
    else if (!g.full && g.reach_to < g.radius && g.scene % REACH_LOOK == 0 && tris_within(focus, g.reach_to + REACH_MORE) < g.room / 2)
        g.reach_to = minf(g.radius, g.reach_to * 1.25f);
    g.reach = clampf(g.reach_to, g.reach - REACH_PACE, g.reach + REACH_PACE);
    if (g.full != 2 || g.reach > g.reach_to || (int32_t)(g.scene - g.tidy_at) < 0)
        return;
    pieces_tidy(focus, g.reach + REACH_MORE);
    /* still near full (ground at the player's feet alone fills it): what's there stays, and no more is made for a while */
    if (g.nwtris > g.room / 16 * 15 || g.ninst > INSTMAX / 16 * 15)
        g.tidy_at = g.scene + REACH_LOOK;
    else
        g.full = 0;
}
