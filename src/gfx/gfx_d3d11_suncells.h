/* gfx_d3d11.c's sun cache: what each caster is (its key), where it stands, and the entries of a key by the cell
 * they stand in. Included by gfx_d3d11.c only. */
#pragma once

static void cache_key(CacheKey* k, const Caster* c)
{
    memset(k, 0, sizeof *k);
    memcpy(k->buf, c->buf, sizeof k->buf);
    memcpy(k->base, c->base, sizeof k->base);
    k->ioff = c->ioff, k->n = c->n, k->vstart = c->vstart, k->lib = c->lib;
}

/* The zone's copies of one mesh - FFXI draws a zone's trees of a kind from one buffer, each placed by its
 * vertex shader's constants - share a key: they're told apart by where each stands (its first vertex, run
 * through its function on the CPU: gfx_draw_clip0, taken back to the world through that frame's camera).
 * The entries of a key are chained from the one the map holds (Cached.next). */
static int caster_at(const Caster* c, const float* clip_world, float at[3])
{
    if (!c->has_clip0)
        return 0;
    float w[4];
    for (int j = 0; j < 4; ++j)
        w[j] = c->clip0[0] * clip_world[j] + c->clip0[1] * clip_world[4 + j] + c->clip0[2] * clip_world[8 + j] + c->clip0[3] * clip_world[12 + j];
    if (!(fabsf(w[3]) > 1e-20f))
        return 0;
    for (int j = 0; j < 3; ++j)
        at[j] = w[j] / w[3];
    return gfx_finite(at[0]) && gfx_finite(at[1]) && gfx_finite(at[2]);
}

/* The map's cells: a key's entries standing within CACHE_CELL of each other share one, chained (Cached.next) from
 * the entry the map holds for it. A copy drawn again stands within a unit of where it stood (cache_find), so the
 * cells that unit round it reaches - 8 at most - are all that is looked in. One with no place known has a cell of
 * its own. (A key's copies were one chain, walked for each caster drawn: the thousands of trees of East Ronfaure
 * took 16 ms a frame, as gfx_sun_cache.h's did in Abyssea - Konschtat.) */
#define CACHE_CELL 2.0f

typedef struct CellKey
{
    CacheKey k;
    int32_t c[3]; /* the cell; INT32_MIN in all three: no place known */
} CellKey;

static int32_t cell_coord(float v)
{
    const float c = floorf(v / CACHE_CELL);
    return c < -1e9f ? -1000000000 : c > 1e9f ? 1000000000 : (int32_t)c;
}

static void cell_key(CellKey* ck, const CacheKey* k, const float* pos)
{
    memset(ck, 0, sizeof *ck);
    ck->k = *k;
    for (int j = 0; j < 3; ++j)
        ck->c[j] = pos ? cell_coord(pos[j]) : INT32_MIN;
}

static MapEnt* cell_find(const CellKey* ck)
{
    return map_find(&g_cache_map, ck, sizeof *ck, fnv(ck, sizeof *ck));
}

static uint32_t cell_head(const CellKey* ck)
{
    const MapEnt* e = cell_find(ck);
    return e ? (uint32_t)(uintptr_t)e->obj : 0;
}

/* the entry of key k for a caster standing at pos (NULL: not known): the nearest within a unit not yet brought up
 * to date this frame, else the one at the very place that was (the same drawn again) */
static Cached* cache_find(const CacheKey* k, const float* pos)
{
    CellKey ck;
    cell_key(&ck, k, pos);
    if (!pos)
    {
        for (uint32_t i = cell_head(&ck); i; i = g_cache[i - 1].next)
            if (!g_cache[i - 1].has_at)
                return &g_cache[i - 1];
        return NULL;
    }
    int side[3]; /* the neighbouring cell a unit round pos reaches into, along each axis */
    for (int j = 0; j < 3; ++j)
        side[j] = pos[j] / CACHE_CELL - floorf(pos[j] / CACHE_CELL) < 0.5f ? -1 : 1;
    Cached *best = NULL, *again = NULL;
    float bd = 1.0f;
    for (int n = 0; n < 8; ++n)
    {
        CellKey nk = ck;
        for (int j = 0; j < 3; ++j)
            if (n & (1 << j))
                nk.c[j] += side[j];
        for (uint32_t i = cell_head(&nk); i; i = g_cache[i - 1].next)
        {
            Cached* ce = &g_cache[i - 1];
            if (!ce->has_at)
                continue;
            const float dx = ce->at[0] - pos[0], dy = ce->at[1] - pos[1], dz = ce->at[2] - pos[2];
            const float d = dx * dx + dy * dy + dz * dz;
            if (ce->seen != g_serial)
            {
                if (d < bd)
                    bd = d, best = ce;
            }
            else if (d < 1e-4f && !again)
                again = ce;
        }
        if (n == 0 && best && bd < 1e-4f)
            return best; /* drawn again where it stood: nothing nearer */
    }
    return best ? best : again;
}

/* entry i onto the chain of its key's cell, the one it stands in now */
static void cache_link(const CacheKey* k, uint32_t i)
{
    Cached* ce = &g_cache[i];
    CellKey ck;
    cell_key(&ck, k, ce->has_at ? ce->at : NULL);
    memcpy(ce->cell, ck.c, sizeof ce->cell);
    MapEnt* e = cell_find(&ck);
    if (!e)
        ce->next = 0, map_put(&g_cache_map, &ck, sizeof ck, (void*)(uintptr_t)(i + 1));
    else if (!e->obj)
        ce->next = 0, e->obj = (void*)(uintptr_t)(i + 1);
    else
        ce->next = g_cache[(uintptr_t)e->obj - 1].next, g_cache[(uintptr_t)e->obj - 1].next = i + 1;
}

/* entry i, standing at at now, moved into its cell if it left the one it's chained in (a door, a lift, the land a
 * boat sails past: found again a unit on each frame) */
static void cache_follow(const CacheKey* k, uint32_t i)
{
    const Cached* ce = &g_cache[i];
    CellKey ck;
    cell_key(&ck, k, NULL);
    memcpy(ck.c, ce->cell, sizeof ck.c);
    int32_t now[3];
    for (int j = 0; j < 3; ++j)
        now[j] = cell_coord(ce->at[j]);
    MapEnt* e;
    if (!memcmp(now, ce->cell, sizeof now) || !(e = cell_find(&ck)))
        return;
    if ((uintptr_t)e->obj == i + 1)
        e->obj = (void*)(uintptr_t)ce->next;
    else
        for (uint32_t j = (uint32_t)(uintptr_t)e->obj; j; j = g_cache[j - 1].next)
            if (g_cache[j - 1].next == i + 1)
            {
                g_cache[j - 1].next = ce->next;
                break;
            }
    cache_link(k, i);
}

static void cache_map_free(void)
{
    for (uint32_t i = 0; i < g_cache_map.cap; ++i)
        if (g_cache_map.e[i].hash)
            free(g_cache_map.e[i].key);
    free(g_cache_map.e);
    memset(&g_cache_map, 0, sizeof g_cache_map);
}
