/* Living Sand in the air ([graphics] sand.kick, sand.drift, sand.shimmer):
 *   - kicked: each footprint throws grains back and up off the toe (more the faster it goes), which arc and fall, and a puff of
 *     fine dust that swells and drifts off with the wind;
 *   - drift: while the wind blows, sheets of sand stream off the dunes' crests (sand.c's crest pieces, the sharper the more),
 *     veils of fine streaks long along the wind, sinking as they go and alight with the sun behind them; thin wisps run along
 *     the ground;
 *   - motes (sand.glow): specks of fine dust hanging in the air round the camera, alight toward the sun, the nearest soft discs;
 *   - their colour is the sand's own where they are: the scene's copy read at a point of the ground a yalm toward the camera from
 *     where they rose (a character never stands between the camera and that), or a warm sand's tone where the copy's depth says
 *     something else is there; soft against the scene's depth (no hard line where a puff meets the ground);
 *   - the shimmer: a screen-space pass at the frame's end (sand_late), the scene's copy read with a small wavering offset where
 *     the view ray runs low over far ground (and just over the horizon), by day in the deserts and in hot spells and heat waves;
 *     the same pass lays the desert's haze, a sand or dust storm's wall of churning dust on the horizon upwind (one function of
 *     the view's way, no billboards: no edges), and the glow's soft bloom.
 * The particles are one fixed-function draw of quads (GfxFsKey.sand 3), the shimmer one more (sand 2); both back ends.
 * sand.c includes this after sand_prints.h; it is no file of its own. */
#pragma once

#define AIR_MOST 2600
#define AIR_NEAR 4096 /* the crests near the camera kept for the wisps, at the most */
#define AIR_GRAIN 0
#define AIR_DUST 1
#define AIR_DRIFT 2
#define AIR_MOTE 3   /* a speck of dust hanging in the air, alight toward the sun */
#define AIR_GRIT 4   /* grit and small debris tumbling past on a strong wind */
#define AIR_SHEET 5  /* a veil of sand streaming off a crest */

typedef struct AirPart
{
    float p[3], v[3];   /* the world (y down), yalms a second */
    float ground[3];    /* the point of ground its colour is read at */
    float life, age;
    float size, alpha, seed;
    uint8_t kind;
} AirPart;

typedef struct AirVert
{
    float x, y, z;
    float u, v, a, kind;   /* t0: the quad's corner (-1 to 1), its alpha, its kind */
    float gx, gy, gz, s;   /* t1: the ground's point on the screen (pixels) and its view z; the seed */
} AirVert;

static struct
{
    AirPart part[AIR_MOST];
    unsigned n;
    uint32_t seed;
    float drift_owed;
    uint32_t crests[AIR_NEAR]; /* the zone's crests near the camera (g.crest's indices), for the wisps off them (air_drift_spawn) */
    uint32_t ncrests;
    float crests_at[2];        /* ... where the camera was (x, z) when they were looked for */
    int crests_have;
    float storm;      /* how much of the storm's wall stands (storm_amount) */
    float storm_size; /* ... and how high: 1 a sand storm's, less a dust storm's */
    AirVert* vb;
} g_air;

static int air_screen(const float* vpm, const float* view, const GfxScene* s, const float* p, float out[3]);
static unsigned air_quad(AirVert* o, const AirPart* q, const float* r, const float* u, const float* gs, float fade, float fwd);

static float air_rand(void)
{
    g_air.seed = g_air.seed ? g_air.seed : 0x9E3779B9u;
    g_air.seed ^= g_air.seed << 13, g_air.seed ^= g_air.seed >> 17, g_air.seed ^= g_air.seed << 5;
    return (float)(g_air.seed & 0xFFFFFFu) / 16777216.0f;
}

static void air_clear(void) { g_air.n = 0, g_air.drift_owed = 0.0f, g_air.ncrests = 0, g_air.crests_have = 0; }

static void air_device_lost(void) { air_clear(); }

static AirPart* air_new(void) { return g_air.n < AIR_MOST ? &g_air.part[g_air.n++] : NULL; }

/* where a particle reads its colour: the ground at `at`, a yalm toward the camera */
static void air_ground(const float* at, float out[3])
{
    float dx = g.cam[0] - at[0], dz = g.cam[2] - at[2];
    const float l = sqrtf(dx * dx + dz * dz);
    if (l > 1e-3f)
        dx /= l, dz /= l;
    out[0] = at[0] + dx * 0.9f, out[1] = at[1], out[2] = at[2] + dz * 0.9f;
}

static void air_kick(const float* at, float fx, float fz, float speed, float scale, float ground_y)
{
    if (!(g.set.kick > 0.0f) || sq(at[0] - g.cam[0]) + sq(at[2] - g.cam[2]) > 40.0f * 40.0f)
        return;
    const float run = saturatef((speed - 1.5f) / 4.0f);
    const int grains = (int)((5.0f + 9.0f * run) * g.set.kick * clampf(scale, 0.6f, 2.0f));
    for (int i = 0; i < grains; ++i)
    {
        AirPart* q = air_new();
        if (!q)
            return;
        const float back = (0.8f + 1.6f * air_rand()) * (0.5f + run), side = (air_rand() - 0.5f) * 1.4f;
        q->p[0] = at[0] + fx * 0.12f * scale, q->p[1] = ground_y - 0.03f, q->p[2] = at[2] + fz * 0.12f * scale;
        q->v[0] = -fx * back - fz * side, q->v[1] = -(1.0f + 1.8f * air_rand()) * (0.6f + 0.6f * run), q->v[2] = -fz * back + fx * side;
        air_ground(at, q->ground);
        q->life = 0.5f + 0.5f * air_rand(), q->age = 0.0f;
        q->size = (0.010f + 0.014f * air_rand()) * clampf(scale, 0.7f, 1.6f), q->alpha = 0.95f, q->seed = air_rand();
        q->kind = AIR_GRAIN;
    }
    /* the dust: puffs that roll up and back off the foot and swell into a plume behind whoever runs, drifting with the wind */
    const int puffs = 3 + (int)(4.0f * run * clampf(scale, 0.7f, 1.8f));
    for (int i = 0; i < puffs; ++i)
    {
        AirPart* q = air_new();
        if (!q)
            return;
        const float sp = (0.6f + 1.4f * air_rand()) * (0.4f + run), side = (air_rand() - 0.5f) * 0.9f;
        q->p[0] = at[0] - fx * 0.15f, q->p[1] = ground_y - 0.1f, q->p[2] = at[2] - fz * 0.15f;
        q->v[0] = -fx * sp - fz * side * 1.6f, q->v[1] = -0.15f - 0.35f * air_rand() * (0.4f + run), q->v[2] = -fz * sp + fx * side * 1.6f;
        air_ground(at, q->ground);
        q->life = 1.8f + 1.6f * air_rand(), q->age = 0.0f;
        q->size = (0.22f + 0.14f * air_rand()) * clampf(scale, 0.7f, 2.2f);
        q->alpha = (0.2f + 0.24f * run) * g.set.kick, q->seed = air_rand();
        q->kind = AIR_DUST;
    }
}

/* wisps off the crests round the camera, as many as the wind and sand.drift say */
static void air_drift_spawn(float dt)
{
    if (!(g.set.drift > 0.0f) || !g.ncrest)
        return;
    /* the crests near the camera, looked for again as it moves on (picking among all the zone's, most were too far to take);
     * the list is the zone's, let go with it (air_clear) */
    if (!g_air.crests_have || sq(g.cam[0] - g_air.crests_at[0]) + sq(g.cam[2] - g_air.crests_at[1]) > 25.0f)
    {
        g_air.crests_at[0] = g.cam[0], g_air.crests_at[1] = g.cam[2], g_air.ncrests = 0, g_air.crests_have = 1;
        for (uint32_t i = 0; i < g.ncrest && g_air.ncrests < AIR_NEAR; ++i)
            if (sq(g.crest[i].a[0] - g_air.crests_at[0]) + sq(g.crest[i].a[2] - g_air.crests_at[1]) < 60.0f * 60.0f)
                g_air.crests[g_air.ncrests++] = i;
    }
    const uint32_t nnear = g_air.ncrests;
    if (!nnear)
        return;
    g_air.drift_owed += dt * 40.0f * g.set.drift * (0.3f + g.wind);
    const float wx = cosf(g.wind_dir), wz = sinf(g.wind_dir);
    for (int tries = 0; g_air.drift_owed >= 1.0f && tries < 200; ++tries)
    {
        const SandCrest* c = &g.crest[g_air.crests[(uint32_t)(air_rand() * (float)nnear) % nnear]];
        const float u = air_rand();
        const float at[3] = { c->a[0] + (c->b[0] - c->a[0]) * u, c->a[1] + (c->b[1] - c->a[1]) * u, c->a[2] + (c->b[2] - c->a[2]) * u };
        const float d2 = sq(at[0] - g.cam[0]) + sq(at[2] - g.cam[2]);
        if (d2 > 55.0f * 55.0f || air_rand() > c->sharp)
            continue;
        g_air.drift_owed -= 1.0f;
        AirPart* q = air_new();
        if (!q)
            return;
        memcpy(q->p, at, 12);
        q->p[1] -= 0.04f;
        const float sp = (1.8f + 1.6f * air_rand()) * (0.5f + g.wind);
        q->v[0] = wx * sp, q->v[1] = -(0.2f + 0.4f * air_rand()) * (0.5f + g.wind), q->v[2] = wz * sp; /* (lifted off the crest) */
        air_ground(at, q->ground);
        q->life = 1.6f + 1.8f * air_rand(), q->age = 0.0f;
        q->size = 1.1f + 1.3f * air_rand();
        q->alpha = (0.32f + 0.3f * air_rand()) * fminf(g.set.drift, 1.5f) * saturatef(0.15f + g.wind * 1.4f);
        q->seed = air_rand();
        q->kind = AIR_SHEET;
    }
    if (g_air.drift_owed > 4.0f)
        g_air.drift_owed = 4.0f;
}

static void air_ground_spawn(float dt)
{
    if (!(g.set.drift > 0.0f) || !g.nbk)
        return;
    static float owed;
    owed += dt * 34.0f * g.set.drift * (0.25f + g.wind);
    const float wx = cosf(g.wind_dir), wz = sinf(g.wind_dir);
    for (int tries = 0; owed >= 1.0f && tries < 40; ++tries)
    {
        owed -= 1.0f;
        const float x = g.cam[0] + (air_rand() - 0.5f) * 44.0f, z = g.cam[2] + (air_rand() - 0.5f) * 44.0f;
        const int bx = ifloor(x / SD_BUCKET), bz = ifloor(z / SD_BUCKET);
        const uint32_t i = bucket_lower(bx, bz);
        if (i >= g.nbk || g.bk[i].bx != bx || g.bk[i].bz != bz || !g.bk[i].n)
            continue;
        const SandVert* v = &g.v[(size_t)(g.bk[i].first + (uint32_t)(air_rand() * (float)g.bk[i].n) % g.bk[i].n) * 3];
        float u = air_rand(), w = air_rand();
        if (u + w > 1.0f)
            u = 1.0f - u, w = 1.0f - w;
        const float at[3] = { v[0].x + (v[1].x - v[0].x) * u + (v[2].x - v[0].x) * w, v[0].y + (v[1].y - v[0].y) * u + (v[2].y - v[0].y) * w,
                              v[0].z + (v[1].z - v[0].z) * u + (v[2].z - v[0].z) * w };
        AirPart* q = air_new();
        if (!q)
            return;
        memcpy(q->p, at, 12);
        q->p[1] -= 0.03f;
        const float sp = (1.2f + 1.4f * air_rand()) * (0.6f + g.wind);
        q->v[0] = wx * sp, q->v[1] = -0.02f, q->v[2] = wz * sp;
        air_ground(at, q->ground);
        q->life = 0.9f + 1.2f * air_rand(), q->age = 0.0f;
        q->size = 0.35f + 0.5f * air_rand(), q->alpha = (0.09f + 0.1f * air_rand()) * fminf(g.set.drift, 1.5f) * (0.6f + g.wind);
        q->seed = air_rand();
        q->kind = AIR_DRIFT;
    }
    if (owed > 4.0f)
        owed = 4.0f;
}

/* the sand's height at a place (1 if sand ground lies under it): the zone's sand triangle the place is over, looked for in
 * its square */
static int air_sand_height(float x, float z, float* y)
{
    const int bx = ifloor(x / SD_BUCKET), bz = ifloor(z / SD_BUCKET);
    const uint32_t i = bucket_lower(bx, bz);
    if (i >= g.nbk || g.bk[i].bx != bx || g.bk[i].bz != bz)
        return 0;
    for (uint32_t k = 0; k < g.bk[i].n; ++k)
    {
        const SandVert* v = &g.v[(size_t)(g.bk[i].first + k) * 3];
        const float ax = v[1].x - v[0].x, az = v[1].z - v[0].z, bx2 = v[2].x - v[0].x, bz2 = v[2].z - v[0].z;
        const float det = ax * bz2 - az * bx2;
        if (fabsf(det) < 1e-6f)
            continue;
        const float px = x - v[0].x, pz = z - v[0].z;
        const float s1 = (px * bz2 - pz * bx2) / det, s2 = (ax * pz - az * px) / det;
        if (s1 < 0.0f || s2 < 0.0f || s1 + s2 > 1.0f)
            continue;
        *y = v[0].y + (v[1].y - v[0].y) * s1 + (v[2].y - v[0].y) * s2;
        return 1;
    }
    return 0;
}

/* how much of the day's sun there is for the motes to catch: all of it from half past six to half past five, none by night
 * (lit by the moon as by the sun, and glowing a little of their own, they hung over the oases at night as fireflies) */
static float mote_day(const GfxScene* s)
{
    const float m = s->vana_minute;
    if (m <= 0.0f)
        return 1.0f - saturatef(s->night);
    return saturatef((m - 330.0f) / 60.0f) * saturatef((1110.0f - m) / 60.0f);
}

/* motes: fine dust hanging in the air before the camera, all through what it sees out to some 12 yalms (round the camera
 * alone they hung at its own height: against the sky, where none shows), drifting slowly with the wind; the pixel function
 * lights each by how far toward the sun it lies from here (sand.glow; outdoors, where the sand is) */
static void air_mote_spawn(float dt, const GfxScene* s, const float* vpm)
{
    static float owed;
    const float day = mote_day(s);
    if (!(g.set.glow > 0.0f) || g.indoors > 0.5f || day < 0.02f)
    {
        owed = 0.0f;
        return;
    }
    owed = fminf(owed + dt * 150.0f * fminf(g.set.glow, 2.0f) * day, 12.0f);
    const float* vw = s->view;
    const float r[3] = { vw[0], vw[4], vw[8] };
    float f[3] = { vw[2], vw[6], vw[10] }, probe[3], scr[3];
    for (int c = 0; c < 3; ++c)
        probe[c] = g.cam[c] + f[c];
    if (!air_screen(vpm, vw, s, probe, scr)) /* (the view's z runs away from the eye or toward it: whichever is before it) */
        f[0] = -f[0], f[1] = -f[1], f[2] = -f[2];
    const float tx = s->proj[0] != 0.0f ? 1.1f / fabsf(s->proj[0]) : 1.0f;
    const float wx = cosf(g.wind_dir) * g.wind, wz = sinf(g.wind_dir) * g.wind;
    for (; owed >= 1.0f; owed -= 1.0f)
    {
        AirPart* q = air_new();
        if (!q)
            return;
        /* just over the sand before the camera (the sand's own height there): against the dunes they show, where one hanging
         * at any height is mostly against the sky's glare */
        float gy;
        const float gd = 3.0f + 19.0f * sqrtf(air_rand()), gx = (air_rand() * 2.0f - 1.0f) * tx * gd;
        const float px = g.cam[0] + f[0] * gd + r[0] * gx, pz = g.cam[2] + f[2] * gd + r[2] * gx;
        if (!air_sand_height(px, pz, &gy)) /* (over sand alone: it is the sand's dust) */
        {
            --g_air.n;
            continue;
        }
        q->p[0] = px, q->p[1] = gy - 0.08f - 1.5f * air_rand() * air_rand(), q->p[2] = pz;
        /* (slow: a speck that crosses the screen is smeared away by the upscaler) */
        q->v[0] = wx * (0.3f + 0.3f * air_rand()) + (air_rand() - 0.5f) * 0.12f, q->v[1] = (air_rand() - 0.5f) * 0.08f;
        q->v[2] = wz * (0.3f + 0.3f * air_rand()) + (air_rand() - 0.5f) * 0.12f;
        memcpy(q->ground, q->p, 12);
        q->life = 3.5f + 3.5f * air_rand(), q->age = 0.0f;
        q->size = 0.006f + 0.008f * air_rand(), q->alpha = 0.7f + 0.3f * air_rand(), q->seed = air_rand();
        q->kind = AIR_MOTE;
    }
}

/* grit and small debris on a strong wind (wind, gales, dust and sand storms): tumbling past the camera low over the ground */
static void air_grit_spawn(float dt)
{
    static float owed;
    if (!(g.set.drift > 0.0f) || g.wind < 0.45f)
    {
        owed = 0.0f;
        return;
    }
    owed += dt * 90.0f * g.set.drift * (g.wind - 0.45f);
    const float wx = cosf(g.wind_dir), wz = sinf(g.wind_dir);
    for (; owed >= 1.0f; owed -= 1.0f)
    {
        AirPart* q = air_new();
        if (!q)
            return;
        /* upwind of the camera, so it comes past */
        q->p[0] = g.cam[0] + (air_rand() - 0.5f) * 30.0f - wx * 10.0f, q->p[2] = g.cam[2] + (air_rand() - 0.5f) * 30.0f - wz * 10.0f;
        q->p[1] = g.cam[1] + 1.5f - air_rand() * 3.5f;
        const float sp = (5.0f + 4.0f * air_rand()) * g.wind;
        q->v[0] = wx * sp, q->v[1] = (air_rand() - 0.5f) * 0.8f, q->v[2] = wz * sp;
        memcpy(q->ground, q->p, 12);
        q->life = 2.0f + 2.0f * air_rand(), q->age = 0.0f;
        q->size = 0.012f + 0.03f * air_rand(), q->alpha = 0.9f, q->seed = air_rand();
        q->kind = AIR_GRIT;
    }
}

/* a zone whose sand is a shore, with the sea round it: Valkurm Dunes (103). The storm's wall stands on a ring round the zone's
 * sand (sand.c), out over the sea there, and its haze lies over the water: neither is drawn, the dust blowing past is */
static int sand_shore(void)
{
    return g.zone == 103;
}

/* how much of the storm's wall stands on the horizon upwind (outdoors, where there's sand, not a shore): rising over some 10 s
 * as a dust or sand storm comes, sinking as it goes; a dust storm's is some 6 tenths the height of a sand storm's */
static float storm_amount(float dt)
{
    float now = g_air.storm;
    const int on = g.indoors <= 0.5f && g.set.drift > 0.0f && (g.weather == 8 || g.weather == 9) && !sand_shore();
    const float k = fminf(dt / 4.0f, 1.0f);
    now += ((on ? 1.0f : 0.0f) - now) * k;
    if (on)
        g_air.storm_size += ((g.weather == 9 ? 1.0f : 0.6f) - g_air.storm_size) * (now < 0.05f ? 1.0f : k);
    return now;
}

static void air_step(float dt)
{
    const float wx = cosf(g.wind_dir) * g.wind, wz = sinf(g.wind_dir) * g.wind;
    unsigned k = 0;
    for (unsigned i = 0; i < g_air.n; ++i)
    {
        AirPart* q = &g_air.part[i];
        q->age += dt;
        if (q->kind == AIR_GRAIN)
        {
            q->v[1] += 9.0f * dt; /* (down is +y) */
            q->v[0] += (wx * 1.5f - q->v[0]) * dt * 0.8f, q->v[2] += (wz * 1.5f - q->v[2]) * dt * 0.8f;
        }
        else if (q->kind == AIR_DUST)
        {
            q->v[0] += (wx * 1.2f - q->v[0]) * dt * 1.5f, q->v[2] += (wz * 1.2f - q->v[2]) * dt * 1.5f;
            q->v[1] *= 1.0f - dt * 0.9f;
            q->size += dt * (0.6f + 0.3f * q->seed); /* (a plume swells as it thins) */
        }
        else if (q->kind == AIR_GRIT)
            q->v[1] += (0.8f + 0.6f * sinf(q->age * 7.0f + q->seed * 20.0f)) * dt; /* (tumbling, settling slowly) */
        else if (q->kind == AIR_MOTE)
            q->v[1] += 0.12f * sinf(q->age * 1.7f + q->seed * 30.0f) * dt; /* (hanging, wandering) */
        else
        {
            q->v[1] += 0.35f * dt; /* (rising off the crest, then sinking as it thins) */
            q->size += dt * 0.35f;
        }
        for (int c = 0; c < 3; ++c)
            q->p[c] += q->v[c] * dt;
        const int landed = q->kind == AIR_GRAIN && q->v[1] > 0.0f && q->p[1] > q->ground[1] + 0.01f;
        if (q->age < q->life && !landed)
            g_air.part[k++] = *q;
    }
    g_air.n = k;
}

/* a world point to the scene's target, in pixels, and its view z (0 behind the camera) */
static int air_screen(const float* vpm, const float* view, const GfxScene* s, const float* p, float out[3])
{
    const float x = p[0] * vpm[0] + p[1] * vpm[4] + p[2] * vpm[8] + vpm[12];
    const float y = p[0] * vpm[1] + p[1] * vpm[5] + p[2] * vpm[9] + vpm[13];
    const float w = p[0] * vpm[3] + p[1] * vpm[7] + p[2] * vpm[11] + vpm[15];
    if (!(w > 1e-3f))
        return 0;
    out[0] = (float)s->vp[0] + (x / w * 0.5f + 0.5f) * (float)s->vp[2];
    out[1] = (float)s->vp[1] + (0.5f - y / w * 0.5f) * (float)s->vp[3];
    out[2] = p[0] * view[2] + p[1] * view[6] + p[2] * view[10] + view[14];
    return 1;
}

/* one particle's quad, 6 corners: a grain, a puff or a mote square to the camera (right r, up u), a wisp or a sheet long along
 * its motion. t1.w: a puff's share of the sun's light through it (fwd); a wisp's, a sheet's and a mote's seed (its fraction)
 * with that share in 31 steps (its whole part); the others' seed */
static unsigned air_quad(AirVert* o, const AirPart* q, const float* r, const float* u, const float* gs, float fade, float fwd)
{
    float A[3], B[3];
    float ha = q->size, hb = ha;
    if (q->kind == AIR_DRIFT || q->kind == AIR_SHEET)
    {
        const float vl = sqrtf(q->v[0] * q->v[0] + q->v[2] * q->v[2]);
        A[0] = q->v[0] / fmaxf(vl, 1e-4f), A[1] = 0.0f, A[2] = q->v[2] / fmaxf(vl, 1e-4f);
        /* across: the camera's up and right, whichever lies most across the wind, so a wisp is never seen edge on */
        const float ur = fabsf(r[0] * A[0] + r[2] * A[2]);
        const float* across = ur < 0.7f ? r : u;
        const float d = across[0] * A[0] + across[1] * A[1] + across[2] * A[2];
        B[0] = across[0] - A[0] * d, B[1] = across[1] - A[1] * d, B[2] = across[2] - A[2] * d;
        const float bl = sqrtf(B[0] * B[0] + B[1] * B[1] + B[2] * B[2]);
        for (int c = 0; c < 3; ++c)
            B[c] /= fmaxf(bl, 1e-4f);
        hb = q->size * (q->kind == AIR_SHEET ? 0.3f : 0.12f);
    }
    else
        memcpy(A, r, 12), memcpy(B, u, 12);
    const float life = q->age / fmaxf(q->life, 1e-3f);
    const float a = q->alpha * fade * (q->kind == AIR_GRAIN ? 1.0f - sq(life) : sinf(3.1415927f * saturatef(life)));
    static const float cu[6] = { -1, 1, 1, -1, 1, -1 }, cv[6] = { -1, -1, 1, -1, 1, 1 };
    for (int k = 0; k < 6; ++k)
    {
        AirVert* v = &o[k];
        v->x = q->p[0] + A[0] * ha * cu[k] + B[0] * hb * cv[k];
        v->y = q->p[1] + A[1] * ha * cu[k] + B[1] * hb * cv[k];
        v->z = q->p[2] + A[2] * ha * cu[k] + B[2] * hb * cv[k];
        v->u = cu[k], v->v = cv[k], v->a = a, v->kind = (float)q->kind;
        v->gx = gs[0], v->gy = gs[1], v->gz = gs[2];
        v->s = q->kind == AIR_DUST ? fwd : q->kind == AIR_GRAIN || q->kind == AIR_GRIT ? q->seed : floorf(fwd * 31.0f) + q->seed * 0.99f;
    }
    return 6;
}

/* nv corners of g_air.vb drawn with the grains' pixel function, by the surface's draw (its uniforms and copies carried over) */
static void air_submit(const GfxDraw* surface, GfxTex* cc, GfxTex* dc, unsigned nv)
{
    static GfxDraw d;
    d = *surface;
    d.fs.sand = 3;
    d.tex[4] = NULL, d.tex[5] = NULL, d.tex[6] = cc, d.tex[7] = dc;
    d.fs.st[4].tex = d.fs.st[5].tex = 0;
    d.vs.el[GFX_R_TEXCOORD0] = (GfxElem){ 1, 0, GFX_FLOAT4, 0 };
    d.vs.el[GFX_R_TEXCOORD0 + 1] = (GfxElem){ 1, 0, GFX_FLOAT4, 0 };
    d.vs.el[GFX_R_TEXCOORD0 + 2] = (GfxElem){ 0, 0, 0, 0 };
    d.vs.ntex = 2;
    d.u.offset[GFX_R_POSITION] = (int32_t)offsetof(AirVert, x);
    d.u.offset[GFX_R_TEXCOORD0] = (int32_t)offsetof(AirVert, u);
    d.u.offset[GFX_R_TEXCOORD0 + 1] = (int32_t)offsetof(AirVert, gx);
    d.u.stride[0] = (int32_t)sizeof(AirVert);
    d.buf[0] = NULL, d.buf_off[0] = 0;
    d.data[0] = g_air.vb, d.size[0] = nv * (uint32_t)sizeof(AirVert);
    d.prim = GFX_TRIANGLELIST, d.count = nv / 3;
    d.pipe.blend = 1, d.pipe.src = 5 /* SRCALPHA */, d.pipe.dst = 6 /* INVSRCALPHA */, d.pipe.op = 1;
    /* hidden by what the scene's depth has in front (the characters too: the copies may be of the world before them) */
    d.depth.zenable = 1, d.depth.zwrite = 0, d.depth.zfunc = 4 /* LESSEQUAL */;
    gfx_draw(&d);
}

/* the particles moved, new wisps added, and all drawn over the scene (the surface's draw d's uniforms and copies carried over) */
static void air_draw(const GfxScene* s, const float* rinv, GfxTex* cc, GfxTex* dc, uint32_t w, uint32_t h, const GfxDraw* surface)
{
    (void)rinv;
    (void)w;
    (void)h;
    air_drift_spawn(g.dt);
    if (g.zone == 114 || g.zone == 125 || g.zone == 128 || g.zone == 247 || g.zone == 113 || g.wind > 0.4f) /* (the deserts, any storm) */
        air_ground_spawn(g.dt);
    air_grit_spawn(g.dt);
    if (s->sun_dir[3] != 0.0f)
        air_mote_spawn(g.dt, s, surface->u.wvp);
    air_step(g.dt);
    g_air.storm = storm_amount(g.dt);
    if (!g_air.n)
        return;
    if (!g_air.vb && !(g_air.vb = (AirVert*)malloc(sizeof(AirVert) * 6 * AIR_MOST)))
        return;
    const float* vw = s->view;
    const float r[3] = { vw[0], vw[4], vw[8] }, u[3] = { vw[1], vw[5], vw[9] };
    const float pxy = 2.0f / (fabsf(s->proj[5]) * (float)(s->vp[3] ? s->vp[3] : 1)); /* yalms a pixel at a yalm's depth */
    unsigned nv = 0;
    for (unsigned i = 0; i < g_air.n; ++i)
    {
        AirPart q = g_air.part[i];
        float gs[3], ps[3];
        if (!air_screen(surface->u.wvp, vw, s, q.ground, gs) || !air_screen(surface->u.wvp, vw, s, q.p, ps))
            continue;
        if (q.kind == AIR_GRAIN || q.kind == AIR_GRIT) /* never under about a pixel and a half: a grain thrown far is a speck, not nothing */
            q.size = fmaxf(q.size, 0.75f * pxy * fabsf(ps[2]));
        float fade = 1.0f - saturatef((fabsf(ps[2]) - 35.0f) / 20.0f);
        if (q.kind == AIR_MOTE) /* a soft glint some pixels across (a pixel's speck never outlasts the upscaler); within 2 yalms out
                                 * of focus, a disc several times that and fainter */
        {
            const float nearby = saturatef(1.0f - fabsf(ps[2]) / 2.0f);
            q.size = fmaxf(q.size, (2.5f + 9.0f * q.seed * q.seed) * pxy * fabsf(ps[2])) * (1.0f + 3.0f * nearby);
            fade = fminf(g.set.glow, 2.0f) * mote_day(s) * saturatef(1.8f - fabsf(ps[2]) / 14.0f) *
                   saturatef(fabsf(ps[2]) / 0.35f) * (1.0f - 0.6f * nearby);
        }
        /* the sun behind the puff, from here: how far it lies toward the sun (y up) */
        const float dv[3] = { q.p[0] - g.cam[0], -(q.p[1] - g.cam[1]), q.p[2] - g.cam[2] };
        const float dl = sqrtf(dv[0] * dv[0] + dv[1] * dv[1] + dv[2] * dv[2]);
        const float* L = surface->u.texm[0];
        const float fwd = dl > 1e-3f ? sq(saturatef((dv[0] * L[0] + dv[1] * L[1] + dv[2] * L[2]) / dl)) : 0.0f;
        if (fade > 0.0f)
            nv += air_quad(&g_air.vb[nv], &q, r, u, gs, fade, fwd);
    }
    if (!nv)
        return;
    air_submit(surface, cc, dc, nv);
}

/* ---- the heat's shimmer ---- */

/* how hot the place is for the shimmer: the deserts and the dry lands by them by day, any zone in a hot spell or a heat wave */
static float shimmer_heat(const GfxScene* s, const SandEnv* env)
{
    float heat = 0.0f;
    switch (g.zone)
    {
    case 114: case 125: /* the Altepa deserts */
    case 128:           /* the Valley of Sorrows */
    case 247:           /* Rabao */
        heat = 1.0f;
        break;
    case 113: /* Cape Teriggan */
        heat = 0.6f;
        break;
    default: break;
    }
    if (env->weather == 4 || env->weather == 5)
        heat = fmaxf(heat, env->weather == 5 ? 1.3f : 1.0f);
    if (env->weather >= 6 && env->weather <= 7) /* rain, squall */
        heat = 0.0f;
    const float m = s->vana_minute;
    const float day = m <= 0.0f ? 0.6f : saturatef((m - 7.0f * 60.0f) / 90.0f) * saturatef((17.5f * 60.0f - m) / 90.0f);
    return heat * day * (1.0f - saturatef(env->indoors + s->inside));
}

/* the characters the heat rises off, as rectangles on the screen for the shimmer (gfx_hlsl_sand.h k_sand_shimmer): the nearest 4
 * within 25 yalms of the camera, each the top of its head (x, y), half its width and its height, in pixels */
static void heat_rects(const GfxScene* s, float* m3)
{
    float vpm[16];
    mat_mul(vpm, s->view, s->proj);
    float best[4][5];
    int n = 0;
    for (unsigned i = 0; i < g.nchars; ++i)
    {
        const float* c = g.chars[i];
        const float d2 = sq(c[0] - g.cam[0]) + sq(c[2] - g.cam[2]);
        if (c[3] < 0.0f || d2 > 25.0f * 25.0f)
            continue;
        const float tall = 2.0f * (c[3] > 0.25f ? clampf(c[3] / 0.5f, 0.8f, 3.0f) : 1.0f);
        const float feet[3] = { c[0], c[1], c[2] }, head[3] = { c[0], c[1] - tall, c[2] };
        float f[3], h[3];
        if (!air_screen(vpm, s->view, s, feet, f) || !air_screen(vpm, s->view, s, head, h) || f[1] - h[1] < 4.0f)
            continue;
        int at = n < 4 ? n++ : -1;
        if (at < 0) /* (four kept: this one in place of the farthest of them, if it's nearer) */
        {
            int far = 0;
            for (int k = 1; k < 4; ++k)
                far = best[k][4] > best[far][4] ? k : far;
            if (!(d2 < best[far][4]))
                continue;
            at = far;
        }
        best[at][0] = h[0], best[at][1] = h[1], best[at][2] = 0.3f * (f[1] - h[1]), best[at][3] = f[1] - h[1], best[at][4] = d2;
    }
    for (int k = 0; k < 4; ++k)
        for (int j = 0; j < 4; ++j)
            m3[k * 4 + j] = k < n ? best[k][j] : 0.0f;
}

/* the desert's haze: as hot as the place, more in a dust or sand storm (not on a shore), less by night (the sun's own colour
 * fades with it) */
static float haze_amount(const GfxScene* s, const SandEnv* env)
{
    const float storm = sand_shore() ? 0.0f : env->weather == 8 ? 0.6f : env->weather == 9 ? 1.2f : 0.0f;
    const float place = g.zone == 114 || g.zone == 125 || g.zone == 128 || g.zone == 247 ? 1.0f : g.zone == 113 ? 0.6f : 0.0f;
    return g.set.haze * fmaxf(place, storm > 0.0f ? 0.5f : 0.0f) * (1.0f + storm) * (1.0f - 0.6f * saturatef(s->night)) *
        (1.0f - saturatef(env->indoors + s->inside));
}

static void shimmer_pass(GfxTex* color, GfxTex* depth, const GfxScene* s, const SandEnv* env, int surfaced)
{
    const float heat = shimmer_heat(s, env) * g.set.shimmer, haze = haze_amount(s, env);
    const float storm = surfaced ? g_air.storm : 0.0f; /* (the wall while the sand's own pass runs: its amount is that pass's) */
    if (heat < 0.02f && haze < 0.02f && storm < 0.01f && !g_tw.ndrawn && !twister_held())
        return;
    GfxTex *cc = NULL, *dc = NULL;
    uint32_t w = 0, h = 0;
    float rinv[9], cam[3];
    if (!view_invert(s->view, cam, rinv) || !gfx_scene_snapshot2(color, &cc, &dc, &w, &h) || !cc || !dc)
        return;
    gfx_set_targets(color, 0, 0, depth);
    static GfxDraw d;
    memset(&d, 0, sizeof d);
    const float x0 = (float)s->vp[0], y0 = (float)s->vp[1], x1 = x0 + (float)s->vp[2], y1 = y0 + (float)s->vp[3];
    static float v[6][4];
    const float q[6][2] = { { x0, y0 }, { x1, y0 }, { x1, y1 }, { x0, y0 }, { x1, y1 }, { x0, y1 } };
    for (int i = 0; i < 6; ++i)
        v[i][0] = q[i][0], v[i][1] = q[i][1], v[i][2] = 0.5f, v[i][3] = 1.0f;
    d.vs.el[GFX_R_POSITION] = (GfxElem){ 1, 0, GFX_FLOAT4, 0 };
    d.vs.rhw = 1, d.vs.centered = 1;
    d.u.stride[0] = 16;
    d.data[0] = v, d.size[0] = sizeof v;
    d.prim = GFX_TRIANGLELIST, d.count = 2;
    for (int i = 0; i < 4; ++i)
        d.u.vp[i] = (float)s->vp[i], d.u.mat_d[i] = d.u.tfactor[i] = 1.0f;
    memcpy(d.vp, s->vp, sizeof d.vp);
    d.u.params2[2] = s->proj[0] != 0.0f ? 1.0f / s->proj[0] : 0.0f, d.u.params2[3] = s->proj[5] != 0.0f ? 1.0f / s->proj[5] : 0.0f;
    d.cull = 1, d.fill = 3;
    d.fs.sand = 2, d.fs.nstages = 8;
    d.tex[6] = cc, d.tex[7] = dc;
    d.fs.st[6].tex = d.fs.st[7].tex = 1, d.fs.st[6].ncoord = d.fs.st[7].ncoord = 2;
    d.samp[6] = (GfxSampler){ 3, 3, 3, 2, 2, 0, 1, 0, 0, 0, { 0, 0 }, 0 };
    d.samp[7] = (GfxSampler){ 3, 3, 3, 1, 1, 0, 1, 0, 0, 0, { 0, 0 }, 0 };
    d.pipe.write_mask = 0x7;
    float* a = d.u.texm[0];
    for (int i = 0; i < 9; ++i)
        a[i] = rinv[i];
    a[9] = g.time, a[10] = heat < 0.02f ? 0.0f : heat, a[11] = (float)s->vp[3];
    a[12] = storm < 0.01f ? 0.0f : storm, a[13] = g.wind_dir + 3.1415927f; /* the storm's wall: how much, and the way upwind */
    a[14] = g.storm_t, a[15] = g_air.storm_size; /* (the storm's own time: its billows', the twisters' churn) */
    if (heat >= 0.02f)
        heat_rects(s, d.u.texm[3]);
    /* the height fog the composite lays after this pass, as it last had it (none: all 0): the wall and the twisters are drawn
     * with it taken off beforehand, so they come out of it as drawn (gfx_hlsl_sand.h sd_hfog, k_sand_twister) */
    if (!gfx_height_fog(d.u.texm[4]))
        memset(d.u.texm[4], 0, sizeof d.u.texm[4]);
    float* hb = d.u.texm[1];
    float L[3] = { 0.0f, 1.0f, 0.0f };
    if (s->sun_dir[3] != 0.0f)
        for (int c3 = 0; c3 < 3; ++c3)
            L[c3] = s->sun_dir[0] * rinv[c3] + s->sun_dir[1] * rinv[3 + c3] + s->sun_dir[2] * rinv[6 + c3];
    const float ll = sqrtf(L[0] * L[0] + L[1] * L[1] + L[2] * L[2]);
    hb[0] = L[0] / fmaxf(ll, 1e-6f), hb[1] = -L[1] / fmaxf(ll, 1e-6f), hb[2] = L[2] / fmaxf(ll, 1e-6f);
    hb[3] = s->sun_dir[3] != 0.0f ? lum(s->sun_color) : 0.0f;
    /* the haze's colour: the fog's, warmed toward a sand's, as bright as the light */
    const float li = 0.35f + 0.65f * fminf(lum(s->ambient) + lum(s->sun_color) * 0.6f, 1.0f);
    hb[4] = (0.3f * s->fogcolor[0] + 0.7f * 0.96f) * li, hb[5] = (0.3f * s->fogcolor[1] + 0.7f * 0.76f) * li;
    hb[6] = (0.3f * s->fogcolor[2] + 0.7f * 0.52f) * li, hb[7] = haze;
    hb[8] = s->sun_color[0], hb[9] = s->sun_color[1], hb[10] = s->sun_color[2];
    hb[12] = s->ambient[0], hb[13] = s->ambient[1], hb[14] = s->ambient[2], hb[15] = s->night;
    twister_update(cam, rinv, g.dt);
    twister_uniforms(&d);
    d.u.texm[2][8] = cam[0], d.u.texm[2][9] = -cam[1], d.u.texm[2][10] = cam[2]; /* (the camera, y up: the twisters' rays start there) */
    /* (the storm's ring, y up: the wall stands on it, sd_wallhit; with none, 100 yalms round the player) */
    const float* at = g.ring[3] > 0.0f ? g.ring : s->focus[3] != 0.0f ? s->focus : cam;
    d.u.texm[2][12] = at[0], d.u.texm[2][13] = -at[1], d.u.texm[2][14] = at[2], d.u.texm[2][15] = g.ring[3] > 0.0f ? g.ring[3] : 100.0f;
    depth_values(&d, s, w, h, d.u.texm[2]);
    gfx_draw(&d);
}
