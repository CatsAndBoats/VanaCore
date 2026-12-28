/* gfx_hlsl_water_mirror.h: an include unit of gfx_hlsl_water.h (in its scope: Sb, sb_printf, water_tex). The world mirrored in
 * VanaCore's water, for the pass's pixel function (emit_water_depth) when the draw has the mirror in stage 3 (d3d8_water_mirror.h
 * water_mirror_bind; gfx.h gfx_scene_mirror): the frame's opaque world drawn from the camera mirrored about the water's level,
 * the size of the scene's viewport or a share of it, its alpha 0 where the world was drawn and 1 where nothing was. */
#pragma once

#include "gfx_hlsl_water_rays.h" /* emit_water_rays_read: what the water mirrors, ray traced (stage 0) */

/* what the draw has to mirror (emit_water_fs's look) */
enum
{
    WATER_HAS_WORLD = 1, /* the world mirrored about one level, in stage 3 */
    WATER_HAS_SKY = 2,   /* the sky alone, in stage 1 (else the scene's copy, stage 6) */
    WATER_HAS_RAYS = 4   /* the rays' picture, in stage 0 (gfx_hlsl_water_rays.h) */
};

/* The mirrored world's edge against the sky, after the mirror and the rays are in `sky`: it ended on a line, and where a cliff's
 * top met the sky in the water (brown against blue) the water looked cut out along it (Giddeus' river). Round the pixel, how
 * much is the zone (ek_w, 24 taps in a disc turned pixel by pixel) and its colour there; the zone is laid over the sky by
 * that, whole at its edge and gone a little over half the disc out. Outward alone, and nothing under a sixth of the disc: a
 * character or a tree stands as clear as before, with no glow round it. The disc is 12% of the screen's height near the camera,
 * smaller further off, none with water.shine at 1. ek_sky is the sky with no zone in it. From the rays' picture where there is one (it has the mirror's in it, and
 * every level's water), else from the mirror */
static void emit_water_mirror_edge(Sb* b, int has)
{
    char t[32], s[32];
    const int rays = has & WATER_HAS_RAYS;
    water_tex(t, s, sizeof t, rays ? 0 : 3);
    sb_printf(b,
        "      float ek_r = 0.12 * (1.0 - qsh) * clamp(9.0 / dist, 0.15, 1.0);\n"
        "      float ek_k = %s;\n"
        "      [branch] if (ek_r > 0.0005 && ek_k > 0.004 && zcov < 0.996) {\n"
        "        float2 ek_uv = (vin.pos.xy - u.vp.xy) / u.vp.zw + mo;\n"
        "        float2 ek_d = ek_r * float2(u.vp.w / u.vp.z, 1.0);\n"
        "        float ek_t = 6.2831853 * frac(52.9829189 * frac(dot(floor(vin.pos.xy), float2(0.06711056, 0.00583715))));\n"
        "        float4 ek_s = float4(0.0, 0.0, 0.0, 0.0), ek_o = ek_s;\n"
        "        float ek_n = 0.0;\n",
        rays ? "rval" : "mk");
    if (rays)
        sb_printf(b, "        uint ek_x, ek_y;\n        %s.GetDimensions(ek_x, ek_y);\n", t);
    sb_printf(b,
        "        [unroll] for (int ek = 0; ek < 24; ++ek) {\n"
        "          float ek_a = ek * 2.399963 + ek_t;\n"
        "          float2 ek_q = clamp(ek_uv + ek_d * float2(cos(ek_a), sin(ek_a)) * sqrt((ek + 0.5) / 24.0), 0.002, 0.998);\n");
    if (rays) /* its alpha: 0 no water there (not counted), a half the sky, 1 the zone; read as they are, not mixed */
        sb_printf(b,
            "          float4 ek_c = %s.Load(int3(ek_q * float2(ek_x, ek_y), 0));\n"
            "          float ek_v = ek_c.a > 0.25 ? 1.0 : 0.0, ek_z = saturate(ek_c.a * 2.0 - 1.0) * ek_v;\n"
            "          ek_s += float4(ek_c.rgb * ek_z, ek_z); ek_n += ek_v;\n"
            "          ek_z = ek_v - ek_z; ek_o += float4(ek_c.rgb * ek_z, ek_z); }\n"
            "        ek_sky = lerp(ek_o.a > 0.5 ? ek_o.rgb / ek_o.a : sky, hsky, hsk);\n",
            t);
    else /* its colours have its cover in them already (0 where nothing was drawn) */
        sb_printf(b,
            "          float4 ek_c = %s.SampleLevel(%s, ek_q, 0);\n"
            "          ek_s += float4(ek_c.rgb, 1.0 - ek_c.a); ek_n += 1.0; }\n",
            t, s);
    sb_printf(b,
        /* what the zone gains here it takes from the sky's share alone: over the two mixed, the old edge showed through as a line */
        "        float ek_w = max(smoothstep(0.17, 0.45, ek_s.a / max(ek_n, 1.0)) * ek_k, zcov);\n"
        "        sky = max(sky + (ek_w - zcov) * (ek_s.rgb / max(ek_s.a, 1e-3) - ek_sky), 0.0);\n"
        "        zcov = ek_w;\n"
        "      }\n");
}

/* Into `sky` (what the surface mirrors) and `F` (how much of it shows), before the pixel's colour is put together.
 *   The sky first: the surface's sky was two colours by the mirrored ray's height (emit_water_light), so under a pink dusk
 * the lake mirrored navy. The sky is as good as endlessly far, so what a level surface mirrors of it is the sky in the
 * direction of the view turned over about the surface, wherever on the screen that direction lies: the scene's own colour
 * there (the pass's copy, stage 6) where the scene has nothing nearer (its depth, stage 7, the far plane's), clouds, dusk and
 * all; where something nearer covers that place, the first sky above it on the screen (six steps up to the top). The ray
 * passes nowhere near what covers it (a tree on the quay), and the two colours in its place drew the tree's crown, turned
 * over about the horizon, in navy on a grey sea. A direction off the screen's top or sides is read at the edge, spread across
 * it the further off it is, and fades back to the two colours over the next sixth of the screen. Any level's water takes it.
 *   With the sky alone in stage 1 (sky: gfx_sky_copy, the target as it was when VanaCore's sky had been drawn and the world not
 * yet) the sky is read there and nothing need be stepped past. The scene's own sky stepped past what covered it to the first sky
 * above, to the top of the screen: the sea took the statues and trees over the horizon turned over in the clouds' colour, and
 * with the camera looking down at it, each column of it the strip of sky at the screen's top - streaks down the sea. Without the
 * sky alone (Direct3D 11, VanaCore's sky off) the steps go a little way up (15% of the screen), and what they find fades out
 * over that way.
 *   Then the world: the mirror is read at the pixel's own place in the viewport - the mirrored camera sees a level surface's
 * point where the camera does - softened over nine taps. Where the world was drawn in it, it
 * stands in for the sky, and the surface mirrors at least 55% there (times the strength, and no more than the shore's fade
 * allows): by Fresnel alone a lake seen from a character's height mirrors a tenth, and the shore in it was barely a tint.
 *   Both are pushed along the waves' lean on the screen (dn, as the refraction is; more down the screen than across, as a
 * mirrored shape is drawn out toward the viewer on moving water), less far off. Texture matrix 2's bytes 0-4: the strength
 * (water.mirror), the mirror's level (water more than 0.15 yalms from it loses the mirrored world over the next half: it's
 * another level's picture), how far the waves push it (water.mirror.waves), and the projection's x and y scales (the
 * direction's place on the screen). Not with the camera under the surface (hs).
 *   With the rays (WATER_HAS_RAYS) their picture goes on first: the sky off the screen from the kept sky map, and the zone at any
 * level. The screen's own sky, sharper, goes over it where they met no zone, and the mirror over both */
static void emit_water_mirror(Sb* b, int has)
{
    const int sky = has & WATER_HAS_SKY;
    char mt[32], ms[32], ct[32], cs[32], dt[32], ds[32];
    water_tex(mt, ms, sizeof mt, 3);
    if (sky)
        water_tex(ct, cs, sizeof ct, 1);
    else
        water_tex(ct, cs, sizeof ct, 6);
    water_tex(dt, ds, sizeof dt, 7);
    sb_printf(b,
        "  { float4x4 mm = u.texm[2];\n"
        "    float4 mq = float4(mm[0][0], mm[1][0], mm[2][0], mm[3][0]);\n"
        "    float mall = saturate(mq.x);\n"
        "    float mk = mall * (1.0 - smoothstep(0.15, 0.7, abs(p.y - mq.y)));\n"
        "    if (mall > 0.001 && hs < 0.0) {\n"
        "      float2 mo = float2(dn.x, -dn.y * 2.5) * (0.12 * mq.z * min(1.0, 20.0 / dist));\n"
        /* not to a place where something standing before the water hides it (a character in it, a rock, the near bank): what's
         * mirrored there belongs to water behind that, or was never traced. Pushed there the reflection broke off at the body
         * with a rim of bare sky round it. Half the way then, or none */
        "      [unroll] for (int hk = 0; hk < 2; ++hk) {\n"
        "        float2 hq = (clamp(uv0 + mo * u.vp.zw / wsz, uvlo, uvhi) - uv0) * wsz;\n"
        "        float hup = dot(up, rd + rdx * hq.x + rdy * hq.y);\n"
        "        float hz = hs / (abs(hup) > 1e-5 ? hup : 1e-5);\n" /* the surface's view z there */
        "        float hd = water_viewz(%s.SampleLevel(%s, uv0 + hq / wsz, 0).r, zp, ws.x, hz);\n"
        "        if (hz * pe.z > 0.0 && hd < hz * 0.985) mo *= hk ? 0.0 : 0.5; }\n"
        "      float zcov = 0.0;\n", dt, ds); /* how much of what's mirrored here is the zone's, for F */
    if (has & WATER_HAS_RAYS)
    {
        emit_water_rays_read(b);
        sb_printf(b,
            "      rval *= mall;\n"
            "      zcov = rval * rcov;\n"
            "      sky = lerp(sky, rc, rval);\n");
    }
    else
        sb_printf(b, "      float3 rc = sky;\n      float rval = 0.0, rcov = 0.0;\n");
    sb_printf(b,
        "      float3 mr = reflect(-V, up);\n"
        "      float mrw = mr.z * zp.z;\n"
        "      if (mrw > 0.02) {\n"
        "        float2 suv = float2(0.5 + 0.5 * mr.x * mq.w / mrw, 0.5 - 0.5 * mr.y * mm[0][1] / mrw) + mo;\n"
        "        float2 sout = max(abs(suv - 0.5) - 0.5, 0.0);\n"
        "        float2 tuv = clamp((u.vp.xy + saturate(suv) * u.vp.zw) / wsz, uvlo, uvhi);\n"
        "        float soff = max(sout.x, sout.y);\n"
        "        float sk = 1.0 - smoothstep(0.0, 0.16, soff);\n");
    if (sky) /* the sky alone: read where the direction lies, spread across the edge it's off (five taps) */
        sb_printf(b,
            "        float2 sspr = float2(0.6 * soff * (uvhi.x - uvlo.x), 0.0);\n"
            "        hsky = 0.4 * %s.SampleLevel(%s, tuv, 0).rgb;\n"
            "        hsky += 0.2 * %s.SampleLevel(%s, clamp(tuv + sspr, uvlo, uvhi), 0).rgb;\n"
            "        hsky += 0.2 * %s.SampleLevel(%s, clamp(tuv - sspr, uvlo, uvhi), 0).rgb;\n"
            "        hsky += 0.1 * %s.SampleLevel(%s, clamp(tuv + 2.0 * sspr, uvlo, uvhi), 0).rgb;\n"
            "        hsky += 0.1 * %s.SampleLevel(%s, clamp(tuv - 2.0 * sspr, uvlo, uvhi), 0).rgb;\n",
            ct, cs, ct, cs, ct, cs, ct, cs, ct, cs);
    else /* the scene's: the first sky a little way up from it, faded by how far up */
        sb_printf(b,
            "        float skyhit = 0.0;\n"
            "        float2 squv = tuv;\n"
            "        [unroll] for (int sstep = 0; sstep < 6; ++sstep) {\n" /* (not si: the global array the samplers are named by) */
            "          float2 q = float2(tuv.x, max(tuv.y - 0.03 * sstep * (uvhi.y - uvlo.y), uvlo.y));\n"
            "          float sd = (%s.SampleLevel(%s, q, 0).r - zp.w) / max(ws.x, 1e-6);\n"
            "          if (skyhit < 0.5 && sd >= 0.99999) { skyhit = 1.0; squv = q; }\n"
            "        }\n"
            "        sk *= skyhit * (1.0 - smoothstep(0.0, 0.15, (tuv.y - squv.y) / max(uvhi.y - uvlo.y, 1e-6)));\n"
            "        hsky = %s.SampleLevel(%s, squv, 0).rgb;\n",
            dt, ds, ct, cs);
    sb_printf(b,
        "        hsk = sk * mall;\n" /* (the far sea's fog takes it: emit_water_depth wfog) */
        "        sky = lerp(sky, hsky, hsk * (1.0 - zcov));\n"
        "      }\n"
        /* ... and the rays' sky where the screen's fades out */
        "      float rsk = rval * (1.0 - rcov);\n"
        "      if (rsk > hsk) { hsky = lerp(rc, hsky, hsk / rsk); hsk = rsk; }\n");
    sb_printf(b, "      float3 ek_sky = sky;\n"); /* (emit_water_mirror_edge) */
    if (has & WATER_HAS_WORLD)
        sb_printf(b,
        "      float mw, mh;\n"
        "      %s.GetDimensions(mw, mh);\n"
        "      float2 muv = clamp((vin.pos.xy - u.vp.xy) / u.vp.zw + mo, 0.002, 0.998);\n"
        /* nine taps, drawn out down the screen as a shape on moving water is, wider near the camera (the water's own surface
         * softens it: five taps a texel apart left a character's reflection as sharp as the character), but for water.shine (qsh) */
        "      float2 mtx = 1.25 / float2(mw, mh) + float2(0.0022, 0.0060) * (min(mq.z, 2.0) * min(1.0, 9.0 / dist) * (1.0 - qsh));\n"
        "      float4 mc = %s.SampleLevel(%s, muv, 0) * 0.20;\n"
        "      [unroll] for (int mk1 = 0; mk1 < 8; ++mk1) {\n"
        "        float ma = mk1 * 2.399963 + 0.5;\n"
        "        mc += %s.SampleLevel(%s, clamp(muv + mtx * float2(cos(ma), sin(ma)) * sqrt((mk1 + 1.0) / 8.0), 0.002, 0.998), 0) * 0.10; }\n"
        "      float mcov = saturate(1.0 - mc.a);\n"
        "      sky = lerp(sky, sky * (1.0 - mcov) + mc.rgb, mk);\n"
        "      zcov = max(zcov, mcov * mk);\n",
        mt, mt, ms, mt, ms);
    emit_water_mirror_edge(b, has);
    sb_printf(b,
        "      F = lerp(F, max(F, saturate(lerp(0.28, 0.55, fgz) * frf * mq.x) * edge * (1.0 - foot)), zcov);\n"
        "    } }\n");
}
