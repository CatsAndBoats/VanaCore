/* gfx_d3d12_lights.h: an include unit of gfx_d3d12.c (in its scope: FxU, g_el, g_fxs). Every light VanaCore lights the scene by is
 * one point light, as a point light is in any engine (Unreal's): where it is, how far it reaches (its attenuation radius), its
 * colour times its intensity, its disc's radius (how soft its shadows are), how strong its shadows are, how far the characters'
 * shadows in it reach, and whether it casts the world's. What made it - a spell on a character, a flame the zone has no light for,
 * one of the zone's own lights, a placed one (data\lights.json, an addon's vana.world.lights: core/lights.cpp; with or without
 * shadows), the player's own - only finds it and sets those (pl_gather). fx_lamp (gfx_d3d12_lamp_hlsl.h) lights
 * by every one the same way, and a light's shadow takes off that light's own share and nothing else.
 *
 * Before (till 2026-12-09) the spells', the flames' and the zone's lights each had rules of their own: a flame's character shadow
 * was drawn from over the head, a fireplace's shadow of its own chimney blacked out the lantern's light on the walls with its own,
 * and four rays a pixel picked among the lights by how bright each was there pulsed with the fire's flicker and came and went as
 * the camera moved (Josh: "ALL lights ... should ALL come from the exact same system, be a point light").
 *
 * The world's shadows (a ray through the zone's tree, each light each pixel) are cast by PL_CASTERS lights at most: those worth the
 * most to the camera by their steady strength (not their flicker: pl_worth), one that casts kept over one that doesn't until it is
 * half as worth again, each eased in and out over 2/3 of a second (g_pl_cast). The rest light without them. */
#pragma once

#define PL_CASTERS 4
#define PL_CHAR_REACH 5.0f /* how far past its character a character's shadow reaches, world units: whole to 3/5 of it (Josh: 4 or 5 yalms) */
#define PL_EASE 1.5f       /* a caster's ease in and out, a second */
/* [graphics.effects] elight_fire at which a flame's light is as bright as one of the zone's own (its default). A flame's was 3.6
 * times how bright its flame was on the screen, 0 to 1: a zone's lamp beside it a quarter as bright, and no two flames alike */
#define PL_FIRE_UNIT 3.6f

typedef struct PointLight
{
    float at[3];      /* where it is, the world's */
    float reach;      /* how far it reaches; 0: off */
    float color[3];   /* its colour times its intensity; times the colour fx_els reads for it with `picture` */
    int picture;      /* its colour is its effect's own, read from the effects' picture (slots under 20: a spell's, a flame's) */
    float disc;       /* its disc's radius: how soft its shadows are */
    float shadow;     /* how strong its shadows are, 0..1 */
    float char_reach; /* how far the characters' shadows in it reach (0: as far as it does) */
    int carried;      /* it rides on a character (a spell on them, the player's own light), who casts no shadow in it */
    uint32_t id;      /* the same light from frame to frame (the casters') */
} PointLight;

/* (the HLSL's point-light counts, written out: gfx_d3d12.c u.lpos[76], fx_lamp's loop, fx_els's 52 pictured) */
_Static_assert(GFX_POINT_LIGHTS == 76 && GFX_SPELL_LIGHTS + GFX_LAMP_LIGHTS == 52, "point-light counts in the HLSL");
static PointLight g_pl[GFX_POINT_LIGHTS];
static struct
{
    uint32_t id; /* 0: free */
    float k;     /* how far it is eased in */
} g_pl_cast[PL_CASTERS];
static uint64_t g_pl_ns;

/* Graphics > Shadows' Strength: the player's light and lamps explicitly marked shadows: true. */
static float pl_shadow_strength(void)
{
    return g_fxs.sun == g_fxs.sun ? fminf(fmaxf(g_fxs.sun, 0.0f), 1.0f) : 0.6f;
}

static float pl_lamp_shadow(float setting, float inherited)
{
    if (setting == VANA_LAMP_SHADOW_ON)
        return pl_shadow_strength();
    return setting >= 0.0f ? fminf(setting, 1.0f) : inherited;
}

/* light k as its source has it; the rest as every light has them: as soft as the sun's shadows (Graphics > Shadows' Softness, a
 * penumbra's growth a unit: a disc that wide at three units), the characters' shadows to PL_CHAR_REACH */
static void pl_set(uint32_t k, const float at[3], float reach, const float color[3], float shadow, int carried, uint32_t id)
{
    PointLight* p = &g_pl[k];
    memcpy(p->at, at, sizeof p->at);
    memcpy(p->color, color, sizeof p->color);
    p->reach = reach, p->picture = k < GFX_SPELL_LIGHTS + GFX_LAMP_LIGHTS;
    p->disc = fminf(fmaxf(g_fxs.sun_soft * 3.0f, 0.0f), 3.0f);
    p->shadow = shadow, p->char_reach = PL_CHAR_REACH;
    p->carried = carried, p->id = id;
}

/* the player's light indoors, and by day under a roof ([graphics.effects] player_light; GfxScene.own_light how far): over their head, warm as it is set, its reach 1.6 of the pool's radius,
 * in the last slot (pl_gather leaves it free of the zone's while pl_own_on). There the composite's light (gfx_player_light), the night's,
 * lights nothing. 1 if it took a slot that was off */
static int pl_own_on(void)
{
    return fminf(fmaxf(g_fxs.player_light, 0.0f), 2.0f) * g_el.own > 0.0f && g_el.focus[3] != 0.0f;
}

static unsigned pl_own(void)
{
    const float k = fminf(fmaxf(g_fxs.player_light, 0.0f), 2.0f) * g_el.own;
    if (!pl_own_on())
        return 0;
    const uint32_t i = GFX_POINT_LIGHTS - 1;
    const unsigned took = g_pl[i].reach > 0.0f ? 0 : 1;
    const float warm = fminf(fmaxf(g_fxs.player_light_warm, 0.0f), 1.0f);
    const float at[3] = { g_el.focus[0], g_el.focus[1] - 2.2f, g_el.focus[2] }; /* (y counts down) */
    const float c[3] = { 2.0f * k, 2.0f * k * (1.0f - 0.22f * warm), 2.0f * k * (1.0f - 0.48f * warm) };
    pl_set(i, at, 1.6f * fminf(fmaxf(g_fxs.player_light_radius, 2.0f), 30.0f), c, pl_shadow_strength(), 1, 0x40000u);
    return took;
}

/* a placed light's own settings over every light's (gfx_shared.h GFX_PLACED_*: data\lights.json, vana.world.lights): its shadows'
 * strength (0: none, and it never casts the world's), its disc, its characters' shadows' reach; < 0 leaves every light's. The rest
 * (where, reach, colour, intensity, a copy's lamp) the pick has given it already */
static void pl_placed(PointLight* p, const float* f)
{
    if (!f)
        return;
    p->shadow = pl_lamp_shadow(f[8], p->shadow);
    if (f[9] >= 0.0f)
        p->disc = fminf(f[9], 3.0f);
    if (f[10] >= 0.0f)
        p->char_reach = f[10];
}

/* this frame's lights (g_pl) from what makes them: the spells' (with their picture: sl_on), the flames' and the zone's (ll: the lamps'
 * strength, 0 off) and the player's. `cam`, `ahead`: the camera, the world's. How many are lit */
static unsigned pl_gather(int sl_on, float sl_strength, float ll, const float cam[3], const float ahead[3])
{
    memset(g_pl, 0, sizeof g_pl);
    unsigned n = 0;
    if (sl_on)
    {
        float at[GFX_SPELL_LIGHTS][4];
        gfx_spell_lights(at);
        const float reach = fminf(fmaxf(g_fxs.elight_spell_radius, 1.0f), 60.0f);
        const float block = fminf(fmaxf(g_fxs.elight_spell_block, 0.0f), 1.0f); /* (the spells' own setting for it) */
        for (uint32_t i = 0; i < GFX_SPELL_LIGHTS; ++i)
            if (at[i][3] > 0.0f)
            {
                const float k = sl_strength * fminf(at[i][3], 1.0f), c[3] = { k, k, k };
                pl_set(i, at[i], reach, c, block, 1, 0x10000u + i), ++n;
            }
    }
    if (ll > 0.0f)
    {
        float at[GFX_LAMP_LIGHTS][4], zat[GFX_ZONE_PICK][4], zcol[GFX_ZONE_PICK][4];
        unsigned ids[GFX_ZONE_PICK];
        const float reach = fminf(fmaxf(g_fxs.elight_lamp_radius, 1.0f), 100.0f), fire = fminf(fmaxf(g_fxs.elight_fire, 0.0f), 10.0f);
        float lamps[3]; /* (lights.json's "lamps" for the place: its flames as its own lights, gfx_zone_lights_pick) */
        gfx_placed_lamps(lamps);
        const float lamp_shadow = pl_lamp_shadow(lamps[2], 0.0f);
        /* (a place just taken comes out once at 0: off, so fx_els lets go of the colour its slot's last flame had) */
        const unsigned count = (unsigned)fminf(fmaxf(g_fxs.elight_lamp_count, 1.0f), (float)GFX_LAMP_LIGHTS);
        gfx_lamp_lights(at, cam, ahead, count);
        for (uint32_t i = 0; i < GFX_LAMP_LIGHTS; ++i)
            if (at[i][3] > 0.0f)
            {
                float t[4] = { 1, 1, 1, 1 }; /* (a placed flame entry's tint and intensity, lights.json: else as it is) */
                const float* flame = gfx_placed_flame(at[i], t);
                /* (as bright as one of the zone's own lights at PL_FIRE_UNIT, its hue from its flame: fx_els) */
                const float k = at[i][3] * (fire / PL_FIRE_UNIT) * ll * t[3] * lamps[0], c[3] = { k * t[0], k * t[1], k * t[2] };
                pl_set(GFX_SPELL_LIGHTS + i, at[i], fminf(reach * lamps[1], 100.0f), c, lamp_shadow, 0, 0x20000u + i), ++n;
                pl_placed(&g_pl[GFX_SPELL_LIGHTS + i], flame);
            }
        /* the zone's own: the nearest in their GFX_ZONE_LIGHTS places, then the rest in the Lamp Count places no flame holds, in
         * their own colours (not their places' flame's: picture 0). Only the 24 nearest till 2026-12-20, whatever
         * Lamp Count said: Lower Jeuno's farther lamps lit only as you came close (Josh) */
        uint32_t slot[GFX_ZONE_PICK], free_n = 0;
        for (uint32_t i = 0; i < GFX_ZONE_LIGHTS - (pl_own_on() ? 1u : 0u); ++i) /* (the last the player's own, pl_own) */
            slot[free_n++] = GFX_SPELL_LIGHTS + GFX_LAMP_LIGHTS + i;
        for (uint32_t i = 0; i < count; ++i)
            if (!gfx_lamp_slot_taken(i))
                slot[free_n++] = GFX_SPELL_LIGHTS + i;
        const unsigned nz = gfx_zone_lights_pick(zat, zcol, ids, cam, reach, free_n);
        for (uint32_t i = 0; i < nz; ++i)
            if (zat[i][3] > 0.0f)
            {
                const float w = zat[i][3] * ll, c[3] = { zcol[i][0] * w, zcol[i][1] * w, zcol[i][2] * w };
                pl_set(slot[i], zat[i], zcol[i][3], c, ids[i] < GFX_PLACED_ID ? lamp_shadow : 0.0f, 0, 0x30000u + ids[i]), ++n;
                g_pl[slot[i]].picture = 0;
                pl_placed(&g_pl[slot[i]], gfx_placed_light(ids[i]));
            }
    }
    return n + pl_own();
}

/* how much a light is worth to the camera at `cam`, steadily: its intensity (not the colour its flame flickers in) within its reach of
 * the camera; 0 for one that casts no shadow */
static float pl_worth(const PointLight* p, const float cam[3])
{
    if (!(p->reach > 0.0f) || !(p->shadow > 0.0f))
        return 0.0f;
    float d2 = 0.0f;
    for (int j = 0; j < 3; ++j)
        d2 += (p->at[j] - cam[j]) * (p->at[j] - cam[j]);
    const float lum = fmaxf(p->color[0], fmaxf(p->color[1], p->color[2])), r2 = p->reach * p->reach;
    return lum * r2 / (r2 + d2);
}

/* a caster's light now (by its id), -1 gone; a light that has one is worth half as much again (*worth) */
static int pl_cast_light(uint32_t id, float worth[GFX_POINT_LIGHTS])
{
    for (int k = 0; id && k < GFX_POINT_LIGHTS; ++k)
        if (g_pl[k].id == id && worth[k] > 0.0f)
        {
            worth[k] *= 1.5f;
            return k;
        }
    return -1;
}

/* which lights cast the world's shadows (g_pl_cast), eased in and out: how much each does into w (0 none). How many do */
static unsigned pl_casters(const float cam[3], float w[GFX_POINT_LIGHTS])
{
    const uint64_t now = gfx_now_ns();
    const float dt = g_pl_ns && now > g_pl_ns ? fminf((float)((double)(now - g_pl_ns) * 1e-9), 0.1f) : 0.0f;
    g_pl_ns = now;
    float worth[GFX_POINT_LIGHTS];
    int of[PL_CASTERS], want[GFX_POINT_LIGHTS];
    memset(w, 0, GFX_POINT_LIGHTS * sizeof(float));
    memset(want, 0, sizeof want);
    for (int k = 0; k < GFX_POINT_LIGHTS; ++k)
        worth[k] = pl_worth(&g_pl[k], cam);
    for (int c = 0; c < PL_CASTERS; ++c)
        of[c] = pl_cast_light(g_pl_cast[c].id, worth);
    for (int r = 0; r < PL_CASTERS; ++r) /* the PL_CASTERS worth the most */
    {
        int best = -1;
        for (int k = 0; k < GFX_POINT_LIGHTS; ++k)
            if (!want[k] && worth[k] > 0.0f && (best < 0 || worth[k] > worth[best]))
                best = k;
        if (best < 0)
            break;
        want[best] = 1;
    }
    unsigned n = 0;
    for (int c = 0; c < PL_CASTERS; ++c) /* those casting: in if still wanted, else out; a light gone has nothing left to shadow */
    {
        const int k = of[c];
        if (k >= 0 && want[k])
            g_pl_cast[c].k = fminf(g_pl_cast[c].k + dt * PL_EASE, 1.0f), want[k] = 2;
        else if (k >= 0)
            g_pl_cast[c].k -= dt * PL_EASE;
        if (k < 0 || !(g_pl_cast[c].k > 0.0f))
        {
            g_pl_cast[c].id = 0, g_pl_cast[c].k = 0.0f;
            continue;
        }
        w[k] = g_pl_cast[c].k, ++n;
    }
    for (int k = 0; k < GFX_POINT_LIGHTS; ++k) /* ... and those wanted that aren't yet, in a free place */
        for (int c = 0; want[k] == 1 && c < PL_CASTERS; ++c)
            if (!g_pl_cast[c].id)
                g_pl_cast[c].id = g_pl[k].id, g_pl_cast[c].k = 0.0f, want[k] = 2;
    return n;
}

/* the lights into the constant buffer (u->lpos, lcolr, lsha; u->llc3.x the widest disc), view space. How many cast the world's shadows */
static unsigned pl_upload(FxU* u, const float cam[3], int* shadowed)
{
    const float* V = g_el.view;
    float w[GFX_POINT_LIGHTS];
    const unsigned casts = pl_casters(cam, w);
    *shadowed = 0; /* character shadows needn't wait for a world-shadow slot to ease in */
    for (uint32_t k = 0; k < GFX_POINT_LIGHTS; ++k)
    {
        const PointLight* p = &g_pl[k];
        if (!(p->reach > 0.0f))
            continue;
        for (int j = 0; j < 3; ++j)
            u->lpos[k][j] = p->at[0] * V[j] + p->at[1] * V[4 + j] + p->at[2] * V[8 + j] + V[12 + j];
        u->lpos[k][3] = p->reach;
        memcpy(u->lcolr[k], p->color, 3 * sizeof(float));
        u->lcolr[k][3] = p->picture ? 1.0f : 0.0f;
        u->lsha[k][0] = p->disc, u->lsha[k][1] = p->shadow, u->lsha[k][2] = p->char_reach, u->lsha[k][3] = w[k];
        if (p->shadow > 0.0f)
            *shadowed = 1, u->llc3[0] = fmaxf(u->llc3[0], p->disc);
    }
    return casts;
}
