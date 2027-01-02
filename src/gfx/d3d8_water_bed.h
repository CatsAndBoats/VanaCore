/* d3d8_water_bed.h: an include unit of d3d8_water.h (in its scope: WaterBake, g_bake, g_sea, g_wfloor, g_water_seas, SEA_*, sea_own,
 * bed_lies, bake_row, g_dev). A sea whose level is told (data\water_zones.json's "sea": d3d8_set_water_zone_seas), over a bed of the
 * ground's own squares. Lufaise Meadows' sea is see-through sheets (effect meshes under no water name, 450 to 1,250 yalms across)
 * at 33.23 off its south coast and 31.97 off its east, over a solid bed of 80-yalm squares at 36.00 in the river bed's picture. The
 * collision has the deep water's floor on the bed in one cove alone, so the squares there were taken for a pond's surface and
 * flooded, and the sheets, with too few of their corners over a floor, stayed the game's: one hard-edged square of VanaCore's water
 * on the sea's floor (issue 114). Its level can't be found as others' are: the game draws the sheets of the coast in view alone, so
 * from the east there was no telling the south's. With it told, VanaCore's plane takes the sheets' place from the first frame, and
 * the squares are its bed, with no water of their own.
 * The plane goes over the whole zone, and a zone can have low ground inland: Lufaise's marsh pools lie down to 35.8, two and
 * a half yalms under its sea. The game's sheets say where its sea is (g_bed.sea: the squares they have a triangle over), so the
 * plane is left out over low pieces of the ground they come nowhere near (g_bed.low, bed_cut).
 * The bed stops out at sea, 140 to 400 yalms from the shore, and seen through the water its end was a straight line: the water goes
 * to the open sea's look over its last two squares (g_bed.end, bed_fade) */
#pragma once

#define BED_SHEET 200.0f /* the sheet's least size each way */
#define BED_SIDE 256     /* g_bed.sea's squares each way */
#define BED_SHEETS 32
#define BED_PAST 1240.0f /* g_bed.sea and g_bed.bed: the zone's floors' box and this much more across */
#define BED_SQUARE 40.0f /* g_bed.bed's squares: the game's 80-yalm ones begin at 20 past a whole number of them */
#define BED_SQUARES 64
#define BED_FADE 200.0f  /* the vertex's depth over SEA_DEPTH for each 1 of g_bed.end: from 300 the bed is faded out (gfx_hlsl_water.h
                          * emit_water_bed), so it's gone at its end where the far sea's wide triangles don't have a corner there too */
#define BED_LOWS 128
#define BED_TALL 4.0f    /* low ground: a piece of it standing no more than this over the sea's level (a cliff's hides the plane itself) */
static struct
{
    uint8_t sea[BED_SIDE][BED_SIDE]; /* a sheet of the game's sea has a triangle over the square's middle */
    float at[2], step;               /* the first square's corner, and a square's size */
    uint32_t sheet[BED_SHEETS], sheets; /* the sheets drawn into it: their entries */
    float low[BED_LOWS][4];          /* the low ground's boxes (x0, z0, x1, z1) */
    float all[4];                    /* ... and the one round them all */
    uint32_t lows, looked;           /* how many, and the entries looked at for them (g_bake_n) */
    uint8_t bed[BED_SQUARES][BED_SQUARES];         /* the bed lies there */
    uint8_t end[BED_SQUARES + 1][BED_SQUARES + 1]; /* their corners: 2 with open sea and no bed at it, 1 a square from one */
    float bed_at[2];                 /* the first one's corner */
    int ends;                        /* end is to be worked out again */
} g_bed;

/* a triangle (x, z corners) into g_bed.sea */
static void bed_triangle(const float (*p)[2])
{
    const float ar = (p[1][0] - p[0][0]) * (p[2][1] - p[0][1]) - (p[1][1] - p[0][1]) * (p[2][0] - p[0][0]);
    if (fabsf(ar) < 1e-3f)
        return;
    int r[2][2];
    for (int a = 0; a < 2; ++a)
    {
        const float l = fminf(fminf(p[0][a], p[1][a]), p[2][a]), h = fmaxf(fmaxf(p[0][a], p[1][a]), p[2][a]);
        r[a][0] = (int)floorf(fmaxf((l - g_bed.at[a]) / g_bed.step, 0.0f));
        r[a][1] = (int)floorf(fminf((h - g_bed.at[a]) / g_bed.step, BED_SIDE - 1.0f));
    }
    for (int j = r[1][0]; j <= r[1][1]; ++j)
        for (int i = r[0][0]; i <= r[0][1]; ++i)
        {
            const float x = g_bed.at[0] + ((float)i + 0.5f) * g_bed.step, z = g_bed.at[1] + ((float)j + 0.5f) * g_bed.step;
            int in = 1;
            for (int e = 0; e < 3; ++e)
            {
                const float *a = p[e], *c = p[(e + 1) % 3];
                in &= ((c[0] - a[0]) * (z - a[1]) - (c[1] - a[1]) * (x - a[0])) * ar >= 0.0f;
            }
            g_bed.sea[j][i] |= (uint8_t)in;
        }
}

/* a sheet of the game's sea (b its entry) into g_bed.sea, once */
static void bed_sheet(const WaterBake* b, const GfxDraw* d, uint32_t prim, uint32_t count, uint32_t nverts, const float* W)
{
    const uint32_t at = (uint32_t)(b - g_bake);
    for (uint32_t i = 0; i < g_bed.sheets; ++i)
        if (g_bed.sheet[i] == at)
            return;
    if (g_bed.sheets == BED_SHEETS)
        return;
    g_bed.sheet[g_bed.sheets++] = at, g_bed.lows = g_bed.looked = 0, g_bed.ends = 1;
    const GfxElem* e = &d->vs.el[GFX_R_POSITION];
    for (uint32_t k = 0; k < count; ++k)
    {
        float p[3][2];
        int ok = 1;
        for (uint32_t c = 0; c < 3 && ok; ++c)
        {
            const int32_t row = bake_row(d, prim == GFX_TRIANGLELIST ? 3 * k + c : k + c);
            ok = row >= 0 && (uint32_t)row < nverts;
            float v[3] = { 0, 0, 0 };
            if (ok)
                memcpy(v, (const uint8_t*)d->cpu[e->stream] + (size_t)row * g_dev.cur.stride[e->stream] + d->u.offset[GFX_R_POSITION], 12);
            p[c][0] = v[0] * W[0] + v[1] * W[4] + v[2] * W[8] + W[12], p[c][1] = v[0] * W[2] + v[1] * W[6] + v[2] * W[10] + W[14];
        }
        if (ok)
            bed_triangle((const float(*)[2])p);
    }
}

/* the sea of the zone the player is in, its level told: as its floors are handed over, and as the zone or the list is set. Its bed is the
 * lowest of the water floors at the zone's rim */
static void bed_told(void)
{
    const int was = g_sea.bed;
    g_sea.bed = 0;
    for (unsigned i = 0; i < g_water_seas_n; ++i)
        if (g_water_seas[i].zone == g_water_zone_now && g_wfloor.zone == g_water_zone_now && g_wfloor.zlo[0] <= g_wfloor.zhi[0])
            g_sea.bed = 1, g_sea.y = g_water_seas[i].y;
    if (!g_sea.bed && !was)
        return;
    g_sea.n = g_sea.bed ? SEA_LEAST : 0, g_sea.said = 0, ++g_sea.gen;
    g_sea.has_under = g_sea.bed && g_wfloor.rim_n && g_wfloor.rim_y > g_sea.y + SEA_PLANES, g_sea.under = g_wfloor.rim_y;
    memset(&g_bed, 0, sizeof g_bed);
    const float mid[2] = { (g_wfloor.zhi[0] + g_wfloor.zlo[0]) * 0.5f, (g_wfloor.zhi[2] + g_wfloor.zlo[2]) * 0.5f };
    g_bed.step = (fmaxf(g_wfloor.zhi[0] - g_wfloor.zlo[0], g_wfloor.zhi[2] - g_wfloor.zlo[2]) + BED_PAST) / BED_SIDE;
    for (int a = 0; a < 2; ++a)
    {
        g_bed.at[a] = mid[a] - g_bed.step * BED_SIDE * 0.5f;
        g_bed.bed_at[a] = floorf((mid[a] - BED_SQUARE * BED_SQUARES * 0.5f) / BED_SQUARE) * BED_SQUARE + BED_SQUARE * 0.5f;
    }
}

/* From water_ground, each draw of a sheet of the ground's or an effect's (b its entry), see-through or writing depth (the east's lower
 * ones): 1 for a sheet of the game's sea VanaCore's plane is drawn in the place of, dropped */
static int bed_sea(const WaterBake* b, const GfxDraw* d, uint32_t prim, uint32_t count, uint32_t nverts, const float* W)
{
    const float *lo = b->lo, *hi = b->hi, y = hi[1];
    if (!g_sea.bed || y - lo[1] > 0.05f || hi[0] - lo[0] < BED_SHEET || hi[2] - lo[2] < BED_SHEET || y > g_sea.y + 0.5f || y < g_sea.y - SEA_PLANES)
        return 0;
    bed_sheet(b, d, prim, count, nverts, W);
    return sea_own(lo, hi);
}

/* a sheet of the game's sea has a square in the box (x0, z0, x1, z1), or it's off the zone's floors */
static int bed_wet(const float q[4])
{
    int r[4];
    for (int a = 0; a < 4; ++a)
    {
        r[a] = (int)floorf((q[a] - g_bed.at[a & 1]) / g_bed.step);
        if (r[a] < 0 || r[a] >= BED_SIDE)
            return 1;
    }
    for (int j = r[1]; j <= r[3]; ++j)
        for (int i = r[0]; i <= r[2]; ++i)
            if (g_bed.sea[j][i])
                return 1;
    return 0;
}

/* a square of the bed (its box) into g_bed.bed */
static void bed_square(const float q[4])
{
    for (int j = 0; j < BED_SQUARES; ++j)
        for (int i = 0; i < BED_SQUARES; ++i)
        {
            const float x = g_bed.bed_at[0] + ((float)i + 0.5f) * BED_SQUARE, z = g_bed.bed_at[1] + ((float)j + 0.5f) * BED_SQUARE;
            if (x > q[0] && x < q[2] && z > q[1] && z < q[3])
                g_bed.bed[j][i] = 1, g_bed.ends = 1;
        }
}

/* g_bed.end, from the squares the game's sea is over with no bed, and all past the zone's floors with none (one inside with neither is land) */
static void bed_ends(void)
{
    g_bed.ends = 0;
    memset(g_bed.end, 0, sizeof g_bed.end);
    for (int j = 0; j < BED_SQUARES; ++j)
        for (int i = 0; i < BED_SQUARES; ++i)
        {
            const float x = g_bed.bed_at[0] + (float)i * BED_SQUARE, z = g_bed.bed_at[1] + (float)j * BED_SQUARE;
            const float q[4] = { x, z, x + BED_SQUARE, z + BED_SQUARE };
            const int out = q[2] <= g_wfloor.zlo[0] || q[0] >= g_wfloor.zhi[0] || q[3] <= g_wfloor.zlo[2] || q[1] >= g_wfloor.zhi[2];
            if (!g_bed.bed[j][i] && (out || bed_wet(q)))
                g_bed.end[j][i] = g_bed.end[j][i + 1] = g_bed.end[j + 1][i] = g_bed.end[j + 1][i + 1] = 2;
        }
    for (int j = 0; j < BED_SQUARES; ++j) /* the corners of a square of the bed with one of those at it */
        for (int i = 0; i < BED_SQUARES; ++i)
        {
            uint8_t *a = &g_bed.end[j][i], *c = &g_bed.end[j + 1][i];
            if (g_bed.bed[j][i] && (a[0] == 2 || a[1] == 2 || c[0] == 2 || c[1] == 2))
                a[0] |= !a[0], a[1] |= !a[1], c[0] |= !c[0], c[1] |= !c[1];
        }
}

/* before the plane is laid (water_horizon_pass), from the pieces of the ground seen so far: the low ground inland, and the bed */
static void bed_look(void)
{
    if (!g_sea.bed)
        g_bed.lows = g_bed.looked = 0;
    for (; g_sea.bed && g_bed.looked < g_bake_n; ++g_bed.looked)
    {
        const WaterBake* b = &g_bake[g_bed.looked];
        const float q[4] = { b->lo[0], b->lo[2], b->hi[0], b->hi[2] }, rise = b->hi[1] - b->lo[1];
        if (!b->moved && rise < 1.5f && b->lo[1] >= g_sea.y + SEA_PLANES && q[2] - q[0] > 1.5f * BED_SQUARE && q[3] - q[1] > 1.5f * BED_SQUARE)
            bed_square(q);
        else if (g_bed.lows < BED_LOWS && !b->moved && rise >= 0.3f && b->hi[1] > g_sea.y && b->lo[1] >= g_sea.y - BED_TALL && !bed_wet(q))
        {
            for (int a = 0; a < 4; ++a)
                g_bed.all[a] = !g_bed.lows ? q[a] : a < 2 ? fminf(g_bed.all[a], q[a]) : fmaxf(g_bed.all[a], q[a]);
            memcpy(g_bed.low[g_bed.lows++], q, sizeof q);
        }
    }
    if (g_sea.bed && g_bed.ends)
        bed_ends();
}

/* the plane's vertices (x, y, z, the bed's depth): how far the bed is faded out at each */
static void bed_fade(float (*v)[4], int n)
{
    for (int k = 0; g_sea.bed && k < n; ++k)
    {
        /* (a triangle's first corner and its second are the one's before it, mostly: sea_cell) */
        const int was = k % 3 == 0 ? k - 3 : k % 3 == 1 ? k - 2 : -1;
        if (was >= 0 && v[k][0] == v[was][0] && v[k][2] == v[was][2])
        {
            v[k][3] = v[was][3];
            continue;
        }
        const float x = (v[k][0] - g_bed.bed_at[0]) / BED_SQUARE, z = (v[k][2] - g_bed.bed_at[1]) / BED_SQUARE;
        if (!(x >= 0.0f && z >= 0.0f && x < (float)BED_SQUARES && z < (float)BED_SQUARES))
            continue;
        const int i = (int)x, j = (int)z;
        const float fx = x - (float)i, fz = z - (float)j;
        const uint8_t *a = &g_bed.end[j][i], *c = &g_bed.end[j + 1][i];
        v[k][3] += BED_FADE * ((a[0] * (1.0f - fx) + a[1] * fx) * (1.0f - fz) + (c[0] * (1.0f - fx) + c[1] * fx) * fz);
    }
}

/* a square of the plane (its corner, its size): 1 in the low ground, 2 part of it is, 0 clear of it */
static int bed_cut(float x, float z, float s)
{
    int part = 0;
    if (x >= g_bed.all[2] || z >= g_bed.all[3] || x + s <= g_bed.all[0] || z + s <= g_bed.all[1])
        return 0;
    for (uint32_t i = 0; i < g_bed.lows; ++i)
    {
        const float* q = g_bed.low[i];
        if (x >= q[2] || z >= q[3] || x + s <= q[0] || z + s <= q[1])
            continue;
        if (x >= q[0] && z >= q[1] && x + s <= q[2] && z + s <= q[3])
            return 1;
        part = 2;
    }
    return part;
}
