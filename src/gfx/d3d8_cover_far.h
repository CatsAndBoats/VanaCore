/* The far shelter: the roofs round the camera past the rain's shelter map (d3d8_rain.h g_cover, 48 yalms each way), for the
 * settling snow alone. Off that map the coat took everything for open sky, so the snow lay inside a gate's tunnel, a hall or a
 * cave seen from further off, and went as one walked up to it (Bastok Markets' gate from 100 yalms, 2026-12-23). The same cast
 * (cover_cast) at every COVER_FAR_CELL yalms, COVER_FAR_N cells a side: 256 yalms each way. A roof here must not reach out over
 * what lies open beside it, nor a pitched one over its own lower half, though a cell is as wide as a cart: each cell has the
 * lowest roof of itself and the four round it, and none where any of them is open. d3d8_snowfall.h includes this and hands the
 * map over with the near one (gfx_scene_snow); the coat reads it where the near one ends (gfx_d3d12_snow_hlsl.h snow_open).
 * It is no file of its own. */
#pragma once

#define COVER_FAR_N 256
#define COVER_FAR_CELL 2.0f
#define COVER_FAR_ROWS 4      /* rows laid a frame, in the frames the near map lays none */
#define COVER_FAR_MOVE 24.0f  /* laid again once the camera is this far from its middle */
#define COVER_FAR_RANGE 256.0f /* a roof's height, this far over and under the map's reference: 9.7 fixed point */

static struct
{
    float next[COVER_FAR_N * COVER_FAR_N];  /* the map being laid: cover_cast's own answer a cell */
    uint32_t px[COVER_FAR_N * COVER_FAR_N]; /* ... as the texture holds it, the roof in red (high) and green (low), 0xFFFF the sky */
    float nx, nz, ny; /* its corner in the world and its reference height, the camera's */
    float ox, oz, oy; /* ... the one in use's */
    int zone, gen;    /* whose roofs they are: g_cover's as the laying began */
    int row;          /* the next row to lay */
    int laying, ready;
    GfxTex* tex;
} g_cover_far;

/* cell (i, j) of the map being laid; one with nothing at all over or under it is inside a wall and takes the highest roof beside
 * it, as cover_fill gives it (`wall` set), else the sky */
static float cover_far_cell(int i, int j, int* wall)
{
    static const int at[4][2] = { { -1, 0 }, { 1, 0 }, { 0, -1 }, { 0, 1 } };
    const float* n = g_cover_far.next;
    float y = n[j * COVER_FAR_N + i];
    *wall = 0;
    if (y < COVER_NONE)
        return y;
    for (int e = 0; e < 4; ++e)
    {
        const int a = i + at[e][0], b = j + at[e][1];
        if (a >= 0 && b >= 0 && a < COVER_FAR_N && b < COVER_FAR_N && n[b * COVER_FAR_N + a] < COVER_SKY)
            y = fminf(y, n[b * COVER_FAR_N + a]);
    }
    *wall = y < COVER_NONE;
    return *wall ? y : COVER_SKY;
}

static uint32_t cover_far_texel(int i, int j)
{
    int wall, w;
    float y = cover_far_cell(i, j, &wall);
    if (!wall && y < COVER_SKY)
    {
        y = i > 0 ? fmaxf(y, cover_far_cell(i - 1, j, &w)) : y;
        y = i < COVER_FAR_N - 1 ? fmaxf(y, cover_far_cell(i + 1, j, &w)) : y;
        y = j > 0 ? fmaxf(y, cover_far_cell(i, j - 1, &w)) : y;
        y = j < COVER_FAR_N - 1 ? fmaxf(y, cover_far_cell(i, j + 1, &w)) : y;
    }
    const float q = y >= COVER_SKY ? 65535.0f : fminf(fmaxf((y - g_cover_far.ny + COVER_FAR_RANGE) * 128.0f, 0.0f), 65534.0f);
    const uint32_t v = (uint32_t)q;
    return (v >> 8) << 16 | (v & 255u) << 8;
}

static void cover_far_done(void)
{
    g_cover_far.laying = 0;
    for (int j = 0; j < COVER_FAR_N; ++j)
        for (int i = 0; i < COVER_FAR_N; ++i)
            g_cover_far.px[j * COVER_FAR_N + i] = cover_far_texel(i, j);
    if (!g_cover_far.tex)
        g_cover_far.tex = gfx_tex_create(GFX_TEX_2D, COVER_FMT, COVER_FAR_N, COVER_FAR_N, 1, GFX_USE_SAMPLE);
    if (!g_cover_far.tex)
        return;
    gfx_tex_upload(g_cover_far.tex, 0, 0, g_cover_far.px, COVER_FAR_N * 4);
    g_cover_far.ox = g_cover_far.nx, g_cover_far.oz = g_cover_far.nz, g_cover_far.oy = g_cover_far.ny, g_cover_far.ready = 1;
}

/* the map laid round the camera (x, y, z), a few rows a frame, the last whole one in use meanwhile; after cover_update */
static void cover_far_update(float x, float y, float z)
{
    if (!g_cover.ntri || !g_rain_set.shelter || g_cover_far.zone != g_cover.zone)
        g_cover_far.ready = g_cover_far.laying = 0, g_cover_far.zone = g_cover.zone;
    if (!g_cover.ntri || !g_rain_set.shelter || g_cover.row < COVER_N) /* (the near map's rows first) */
        return;
    const float half = COVER_FAR_N * COVER_FAR_CELL * 0.5f;
    if (g_cover_far.laying ? g_cover_far.gen != g_cover.gen /* the zone's meshes came in meanwhile */
                           : !g_cover_far.ready || g_cover_far.gen != g_cover.gen || fabsf(x - g_cover_far.ox - half) > COVER_FAR_MOVE ||
                                 fabsf(z - g_cover_far.oz - half) > COVER_FAR_MOVE || fabsf(y - g_cover_far.oy) > COVER_FAR_RANGE * 0.25f)
    {
        /* (on the cells' own grid, so what lies at a roof's edge stays as the map moves) */
        g_cover_far.nx = floorf(x / COVER_FAR_CELL) * COVER_FAR_CELL - half, g_cover_far.nz = floorf(z / COVER_FAR_CELL) * COVER_FAR_CELL - half;
        g_cover_far.ny = y, g_cover_far.gen = g_cover.gen, g_cover_far.row = 0, g_cover_far.laying = 1;
    }
    if (!g_cover_far.laying)
        return;
    for (int r = 0; r < COVER_FAR_ROWS && g_cover_far.row < COVER_FAR_N; ++r, ++g_cover_far.row)
        for (int i = 0; i < COVER_FAR_N; ++i)
            g_cover_far.next[g_cover_far.row * COVER_FAR_N + i] = cover_cast(g_cover_far.nx + ((float)i + 0.5f) * COVER_FAR_CELL, g_cover_far.nz + ((float)g_cover_far.row + 0.5f) * COVER_FAR_CELL);
    if (g_cover_far.row >= COVER_FAR_N)
        cover_far_done();
}
