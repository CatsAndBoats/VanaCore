/* The lamps' light off by day outdoors: an include unit of gfx_d3d12.c (its g_fxs and GfxScene), kept out of it for its length.
 *
 * lamp_by_clock: the lamp lights' ([graphics.effects] elight_lamp) hours. Outdoors they go by the zone's own street lamps, each light
 * by the nearest (gfx_shared.c lamp_link), and in a zone with none by the Vana'diel clock, the bounce light's hours the other way
 * round (gi_by_clock): eased in from 17:00 to 18:00 and out from 05:30 to 06:30, none between. In a Mog House, a zone lit by a
 * fixed light, or a town's house or shop (GfxScene.under_roof: not indoors, which is 1 for the first second of every zone) they
 * stay whole: an inn's hearth is in an outdoor zone. The clock's 0 is "not known" (midnight too, for a game minute), so the share
 * last worked out is kept through it. (By the clock alone till 2026-12-12: Josh, "our custom lights get assigned the trigger of
 * the games ones, so they know to turn off".)
 *
 * elight_lamp_weather: outdoors they come on by day too, as far as the weather is dark (vanacore_gfx_set_lamp_weather), eased over
 * some five seconds as it comes and goes.
 *
 * With none of it the lamps are off for the frame as elight_lamp 0 has them (lamps_on): no layer, no maps of the characters, no
 * replay of the surfaces' colour. The zone's trees stay (gfx_scene_floors_wanted), and are there at dusk.
 *
 * South Gustaberg at noon, 2560x1600: the six torches at Bastok's gate were 9 of a frame's 28 ms on the graphics card (the
 * layer is the screen's own size, each texel through every light and its rays), 34 FPS against 51 with the lamps off, for a
 * light the sun leaves next to nothing of (Josh, 2026-12-11: "for outdoor zones, during day lamp light should pretty much turn
 * off, via a nice fade. but it would stay on for indoor zones"). */
#pragma once

static float g_lamp_share = 1.0f; /* the most any lamp has this scene (lamp_by_clock); the next's draws ask by it before theirs is known */
static float g_own_light;         /* ... and how strong the player's own light is (gfx_player_light_own) */

/* the dark weather's share of the lamps, eased */
static float lamp_weather_ease(const GfxScene* s)
{
    static uint64_t was;
    static float share;
    const uint64_t now = gfx_now_ns();
    const float step = was && now > was ? fminf((float)((double)(now - was) * 1e-9), 0.1f) * 0.2f : 0.0f;
    was = now;
    const float on = fminf(fmaxf(g_fxs.elight_lamp_weather, 0.0f), 1.0f) * (1.0f - fminf(fmaxf(s->inside, 0.0f), 1.0f));
    share += fminf(fmaxf(on * gfx_lamp_weather() - share, -step), step);
    return share;
}

static float lamp_by_clock(const GfxScene* s)
{
    g_own_light = gfx_player_light_own(s, g_fxs.player_light, g_fxs.player_light_at_night,
                                        g_fxs.player_light_daytime > 0.0f ? g_fxs.player_light_by_day : 0.0f);
    static float night = 1.0f;
    const float m = s->vana_minute;
    if (m > 0.0f)
    {
        const float t = fminf(fmaxf(m >= 720.0f ? (m - 1020.0f) / 60.0f : (390.0f - m) / 60.0f, 0.0f), 1.0f);
        night = t * t * (3.0f - 2.0f * t);
    }
    g_lamp_share = gfx_lamp_link_set(night, lamp_weather_ease(s), fminf(fmaxf(s->under_roof, 0.0f), 1.0f));
    gfx_watch_value("lamp lights: the most any has by its hours", g_lamp_share);
    return g_lamp_share;
}

static int lamps_on(void)
{
    return g_fxs.elight_lamp > 0.0f && g_lamp_share > 0.0f;
}

/* the lamps' strength now: elight_lamp's, each light's hours its own (gfx_lamp_lights, gfx_zone_lights_pick); 0 with none lit */
static float lamps_strength(void)
{
    return lamps_on() ? g_fxs.elight_lamp : 0.0f;
}

/* The surfaces' own colour for the lamp lights (alb_replay): every opaque draw kept as a caster, with its textures, while they're on, or
 * the player's own light is (pl_own): by day it's alone */
static int alb_wanted(void)
{
    return g_fxs.fx != 0.0f && (lamps_on() || g_own_light > 0.0f);
}
