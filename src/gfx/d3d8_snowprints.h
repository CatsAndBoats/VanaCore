/* The prints characters leave in VanaCore's settling snow, and the paths they wear in it ([graphics] weather.snow.prints,
 * weather.snow.paths; d3d8_snowfall.h): where a player, an NPC or a monster walks over the coat, each step presses a print
 * into it, which the snow fills in again over weather.snow.prints.fill seconds; and each step wears the snow under it a
 * little, so that where many go the coat grows thin and the ground shows through, until the snow has lain untrodden for
 * weather.snow.paths.fill seconds. Here the two maps and who walks; Direct3D 12's composite reads them where it lays the coat
 * (gfx_d3d12_snowprints_hlsl.h), so both show only where snow lies: none under a roof, none on bare ground. Direct3D 11 has
 * no coat and none of this runs there (gfx_scene_snow_prints says so).
 *   - a map (SpMap): n cells a side, the world laid over it as a torus (a cell is the world's cell & n - 1), so nothing moves
 *     as the camera does. The prints' is fine and small (SP_N cells of SP_CELL: 51 yalms, read within 24 of a point ahead of
 *     the camera, SP_AHEAD), the paths' coarse and wide (SPP_N of SPP_CELL: 128 yalms, read within 58), its coarseness the
 *     blur a path wants. A cell: red what it holds (a print's height about 128, or how worn from 0), green the tick it was
 *     last written at, blue the height it lies at (an eighth of a yalm, wrapped: a print under a bridge is none on the
 *     bridge), alpha which lap of the torus it is of (a cell written a map's width away is nobody's here). Nothing is faded
 *     on the CPU: the composite takes a cell's age from its tick, SP_LIFE ticks to the fill time; a few rows a frame are gone
 *     over for cells whose time has passed (sp_sweep), before the tick comes round;
 *   - a print is drawn into its map once, soft-edged (a sole pressed in, a low rim of what it pushed aside, each texel taken
 *     at four points), and only its square is uploaded. It keeps its depth a while and goes faster at the end (1 - t squared:
 *     "stayed longer, faded out slower");
 *   - a step's wear is a soft disc added to what the cells hold now (SP_TREAD of the whole, SP_TREAD_R yalms): one runner
 *     leaves next to nothing, a way a dozen have taken is bare. It fades evenly. Only a player's step wears: an NPC pacing
 *     its few yalms wore a bare strip of its own, and a monster, a pet or a trust wears none either (they leave prints);
 *   - who: each character near the player (g_chars) is followed from frame to frame by where it stands, as the coat's own
 *     follows them. Only what this game has seen walk: nothing of before the player came, or of beyond the 60 yalms
 *     characters are known within;
 *   - when and where: as its model's feet land. The lowest vertices of a moving character's draws are kept each frame
 *     (snowprints_character_draw: its feet, as the game skinned them) and gathered into feet; a foot is down once its heel
 *     (its hindmost vertex along the way it goes) stands still in the world from one frame to the next, as the character
 *     goes on past it, and each is followed while it stays down: one that wasn't the frame before has landed, and its
 *     print is made then, its heel at the foot's. (Made every stride walked, under the middle of the character, a print
 *     showed before the foot came down; made once a foot was within a hair of the lowest its feet had been, it showed
 *     as the foot left: the lowest was the toe pushing off.)
 *     By the stride still, left and right in turn at its side of the way it goes, for a character whose feet aren't read:
 *     one not drawn, far from what is shown, or whose model lifts none (after SP_WAIT strides without a landing).
 * d3d8_snowfall.h includes this and calls snowprints_pass from snowfall_pass. It is no file of its own. */
#pragma once

#define SP_N 1024       /* the prints' map: cells a side (1 << SP_SHIFT) */
#define SP_SHIFT 10
#define SP_CELL 0.05f   /* ... yalms a cell: 51.2 yalms across */
#define SPP_N 512       /* the paths' map */
#define SPP_SHIFT 9
#define SPP_CELL 0.25f  /* ... 128 yalms across */
#define SP_FMT 21u      /* D3DFMT_A8R8G8B8: red what the cell holds, green its tick, blue the height it lies at, alpha its lap */
#define SP_LIFE 120     /* ticks a cell lasts: the fill time (under 256 less the sweep's round) */
#define SP_STAMPS 12    /* prints made a frame at most */
#define SP_STRIDE 0.75f /* yalms between a Hume-sized character's prints */
#define SP_AHEAD 14.0f  /* yalms along the camera's look to the middle of what the composite shows (snowfall_pass) */
#define SP_RIM 0.3f     /* how high the rim round a print stands, of its depth */
#define SP_TREAD 0.05f  /* how much a step wears the snow under it, of all the way to bare */
#define SP_TREAD_R 0.7f /* ... and how far round it, yalms */
#define SP_PTS 160      /* the lowest vertices kept of a character, for its feet */
#define SP_BAND 0.10f   /* how far up from its lowest point a model's vertices are kept, yalms */
#define SP_STILL 0.5f   /* a heel is down when it has moved less than this share of the way the character went in the frame */
#define SP_STILL_MIN 0.025f /* ... or than this many yalms (a Hume's foot; a slow frame's step is small) */
#define SP_FEET 4       /* feet followed on the ground at once (a quadruped's) */
#define SP_HOLD 4       /* frames a foot is still followed after it was last seen down */
#define SP_WAIT 3.0f    /* strides a character whose feet are read goes without a landing before its print is made by the stride */
#define SP_READ 12      /* frames a character's feet are still read after it last moved */
#define SP_NEAR 28.0f   /* yalms of the shown middle within which feet are read (the prints show within 24) */

typedef struct SpMap
{
    int n, shift;  /* cells a side, a power of two */
    float cell;    /* yalms a cell */
    uint32_t zero; /* red with nothing there: 128 the prints' (a height about it), 0 the paths' */
    int ease;      /* 1: a cell keeps what it holds a while and goes faster at the end (1 - t squared); 0 evenly */
    uint32_t* px;  /* the map as the texture holds it; none until somebody walks */
    GfxTex* tex;
    int whole;     /* the texture wants all of it (new, or the map made anew) */
    uint8_t row_used[SP_N];
    double clock;  /* in ticks */
    float owed;    /* rows the sweep owes */
    int row;       /* ... and its next */
} SpMap;
static SpMap g_sp_prints = { SP_N, SP_SHIFT, SP_CELL, 128u, 1 }, g_sp_paths = { SPP_N, SPP_SHIFT, SPP_CELL, 0u, 0 };

typedef struct
{
    float x, y, z; /* where it stood last frame (y the height) */
    float walked;  /* yalms since its last stride: the wear's, and the prints' of one whose feet aren't read */
    uint8_t side;  /* which foot is next, by the stride */
    uint8_t byfeet; /* its last print was a foot's landing (and at first: the next is waited for, SP_WAIT strides) */
    uint8_t still; /* frames since it last moved, to 255 */
    uint8_t fon[SP_FEET]; /* its feet on the ground, followed: the frames each is still kept, 0 none */
    float fx[SP_FEET], fz[SP_FEET]; /* ... and where each one's heel is */
    uint8_t nh;    /* its feet last frame, down or not */
    float hx[SP_FEET], hz[SP_FEET]; /* ... and their heels, to say which stand still */
    float gx, gz;  /* the way it last went */
    float dry;     /* yalms since its last print */
    float can;     /* landings' prints it may still make: one more every third of a stride, so that nothing pours them out */
} SpChar;

/* a character's model this frame, by its place in g_chars: its lowest point (y is down) and its vertices within SP_BAND of it */
typedef struct SpPts
{
    float ymax;
    uint16_t n;
    float p[SP_PTS][3];
} SpPts;

typedef struct SpFoot
{
    float x, z;   /* the middle of what its model has low */
    int n;        /* ... and how many vertices that is */
    float a0, b0, b1; /* its hindmost along the way it goes, and its sides across it, from where the character stands */
    float hx, hz; /* its heel in the world: the hindmost, midway between its sides */
} SpFoot;

static struct
{
    uint64_t last_ns;
    int zone;
    SpChar who[256];
    int nwho;
    uint32_t made; /* prints made, for the watch */
    uint32_t landed; /* ... and those of them that were a foot's landing */
    uint8_t player[256]; /* which of g_chars are players (d3d8_set_character_players): only they wear a path */
    uint8_t read[256];   /* ... and whose feet the next frame's draws are read for: moving, near what is shown */
    int feet;            /* any is */
    float cx, cz;        /* the middle of what is shown */
} g_sp;
static SpPts g_sp_pts[256];

void d3d8_set_character_players(const unsigned char* players, unsigned count)
{
    memset(g_sp.player, 0, sizeof g_sp.player);
    if (players && count)
        memcpy(g_sp.player, players, count < 256 ? count : 256);
}

static float sp_smooth(float a, float b, float x)
{
    const float t = x <= a ? 0.0f : x >= b ? 1.0f : (x - a) / (b - a);
    return t * t * (3.0f - 2.0f * t);
}

static uint32_t sp_lap(const SpMap* m, int ix, int iz) { return (uint32_t)(((ix >> m->shift) & 15) | (((iz >> m->shift) & 15) << 4)); }

/* what a cell holds now, in red's units about the map's zero: none of another lap's, less by its age */
static float sp_value(const SpMap* m, uint32_t t, uint32_t lap, unsigned tick)
{
    const unsigned age = (tick - ((t >> 8) & 255u)) & 255u;
    if ((t >> 24) != lap || age >= SP_LIFE)
        return 0.0f;
    const float a = (float)age / SP_LIFE;
    return ((float)((t >> 16) & 255u) - (float)m->zero) * (1.0f - (m->ease ? a * a : a));
}

static void sp_drop(SpMap* m)
{
    free(m->px), m->px = NULL;
}

/* the device lost (d3d8_device_lost): the textures made again from the maps */
static void snowprints_lost(void)
{
    gfx_tex_destroy(g_sp_prints.tex), g_sp_prints.tex = NULL, g_sp_prints.whole = 1;
    gfx_tex_destroy(g_sp_paths.tex), g_sp_paths.tex = NULL, g_sp_paths.whole = 1;
}

static int sp_make(SpMap* m)
{
    if (!m->px)
    {
        m->px = (uint32_t*)malloc((size_t)m->n * m->n * sizeof(uint32_t));
        if (!m->px)
            return 0;
        for (int i = 0; i < m->n * m->n; ++i)
            m->px[i] = m->zero << 16;
        memset(m->row_used, 0, sizeof m->row_used);
        m->whole = 1, m->owed = 0.0f, m->row = 0;
    }
    if (!m->tex)
        m->tex = gfx_tex_create(GFX_TEX_2D, SP_FMT, (uint32_t)m->n, (uint32_t)m->n, 1, GFX_USE_SAMPLE), m->whole = 1;
    return m->tex != NULL;
}

/* a square of a map to its texture, cut where it goes round the torus */
static void sp_upload(const SpMap* m, int x0, int z0, int w, int h)
{
    const int mx = x0 & (m->n - 1), mz = z0 & (m->n - 1);
    const int w0 = mx + w > m->n ? m->n - mx : w, h0 = mz + h > m->n ? m->n - mz : h;
    for (int part = 0; part < 4; ++part)
    {
        const int ax = (part & 1) ? 0 : mx, aw = (part & 1) ? w - w0 : w0, az = (part & 2) ? 0 : mz, ah = (part & 2) ? h - h0 : h0;
        if (aw > 0 && ah > 0)
            gfx_tex_upload_rect(m->tex, 0, 0, (uint32_t)ax, (uint32_t)az, (uint32_t)aw, (uint32_t)ah, m->px + (size_t)az * m->n + ax, (uint32_t)m->n * 4);
    }
}

/* a print's height at (u along the sole, v across it; yalms from its middle): -1 where the sole pressed, up to SP_RIM in the
 * rim round it, 0 beyond; *w how much of what lay there it takes the place of. a, b the sole's half length and half width */
static float sp_shape(float u, float v, float a, float b, float* w)
{
    v /= 1.0f + 0.22f * fminf(fmaxf(u / a, -1.5f), 1.5f); /* wider at the toes than at the heel */
    const float e = sqrtf(u * u / (a * a) + v * v / (b * b)), g = sqrtf(u * u / (a * a * a * a) + v * v / (b * b * b * b));
    const float d = e > 1e-3f ? (e - 1.0f) * e / g : -b; /* yalms outside the sole's edge, about */
    const float soft = 0.9f * b;
    *w = 1.0f - sp_smooth(1.0f * soft, 1.6f * soft, d);
    return SP_RIM * sp_smooth(0.0f, 0.45f * soft, d) * (1.0f - sp_smooth(0.45f * soft, 1.4f * soft, d)) - (1.0f - sp_smooth(-0.6f * soft, 0.15f * soft, d));
}

/* a print at (x, z), height y, the sole along (fx, fz), `s` times a Hume's, `depth` 0 to 1 */
static void sp_stamp(float x, float y, float z, float fx, float fz, float s, float depth, unsigned tick)
{
    SpMap* m = &g_sp_prints;
    const float a = 0.15f * s, b = 0.068f * s, reach = a + 1.8f * b + SP_CELL;
    const int x0 = (int)floorf((x - reach) / SP_CELL), x1 = (int)floorf((x + reach) / SP_CELL);
    const int z0 = (int)floorf((z - reach) / SP_CELL), z1 = (int)floorf((z + reach) / SP_CELL);
    const uint32_t low = ((tick & 255u) << 8) | (uint32_t)((int)floorf(y * 8.0f) & 255);
    for (int iz = z0; iz <= z1; ++iz)
    {
        m->row_used[iz & (SP_N - 1)] = 1;
        for (int ix = x0; ix <= x1; ++ix)
        {
            float h = 0.0f, w = 0.0f;
            for (int k = 0; k < 4; ++k)
            {
                const float dx = ((float)ix + 0.25f + 0.5f * (float)(k & 1)) * SP_CELL - x, dz = ((float)iz + 0.25f + 0.5f * (float)(k >> 1)) * SP_CELL - z;
                float wk;
                h += sp_shape(dx * fx + dz * fz, dz * fx - dx * fz, a, b, &wk), w += wk;
            }
            if (w <= 0.016f)
                continue;
            uint32_t* t = &m->px[(size_t)(iz & (SP_N - 1)) * SP_N + (ix & (SP_N - 1))];
            const uint32_t lap = sp_lap(m, ix, iz);
            const float was = sp_value(m, *t, lap, tick);
            const int v = 128 + (int)floorf(was + (h * 0.25f * 127.0f * depth - was) * (w * 0.25f) + 0.5f);
            *t = (lap << 24) | ((uint32_t)(v < 1 ? 1 : v > 255 ? 255 : v) << 16) | low;
        }
    }
    ++g_sp.made;
    if (!m->whole)
        sp_upload(m, x0, z0, x1 - x0 + 1, z1 - z0 + 1);
}

/* a step's wear round (x, z), height y: `amount` of the whole at its middle, falling off to r yalms */
static void sp_tread(float x, float y, float z, float r, float amount, unsigned tick)
{
    SpMap* m = &g_sp_paths;
    const int x0 = (int)floorf((x - r) / SPP_CELL), x1 = (int)floorf((x + r) / SPP_CELL);
    const int z0 = (int)floorf((z - r) / SPP_CELL), z1 = (int)floorf((z + r) / SPP_CELL);
    const uint32_t low = ((tick & 255u) << 8) | (uint32_t)((int)floorf(y * 8.0f) & 255);
    for (int iz = z0; iz <= z1; ++iz)
    {
        m->row_used[iz & (SPP_N - 1)] = 1;
        for (int ix = x0; ix <= x1; ++ix)
        {
            const float dx = ((float)ix + 0.5f) * SPP_CELL - x, dz = ((float)iz + 0.5f) * SPP_CELL - z;
            const float w = 1.0f - sp_smooth(0.3f * r, r, sqrtf(dx * dx + dz * dz));
            if (w <= 0.0f)
                continue;
            uint32_t* t = &m->px[(size_t)(iz & (SPP_N - 1)) * SPP_N + (ix & (SPP_N - 1))];
            const uint32_t lap = sp_lap(m, ix, iz);
            const int v = (int)floorf(sp_value(m, *t, lap, tick) + amount * 255.0f * w + 0.5f);
            *t = (lap << 24) | ((uint32_t)(v > 255 ? 255 : v) << 16) | low;
        }
    }
    if (!m->whole)
        sp_upload(m, x0, z0, x1 - x0 + 1, z1 - z0 + 1);
}

/* ---- the feet, from the models ---- */

static void sp_pts_reset(void)
{
    for (int i = 0; i < 256; ++i)
        g_sp_pts[i].n = 0, g_sp_pts[i].ymax = -1e30f;
}

/* `count` vertices of a draw of the character standing at c (their positions `step` bytes apart): those in the band over its
 * model's lowest are kept, and the ones a new lowest leaves above the band let go */
static void sp_gather(SpPts* P, const float* c, const uint8_t* v, uint32_t step, uint32_t count)
{
    for (count = count > 6000 ? 6000 : count; count; --count, v += step)
    {
        float q[3];
        memcpy(q, v, sizeof q);
        const float dx = q[0] - c[0], dz = q[2] - c[2];
        /* (not: no number, far from where it stands, above the band, half a yalm under the ground it stands on) */
        if (!(dx * dx + dz * dz <= 1.44f) || !(q[1] >= P->ymax - SP_BAND) || q[1] > c[1] + 0.5f)
            continue;
        if (q[1] > P->ymax)
        {
            unsigned kept = 0;
            P->ymax = q[1];
            for (unsigned k = 0; k < P->n; ++k)
                if (P->p[k][1] >= P->ymax - SP_BAND)
                    memmove(P->p[kept++], P->p[k], sizeof q);
            P->n = (uint16_t)kept;
        }
        if (P->n < SP_PTS)
            memcpy(P->p[P->n++], q, sizeof q);
    }
}

/* A character's draw, before it goes out (character_draw_hooks, d3d8_chars.h): its lowest vertices kept for the frame's
 * prints, while the character it is of (the nearest to its first vertex) is one whose feet are read */
static void snowprints_character_draw(const GfxDraw* d)
{
    const GfxElem* el = &d->vs.el[GFX_R_POSITION];
    if (!g_sp.feet || !el->used || el->stream >= GFX_NSTREAMS || (el->type != GFX_FLOAT3 && el->type != GFX_FLOAT4))
        return;
    const uint8_t* v = (const uint8_t*)d->cpu[el->stream];
    const uint32_t size = d->cpu_size[el->stream], step = (uint32_t)d->u.stride[el->stream], at = (uint32_t)d->u.offset[GFX_R_POSITION];
    if (!v || !step || size < at + 12)
        return;
    if (gfx_now_ns() - g_sp.last_ns > 500000000ull) /* (the pass has stopped: nothing is read for it) */
    {
        g_sp.feet = 0;
        return;
    }
    float first[3], best = 2.6f * 2.6f;
    int who = -1;
    memcpy(first, v + at, sizeof first);
    for (unsigned i = 0; i < g_nchars; ++i)
    {
        const float dx = g_chars[i][0] - first[0], dz = g_chars[i][2] - first[2];
        if (g_chars[i][3] >= 0.0f && dx * dx + dz * dz < best)
            best = dx * dx + dz * dz, who = (int)i;
    }
    if (who >= 0 && g_sp.read[who])
        sp_gather(&g_sp_pts[who], g_chars[who], v + at, step, (size - at - 12) / step + 1);
}

/* The feet a character's model has low this frame: its vertices kept (sp_gather) gathered into up to SP_FEET feet r apart,
 * each with its heel (ft[].hx, hz) along the way it goes (go). Returns how many, -1 if its model wasn't read */
static int sp_feet(const SpPts* P, const float* c, const float* go, float r, SpFoot* ft)
{
    if (P->n < 6 || fabsf(P->ymax - c[1]) > 0.6f)
        return -1;
    int n = 0;
    for (unsigned k = 0; k < P->n; ++k)
    {
        const float* q = P->p[k];
        int j = 0;
        while (j < n && (q[0] - ft[j].x) * (q[0] - ft[j].x) + (q[2] - ft[j].z) * (q[2] - ft[j].z) > r * r)
            ++j;
        if (j == SP_FEET)
            continue;
        const float rx = q[0] - c[0], rz = q[2] - c[2], a = rx * go[0] + rz * go[1], b = rz * go[0] - rx * go[1];
        if (j == n)
            ft[n].x = q[0], ft[n].z = q[2], ft[n].n = 0, ft[n].a0 = a, ft[n].b0 = ft[n].b1 = b, ++n;
        ++ft[j].n;
        ft[j].x += (q[0] - ft[j].x) / (float)ft[j].n, ft[j].z += (q[2] - ft[j].z) / (float)ft[j].n;
        ft[j].a0 = fminf(ft[j].a0, a), ft[j].b0 = fminf(ft[j].b0, b), ft[j].b1 = fmaxf(ft[j].b1, b);
    }
    for (int j = 0; j < n; ++j)
    {
        const float b = 0.5f * (ft[j].b0 + ft[j].b1);
        ft[j].hx = c[0] + go[0] * ft[j].a0 - go[1] * b, ft[j].hz = c[2] + go[1] * ft[j].a0 + go[0] * b;
    }
    return n;
}

/* which of the feet stand still: a heel within `still` yalms of one of last frame's (e->hx, hz); and this frame's kept for
 * the next. The rest are moved to the end of ft; returns how many are down */
static int sp_down(SpChar* e, SpFoot* ft, int n, float still)
{
    int down = 0;
    float hx[SP_FEET] = { 0.0f }, hz[SP_FEET] = { 0.0f };
    for (int k = 0; k < n; ++k)
    {
        hx[k] = ft[k].hx, hz[k] = ft[k].hz;
        int on = 0;
        for (int j = 0; j < e->nh && !on; ++j)
            on = (ft[k].hx - e->hx[j]) * (ft[k].hx - e->hx[j]) + (ft[k].hz - e->hz[j]) * (ft[k].hz - e->hz[j]) <= still * still;
        if (on)
        {
            const SpFoot t = ft[down];
            ft[down++] = ft[k], ft[k] = t;
        }
    }
    e->nh = (uint8_t)n;
    memcpy(e->hx, hx, sizeof(float) * (size_t)n), memcpy(e->hz, hz, sizeof(float) * (size_t)n);
    return down;
}

/* The feet down against those followed from the frames before (by their heels): one within r of a foot followed is that foot,
 * moved on with it; another has just landed (its bit in the answer) and is followed from here. A foot followed is let go
 * SP_HOLD frames after it was last seen */
static unsigned sp_landed(SpChar* e, const SpFoot* ft, int n, float r)
{
    unsigned landed = 0, seen = 0;
    for (int k = 0; k < n; ++k)
    {
        int j = -1, spare = -1;
        for (int q = 0; q < SP_FEET && j < 0 && ft[k].n >= 3; ++q)
        {
            if ((seen >> q) & 1)
                continue;
            const float dx = e->fx[q] - ft[k].hx, dz = e->fz[q] - ft[k].hz;
            if (e->fon[q] && dx * dx + dz * dz <= r * r)
                j = q;
            else if (spare < 0 || e->fon[q] < e->fon[spare])
                spare = q;
        }
        if (j < 0 && spare >= 0)
            j = spare, landed |= 1u << k;
        if (j >= 0)
            e->fx[j] = ft[k].hx, e->fz[j] = ft[k].hz, e->fon[j] = SP_HOLD, seen |= 1u << j;
    }
    for (int q = 0; q < SP_FEET; ++q)
        if (!((seen >> q) & 1) && e->fon[q])
            --e->fon[q];
    return landed;
}

/* a print at (x, z), height y: the sole along the way it goes, the toes turned out a little to its side (sd 1 or -1) */
static void sp_print(float x, float y, float z, const float* go, float sd, float s, float depth, unsigned tick)
{
    const float co = 0.9903f, si = 0.1392f * sd;
    sp_stamp(x, y, z, go[0] * co - go[1] * si, go[1] * co + go[0] * si, s, depth, tick);
}

/* A character's prints for the frame (the i-th of g_chars, d yalms on, its feet s times a Hume's): one for each foot its
 * model has put down (sp_feet, sp_down, sp_landed), its heel at the foot's, as many as it may (e->can); or by the stride,
 * at its side of the way it goes, for one whose model isn't read - not drawn, far off, long still - or has put no foot
 * down in SP_WAIT strides (a model with none to lift). Returns how many it made (a map is made at its first print) */
static int sp_step(unsigned i, SpChar* e, float d, float s, float depth, unsigned tick)
{
    if (!(d > 1e-4f)) /* (a frame it didn't move in says nothing of its feet: they're followed on as they were) */
        return 0;
    const float stride = SP_STRIDE * s, r = 0.34f * s, go[2] = { e->gx, e->gz };
    SpFoot ft[SP_FEET] = { { 0.0f, 0.0f, 0 } };
    const int nf = sp_feet(&g_sp_pts[i], g_chars[i], go, r, ft);
    const int down = nf > 0 ? sp_down(e, ft, nf, fmaxf(SP_STILL_MIN * s, SP_STILL * d)) : 0;
    if (nf <= 0)
        e->nh = 0;
    int made = 0;
    const unsigned landed = sp_landed(e, ft, down, r);
    for (int k = 0; k < down; ++k)
    {
        if (!((landed >> k) & 1) || e->can < 1.0f || (go[0] == 0.0f && go[1] == 0.0f) || !sp_make(&g_sp_prints))
            continue;
        const float a = 0.15f * s * 0.9f; /* (the print's middle: half a sole ahead of the heel) */
        sp_print(ft[k].hx + go[0] * a, e->y, ft[k].hz + go[1] * a, go, ft[k].b0 + ft[k].b1 < 0.0f ? -1.0f : 1.0f, s, depth, tick);
        e->can -= 1.0f, e->byfeet = 1, e->dry = 0.0f, ++made, ++g_sp.landed;
    }
    if (!made && e->dry >= stride * (nf >= 0 && e->byfeet ? SP_WAIT : 1.0f) && sp_make(&g_sp_prints))
    {
        e->side ^= 1;
        const float sd = e->side ? 1.0f : -1.0f;
        sp_print(e->x - go[1] * sd * 0.07f * s, e->y, e->z + go[0] * sd * 0.07f * s, go, sd, s, depth, tick);
        e->byfeet = 0, e->dry = 0.0f, made = 1;
    }
    return made;
}

/* who of the last frame's the character standing at c is: the one at its place in the list (n) nearly always, else the
 * first of them within a yalm and a half; *d how far it has gone since. NULL: nobody */
static const SpChar* sp_find(int n, const float* c, float* d)
{
    const SpChar* p = NULL;
    float best = 1.5f * 1.5f;
    if (n < g_sp.nwho)
    {
        const float dx = g_sp.who[n].x - c[0], dz = g_sp.who[n].z - c[2], d2 = dx * dx + dz * dz;
        if (d2 < 0.25f)
            best = d2, p = &g_sp.who[n];
    }
    for (int j = 0; !p && j < g_sp.nwho; ++j)
    {
        const float dx = g_sp.who[j].x - c[0], dz = g_sp.who[j].z - c[2], d2 = dx * dx + dz * dz;
        if (d2 < best)
            best = d2, p = &g_sp.who[j];
    }
    *d = sqrtf(best);
    return p;
}

/* each character near the player moved on a frame: found again by where it stood (sp_find), its prints made as its feet
 * land (sp_step; depth 0: none) and, each stride it has walked (by its size), the snow worn under a player (wear 0: not);
 * tick, wtick the two maps' */
static void sp_walk(float depth, float wear, unsigned tick, unsigned wtick)
{
    static SpChar now[256];
    int n = 0, stamps = 0;
    memset(g_sp.read, 0, sizeof g_sp.read);
    for (unsigned i = 0; i < g_nchars; ++i)
    {
        const float* c = g_chars[i];
        if (c[3] < 0.0f) /* a fixture */
            continue;
        float d = 0.0f;
        const SpChar* p = sp_find(n, c, &d);
        SpChar e = { c[0], c[1], c[2], 0.0f, (uint8_t)(i & 1), 1, 255 };
        e.can = 2.0f;
        if (p)
        {
            /* its feet against a Hume's, from its hitbox (a Tarutaru's 0.3, a Hume's 0.4, a Galka's 0.8; 0 not known) */
            const float hb = c[3] > 0.0f ? c[3] : 0.4f, s = hb < 0.4f ? fmaxf(hb / 0.4f, 0.6f) : fminf(1.0f + 0.9f * (hb - 0.4f), 2.5f);
            const float stride = SP_STRIDE * s, px = p->x, pz = p->z;
            e = *p, e.x = c[0], e.y = c[1], e.z = c[2];
            if (d > 1e-4f)
            {
                e.gx = (e.x - px) / d, e.gz = (e.z - pz) / d, e.walked += d, e.dry += d;
                e.can = fminf(e.can + d / (0.3f * stride), (float)SP_FEET);
            }
            e.still = (uint8_t)(d > 0.005f ? 0 : e.still < 255 ? e.still + 1 : 255);
            g_sp.read[i] = (uint8_t)(depth > 0.0f && e.still < SP_READ && fabsf(e.x - g_sp.cx) < SP_NEAR && fabsf(e.z - g_sp.cz) < SP_NEAR);
            if (depth > 0.0f && stamps < SP_STAMPS)
                stamps += sp_step(i, &e, d, s, depth, tick);
            if (e.walked >= stride && d > 1e-4f)
            {
                e.walked = e.walked - stride < stride ? e.walked - stride : 0.0f;
                if (stamps < SP_STAMPS && wear > 0.0f && g_sp.player[i] && sp_make(&g_sp_paths))
                    sp_tread(e.x, e.y, e.z, SP_TREAD_R * fminf(s, 1.5f), wear, wtick), ++stamps;
            }
        }
        now[n++] = e;
    }
    memcpy(g_sp.who, now, sizeof(SpChar) * (size_t)n), g_sp.nwho = n;
    g_sp.feet = depth > 0.0f;
    sp_pts_reset(); /* (this frame's models are spent: the next frame's draws bring new) */
}

/* `rows` of a map gone over: a cell whose time has passed, or another lap's (cx, cz the shown middle's cell: a cell is its
 * world's cell within half the map of it), is emptied, before its tick comes round and it shows again */
static void sp_sweep(SpMap* m, int rows, int cx, int cz, unsigned tick)
{
    const int n = m->n, bx = cx - n / 2, bz = cz - n / 2;
    for (; rows > 0; --rows, m->row = (m->row + 1) & (n - 1))
    {
        const int r = m->row;
        if (!m->row_used[r])
            continue;
        uint32_t* t = m->px + (size_t)r * n;
        const int iz = bz + ((r - bz) & (n - 1));
        int kept = 0, changed = 0;
        for (int c = 0; c < n; ++c)
        {
            if (((t[c] >> 16) & 255u) == m->zero)
                continue;
            const uint32_t lap = sp_lap(m, bx + ((c - bx) & (n - 1)), iz);
            if ((t[c] >> 24) == lap && ((tick - ((t[c] >> 8) & 255u)) & 255u) < SP_LIFE)
                kept = 1;
            else
                t[c] = (lap << 24) | (m->zero << 16), changed = 1;
        }
        m->row_used[r] = (uint8_t)kept;
        if (changed && !m->whole)
            gfx_tex_upload_rect(m->tex, 0, 0, 0, (uint32_t)r, (uint32_t)n, 1, t, (uint32_t)n * 4);
    }
}

/* a map's upkeep for the frame (dt seconds; `fill` seconds a cell lasts; (cx, cz) the shown middle): its sweep, and all of it
 * to a new texture. Returns the texture with anything in it, else NULL: the composite reads nine cells of a map handed
 * over at every pixel of snow near the camera */
static GfxTex* sp_keep(SpMap* m, float dt, float fill, float cx, float cz, unsigned tick)
{
    if (!m->px || !m->tex)
        return NULL; /* nobody has walked yet */
    m->owed += dt * (float)m->n / (0.4f * fill);
    const int rows = m->owed > 64.0f ? 64 : (int)m->owed;
    m->owed -= (float)rows;
    sp_sweep(m, rows, (int)floorf(cx / m->cell), (int)floorf(cz / m->cell), tick);
    if (m->whole)
    {
        for (int r = 0; r < m->n; r += 64) /* (in strips: 4 MB at once is more than the upload ring is asked for elsewhere) */
            gfx_tex_upload_rect(m->tex, 0, 0, 0, (uint32_t)r, (uint32_t)m->n, 64, m->px + (size_t)r * m->n, (uint32_t)m->n * 4);
        m->whole = 0;
    }
    return memchr(m->row_used, 1, (size_t)m->n) ? m->tex : NULL;
}

/* From snowfall_pass, each scene: the prints and the paths moved on and handed to the back end. (cx, cz) the middle of what
 * is shown, in the world; `world` how far the coat has built there, 0 none (and the maps are let go) */
static void snowprints_pass(float cx, float cz, float world)
{
    const uint64_t ns = gfx_now_ns();
    double dt = g_sp.last_ns ? (double)(ns - g_sp.last_ns) * 1e-9 : 0.0;
    g_sp.last_ns = ns;
    if (dt > 0.25 || g_rain_set.freeze)
        dt = 0.0;
    const float deep = saturate_f(g_wx_set.prints), worn = saturate_f(g_wx_set.paths);
    const int gone = g_rain_zone != g_sp.zone || !(world > 0.0f) || !(deep + worn > 0.0f) || !gfx_scene_snow_prints(NULL, NULL, NULL);
    if (gone || !(deep > 0.0f))
        sp_drop(&g_sp_prints);
    if (gone || !(worn > 0.0f))
        sp_drop(&g_sp_paths);
    if (gone)
    {
        g_sp.zone = g_rain_zone, g_sp.nwho = 0, g_sp.feet = 0;
        return;
    }
    g_sp.cx = cx, g_sp.cz = cz;
    const float fill = fminf(fmaxf(g_wx_set.prints_fill, 5.0f), 3600.0f), wfill = fminf(fmaxf(g_wx_set.paths_fill, 30.0f), 7200.0f);
    g_sp_prints.clock += dt * SP_LIFE / fill, g_sp_paths.clock += dt * SP_LIFE / wfill;
    const unsigned tick = (unsigned)fmod(g_sp_prints.clock, 256.0), wtick = (unsigned)fmod(g_sp_paths.clock, 256.0);
    /* no print in a dusting, and nothing worn: the coat lies whole on level ground from about two thirds built (snow_lies) */
    const float built = sp_smooth(0.3f, 0.7f, world);
    sp_walk(deep * built, worn > 0.0f ? SP_TREAD * built : 0.0f, tick, wtick);
    GfxTex* prints = sp_keep(&g_sp_prints, (float)dt, fill, cx, cz, tick);
    GfxTex* paths = sp_keep(&g_sp_paths, (float)dt, wfill, cx, cz, wtick);
    const float at[5] = { cx, cz, (float)fmod(g_sp_prints.clock, 256.0), (float)fmod(g_sp_paths.clock, 256.0), worn };
    if (prints || paths)
        gfx_scene_snow_prints(prints, paths, at);
    gfx_watch_value("snow: prints made", (float)g_sp.made);
    gfx_watch_value("snow: prints by a foot landing", (float)g_sp.landed);
}
