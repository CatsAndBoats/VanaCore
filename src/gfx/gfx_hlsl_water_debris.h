/* gfx_hlsl_water_debris.h: an include unit of gfx_hlsl_water.h (in its scope: Sb, sb_printf). What drifts in VanaCore's water
 * (water.debris; texture matrix 1's byte 0): silt that clouds it unevenly, motes hanging a hand under the surface and bits of leaf
 * and husk afloat on it, in loose drifts with clear water between them. For the pass's water but the open sea. Each layer is one
 * bit at most a cell of a grid that scrolls 64 cells in the 600 s (water_hash's period: seamless at the wrap), and fades out
 * where its bits are smaller than a pixel */
#pragma once

/* one layer: how much of a bit is at x (yalms, scrolled by dr cells), and a number of its own (its tone). cell in yalms, rad
 * the largest bit's half length, few the share of the cells with none, fp the yalms a pixel covers */
static void emit_water_debris_functions(Sb* b)
{
    sb_printf(b,
        "float2 water_bit(float2 x, float2 dr, float cell, float rad, float few, float t, float fp) {\n"
        "  float2 q = x / cell + dr, c = floor(q), f = q - c;\n"
        "  c -= 64.0 * floor(c / 64.0);\n"
        "  float h = water_hash(c), h2 = water_hash(c + 31.7), h3 = water_hash(c + 57.1);\n"
        "  if (h < few) return float2(0.0, 0.0);\n"
        "  float a = h2 * 6.2832 + sin(t * 0.209440 + h3 * 6.2832) * 0.6;\n" /* turning a little to and fro */
        "  float2 d = (f - 0.5 - 0.4 * (float2(h2, h3) - 0.5)) * cell;\n"
        "  d = float2(d.x * cos(a) + d.y * sin(a), (d.y * cos(a) - d.x * sin(a)) * (1.3 + 1.5 * h3));\n"
        "  float r = rad * (0.35 + 0.65 * h2 * h2), w = max(fp, 0.2 * r);\n"
        "  return float2((1.0 - smoothstep(r - 0.5 * w, r + 0.5 * w, length(d))) * saturate(2.5 * r / fp - 0.8), h3); }\n");
}

/* the silt and the motes, into the water's body and what shows through it (bodyc, tr), once those are known; dbf, how much is
 * adrift at the pixel, is left for emit_water_afloat */
static void emit_water_silt(Sb* b)
{
    sb_printf(b,
        "  float q_deb = u.texm[1][0][0], dbf = 0.0;\n"
        "  float3 dbl = saturate(u.ambient.rgb * 0.5 + Lc * 0.6);\n"
        "  dbl *= saturate(0.2 + 1.4 * dbl.g);\n" /* the light on it, less again at night: pale bits stood out of the dark as sparks */
        "  if (q_deb > 0.0 && hs < 0.0) {\n"
        "    float dbn = water_noise(p.xz / 1.9 + float2(0.106667 * t, 0.0)).x * 0.65 + water_noise(p.xz / 0.7 + float2(0.0, 0.106667 * t)).x * 0.35;\n"
        "    dbf = smoothstep(0.3, 0.7, dbn) * (1.0 - wopen);\n"
        "    float silt = saturate(q_deb * (0.04 + 0.13 * dbf)) * smoothstep(0.05, 0.6, D) * (1.0 - wopen);\n"
        "    bodyc = lerp(bodyc, float3(0.30, 0.27, 0.17) * dbl, saturate(silt * 3.5));\n"
        "    tr *= 1.0 - silt;\n"
        /* the motes, where the view through the surface comes to 14 cm under it */
        "    float3 vw = mul(pe / max(dist, 1e-4), (float3x3)u.texm[4]);\n"
        "    float2 xm = p.xz + vw.xz / max(abs(vw.y), 0.25) * (0.14 * 0.75);\n"
        "    float2 m1 = water_bit(xm, float2(0.106667 * t, 0.0), 0.17, 0.016, 1.0 - 0.45 * saturate(q_deb), t, fp);\n"
        "    sc = lerp(sc, float3(0.72, 0.66, 0.48) * dbl * (0.7 + 0.6 * m1.y), m1.x * 0.6 * saturate(q_deb) * (0.3 + 0.7 * dbf) * smoothstep(0.12, 0.3, D)); }\n");
}

/* the bits afloat, over col */
static void emit_water_afloat(Sb* b)
{
    sb_printf(b,
        "  if (q_deb > 0.0 && hs < 0.0) {\n"
        "    float2 xf = p.xz + g * 0.25;\n" /* rocked by the waves */
        "    float few = 1.0 - saturate(q_deb * 0.5) * (0.20 + 1.0 * dbf);\n"
        "    float2 b1 = water_bit(xf, float2(0.106667 * t, 0.0), 0.43, 0.045, few, t, fp);\n"
        "    float2 b2 = water_bit(xf + 3.1, float2(0.213333 * t, 0.106667 * t), 0.16, 0.019, few, t, fp);\n"
        "    float3 bc1 = lerp(float3(0.30, 0.22, 0.12), float3(0.70, 0.62, 0.36), b1.y), bc2 = lerp(float3(0.38, 0.31, 0.19), float3(0.80, 0.74, 0.54), b2.y);\n"
        "    float bk = smoothstep(0.04, 0.2, D) * (1.0 - wopen);\n"
        "    col.rgb = lerp(col.rgb, bc2 * dbl, b2.x * 0.7 * bk);\n"
        "    col.rgb = lerp(col.rgb, bc1 * dbl, b1.x * 0.85 * bk); }\n");
}
