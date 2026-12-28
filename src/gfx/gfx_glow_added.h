/* gfx_glow's added light (the glow on characters' weapons, d3d8_weapon_glow.h), for both back ends' gfx_glow: how its blur is made.
 * No file of its own. */
#pragma once

#include <math.h>
#include <stdint.h>

#define GLOW_ADDED_ROUNDS 3 /* rounds of the blur, across and down */
#define GLOW_ADDED_LEVELS 6 /* the levels it's made at: 1 to 6, each with a pair of textures of its own (glow_added_pair) */
#define GLOW_TEXTURES (2 + 2 * GLOW_ADDED_LEVELS) /* the back ends' glow[]: the trusts' pair, then those */

typedef struct GlowAdded
{
    uint32_t level;                /* of the picture's chain */
    int rounds;
    float step[GLOW_ADDED_ROUNDS + 1]; /* each round's taps' distance there, in its texels */
} GlowAdded;

/* The level of the picture's chain the blur is made at, and *step, its taps' distance there. It reaches as far as one blur by the
 * trusts' glow's numbers would at this quality (its 1, 1, 2 or 3 rounds of 1.5 texels of level 2 at 1080 lines), times size, but at a
 * level whose texels are small beside it (a round's taps 1 to 2 texels apart). At the trusts' own levels, as coarse as 32 pixels a
 * texel in a 3072 scene at Max, a blade's light went from texel to texel as the camera turned, and the glow flickered */
static uint32_t glow_added_level(uint32_t h, uint32_t mips, int quality, float size, float* step)
{
    const float rounds = quality < 2 ? 1.0f : (float)quality;
    float at = 1.5f * size * (float)h / 1080.0f * sqrtf(rounds / (float)GLOW_ADDED_ROUNDS);
    uint32_t lv = 2;
    while (at > 2.0f && lv < 6 && lv + 1 < mips)
        lv++, at *= 0.5f;
    while (at <= 1.0f && lv > 1 && (h >> (lv - 1)) <= 1080)
        lv--, at *= 2.0f;
    *step = at;
    return lv;
}

/* The blur at `finer` levels up the chain from the usual one (vana.world.glow's resolution: -1 a level coarser, 0, 1 or 2), reaching
 * as far. Up there the usual rounds' taps would be 4 or 8 texels apart and show as copies of the picture; so the first round's are as
 * far apart as that takes, and each after it halves them, filling in between the last one's (their squares add up to the usual's) */
static GlowAdded glow_added_blur(uint32_t h, uint32_t mips, int quality, float size, int finer)
{
    GlowAdded b;
    float at;
    b.level = glow_added_level(h, mips, quality, size, &at);
    b.rounds = GLOW_ADDED_ROUNDS;
    const uint32_t usual = b.level;
    while (finer > 0 && b.level > 1)
        b.level--, finer--, at *= 2.0f;
    if (finer < 0 && b.level < GLOW_ADDED_LEVELS && b.level + 1 < mips)
        b.level++, at *= 0.5f;
    for (int i = 0; i <= GLOW_ADDED_ROUNDS; ++i)
        b.step[i] = at;
    if (b.level >= usual)
        return b;
    b.rounds = usual - b.level > 1 ? GLOW_ADDED_ROUNDS + 1 : GLOW_ADDED_ROUNDS;
    const float all = 1.0f - powf(0.25f, (float)b.rounds);
    b.step[0] = at * sqrtf((float)GLOW_ADDED_ROUNDS * 0.75f / all);
    for (int i = 1; i < b.rounds; ++i)
        b.step[i] = 0.5f * b.step[i - 1];
    return b;
}

/* The first of the pair of textures it's made in: one to a level, so each keeps its size whatever pictures a frame has */
static int glow_added_pair(uint32_t level) { return 2 * (int)level; }
