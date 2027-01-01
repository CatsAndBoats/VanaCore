/* VanaCore's sky ([graphics] sky): drawn in place of the game's dome. True Sky's first phase (research/true-sky.md).
 *
 * What the game draws (phase 0's 21 captures, 12 zones): its dome is the first draws of the frame's world, 7 to 11 triangle
 * strips round the camera (view and world translation 0) from the horizon up, about 52,000 units out. Each strip is a band
 * between two rings of vertices, 10 steps round; the colour is the vertices' alone (stage 0 selects the diffuse colour: the
 * texture bound, shared with hundreds of other draws, isn't read), opaque, depth tested but not written, unfogged. The hour and
 * the weather change only those colours. Every zone checked draws it, Palborough Mines under its roof too.
 *
 * Here: each of those strips is recognised by how it's drawn, never by its texture (is_dome); its vertices go into rings by
 * height (the sine of their elevation; the game's y points down) and each ring's colours by bearing; and the draw is skipped.
 * Anything of the world's drawn before them stays, the sky behind it. At the first draw after them (the world's own), the
 * sky is drawn from the rings into the world's target before it (gfx_sky): one pass over the viewport, nothing below the
 * lowest ring (but under a borrowed weather's sky: ring_below) or over the highest, as the dome drew nothing there. The world
 * covers it as it covered the dome. A frame the back end can't draw it (Direct3D 11, its shader still building) keeps the
 * game's dome.
 *
 * VanaCore's clouds ([graphics] sky.clouds): volumes marched before that pass and laid over the dome's colours in it
 * (gfx_d3d12_sky.h), carried by the wind: as much of the sky covered, as dark and of the kind the weather makes them (small
 * heaps in fair weather, a flat deck in rain, towers in thunder; high wisps over them in fair and windy weather; eased as it
 * changes), lit in the game's sun's or moon's colour. With them the whole view is drawn, not the dome's bands alone (the horizon's colour
 * carries on below it), and the game's own cloud layers, mostly opaque over the whole sky, are left out (sky_hides). How many,
 * how fast, big and high they are is drawn at each zone-in between each setting's least and most (clouds_roll). */
#include "sky.h"

#include <math.h>
#include <stdint.h>
#include <string.h>

#include <stdlib.h>

#include "d3d8_sun.h"
#include "runtime.h"

#define SKY_TAU 6.28318531f
#define SKY_SAMPLES 48     /* a ring's vertices kept, by bearing (the dome's have 10) */
#define SKY_RING_GAP 0.002f /* vertices this close in height (the sine of their elevation) are one ring's */
#define SKY_FAR 1000.0f    /* the dome's vertices are farther than this (about 52,000): not an effect's round the camera */
#define SKY_WIND 0.02f     /* km a second the wind carries the clouds at sky.clouds.speed 1 */
#define SKY_WIND_WRAP 4096.0 /* ... wrapped at this (km), as floats lose detail far out: a jump some 57 hours of wind apart */
#define SKY_EASE 8.0f      /* seconds the clouds take to follow a change of weather (most of the way) */
#define SKY_EASE_PICKED 0.7f /* ... to a weather picked by hand (sky_weather): there as the game's sky has faded to it, some 2.5 s */
#define SKY_WISP_TURN 3600.0f /* seconds the high wisps take to change through all their shapes: each streak comes and goes twice in it */
/* A low warm sun (dawn, dusk): the thin sheets (cloudlets, veils) are only its, none under a high sun or the moon. Each one is
 * the thin sheets' or the main clouds', drawn as it begins. The thin sheets': the main clouds cover this much less of the sky
 * (times how many sheets the weather has) and the sheets are this much more. The main clouds': the sheets are this much less */
#define SKY_DUSK_THIN 0.6f /* the share of them that are the thin sheets' */
#define SKY_DUSK_LESS 0.4f
#define SKY_DUSK_MORE 0.4f
#define SKY_DUSK_FEW 0.7f
#define SKY_TURN_MOST 0.5f /* the cosine of the most the camera turns between the dome's draws and the world's first (view_now): 60 degrees */

/* Each weather's clouds (0x057's id: none, sunshine, clouds, fog, hot spell, heat wave, rain, squall, dust storm, sand storm,
 * wind, gales, snow, blizzards, thunder, thunderstorms, auroras, stellar glare, gloom, darkness): how much of the sky they
 * cover (0 none to 1 all), how dark they are (0 white to 1 storm; near 0.5 and over, an overcast sky: the sun lights next to
 * none of them), what kind (0 a flat deck, 0.5 heaps, 1 towers), how many high wisps over them (0 none to 1), and how many
 * cloudlets (small clouds in rows) and veils (thin streaked sheets) between the two at a dawn or a dusk (dusk_build). k_lone:
 * 1, its clouds are a few big ones far apart (about a sixth of the sky) and not many small ones, whatever its cover */
static const float k_cover[20] = { 0.25f, 0.04f, 0.68f, 0.80f, 0.15f, 0.10f, 0.86f, 0.95f, 0.50f, 0.70f,
                                   0.40f, 0.55f, 0.80f, 0.95f, 0.70f, 0.85f, 0.20f, 0.15f, 0.75f, 0.90f };
static const float k_type[20] = { 0.50f, 0.40f, 0.35f, 0.12f, 0.45f, 0.40f, 0.15f, 0.30f, 0.30f, 0.25f,
                                  0.45f, 0.40f, 0.15f, 0.15f, 0.90f, 1.00f, 0.50f, 0.45f, 0.30f, 0.30f };
static const float k_lone[20] = { 1.0f }; /* (clear skies alone) */
static const float k_high[20] = { 0.60f, 0.80f, 0.55f, 0.00f, 0.65f, 0.50f, 0.15f, 0.00f, 0.30f, 0.15f,
                                  0.90f, 1.00f, 0.15f, 0.00f, 0.30f, 0.10f, 0.40f, 0.30f, 0.30f, 0.15f };
static const float k_small[20] = { 0.80f, 0.90f, 0.70f, 0.00f, 0.80f, 0.60f, 0.20f, 0.00f, 0.30f, 0.10f,
                                   0.90f, 0.70f, 0.20f, 0.00f, 0.20f, 0.00f, 0.50f, 0.50f, 0.20f, 0.10f };
static const float k_thin[20] = { 0.80f, 1.00f, 0.70f, 0.00f, 0.90f, 0.70f, 0.20f, 0.00f, 0.30f, 0.10f,
                                  0.90f, 0.80f, 0.20f, 0.00f, 0.30f, 0.10f, 0.50f, 0.40f, 0.30f, 0.10f };
static const float k_dark[20] = { 0.00f, 0.00f, 0.42f, 0.44f, 0.00f, 0.00f, 0.50f, 0.65f, 0.30f, 0.38f,
                                  0.05f, 0.15f, 0.30f, 0.42f, 0.70f, 0.85f, 0.00f, 0.00f, 0.60f, 0.80f };

typedef struct SkyRing
{
    float s;                    /* its height: the sine of its elevation */
    uint32_t n;                 /* its vertices kept */
    float az[SKY_SAMPLES];      /* each one's bearing, 0 to 2 pi from +z toward +x */
    float rgba[SKY_SAMPLES][4]; /* ... and colour */
} SkyRing;

#define SKY_CLOUD_TEX 8   /* the game's cloud layers' textures kept (Lufaise Meadows' five layers have two) */
#define SKY_CLOUD_KEEP 8u /* ... each for this many scenes after a dish was last drawn with it */

static struct
{
    SkySettings set;
    uint32_t taken; /* the dome's strips taken (and skipped) this frame */
    int off;        /* this frame's sky is the game's: True Sky is off, or the back end can't draw it */
    int begun;      /* this frame's rings are begun: a strip after the sky was drawn adds to them */
    int early;      /* ... the world had a draw before its dome: the sky goes behind it */
    uint32_t last;  /* the world's draw seen last, by its place: one no later is a new frame's */
    SkyRing ring[GFX_SKY_RINGS];
    uint32_t nring;
    GfxSky sky;
    /* sky.log: what was said last, so it's said again only as it changes: 1 drawn (with said_strips, said_rings), 2 the game's
     * dome left (the back end can't), 3 the sky not drawn after the dome was taken */
    int said;
    uint32_t said_strips, said_rings;
    float look[8][3], look_el[8], look_k; /* a borrowed weather's sky (sky_set_look) */
    int weather;               /* the weather shown (sky_weather), -1 not known */
    int hand;                  /* ... picked by hand: the clouds follow it at once */
    float cover, dark;         /* the clouds' now, eased toward the weather's */
    float type, high;          /* ... their kind and the high wisps */
    float lone;                /* ... how far they're a few big ones far apart */
    float small, thin;         /* ... the cloudlets and the veils a dawn or a dusk has */
    float dusk;                /* how low and warm the sun is, 0 to 1 (eased): 0 a high sun, the moon */
    int dusk_on, dusk_thin;    /* ... one is on (begun over 0.05, over under 0.02), and it's the thin sheets' (not the main clouds') */
    uint32_t dice;             /* the last number drawn (roll: xorshift) */
    float pick[5];             /* this zone's draws, 0 to 1: where between its least and its most each setting is (PICK_AMOUNT on) */
    float phase;               /* the wisps' slow change, 0 to 1 and round */
    double wind[4];            /* how far the wind has carried them (x, z), and their finer detail */
    uint64_t last_ns;          /* the last sky built */
    int clouds_drawn;          /* this frame's sky was drawn with its clouds: the game's left out */
    int before;                /* something was drawn before the sky (sky_addon_draw) */
    int zone;                  /* the zone the player is in (sky_zone), 0 none */
    float dome_w[16], dome_v[16], dome_p[16]; /* the dome's first strip's world, view and projection (first_strip) */
    uint32_t scene;                           /* the scenes begun (sky_scene_draw's first draws) */
    const GfxTex* cloud_tex[SKY_CLOUD_TEX];   /* the textures the game's cloud dishes were drawn with (cloud_note) */
    uint32_t cloud_at[SKY_CLOUD_TEX];         /* ... and the scene each was last */
} g = { .weather = -1, .pick = { 0.5f, 0.5f, 0.5f, 0.5f, 0.5f } };

void sky_weather(int weather, int by_hand) { g.weather = weather >= 0 && weather < 20 ? weather : -1, g.hand = by_hand; }

/* a number by chance, 0 to 1 */
static float roll(void)
{
    if (!g.dice)
        g.dice = (uint32_t)gfx_now_ns() | 1u;
    g.dice ^= g.dice << 13, g.dice ^= g.dice >> 17, g.dice ^= g.dice << 5;
    return (float)(g.dice >> 8) * (1.0f / 16777216.0f);
}

/* this zone's value of a setting with a least and a most: kept as a share of the way between, so a pin moved shows at once */
enum { PICK_AMOUNT, PICK_SPEED, PICK_SIZE, PICK_HEIGHT, PICK_STREAKS };
static float picked(const float range[2], int which) { return range[0] + (range[1] - range[0]) * g.pick[which]; }

/* A zone-in: each setting's place between its least and its most drawn again, and the clouds start as the weather has them
 * (clouds_build), not eased from the last zone's */
static void clouds_roll(void)
{
    for (int i = 0; i < 5; ++i)
        g.pick[i] = roll();
    g.last_ns = 0;
    if (g.set.log)
        rt_log("[recomp] sky: zone %d's clouds: amount %.2f, speed %.2f, size %.2f, height %.2f, streaks %.2f\n", g.zone,
            picked(g.set.amount, PICK_AMOUNT), picked(g.set.speed, PICK_SPEED), picked(g.set.size, PICK_SIZE),
            picked(g.set.height, PICK_HEIGHT), picked(g.set.streaks, PICK_STREAKS));
}

void sky_zone(int zone)
{
    const int in = zone != g.zone && zone != 0; /* (a Mog House has its city's zone: the sky outside is the one left) */
    g.zone = zone;
    if (in)
        clouds_roll();
}

/* The Sky zone whose ground floats above the clouds: Ru'Aun Gardens (130). Not Al'Taieu: that's Sea. */
static int is_sky_zone(int zone) { return zone == 130; }

/* The low warm sun (g.dusk), from the sun just put in g.sky (sun 0: none known): how low it is (as the shader's lowcol has it:
 * all under 0.06 of height, none over 0.30) times how warm its light is (its red over its blue: none by the moon), eased by k.
 * As one begins it's drawn whose it is (SKY_DUSK_THIN). Returns what the thin sheets' amounts are times: none but in it, and
 * in late (its square), so they're a short while of each dawn and dusk */
static float dusk_build(int sun, float k)
{
    const float low = 1.0f - fminf(fmaxf((-g.sky.sun_dir[1] - 0.06f) / 0.24f, 0.0f), 1.0f);
    const float warm = fminf(fmaxf((g.sky.sun_col[0] - g.sky.sun_col[2]) * 2.5f, 0.0f), 1.0f);
    const float want = sun ? low * warm : 0.0f;
    g.dusk += (want - g.dusk) * k;
    if (g.dusk_on && g.dusk < 0.02f)
        g.dusk_on = 0;
    else if (!g.dusk_on && g.dusk > 0.05f)
    {
        g.dusk_on = 1, g.dusk_thin = roll() < SKY_DUSK_THIN;
    }
    if (g.set.dusk >= 0)
        g.dusk_thin = g.set.dusk;
    return g.dusk * g.dusk * (g.dusk_thin ? 1.0f + SKY_DUSK_MORE : 1.0f - SKY_DUSK_FEW);
}

/* VanaCore's clouds are drawn: True Sky on, and its clouds. A borrowed weather's sky (sky_set_look) has the dome drawn here with
 * True Sky off too: its colours alone, under the game's own clouds */
static int clouds_on(void) { return g.set.enabled && g.set.clouds; }

int sky_clouds_now(float out[5])
{
    out[0] = picked(g.set.amount, PICK_AMOUNT), out[1] = picked(g.set.size, PICK_SIZE), out[2] = picked(g.set.height, PICK_HEIGHT);
    out[3] = picked(g.set.streaks, PICK_STREAKS), out[4] = g.dusk_on ? (float)g.dusk_thin : -1.0f;
    return clouds_on();
}

/* the clouds into the sky (sky_build): eased toward the weather's, moved on by the wind, lit by the game's sun or moon */
static void clouds_build(void)
{
    const uint64_t now = gfx_now_ns();
    const float dt = g.last_ns && now > g.last_ns ? fminf((float)((double)(now - g.last_ns) * 1e-9), 0.25f) : 0.0f;
    const int fresh = !g.last_ns;
    g.last_ns = now;
    const int w = g.weather >= 0 ? g.weather : 0;
    const float want_cover = fminf(k_cover[w] * picked(g.set.amount, PICK_AMOUNT), 1.0f), want_dark = k_dark[w];
    const float k = fresh ? 1.0f : 1.0f - expf(-dt / (g.hand ? SKY_EASE_PICKED : SKY_EASE));
    g.cover += (want_cover - g.cover) * k, g.dark += (want_dark - g.dark) * k;
    g.lone += (k_lone[w] - g.lone) * k;
    g.type += (k_type[w] - g.type) * k, g.high += (fminf(k_high[w] * picked(g.set.streaks, PICK_STREAKS), 2.0f) - g.high) * k;
    g.small += (fminf(k_small[w] * g.set.cloudlets, 2.0f) - g.small) * k;
    g.thin += (fminf(k_thin[w] * g.set.veils, 2.0f) - g.thin) * k;
    const float speed = picked(g.set.speed, PICK_SPEED);
    /* the wind: from the north-east, wandering some 25 degrees either side over minutes */
    const float heading = 0.7f + 0.45f * sinf((float)fmod((double)now * 1e-9 / 97.0, (double)SKY_TAU));
    /* ... and the finer detail on a drift of its own, faster and across it, so the shapes change as they go */
    for (int a = 0; a < 4; ++a)
    {
        const float head = a < 2 ? heading : heading + 1.1f, fast = a < 2 ? 1.0f : 1.8f;
        g.wind[a] = fmod(g.wind[a] + (double)(dt * SKY_WIND * fast * speed * (a & 1 ? sinf(head) : cosf(head))), SKY_WIND_WRAP);
        g.sky.cloud_wind[a] = (float)g.wind[a];
    }
    float dir[3] = { 0.0f, -1.0f, 0.0f }, col[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
    const int sun = d3d8_sun_world(dir, col);
    if (sun)
    {
        const float len = sqrtf(dir[0] * dir[0] + dir[1] * dir[1] + dir[2] * dir[2]);
        for (int a = 0; a < 3; ++a)
            dir[a] = len > 0.0f ? dir[a] / len : (a == 1 ? -1.0f : 0.0f);
    }
    for (int a = 0; a < 3; ++a)
        g.sky.sun_dir[a] = dir[a], g.sky.sun_col[a] = fminf(fmaxf(col[a], 0.0f), 2.0f);
    const float sheets = dusk_build(sun, k);
    g.sky.clouds = clouds_on();
    g.sky.cloud_cover = g.cover * (g.dusk_thin ? 1.0f - SKY_DUSK_LESS * g.dusk * fminf(fmaxf(g.small, g.thin), 1.0f) : 1.0f);
    g.sky.cloud_dark = g.dark, g.sky.cloud_type = g.type, g.sky.cloud_lone = g.lone, g.sky.cloud_high = g.high;
    g.phase = fmodf(g.phase + dt * speed / SKY_WISP_TURN, 1.0f); /* (they stand still: only their shapes change) */
    g.sky.cloud_phase = g.phase;
    g.sky.cloud_size = picked(g.set.size, PICK_SIZE), g.sky.cloud_height = picked(g.set.height, PICK_HEIGHT);
    g.sky.cloud_bright = g.set.brightness, g.sky.cloud_decks = g.set.parallax;
    g.sky.cloud_hide = g.set.hide_upper && is_sky_zone(g.zone) ? 1.0f : 0.0f;
    g.sky.cloud_below = g.set.below >= 2 || (g.set.below == 1 && is_sky_zone(g.zone)) ? 1.0f : 0.0f;
    g.sky.cloud_below_sun = g.set.below_sun;
    g.sky.cloud_below_wisps = g.set.below_streaks ? 1.0f : 0.0f;
    g.sky.cloud_small = fminf(g.small * sheets, 2.0f), g.sky.cloud_thin = fminf(g.thin * sheets, 2.0f);
    g.sky.cloud_sunset = g.set.sunset;
}

void sky_set_look(const float slice[8][3], const float elev[8], float k)
{
    memcpy(g.look, slice, sizeof g.look);
    memcpy(g.look_el, elev, sizeof g.look_el);
    g.look_k = k < 0.0f ? 0.0f : k > 1.0f ? 1.0f : k;
}

/* the borrowed sky's colour at height s (the sine of the elevation): between the two slices either side of it */
static void look_at(float s, float out[3])
{
    int i = 0;
    while (i < 7 && g.look_el[i + 1] <= s)
        ++i;
    const float lo = g.look_el[i], hi = i < 7 ? g.look_el[i + 1] : lo;
    const float t = hi > lo ? fminf(fmaxf((s - lo) / (hi - lo), 0.0f), 1.0f) : 0.0f;
    const int j = i < 7 ? i + 1 : i;
    for (int c = 0; c < 3; ++c)
        out[c] = g.look[i][c] + (g.look[j][c] - g.look[i][c]) * t;
}

void sky_configure(const SkySettings* in)
{
    g.set = *in;
    if (!g.set.enabled)
        g.taken = 0, g.off = 1, g.said = 0;
}

/* a stream's vertex i (of the draw's, from its first) as the CPU has it: elem's bytes, size of them, or NULL */
static const uint8_t* vertex_elem(const GfxDraw* d, int reg, uint32_t i, uint32_t nverts, uint32_t size)
{
    const GfxElem* e = &d->vs.el[reg];
    if (!e->used || e->stream >= GFX_NSTREAMS || !d->cpu[e->stream] || i >= nverts)
        return NULL;
    const uint32_t stride = (uint32_t)d->u.stride[e->stream], at = (uint32_t)d->u.offset[reg];
    if ((uint64_t)(nverts - 1) * stride + at + size > d->cpu_size[e->stream])
        return NULL;
    return (const uint8_t*)d->cpu[e->stream] + (size_t)i * stride + at;
}

/* A strip of the game's dome (the header says how one is drawn) */
static int is_dome(const GfxDraw* d, uint32_t prim, uint32_t nverts, int round_camera)
{
    if (!round_camera || prim != GFX_TRIANGLESTRIP || nverts < 4 || d->vs.rhw || d->vs.prog || d->fs.prog || d->vs.lighting)
        return 0;
    if (d->pipe.blend || !d->depth.zenable || d->depth.zwrite || d->fs.fog || d->vs.fog_vertex)
        return 0;
    const GfxElem *p = &d->vs.el[GFX_R_POSITION], *c = &d->vs.el[GFX_R_DIFFUSE];
    if (p->type != GFX_FLOAT3 || c->type != GFX_D3DCOLOR || d->vs.el[GFX_R_NORMAL].used || d->vs.el[GFX_R_TEXCOORD0].used)
        return 0;
    /* its colour and alpha the vertices' alone: SELECTARG1 (2) of DIFFUSE (0) */
    const GfxStage* st = &d->fs.st[0];
    if (st->cop != 2 || st->ca1 != 0 || st->aop != 2 || st->aa1 != 0)
        return 0;
    const uint8_t* v0 = vertex_elem(d, GFX_R_POSITION, 0, nverts, 12);
    if (!v0 || !vertex_elem(d, GFX_R_DIFFUSE, 0, nverts, 4))
        return 0;
    float q[3];
    memcpy(q, v0, sizeof q);
    return q[0] * q[0] + q[1] * q[1] + q[2] * q[2] > SKY_FAR * SKY_FAR;
}

/* the same bearing: within a hundredth of a radian, round the circle */
static int same_bearing(float a, float b)
{
    const float d = fabsf(a - b);
    return d < 0.01f || d > SKY_TAU - 0.01f;
}

/* a vertex of the dome into the ring at its height (a new one, or the nearest when there are GFX_SKY_RINGS already) */
static void ring_add(float s, float az, const float rgba[4])
{
    uint32_t r = 0;
    while (r < g.nring && fabsf(g.ring[r].s - s) > SKY_RING_GAP)
        ++r;
    if (r == g.nring && g.nring == GFX_SKY_RINGS)
    {
        float best = 2.0f;
        for (uint32_t k = 0; k < g.nring; ++k)
            if (fabsf(g.ring[k].s - s) < best)
                best = fabsf(g.ring[k].s - s), r = k;
    }
    else if (r == g.nring)
        g.ring[r].s = s, g.ring[r].n = 0, g.nring++;
    SkyRing* R = &g.ring[r];
    for (uint32_t k = 0; k < R->n; ++k)
        if (same_bearing(R->az[k], az)) /* the same vertex again: the band under it and the band over it share it */
            return;
    if (R->n == SKY_SAMPLES)
        return;
    R->az[R->n] = az;
    memcpy(R->rgba[R->n], rgba, sizeof R->rgba[0]);
    R->n++;
}

static void take_strip(const GfxDraw* d, uint32_t nverts)
{
    for (uint32_t i = 0; i < nverts; ++i)
    {
        const uint8_t *pv = vertex_elem(d, GFX_R_POSITION, i, nverts, 12), *cv = vertex_elem(d, GFX_R_DIFFUSE, i, nverts, 4);
        if (!pv || !cv)
            return;
        float p[3];
        uint32_t c;
        memcpy(p, pv, sizeof p);
        memcpy(&c, cv, sizeof c);
        const float len = sqrtf(p[0] * p[0] + p[1] * p[1] + p[2] * p[2]);
        if (!(len > 0.0f))
            continue;
        float az = atan2f(p[0], p[2]);
        if (az < 0.0f)
            az += SKY_TAU;
        const float rgba[4] = { (float)((c >> 16) & 255) / 255.0f, (float)((c >> 8) & 255) / 255.0f, (float)(c & 255) / 255.0f,
            (float)(c >> 24) / 255.0f };
        ring_add(-p[1] / len, az, rgba);
    }
}

/* m inverted (4x4), into out; 0 when it has none */
static int invert4(const float* m, float* out)
{
    double a[4][8];
    for (int r = 0; r < 4; ++r)
        for (int c = 0; c < 8; ++c)
            a[r][c] = c < 4 ? (double)m[r * 4 + c] : (c - 4 == r ? 1.0 : 0.0);
    for (int c = 0; c < 4; ++c)
    {
        int pivot = c;
        for (int r = c + 1; r < 4; ++r)
            if (fabs(a[r][c]) > fabs(a[pivot][c]))
                pivot = r;
        if (fabs(a[pivot][c]) < 1e-12)
            return 0;
        if (pivot != c)
            for (int k = 0; k < 8; ++k)
            {
                const double t = a[c][k];
                a[c][k] = a[pivot][k], a[pivot][k] = t;
            }
        const double inv = 1.0 / a[c][c];
        for (int k = 0; k < 8; ++k)
            a[c][k] *= inv;
        for (int r = 0; r < 4; ++r)
            if (r != c && a[r][c] != 0.0)
            {
                const double f = a[r][c];
                for (int k = 0; k < 8; ++k)
                    a[r][k] -= f * a[c][k];
            }
    }
    for (int r = 0; r < 4; ++r)
        for (int c = 0; c < 4; ++c)
            out[r * 4 + c] = (float)a[r][c + 4];
    return 1;
}

/* the first strip: the dome's camera (its world-view-projection, inverted), viewport and DLSS's step */
static int first_strip(const GfxDraw* d, const SkyCamera* cam)
{
    if (!invert4(d->u.wvp, g.sky.inv))
        return 0;
    memcpy(g.dome_w, cam->world, sizeof g.dome_w);
    memcpy(g.dome_v, cam->view, sizeof g.dome_v);
    memcpy(g.dome_p, cam->proj, sizeof g.dome_p);
    memcpy(g.sky.vp, d->vp, sizeof g.sky.vp);
    float jit[2] = { 0.0f, 0.0f };
    if (!gfx_dlss_jitter(jit))
        jit[0] = jit[1] = 0.0f;
    g.sky.jitter[0] = jit[0], g.sky.jitter[1] = jit[1];
    g.nring = 0;
    return 1;
}

/* whether a strip is drawn with the camera the rings were begun with (first_strip) */
static int same_dome(const SkyCamera* cam)
{
    return !memcmp(g.dome_w, cam->world, sizeof g.dome_w) && !memcmp(g.dome_v, cam->view, sizeof g.dome_v) &&
           !memcmp(g.dome_p, cam->proj, sizeof g.dome_p);
}

/* a view matrix's turn alone is a camera's: no projection in it, its three axes a unit long */
static int is_turn(const float* v)
{
    if (v[3] != 0.0f || v[7] != 0.0f || v[11] != 0.0f || v[15] != 1.0f)
        return 0;
    for (int r = 0; r < 3; ++r)
    {
        const float len = v[r * 4] * v[r * 4] + v[r * 4 + 1] * v[r * 4 + 1] + v[r * 4 + 2] * v[r * 4 + 2];
        if (!(fabsf(len - 1.0f) < 0.002f))
            return 0;
    }
    return 1;
}

/* r = a b (4x4, by rows) */
static void mul4(float* r, const float* a, const float* b)
{
    for (int i = 0; i < 4; ++i)
        for (int j = 0; j < 4; ++j)
            r[i * 4 + j] = a[i * 4] * b[j] + a[i * 4 + 1] * b[4 + j] + a[i * 4 + 2] * b[8 + j] + a[i * 4 + 3] * b[12 + j];
}

/* sky_flush: the camera's turn as the world's first draw has it (`view`), in place of the dome's. The game builds its view
 * once a frame, after the frame is shown, and draws the dome with that; with [camera] view.fresh (camera_view.h) the view is
 * built again once the camera's update has moved it, which comes after the dome's draws and before the world's. So the world
 * had this frame's camera and the sky the frame before's: the clouds trailed the world as the camera turned, by that frame's
 * turn on every frame of it (Josh, 2026-12-10, Lower Jeuno in the rain at 30 FPS: up to 2.2 degrees a frame, measured in the
 * running game; turned by writing the camera's eye, which the frame's end builds the view from, the two agreed). The dome's
 * view is the camera's with no translation and its world matrix moves nothing (measured: the two multiplied are the world's
 * view's turn exactly), so the turn of the view that draw has takes its place. Not one that is no camera's, nor one more than
 * SKY_TURN_MOST from the dome's (an effect drawn with a view of its own): the dome's stays */
static void view_now(const float* view)
{
    if (!view || !is_turn(view) || !is_turn(g.dome_v))
        return;
    float turn[16], wv[16], wvp[16], inv[16];
    memcpy(turn, view, sizeof turn);
    turn[12] = turn[13] = turn[14] = 0.0f;
    if (!memcmp(turn, g.dome_v, sizeof turn) || (turn[0] == 1.0f && turn[5] == 1.0f && turn[10] == 1.0f)) /* (an effect's: no view) */
        return;
    for (int c = 1; c < 3; ++c) /* its up and its forward, each against the dome's */
        if (turn[c] * g.dome_v[c] + turn[4 + c] * g.dome_v[4 + c] + turn[8 + c] * g.dome_v[8 + c] < SKY_TURN_MOST)
            return;
    mul4(wv, g.dome_w, turn);
    mul4(wvp, wv, g.dome_p);
    if (invert4(wvp, inv))
        memcpy(g.sky.inv, inv, sizeof g.sky.inv);
}

/* a ring's colour at each of the sky's bearings: between the two vertices either side of it, round the circle */
static void ring_bearings(const SkyRing* R, float out[GFX_SKY_BEARINGS][4])
{
    uint32_t o[SKY_SAMPLES];
    for (uint32_t i = 0; i < R->n; ++i) /* by bearing */
    {
        uint32_t k = i;
        while (k > 0 && R->az[o[k - 1]] > R->az[i])
            o[k] = o[k - 1], --k;
        o[k] = i;
    }
    for (uint32_t b = 0; b < GFX_SKY_BEARINGS; ++b)
    {
        if (R->n == 1)
        {
            memcpy(out[b], R->rgba[0], sizeof out[b]);
            continue;
        }
        const float at = (float)b * SKY_TAU / (float)GFX_SKY_BEARINGS;
        uint32_t hi = 0;
        while (hi < R->n && R->az[o[hi]] < at)
            ++hi;
        const uint32_t i0 = o[(hi + R->n - 1) % R->n], i1 = o[hi % R->n];
        float span = R->az[i1] - R->az[i0], off = at - R->az[i0];
        if (span <= 0.0f)
            span += SKY_TAU;
        if (off < 0.0f)
            off += SKY_TAU;
        const float t = span > 1e-6f ? fminf(off / span, 1.0f) : 0.0f;
        for (int c = 0; c < 4; ++c)
            out[b][c] = R->rgba[i0][c] + (R->rgba[i1][c] - R->rgba[i0][c]) * t;
    }
}

/* A borrowed weather's sky goes on below the horizon, its lowest ring's colour down to straight below (a ring of its own under
 * the dome's). The game clears the screen to the colour of its own weather's horizon, so the gap from there to the sea's far
 * edge is never seen; under another weather's sky it was a flat band (purple over the sea in Lower Jeuno's snow at night, True
 * Sky or its clouds off, 2026-12-31). Not under the zone's own sky, which the clear colour is right for */
static void ring_below(void)
{
    const uint32_t n = g.sky.nrings;
    if (!(g.look_k > 0.0f) || n < 1 || n >= GFX_SKY_RINGS)
        return;
    memmove(&g.sky.ring[1], &g.sky.ring[0], n * sizeof g.sky.ring[0]);
    memmove(&g.sky.color[1], &g.sky.color[0], n * sizeof g.sky.color[0]); /* (the lowest's colours stay in the first too) */
    g.sky.ring[0] = -1.0f;
    g.sky.nrings = n + 1;
}

/* the rings, lowest first, into the sky */
static void sky_build(void)
{
    for (uint32_t i = 1; i < g.nring; ++i)
        for (uint32_t k = i; k > 0 && g.ring[k - 1].s > g.ring[k].s; --k)
        {
            const SkyRing t = g.ring[k];
            g.ring[k] = g.ring[k - 1], g.ring[k - 1] = t;
        }
    g.sky.nrings = g.nring;
    for (uint32_t r = 0; r < g.nring; ++r)
    {
        g.sky.ring[r] = g.ring[r].s;
        ring_bearings(&g.ring[r], g.sky.color[r]);
        if (g.look_k > 0.0f) /* a borrowed weather's sky over the game's, by how far it has faded in */
        {
            float c[3];
            look_at(g.ring[r].s, c);
            for (uint32_t b = 0; b < GFX_SKY_BEARINGS; ++b)
                for (int k = 0; k < 3; ++k)
                    g.sky.color[r][b][k] += (c[k] - g.sky.color[r][b][k]) * g.look_k;
        }
    }
    ring_below();
    clouds_build();
}

/* sky.log: a line as what the sky does changes */
static void say(int what)
{
    if (!g.set.log || (what == g.said && (what != 1 || (g.said_strips == g.taken && g.said_rings == g.nring))))
        return;
    g.said = what, g.said_strips = g.taken, g.said_rings = g.nring;
    if (what == 1)
        rt_log("[recomp] sky: VanaCore's sky drawn in place of the game's dome (%u strips, %u rings, %.0f to %.0f degrees up)\n",
            g.taken, g.nring, asinf(g.ring[0].s) * 57.2958f, asinf(g.ring[g.nring - 1].s) * 57.2958f);
    else if (what == 2)
        rt_log("[recomp] sky: the game's dome is drawn: VanaCore's sky can't be (Direct3D 11, or its shader still building)\n");
    else
        rt_log("[recomp] sky: the dome's strips were taken but VanaCore's sky wasn't drawn (%u rings)\n", g.nring);
}

int sky_scene_draw(const GfxDraw* d, uint32_t prim, uint32_t nverts, uint32_t number, int round_camera, const SkyCamera* cam)
{
    /* (not number 1: the frame's first draw may be one left out before it gets here, the game's rain under VanaCore's) */
    if (number <= g.last)
        g.taken = 0, g.early = 0, g.begun = 0, g.off = !g.set.enabled && !(g.look_k > 0.0f), g.clouds_drawn = 0, g.scene++;
    g.last = number;
    if (g.off)
        return 0;
    if (!is_dome(d, prim, nverts, round_camera))
    {
        /* after the dome, the sky is due. Before it, the dome is still to come, and the sky goes behind this draw: it was given up
         * for the frame once, the game's plain dome in its place and VanaCore's clouds gone as the camera turned (issue #100,
         * 2026-12-20, Northern San d'Oria with the Starlight trees up) */
        if (!g.taken)
            g.early = 1;
        return g.taken ? 2 : 0;
    }
    /* a strip of the dome, wherever among the world's draws it comes. One that comes once the sky is drawn goes into the same
     * rings, and the sky is drawn again with it, behind what's there: left to the game it was a flat band over the sky */
    if (!g.taken && !(g.begun && same_dome(cam)))
    {
        if (!gfx_sky(NULL) || !first_strip(d, cam))
        {
            g.off = 1;
            say(2);
            return 0;
        }
        g.begun = 1;
    }
    take_strip(d, nverts);
    g.taken++;
    return 1;
}

void sky_scene_end(GfxTex* rt, GfxTex* depth, const float* view)
{
    if (!g.taken)
        return;
    gfx_set_targets(rt, 0, 0, depth);
    sky_flush(view);
}

void sky_addon_draw(void) { g.before = 1; }

void sky_flush(const float* view)
{
    if (!g.taken)
        return;
    int drawn = 0;
    view_now(view);
    g.sky.behind = g.before || g.early, g.before = 0;
    if (g.nring >= 2)
    {
        gfx_work(GFX_WORK_SKY); /* (for /vana stats; gfx_sky gives its GPU time the same part) */
        sky_build();
        drawn = gfx_sky(&g.sky);
        gfx_work(-1);
    }
    say(drawn ? 1 : 3);
    g.clouds_drawn = drawn && clouds_on();
    g.taken = 0;
}

#define SKY_DISH_WIDE 100.0f /* the game's cloud layers are dishes some 220 yalms across round the camera; its effects are narrower */
#define SKY_DISH_VERTS 24u   /* a cloud layer's vertices at the least, to tell it by its shape alone: an effect's few can be as flat */
#define SKY_OVER_OFF 0.02f   /* how far off the camera's own line a layer may be (cloud_over_camera), of its height: about a degree */

/* Whether a model is laid over (not added to) what's behind it and raised straight up or down its own axis from the camera, as a
 * cloud layer is (70 yalms up, 30 down): its origin, seen from the camera, is along its own y axis, however the view is turned */
static int cloud_over_camera(const GfxDraw* d, const float* W)
{
    const float *t = W + 12, *up = W + 4;
    const float tt = t[0] * t[0] + t[1] * t[1] + t[2] * t[2], uu = up[0] * up[0] + up[1] * up[1] + up[2] * up[2];
    const float c[3] = { t[1] * up[2] - t[2] * up[1], t[2] * up[0] - t[0] * up[2], t[0] * up[1] - t[1] * up[0] };
    return d->pipe.src == 5 && d->pipe.dst == 6 && tt > 100.0f && /* SRCALPHA, INVSRCALPHA; over 10 yalms */
           c[0] * c[0] + c[1] * c[1] + c[2] * c[2] <= SKY_OVER_OFF * SKY_OVER_OFF * tt * uu;
}

/* One of the game's cloud layers (Bastok Markets' 2026-11-29 draw log: three or four a frame after the world, round the camera,
 * blended, no depth written, 130 to 320 triangles; a lit and fogged one under them): drawn in a view with no translation, its
 * model a dish - centred on its origin, flat, all of it above (the game's y points down: -1.61 to 0 across 12.5) - and through
 * the world matrix's axes wider than SKY_DISH_WIDE (as fx_wide measures it). The sun and moon are quads, an effect narrower.
 * 2: a part of one by its shape alone, flat and all of it above its origin but off its centre or narrower. Lufaise Meadows'
 * 2026-12-11 draw log: each layer's dish (1,031 vertices, 240 across) comes with sectors of it as draws of their own (140 to
 * 185 vertices, 109 to 129 across, their middles 14 to 39 off the origin), which were drawn alone over VanaCore's clouds:
 * flat panels across the sky. A wide one straight over the camera is a cloud (1) with no dish to say so: Misareaux Coast's
 * 2026-12-12 draw logs have two of 185 vertices, 5 yalms apart, drawn on after the one dish with their texture had gone. Any
 * other sky_hides takes for a cloud by its texture (cloud_known). Of any number of vertices: is_cloud_dish asks for SKY_DISH_VERTS */
static int cloud_shape(const GfxDraw* d, uint32_t nverts, const float* V, const float* W)
{
    if (V[12] != 0.0f || V[13] != 0.0f || V[14] != 0.0f || d->vs.rhw || d->vs.prog || !d->pipe.blend || d->depth.zwrite ||
        d->vs.el[GFX_R_POSITION].type != GFX_FLOAT3)
        return 0;
    float lo[3] = { 1e30f, 1e30f, 1e30f }, hi[3] = { -1e30f, -1e30f, -1e30f }; /* the model's */
    float wlo[3] = { 1e30f, 1e30f, 1e30f }, whi[3] = { -1e30f, -1e30f, -1e30f }; /* ... through the world's axes */
    const uint32_t step = nverts > 64 ? nverts / 64 : 1;
    for (uint32_t i = 0; i < nverts; i += step)
    {
        const uint8_t* pv = vertex_elem(d, GFX_R_POSITION, i, nverts, 12);
        if (!pv)
            return 0;
        float v[3];
        memcpy(v, pv, sizeof v);
        for (int j = 0; j < 3; ++j)
        {
            const float w = v[0] * W[j] + v[1] * W[4 + j] + v[2] * W[8 + j];
            /* (not fminf/fmaxf: MSVC calls them, each with its NaN tests, for every vertex of every effect drawn; a NaN is
             * passed over here as there) */
            lo[j] = v[j] < lo[j] ? v[j] : lo[j], hi[j] = v[j] > hi[j] ? v[j] : hi[j];
            wlo[j] = w < wlo[j] ? w : wlo[j], whi[j] = w > whi[j] ? w : whi[j];
        }
    }
    const float span = fmaxf(hi[0] - lo[0], hi[2] - lo[2]);
    const float wide = fmaxf(fmaxf(whi[0] - wlo[0], whi[1] - wlo[1]), whi[2] - wlo[2]);
    if (!(span > 0.0f && hi[1] - lo[1] < 0.4f * span && hi[1] <= 0.02f * span))
        return 0;
    if (!(wide > SKY_DISH_WIDE))
        return 2;
    return (fabsf(lo[0] + hi[0]) < 0.2f * span && fabsf(lo[2] + hi[2]) < 0.2f * span) || cloud_over_camera(d, W) ? 1 : 2;
}

static int is_cloud_dish(const GfxDraw* d, uint32_t nverts, const float* V, const float* W)
{
    return nverts >= SKY_DISH_VERTS ? cloud_shape(d, nverts, V, W) : 0;
}

/* A cloud dish was drawn with this texture: kept, in place of the one longest unseen, for its parts (cloud_known) */
static void cloud_note(const GfxTex* tex)
{
    uint32_t old = 0;
    for (uint32_t i = 0; i < SKY_CLOUD_TEX; ++i)
    {
        if (g.cloud_tex[i] == tex)
        {
            g.cloud_at[i] = g.scene;
            return;
        }
        if (g.scene - g.cloud_at[i] > g.scene - g.cloud_at[old])
            old = i;
    }
    g.cloud_tex[old] = tex, g.cloud_at[old] = g.scene;
}

/* A cloud dish was drawn with this texture in one of the last SKY_CLOUD_KEEP scenes (a dish's parts come before it in the
 * frame; once its model is let go and the texture's memory is another's, no dish says so again) */
static int cloud_known(const GfxTex* tex)
{
    for (uint32_t i = 0; i < SKY_CLOUD_TEX; ++i)
        if (g.cloud_tex[i] == tex)
            return g.scene - g.cloud_at[i] <= SKY_CLOUD_KEEP;
    return 0;
}

/* Added to what's behind it (SRCALPHA or ONE onto ONE): light alone, never covering the sky. The game's stars are such a
 * dish, the same shape as its cloud layers (West Ronfaure's DAT: "star" 232 across and "stardust" 240 to the clouds' 240,
 * their effects blended 0x48, Src_One_Add, where the clouds' are 0x44, Src_InvSrc_Add) */
static int sky_additive(const GfxDraw* d)
{
    return d->pipe.blend && d->pipe.dst == 2 && d->pipe.op == 1; /* D3DBLEND_ONE, D3DBLENDOP_ADD */
}

/* An added dish drawn with a cloud layer's texture: that layer's glow, not the stars */
static int cloud_glow(const GfxDraw* d)
{
    return d->tex[0] && cloud_known(d->tex[0]);
}

int sky_hides(const GfxDraw* d, uint32_t nverts, const float* view, const float* world)
{
    if (!g.clouds_drawn || g.set.gameclouds)
        return 0;
    /* A layer's model is two draws, its solid middle and the rim that fades out, and a sector's middle can be a few triangles:
     * 11 vertices in Lufaise Meadows' cloudy and windy weathers ("cld1", whose rim has 185), drawn twice, 5 yalms apart. Its rim
     * left out and it not, it hung in the sky as a see-through, four-sided pane (2027-01-01). A cloud by the texture it has of
     * its rim, and flat and above its origin as the rest are */
    if (nverts < SKY_DISH_VERTS)
        return cloud_glow(d) && cloud_shape(d, nverts, view, world) != 0;
    const int is = is_cloud_dish(d, nverts, view, world);
    if (!is)
        return 0;
    /* an added dish is the stars, kept (dimmed by VanaCore's clouds: sky_object), unless a cloud layer was drawn with its
     * texture: a layer's glow, its model drawn again added (the "cld_" layers' second effect, 0x48 where the first is 0x44) */
    if (sky_additive(d))
        return cloud_glow(d);
    if (is == 1 && d->tex[0])
        cloud_note(d->tex[0]);
    return is == 1 || (d->tex[0] && cloud_known(d->tex[0]));
}

#define SKY_OBJECT_FAR 500.0f /* the game's sun and moon are 900 to 1000 yalms from the camera; its effects within 500 */

/* The game's sun or moon (Whitegate's 2026-11-29 draw log: after the world, in a view with no translation, added to the scene,
 * unfogged, tested against the depth and not written to it, their world matrix placing them 900 and 1000 yalms off). They're
 * drawn over the sky, so over VanaCore's clouds too: a whole sun through an overcast sky. With the clouds drawn the renderer
 * lays them on less what the cloud before each pixel keeps (GfxDraw.sky_obj) */
int sky_object(const GfxDraw* d, const float* V, const float* W, uint32_t nverts)
{
    if (!g.clouds_drawn || V[12] != 0.0f || V[13] != 0.0f || V[14] != 0.0f || d->vs.rhw || d->vs.prog ||
        !sky_additive(d) || d->depth.zwrite)
        return 0;
    if (!d->fs.fog && !d->vs.fog_vertex && W[12] * W[12] + W[13] * W[13] + W[14] * W[14] > SKY_OBJECT_FAR * SKY_OBJECT_FAR)
        return 1;
    /* ... and its stars, a dish round the camera behind VanaCore's clouds as the moon is (sky_hides keeps them), while the
     * game's clouds are left out: laid on as the scene ends, they'd be over the game's clouds kept, which cover them */
    return !g.set.gameclouds && is_cloud_dish(d, nverts, V, W) != 0 && !cloud_glow(d);
}

int sky_part(const GfxDraw* d, uint32_t prim, uint32_t nverts, const float* V, const float* W)
{
    if (V[12] != 0.0f || V[13] != 0.0f || V[14] != 0.0f)
        return 0;
    const float side = W[12] * W[12] + W[14] * W[14], far2 = side + W[13] * W[13];
    if (is_dome(d, prim, nverts, far2 == 0.0f))
        return 1;
    if (d->vs.rhw || d->vs.prog || !d->pipe.blend || d->depth.zwrite)
        return 0;
    if (sky_additive(d) && !d->fs.fog && !d->vs.fog_vertex && far2 > SKY_OBJECT_FAR * SKY_OBJECT_FAR)
        return 1;
    return side < 1.0f && is_cloud_dish(d, nverts, V, W) != 0; /* (round the camera or straight over it: not a sheet of the scenery's) */
}
