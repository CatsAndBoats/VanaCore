/* gfx_d3d12_water_hlsl.h: Water Style Game ([graphics] water.style 0 with water on: d3d8_water.h d3d8_set_water, gfx_shared.h
 * gfx_set_water_refl) in the scene effects' HLSL (FX_HLSL). The game's own water is left as the game draws it and reflects by the
 * reflections' pass (fx_ssr): through the zone's tree with Reflections' Method at Ray Tracing (refl_rt), from the screen's picture
 * without, the sky included. It needs no floor reflections (refl): with them off the pass runs for the water alone.
 *   The water is where the zone's floors' layer (floors.c: the collision the game's footsteps go by, input 7, its depth input 8)
 * has deep water, kind 9, whose collision lies at the water's surface. Where the picture there lies at that surface or under it
 * (the game's own sheet, or the bed seen through the water some zones paint on their ground, Windurst's) the pixel is a level
 * mirror at the collision's height; where it lies nearer (someone wading, a boat) it is what stands there. The surface's ripples
 * are the game's own picture of it read as a height, as the floors' fake bump reads theirs (refl_bump), by water.mirror.waves.
 *   u.wref: x the strength (water.mirror, eased in with the reflections: refl_fade; 0 off), y how far a reflection reaches in
 * yalms (water.mirror.reach), z the ripples; u.wup the world's up in view space as this frame has it (u.up is eased from frame to
 * frame for the fog, and a mirror whose plane trails the camera's pitch swims). The floors' kinds (u.refl3.w >> 2) carry bit 10,
 * a kind no ground has, while the layer is bound for the water: the floors' own test keeps to bits 0 to 9. */
#pragma once

/* FxU's two (the last of it: Direct3D 11's FxU has them, 0) */
#define WATER_U_HLSL \
    "  float4 wref;   // Water Style Game (gfx_d3d12_water_hlsl.h): x the game's water's reflection (0 none), y how far, z its ripples\n" \
    "  float4 wup;    // ... the world's up in view space, this frame's (u.up is eased); w the height fog's bottom (fog_len)\n"

/* before fx_ssr: how far its ray goes (g_rrange): refl_dist for the floors (u.refl.w), water.mirror.reach for the water */
#define WATER_FUNCS_HLSL "static float g_rrange = 0.0;\n"

/* fx_ssr, before its floor test (P, z, dist, N, V, NoV and flat_ known): wat, the pixel on the game's water, its point moved to
 * the water's surface and its normal the world's up. A pixel that isn't, with the floors' reflections off, has none */
#define WATER_SSR_HLSL \
    "  bool wat = false;\n" \
    "  g_rrange = u.refl.w;\n" \
    "  if (u.wref.x > 0.0 && ((int(u.refl3.w + 0.5) >> 12) & 1) != 0) {\n" \
    "    int wk = int(texel(7, int2(px)).r * 15.9375 + 0.5) - 1;\n" \
    "    float wd = view_z(texel(8, int2(px)).r);\n" \
    "    if (wk == 9 && wd != 0.0 && (z - wd) * u.hand.x > -(0.07 + 0.014 * dist)) {\n" \
    "      wat = true; z = wd; P = view_pos(px, z); dist = z * u.hand.x;\n" \
    "      N = normalize(dot(u.wup.xyz, u.wup.xyz) > 0.5 ? u.wup.xyz : u.up.xyz); V = normalize(-P); NoV = saturate(dot(N, V)); flat_ = 1.0;\n" \
    "      g_rrange = u.wref.y;\n" \
    "    }\n" \
    "  }\n" \
    "  if (!wat && !(u.refl.x > 0.0)) return float4(0.0, 0.0, 0.0, 0.0);\n"

/* fx_ssr, the water's strength once the floors' is worked out: a tenth or so looking straight down, most of it at a grazing look
 * (Fresnel's rise, eased: real water's fiftieth from above would hardly show from the game's camera behind the player), a
 * sharp mirror (rough_) and the glint at its fullest (wet) */
#define WATER_AMT_HLSL \
    "  if (wat) {\n" \
    "    amt = u.wref.x * flat_ * lerp(0.12, 0.9, pow(1.0 - NoV, 4.0));\n" \
    "    rough_ = 0.1; wet = 1.0; rwet = 0.0;\n" \
    "  }\n"
