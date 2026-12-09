/* gfx_d3d12_lamp_hlsl.h: the light VanaCore's point lights give (gfx_d3d12_lights.h; gfx_d3d12.c lamp_layer), their part of the
 * effects' HLSL (FX_HLSL_3: after RT_TRACE_HLSL, whose walk their shadows are traced by), Direct3D 12's.
 *
 * fx_lamp: the light on each texel of a layer half the scene's size each way (rgb; a the surface's distance, 0 the sky), from every
 * point light (u.lpos, u.lcolr, u.lsha) the same way, whatever made it: its colour times its intensity (times the colour fx_els keeps
 * for it, input 8, when it is its effect's), falling off to nothing at its reach, as much as the surface faces it, less its shadows'
 * share of it. A light's shadows take off its own light and only that, as strong as its shadow strength: where a fireplace's
 * chimney stands between the fire and a wall, the wall loses the fire's light and keeps the lantern's. Its shadows are:
 * - the characters' (sl_maps, each drawn from the light into a map: gfx_d3d12_lamp_maps.h; sl_chars, a capsule, only with no map
 *   at all, u.llc3.w 0), fading out between 3/5 of the light's characters' reach (u.lsha.z) and all of it, so a fire's shadow of
 *   the player doesn't stretch over the room;
 * - the world's, for a light that casts them (u.lsha.w, PL_CASTERS of them, eased in and out): a ray from the surface to the light
 *   through the tree of the zone's meshes (gfx_d3d12_rt.h), any hit ending it, so a shadow has the true shape of what casts it, off
 *   the screen too, and is the same from any camera. With no tree (a zone not read yet) the depth is marched instead.
 * The light is a disc (u.lsha.x its radius), the ray to one of 16 points on it by the texel's place in a 4 x 4 block; fx_lampb
 * averages whole blocks, so each texel has all 16: a penumbra that widens with the distance from what casts it, with no grain.
 * The grass casts nothing and is no surface of its own: VanaCore's is left out (input 9 is the depth before it) and takes the
 * ground's light, the game's is passed by (g_nocut). Each blade in the wind took a shadow and threw one (Crawlers' Nest, 2026-12-01).
 *
 * fx_lampb: a 4 x 4 block's average along the surface, twice (fdir: -2..1, then -1..2, which centres it); with sharp shadows (no
 * disc) only over what is within a tenth of a unit, so a grate's bars stay bars. */
#pragma once

#define FX_LAMP_HLSL \
    "#ifdef ZL_LATE\n" \
    /* a layer texel's scene pixel */ \
    "float2 ll_px(float2 p) { return u.vp.xy + floor((floor(p) + 0.5) * u.vp.zw / u.llc3.yz) + 0.5; }\n" \
    /* sl_chars: how much of a light gets past the characters (u.lchar), from the pixel P along dv to the light. Each is an \
     * upright capsule on its feet, 5.2 radii tall; the way's nearest approach to its middle line says how far inside the \
     * body's width it passes, its edge as wide as a light of disc `rd` makes it. Not one the light itself is at (the \
     * caster of a spell) */ \
    "float sl_chars(float3 P, float3 dv, uint done, float rd) {\n" \
    "  float vis = 1.0, a = dot(dv, dv);\n" \
    "  [loop] for (uint c = 0; c < 16; ++c) {\n" \
    "    float4 C = u.lchar[c];\n" \
    "    if (C.w <= 0.0 || (done & (1u << c)) != 0u) continue;\n" \
    "    float3 d2 = u.up.xyz * (C.w * 3.2), r = P - (C.xyz + u.up.xyz * C.w), le = r + dv;\n" \
    "    float e = dot(d2, d2);\n" \
    "    if (length(le - d2 * saturate(dot(le, d2) / e)) < C.w + 1.0) continue;\n" \
    "    float f = dot(d2, r), g = dot(dv, r), b = dot(dv, d2), den = a * e - b * b;\n" \
    "    float sn = den > 1e-6 ? saturate((b * f - g * e) / den) : 0.0;\n" \
    "    float tn = saturate((b * sn + f) / e);\n" \
    "    sn = saturate((b * tn - g) / max(a, 1e-6));\n" \
    "    float dist = length(r + dv * sn - d2 * tn), pen = min(0.1 * C.w + rd * sn / max(1.0 - sn, 0.15), 2.5 * C.w);\n" \
    "    vis *= smoothstep(C.w - pen, C.w + pen, dist);\n" \
    "  }\n" \
    "  return vis;\n" \
    "}\n" \
    /* sl_maps: how much of light k (at L) gets past the characters the map has a square for with it (input 11; done: which, a bit \
     * each): the pixel v from the light, j to one point of the light's disc. The way to that point is taken where it passes the body, \
     * so the shadow is sharp at the feet and softer away from them; the square's axes and planes as lamp_tile_matrix has them (no \
     * wider than LAMP_KMIN 0.35, its near plane no nearer than LAMP_NEAR 0.05); its place and size as lamp_tile_rect has them (the \
     * first LAMP_BIG 8 of 512, the next 32 of 256), its strength the code's fraction (0.25 none, 0.75 whole). cr: how far a shadow \
     * reaches past its character (0: all the way), whole to 3/5 of it. It was how far the ground was from the light, and a lamp \
     * hung 4.8 over a Mog House floor or a fireplace across the room put a character's shadow there only where it fell near \
     * enough: it came and went as the player walked (Josh, 2026-12-09) */ \
    "float sl_maps(uint k, float3 L, float3 v, float3 j, float cr, out uint done) {\n" \
    "  float vis = 1.0;\n" \
    "  done = 0u;\n" \
    "  [loop] for (uint s = 0; s < 40; ++s) {\n" \
    "    float cv = u.lsm[s >> 2][s & 3];\n" \
    "    if (!(cv > 0.5)) break;\n" \
    "    uint code = uint(cv);\n" \
    "    if (((code - 1u) >> 4) != k) continue;\n" \
    "    uint c = (code - 1u) & 15u;\n" \
    "    done |= 1u << c;\n" \
    "    float4 C = u.lchar[c];\n" \
    "    float3 a = C.xyz + u.up.xyz * (C.w * 2.6) - L;\n" \
    "    float d = length(a), R = C.w * 4.2;\n" \
    "    a /= d;\n" \
    "    float w = dot(v, a), n = max(d - R, 0.05), f = d + R;\n" \
    "    if (w <= n) continue;\n" \
    "    float3 up = u.up.xyz, x = v + (j - v) * saturate((w - d) / w);\n" \
    "    float3 r = normalize(cross(abs(dot(a, up)) > 0.9 ? up.yzx : up, a));\n" \
    "    float kk = max(sqrt(max(d * d - R * R, 0.0)) / R, 0.35);\n" \
    "    float2 q = float2(dot(x, r), dot(x, cross(a, r))) * kk / max(dot(x, a), 1e-3);\n" \
    "    if (any(abs(q) >= 0.995)) continue;\n" \
    "    float z = min(f / (f - n) * (1.0 - n / w), 0.99999), str = saturate((cv - float(code) - 0.25) * 2.0);\n" \
    "    if (cr > 0.0) str *= saturate((cr - (w - d)) / (0.4 * cr));\n" \
    "    bool big = s < 8u;\n" \
    "    int sz = big ? 512 : 256;\n" \
    "    int2 o = big ? int2(s & 3u, s >> 2) * 512 : int2(((s - 8u) & 7u) * 256, 1024 + ((s - 8u) >> 3) * 256);\n" \
    "    float2 at = (q * float2(0.5, -0.5) + 0.5) * float(sz) - 0.5, fr = frac(at);\n" \
    "    int2 b = int2(floor(at));\n" \
    "    float4 g;\n" \
    "    [unroll] for (int t = 0; t < 4; ++t)\n" \
    "      g[t] = texel(11, clamp(b + int2(t & 1, t >> 1), int2(0, 0), int2(sz - 1, sz - 1)) + o).r >= z ? 1.0 : 0.0;\n" \
    "    vis *= lerp(1.0, lerp(lerp(g.x, g.y, fr.x), lerp(g.z, g.w, fr.x), fr.y), str);\n" \
    "  }\n" \
    "  return vis;\n" \
    "}\n" \
    /* the world between a surface and a light by the scene's depth, with no tree to trace: 24 even steps */ \
    "float sl_march(float3 P, float3 dv, float R) {\n" \
    "  float3 leg = dv * (1.0 / 25.0);\n" \
    "  float occ = 0.0;\n" \
    "  [loop] for (int s = 1; s <= 24; ++s) {\n" \
    "    float3 at = sl_px(P + leg * float(s));\n" \
    "    if (any(at.xy < u.vp.xy + 1.0) || any(at.xy >= u.vp.xy + u.vp.zw - 1.0)) continue;\n" \
    "    if (u.llc2.z > 0.0 && texel(10, int2(at.xy)).r > 0.5) continue;\n" \
    "    float zs = view_z(texel(9, int2(at.xy)).r);\n" \
    "    if (zs == 0.0) continue;\n" \
    "    float thick = at.z - zs * u.hand.x, bias = 0.1 + 0.012 * at.z;\n" \
    "    occ = max(occ, saturate((thick - bias) / (2.0 * bias)) * saturate((0.5 * R - thick) / (0.1 * R)));\n" \
    "  }\n" \
    "  return 1.0 - occ;\n" \
    "}\n" \
    /* ... by the tree: 0 when the way from ow to tw (the world's) is blocked short of `stop` from its end (the lamp's own holder \
     * isn't in its way). A thing that moves (a door, bit 17) is passed by: the tree has it where it was made */ \
    "float sl_trace(float3 ow, float3 tw, float stop, float t0, uint4 rti) {\n" \
    "  float3 d = tw - ow;\n" \
    "  float len = length(d), tmax = len - stop;\n" \
    "  d /= max(len, 1e-4);\n" \
    "  [loop] for (int n = 0; n < 3; ++n) {\n" \
    "    if (!(tmax > t0 + 0.02)) return 1.0;\n" \
    "    uint ht; float2 hb;\n" \
    "    float t = bvh_trace(ow, d, t0, tmax, rti.y, rti.z, true, ht, hb);\n" \
    "    if (!(t > 0.0)) return 1.0;\n" \
    "    if (rti.z == 0u || (g_bvh.Load(rti.z + ht * 40u + 36u) & 0x20000u) == 0u) return 0.0;\n" \
    "    t0 = t + 0.02;\n" \
    "  }\n" \
    "  return 0.0;\n" \
    "}\n" \
    /* pl_lit: point light k on the pixel (P, its normals N and Nl; eased: it's in its own shade by the smooth normal): what it gives \
     * with nothing in its way (c), where it is (L), how far (dd), and how much it is in its own shade (term); how strong a light of c \
     * that is (the result; 0 none) */ \
    "float pl_lit(uint k, float3 P, float4 N, float3 Nl, bool eased, out float3 c, out float3 L, out float term, out float dd) {\n" \
    "  float4 at = u.lpos[k];\n" \
    "  c = float3(0.0, 0.0, 0.0); L = at.xyz; term = 1.0; dd = 0.0;\n" \
    "  if (!(at.w > 0.0)) return 0.0;\n" \
    "  float3 dv = L - P;\n" \
    "  dd = length(dv);\n" \
    "  if (!(dd < at.w)) return 0.0;\n" \
    "  float t = dd / at.w, t2 = t * t, win = saturate(1.0 - t2 * t2), nl = 1.0;\n" \
    "  if (N.w > 0.0) nl = dot(Nl, dv / max(dd, 1e-4));\n" \
    /* (how much the surface faces the light: next to none of it on what is turned away, eased over a little past side-on so a \
      * polygon's edge isn't a line. It was 0.35 at the least, and in a Mog House a character's side away from the lamp stood lit \
      * as its front, the room's walls as flat: Josh, 2026-12-09) */ \
    "  float face = N.w > 0.0 ? lerp(0.04, 1.0, smoothstep(-0.2, 0.6, nl)) : 1.0;\n" \
    "  float4 lc = u.lcolr[k];\n" \
    "  c = lc.w > 0.0 ? lc.rgb * texel(8, int2(min(k, 51u), 0)).rgb : lc.rgb;\n" \
    "  c *= face * win * win / (1.0 + 16.0 * t2);\n" \
    /* (too faint to see: nothing) */ \
    "  float m = max(c.r, max(c.g, c.b));\n" \
    "  if (!(m > 0.006)) { c = float3(0.0, 0.0, 0.0); return 0.0; }\n" \
    "  float e = smoothstep(0.006, 0.015, m);\n" \
    "  c *= e;\n" \
    /* (turned from the light, by the smooth normal: in its own shade, eased in, and no ray - the polygons' own turning away from \
      * it was a hard edge on each. Not what has none, the grass: a blade faces anywhere, and it went black) */ \
    "  if (eased) term = smoothstep(-0.15, 0.3, nl);\n" \
    "  return m * e;\n" \
    "}\n" \
    /* the surface's normal from the depth, over a wider reach where the next pixels' disagree with it: two layers lying almost flat on \
     * each other (a quilt on a bed) fight for the depth pixel by pixel, which turns a one-pixel normal about from pixel to pixel and, \
     * with it, the light on it (the quilt on the Lower Jeuno inn's bed flickered, Josh, 2026-12-09). Over three pixels the same \
     * step of depth leans a third as far; a real crease, where the two disagree for a pixel or two, takes the wider one as well */ \
    "float4 lamp_normal(float2 px, float3 P) {\n" \
    "  float4 N = normal_depth(9, px, P);\n" \
    "  if (!(N.w > 0.0)) return N;\n" \
    "  float3 r = pos_at(9, px + float2(3, 0)) - P, l = P - pos_at(9, px - float2(3, 0));\n" \
    "  float3 dn = pos_at(9, px + float2(0, 3)) - P, up = P - pos_at(9, px - float2(0, 3));\n" \
    "  float3 dx = abs(r.z) < abs(l.z) ? r : l, dy = abs(dn.z) < abs(up.z) ? dn : up;\n" \
    "  float3 W = cross(dx, dy);\n" \
    "  float nn = dot(W, W);\n" \
    "  if (!(nn > 1e-20)) return N;\n" \
    "  W *= rsqrt(nn);\n" \
    "  W = dot(W, P) > 0.0 ? -W : W;\n" \
    "  return dot(W, N.xyz) < 0.95 && dot(W, N.xyz) > 0.5 ? float4(W, 1.0) : N;\n" \
    "}\n" \
    "float4 fx_lamp(FO i) : SV_Target {\n" \
    "  float2 px = ll_px(i.pos.xy);\n" \
    "  float z = view_z(texel(9, int2(px)).r);\n" \
    "  if (z == 0.0) return float4(0.0, 0.0, 0.0, 0.0);\n" \
    "  float dist = z * u.hand.x;\n" \
    "  float3 P = view_pos(px, z), sum = float3(0.0, 0.0, 0.0);\n" \
    "  float4 N = lamp_normal(px, P);\n" \
    "  bool chr = u.llc2.z > 0.0 && texel(10, int2(px)).r > 0.5;\n" \
    /* which way the surface faces for the light: a normal map's normal, else the model's own smooth one, where either leans no \
     * more than its polygon could; the depth's is one per polygon, and lit by it Crawlers' Nest's rocks were flat faces with \
     * hard edges (2026-12-01). lift: how far the smooth surface lies over the polygon (zn_draw) */ \
    "  float3 Nl = N.xyz;\n" \
    "  float lift = 0.0;\n" \
    "  bool smoothed = false;\n" \
    "  if (N.w > 0.0) {\n" \
    "    float4 Ns = normal_det(u.clar.w, px, P);\n" \
    "    if (Ns.w <= 0.0) {\n" \
    "      Ns = smooth_at(px, P);\n" \
    "      if (Ns.w > 0.0) lift = max(LIFT_AT(px).x, 0.0);\n" \
    "    }\n" \
    "    smoothed = Ns.w > 0.0;\n" \
    "    if (smoothed) Nl = normalize(lerp(N.xyz, Ns.xyz, smoothstep(0.0, 0.3, dot(Ns.xyz, N.xyz))));\n" \
    "  }\n" \
    "  float3 m0 = asfloat(g_rtv.Load3(0u)), m1 = asfloat(g_rtv.Load3(16u)), m2 = asfloat(g_rtv.Load3(32u)), m3 = asfloat(g_rtv.Load3(48u));\n" \
    "  uint4 rti = g_rtv.Load4(64u);\n" \
    "  g_nocut = true;\n" \
    "  int2 b4 = int2(i.pos.xy) & 3;\n" \
    "  float by = float(BAYER[b4.y * 4 + b4.x]), br = sqrt((by + 0.5) / 16.0);\n" \
    "  bool people = u.llc2.z > 0.0 && !chr, eased = smoothed && !chr;\n" \
    "  float3 c, L;\n" \
    "  float term, dd;\n" \
    /* every light the same way: its light, less its own shadows' share of it */ \
    "  [loop] for (uint k = 0; k < 76; ++k) {\n" \
    "    if (!(pl_lit(k, P, N, Nl, eased, c, L, term, dd) > 0.0)) continue;\n" \
    "    float4 sk = u.lsha[k];\n" \
    "    float sh = saturate(sk.y), vis = sh > 0.0 ? term : 1.0;\n" \
    "    if (sh > 0.0 && vis > 0.0) {\n" \
    "      float3 dv = L - P, dir = dv / max(dd, 1e-4);\n" \
    /* (the point of the light's disc this texel's rays go to) */ \
    "      float3 ax = normalize(abs(dir.y) < 0.9 ? cross(dir, float3(0.0, 1.0, 0.0)) : cross(dir, float3(1.0, 0.0, 0.0)));\n" \
    "      float th = by * 2.3999632 + float(k) * 0.7;\n" \
    "      float3 jd = (ax * cos(th) + cross(dir, ax) * sin(th)) * (sk.x * br);\n" \
    "      if (people) {\n" \
    "        uint done;\n" \
    "        float cv = sl_maps(k, L, -dv, jd, sk.z, done);\n" \
    "        if (u.llc3.w <= 0.0) cv *= lerp(1.0, sl_chars(P, dv, done, sk.x), sk.z > 0.0 ? saturate((sk.z - dd) / (0.4 * sk.z)) : 1.0);\n" \
    "        vis *= cv;\n" \
    "      }\n" \
    "      if (sk.w > 0.0 && vis > 0.0) {\n" \
    "        float wv = 1.0;\n" \
    "        if (rti.x != 0u) {\n" \
    "          float3 Nn = N.w > 0.0 ? N.xyz : dir;\n" \
    /* a point of the disc facing the surface, not under the surface's own plane (a torch on its wall: half its disc is in the \
      * wall, and the wall round it was half dark). The ray starts from the smooth surface over the polygon; where the polygon \
      * itself is edge-on to the light or turned from it and the smooth surface isn't, it also passes by what is within a unit: \
      * the next polygons of the same curve */ \
    "          float3 T = L + jd, O = P + Nn * (0.06 + 0.004 * dist) + Nl * lift;\n" \
    "          float ng = dot(dir, Nn), nl = dot(dir, Nl);\n" \
    "          float t0 = 0.02 + (1.0 + 2.0 * lift) * (1.0 - smoothstep(0.0, 0.35, ng)) * smoothstep(0.02, 0.25, nl - ng);\n" \
    "          if (ng > 0.0) T += Nn * max(0.1 - dot(T - O, Nn), 0.0);\n" \
    "          wv = sl_trace(O.x * m0 + O.y * m1 + O.z * m2 + m3, T.x * m0 + T.y * m1 + T.z * m2 + m3, 0.6, t0, rti);\n" \
    "        } else wv = sl_march(P, dv, u.lpos[k].w);\n" \
    "        vis *= lerp(1.0, wv, saturate(sk.w));\n" \
    "      }\n" \
    "    }\n" \
    "    sum += c * (1.0 - sh * (1.0 - vis));\n" \
    "  }\n" \
    "  return float4(sum, dist);\n" \
    "}\n" \
    "float4 fx_lampb(FO i) : SV_Target {\n" \
    "  int2 p = int2(i.pos.xy);\n" \
    "  float4 c = texel(0, p);\n" \
    "  if (!(c.a > 0.0)) return c;\n" \
    "  float wr = u.llc3.x <= 0.0 ? 0.1 : 1e5;\n" \
    "  float2 px = ll_px(i.pos.xy);\n" \
    "  float3 P = view_pos(px, c.a * u.hand.x);\n" \
    "  float4 N = normal_depth(9, px, P);\n" \
    "  int2 lo = int2(-2, -2) + fdir().x;\n" \
    "  float tol = 0.04 + 0.006 * c.a, ws = 1e-4;\n" \
    "  float3 sum = c.rgb * ws;\n" \
    "  [loop] for (int n = 0; n < 16; ++n) {\n" \
    "    int2 q = p + lo + int2(n & 3, n >> 2);\n" \
    "    if (any(q < 0) || any(q >= int2(u.llc3.yz))) continue;\n" \
    "    float4 s = texel(0, q);\n" \
    "    if (!(s.a > 0.0)) continue;\n" \
    "    float3 D = view_pos(ll_px(float2(q) + 0.5), s.a * u.hand.x) - P;\n" \
    "    float w = saturate(2.0 - (N.w > 0.0 ? abs(dot(N.xyz, D)) : abs(D.z)) / tol) * saturate(2.0 - abs(D.z) / (0.5 + 0.1 * c.a)) * saturate(2.0 - length(D) / wr);\n" \
    "    sum += s.rgb * w, ws += w;\n" \
    "  }\n" \
    "  return float4(sum / ws, c.a);\n" \
    "}\n" \
    "#endif\n"
