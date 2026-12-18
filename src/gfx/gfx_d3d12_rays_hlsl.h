/* gfx_d3d12_rays_hlsl.h: the god rays' part of the effects' HLSL (gfx_d3d12.c FX_HLSL_1), Direct3D 12's. Kept apart for the
 * length of gfx_d3d12.c. */
#pragma once

/* fx_raymask: what the god rays start from - the sky's bright pixels, more of them nearer the sun; inputs the scene and its
 * depth. (VanaCore: FFXI's skies are dim - grey cloud about a third bright - so the sky counts from 15% (full at 60%,
 * upstream's 35-90% left them nearly black), out to a screen's height from the sun.) Under VanaCore's clouds (input 2 their
 * layer, gfx_d3d12_sky.h sky_layer: its alpha is what they keep of the sky behind; all zero without them) only the clear
 * sky counts: every bright cloud near the sun was a source and an overcast sky one white glare; now the rays come through
 * the gaps, and a cloud before the sun shades its own.
 * A pixel counts by how much brighter it is than the sky round the sun (base: the sky's mean over 12 points a sixth to
 * two fifths of a screen's height from it, where they are sky and on screen): the game's own sky at dawn, bright yellow all
 * over with no clouds of VanaCore's, was a source everywhere near the sun, and the rays laid its brightness over whatever
 * stood before it - a white blot over Southern San d'Oria's far walls, flickering as the skyline in view changed
 * (2026-12-02). Now a plain sky gives rays from round the sun's own disc, and the gaps between darker clouds still count.
 * fx_rays: the mask gathered along the line toward the sun, fading with each step
 * sun_seen: how much of the sun the world leaves in view, 0 to 1, for the height fog's sun glow (fx_comp): the share of sky in
 * the depth (input k) over a small disc round its place on screen. The glow went by the angle to the sun alone and stood on
 * whatever hid it (a bright spot on the front of San d'Oria's cathedral, 2026-11-30). A sun past the view's edge is taken from
 * the edge, and as in view the further out it is (sunuv.z; behind the camera 1)
 * fog_run: how much of the height fog a view ray goes through in its first d, bd = the falloff times how far that takes it up
 * (fx_comp): the density, 1 at the camera's height and exp(-b * height above it), integrated; below the camera it thickens only
 * down to fog_floor (up.w = b * fog_floor), as thick as that from there on down: low water, a harbour or a valley seen from above
 * once drowned in a fog that grew without limit with the drop (issue 93)
 * fog_len: fog_run over the part of the view ray to P that has fog: none of it nearer than fog_start (suncol.w), and none under
 * the fog's bottom (wup.w: how far over the camera's height it is, gfx_fog_bottom; -1e30 none), where a zone's ground is seen
 * through the floor walked on */
#define FX_RAYS_HLSL \
    "float4 fx_raymask(FO i) : SV_Target {\n" \
    "  float2 px = floor(u.vp.xy + i.uv * u.vp.zw) + 0.5;\n" \
    "  if (view_z(texel(1, int2(px)).r) != 0.0) return float4(0.0, 0.0, 0.0, 0.0);\n" \
    "  float3 c = tap(0, px / u.size.xy).rgb;\n" \
    "  float2 d = (i.uv - u.sunuv.xy) * float2(u.proj.y / u.proj.x, 1.0);\n" \
    "  float glow = saturate(1.0 - length(d) / 1.0);\n" \
    "  float base = 0.0, nb = 0.0;\n" \
    "  [loop] for (int t = 0; t < 12; ++t) {\n" \
    "    float a = 2.39996 * float(t), r = 0.15 + 0.25 * (float(t) + 0.5) / 12.0;\n" \
    "    float2 q = u.sunuv.xy + float2(cos(a) * u.proj.x / u.proj.y, sin(a)) * r;\n" \
    "    if (any(q < 0.0) || any(q > 1.0)) continue;\n" \
    "    float2 qp = floor(u.vp.xy + q * u.vp.zw) + 0.5;\n" \
    "    if (view_z(texel(1, int2(qp)).r) != 0.0) continue;\n" \
    "    base += dot(tap(0, qp / u.size.xy).rgb, LUMA); nb += 1.0;\n" \
    "  }\n" \
    "  base = nb > 0.0 ? base / nb : 0.0;\n" \
    "  float4 cl = tap(2, i.uv);\n" \
    "  float clear = any(cl != 0.0) ? cl.a * cl.a : 1.0;\n" \
    "  float l = dot(c, LUMA), lift = saturate((l - base) / max(1.0 - base, 0.15));\n" \
    "  return float4(c * smoothstep(0.15, 0.6, l) * lift * glow * glow * clear, 1.0);\n" \
    "}\n" \
    "float sun_seen(uint k) {\n" \
    "  float n = 0.0;\n" \
    "  [loop] for (int t = 0; t < 32; ++t) {\n" \
    "    float a = 2.39996 * float(t);\n" \
    "    float2 q = u.sunuv.xy + float2(cos(a) * u.proj.x / u.proj.y, sin(a)) * (0.03 * sqrt((float(t) + 0.5) / 32.0));\n" \
    "    n += view_z(texel(k, int2(u.vp.xy + saturate(q) * (u.vp.zw - 1.0))).r) == 0.0 ? 1.0 : 0.0;\n" \
    "  }\n" \
    "  return lerp(1.0, smoothstep(0.0, 1.0, n / 32.0), saturate(u.sunuv.z));\n" \
    "}\n" \
    "float fog_run(float d, float bd) {\n" \
    "  float k = abs(bd) > 1e-4 ? (1.0 - exp(-bd)) / bd : 1.0;\n" \
    "  if (bd < -u.up.w) { float ef = exp(u.up.w); k = (ef - 1.0 + (-bd - u.up.w) * ef) / -bd; }\n" \
    "  return d * k;\n" \
    "}\n" \
    "float fog_len(float3 P) {\n" \
    "  float d = length(P), hp = dot(P, u.up.xyz), hb = u.wup.w, t0 = 0.0, t1 = 1.0;\n" \
    "  if (hb <= 0.0) { if (hp < hb) t1 = hb / hp; } else if (hp <= hb) t1 = 0.0; else t0 = hb / hp;\n" \
    "  float d0 = max(min(u.suncol.w, d), t0 * d), d1 = max(t1 * d, d0), bd = u.fogp.x * hp / max(d, 1e-5);\n" \
    "  return fog_run(d1, bd * d1) - fog_run(d0, bd * d0);\n" \
    "}\n" \
    "float4 fx_rays(FO i) : SV_Target {\n" \
    "  const int NS = 64;\n" \
    "  float2 uv = i.uv, st = (i.uv - u.sunuv.xy) * (u.rays.z / float(NS));\n" \
    "  float3 acc = float3(0.0, 0.0, 0.0);\n" \
    "  float w = 1.0;\n" \
    "  [loop] for (int n = 0; n < NS; ++n) { acc += tap(0, uv).rgb * w; w *= u.rays.y; uv -= st; }\n" \
    "  return float4(acc * (4.0 / float(NS)), 1.0);\n" \
    "}\n"
