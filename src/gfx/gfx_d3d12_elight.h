/* gfx_d3d12_elight.h: an include unit of gfx_d3d12.c (in its scope: g_el, g_fxs, el_share, tex_state, gfx_now_ns). It is no
 * file of its own. The light from the effects' (el_run) smaller parts: its strength this frame, its first pass's inputs, and
 * whether the scene has any light for it to lay. */
#pragma once

/* The light from the effects' strength this frame: elight, eased by a home point's teleport */
static float el_strength(void)
{
    /* a home point's teleport (GfxScene.warping): the strength eases to elight_warp of itself over a quarter of a second, and
     * back over one once it's done, by time */
    const uint64_t now = gfx_now_ns();
    const float dt = g_el.warp_ns && now > g_el.warp_ns ? fminf((float)((double)(now - g_el.warp_ns) * 1e-9), 0.1f) : 0.0f;
    const float warp_to = g_el.warping ? fminf(fmaxf(g_fxs.elight_warp, 0.0f), 1.0f) : 1.0f;
    if (!g_el.warp_ns)
        g_el.warp_k = 1.0f;
    g_el.warp_ns = now;
    g_el.warp_k = warp_to < g_el.warp_k ? fmaxf(g_el.warp_k - dt * 4.0f, warp_to) : fminf(g_el.warp_k + dt, warp_to);
    return fmaxf(g_fxs.elight, 0.0f) * g_el.warp_k;
}

/* The inputs of the light's first pass (x_in): the emissive, the depth, and the lanterns', the dimmed effects' and the
 * characters' effects' own targets (left out of its light, elight2.zw; elight3.xy) */
static void el_part_inputs(FxU* u, const GfxTex* emit, const GfxTex* depth, int32_t x_in[5])
{
    x_in[0] = emit->srv, x_in[1] = depth->srv, x_in[2] = x_in[3] = x_in[4] = emit->srv;
    for (int k = 0; k < 3; ++k)
    {
        const int on = g_el.part[k] && g_el.part_serial[k] == g_serial && (k == 2 || el_share(k) != 1.0f);
        if (on)
            tex_state(g_el.part[k], D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE), x_in[2 + k] = g_el.part[k]->srv;
        if (k < 2)
            u->elight2[2 + k] = on ? 1.0f - fminf(fmaxf(el_share(k), 0.0f), 4.0f) : 0.0f;
        else /* the characters' effects: their own strength, whatever elight is (fx_elx) */
            u->elight3[0] = g_fxs.elight > 0.0f ? fmaxf(g_fxs.elight_actor, 0.0f) : 0.0f, u->elight3[1] = on ? 1.0f : 0.0f;
    }
}

/* Nothing glows in this scene: no additive draw went into the light's target since it was cleared (g_el.emit_any) and no lamp
 * or spell gives any (u->llc2.w, el_lights). el_run's passes would take black small, blur it over five levels, copy the scene
 * and lay it over itself unchanged (fx_elc adds 0): left out, but for the Render visuals that show the lights (9, 35, 36).
 * They ran every frame with the effects' light on, which it is by default: South Gustaberg by day, 2560x1600, 0.7 ms of the
 * GPU's 19 (2026-12-11) */
static int el_idle(const FxU* u)
{
    const int view = (int)g_fxs.debug;
    return !g_el.emit_any && !(u->llc2[3] > 0.0f) && view != 9 && view != 35 && view != 36;
}
