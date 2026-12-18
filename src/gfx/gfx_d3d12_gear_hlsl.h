/* Shiny gear's HLSL ([graphics.effects] gear; gfx_d3d12_gear.h): fx_gear, laid over the finished scene where a character's
 * gear has the game's own reflection (gfx_gear.h). gfx_d3d12.c includes this for FX_HLSL; it is no file of its own.
 *
 * Inputs (fx_gear's and fx_gearr's): 0 the scene's depth; 1 a copy of the scene; 2 the gear's layer (gear_replay: the model's own smooth normal in view
 * space, and in alpha the strength the game gives its reflection there, 0 off the gear); 3 the occlusion and the sun's
 * shadows (ao_at); 4 the sky's colour or the sky map, as fx_ssr's input 11 (the frame's word 19 says whether).
 * u.rtx here: x the strength (gear), y the share of the world's own reflection (gear_reflect), z as fx_ssr's (the sky map),
 * w the surface depth (gear_depth). Each pass has its own number where it needs one (gear_lay): fx_gearr the scene's pixels
 * a texel of its layer in x (1 / gear_res), fx_gearb its radius in texels in x (gear_blur), fx_gear the pixels a texel in z.
 *
 * Two things, added over the gear's colour (the draw itself leaves the game's reflection picture out, gear_view 3):
 *   - a gloss as the rain's on wet clothes (gfx_d3d12_wet_hlsl.h WET_GLOSS_HLSL): the sky's from above, the sun's where it
 *     lights the gear, a rim at a grazing view; the normal bent by the picture's own brightness a pixel each way (the surface
 *     depth, gear_bent: rivets, plates' edges and engraving break the gloss up), only where all four neighbours are gear too,
 *     so a silhouette's step in brightness isn't taken for a slope. At the scene's size, sharp;
 *   - the world itself, soft: fx_gearr into a layer of a share of the scene's size each way (gear_res; half: a quarter of the rays), a ray from the
 *     gear along its mirror direction through the zone's meshes' tree (refl_rt's, bvh_trace), what it meets lit as the game
 *     lights the zone and shaded by a second ray toward the sun, the screen's own picture of that point where the screen shows
 *     it, the sky where it meets nothing; its alpha 1 where there is gear. fx_gearb blurs that across and then down, a Gaussian
 *     of gear_blur texels each way (sigma half of it), colour and alpha alike, so fx_gear (its input 5) divides the one by the other and gear's edge takes nothing
 *     from the empty texels beside it. Polished metal, not a mirror (Josh, 2026-12-10: at the scene's size it was a ray a
 *     pixel and crisper than it needs to be). Tinted by the metal's own colour. */
#pragma once

#define GEAR_HLSL \
    "#ifdef ZL_LATE\n" \
    /* the surface depth: a scene pixel's normal bent by the picture's brightness, as the wet gloss bends it */ \
    "float3 gear_bent(int2 px, float3 N) {\n" \
    "  float ge = min(min(texel(2, px + int2(1, 0)).w, texel(2, px - int2(1, 0)).w), min(texel(2, px + int2(0, 1)).w, texel(2, px - int2(0, 1)).w));\n" \
    "  if (!(u.rtx.w > 0.0 && ge > 0.004)) return N;\n" \
    "  float lr = dot(texel(1, px + int2(1, 0)).rgb, LUMA), ll = dot(texel(1, px - int2(1, 0)).rgb, LUMA);\n" \
    "  float lu = dot(texel(1, px - int2(0, 1)).rgb, LUMA), ld = dot(texel(1, px + int2(0, 1)).rgb, LUMA);\n" \
    "  float m = max(0.25 * (lr + ll + lu + ld), 0.04);\n" \
    "  float3 tx = float3(1.0, 0.0, 0.0) - N * N.x, ty = float3(0.0, 1.0, 0.0) - N * N.y;\n" \
    "  tx *= rsqrt(max(dot(tx, tx), 1e-6)); ty *= rsqrt(max(dot(ty, ty), 1e-6));\n" \
    "  float3 t = (0.8 * u.rtx.w) * (((lr - ll) / m) * tx + ((lu - ld) / m) * ty);\n" \
    "  t /= max(1.0, length(t) / 0.5);\n" \
    "  return normalize(N - t);\n" \
    "}\n" \
    "float3 gear_sky() { return max(u.fogc.rgb * 0.9 + 0.04, float3(0.16, 0.18, 0.22)); }\n" \
    /* the world's reflection, a texel of its layer (u.rtx.x scene pixels across): the mirror ray through the zone's meshes' tree (the frame's word \
     * 16 is 2 with it bound) from the one of its four scene pixels with the most gear, along the model's own smooth normal, \
     * the mean of those of the four that are gear. Not the normal the surface depth bends (gear_bent): that turns with each \
     * pixel's brightness, so each texel's ray went its own way and the reflection was a grain that crawled as the character \
     * breathed (Josh, 2026-12-10); the bends break the gloss up, at the scene's size, and the reflection is the smooth shape's */ \
    "float4 fx_gearr(FO i) : SV_Target {\n" \
    "  int2 hi = int2(size_of(2)) - 1, px = int2(0, 0);\n" \
    "  float3 ns = float3(0.0, 0.0, 0.0);\n" \
    "  float gm = 0.0;\n" \
    "  [unroll] for (int k = 0; k < 4; ++k) {\n" \
    "    int2 q = min(int2((floor(i.pos.xy) + 0.25 + 0.5 * float2(k & 1, k >> 1)) * u.rtx.x), hi);\n" \
    "    float4 gq = texel(2, q);\n" \
    "    if (gq.w < 0.004 || dot(gq.xyz, gq.xyz) < 0.25) continue;\n" \
    "    ns += normalize(gq.xyz);\n" \
    "    if (gq.w > gm) { gm = gq.w; px = q; }\n" \
    "  }\n" \
    "  float z = view_z(texel(0, px).r);\n" \
    "  uint4 rti = g_rtv.Load4(64u);\n" \
    "  if (gm <= 0.0 || z == 0.0 || dot(ns, ns) < 0.01 || rti.x != 2u) return float4(0.0, 0.0, 0.0, 0.0);\n" \
    "  float3 P = view_pos(float2(px) + 0.5, z), V = normalize(-P), Nb = normalize(ns);\n" \
    "  if (dot(Nb, V) < 0.0) Nb = -Nb;\n" \
    "  float3 sky = gear_sky();\n" \
    "  float3 rc = float3(0.0, 0.0, 0.0);\n" \
    "  float4 m0 = asfloat(g_rtv.Load4(0u)), m1 = asfloat(g_rtv.Load4(16u)), m2 = asfloat(g_rtv.Load4(32u)), m3 = asfloat(g_rtv.Load4(48u));\n" \
    "  float3 upn = asfloat(g_rtv.Load3(80u));\n" \
    "  float3 R = reflect(-V, Nb);\n" \
    "  float3 ow = P.x * m0.xyz + P.y * m1.xyz + P.z * m2.xyz + m3.xyz;\n" \
    "  float3 dw = R.x * m0.xyz + R.y * m1.xyz + R.z * m2.xyz;\n" \
    "  uint ht; float2 hb;\n" \
    "  g_rts = float4(0.0, 0.0, 0.0, 0.0);\n" \
    "  float th = bvh_trace(ow, dw, 0.05, 150.0, rti.y, rti.z, false, ht, hb);\n" \
    "  if (th > 0.0) {\n" \
    /* lit as the game lights the zone's own draws (RT_SSR_HLSL has the why of each step) */ \
    "    float3 vc;\n" \
    /* (a level softer than the floors' reflections take: curved plate spreads neighbouring rays far apart) */ \
    "    float3 tc = tri_tex(rti.z, ht, hb, min(3.0 + log2(1.0 + th * 0.05) * 1.5, 6.0), vc).rgb;\n" \
    "    uint tq = rti.y + ht * 36u;\n" \
    "    float3 nw = cross(asfloat(g_bvh.Load3(tq + 12u)), asfloat(g_bvh.Load3(tq + 24u)));\n" \
    "    float3 nn = float3(dot(m0.xyz, nw), dot(m1.xyz, nw), dot(m2.xyz, nw));\n" \
    "    nn *= rsqrt(max(dot(nn, nn), 1e-12));\n" \
    "    if (dot(nn, R) > 0.0) nn = -nn;\n" \
    "    uint aw = g_rtv.Load(92u);\n" \
    "    float3 amb = float3(float(aw & 1023u), float((aw >> 10) & 1023u), float((aw >> 20) & 1023u)) * (1.0 / 511.0);\n" \
    "    float ndl = u.sun.w > 0.0 ? saturate(dot(nn, u.sun.xyz)) : 0.0;\n" \
    "    rc = tc * saturate(vc * (amb + u.suncol.rgb * ndl)) * 2.0;\n" \
    "    if (u.smap.x > 0.0 && u.sunsh.w > 0.0) {\n" \
    "      float nls = dot(nn, u.sunsh.xyz);\n" \
    "      float sm = lerp(1.0 - 0.6 * u.smap2.y, 1.0, smoothstep(-0.3, 0.25, nls));\n" \
    "      if (nls > 0.0) {\n" \
    "        float3 sdw = u.sunsh.x * m0.xyz + u.sunsh.y * m1.xyz + u.sunsh.z * m2.xyz;\n" \
    "        float3 so = ow + dw * th + (nn.x * m0.xyz + nn.y * m1.xyz + nn.z * m2.xyz) * (0.04 + 0.002 * th);\n" \
    "        uint st; float2 stb;\n" \
    "        if (bvh_trace(so, sdw, 0.05, 400.0, rti.y, rti.z, true, st, stb) > 0.0) sm = min(sm, u.smap2.z);\n" \
    "      }\n" \
    "      rc *= max(lerp(1.0, sm, u.smap.x), 0.15);\n" \
    "    }\n" \
    "    rc = lerp(rc, u.fogc.rgb, u.fogc.a > 0.0 ? min(1.0 - exp(-u.fogc.a * max(th - u.suncol.w, 0.0)), u.fogp.y) : 0.0);\n" \
    /* the screen's own picture of the point, where the screen shows it: it has the shadows, the lamps and the grade */ \
    "    float3 hq = to_px(P + R * th);\n" \
    "    if (hq.z > 0.1 && in_view(hq.xy)) {\n" \
    "      float tol = 0.02 * hq.z + 0.15;\n" \
    "      float dm = 1.0 - smoothstep(tol, 2.0 * tol, abs(dist_at(hq.xy) - hq.z));\n" \
    "      float2 se = (hq.xy - u.vp.xy) / u.vp.zw;\n" \
    "      float sfd = smoothstep(0.0, 0.2, min(se.x, 1.0 - se.x)) * smoothstep(0.0, 0.2, min(se.y, 1.0 - se.y));\n" \
    /* (four taps around the point: one alone took the screen's detail, a cobble or the gap beside it, from texel to texel) */ \
    "      float2 hu = hq.xy / u.size.xy, hd = 3.0 / u.size.xy;\n" \
    "      float3 sp = 0.25 * (tap(1, hu + hd).rgb + tap(1, hu - hd).rgb + tap(1, hu + float2(hd.x, -hd.y)).rgb + tap(1, hu + float2(-hd.x, hd.y)).rgb);\n" \
    "      rc = lerp(rc, sp, dm * sfd);\n" \
    "    }\n" \
    "  } else {\n" \
    /* nothing met: the sky (as fx_ssr's: its one colour, the sky map in the ray's direction), dark below the horizon */ \
    "    float el = dot(R, upn);\n" \
    "    rc = sky;\n" \
    "    if (rti.w == 1u) {\n" \
    "      bool smap = u.rtx.z > 0.5;\n" \
    "      float3 sk = texel(4, int2(smap ? " SKYMAP_WS " : 0, 0)).rgb;\n" \
    "      rc = lerp(sk, dot(sk, LUMA) * float3(0.75, 0.85, 1.1), 0.5 * saturate(el)) * lerp(1.0, 0.85, saturate(el));\n" \
    "      if (smap) {\n" \
    "        float3 dn = normalize(dw);\n" \
    "        float sa = asin(saturate(-dn.y)), saz = atan2(dn.z, dn.x);\n" \
    "        float2 st2 = float2(clamp((saz + 3.1415927) * (" SKYMAP_WS ".0 / 6.2831853), 0.5, " SKYMAP_WS ".0 - 0.5), clamp((1.0 - sa / 1.5707963) * " SKYMAP_HS ".0, 0.5, " SKYMAP_HS ".0 - 0.5));\n" \
    "        float4 sm2 = tap(4, st2 / size_of(4));\n" \
    "        rc = lerp(rc, sm2.rgb, saturate(sm2.a));\n" \
    "      }\n" \
    "    }\n" \
    "    rc *= 0.2 + 0.8 * smoothstep(-0.4, 0.05, el);\n" \
    "  }\n" \
    "  return float4(rc, 1.0);\n" \
    "}\n" \
    /* that layer blurred one way (fdir: across, then down), u.rtx.x texels each side, 12 at most; the alpha with the colour \
     * (fx_gear divides) */ \
    "float4 fx_gearb(FO i) : SV_Target {\n" \
    "  int2 p = int2(i.pos.xy), dir = fdir(), hi = int2(size_of(0)) - 1;\n" \
    "  float rr = max(u.rtx.x, 1.0), inv = -2.0 / (rr * rr);\n" \
    "  int nr = int(min(ceil(rr), 12.0));\n" \
    "  float4 s = float4(0.0, 0.0, 0.0, 0.0);\n" \
    "  float w = 0.0;\n" \
    "  [loop] for (int n = -nr; n <= nr; ++n) {\n" \
    "    float wn = exp(inv * float(n * n));\n" \
    "    s += texel(0, clamp(p + dir * n, int2(0, 0), hi)) * wn;\n" \
    "    w += wn;\n" \
    "  }\n" \
    "  return s / w;\n" \
    "}\n" \
    "float4 fx_gear(FO i) : SV_Target {\n" \
    "  int2 px = int2(i.pos.xy);\n" \
    "  float4 g = texel(2, px);\n" \
    "  float z = view_z(texel(0, px).r);\n" \
    "  if (g.w < 0.004 || z == 0.0 || dot(g.xyz, g.xyz) < 0.25) discard;\n" \
    "  float3 P = view_pos(i.pos.xy, z), V = normalize(-P), N = normalize(g.xyz);\n" \
    "  float dist = z * u.hand.x;\n" \
    "  if (dot(N, V) < 0.0) N = -N;\n" \
    "  float3 c = texel(1, px).rgb;\n" \
    "  float3 Nb = gear_bent(px, N);\n" \
    /* the gloss: the sky's from above, the sun's where it lights the gear (its shadows as the composite has them), a rim */ \
    "  float3 sky = gear_sky();\n" \
    "  float nv = saturate(dot(Nb, V));\n" \
    "  float3 o = sky * (pow(saturate(dot(Nb, normalize(u.up.xyz + V))), 60.0) * 0.6 + pow(1.0 - nv, 4.0) * 0.15);\n" \
    "  if (u.sun.w > 0.0 && u.sunsh.w > 0.0) {\n" \
    "    float vs = 1.0;\n" \
    "    if (u.ao.y > 0.0 || u.shadow.x > 0.0 || u.smap.x > 0.0) {\n" \
    "      float3 os = ao_at(3, i.uv, dist); vs = lerp(1.0, os.y, u.smap.x) * lerp(1.0, os.z, u.shadow.x);\n" \
    "    }\n" \
    "    float ss = pow(saturate(dot(Nb, normalize(u.sunsh.xyz + V))), 120.0) * saturate(dot(Nb, u.sunsh.xyz) * 4.0);\n" \
    "    o += u.suncol.rgb / max(max(u.suncol.r, u.suncol.g), max(u.suncol.b, 0.1)) * (ss * vs * u.sunsh.w * 1.5);\n" \
    "  }\n" \
    "  o = o / (1.0 + o);\n" \
    /* the world: its layer, blurred (input 5, u.rtx.z scene pixels a texel; u.rtx.y is 0 without it), its colour over its alpha */ \
    "  float3 rc = float3(0.0, 0.0, 0.0);\n" \
    "  float rw = 0.0;\n" \
    "  if (u.rtx.y > 0.0) {\n" \
    "    float4 wr = tap(5, i.pos.xy / (max(u.rtx.z, 1.0) * size_of(5)));\n" \
    "    if (wr.a > 0.02) { rc = wr.rgb / wr.a; rw = u.rtx.y; }\n" \
    "  }\n" \
    /* laid on by the game's strength there, tinted by the metal's own colour, more at a grazing view */ \
    "  float mx = max(c.r, max(c.g, c.b));\n" \
    "  float3 tint = lerp(float3(1.0, 1.0, 1.0), mx > 0.03 ? c / mx : float3(1.0, 1.0, 1.0), 0.6);\n" \
    "  float fres = lerp(0.3, 1.0, pow(1.0 - nv, 5.0));\n" \
    "  return float4((o + rc * (rw * fres)) * tint * (saturate(g.w * 1.5) * u.rtx.x), 0.0);\n" \
    "}\n" \
    "#else\n" \
    "float4 fx_gear(FO i) : SV_Target { return float4(0.0, 0.0, 0.0, 0.0); }\n" \
    "float4 fx_gearr(FO i) : SV_Target { return float4(0.0, 0.0, 0.0, 0.0); }\n" \
    "float4 fx_gearb(FO i) : SV_Target { return float4(0.0, 0.0, 0.0, 0.0); }\n" \
    "#endif\n"
