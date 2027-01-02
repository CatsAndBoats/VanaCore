/* d3d8_water_basin.h: an include unit of d3d8_water.h (after d3d8_water_fill.h): the deep bowl under a waterfall made water.
 *
 * A flood stops where its floor drops away (fill_wet, fill_step: over a fall's lip, the river below is another water). The pool at
 * the foot of Misareaux Coast's falls is a bowl 12 yalms deep in the same river: the flood ended round it in a stair of yalm cells,
 * the game's dark bed inside. What tells a bowl from a fall: the game lays its splash, an additive layer, at the river's level over
 * it, and the deep floor ends within the bowl's own banks. Asked of such a layer lying partly over flooded water
 * (bake_layer_under), again each time more has been flooded */
#define BASIN_REACH 64   /* cells round the layer the bowl may take; one reaching the grid's rim is no bowl */
#define BASIN_MOST 6000u /* cells of it over the deep floor, at most */
#define BASIN_BACK 24    /* under the fall the collision has no floor at all: taken too, this far past the layer and the bowl (rock hides the rest) */
/* the layers asked about this zone that had no bowl under them: not asked again within BASIN_APART with no more flooded since, nor
 * past BASIN_TRIES of them (the splash's rings are a layer each, many a second's worth; a grid's floors take a few ms to look up) */
#define BASIN_TRIES 24 /* (only one with a deep floor beside it is counted: the rest cost little) */
#define BASIN_APART 24.0f
static struct
{
    float x, z;
    uint32_t flood;
} g_basin_no[BASIN_TRIES];
static uint32_t g_basin_no_n, g_basin_asked;
static int basin_asked(float x, float z)
{
    for (uint32_t i = 0; i < g_basin_no_n && i < BASIN_TRIES; ++i)
        if (g_basin_no[i].flood == g_flood_n && fabsf(g_basin_no[i].x - x) < BASIN_APART && fabsf(g_basin_no[i].z - z) < BASIN_APART)
            return 1;
    return g_basin_asked >= BASIN_TRIES;
}
enum { BASIN_OPEN, BASIN_WET, BASIN_BARE, BASIN_DRY }; /* a cell not looked at, over a water floor, over none, over another */

/* what lies under the cell: a water floor at any depth under the level at one of its points, one too deep for a flood (the
 * shallower is the river's, its own flood's to take); or no floor at all */
static int basin_kind(const FillGrid* g, uint32_t ix, uint32_t iz)
{
    const size_t i = ((size_t)iz * g->nx + ix) * 5;
    int wet = 0, floors = 0;
    fill_floor(g, ix, iz);
    for (int k = 0; k < 5; ++k)
        floors += g->pt[i + (size_t)k] >= 0, wet += (g->pt[i + (size_t)k] == 8 || g->pt[i + (size_t)k] == 9) && g->pd[i + (size_t)k] >= -BAKE_LEVEL;
    return wet ? (fill_wet(g, ix, iz, 1) > 0.0f ? BASIN_DRY : BASIN_WET) : floors ? BASIN_DRY : BASIN_BARE;
}

/* The grid's open cells of a kind, grown out from its water (from: TAKEN, or the cells made) within the box (cells x0, z0, x1, z1)
 * and made water; box takes them in. How many; UINT32_MAX when they reach the grid's rim or are over most */
static uint32_t basin_grow(FillGrid* g, int kind, const uint32_t in[4], uint32_t most, uint32_t box[4])
{
    uint32_t made = 0;
    for (int again = 1; again;)
    {
        again = 0;
        for (uint32_t iz = in[1]; iz <= in[3]; ++iz)
            for (uint32_t ix = in[0]; ix <= in[2]; ++ix)
            {
                const size_t i = (size_t)iz * g->nx + ix;
                const size_t j4[4] = { i - 1, i + 1, i - g->nx, i + g->nx };
                int next = 0;
                for (int k = 0; k < 4 && !next && !g->m[i]; ++k)
                    next = (g->m[j4[k]] == FILL_TAKEN && kind == BASIN_WET) || g->m[j4[k]] == 2 ? fill_step(g, ix, iz, j4[k]) : 0;
                if (!next || basin_kind(g, ix, iz) != kind)
                    continue;
                if (++made > most || (kind == BASIN_WET && (ix <= 1 || iz <= 1 || ix + 2 >= g->nx || iz + 2 >= g->nz)))
                    return UINT32_MAX;
                g->m[i] = 2, g->dp[i] = BAKE_DEEP, again = 1;
                fill_box(box, ix, iz);
            }
    }
    return made;
}

/* The bowl's deepest cell (made in g) a waterfall's foot: the fall lands by it, and VanaCore's froth there stands for the game's
 * splash, which the water is drawn over (water_feet_any) */
static void basin_foot(const FillGrid* g)
{
    float most = 0.0f;
    size_t at = 0;
    for (size_t i = 0; i < (size_t)g->nx * g->nz; ++i)
        if (g->m[i] == 2 && g->fl[i] < FILL_NOFLOOR && g->fl[i] > most)
            most = g->fl[i], at = i;
    if (most <= 0.0f || g_water_nbowls >= WATER_BOWLS)
        return;
    float* f = g_water_bowl[g_water_nbowls++];
    f[0] = g->x0 + (float)(at % g->nx) + 0.5f, f[1] = g->z0 + (float)(at / g->nx) + 0.5f, f[2] = 2.0f * most;
}

/* the bowl under an additive layer (its box lo, hi) at level y, if there is one: an entry of its own with its water (flood_pump's way) */
static void basin_fill(const float lo[3], const float hi[3], float y)
{
    const float mx = (lo[0] + hi[0]) * 0.5f, mz = (lo[2] + hi[2]) * 0.5f;
    if (basin_asked(mx, mz) || g_bake_n >= BAKE_ENTRIES || g_flood_n + BASIN_MOST * 4 > FLOOD_SET / 4 * 3)
        return;
    WaterBake* b = &g_bake[g_bake_n];
    FillGrid g;
    memset(b, 0, sizeof *b);
    b->at = g_bake_nv, b->seed = 2, b->gen = g_sea.gen, b->seen = g_scene.frame;
    memcpy(b->lo, lo, sizeof b->lo), memcpy(b->hi, hi, sizeof b->hi);
    if (!fill_grid(b, y, BASIN_REACH, &g))
        return;
    g.pond = 1, g.flood = 1, g.tag = BAKE_POND_TAG;
    for (uint32_t iz = 0; iz < g.nz; ++iz)
        for (uint32_t ix = 0; ix < g.nx; ++ix)
            if (flood_at((int)(g.x0 + (float)ix), (int)(g.z0 + (float)iz), (int)lrintf(y * 2.0f), 0))
                g.m[(size_t)iz * g.nx + ix] = FILL_TAKEN;
    const uint32_t all[4] = { 1, 1, g.nx - 2, g.nz - 2 };
    uint32_t box[4] = { BASIN_REACH, BASIN_REACH, g.nx - 2 - BASIN_REACH, g.nz - 2 - BASIN_REACH }; /* the layer's own cells */
    const uint32_t own[4] = { box[0], box[1], box[2], box[3] };
    const uint32_t deep = basin_grow(&g, BASIN_WET, all, BASIN_MOST, box);
    uint32_t under = 0; /* of them under the layer: a fifth, or the layer isn't the bowl's */
    for (uint32_t iz = own[1]; deep != UINT32_MAX && iz <= own[3]; ++iz)
        for (uint32_t ix = own[0]; ix <= own[2]; ++ix)
            under += g.m[(size_t)iz * g.nx + ix] == 2;
    if (deep && deep != UINT32_MAX && 5 * under >= deep)
    {
        const uint32_t in[4] = { box[0] > BASIN_BACK ? box[0] - BASIN_BACK : 1, box[1] > BASIN_BACK ? box[1] - BASIN_BACK : 1,
            box[2] + BASIN_BACK < g.nx - 2 ? box[2] + BASIN_BACK : g.nx - 2, box[3] + BASIN_BACK < g.nz - 2 ? box[3] + BASIN_BACK : g.nz - 2 };
        const uint32_t bare = basin_grow(&g, BASIN_BARE, in, BASIN_MOST * 3, box);
        basin_foot(&g);
        fill_runs(b, &g, 1.0f);
        flood_note(b, &g);
        if (b->n)
            ++g_bake_n, bake_wet(b), g_bake_dirty = 1;
        if (g_water_set.log)
            rt_log("[recomp] water: the bowl under an additive layer at %.2f made water: %u cells over its floor, %u under the fall, x %.0f..%.0f "
                   "z %.0f..%.0f\n", y, deep, bare, b->lo[0], b->hi[0], b->lo[2], b->hi[2]);
    }
    else
    {
        const uint32_t k = g_basin_no_n++ % BASIN_TRIES;
        g_basin_no[k].x = mx, g_basin_no[k].z = mz, g_basin_no[k].flood = g_flood_n;
        g_basin_asked += deep != 0;
    }
    fill_free(&g);
}
