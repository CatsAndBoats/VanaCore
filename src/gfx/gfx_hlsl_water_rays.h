/* gfx_hlsl_water_rays.h: an include unit of gfx_hlsl_water.h (in its scope: Sb, sb_printf, water_tex, emit_fog_factor). What the
 * water mirrors, ray traced (Direct3D 12 with Reflections' Method at Ray Tracing; d3d8_water_rays.h): the water's draws go first
 * into a smaller target of their own (GfxFsKey.water 5, emit_water_rays_fs), each pixel a ray from the surface through the tree of
 * the zone's meshes (gfx_rt_bvh_hlsl.h), and the water's own pixel function reads that target in stage 0 (emit_water_rays_read).
 * The mirror (gfx_hlsl_water_mirror.h) has one level of water a frame, with the characters and the game's own light in it, and
 * stays over this where it is; every other level's water had the sky alone. A ray that leaves the zone takes the sky from the
 * kept sky map (gfx_d3d12_rt.h sky_map_pass), which has the sky the screen has shown before: the direction the water mirrors is
 * mostly over the screen's top, and off the screen there were two colours by the ray's height.
 *   The target's alpha: 0 nothing here (no water, or none that shows), a half the sky, 1 the zone (between the two, the zone
 * fading into the sky at the reach's end) */
#pragma once

#include "gfx_d3d12_rt_hlsl.h" /* SKYMAP_WS, SKYMAP_HS */

/* the walk, before the pixel function: its textures by their heap slots, through the colour copy's sampler (stage 6: clamped,
 * filtered) */
static void emit_water_rays_functions(Sb* b)
{
    sb_printf(b, "float4 rt_tex(uint sl, float2 uv, float lod) { return tx2[NonUniformResourceIndex(sl)].SampleLevel(smp[si[1].z], uv, lod); }\n");
    sb_printf(b, "%s", RT_BVH_HLSL);
}

/* the lights of the zone on what a ray met (nv its normal in view space, vc its vertices' colours), as the floor's reflections have
 * it (RT_SSR_HLSL): the ambient light and the sun's and the moon's, by the vertex colours, the texture twice over */
static void emit_water_rays_light(Sb* b, const GfxVsKey* vk)
{
    sb_printf(b, "    float3 wl = u.ambient.rgb;\n");
    for (int i = 0; i < vk->nlights; ++i)
        if (vk->light_type[i] == 3)
            sb_printf(b, "    wl += u.light[%d].diffuse.rgb * saturate(dot(nv, u.light[%d].dir.xyz));\n", i, i);
}

/* the whole of the pixel function for a draw into the rays' target; planar: the mirror is in stage 3, and where it has the pixel's
 * water no ray is sent (its picture goes over this one). Texture matrix 1's bytes 0-2: the reach in yalms, the target's size; u.vp
 * is the scene's viewport, as the water's own draw has it */
static void emit_water_rays_fs(Sb* b, const GfxVsKey* vk, int fog, int planar)
{
    char dt[32], ds[32], mt[32], ms[32];
    water_tex(dt, ds, sizeof dt, 7);
    water_tex(mt, ms, sizeof mt, 3);
    sb_printf(b,
        "  float4x4 wt = u.texm[6], rm = u.texm[1];\n"
        "  float4 zp = float4(wt[0][1], wt[1][1], wt[2][1], wt[3][1]);\n" /* (as emit_water_surface's) */
        "  float3 ws = float3(wt[0][2], wt[1][2], wt[2][2]);\n"
        "  float reach = rm[0][0];\n"
        "  float2 rsz = float2(rm[1][0], rm[2][0]);\n"
        "  float3 p = vin.wp, pe = vin.wpe;\n"
        "  float dist = length(pe);\n"
        "  float3 up = normalize(mul(u.texm[4], float4(0.0, -1.0, 0.0, 0.0)).xyz);\n"
        "  if (dot(up, pe) > 0.0) return float4(0.0, 0.0, 0.0, 0.0);\n" /* the camera under the surface */
        /* hidden by the scene at the pixel and at the four round it: no ray (a pixel of this target is several of the scene's, and
         * the water's edge lies somewhere in it) */
        "  float shown = 0.0;\n"
        "  [unroll] for (int k = 0; k < 5; ++k) {\n"
        "    float2 o = k == 0 ? float2(0.0, 0.0) : float2((k & 1) ? 0.9 : -0.9, (k & 2) ? 0.9 : -0.9);\n"
        "    float2 uv = (u.vp.xy + saturate((vin.pos.xy + o) / rsz) * u.vp.zw) / ws.yz;\n"
        "    float r = water_viewz(%s.SampleLevel(%s, uv, 0).r, zp, ws.x, pe.z) / pe.z;\n"
        "    shown += r > 0.97 - 0.1 / max(abs(pe.z), 0.1) ? 1.0 : 0.0;\n"
        "  }\n"
        "  if (shown < 0.5) return float4(0.0, 0.0, 0.0, 0.0);\n",
        dt, ds);
    if (planar)
        sb_printf(b,
            "  float4x4 mm = u.texm[2];\n"
            "  if (abs(p.y - mm[1][0]) < 0.3) {\n"
            "    float4 mc = %s.SampleLevel(%s, vin.pos.xy / rsz, 0);\n"
            "    if (mc.a < 0.02) return float4(mc.rgb, 1.0);\n"
            "  }\n",
            mt, ms);
    sb_printf(b,
        /* the view turned over about a level surface, in the world (its y points down) */
        "  float3 dw = mul(pe / max(dist, 1e-4), (float3x3)u.texm[4]);\n"
        "  dw.y = -max(abs(dw.y), 1e-3);\n"
        "  dw = normalize(dw);\n"
        "  uint4 rti = g_rtv.Load4(64u);\n"
        "  float4 sky = float4(0.0, 0.0, 0.0, 0.0);\n"
        "  if (rti.w > 1u) {\n" /* the sky map (its heap slot + 2), as RT_SSR_HLSL reads it; its one colour where it hasn't seen the sky */
        "    Texture2D smap = tx2[NonUniformResourceIndex(rti.w - 2u)];\n"
        "    float el = -dw.y, sa = asin(saturate(el)), saz = atan2(dw.z, dw.x);\n"
        "    float3 one = smap.Load(int3(" SKYMAP_WS ", 0, 0)).rgb;\n"
        "    one = lerp(one, dot(one, float3(0.2126, 0.7152, 0.0722)) * float3(0.75, 0.85, 1.1), 0.5 * el) * lerp(1.0, 0.85, el);\n"
        "    float sx = (saz + 3.1415927) * (" SKYMAP_WS ".0 / 6.2831853);\n"
        "    float2 st = float2(clamp(sx, 0.5, " SKYMAP_WS ".0 - 0.5), clamp((1.0 - sa / 1.5707963) * " SKYMAP_HS ".0, 0.5, " SKYMAP_HS ".0 - 0.5));\n"
        "    float4 sm = smap.SampleLevel(smp[si[1].z], st / float2(" SKYMAP_WS ".0 + 1.0, " SKYMAP_HS ".0), 0);\n"
        "    sky = float4(lerp(one, sm.rgb, saturate(sm.a)), 1.0);\n"
        "  }\n"
        "  float3 c = sky.rgb;\n"
        "  float hit = 0.0;\n");
    /* the surface so far in the fog that nothing of what it mirrors is left: the sky, with no ray sent */
    if (fog && fog != 4)
    {
        sb_printf(b, "  float fs;\n  float fsd = abs(vin.ez);\n");
        emit_fog_factor(b, "fs", fog, "fsd");
    }
    else
        sb_printf(b, "  float fs = %s;\n", fog ? "saturate(vin.fog)" : "1.0");
    sb_printf(b,
        "  if (rti.x == 2u && fs > 0.01) {\n"
        "    uint ht; float2 hb;\n"
        /* (what lies level within a hand or two of the start is passed by: the game's own sheets of the water are in the tree) */
        "    g_rts = float4(0.0, -1.0, 0.0, max(0.03 * dist + 0.05, 0.4));\n"
        "    float th = bvh_trace(p, dw, 0.02, reach, rti.y, rti.z, false, ht, hb);\n"
        "    g_rts.w = 0.0;\n"
        "    if (th > 0.0) {\n"
        "    float3 vc;\n"
        "    float3 tc = tri_tex(rti.z, ht, hb, min(1.5 + log2(1.0 + (dist + th) * 0.05) * 1.5, 6.0), vc).rgb;\n"
        "    uint tq = rti.y + ht * 36u;\n"
        "    float3 nw = cross(asfloat(g_bvh.Load3(tq + 12u)), asfloat(g_bvh.Load3(tq + 24u)));\n"
        "    nw *= rsqrt(max(dot(nw, nw), 1e-12));\n"
        "    if (dot(nw, dw) > 0.0) nw = -nw;\n"
        "    float3 nv = mul(u.texm[4], float4(nw, 0.0)).xyz;\n");
    emit_water_rays_light(b, vk);
    sb_printf(b, "    float3 hc = tc * saturate(vc * wl) * 2.0;\n");
    /* the zone's fog over the whole way there, as the mirror's picture has it */
    if (fog && fog != 4)
    {
        sb_printf(b, "    float hf;\n    float hfd = abs(vin.ez) + th;\n");
        emit_fog_factor(b, "hf", fog, "hfd");
        sb_printf(b, "    hc = lerp(u.fogcolor.rgb, hc, hf);\n");
    }
    sb_printf(b,
        "    hit = sky.a > 0.5 ? 1.0 - smoothstep(0.7 * reach, reach, th) : 1.0;\n"
        "    c = lerp(sky.rgb, hc, hit); }\n"
        "  }\n"
        "  if (sky.a < 0.5 && hit < 0.5) return float4(0.0, 0.0, 0.0, 0.0);\n"
        "  return float4(saturate(c), 0.5 + 0.5 * hit);\n"
        "}\n");
}

/* In the water's own pixel function (emit_water_mirror), the rays' target in stage 0 at the pixel's place pushed by the waves (mo):
 * rc its colour, rval how much of it there is there, rcov how much of that is the zone rather than the sky. Nine texels, a
 * tent a texel and a half wide: at half the scene's size its steps showed along a shore's edge. Read one by one, not through a
 * sampler: those with nothing in them aren't counted, and their alphas can't be told from the sky's once mixed */
static void emit_water_rays_read(Sb* b)
{
    char rt[32], rs[32];
    water_tex(rt, rs, sizeof rt, 0);
    sb_printf(b,
        "      float3 rc = float3(0.0, 0.0, 0.0);\n"
        "      float rval = 0.0, rcov = 0.0;\n"
        "      { uint rw, rh;\n"
        "        %s.GetDimensions(rw, rh);\n"
        "        float2 rsz = float2(rw, rh);\n"
        "        float2 rp = clamp((vin.pos.xy - u.vp.xy) / u.vp.zw + mo, 0.002, 0.998) * rsz;\n"
        "        float2 rb = floor(rp);\n"
        "        float rwt = 0.0;\n"
        "        [unroll] for (int ry_ = -1; ry_ <= 1; ++ry_) [unroll] for (int rx = -1; rx <= 1; ++rx) {\n"
        "          float2 rq = rb + float2(rx, ry_);\n"
        "          float2 rd = max(1.5 - abs(rq + 0.5 - rp), 0.0);\n"
        "          float4 r = %s.Load(int3(clamp(rq, 0.0, rsz - 1.0), 0));\n"
        "          float w = rd.x * rd.y, v = r.a > 0.25 ? w : 0.0;\n"
        "          rc += r.rgb * v; rval += v; rcov += saturate(r.a * 2.0 - 1.0) * v; rwt += w;\n"
        "        }\n"
        "        rc /= max(rval, 1e-4); rcov /= max(rval, 1e-4);\n"
        /* (one texel with the water in it is enough: at the water's edge the rest are the land's) */
        "        rval = saturate(4.0 * rval / max(rwt, 1e-4)); }\n",
        rt, rt);
}
