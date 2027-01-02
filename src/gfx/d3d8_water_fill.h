/* d3d8_water_fill.h: an include unit of d3d8_water.h (in its scope: WaterBake, the pool g_bake_v, BAKE_*, g_sea, grass_floor_near).
 * The holes in a stream's sheet made water (bake_fill, from bake_build), and a pond flooded from the game's additive layer over
 * it, or from a sheet of its surface (bake_flood) */

/* The holes in a stream's sheet: the game leaves shelves of the bank under the level without water (its murky stream hid them);
 * through VanaCore's clear water they showed as dark slabs with the sheet's straight edges (West Ronfaure). Cells a yalm across
 * out to FILL_REACH from the sheet are made water at its level where the footsteps' floor is the deep water's surface or a tenth
 * or more under the level, appended to b's water. Not a sea's sheets, nor ones too big to grid */
#define FILL_REACH 8
#define FLOOD_REACH 96 /* cells a pond is flooded out to from its layer, at most */
#define FLOOD_SHELF 2  /* the shelves' passes after a flood (bake_fill's sheet takes FILL_REACH): a bank's top a hand under the
                        * river's level, beside a fall, chained 8 yalms of water down it past the lip where the game has none
                        * (East Sarutabaruta, G-8); a flood's own shelves hug its water */
#define FILL_POND_DOWN 16.0f /* how far from a pond's level its water's floors are looked for (fill_wet): no farther than its
                              * deepest bed needs, so a pool isn't flooded on over water lying a fall's height under its lip */
#define FILL_SURFACE 1.0f /* the deep water's own floor (terrain 9) is the pond's surface only within this under its level: one
                           * farther under is another water's, below a fall (East Sarutabaruta's upper river flooded the whole
                           * river below its fall at its own height, 4 to 5 yalms over the game's water, the banks under it) */
#define FILL_BED 1.25f /* a pond flooded from a layer: its own floor (terrain 9) is its bed, not its surface, and may lie this far
                        * under the level (FILL_SURFACE left square holes along the middle of Giddeus' rivers, a yalm and a hand deep) */
#define FILL_STEP 2.5f /* a cell is made water from a neighbour only if its floor lies no more than this under the neighbour's:
                        * a fall's lip ends the flood (a shallow river's bed lies a fall's height under the bed above it) */
#define FILL_SHELF_DOWN 1.25f /* a bank's shelf (fill_wet, not strict) lies no deeper than this under the level: beside a fall the
                               * banks fall away under the river above, and its shelves' passes laid 8 yalms of its water over them,
                               * a stair of cells hanging over the bank (East Sarutabaruta, G-8) */
#define FILL_UNSEEN 1e30f /* a cell's floor not looked for yet (fl) */
#define FILL_NOFLOOR 1e29f /* ... looked for, none within reach */
static const float FILL_PT[5][2] = { { 0.5f, 0.5f }, { 0.0f, 0.0f }, { 1.0f, 0.0f }, { 0.0f, 1.0f }, { 1.0f, 1.0f } }; /* a cell's middle, corners */
#define FILL_MOST 262144u /* cells, at most */
/* a cell: 0 open, 1 the sheet's, 2+k filled in pass k, and these */
#define FILL_SEED 252  /* under the layer a pond is flooded from, not looked at yet */
#define FILL_NOT 253   /* not the pond's water (the flood looked): open to the shelves' passes */
#define FILL_TAKEN 254 /* another layer's flood's water already */
#define FILL_DRY 255   /* looked at and dry */
typedef struct FillGrid
{
    uint8_t* m;
    float* dp;       /* each made cell's depth */
    float* fl;       /* each cell's floor (fill_floor): how far under the level the nearest one at its points is, the least */
    float* pd;       /* ... and at each of its FILL_PT points (5 a cell), the nearest floor's height under the level and its terrain
                      * (pt; -1 none within reach): looked up once a cell, for fill_floor and fill_wet both */
    int8_t* pt;
    uint32_t box[4]; /* fill_pass: the cells not open (the sheet, seeds, water made, others' floods) lie in x box[0]..box[2], z
                      * box[1]..box[3]; a pass looks one cell round it, not the whole grid (a big sheet's grid is 512 cells a
                      * side, and a pond's flood 100 passes over it) */
    int boxed;
    float x0, z0, y; /* its first cell's corner in the world, and the level */
    uint32_t nx, nz;
    float tag; /* added to its cells' depths: BAKE_FILL_TAG for a sheet's holes (bake_fill), BAKE_POND_TAG for a pond flooded from a layer, 0 for one from its surface */
    int pond;  /* a pond's surface flooded (bake_flood): its sheet's cells water whatever the collision has under them, the pond's
                * out from them where its water floors are at the level or under it, every cell BAKE_DEEP deep */
    int own;   /* ... from its painted bed (WaterBake.own): its shelves' passes take the bank too, to where it rises out of the water */
    const uint8_t* part; /* bake_fill's: 1 for the cells its sheet covers, if in part (fill_joined); NULL for the floods */
    int flood; /* bake_flood's (either kind): a cell with a point over what lies well under the level is none (fill_wet) */
} FillGrid;

/* The ponds' cells flooded this zone (bake_flood), so that four layers round one pond flood it once: x, z (a cell's corner, whole
 * yalms) and the level in half yalms; open addressing, forgotten at the zone's floors' hand-over. A pond of Caedarva Mire's is
 * thousands of cells */
#define FLOOD_SET 131072u
typedef struct FloodCell
{
    int16_t x, z, y2, used;
} FloodCell;
static FloodCell g_flood[FLOOD_SET];
static uint32_t g_flood_n;
/* Where a flood stopped in open water, to be carried on from (flood_pend, flood_pump): a cell's middle, the level, and the
 * flood's kind (bake_flood's pond and own) */
#define FLOOD_PEND 32
#define FLOOD_PEND_APART 48.0f /* yalms between two of them at a level: the floods from each reach well past that */
#define FLOOD_PUMP_EVERY 4     /* frames between two floods carried on: a lake fills in over a second, without a hitch */
#define FLOOD_ROOM 24000u      /* cells g_flood must still have room for (a flood's most) before one is carried on */
typedef struct FloodPend
{
    float x, z, y, mid; /* (mid: its sheet's, WaterBake.mid) */
    uint8_t pond, own;
} FloodPend;
static FloodPend g_flood_pend[FLOOD_PEND];
static uint32_t g_flood_pend_n;
#define DEEP_WAITS 8
static FloodPend g_deep_wait[DEEP_WAITS]; /* a pond's deep parts left for a fall's layer (d3d8_water_deep.h), and how long for */
static uint32_t g_deep_wait_n, g_deep_waited;
static int g_deep_any; /* the flood about to be carried on is one of them: its turn has come */
static void flood_reset(void)
{
    memset(g_flood, 0, sizeof g_flood), g_flood_n = 0, g_flood_pend_n = 0;
    g_deep_wait_n = g_deep_waited = 0, g_deep_any = 0;
}
static FloodCell* flood_at(int x, int z, int y2, int add)
{
    uint32_t h = ((uint32_t)x * 73856093u ^ (uint32_t)z * 19349663u) & (FLOOD_SET - 1);
    for (uint32_t k = 0; k < FLOOD_SET && g_flood[h].used; ++k, h = (h + 1) & (FLOOD_SET - 1))
        if (g_flood[h].x == x && g_flood[h].z == z && abs(g_flood[h].y2 - y2) <= 2)
            return &g_flood[h];
    if (!add || g_flood_n >= FLOOD_SET / 4 * 3)
        return NULL;
    FloodCell* c = &g_flood[h];
    c->x = (int16_t)x, c->z = (int16_t)z, c->y2 = (int16_t)y2, c->used = 1, ++g_flood_n;
    return c;
}

/* a sheet's box (lo, hi) lying mostly in a pond flooded at its level: three of five points across it (its middle and four
 * between it and its corners) */
static int bake_flooded(const float lo[3], const float hi[3])
{
    static const float at[5][2] = { { 0.5f, 0.5f }, { 0.25f, 0.25f }, { 0.75f, 0.25f }, { 0.25f, 0.75f }, { 0.75f, 0.75f } };
    int n = 0;
    for (int k = 0; k < 5; ++k)
        n += flood_at((int)floorf(lo[0] + (hi[0] - lo[0]) * at[k][0]), (int)floorf(lo[2] + (hi[2] - lo[2]) * at[k][1]),
                 (int)lrintf(lo[1] + hi[1]), 0) != NULL;
    return n >= 3;
}

/* the grid round b's water out to reach cells, at level y (0: too big) */
static int fill_grid(const WaterBake* b, float y, uint32_t reach, FillGrid* g)
{
    g->x0 = floorf(b->lo[0]) - (float)reach, g->z0 = floorf(b->lo[2]) - (float)reach, g->y = y, g->tag = 0.0f, g->pond = 0, g->own = 0;
    g->boxed = 0, g->part = NULL;
    g->nx = (uint32_t)(b->hi[0] - g->x0) + reach + 2, g->nz = (uint32_t)(b->hi[2] - g->z0) + reach + 2;
    if ((uint64_t)g->nx * g->nz > FILL_MOST)
        return 0;
    const size_t n = (size_t)g->nx * g->nz;
    g->m = (uint8_t*)calloc(n, 1);
    g->dp = (float*)calloc(n, sizeof(float));
    g->fl = (float*)malloc(n * sizeof(float));
    g->pd = (float*)malloc(n * 5 * sizeof(float));
    g->pt = (int8_t*)malloc(n * 5);
    if (g->m && g->dp && g->fl && g->pd && g->pt)
    {
        for (size_t i = 0; i < n; ++i)
            g->fl[i] = FILL_UNSEEN;
        return 1;
    }
    free(g->m), free(g->dp), free(g->fl), free(g->pd), free(g->pt);
    return 0;
}

static void fill_free(FillGrid* g)
{
    free(g->m), free(g->dp), free(g->fl), free(g->pd), free(g->pt);
}

/* the cell's floor: of the nearest floors to the level at its middle and corners, how far under it the highest lies (FILL_NOFLOOR
 * with none within reach); looked for once, each point's floor kept for fill_wet (pd, pt) */
static float fill_floor(const FillGrid* g, uint32_t ix, uint32_t iz)
{
    const size_t i = (size_t)iz * g->nx + ix;
    float* f = &g->fl[i];
    if (*f == FILL_UNSEEN)
    {
        float least = FILL_NOFLOOR;
        for (int k = 0; k < 5; ++k)
        {
            float p[3] = { g->x0 + (float)ix + FILL_PT[k][0], g->y, g->z0 + (float)iz + FILL_PT[k][1] }, d;
            int tk = grass_floor_near(p, g->pond ? FILL_POND_DOWN : 12.0f, &d);
            /* A rock leaning out over a layer's pond, nearer to the level than the bed under it, was taken for the pond's floor
             * there, and the cell for dry: a square hole in the water at the foot of the wall (Giddeus' river, F-5). The water's
             * own floor under it is what counts */
            if (g->tag == BAKE_POND_TAG && tk >= 0 && tk < 8 && d < 0.0f)
            {
                float under;
                const int wet = grass_floor_near_wet(p, FILL_BED, &under);
                if (wet >= 0 && under >= 0.0f)
                    tk = wet, d = under;
            }
            g->pt[i * 5 + (size_t)k] = (int8_t)tk, g->pd[i * 5 + (size_t)k] = d;
            if (tk >= 0)
                least = fminf(least, d);
        }
        *f = least;
    }
    return *f;
}

/* the cell (ix, iz) may be made water from its neighbour j (the cell's index in m): its floor not FILL_STEP or more under the
 * neighbour's (either without a floor: may) */
static int fill_step(const FillGrid* g, uint32_t ix, uint32_t iz, size_t j)
{
    const float a = fill_floor(g, ix, iz), b = fill_floor(g, (uint32_t)(j % g->nx), (uint32_t)(j / g->nx));
    return a >= FILL_NOFLOOR || b >= FILL_NOFLOOR || a - b <= FILL_STEP;
}

/* bake_fill's (g->part): plain ground (ix, iz) may be made water from its neighbour j: water stands over j's middle (a tenth or more deep, but for
 * its own floor), and over an end of the edge between them. Giddeus' small ponds
 * have dips of sand beside them, lower than the water and cut off from it by a bank a hand high and under a yalm wide: the water went
 * through that, and lay in glassy patches on dry ground */
static int fill_joined(const FillGrid* g, uint32_t ix, uint32_t iz, size_t j)
{
    const size_t i = (size_t)iz * g->nx + ix;
    if (!g->part || g->part[i])
        return 1;
    fill_floor(g, ix, iz), fill_floor(g, (uint32_t)(j % g->nx), (uint32_t)(j / g->nx));
    int mid = 0, ends = 0;
    for (size_t k = 0; k < 5; ++k)
    {
        const int8_t t = g->pt[i * 5 + k], tj = g->pt[j * 5 + k];
        if (t == 8 || t == 9)
            return 1;
        const int under = tj < 0 || g->pd[j * 5 + k] >= (tj == 8 || tj == 9 ? 0.0f : BAKE_UNDER);
        const float px = (float)(j % g->nx) + FILL_PT[k][0] - (float)ix, pz = (float)(j / g->nx) + FILL_PT[k][1] - (float)iz;
        if (FILL_PT[k][0] == 0.5f)
            mid = under;
        else if (px >= 0.0f && px <= 1.0f && pz >= 0.0f && pz <= 1.0f) /* (a corner of both) */
            ends |= under;
    }
    return mid && ends;
}

/* the points of each cell (FILL_PT's bits) b's triangles cover */
static void fill_cover(const WaterBake* b, FillGrid* g)
{
    for (uint32_t i = 0; i + 3 <= b->n; i += 3)
    {
        const float* a = &g_bake_v[(size_t)(b->at + i) * BAKE_STRIDE];
        const float* c1 = a + BAKE_STRIDE;
        const float* c2 = c1 + BAKE_STRIDE;
        /* a strip's join (a corner repeated) covers nothing: every point round it passed for covered, nine cells of water at a pond's rim */
        if (fabsf((c1[0] - a[0]) * (c2[2] - a[2]) - (c2[0] - a[0]) * (c1[2] - a[2])) < 1e-4f)
            continue;
        const int ix0 = (int)floorf(fminf(a[0], fminf(c1[0], c2[0])) - g->x0), ix1 = (int)ceilf(fmaxf(a[0], fmaxf(c1[0], c2[0])) - g->x0);
        const int iz0 = (int)floorf(fminf(a[2], fminf(c1[2], c2[2])) - g->z0), iz1 = (int)ceilf(fmaxf(a[2], fmaxf(c1[2], c2[2])) - g->z0);
        for (int iz = iz0 < 0 ? 0 : iz0; iz <= iz1 && iz < (int)g->nz; ++iz)
            for (int ix = ix0 < 0 ? 0 : ix0; ix <= ix1 && ix < (int)g->nx; ++ix)
                for (int k = 0; k < 5; ++k)
                {
                    const float x = g->x0 + (float)ix + FILL_PT[k][0], z = g->z0 + (float)iz + FILL_PT[k][1];
                    const float d0 = (c1[0] - a[0]) * (z - a[2]) - (c1[2] - a[2]) * (x - a[0]);
                    const float d1 = (c2[0] - c1[0]) * (z - c1[2]) - (c2[2] - c1[2]) * (x - c1[0]);
                    const float d2 = (a[0] - c2[0]) * (z - c2[2]) - (a[2] - c2[2]) * (x - c2[0]);
                    if ((d0 >= 0.0f && d1 >= 0.0f && d2 >= 0.0f) || (d0 <= 0.0f && d1 <= 0.0f && d2 <= 0.0f))
                        g->m[(size_t)iz * g->nx + (size_t)ix] |= (uint8_t)(1u << k);
                }
    }
}

/* the cell's water at the level: its depth (the deepest of its wet points', at least BAKE_SHALLOW), or 0 for none. Water where any
 * of its corners or its middle is (the parts over a bank higher than the level are hidden by it). A pond's surface's: its water
 * floors at the level or under it, BAKE_DEEP (one depth: the collision's, cell by cell, made squares of lighter and darker water
 * over the painted pond). Strict, the pond the collision has: its deep water's floor at the level or under it, its shallow
 * water's bed under it. Else the deep water's surface at the level, or any floor a tenth or more under it (the bank's shelves) */
static float fill_wet(const FillGrid* g, uint32_t ix, uint32_t iz, int strict)
{
    int wet = 0;
    float deep = 0.0f;
    const size_t i = (size_t)iz * g->nx + ix;
    fill_floor(g, ix, iz); /* its points' floors (pd, pt) */
    for (int k = 0; k < 5; ++k)
    {
        /* (a pond's floors looked for deeper: Lake Mechieume's bed lies 13 yalms down in places, past the 12 the rest ask
         * within, and its deepest water was square holes in the lake) */
        const int tk = g->pt[i * 5 + (size_t)k];
        const float d = g->pd[i * 5 + (size_t)k];
        /* a flood's cell hanging over the ground beside a fall, or over the river below it: a point of it over ground deeper than
         * a shelf, or another water's surface a fall's height down. Any one wet point made the cell water, and the cells along
         * the lip and down the banks beside it were a stair of water in the air (East Sarutabaruta, G-8) */
        if (g->flood && tk >= 0 && tk != 8 && d > (tk == 9 ? FILL_STEP : FILL_SHELF_DOWN))
            return 0.0f;
        /* (the water floors end a hand short of the waterline in places: the river stopped there in a straight line of cells) */
        const int bank = g->own && !strict && tk >= 0 && tk != 9 && d >= -BAKE_LEVEL && d <= FILL_SHELF_DOWN;
        const int w = g->pond  ? bank || (tk == 8 && d >= -BAKE_LEVEL) || (tk == 9 && d >= -BAKE_LEVEL && d <= FILL_SURFACE)
                      : strict ? (tk == 9 && d >= -1.0f && d <= FILL_BED) || (tk == 8 && d >= 0.1f)
                               : (tk == 9 && fabsf(d) <= 1.0f) || (tk >= 0 && tk != 9 && d >= 0.1f && d <= FILL_SHELF_DOWN);
        if (w)
            ++wet, deep = fmaxf(deep, tk == 9 ? fmaxf(d, 1.0f) : d);
    }
    return !wet ? 0.0f : g->pond ? BAKE_DEEP : fmaxf(deep, BAKE_SHALLOW);
}

/* cells ix to ix + len - 1 of row iz made water at the level, two triangles appended to b's (0: the pool is full) */
static int fill_emit(WaterBake* b, const FillGrid* g, uint32_t ix, uint32_t iz, uint32_t len, float dp)
{
    if (g_bake_nv + 6 > g_bake_cap)
    {
        const uint32_t cap = g_bake_cap ? g_bake_cap * 2 : 3072;
        float* v = cap * BAKE_STRIDE <= BAKE_MOST ? (float*)realloc(g_bake_v, (size_t)cap * BAKE_STRIDE * sizeof(float)) : NULL;
        if (!v)
            return 0;
        g_bake_v = v, g_bake_cap = cap;
    }
    const float q[6][2] = { { 0, 0 }, { 1, 0 }, { 1, 1 }, { 0, 0 }, { 1, 1 }, { 0, 1 } };
    for (int k = 0; k < 6; ++k)
    {
        float* w = &g_bake_v[(size_t)g_bake_nv * BAKE_STRIDE];
        w[0] = g->x0 + (float)ix + q[k][0] * (float)len, w[1] = g->y - BAKE_LIFT, w[2] = g->z0 + (float)iz + q[k][1], w[3] = dp + g->tag;
        ++g_bake_nv, ++b->n;
    }
    return 1;
}

/* The made cells (2 up to FILL_SEED) into b's water: a run of them along a row as deep as its first (within 5 cm) one quad, so a
 * pond's thousands of cells are a few hundred quads. sign -1: the depths negated (the scene's depth under them is the painted
 * pond's own, not its bed's: gfx_hlsl_water.h takes the vertex's). 0: the pool is full */
static int fill_runs(WaterBake* b, const FillGrid* g, float sign)
{
    for (uint32_t iz = 0; iz < g->nz; ++iz)
        for (uint32_t ix = 0; ix < g->nx;)
        {
            const size_t i = (size_t)iz * g->nx + ix;
            if (g->m[i] < 2 || g->m[i] >= FILL_SEED)
            {
                ++ix;
                continue;
            }
            uint32_t len = 1;
            while (ix + len < g->nx && g->m[i + len] >= 2 && g->m[i + len] < FILL_SEED && fabsf(g->dp[i + len] - g->dp[i]) < 0.05f)
                ++len;
            if (!fill_emit(b, g, ix, iz, len, sign * g->dp[i]))
                return 0;
            ix += len;
        }
    return 1;
}

/* box (x0, z0, x1, z1) grown to take cell (ix, iz) */
static void fill_box(uint32_t box[4], uint32_t ix, uint32_t iz)
{
    box[0] = ix < box[0] ? ix : box[0], box[1] = iz < box[1] ? iz : box[1];
    box[2] = ix > box[2] ? ix : box[2], box[3] = iz > box[3] ? iz : box[3];
}

/* One pass over the grid: an open cell next to water (the sheet, a cell filled in an earlier pass, another flood's) - or,
 * strict, a seed - wet by the rule is made water (2 + pass), its depth kept for fill_runs; a pond's surface's seed is water
 * whatever the collision has under it (the sheet is the pond). Strict, one that isn't is FILL_NOT (the shelves' passes look
 * again); else FILL_DRY. How many were made */
static uint32_t fill_pass(FillGrid* g, int pass, int strict)
{
    uint32_t made = 0;
    if (!g->boxed) /* the cells not open, once: after that only the cells made grow it */
    {
        g->box[0] = g->box[1] = UINT32_MAX, g->box[2] = g->box[3] = 0, g->boxed = 1;
        for (uint32_t iz = 0; iz < g->nz; ++iz)
            for (uint32_t ix = 0; ix < g->nx; ++ix)
                if (g->m[(size_t)iz * g->nx + ix])
                    fill_box(g->box, ix, iz);
    }
    if (g->box[0] > g->box[2])
        return 0; /* nothing to grow from */
    const uint32_t x0 = g->box[0] > 1 ? g->box[0] - 1 : 1, z0 = g->box[1] > 1 ? g->box[1] - 1 : 1;
    const uint32_t x1 = g->box[2] + 2 < g->nx ? g->box[2] + 1 : g->nx - 2, z1 = g->box[3] + 2 < g->nz ? g->box[3] + 1 : g->nz - 2;
    for (uint32_t iz = z0; iz <= z1; ++iz)
        for (uint32_t ix = x0; ix <= x1; ++ix)
        {
            const size_t i = (size_t)iz * g->nx + ix;
            uint8_t* c = &g->m[i];
            if (*c != 0 && *c != FILL_SEED && (strict || *c != FILL_NOT))
                continue;
            const size_t j4[4] = { i - 1, i + 1, i - g->nx, i + g->nx };
            int next = strict && *c == FILL_SEED;
            for (int k = 0; k < 4 && !next; ++k)
            {
                const uint8_t n = g->m[j4[k]];
                next = ((n >= 1 && n < 2 + pass) || n == FILL_TAKEN) && fill_step(g, ix, iz, j4[k]) && fill_joined(g, ix, iz, j4[k]);
            }
            if (!next)
                continue;
            const float dp = g->pond && *c == FILL_SEED ? BAKE_DEEP : fill_wet(g, ix, iz, strict);
            if (dp <= 0.0f)
            {
                *c = strict ? FILL_NOT : FILL_DRY;
                continue;
            }
            g->dp[i] = dp, *c = (uint8_t)(2 + pass), ++made;
            fill_box(g->box, ix, iz);
        }
    return made;
}

static void bake_fill(WaterBake* b, float y)
{
    FillGrid g;
    if (!b->n || sea_at(y) || !fill_grid(b, y, FILL_REACH, &g))
        return;
    /* its cells fade out where the ground drawn under them lies at the level (gfx_hlsl_water.h): the collision is no picture of
     * the ground there, and over Caedarva Mire's pond, painted at its level, they were squares of foam (the depth under them 0) */
    g.tag = BAKE_FILL_TAG;
    /* the cells the sheet covers whole (corners and middle; one covered in part is filled under its edge: no seam) */
    fill_cover(b, &g);
    uint8_t* part = (uint8_t*)calloc((size_t)g.nx * g.nz, 1);
    g.flood = 0;
    for (size_t i = 0; i < (size_t)g.nx * g.nz; ++i) /* covered whole: the sheet's (1); in part or not at all: open (0) */
    {
        if (part)
            part[i] = g.m[i] != 0;
        g.m[i] = g.m[i] == 31 ? 1 : 0;
    }
    g.part = part;
    uint32_t filled = 0;
    for (int pass = 0; pass < FILL_REACH; ++pass)
        filled += fill_pass(&g, pass, 0);
    free(part);
    fill_runs(b, &g, 1.0f);
    fill_free(&g);
    if (g_water_set.log && filled)
        rt_log("[recomp] water: the sheet at %.1f (x %.0f..%.0f z %.0f..%.0f): %u cells of its holes and banks' shelves under its "
               "level made water\n", y, b->lo[0], b->hi[0], b->lo[2], b->hi[2], filled);
}

/* b's box made its cells' (the flood's water), and the cells noted as flooded (flood_at) */
static void flood_note(WaterBake* b, const FillGrid* g)
{
    float lo[3] = { 1e30f, g->y, 1e30f }, hi[3] = { -1e30f, g->y, -1e30f };
    for (uint32_t iz = 0; iz < g->nz; ++iz)
        for (uint32_t ix = 0; ix < g->nx; ++ix)
        {
            const uint8_t c = g->m[(size_t)iz * g->nx + ix];
            if (c < 2 || c >= FILL_SEED)
                continue;
            const float x = g->x0 + (float)ix, z = g->z0 + (float)iz;
            lo[0] = fminf(lo[0], x), hi[0] = fmaxf(hi[0], x + 1.0f), lo[2] = fminf(lo[2], z), hi[2] = fmaxf(hi[2], z + 1.0f);
            flood_at((int)x, (int)z, (int)lrintf(g->y * 2.0f), 1);
        }
    if (b->n)
        memcpy(b->lo, lo, sizeof lo), memcpy(b->hi, hi, sizeof hi);
}

/* A flood that stopped in open water leaves where to carry on from. bake_flood goes FLOOD_REACH cells out from its sheet, a
 * pass a cell, four ways: on a lake wider than that (Jugner Forest's Lake Mechieume, whose one sheet lies at the river's mouth)
 * it stopped across the open lake along a staircase of yalm cells, a diamond's edge, VanaCore's water on one side and the
 * game's on the other, and nothing took it on. The cells of its last pass (when it stopped with cells still being made: cut)
 * and the ones at its grid's rim are such places: kept, FLOOD_PEND_APART apart, for flood_pump */
static void flood_pend(const FillGrid* g, int cut, int pond, int own, float mid)
{
    uint8_t last = 0;
    for (size_t i = 0; cut && i < (size_t)g->nx * g->nz; ++i)
        if (g->m[i] >= 2 && g->m[i] < FILL_SEED && g->m[i] > last)
            last = g->m[i];
    for (uint32_t iz = 1; iz + 1 < g->nz; ++iz)
        for (uint32_t ix = 1; ix + 1 < g->nx; ++ix)
        {
            const uint8_t c = g->m[(size_t)iz * g->nx + ix];
            const int rim = ix <= 1 || iz <= 1 || ix + 2 >= g->nx || iz + 2 >= g->nz;
            if (c < 2 || c >= FILL_SEED || !(rim || (cut && c == last)))
                continue;
            const float x = g->x0 + (float)ix + 0.5f, z = g->z0 + (float)iz + 0.5f;
            int near = 0;
            for (uint32_t k = 0; k < g_flood_pend_n && !near; ++k)
                near = fabsf(g_flood_pend[k].y - g->y) <= 1.0f && fabsf(g_flood_pend[k].x - x) < FLOOD_PEND_APART &&
                       fabsf(g_flood_pend[k].z - z) < FLOOD_PEND_APART;
            if (!near && g_flood_pend_n < FLOOD_PEND)
                g_flood_pend[g_flood_pend_n++] = (FloodPend){ x, z, g->y, mid, (uint8_t)(pond != 0), (uint8_t)(own != 0) };
        }
}

#include "d3d8_water_deep.h" /* a pond's deep middle (deep_fill) */

/* A pond flooded from the game's additive layer over it (b: the layer's triangles, at level y). East Sarutabaruta's pond is
 * painted on its bed, its water only that and a lit additive mesh laid four times along its banks: no sheet to make VanaCore's
 * water from. The cells under the layer and out from them up to FLOOD_REACH where the collision has the pond's water at the
 * layer's level (strict: the deep water's surface, the shallow water's bed under it) are made water, then the banks' shelves
 * round them as bake_fill makes them; the layer's own triangles are let go (light over the water, not its shape). Cells another
 * layer's flood made are left: round one pond, the first layer floods it all, the other three nothing.
 *   pond: b is a sheet of a pond's surface (on the deep water's own floor). Caedarva Mire's pond is painted at its level, its
 * sheets tiles among the ground's own: the sheets alone were squares of VanaCore's water in the game's murk. Flooded so from its
 * sheet, one depth throughout (fill_wet), negated when own (the sheet writes depth: the scene's depth under the water is the
 * painted pond's, not its bed's) */
static void bake_flood(WaterBake* b, float y, int pond, int own)
{
    FillGrid g;
    /* (not at a sea's level: VanaCore's sea plane is its water; nor on the sea's bed) */
    const int ok = !sea_at(y) && !bed_lies(y) && fill_grid(b, y, FLOOD_REACH + FILL_REACH, &g);
    if (ok)
        fill_cover(b, &g), g.pond = pond, g.own = own, g.flood = 1, g.tag = pond ? 0.0f : BAKE_POND_TAG;
    g_bake_nv = b->at, b->n = 0; /* the layer's triangles (the last in the pool) let go; the flood's cells take their place */
    if (!ok)
        return;
    const int y2 = (int)lrintf(y * 2.0f);
    for (uint32_t iz = 0; iz < g.nz; ++iz)
        for (uint32_t ix = 0; ix < g.nx; ++ix)
        {
            uint8_t* c = &g.m[(size_t)iz * g.nx + ix];
            *c = flood_at((int)(g.x0 + (float)ix), (int)(g.z0 + (float)iz), y2, 0) ? FILL_TAKEN : *c ? FILL_SEED : 0;
        }
    uint32_t cells = 0, shelf = 0, n = 0, deep = 1;
    int pass = 0;
    while (deep && pass < FLOOD_REACH) /* the pond's shallows, its deep parts, the shallows past those */
    {
        for (; pass < FLOOD_REACH && (n = fill_pass(&g, pass, 1)) != 0; ++pass)
            cells += n;
        deep = deep_fill(&g, b->mid), cells += deep, pass += pass == 0;
    }
    for (size_t i = 0; i < (size_t)g.nx * g.nz; ++i)
        g.m[i] = g.m[i] == FILL_OPEN ? FILL_NOT : g.m[i];
    g_deep_any = 0;
    const int cut = pass == FLOOD_REACH && n != 0; /* stopped by the reach with cells still being made: in open water */
    for (int k = 0; k < FLOOD_SHELF; ++k, ++pass)
        shelf += fill_pass(&g, pass, 0);
    fill_runs(b, &g, own ? -1.0f : 1.0f);
    flood_note(b, &g);
    flood_pend(&g, cut, pond, own, b->mid);
    fill_free(&g);
    if (g_water_set.log)
        rt_log("[recomp] water: the %s at %.2f (drawn at %.1f %.1f %.1f) flooded %u cells of its pond and %u of its banks' shelves "
               "(%u quads), x %.0f..%.0f z %.0f..%.0f\n", pond ? "pond's sheet" : "additive layer", y, b->t[0], b->t[1], b->t[2], cells,
            shelf, b->n / 6, b->lo[0], b->hi[0], b->lo[2], b->hi[2]);
}

/* A pond's sheet that writes depth (own) is the pond's painted bed, and it needn't be level: the Rafeloux River's in Misareaux
 * Coast rises and falls 35 cm. Its water laid at the sheet's middle height (mid) left every hump of the bed standing out of it, a
 * dark hole in the river with a hard edge (by the rocks at I-6). It's laid at the bed's top instead (top: the highest of its corners
 * on the deep water's own floor, where the game has its ripples), POND_RISE over the middle at most. Only those corners: East
 * Sarutabaruta's river has its banks in the same sheet, half a yalm over its water, and by the sheet's box it stood that much too high */
#define POND_RISE 0.45f
static float pond_level(float top, float mid, int own)
{
    return own ? fmaxf(top, mid - POND_RISE) : mid; /* (y down) */
}

/* ... and one river's sheets have a top each, a hand apart: water of theirs that meets (boxes within a yalm and a half) is made
 * one level, the highest of them, none over POND_RISE above its own sheet's middle (a river going down in steps stays in steps) */
static void pond_join(void)
{
    for (int again = 1, pass = 0; again && pass < 8; ++pass)
    {
        again = 0;
        for (uint32_t i = 0; i < g_bake_wet_n; ++i)
            for (uint32_t j = 0; j < g_bake_wet_n; ++j)
            {
                WaterBake* b = &g_bake[g_bake_wet[i]];
                const WaterBake* o = &g_bake[g_bake_wet[j]];
                if (i == j || !b->n || !o->n || !b->own || !o->own || o->lo[0] > b->hi[0] + 1.5f || o->hi[0] < b->lo[0] - 1.5f ||
                    o->lo[2] > b->hi[2] + 1.5f || o->hi[2] < b->lo[2] - 1.5f)
                    continue;
                const float y = fmaxf(o->lo[1], b->mid - POND_RISE);
                if (b->lo[1] - y < 0.005f || b->lo[1] - o->lo[1] > 2.0f * POND_RISE) /* (or another water's, over a fall) */
                    continue;
                b->lo[1] = b->hi[1] = y, again = 1, g_bake_dirty = 1;
                for (uint32_t k = b->at; k < b->at + b->n; ++k)
                    g_bake_v[(size_t)k * BAKE_STRIDE + 1] = y - BAKE_LIFT;
            }
    }
}

/* After a pond's flood (b, at level y): the other sheets' water lying mostly in it at its level, taken before the flood reached
 * them, let go; the flood's is the pond's (two layers of water at one height drew each other's patches) */
static void bake_pond_over(const WaterBake* b, float y)
{
    for (uint32_t i = 0; i < g_bake_wet_n; ++i)
    {
        WaterBake* o = &g_bake[g_bake_wet[i]];
        if (o != b && o->n && !o->seed && fabsf((o->lo[1] + o->hi[1]) * 0.5f - y) < 0.1f && bake_flooded(o->lo, o->hi))
            o->n = 0;
    }
}


/* Once a frame, from water_ground_pass before the pool goes to the card: one flood that stopped in open water carried on
 * (flood_pend), every FLOOD_PUMP_EVERY frames. An entry of its own takes its cells (no mesh's: never found by bake_find), a
 * cell's box where the flood stopped; bake_flood lays its grid round that, takes the cells flooded before as water and goes
 * on from them another FLOOD_REACH out, by the same rule - and leaves its own places to carry on from, until the lake's banks
 * end it. Not past what g_flood has room to remember (a cell not remembered would be flooded again, water over water) */
static void flood_pump(void)
{
    static uint32_t frames;
    if ((++frames % FLOOD_PUMP_EVERY) != 0)
        return;
    deep_due();
    if (!g_flood_pend_n)
        return;
    if (g_bake_n >= BAKE_ENTRIES || g_flood_n + FLOOD_ROOM > FLOOD_SET / 4 * 3)
    {
        g_flood_pend_n = 0;
        return;
    }
    const FloodPend p = g_flood_pend[--g_flood_pend_n];
    WaterBake* b = &g_bake[g_bake_n];
    memset(b, 0, sizeof *b);
    b->at = g_bake_nv, b->seed = 2, b->gen = g_sea.gen, b->seen = g_scene.frame;
    b->lo[0] = p.x - 0.5f, b->lo[1] = p.y, b->lo[2] = p.z - 0.5f, b->hi[0] = p.x + 0.5f, b->hi[1] = p.y, b->hi[2] = p.z + 0.5f;
    b->own = p.own, b->mid = p.mid;
    bake_flood(b, p.y, p.pond, p.own);
    if (!b->n) /* nothing more there (another flood got to it first): the entry isn't taken */
        return;
    ++g_bake_n;
    if (p.pond)
        bake_pond_over(b, p.y);
    bake_wet(b);
    if (b->own)
        pond_join();
    g_bake_dirty = 1;
}

/* A flat chunk (dx by dz across) that is scraps lying apart, not a sheet: its triangles cover under a tenth of its box and are
 * small (under a quarter of a square yalm each, on average). Lufaise Meadows' lagoon has its fallen leaves as such chunks, 56
 * squares 0.4 yalms long over 19 by 14 (2% of it), just under the surface and so over its water floor: every leaf was a square
 * of VanaCore's water, lit by the moon and white with snow. That zone's own water sheets cover 40% of theirs and more */
static int bake_scraps(const GfxDraw* d, uint32_t prim, uint32_t count, uint32_t nverts, const float* W, float dx, float dz)
{
    float area = 0.0f;
    uint32_t n = 0;
    for (uint32_t k = 0; k < count; ++k)
    {
        float o[3][3], dy;
        int t;
        for (int c = 0; c < 3; ++c)
        {
            memset(o[c], 0, sizeof o[c]);
            bake_corner(d, bake_row(d, prim == GFX_TRIANGLELIST ? 3 * k + (uint32_t)c : k + (uint32_t)c), nverts, W, o[c], &t, &dy);
        }
        const float a = 0.5f * fabsf((o[1][0] - o[0][0]) * (o[2][2] - o[0][2]) - (o[2][0] - o[0][0]) * (o[1][2] - o[0][2]));
        if (a > 1e-4f) /* (a strip's joins have none) */
            area += a, ++n;
    }
    return area < 0.1f * dx * dz && area < 0.25f * (float)n;
}

/* A flat chunk (its highest point hi_y) taken whole by bake_build: a quarter of its corners over water floors - or, at the sea's
 * level in a zone with a sea, over no floor within reach (the sea's bed lies deeper than the collision is looked for, 12 yalms,
 * so the sea's chunks past the shallows have no floor under them at all) - and not most of those BAKE_ABOVE over the deep
 * water's own floor (over the water, not its surface: a boat's deck) */
static int bake_whole(const GfxDraw* d, uint32_t prim, uint32_t count, uint32_t nverts, const float* W, float hi_y, int small)
{
    uint32_t tally[3] = { 0, 0, 0 }, above = 0; /* corners with no floor, over water, over another floor; BAKE_ABOVE over the deep water's own */
    for (uint32_t k = 0; k < count; ++k)
        for (int c = 0; c < 3; ++c)
        {
            float o[3], dy;
            int t;
            const int r = bake_corner(d, bake_row(d, prim == GFX_TRIANGLELIST ? 3 * k + (uint32_t)c : k + (uint32_t)c), nverts, W, o, &t, &dy);
            ++tally[r], above += r == 1 && t == 9 && dy >= BAKE_ABOVE;
        }
    if (small) /* (at the sea's level or not: a small one has to have its water under it) */
        return 2 * tally[1] >= tally[0] + tally[1] + tally[2] && 2 * above <= tally[1];
    const int at_sea = sea_at(hi_y);
    return 4 * (tally[1] + (at_sea ? tally[0] : 0)) >= tally[0] + tally[1] + tally[2] && 2 * above <= tally[1];
}

/* a chunk's box is flat: rising no more than 3 in 100 across it (Valkurm's sea chunks rise a yalm in 40, their waves) */
static int bake_flat(const float lo[3], const float hi[3])
{
    return hi[1] - lo[1] <= fmaxf(0.3f, 0.03f * fmaxf(hi[0] - lo[0], hi[2] - lo[2]));
}

/* A chunk's box is a flat sheet's: 1 from 8 yalms across, 2 from 4 - a pond's own surface, see-through and not cut out (a leaf, a pad),
 * which bake_whole takes with half its corners over the water's floors. Giddeus' single ponds are 7 by 7, and were bare beside the pairs
 * of them that are laid as one sheet */
static int bake_sheet_size(const GfxDraw* d, const float lo[3], const float hi[3])
{
    const float across = fminf(hi[0] - lo[0], hi[2] - lo[2]);
    if (across < 4.0f || !bake_flat(lo, hi))
        return 0;
    if (across >= 8.0f)
        return 1;
    return d->pipe.blend && d->pipe.dst != 2 && !(d->fs.alpha_func && d->fs.alpha_func != 8) ? 2 : 0;
}
