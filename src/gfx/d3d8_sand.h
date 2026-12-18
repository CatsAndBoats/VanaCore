/* Living Sand's hand-over from the front end (sand.c has the rest): what the weather and the place give it each frame - the
 * server's weather, its wind (the dust and sand storms' heading as d3d8_weather.h picked it, the wind and gales' too; none
 * otherwise, and sand.c blows the zone's own breeze), how wet the rain has left the world, whether the camera is indoors - and
 * its two passes at the scene's end: the surface, prints and grains after the snow's trails (sand_pass), the shimmer after the
 * weathers (sand_late_pass).
 * d3d8.c includes this after d3d8_weather.h; it is no file of its own. */
#pragma once

/* how wet the rain has the sand: its own, not the rain's (g_rain_wet stays where it was while the rain isn't drawn, and read 1 in
 * a desert's dust storm): up over half a minute while it rains outdoors (rain, squall, the thunder weathers; rain.force's, and
 * none at -1), dry over four */
static float sand_rain_wet(int weather)
{
    static float wet;
    static uint64_t last;
    const uint64_t now = gfx_now_ns();
    const float dt = last ? fminf((float)((double)(now - last) * 1e-9), 0.25f) : 0.0f;
    last = now;
    const int wet_weather = weather == 6 || weather == 7 || weather == 14 || weather == 15;
    const int raining = (g_rain_set.force ? g_rain_set.force > 0 : wet_weather) && !wx_indoors();
    wet += raining ? dt / 30.0f : -dt / 240.0f;
    wet = wet < 0.0f ? 0.0f : wet > 1.0f ? 1.0f : wet;
    return wet;
}

static SandEnv sand_env(void)
{
    SandEnv e;
    e.weather = wx_weather();
    e.wind_dir = NAN;
    e.wind = 0.18f; /* a desert's breeze, any day */
    const int kind = wx_kind_of(e.weather);
    const int dbl = e.weather == 9 || e.weather == 11; /* a sand storm, gales */
    if (kind == 1) /* dust, sand storms */
        e.wind_dir = g_wx_heading[1], e.wind = dbl ? 1.0f : 0.6f;
    else if (kind == 2) /* wind, gales */
        e.wind_dir = g_wx_heading[2], e.wind = dbl ? 0.8f : 0.5f;
    e.wind *= g_wx_set.wind; /* weather.wind.strength */
    if (g_wx_set.fixed)
        e.wind_dir = g_wx_set.wind_dir * 0.017453293f;
    e.wet = sand_rain_wet(e.weather);
    e.indoors = wx_indoors() ? 1.0f : 0.0f;
    return e;
}

/* The game's own twisters (the deserts' whirlwinds in a dust or sand storm): each a small funnel mesh (1.6 tall, 1.56 across at
 * its top, its foot at its own origin) stretched some 110 yalms tall by its matrix, with one scrolling picture of dust, blended,
 * the view's own matrix laid into the world's. With Living Sand's twisters on, the funnel's draw is handed over - its foot, its
 * top and its width there, in the view's space - and left out: sand.c draws a funnel there itself (sand_twister says whether it
 * will). The puffs of dust the game throws up round the foot are other draws, and stay. */
#define SAND_TWISTER_TEX 0x6cc23f0ecd1eeed7ull
static int sand_twister_take(const GfxDraw* d, uint32_t up_data)
{
    if (d->vs.rhw || d->vs.prog || !d->pipe.blend || up_data || !sand_twisters_active())
        return 0;
    Obj* t0 = obj(g_dev.cur.tex[0]);
    if (!t0 || texture_hash(t0) != SAND_TWISTER_TEX)
        return 0;
    const float* W = g_dev.cur.xf[24];
    const float* V = g_dev.cur.xf[2];
    float foot[3], top[3];
    const float tw[3] = { -1.6f * W[4] + W[12], -1.6f * W[5] + W[13], -1.6f * W[6] + W[14] };
    for (int c = 0; c < 3; ++c)
    {
        foot[c] = W[12] * V[c] + W[13] * V[4 + c] + W[14] * V[8 + c] + V[12 + c];
        top[c] = tw[0] * V[c] + tw[1] * V[4 + c] + tw[2] * V[8 + c] + V[12 + c];
    }
    /* (its fade: the texture factor's alpha, doubled by the stage as the game sets it) */
    return sand_twister(foot, top, 1.56f * sqrtf(W[0] * W[0] + W[1] * W[1] + W[2] * W[2]), (float)(g_dev.cur.rs[60] >> 24) / 127.5f);
}

static void sand_pass(GfxTex* color, GfxTex* depth, const GfxScene* s)
{
    const SandEnv e = sand_env();
    sand_scene(color, depth, s, &e);
}


static void sand_late_pass(GfxTex* color, GfxTex* depth, const GfxScene* s)
{
    const SandEnv e = sand_env();
    sand_late(color, depth, s, &e);
}
