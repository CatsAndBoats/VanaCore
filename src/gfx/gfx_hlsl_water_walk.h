/* gfx_hlsl_water_walk.h: an include unit of gfx_hlsl_water.h (in its scope: Sb, sb_printf, water_tex). The ripples characters make
 * walking through VanaCore's water (water.walk, d3d8_water_walk.h), for the water's pixel function (emit_water_surface) */
#pragma once

/* The sheet of water round the camera, added to the surface's slope g: its slopes (x and z, signed) in stage `stage`, and in texture
 * matrix 1's column 1 (bytes 4-7) its corner, 1 over its width, and the slope at the texture's full (0: still). Read through a cubic
 * B-spline (four taps between texels), or the cells of 0.12 yalms showed in the glint up close; gone where the ripples near the
 * pixels' size (fp) */
static void emit_water_walk(Sb* b, int stage)
{
    char wt[32], ws[32];
    water_tex(wt, ws, sizeof wt, stage);
    sb_printf(b,
        "  float wwalk = 0.0;\n" /* how far the ripple leans away from the camera (emit_water_walk_light) */
        "  { float4 wk = float4(u.texm[1][0][1], u.texm[1][1][1], u.texm[1][2][1], u.texm[1][3][1]);\n"
        "    float2 wuv = (p.xz - wk.xy) * wk.z;\n"
        "    float wkf = wk.w * saturate(0.5 / fp - 0.5);\n"
        "    [branch] if (wkf > 0.0 && all(wuv == saturate(wuv))) {\n"
        "      float2 wc = wuv * 384.0, wb = floor(wc), wf = wc - wb;\n" /* (cell i's middle is at the corner and i cells) */
        "      float2 w0 = (1.0 - wf) * (1.0 - wf) * (1.0 - wf) / 6.0, w3 = wf * wf * wf / 6.0;\n"
        "      float2 w1 = (4.0 - 6.0 * wf * wf + 3.0 * wf * wf * wf) / 6.0, w2 = 1.0 - w0 - w1 - w3;\n"
        "      float2 wa = w0 + w1, wz = w2 + w3;\n"
        "      float2 ta = (wb - 0.5 + w1 / wa) / 384.0, tz = (wb + 1.5 + w3 / wz) / 384.0;\n"
        "      float2 wg = (%s.SampleLevel(%s, ta, 0).rg * wa.x + %s.SampleLevel(%s, float2(tz.x, ta.y), 0).rg * wz.x) * wa.y\n"
        "        + (%s.SampleLevel(%s, float2(ta.x, tz.y), 0).rg * wa.x + %s.SampleLevel(%s, tz, 0).rg * wz.x) * wz.y;\n"
        "      wg *= wkf * 3.0 / (1.0 + 5.0 * length(wg) * wkf), g += wg;\n"
        "      wwalk = -dot(wg, normalize(mul(pe, (float3x3)u.texm[4]).xz + 1e-5)); } }\n",
        wt, ws, wt, ws, wt, ws, wt, ws);
}

/* ... and their light, over col once the rest of the water is in it: a side leaning away from the camera shows more of the sky, one
 * leaning to it more of the dark water. The surface's own reflection has that too, but so little where one looks down into shallow
 * water that the ripples were next to nothing there */
static void emit_water_walk_light(Sb* b)
{
    sb_printf(b,
        "  { float wwl = clamp(wwalk * 1.5, -0.4, 0.6) * smoothstep(0.0, 0.08, D);\n"
        "    col.rgb = saturate(col.rgb * (1.0 + wwl) + hor * (0.25 * max(wwl, 0.0))); }\n");
}
