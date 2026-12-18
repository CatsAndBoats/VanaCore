/* Living Sand's pixel functions (GfxFsKey.sand; sand.c, sand_prints.h, sand_air.h): 1 the sand's surface, 2 the heat's shimmer,
 * 3 the grains and dust in the air. All three read the scene's colour copy (stage 6) and depth copy (stage 7); the surface also
 * the grain's tile (stage 3), the ripples' tile (stage 4) and the prints' map (stage 5). Their values in texture matrices 0 to 2, each read transposed (row
 * k is the matrix's floats 4k to 4k + 3):
* The surface's corners: t0 the smooth normal (0.5 + n / 2, y down) and the shore's wetness, t1 the world (y down), t2.x the
 * crest's sharpness.
 *   texm[0] (surface, particles): the sun toward it (world, y up) and its brightness; its colour and the ambient's brightness;
 *           the camera (y up) and the time (wrapped: sand.c SD_TIME_WRAP); the wind's way (x, z), its strength, the night
 *   texm[1]: ripples, depth, glints, wet; drift, quality, debug view, the rain's wetness; the prints' window's middle (x, z),
 *           1 over its span, its reach; the fog's start and end, the ripples' way (cos, sin)
 *   texm[2]: the depth copy's values (projection 10, 14, its sign, min z; the range, the copies' width and height, indoors);
 *           the fog's colour, day to night; the ambient's colour, inside
 *   (the shimmer: texm[0] the view's rotation undone (9 floats), the time, the heat, the viewport's height; the storm's wall
 *   (how much of it stands, the way upwind as an angle, the storm's own time for it and the twisters, its height: 1 a sand storm's); texm[1] the sun toward it and its brightness,
 *   the haze's colour and strength, the sun's colour, the ambient's and the night; texm[2] as above)
 * gfx_hlsl.c includes this before emit_ff_fs; it is no file of its own. */
#pragma once

/* the functions every sand pass has: a hash, a value noise, the depth copy to a view z. SD_COPY, SD_DEPTH, SD_RIP and SD_PRN
 * are the stages' samples, defined first (emit_sand_functions) as the back end names its textures */
static const char k_sand_common[] =
    "float sd_hash(float2 p) { float3 q = frac(float3(p.xyx) * float3(0.1031, 0.1030, 0.0973)); q += dot(q, q.yzx + 33.33); return frac((q.x + q.y) * q.z); }\n"
    "float sd_noise(float2 p) { float2 i = floor(p), f = frac(p); f = f * f * (3.0 - 2.0 * f);\n"
    "  return lerp(lerp(sd_hash(i), sd_hash(i + float2(1, 0)), f.x), lerp(sd_hash(i + float2(0, 1)), sd_hash(i + float2(1, 1)), f.x), f.y); }\n"
    /* ... and one that repeats every 256 cells each way, for what scrolls with a wrapped time: where the time's wrap moves the
     * read by a whole number of repeats (its rate times the wrap a multiple of 256: sand.c SD_TIME_WRAP), nothing jumps */
    "float sd_noisew(float2 p) { float2 i = floor(p), f = frac(p); f = f * f * (3.0 - 2.0 * f);\n"
    "  i -= 256.0 * floor(i / 256.0); float2 j = i + 1.0; j -= 256.0 * step(256.0, j);\n"
    "  return lerp(lerp(sd_hash(i), sd_hash(float2(j.x, i.y)), f.x), lerp(sd_hash(float2(i.x, j.y)), sd_hash(j), f.x), f.y); }\n"
    "float sd_viewz(float d, float4x4 C) {\n"
    "  d = (d - C[0].w) / max(C[1].x, 1e-6);\n"
    "  float z = C[0].y / (d * C[0].z - C[0].x);\n"
    "  return d >= 0.999999 || !(z * C[0].z > 0.0) ? 1e6 : abs(z);\n"
    "}\n";

/* the surface's own: the ripples and the prints as one height field over the ground (yalms, 0 the sand as the game has it),
 * read at a point of the world (x, z) */
static const char k_sand_surface_fns[] =
    "static float2 sd_w1 = float2(1, 0), sd_w2 = float2(0, 1);\n"
    "static float sd_lod1 = 0.0, sd_lod2 = 0.0, sd_ra = 0.0, sd_pon = 0.0, sd_prad = 0.0, sd_pinv = 0.0;\n"
    "static float2 sd_pc = float2(0, 0), sd_wp1 = float2(0, 0), sd_wp2 = float2(0, 0);\n"
    "#define SD_K1 0.625\n" /* the tile's repeats a yalm: 16 ripples in 1.6 yalms, fine and many */
    "#define SD_K2 0.045\n" /* broad low swells under them: 16 in 22 yalms (a second set of ripples across the first, half a yalm
                               * apart, cut them into rows of short scales) */
    "float2 sd_uv1(float2 xz) { return float2(dot(xz, sd_w1), dot(xz, float2(-sd_w1.y, sd_w1.x))) * SD_K1 + sd_wp1; }\n"
    "float2 sd_uv2(float2 xz) { return float2(dot(xz, sd_w2), dot(xz, float2(-sd_w2.y, sd_w2.x))) * SD_K2 + sd_wp2; }\n"
    /* two kinds of ripple ground, each in its own stretches of the dunes by a slow noise (sd_wa, sd_wb: how much of each): the
     * coarse wavy ones, and fine straighter ones turned off them (the same tile, smaller, its own warp). Neither where the
     * two would meet: each dies away into a strip of smooth sand (laid across each other they wove; one cut off at the
     * other's edge was a line drawn on the ground) */
    "static float2 sd_w3 = float2(1, 0), sd_wp3 = float2(0, 0);\n"
    "static float sd_lod3 = 0.0, sd_wa = 1.0, sd_wb = 0.0;\n"
    "#define SD_K3 0.96\n"
    "float2 sd_uv3(float2 xz) { return float2(dot(xz, sd_w3), dot(xz, float2(-sd_w3.y, sd_w3.x))) * SD_K3 + sd_wp3; }\n"
    "float sd_ripple(float2 xz) {\n"
    "  float h = 0.3 * (sd_wa + sd_wb) * (SD_RIP(sd_uv2(xz), sd_lod2).r - 0.5);\n"
    "  if (sd_wa > 0.001) h += sd_wa * (SD_RIP(sd_uv1(xz), sd_lod1).r - 0.5);\n"
    "  if (sd_wb > 0.001) h += sd_wb * 0.75 * (SD_RIP(sd_uv3(xz), sd_lod3).r - 0.5);\n"
    "  return h;\n"
    "}\n"
    "float sd_prints(float2 xz, out float dis) {\n"
    "  float4 p = SD_PRN(xz * sd_pinv);\n"
    "  float2 o = abs(xz - sd_pc);\n"
    "  float f = sd_pon * (1.0 - smoothstep(sd_prad - 4.0, sd_prad, max(o.x, o.y)));\n"
    "  dis = p.g * f;\n"
    "  return (p.r * 255.0 - 128.0) * 0.001 * f;\n"
    "}\n"
    /* the scene's copy at pixel q if what is there lies about as far as this pixel's sand (else none): taps to the side never
     * pick up a character standing on it (a ghost of its legs in the sand round them) */
    "static float sd_zs = 0.0;\n"
    "float4 sd_sand_at(float2 q, float2 wsz, float4x4 C) {\n"
    "  float z = sd_viewz(SD_DEPTH(q / wsz).r, C);\n"
    "  return abs(z - sd_zs) < 0.12 + sd_zs * 0.03 ? float4(SD_COPY(q / wsz).rgb, 1.0) : float4(0, 0, 0, 0);\n"
    "}\n"
    /* the wind in the sand itself: grains hopping downwind (saltation), small streaks of the surface's own height running with
     * the wind, so the ripples' light and shade flickers and flows as the sand moves through them (sd_fw its way, sd_ft how far
     * along it the streaks have run, sd_fa how much) */
    "static float2 sd_fw = float2(1, 0);\n"
    "static float sd_ft = 0.0, sd_fa = 0.0;\n"
    "float sd_salt(float2 xz) {\n"
    "  float2 q = float2(dot(xz, sd_fw), dot(xz, float2(-sd_fw.y, sd_fw.x)));\n"
    /* (broad and few: fine and close-set, a comb of them across the ripples cut every crest into rows of short pieces) */
    "  float a = sd_noisew(float2(q.x * 1.6 - sd_ft * 2.0, q.y * 4.5));\n"
    "  float b = sd_noisew(float2(q.x * 0.7 - sd_ft * 0.8, q.y * 1.6) + 5.0);\n"
    "  return (a * b - 0.25) * 0.45;\n"
    "}\n"
    "float sd_height(float2 xz) {\n"
    "  float dis; float hp = sd_prints(xz, dis);\n"
    "  return sd_ra * (sd_ripple(xz) + (sd_fa > 0.0 ? sd_fa * sd_salt(xz) : 0.0)) * (1.0 - dis) + hp;\n"
    "}\n";

/* The surface (sand 1): the pixel's own place on the sand (t1, the world; t0 the smooth normal and the shore's wetness), tested
 * against the depth copy by hand; the ripples' way bent across the dunes by a slow noise; the view walked into the height field
 * (parallax: the game's own sand read again from the copy where the carved surface is seen); the bent normal; the sun's shade
 * from the ripples and the prints; the game's light changed only by the new surface (its own colour, its own shade kept); the
 * prints' hollows darker; the shore's and the rain's wet sand; the grains' glints; sand blowing along the ground; faded into
 * the fog */
static const char k_sand_surface_a[] =
    "  float4x4 SA = transpose(u.texm[0]), SB = transpose(u.texm[1]), SC = transpose(u.texm[2]);\n"
    "  float2 px = vin.pos.xy, wsz = SC[1].yz;\n"
    "  float3 Pw = vin.t1.xyz;\n"
    "  float3 P = float3(Pw.x, -Pw.y, Pw.z);\n"
    "  float fp = max(length(fwidth(Pw.xz)), 1e-5);\n"
    /* the ripples lie across the zone's wind, bent gently across the dunes by a slow warp of where they're read (never by turning
     * the world's coordinates: a turn of a few degrees at a few hundred yalms from the zone's middle drew them as rings) */
    "  float2 pw = SB[3].zw;\n"
    "  sd_w1 = pw;\n"
    /* the wind moves them (texm[3]: how far they've crept downwind, in the tile's widths, and how far the slow warp has moved
     * on): barely in a breeze, a ripple's width in some seconds in a sand storm, their bends shifting as they go */
    "  float4x4 SD = transpose(u.texm[3]);\n"
    "  sd_wp1 = float2(sd_noise(P.xz / 21.0 + SD[0].y) - 0.5, sd_noise(P.xz / 17.0 + 5.3 - SD[0].y) - 0.5) * 0.6 + float2(SD[0].x, 0.0);\n"
    "  sd_wp2 = float2(sd_noise(P.xz / 37.0 + 9.1) - 0.5, sd_noise(P.xz / 29.0 + 1.7) - 0.5) * 1.2;\n"
    "  sd_w2 = float2(sd_w1.x * 0.825 - sd_w1.y * 0.565, sd_w1.x * 0.565 + sd_w1.y * 0.825);\n"
    "  sd_w3 = float2(sd_w1.x * 0.9 - sd_w1.y * 0.436, sd_w1.x * 0.436 + sd_w1.y * 0.9);\n"
    "  sd_wp3 = float2(sd_noise(P.xz / 31.0 + 2.9) - 0.5, sd_noise(P.xz / 26.0 + 8.1) - 0.5) * 0.35 + float2(SD[0].x * 1.5, 0.0);\n"
    /* their lines wander and their spacing changes from place to place by the world's own noise, which never repeats (the
     * tile's own bends come round again every tile, and read as rows): read off the world turned a fixed way, so the noise's
     * grid lies along nothing of theirs */
    "  float2 qr = float2(P.x * 0.857 - P.z * 0.515, P.x * 0.515 + P.z * 0.857);\n"
    "  float mw = (sd_noise(qr * 0.43 + 4.4) - 0.5) * 0.11 + (sd_noise(qr * 1.17 + 17.2) - 0.5) * 0.035;\n"
    "  sd_wp1.x += mw; sd_wp3.x += mw * 1.54;\n"
    /* (the strip between the two kinds a yalm or so wide on the ground, by how far the pixel lies from where the noise
     * crosses its middle: taken by the noise's value alone, the strip was 40 yalms of bare sand where the noise ran level) */
    "  float mk = sd_noise(P.xz / 38.0 + 11.0);\n"
    "  float2 mg = float2(sd_noise((P.xz + float2(0.5, 0.0)) / 38.0 + 11.0), sd_noise((P.xz + float2(0.0, 0.5)) / 38.0 + 11.0)) - mk;\n"
    "  float mkw = smoothstep(0.4, 2.2, abs(mk - 0.5) / max(length(mg) * 2.0, 0.004));\n"
    "  sd_wa = mk < 0.5 ? mkw : 0.0; sd_wb = mk < 0.5 ? 0.0 : mkw;\n"
    "  sd_lod1 = SD_RIP_LOD(sd_uv1(P.xz)); sd_lod2 = SD_RIP_LOD(sd_uv2(P.xz)); sd_lod3 = SD_RIP_LOD(sd_uv3(P.xz));\n"
    /* the grain's tile (stage 3; sand_grain.h), at 4 yalms and turned at 1.3: its levels of detail here, before any branch,
     * by the pixel's longer side on the ground (the sampler's own level goes by the shorter, for its anisotropic looks, and a
     * look at a set level has none: seen low over the ground each row of pixels then read grains far from the next row's,
     * and the sand lay in rows that cut the ripples into short pieces) */
    "  float2 gdx = ddx(P.xz), gdy = ddy(P.xz);\n"
    "  float gl1 = max(0.5 * log2(max(dot(gdx, gdx), dot(gdy, gdy)) * 65536.0) - 0.25, 0.0), gl2 = gl1 + 1.62;\n"
    "  float zo = abs(vin.ez);\n"
    "  float zs = sd_viewz(SD_DEPTH(px / wsz).r, SC);\n"
    "  if (zs < zo - (0.05 + zo * 0.004) || zs > zo + 0.4 + zo * 0.02) discard;\n"
    "  sd_zs = zs;\n"
    "  float3 N0 = vin.t0.xyz * 2.0 - 1.0; float3 N = normalize(float3(N0.x, -N0.y, N0.z));\n"
    "  float3 cam = SA[2].xyz; float3 Vd = cam - P; float dist = length(Vd); float3 V = Vd / max(dist, 1e-4);\n"
    "  float fogk = 1.0 - saturate((dist - SB[3].x) / max(SB[3].y - SB[3].x, 1.0));\n"
    "  float3 L = SA[0].xyz; float sunb = SA[0].w, ambb = SA[1].w;\n"
    "  float indoor = saturate(SC[1].w + SC[3].w);\n"
    /* (the rain's share stays off the sand's last ring of triangles and comes in over the next, level at both ends: the ground
     * past the border isn't the sand's to darken - a strip of sand the collision calls rock along a cliff's foot, say - and
     * wet to the border, or fading straight across the corners' values, the wet sand ended along the triangles' edges in a
     * line, through the rain and till it had dried) */
    "  float wetv = saturate((vin.t0.w + SB[1].w * 0.75 * (1.0 - indoor) * smoothstep(0.5, 1.0, vin.t2.y)) * SB[0].w);\n"
    "  float crest = vin.t2.x;\n"
    "  float steep = smoothstep(0.80, 0.93, N.y);\n"
    "  sd_ra = 0.017 * SB[0].x * SB[0].y * steep * (1.0 - 0.7 * wetv) * (1.0 - 0.5 * crest) * (1.0 - 0.6 * indoor) * (1.0 - 0.6 * smoothstep(10.0, 45.0, dist));\n"
    /* not one comb of unbroken lines: the ripples stand in bundles of a few crests that run some yalms and end, each crest at
     * a place of its own, with bare sand between (a noise drawn out along the crests, one fine across them so neighbours end
     * apart, and a rounder one for bare patches a few yalms wide) - cut off over half a yalm, not faded over many (dying away
     * across wide patches, they looked like a blur laid over parts of the sand); deeper in some places than others; and none
     * by the sand's own edge, where it meets a path, a wall or the grass (the mesh's fade, t2's second) */
    "  float2 qc = float2(dot(P.xz, pw), dot(P.xz, float2(-pw.y, pw.x))) + mw * 6.0;\n"
    "  float cvn = 0.4 * sd_noise(qc * float2(1.6, 0.3) + 3.7) + 0.25 * sd_noise(qc * float2(5.0, 0.45) + 21.3) + 0.35 * sd_noise(qr / 4.7 + 1.3);\n"
    "  float rcov = smoothstep(0.41, 0.48, cvn) * (sd_wa + sd_wb) * smoothstep(0.0, 0.6, vin.t2.y);\n"
    "  sd_ra *= rcov * lerp(0.7, 1.15, sd_noise(P.xz / 6.0 + 1.3));\n"
    /* none of it on the patches of green the game paints over sand ground (green over the red and the blue, whatever the
     * light's colour): there the ground is the game's own, to the end (the last mix leaves it as it was) */
    "  float3 cg = SD_COPY(vin.pos.xy / SC[1].yz).rgb;\n"
    "  float veg = saturate((cg.g - max(cg.r, cg.b * 1.05)) / max(cg.g, 0.05) * 7.0);\n"
    "  sd_ra *= 1.0 - veg;\n"
    /* gentler at the feet: as deep there as they read well from a way off, they were harsh ridges with black between them */
    "  sd_ra *= lerp(0.5, 1.0, smoothstep(3.0, 14.0, dist));\n"
    "  sd_fw = SA[3].xy; sd_ft = SD[1].x;\n"
    "  sd_fa = 1.0 * SB[1].x * saturate(0.3 + SA[3].z) * (1.0 - indoor) * (1.0 - smoothstep(15.0, 35.0, dist));\n"
    "  sd_pc = SB[2].xy; sd_pinv = SB[2].z; sd_prad = SB[2].w; sd_pon = SB[2].w > 0.0 ? 1.0 : 0.0;\n"
    "  float3 c0 = SD_COPY(px / wsz).rgb;\n"
    "  float k = max(dot(V, N), 0.06);\n"
    /* the parallax: from over the highest a rim stands down to under the deepest print, in steps fewer with distance; the hit
     * by the secant between the steps either side of it */
    /* the search spans what is there: the ripples' height and the prints' near the pixel (two looks along the view) */
    "  float pd0, pd1; float hq0 = sd_prints(P.xz, pd0), hq1 = sd_prints(P.xz + V.xz * (0.12 / k), pd1);\n"
    "  float htop = sd_ra * 0.75 + max(max(hq0, hq1), 0.0) + 0.004, hbot = -sd_ra * 0.75 + min(min(hq0, hq1), 0.0) - 0.006;\n"
    "  float hh = 0.0; bool hit = false;\n"
    "  int steps = SB[1].y > 0.5 && dist < 30.0 ? (int)lerp(20.0, 6.0, saturate(dist / 30.0)) : 0;\n"
    /* each pixel's steps a little off its neighbours' (a noise fixed to the screen, which the upscaler smooths): no bands where a
     * step's layer would show */
    "  float ign = frac(52.9829189 * frac(dot(px, float2(0.06711056, 0.00583715))));\n"
    "  float hp0 = htop, H0 = sd_height(P.xz + V.xz * (htop / k));\n"
    "  [loop] for (int i = 1; i <= steps; ++i) {\n"
    "    float h = lerp(htop, hbot, saturate(((float)i - ign) / (float)steps));\n"
    "    float H = sd_height(P.xz + V.xz * (h / k));\n"
    "    if (H >= h) { float t = (hp0 - H0) / max((hp0 - H0) - (h - H), 1e-6); hh = lerp(hp0, h, saturate(t)); hit = true; break; }\n"
    "    hp0 = h; H0 = H;\n"
    "  }\n"
    "  float2 xz = hit ? P.xz + V.xz * (hh / k) : P.xz;\n"
    "  if (hit) {\n"
    "    float3 F = P + V * (hh / k) - N * hh;\n"
    "    float4 cf = mul(u.wvp, float4(F.x, -F.y, F.z, 1.0)), cp = mul(u.wvp, float4(Pw, 1.0));\n"
    "    float2 dpx = (cf.xy / cf.w - cp.xy / cp.w) * float2(0.5, -0.5) * u.vp.zw;\n"
    "    float4 sp = all(abs(dpx) < 64.0) ? sd_sand_at(px + dpx, wsz, SC) : float4(0, 0, 0, 0);\n"
    "    if (sp.w > 0.0) c0 = sp.rgb;\n"
    "  }\n"
    /* the game's sand is a small picture stretched wide: close to, a mottle of soft blotches and squiggles a hand or two across.
     * Real sand at arm's length is even, its texture the grain's, the ripples' and the glints'. Near the camera its brightness
     * is eased toward its soft average over some third of a yalm of ground (eight looks about the pixel, turned by a hash of
     * the pixel that changes each frame, so what is left of their pattern is fine noise the upscaler averages away - turned by
     * the parallax's own noise, which repeats every 15 pixels, they printed a lattice of bricks on the sand; only sand at the
     * pixel's own depth counts), its colour kept */
    "  {\n"
    "    float br = clamp(0.3 / fp, 4.0, 90.0), ba = sd_hash(px + frac(SA[2].w * float2(7.13, 3.71)) * 97.0) * 6.2831853;\n"
    "    float2 bx = float2(cos(ba), sin(ba));\n"
    "    float4 sb4 = float4(0.0, 0.0, 0.0, 0.0);\n"
    "    [unroll] for (int bi = 0; bi < 8; ++bi) {\n"
    "      float an = (float)bi * 2.3999632, rr = br * sqrt(((float)bi + 0.5) / 8.0);\n"
    "      float2 o = float2(cos(an), sin(an)) * rr;\n"
    "      sb4 += sd_sand_at(px + float2(o.x * bx.x - o.y * bx.y, o.x * bx.y + o.y * bx.x), wsz, SC);\n"
    "    }\n"
    "    float3 cb = sb4.w > 0.0 ? sb4.rgb / sb4.w : c0;\n"
    "    float lc = dot(c0, float3(0.3, 0.59, 0.11)), lb = dot(cb, float3(0.3, 0.59, 0.11));\n"
    "    c0 *= lerp(1.0, lb / max(lc, 1e-3), 0.9 * saturate(SB[0].x) * saturate(2.0 - dist / 40.0));\n"
    "  }\n";

static const char k_sand_surface_b[] =
    /* the bent normal; the sun's shade over the height field from the hit, a few taps toward it */
    "  float e = 0.012;\n"
    "  float dis; float hp = sd_prints(xz, dis);\n"
    "  float Hc = sd_height(xz), Hx = sd_height(xz + float2(e, 0.0)), Hz = sd_height(xz + float2(0.0, e));\n"
    /* the grain (texm[3]'s fourth float): its brightness and warmth only, read at the ground's own place and not where the walk
     * into the ripples came out (that place steps from pixel to pixel with the walk's noise: nothing to the smooth ripples,
     * but grains read there were shuffled in rows across them). Its height is not bent into the normal: the sun's shade on
     * each grain broke the ripples' own into rows of short pieces. Less on wet sand */
    "  float grain = SD[0].w * (1.0 - smoothstep(18.0, 45.0, dist)) * (1.0 - 0.5 * wetv);\n"
    "  float4 gA = float4(0.5, 0.5, 0.5, 1.0), gB = gA;\n"
    "  if (grain > 0.0) {\n"
    "    gA = SD_GRN(P.xz * 0.25, gl1); gB = SD_GRN(float2(P.x * 0.8 - P.z * 0.6, P.x * 0.6 + P.z * 0.8) * 0.77, gl2);\n"
    "  }\n"
    "  float3 Nn = normalize(N + float3(-(Hx - Hc) / e, 0.0, -(Hz - Hc) / e));\n"
    "  float sh = 1.0;\n"
    "  if (sunb > 0.0 && SB[1].y > 0.5 && dist < 22.0 && dot(N, L) > 0.0) {\n"
    "    float kl = max(dot(L, N), 0.03);\n"
    "    [loop] for (int j = 0; j < 10; ++j) {\n"
    "      float d = 0.012 * pow((float)j + 0.5 + ign, 1.3);\n"
    "      float hs = sd_height(xz + L.xz * d);\n"
    "      sh = min(sh, 1.0 - saturate((hs - (Hc + d * kl)) / 0.007));\n"
    "    }\n"
    "    sh = lerp(1.0, sh, saturate(1.5 - dist / 15.0));\n"
    "  }\n"
    /* the light as the game gave it (the smooth normal) and as the carved surface takes it */
    "  float nl0 = saturate(dot(N, L)), nl1 = saturate(dot(Nn, L)) * lerp(0.6, 1.0, sh);\n"
    /* by the share of the light that comes from the sun, not by its brightness (the scene's may be anything, or none: no change) */
    "  float amr = clamp(ambb / max(sunb, 1e-3), 0.5, 3.0);\n"
    "  float ratio = sunb > 1e-3 ? clamp((amr + nl1) / (amr + nl0), 0.35, 1.9) : 1.0;\n"
    /* the ripples in any light: their crests a shade paler and their troughs darker (finer grains on top, the coarse ones and a
     * little shade in the hollows), whatever the sun's angle - at noon under cloud the light alone barely shows them */
    "  float rn = clamp((Hc - hp) / max(sd_ra, 1e-4), -1.0, 1.0) * saturate(sd_ra / 0.006);\n"
    "  float3 c = c0 * ratio * (1.0 + 0.15 * rn * SB[0].x);\n"
    /* ... and its brightness and warmth over the game's colour, which keeps the zone's own sand: a fine tooth, well under the
     * ripples' own light and shade (as strong as theirs, the speckle hid their slopes and left the crests in broken rows),
     * and plainer to see on the bare sand between them, which has nothing else of its own */
    "  c *= 1.0 + ((gA.g - 0.5) + 0.7 * (gB.g - 0.5)) * lerp(0.5, 0.2, rcov) * grain;\n"
    "  c *= 1.0 + ((gA.b - 0.5) + 0.5 * (gB.b - 0.5)) * float3(0.022, 0.003, -0.025) * grain;\n"
    "  c *= 1.0 - 0.4 * smoothstep(0.0, 1.0, saturate(-hp / (0.06 * max(SB[0].y, 0.2))));\n" /* a print's hollow: less of the sky reaches it */
    "  c *= 1.0 - 0.05 * dis;\n"
    /* the cool of the shade: the side turned from the sun a little bluer by day, as the sky lights it */
    "  float day = saturate(SC[2].w * 0.5 + 0.5) * (1.0 - indoor);\n"
    "  c *= lerp(float3(1, 1, 1), float3(0.94, 0.98, 1.06), (1.0 - nl1) * 0.4 * day * (sunb > 0.0 ? 1.0 : 0.0));\n";

static const char k_sand_surface_c[] =
    /* wet: darker, a little richer, glossy - the sky's colour at a glance and the sun's sharp highlight */
    "  float lw = dot(c, float3(0.3, 0.59, 0.11));\n"
    "  c = lerp(c, lerp(float3(lw, lw, lw), c, 1.25) * 0.58, wetv);\n"
    "  float fr = 0.02 + 0.98 * pow(1.0 - saturate(dot(V, Nn)), 5.0);\n"
    "  c += wetv * fr * SC[2].rgb * 0.45;\n"
    "  c += wetv * sunb * SA[1].rgb * pow(saturate(dot(reflect(-L, Nn), V)), 90.0) * 0.8 * sh;\n"
    /* the grains' glints: a facet in some of the cells of the sand (cells no smaller than a pixel and a bit), each turned its own
     * way off the surface, flashing where it mirrors the sun (or the moon) to the eye; a point in its cell where cells are large */
    "  if (SB[0].z > 0.0 && sunb > 0.0) {\n"
    "    float gl = 0.0;\n"
    "    [unroll] for (int s = 0; s < 2; ++s) {\n"
    "      if (s == 1 && SB[1].y < 0.5) break;\n"
    "      float cs = max(s == 0 ? 0.009 : 0.0045, fp * 1.0);\n"
    "      float2 cid = floor(xz / cs);\n"
    "      float hsh = sd_hash(cid + s * 17.0);\n"
    "      if (hsh < (s == 0 ? 0.5 : 0.55)) {\n"
    "        float3 rn = float3(sd_hash(cid + 1.7), sd_hash(cid + 3.1), sd_hash(cid + 5.3)) * 2.0 - 1.0;\n"
    "        float3 m = normalize(Nn + rn * 0.65);\n"
    "        float2 ctr = float2(sd_hash(cid + 7.9), sd_hash(cid + 9.4)) * 0.6 + 0.2;\n"
    "        float spot = saturate(1.0 - length(frac(xz / cs) - ctr) / max(0.22, fp / cs));\n"
    "        gl += pow(saturate(dot(reflect(-L, m), V)), 500.0) * spot * (s == 0 ? 1.0 : 0.7);\n"
    "      }\n"
    "    }\n"
    "    c += gl * SB[0].z * 6.0 * sunb * SA[1].rgb * float3(1.0, 0.94, 0.82) * sh * (1.0 - wetv) * saturate(nl0 * 3.0) * (1.0 - 0.8 * dis)\n"
    "       * (1.0 - 0.8 * saturate(SA[3].w));\n" /* (by the moon, a faint few) */
    "  }\n"
    /* the sun low behind the viewer: the sand's glow back toward it (its grains' own shade hidden) */
    "  c *= 1.0 + 0.14 * pow(saturate(dot(V, L)), 6.0) * (sunb > 0.0 ? 1.0 : 0.0) * (1.0 - wetv);\n";

/* The glow (sand.glow; texm[3]'s third float): the sand's own light, as in a painted desert - the sun's sheen skimming off the
 * grains toward the eye, wide and soft, along the ripples' faces turned to it (the more the lower the sun); the sand seen at a
 * glance paler with the sky's light; the dunes' crests lit through against the sun; and a fine gold shimmer of grains in the
 * sun's path, each cell of the sand a facet turned its own way, lighting as the eye moves */
static const char k_sand_surface_glow[] =
    "  float glow = SD[0].z * (1.0 - wetv) * (1.0 - indoor) * (sunb > 0.0 ? 1.0 : 0.0);\n"
    "  if (glow > 0.0) {\n"
    "    float3 Hv = normalize(L + V);\n"
    "    float3 sunc = SA[1].rgb * float3(1.0, 0.9, 0.72) * sunb * (1.0 - 0.7 * saturate(SA[3].w));\n"
    "    float low = 1.0 - saturate(L.y * 1.6);\n"
    "    float lit = saturate(nl1 * 4.0) * lerp(0.6, 1.0, sh);\n"
    "    float nh = saturate(dot(Nn, Hv));\n"
    "    c += glow * (pow(nh, 36.0) * (0.14 + 0.46 * low) + pow(nh, 7.0) * 0.10 * low) * lit * sunc;\n"
    "    float rim = pow(1.0 - saturate(dot(Nn, V)), 4.0);\n"
    "    c += glow * rim * 0.10 * (SC[3].rgb * 0.5 + sunc * saturate(nl1 * 2.0 + 0.2));\n"
    "    c += glow * crest * pow(saturate(-dot(V, L)), 3.0) * 0.25 * sunc;\n"
    "    if (SB[0].z > 0.0 && SB[1].y > 0.5 && dist < 70.0) {\n"
    "      float cs = max(0.006, fp * 1.2);\n"
    "      float2 cid = floor(xz / cs);\n"
    "      float3 rn3 = float3(sd_hash(cid + 21.7), sd_hash(cid + 13.1), sd_hash(cid + 35.3)) * 2.0 - 1.0;\n"
    "      float3 m3 = normalize(Nn + rn3 * 0.5);\n"
    "      float2 ctr = float2(sd_hash(cid + 27.9), sd_hash(cid + 19.4)) * 0.6 + 0.2;\n"
    "      float spot = saturate(1.0 - length(frac(xz / cs) - ctr) / max(0.3, fp / cs));\n"
    "      float g3 = pow(saturate(dot(m3, Hv)), 160.0) * spot;\n"
    "      c += glow * SB[0].z * g3 * 5.0 * sunc * lit * (1.0 - 0.8 * dis) * (1.0 - smoothstep(40.0, 70.0, dist));\n"
    "    }\n"
    "  }\n";


static const char k_sand_surface_d[] =
    "  float view = SB[1].z;\n"
    "  if (view > 0.5 && view < 1.5) c = lerp(c, float3(1.0, 0.1, 0.8), 0.45);\n"
    "  else if (view > 1.5 && view < 2.5) c = Nn * 0.5 + 0.5;\n"
    "  else if (view > 2.5 && view < 3.5) c = float3(saturate(0.5 + hp * 8.0), dis, saturate(-hp * 20.0));\n"
    "  else if (view > 3.5) c = float3(sd_wa, sd_wb, 0.0) * saturate(sd_ra / (0.017 * max(SB[0].x * SB[0].y, 1e-3))) + float3(0.0, 0.0, 0.15);\n"
    "  float4 col = float4(lerp(SD_COPY(px / wsz).rgb, c, view > 0.5 ? 1.0 : fogk * saturate(vin.t2.y) * (1.0 - veg)), 1.0);\n";

/* The shimmer (sand 2): the copy read wavering where the view ray runs low over far ground, rising with the heat; and the desert's
 * haze, the far dunes into a warm haze of fine dust that glows toward the sun (texm[1]: the sun toward it, y up, and its
 * brightness; the haze's colour and strength; its sun's colour) */
static const char k_sand_shimmer[] =
    "  float4x4 SA = transpose(u.texm[0]), SB = transpose(u.texm[1]), SC = transpose(u.texm[2]);\n"
    "  float2 px = vin.pos.xy, wsz = SC[1].yz;\n"
    "  float z = sd_viewz(SD_DEPTH(px / wsz).r, SC);\n"
    "  float2 ndc = float2((px.x - u.vp.x) / u.vp.z * 2.0 - 1.0, 1.0 - (px.y - u.vp.y) / u.vp.w * 2.0);\n"
    "  float3 pe = float3(ndc.x * u.params2.z, ndc.y * u.params2.w, SC[0].z);\n"
    "  float3x3 R = float3x3(SA[0].xyz, float3(SA[0].w, SA[1].xy), float3(SA[1].zw, SA[2].x));\n"
    "  float3 dw = mul(pe, R); dw.y = -dw.y; float dl = length(dw); dw /= max(dl, 1e-5);\n"
    "  float dist = z * dl;\n"
    "  float el = dw.y;\n"
    "  float sky = z >= 1e5 ? 1.0 : 0.0;\n"
    "  float w = SA[2].z * (sky > 0.5 ? 0.45 * (1.0 - smoothstep(0.0, 0.05, el)) * step(-0.01, el)\n"
    "                                  : smoothstep(18.0, 80.0, dist) * (1.0 - smoothstep(0.02, 0.14, abs(el + 0.02))));\n"
    /* ... and over the hot ground further off where the view runs low along it (nearer, a wobble of the ground's own picture
     * read as the sand swimming under the ripples) */
    "  w = max(w, SA[2].z * 0.4 * smoothstep(25.0, 45.0, dist) * (1.0 - smoothstep(0.05, 0.2, abs(el))) * (1.0 - sky));\n"
    /* ... and the heat rising off the characters baking in the sun: over their heads and shoulders, wavering up (texm[3]: up to
     * 4, each the top of the head on the screen, half the width and the height, pixels) */
    "  float2 offc = float2(0.0, 0.0);\n"
    "  float4x4 HA = transpose(u.texm[3]);\n"
    "  [unroll] for (int ci = 0; ci < 4; ++ci) {\n"
    "    float4 r = HA[ci];\n"
    "    if (r.w > 1.0) {\n"
    "      float ax = abs(px.x - r.x) / max(r.z, 1.0), ay = (px.y - r.y) / r.w;\n"
    "      float shp = (1.0 - smoothstep(0.55, 1.15, ax)) * smoothstep(-0.6, -0.1, ay) * (1.0 - smoothstep(0.08, 0.45, ay));\n"
    "      if (shp > 0.0) {\n"
    "        float t2 = SA[2].y;\n"
    "        float a1 = sd_noisew(float2(ax * 3.0 + ci * 7.0, ay * 9.0 + t2 * 4.0)) - 0.5;\n"
    "        float a2 = sd_noisew(float2(ax * 6.0 + 3.0, ay * 15.0 + t2 * 6.5)) - 0.5;\n"
    "        offc += float2(a2 * 0.6, a1 + 0.4 * a2) * shp * r.w * 0.012 * SA[2].z;\n"
    "      }\n"
    "    }\n"
    "  }\n"
    "  float4 col = float4(SD_COPY(px / wsz).rgb, 1.0);\n"
    "  if (w > 0.002 || any(offc != 0.0)) {\n"
    "    float t = SA[2].y, az = atan2(dw.x, dw.z);\n"
    "    float n1 = sd_noisew(float2(az * 160.0, el * 420.0 - t * 7.0)) - 0.5;\n"
    "    float n2 = sd_noisew(float2(az * 70.0 + 9.0, el * 260.0 - t * 4.6)) - 0.5;\n"
    "    float2 off = float2(n2 * 0.5, n1 + 0.5 * n2) * w * 2.2 * (SA[2].w / 1440.0) + offc;\n"
    "    col.rgb = SD_COPY((px + off) / wsz).rgb;\n"
    "  }\n"
    "  if (SB[1].w > 0.0) {\n"
    "    float hd = sky > 0.5 ? 400.0 : dist;\n"
    "    float f = (1.0 - exp(-max(hd - 12.0, 0.0) * 0.008)) * SB[1].w * (sky > 0.5 ? 0.6 * (1.0 - smoothstep(0.0, 0.25, el)) : 1.0);\n"
    "    float sun = pow(saturate(dot(dw, SB[0].xyz)), 4.0) * SB[0].w;\n"
    "    float3 hc = SB[1].rgb * (1.0 + 1.6 * sun * SB[2].rgb);\n"
    "    col.rgb = lerp(col.rgb, hc, saturate(f));\n"
    "  }\n";

/* The twisters (the shimmer's pass; sand_twister.h's values: texm[5] to [7] a funnel each - its foot and width there, its top
 * and width there, how much of it stands, its own number; the camera in texm[2]'s third row): where the view ray passes nearest a funnel's line, within
 * its width at that height (flaring upward, snaking as it stands), churning dust - the thicker the nearer its middle, wound
 * with streaks that climb round it (the angle counted from the side turned to the eye, so no seam shows; the streaks' turning
 * is the funnel's), lit from the sun's side, hidden by what the scene's depth has before it, fading into the sky at its top (the
 * dust thrown up round its foot is the game's own) */
static const char k_sand_twister[] =
    "  { [unroll] for (int ti = 0; ti < 3; ++ti) { float4x4 TW = transpose(u.texm[5 + ti]);\n"
    "   if (TW[2].y > 0.002) {\n"
    "    float3 ro = SC[2].xyz, A = TW[0].xyz, B = TW[1].xyz; float r0 = TW[0].w, r1 = TW[1].w, tt = SA[3].z + TW[2].z;\n"
    "    float3 ab = B - A; float len = max(length(ab), 1e-3); float3 ax = ab / len;\n"
    "    A -= ax * 3.0; len += 3.0;\n" /* (its foot a little under the ground: no end of it in sight) */
    "    float3 sunc = SB[2].rgb * SB[0].w;\n"
    "    float3 w0 = ro - A; float bb = dot(dw, ax), dd = dot(dw, w0), ee = dot(ax, w0);\n"
    "    float den = max(1.0 - bb * bb, 1e-4);\n"
    "    float hh = saturate((ee - bb * dd) / den / len);\n"
    "    float3 e1 = normalize(cross(ax, float3(1.0, 0.0, 0.0))), e2 = cross(ax, e1);\n"
    /* its width at this height: a narrow rope low down, flaring wide into the storm above, bulging as it churns */
    "    float R = lerp(r0, r1, pow(hh, 2.0)) * (1.0 + 0.3 * (sd_noise(float2(hh * 7.0 - tt * 0.25, (float)ti * 9.0)) - 0.5));\n"
    "    float3 Q = A + ax * (hh * len) + (e1 * sin(hh * 5.0 - tt * 0.45 + (float)ti) + e2 * cos(hh * 4.0 - tt * 0.35)) * (1.1 * R * hh * (1.0 - hh) * 2.0 + 0.5 * r0 * hh);\n"
    "    float trq = dot(Q - ro, dw);\n"
    "    float x = length(ro + dw * trq - Q) / max(R, 1e-3);\n"
    "    if (trq > 0.0 && x < 1.7) {\n"
    "      float xc = min(x, 0.999), chord = sqrt(1.0 - xc * xc);\n"
    "      float ent = max(trq - chord * R / sqrt(den), 0.0);\n"
    "      float3 P = ro + dw * ent;\n"
    "      float3 n = normalize(P - Q - ax * dot(P - Q, ax));\n"
    "      float sx = clamp(dot(ro + dw * trq - Q, normalize(cross(ax, dw))) / max(R, 1e-3), -1.7, 1.7);\n"
    /* (hy: the height up it in its own widths, at a third: a width a streak's height, over the 140 yalms it stands narrow at
     * its foot, laid it in thin bands across, the funnel striped) */
    "      float th = asin(clamp(sx, -1.0, 1.0)) + (sx - clamp(sx, -1.0, 1.0)), hy = len * atan(hh * sqrt(max(r1 - r0, 0.1) / r0)) / sqrt(r0 * max(r1 - r0, 0.1)) * 0.35;\n"
    "      float sp = th + tt * (0.7 - 0.35 * hh) + (float)ti * 3.0;\n"
    /* streaks of dust climbing round it, coarse and fine */
    "      float n1 = sd_noise(float2(sp * 1.6, hy * 1.0 - sp * 1.0)), n2 = sd_noise(float2(sp * 3.5 + 4.0, hy * 2.2 - sp * 2.2)), n3 = sd_noise(float2(sp * 7.0 + 9.0, hy * 4.5 - sp * 4.5));\n"
    "      float nz = n1 * 0.5 + n2 * 0.32 + n3 * 0.18;\n"
    "      float core = 1.0 - exp(-chord * 3.4 * (0.35 + 1.3 * nz) * (0.8 + 0.2 * hh));\n"
    "      core *= 1.0 - smoothstep(0.5 + 0.45 * nz, 1.0, x);\n"
    /* ... and a thin veil of it flung wider */
    "      float veil = (1.0 - smoothstep(0.8, 1.7, x)) * smoothstep(0.3, 0.75, n1 * 0.7 + n3 * 0.3) * 0.3;\n"
    "      float al = max(core, veil) * (1.0 - smoothstep(0.82, 1.0, hh));\n"
    "      float lit = saturate(dot(n, SB[0].xyz) * 0.65 + 0.35) * (x < 1.0 ? 1.0 : 0.8);\n"
    "      float3 tcol = float3(0.44, 0.31, 0.2) * (SB[3].rgb * 0.8 + sunc * lit * 0.9) * (0.55 + 0.8 * nz) * (0.75 + 0.25 * chord);\n"
    "      tcol = lerp(tcol, SB[1].rgb, 0.35 * (1.0 - exp(-max(ent - 12.0, 0.0) * 0.004)));\n"
    "      float cover = saturate(al * 0.96 * TW[2].y * (sky > 0.5 ? 1.0 : saturate((dist - ent * 0.88) / (3.0 + 0.1 * R))));\n"
    /* (one that stands beyond the storm's wall is behind it: hidden wherever the wall is, over the land under it too, where
     * the wall itself is thin and a stub of the funnel showed) */
    "      if (SA[3].x > 0.0 && ent > wh.z) {\n"
    "        cover *= 1.0 - saturate(SA[3].x) * sd_wall(wh.x, wh.y, SA[3].z, SA[3].w).x\n"
    "               * smoothstep(0.0, 0.6, 1.0 - smoothstep(0.75, 1.4, abs(wh.x)));\n"
    "      }\n"
    "      col.rgb = lerp(col.rgb, max((tcol - pfog.rgb * pfog.a) / (1.0 - pfog.a), 0.0), cover);\n"
    "    }\n"
    "  } } }\n";

/* the storm's wall (the shimmer's pass): one function of the way of looking, no billboards (overlapping discs showed their
 * edges). az the angle off the way upwind, el the tangent of the height over the horizon. Its thickness there (x), its billows
 * (y), how high in it (z) */
static const char k_sand_wall_fns[] =
    /* billows: rounded heads with sharp creases between them, at four sizes */
    "float sd_bil(float2 p) { return pow(abs(sd_noise(p) * 2.0 - 1.0), 0.7); }\n"
    /* (each size turned off the last: no grid of the noise's cells showing in the heads; and each rising faster than the one it
     * rides on, the small heads boiling up over the great ones: the wall rolls) */
    "float sd_fbm(float2 p, float t) { float2x2 r = float2x2(0.8, -0.6, 0.6, 0.8);\n"
    "  float2 p2 = mul(r, p) * 2.03 + float2(7.1, -t * 0.05), p3 = mul(r, p2) * 2.02 + float2(3.3 + t * 0.03, -t * 0.09), p4 = mul(r, p3) * 2.04 + float2(1.7, -t * 0.15);\n"
    "  return sd_bil(p) * 0.5 + sd_bil(p2) * 0.27 + sd_bil(p3) * 0.14 + sd_bil(p4) * 0.07; }\n"
    /* the height fog the composite lays over the scene after this pass (texm[4], gfx_height_fog's values, as gfx_hlsl.c's
     * emit_hfog reads them): its colour and how much of it at a place in the view's space. All 0 with no such fog */
    "float sd_fogrun(float d, float bd, float fl) {\n"
    "  float k = abs(bd) > 1e-4 ? (1.0 - exp(-bd)) / bd : 1.0;\n"
    "  if (bd < -fl) { float e = exp(fl); k = (e - 1.0 + (-bd - fl) * e) / -bd; }\n"
    "  return d * k;\n"
    "}\n"
    "float4 sd_hfog(float3 P, float4x4 H) {\n"
    "  float d = length(P), bd = dot(P, H[2].xyz), sl = length(H[3].xyz), hb = H[1].z, t0 = 0.0, t1 = 1.0;\n"
    "  if (hb <= 0.0) { if (bd < hb) t1 = hb / bd; } else if (bd <= hb) t1 = 0.0; else t0 = hb / bd;\n"
    "  float d0 = max(clamp(sl - 1.0, 0.0, d), t0 * d), d1 = max(t1 * d, d0), q = bd / max(d, 1e-5);\n"
    "  float run = sd_fogrun(d1, q * d1, H[1].x) - sd_fogrun(d0, q * d0, H[1].x);\n"
    "  float g = frac(H[1].y), cs = dot(P / max(d, 1e-5), H[3].xyz / max(sl, 1e-5));\n"
    "  float s = pow((1.0 - g) * (1.0 - g) / max(1.0 + g * g - 2.0 * g * cs, 1e-5), 1.5);\n"
    "  return float4(H[0].rgb + float3(H[1].w, H[2].w, H[3].w) * s, H[0].a > 0.0 ? min(1.0 - exp(-H[0].a * run), floor(H[1].y) * 0.001) : 0.0);\n"
    "}\n"
    /* where the view ray from ro meets the wall: it stands on a ring round the zone's sand, outside it (O its middle, at the
     * sand's mean height; rad its radius: sand.c ring), so it keeps its place in the world as the camera zooms and the player
     * runs about (one of the way of looking alone stayed with the camera; one round the player came along). The angle there
     * off the way upwind (up), its height over O's ground as a share of the radius (at three quarters: the wall a third taller
     * than it stood 100 yalms off), and how far along the ray */
    "float3 sd_wallhit(float3 ro, float3 dw, float3 O, float rad, float up) {\n"
    "  float2 p = ro.xz - O.xz, d = dw.xz;\n"
    "  float a = max(dot(d, d), 1e-6), b = dot(p, d), c = dot(p, p) - rad * rad;\n"
    "  float t = (-b + sqrt(max(b * b - a * c, 0.0))) / a;\n"
    "  float3 H = ro + dw * t - O;\n"
    "  float az = atan2(H.z, H.x) - up; az -= 6.2831853 * floor((az + 3.1415927) / 6.2831853);\n"
    "  return float3(az, H.y * 0.75 / rad, t);\n"
    "}\n"
    "float3 sd_wall(float az, float el, float t, float size) {\n"
    "  float span = 1.0 - smoothstep(0.75, 1.4, abs(az));\n"
    /* the dust climbs the wall's face (a head its own height in some 15 s), bent by a slow churn that moves on too */
    "  float2 q = float2(az, el) * 6.0;\n"
    "  float2 wp = float2(sd_noise(q * 0.45 + float2(3.0, -t * 0.02)), sd_noise(q * 0.45 + float2(9.0 + t * 0.012, -t * 0.03))) * 0.75;\n"
    "  float n = sd_fbm(q * 0.8 + wp + float2(t * 0.004, -t * 0.055), t);\n"
    "  float top = (0.30 + 0.22 * sd_noise(float2(az * 2.6 + 3.0, t * 0.02)) + 0.07 * sd_noise(float2(az * 9.0 + 1.0, t * 0.06))) * span * size;\n"
    "  float h = el - top - (n - 0.3) * 0.2 * span;\n"
    "  return float3((1.0 - smoothstep(-0.06, 0.02, h)) * smoothstep(0.0, 0.1, span), n, saturate(el / max(top, 0.05)));\n"
    "}\n";

/* ... laid over what is far (the sky, and the land from some 60 yalms on, lost in its dust): its billows lit from the sun's
 * side, darker low down and in its body, its foot into the haze, lightning inside it now and then. The height fog the composite
 * lays afterwards is taken off its colour beforehand (pfog, k_sand_twister says why) */
/* the late pass's values for the wall and the twisters alike, after the shimmer: */
static const char k_sand_late_pre[] =
    /* The height fog the composite lays after this pass, by the scene's depth, falls on what this pass draws over the land as
     * on that land (and on none of it over the sky): a funnel or the wall came out pale under the horizon and plain over it, a
     * straight line between. What they draw has that fog taken off beforehand - as much as the pixel's own depth will get -
     * so they come out of it as drawn. (Their depth written instead, as standing nearer, did it too, but wherever that depth
     * began and ended the fog changed along its edge: bands, blocks and upright edges on the ground.) */
    "  float4 pfog = sky > 0.5 ? float4(0.0, 0.0, 0.0, 0.0) : sd_hfog(pe * z, transpose(u.texm[4]));\n"
    "  pfog.a = min(pfog.a, 0.85);\n"
    /* ... and where this pixel's view ray meets the storm's wall (its ring in texm[2]'s fourth row) */
    "  float3 wh = sd_wallhit(SC[2].xyz, dw, SC[3].xyz, SC[3].w, SA[3].y);\n";

static const char k_sand_wall[] =
    "  float storm = SA[3].x;\n"
    "  if (storm > 0.0) {\n"
    "    float az = wh.x, elw = wh.y, tt = SA[3].z;\n"
    "    float3 wl = sd_wall(az, elw, tt, SA[3].w);\n"
    /* It stands on the ground round the zone (sd_wallhit): the land beyond is behind it, the ground before it lost in its dust from 60
     * yalms on, and along the ground it thins out toward its ends (whole to its end it stopped there along an upright edge).
     * What is nearer stands before it. */
    /* (toward its ends all of it thins out alike, over the sky as over the land: solid over the sky to its very end, it lay
     * on the horizon there as a dark bar with the bare ground under it) */
    "    float cov = wl.x * smoothstep(0.0, 0.6, 1.0 - smoothstep(0.75, 1.4, abs(az))) * (sky > 0.5 ? 1.0 : smoothstep(wh.z * 0.6, wh.z * 1.05, dist));\n"
    "    float wa = cov * saturate(storm) * 0.97;\n"
    "    if (wa > 0.002) {\n"
    "      float3 sunc = SB[2].rgb * SB[0].w;\n"
    "      float saz = atan2(SB[0].z, SB[0].x) - SA[3].y;\n"
    "      float2 ld = normalize(float2(sin(saz - az) * 1.5, SB[0].y * 0.5 + 0.15));\n"
    "      float relief = saturate(0.5 + (wl.y - sd_wall(az + ld.x * 0.03, elw + ld.y * 0.03, tt, SA[3].w).y) * 1.8);\n"
    "      float3 wc = float3(0.60, 0.44, 0.28) * (SB[3].rgb * (0.6 + 0.4 * wl.z) + sunc * relief * (0.35 + 0.65 * wl.z)) * (0.82 + 0.3 * wl.y);\n"
    "      wc = lerp(wc, SB[1].rgb, 0.28 + 0.4 * (1.0 - smoothstep(0.0, 0.1, elw)));\n"
    "      float ci = floor(az / 0.9), tk = floor(tt * 3.0);\n"
    "      float fl = step(0.98, sd_hash(float2(tk, ci * 7.0 + 3.0)));\n"
    "      float2 fc = float2((ci + 0.38 + 0.24 * sd_hash(float2(ci, tk))) * 0.9, (0.07 + 0.2 * sd_hash(float2(tk, ci))) * SA[3].w);\n"
    "      float fd = (az - fc.x) * (az - fc.x) * 48.0 + (elw - fc.y) * (elw - fc.y) * 55.0;\n"
    /* (a wide glow through the dust, the billows' creases dark against it, and a hot heart) */
    "      float fg = 0.55 * exp(-fd) + 0.8 * exp(-fd * 6.0);\n"
    /* ... and the bolt itself, a jagged thread down through the glow, half lost in the dust */
    "      float bx = fc.x + (sd_noise(float2(elw * 38.0, tk * 3.1 + ci)) - 0.5) * 0.1 + (sd_noise(float2(elw * 130.0, tk + ci)) - 0.5) * 0.024;\n"
    "      fg += 1.1 * exp(-abs(az - bx) * 650.0) * (1.0 - smoothstep(fc.y + 0.05, fc.y + 0.15, elw)) * smoothstep(-0.02, 0.02, elw) * (1.0 - 0.5 * wl.y);\n"
    "      wc += float3(1.0, 0.84, 0.6) * fl * fg * (0.65 + 0.35 * sin(tt * 47.0)) * (0.3 + 1.4 * wl.y);\n"
    "      wc = max((wc - pfog.rgb * pfog.a) / (1.0 - pfog.a), 0.0);\n"
    "      col.rgb = lerp(col.rgb, wc, saturate(wa));\n"
    "    }\n"
    "  }\n";

/* The particles (sand 3): a grain, a mote or a piece of grit hard against the scene's depth, a puff, a wisp or a sheet soft;
 * the colour the sand's where it rose (a mote's the sun's) */
static const char k_sand_air[] =
    "  float4x4 SA = transpose(u.texm[0]), SC = transpose(u.texm[2]);\n"
    "  float2 px = vin.pos.xy, wsz = SC[1].yz;\n"
    "  float2 cq = vin.t0.xy; float a = vin.t0.z, kind = vin.t0.w, seed = vin.t1.w;\n"
    /* a wisp's, a mote's and a sheet's share of the sun's light through it: the seed's whole part, in 31 steps */
    "  float fw = 0.0;\n"
    "  if (kind > 1.5 && (kind < 3.5 || kind > 4.5)) { fw = floor(seed) / 31.0; seed = frac(seed); }\n"
    "  float r2 = dot(cq, cq), t = SA[2].w;\n"
    "  float shape;\n"
    "  if (kind < 0.5) shape = saturate(1.3 - r2 * 1.3);\n"
    "  else if (kind < 1.5) shape = exp(-3.0 * r2) * saturate(1.0 - r2);\n"
    "  else if (kind < 2.5) shape = exp(-cq.y * cq.y * 2.5) * (1.0 - smoothstep(0.55, 1.0, abs(cq.x)))\n"
    "                * (0.35 + 0.9 * smoothstep(0.3, 0.75, sd_noise(float2(cq.x * 3.5 + seed * 17.0, cq.y * 1.5 + seed * 5.0))));\n"
    /* a mote: a soft disc, twinkling as it turns */
    /* (a slow shimmer as it turns in the light: quick and deep, it blinked as a firefly does) */
    /* (its rate a whole number of turns in the time's wrap, 2560 s: no blink as the time wraps) */
    "  else if (kind < 3.5) { float tw = 0.5 + 0.5 * sin(t * 0.0024543693 * floor((1.4 + seed * 2.2) * 407.437 + 0.5) + seed * 40.0);\n"
    "    float rr = sqrt(r2);\n"
    /* (a bright middle in a wider soft glow) */
    "    shape = (exp(-r2 * 7.0) + 0.45 * exp(-r2 * 1.8)) * (1.0 - smoothstep(0.75, 1.0, rr)) * (0.5 + 0.5 * tw) * (0.45 + 0.55 * fw); }\n"
    "  else if (kind < 4.5) shape = saturate(1.2 - r2 * 1.2) * (0.55 + 0.45 * sd_noise(cq * 3.0 + seed * 9.0));\n"
    /* a sheet: fine streaks running down the wind through a veil soft at its edges and ends */
    "  else { float st = sd_noisew(float2(cq.x * 2.2 - t * 1.4 + seed * 17.0, cq.y * 6.0 + seed * 5.0))\n"
    "                  * sd_noisew(float2(cq.x * 5.0 - t * 2.6 + seed * 3.0, cq.y * 17.0 + seed * 11.0));\n"
    "    float ey = saturate(1.0 - cq.y * cq.y);\n"
    "    shape = ey * ey * (1.0 - smoothstep(0.25, 1.0, abs(cq.x))) * smoothstep(0.06, 0.5, st) * 1.3 * (0.5 + 1.0 * fw); }\n"
    "  float zs = sd_viewz(SD_DEPTH(px / wsz).r, SC), zp = abs(vin.ez);\n"
    "  if (kind < 0.5 || (kind > 2.5 && kind < 4.5)) { if (zs < zp - 0.03) discard; }\n"
    "  else a *= saturate((zs - zp) / 0.3);\n"
    "  float3 sc = SD_COPY(vin.t1.xy / wsz).rgb;\n"
    "  float zg = sd_viewz(SD_DEPTH(vin.t1.xy / wsz).r, SC);\n"
    "  if (abs(zg - abs(vin.t1.z)) > 0.6 + abs(vin.t1.z) * 0.03 || any(vin.t1.xy < 0.0) || any(vin.t1.xy > wsz))\n"
    "    sc = float3(0.78, 0.64, 0.46) * (SC[3].rgb + SA[1].rgb * 0.6);\n"
    "  sc *= kind < 0.5 ? 0.8 : kind < 1.5 ? 1.1 : 1.05;\n"
    /* fine dust and the sheets' sand in the air: paler than the sand it rose from */
    "  if ((kind > 0.5 && kind < 1.5) || kind > 4.5) sc = lerp(sc, dot(sc, float3(0.3, 0.59, 0.11)).xxx, 0.2) * 1.12 + 0.02;\n"
    /* a puff, a wisp or a sheet with the sun behind it glows: the light scattered forward through it */
    "  if (kind > 0.5 && kind < 1.5) sc += SA[1].rgb * SA[0].w * 0.9 * seed * seed;\n"
    /* (a wisp and a sheet are up in the sun, whatever shade the ground they rose from lies in) */
    "  if ((kind > 1.5 && kind < 2.5) || kind > 4.5) {\n"
    "    sc = max(sc, float3(0.80, 0.67, 0.48) * (SC[3].rgb + SA[1].rgb * SA[0].w * 0.8));\n"
    "    sc += SA[1].rgb * SA[0].w * 0.7 * fw * fw;\n"
    "  }\n"
    /* (the sun's light off it and nothing of its own) */
    "  if (kind > 2.5 && kind < 3.5) sc = saturate(SA[1].rgb * SA[0].w * float3(1.0, 0.86, 0.56) * 1.7);\n"
    /* grit: dark specks */
    "  if (kind > 3.5 && kind < 4.5) sc = float3(0.3, 0.24, 0.18) * (SC[3].rgb + SA[1].rgb * 0.5);\n"
    "  float4 col = float4(sc, saturate(a * shape));\n"
    "  if (col.a < 0.004) discard;\n";

/* the stages' samples as the back end names its textures, then the shared functions (and the surface's) */
static void emit_sand_functions(Sb* b, int kind)
{
    char ct[32], cs[32], dt[32], ds[32], rt[32], rs[32], pt[32], ps[32], gt[32], gs[32];
    water_tex(ct, cs, sizeof ct, 6);
    water_tex(dt, ds, sizeof dt, 7);
    water_tex(rt, rs, sizeof rt, 4);
    water_tex(pt, ps, sizeof pt, 5);
    water_tex(gt, gs, sizeof gt, 3);
    sb_printf(b, "#define SD_COPY(uv) %s.SampleLevel(%s, (uv), 0)\n#define SD_DEPTH(uv) %s.SampleLevel(%s, (uv), 0)\n", ct, cs, dt, ds);
    if (kind == 1)
        sb_printf(b, "#define SD_RIP(uv, l) %s.SampleLevel(%s, (uv), (l))\n#define SD_RIP_LOD(uv) %s.CalculateLevelOfDetail(%s, (uv))\n"
                     "#define SD_PRN(uv) %s.SampleLevel(%s, (uv), 0)\n"
                     "#define SD_GRN(uv, l) %s.SampleLevel(%s, (uv), (l))\n",
            rt, rs, rt, rs, pt, ps, gt, gs);
    sb_printf(b, "%s", k_sand_common);
    if (kind == 1)
        sb_printf(b, "%s", k_sand_surface_fns);
    else if (kind == 2)
        sb_printf(b, "%s", k_sand_wall_fns);
}

/* the pixel function's body for the pass (GfxFsKey.sand): its colour in `col` for emit_fs_tail */
static void emit_sand_fs(Sb* b, int kind)
{
    if (kind == 1)
        sb_printf(b, "%s%s%s%s%s", k_sand_surface_a, k_sand_surface_b, k_sand_surface_c, k_sand_surface_glow, k_sand_surface_d);
    else if (kind == 2)
        sb_printf(b, "%s%s%s%s", k_sand_shimmer, k_sand_late_pre, k_sand_wall, k_sand_twister); /* (the wall first: a twister before it draws over it) */
    else
        sb_printf(b, "%s", k_sand_air);
}
