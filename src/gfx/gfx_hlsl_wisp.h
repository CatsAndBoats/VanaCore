/* The soft sprites of VanaCore's weathers (GfxFsKey.rain 4, d3d8_wisps.h): the dust and mist on the wind, specks of fine dust and
 * leaves. Coordinate 0: where on the quad (-1 to 1 each way; a wisp's in its body's space), and its kind (0 a speck, 1 a wisp,
 * 2 a leaf) plus its seed (0.05 to 0.95); coordinate 1: its corner's place on the screen (clip x, y and w: the scene's depth is
 * looked up by it, not by the pixel, so it's right over an upscaler's larger output too) and how many times as long as it's
 * wide; coordinate 2: the camera in a wisp's body's space. A wisp is a ball in that space, thinning out to its edge, with a noise
 * of two sizes bent by another standing in it: the line of sight is followed through it, from where it goes in (or the camera) to
 * where it comes out (or the scene's depth, stage 7), and the dust on the way added up at three places. The clock is texture
 * matrix 6's first byte, the projection's values after it are the rain pass's (d3d8_water.h water_pass_draw).
 * gfx_hlsl.c includes this after gfx_hlsl_rain.h (rain_viewz); it is no file of its own. */
#pragma once

/* a value noise in three dimensions, before the pixel function */
static void emit_wisp_functions(Sb* b)
{
    sb_printf(b,
        "float4 wisp_hash(float4 n) { n = frac(n * 0.1031); n *= n + 33.33; n *= n + n; return frac(n); }\n"
        "float wisp_noise(float3 p) { float3 i = floor(p), f = frac(p); f = f * f * (3.0 - 2.0 * f);\n"
        "  float4 n = dot(i, float3(1.0, 157.0, 113.0)) + float4(0.0, 1.0, 157.0, 158.0);\n"
        "  float4 z = lerp(wisp_hash(n), wisp_hash(n + 113.0), f.z); float2 y = lerp(z.xy, z.zw, f.y); return lerp(y.x, y.y, f.x); }\n");
}

static void emit_wisp_fs(Sb* b)
{
    char dt[32], ds[32];
    water_tex(dt, ds, sizeof dt, 7);
    sb_printf(b,
        "  float2 q = vin.t0.xy; float kind = floor(vin.t0.w), seed = frac(vin.t0.w), r2 = dot(q, q);\n"
        "  float4x4 swt = u.texm[6];\n"
        "  float4 szp = float4(swt[0][1], swt[1][1], swt[2][1], swt[3][1]);\n"
        "  float4 sws = float4(swt[0][2], swt[1][2], swt[2][2], swt[3][2]);\n"
        "  float t = swt[0][0], cw = max(vin.t1.z, 1e-3);\n"
        "  float4 col = vin.d;\n"
        "  float edge = abs(q.y) - 0.9 * (1.0 - q.x * q.x), pxw = max(fwidth(edge), 1e-4);\n"
        "  float2 suv = (u.vp.xy + float2(0.5 + 0.5 * vin.t1.x / cw, 0.5 - 0.5 * vin.t1.y / cw) * u.vp.zw) / sws.yz;\n"
        "  float zs = abs(rain_viewz(%s.SampleLevel(%s, suv, 0).r, szp, sws.x, 1.0));\n"
        "  if (kind == 1.0) {\n"
        /* the line of sight O + s D: s is 1 on the quad, where the depth is cw */
        "    float3 O = vin.t2.xyz, D = vin.t0.xyz - O;\n"
        "    float A = dot(D, D), B = dot(O, D), H = B * B - A * (dot(O, O) - 1.0);\n"
        "    if (H <= 0.0) discard;\n"
        "    H = sqrt(max(H, 0.0));\n"
        "    float s0 = max((-B - H) / A, 0.0), s1 = min((-B + H) / A, zs / cw);\n"
        "    if (s1 <= s0) discard;\n"
        "    float3 size = float3(vin.t1.w * 0.7, 1.2, 1.7), at = seed * float3(61.7, 37.3, 19.1);\n"
        "    float w = wisp_noise((O + D * 0.5 * (s0 + s1)) * size * 0.8 + at + float3(0.0, t * 0.05, 0.0)), dust = 0.0, shade = 0.0;\n"
        "    for (int i = 0; i < 3; ++i) {\n"
        "      float3 x = O + D * lerp(s0, s1, (float(i) + 0.5) / 3.0), p = x * size + at + 1.1 * w;\n"
        "      float e = saturate(1.0 - dot(x, x)), n = 0.62 * wisp_noise(p) + 0.38 * wisp_noise(p * 2.3 + float3(7.7 - t * 0.12, w, 3.1));\n"
        "      dust += e * smoothstep(0.32, 0.7, n + 0.25 * e - 0.1); shade += n / 3.0;\n"
        "    }\n"
        "    col.a *= 1.0 - exp(-0.75 * dust * (s1 - s0) * sqrt(A));\n"
        "    col.rgb = saturate(col.rgb * (0.88 + 0.24 * shade));\n"
        "  } else {\n"
        /* a leaf: pointed at both ends, its edge a pixel soft, a darker rib down its middle */
        "    if (kind > 1.5) {\n"
        "      col.a *= saturate(0.5 - edge / pxw);\n"
        "      col.rgb *= 1.0 - 0.3 * saturate(1.0 - abs(q.y) * 8.0);\n"
        "    } else col.a *= exp(-3.5 * r2) * saturate(1.0 - r2);\n"
        "    col.a *= saturate((zs - cw) / 0.05);\n"
        "  }\n"
        "  if (col.a < 0.002) discard;\n",
        dt, ds);
}
