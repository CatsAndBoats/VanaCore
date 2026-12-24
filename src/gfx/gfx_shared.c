/* gfx_shared.h: what both back ends' scene effects do the same way. */
#define COBJMACROS
#include "gfx_shared.h"
#include "gfx_thread.h" /* (the lights from the game's thread queued in order with its draws, [graphics.effects] gfxthread) */

#include <windows.h>
#include <dxgi.h>
#include <float.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void gfx_player_light(const GfxScene* s, float strength, float radius, float warm, float day, float plight[4], float plight2[4])
{
    memset(plight, 0, 4 * sizeof(float));
    memset(plight2, 0, 4 * sizeof(float));
    /* the night is the clock's (night_clock), not Night's: the lamp is lit through the night whatever [graphics.effects] night
     * is ("Player light does not work unless Night = Dark", 2026-12-03: it was s->night's, 0 with Night off) */
    const float on = fminf(fmaxf(strength, 0.0f), 2.0f), nc = fminf(fmaxf(s->night_clock, 0.0f), 1.0f), k = on * nc;
    /* by day (and indoors) a lamp adds nothing a reader sees on ground the sun already lights: there the pool shows by what is
     * round it going darker, up to 0.9 of its light off at 1, less as the night comes in: with Night off at night the world was
     * darkened round the player as by day (2026-11-05, the grass dropped by half when Night was switched off at 03:12) */
    const float dim = on > 0.0f ? 0.9f * fminf(fmaxf(day, 0.0f), 1.0f) * (1.0f - nc) : 0.0f;
    if (!(k > 0.0f || dim > 0.0f) || s->focus[3] == 0.0f)
        return;
    const float* v = s->view;
    const float* f = s->focus;
    for (int i = 0; i < 3; ++i)
        plight[i] = f[0] * v[i] + f[1] * v[4 + i] + f[2] * v[8 + i] + v[12 + i];
    const float r = fminf(fmaxf(radius, 2.0f), 30.0f), w = fminf(fmaxf(warm, 0.0f), 1.0f);
    plight[3] = r;
    /* with Dark night on (s->night), 2.5 at 1: about the light the night took away (d3d8_night.h: the ambient to a quarter, the
     * moon's to two thirds) given back under the lamp; without it nothing was taken and the game's night is lit already, so 1
     * (the pool twice as bright as what is round it). warm leans it to a torch's orange */
    const float gain = (s->night > 0.0f ? 2.5f : 1.0f) * k, tint[3] = { 1.0f, 1.0f - 0.22f * w, 1.0f - 0.48f * w };
    for (int i = 0; i < 3; ++i)
        plight2[i] = gain * tint[i];
    plight2[3] = dim;
}

/* The spell lights (gfx_shared.h): the places a spell or an ability is being drawn at, gathered from its draws. A place
 * lives while its draws keep coming: `seen` counts this frame's, `in` eases to 1 while any came and to 0 once they stop
 * - a spell's particles are drawn in bursts, and a light that followed them exactly flickered. `at` is the average of the
 * frame's draws, so one effect's many sprites give one light in the middle of them, not four at its edges. */
static struct
{
    float at[3];  /* where it is in the world */
    float sum[3]; /* ... this frame's draws added up, for the average */
    float in;     /* how far it is faded in, 0..1 */
    unsigned seen; /* this frame's draws */
    int live;
} g_slight[GFX_SPELL_LIGHTS];
static uint64_t g_slight_ns; /* when gfx_spell_lights last eased them */
static int g_slight_want;    /* the back end is reading them (gfx_spell_lights_want) */

void gfx_spell_lights_forget(void)
{
    memset(g_slight, 0, sizeof g_slight);
    g_slight_ns = 0;
}

void gfx_spell_lights_want(int on)
{
    if (!on && g_slight_want)
        gfx_spell_lights_forget(); /* nothing will read them, so nothing would clear what the draws keep adding */
    g_slight_want = on != 0;
}

void gfx_spell_light_add(const float p[3])
{
    if (gfx_thread_light(0, p, 3, 0.0f, 0.0f))
        return;
    if (!g_slight_want)
        return;
    /* the place it belongs to: the nearest within SPELL_LIGHT_MERGE of it */
    int at = -1;
    float best = SPELL_LIGHT_MERGE * SPELL_LIGHT_MERGE;
    for (int i = 0; i < GFX_SPELL_LIGHTS; ++i)
    {
        if (!g_slight[i].live)
            continue;
        const float dx = p[0] - g_slight[i].at[0], dy = p[1] - g_slight[i].at[1], dz = p[2] - g_slight[i].at[2];
        const float d2 = dx * dx + dy * dy + dz * dz;
        if (d2 < best)
            best = d2, at = i;
    }
    /* ... else a place of its own: a free one, else the faintest of those no draw has reached this frame (a light on its
     * way out gives way to one being cast now; four being cast at once keep theirs) */
    if (at < 0)
    {
        float faintest = 1e30f;
        for (int i = 0; i < GFX_SPELL_LIGHTS; ++i)
        {
            if (g_slight[i].seen)
                continue;
            const float k = g_slight[i].live ? g_slight[i].in : -1.0f;
            if (k < faintest)
                faintest = k, at = i;
        }
        if (at < 0)
            return;
        g_slight[at].live = 1, g_slight[at].in = 0.0f, g_slight[at].seen = 0;
        g_slight[at].sum[0] = g_slight[at].sum[1] = g_slight[at].sum[2] = 0.0f;
        memcpy(g_slight[at].at, p, 3 * sizeof(float));
    }
    for (int j = 0; j < 3; ++j)
        g_slight[at].sum[j] += p[j];
    ++g_slight[at].seen;
}

unsigned gfx_spell_lights(float out[GFX_SPELL_LIGHTS][4])
{
    /* in over a tenth of a second, out over a third: a cast ends on a frame, but a light that went with it popped */
    const uint64_t now = gfx_now_ns();
    const float dt = g_slight_ns && now > g_slight_ns ? fminf((float)((double)(now - g_slight_ns) * 1e-9), 0.1f) : 0.0f;
    g_slight_ns = now;
    unsigned n = 0;
    memset(out, 0, GFX_SPELL_LIGHTS * 4 * sizeof(float));
    for (int i = 0; i < GFX_SPELL_LIGHTS; ++i)
    {
        if (!g_slight[i].live)
            continue;
        if (g_slight[i].seen)
        {
            for (int j = 0; j < 3; ++j)
                g_slight[i].at[j] = g_slight[i].sum[j] / (float)g_slight[i].seen;
            g_slight[i].in = fminf(g_slight[i].in + dt * 10.0f, 1.0f);
        }
        else
            g_slight[i].in -= dt * 3.0f;
        g_slight[i].sum[0] = g_slight[i].sum[1] = g_slight[i].sum[2] = 0.0f;
        g_slight[i].seen = 0;
        if (!(g_slight[i].in > 0.0f))
        {
            g_slight[i].live = 0, g_slight[i].in = 0.0f;
            continue;
        }
        /* in its own slot, not packed: the colour the GPU keeps for a light (fx_els) is kept by slot, and a light that
         * shifted down a place as an earlier one went out would take the colour of the one that left */
        memcpy(out[i], g_slight[i].at, 3 * sizeof(float));
        out[i][3] = g_slight[i].in;
        ++n;
    }
    return n;
}

/* The characters a lamp's light can be blocked by (gfx_shared.h) */
static float g_lamp_chars[256][4];
static unsigned g_lamp_nchars;

/* The zone's own lights and its other effects' places (gfx_shared.h) */
#define ZONE_LIGHTS_MOST 512
#define ZONE_PLACES_MOST 2048
#define ZONE_LIGHT_FLOATS 9 /* [7] its power now, [8] 1: a street lamp's, by its hours (vanacore_gfx_set_zone_lights) */
static float g_zone_lights[ZONE_LIGHTS_MOST][ZONE_LIGHT_FLOATS];
static float g_zone_places[ZONE_PLACES_MOST][3];
static unsigned g_zone_nlights, g_zone_nplaces;

/* The placed lights (gfx_shared.h), and the zone's light each copy takes after (-1 none) */
static float g_placed[GFX_PLACED_LIGHTS][GFX_PLACED_FLOATS];
static int g_placed_from[GFX_PLACED_LIGHTS];
static unsigned g_placed_n;
static float g_zone_dim[ZONE_LIGHTS_MOST]; /* each zone light's brightness times what a placed copy of it asks (dim) */
static float g_lamps[3] = { 1.0f, 1.0f, 0.0f }; /* intensity and reach multipliers, shadow strength (off unless requested) */
static int g_placed_shadows; /* a configured lamp may need character casters before this frame's lights are gathered */

/* each copy's light: the zone's own nearest it across the ground, within GFX_PLACED_COPY */
static void placed_resolve(void)
{
    for (unsigned j = 0; j < ZONE_LIGHTS_MOST; ++j)
        g_zone_dim[j] = 1.0f;
    g_lamps[0] = g_lamps[1] = 1.0f;
    g_lamps[2] = 0.0f;
    for (unsigned i = 0; i < g_placed_n; ++i)
    {
        const float* p = g_placed[i];
        float best = GFX_PLACED_COPY * GFX_PLACED_COPY;
        g_placed_from[i] = -1;
        if (p[11] == 3.0f)
            g_lamps[0] = p[7], g_lamps[1] = p[3], g_lamps[2] = p[8];
        for (unsigned j = 0; p[11] == 1.0f && j < g_zone_nlights; ++j)
        {
            const float dx = g_zone_lights[j][0] - p[0], dz = g_zone_lights[j][2] - p[2];
            if (dx * dx + dz * dz < best)
                best = dx * dx + dz * dz, g_placed_from[i] = (int)j;
        }
        if (g_placed_from[i] >= 0)
            g_zone_dim[g_placed_from[i]] = p[12];
    }
}

static void lamp_flames_forget(void); /* (below, with the lamp lights) */

/* What the lamp lights go by (gfx_shared.h gfx_lamp_link_set) */
static struct
{
    float clock, weather, in, dark;
} g_link = { 1.0f, 0.0f, 0.0f, 0.0f };

void gfx_lamp_weather_set(float dark) { g_link.dark = fminf(fmaxf(dark, 0.0f), 1.0f); }
float gfx_lamp_weather(void) { return g_link.dark; }

/* a zone light's power now: a street lamp's is up by day under a dark weather */
static float zone_power(const float* l)
{
    return l[8] > 0.0f ? fmaxf(l[7], g_link.weather) : l[7];
}

/* how much of itself a light at `at` with no hours of its own has now: the nearest street lamp's power, else the clock's share */
static float lamp_link(const float at[3])
{
    float best = FLT_MAX, k = fmaxf(g_link.clock, g_link.weather);
    for (unsigned i = 0; i < g_zone_nlights; ++i)
    {
        const float* l = g_zone_lights[i];
        const float dx = l[0] - at[0], dy = l[1] - at[1], dz = l[2] - at[2], d2 = dx * dx + dy * dy + dz * dz;
        if (l[8] > 0.0f && d2 < best)
            best = d2, k = fminf(zone_power(l), 1.0f);
    }
    return k + (1.0f - k) * g_link.in;
}

float gfx_lamp_link_set(float clock, float weather, float in)
{
    g_link.clock = clock, g_link.weather = weather, g_link.in = in;
    float most = -1.0f;
    for (unsigned i = 0; i < g_zone_nlights; ++i)
        if (g_zone_lights[i][8] > 0.0f)
            most = fmaxf(most, fminf(zone_power(g_zone_lights[i]), 1.0f));
    if (most < 0.0f)
        most = fmaxf(clock, weather);
    return most + (1.0f - most) * in;
}

void gfx_zone_lights_set(const float* lights, unsigned count, const float* places, unsigned nplaces)
{
    gfx_thread_sync(); /* (VanaCore's, once a Vana'diel minute: the back end reads them) */
    g_zone_nlights = lights ? (count < ZONE_LIGHTS_MOST ? count : ZONE_LIGHTS_MOST) : 0;
    g_zone_nplaces = places ? (nplaces < ZONE_PLACES_MOST ? nplaces : ZONE_PLACES_MOST) : 0;
    if (g_zone_nlights)
        memcpy(g_zone_lights, lights, g_zone_nlights * sizeof g_zone_lights[0]);
    /* (the zone's effects' places changed - another zone, not the lights' power by the hour: its flames are forgotten) */
    uint32_t sum = 2166136261u;
    for (unsigned i = 0; places && i < g_zone_nplaces * 3; ++i)
    {
        uint32_t b;
        memcpy(&b, &places[i], 4);
        sum = (sum ^ b) * 16777619u;
    }
    static uint32_t g_places_sum;
    if (sum != g_places_sum)
        g_places_sum = sum, lamp_flames_forget();
    if (g_zone_nplaces)
        memcpy(g_zone_places, places, g_zone_nplaces * sizeof g_zone_places[0]);
    placed_resolve();
}

/* Where the shown sub-area's own effects are (gfx_shared.h gfx_sub_places_set) */
static float g_sub_places[ZONE_PLACES_MOST][3];
static unsigned g_sub_nplaces;

void gfx_sub_places_set(const float* places, unsigned nplaces)
{
    g_sub_nplaces = places ? (nplaces < ZONE_PLACES_MOST ? nplaces : ZONE_PLACES_MOST) : 0;
    if (g_sub_nplaces)
        memcpy(g_sub_places, places, g_sub_nplaces * sizeof g_sub_places[0]);
}

static float place_near(const float* places, unsigned count, const float p[3], float best)
{
    for (unsigned i = 0; i < count; ++i)
    {
        const float* at = places + i * 3;
        const float dx = p[0] - at[0], dz = p[2] - at[2], d2 = dx * dx + dz * dz;
        if (d2 <= 1.5f * 1.5f && d2 < best && fabsf(p[1] - at[1]) <= 2.0f)
            best = d2;
    }
    return best;
}

float gfx_zone_effect_near(const float p[3])
{
    return place_near(g_sub_places[0], g_sub_nplaces, p, place_near(g_zone_places[0], g_zone_nplaces, p, 1e30f));
}

void gfx_placed_lights_set(const float* lights, unsigned count)
{
    gfx_thread_sync();
    g_placed_n = lights ? (count < GFX_PLACED_LIGHTS ? count : GFX_PLACED_LIGHTS) : 0;
    if (g_placed_n)
        memcpy(g_placed, lights, g_placed_n * sizeof g_placed[0]);
    g_placed_shadows = 0;
    for (unsigned i = 0; i < g_placed_n; ++i)
        if (g_placed[i][8] == -1.0f || g_placed[i][8] > 0.0f) /* true or a positive strength, not a tint-only flame */
            g_placed_shadows = 1;
    placed_resolve();
}

int gfx_placed_shadows_wanted(void) { return g_placed_shadows; }

static float g_water_refl[3]; /* gfx_set_water_refl's (gfx_shared.h) */
void gfx_set_water_refl(float strength, float reach, float ripples)
{
    g_water_refl[0] = strength > 0.0f ? strength : 0.0f, g_water_refl[1] = reach, g_water_refl[2] = ripples;
}
const float* gfx_water_refl(void) { return g_water_refl; }

static volatile int g_water_rays, g_water_rays_ready; /* (the second written on the back end's thread, read on the game's) */
void gfx_set_water_rays(int wanted) { g_water_rays = wanted; }
int gfx_water_rays(void) { return g_water_rays; }
void gfx_set_water_rays_ready(int ready) { g_water_rays_ready = ready; }
int gfx_water_rays_ready(void) { return g_water_rays_ready; }

const float* gfx_placed_light(unsigned id)
{
    return id >= GFX_PLACED_ID && id - GFX_PLACED_ID < g_placed_n ? g_placed[id - GFX_PLACED_ID] : NULL;
}

const float* gfx_placed_flame(const float at[3], float out[4])
{
    float best = GFX_PLACED_FLAME * GFX_PLACED_FLAME;
    const float* found = NULL;
    for (unsigned i = 0; i < g_placed_n; ++i)
    {
        const float* p = g_placed[i];
        const float dx = p[0] - at[0], dz = p[2] - at[2];
        if (p[11] != 2.0f || !(dx * dx + dz * dz < best))
            continue;
        best = dx * dx + dz * dz, found = p;
        const int tint = p[4] == p[4];
        for (int j = 0; j < 3; ++j)
            out[j] = tint ? p[4 + j] : 1.0f;
        out[3] = p[7];
    }
    return found;
}

void gfx_placed_lamps(float out[3])
{
    memcpy(out, g_lamps, sizeof g_lamps);
}

/* how far one of the zone's lights reaches: `reach` for the 10 units the game has most of them reach */
static float zone_reach(float range, float reach)
{
    return fminf(reach * fminf(fmaxf(range * 0.1f, 0.3f), 2.0f), 60.0f);
}

/* the pick's light i - the zone's own light i, then the placed lights - as it is now: where it is and how bright (at[3]), its colour
 * and how far it reaches (color[3]). 0: it's out */
static int pick_light(unsigned i, float reach, float at[4], float color[4])
{
    if (i < g_zone_nlights)
    {
        const float* l = g_zone_lights[i];
        memcpy(at, l, 3 * sizeof(float));
        memcpy(color, &l[4], 3 * sizeof(float));
        at[3] = fminf(zone_power(l), 2.0f) * g_zone_dim[i] * g_lamps[0], color[3] = fminf(zone_reach(l[3], reach) * g_lamps[1], 60.0f);
        return zone_power(l) > 0.0f;
    }
    i -= g_zone_nlights;
    const float* p = g_placed[i];
    const float* from = g_placed_from[i] >= 0 ? g_zone_lights[g_placed_from[i]] : NULL;
    if ((p[11] == 1.0f && !from) || p[11] >= 2.0f) /* (a flame's or lamps' entry is no light of its own: gfx_placed_flame, _lamps) */
        return 0;
    memcpy(at, p, 3 * sizeof(float));
    if (p[1] != p[1])
        at[1] = from ? from[1] : 0.0f;
    memcpy(color, p[4] == p[4] || !from ? &p[4] : &from[4], 3 * sizeof(float));
    at[3] = p[7] * (from ? fminf(zone_power(from), 2.0f) : 1.0f);
    color[3] = p[3] == p[3] ? p[3] : from ? zone_reach(from[3], reach) : 0.0f;
    return at[3] > 0.0f && color[3] > 0.0f && fmaxf(color[0], fmaxf(color[1], color[2])) > 0.0f;
}

/* ... and whether it has a street lamp's hours, its own or (a copy) the one's it takes after */
static int pick_hours(unsigned i)
{
    const int of = i < g_zone_nlights ? (int)i : g_placed_from[i - g_zone_nlights];
    return of >= 0 && g_zone_lights[of][8] > 0.0f;
}

unsigned gfx_zone_lights_pick(float at[GFX_ZONE_PICK][4], float color[GFX_ZONE_PICK][4], unsigned ids[GFX_ZONE_PICK], const float cam[3],
    float reach, unsigned most)
{
    /* the nearest the camera, and one more for the fade */
    most = most > GFX_ZONE_PICK ? GFX_ZONE_PICK : most;
    unsigned which[GFX_ZONE_PICK + 1], n = 0;
    float key[GFX_ZONE_PICK + 1];
    memset(at, 0, GFX_ZONE_PICK * 4 * sizeof(float));
    memset(color, 0, GFX_ZONE_PICK * 4 * sizeof(float));
    for (unsigned i = 0; i < g_zone_nlights + g_placed_n; ++i)
    {
        float a[4], c[4];
        if (!pick_light(i, reach, a, c))
            continue;
        const float dx = a[0] - cam[0], dy = a[1] - cam[1], dz = a[2] - cam[2];
        const float d = sqrtf(dx * dx + dy * dy + dz * dz);
        if (d > GFX_LAMP_FAR || (n == most + 1 && d >= key[most]))
            continue;
        unsigned k = n < most + 1 ? n++ : most;
        while (k > 0 && key[k - 1] > d)
            key[k] = key[k - 1], which[k] = which[k - 1], --k;
        key[k] = d, which[k] = i;
    }
    const float edge = n > most ? key[most] : GFX_LAMP_FAR;
    const unsigned lit = n < most ? n : most;
    for (unsigned k = 0; k < lit; ++k)
    {
        pick_light(which[k], reach, at[k], color[k]);
        at[k][3] *= fminf(fmaxf((edge - key[k]) / (0.2f * edge + 1e-3f), 0.0f), 1.0f) * (pick_hours(which[k]) ? 1.0f : lamp_link(at[k]));
        if (ids)
            ids[k] = which[k] < g_zone_nlights ? which[k] : GFX_PLACED_ID + (which[k] - g_zone_nlights);
    }
    return lit;
}

/* Whether a flame drawn at p is one of the zone's own effects' (2.5 units across the ground, 4 up or down: its sprites rise) and has
 * none of the zone's lights by it (within 5): that place, the nearest across the ground (the first was taken till 2026-12-09, and
 * a Mog House's fire stood at the place behind it, 0.75 deep in the hearth) */
static const float* zone_flame(const float p[3])
{
    for (unsigned i = 0; i < g_zone_nlights; ++i)
    {
        const float* l = g_zone_lights[i];
        const float dx = p[0] - l[0], dy = p[1] - l[1], dz = p[2] - l[2];
        if (dx * dx + dy * dy + dz * dz < 25.0f)
            return NULL;
    }
    const float* best = NULL;
    float best2 = 2.5f * 2.5f;
    for (unsigned i = 0; i < g_zone_nplaces; ++i)
    {
        const float* a = g_zone_places[i];
        const float dx = p[0] - a[0], dz = p[2] - a[2];
        if (dx * dx + dz * dz < best2 && fabsf(p[1] - a[1]) < 4.0f)
            best2 = dx * dx + dz * dz, best = a;
    }
    return best;
}

/* The lamp lights of the second kind (gfx_shared.h): the zone's flames, every one found remembered for the zone, the nearest lit.
 * A flame: `at` where its light stands (the zone's place across, its draws' height), `sum`/`seen` this frame's draws' height, `drawn`
 * the seconds it has been drawn in all (a second: confirmed), `missed` the seconds it has gone undrawn where the game would draw
 * it, `out` put out by that (a street lamp by day), `slot` its light's place (-1 none). */
static struct
{
    float at[3], sum, drawn, missed, size; /* size: its widest draw's radius (0: not known, from a cache without it) */
    unsigned seen;
    int out, slot, now; /* now: drawn since the lamps' hours last changed */
} g_flame[LAMP_FLAMES_MOST];
static unsigned g_nflames;
/* the lit ones' places: their flame (-1 none), how lit (eased in and out), `born` taken since the last gfx_lamp_lights */
static struct
{
    int flame, born;
    float in;
} g_lamp[GFX_LAMP_LIGHTS];
static uint64_t g_lamp_ns;
static int g_lamp_want;
static int g_lamp_night = 1; /* the zone's street lamps' hours (gfx_lamp_flames_hours): a flame not drawn since is lit only in them */

/* a flame that gives no light: put out (undrawn where the game would draw it), or not drawn since the hours changed outside
 * the lamps' hours (a street lamp's flame from the cache by day: lit, Josh 2026-12-09). Neither by day while a dark weather has the
 * lamps on: the game draws no street lamp's flame then */
#define LAMP_DARK(f) ((g_lamp_night || !(g_link.weather > 0.0f)) && (g_flame[f].out || (!g_flame[f].now && !g_lamp_night)))

static void lamp_slots_clear(void)
{
    for (int i = 0; i < GFX_LAMP_LIGHTS; ++i)
        g_lamp[i].flame = -1, g_lamp[i].born = 0, g_lamp[i].in = 0.0f;
    for (unsigned f = 0; f < g_nflames; ++f)
        g_flame[f].slot = -1;
}

void gfx_lamp_lights_forget(void)
{
    lamp_slots_clear();
    g_lamp_ns = 0;
}

/* the zone's flames forgotten (its effects' places changed: another zone) */
static void lamp_flames_forget(void)
{
    g_nflames = 0;
    gfx_lamp_lights_forget();
}

void gfx_lamp_lights_want(int on)
{
    if (!on && g_lamp_want)
        gfx_lamp_lights_forget();
    g_lamp_want = on != 0;
}

int gfx_zone_lights_lit(void)
{
    return g_lamp_want && g_zone_nlights;
}

/* the flame within LAMP_FLAME_ONE across of `p`, the nearest; -1 none */
#define LAMP_FLAME_ONE 1.5f
/* a flame whose widest draw is this wide across its middle (world units) or more lights at its full strength; a smaller one as much
 * less, to LAMP_SIZE_LEAST of it */
#define LAMP_SIZE_FULL 1.5f
#define LAMP_SIZE_LEAST 0.15f
static int lamp_flame_near(const float p[3])
{
    int at = -1;
    float best = LAMP_FLAME_ONE * LAMP_FLAME_ONE;
    for (unsigned f = 0; f < g_nflames; ++f)
    {
        const float dx = p[0] - g_flame[f].at[0], dz = p[2] - g_flame[f].at[2];
        if (dx * dx + dz * dz < best)
            best = dx * dx + dz * dz, at = (int)f;
    }
    return at;
}

static int lamp_flame_new(const float place[3], float height)
{
    if (g_nflames == LAMP_FLAMES_MOST)
        return -1;
    const int f = (int)g_nflames++;
    memset(&g_flame[f], 0, sizeof g_flame[f]);
    g_flame[f].at[0] = place[0], g_flame[f].at[1] = height, g_flame[f].at[2] = place[2];
    g_flame[f].slot = -1;
    return f;
}

void gfx_lamp_light_add(const float p[3], float far2, float radius)
{
    if (gfx_thread_light(1, p, 3, far2, radius))
        return;
    (void)far2;
    if (!g_lamp_want)
        return;
    int at = -1;
    float best = LAMP_LIGHT_MERGE * LAMP_LIGHT_MERGE;
    for (unsigned f = 0; f < g_nflames; ++f)
    {
        const float dx = p[0] - g_flame[f].at[0], dy = p[1] - g_flame[f].at[1], dz = p[2] - g_flame[f].at[2];
        const float d2 = dx * dx + dy * dy + dz * dz;
        if (d2 < best)
            best = d2, at = (int)f;
    }
    if (at < 0)
    {
        /* (where the zone itself puts the flame: the light stands over it, not at its sprites' middle, which swings with the camera) */
        const float* zp = zone_flame(p);
        if (!zp)
            return;
        /* (one lamp, one light: a lamp's effects at places close together across, its glow over its flame, made a second light
         * there, Lower Jeuno 2026-12-09) */
        at = lamp_flame_near(zp);
        if (at < 0 && (at = lamp_flame_new(zp, p[1])) < 0)
            return;
    }
    g_flame[at].sum += p[1];
    g_flame[at].size = fmaxf(g_flame[at].size, radius);
    ++g_flame[at].seen;
}

unsigned gfx_lamp_flames(float* out, unsigned most)
{
    gfx_thread_sync(); /* (every 5 s: the back end writes them) */
    unsigned n = 0;
    for (unsigned f = 0; f < g_nflames && n < most; ++f)
        if (g_flame[f].drawn >= 1.0f)
            memcpy(out + 4 * n, g_flame[f].at, 3 * sizeof(float)), out[4 * n + 3] = g_flame[f].size, ++n;
    return n;
}

void gfx_lamp_flames_hours(int lit)
{
    gfx_thread_sync();
    /* (the hours changed: every flame starts again from them, lit or not till drawn or undrawn in view) */
    if ((lit != 0) != g_lamp_night)
        for (unsigned f = 0; f < g_nflames; ++f)
            g_flame[f].out = 0, g_flame[f].now = 0, g_flame[f].missed = 0.0f;
    g_lamp_night = lit != 0;
}

void gfx_lamp_flames_seed(const float* xyz, unsigned count)
{
    gfx_thread_sync();
    for (unsigned i = 0; i < count; ++i)
    {
        const float* p = xyz + 4 * i;
        const float* zp = zone_flame(p);
        if (!zp || lamp_flame_near(zp) >= 0)
            continue;
        const int f = lamp_flame_new(zp, p[1]);
        if (f >= 0)
            g_flame[f].drawn = 1.0f, g_flame[f].size = p[3]; /* (confirmed: its height and size as found then) */
    }
}

/* each flame as it is this frame: its height eased toward its draws' for its first second, then held (the sprites' middle rises and
 * falls with the camera's tilt), and put out when undrawn where the game would draw it - within 35 units and 37 degrees of straight
 * ahead - for 3 seconds; lit again when drawn */
static void lamp_flames_step(float dt, const float cam[3], const float ahead[3])
{
    for (unsigned f = 0; f < g_nflames; ++f)
    {
        if (g_flame[f].seen)
        {
            const float k = fminf(dt * 6.0f, 1.0f);
            if (g_flame[f].drawn < 1.0f)
                g_flame[f].at[1] += (g_flame[f].sum / (float)g_flame[f].seen - g_flame[f].at[1]) * k;
            g_flame[f].drawn += dt, g_flame[f].missed = 0.0f, g_flame[f].out = 0, g_flame[f].now = 1;
        }
        else
        {
            const float dx = g_flame[f].at[0] - cam[0], dy = g_flame[f].at[1] - cam[1], dz = g_flame[f].at[2] - cam[2];
            const float d2 = dx * dx + dy * dy + dz * dz;
            if (d2 < 35.0f * 35.0f && dx * ahead[0] + dy * ahead[1] + dz * ahead[2] > 0.8f * sqrtf(d2))
            {
                g_flame[f].missed += dt;
                if (g_flame[f].missed >= 3.0f)
                    g_flame[f].out = 1;
            }
        }
        g_flame[f].sum = 0.0f, g_flame[f].seen = 0;
    }
}

/* which flames are lit: those lit stay while lit; a free place takes the nearest unlit; then the farthest lit gives its place to
 * the nearest unlit if that is well nearer (half as far, squared: two as far as each other don't take turns) */
static void lamp_slots_pick(const float cam[3], int most)
{
    float d2[LAMP_FLAMES_MOST];
    for (unsigned f = 0; f < g_nflames; ++f)
    {
        const float dx = g_flame[f].at[0] - cam[0], dy = g_flame[f].at[1] - cam[1], dz = g_flame[f].at[2] - cam[2];
        d2[f] = dx * dx + dy * dy + dz * dz;
    }
    for (int pass = 0; pass < most; ++pass)
    {
        int near_f = -1, free_s = -1, far_s = -1;
        for (unsigned f = 0; f < g_nflames; ++f)
            if (g_flame[f].slot < 0 && !LAMP_DARK(f) && g_flame[f].drawn > 0.0f && (near_f < 0 || d2[f] < d2[near_f]))
                near_f = (int)f;
        if (near_f < 0)
            return;
        for (int i = 0; i < most; ++i)
        {
            if (g_lamp[i].flame < 0)
            {
                if (free_s < 0)
                    free_s = i;
            }
            else if (far_s < 0 || d2[g_lamp[i].flame] > d2[g_lamp[far_s].flame])
                far_s = i;
        }
        int s = free_s;
        if (s < 0 && far_s >= 0 && d2[near_f] < 0.5f * d2[g_lamp[far_s].flame])
            s = far_s;
        if (s < 0)
            return;
        if (g_lamp[s].flame >= 0)
            g_flame[g_lamp[s].flame].slot = -1;
        g_lamp[s].flame = near_f, g_lamp[s].born = 1, g_lamp[s].in = 0.0f;
        g_flame[near_f].slot = s;
    }
}

unsigned gfx_lamp_lights(float out[GFX_LAMP_LIGHTS][4], const float cam[3], const float ahead[3], unsigned most)
{
    static int ready; /* (the places start with no flame: -1, not the 0 they're made with) */
    if (!ready)
        ready = 1, lamp_slots_clear();
    /* in over a quarter of a second, out over half of one */
    const uint64_t now = gfx_now_ns();
    const float dt = g_lamp_ns && now > g_lamp_ns ? fminf((float)((double)(now - g_lamp_ns) * 1e-9), 0.1f) : 0.0f;
    g_lamp_ns = now;
    lamp_flames_step(dt, cam, ahead);
    /* (the places past `most` let go at once: Lamp Count lowered) */
    most = most < 1 ? 1 : most > GFX_LAMP_LIGHTS ? GFX_LAMP_LIGHTS : most;
    for (unsigned i = most; i < GFX_LAMP_LIGHTS; ++i)
        if (g_lamp[i].flame >= 0)
            g_flame[g_lamp[i].flame].slot = -1, g_lamp[i].flame = -1;
    /* (a lit one put out fades, and gives its place up once dark) */
    for (int i = 0; i < GFX_LAMP_LIGHTS; ++i)
        if (g_lamp[i].flame >= 0 && LAMP_DARK(g_lamp[i].flame) && !g_lamp[i].born && !(g_lamp[i].in > 0.0f))
            g_flame[g_lamp[i].flame].slot = -1, g_lamp[i].flame = -1;
    lamp_slots_pick(cam, (int)most);
    unsigned n = 0;
    memset(out, 0, GFX_LAMP_LIGHTS * 4 * sizeof(float));
    for (int i = 0; i < GFX_LAMP_LIGHTS; ++i)
    {
        if (g_lamp[i].flame < 0)
            continue;
        if (g_lamp[i].born)
        {
            g_lamp[i].born = 0, g_lamp[i].in = 0.0f; /* out once at 0: the slot's last lamp's colour is let go (fx_els) */
            continue;
        }
        const int f = g_lamp[i].flame;
        g_lamp[i].in = LAMP_DARK(f) ? g_lamp[i].in - dt * 2.0f : fminf(g_lamp[i].in + dt * 4.0f, 1.0f);
        if (!(g_lamp[i].in > 0.0f))
        {
            g_lamp[i].in = 0.0f;
            continue;
        }
        memcpy(out[i], g_flame[f].at, 3 * sizeof(float));
        /* (lit from the flame's top, not its draws' middle, which is low in a fireplace: from there only a character's legs stood in
         * its way, and their shadows ran long over the floor and changed as the player walked to and from it (2026-12-09). Up is -y) */
        out[i][1] -= LAMP_LIGHT_LIFT;
        /* (as bright as the flame is big: Waughroon Shrine's six small lanterns, each lit as a hearth, blew its arena out to flat
         * orange, Josh 2026-12-09) */
        const float big = g_flame[f].size > 0.0f ? fminf(fmaxf(g_flame[f].size / LAMP_SIZE_FULL, LAMP_SIZE_LEAST), 1.0f) : 1.0f;
        out[i][3] = g_lamp[i].in * big * lamp_link(g_flame[f].at);
        ++n;
    }
    return n;
}

int gfx_lamp_slot_taken(unsigned i)
{
    return i < GFX_LAMP_LIGHTS && g_lamp[i].flame >= 0;
}

void gfx_lamp_chars_set(const float* xyzr, unsigned count)
{
    if (gfx_thread_light(2, xyzr, count * 4u, 0.0f, 0.0f))
        return;
    unsigned n = 0;
    for (unsigned i = 0; i < count && n < 256; ++i)
        if (xyzr[i * 4 + 3] >= 0.0f || xyzr[i * 4 + 3] == -2.0f) /* (under 0: a fixture; -2 one that may have a body) */
            memcpy(g_lamp_chars[n++], &xyzr[i * 4], 4 * sizeof(float));
    g_lamp_nchars = n;
}

unsigned gfx_lamp_chars(const float cam[3], float out[GFX_LAMP_CANDIDATES][4])
{
    float far2[GFX_LAMP_CANDIDATES];
    unsigned n = 0;
    memset(out, 0, GFX_LAMP_CANDIDATES * 4 * sizeof(float));
    for (unsigned i = 0; i < g_lamp_nchars; ++i)
    {
        const float* c = g_lamp_chars[i];
        const float dx = c[0] - cam[0], dy = c[1] - cam[1], dz = c[2] - cam[2], d2 = dx * dx + dy * dy + dz * dz;
        unsigned at = n;
        if (n == GFX_LAMP_CANDIDATES) /* full: in the farthest's place, if nearer than it */
        {
            at = 0;
            for (unsigned k = 1; k < n; ++k)
                if (far2[k] > far2[at])
                    at = k;
            if (!(d2 < far2[at]))
                continue;
        }
        else
            ++n;
        far2[at] = d2;
        memcpy(out[at], c, 3 * sizeof(float));
        /* a body's radius: a player's about a third of a unit; a bigger hitbox, a wider body */
        out[at][3] = fminf(fmaxf(0.3f + 0.15f * c[3], 0.3f), 2.5f);
        if (c[3] < 0.0f) /* (a type 2 NPC: kept only if a character's draw stands there, gfx_d3d12.c lamp_chars) */
            out[at][3] = -out[at][3];
    }
    return n;
}

void gfx_grass_lines(float strength, float width, float depth, float fade, float vh, const float toon[4], const float toon2[4],
    float toon4[4])
{
    memset(toon4, 0, 4 * sizeof(float));
    if (!(strength > 0.0f))
        return;
    const float lw = width * vh / 1080.0f;
    toon4[0] = fminf(strength, 1.0f);
    toon4[1] = width > 0.0f ? fmaxf(lw, 1.0f) : toon[1];
    toon4[2] = depth > 0.0f ? fmaxf(depth, 1e-3f) : toon[2];
    toon4[3] = fade > 0.0f ? fade : toon2[0];
}

static float g_pool[16]; /* gfx_player_pool's; g_pool[3] (the radius) 0: none this frame */
static float g_hfog[16]; /* gfx_height_fog's; g_hfog[3] (the density) 0: none this frame */

void gfx_player_pool_keep(const float plight[4], const float plight2[4], const float up[3])
{
    memset(g_pool, 0, sizeof g_pool);
    if (plight[3] <= 0.0f)
        return;
    memcpy(g_pool, plight, 4 * sizeof(float));
    memcpy(g_pool + 4, plight2, 4 * sizeof(float));
    memcpy(g_pool + 8, up, 3 * sizeof(float));
}

void gfx_player_pool_forget(void) { g_pool[3] = 0.0f, g_hfog[3] = 0.0f; }

/* The height fog's bottom: the world height (FFXI's y, which points down) under which there's none of it, in a zone whose ground
 * is seen through the floor walked on. Al'Taieu (33): the floor is a grid at y 0 with the sea's bed 2 to 8 below it, seen
 * through its gaps. The fog is measured along the line of sight to what's seen, so a look across the floor ran three to five
 * times further through it to reach the bed than to the floor beside it: bed 6 yalms away took the fog of ground 20 away, and
 * from 15 yalms on all of it was the fog's colour, with the grid's lines dark across it (2026-12-18) */
static const struct { int zone; float y; } FOG_BOTTOM[] = { { 33, 0.0f } };
static int g_fog_zone;

void gfx_fog_zone(int zone) { g_fog_zone = zone; }

float gfx_fog_bottom(const float vinv[16])
{
    for (size_t i = 0; i < sizeof FOG_BOTTOM / sizeof FOG_BOTTOM[0]; ++i)
        if (FOG_BOTTOM[i].zone == g_fog_zone) /* (up is the world's y the way the camera's own up points: the back ends' sign) */
            return (vinv[5] < 0.0f ? -1.0f : 1.0f) * (FOG_BOTTOM[i].y - vinv[13]);
    return GFX_FOG_NO_BOTTOM;
}

/* up: world up in view space and (up[3]) the fog's floor, falloff x fog_floor, as the composite has them (FxU.up). Kept as up
 * times the falloff (no less than a ten-thousandth: the way up is needed with none too), so the row's first is free for the
 * floor. How far from the camera it starts (fog_start, suncol[3]) is in the length of the way to the sun: 1 more than it; with
 * no sun, any way at all (its glow is 0). The most fog and g share a float, the most in thousandths in its whole part (g is under
 * 1), which leaves one for the fog's bottom (gfx_fog_bottom's), times the falloff as up is */
void gfx_height_fog_keep(const float fogc[4], const float fogp[4], const float up[4], const float sun[4], const float suncol[4],
    float bottom)
{
    memset(g_hfog, 0, sizeof g_hfog);
    if (!(fogc[3] > 0.0f))
        return;
    const float glow = sun[3] * fogp[2], b = fmaxf(fogp[0], 1e-4f);
    memcpy(g_hfog, fogc, 4 * sizeof(float));
    g_hfog[4] = up[3], g_hfog[5] = floorf(fminf(fmaxf(fogp[1], 0.0f), 1.0f) * 1000.0f + 0.5f) + fminf(fmaxf(fogp[3], 0.0f), 0.95f);
    g_hfog[6] = bottom <= GFX_FOG_NO_BOTTOM ? GFX_FOG_NO_BOTTOM : bottom * b, g_hfog[7] = suncol[0] * glow;
    g_hfog[8] = up[0] * b, g_hfog[9] = up[1] * b, g_hfog[10] = up[2] * b, g_hfog[11] = suncol[1] * glow;
    const float len = sqrtf(sun[0] * sun[0] + sun[1] * sun[1] + sun[2] * sun[2]), far1 = 1.0f + suncol[3];
    for (int j = 0; j < 3; ++j)
        g_hfog[12 + j] = len > 0.0f ? sun[j] / len * far1 : j == 2 ? far1 : 0.0f;
    g_hfog[15] = suncol[2] * glow;
}

int gfx_height_fog(float m[16])
{
    int r;
    if (gfx_thread_pool(1, m, &r)) /* (the game's thread: what the back end had at the last present) */
        return r;
    if (!(g_hfog[3] > 0.0f))
        return 0;
    memcpy(m, g_hfog, sizeof g_hfog);
    return 1;
}

int gfx_player_pool(float m[16])
{
    int r;
    if (gfx_thread_pool(0, m, &r))
        return r;
    if (g_pool[3] <= 0.0f)
        return 0;
    memcpy(m, g_pool, sizeof g_pool);
    return 1;
}

int gfx_dlss_cpu_sync_wanted(void)
{
    char v[16];
    const DWORD n = GetEnvironmentVariableA("VANA_DLSS_FENCE", v, sizeof v);
    if (n && n < sizeof v)
    {
        if (!_stricmp(v, "cpu"))
            return 1;
        if (!_stricmp(v, "gpu"))
            return 0;
    }
    return GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "wine_get_version") != NULL;
}

static int g_dlss_custom;
int gfx_dlss_custom(void) { return g_dlss_custom; }
void gfx_dlss_custom_set(int on) { g_dlss_custom = on != 0; }

/* --- the sun's glide ------------------------------------------------------------------------------------------------- */
void gfx_sun_glide(GfxSunGlide* g, float at[3], const float* w, int now)
{
    if (now || w[0] * g->to[0] + w[1] * g->to[1] + w[2] * g->to[2] < 0.995f)
    {
        memcpy(at, w, 12), memcpy(g->from, w, 12), memcpy(g->to, w, 12);
        g->p = 1.0f;
        return;
    }
    memcpy(g->from, at, 12), memcpy(g->to, w, 12);
    g->p = 0.0f;
}

void gfx_sun_glide_on(GfxSunGlide* g, float at[3])
{
    /* by time, not frames: upstream's 150 frames are 2.5 s at 60 a second, about the game's 2.4 s between steps. Counted
     * in frames, at 30 a second the glide never caught up, and at 144 it held still most of the time again */
    const uint64_t now = gfx_now_ns();
    const double dt = g->was_ns && now > g->was_ns ? fmin((double)(now - g->was_ns) * 1e-9, 0.1) : 1.0 / 60.0;
    g->was_ns = now;
    if (!(g->p < 1.0f))
        return;
    g->p = fminf(g->p + (float)(dt / 2.5), 1.0f);
    for (int j = 0; j < 3; ++j)
        at[j] = g->from[j] + (g->to[j] - g->from[j]) * g->p;
    const float l = sqrtf(at[0] * at[0] + at[1] * at[1] + at[2] * at[2]);
    if (l > 0.0f)
        at[0] /= l, at[1] /= l, at[2] /= l;
}

/* --- the shadows round the light's turns at 06:00 and 18:00 --------------------------------------------------------------- */
/* 17:30 to 18:30: the sun's shadows going out by 18:00 and the moon's coming in after it, a smoothstep down and up again. The
 * game's light turns 180 degrees, sun to moon, at 18:00 (d3d8_sun.c clock_pick: not before the clock says, nor before the moon
 * is voted for, a few seconds after at most), and sun_dusk holds both over the horizon, so the long shadows swung across the
 * ground in a frame; they now turn while there are none (0.005 of their strength 1.25 Vana'diel minutes, 3 seconds, after). 1
 * outside it, and where the minute isn't known */
static float dusk_ramp(float minute)
{
    const float turn = 1080.0f, half = 30.0f; /* 18:00, half an hour each side */
    const float t = fabsf(minute - turn) / half;
    return t < 1.0f ? t * t * (3.0f - 2.0f * t) : 1.0f;
}

float gfx_dawn(float minute, float* ramp)
{
    const float from = 330.0f, up = 360.0f, over = 366.0f, full = 390.0f; /* 05:30, 06:00, 06:06, 06:30 */
    *ramp = dusk_ramp(minute);
    if (!(minute > from && minute < full))
        return 0.0f;
    const float t = (minute - from) / (full - from);
    *ramp = t * t * (3.0f - 2.0f * t);
    if (minute >= over)
        return 0.0f;
    return GFX_DAWN_DAY * (minute < up ? 1.0f : 1.0f - (minute - up) / (over - up));
}

GfxDawn gfx_dawn_sun(float minute, float low, float wy, float sw[3], float* height)
{
    GfxDawn d;
    d.day = gfx_dawn(minute, &d.ramp);
    if (d.day > 0.0f)
        sw[0] = sqrtf(1.0f - low * low), sw[1] = low * wy, sw[2] = 0.0f, *height = low;
    return d;
}

void gfx_sun_shadow_dir(float out[3], const float sw[3], const float* view)
{
    for (int j = 0; j < 3; ++j)
        out[j] = sw[0] * view[j] + sw[1] * view[4 + j] + sw[2] * view[8 + j];
    const float l = sqrtf(out[0] * out[0] + out[1] * out[1] + out[2] * out[2]);
    if (l > 0.0f)
        out[0] /= l, out[1] /= l, out[2] /= l;
}

/* the cloud's share of the light, sun_direct: the sun's luminance over the light's, eased frame to frame; each as the world's lit
 * draws have it, raised by Bright night, Sun strength and Indoor brightness (GfxScene.brighten) */
static void sun_direct_measure(const GfxSunLightIn* in, GfxSunLight* o)
{
    const GfxScene* s = in->s;
    o->dl = 0.2126f * s->sun_color[0] + 0.7152f * s->sun_color[1] + 0.0722f * s->sun_color[2];
    o->al = 0.2126f * s->ambient[0] + 0.7152f * s->ambient[1] + 0.0722f * s->ambient[2];
    o->dl *= 1.0f + fmaxf(s->brighten[0], 0.0f), o->al *= 1.0f + fmaxf(s->brighten[1], 0.0f);
    const float r = o->dl / fmaxf(o->dl + o->al, 1e-3f);
    const float want = fminf(fmaxf((r - in->sun_direct) / 0.3f, 0.0f), 1.0f);
    o->direct = in->eased && o->direct >= 0.0f ? o->direct + (want - o->direct) * 0.05f : want;
}

/* [graphics.effects] sun_tilt: the shadows' light turned that many degrees toward the south (the world's -z) about the east-west
 * axis, as a sun's path is at a latitude. The game's sun and moon run exactly through the world's x-y plane, east to overhead to
 * west, so every wall facing north or south stood edge-on to them all day and night: a line in the shadow maps, lit or shaded by
 * less than a texel and by the sign of a light's z of a few millionths, which flipped from frame to frame - those walls flickered
 * as the sun stepped, worst at low angles (Ru'Lude Gardens' palace hall, 2026-11-04). Tilted, a south wall faces the light and a
 * north one is turned from it, steadily. 0: as the game has it. Not a sun placed by hand (sun_free) */
static void sun_tilt(float sw[3], float wy, float degrees, float* height)
{
    if (!(degrees != 0.0f))
        return;
    const float t = fminf(fmaxf(degrees, -45.0f), 45.0f) * 0.017453293f, c = cosf(t), sn = sinf(t);
    const float up = sw[1] * wy, north = sw[2];
    const float up2 = up * c + north * sn, north2 = north * c - up * sn;
    sw[1] = up2 * wy, sw[2] = north2;
    *height = up2;
}

/* [graphics.effects] sun_moon 0, "Shadows at night" off: how much of this frame's shadows are the moon's, to be taken out. The
 * clock's night is the moon's (d3d8_sun.c clock_body: the sun from 06:00 to 18:00): from 18:00, where sun_dusk's ramp has them
 * out already as the game's light turns to the moon, until 05:30, where sun_dusk brings the sun's in from nothing (06:00 without
 * sun_dusk, the sun's height bringing them in), so neither end is a step. Outdoors only: under a zone's fixed light or in a Mog
 * House (GfxScene.indoors) the light isn't the moon, and moghouse says. 0 by day or with the clock not known */
static float moon_shadows(const GfxScene* s, float sun_dusk)
{
    const float m = s->vana_minute;
    if (!(m > 0.0f) || (m < 1080.0f && m >= (sun_dusk != 0.0f ? 330.0f : 360.0f)))
        return 0.0f;
    return 1.0f - fminf(fmaxf(s->indoors, 0.0f), 1.0f);
}

float gfx_light_turn(float minute)
{
    if (!(minute > 0.0f))
        return 1.0f;
    float t = 1.0f;
    for (int k = 0; k < 2; ++k)
        t = fminf(t, fabsf(minute - (k ? 1080.0f : 360.0f)) / GFX_TURN_HALF);
    return t * t * (3.0f - 2.0f * t);
}

/* "Shadows at night" on (sun_moon, the default): the shadows don't fade round the night: the moon's shadows go on till 06:00 and
 * the sun's from then, and the two turns of the game's light, 180 degrees at 06:00 and at 18:00, are hidden by a dip either side
 * (gfx_light_turn), so the shadows don't swing across the ground in one frame; with sun_dusk 0 (minute 0 here) the light is at the
 * horizon then and there's nothing to hide. The dip was 2 Vana'diel minutes either side (some 10 s in all) after one game found no
 * shadows at 05:40 (2026-11-06: the moon's gone by the cloud's share, the sun's at 0.04 of their strength); in that 10 s the
 * moon's shadows went, swung round and the sun's came, in steps of the clock's seconds, "super abrupt" (2026-11-13). It's half an
 * hour either side now, 05:30 to 06:30 and 17:30 to 18:30 - three-quarters of their strength at 05:40 - as the game's own light
 * is eased round the same turns (d3d8_sun.c). GfxDawn's day 0, its ramp that dip */
static GfxDawn night_turns(float minute)
{
    GfxDawn d = { 0.0f, gfx_light_turn(minute) };
    return d;
}

/* ... and how much of the cloud's share (sun_direct) is taken: all of it by day, none through the night (17:30 to 06:30), eased
 * over the half hour either side. From 05:00 the game's moon goes out (its colour reaches nothing), so the share took the moon's
 * shadows to nothing an hour before dawn; through the night the moon's light is weak beside the ambient anyway */
static float cloud_share(float minute)
{
    if (!(minute > 0.0f))
        return 1.0f;
    const float t = fminf(fmaxf(minute < 720.0f ? (minute - 390.0f) / 30.0f : (1050.0f - minute) / 30.0f, 0.0f), 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

/* The last scene's light and camera, for gfx_shadow_reaches: written once a scene by whichever thread runs the back end, read on
 * the game's. Two, the one not being read written */
static struct ShadowSeen
{
    uint64_t at;
    float sw[3];  /* toward the light */
    float up, sine; /* the world's up along its y (1 or -1), and the light's height over the horizon */
    float m[16];  /* the world to the screen's clip space */
} g_shadow_seen[2];
static volatile LONG g_shadow_seen_at;

static void shadow_seen_note(const GfxSunLightIn* in, const GfxSunLight* o, float up)
{
    const LONG to = !g_shadow_seen_at;
    struct ShadowSeen* n = &g_shadow_seen[to];
    const float *v = in->s->view, *p = in->s->proj;
    n->at = in->chars && o->day > 0.0f && o->sw[1] * up > 0.05f ? gfx_now_ns() : 0;
    memcpy(n->sw, o->sw, sizeof n->sw), n->up = up, n->sine = o->sw[1] * up;
    for (int r = 0; r < 4; ++r)
        for (int c = 0; c < 4; ++c)
            n->m[r * 4 + c] = v[r * 4] * p[c] + v[r * 4 + 1] * p[4 + c] + v[r * 4 + 2] * p[8 + c] + v[r * 4 + 3] * p[12 + c];
    InterlockedExchange(&g_shadow_seen_at, to);
}

#define SHADOW_SEEN_NS 500000000ull /* a scene older than this says nothing (zoning, the effects off) */
#define SHADOW_DROP 3.0f    /* yalms under a model's feet its shadow is followed to: a step, a slope down from it */
#define SHADOW_LONG 80.0f   /* yalms a shadow is followed at most */
#define SHADOW_MARGIN 1.15f /* how far past the view's sides still counts: the camera turns on from the last scene's */

int gfx_shadow_reaches(const float (*box)[4])
{
    const struct ShadowSeen n = g_shadow_seen[g_shadow_seen_at & 1];
    if (!n.at || gfx_now_ns() - n.at > SHADOW_SEEN_NS)
        return 0;
    if (!box)
        return 1;
    float lo = box[0][1] * n.up, hi = lo;
    for (int i = 1; i < 8; ++i)
        lo = fminf(lo, box[i][1] * n.up), hi = fmaxf(hi, box[i][1] * n.up);
    const float far_off = fminf((hi - lo + SHADOW_DROP) / n.sine, SHADOW_LONG);
    /* the box and the box moved along the light: what's between them is in no view all 16 corners are past one side of */
    unsigned past = 0x1F;
    for (int i = 0; i < 16 && past; ++i)
    {
        const float k = i < 8 ? 0.0f : far_off, *b = box[i & 7];
        const float x = b[0] - n.sw[0] * k, y = b[1] - n.sw[1] * k, z = b[2] - n.sw[2] * k;
        const float cx = x * n.m[0] + y * n.m[4] + z * n.m[8] + n.m[12], cy = x * n.m[1] + y * n.m[5] + z * n.m[9] + n.m[13];
        const float w = x * n.m[3] + y * n.m[7] + z * n.m[11] + n.m[15], side = w * SHADOW_MARGIN;
        past &= (cx < -side ? 1u : 0u) | (cx > side ? 2u : 0u) | (cy < -side ? 4u : 0u) | (cy > side ? 8u : 0u) | (w <= 0.0f ? 16u : 0u);
    }
    return !past;
}

void gfx_sun_light(const GfxSunLightIn* in, GfxSunLight* o)
{
    const GfxScene* s = in->s;
    const int all_night = in->sun_moon != 0.0f; /* "Shadows at night" on: no fading round the night (night_turns, cloud_share) */
    float* sw = o->sw;
    sw[0] = in->sunw[0], sw[1] = in->sunw[1], sw[2] = in->sunw[2];
    /* world up is the world's y (or its reverse): the way the eased up points */
    const float wy = in->up[0] * s->view[4] + in->up[1] * s->view[5] + in->up[2] * s->view[6] < 0.0f ? -1.0f : 1.0f;
    float height = sw[1] * wy, across = sqrtf(sw[0] * sw[0] + sw[2] * sw[2]);
    o->free_sun = in->sun_free != 0.0f;
    if (o->free_sun)
    {
        const float az = in->sun_free_az * 0.017453293f, el = fminf(fmaxf(in->sun_free_el, -89.0f), 90.0f) * 0.017453293f;
        sw[0] = cosf(el) * cosf(az), sw[1] = sinf(el) * wy, sw[2] = cosf(el) * sinf(az);
        height = sinf(el), across = cosf(el);
    }
    else if (in->sun_dusk != 0.0f && height < GFX_DUSK_LOW && across > 1e-3f)
    {
        const float k = sqrtf(1.0f - GFX_DUSK_LOW * GFX_DUSK_LOW) / across;
        sw[0] *= k, sw[1] = GFX_DUSK_LOW * wy, sw[2] *= k;
        o->day = fminf(fmaxf((height - GFX_DUSK_GONE) / 0.15f, 0.0f), 1.0f);
    }
    GfxDawn dawn = { 0.0f, 1.0f };
    if (!o->free_sun)
    {
        const float minute = s->vana_minute * (in->sun_dusk != 0.0f);
        dawn = all_night ? night_turns(minute) : gfx_dawn_sun(minute, GFX_DUSK_LOW, wy, sw, &height); /* round sunrise */
        sun_tilt(sw, wy, in->sun_tilt, &height);
    }
    o->height = height;
    if (in->measured)
        sun_direct_measure(in, o);
    const float cloud = all_night ? cloud_share(s->vana_minute) : 1.0f;
    o->day *= in->sun_direct > 0.0f ? 1.0f - cloud * (1.0f - o->direct) : 1.0f;
    o->day = fmaxf(o->day, dawn.day) * dawn.ramp;
    if (in->sun_moon == 0.0f)
        o->day *= 1.0f - moon_shadows(s, in->sun_dusk);
    /* in a Mog House, or under a zone's fixed light (GfxScene.indoors, easing out once the sun moves): the room's ceiling would
     * shade everything in it, so the sun's shadows there are scaled by moghouse (from XI on Anything, rubymatrix/xi-on-anything) */
    const float inside = fminf(fmaxf(s->indoors, 0.0f), 1.0f) * (1.0f - fminf(fmaxf(in->moghouse, 0.0f), 1.0f));
    o->day *= 1.0f - inside;
    if (o->free_sun)
        o->day = 1.0f; /* a sun placed by hand shades at full strength, whatever the hour, the cloud or the room */
    shadow_seen_note(in, o, wy);
}

/* --- the shader tokens kept ------------------------------------------------------------------------------------------ */
/* An open table by program and kind (prog << 1 | pixel), each the tokens' copy: grown at half full */
typedef struct
{
    uint64_t key; /* 0: empty (a program's hash is never 0: prog 0 is the fixed function, not kept) */
    uint32_t* tokens;
} KeptTokens;

static KeptTokens* g_kept;
static uint32_t g_kept_cap, g_kept_n;

static uint32_t kept_slot(const KeptTokens* table, uint32_t cap, uint64_t key)
{
    uint64_t h = key * 0x9E3779B97F4A7C15ull;
    uint32_t i = (uint32_t)(h >> 32) & (cap - 1);
    while (table[i].key && table[i].key != key)
        i = (i + 1) & (cap - 1);
    return i;
}

static int kept_grow(void)
{
    const uint32_t cap = g_kept_cap ? g_kept_cap * 2 : 256;
    KeptTokens* table = (KeptTokens*)calloc(cap, sizeof *table);
    if (!table)
        return 0;
    for (uint32_t i = 0; i < g_kept_cap; ++i)
        if (g_kept[i].key)
            table[kept_slot(table, cap, g_kept[i].key)] = g_kept[i];
    free(g_kept);
    g_kept = table, g_kept_cap = cap;
    return 1;
}

/* a copy of the tokens, through the end token (0x0000FFFF) */
static uint32_t* copy_tokens(const uint32_t* t)
{
    uint32_t k = 0;
    while (k < 65536 && t[k] != 0x0000FFFFu)
        k++;
    k++;
    uint32_t* c = (uint32_t*)malloc(4u * k);
    if (c)
        memcpy(c, t, 4u * k);
    return c;
}

const uint32_t* gfx_tokens_kept(uint32_t prog, int pixel, const uint32_t* t)
{
    static uint32_t last_prog[2];
    static const uint32_t* last[2];
    if (!prog || !t)
        return t;
    pixel = pixel != 0;
    if (last[pixel] && last_prog[pixel] == prog)
        return last[pixel];
    const uint64_t key = (uint64_t)prog << 1 | (uint64_t)pixel;
    if ((g_kept_n + 1) * 2 > g_kept_cap && !kept_grow())
        return t;
    KeptTokens* e = &g_kept[kept_slot(g_kept, g_kept_cap, key)];
    if (!e->key)
    {
        uint32_t* c = copy_tokens(t);
        if (!c)
            return t;
        e->key = key, e->tokens = c, ++g_kept_n;
    }
    last_prog[pixel] = prog, last[pixel] = e->tokens;
    return e->tokens;
}

/* --- the shadow casters' copies -------------------------------------------------------------------------------------- */
int gfx_caster_copy_ok(uint32_t n, uint64_t serial)
{
    static uint64_t copied_serial;
    static uint32_t copied;
    if (copied_serial != serial)
        copied_serial = serial, copied = 0;
    if (n > GFX_CASTER_COPY_FRAME || copied + n > GFX_CASTER_COPY_FRAME)
        return 0;
    copied += n;
    return 1;
}

/* --- FSR 1 ------------------------------------------------------------------------------------------------------------ */
int gfx_fsr1_sizes(const GfxScene* s, uint32_t cw, uint32_t ch, float factor, float vp[4], uint32_t* in_w, uint32_t* in_h,
    uint32_t* out_w, uint32_t* out_h)
{
    float vx = (float)s->vp[0], vy = (float)s->vp[1], vw = (float)s->vp[2], vh = (float)s->vp[3];
    if (vw < 16 || vh < 16 || vx + vw > cw || vy + vh > ch)
        vx = vy = 0, vw = (float)cw, vh = (float)ch;
    *in_w = (uint32_t)vw, *in_h = (uint32_t)vh;
    if (s->present_w && s->present_h)
        *out_w = (uint32_t)(vw * s->present_w / cw + 0.5f), *out_h = (uint32_t)(vh * s->present_h / ch + 0.5f);
    else
        *out_w = (uint32_t)(vw / factor + 0.5f), *out_h = (uint32_t)(vh / factor + 0.5f);
    vp[0] = vx, vp[1] = vy, vp[2] = vw, vp[3] = vh;
    if (*out_w < *in_w || *out_h < *in_h || *out_w > 16384 || *out_h > 16384)
        return 0;
    if (*in_w >= *out_w && factor < 0.99f)
        return 0;
    return 1;
}

/* --- the card Direct3D 12 was on --------------------------------------------------------------------------------------- */
static struct
{
    uint32_t low;
    int32_t high;
    uint32_t vendor, device, subsys;
    int known;
    char said[600]; /* the adapters gfx_card_find last put in the log, so a try every half second says each list once */
} g_card;

void gfx_card_remember(uint32_t low, int32_t high, uint32_t vendor, uint32_t device, uint32_t subsys)
{
    g_card.low = low, g_card.high = high, g_card.known = 1;
    g_card.vendor = vendor, g_card.device = device, g_card.subsys = subsys;
    g_card.said[0] = 0;
}

int gfx_card_known(void) { return g_card.known; }

void gfx_card_forget(void) { gfx_thread_sync(), g_card.known = 0; }

void* gfx_card_find(void* factory)
{
    IDXGIFactory1* f = (IDXGIFactory1*)factory;
    if (!g_card.known || !f)
        return NULL;
    IDXGIAdapter1* by_luid = NULL;
    IDXGIAdapter1* by_make = NULL;
    IDXGIAdapter1* a = NULL;
    char seen[sizeof g_card.said] = "";
    size_t used = 0;
    for (UINT i = 0; SUCCEEDED(IDXGIFactory1_EnumAdapters1(f, i, &a)); ++i)
    {
        DXGI_ADAPTER_DESC1 d;
        if (FAILED(IDXGIAdapter1_GetDesc1(a, &d)) || (d.Flags & DXGI_ADAPTER_FLAG_SOFTWARE))
        {
            IDXGIAdapter1_Release(a);
            continue;
        }
        char name[128];
        WideCharToMultiByte(CP_UTF8, 0, d.Description, -1, name, sizeof name, NULL, NULL);
        if (used < sizeof seen)
        {
            const int n = snprintf(seen + used, sizeof seen - used, "%s%s (vendor %04X, device %04X, LUID %08lX:%08lX)", used ? "; " : "",
                name, d.VendorId, d.DeviceId, (unsigned long)d.AdapterLuid.HighPart, d.AdapterLuid.LowPart);
            used += n > 0 ? (size_t)n : 0;
        }
        if (!by_luid && d.AdapterLuid.LowPart == g_card.low && d.AdapterLuid.HighPart == g_card.high)
            by_luid = a;
        else if (!by_make && d.VendorId == g_card.vendor && d.DeviceId == g_card.device && d.SubSysId == g_card.subsys)
            by_make = a;
        else
            IDXGIAdapter1_Release(a);
    }
    if (by_luid)
    {
        if (by_make)
            IDXGIAdapter1_Release(by_make);
        return by_luid;
    }
    if (strcmp(seen, g_card.said) != 0)
    {
        snprintf(g_card.said, sizeof g_card.said, "%s", seen);
        if (by_make)
            fprintf(stderr, "[recomp] gfx: the graphics card the device was on is back under a new LUID; the adapters Windows lists: %s\n",
                seen[0] ? seen : "none");
        else
            fprintf(stderr, "[recomp] gfx: the graphics card the device was on (vendor %04X, device %04X, LUID %08lX:%08lX) isn't "
                            "listed (yet); the adapters Windows lists: %s\n",
                g_card.vendor, g_card.device, (unsigned long)g_card.high, (unsigned long)g_card.low, seen[0] ? seen : "none");
    }
    return by_make;
}

/* --- the scene effects' shader build, watched (gfx_shared.h) ------------------------------------------------------ */
static uint64_t g_fxb_start_ns;
static int g_fxb_wine = -1, g_fxb_warned, g_fxb_disk;

int gfx_hlsl_compiler_is_wine(void)
{
    if (g_fxb_wine >= 0)
        return g_fxb_wine;
    g_fxb_wine = 0;
    HMODULE m = GetModuleHandleA("d3dcompiler_47.dll");
    if (!m)
        m = LoadLibraryA("d3dcompiler_47.dll");
    if (!m)
        return 0;
    /* winebuild writes "Wine builtin DLL" into the DOS stub of every DLL it builds, after the DOS header */
    const IMAGE_DOS_HEADER* dos = (const IMAGE_DOS_HEADER*)m;
    if (dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew < (LONG)sizeof *dos || dos->e_lfanew > 0x400)
        return 0;
    static const char MARK[] = "Wine builtin DLL";
    const char* p = (const char*)m + sizeof *dos;
    for (LONG n = dos->e_lfanew - (LONG)sizeof *dos - (LONG)(sizeof MARK - 1); n >= 0; --n, ++p)
        if (!memcmp(p, MARK, sizeof MARK - 1))
            return g_fxb_wine = 1;
    return 0;
}

int gfx_fx_build_begin(const char* backend)
{
    g_fxb_start_ns = gfx_now_ns();
    g_fxb_warned = 0;
    g_fxb_disk = gfx_hlsl_compiler_is_wine();
    if (g_fxb_disk)
        fprintf(stderr, "[recomp] gfx: the HLSL compiler is Wine's own d3dcompiler_47 (vkd3d-shader's): the scene effects' shaders (%s) "
                        "are taken from the disk only, none compiled with it\n", backend);
    return g_fxb_disk;
}

void gfx_fx_build_tick(void)
{
    if (g_fxb_warned || !g_fxb_start_ns)
        return;
    const uint64_t now = gfx_now_ns();
    if (now < g_fxb_start_ns + 20ull * 1000000000ull)
        return;
    g_fxb_warned = 1;
    fprintf(stderr, "[recomp] gfx: the scene effects' shaders are still building after %.0f s: no shadows, occlusion, grade or zone lines "
                    "until they're built\n", (double)(now - g_fxb_start_ns) * 1e-9);
}

void gfx_fx_build_end(int ok)
{
    const double took = g_fxb_start_ns ? (double)(gfx_now_ns() - g_fxb_start_ns) * 1e-9 : 0.0;
    if (g_fxb_disk && !ok)
        fprintf(stderr, "[recomp] gfx: scene effects off (no shadows, occlusion, grade or zone lines): Wine's own d3dcompiler_47 never "
                        "finished their shaders, and the game slowed to a stop while it ground at them. Microsoft's builds them in seconds: "
                        "winetricks d3dcompiler_47 (protontricks under Proton) puts it in the prefix\n");
    else
        fprintf(stderr, ok ? "[recomp] gfx: scene effects ready (built in %.1f s)\n" : "[recomp] gfx: scene effects failed to build after %.1f s; off\n",
            took);
    g_fxb_start_ns = 0; /* the next build's tick waits for its own begin, not this one's start ("after 41 s" at a let go) */
}

/* --- the start-up rebuild's thread pool (gfx_shared.h), made once, kept for the process ---------------------------- */
static PTP_POOL g_warm_pool;
static TP_CALLBACK_ENVIRON g_warm_env;
static DWORD g_warm_n;
static INIT_ONCE g_warm_once = INIT_ONCE_STATIC_INIT;

static BOOL CALLBACK warm_pool_make(PINIT_ONCE once, PVOID param, PVOID* ctx)
{
    (void)once;
    (void)param;
    (void)ctx;
    SYSTEM_INFO si;
    GetSystemInfo(&si);
    const DWORD n = si.dwNumberOfProcessors / 2;
    g_warm_n = n < 1 ? 1 : n > 4 ? 4 : n;
    g_warm_pool = CreateThreadpool(NULL);
    if (!g_warm_pool)
        return TRUE;
    SetThreadpoolThreadMaximum(g_warm_pool, g_warm_n);
    InitializeThreadpoolEnvironment(&g_warm_env);
    SetThreadpoolCallbackPool(&g_warm_env, g_warm_pool);
    return TRUE;
}

void* gfx_warm_env(void)
{
    InitOnceExecuteOnce(&g_warm_once, warm_pool_make, NULL, NULL);
    return g_warm_pool ? &g_warm_env : NULL;
}

unsigned gfx_warm_threads(void) { return gfx_warm_env() ? (unsigned)g_warm_n : 0; }

/* --- an effects build's shaders compiled side by side (gfx_shared.h) ------------------------------------------------- */
typedef struct FxCompileRun
{
    GfxFxShader* list;
    LONG n;
    GfxFxCompile compile;
    void* ctx;
    volatile LONG next; /* the next of list to take */
    volatile LONG* step;
    void* volatile* at;
} FxCompileRun;

static void fx_compile_take(FxCompileRun* r)
{
    for (LONG i; (i = InterlockedIncrement(&r->next) - 1) < r->n;)
    {
        GfxFxShader* s = &r->list[i];
        if (r->at)
            InterlockedExchangePointer(r->at, (PVOID)s->words);
        *s->out = r->compile(s->src, s->entry, s->target, r->ctx);
        if (r->step)
            InterlockedIncrement(r->step);
    }
}

/* --- GfxJob (gfx.h): a helper thread with one job at a time ------------------------------------------------------------------- */
static DWORD WINAPI job_thread(LPVOID p)
{
    GfxJob* j = (GfxJob*)p;
    for (;;)
    {
        WaitForSingleObject((HANDLE)j->wake, INFINITE);
        if (InterlockedCompareExchange(&j->state, 1, 1) == 1)
        {
            j->fn(j->arg);
            InterlockedExchange(&j->state, 2);
        }
    }
}

int gfx_job_start(GfxJob* j, void (*fn)(void* arg), void* arg)
{
    if (j->failed)
        return 0;
    if (!j->thread)
    {
        /* a small stack (its jobs are loops over their own tables): the game's 32-bit address space is short of room */
        j->wake = CreateEventW(NULL, FALSE, FALSE, NULL);
        j->thread = j->wake ? CreateThread(NULL, 128 * 1024, job_thread, j, STACK_SIZE_PARAM_IS_A_RESERVATION, NULL) : NULL;
        if (!j->thread)
        {
            if (j->wake)
                CloseHandle((HANDLE)j->wake);
            j->wake = NULL, j->failed = 1;
            return 0;
        }
    }
    j->fn = fn, j->arg = arg;
    InterlockedExchange(&j->state, 1);
    SetEvent((HANDLE)j->wake);
    return 1;
}

int gfx_job_state(GfxJob* j) { return (int)InterlockedCompareExchange(&j->state, 0, 0); }

void gfx_job_take(GfxJob* j) { InterlockedCompareExchange(&j->state, 0, 2); }

void gfx_job_wait(GfxJob* j)
{
    while (InterlockedCompareExchange(&j->state, 1, 1) == 1)
        SwitchToThread();
}

static DWORD WINAPI fx_compile_thread(LPVOID p)
{
    fx_compile_take((FxCompileRun*)p);
    return 0;
}

void gfx_fx_compile_all(GfxFxShader* list, int n, GfxFxCompile compile, void* ctx, volatile long* step, void* volatile* at)
{
    FxCompileRun r = { list, n, compile, ctx, 0, step, at };
    unsigned want = gfx_warm_threads();
    if (gfx_hlsl_compiler_is_wine() && want > 2)
        want = 2;
    HANDLE threads[4];
    DWORD made = 0;
    for (unsigned i = 1; i < want && (int)i < n && made < 4; ++i)
    {
        HANDLE h = CreateThread(NULL, 0, fx_compile_thread, &r, CREATE_SUSPENDED, NULL);
        if (!h)
            break;
        SetThreadPriority(h, THREAD_PRIORITY_BELOW_NORMAL);
        ResumeThread(h);
        threads[made++] = h;
    }
    fx_compile_take(&r);
    if (made)
        WaitForMultipleObjects(made, threads, TRUE, INFINITE);
    for (DWORD i = 0; i < made; ++i)
        CloseHandle(threads[i]);
}

#include "gfx_shared_sight.h" /* gfx_sight_told, gfx_sight_take, gfx_sight_lit: the visibility probes' answers */
