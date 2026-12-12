/* VanaCore's Living Sand (sand.h): the zone's sand ground drawn again over the game's, alive.
 *
 * Where: the zone's collision has a kind of ground on each triangle, the one the game's footsteps sound for, and "sand" is one
 * of them (terrain 3) - the Altepa deserts, Cape Teriggan, the Valley of Sorrows, Rabao, the beaches, the caves' sand floors,
 * found the same way in every zone, nothing listed by hand. It lies on the drawn ground to about a hundredth of a yalm. Laid
 * out once a zone (sand_set_floors): the sand triangles in the world, their corners welded so each has a smooth normal (the
 * game's lighting's), how near the zone's water it lies (the shore's wet band: the collision's shallow and deep water, 8 and 9,
 * mark the bed, and sand beside it is the shore), and how sharp a dune's crest it's on (two sand triangles folding over each
 * other's edge). Sorted into SD_BUCKET squares by their middles (each square drawn with a margin of the zone's largest
 * triangle's reach), kept on the GPU at 20 bytes a corner: East Altepa's half a million triangles of sand in some 30 MB.
 *
 * How: each frame, after the world's drawn, the sand's triangles round the camera are drawn again over a copy of the scene's
 * colour (gfx_scene_snapshot), depth-tested by hand against a copy of its depth (what stands in front hides it, a hole in the
 * drawn ground under the collision shows nothing), and the pixel function (gfx_hlsl_sand.h, GfxFsKey.sand 1) relights the game's
 * own sand: its colour, its shade and its light kept, the light changed only by the new surface - wind ripples (a baked tile,
 * gentle on the windward side and steep on the lee, turned to the zone's wind and wandering across the dunes), carved by
 * parallax with their own shadow at a low sun; the footprints (sand_prints.h); the grains' glints; the shore's and the rain's
 * wet sand; the sand blowing along the ground. Then the grains in the air (sand_air.h): kicked up at each step, blown off the
 * crests. And at the frame's end, the heat's shimmer over the far sand (sand_late). Both back ends: the pass is fixed-function
 * draws with VanaCore's own pixel functions, as the rain's is. */
#include "sand.h"

#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "runtime.h"

#define FMT_A8R8G8B8 21u

#define SD_BUCKET 16.0f     /* yalms a side of the squares they're sorted into */
#define SD_MOST 1200000u    /* a zone with more sand triangles than this has none of it done */
#define SD_TIME_WRAP 2560.0f  /* the animation's time wraps here (seconds): 256 cells of noise at a tenth of a cell a second */
#define SD_STREAK_WRAP 1280.0f /* ... and the streaks' way down the wind here: 256 cells at a fifth */
#define SD_REACH 160.0f     /* yalms round the camera the sand's surface is drawn (and no further than the fog's end) */
#define SD_WELD 50.0f       /* corners within a fiftieth of a yalm are one */
#define SD_WET_REACH 4.5f   /* yalms from the water's edge the shore's wet band reaches */
#define SD_RIPPLE_N 512     /* the ripples' tile: texels a side, SD_RIPPLE_WAVES ripples across */
#define SD_RIPPLE_WAVES 16
#define SD_RIPPLE_LEVELS 10

typedef struct SandVert
{
    float x, y, z;   /* the world as the game draws it (y down): the position, and t1 for the pixel function */
    uint32_t nw;     /* t0, a D3DCOLOR: the smooth normal (y down, facing up) as 0.5 + n / 2 in red, green, blue; the shore's wetness in alpha */
    uint32_t crest;  /* t2: how sharp a crest it's on, in red (0 to 255) */
} SandVert;

typedef struct SandBucket
{
    int32_t bx, bz;    /* the square: its corner over SD_BUCKET */
    uint32_t first, n; /* its triangles, from v[3 * first] */
} SandBucket;

/* a crest's piece: its two ends in the world, how sharp it is; the drift (sand_air.h) streams off them */
typedef struct SandCrest
{
    float a[3], b[3];
    float sharp;
} SandCrest;

static struct
{
    SandSettings set;
    int zone;
    SandVert* v;
    uint32_t ntris;
    SandBucket* bk;
    uint32_t nbk;
    float pad; /* the largest triangle's reach from its middle (yalms): the buckets' margin */
    float ring[4]; /* where the storm's wall stands (sand_air.h): round the zone's sand, outside it - its middle (x, the sand's
                    * mean height, z; y down) and the ring's radius, 0 with no sand */
    GfxBuf* vb;
    uint32_t bytes;
    SandCrest* crest;
    uint32_t ncrest;
    float prevail; /* the zone's prevailing wind (radians): the ripples lie across it */
    GfxTex* ripple;
    int ripple_failed;
    float chars[256][4];
    unsigned nchars;
    double clock; /* seconds, the pass's own */
    float time, streak, storm_t; /* the animation's phases (surface_pass says each) */
    uint64_t last_ns;
    float dt;
    float cam[3]; /* the camera in the world (y down) */
    float wind_dir, wind; /* this frame's (SandEnv's, or the zone's breeze) */
    int weather;          /* ... and the weather (0x057's id, -1 not known) */
    float indoors;
    float creep, morph;   /* how far the ripples have crept downwind (the tile's widths, wrapped) and their warp moved on */
    int unlaid;           /* 1: the zone's floors came while the sand was off, or it was let go as the sand went off: none of it is
                           * laid out, and the floors are wanted again once it's on (sand_floors_wanted) */
} g;

static float clampf(float x, float lo, float hi) { return x < lo ? lo : x > hi ? hi : x; }
static float sq(float x) { return x * x; }
static int ifloor(float v) { return (int)floorf(v); }
static float saturatef(float x) { return clampf(x, 0.0f, 1.0f); }

/* (defined below, used by the parts included next) */
static float rp_hash(int x, int y);
static uint32_t bucket_lower(int bx, int bz);
static int view_invert(const float* v, float cam[3], float rinv[9]);
static void depth_values(GfxDraw* d, const GfxScene* s, uint32_t w, uint32_t h, float* m);
static float lum(const float* c);
static void mat_mul(float* o, const float* a, const float* b);

/* A floor's terrain (the game's footsteps' codes, grass.h) that is sand: sand itself (3), and in Rabao (zone 247) grass (2) -
 * the town's ground is one bare sand to the eye with a few green patches painted on it, and the game's collision calls whole
 * squares of it grass: the sand stopped along straight edges through it. The surface's pixel function leaves what is green
 * there alone (gfx_hlsl_sand.h, veg). */
static int sand_terrain(int zone, unsigned char terrain) { return terrain == 3 || (terrain == 2 && zone == 247); }

#include "sand_prints.h" /* the footprints: their map, who walks, the feet (needs g) */
#include "sand_twister.h" /* the storms' whirlwinds, their funnels drawn again (needs g) */
#include "sand_air.h"    /* the grains in the air and the heat's shimmer (needs g, the prints and the twisters) */

/* ---- the sand's triangles, laid out once a zone ---- */

/* a triangle with its corners' values: position (3), normal (3), wetness, crest */
#define SD_TF 24
typedef struct TriList
{
    float* t; /* SD_TF floats a triangle */
    size_t n, cap;
    int over;
} TriList;

static void tl_add(TriList* l, const float* t)
{
    if (l->n >= SD_MOST)
    {
        l->over = 1;
        return;
    }
    if (l->n == l->cap)
    {
        const size_t cap = l->cap ? l->cap * 2 : 8192;
        float* p = (float*)realloc(l->t, cap * SD_TF * sizeof(float));
        if (!p)
        {
            l->over = 2; /* (no memory, not too many: floors_lay says which) */
            return;
        }
        l->t = p, l->cap = cap;
    }
    memcpy(&l->t[l->n++ * SD_TF], t, SD_TF * sizeof(float));
}

static void place(const float* m, const float* p, float o[3])
{
    for (int j = 0; j < 3; ++j)
        o[j] = p[0] * m[j] + p[1] * m[3 + j] + p[2] * m[6 + j] + m[9 + j];
}

static int floors_ok(const GrassFloors* f)
{
    int ok = f->npairs && f->nmesh && f->ntris && f->tris && f->terrain && f->mesh_first && f->matrices && f->pairs &&
        f->mesh_first[f->nmesh] <= f->ntris;
    for (uint32_t m = 0; ok && m < f->nmesh; ++m)
        ok = f->mesh_first[m] <= f->mesh_first[m + 1];
    for (uint32_t k = 0; ok && k < f->npairs; ++k)
        ok = f->pairs[2 * k] < f->nmatrices && f->pairs[2 * k + 1] < f->nmesh;
    return ok;
}

/* The zone's sand as welded corners: positions, and three corner numbers a triangle */
typedef struct Mesh
{
    float* p;      /* 3 a corner */
    uint32_t np, capp;
    uint32_t* tri; /* 3 a triangle */
    uint32_t nt, capt;
    uint32_t* hash; /* corner + 1, 0 empty; open addressing */
    uint32_t hsize;
    int over;
} Mesh;

static uint32_t weld_key(const float* q)
{
    const int32_t x = (int32_t)lroundf(q[0] * SD_WELD), y = (int32_t)lroundf(q[1] * SD_WELD), z = (int32_t)lroundf(q[2] * SD_WELD);
    uint32_t h = (uint32_t)x * 73856093u ^ (uint32_t)y * 19349663u ^ (uint32_t)z * 83492791u;
    return h * 2654435761u;
}

static int same_corner(const float* a, const float* b)
{
    return lroundf(a[0] * SD_WELD) == lroundf(b[0] * SD_WELD) && lroundf(a[1] * SD_WELD) == lroundf(b[1] * SD_WELD) &&
        lroundf(a[2] * SD_WELD) == lroundf(b[2] * SD_WELD);
}

static uint32_t mesh_corner(Mesh* m, const float* q)
{
    uint32_t i = weld_key(q) & (m->hsize - 1);
    for (;;)
    {
        const uint32_t c = m->hash[i];
        if (!c)
            break;
        if (same_corner(&m->p[(c - 1) * 3], q))
            return c - 1;
        i = (i + 1) & (m->hsize - 1);
    }
    if (m->np == m->capp)
    {
        m->over = 1;
        return 0;
    }
    memcpy(&m->p[m->np * 3], q, 12);
    m->hash[i] = ++m->np;
    return m->np - 1;
}

/* the zone's sand triangles in the world (steeper than 60 degrees left out, as the collision's sides), welded */
static int mesh_collect(const GrassFloors* f, Mesh* m)
{
    uint32_t n = 0;
    for (uint32_t k = 0; k < f->npairs; ++k)
    {
        const uint32_t mesh = f->pairs[2 * k + 1];
        for (uint32_t t = f->mesh_first[mesh]; t < f->mesh_first[mesh + 1]; ++t)
            n += sand_terrain(f->zone, f->terrain[t]);
    }
    if (!n)
        return 0;
    if (n > SD_MOST) /* (left out whole: the first so many, in the meshes' order, would end the sand along a mesh's edge) */
    {
        m->over = 1;
        return 0;
    }
    m->capt = n, m->capp = 3 * n;
    for (m->hsize = 1024; m->hsize < 2 * m->capp; m->hsize <<= 1)
        ;
    m->p = (float*)malloc((size_t)m->capp * 12), m->tri = (uint32_t*)malloc((size_t)m->capt * 12);
    m->hash = (uint32_t*)calloc(m->hsize, 4);
    if (!m->p || !m->tri || !m->hash)
        return 0;
    for (uint32_t k = 0; k < f->npairs && !m->over; ++k)
    {
        const uint32_t mesh = f->pairs[2 * k + 1];
        const float* mx = &f->matrices[f->pairs[2 * k] * 12];
        for (uint32_t t = f->mesh_first[mesh]; t < f->mesh_first[mesh + 1] && m->nt < m->capt; ++t)
        {
            if (!sand_terrain(f->zone, f->terrain[t]))
                continue;
            float p[3][3];
            for (int c = 0; c < 3; ++c)
                place(mx, &f->tris[t * 9 + c * 3], p[c]);
            const float ax = p[1][0] - p[0][0], ay = p[1][1] - p[0][1], az = p[1][2] - p[0][2];
            const float bx = p[2][0] - p[0][0], by = p[2][1] - p[0][1], bz = p[2][2] - p[0][2];
            const float nx = ay * bz - az * by, ny = az * bx - ax * bz, nz = ax * by - ay * bx;
            if (4.0f * ny * ny < nx * nx + ny * ny + nz * nz || nx * nx + ny * ny + nz * nz < 1e-10f)
                continue;
            for (int c = 0; c < 3; ++c)
                m->tri[m->nt * 3 + c] = mesh_corner(m, p[c]);
            ++m->nt;
        }
    }
    return !m->over && m->nt;
}

/* a triangle's normal, facing up (the world's up is -y), and its area twice over */
static float face_normal(const Mesh* m, uint32_t t, float n[3])
{
    const float* a = &m->p[m->tri[t * 3] * 3];
    const float* b = &m->p[m->tri[t * 3 + 1] * 3];
    const float* c = &m->p[m->tri[t * 3 + 2] * 3];
    const float ux = b[0] - a[0], uy = b[1] - a[1], uz = b[2] - a[2], vx = c[0] - a[0], vy = c[1] - a[1], vz = c[2] - a[2];
    n[0] = uy * vz - uz * vy, n[1] = uz * vx - ux * vz, n[2] = ux * vy - uy * vx;
    const float l = sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
    if (l < 1e-12f)
        return 0.0f;
    const float s = (n[1] > 0.0f ? -1.0f : 1.0f) / l;
    n[0] *= s, n[1] *= s, n[2] *= s;
    return l;
}

/* each corner's normal: its triangles' by their area */
static float* mesh_normals(const Mesh* m)
{
    float* n = (float*)calloc((size_t)m->np * 3, sizeof(float));
    if (!n)
        return NULL;
    for (uint32_t t = 0; t < m->nt; ++t)
    {
        float f[3];
        const float a = face_normal(m, t, f);
        for (int c = 0; c < 3; ++c)
            for (int k = 0; k < 3; ++k)
                n[m->tri[t * 3 + c] * 3 + k] += f[k] * a;
    }
    for (uint32_t i = 0; i < m->np; ++i)
    {
        float* q = &n[i * 3];
        const float l = sqrtf(q[0] * q[0] + q[1] * q[1] + q[2] * q[2]);
        if (l > 1e-12f)
            q[0] /= l, q[1] /= l, q[2] /= l;
        else
            q[0] = 0.0f, q[1] = -1.0f, q[2] = 0.0f;
    }
    return n;
}

/* The crests: each edge two sand triangles share where the ground folds over it (convex, more than SD_CREST_LO degrees), its
 * sharpness on its two corners (the most of their edges') and, from SD_CREST_KEEP up, kept as a piece for the drift */
#define SD_CREST_LO 6.0f
#define SD_CREST_HI 28.0f
#define SD_CREST_KEEP 0.35f
#define SD_CRESTS_MOST 60000u

typedef struct EdgeSlot
{
    uint32_t a, b, t; /* corners (a < b), the first triangle; t + 1, 0 empty */
    uint32_t n;       /* the sand triangles that have it: 1 an edge of the sand ground */
} EdgeSlot;

static void crest_edge(const Mesh* m, uint32_t t1, uint32_t t2, uint32_t a, uint32_t b, float* crest)
{
    float n1[3], n2[3];
    if (face_normal(m, t1, n1) <= 0.0f || face_normal(m, t2, n2) <= 0.0f)
        return;
    float c1[3] = { 0 }, c2[3] = { 0 };
    for (int c = 0; c < 3; ++c)
        for (int k = 0; k < 3; ++k)
            c1[k] += m->p[m->tri[t1 * 3 + c] * 3 + k] / 3.0f, c2[k] += m->p[m->tri[t2 * 3 + c] * 3 + k] / 3.0f;
    const float conv = (n2[0] - n1[0]) * (c2[0] - c1[0]) + (n2[1] - n1[1]) * (c2[1] - c1[1]) + (n2[2] - n1[2]) * (c2[2] - c1[2]);
    if (conv <= 0.0f)
        return; /* a hollow, not a crest */
    const float ang = acosf(clampf(n1[0] * n2[0] + n1[1] * n2[1] + n1[2] * n2[2], -1.0f, 1.0f)) * 57.29578f;
    const float sharp = saturatef((ang - SD_CREST_LO) / (SD_CREST_HI - SD_CREST_LO));
    if (sharp <= 0.0f)
        return;
    crest[a] = crest[a] > sharp ? crest[a] : sharp, crest[b] = crest[b] > sharp ? crest[b] : sharp;
    if (sharp >= SD_CREST_KEEP && g.ncrest < SD_CRESTS_MOST && g.crest)
    {
        SandCrest* c = &g.crest[g.ncrest++];
        memcpy(c->a, &m->p[a * 3], 12), memcpy(c->b, &m->p[b * 3], 12);
        c->sharp = sharp;
    }
}

/* How far inside the sand ground each corner is, carried in the crest's value (its whole part: 0 on the ground's edge, where an
 * edge has one sand triangle, 1 a corner in, 2 further; its fraction the crest): the pass fades out across the last of the sand,
 * where the game's sand texture often goes on over ground the collision calls something else, so no line shows where it stops */
static void edge_inner(const Mesh* m, const EdgeSlot* e, uint32_t size, float* crest)
{
    uint8_t* lvl = (uint8_t*)malloc(m->np);
    if (!lvl)
        return;
    memset(lvl, 2, m->np);
    for (uint32_t i = 0; i < size; ++i)
        if (e[i].t && e[i].n == 1)
            lvl[e[i].a] = lvl[e[i].b] = 0;
    for (uint32_t t = 0; t < m->nt; ++t)
    {
        const uint32_t* c = &m->tri[t * 3];
        if (!lvl[c[0]] || !lvl[c[1]] || !lvl[c[2]])
            for (int k = 0; k < 3; ++k)
                lvl[c[k]] = lvl[c[k]] > 1 ? 1 : lvl[c[k]];
    }
    for (uint32_t i = 0; i < m->np; ++i)
        crest[i] = (float)lvl[i] + 0.99f * saturatef(crest[i]);
    free(lvl);
}

static float* mesh_crests(const Mesh* m)
{
    float* crest = (float*)calloc(m->np, sizeof(float));
    uint32_t size = 1024;
    while (size < 4 * m->nt)
        size <<= 1;
    EdgeSlot* e = (EdgeSlot*)calloc(size, sizeof(EdgeSlot));
    g.crest = (SandCrest*)malloc(SD_CRESTS_MOST * sizeof(SandCrest));
    g.ncrest = 0;
    if (!crest || !e)
    {
        free(e);
        return crest;
    }
    for (uint32_t t = 0; t < m->nt; ++t)
        for (int k = 0; k < 3; ++k)
        {
            uint32_t a = m->tri[t * 3 + k], b = m->tri[t * 3 + (k + 1) % 3];
            if (a == b)
                continue;
            if (a > b)
            {
                const uint32_t s = a;
                a = b, b = s;
            }
            uint32_t i = (a * 2654435761u ^ b * 40503u) & (size - 1);
            while (e[i].t && !(e[i].a == a && e[i].b == b))
                i = (i + 1) & (size - 1);
            if (!e[i].t)
                e[i] = (EdgeSlot){ a, b, t + 1, 1 };
            else
                ++e[i].n, crest_edge(m, e[i].t - 1, t, a, b, crest);
        }
    edge_inner(m, e, size, crest);
    free(e);
    return crest;
}

/* The shore: how near each corner is to the edge of the zone's water (its bed's triangles, terrain 8 and 9: points along their
 * sides a yalm apart, in a grid of SD_WET_REACH squares), within 2 yalms of its height */
#define SD_WPTS_MOST 600000u
typedef struct WaterPts
{
    float* p;
    uint32_t n;
    uint32_t* cell_first; /* the grid's cells, sorted */
    int32_t* cell_key;
    uint32_t ncell;
} WaterPts;

static void water_add(WaterPts* w, const float* a)
{
    if (w->n < SD_WPTS_MOST)
        memcpy(&w->p[w->n++ * 3], a, 12);
}

static void water_collect(const GrassFloors* f, WaterPts* w)
{
    w->p = (float*)malloc(SD_WPTS_MOST * 12);
    if (!w->p)
        return;
    for (uint32_t k = 0; k < f->npairs; ++k)
    {
        const uint32_t mesh = f->pairs[2 * k + 1];
        const float* mx = &f->matrices[f->pairs[2 * k] * 12];
        for (uint32_t t = f->mesh_first[mesh]; t < f->mesh_first[mesh + 1]; ++t)
        {
            if (f->terrain[t] != 8 && f->terrain[t] != 9)
                continue;
            float p[3][3];
            for (int c = 0; c < 3; ++c)
                place(mx, &f->tris[t * 9 + c * 3], p[c]);
            for (int e = 0; e < 3; ++e)
            {
                const float* a = p[e];
                const float* b = p[(e + 1) % 3];
                const float len = sqrtf(sq(b[0] - a[0]) + sq(b[2] - a[2]));
                const int steps = (int)clampf(len, 1.0f, 64.0f);
                for (int s = 0; s < steps; ++s)
                {
                    const float u = (float)s / (float)steps;
                    const float q[3] = { a[0] + (b[0] - a[0]) * u, a[1] + (b[1] - a[1]) * u, a[2] + (b[2] - a[2]) * u };
                    water_add(w, q);
                }
            }
        }
    }
}

static int32_t wcell(float x, float z) { return (int32_t)((uint32_t)(ifloor(x / SD_WET_REACH) & 0xFFFF) << 16 | (uint32_t)(ifloor(z / SD_WET_REACH) & 0xFFFF)); }

static int water_order_cmp(const void* a, const void* b)
{
    const int64_t* p = (const int64_t*)a;
    const int64_t* q = (const int64_t*)b;
    return *p < *q ? -1 : *p > *q ? 1 : 0;
}

/* the points sorted by their cell, and the cells' table */
static void water_grid(WaterPts* w)
{
    if (!w->n)
        return;
    int64_t* key = (int64_t*)malloc((size_t)w->n * 8);
    float* p = (float*)malloc((size_t)w->n * 12);
    w->cell_first = (uint32_t*)malloc(((size_t)w->n + 1) * 4), w->cell_key = (int32_t*)malloc((size_t)w->n * 4);
    if (!key || !p || !w->cell_first || !w->cell_key)
    {
        free(key), free(p);
        w->n = 0;
        return;
    }
    for (uint32_t i = 0; i < w->n; ++i)
        key[i] = (int64_t)wcell(w->p[i * 3], w->p[i * 3 + 2]) * INT64_C(4294967296) + i;
    qsort(key, w->n, 8, water_order_cmp);
    w->ncell = 0;
    for (uint32_t i = 0; i < w->n; ++i)
    {
        const float* point = &w->p[(uint32_t)key[i] * 3];
        const int32_t c = wcell(point[0], point[2]);
        memcpy(&p[i * 3], point, 12);
        if (!w->ncell || w->cell_key[w->ncell - 1] != c)
            w->cell_key[w->ncell] = c, w->cell_first[w->ncell++] = i;
    }
    w->cell_first[w->ncell] = w->n;
    free(w->p), free(key);
    w->p = p;
}

static float water_near(const WaterPts* w, const float* q)
{
    float best = SD_WET_REACH * SD_WET_REACH;
    const int cx = ifloor(q[0] / SD_WET_REACH), cz = ifloor(q[2] / SD_WET_REACH);
    for (int dz = -1; dz <= 1; ++dz)
        for (int dx = -1; dx <= 1; ++dx)
        {
            const int32_t c = wcell((float)(cx + dx) * SD_WET_REACH + 0.5f, (float)(cz + dz) * SD_WET_REACH + 0.5f);
            uint32_t lo = 0, hi = w->ncell;
            while (lo < hi)
            {
                const uint32_t mid = (lo + hi) / 2;
                if (w->cell_key[mid] < c)
                    lo = mid + 1;
                else
                    hi = mid;
            }
            if (lo >= w->ncell || w->cell_key[lo] != c)
                continue;
            for (uint32_t i = w->cell_first[lo]; i < w->cell_first[lo + 1]; ++i)
            {
                const float* p = &w->p[i * 3];
                const float d2 = sq(p[0] - q[0]) + sq(p[2] - q[2]);
                if (d2 < best && fabsf(p[1] - q[1]) < 2.0f)
                    best = d2;
            }
        }
    const float t = 1.0f - sqrtf(best) / SD_WET_REACH;
    return t <= 0.0f ? 0.0f : t * sqrtf(t);
}

static float* mesh_wet(const GrassFloors* f, const Mesh* m)
{
    float* wet = (float*)calloc(m->np, sizeof(float));
    WaterPts w = { 0 };
    water_collect(f, &w);
    water_grid(&w);
    for (uint32_t i = 0; wet && w.n && i < m->np; ++i)
        wet[i] = water_near(&w, &m->p[i * 3]);
    free(w.p), free(w.cell_first), free(w.cell_key);
    return wet;
}

typedef struct SKey
{
    int32_t bx, bz;
    uint32_t i;
} SKey;

static int key_cmp(const void* a, const void* b)
{
    const SKey* p = (const SKey*)a;
    const SKey* q = (const SKey*)b;
    if (p->bz != q->bz)
        return p->bz < q->bz ? -1 : 1;
    return p->bx < q->bx ? -1 : p->bx > q->bx ? 1 : 0;
}

/* four values (0 to 1) as a D3DCOLOR: red, green, blue, alpha */
static uint32_t unorm4(float r, float gr, float b, float a)
{
    return (uint32_t)(saturatef(a) * 255.0f + 0.5f) << 24 | (uint32_t)(saturatef(r) * 255.0f + 0.5f) << 16 |
        (uint32_t)(saturatef(gr) * 255.0f + 0.5f) << 8 | (uint32_t)(saturatef(b) * 255.0f + 0.5f);
}

static int pack(const TriList* l)
{
    g.pad = 0.0f;
    SKey* keys = (SKey*)malloc(l->n * sizeof(SKey));
    g.v = (SandVert*)malloc(l->n * 3 * sizeof(SandVert));
    if (!keys || !g.v)
    {
        free(keys);
        return 0;
    }
    for (size_t i = 0; i < l->n; ++i)
    {
        const float* t = &l->t[i * SD_TF];
        keys[i].bx = ifloor((t[0] + t[8] + t[16]) / 3.0f / SD_BUCKET);
        keys[i].bz = ifloor((t[2] + t[10] + t[18]) / 3.0f / SD_BUCKET);
        keys[i].i = (uint32_t)i;
    }
    qsort(keys, l->n, sizeof(SKey), key_cmp);
    uint32_t nbk = 0; /* (the buckets counted: a few hundred, of as many triangles as a million) */
    for (size_t i = 0; i < l->n; ++i)
        nbk += !i || keys[i].bx != keys[i - 1].bx || keys[i].bz != keys[i - 1].bz;
    g.bk = (SandBucket*)malloc(nbk * sizeof(SandBucket));
    if (!g.bk)
    {
        free(keys);
        return 0;
    }
    g.nbk = 0;
    for (size_t i = 0; i < l->n; ++i)
    {
        const float* t = &l->t[keys[i].i * SD_TF];
        for (int c = 0; c < 3; ++c)
        {
            const float* q = &t[c * 8];
            g.v[i * 3 + c] = (SandVert){ q[0], q[1], q[2], unorm4(0.5f + 0.5f * q[3], 0.5f + 0.5f * q[4], 0.5f + 0.5f * q[5], q[6]),
                unorm4((q[7] - floorf(q[7])) / 0.99f, floorf(q[7]) * 0.5f, 0.0f, 0.0f) };
            const float cx = (t[0] + t[8] + t[16]) / 3.0f, cy = (t[1] + t[9] + t[17]) / 3.0f, cz = (t[2] + t[10] + t[18]) / 3.0f;
            const float r = sqrtf(sq(q[0] - cx) + sq(q[1] - cy) + sq(q[2] - cz));
            g.pad = r > g.pad ? r : g.pad;
        }
        if (!g.nbk || g.bk[g.nbk - 1].bx != keys[i].bx || g.bk[g.nbk - 1].bz != keys[i].bz)
            g.bk[g.nbk++] = (SandBucket){ keys[i].bx, keys[i].bz, (uint32_t)i, 0 };
        ++g.bk[g.nbk - 1].n;
    }
    g.ntris = (uint32_t)l->n;
    free(keys);
    /* the storm's ring: round the sand's square, 60 yalms clear of its corners, so it stands out past the zone's edge and keeps
     * its place as the player runs about (round the player, it came along) */
    float lo[2] = { 1e30f, 1e30f }, hi[2] = { -1e30f, -1e30f };
    double ysum = 0.0;
    for (uint32_t i = 0; i < g.ntris * 3u; ++i)
    {
        const SandVert* p = &g.v[i];
        lo[0] = fminf(lo[0], p->x), hi[0] = fmaxf(hi[0], p->x), lo[1] = fminf(lo[1], p->z), hi[1] = fmaxf(hi[1], p->z);
        ysum += p->y;
    }
    g.ring[0] = (lo[0] + hi[0]) * 0.5f, g.ring[1] = (float)(ysum / (g.ntris * 3.0)), g.ring[2] = (lo[1] + hi[1]) * 0.5f;
    g.ring[3] = fmaxf(0.5f * sqrtf(sq(hi[0] - lo[0]) + sq(hi[1] - lo[1])) + 60.0f, 150.0f);
    return 1;
}

/* the welded mesh with its corners' values */
static void mesh_split(const Mesh* m, const float* n, const float* wet, const float* crest, TriList* out)
{
    for (uint32_t t = 0; t < m->nt && !out->over; ++t)
    {
        float q[SD_TF];
        for (int c = 0; c < 3; ++c)
        {
            const uint32_t i = m->tri[t * 3 + c];
            float* o = &q[c * 8];
            memcpy(o, &m->p[i * 3], 12), memcpy(o + 3, &n[i * 3], 12);
            o[6] = wet ? wet[i] : 0.0f, o[7] = crest ? crest[i] : 0.0f;
        }
        tl_add(out, q);
    }
}

static void zone_free(void)
{
    gfx_buf_destroy(g.vb);
    g.vb = NULL, g.bytes = 0;
    free(g.v), free(g.bk), free(g.crest);
    g.v = NULL, g.bk = NULL, g.crest = NULL, g.ntris = g.nbk = g.ncrest = 0;
    memset(g.ring, 0, sizeof g.ring);
    prints_free();
    air_clear();
    g_air.storm = g_air.storm_size = 0.0f;
    memset(&g_tw, 0, sizeof g_tw);
    g_tw.frame = 3; /* Wait for a successful late pass before taking the game's funnels. */
}

/* ---- the ripples' tile, made once ---- */

static float rp_hash(int x, int y)
{
    uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return (float)((h ^ (h >> 16)) & 0xFFFFFF) / 16777216.0f;
}

/* a value noise that wraps every `per` cells */
static float rp_noise(float x, float y, int per)
{
    const int ix = ifloor(x), iy = ifloor(y);
    float fx = x - (float)ix, fy = y - (float)iy;
    fx = fx * fx * (3.0f - 2.0f * fx), fy = fy * fy * (3.0f - 2.0f * fy);
    const int x0 = ((ix % per) + per) % per, y0 = ((iy % per) + per) % per, x1 = (x0 + 1) % per, y1 = (y0 + 1) % per;
    const float a = rp_hash(x0, y0), b = rp_hash(x1, y0), c = rp_hash(x0, y1), d = rp_hash(x1, y1);
    return a + (b - a) * fx + (c - a) * fy + (a - b - c + d) * fx * fy;
}

/* one ripple's profile over its phase (0 to 1): a long gentle rise on the windward side, a short steep fall on the lee */
static float rp_profile(float t)
{
    t -= floorf(t);
    if (t < 0.75f)
        return powf(t / 0.75f, 1.6f); /* (the windward side steepening to a sharp crest) */
    const float u = (t - 0.75f) / 0.25f;
    return (1.0f - u) * (1.0f - u); /* (the lee steep at the crest, easing into a rounded trough) */
}

#include "sand_grain.h" /* the sand's own fine grain, a tile made here (needs the tile's hash and noise) */

/* The tile (SD_RIPPLE_N square, wrapping): SD_RIPPLE_WAVES ripples across x, their crest lines wandering (a phase bent by a
 * noise that wraps with it, which also splits and joins crests now and then as real ripples do) and their height uneven along
 * them; red the height, green a grain's roughness. Mips by the box */
static void ripple_make(void)
{
    if (g.ripple || g.ripple_failed)
        return;
    const int n = SD_RIPPLE_N;
    uint32_t* lv = (uint32_t*)malloc((size_t)n * n * 4 * 2);
    float* h = (float*)malloc((size_t)n * n * sizeof(float));
    g.ripple = lv && h ? gfx_tex_create(0, FMT_A8R8G8B8, (uint32_t)n, (uint32_t)n, SD_RIPPLE_LEVELS, 0) : NULL;
    if (!g.ripple)
    {
        free(lv), free(h);
        g.ripple_failed = 1;
        return;
    }
    for (int y = 0; y < n; ++y)
        for (int x = 0; x < n; ++x)
        {
            const float u = (float)x / (float)n, v = (float)y / (float)n;
            /* (their lines wander a little by noise alone, at four sizes - the wide bends are the world's, in the pixel
             * function, where they never repeat: shifted to and fro down the tile by a sine, or bent far by the tile's own
             * noise, they stood in rows of short pieces, the same row every tile) */
            const float bend = 0.45f * (rp_noise(u * 4.0f, v * 4.0f, 4) - 0.5f) + 0.25f * (rp_noise(u * 6.0f + 7.0f, v * 6.0f, 6) - 0.5f) +
                               0.15f * (rp_noise(u * 8.0f + 3.0f, v * 8.0f, 8) - 0.5f) + 0.08f * (rp_noise(u * 16.0f, v * 16.0f + 5.0f, 16) - 0.5f);
            const float ph = u * (float)SD_RIPPLE_WAVES + bend;
            /* (a noise that wraps with the tile both ways: one of three cells down it against eight did not, and the ripples'
             * height jumped along a straight line every tile) */
            const float amp = 0.8f + 0.2f * rp_noise(u * 4.0f + 11.0f, v * 4.0f + 3.0f, 4);
            h[y * n + x] = rp_profile(ph) * amp;
        }
    for (int y = 0; y < n; ++y)
        for (int x = 0; x < n; ++x)
        {
            const uint32_t r = (uint32_t)(saturatef(h[y * n + x]) * 255.0f + 0.5f);
            const uint32_t gr = (uint32_t)(rp_hash(x, y + 9001) * 255.0f);
            lv[y * n + x] = 0xFF000000u | r << 16 | gr << 8;
        }
    uint32_t* cur = lv;
    uint32_t* nxt = lv + (size_t)n * n;
    int w = n;
    for (uint32_t level = 0; level < SD_RIPPLE_LEVELS && w >= 1; ++level)
    {
        gfx_tex_upload(g.ripple, 0, level, cur, (uint32_t)w * 4);
        const int hw = w / 2;
        for (int y = 0; y < hw; ++y)
            for (int x = 0; x < hw; ++x)
            {
                uint32_t acc[4] = { 0 };
                for (int k = 0; k < 4; ++k)
                {
                    const uint32_t p = cur[(2 * y + (k >> 1)) * w + 2 * x + (k & 1)];
                    for (int c = 0; c < 4; ++c)
                        acc[c] += p >> (c * 8) & 0xFF;
                }
                nxt[y * hw + x] = (acc[0] / 4) | (acc[1] / 4) << 8 | (acc[2] / 4) << 16 | (acc[3] / 4) << 24;
            }
        uint32_t* s = cur;
        cur = nxt, nxt = s;
        w = hw;
    }
    free(lv), free(h);
}

/* ---- drawing ---- */

static void mat_mul(float* o, const float* a, const float* b)
{
    for (int r = 0; r < 4; ++r)
        for (int c = 0; c < 4; ++c)
        {
            float s = 0.0f;
            for (int k = 0; k < 4; ++k)
                s += a[r * 4 + k] * b[k * 4 + c];
            o[r * 4 + c] = s;
        }
}

/* the camera's place in the world and the view's rotation undone (D3D's row vectors: the world times view is the camera's) */
static int view_invert(const float* v, float cam[3], float rinv[9])
{
    const float a = v[0], b = v[1], c = v[2], d = v[4], e = v[5], f = v[6], h = v[8], i = v[9], j = v[10];
    const float det = a * (e * j - f * i) - b * (d * j - f * h) + c * (d * i - e * h);
    if (fabsf(det) < 1e-12f)
        return 0;
    const float k = 1.0f / det;
    rinv[0] = (e * j - f * i) * k, rinv[1] = (c * i - b * j) * k, rinv[2] = (b * f - c * e) * k;
    rinv[3] = (f * h - d * j) * k, rinv[4] = (a * j - c * h) * k, rinv[5] = (c * d - a * f) * k;
    rinv[6] = (d * i - e * h) * k, rinv[7] = (b * h - a * i) * k, rinv[8] = (a * e - b * d) * k;
    for (int col = 0; col < 3; ++col)
        cam[col] = -(v[12] * rinv[col] + v[13] * rinv[3 + col] + v[14] * rinv[6 + col]);
    return 1;
}

static float lum(const float* c) { return 0.3f * c[0] + 0.59f * c[1] + 0.11f * c[2]; }

/* the depth copy's values for the pixel functions (their view z from it), as the water's pass has them, and the copies' size */
static void depth_values(GfxDraw* d, const GfxScene* s, uint32_t w, uint32_t h, float* m)
{
    float minz, maxz;
    memcpy(&minz, &s->vp[4], 4), memcpy(&maxz, &s->vp[5], 4);
    if (!(maxz > minz))
        minz = 0.0f, maxz = 1.0f;
    (void)d;
    m[0] = s->proj[10], m[1] = s->proj[14], m[2] = s->proj[11] < 0.0f ? -1.0f : 1.0f, m[3] = minz;
    m[4] = maxz - minz, m[5] = (float)w, m[6] = (float)h;
}

/* the sand pass's light, wind and settings, as the pixel functions read them (gfx_hlsl_sand.h says each) */
static void sand_uniforms(GfxDraw* d, const GfxScene* s, const float* rinv, const SandEnv* env, uint32_t w, uint32_t h)
{
    float* a = d->u.texm[0];
    float* b = d->u.texm[1];
    float* c = d->u.texm[2];
    float L[3] = { 0.0f, 1.0f, 0.0f };
    if (s->sun_dir[3] != 0.0f)
        for (int c3 = 0; c3 < 3; ++c3) /* (row vectors: the world is the camera's times the view's rotation undone) */
            L[c3] = s->sun_dir[0] * rinv[c3] + s->sun_dir[1] * rinv[3 + c3] + s->sun_dir[2] * rinv[6 + c3];
    const float ll = sqrtf(L[0] * L[0] + L[1] * L[1] + L[2] * L[2]);
    a[0] = L[0] / fmaxf(ll, 1e-6f), a[1] = -L[1] / fmaxf(ll, 1e-6f), a[2] = L[2] / fmaxf(ll, 1e-6f); /* (y up from here) */
    a[3] = s->sun_dir[3] != 0.0f ? lum(s->sun_color) : 0.0f;
    a[4] = s->sun_color[0], a[5] = s->sun_color[1], a[6] = s->sun_color[2], a[7] = lum(s->ambient);
    a[8] = g.cam[0], a[9] = -g.cam[1], a[10] = g.cam[2], a[11] = g.time;
    a[12] = cosf(g.wind_dir), a[13] = sinf(g.wind_dir), a[14] = g.wind, a[15] = s->night;
    b[0] = g.set.ripples * 1.35f, b[1] = g.set.depth, b[2] = g.set.glints, b[3] = g.set.wet; /* (1 is the ripples as tuned) */
    b[4] = g.set.drift, b[5] = (float)g.set.quality, b[6] = (float)g.set.view, b[7] = env->wet;
    prints_uniforms(&b[8]); /* the prints' window: its middle (x, z), 1 over its span, how far round the middle it holds */
    b[12] = s->fog[2] != 0.0f ? s->fog[0] : 1e6f, b[13] = s->fog[2] != 0.0f ? s->fog[1] : 2e6f;
    b[14] = cosf(g.prevail), b[15] = sinf(g.prevail);
    depth_values(d, s, w, h, c);
    c[7] = env->indoors;
    c[8] = s->fogcolor[0], c[9] = s->fogcolor[1], c[10] = s->fogcolor[2], c[11] = s->day_night;
    c[12] = s->ambient[0], c[13] = s->ambient[1], c[14] = s->ambient[2], c[15] = s->inside;
    d->u.texm[3][0] = g.creep, d->u.texm[3][1] = g.morph, d->u.texm[3][2] = g.set.glow;
    d->u.texm[3][3] = grain_tex() ? g.set.grain : 0.0f;
    d->u.texm[3][4] = g.streak;
}

/* the draw's state: fixed-function vertices (the world's place, the normal and wetness in t0, the world and crest in t1), the
 * sand pass's pixel function, the ripples (stage 4), the prints (5), the scene's colour and depth copies (6, 7); no depth test
 * (the pixel function tests against the copy, with room for the collision's hundredth) */
static void draw_state(GfxDraw* d, const GfxScene* s, GfxTex* cc, GfxTex* dc)
{
    memset(d, 0, sizeof *d);
    d->vs.el[GFX_R_POSITION] = (GfxElem){ 1, 0, GFX_FLOAT3, 0 };
    d->vs.el[GFX_R_TEXCOORD0] = (GfxElem){ 1, 0, GFX_D3DCOLOR, 0 };
    d->vs.el[GFX_R_TEXCOORD0 + 1] = (GfxElem){ 1, 0, GFX_FLOAT3, 0 };
    d->vs.el[GFX_R_TEXCOORD0 + 2] = (GfxElem){ 1, 0, GFX_D3DCOLOR, 0 };
    d->u.offset[GFX_R_POSITION] = (int32_t)offsetof(SandVert, x);
    d->u.offset[GFX_R_TEXCOORD0] = (int32_t)offsetof(SandVert, nw);
    d->u.offset[GFX_R_TEXCOORD0 + 1] = (int32_t)offsetof(SandVert, x);
    d->u.offset[GFX_R_TEXCOORD0 + 2] = (int32_t)offsetof(SandVert, crest);
    d->u.stride[0] = (int32_t)sizeof(SandVert);
    d->vs.ntex = 3, d->vs.tci[0] = 0, d->vs.tci[1] = 1, d->vs.tci[2] = 2;
    d->fs.sand = 1;
    d->fs.nstages = 8;
    d->tex[3] = grain_tex(), d->tex[4] = g.ripple, d->tex[5] = prints_tex(), d->tex[6] = cc, d->tex[7] = dc;
    for (int i = 3; i < 8; ++i)
        d->fs.st[i].tex = d->tex[i] ? 1 : 0, d->fs.st[i].ncoord = 2;
    d->samp[3] = (GfxSampler){ 1, 1, 1, 2, 2, 2, 8, 0, 0, 0, { 0, 0 }, 0 }; /* WRAP, anisotropic-ish linear, mipped */
    d->samp[4] = d->samp[3];
    d->samp[5] = (GfxSampler){ 1, 1, 1, 2, 2, 0, 1, 0, 0, 0, { 0, 0 }, 0 }; /* WRAP, LINEAR */
    d->samp[6] = (GfxSampler){ 3, 3, 3, 2, 2, 0, 1, 0, 0, 0, { 0, 0 }, 0 }; /* CLAMP, LINEAR */
    d->samp[7] = (GfxSampler){ 3, 3, 3, 1, 1, 0, 1, 0, 0, 0, { 0, 0 }, 0 }; /* CLAMP, POINT */
    for (int i = 0; i < 4; ++i)
        d->u.mat_d[i] = d->u.mat_a[i] = d->u.ambient[i] = d->u.tfactor[i] = 1.0f;
    float jit[2];
    if (gfx_dlss_jitter(jit))
        memcpy(&d->u.pad0[0], &jit[0], 4), memcpy(&d->u.pad0[1], &jit[1], 4);
    float vpm[16];
    mat_mul(vpm, s->view, s->proj);
    memcpy(d->u.wvp, vpm, 64);
    memcpy(d->u.wv, s->view, 64);
    for (int i = 0; i < 4; ++i)
        d->u.vp[i] = (float)s->vp[i];
    memcpy(d->vp, s->vp, sizeof d->vp);
    d->pipe.write_mask = 0x7; /* red, green, blue: the scene's alpha left alone */
    d->cull = 1; /* NONE */
    d->fill = 3; /* SOLID */
    d->prim = GFX_TRIANGLELIST;
    d->buf[0] = g.vb, d->size[0] = g.bytes;
}

static uint32_t bucket_lower(int bx, int bz)
{
    uint32_t lo = 0, hi = g.nbk;
    while (lo < hi)
    {
        const uint32_t mid = (lo + hi) / 2;
        const SandBucket* b = &g.bk[mid];
        if (b->bz < bz || (b->bz == bz && b->bx < bx))
            lo = mid + 1;
        else
            hi = mid;
    }
    return lo;
}

/* the buckets within reach of the camera: each row's run of them is one draw (their triangles lie together, in bucket order) */
static void surface_draw(GfxDraw* d, float reach)
{
    reach += fminf(g.pad, 64.0f);
    const int bx0 = ifloor((g.cam[0] - reach) / SD_BUCKET), bx1 = ifloor((g.cam[0] + reach) / SD_BUCKET);
    const int bz0 = ifloor((g.cam[2] - reach) / SD_BUCKET), bz1 = ifloor((g.cam[2] + reach) / SD_BUCKET);
    for (int bz = bz0; bz <= bz1; ++bz)
    {
        const float dz = fmaxf(fabsf(((float)bz + 0.5f) * SD_BUCKET - g.cam[2]) - SD_BUCKET * 0.5f, 0.0f);
        const float half = sqrtf(fmaxf(reach * reach - dz * dz, 0.0f));
        const uint32_t i0 = bucket_lower(ifloor((g.cam[0] - half) / SD_BUCKET) > bx0 ? ifloor((g.cam[0] - half) / SD_BUCKET) : bx0, bz);
        const uint32_t i1 = bucket_lower((ifloor((g.cam[0] + half) / SD_BUCKET) < bx1 ? ifloor((g.cam[0] + half) / SD_BUCKET) : bx1) + 1, bz);
        if (i1 <= i0)
            continue;
        uint32_t n = 0;
        for (uint32_t i = i0; i < i1; ++i)
            n += g.bk[i].n;
        d->buf_off[0] = g.bk[i0].first * 3u * (uint32_t)sizeof(SandVert), d->count = n;
        gfx_draw(d);
    }
}

/* the zone's prevailing wind, which the ripples lie across: one of its own, for the zone */
static float zone_prevail(int zone)
{
    uint32_t h = (uint32_t)zone * 2654435761u;
    h ^= h >> 15;
    return (float)(h & 0xFFFF) / 65536.0f * 6.2831853f;
}

/* ---- the interface ---- */

void sand_configure(const SandSettings* in)
{
    SandSettings n = *in;
    n.ripples = clampf(n.ripples, 0.0f, 2.0f), n.depth = clampf(n.depth, 0.0f, 2.0f), n.glints = clampf(n.glints, 0.0f, 2.0f);
    n.fade = clampf(n.fade, 5.0f, 3600.0f), n.kick = clampf(n.kick, 0.0f, 2.0f), n.drift = clampf(n.drift, 0.0f, 2.0f);
    n.shimmer = clampf(n.shimmer, 0.0f, 2.0f), n.wet = clampf(n.wet, 0.0f, 2.0f), n.haze = clampf(n.haze, 0.0f, 2.0f);
    n.grain = clampf(n.grain, 0.0f, 2.0f);
    n.quality = n.quality < 1 ? 0 : 1;
    n.view = n.view < 0 ? 0 : n.view > 4 ? 4 : n.view;
    if (g.set.enabled && !n.enabled && g.zone) /* switched off: the zone's sand is let go (tens of MB in a desert), its prints with it */
    {
        const int z = g.zone, had = g.ntris || g.unlaid;
        zone_free();
        g.zone = z, g.unlaid = had;
    }
    g.set = n;
}

/* 1: Living Sand is on in a zone whose floors it was handed while it was off (or let go as it went off): they're to be read and
 * handed over again, to it alone (vanacore_gfx_set_sand_floors) */
int sand_floors_wanted(void) { return g.set.enabled && g.unlaid; }

void sand_set_zone(int zone)
{
    if (zone == g.zone)
        return;
    zone_free();
    g.zone = zone, g.unlaid = 0;
}

void sand_device_lost(void)
{
    gfx_buf_destroy(g.vb); /* (the sand's triangles stay on the CPU: sent again at the next frame) */
    g.vb = NULL;
    gfx_tex_destroy(g.ripple);
    g.ripple = NULL, g.ripple_failed = 0;
    grain_device_lost();
    prints_device_lost();
    air_device_lost();
}

int sand_here(void) { return g.set.enabled && g.ntris; }

static void floors_lay(const GrassFloors* f)
{
    Mesh m = { 0 };
    TriList l = { 0 };
    float *n = NULL, *wet = NULL, *crest = NULL;
    if (mesh_collect(f, &m) && (n = mesh_normals(&m)) != NULL)
    {
        crest = mesh_crests(&m);
        wet = mesh_wet(f, &m);
        mesh_split(&m, n, wet, crest, &l);
    }
    if (m.over || l.over == 1)
        rt_log("[recomp] sand: zone %d's sand left out: more than %u triangles\n", f->zone, SD_MOST);
    else if (l.over)
        rt_log("[recomp] sand: zone %d's sand left out: no memory to lay it out\n", f->zone);
    else if (l.n && pack(&l))
    {
        g.bytes = g.ntris * 3u * (uint32_t)sizeof(SandVert);
        rt_log("[recomp] sand: zone %d has %u triangles of sand ground (%u welded from %u corners, %u buckets, %u crests, %u KB)\n",
            f->zone, g.ntris, m.nt, m.np, g.nbk, g.ncrest, g.bytes >> 10);
    }
    free(m.p), free(m.tri), free(m.hash), free(n), free(wet), free(crest), free(l.t);
    if (!g.ntris)
    {
        const int z = f->zone;
        zone_free();
        g.zone = z;
    }
}

void sand_set_floors(const GrassFloors* f)
{
    zone_free();
    g.zone = f ? f->zone : 0;
    g.prevail = zone_prevail(g.zone);
    g.unlaid = 0;
    if (!f || !f->zone || !floors_ok(f))
        return;
    if (!g.set.enabled) /* off: nothing of the zone is laid out (over 100 MB at the peak for a desert, tens kept, and the time) */
    {
        g.unlaid = 1;
        return;
    }
    floors_lay(f);
}

void sand_set_characters(const float* xyzr, unsigned count)
{
    g.nchars = count < 256 ? count : 256;
    if (g.nchars)
        memcpy(g.chars, xyzr, sizeof(float) * 4 * g.nchars);
}

/* the frame's surface: the clock, the camera, the wind, the prints; the scene's copies (kept for the air) and the sand drawn */
static struct
{
    GfxTex *cc, *dc;
    uint32_t w, h;
    int have;
    float rinv[9];
    GfxDraw d;
} g_surf;

static void surface_pass(GfxTex* color, GfxTex* depth, const GfxScene* s, const SandEnv* env)
{
    const uint64_t now = gfx_now_ns();
    g.dt = g.last_ns ? clampf((float)((double)(now - g.last_ns) * 1e-9), 0.0f, 0.2f) : 0.0f;
    g.last_ns = now;
    g.clock += g.dt;
    if (!view_invert(s->view, g.cam, g_surf.rinv))
        return;
    /* the wind: the weather's while it blows, else the zone's breeze, none indoors */
    g.wind_dir = gfx_finite(env->wind_dir) ? env->wind_dir : g.prevail + 0.35f * sinf((float)g.clock * 0.011f);
    g.wind = env->indoors > 0.5f ? 0.0f : clampf(env->wind, 0.0f, 1.5f);
    g.weather = env->weather, g.indoors = env->indoors;
    /* the animation's phases, each moved on by the frame and wrapped where what reads it repeats, so none jumps: the time the
     * grains, the motes and the shimmer scroll their noise by (gfx_hlsl_sand.h sd_noisew repeats every 256 cells, and each rate
     * there is a multiple of a tenth: a whole number of repeats in the wrap); how far the streaks have run down the wind, faster
     * with it (a change of wind changes their speed, not their place; their rates multiples of a fifth) ... */
    g.time = fmodf(g.time + g.dt, SD_TIME_WRAP);
    g.streak = fmodf(g.streak + g.dt * (1.0f + 3.0f * g.wind), SD_STREAK_WRAP);
    /* ... and the storm's own time, for its wall's billows and the twisters' churn, which repeat at no time: it runs while one
     * of them shows and is set anew while none does, so it's wrapped in no storm shorter than 4 hours */
    if (g_air.storm > 0.01f || g_tw.ndrawn || twister_held())
        g.storm_t = fmodf(g.storm_t + g.dt, 14400.0f);
    else
        g.storm_t = (float)fmod(g.clock, 900.0);
    ripple_make();
    grain_make();
    /* the ripples creep with the wind along the zone's way (their crests across it), by the share of the wind that blows that
     * way, as the grains hop up their gentle side and tumble down their steep one; their bends shifting as they go */
    {
        const float along = cosf(g.wind_dir - g.prevail);
        g.creep += g.dt * 0.009f * (0.35f + g.wind) * along; /* (a ripple in some 13 s in a breeze, 5 s in a sand storm) */
        g.creep -= floorf(g.creep);
        g.morph += g.dt * 0.015f * (0.3f + g.wind);
        if (g.morph > 1000.0f)
            g.morph -= 1000.0f;
    }
    prints_step(s, env); /* the prints pressed in this frame, the old ones settling */
    if (!g.ripple || !gfx_scene_snapshot2(color, &g_surf.cc, &g_surf.dc, &g_surf.w, &g_surf.h) || !g_surf.cc || !g_surf.dc)
        return;
    g_surf.have = 1;
    gfx_set_targets(color, 0, 0, depth);
    GfxDraw* d = &g_surf.d;
    draw_state(d, s, g_surf.cc, g_surf.dc);
    sand_uniforms(d, s, g_surf.rinv, env, g_surf.w, g_surf.h);
    const float reach = s->fog[2] != 0.0f && s->fog[1] > 1.0f ? fminf(SD_REACH, s->fog[1] * 1.05f) : SD_REACH;
    surface_draw(d, reach);
}

void sand_scene(GfxTex* color, GfxTex* depth, const GfxScene* s, const SandEnv* env)
{
    if (!g.set.enabled)
    {
        prints_free();
        air_clear();
        return;
    }
    if (!g.ntris || !color || !depth)
        return;
    if (!g.vb && (g.vb = gfx_buf_create(g.bytes)) != NULL) /* (the triangles go to the GPU once the sand is on) */
        gfx_buf_upload(g.vb, g.v, g.bytes);
    if (!g.vb)
        return;
    g_surf.have = 0;
    surface_pass(color, depth, s, env);
    if (g_surf.have) /* the grains in the air, over it all (sand_air.h), by the copies the surface took */
    {
        gfx_set_targets(color, 0, 0, depth);
        air_draw(s, g_surf.rinv, g_surf.cc, g_surf.dc, g_surf.w, g_surf.h, &g_surf.d);
    }
}

int sand_twister(const float* foot, const float* top, float r_top, float alpha) { return twister_take(foot, top, r_top, alpha); }

void sand_late(GfxTex* color, GfxTex* depth, const GfxScene* s, const SandEnv* env)
{
    twister_frame(); /* (the twisters taken from this frame's draws are the pass's now) */
    if (!g.set.enabled || !g.ntris || !color || !depth)
        return;
    if (g_surf.have) /* (the sand's own pass ran: the twisters' funnels are Living Sand's to draw next frame too) */
        g_tw.late_frame = g_tw.frame;
    shimmer_pass(color, depth, s, env, g_surf.have); /* (the shimmer, the haze, a storm's wall: sand_air.h) */
}
