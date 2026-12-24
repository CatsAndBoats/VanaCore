/* The foot of a shadow (gfx_d3d12.c's sun_look, FX_HLSL; Direct3D 11's too, by gfx_fx_hlsl). It is no file of its own.
 *
 * sun_look asks its map from a little toward the light (its bias), or a surface would shade itself. Ground closer behind a wall
 * than that bias, along the light, comes out lit: a strip along the wall's foot with a hard edge, 5 cm wide in the sharp map
 * and 17 in the middle one under a sun 17 degrees up, wider the lower the light. FFXI's cliffs are single sheets with nothing
 * behind them, so at dawn and dusk, the light on their far side, it lay as a bright line where the cliff meets its own shadow
 * (Giddeus at 05:30, 2026-12-24).
 *
 * So lit ground looks again: from R, farther from the light along the ground than the bias reaches, where the wall's shadow
 * does show. How far R stands from what shades it says where that stands: between R and P, and P is on its lit side; beyond P
 * by no more than the bias, and P is in the strip. The ground itself, a hill's back or a kerb lower than the ray passes over P
 * are never that far from R, so no stripes (acne) come with it. Ground only (within 53 degrees of level): on a wall edge-on to
 * the light the map's own stripes would read as feet. */
#pragma once

/* 0 where P, lit by map km, is ground in that strip, else 1. b: how far along the light sun_look's look stands off P, in the
 * world's units; the rest as sun_look has it */
#define SUN_FOOT_HLSL \
    "float sun_foot(uint km, float4x4 lm, float texw, float du, float3 P, float3 N, float nl, float b) {\n" \
    "  if (nl < 0.05 || nl > 0.95 || dot(N, u.up.xyz) < 0.6) return 1.0;\n" \
    "  float c = sqrt(1.0 - nl * nl), o = 1.25 * b * c;\n" \
    "  float3 R = P - (u.sunsh.xyz - N * nl) * (1.25 * b);\n" \
    "  float4 lc = mul(lm, float4(R, 1.0));\n" \
    "  if (lc.z >= 1.0 || max(abs(lc.x), abs(lc.y)) >= 1.0) return 1.0;\n" \
    "  float d = texel(km, int2(float2(lc.x * 0.5 + 0.5, 0.5 - lc.y * 0.5) * size_of(km).x)).r;\n" \
    "  float past = (lc.z - d) * du * c - o;\n" \
    "  return past > 0.0 && past < o + texw ? 0.0 : 1.0;\n" \
    "}\n"
