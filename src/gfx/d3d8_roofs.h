/* The zone's roofs: where something is over the ground, for the rain, the falling snow and the settling snow. The core lays them
 * once a zone from all of its geometry, on its reading thread (core/shelter.cpp), and hands over a grid: each cell's height from
 * which on down everything is sheltered. A house's or a shop's rooms (the sub-area the game shows) are a second grid. Every
 * question about a roof is answered from these two, here and in the settling snow's shader (gfx_d3d12_snow_hlsl.h snow_open),
 * so it is the same from wherever the camera is. d3d8_rain.h includes this; it is no file of its own. */
#pragma once

typedef struct Roofs
{
    int16_t* y; /* a cell's height, the world's y (down) in 1/32 yalms; INT16_MAX open sky; odd: water's (the snow's alone) */
    uint8_t* slope; /* how level the ground is over each two by two cells, (nx + 1) / 2 a row: 1 upright to 255, 0 not known (the snow's) */
    uint32_t nx, nz;
    float lo[2], cell; /* the grid's corner in the world (x, z) and a cell's side */
    int zone;          /* whose they are, 0 none */
    int open;          /* ... it's known to have none (a boat) */
    GfxTex* tex;       /* the settling snow's, filled ROOFS_ROWS rows a frame (roofs_tex) */
    uint32_t row;      /* the next row it wants */
} Roofs;
static Roofs g_roofs[2]; /* the zone's, the rooms' */
static int g_roofs_gen;  /* counted up at each hand-over: the shelter map is laid again (cover_update) */

#define ROOFS_SCALE 32.0f
#define ROOFS_ROWS 128
#define ROOFS_WIDE 8192 /* the widest grid (core/shelter.cpp keeps to 8000) */

static void roofs_lost(void)
{
    for (int k = 0; k < 2; ++k)
        gfx_tex_destroy(g_roofs[k].tex), g_roofs[k].tex = NULL, g_roofs[k].row = 0;
}

/* gfx: vanacore_gfx_set_roofs. rooms 1: the sub-area's; zone 0: none known (yet) */
void d3d8_set_roofs(int rooms, const RoofsIn* in)
{
    Roofs* r = &g_roofs[rooms != 0];
    gfx_tex_destroy(r->tex);
    free(r->y), free(r->slope);
    memset(r, 0, sizeof *r);
    ++g_roofs_gen;
    if (!in || !in->zone)
        return;
    r->zone = in->zone, r->open = in->open;
    const size_t n = (size_t)in->nx * in->nz;
    if (!in->y || !n || in->nx > ROOFS_WIDE || !(in->cell > 0.0f) || (r->y = (int16_t*)malloc(n * sizeof(int16_t))) == NULL)
        return;
    memcpy(r->y, in->y, n * sizeof(int16_t));
    const size_t half = (size_t)((in->nx + 1) / 2) * ((in->nz + 1) / 2);
    if (in->slope && (r->slope = (uint8_t*)malloc(half)) != NULL)
        memcpy(r->slope, in->slope, half);
    r->nx = in->nx, r->nz = in->nz, r->lo[0] = in->lo[0], r->lo[1] = in->lo[1], r->cell = in->cell;
}

/* the height over (x, z) from which on down everything is under a roof (the world's y); COVER_SKY under the sky, over water too */
static float roof_over(float x, float z)
{
    float y = COVER_SKY;
    for (int k = 0; k < 2; ++k)
    {
        const Roofs* r = &g_roofs[k];
        const float i = (x - r->lo[0]) / (r->y ? r->cell : 1.0f), j = (z - r->lo[1]) / (r->y ? r->cell : 1.0f);
        if (!r->y || !(i >= 0.0f && j >= 0.0f && i < (float)r->nx && j < (float)r->nz))
            continue;
        const int16_t v = r->y[(size_t)j * r->nx + (size_t)i];
        if (!(v & 1)) /* (INT16_MAX is odd) */
            y = fminf(y, (float)v / ROOFS_SCALE);
    }
    return y;
}

/* GfxScene.own_light: how far the player's own light ([graphics.effects] player_light) is a point light of its own and not the
 * composite's night lamp. Whole indoors (GfxScene.inside) and in a town's house or shop; and under any other roof of an outdoor
 * zone, a tunnel or a gatehouse, by how much is roofed within 2.5 yalms of them (an arch or an awning passed under is little of
 * it), eased over a second; those less as the night comes in, when the composite's lamp lights (gfx_player_light). By day such a
 * place had neither, and the light did nothing in Lower Jeuno's tunnels however dark they were */
static float roofs_own_light(const GfxScene* s)
{
    static const float RING[9][2] = { { 0, 0 }, { 2.5f, 0 }, { -2.5f, 0 }, { 0, 2.5f }, { 0, -2.5f }, { 1.77f, 1.77f }, { -1.77f, 1.77f },
        { 1.77f, -1.77f }, { -1.77f, -1.77f } };
    static uint64_t was;
    static float roofed;
    const uint64_t now = gfx_now_ns();
    const float step = was && now > was ? fminf((float)((double)(now - was) * 1e-9), 0.1f) : 0.0f;
    was = now;
    float n = 0.0f;
    for (int k = 0; k < 9 && s->focus[3] != 0.0f; ++k) /* (y counts down: the roof over their head, not the one they stand on) */
        n += s->focus[1] - 2.0f > roof_over(s->focus[0] + RING[k][0], s->focus[2] + RING[k][1]) ? 1.0f / 9.0f : 0.0f;
    const float want = fminf(fmaxf((n - 0.4f) / 0.4f, 0.0f), 1.0f);
    roofed += fminf(fmaxf(want - roofed, -step), step);
    return fmaxf(s->inside, fmaxf(s->under_roof, roofed) * (1.0f - fminf(fmaxf(s->night_clock, 0.0f), 1.0f)));
}

/* grid k as the settling snow reads it: a texel 1 + the height's place over the lowest there can be, 0 open sky - as is anything
 * read off its edge - its low byte in red and its high in alpha, and in green the ground's slope. NULL with no grid, or until the whole of it is up */
static GfxTex* roofs_tex(int k)
{
    static uint32_t px[8][ROOFS_WIDE];
    Roofs* r = &g_roofs[k];
    if (!r->y)
        return NULL;
    if (!r->tex)
        r->tex = gfx_tex_create(GFX_TEX_2D, 21u /* D3DFMT_A8R8G8B8 */, r->nx, r->nz, 1, GFX_USE_SAMPLE), r->row = 0;
    for (int n = 0; r->tex && r->row < r->nz && n < ROOFS_ROWS; n += 8)
    {
        const uint32_t rows = r->nz - r->row < 8 ? r->nz - r->row : 8;
        for (uint32_t b = 0; b < rows; ++b)
            for (uint32_t a = 0; a < r->nx; ++a)
            {
                const int v = r->y[(size_t)(r->row + b) * r->nx + a];
                const uint32_t h = v == INT16_MAX ? 0u : (uint32_t)(v + 32768 > 0 ? v + 32768 : 1);
                const uint32_t up = r->slope ? r->slope[(size_t)((r->row + b) / 2) * ((r->nx + 1) / 2) + a / 2] : 0u;
                px[b][a] = (h >> 8) << 24 | (h & 255u) << 16 | up << 8;
            }
        gfx_tex_upload_rect(r->tex, 0, 0, 0, r->row, r->nx, rows, px, sizeof px[0]);
        r->row += rows;
    }
    return r->row >= r->nz ? r->tex : NULL;
}
