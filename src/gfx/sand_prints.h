/* Living Sand's footprints ([graphics] sand.prints, sand.fade): where a player, an NPC or a monster walks over the sand, each step
 * presses a print into it - heights, not shading, so the surface pass (gfx_hlsl_sand.h) lights each one by the sun of the
 * moment and carves it by its parallax, as it does the ripples.
 *   - the map: PR_N texels a side of PR_CELL yalms (64 yalms) wrapped on a torus that follows the player, in tiles of PR_TILE
 *     texels; a tile holds one square of the world at a time (its owner), cleared as the window moves on. A texel: red the
 *     height (128 the sand's own, a thousandth of a yalm a step: a dent under it, a rim over it), green how disturbed the sand
 *     is (the ripples trodden flat), blue and alpha unused;
 *   - a print: the sole pressed in (wider at the ball than the heel, its edge crumbly by a noise fixed to the world), deeper at
 *     the toe the faster it goes (FFXI's characters run), and the sand it pushed aside a low rim round it, more at the sides;
 *     never deeper than what's there (a print over a print keeps the deeper), its rim never filling a dent;
 *   - settling: the used tiles are gone over a few at a time, each print easing back to level and its edges slumping (a blur
 *     mixed in) over sand.fade seconds, faster in the wind (a sand storm's three times), the trodden ripples coming back slower;
 *   - who: each character near the player is followed from frame to frame by where it stands (as the snow's trails do, snow.c),
 *     pressing a foot every stride, left and right, where the collision has sand under it at its height. A foot's size and place
 *     are its model's own: the lowest vertices of its draws this frame (sand_character_draw) - a Galka's, a Tarutaru's, a
 *     chocobo's - else a Hume's scaled by the hitbox.
 * sand.c includes this (after its own state, g); it is no file of its own. */
#pragma once

enum
{
    PR_N = 2048,
    PR_TILE = 64,
    PR_TILES = PR_N / PR_TILE,
    PR_HALF = PR_TILES / 2,
    PR_TRACKS = 256,
    PR_PTS = 160,
    PR_SETTLE_TILES = 48, /* tiles settled a step at most */
};
#define PR_CELL 0.03125f
#define PR_SPAN (PR_N * PR_CELL)
#define PR_TILE_YALM (PR_TILE * PR_CELL)
#define PR_UNIT 0.001f   /* yalms a step of red */
#define PR_DEPTH 0.05f   /* a Hume's print's depth, yalms */
#define PR_STRIDE 0.62f  /* yalms between one foot's print and the other's */
#define PR_FOOT 0.30f    /* a Hume's foot's length */
#define PR_BAND 0.10f    /* how far up from its lowest a model's vertices count as its feet */
#define PR_GROUND 2.5f   /* how far over or under the sand an entity may be and press into it */
#define PR_STEP_S 0.2f   /* seconds between settling steps */

typedef struct PrTile
{
    int32_t wx, wz;  /* the world's tile it holds */
    uint8_t owned, used, dirty;
} PrTile;

typedef struct PrTrack
{
    float x, z, y;
    float sx, sz;
    float scale, speed;
    float gx, gz;
    int gnd, age, side;
} PrTrack;

typedef struct PrPts
{
    float ymax;
    uint16_t n;
    float p[PR_PTS][3];
} PrPts;

static struct
{
    GfxTex* tex;
    int failed;
    uint32_t* px;
    PrTile tile[PR_TILES][PR_TILES];
    int have_c, cx, cz;
    PrTrack trk[PR_TRACKS];
    unsigned ntrk;
    uint8_t moving[256];
    float settle_owed;
    int settle_next;
} g_pr;
static PrPts g_pr_pts[256];

static void air_kick(const float* at, float fx, float fz, float speed, float scale, float ground_y); /* sand_air.h */

static GfxTex* prints_tex(void) { return g_pr.tex; }

static unsigned prints_used(void)
{
    unsigned n = 0;
    for (int i = 0; i < PR_TILES * PR_TILES; ++i)
        n += g_pr.tile[i / PR_TILES][i % PR_TILES].used;
    return n;
}

static void prints_free(void)
{
    gfx_tex_destroy(g_pr.tex);
    g_pr.tex = NULL;
    free(g_pr.px);
    g_pr.px = NULL;
    memset(g_pr.tile, 0, sizeof g_pr.tile);
    g_pr.have_c = 0, g_pr.ntrk = 0, g_pr.failed = 0;
}

static void prints_device_lost(void) { prints_free(); }

static int prints_make(void)
{
    if (g_pr.tex)
        return 1;
    if (g_pr.failed)
        return 0;
    g_pr.px = (uint32_t*)malloc((size_t)PR_N * PR_N * 4);
    g_pr.tex = g_pr.px ? gfx_tex_create(0, FMT_A8R8G8B8, PR_N, PR_N, 1, 0) : NULL;
    if (!g_pr.tex)
    {
        free(g_pr.px);
        g_pr.px = NULL;
        g_pr.failed = 1;
        return 0;
    }
    for (size_t i = 0; i < (size_t)PR_N * PR_N; ++i)
        g_pr.px[i] = 0xFF800000u; /* red 128: level */
    gfx_tex_upload(g_pr.tex, 0, 0, g_pr.px, PR_N * 4);
    return 1;
}

/* the window's middle, 1 over its span, how far round it the prints are trusted (the pixel function fades them out there) */
static void prints_uniforms(float* o)
{
    o[0] = ((float)g_pr.cx + 0.5f) * PR_TILE_YALM, o[1] = ((float)g_pr.cz + 0.5f) * PR_TILE_YALM;
    o[2] = 1.0f / PR_SPAN, o[3] = g_pr.tex && g_pr.have_c && g.set.prints ? PR_SPAN * 0.5f - PR_TILE_YALM : 0.0f;
}

static uint32_t* pr_at(int tx, int tz) { return &g_pr.px[(size_t)(tz * PR_TILE) * PR_N + (size_t)tx * PR_TILE]; }

static void tile_upload(int tx, int tz)
{
    gfx_tex_upload_rect(g_pr.tex, 0, 0, (uint32_t)(tx * PR_TILE), (uint32_t)(tz * PR_TILE), PR_TILE, PR_TILE, pr_at(tx, tz), PR_N * 4);
    g_pr.tile[tz][tx].dirty = 0;
}

static void tile_flat(int tx, int tz)
{
    uint32_t* p = pr_at(tx, tz);
    for (int y = 0; y < PR_TILE; ++y)
        for (int x = 0; x < PR_TILE; ++x)
            p[(size_t)y * PR_N + x] = 0xFF800000u;
    g_pr.tile[tz][tx].used = 0;
    tile_upload(tx, tz);
}

static int slot_of(int w) { return w & (PR_TILES - 1); }

/* the world's tile (wx, wz) in its slot: taken over (cleared) if the slot held another */
static void tile_take(int wx, int wz)
{
    const int sx = slot_of(wx), sz = slot_of(wz);
    PrTile* t = &g_pr.tile[sz][sx];
    if (t->owned && t->wx == wx && t->wz == wz)
        return;
    if (t->used)
        tile_flat(sx, sz);
    t->owned = 1, t->wx = wx, t->wz = wz;
}

/* the window follows the player: slots holding a square that has left it are cleared */
static void window_move(const float* focus)
{
    const int cx = ifloor(focus[0] / PR_TILE_YALM), cz = ifloor(focus[2] / PR_TILE_YALM);
    if (g_pr.have_c && cx == g_pr.cx && cz == g_pr.cz)
        return;
    g_pr.have_c = 1, g_pr.cx = cx, g_pr.cz = cz;
    for (int sz = 0; sz < PR_TILES; ++sz)
        for (int sx = 0; sx < PR_TILES; ++sx)
        {
            PrTile* t = &g_pr.tile[sz][sx];
            if (t->owned && (t->wx < cx - PR_HALF || t->wx >= cx + PR_HALF || t->wz < cz - PR_HALF || t->wz >= cz + PR_HALF))
            {
                if (t->used)
                    tile_flat(sx, sz);
                t->owned = 0;
            }
        }
}

static int in_window(float x, float z)
{
    const int wx = ifloor(x / PR_TILE_YALM), wz = ifloor(z / PR_TILE_YALM);
    return g_pr.have_c && wx >= g_pr.cx - PR_HALF + 1 && wx < g_pr.cx + PR_HALF - 1 && wz >= g_pr.cz - PR_HALF + 1 &&
        wz < g_pr.cz + PR_HALF - 1;
}

/* a value noise fixed to the world: the prints' crumbly edges */
static float pr_noise(float x, float z)
{
    const int ix = ifloor(x), iz = ifloor(z);
    float fx = x - (float)ix, fz = z - (float)iz;
    fx = fx * fx * (3.0f - 2.0f * fx), fz = fz * fz * (3.0f - 2.0f * fz);
    const float a = rp_hash(ix, iz), b = rp_hash(ix + 1, iz), c = rp_hash(ix, iz + 1), d = rp_hash(ix + 1, iz + 1);
    return a + (b - a) * fx + (c - a) * fz + (a - b - c + d) * fx * fz;
}

typedef struct PrFoot
{
    float x, z, fx, fz, len, wid;
    float run; /* 0 walking to 1 running hard */
} PrFoot;

/* a texel's change for a foot at (a along it, b across, yalms from its middle): the dent (negative) or the rim, and how much the
 * sand there is disturbed (0 to 1) */
static float foot_shape(const PrFoot* f, float a, float b, float wx, float wz, float* dist)
{
    const float half = 0.5f * f->len;
    const float t = clampf(a / half, -1.6f, 1.6f);
    const float wide = 0.5f * f->wid * (0.78f + 0.28f * (t > -0.2f ? 1.0f : 0.0f) * clampf((t + 0.2f) * 2.0f, 0.0f, 1.0f));
    float e = sqrtf(t * t + sq(b / fmaxf(wide, 0.02f)));
    e *= 1.0f + 0.07f * (pr_noise(wx * 18.0f, wz * 18.0f) - 0.5f) + 0.05f * (pr_noise(wx * 55.0f, wz * 55.0f) - 0.5f);
    *dist = saturatef(1.9f - e);
    const float depth = PR_DEPTH * (f->len / PR_FOOT) * (0.75f + 0.45f * f->run) * g.set.depth;
    /* deeper at the ball and toe when running (the push), at the heel when walking; the walls slope as sand slumps (about the
     * angle its grains rest at), the floor flat */
    const float heel = 0.95f - 0.35f * f->run, ball = 1.0f + 0.3f * f->run;
    const float along = t < 0.0f ? heel + (0.72f - heel) * saturatef(t + 1.0f) * saturatef(-t * 3.0f)
                                 : 0.72f + (ball - 0.72f) * saturatef(t * 2.5f);
    const float u = saturatef((e - 0.45f) / 0.7f);
    const float dent = -depth * along * (1.0f - u * u * (3.0f - 2.0f * u));
    /* the rim: the sand pushed out, more at the sides than the ends, and thrown back behind a running foot; low and wide */
    const float side = saturatef(fabsf(b) / fmaxf(wide, 0.02f) * 0.8f);
    const float back = t < 0.0f ? f->run * 0.5f : 0.0f;
    const float r = saturatef((e - 0.85f) / 0.3f);
    return dent + depth * (0.1f + 0.12f * side + back * 0.6f) * expf(-sq((e - 1.35f) / 0.35f)) * r * r * (3.0f - 2.0f * r);
}

/* a foot pressed into the map: its square of texels, each changed by foot_shape, the tiles it touched marked and uploaded */
static void foot_press(const PrFoot* f)
{
    const float r = 0.5f * f->len + 0.25f;
    const int x0 = ifloor((f->x - r) / PR_CELL), x1 = ifloor((f->x + r) / PR_CELL);
    const int z0 = ifloor((f->z - r) / PR_CELL), z1 = ifloor((f->z + r) / PR_CELL);
    for (int wz = ifloor((float)z0 / PR_TILE); wz <= ifloor((float)z1 / PR_TILE); ++wz)
        for (int wx = ifloor((float)x0 / PR_TILE); wx <= ifloor((float)x1 / PR_TILE); ++wx)
            tile_take(wx, wz);
    for (int z = z0; z <= z1; ++z)
        for (int x = x0; x <= x1; ++x)
        {
            const float wx = ((float)x + 0.5f) * PR_CELL, wz = ((float)z + 0.5f) * PR_CELL;
            const float rx = wx - f->x, rz = wz - f->z;
            const float a = rx * f->fx + rz * f->fz, b = -rx * f->fz + rz * f->fx;
            float dist = 0.0f;
            const float h = foot_shape(f, a, b, wx, wz, &dist);
            if (dist <= 0.0f && fabsf(h) < PR_UNIT * 0.5f)
                continue;
            uint32_t* p = &g_pr.px[(size_t)(z & (PR_N - 1)) * PR_N + (size_t)(x & (PR_N - 1))];
            const float old = ((float)(*p >> 16 & 0xFF) - 128.0f) * PR_UNIT;
            const float nv = h < 0.0f ? fminf(old, h) : old > -0.004f ? old + h * 0.8f : old;
            const uint32_t red = (uint32_t)clampf(128.0f + nv / PR_UNIT + 0.5f, 0.0f, 255.0f);
            const uint32_t grn = (uint32_t)fmaxf((float)(*p >> 8 & 0xFF), dist * 255.0f);
            *p = 0xFF000000u | red << 16 | grn << 8;
            PrTile* t = &g_pr.tile[(z & (PR_N - 1)) / PR_TILE][(x & (PR_N - 1)) / PR_TILE];
            t->used = 1, t->dirty = 1;
        }
}

/* a tile settling by k (0 to 1): each texel toward level and toward its neighbours' (the walls slump), the disturbance fading */
static void tile_settle(int tx, int tz, float k)
{
    uint32_t* p = pr_at(tx, tz);
    static uint8_t red[PR_TILE * PR_TILE];
    for (int y = 0; y < PR_TILE; ++y)
        for (int x = 0; x < PR_TILE; ++x)
            red[y * PR_TILE + x] = (uint8_t)(p[(size_t)y * PR_N + x] >> 16);
    const float slump = fminf(1.0f, k * 6.0f) * 0.5f;
    int any = 0;
    for (int y = 0; y < PR_TILE; ++y)
        for (int x = 0; x < PR_TILE; ++x)
        {
            const int xl = x > 0 ? x - 1 : x, xr = x < PR_TILE - 1 ? x + 1 : x, yu = y > 0 ? y - 1 : y, yd = y < PR_TILE - 1 ? y + 1 : y;
            const float c = (float)red[y * PR_TILE + x] - 128.0f;
            const float nb = 0.25f * ((float)red[y * PR_TILE + xl] + (float)red[y * PR_TILE + xr] + (float)red[yu * PR_TILE + x] +
                                         (float)red[yd * PR_TILE + x]) - 128.0f;
            float v = (c + (nb - c) * slump) * (1.0f - k);
            if (fabsf(v) < 0.6f)
                v = 0.0f;
            uint32_t* q = &p[(size_t)y * PR_N + x];
            float gr = (float)(*q >> 8 & 0xFF) * (1.0f - 0.7f * k);
            if (gr < 2.0f)
                gr = 0.0f;
            any |= v != 0.0f || gr != 0.0f;
            *q = 0xFF000000u | (uint32_t)clampf(128.0f + v + (v >= 0.0f ? 0.5f : -0.5f), 0.0f, 255.0f) << 16 | (uint32_t)gr << 8;
        }
    g_pr.tile[tz][tx].used = (uint8_t)any;
    g_pr.tile[tz][tx].dirty = 1;
}

/* settling: every PR_STEP_S, the next PR_SETTLE_TILES used tiles in turn, by the time since they were last gone over */
static void prints_settle(float dt)
{
    g_pr.settle_owed += dt;
    if (g_pr.settle_owed < PR_STEP_S)
        return;
    unsigned used = 0;
    for (int i = 0; i < PR_TILES * PR_TILES; ++i)
        used += g_pr.tile[i / PR_TILES][i % PR_TILES].used;
    if (!used)
    {
        g_pr.settle_owed = 0.0f;
        return;
    }
    /* each used tile comes round once every ceil(used / PR_SETTLE_TILES) steps: its share of time is that many steps' */
    const float rounds = ceilf((float)used / (float)PR_SETTLE_TILES);
    const float tau = g.set.fade / (1.0f + 2.0f * g.wind);
    const float k = saturatef(g_pr.settle_owed * rounds / fmaxf(tau, 1.0f));
    g_pr.settle_owed = 0.0f;
    int done = 0;
    for (int n = 0; n < PR_TILES * PR_TILES && done < PR_SETTLE_TILES; ++n)
    {
        const int i = (g_pr.settle_next + n) % (PR_TILES * PR_TILES);
        if (g_pr.tile[i / PR_TILES][i % PR_TILES].used)
        {
            tile_settle(i % PR_TILES, i / PR_TILES, k);
            ++done;
            g_pr.settle_next = (i + 1) % (PR_TILES * PR_TILES);
        }
    }
}

/* ---- who walks ---- */

/* 1 where the sand ground is under (x, z) within PR_GROUND of height ey, with its height there in *gy */
static int grounded(float x, float z, float ey, float* gy)
{
    const int bx = ifloor(x / SD_BUCKET), bz = ifloor(z / SD_BUCKET), m = 1 + (int)(fminf(g.pad, 64.0f) / SD_BUCKET);
    for (int dz = -m; dz <= m; ++dz)
    {
        uint32_t i = bucket_lower(bx - m, bz + dz);
        for (; i < g.nbk && g.bk[i].bz == bz + dz && g.bk[i].bx <= bx + m; ++i)
            for (uint32_t t = 0; t < g.bk[i].n; ++t)
            {
                const SandVert* v = &g.v[(size_t)(g.bk[i].first + t) * 3];
                const float d = (v[1].z - v[2].z) * (v[0].x - v[2].x) + (v[2].x - v[1].x) * (v[0].z - v[2].z);
                if (fabsf(d) < 1e-9f)
                    continue;
                const float l0 = ((v[1].z - v[2].z) * (x - v[2].x) + (v[2].x - v[1].x) * (z - v[2].z)) / d;
                const float l1 = ((v[2].z - v[0].z) * (x - v[2].x) + (v[0].x - v[2].x) * (z - v[2].z)) / d;
                const float l2 = 1.0f - l0 - l1;
                if (l0 < -0.01f || l1 < -0.01f || l2 < -0.01f)
                    continue;
                const float y = l0 * v[0].y + l1 * v[1].y + l2 * v[2].y;
                if (fabsf(y - ey) <= PR_GROUND)
                {
                    *gy = y;
                    return 1;
                }
            }
    }
    return 0;
}

static int nearest_entity(float x, float z, float within)
{
    int best = -1;
    float bd = within * within;
    for (unsigned i = 0; i < g.nchars; ++i)
    {
        const float* c = g.chars[i];
        const float d2 = sq(c[0] - x) + sq(c[2] - z);
        if (c[3] >= 0.0f && d2 < bd)
            bd = d2, best = (int)i;
    }
    return best;
}

static void pts_trim(PrPts* P)
{
    unsigned k = 0;
    for (unsigned i = 0; i < P->n; ++i)
        if (P->p[i][1] >= P->ymax - PR_BAND)
        {
            if (k != i)
                memcpy(P->p[k], P->p[i], sizeof P->p[0]);
            ++k;
        }
    P->n = (uint16_t)k;
}

static void gather_feet(unsigned ent, const uint8_t* cpu, uint32_t bytes, uint32_t stride, uint32_t at)
{
    PrPts* P = &g_pr_pts[ent];
    const float* c = g.chars[ent];
    uint32_t n = (bytes - at - 12) / stride + 1;
    if (n > 6000)
        n = 6000;
    for (uint32_t v = 0; v < n; ++v)
    {
        float p[3];
        memcpy(p, cpu + (size_t)v * stride + at, 12);
        if (!(fabsf(p[0]) < 1e6f && fabsf(p[1]) < 1e6f && fabsf(p[2]) < 1e6f))
            continue;
        if (sq(p[0] - c[0]) + sq(p[2] - c[2]) > 1.44f || p[1] < P->ymax - PR_BAND || p[1] > c[1] + 0.5f)
            continue;
        if (p[1] > P->ymax)
            P->ymax = p[1], pts_trim(P);
        if (P->n < PR_PTS)
            memcpy(P->p[P->n++], p, 12);
    }
}

void sand_character_draw(const GfxDraw* d)
{
    if (!g.set.enabled || !g.set.prints || !g.ntris || !g_pr.have_c || !g.nchars)
        return;
    const GfxElem* e = &d->vs.el[GFX_R_POSITION];
    if (!e->used || e->stream >= GFX_NSTREAMS || (e->type != GFX_FLOAT3 && e->type != GFX_FLOAT4))
        return;
    const uint8_t* cpu = (const uint8_t*)d->cpu[e->stream];
    const uint32_t bytes = d->cpu_size[e->stream], stride = (uint32_t)d->u.stride[e->stream], at = (uint32_t)d->u.offset[GFX_R_POSITION];
    if (!cpu || !stride || bytes < at + 12)
        return;
    float p0[3];
    memcpy(p0, cpu + at, 12);
    const int ent = nearest_entity(p0[0], p0[2], 2.6f);
    if (ent >= 0 && g_pr.moving[ent])
        gather_feet((unsigned)ent, cpu, bytes, stride, at);
}

/* the foot of `side` (1 or -1) as the model has it this frame; 0 if it gave too little */
static int measure_foot(unsigned ent, const float* c, float fx, float fz, int side, PrFoot* o)
{
    const PrPts* P = &g_pr_pts[ent];
    if (P->n < 6 || fabsf(P->ymax - c[1]) > 0.6f)
        return 0;
    float a0 = 1e9f, a1 = -1e9f, b0 = 1e9f, b1 = -1e9f;
    int n = 0;
    for (unsigned k = 0; k < P->n; ++k)
    {
        const float rx = P->p[k][0] - c[0], rz = P->p[k][2] - c[2];
        const float a = rx * fx + rz * fz, b = -rx * fz + rz * fx;
        if (b * (float)side <= 0.0f)
            continue;
        a0 = fminf(a0, a), a1 = fmaxf(a1, a), b0 = fminf(b0, b), b1 = fmaxf(b1, b);
        ++n;
    }
    if (n < 4 || a1 - a0 < 0.08f)
        return 0;
    const float ac = 0.5f * (a0 + a1), bc = 0.5f * (b0 + b1);
    o->x = c[0] + fx * ac - fz * bc, o->z = c[2] + fz * ac + fx * bc;
    o->fx = fx, o->fz = fz;
    o->len = clampf(a1 - a0, 0.12f, 0.8f), o->wid = clampf(b1 - b0, 0.06f, 0.4f);
    return 1;
}

static float foot_scale(float hitbox) { return hitbox > 0.25f ? clampf(hitbox / 0.5f, 0.8f, 3.0f) : 1.0f; }

static void foot_place(PrTrack* t, const float* c, unsigned ent, float fx, float fz, float gy)
{
    PrFoot f = { t->sx - fz * (float)t->side * 0.14f * t->scale, t->sz + fx * (float)t->side * 0.14f * t->scale, fx, fz,
        PR_FOOT * t->scale, 0.4f * PR_FOOT * t->scale, 0.0f };
    PrFoot m;
    if (measure_foot(ent, c, fx, fz, t->side, &m))
    {
        f = m;
        t->scale = clampf(t->scale + (fminf(m.len, PR_FOOT * 1.6f * foot_scale(c[3])) / PR_FOOT - t->scale) * 0.15f, 0.4f, 3.0f);
    }
    /* a foot's proportions whatever the model's lowest band caught: mid-stride it can hold the heel of one foot and the toe of
     * the other (prints twice as long as a foot, a slot more than a sole), or a sliver of the sole */
    f.len = clampf(f.len, 0.7f * PR_FOOT * t->scale, 1.25f * PR_FOOT * t->scale);
    f.wid = clampf(f.wid, 0.38f * f.len, 0.5f * f.len);
    f.run = saturatef((t->speed / fmaxf(t->scale, 0.5f) - 2.0f) / 4.0f);
    foot_press(&f);
    const float at[3] = { f.x, gy, f.z };
    air_kick(at, fx, fz, t->speed, t->scale, gy);
}

static void track_walk(PrTrack* t, const float* c, unsigned ent)
{
    const float stride = PR_STRIDE * t->scale * (1.0f + 0.25f * saturatef((t->speed - 3.0f) / 4.0f));
    if (sqrtf(sq(c[0] - t->sx) + sq(c[2] - t->sz)) > 12.0f)
        t->sx = c[0], t->sz = c[2];
    float dx = c[0] - t->sx, dz = c[2] - t->sz, dist = sqrtf(dx * dx + dz * dz);
    for (int n = 0; dist >= stride && dist <= 12.0f && n < 12; ++n)
    {
        const float fx = dx / dist, fz = dz / dist;
        t->sx += fx * stride, t->sz += fz * stride;
        float gy = 0.0f;
        if (in_window(t->sx, t->sz) && grounded(t->sx, t->sz, c[1], &gy))
            foot_place(t, c, ent, fx, fz, gy);
        t->side = -t->side;
        dx = c[0] - t->sx, dz = c[2] - t->sz, dist = sqrtf(dx * dx + dz * dz);
    }
}

static int track_match(const float* c, const uint8_t* taken)
{
    int best = -1;
    float bd = 1.5f * 1.5f;
    for (unsigned j = 0; j < g_pr.ntrk; ++j)
    {
        const float d2 = sq(g_pr.trk[j].x - c[0]) + sq(g_pr.trk[j].z - c[2]);
        if (!taken[j] && d2 < bd)
            bd = d2, best = (int)j;
    }
    return best;
}

static void entities_step(float dt)
{
    static PrTrack next[PR_TRACKS];
    uint8_t taken[PR_TRACKS] = { 0 };
    unsigned nn = 0;
    memset(g_pr.moving, 0, sizeof g_pr.moving);
    for (unsigned i = 0; i < g.nchars && nn < PR_TRACKS; ++i)
    {
        const float* c = g.chars[i];
        if (c[3] < 0.0f)
            continue;
        const int j = track_match(c, taken);
        PrTrack t = { c[0], c[2], c[1], c[0], c[2], foot_scale(c[3]), 0.0f, -1e9f, -1e9f, 0, 1000, 1 };
        if (j >= 0)
            taken[j] = 1, t = g_pr.trk[j];
        const float moved = sqrtf(sq(c[0] - t.x) + sq(c[2] - t.z));
        g_pr.moving[i] = moved > 0.005f;
        if (dt > 0.0f && moved < 3.0f)
            t.speed += (moved / dt - t.speed) * clampf(dt * 5.0f, 0.0f, 1.0f);
        track_walk(&t, c, i);
        t.x = c[0], t.z = c[2], t.y = c[1];
        next[nn++] = t;
    }
    memcpy(g_pr.trk, next, nn * sizeof(PrTrack));
    g_pr.ntrk = nn;
    for (int i = 0; i < 256; ++i)
        g_pr_pts[i].n = 0, g_pr_pts[i].ymax = -1e9f;
}

/* the frame's step: the window to the player, who walked, the old prints settling, what changed uploaded */
static void prints_step(const GfxScene* s, const SandEnv* env)
{
    (void)env;
    if (!g.set.prints || s->focus[3] == 0.0f || !prints_make())
        return;
    window_move(s->focus);
    entities_step(g.dt);
    prints_settle(g.dt);
    for (int tz = 0; tz < PR_TILES; ++tz)
        for (int tx = 0; tx < PR_TILES; ++tx)
            if (g_pr.tile[tz][tx].dirty)
                tile_upload(tx, tz);
}
