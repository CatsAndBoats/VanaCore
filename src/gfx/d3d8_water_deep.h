/* d3d8_water_deep.h: an include unit of d3d8_water_fill.h (before bake_flood): a pond's deep middle made water.
 *
 * A flood takes the cells whose floor is the water's own within a yalm or so of the level (fill_wet): deeper, the floor may be
 * another water's, below a fall. Caedarva Mire's big pond has its bed (goz_ka_numa03 to 05) 3.5 yalms down through its middle, and
 * 4,000 cells of it were left bare, a dark hole with stair edges. What tells them apart is what would hold water: everything under
 * the level that joins on to the flood's water, whatever its floor, is gone over, and it's the pond's when banks at the level or over
 * it close it in. Under a fall's lip it never closes: the river runs on, and the land beside it lies under the level too */
#define DEEP_MOST 40000u  /* cells of one, at most */
#define DEEP_LAND 0.5f    /* a floor that isn't water's is under the level from this far down (a bank's top a hand under it isn't) */
#define DEEP_BARE 8u      /* this many cells beside it with no floor at all: a fall's bowl (its splash's layer is to take it, basin_fill,
                           * which lays the froth too), made only once the floods have been done for DEEP_WAIT of flood_pump's turns */
#define DEEP_WAIT 30u /* (times FLOOD_PUMP_EVERY) */
#define FILL_OPEN 251 /* a cell of one that doesn't close, or is left for a fall's layer */
enum { DEEP_SHUT, DEEP_NONE, DEEP_LOW, DEEP_WATER }; /* a bank, no floor, land under the level, the water's own floor under it */

static int deep_kind(const FillGrid* g, size_t i)
{
    int floors = 0, low = 0, wet = 0;
    fill_floor(g, (uint32_t)(i % g->nx), (uint32_t)(i / g->nx));
    for (size_t k = i * 5; k < i * 5 + 5; ++k)
    {
        const int water = g->pt[k] == 8 || g->pt[k] == 9;
        floors += g->pt[k] >= 0, wet += water && g->pd[k] >= -BAKE_LEVEL, low += g->pt[k] >= 0 && !water && g->pd[k] > DEEP_LAND;
    }
    return wet ? DEEP_WATER : low ? DEEP_LOW : floors ? DEEP_SHUT : DEEP_NONE;
}

/* the cells under the level from cell i on, into q (room for DEEP_MOST), marked FILL_OPEN: how many; *shut 0 when they don't close:
 * they reach the grid's rim, go on past DEEP_MOST, meet one that didn't, or are land for more than a quarter. *bare: the cells
 * beside them with no floor */
static uint32_t deep_grow(FillGrid* g, size_t i, uint32_t* q, int* shut, uint32_t* bare)
{
    uint32_t n = 1, low = 0;
    *shut = 1, *bare = 0;
    q[0] = (uint32_t)i, g->m[i] = FILL_OPEN;
    for (uint32_t at = 0; at < n && *shut; ++at)
    {
        const uint32_t c = q[at], ix = c % g->nx, iz = c / g->nx;
        if (ix <= 1 || iz <= 1 || ix + 2 >= g->nx || iz + 2 >= g->nz || n + 4 > DEEP_MOST)
            return *shut = 0, n;
        const uint32_t j4[4] = { c - 1, c + 1, c - g->nx, c + g->nx };
        for (int k = 0; k < 4; ++k)
        {
            const uint8_t m = g->m[j4[k]];
            if (m != 0 && m != FILL_NOT && m != FILL_SEED)
                continue;
            const int kind = deep_kind(g, j4[k]);
            *bare += kind == DEEP_NONE, low += kind == DEEP_LOW;
            if (kind >= DEEP_LOW)
                g->m[j4[k]] = FILL_OPEN, q[n++] = j4[k];
        }
    }
    *shut = 4 * low <= n;
    return n;
}

/* After a flood's passes: the deep parts that join on to its water (or another flood's at the level) made water where they close.
 * How many cells */
static uint32_t deep_fill(FillGrid* g, float mid)
{
    uint32_t* q = (uint32_t*)malloc(DEEP_MOST * sizeof(uint32_t));
    uint32_t made = 0;
    for (size_t i = g->nx; q && i < (size_t)g->nx * (g->nz - 1); ++i)
    {
        if (g->m[i] != 0 && g->m[i] != FILL_NOT)
            continue;
        const size_t j4[4] = { i - 1, i + 1, i - g->nx, i + g->nx };
        int next = 0, open = 0;
        for (int k = 0; k < 4; ++k)
        {
            const uint8_t m = g->m[j4[k]];
            next |= (m >= 1 && m < FILL_OPEN) || m == FILL_TAKEN, open |= m == FILL_OPEN;
        }
        if (!next || deep_kind(g, i) != DEEP_WATER)
            continue;
        if (open) /* beside one that doesn't close: part of it */
        {
            g->m[i] = FILL_OPEN;
            continue;
        }
        int shut;
        uint32_t bare;
        const uint32_t n = deep_grow(g, i, q, &shut, &bare);
        const float x = g->x0 + (float)(i % g->nx) + 0.5f, z = g->z0 + (float)(i / g->nx) + 0.5f;
        const int wait = shut && bare >= DEEP_BARE && !g_deep_any;
        if (g_water_set.log && n > 16)
            rt_log("[recomp] water: %u cells under the level %.2f from %.0f %.0f: %s (%u with no floor beside them)\n", n, g->y, x, z,
                wait ? "left for a fall's layer" : shut ? "the pond's deep part, made water" : "not closed in, another water's", bare);
        if (wait && g_deep_wait_n < DEEP_WAITS)
            g_deep_wait[g_deep_wait_n++] = (FloodPend){ x, z, g->y, mid, (uint8_t)(g->pond != 0), (uint8_t)(g->own != 0) };
        for (uint32_t k = 0; shut && !wait && k < n; ++k)
        {
            g->m[q[k]] = 2, g->dp[q[k]] = BAKE_DEEP;
            fill_box(g->box, q[k] % g->nx, q[k] / g->nx);
        }
        made += shut && !wait ? n : 0;
    }
    free(q);
    return made;
}

/* one left for a fall's layer whose turn has come (none has taken it: its cells would be TAKEN), back among the floods to carry on */
static void deep_due(void)
{
    if (g_flood_pend_n)
        g_deep_waited = 0;
    else if (g_deep_wait_n && ++g_deep_waited > DEEP_WAIT)
        g_flood_pend[g_flood_pend_n++] = g_deep_wait[--g_deep_wait_n], g_deep_any = 1;
}

/* A deep lake's sheet, whose every corner stands yalms over the bed: bake_whole takes such a one for a boat's deck over the water
 * (BAKE_ABOVE). East Sarutabaruta's western lake is that, its surface at 2.80 and its bed at 8.50, and stayed the game's, near black. A
 * lake's sheet is see-through, over the water's own floor for the most part, and its banks close in what lies under it: 1 */
#define LAKE_LEAST 16.0f /* yalms across */
#define LAKE_REACH 192u /* cells round the sheet its banks are looked for in, less round a wide one (FILL_MOST): that lake has an arm
                         * 160 yalms long, and with 96 it was no lake's when its own sheet was the first looked at */
#define LAKE_REACH_LEAST 48u
static int deep_lake(const GfxDraw* d, const float lo[3], const float hi[3])
{
    const float dx = hi[0] - lo[0], dz = hi[2] - lo[2];
    WaterBake b = { 0 };
    FillGrid g;
    if (!d->pipe.blend || d->pipe.dst == 2 || (d->fs.alpha_func && d->fs.alpha_func != 8) || dx < LAKE_LEAST || dz < LAKE_LEAST ||
        hi[1] - lo[1] > 0.1f || sea_at(hi[1]) || bake_flooded(lo, hi))
        return 0;
    memcpy(b.lo, lo, sizeof b.lo), memcpy(b.hi, hi, sizeof b.hi);
    uint32_t reach = LAKE_REACH;
    while (!fill_grid(&b, hi[1], reach, &g))
        if ((reach -= 16) < LAKE_REACH_LEAST)
            return 0;
    g.pond = g.flood = 1;
    size_t from = 0;
    int over = 0;
    for (int k = 0; k < 25; ++k)
    {
        const uint32_t ix = reach + (uint32_t)(dx * (0.1f + 0.2f * (float)(k % 5))), iz = reach + (uint32_t)(dz * (0.1f + 0.2f * (float)(k / 5)));
        const size_t i = (size_t)iz * g.nx + ix;
        if (deep_kind(&g, i) == DEEP_WATER)
            from = i, ++over;
    }
    uint32_t* q = over > 12 ? (uint32_t*)malloc(DEEP_MOST * sizeof(uint32_t)) : NULL;
    int shut = 0;
    uint32_t bare = 0;
    const uint32_t n = q ? deep_grow(&g, from, q, &shut, &bare) : 0;
    free(q), fill_free(&g);
    if (g_water_set.log && n)
        rt_log("[recomp] water: a sheet high over deep water's floor, x %.0f..%.0f z %.0f..%.0f at %.2f: %u cells under it, %s\n", lo[0], hi[0],
            lo[2], hi[2], hi[1], n, shut ? "closed in, a lake's" : "not closed in");
    return shut;
}
