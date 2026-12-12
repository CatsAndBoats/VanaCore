/* The lamps' light off by day outdoors: an include unit of gfx_d3d12.c (its g_fxs and GfxScene), kept out of it for its length.
 *
 * lamp_by_clock: the lamp lights' ([graphics.effects] elight_lamp) share by the Vana'diel clock, the bounce light's hours the
 * other way round (gi_by_clock): eased in from 17:00 to 18:00 and out from 05:30 to 06:30, none between. Outdoors only: in a
 * Mog House, a zone lit by a fixed light, or a town's house or shop (GfxScene.under_roof: not indoors, which is 1 for the first
 * second of every zone) it stays whole: an inn's hearth is in an outdoor zone. The clock's 0 is "not known" (midnight too, for a
 * game minute), so the share last worked out is kept through it.
 *
 * With none of it the lamps are off for the frame as elight_lamp 0 has them (lamps_on): no layer, no maps of the characters, no
 * replay of the surfaces' colour. The zone's trees stay (gfx_scene_floors_wanted), and are there at dusk.
 *
 * South Gustaberg at noon, 2560x1600: the six torches at Bastok's gate were 9 of a frame's 28 ms on the graphics card (the
 * layer is the screen's own size, each texel through every light and its rays), 34 FPS against 51 with the lamps off, for a
 * light the sun leaves next to nothing of (Josh, 2026-12-11: "for outdoor zones, during day lamp light should pretty much turn
 * off, via a nice fade. but it would stay on for indoor zones"). */
#pragma once

static float g_lamp_share = 1.0f; /* this scene's (lamp_by_clock); the next's draws ask by it before theirs is known */

static float lamp_by_clock(const GfxScene* s)
{
    static float night = 1.0f;
    const float m = s->vana_minute;
    if (m > 0.0f)
    {
        const float t = fminf(fmaxf(m >= 720.0f ? (m - 1020.0f) / 60.0f : (390.0f - m) / 60.0f, 0.0f), 1.0f);
        night = t * t * (3.0f - 2.0f * t);
    }
    const float in = fminf(fmaxf(s->under_roof, 0.0f), 1.0f);
    g_lamp_share = night + (1.0f - night) * in;
    gfx_watch_value("lamp lights: share by the clock", g_lamp_share);
    return g_lamp_share;
}

/* the lamps' strength now: elight_lamp's, by the clock outdoors */
static float lamps_strength(void)
{
    return fmaxf(g_fxs.elight_lamp, 0.0f) * g_lamp_share;
}

static int lamps_on(void)
{
    return lamps_strength() > 0.0f;
}

/* The surfaces' own colour for the lamp lights (alb_replay): every opaque draw kept as a caster, with its textures, while they're on */
static int alb_wanted(void)
{
    return g_fxs.fx != 0.0f && lamps_on();
}
