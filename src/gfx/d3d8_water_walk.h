/* d3d8_water_walk.h: an include unit of d3d8_water.h (in its scope: g_water_set, g_scene, g_chars, g_water_rects, sea_level,
 * grass_floor_near, water_affine_inv). The ripples characters make walking through VanaCore's water (water.walk; /vana's
 * "Character & NPC ripples"): players, NPCs and monsters alike.
 *   One sheet of water round the camera, WW_N cells of WW_CELL a side, moved on by the wave equation 60 times a second: each
 * character presses a hollow into it where it stands and lets it go where it stood, and the water does the rest - rings going out
 * from a slow step, a wake behind a run, two of them passing through each other. So the cost is the sheet's, not the
 * characters': a crowd's is a few hundred cells more each. It's worked out by a helper thread (gfx_job), only as far as there are
 * waves, and not at all while the water is still.
 *   - water.walk.size: how broad the hollow is, and with it how long and how high the waves are; longer ones go faster;
 *   - water.walk.distance: how many yalms they go before they've died away;
 *   - water.walk.smooth: how much of the short waves is smoothed out of them;
 *   - who: those of g_chars (no fixtures) within the sheet that stand in water: the footsteps' water under their feet (the
 *     collision's deep 9 or shallow 8), or a sheet or the sea over them; none so deep that nothing reaches the surface.
 * The surface's slopes go up as a V8U8 texture, which the water's pixel function adds to its own (gfx_hlsl_water_walk.h) */
#pragma once

#include <emmintrin.h>

#define WW_N 384             /* cells a side */
#define WW_CELL 0.12f        /* yalms a cell: 46 yalms across */
#define WW_STEP (1.0f / 60.0f)
#define WW_STEPS 4           /* steps a job at most (15 frames a second; slower than that and the ripples are too) */
#define WW_EDGE 28           /* cells from the sheet's edge over which waves are taken off, or they'd come back from it */
#define WW_SHIFT 16          /* cells the middle goes before the sheet is moved after it */
#define WW_AHEAD 12.0f       /* yalms along the camera's look to the middle */
#define WW_MOVES 128         /* characters moving in water at once */
#define WW_SLOPE 0.6f        /* the slope the texture's 8 bits reach (gfx_hlsl_water_walk.h reads it so) */
#define WW_LEAST 2e-5f       /* yalms: less than this is still water */
#define WW_FMT 60u           /* D3DFMT_V8U8 */

/* a character from where the job before left it to where it is now: the hollow's middle and depth at both, and its radius */
typedef struct WwMove
{
    float x0, z0, a0, x1, z1, a1, r;
} WwMove;

typedef struct WwChar
{
    float x, y, z;  /* where it stood at the last job */
    float a;        /* the hollow it made then */
    float walked;   /* yalms, for its stride */
} WwChar;

static struct
{
    float *h, *v;                /* the water's height and how fast it rises, the helper thread's while its job is at work */
    int8_t* px;                  /* its slopes, x and z, as the texture has them */
    GfxTex* tex;
    GfxJob job;
    WwMove move[WW_MOVES];       /* the job's: who, how many steps, how many cells the sheet goes, the settings' numbers */
    int nmove, steps, go_x, go_z;
    float speed, back, damp, soft;
    int x0, z0, x1, z1;          /* the cells with waves in them (x1, z1 past the last; x0 >= x1: none) */
    int px0, pz0, px1, pz1;      /* ... and those px has any in */
    int up[4];                   /* what of px the job changed */
    int job_ox, job_oz;          /* the sheet's corner, in cells of the world: the job's, and the texture's */
    int ox, oz;
    int stirred, shown;          /* the sheet, and the texture, have waves in them */
    float edge[WW_N];
    WwChar who[256];
    int nwho;
    int zone, placed;
    float owed;
    uint64_t last_ns;
    uint32_t frame;
} g_ww;

/* ---- the helper thread's ---- */

/* a hollow `a` deep at (x, z) in the sheet's cells, r cells in radius, into the height (a under 0: taken out again) */
static void ww_press(float x, float z, float r, float a)
{
    int x0 = (int)ceilf(x - r), x1 = (int)floorf(x + r), z0 = (int)ceilf(z - r), z1 = (int)floorf(z + r);
    x0 = x0 < 1 ? 1 : x0, z0 = z0 < 1 ? 1 : z0, x1 = x1 > WW_N - 2 ? WW_N - 2 : x1, z1 = z1 > WW_N - 2 ? WW_N - 2 : z1;
    if (x0 > x1 || z0 > z1)
        return;
    const float k = 1.0f / (r * r);
    for (int j = z0; j <= z1; ++j)
        for (int i = x0; i <= x1; ++i)
        {
            const float w = 1.0f - (((float)i - x) * ((float)i - x) + ((float)j - z) * ((float)j - z)) * k;
            if (w > 0.0f)
                g_ww.h[j * WW_N + i] -= a * w * w;
        }
    if (g_ww.x0 >= g_ww.x1)
        g_ww.x0 = x0, g_ww.x1 = x1 + 1, g_ww.z0 = z0, g_ww.z1 = z1 + 1;
    g_ww.x0 = x0 < g_ww.x0 ? x0 : g_ww.x0, g_ww.x1 = x1 + 1 > g_ww.x1 ? x1 + 1 : g_ww.x1;
    g_ww.z0 = z0 < g_ww.z0 ? z0 : g_ww.z0, g_ww.z1 = z1 + 1 > g_ww.z1 ? z1 + 1 : g_ww.z1;
}

/* the sheet moved go_x, go_z cells over the world, what comes in at its edge still */
static void ww_go(void)
{
    const int gx = g_ww.go_x, gz = g_ww.go_z;
    if (!gx && !gz)
        return;
    if (gx > -WW_N && gx < WW_N && gz > -WW_N && gz < WW_N && g_ww.x0 < g_ww.x1)
    {
        const int from = gx > 0 ? gx : 0, to = gx > 0 ? 0 : -gx, n = WW_N - (gx > 0 ? gx : -gx);
        for (int f = 0; f < 2; ++f)
        {
            float* m = f ? g_ww.v : g_ww.h;
            for (int k = 0; k < WW_N; ++k)
            {
                const int j = gz > 0 ? k : WW_N - 1 - k, s = j + gz; /* (from the side it goes to: a row is read before it's written) */
                float* d = m + (size_t)j * WW_N;
                if (s < 0 || s >= WW_N)
                {
                    memset(d, 0, WW_N * sizeof *d);
                    continue;
                }
                memmove(d + to, m + (size_t)s * WW_N + from, (size_t)n * sizeof *d);
                memset(gx > 0 ? d + n : d, 0, (size_t)(WW_N - n) * sizeof *d);
            }
        }
        g_ww.x0 -= gx, g_ww.x1 -= gx, g_ww.z0 -= gz, g_ww.z1 -= gz;
        g_ww.x0 = g_ww.x0 < 1 ? 1 : g_ww.x0, g_ww.z0 = g_ww.z0 < 1 ? 1 : g_ww.z0;
        g_ww.x1 = g_ww.x1 > WW_N - 1 ? WW_N - 1 : g_ww.x1, g_ww.z1 = g_ww.z1 > WW_N - 1 ? WW_N - 1 : g_ww.z1;
        if (g_ww.x0 < g_ww.x1 && g_ww.z0 < g_ww.z1)
            return;
    }
    memset(g_ww.h, 0, (size_t)WW_N * WW_N * sizeof(float)), memset(g_ww.v, 0, (size_t)WW_N * WW_N * sizeof(float));
    g_ww.x0 = g_ww.x1 = g_ww.z0 = g_ww.z1 = 0;
}

/* One step of the wave equation over the cells with waves and one more each way. The pull on a cell is its eight neighbours'
 * (the sides' 4 parts, the corners' 1, over 6: with the sides alone a small ring came out square) */
static void ww_step(void)
{
    if (g_ww.x0 >= g_ww.x1)
        return;
    const int x0 = g_ww.x0 > 1 ? g_ww.x0 - 1 : 1, x1 = g_ww.x1 < WW_N - 1 ? g_ww.x1 + 1 : WW_N - 1;
    const int z0 = g_ww.z0 > 1 ? g_ww.z0 - 1 : 1, z1 = g_ww.z1 < WW_N - 1 ? g_ww.z1 + 1 : WW_N - 1;
    static float was[2][WW_N]; /* the row above and this one as they were before the step */
    float *up = was[0], *mid = was[1];
    const __m128 k4 = _mm_set1_ps(4.0f / 6.0f), k1 = _mm_set1_ps(1.0f / 6.0f), k20 = _mm_set1_ps(20.0f / 6.0f);
    const __m128 pull = _mm_set1_ps(g_ww.speed), dt = _mm_set1_ps(WW_STEP), soft = _mm_set1_ps(g_ww.soft), back = _mm_set1_ps(g_ww.back);
    memcpy(up, g_ww.h + (size_t)(z0 - 1) * WW_N, sizeof was[0]);
    for (int j = z0; j < z1; ++j)
    {
        float *h = g_ww.h + (size_t)j * WW_N, *v = g_ww.v + (size_t)j * WW_N;
        const float* dn = h + WW_N;
        const float hold = g_ww.damp * g_ww.edge[j];
        const __m128 keep = _mm_set1_ps(hold);
        memcpy(mid, h, sizeof was[0]);
        int i = x0;
        for (; i + 4 <= x1; i += 4)
        {
            const __m128 c = _mm_loadu_ps(mid + i);
            const __m128 side = _mm_add_ps(_mm_add_ps(_mm_loadu_ps(mid + i - 1), _mm_loadu_ps(mid + i + 1)), _mm_add_ps(_mm_loadu_ps(up + i), _mm_loadu_ps(dn + i)));
            const __m128 corner = _mm_add_ps(_mm_add_ps(_mm_loadu_ps(up + i - 1), _mm_loadu_ps(up + i + 1)), _mm_add_ps(_mm_loadu_ps(dn + i - 1), _mm_loadu_ps(dn + i + 1)));
            const __m128 lap = _mm_sub_ps(_mm_add_ps(_mm_mul_ps(side, k4), _mm_mul_ps(corner, k1)), _mm_mul_ps(c, k20));
            const __m128 e = _mm_mul_ps(keep, _mm_loadu_ps(g_ww.edge + i));
            const __m128 nv = _mm_mul_ps(_mm_add_ps(_mm_loadu_ps(v + i), _mm_sub_ps(_mm_mul_ps(lap, pull), _mm_mul_ps(c, back))), e);
            _mm_storeu_ps(v + i, nv);
            _mm_storeu_ps(h + i, _mm_add_ps(_mm_mul_ps(c, e), _mm_add_ps(_mm_mul_ps(nv, dt), _mm_mul_ps(lap, soft))));
        }
        for (; i < x1; ++i)
        {
            const float lap = ((mid[i - 1] + mid[i + 1] + up[i] + dn[i]) * 4.0f + up[i - 1] + up[i + 1] + dn[i - 1] + dn[i + 1] - 20.0f * mid[i]) / 6.0f;
            const float e = hold * g_ww.edge[i];
            v[i] = (v[i] + lap * g_ww.speed - mid[i] * g_ww.back) * e;
            h[i] = mid[i] * e + v[i] * WW_STEP + lap * g_ww.soft;
        }
        float* t = up;
        up = mid, mid = t;
    }
    g_ww.x0 = x0, g_ww.x1 = x1, g_ww.z0 = z0, g_ww.z1 = z1;
}

/* the box with waves drawn in to where there are any, what's left out of it made still */
static void ww_trim(void)
{
    if (g_ww.x0 >= g_ww.x1)
        return;
    int x0 = g_ww.x1, x1 = g_ww.x0, z0 = g_ww.z1, z1 = g_ww.z0;
    for (int j = g_ww.z0; j < g_ww.z1; ++j)
    {
        const float *h = g_ww.h + (size_t)j * WW_N, *v = g_ww.v + (size_t)j * WW_N;
        int a = g_ww.x0, b = g_ww.x1;
        while (a < b && fabsf(h[a]) < WW_LEAST && fabsf(v[a]) < 10.0f * WW_LEAST)
            ++a;
        if (a == b)
            continue;
        while (fabsf(h[b - 1]) < WW_LEAST && fabsf(v[b - 1]) < 10.0f * WW_LEAST)
            --b;
        x0 = a < x0 ? a : x0, x1 = b > x1 ? b : x1, z0 = j < z0 ? j : z0, z1 = j + 1;
    }
    for (int j = g_ww.z0; j < g_ww.z1; ++j)
    {
        float *h = g_ww.h + (size_t)j * WW_N, *v = g_ww.v + (size_t)j * WW_N;
        const int none = j < z0 || j >= z1, a = none ? g_ww.x1 : x0, b = none ? g_ww.x1 : x1;
        memset(h + g_ww.x0, 0, (size_t)(a - g_ww.x0) * sizeof *h), memset(v + g_ww.x0, 0, (size_t)(a - g_ww.x0) * sizeof *v);
        memset(h + b, 0, (size_t)(g_ww.x1 - b) * sizeof *h), memset(v + b, 0, (size_t)(g_ww.x1 - b) * sizeof *v);
    }
    g_ww.x0 = x0, g_ww.x1 = x1, g_ww.z0 = z0, g_ww.z1 = z1;
    if (x0 >= x1)
        g_ww.x0 = g_ww.x1 = g_ww.z0 = g_ww.z1 = 0;
}

/* the slopes of the cells with waves (and one round them) into px, those it had before made still; up what changed */
static void ww_slopes(void)
{
    const int any = g_ww.x0 < g_ww.x1, moved = g_ww.go_x || g_ww.go_z;
    const int x0 = any ? g_ww.x0 - 1 : 0, x1 = any ? g_ww.x1 + 1 : 0, z0 = any ? g_ww.z0 - 1 : 0, z1 = any ? g_ww.z1 + 1 : 0;
    for (int j = g_ww.pz0; j < g_ww.pz1; ++j)
        memset(g_ww.px + ((size_t)j * WW_N + g_ww.px0) * 2, 0, (size_t)(g_ww.px1 - g_ww.px0) * 2);
    const __m128 k = _mm_set1_ps(127.0f / (WW_SLOPE * 2.0f * WW_CELL));
    for (int j = z0 < 1 ? 1 : z0; j < z1 && j < WW_N - 1; ++j)
    {
        const float* h = g_ww.h + (size_t)j * WW_N;
        int8_t* p = g_ww.px + (size_t)j * WW_N * 2;
        const int from = x0 < 1 ? 1 : x0, to = x1 < WW_N - 1 ? x1 : WW_N - 1;
        for (int i = from; i < to; i += 4)
        {
            const int at = i + 4 <= to ? i : to - 4 > 1 ? to - 4 : 1; /* (the last four again where the row isn't fours) */
            const __m128 sx = _mm_mul_ps(_mm_sub_ps(_mm_loadu_ps(h + at + 1), _mm_loadu_ps(h + at - 1)), k);
            const __m128 sz = _mm_mul_ps(_mm_sub_ps(_mm_loadu_ps(h + at + WW_N), _mm_loadu_ps(h + at - WW_N)), k);
            const __m128i xz = _mm_packs_epi32(_mm_cvtps_epi32(sx), _mm_cvtps_epi32(sz)); /* x0 x1 x2 x3 z0 z1 z2 z3, 16 bits each */
            const __m128i b = _mm_packs_epi16(xz, xz);                                     /* ... 8 bits */
            _mm_storel_epi64((__m128i*)(p + at * 2), _mm_unpacklo_epi8(b, _mm_srli_si128(b, 4)));
        }
    }
    const int had = g_ww.px0 < g_ww.px1;
    int* u = g_ww.up;
    if (moved && (any || had)) /* (every cell is another place's) */
        u[0] = u[1] = 0, u[2] = u[3] = WW_N;
    else
    {
        u[0] = any ? x0 : g_ww.px0, u[1] = any ? z0 : g_ww.pz0, u[2] = any ? x1 : g_ww.px1, u[3] = any ? z1 : g_ww.pz1;
        if (any && had)
        {
            u[0] = u[0] < g_ww.px0 ? u[0] : g_ww.px0, u[1] = u[1] < g_ww.pz0 ? u[1] : g_ww.pz0;
            u[2] = u[2] > g_ww.px1 ? u[2] : g_ww.px1, u[3] = u[3] > g_ww.pz1 ? u[3] : g_ww.pz1;
        }
    }
    g_ww.px0 = x0, g_ww.px1 = x1, g_ww.pz0 = z0, g_ww.pz1 = z1;
}

static void ww_run(void* arg)
{
    (void)arg;
    const unsigned mode = _mm_getcsr();
    _mm_setcsr(mode | 0x8040u); /* (numbers next to nothing taken for nothing: they'd slow the sums at a wave's front) */
    ww_go();
    const float ox = (float)g_ww.job_ox, oz = (float)g_ww.job_oz;
    for (int s = 0; s < g_ww.steps; ++s)
    {
        const float a = (float)s / (float)g_ww.steps, b = (float)(s + 1) / (float)g_ww.steps;
        for (int i = 0; i < g_ww.nmove; ++i)
        {
            const WwMove* m = &g_ww.move[i];
            const float dx = m->x1 - m->x0, dz = m->z1 - m->z0, da = m->a1 - m->a0, r = m->r / WW_CELL;
            ww_press((m->x0 + dx * a) / WW_CELL - ox, (m->z0 + dz * a) / WW_CELL - oz, r, -(m->a0 + da * a));
            ww_press((m->x0 + dx * b) / WW_CELL - ox, (m->z0 + dz * b) / WW_CELL - oz, r, m->a0 + da * b);
        }
        ww_step();
    }
    ww_trim();
    ww_slopes();
    _mm_setcsr(mode);
}

/* ---- the render thread's ---- */

static void water_walk_free(void)
{
    gfx_job_wait(&g_ww.job), gfx_job_take(&g_ww.job);
    gfx_tex_destroy(g_ww.tex);
    free(g_ww.h), free(g_ww.v), free(g_ww.px);
    const GfxJob job = g_ww.job; /* (its thread stays) */
    memset(&g_ww, 0, sizeof g_ww);
    g_ww.job = job;
}

static int ww_make(void)
{
    if (g_ww.tex)
        return 1;
    g_ww.h = (float*)calloc((size_t)WW_N * WW_N, sizeof(float)), g_ww.v = (float*)calloc((size_t)WW_N * WW_N, sizeof(float));
    g_ww.px = (int8_t*)calloc((size_t)WW_N * WW_N, 2);
    if (g_ww.h && g_ww.v && g_ww.px)
        g_ww.tex = gfx_tex_create(GFX_TEX_2D, WW_FMT, WW_N, WW_N, 1, GFX_USE_SAMPLE);
    if (!g_ww.tex)
    {
        water_walk_free();
        return 0;
    }
    gfx_tex_upload(g_ww.tex, 0, 0, g_ww.px, WW_N * 2);
    for (int i = 0; i < WW_N; ++i)
    {
        const int in = i < WW_N - 1 - i ? i : WW_N - 1 - i;
        const float t = in < WW_EDGE ? 1.0f - (float)in / WW_EDGE : 0.0f;
        g_ww.edge[i] = 1.0f - 0.12f * t * t;
    }
    return 1;
}

/* the job that's done: its slopes to the texture */
static void ww_show(void)
{
    const int* u = g_ww.up;
    if (u[2] > u[0] && u[3] > u[1])
        gfx_tex_upload_rect(g_ww.tex, 0, 0, (uint32_t)u[0], (uint32_t)u[1], (uint32_t)(u[2] - u[0]), (uint32_t)(u[3] - u[1]),
            g_ww.px + ((size_t)u[1] * WW_N + u[0]) * 2, WW_N * 2);
    g_ww.ox = g_ww.job_ox, g_ww.oz = g_ww.job_oz;
    g_ww.stirred = g_ww.x0 < g_ww.x1, g_ww.shown = g_ww.px0 < g_ww.px1;
}

/* how much of a hollow the character standing at c, s times a Hume's size, makes: 0 out of the water, or with all of it well under
 * the surface; 1 from a third of a yalm deep (y is down) */
static float ww_wades(const float* c, float s)
{
    float level = 0.0f, dy;
    int have = 0;
    const uint32_t n = g_water_tiles < WATER_RECTS ? g_water_tiles : WATER_RECTS;
    for (uint32_t i = 0; i < n; ++i)
    {
        const float* r = g_water_rects[i];
        if (c[0] >= r[0] && c[2] >= r[1] && c[0] <= r[2] && c[2] <= r[3] && r[4] < c[1] && (!have || r[4] > level))
            level = r[4], have = 1; /* the nearest over its feet */
    }
    const int t = grass_floor_near(c, 1.0f, &dy), wet = t == 8 || t == 9;
    if (!have && wet && sea_level(&dy) && dy < c[1])
        level = dy, have = 1;
    if (!have)
        return wet ? 1.0f : 0.0f;
    const float deep = c[1] - level;
    const float in = saturate_f((deep - 0.02f) / 0.3f), tall = 1.9f * s, over = saturate_f((deep - tall) / 0.8f);
    return in * (1.0f - over);
}

/* who of the last job's the character at c is: the one at its place in the list nearly always, else the nearest within a yalm
 * and a half; NULL nobody */
static const WwChar* ww_find(int n, const float* c)
{
    const WwChar* p = NULL;
    float best = 1.5f * 1.5f;
    for (int k = -1; k < g_ww.nwho; ++k)
    {
        const WwChar* w = &g_ww.who[k < 0 ? n : k];
        if (k < 0 && n >= g_ww.nwho)
            continue;
        const float dx = w->x - c[0], dz = w->z - c[2], d2 = dx * dx + dz * dz;
        if (d2 < best)
            best = d2, p = w;
        if (k < 0 && d2 < 0.25f)
            break;
    }
    return p;
}

/* the job's characters: each in the water's sheet from where it was at the job before to where it is */
static void ww_moves(void)
{
    static WwChar now[256];
    const float size = g_water_set.walk_size, half = 0.5f * WW_N * WW_CELL;
    const float mx = (float)g_ww.job_ox * WW_CELL + half, mz = (float)g_ww.job_oz * WW_CELL + half;
    int n = 0;
    g_ww.nmove = 0;
    for (unsigned i = 0; i < g_nchars; ++i)
    {
        const float* c = g_chars[i];
        if (c[3] < 0.0f || fabsf(c[0] - mx) > half || fabsf(c[2] - mz) > half)
            continue;
        const WwChar* p = ww_find(n, c);
        /* its size against a Hume's, from its hitbox (as the snow's prints have it) */
        const float hb = c[3] > 0.0f ? c[3] : 0.4f, s = hb < 0.4f ? fmaxf(hb / 0.4f, 0.6f) : fminf(1.0f + 0.9f * (hb - 0.4f), 2.5f);
        const float r = fmaxf(0.5f * s * size, 2.2f * WW_CELL);
        WwChar e = { c[0], c[1], c[2], 0.0f, 0.0f };
        const float d = p ? sqrtf((c[0] - p->x) * (c[0] - p->x) + (c[2] - p->z) * (c[2] - p->z)) : 0.0f;
        if (p)
            e.a = p->a, e.walked = p->walked + d;
        if (!p || d > 0.002f || fabsf(c[1] - p->y) > 0.002f)
        {
            /* deeper and shallower with its stride: the rings come one by one, not as one long furrow */
            const float want = 0.28f * r * ww_wades(c, s) * (0.1f + 0.9f * sinf(e.walked * 3.5f / s));
            e.a = p ? p->a + (want - p->a) * fminf(12.0f * WW_STEP * (float)g_ww.steps, 1.0f) : want;
        }
        if (p && (p->a > 1e-5f || e.a > 1e-5f) && (d > 0.002f || fabsf(e.a - p->a) > 1e-5f) && g_ww.nmove < WW_MOVES)
            g_ww.move[g_ww.nmove++] = (WwMove){ p->x, p->z, p->a, e.x, e.z, e.a, r };
        now[n++] = e;
    }
    memcpy(g_ww.who, now, sizeof(WwChar) * (size_t)n), g_ww.nwho = n;
}

/* From water_pass, before its draws: the ripples moved on, once a frame */
static void water_walk_update(const GfxScene* s)
{
    float inv[16];
    if (!g_water_set.walk || !g_water_set.pass || g_water_set.view)
    {
        if (g_ww.tex)
            water_walk_free();
        return;
    }
    if (g_ww.frame == g_scene.frame && g_ww.tex)
        return;
    g_ww.frame = g_scene.frame;
    const uint64_t ns = gfx_now_ns();
    const float dt = g_ww.last_ns ? (float)((double)(ns - g_ww.last_ns) * 1e-9) : 0.0f;
    g_ww.last_ns = ns;
    if (!water_affine_inv(inv, s->view) || !ww_make())
        return;
    g_ww.owed += dt > 0.25f || g_rain_set.freeze ? 0.0f : dt;
    const int st = gfx_job_state(&g_ww.job);
    if (st == 1)
        return;
    if (st == 2)
        ww_show(), gfx_job_take(&g_ww.job);
    const int steps = (int)(g_ww.owed / WW_STEP);
    if (steps < 1)
        return;
    g_ww.owed = steps > WW_STEPS ? 0.0f : g_ww.owed - (float)steps * WW_STEP;
    g_ww.steps = steps > WW_STEPS ? WW_STEPS : steps;
    const float ahead = s->proj[11] < 0.0f ? -WW_AHEAD : WW_AHEAD;
    const int cx = (int)floorf((inv[12] + ahead * inv[8]) / WW_CELL) - WW_N / 2, cz = (int)floorf((inv[14] + ahead * inv[10]) / WW_CELL) - WW_N / 2;
    const int far_off = abs(cx - g_ww.job_ox) > WW_SHIFT || abs(cz - g_ww.job_oz) > WW_SHIFT, again = !g_ww.placed || g_ww.zone != g_rain_zone;
    g_ww.go_x = g_ww.go_z = 0;
    if (far_off || again)
        g_ww.go_x = again ? WW_N : cx - g_ww.job_ox, g_ww.go_z = again ? WW_N : cz - g_ww.job_oz, g_ww.job_ox = cx, g_ww.job_oz = cz;
    if (again)
        g_ww.placed = 1, g_ww.zone = g_rain_zone, g_ww.nwho = 0;
    ww_moves();
    if (!g_ww.nmove && !g_ww.stirred && !g_ww.shown) /* still water, and nobody in it: nothing to work out (the sheet goes with the camera) */
    {
        g_ww.ox = g_ww.job_ox, g_ww.oz = g_ww.job_oz;
        return;
    }
    const float size = fminf(fmaxf(g_water_set.walk_size, 0.25f), 3.0f), c = 3.2f * sqrtf(size), w = 6.0f / sqrtf(size);
    g_ww.speed = c * c * WW_STEP / (WW_CELL * WW_CELL), g_ww.back = w * w * WW_STEP;
    /* a ninth of a wave is left at the distance it's to go (its ring growing, and so thinning, besides) */
    g_ww.damp = expf(-2.2f * c / fmaxf(g_water_set.walk_distance, 1.0f) * WW_STEP);
    g_ww.soft = (0.0004f + 0.006f * saturate_f(g_water_set.walk_smooth)) * size * WW_STEP / (WW_CELL * WW_CELL);
    if (!gfx_job_start(&g_ww.job, ww_run, NULL))
        ww_run(NULL), ww_show(); /* (no thread to be had) */
}

/* On one of the pass's draws, after all else is bound: the slopes in a stage it has free, told by its ncoord (WATER_WALK_COORD), and
 * in texture matrix 1's bytes 4-7 the sheet's corner (x, z), 1 over its width, and the slope at the texture's full (0: still water).
 * There as long as the setting is on, so the pixel function is one and the same. Stage 5 but for the sea, whose waves have that: then
 * the mirror's, the rays' or the rain's; with none of them free the rain gives up its shelter map (WATER_WALK_RAIN_COORD: its rings
 * land under a pier too), or else the sky's stage is taken, which the rays have a picture of */
static void water_walk_bind(GfxDraw* d)
{
    if (!g_ww.tex || g_wrays.drawing || !d->tex[7] || d->fs.water < 2)
        return;
    static const uint8_t FREE[4] = { 5, 3, 0, 2 };
    int at = d->fs.st[5].tex && d->fs.st[5].ncoord == WATER_WALK_COORD ? 5 : -1, coord = WATER_WALK_COORD;
    for (int k = 0; k < 4 && at < 0; ++k)
        at = d->fs.st[FREE[k]].tex ? -1 : FREE[k];
    if (at < 0 && d->fs.st[2].ncoord != WATER_SHORE_COORD)
        at = 2, coord = WATER_WALK_RAIN_COORD, d->u.texm[2][9] = 0.0f;
    else if (at < 0)
        at = 1;
    d->tex[at] = g_ww.tex;
    d->fs.st[at].tex = 1, d->fs.st[at].ncoord = (uint8_t)coord;
    d->samp[at] = (GfxSampler){ 3, 3, 3, 2, 2, 0, 1, 0, 0, 0, { 0, 0 }, 0 }; /* CLAMP, LINEAR, no mips */
    float* m = d->u.texm[1];
    m[4] = (float)g_ww.ox * WW_CELL, m[5] = (float)g_ww.oz * WW_CELL, m[6] = 1.0f / (WW_N * WW_CELL);
    m[7] = g_ww.shown && !ride_sea_now() ? WW_SLOPE : 0.0f; /* (no one wades in a ride's sea) */
}
