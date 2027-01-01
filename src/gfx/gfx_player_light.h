/* The player's light, both back ends' (gfx_shared.h): an include unit of gfx_shared.c, kept out of it for its length. */
#pragma once

void gfx_player_light(const GfxScene* s, float strength, float radius, float warm, float day, float plight[4], float plight2[4])
{
    memset(plight, 0, 4 * sizeof(float));
    memset(plight2, 0, 4 * sizeof(float));
    /* the night is the clock's (night_clock), not Night's: the lamp is lit through the night whatever [graphics.effects] night
     * is ("Player light does not work unless Night = Dark", 2026-12-03: it was s->night's, 0 with Night off) */
    const float on = fminf(fmaxf(strength, 0.0f), 2.0f), nc = fminf(fmaxf(s->night_clock, 0.0f), 1.0f), k = on * nc;
    /* by day the pool shows by what is round it going darker too (and Direct3D 12's has its own light: gfx_player_light_own), up
     * to 0.9 of its light off at 1, less as the night comes in: with Night off at night the world was darkened round the player
     * as by day (2026-11-05, the grass dropped by half when Night was switched off at 03:12) */
    const float dim = 0.9f * fminf(fmaxf(day, 0.0f), 1.0f) * (1.0f - nc);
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

float gfx_player_light_at(float on, float own)
{
    return on > 0.0f ? fminf(fmaxf(own < 0.0f ? on : own, 0.0f), 2.0f) : 0.0f;
}

float gfx_player_light_own(const GfxScene* s, float on, float at_night, float by_day)
{
    const float in = fminf(fmaxf(s->inside, 0.0f), 1.0f), nc = fminf(fmaxf(s->night_clock, 0.0f), 1.0f);
    return in * gfx_player_light_at(on, at_night) + (1.0f - in) * (1.0f - nc) * GFX_PLAYER_BY_DAY * gfx_player_light_at(on, by_day);
}
