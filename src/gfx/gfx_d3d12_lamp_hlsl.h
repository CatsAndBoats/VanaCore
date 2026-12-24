/* gfx_d3d12_lamp_hlsl.h: the light VanaCore's point lights give (gfx_d3d12_lights.h; gfx_d3d12.c lamp_layer), their part of the
 * effects' HLSL (FX_HLSL_3: after RT_TRACE_HLSL, whose walk their shadows are traced by), Direct3D 12's.
 *
 * fx_lamp: the light on each texel of a layer half the scene's size each way (rgb; a the surface's distance, 0 the sky, under 0
 * where it was laid between coarser texels or no light reaches it: fx_lampb has nothing to soften there), from every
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
 * The grass casts nothing: VanaCore's is left out of the world the light's normals, rays and march read (input 9 is the depth
 * before it), the game's is passed by (g_nocut). Each blade in the wind took a shadow and threw one (Crawlers' Nest, 2026-12-01).
 * A texel VanaCore's grass covers (input 1, the depth with it, differs: lamp_grass) is lit where the blade is: taking what was
 * behind it, a lamp-lit wall showed through the tall blades in front of it (2026-12-16). A tuft faces as the ground it stands in
 * does (tuft_up), as it does for the sun's shadows (fx_ao): facing every way it stayed bright out where a lamp's light only grazes
 * the ground, and stood out of it.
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
    /* sl_cand: the map's squares a pixel can be shadowed in, a bit each (x the first 32): those whose light reaches it, whose \
     * character is between it and that light and within the light's characters' reach of it, and whose square can hold it - by how far \
     * the pixel's way to the light passes the character's middle, at the least (the way to any point of the light's disc, lsha.x), \
     * against the square's half-width at its corner. Found once a pixel; every light on the pixel went through all 40 squares for its \
     * own, and with a crowd under Lower Jeuno's lamps that was a third of the layer's time (5 of 15 ms, Josh 2026-12-10) */ \
    "uint2 sl_cand(float3 P) {\n" \
    "  uint2 cand = uint2(0u, 0u);\n" \
    "  [loop] for (uint s = 0; s < 40; ++s) {\n" \
    "    float cv = u.lsm[s >> 2][s & 3];\n" \
    "    if (!(cv > 0.5)) break;\n" \
    "    uint code = uint(cv) - 1u, k = code >> 4;\n" \
    "    float4 Lk = u.lpos[k];\n" \
    "    float3 v = P - Lk.xyz;\n" \
    "    float vv = dot(v, v);\n" \
    "    if (!(vv < Lk.w * Lk.w)) continue;\n" \
    "    float4 C = u.lchar[code & 15u];\n" \
    "    float3 a = C.xyz + u.up.xyz * (C.w * 2.6) - Lk.xyz;\n" \
    "    float d = length(a), R = C.w * 4.2, w = dot(v, a) / d;\n" \
    "    float4 sk = u.lsha[k];\n" \
    "    if (w <= max(d - R, 0.05) || (sk.z > 0.0 && w - d >= sk.z)) continue;\n" \
    "    float kk = max(sqrt(max(d * d - R * R, 0.0)) / R, 0.35), sp = saturate((w - d) / w);\n" \
    "    float off = sqrt(max(vv - w * w, 0.0)) * (1.0 - sp) - sk.x * sp;\n" \
    "    if (off * kk >= 1.41 * (w * (1.0 - sp) + sk.x * sp)) continue;\n" \
    "    if (s < 32u) cand.x |= 1u << s; else cand.y |= 1u << (s - 32u);\n" \
    "  }\n" \
    "  return cand;\n" \
    "}\n" \
    /* sl_maps: how much of light k (at L) gets past the characters the map has a square for with it (input 11; done: which, a bit \
     * each): the pixel v from the light, j to one point of the light's disc. The way to that point is taken where it passes the body, \
     * so the shadow is sharp at the feet and softer away from them; the square's axes and planes as lamp_tile_matrix has them (no \
     * wider than LAMP_KMIN 0.35, its near plane no nearer than LAMP_NEAR 0.05); its place and size as lamp_tile_rect has them (the \
     * first LAMP_BIG 8 of 512, the next 32 of 256), its strength the code's fraction (0.25 none, 0.75 whole). cr: how far a shadow \
     * reaches past its character (0: all the way), whole to 3/5 of it. It was how far the ground was from the light, and a lamp \
     * hung 4.8 over a Mog House floor or a fireplace across the room put a character's shadow there only where it fell near \
     * enough: it came and went as the player walked (Josh, 2026-12-09). cand: the squares the pixel can be in (sl_cand) */ \
    "float sl_maps(uint k, float3 L, float3 v, float3 j, float cr, uint2 cand, out uint done) {\n" \
    "  float vis = 1.0;\n" \
    "  done = 0u;\n" \
    "  [loop] for (uint it = 0; it < 40 && any(cand != 0u); ++it) {\n" \
    "    bool hi = cand.x == 0u;\n" \
    "    uint bits = hi ? cand.y : cand.x, s = firstbitlow(bits);\n" \
    "    bits &= bits - 1u;\n" \
    "    if (hi) cand.y = bits; else cand.x = bits;\n" \
    "    if (hi) s += 32u;\n" \
    "    float cv = u.lsm[s >> 2][s & 3];\n" \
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
      * it was a hard edge on each. The grass by its ground's: by its blades', which face anywhere, it went black) */ \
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
    /* lamp_grass: whether VanaCore's grass covers the scene pixel px (input 1, the depth with it, isn't input 9, the depth before \
     * it; the two are the same one with no grass this scene) */ \
    "bool lamp_grass(float2 px) { return texel(1, int2(px)).r != texel(9, int2(px)).r && view_z(texel(1, int2(px)).r) != 0.0; }\n" \
    /* tuft_up: which way the ground a tuft at P stands in faces: the ground's behind it at px (input 9), by its smooth normal, else \
     * the depth's. Straight up where what is behind is the sky, a steep face or ground well beyond the blade */ \
    "float3 tuft_up(float2 px, float3 P) {\n" \
    "  float3 B = pos_at(9, px);\n" \
    "  if (B.z == 0.0) return u.up.xyz;\n" \
    "  float4 G = smooth_at(px, B);\n" \
    "  if (G.w <= 0.0) G = lamp_normal(px, B);\n" \
    "  if (G.w <= 0.0) return u.up.xyz;\n" \
    "  return normalize(lerp(u.up.xyz, G.xyz, smoothstep(0.5, 0.7, dot(G.xyz, u.up.xyz)) * (1.0 - smoothstep(3.0, 8.0, length(B - P)))));\n" \
    "}\n" \
    "float4 fx_lamp(FO i) : SV_Target {\n" \
    "  float2 px = ll_px(i.pos.xy);\n" \
    /* (a blade is lit where it stands, facing as its ground does (tuft_up), and its own shadow-free surface: its rays \
      * and march go through the world without the grass, so no blade shades another) */ \
    "  bool gr = lamp_grass(px);\n" \
    "  float z = view_z(gr ? texel(1, int2(px)).r : texel(9, int2(px)).r);\n" \
    "  if (z == 0.0) return float4(0.0, 0.0, 0.0, 0.0);\n" \
    "  float dist = z * u.hand.x;\n" \
    /* By how far the surface is ([graphics.effects] elight_lamp_sharp; lamp_layer's steps, each half the size of the next each  \
     * way, the last the layer's own): from u.llc2.x on, this step's texel is laid between the four of the step before (input 0)  \
     * round it, by where each was taken (ll_px), where they lie on its own surface (the distance they'd have it at is its own),  \
     * and at the edge of a thing, where they don't, takes the one nearest its own distance; nearer, it is worked out here as it  \
     * always was. A step before the last works out only what the next will read (not under -u.llc2.w - 1: nothing, as the sky). \
     * So the light and its shadows are the screen's own size near the camera and half of it further off (lamp_layer).         \
     * Every texel was worked out, 4 million on a 2560x1600 screen each with its rays: 12 of a 37 ms frame in Lower Jeuno at     \
     * night, 3 with all of it laid between half-size texels (Josh, 2026-12-10). Laying it between only where the four agree,   \
     * on their light or on the share of it their shadows leave, was tried first, for the same picture at every distance: they  \
     * agreed too seldom for it to pay (12.1 ms against 12.0, and 6.3 against 7.0) */                                            \
    "  if (u.llc2.w < 0.0 && dist < -u.llc2.w - 1.0) return float4(0.0, 0.0, 0.0, 0.0);\n" \
    "  if (u.llc2.x > 0.0 && dist >= u.llc2.x) {\n" \
    "    float2 cs = floor((u.llc3.yz + 1.0) * 0.5), r = u.vp.zw / cs, X = px - u.vp.xy, b = floor(X / r - 0.5);\n" \
    "    if (all(b >= 0.0) && all(b + 1.0 < cs)) {\n" \
    "      float2 s0 = floor((b + 0.5) * r) + 0.5, s1 = floor((b + 1.5) * r) + 0.5, f = saturate((X - s0) / max(s1 - s0, 1.0));\n" \
    "      int2 q = int2(b);\n" \
    "      float4 t0 = texel(0, q), t1 = texel(0, q + int2(1, 0)), t2 = texel(0, q + int2(0, 1)), t3 = texel(0, q + int2(1, 1));\n" \
    /* (a texel's own distance is under 0 where it was laid between the step before's) */ \
    "      float4 ca = abs(float4(t0.a, t1.a, t2.a, t3.a));\n" \
    "      if (min(min(ca.x, ca.y), min(ca.z, ca.w)) > 0.0 && abs(lerp(lerp(ca.x, ca.y, f.x), lerp(ca.z, ca.w, f.x), f.y) - dist) < 0.015 + 0.003 * dist)\n" \
    "        return float4(lerp(lerp(t0.rgb, t1.rgb, f.x), lerp(t2.rgb, t3.rgb, f.x), f.y), -dist);\n" /* (under 0: laid between, which fx_lampb passes by) */ \
    "      float4 dz = abs(ca - dist) + step(ca, float4(0.0, 0.0, 0.0, 0.0)) * 1e9;\n" \
    "      float best = min(min(dz.x, dz.y), min(dz.z, dz.w));\n" \
    "      if (best < 0.05 + 0.02 * dist) return float4(best == dz.x ? t0.rgb : best == dz.y ? t1.rgb : best == dz.z ? t2.rgb : t3.rgb, dist);\n" \
    "    }\n" \
    "  }\n" \
    "  float3 P = view_pos(px, z), sum = float3(0.0, 0.0, 0.0);\n" \
    /* The lights whose reach the texel is in, a bit each, found before anything else is worked out for it. Where there is \
     * none - the ground between two lamps, most of an open zone's screen at night - the texel is done here: no normal read, \
     * none of the 76 walked for their light, and its distance under 0, which fx_lampb passes by as it does a texel laid   \
     * between. Else only those are walked, in their order. South Gustaberg at Bastok's gate at night, 2560x1600 and 48     \
     * lamps: the layer's 7.4 ms came to 7.0 (2026-12-11) */                                                               \
    "  uint r0 = 0u, r1 = 0u, r2 = 0u;\n" \
    "  [loop] for (uint j = 0; j < 76; ++j) {\n" \
    "    float4 at = u.lpos[j];\n" \
    "    float3 dj = at.xyz - P;\n" \
    "    if (at.w > 0.0 && dot(dj, dj) < at.w * at.w) {\n" \
    "      uint bit = 1u << (j & 31u);\n" \
    "      if (j < 32u) r0 |= bit; else if (j < 64u) r1 |= bit; else r2 |= bit;\n" \
    "    }\n" \
    "  }\n" \
    "  if ((r0 | r1 | r2) == 0u) return float4(0.0, 0.0, 0.0, -dist);\n" \
    "  float4 N = gr ? float4(0.0, 0.0, 0.0, 0.0) : lamp_normal(px, P);\n" \
    "  bool chr = !gr && u.llc2.z > 0.0 && texel(10, int2(px)).r > 0.5;\n" \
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
    /* (a tuft's facing is its ground's, for the light alone: its rays start from the blade itself, N. VanaCore's water, drawn \
     * over the depth as the grass is, is lit from every side as before) */ \
    "  float4 Nf = N;\n" \
    "  bool tuft = gr && tuft_at(1, 9, 2, int2(px));\n" \
    "  if (tuft) Nl = tuft_up(px, P), Nf = float4(Nl, 1.0);\n" \
    "  float3 m0 = asfloat(g_rtv.Load3(0u)), m1 = asfloat(g_rtv.Load3(16u)), m2 = asfloat(g_rtv.Load3(32u)), m3 = asfloat(g_rtv.Load3(48u));\n" \
    "  uint4 rti = g_rtv.Load4(64u);\n" \
    "  g_nocut = true;\n" \
    "  int2 b4 = int2(i.pos.xy) & 3;\n" \
    "  float by = float(BAYER[b4.y * 4 + b4.x]), br = sqrt((by + 0.5) / 16.0);\n" \
    "  bool people = u.llc2.z > 0.0 && !chr, eased = tuft || (smoothed && !chr);\n" \
    "  float3 c, L;\n" \
    "  float term, dd;\n" \
    "  uint2 cand = uint2(0u, 0u);\n" \
    "  if (people) cand = sl_cand(P);\n" \
    /* every light the same way: its light, less its own shadows' share of it */ \
    "  [loop] for (uint g = 0; g < 3; ++g) {\n" \
    "  uint bits = g == 0u ? r0 : g == 1u ? r1 : r2;\n" \
    "  [loop] for (uint it = 0; it < 32 && bits != 0u; ++it) {\n" \
    "    uint k = g * 32u + firstbitlow(bits);\n" \
    "    bits &= bits - 1u;\n" \
    "    float lm = pl_lit(k, P, Nf, Nl, eased, c, L, term, dd);\n" \
    "    if (!(lm > 0.0)) continue;\n" \
    "    float4 sk = u.lsha[k];\n" \
    "    float sh = saturate(sk.y), vis = sh > 0.0 ? term : 1.0;\n" \
    "    if (sh > 0.0 && vis > 0.0) {\n" \
    "      float3 dv = L - P, dir = dv / max(dd, 1e-4);\n" \
    /* (the point of the light's disc this texel's rays go to) */ \
    "      float3 ax = normalize(abs(dir.y) < 0.9 ? cross(dir, float3(0.0, 1.0, 0.0)) : cross(dir, float3(1.0, 0.0, 0.0)));\n" \
    "      float th = by * 2.3999632 + float(k) * 0.7;\n" \
    "      float3 jd = (ax * cos(th) + cross(dir, ax) * sin(th)) * (sk.x * br);\n" \
    "      if (people) {\n" \
    "        uint done = 0u;\n" \
    "        float cv = any(cand != 0u) ? sl_maps(k, L, -dv, jd, sk.z, cand, done) : 1.0;\n" \
    "        if (u.llc3.w <= 0.0) cv *= lerp(1.0, sl_chars(P, dv, done, sk.x), sk.z > 0.0 ? saturate((sk.z - dd) / (0.4 * sk.z)) : 1.0);\n" \
    "        vis *= cv;\n" \
    "      }\n" \
    /* (the world's shadow of a light too faint on the pixel to show one: no ray, eased in from where the light gives 0.06 to 0.14 - \
      * on the scene a quarter of that times the surface's colour, a shadow of 2 in 255 at the most. Each caster's ray ran over its \
      * whole reach, the outer third of it for a shadow nobody could see: 6.5 of the layer's 15 ms in Lower Jeuno, Josh 2026-12-10) */ \
    "      float rw = saturate(sk.w) * smoothstep(0.06, 0.14, lm);\n" \
    "      if (rw > 0.0 && vis > 0.0) {\n" \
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
    "        vis *= lerp(1.0, wv, rw);\n" \
    "      }\n" \
    "    }\n" \
    "    sum += c * (1.0 - sh * (1.0 - vis));\n" \
    "  }\n" \
    "  }\n" \
    "  return float4(sum, dist);\n" \
    "}\n" \
    "float4 fx_lampb(FO i) : SV_Target {\n" \
    "  int2 p = int2(i.pos.xy);\n" \
    "  float4 c = texel(0, p);\n" \
    "  if (c.a == 0.0) return c;\n" \
    "  int2 lo = int2(-2, -2) + fdir().x;\n" \
    /* (a texel laid between coarse ones, fx_lamp, whose block's corners are too: the block is one even slope of light, whose \
     * average is the texel's own. 16 texels read and weighed for it, a millisecond over a 2560x1600 layer. One no light  \
     * reaches is under 0 as well: with its block's corners dark too there is nothing to average) */ \
    "  if (c.a < 0.0 && texel(0, p + lo).a < 0.0 && texel(0, p + lo + int2(3, 0)).a < 0.0 && texel(0, p + lo + int2(0, 3)).a < 0.0 &&\n" \
    "      texel(0, p + lo + int2(3, 3)).a < 0.0) return c;\n" \
    "  c.a = abs(c.a);\n" \
    "  float wr = u.llc3.x <= 0.0 ? 0.1 : 1e5;\n" \
    "  float2 px = ll_px(i.pos.xy);\n" \
    "  float3 P = view_pos(px, c.a * u.hand.x);\n" \
    "  float4 N = lamp_grass(px) ? float4(0.0, 0.0, 0.0, 0.0) : normal_depth(9, px, P);\n" /* (a blade's: none, by the depth) */ \
    "  float tol = 0.04 + 0.006 * c.a, ws = 1e-4;\n" \
    "  float3 sum = c.rgb * ws;\n" \
    "  [loop] for (int n = 0; n < 16; ++n) {\n" \
    "    int2 q = p + lo + int2(n & 3, n >> 2);\n" \
    "    if (any(q < 0) || any(q >= int2(u.llc3.yz))) continue;\n" \
    "    float4 s = texel(0, q);\n" \
    "    s.a = abs(s.a);\n" \
    "    if (!(s.a > 0.0)) continue;\n" \
    "    float3 D = view_pos(ll_px(float2(q) + 0.5), s.a * u.hand.x) - P;\n" \
    "    float w = saturate(2.0 - (N.w > 0.0 ? abs(dot(N.xyz, D)) : abs(D.z)) / tol) * saturate(2.0 - abs(D.z) / (0.5 + 0.1 * c.a)) * saturate(2.0 - length(D) / wr);\n" \
    "    sum += s.rgb * w, ws += w;\n" \
    "  }\n" \
    "  return float4(sum / ws, c.a);\n" \
    "}\n" \
    "#endif\n"
