/* VanaCore's glass (GfxFsKey.glass): the pixel function's part for a pack's window panes. Included by gfx_hlsl.c alone,
 * after the lit pixel function's helpers (Sb, sb_printf) and gfx_hlsl_water.h, whose sky it shares. */

/* GfxFsKey.glass: window panes. Where the height map (stage 6) has red, the surface is glass: over its lit colour, the sky
 * mirrored in it (the zone's fog colour at the horizon, a blue overhead by day, the ground's shade below - as the water's sky,
 * gfx_hlsl_water.h), more of it the shallower the view (a pane's 6% square on, all of it edge on); the sun's and the moon's
 * glint off the pane's bent normal (the normal map's waviness breaks it up, as old glass does); and by night the room's
 * light behind the pane, the glass's own colour lit warm. The world's up comes through the draw's world-view matrix: a zone's
 * pieces stand upright */
static void emit_glass(Sb* b, const GfxVsKey* vk, int rays)
{
    char g[96];
#ifdef VANACORE
    if (gfx_hlsl_d3d11)
        snprintf(g, sizeof g, "tx2_6.Sample(smp_6, vin.t0.xy).r");
    else
#endif
        snprintf(g, sizeof g, "tx2[ti[1].z].Sample(smp[si[1].z], vin.t0.xy).r");
    sb_printf(b,
        "  {\n"
        "    float gl_m = %s;\n"
        "    if (gl_m > 0.01) {\n"
        "      float3 gl_n = normalize(gl_N), gl_v = normalize(-gl_pe);\n"
        "      if (dot(gl_n, gl_v) < 0.0) gl_n = -gl_n;\n"
        "      float3 gl_up = %s;\n"
        "      float3 gl_r = reflect(-gl_v, gl_n);\n"
        "      float gl_f = 0.06 + 0.94 * pow(1.0 - saturate(dot(gl_n, gl_v)), 5.0);\n"
        "      float3 gl_lc = u.ambient.rgb, gl_lc0 = u.ambient.rgb, gl_spc = float3(0.0, 0.0, 0.0);\n",
        g, vk->inst ? "float3(0.0, 1.0, 0.0)" : "normalize(mul(u.wvit, float4(0.0, -1.0, 0.0, 0.0)).xyz)");
    for (int i = 0; i < vk->nlights; ++i)
    {
        if (vk->light_type[i] != 3)
            continue;
        sb_printf(b,
            "      { Light L = u.light[%d];\n"
            "        gl_lc += L.ambient.rgb + L.diffuse.rgb * max(dot(gl_up, L.dir.xyz), 0.0);\n"
            "        gl_spc += L.diffuse.rgb * pow(max(dot(gl_n, normalize(gl_v + L.dir.xyz)), 0.0), 90.0); }\n",
            i);
    }
    sb_printf(b,
        "      float gl_day = saturate(dot(gl_lc, float3(0.30, 0.59, 0.11)));\n"
        "      float gl_ry = dot(gl_r, gl_up);\n"
        "      float3 gl_zen = lerp(float3(0.01, 0.02, 0.05), float3(0.16, 0.28, 0.50), gl_day);\n"
        "      float3 gl_sky = gl_ry > 0.0 ? lerp(u.fogcolor.rgb, gl_zen, pow(saturate(gl_ry), 0.45))\n"
        "                                 : u.fogcolor.rgb * lerp(1.0, 0.35, saturate(-gl_ry * 3.0));\n"
        /* by night the room's light behind the pane: the glass's own hue, whatever its shade by day, lit warm */
        "      float3 gl_glow = tex.rgb / max(max(tex.r, max(tex.g, tex.b)), 0.08) * float3(1.0, 0.78, 0.48) * (0.62 * (1.0 - smoothstep(0.18, 0.45, gl_day)));\n");
    if (rays)
        /* Direct3D 12, the zone's meshes in a tree (gfx_d3d12_wrays.h glass_rays_bind; the walk and the sky map as the water's rays',
         * gfx_hlsl_water_rays.h): the pane's mirrored ray into the world by the view's inverse (the frame's words), what it meets
         * there in its texture and vertex colours under the zone's ambient light and the sun, the street across the way; the kept
         * sky map where it meets nothing. Faces level with the pane within a hand of it - its own wall and frame - are passed by.
         * The characters aren't in the tree */
        sb_printf(b,
            "      { uint4 rti = g_rtv.Load4(64u);\n"
            "        float4 m0 = asfloat(g_rtv.Load4(0u)), m1 = asfloat(g_rtv.Load4(16u)), m2 = asfloat(g_rtv.Load4(32u)), m3 = asfloat(g_rtv.Load4(48u));\n"
            "        float3 gl_ow = gl_pe.x * m0.xyz + gl_pe.y * m1.xyz + gl_pe.z * m2.xyz + m3.xyz;\n"
            "        float3 gl_dw = normalize(gl_r.x * m0.xyz + gl_r.y * m1.xyz + gl_r.z * m2.xyz);\n"
            "        float3 gl_nw = normalize(gl_n.x * m0.xyz + gl_n.y * m1.xyz + gl_n.z * m2.xyz);\n"
            "        if (rti.w > 1u) {\n"
            "          Texture2D smap = tx2[NonUniformResourceIndex(rti.w - 2u)];\n"
            "          float el = -gl_dw.y, sa = asin(saturate(el)), saz = atan2(gl_dw.z, gl_dw.x);\n"
            "          float sx = (saz + 3.1415927) * (" SKYMAP_WS ".0 / 6.2831853);\n"
            "          float2 st = float2(clamp(sx, 0.5, " SKYMAP_WS ".0 - 0.5), clamp((1.0 - sa / 1.5707963) * " SKYMAP_HS ".0, 0.5, " SKYMAP_HS ".0 - 0.5));\n"
            "          float4 sm = smap.SampleLevel(smp[si[1].z], st / float2(" SKYMAP_WS ".0 + 1.0, " SKYMAP_HS ".0), 0);\n"
            "          if (el > 0.0) gl_sky = lerp(gl_sky, sm.rgb, saturate(sm.a));\n"
            "        }\n"
            "        if (rti.x == 2u) {\n"
            "          uint ht; float2 hb;\n"
            "          g_rts = float4(gl_nw, 0.35);\n"
            "          float th = bvh_trace(gl_ow + gl_nw * 0.04, gl_dw, 0.03, 160.0, rti.y, rti.z, false, ht, hb);\n"
            "          g_rts.w = 0.0;\n"
            "          if (th > 0.0) {\n"
            "            float3 vc;\n"
            "            float3 tc = tri_tex(rti.z, ht, hb, min(1.5 + log2(1.0 + (length(gl_pe) + th) * 0.05) * 1.5, 6.0), vc).rgb;\n"
            "            uint tq = rti.y + ht * 36u;\n"
            "            float3 nw = cross(asfloat(g_bvh.Load3(tq + 12u)), asfloat(g_bvh.Load3(tq + 24u)));\n"
            "            nw *= rsqrt(max(dot(nw, nw), 1e-12));\n"
            "            if (dot(nw, gl_dw) > 0.0) nw = -nw;\n"
            "            float3 nv = float3(dot(nw, m0.xyz), dot(nw, m1.xyz), dot(nw, m2.xyz));\n"
            "            float3 wl = gl_lc0;\n");
    for (int i = 0; rays && i < vk->nlights; ++i)
        if (vk->light_type[i] == 3)
            sb_printf(b, "            wl += u.light[%d].diffuse.rgb * saturate(dot(nv, u.light[%d].dir.xyz));\n", i, i);
    if (rays)
        sb_printf(b,
            "            float3 hc = tc * saturate(vc * wl) * 2.0;\n"
            "            gl_sky = lerp(gl_sky, hc, 1.0 - smoothstep(110.0, 160.0, th));\n"
            "          }\n"
            "        }\n"
            "      }\n");
    sb_printf(b,
        "      cur.rgb = lerp(cur.rgb, gl_sky, gl_m * saturate(gl_f + 0.10)) + gl_m * (gl_spc * 0.9 + gl_glow);\n"
        "    }\n"
        "  }\n");
}
