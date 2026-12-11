/* The far and sharp maps made ready, and every map's moving casters drawn: gfx_d3d12.c includes this just before sun_map, after
 * gfx_sun_mid.h, whose names it uses. It is no file of its own.
 *
 * A map is made in two steps. First its still casters: a copy of its still layer (drawn again when stale: wide_layer,
 * near_layer), or, with no layer, the map cleared. Then this frame's moving ones over it - characters, effects, doors - which
 * sun_movers draws once all three maps are ready, the sharp map's first, so the middle map can leave out what the sharp one
 * covers and the far map what the middle one does (gfx_sun_inner.h). */
#pragma once

/* sun_far_hold: the far map's still casters drawn every few frames into a layer of their own, which the map starts from each
 * frame, the moving ones drawn over it; through the cascade the layer was drawn for (its sphere and the sun then), looked at
 * from this frame's camera. Without a layer, everything is drawn into it at once (sun_movers) */
static SunMade far_prepare(const SunCtx* x, const SunCascade* cfar, float dfar, uint32_t gate)
{
    SunMade made = { &g_fx.smap, cfar, SUN_ALL };
    gpu_part(GP_SUN_FAR);
    const uint32_t hold = sun_hold(gate, g_fxs.sun_far_hold, 15.0f);
    if (hold && sun_target(&g_fx.smaps, SUN_MAP))
    {
        wide_layer(&WIDE_FAR, x, cfar, dfar, hold);
        made.k = &g_still.k, made.part = SUN_MOVING;
        sun_state(&g_fx.smaps, D3D12_RESOURCE_STATE_COPY_SOURCE);
        sun_state(&g_fx.smap, D3D12_RESOURCE_STATE_COPY_DEST);
        ID3D12GraphicsCommandList_CopyResource(list(), g_fx.smap.res, g_fx.smaps.res);
        g_still.seen = g_serial;
        g_sst.still_frames++;
    }
    else
    {
        g_still.serial = 0;
        if (!hold && g_fx.smaps.res)
            sun_release(&g_fx.smaps), sun_release(&g_fx.smapsb); /* their 64 MB back while it's off */
    }
    gpu_part(GP_REST);
    return made;
}

/* sun_near_hold: the sharp map's still casters drawn into a layer of their own when it's stale (near_stale), which the map starts
 * from each frame, the moving ones drawn over it; through the layer's cascade. cnear: where this frame's slice is fitted (the
 * caller's, alive until sun_movers); its uniforms filled */
static SunMade near_prepare(const SunCtx* x, uint32_t nsize, uint32_t gate, SunCascade* cnear, FxU* u)
{
    SunMade made = { &g_fx.smapn, cnear, SUN_ALL };
    sun_fit(x->s, x->invV, x->L, 0.5f, x->reach, nsize, 1.0f, cnear);
    gpu_part(GP_SUN_NEAR);
    const uint32_t nhold = sun_hold(gate, g_fxs.sun_near_hold, 600.0f);
    if (nhold && sun_target(&g_fx.smapns, nsize))
    {
        near_layer(x, cnear, nsize, nhold);
        made.k = &g_still_near.k, made.part = SUN_MOVING;
        sun_state(&g_fx.smapns, D3D12_RESOURCE_STATE_COPY_SOURCE);
        sun_state(&g_fx.smapn, D3D12_RESOURCE_STATE_COPY_DEST);
        ID3D12GraphicsCommandList_CopyResource(list(), g_fx.smapn.res, g_fx.smapns.res);
        g_still_near.seen = g_serial;
        g_sst.near_frames++;
    }
    else
    {
        g_still_near.serial = 0;
        if (!nhold && g_fx.smapns.res)
            sun_release(&g_fx.smapns), sun_release(&g_fx.smapnsb); /* their 64 MB (256 at 8192) back while it's off */
    }
    gpu_part(GP_REST);
    const SunCascade* kn = made.k;
    mat_mul(u->lmatn, x->invV, kn->S); /* this frame's view space to the map (sun_fit's lmat, for the cascade drawn) */
    srec_map(1, kn, kn != cnear);
    u->smapn[0] = kn->texel, u->smapn[1] = kn->bias, u->smapn[2] = kn->soft, u->smapn[3] = kn->slope;
    sun_square(kn, cnear, u->smapn3);
    u->smapn3[3] = kn != cnear ? 1.0f : 0.0f;
    u->smapn2[0] = kn->range, u->smapn2[1] = 1.0f, u->smapm2[2] = 0.95f - fminf(fmaxf(g_fxs.sun_handoff, 0.05f), 0.9f);
    g_fx.st_near_r = 0.5f * kn->across;
    return made;
}

/* one map's casters drawn (sun_draw: the moving ones over its layer's copy, or all of them; which: the map, BALL_SHARP ...), the
 * map inside it (in, NULL none: its square sq and its fading edge's start) leaving out what it covers */
static uint32_t sun_movers_into(const SunCtx* x, const SunMade* m, int which, const SunMade* in, const float* sq, float start)
{
    if (!m->m)
        return 0;
    sun_inner_set(in && in->m ? in->k : NULL, sq, start, x->L);
    const int gp = which == BALL_SHARP ? GP_SUN_NEAR : GP_SUN_FAR;
    gpu_part(gp);
    g_ball_which = which; /* (the Debug view's 38: the map each mover is drawn into, ball_drawn) */
    const uint32_t drawn = sun_draw(m->m, x->s, x->invP, x->invV, m->k, 1, 0, m->part);
    g_ball_which = BALL_NONE;
    gpu_part(GP_REST);
    sun_inner_set(NULL, NULL, 0.0f, NULL);
    return drawn;
}

/* The maps' moving casters, the sharp map's first, then the middle one's and the far one's, each leaving out what the map inside
 * it covers. What all three drew (the far map's layer's too): 0, nothing */
static uint32_t sun_movers(const SunCtx* x, const SunMade* mf, const SunMade* mm, const SunMade* mn, const FxU* u)
{
    uint32_t drawn = sun_movers_into(x, mn, BALL_SHARP, NULL, NULL, 0.0f);
    const float nstart = u->smapm2[2]; /* (the sharp map's fading edge's start, sun_look's) */
    drawn += sun_movers_into(x, mm, BALL_MIDDLE, mn, u->smapn3, nstart);
    if (mm->m)
        drawn += sun_movers_into(x, mf, BALL_FAR, mm, u->smapm3, 0.8f);
    else
        drawn += sun_movers_into(x, mf, BALL_FAR, mn, u->smapn3, nstart);
    return drawn + (mf->part == SUN_MOVING ? g_still.drawn : 0u);
}
