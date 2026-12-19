/* gfx_rt_bvh_hlsl.h: the walk through a tree of the zone's triangles in a pixel shader, Direct3D 12's alone (rtbvh.h, gfx_d3d12_rt.h):
 * the tree's and the frame's words' buffers, the nearest hit along a ray (bvh_trace) and a triangle's own colour (tri_tex). Shared by
 * the scene effects' HLSL (gfx_d3d12_rt_hlsl.h RT_TRACE_HLSL) and the water's (gfx_hlsl_water_rays.h): each declares rt_tex(slot, uv,
 * lod), a texture by its heap slot, before it. */
#pragma once

#define RT_BVH_HLSL \
    "ByteAddressBuffer g_bvh : register(t0, space3);\n" \
    "ByteAddressBuffer g_rtv : register(t1, space3);\n" \
    /* what the last walk met, for Render visual 33: 1 it ran out of steps, 2 two surfaces at one place, 4 its stack was full */ \
    "static uint g_rtf = 0u;\n" \
    "static float4 g_rts = float4(0.0, 0.0, 0.0, 0.0);\n" \
    /* (g_rtl: the walk's reach for what it is to show, the reflections' refl_dist under the walk's own length. A hit past it is \
     * only "something is there" - the first such ends the search beyond it, the ray held to the reach from then on - and comes \
     * back as its distance when nothing nearer is found: not the sky, which a ray simply stopped at the reach would take a far \
     * wall for) */ \
    "static float g_rtl = 1e30;\n" \
    /* the meshes' tree's own words for a triangle (ab: where they start, zonemesh.c: 10 words each): the three corners' uv (6), the \
     * three vertex colours (3: 0xAARRGGBB), and the texture (bits 0 to 15: its index + 1 in the frame words' list from byte 96, 0 \
     * none; bit 16: cut out by its alpha; bit 17: a thing that moves). The colour of the surface a ray found: vc the vertex colour there */ \
    "float4 tri_tex(uint ab, uint ti, float2 b, float lod, out float3 vc) {\n" \
    "  uint p = ab + ti * 40u;\n" \
    "  uint4 r0 = g_bvh.Load4(p), r1 = g_bvh.Load4(p + 16u);\n" \
    "  uint2 r2 = g_bvh.Load2(p + 32u);\n" \
    "  float w0 = 1.0 - b.x - b.y;\n" \
    "  float2 uv = asfloat(r0.xy) * w0 + asfloat(r0.zw) * b.x + asfloat(r1.xy) * b.y;\n" \
    "  float3 k0 = float3(float((r1.z >> 16) & 255u), float((r1.z >> 8) & 255u), float(r1.z & 255u));\n" \
    "  float3 k1 = float3(float((r1.w >> 16) & 255u), float((r1.w >> 8) & 255u), float(r1.w & 255u));\n" \
    "  float3 k2 = float3(float((r2.x >> 16) & 255u), float((r2.x >> 8) & 255u), float(r2.x & 255u));\n" \
    "  vc = (k0 * w0 + k1 * b.x + k2 * b.y) * (1.0 / 255.0);\n" \
    "  uint tx = r2.y & 0xFFFFu;\n" \
    "  if (tx == 0u) return float4(0.5, 0.5, 0.5, 1.0);\n" \
    "  uint sl = g_rtv.Load(96u + (tx - 1u) * 4u);\n" \
    "  if (sl == 0u) return float4(0.5, 0.5, 0.5, 1.0);\n" \
    "  return rt_tex(sl, uv - floor(uv), lod);\n" \
    "}\n" \
    /* the nearest hit along the ray, children taken nearest first, a found hit shortening the ray so the far boxes are skipped; the \
     * first triangle met is not the nearest, and a far wall's colour showed through a near one. With `first`, any hit at all ends it \
     * (a ray toward the sun, which only asks whether something stands in the way) */ \
    "float box_t(float4 n0, float4 n1, float3 o, float3 inv, float tmin, float tm) {\n" \
    "  float3 ta = (n0.xyz - o) * inv, tc = (n1.xyz - o) * inv;\n" \
    "  float3 tn = min(ta, tc), tf = max(ta, tc);\n" \
    "  float te = max(max(tn.x, tn.y), max(tn.z, tmin)), tl = min(min(tf.x, tf.y), min(tf.z, tm));\n" \
    "  return te <= tl ? te : 1e30;\n" \
    "}\n" \
    /* (g_nocut: cut-out meshes are passed by: a lamp's ray, whose shadows of the plants flickered) */ \
    "static bool g_nocut = false;\n" \
    "float bvh_trace(float3 o, float3 d, float tmin, float tmax, uint tb, uint ab, bool first, out uint ht, out float2 hb) {\n" \
    "  ht = 0u; hb = float2(0.0, 0.0);\n" \
    "  float3 inv = 1.0 / (d + float3(d.x == 0.0 ? 1e-8 : 0.0, d.y == 0.0 ? 1e-8 : 0.0, d.z == 0.0 ? 1e-8 : 0.0));\n" \
    "  uint stack[32];\n" \
    "  uint sp = 0u;\n" \
    "  float best = -1.0, tm = tmax, far = -1.0;\n" \
    "  bool done = false;\n" \
    "  g_rtf = 0u;\n" \
    /* (n0, n1: the node the walk stands in, met: the ray goes through its box. A child gone down into was read and tested by its \
     * parent, and is not read and tested again: every node was, two reads and a box test of each of the walk's steps for nothing - \
     * a third of the reflection ray's time. Only a node taken off the stack is tested, the ray having shortened since it was put by) */ \
    "  float4 n0 = asfloat(g_bvh.Load4(0u)), n1 = asfloat(g_bvh.Load4(16u));\n" \
    "  bool met = box_t(n0, n1, o, inv, tmin, tm) < 1e29;\n" \
    "  [loop] for (int it = 0; it < 640; ++it) {\n" \
    "    bool pop = true;\n" \
    "    if (met) {\n" \
    "      uint a = asuint(n0.w), cnt = asuint(n1.w);\n" \
    "      if (cnt > 0u) {\n" \
    "        for (uint k = 0u; k < cnt; ++k) {\n" \
    "          uint tp = tb + (a + k) * 36u;\n" \
    "          float3 v0 = asfloat(g_bvh.Load3(tp)), e1 = asfloat(g_bvh.Load3(tp + 12u)), e2 = asfloat(g_bvh.Load3(tp + 24u));\n" \
    "          float3 pv = cross(d, e2);\n" \
    "          float det = dot(e1, pv);\n" \
    "          if (abs(det) > 1e-9) {\n" \
    "            float idt = 1.0 / det;\n" \
    "            float3 tv = o - v0;\n" \
    "            float uu = dot(tv, pv) * idt;\n" \
    "            float3 qv = cross(tv, e1);\n" \
    "            float vv = dot(d, qv) * idt;\n" \
    "            float t = dot(e2, qv) * idt;\n" \
    "            if (uu >= 0.0 && vv >= 0.0 && uu + vv <= 1.0 && t > tmin && t < tm) {\n" \
    /* (g_rts: the ground lying level within its w of the ray's start is passed by - ground laid over ground, a path or a drain's \
     * rim a hand above the pavement, met at once from beneath. Only what lies level: the ray used to start that far along \
     * instead, and beside a wall it started past the wall, found the sky, and left a pale blue strip along the wall's foot) */ \
    "              if (t < g_rts.w) { float3 gn = cross(e1, e2); if (abs(dot(gn, g_rts.xyz)) > 0.7 * length(gn)) continue; }\n" \
    /* (two surfaces at one place - a tile's triangle stored twice, a far copy laid over the near one - each a hair nearer than the \
     * other from one ray to the next: the one first in the tree is taken, always. By which was nearer, the two traded places with \
     * every small move of the ray, pixel to pixel and frame to frame, and that part of the reflection flickered. tm stays a hair \
     * past the hit so the other is still met) */ \
    "              float te = 0.002 + 0.0003 * t;\n" \
    "              if (best > 0.0 && t > best - te) { g_rtf |= 2u; if (a + k > ht) continue; }\n" \
    "              /* (a cut-out's clear texel is no surface: the ray goes on) */\n" \
    /* (only a cut-out mesh's, bit 16, at the game's cut: the game draws every other mesh solid whatever its texture's alpha holds - \
     * Bastok Markets' stone and wood are clear over nine texels in ten, a mask for the decals blended over them - and a cut by it \
     * left holes in every wall) */ \
    "              if (ab != 0u && (g_bvh.Load(ab + (a + k) * 40u + 36u) & 0x10000u) != 0u) {\n" \
    "                if (g_nocut) continue;\n" \
    "                float3 vcx;\n" \
    "                if (tri_tex(ab, a + k, float2(uu, vv), 0.0, vcx).a < 0.185) continue;\n" \
    "              }\n" \
    "              if (t > g_rtl) { if (far < 0.0) { ht = a + k; hb = float2(uu, vv); } far = t; tm = g_rtl; continue; }\n" \
    "              best = t; tm = t + te;\n" \
    "              ht = a + k; hb = float2(uu, vv);\n" \
    "              if (first) return t;\n" \
    "            }\n" \
    "          }\n" \
    "        }\n" \
    "      } else if (sp < 30u) {\n" \
    "        uint cb = a + 1u;\n" \
    "        float4 a0 = asfloat(g_bvh.Load4(a * 32u)), a1 = asfloat(g_bvh.Load4(a * 32u + 16u));\n" \
    "        float4 b0 = asfloat(g_bvh.Load4(cb * 32u)), b1 = asfloat(g_bvh.Load4(cb * 32u + 16u));\n" \
    "        float ea = box_t(a0, a1, o, inv, tmin, tm), eb = box_t(b0, b1, o, inv, tmin, tm);\n" \
    "        if (ea < 1e29 || eb < 1e29) {\n" \
    "          bool na = ea <= eb;\n" \
    "          if (na ? eb < 1e29 : ea < 1e29) stack[sp++] = na ? cb : a;\n" \
    "          if (na) { n0 = a0; n1 = a1; } else { n0 = b0; n1 = b1; }\n" \
    "          pop = false;\n" \
    "        }\n" \
    "      } else g_rtf |= 4u;\n" \
    "    }\n" \
    "    if (pop) {\n" \
    "      if (sp == 0u) { done = true; break; }\n" \
    "      uint nb = stack[--sp] * 32u;\n" \
    "      n0 = asfloat(g_bvh.Load4(nb)); n1 = asfloat(g_bvh.Load4(nb + 16u));\n" \
    "      met = box_t(n0, n1, o, inv, tmin, tm) < 1e29;\n" \
    "    }\n" \
    "  }\n" \
    "  if (!done) g_rtf |= 1u;\n" \
    "  return best > 0.0 ? best : far;\n" \
    "}\n" \
    ""
