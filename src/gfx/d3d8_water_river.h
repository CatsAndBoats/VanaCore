/* d3d8_water_river.h: an include unit of d3d8_water.h (in its scope: water_frames, water_extent, WaterBake, bake_ground_draw,
 * bake_wet, g_bake, g_bake_v, g_river_on, g_river_y). A zone's river laid by its level (data\water_zones.json's "river":
 * d3d8_set_water_zone_rivers): Carpenters' Landing's has nothing the rest of the water is found by. It's drawn as effect
 * meshes under no water name (riv1, kir1, nmi1: the stream, its glitter and its ripples, level sheets in a dynamic buffer, unlit,
 * added to what's under them and nearly clear), which end in open river where no one walks; its collision has no water by
 * them; and the river's bed, which they let through, took the settling snow (2026-12-19).
 * The bed itself says where the river is: the zone's ground is laid in 40-yalm squares, and those of them with the bed in them
 * have a mesh of it, from the river's level down. So each square a bed mesh is drawn in gets a level square of the ground's water
 * (water_ground_pass), the banks, which stand over it, hiding it where they are, and the game's own sheets are left out. With
 * the game's own water the bed is told as water for the snow alone (GfxDraw game_water). */

#define RIVER_SQUARE 40.0f  /* the ground's squares, their middles at 20 past a whole number of them */
#define RIVER_SQUARES 128   /* ... this many each way, the zone's origin in the middle */
#define RIVER_BLOCK 4       /* one WaterBake for this many of them each way: a draw each in the pass */
#define RIVER_BLOCKS (RIVER_SQUARES / RIVER_BLOCK)
#define RIVER_VERTS (RIVER_BLOCK * RIVER_BLOCK * 6) /* a block's place in the pool: two triangles a square */
#define RIVER_BED 4.0f      /* a bed reaches this far under the level or more (a ledge at the water doesn't) */
#define RIVER_DEEP 8.0f     /* the depth where the scene has no bed (the game left its mesh out, far off) */
#define RIVER_SEED 4        /* WaterBake.seed of a block */
#define RIVER_SEEN 1024u    /* a power of two */
static uint8_t g_river_square[RIVER_SQUARES][RIVER_SQUARES]; /* has its water */
static uint16_t g_river_block[RIVER_BLOCKS][RIVER_BLOCKS];   /* its WaterBake + 1, 0 none */
static struct { uint32_t key; int bed; } g_river_seen[RIVER_SEEN]; /* the ground's draws looked at, and what they were */

/* the pool let go (bake_forget), or the zone's river changed (water_set_zone): its water gone, its beds looked at again */
static void river_forget(void)
{
    for (uint32_t i = 0; i < g_bake_n; ++i)
        if (g_bake[i].seed == RIVER_SEED)
            g_bake[i].n = 0;
    memset(g_river_square, 0, sizeof g_river_square);
    memset(g_river_block, 0, sizeof g_river_block);
    memset(g_river_seen, 0, sizeof g_river_seen);
}

/* the square a mesh placed at p stands in the middle of, along one axis; -1: in none's */
static int river_square(float p)
{
    const float k = floorf(p / RIVER_SQUARE), mid = (k + 0.5f) * RIVER_SQUARE;
    const int i = (int)k + RIVER_SQUARES / 2;
    return fabsf(p - mid) <= 0.1f && i >= 0 && i < RIVER_SQUARES ? i : -1;
}

/* the block's WaterBake, its place in the pool taken the first time; NULL: no room left */
static WaterBake* river_block(uint16_t* at)
{
    if (*at)
        return &g_bake[*at - 1];
    const uint32_t need = g_bake_nv + RIVER_VERTS;
    if (g_bake_n >= BAKE_ENTRIES || need * BAKE_STRIDE > BAKE_MOST)
        return NULL;
    if (need > g_bake_cap)
    {
        float* v = (float*)realloc(g_bake_v, (size_t)need * BAKE_STRIDE * sizeof(float));
        if (!v)
            return NULL;
        g_bake_v = v, g_bake_cap = need;
    }
    memset(&g_bake_v[(size_t)g_bake_nv * BAKE_STRIDE], 0, RIVER_VERTS * BAKE_STRIDE * sizeof(float));
    WaterBake* b = &g_bake[g_bake_n++];
    memset(b, 0, sizeof *b);
    b->at = g_bake_nv, b->gen = g_sea.gen, b->seed = RIVER_SEED;
    for (int j = 0; j < 3; ++j)
        b->lo[j] = 1e30f, b->hi[j] = -1e30f;
    g_bake_nv = need;
    *at = (uint16_t)g_bake_n;
    return b;
}

/* the river's water over a square of the ground (its place in the grid), once */
static void river_lay(int ix, int iz)
{
    if (g_river_square[iz][ix])
        return;
    WaterBake* b = river_block(&g_river_block[iz / RIVER_BLOCK][ix / RIVER_BLOCK]);
    if (!b)
        return;
    g_river_square[iz][ix] = 1;
    static const uint8_t corner[6][2] = { { 0, 0 }, { 1, 0 }, { 0, 1 }, { 1, 0 }, { 1, 1 }, { 0, 1 } };
    const float x = (float)(ix - RIVER_SQUARES / 2) * RIVER_SQUARE, z = (float)(iz - RIVER_SQUARES / 2) * RIVER_SQUARE;
    float* w = &g_bake_v[(size_t)(b->at + b->n) * BAKE_STRIDE];
    for (int c = 0; c < 6; ++c, w += BAKE_STRIDE)
    {
        w[0] = x + corner[c][0] * RIVER_SQUARE, w[1] = g_river_y, w[2] = z + corner[c][1] * RIVER_SQUARE, w[3] = RIVER_DEEP;
        for (int j = 0; j < 3; ++j)
            b->lo[j] = fminf(b->lo[j], w[j]), b->hi[j] = fmaxf(b->hi[j], w[j]);
    }
    b->n += 6, b->seen = g_scene.frame;
    g_bake_dirty = 1;
    bake_wet(b);
}

/* a mesh of the river's bed, by its draw: a solid chunk of the zone's ground (bake_ground_draw), upright in the middle of one of
 * its squares (ix, iz), from the river's level down. Its vertices are gone through once (g_river_seen) */
static int river_bed(const GfxDraw* d, uint32_t prim, uint32_t count, uint32_t nverts, uint32_t up_data, int* ix, int* iz)
{
    if (d->pipe.blend || !d->depth.zwrite || !bake_ground_draw(d, prim, count, nverts, up_data))
        return 0;
    float W[16], lo[3], hi[3];
    water_frames(W);
    if (g_water_folded || fabsf(W[13]) > 0.1f || (*ix = river_square(W[12])) < 0 || (*iz = river_square(W[14])) < 0)
        return 0;
    uint32_t key = (uint32_t)(uintptr_t)d->cpu[d->vs.el[GFX_R_POSITION].stream] ^ ((uint32_t)(uintptr_t)d->indices << 1);
    key = (key ^ count ^ ((uint32_t)(*iz * RIVER_SQUARES + *ix) << 16)) * 2654435761u | 1u; /* (0: an empty place) */
    const uint32_t at = (key >> 16) & (RIVER_SEEN - 1);
    if (g_river_seen[at].key != key)
    {
        g_river_seen[at].key = key;
        g_river_seen[at].bed = water_extent(d, nverts, W, lo, hi) && lo[1] >= g_river_y - 0.25f && hi[1] >= g_river_y + RIVER_BED;
    }
    return g_river_seen[at].bed;
}

/* one of the game's own sheets of the river: unlit, fogged, added, laid flat (its mesh's heights scaled to nothing) at the level */
static int river_sheet(const GfxDraw* d, uint32_t up_data)
{
    if (up_data || d->vs.rhw || d->vs.prog || d->fs.prog || d->vs.lighting || !d->fs.fog || !d->pipe.blend || d->pipe.src != 5 ||
        d->pipe.dst != 2 || !d->depth.zenable || d->depth.zwrite)
        return 0;
    float W[16];
    water_frames(W);
    const float sx = W[0] * W[0] + W[1] * W[1] + W[2] * W[2], sy = W[4] * W[4] + W[5] * W[5] + W[6] * W[6];
    const float sz = W[8] * W[8] + W[9] * W[9] + W[10] * W[10];
    return g_water_folded >= 0 && sy < 1e-4f && sx >= 25.0f && sz >= 25.0f && fabsf(W[13] - g_river_y) <= 0.1f;
}

/* From water_draw_other, in a zone with a river: its water laid where the draw is its bed, 1 for a sheet of the game's, left out.
 * With the game's own water there, the bed is water for the settling snow, and what's drawn over it isn't */
static int water_river(GfxDraw* d, uint32_t prim, uint32_t count, uint32_t nverts, uint32_t up_data)
{
    int ix, iz;
    if (!g_river_on)
        return 0;
    const int bed = river_bed(d, prim, count, nverts, up_data, &ix, &iz);
    if (g_water_mode == 1 && g_water_set.detect == 2)
    {
        if (bed)
            river_lay(ix, iz);
        return !bed && river_sheet(d, up_data);
    }
    if (!d->game_water && !d->vs.rhw && d->depth.zenable && d->depth.zwrite)
        d->game_water = bed ? 1 : 2;
    return 0;
}

/* the box the ground's water is in, for its look (water_shade): the collision's water's, or with none the river's, the zone */
static const float* river_box(int far_end)
{
    static const float box[2][3] = { { -2560.0f, -100.0f, -2560.0f }, { 2560.0f, 100.0f, 2560.0f } };
    return g_river_on && !g_wfloor.n ? box[far_end] : far_end ? g_wfloor.hi : g_wfloor.lo;
}
