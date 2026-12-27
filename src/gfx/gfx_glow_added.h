/* gfx_glow's added light (the glow on characters' weapons, d3d8_weapon_glow.h), for both back ends' gfx_glow: how its blur is made.
 * No file of its own. */
#pragma once

#include <math.h>
#include <stdint.h>

#define GLOW_ADDED_ROUNDS 3 /* rounds of the blur, across and down */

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
