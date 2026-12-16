/* The front end's objects (Obj) and their table: d3d8.c includes this after Obj, whose names it uses. It is no file of its own. */
#pragma once

/* the objects, in chunks that never move once made: with the front end on a thread of its own (d3d8_fe.h), it reads one while
 * the game's thread makes another. Places are taken and given back under the lock, by either: the front end's own meshes
 * (d3d8_kerb.h, d3d8_tall.h) are made at draws */
#define OBJ_CHUNK 1024u
#define OBJ_CHUNKS 1024u
static Obj* g_obj_chunks[OBJ_CHUNKS];
#define OBJ_AT(i) (&g_obj_chunks[(i) / OBJ_CHUNK][(i) % OBJ_CHUNK])
static uint32_t g_nobjs, g_capobjs, g_free_hint = 1;
static volatile long g_obj_lock;
static void obj_lock(void)
{
    while (_InterlockedExchange(&g_obj_lock, 1))
        _mm_pause();
}
static void obj_unlock(void) { _InterlockedExchange(&g_obj_lock, 0); }
static uint32_t g_vtbl[O_SURFACE + 1];

/* a free place of the table, cleared and of the kind; 0 when there's no memory for one (obj_new's, under the lock) */
static uint32_t obj_place(int kind)
{
    uint32_t i = g_free_hint;
    while (i < g_nobjs && OBJ_AT(i)->kind != O_FREE)
        i++;
    if (i >= g_nobjs)
    {
        if (g_nobjs + 2 > g_capobjs)
        {
            Obj* chunk = g_capobjs / OBJ_CHUNK < OBJ_CHUNKS ? (Obj*)calloc(OBJ_CHUNK, sizeof(Obj)) : NULL;
            if (!chunk)
                return 0;
            g_obj_chunks[g_capobjs / OBJ_CHUNK] = chunk, g_capobjs += OBJ_CHUNK;
        }
        if (!g_nobjs)
            OBJ_AT(0)->kind = O_FREE, g_nobjs = 1; /* index 0 is never an object */
        i = g_nobjs++;
    }
    g_free_hint = i + 1;
    memset(OBJ_AT(i), 0, sizeof(Obj));
    OBJ_AT(i)->kind = (uint8_t)kind;
    return i;
}

static uint32_t obj_new(int kind)
{
    obj_lock();
    const uint32_t i = obj_place(kind);
    obj_unlock();
    if (!i)
        return 0;
    Obj* o = OBJ_AT(i);
    o->refs = 1;
    o->guest = gheap_alloc(8, 1);
    wr32(o->guest, g_vtbl[kind]);
    wr32(o->guest + 4, i);
    return o->guest;
}

static Obj* obj(uint32_t p)
{
    if (!p)
        return NULL;
    uint32_t i = rd32(p + 4);
    return i && i < g_nobjs && OBJ_AT(i)->kind != O_FREE && OBJ_AT(i)->guest == p ? OBJ_AT(i) : NULL;
}
