/* Living Sand's grain ([graphics] sand.grain): the sand's own fine texture, laid over the game's.
 * The game's sand is a small picture stretched wide: close to, a blur of soft blotches, and ripples carved into a blur still
 * read as a blur. This is a tile of the sand itself, made here once (no picture is shipped): a grain a texel, some dark and a
 * few pale; clumps of a few grains; and a small stone here and there, a little darker or paler than the sand. Nothing broader:
 * the ground's broad colour is the game's to give. The surface's pixel function (gfx_hlsl_sand.h) reads it twice, at 4 yalms
 * a tile and turned at some 1.3 (so no repeat shows and the nearest sand has grains of its own): its brightness and warmth
 * over the game's colour, which keeps the zone's own sand - a fine tooth, kept well under the ripples' own light and shade.
 * Its smaller copies average to plain: far off it is nothing.
 * Red a height (half is level; not read at present: bent into the normal it broke the ripples' shading into rows), green the
 * brightness (half is the sand's own), blue warm to cool.
 * sand.c includes this before its tile for the ripples; it is no file of its own. */
#pragma once

#define GR_N 1024    /* texels a side */
#define GR_LEVELS 11 /* down to one texel */
#define GR_CELL 32   /* a small stone at the most in each square this many texels wide */

static struct
{
    GfxTex* tex;
    int failed;
} g_grain;

static GfxTex* grain_tex(void) { return g_grain.tex; }

static void grain_device_lost(void)
{
    gfx_tex_destroy(g_grain.tex);
    g_grain.tex = NULL, g_grain.failed = 0;
}

/* one texel of the tile: its height, brightness and warmth, each 0 to 1 */
static void grain_texel(int x, int y, float out[3])
{
    const float u = (float)x / (float)GR_N, v = (float)y / (float)GR_N;
    const float sp = rp_hash(x, y + 4001);                              /* a grain a texel */
    /* (each noise read a little off its place by a slower one, and two of them laid across each other: read straight, their
     * cells lay in rows and columns and the sand had a grid of small squares in it) */
    const float wx = rp_noise(u * 64.0f, v * 64.0f + 7.0f, 64) - 0.5f, wy = rp_noise(u * 64.0f + 17.0f, v * 64.0f, 64) - 0.5f;
    const float vx = rp_noise(u * 16.0f + 3.0f, v * 16.0f, 16) - 0.5f, vy = rp_noise(u * 16.0f, v * 16.0f + 9.0f, 16) - 0.5f;
    const float cl = 0.5f * (rp_noise(u * 256.0f + wx * 5.0f, v * 256.0f + wy * 5.0f, 256) +
                             rp_noise(u * 181.0f + wy * 4.0f + 0.5f, v * 181.0f - wx * 4.0f + 0.5f, 181)); /* clumps of a few */
    const float mo = 0.5f * (rp_noise(u * 48.0f + 3.0f + vx * 3.0f, v * 48.0f + vy * 3.0f, 48) +
                             rp_noise(u * 37.0f - vy * 2.5f, v * 37.0f + 11.0f + vx * 2.5f, 37)); /* a breath of mottling */
    /* (the grain's own sizes only, a texel to a few: broader patches of light and dark lay across the ripples and, seen low
     * over the ground, cut their lines into rows of short pieces; the ground's broad colour is the game's to give) */
    float lum = 0.5f + 0.26f * (sp - 0.5f) + 0.24f * (cl - 0.5f) + 0.03f * (mo - 0.5f);
    float hgt = 0.5f + 0.15f * (sp - 0.5f) + 0.4f * (cl - 0.5f) + 0.06f * (mo - 0.5f);
    const float odd = rp_hash(x + 7717, y); /* now and then a dark grain, or a pale one */
    if (odd < 0.025f)
        lum -= 0.3f;
    else if (odd > 0.985f)
        lum += 0.35f;
    /* the square's stone, if it has one: wholly inside its square, so the tile wraps and no neighbour need be asked */
    const int cx = x / GR_CELL, cy = y / GR_CELL;
    if (rp_hash(cx + 311, cy + 977) < 0.12f)
    {
        const float px = (float)(cx * GR_CELL) + 8.0f + 16.0f * rp_hash(cx, cy + 51);
        const float py = (float)(cy * GR_CELL) + 8.0f + 16.0f * rp_hash(cx + 87, cy);
        const float d = sqrtf(sq((float)x + 0.5f - px) + sq((float)y + 0.5f - py)) / (1.5f + 2.5f * rp_hash(cx + 5, cy + 5));
        if (d < 1.0f)
        {
            const float k = 1.0f - d * d;
            lum += (rp_hash(cx + 19, cy + 3) < 0.6f ? -0.2f : 0.18f) * k, hgt += 0.3f * k;
        }
    }
    out[0] = saturatef(hgt), out[1] = saturatef(lum);
    out[2] = saturatef(0.5f + 0.3f * (rp_noise(u * 32.0f + 9.0f, v * 32.0f, 32) - 0.5f) + 0.25f * (rp_hash(x + 131, y + 733) - 0.5f));
}

/* the tile, made once and sent with its smaller copies (each texel the mean of the four under it) */
static void grain_make(void)
{
    if (g_grain.tex || g_grain.failed)
        return;
    const int n = GR_N;
    uint32_t* lv = (uint32_t*)malloc((size_t)n * n * 4 * 2);
    g_grain.tex = lv ? gfx_tex_create(0, FMT_A8R8G8B8, (uint32_t)n, (uint32_t)n, GR_LEVELS, 0) : NULL;
    if (!g_grain.tex)
    {
        free(lv);
        g_grain.failed = 1;
        return;
    }
    for (int y = 0; y < n; ++y)
        for (int x = 0; x < n; ++x)
        {
            float t[3];
            grain_texel(x, y, t);
            lv[y * n + x] = 0xFF000000u | (uint32_t)(t[0] * 255.0f + 0.5f) << 16 | (uint32_t)(t[1] * 255.0f + 0.5f) << 8 |
                            (uint32_t)(t[2] * 255.0f + 0.5f);
        }
    uint32_t* cur = lv;
    uint32_t* nxt = lv + (size_t)n * n;
    int w = n;
    for (uint32_t level = 0; level < GR_LEVELS && w >= 1; ++level)
    {
        gfx_tex_upload(g_grain.tex, 0, level, cur, (uint32_t)w * 4);
        const int hw = w / 2;
        for (int y = 0; y < hw; ++y)
            for (int x = 0; x < hw; ++x)
            {
                uint32_t acc[4] = { 0 };
                for (int k = 0; k < 4; ++k)
                {
                    const uint32_t p = cur[(2 * y + (k >> 1)) * w + 2 * x + (k & 1)];
                    for (int c = 0; c < 4; ++c)
                        acc[c] += p >> (c * 8) & 0xFF;
                }
                nxt[y * hw + x] = (acc[0] / 4) | (acc[1] / 4) << 8 | (acc[2] / 4) << 16 | (acc[3] / 4) << 24;
            }
        uint32_t* s = cur;
        cur = nxt, nxt = s;
        w = hw;
    }
    free(lv);
}
