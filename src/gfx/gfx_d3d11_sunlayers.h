/* The sun's shadow maps on Direct3D 11, each made from a still layer ([graphics.effects] sun_far_hold, sun_near_hold): gfx_d3d11.c
 * includes this after sun_draw, whose names it uses. It is no file of its own. (Direct3D 12's: gfx_sun_layers.h, gfx_sun_maps.h)
 *
 * The zone's casters - thousands, the view's and the cache's - were drawn into both maps whole every frame. Where the processor
 * is the slow part that was half the frame: a player's 60 FPS went to 30 at dusk, as the night's shadows came on (2026-12-14, Wine).
 * They go into a layer of each map's own now, drawn again only when it's stale (layer_stale); each frame the map starts as a copy
 * of it, and what moves (characters, effects, doors) is drawn over that, never a frame behind. */
#pragma once

#define SUN_NEAR_MARGIN 1.25f /* the sharp layer's sphere over its slice's: how far the camera goes before it's drawn again */
#define SUN_NEW_FRAMES 3      /* a piece of the zone new to the cache is in the sharp layer within this many frames */

/* what the maps are drawn for this frame: the scene, its inverse projection and view, the light, the maps' reaches */
typedef struct
{
    const GfxScene* s;
    const float *invP, *invV, *L;
    float dfar, dnear;
} SunCtx;

/* a map's still layer: the cascade it was drawn through, the frame it was (0: to be drawn), the last frame the map was made from
 * it, the sun, the settings and the moving pieces of the zone (g_zone_moving) it was drawn for, and its casters */
typedef struct
{
    SunCascade k;
    uint64_t serial, seen;
    float L[3], reach, casters, soft;
    uint32_t size, moving, drawn;
} SunStill;
static SunStill g_still_far, g_still_near;

/* the layer can't serve the map this frame: it isn't what the map was made from the frame before, other settings, another size, the
 * sun turned (about 0.08 degrees), a piece of the zone started or stopped moving */
static int layer_wrong(const SunStill* st, const float* L, float reach, uint32_t size)
{
    return !st->serial || st->seen + 1 != g_serial || reach != st->reach || size != st->size || st->moving != g_zone_moving ||
        g_fxs.sun_casters != st->casters || g_fxs.sun_soft != st->soft ||
        L[0] * st->L[0] + L[1] * st->L[1] + L[2] * st->L[2] < 0.999999f;
}

/* the far map's slice (c, this frame's) gone from the layer's cascade by a tenth of its radius, or grown: up to then its far edge,
 * near sun_distance, is a few units short for the few frames the layer is kept */
static int far_moved(const SunCascade* k, const SunCascade* c)
{
    const float R = 0.5f * k->across, Rn = 0.5f * c->across;
    const float dx = c->S[12] * Rn - k->S[12] * R, dy = c->S[13] * Rn - k->S[13] * R;
    const float dz = c->S[14] * c->range - k->S[14] * k->range, dzf = dz + k->range - c->range;
    return fabsf(Rn - R) > 0.02f * R || dx * dx + dy * dy > 0.01f * R * R || fabsf(dz) > 0.1f * R || fabsf(dzf) > 0.1f * R;
}

/* the sharp map's slice (c) no longer inside the layer's cascade (a couple of texels spare), its casters' reach sunward or its far
 * end past the layer's depth, or under 0.6 of the layer's size (the camera came in close: sharper drawn again). The sunward end
 * follows the far map's (sun_fit), which goes with the camera: 8 units of its 200 and more may be short */
static int near_moved(const SunCascade* k, const SunCascade* c)
{
    const float R = 0.5f * k->across, Rn = 0.5f * c->across;
    if (Rn < 0.6f * R)
        return 1;
    const float x = c->c[0] * k->S[0] + c->c[1] * k->S[4] + c->c[2] * k->S[8] + k->S[12];
    const float y = c->c[0] * k->S[1] + c->c[1] * k->S[5] + c->c[2] * k->S[9] + k->S[13];
    const float side = (R - Rn - 2.0f * k->texel) / R;
    const float z0 = -k->S[14] * k->range, zc = -c->S[14] * c->range; /* their sunward ends, along the light */
    return fabsf(x) > side || fabsf(y) > side || zc < z0 - 8.0f || zc + c->range > z0 + k->range;
}

/* a layer drawn through cascade k. One with casters left out - their shaders still building, or their vertices gone before it was
 * drawn - is drawn again the next frame */
static void layer_draw(SunMap* layer, SunStill* st, const SunCtx* x, const SunCascade* k, float reach)
{
    const uint32_t missed = g_fx.tr_building + g_fx.tr_gone;
    st->drawn = sun_draw(layer, x->s, x->invP, x->invV, k, SUN_STILL);
    st->k = *k, st->serial = g_fx.tr_building + g_fx.tr_gone != missed ? 0 : g_serial;
    st->reach = reach, st->size = layer->size, st->moving = g_zone_moving;
    st->casters = g_fxs.sun_casters, st->soft = g_fxs.sun_soft;
    memcpy(st->L, x->L, sizeof st->L);
}

/* the frames a layer is kept at most (sun_far_hold, sun_near_hold): 0, no layer and its memory let go; none either where the
 * characters alone cast */
static uint32_t layer_hold(float setting, float most, SunMap* layer, uint32_t size)
{
    const uint32_t hold = g_fxs.sun_casters == 1.0f ? 0u : (uint32_t)fminf(fmaxf(setting, 0.0f), most);
    if (!hold && layer->res)
        sun_release(layer);
    return hold && sun_target(layer, size) ? hold : 0u;
}

/* the map started as a copy of its layer, for the moving casters to be drawn over */
static const SunCascade* layer_copy(SunMap* map, const SunMap* layer, SunStill* st)
{
    ID3D11DeviceContext_CopyResource(g_ctx, (ID3D11Resource*)map->res, (ID3D11Resource*)layer->res);
    st->seen = g_serial;
    return &st->k;
}

/* where this frame's slice lies in the cascade its map is drawn through (layer), for the fading edge to go by (sun_look's sl): x, y
 * its centre in the layer's -1..1, z its half-width over the layer's */
static void sun_square(const SunCascade* layer, const SunCascade* slice, float out[4])
{
    const float q = slice->across / layer->across;
    out[0] = layer->S[12] - slice->S[12] * q, out[1] = layer->S[13] - slice->S[13] * q, out[2] = q, out[3] = 0.0f;
}

/* The sun's maps drawn: each one's still layer brought up to date, then the moving casters, the sharp map's fitting known by the
 * far one's, which leaves out what moves inside it (sun_ball_out). Fills the effects' uniforms for both; the casters in them, 0:
 * nothing was drawn */
static uint32_t sun_maps_draw(const SunCtx* x, FxU* u)
{
    SunCascade cfar, cnear, wide;
    const SunCascade *kf = &cfar, *kn = &cnear;
    const uint32_t nsize = sun_size(g_fxs.sun_detail);
    uint32_t drawn = 0;
    int far_now = 0;
    g_sun_light = x->L, g_sun_inner = NULL, g_ball_which = BALL_NONE, g_sun_far = NULL;
    sun_fit(x->s, x->invV, x->L, 0.5f, x->dfar, SUN_MAP, 1.0f, &cfar);
    if (!sun_target(&g_fx.smap, SUN_MAP))
        return 0;
    const uint32_t fhold = layer_hold(g_fxs.sun_far_hold, 15.0f, &g_fx.smaps, SUN_MAP);
    if (fhold)
    {
        SunStill* st = &g_still_far;
        far_now = layer_wrong(st, x->L, x->dfar, SUN_MAP) || g_serial - st->serial > fhold || far_moved(&st->k, &cfar);
        if (far_now)
            layer_draw(&g_fx.smaps, st, x, &cfar, x->dfar), g_sst.far_drawn++;
        kf = layer_copy(&g_fx.smap, &g_fx.smaps, st), drawn += st->drawn;
    }
    const int sharp = x->dnear >= 2.0f && sun_target(&g_fx.smapn, nsize);
    const uint32_t nhold = sharp ? layer_hold(g_fxs.sun_near_hold, 600.0f, &g_fx.smapns, nsize) : 0;
    if (sharp)
    {
        g_sun_far = kf;
        sun_fit(x->s, x->invV, x->L, 0.5f, x->dnear, nsize, 1.0f, &cnear);
    }
    if (nhold)
    {
        SunStill* st = &g_still_near;
        const uint64_t age = g_serial - st->serial;
        /* (its age alone, or something new, waits a frame when the far layer was drawn in this one: not both in one frame) */
        const int old = age > nhold || (g_zone_new > st->serial && age >= SUN_NEW_FRAMES);
        if (layer_wrong(st, x->L, x->dnear, nsize) || near_moved(&st->k, &cnear) || (old && !far_now))
        {
            sun_fit(x->s, x->invV, x->L, 0.5f, x->dnear, nsize, SUN_NEAR_MARGIN, &wide);
            layer_draw(&g_fx.smapns, st, x, &wide, x->dnear), g_sst.near_drawn++;
        }
        kn = layer_copy(&g_fx.smapn, &g_fx.smapns, st);
    }
    g_sun_far = NULL;
    sun_square(kf, &cfar, u->smap3);
    mat_mul(u->lmat, x->invV, kf->S); /* this frame's view space to the map */
    u->smap[1] = kf->texel, u->smap[2] = kf->bias, u->smap[3] = kf->soft;
    u->smap2[0] = kf->slope, u->smap2[3] = kf->range;
    u->smapn2[1] = 0.0f;
    g_fx.st_near_r = 0.0f, g_fx.st_across = kf->across;
    g_sun_inner_start = 0.95f - fminf(fmaxf(g_fxs.sun_handoff, 0.05f), 0.9f);
    if (sharp)
    {
        sun_square(kn, &cnear, u->smapn3);
        g_sun_inner = kn, memcpy(g_sun_inner_sq, u->smapn3, sizeof g_sun_inner_sq);
    }
    g_ball_which = BALL_FAR;
    drawn += sun_draw(&g_fx.smap, x->s, x->invP, x->invV, kf, fhold ? SUN_MOVING : SUN_ALL);
    g_sun_inner = NULL;
    if (sharp)
    {
        g_ball_which = BALL_SHARP;
        drawn += sun_draw(&g_fx.smapn, x->s, x->invP, x->invV, kn, nhold ? SUN_MOVING : SUN_ALL);
        mat_mul(u->lmatn, x->invV, kn->S);
        u->smapn[0] = kn->texel, u->smapn[1] = kn->bias, u->smapn[2] = kn->soft, u->smapn[3] = kn->slope;
        u->smapn2[0] = kn->range, u->smapn2[1] = 1.0f, u->smapm2[2] = g_sun_inner_start;
        g_fx.st_near_r = 0.5f * kn->across;
    }
    g_ball_which = BALL_NONE;
    return drawn;
}
