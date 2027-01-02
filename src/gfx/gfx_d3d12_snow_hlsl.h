/* The settling snow in the effects' composite ([graphics] weather.snow.settle, d3d8_snowfall.h, gfx_scene_snow): a coat of
 * snow laid over the scene's colour where the world and the characters face up and are open to the sky, before the composite
 * lays the occlusion, the sun's shadows and the fog, so the snow is shaded and fogged as the surface it lies on. gfx_d3d12.c
 * includes this for FX_HLSL; it is no file of its own. Direct3D 11 takes the HLSL too and has none (u.snow 0, gfx_d3d11.c).
 *
 *   - the facing, two ways: the slope from the depth (snow_face: the triangle's own), and the scene's smooth normal (smooth_at:
 *     the model's, as the game lights it), else a normal-mapped draw's (normal_det). The world's snow lies by the smooth one,
 *     which is even across a rock's facets, and no more than the slope allows (the zone's own, snow_slope; the picture's where that isn't known): a spire's sides, a rock's foot and a far model's
 *     few triangles have vertex normals that lean to the sky, and wore snow up their sides ("we need some slope detection").
 *     With the smooth normals drawn and neither at the pixel, no snow: VanaCore's water, its grass, a zone shader with no
 *     normal - the depth's own facing would lay it on a lake. With none drawn at all (the sun's shading off), the depth's;
 *   - where: the pixel's place in the world (u.snowx, y, z: the view's inverse, a row each) read against the zone's roofs
 *     (snow_open, d3d8_roofs.h: nine cells, a tent each): none under a roof, a bridge or in a cave, nor on a river or
 *     a pond the zone has painted on its ground (the grid has those too), and less under a
 *     tree's leaves (the rain's shelter map's canopy: d3d8_canopy.h);
 *   - how much: u.snow.x on the world, and on a character (the stencil's mask, input 10) its own (snow_on: u.snowe, the
 *     players followed, what they shed as they moved or fought off them; no one else has any), each 0 to 1 as it builds. The world's settles first where it
 *     lies flattest, the line it has reached broken up by a gradient noise laid in the world and taken across a wide band, so
 *     it comes as a dusting that thickens and climbs the slopes (a value noise cut at a narrow threshold came as square
 *     patches: "super pixelated"); a character's is its facing alone (a pattern laid in the world would slide over them),
 *     and none where a body is well over it: inside an open mouth, under a mount's rider (snow_under);
 *   - the lip (snow_lip): under an edge whose top has snow, a little of it hangs over - the wall's own top edge is found
 *     (the wall followed up its face until what shows is behind it), and the wall just under it wears the top's snow too,
 *     as far down as a noise along the edge says: the same from every camera, the top seen or not. It thickens the snow
 *     on a rail or a branch the same way;
 *   - its colour: no albedo is known, so the light is taken two ways and the brighter kept - the scene's ambient and sun on a
 *     surface turned half toward the sky, and the pixel's own brightness lifted (a lamp's pool at night lights the snow in it).
 *     Never darker than what it covers (max): what the game blended over the surface since - a spell, a falling flake - shows
 *     through where it is brighter than the snow. The world's keeps a share of what it lies on, so ground that is snow already
 *     shows its own texture and the prints pressed into it;
 *   - on Stone Relief's paving (snow_relief, weather.snow.relief): it lies on the stones and thins out down the joints, by the
 *     relief's own depth as the reflections read it, further down in some stretches than others (a noise in the world), and
 *     beside ground with no relief of its own the snow of that drifts over the paving (snow_drift);
 *   - on all other ground it lies thinner in patches some yalms wide (weather.snow.patches, snow_patches), the ground through it;
 *   - VanaCore's grass (u.snowq.w: input 8 is the depth before it, and a pixel whose depth differs is a tuft's): a blade has
 *     no facing to go by, so it wears what a level top holds at its own place in the world - the same pattern and shelter
 *     as the ground it stands in, white in the snow and green on a bare patch or under a roof - nine tenths at most, so a
 *     blade still tells from the snow round it. The tufts stand lower too as it builds (grass_vs.h);
 *   - what the composite does with it (snowk, how much of the pixel is snow): the occlusion leaves it (dark blotches round a
 *     character's feet on white), and the player's light, a gain made for dark ground, is held back on it (snow_pl);
 *   - no reflection where it lies: the floor under it is not seen. What the reflections lay over a pixel is held back by the
 *     snow at that very pixel (snow_bare), and where half a cover lies no ray is sent (SNOW_REFL_HLSL, in the reflections'
 *     layer). Once most of the open ground is under it the layer itself is made at its smallest (rt_layer_size,
 *     gfx_d3d12_rt.h). */
#pragma once

/* weather.snow.relief while the world's snow lies (gfx_scene_snow, gfx_d3d12_floors.h), 0 none: the paving's draw in the detail
 * target then has the parallax, as for pom_refl, so the coat can read how deep in the stones a pixel is (snow_relief) */
static float g_snow_relief;

#include "gfx_d3d12_snowprints_hlsl.h" /* the prints characters leave in it (SNOWP_*: spliced into the parts below) */

#define SNOW_U_HLSL \
    "  float4 snow;   // the settling snow (fx_comp): how far it has built on the world (0 none to 1), on the characters; z 1 over\n" \
    "                 // the shelter map's width (world units; 0 no map), w its heap slot + 1\n" \
    "  float4 snowx;  // ... the world's x at a view-space position: the view's inverse's row, w the camera's\n" \
    "  float4 snowy;  // ... the world's y (down)\n" \
    "  float4 snowz;  // ... the world's z\n" \
    "  float4 snowc;  // ... the scene's ambient light; w the shelter map's reference height\n" \
    "  float4 snowm;  // ... the shelter map's corner in the world (x, z); z what the night leaves of the sun's or moon's light, w weather.snow.relief\n" \
    "  float4 snowe[16]; // ... the characters nearest the camera, each its own snow: x, z, how far it has built, its body's radius\n" \
    SNOWP_U_HLSL \
    "  float4 snowb;  // ... x weather.snow.brightness, y weather.snow.relief.scale\n" \
    "  float4 snowfade; // xy: snow relief fade start and end in yalms; z weather.snow.opacity to 1, w what it has over 1 (1: no ground seen through)\n" \
    "  float4 snowmix;  // x weather.snow.relief.soft, y weather.snow.relief.detail; z the heap slot + 1 of the characters from above (0 none); w weather.snow.patches\n" \
    "  float4 snowf;  // the zone's roofs (snow_roofed): the grid's corner in the world (x, z), 1 over its cell's side, its heap slot + 1 (0 none)\n" \
    "  float4 snowg;  // ... and the roofs of the rooms the player is in\n"

/* the shelter map's texel (d3d8_rain.h g_cover: the leaves' height in blue and alpha), by its heap slot + 1 in u.snow.w, and a
 * roof grid's cell (d3d8_roofs.h roofs_tex: 0 open sky, as Load has it off the grid), its slot + 1 in s. Among
 * the helpers Direct3D 11 swaps for its own (gfx_d3d11.c fx_source's BIND: open sky). Behind a real branch (SLOT_READS_HLSL) */
#define SNOW_SLOT_HLSL \
    "float4 snow_map(int2 c) {\n" \
    "  [branch] if (u.snow.w > 0.5) return tx2[(uint)u.snow.w - 1].Load(int3(c, 0));\n" \
    "  return float4(1.0, 1.0, 1.0, 1.0);\n" \
    "}\n" \
    "#define SNOW_MAP(c) snow_map(c)\n" \
    "float snow_grid(float s, int2 c) {\n" \
    "  [branch] if (s > 0.5) return dot(tx2[(uint)s - 1].Load(int3(c, 0)).ra, float2(255.0, 65280.0));\n" \
    "  return 0.0;\n" \
    "}\n" \
    "#define SNOW_GRID(s, c) snow_grid(s, c)\n" \
    /* (how level the ground is there, two by two cells the same: 0 not known, 1 upright to 255) */ \
    "float snow_gridup(float s, int2 c) {\n" \
    "  [branch] if (s > 0.5) return tx2[(uint)s - 1].Load(int3(c, 0)).g * 255.0;\n" \
    "  return 0.0;\n" \
    "}\n" \
    "#define SNOW_SLOPE(s, c) snow_gridup(s, c)\n" \
    "float snow_tops(int2 c) {\n" \
    "  [branch] if (u.snowmix.z > 0.5) return tx2[(uint)u.snowmix.z - 1].Load(int3(c, 0)).r;\n" \
    "  return 1.0;\n" \
    "}\n" \
    "#define SNOW_TOPS(c) snow_tops(c)\n" \
    /* (the surfaces' own colour, fx_elc's: by its slot + 1 in u.llc2.x, its input 10 being the mask the snow asks for) */ \
    "float4 alb_at(int2 p) {\n" \
    "  [branch] if (u.llc2.x > 0.5) return tx2[(uint)u.llc2.x - 1].Load(int3(p, 0));\n" \
    "  return float4(0.0, 0.0, 0.0, 0.0);\n" \
    "}\n" \
    "#define ALB_AT(p) alb_at(p)\n" \
    /* (the depth at the size of DLSS's output, fx_elc's: by its slot + 2 in u.elight3.z) */ \
    "float zup_at(int2 p) {\n" \
    "  [branch] if (u.elight3.z > 1.5) return tx2[(uint)u.elight3.z - 2].Load(int3(p, 0)).r;\n" \
    "  return 0.0;\n" \
    "}\n" \
    "#define ZUP_AT(p) zup_at(p)\n" \
    SNOWP_SLOT_HLSL

/* how much of a reflection the snow at a pixel leaves (snow_bare), for fx_refl and, ahead of the rest, fx_zlate */
#define SNOW_BARE_PROTO_HLSL "float snow_bare(uint dk, float2 fpx, float3 P);\n"

/* fx_elc, the lamps' light on a surface by its own colour (al): where the snow lies the surface is the snow. By the ground's, the snow
 * round a lamp took the grass's green under it, and looked like bare ground (Northern San d'Oria, 2026-12-23) */
#define SNOW_ALB_PROTO_HLSL "float3 snow_alb(float3 a, float2 fpx, float z);\n"
#define SNOW_ALB_HLSL "    [branch] if (u.snow.x > 0.001 && al.a > 0.0 && any(lw > 0.002)) al.rgb = snow_alb(al.rgb, rp, z);\n"

/* what fx_comp calls, declared ahead of it: the functions themselves are in FX_HLSL's last part (SNOW_FUNCS_HLSL), the part
 * the composite is in having no room for them (a literal holds 65535 bytes) */
#define SNOW_PROTO_HLSL \
    "float4 snow_coat(float3 c, float2 fpx, float z);\n" \
    "float snow_pl(float3 c, float3 pl, float k);\n" \
    "float snow_wall(float2 fpx, float z);\n" \
    "float snow_lies2(uint dk, float2 fpx, float3 P, out float3 N, out float lump, out float rel, out float fg);\n" \
    SNOW_BARE_PROTO_HLSL \
    SNOWP_PROTO_HLSL

/* fx_ssr (the reflections' layer), once the pixel is known for a floor that reflects and before its ray: snow reflects
 * nothing, so from half a cover up no ray is sent - nor the effects' (mfx_half sends its own by this layer's weight) nor
 * the sun's glint. The same answer as the composite's coat, asked at the layer's pixel (its depth is input 0 here). A plaza
 * under snow was 9 ms of reflections nobody saw (Lower Jeuno, 2026-12-04: 35 fps, 53 with the reflections off).
 * By the cover before the relief (snow_lies2's own answer, not what weather.snow.relief leaves of it down the joints): by the
 * whole coat's, a paved plaza's joints and its thinner stretches were under 0.97 nearly everywhere, so every pixel of it still
 * sent its ray for a reflection a tenth as strong, in the gaps between snowed stones - the layer 3.4 ms with the snow at 0.7
 * (Lower Jeuno's home point at night, 2560x1600, 2026-12-11).
 * How a dusting thins the reflection is not here but where it is laid over (SNOW_BARE_HLSL): the layer is as small as a quarter
 * of the picture each way under snow, and laid over it by distance alone, so what a bare patch, a joint or a floor's roofed edge
 * reflects came out over the snow round it. And taken off the weight here, ahead of its own limit of 1, it left a wet floor a
 * whole mirror until the snow was nearly half built, and then cut it off (2026-12-23) */
#define SNOW_REFL_HLSL \
    "  if (!chr && !wat && u.snow.x > 0.001) {\n" \
    "    float3 sn_; float sl_, sr_, sg_;\n" \
    "    if (snow_lies2(0, px, P, sn_, sl_, sr_, sg_) * u.snowfade.z >= 0.5) return float4(0.0, 0.0, 0.0, 0.0);\n" \
    "  }\n"

/* fx_refl, once all that is laid over the pixel is known (L: the layer, or the rain's wet gloss on a wall or the floor), and
 * fx_zlate (mk: the weight of the game's effects mirrored in it): less by the snow that lies at the pixel itself, gone by half a
 * cover, as it builds and as it thaws. Asked only where there is something to lay */
#define SNOW_BARE_HLSL "    [branch] if (u.snow.x > 0.001 && any(L != 0.0)) L *= snow_bare(0, i.pos.xy, Pz);\n"
#define SNOW_BARE_FX_HLSL "  [branch] if (u.snow.x > 0.001 && mk > 0.001) mk *= snow_bare(2, i.pos.xy, view_pos(i.pos.xy, z));\n"

#define SNOW_FUNCS_HLSL \
    "float snow_hash(float2 p) { float3 q = frac(float3(p.xyx) * float3(0.1031, 0.1030, 0.0973)); q += dot(q, q.yzx + 33.33); return frac((q.x + q.y) * q.z); }\n" \
    /* a gradient noise, 0 to 1 about 0.5: no lattice shows in it as it does in a value noise cut at a threshold (square patches) */ \
    "float snow_noise(float2 p) { float2 i = floor(p), f = p - i; float2 w = f * f * f * (f * (f * 6.0 - 15.0) + 10.0);\n" \
    "  float4 h = float4(snow_hash(i), snow_hash(i + float2(1.0, 0.0)), snow_hash(i + float2(0.0, 1.0)), snow_hash(i + float2(1.0, 1.0))) * 6.2831853;\n" \
    "  float4 cs = cos(h), sn = sin(h);\n" \
    "  float a = cs.x * f.x + sn.x * f.y, b = cs.y * (f.x - 1.0) + sn.y * f.y, c = cs.z * f.x + sn.z * (f.y - 1.0), d = cs.w * (f.x - 1.0) + sn.w * (f.y - 1.0);\n" \
    "  return saturate(0.5 + 0.75 * lerp(lerp(a, b, w.x), lerp(c, d, w.x), w.y)); }\n" \
    /* the world's pattern at q: x what breaks up the line the snow has reached (two sizes of patch and a little of the fine), \
     * y the fine mottle of its surface. Each size turned off the world's axes, and left at its mean where a pixel covers too \
     * much ground for it (foot: world units a pixel), or it shimmers far off and along the ground */ \
    "float2 snow_pat(float2 q, float foot) {\n" \
    "  float2 r = float2(q.x * 0.8 - q.y * 0.6, q.x * 0.6 + q.y * 0.8);\n" \
    "  float a = lerp(snow_noise(r * 0.23), 0.5, smoothstep(0.15, 0.5, foot * 0.23));\n" \
    "  r = float2(r.x * 0.6 - r.y * 0.8, r.x * 0.8 + r.y * 0.6);\n" \
    "  float b = lerp(snow_noise(r * 0.71 + 17.0), 0.5, smoothstep(0.15, 0.5, foot * 0.71));\n" \
    "  r = float2(r.x * 0.6 - r.y * 0.8, r.x * 0.8 + r.y * 0.6);\n" \
    "  float m = lerp(snow_noise(r * 2.6 + 41.0), 0.5, smoothstep(0.15, 0.5, foot * 2.6));\n" \
    "  return float2(a * 0.55 + b * 0.3 + m * 0.15, m);\n" \
    "}\n" \
    /* ... on the world's ground at W, N its normal there: laid from above where it is level, and from the sides the steeper it is. From \
     * above alone it hardly changes down a slope that faces some ways, and the snow's edge ran down those in long smears (Lufaise \
     * Meadows, issue 114) */ \
    "float2 snow_pat3(float3 W, float3 N, float foot) {\n" \
    "  float3 w = max(abs(float3(dot(N, u.snowx.xyz), dot(N, u.snowy.xyz), dot(N, u.snowz.xyz))) - 0.35, 0.0);\n" \
    "  w *= w; w /= max(w.x + w.y + w.z, 1e-5); float2 p = 0.0;\n" \
    "  if (w.x + w.z < 0.01) w = float3(0.0, 1.0, 0.0);\n" \
    "  [branch] if (w.y > 0.0) p += w.y * snow_pat(W.xz + W.y * float2(0.37, -0.29), foot);\n" \
    "  [branch] if (w.x > 0.0) p += w.x * snow_pat(W.zy + 13.0, foot);\n" \
    "  [branch] if (w.z > 0.0) p += w.z * snow_pat(W.xy + 29.0, foot);\n" \
    "  return p;\n" \
    "}\n" \
    /* (under: how far below its line the coat has thinned to none) */ \
    /* how much of the coat lies at a pixel: amt how far it has built (0 none, 1 whole on level ground; over 1, to 2, only a \
     * little further up the slopes), f how level the pixel is, p snow_pat's x. It spreads in patches, and as much more ground \
     * is under it for each step of amt: by one even line it all came between 0.3 and 0.6 (2026-12-19) */ \
    "float snow_cut(float amt, float f, float p, float under = 0.14) {\n" \
    "  float a = min(amt, 1.0);\n" \
    "  a *= 2.9 - a * (5.0 - 3.1 * a);\n" \
    "  float th = lerp(1.5, 0.64, a) - 0.08 * max(amt - 1.0, 0.0);\n" \
    "  return smoothstep(th - under, th + 0.14, f + (p - 0.5) * lerp(2.0, 0.36, a));\n" \
    "}\n" \
    /* the leaves over the shelter map's cell c (d3d8_canopy.h: a tree's, in its blue and alpha), the world's y, down; 1e9 open \
     * sky, and off the map: 128 cells a side, COVER_N */ \
    "float snow_leaf(float2 c) {\n" \
    "  if (any(c < 0.0) || any(c > 127.0)) return 1e9;\n" \
    "  float4 t = SNOW_MAP(int2(c)); float v = t.b * (255.0 * 256.0) + t.a * 255.0;\n" \
    "  return v >= 65534.0 ? 1e9 : u.snowc.w + v / 256.0 - 128.0;\n" \
    "}\n" \
    /* how much of the world's point W is under the roofs of grid g (u.snowf, u.snowg), 0 to 1: whole from a quarter of a yalm \
     * under a cell's height, which is just under the roof's own surface (core/shelter.cpp) */ \
    "float snow_roofed(float4 g, float3 W) {\n" \
    "  if (g.w < 0.5) return 0.0;\n" \
    "  float2 tc = (W.xz - g.xy) * g.z - 0.5, tb = floor(tc + 0.5); float sw = 0.0, s = 0.0;\n" \
    "  [loop] for (int k = 0; k < 9; ++k) {\n" \
    "    float2 c = tb + float2(k % 3 - 1, k / 3 - 1), w = max(0.0, 1.0 - abs(tc - c) / 1.5);\n" \
    "    float v = SNOW_GRID(g.w, int2(c));\n" \
    "    s += w.x * w.y * (v < 0.5 ? 0.0 : smoothstep(0.0, 0.25, W.y - (v - 32768.0) / 32.0)); sw += w.x * w.y;\n" \
    "  }\n" \
    "  return s / sw;\n" \
    "}\n" \
    /* how open to the sky the world's point W is, 0 under a roof to 1. Under a \
     * tree's leaves, patches: some of the snow comes through the gaps in them, so a noise in the world (some three yalms \
     * across, a finer one in it) says how much - next to none in one spot, as much as the open in the next, most of it \
     * between. The coat's own threshold (snow_lies2) turns that into bare ground, a dusting and drifts (a tree's three \
     * tenths everywhere were an even grey under it) */ \
    "float snow_open(float3 W, float foot, bool actor) {\n" \
    "  float so = 1.0 - max(snow_roofed(u.snowf, W), snow_roofed(u.snowg, W));\n" \
    "  if (u.snow.z <= 0.0 || so <= 0.0) return so;\n" \
    "  float2 lc = W.xz * 0.5 - floor((u.snowm.xy + 48.0) * 0.5) + 63.5, lb = floor(lc + 0.5); float leafSum = 0.0, sl = 0.0;\n" \
    "  [loop] for (int k = 0; k < 9; ++k) {\n" \
    "    float2 leaf = lb + float2(k % 3 - 1, k / 3 - 1), lw = max(0.0, 1.0 - abs(lc - leaf) / 1.5);\n" \
    "    leafSum += lw.x * lw.y; sl += lw.x * lw.y * smoothstep(0.9, 1.9, W.y - snow_leaf(leaf));\n" \
    "  }\n" \
    "  float dist = length(W.xz - float2(u.snowx.w, u.snowz.w));\n" \
    "  [branch] if (sl > 0.0 && dist < u.snowb.w) {\n" \
    "    float fade = smoothstep(0.0, max(0.001, u.snowb.w - u.snowb.z), dist - u.snowb.z);\n" \
    /* Actors are sheltered too, but the patches fixed to the ground don't belong on a moving body. */ \
    "    if (actor) return so * (1.0 - 0.48 * (1.0 - fade) * sl / leafSum);\n" \
    "    float2 q = float2(W.x * 0.6 + W.z * 0.8, W.z * 0.6 - W.x * 0.8);\n" \
    /* Warp the patch outlines and vary their feather from place to place. Filter the small scallops by pixel footprint. */ \
    "    float shape = snow_noise(q * 0.18 + 13.0); q += (shape - 0.5) * float2(1.7, -2.3);\n" \
    "    float n = snow_noise(q * 0.36 + 7.0) + (snow_noise(q.yx * 1.1 + 29.0) - 0.5) * 0.48 * (1.0 - smoothstep(0.14, 0.46, foot));\n" \
    "    n += (snow_noise(q * 3.8 + 41.0) - 0.5) * 0.20 * (1.0 - smoothstep(0.04, 0.14, foot));\n" \
    "    float feather = lerp(0.07, 0.28, smoothstep(0.32, 0.68, shape));\n" \
    "    float gaps = lerp(0.04, 1.0, smoothstep(0.50 - feather, 0.50 + feather, n));\n" \
    "    so *= lerp(1.0, gaps, (1.0 - fade) * sl / leafSum);\n" \
    "  }\n" \
    "  return so;\n" \
    "}\n" \
    /* a character's own snow at W: that of the followed character it is nearest (u.snowe: within a yalm of its body), else \
     * none; at the title screen the common one. who: which of them it is */ \
    "float snow_on(float3 W, out int who) {\n" \
    "  who = 0;\n" \
    "  if (u.snowe[0].w < 0.0) return u.snow.y;\n" \
    "  float best = 1.0, a = 0.0;\n" \
    "  [unroll] for (int k = 0; k < 16; ++k) { float m = length(W.xz - u.snowe[k].xy) - u.snowe[k].w; if (m < best) { best = m; a = u.snowe[k].z; who = k; } }\n" \
    "  return a;\n" \
    "}\n" \
    /* how open to the sky the point W of the followed character `who` is, 0 with a body well over it to 1: the characters looked at \
     * from straight above (gfx_d3d12_snowtops.h: a square of 256 for each, down from 64 yalms over the camera), nine points a \
     * twentieth of a yalm apart, a tent each, so the snow thins out into an open mouth. What is less than a hand over the point is \
     * the surface's own rise there and counts for nothing, whole from two fifths of a yalm */ \
    "float snow_under(float3 W, int who) {\n" \
    "  if (u.snowmix.z < 0.5 || u.snowe[who].w <= 0.0) return 1.0;\n" \
    "  float2 d = (W.xz - u.snowe[who].xy) * 20.0, b = floor(d + 0.5); float over = 0.0, sw = 0.0, k = 12.8 / (2.0 * (u.snowe[who].w + 1.2));\n" \
    "  [loop] for (int i = 0; i < 9; ++i) {\n" \
    "    float2 c = b + float2(i % 3 - 1, i / 3 - 1), w = max(0.0, 1.0 - abs(d - c) / 1.5);\n" \
    "    float top = SNOW_TOPS(int2(who & 3, who >> 2) * 256 + int2(clamp(c * k + 128.0, 0.0, 255.0)));\n" \
    "    over += w.x * w.y * smoothstep(0.15, 0.4, W.y - u.snowy.w + 64.0 - top * 128.0); sw += w.x * w.y;\n" \
    "  }\n" \
    "  return 1.0 - over / sw;\n" \
    "}\n" \
    /* how much of the player's light (pl, a gain on the scene's) the snow takes, k how much of the pixel is snow: no more than \
     * brings it to 0.78, and six tenths at most - a gain made for dark ground turns a surface this pale flat white */ \
    "float snow_pl(float3 c, float3 pl, float k) {\n" \
    "  float room = max(0.78 / max(max(c.r, c.g), max(c.b, 1e-3)) - 1.0, 0.0);\n" \
    "  return lerp(1.0, min(0.6, room / max(max(pl.r, pl.g), max(pl.b, 1e-3))), k);\n" \
    "}\n" \
    "float3 snow_world(float3 P) { return float3(dot(P, u.snowx.xyz) + u.snowx.w, dot(P, u.snowy.xyz) + u.snowy.w, dot(P, u.snowz.xyz) + u.snowz.w); }\n" \
    /* the slope at fpx (P its place in view space), from the depth: the triangle's own facing, by the neighbour nearer in depth \
     * each way (not across an edge), turned to the camera; foot how much of the surface the pixel covers (world units) */ \
    "float3 snow_face(uint dk, float2 fpx, float3 P, out float foot) {\n" \
    "  float3 ga = pos_at(dk, fpx + float2(1.0, 0.0)) - P, gb = P - pos_at(dk, fpx - float2(1.0, 0.0));\n" \
    "  float3 gc = pos_at(dk, fpx + float2(0.0, 1.0)) - P, gd = P - pos_at(dk, fpx - float2(0.0, 1.0));\n" \
    "  float3 dx = abs(ga.z) < abs(gb.z) ? ga : gb, dy = abs(gc.z) < abs(gd.z) ? gc : gd;\n" \
    "  foot = max(length(dx), length(dy));\n" \
    "  float3 G = cross(dx, dy);\n" \
    "  G *= rsqrt(max(dot(G, G), 1e-12));\n" \
    "  return dot(G, P) > 0.0 ? -G : G;\n" \
    "}\n" \
    /* how level the surface round the pixel is (G its triangle's facing, P its place): the triangles' own over a yalm and a \
     * fifth, less the further off, those turned far from this one (a tread beside its riser, the ground at a spire's foot) and \
     * other things left out. A statue's triangles are smaller than that, each turned its own way, and one by one they cut its \
     * snow in shards; a canyon's rock and banks are some yalms each, the slopes beside them counted, so what goes by this fades \
     * from one to the next. The taps are turned at each pixel: the same ones everywhere drew the edges as steps beside them. \
     * bank: how much of a drift lies against the surface there, by how far over the level ground beside it the pixel is, up to \
     * some half a yalm and by a noise in the world (W): the ground and a wall that stands in it share no normals, and the snow \
     * ended in a ruled line along the wall's foot (Giddeus, 2026-12-24). None on a face plumb upright, built as \
     * a riser is, or with a tread over it, nor an overhang; rock is hardly ever within a degree of it */ \
    "float snow_round(uint dk, float2 fpx, float3 G, float3 P, float3 W, out float bank) {\n" \
    "  float r = clamp(0.6 * abs(u.proj.x) * u.vp.z / max(abs(P.z), 0.1), 3.0, 400.0), s = 0.5 * dot(G, -u.snowy.xyz), n = 0.5;\n" \
    "  float hs = 0.0, hn = 0.0, ab = 0.0;\n" \
    "  float t0 = 6.2831853 * frac(52.9829189 * frac(dot(floor(fpx), float2(0.06711056, 0.00583715))));\n" \
    "  [loop] for (int k = 0; k < 24; ++k) {\n" \
    "    float a = 2.3999632 * k + t0, t2 = (k + 0.5) / 24.0, ft; float2 q = floor(fpx + float2(cos(a), sin(a)) * (r * sqrt(t2))) + 0.5;\n" \
    "    if (any(q < u.vp.xy + 2.0) || any(q > u.vp.xy + u.vp.zw - 2.0)) continue;\n" \
    "    float3 Q = pos_at(dk, q); float far_ = length(Q - P);\n" \
    "    if (abs(Q.z) < 1e-6 || far_ > 2.16) continue;\n" \
    "    float3 T = snow_face(dk, q, Q, ft); float g = (1.0 - 0.85 * t2) * (1.0 - smoothstep(1.44, 2.16, far_));\n" \
    "    float w = smoothstep(0.15, 0.4, dot(T, G)) * g, tu = dot(T, -u.snowy.xyz), h = dot(Q - P, u.snowy.xyz);\n" \
    "    s += w * tu; n += w; g *= smoothstep(0.75, 0.9, tu);\n" \
    "    if (h > -0.05) { hs += g * h; hn += g; } else if (h < -0.15 && h > -0.7) ab += g;\n" \
    "  }\n" \
    "  float nz = snow_noise((W.xz + W.y * float2(0.37, -0.29)) * 0.9 + 53.0);\n" \
    "  bank = hn > 0.0 ? (1.0 - smoothstep(0.0, 1.0, hs / hn + (0.5 - nz) * 0.7)) * (1.0 - smoothstep(1.0, 4.0, ab)) : 0.0;\n" \
    "  float gu = dot(G, -u.snowy.xyz); bank *= smoothstep(-0.1, -0.04, gu) * smoothstep(0.015, 0.035, abs(gu));\n" \
    "  return s / n;\n" \
    "}\n" \
    /* how level the zone's own ground is round the world's point W by grid g, worked out from its triangles as the zone was read \
     * (core/shelter_slope.h): the four nearest of its cells (each two by two of the roofs'), less a little, as it is no more than \
     * the snow may lie by. Under 0: not known. None of a cell turned far from the surface's own facing (fg, how level it is): the \
     * ground's for a wall or a tree that stands on it, the trunk's for the ground. With none left it goes by its own facing, and next to \
     * upright by that at any rate: snow ran up the steepest rock in smears. Past 150 to 300 yalms the depth tells no facing, and all four count */ \
    "float snow_slope(float4 g, float3 W, float3 P, float fg) {\n" \
    "  if (g.w < 0.5) return -1.0;\n" \
    "  float2 tc = (W.xz - g.xy) * g.z * 0.5 - 0.5, tb = floor(tc); float s = 0.0, sw = 0.0, any_ = 0.0, off = smoothstep(150.0, 300.0, length(P));\n" \
    "  [loop] for (int k = 0; k < 4; ++k) {\n" \
    "    float2 c = tb + float2(k & 1, k >> 1), t = 1.0 - abs(tc - c);\n" \
    "    float v = any(c < 0.0) ? 0.0 : SNOW_SLOPE(g.w, int2(c) * 2), w = v > 0.5 ? t.x * t.y : 0.0, up = (v - 1.0) / 254.0;\n" \
    "    any_ += w; w *= max(smoothstep(0.15, 0.4, up * fg + sqrt(saturate((1.0 - up * up) * (1.0 - fg * fg)))), off);\n" \
    "    s += w * up; sw += w;\n" \
    "  }\n" \
    "  if (any_ < 0.01) return -1.0;\n" \
    "  s = sw > 0.01 ? s / sw : 1.0; fg = max(fg, 0.0);\n" \
    "  return sw > 0.01 ? lerp(min(s, fg), s, max(smoothstep(0.1, 0.3, fg), off)) : fg;\n" \
    "}\n" \
    /* how much of the snow the thin patches leave (u.snowmix.w, weather.snow.patches, 0 none): by noises some thirty and nine \
     * yalms wide and the snow's own finer one (p, snow_pat), a drift here and the ground through it there. Open country, level \
     * and with no relief, was one flat white sheet (Tahrongi Canyon, 2026-12-23). A cover over 1 fills them in, as the relief's */ \
    "float snow_patches(float3 W, float amt, float p) {\n" \
    "  [branch] if (u.snowmix.w <= 0.0) return 1.0;\n" \
    "  float2 q = W.xz + W.y * float2(0.37, -0.29);\n" \
    "  float n = 0.4 * snow_noise(q * 0.035 + 71.0) + 0.35 * snow_noise(q * 0.11 + 83.0) + 0.25 * p;\n" \
    "  return 1.0 - 0.9 * u.snowmix.w * (1.0 - smoothstep(0.36, 0.59, n)) * saturate(2.0 - amt);\n" \
    "}\n" \
    /* the pixel the view-space point Q shows at */ \
    "float2 snow_px(float3 Q) {\n" \
    "  float2 nd = float2(Q.x * u.proj.x + Q.z * u.proj.z, Q.y * u.proj.y + Q.z * u.proj.w) / max(Q.z * u.hand.x, 1e-4);\n" \
    "  return floor(u.vp.xy + float2(nd.x * 0.5 + 0.5, 0.5 - nd.y * 0.5) * u.vp.zw) + 0.5;\n" \
    "}\n" \
    /* (a piece of the zone drawn by the game's Bump Mapping, the mask's blue, gfx_d3d12_cmask.h stencil_mark. Where its normal isn't in \
     * the detail target the snow goes by the depth's slope: its paving and stairs stayed bare beside snowed ground, issue 98) */ \
    "bool snow_bump(float2 fpx) { return u.aoc.w > 0.0 && texel(10, int2(fpx)).b > 0.5; }\n" \
    /* how near the paving at the pixel (P, W in the world) is to level ground with no relief of its own, 0 to 1 at its edge: the \
     * share of such ground among sixteen taps on the level through P, 0.8 to 2 yalms round it. Paving lies bare in whole \
     * stretches (snow_relief) that a plain road beside it doesn't have, and the road's snow ended in a line along the kerb (Port \
     * Jeuno, 2026-12-23): with this it drifts over the stones and thins out. The taps' turn and reach go by noises in the world, \
     * so its rim is a drift's and stays where it is; one hidden, or on another level, counts for nothing */ \
    "float snow_drift(uint dk, float2 fpx, float3 P, float3 W) {\n" \
    "  float R = lerp(0.8, 2.0, snow_noise(W.xz * 0.9 + 3.0)), t = 6.2831853 * snow_noise(W.xz * 0.35 + 19.0), s = 0.0, m = 0.0;\n" \
    "  [loop] for (int k = 0; k < 16; ++k) {\n" \
    "    float a = 2.3999632 * k + t, r = R * sqrt((k + 0.5) / 16.0), w = 1.0 - 0.6 * r / R;\n" \
    "    float3 X = P + (u.snowx.xyz * cos(a) + u.snowz.xyz * sin(a)) * r;\n" \
    "    float2 x = snow_px(X);\n" \
    "    if (any(x < u.vp.xy) || any(x > u.vp.xy + u.vp.zw) || X.z * P.z <= 0.0) continue;\n" \
    "    float3 Q = pos_at(dk, x), D = Q - X;\n" \
    "    if (abs(Q.z) < 1e-6 || abs(dot(D, u.snowy.xyz)) > 0.35 || length(D) > 0.6 + 0.02 * abs(P.z)) continue;\n" \
    "    float4 n = smooth_at(x, Q); bool plain = n.w > 0.0 && abs(dot(n.xyz, u.snowy.xyz)) > 0.8;\n" \
    "    if (n.w <= 0.0) plain = snow_bump(x) && normal_det(1.0, x, Q).w <= 0.0;\n" \
    "    m += w; if (plain) s += w;\n" \
    "  }\n" \
    "  return m > 0.0 ? smoothstep(0.0, 0.42, s / m) : 0.0;\n" \
    "}\n" \
    /* how much of the world's snow lies at the pixel fpx, 0 none to 1, or -1 where nothing tells its facing; N the normal it \
     * is lit by, lump the mottle of its surface; dk the pass's input that is the depth. By the vertex normals where they agree with the slope and no more than the \
     * slope allows; the slope's own facets fade out far off, where the depth is too coarse for them. (The height in the \
     * pattern too: on a bank it would run in streaks down the world's y) */ \
    /* how much of the coat Stone Relief's paving keeps at a pixel (weather.snow.relief, u.snowm.w): the snow lies on the stones \
     * and thins out down the joints between them, so the paving stays cut under it - by how deep in the stones the pixel is, \
     * as the reflections read it (the detail target's bent normal, shortened 1 to a half: gfx_hlsl.c POM_DIP, gfx_pom.h \
     * pom_refl). How far down it reaches goes by a noise in the world, some ten yalms and three across - drifted full in one \
     * stretch, the joints bare in the next, then little on the stones either, and here and there next to none (a reach under \
     * 0: the stones' tops go too) - and further as the snow builds, from the drifts alone to the joints and bare stretches \
     * filled in at an amt of 2 (weather.snow.cover over 1); the noise drawn u.snowb.y times larger \
     * (weather.snow.relief.scale), its line broken up by finer ones near by (u.snowmix.y, weather.snow.relief.detail: 0 the \
     * big shapes alone, over 1 a finer one still). One stretch blends into the next, and the stones into the joints, over \
     * `band`, about the same middle (u.snowmix.x, weather.snow.relief.soft). The joints fade out over the chosen distance \
     * from the camera; the thin and the bare stretches are there at any. drift: how much of the \
     * snow beside it has come over it (snow_drift), 1 all of its joints filled */ \
    "float snow_relief(float dep, float3 W, float amt, float foot, float drift) {\n" \
    "  float dist = length(W.xz - float2(u.snowx.w, u.snowz.w));\n" \
    "  float fade = smoothstep(0.0, max(0.001, u.snowfade.y - u.snowfade.x), dist - u.snowfade.x);\n" \
    "  float2 q = float2(W.x * 0.8 - W.z * 0.6, W.x * 0.6 + W.z * 0.8) / max(u.snowb.y, 0.25);\n" \
    "  float det = u.snowmix.y, band = max(0.42 * u.snowmix.x, 0.03);\n" \
    "  float n = lerp(snow_noise(q * 0.11 + 5.0), lerp(snow_noise(q * 0.37 + 31.0), 0.5, smoothstep(0.15, 0.5, foot * 0.37)), 0.45 * saturate(det));\n" \
    "  n += (snow_noise(q * 1.7 + 11.0) - 0.5) * 0.18 * det * (1.0 - smoothstep(0.1, 0.3, foot));\n" \
    "  [branch] if (det > 1.0) n += (snow_noise(q * 4.6 + 23.0) - 0.5) * 0.16 * (det - 1.0) * (1.0 - smoothstep(0.04, 0.12, foot));\n" \
    "  float reach = lerp(-0.45, 1.05, saturate((n - 0.32) / 0.32)) + (amt > 1.0 ? 1.2 : 1.5) * (amt - 1.0);\n" \
    "  reach += 0.21 - 0.5 * band; reach = lerp(reach, max(reach, 1.05), drift);\n" \
    "  return 1.0 - lerp(smoothstep(reach, reach + band, dep), smoothstep(reach, reach + band, 0.0), fade)\n" \
    "    * lerp(saturate(u.snowm.w * 4.0), u.snowm.w, min(amt, 1.0));\n" /* (the drifts alone while it builds, at any depth) */ \
    "}\n" \
    /* (how far the coat before the relief has built there: the relief's stretches are what it spreads by on paving, not both \
     * patterns at once) */ \
    "float snow_paved(float amt) { return lerp(amt, max(amt, min(amt * 4.0, 1.0)), saturate(u.snowm.w * 4.0)); }\n" \
    /* (snow_lies2: the cover before the relief, what the relief leaves of it apart in rel, and fg how level the triangle is - \
     * the lip is looked for by those, snow_coat) */ \
    "float snow_lies2(uint dk, float2 fpx, float3 P, out float3 N, out float lump, out float rel, out float fg) {\n" \
    "  float foot; bool paved = false, cut = false;\n" \
    "  float3 G = snow_face(dk, fpx, P, foot), up = -u.snowy.xyz;\n" \
    "  N = G; lump = 0.5; rel = 1.0; fg = dot(G, up);\n" \
    "  if (u.sunuv.w > 0.0) {\n" \
    "    float4 Ns = smooth_at(fpx, P);\n" \
    "    if (Ns.w > 0.0) { float4 nd = detail_at(fpx); cut = dot(nd.xyz, nd.xyz) > 12.25; }\n" \
    "    else { Ns = normal_det(1.0, fpx, P); paved = Ns.w > 0.0; }\n" \
    "    if (Ns.w <= 0.0) { if (!snow_bump(fpx)) return -1.0; Ns = float4(G, 1.0); }\n" \
    /* (the side the camera sees, by the triangle's own facing. By the normal alone, the edge of a cliff whose normal leans over the \
     * edge, away from the camera, was taken for an underside and bare from there and white from elsewhere (Lufaise Meadows, issue \
     * 114). Far off, where the depth tells no facing, only one that leans well away) */ \
    "    float pl = length(P), seen = lerp(dot(Ns.xyz, G), 0.35 - dot(Ns.xyz, P) / max(pl, 1e-3), smoothstep(150.0, 300.0, pl));\n" \
    "    N = (cut ? dot(Ns.xyz, up) : seen) < 0.0 ? -Ns.xyz : Ns.xyz;\n" \
    "  }\n" \
    "  float fs = dot(N, up);\n" \
    /* (a two-sided cut-out - a tree's leaves and branch cards, its smooth normal four or five long - goes by its face to the \
     * sky alone: the depth's slope is the face the camera sees, and through the gaps in the leaves no slope at all. fg 1 \
     * leaves it no lip, whose search runs up the face through those gaps) */ \
    "  if (cut) fg = 1.0;\n" \
    "  if (max(fs, cut ? fs : fg) <= 0.2) return 0.0;\n" \
    "  float3 W = snow_world(P);\n" \
    "  float amt = u.snow.x * snow_open(W, foot, false);\n" \
    "  if (amt <= 0.001) return 0.0;\n" \
    /* (a level face whose vertex normals lean far off it - a stair's tread shares them with its riser - is level: by the \
     * normals it stayed bare beside a landing that was white, 2026-12-19. Paving's are its stones' bumps: further off. Its snow \
     * is lit as level too: a deck's, its boards' normals leaning out at the rim, had its triangles in two shades. Not where rock \
     * slopes away beside it (snow_round): there the normals are the rock's own curve, and a triangle whitened whole against them \
     * ended the snow in straight lines and points along a canyon's walls and ledges, Tahrongi Canyon, 2026-12-23) */ \
    "  float far_ = smoothstep(70.0, 120.0, length(P)), zs = cut ? -1.0 : snow_slope(u.snowg, W, P, fg);\n" \
    "  if (zs < 0.0 && !cut) zs = snow_slope(u.snowf, W, P, fg);\n" \
    "  float lev = cut ? 0.0 : smoothstep(0.9, 0.97, fg) * (paved ? smoothstep(0.25, 0.4, fg - fs) : smoothstep(0.08, 0.2, fg - fs));\n" \
    "  float bank = 0.0;\n" \
    "  [branch] if (lev > 0.0) {\n" \
    "    lev *= smoothstep(0.76, 0.97, zs >= 0.0 ? zs : snow_round(dk, fpx, G, P, W, bank));\n" \
    "    fs = lerp(fs, max(fs, fg), lev);\n" \
    "    if (!paved) N = normalize(lerp(N, G, lev));\n" \
    "  }\n" \
    "  float2 pat = snow_pat3(W, paved || cut ? up : N, foot);\n" \
    "  lump = pat.y;\n" \
    /* (no more than the slope round the pixel allows, whatever its normals say: a spire's side is as steep all round. By a \
     * quarter more than that it still ran up rock 65 degrees steep between two ledges, in smears (Giddeus, 2026-12-24): a \
     * twentieth, thinning out over a longer run, so neither the taps' grain nor the triangles show in it, and the drift at the \
     * foot over that. It takes snow away only, all of it from no difference up, so it starts at no triangle's edge. Not \
     * asked where it is bare by the normals already, most of a cliff. By the zone's own slope (snow_slope) at any distance, so a \
     * cliff's snow is the same from afar, near by and from every side: read off the picture, it went as one came up to it (Lufaise \
     * Meadows, issue 114). Off the picture still where that isn't known, and for the drift, within 120 yalms) */ \
    "  float am = paved ? snow_paved(amt) : amt, k = snow_cut(am, fs, pat.x);\n" \
    "  float km = k;\n" \
    "  [branch] if (!cut && zs >= 0.0 && fs > zs + 0.01) km = min(k, snow_cut(am, lerp(fs, zs - 0.04, smoothstep(0.01, 0.11, fs - zs)), pat.x, 0.3));\n" \
    "  [branch] if (!cut && far_ < 1.0 && (zs >= 0.0 ? k > km + 0.01 : k > 0.0 && fs > fg + 0.05)) {\n" \
    "    float r = snow_round(dk, fpx, G, P, W, bank) + 0.05;\n" \
    "    if (zs < 0.0) km = min(k, snow_cut(am, lerp(fs, min(fs, r), smoothstep(0.05, 0.15, fs - fg) * (1.0 - far_)), pat.x, 0.3));\n" \
    "    km = lerp(km, k, bank * (1.0 - far_));\n" \
    "  }\n" \
    "  k = km;\n" \
    "  if (paved && u.snowm.w > 0.0) {\n" \
    "    float4 nd = detail_at(fpx);\n" \
    "    float dep = saturate(2.0 * (1.0 - sqrt(dot(nd.xyz, nd.xyz)))), dr = 0.0;\n" \
    "    rel = snow_relief(dep, W, amt, foot, 0.0);\n" \
    "    [branch] if (rel < 0.98) dr = snow_drift(dk, fpx, P, W);\n" \
    "    [branch] if (dr > 0.0) rel = snow_relief(dep, W, amt, foot, dr);\n" \
    "  }\n" \
    "  if (!paved && !cut) rel = snow_patches(W, amt, pat.x);\n" \
    /* (weather.snow.opacity over 1: where it lies whole the stones' bumps are filled in, lit by the surface's own plane) */ \
    "  if (paved && u.snowfade.w > 0.0) N = normalize(lerp(N, G, u.snowfade.w * smoothstep(0.4, 0.9, rel)));\n" \
    "  return k;\n" \
    "}\n" \
    /* how much of a wall's shaded side (steep, turned from the sun) stands within two yalms of the pixel toward a low sun, 0 to 1, \
     * fading out from a yalm and a fifth and with the sun over some 27 degrees up: ten steps through the depth. A character is \
     * no wall: the maps have it, and in front of the ground on the screen it would leave a dark rim round itself */ \
    "float snow_wall(float2 fpx, float z) {\n" \
    "  float3 P = view_pos(fpx, z), S = u.sunsh.xyz, T; float2 x; float ft;\n" \
    "  float low = 1.0 - smoothstep(0.45, 0.65, dot(S, -u.snowy.xyz)), j = frac(52.9829189 * frac(dot(floor(fpx), float2(0.06711056, 0.00583715))));\n" \
    "  if (low <= 0.0 || abs(P.z) > 100.0) return 0.0;\n" \
    "  [loop] for (int k = 0; k < 10; ++k) {\n" \
    "    float t = 0.2 * (k + j) + 0.06; float3 R = P + S * t; x = snow_px(R);\n" \
    "    if (R.z * u.hand.x <= 0.05 || any(x < u.vp.xy + 2.0) || any(x > u.vp.xy + u.vp.zw - 2.0)) break;\n" \
    "    float3 Q = pos_at(2, x); float d = (R.z - Q.z) * u.hand.x;\n" \
    "    if (abs(Q.z) < 1e-6 || d < 0.03 + 0.004 * abs(R.z) || d > 2.2 || (u.aoc.w > 0.0 && texel(10, int2(x)).r > 0.5)) continue;\n" \
    "    T = snow_face(2, x, Q, ft);\n" \
    "    if (dot(T, S) < -0.2 && dot(T, -u.snowy.xyz) < 0.55) return low * (1.0 - smoothstep(1.2, 2.0, t)) * (1.0 - smoothstep(70.0, 100.0, abs(P.z)));\n" \
    "  }\n" \
    "  return 0.0;\n" \
    "}\n" \
    /* what shows where the point X of the plane through P facing G would: S it, x its pixel; how far S is in front of the \
     * plane (toward the camera), under 0 behind it; the sky is behind everything */ \
    "float snow_off(float3 X, float3 G, out float3 S, out float2 x) {\n" \
    "  x = snow_px(X); S = pos_at(2, x);\n" \
    "  return abs(S.z) < 1e-6 ? -1e9 : dot(S - X, G);\n" \
    "}\n" \
    /* what a top open to the sky holds at the world's W: snow_lies2's answer for a surface as level as f (1 facing straight \
     * up); `thin`: with Stone Relief's stretches in it, as the stones' tops have them */ \
    "float snow_top(float3 W, float foot, float f, bool thin) {\n" \
    "  float amt = u.snow.x * snow_open(W, foot, false), rel = 1.0;\n" \
    "  if (amt <= 0.001) return 0.0;\n" \
    "  if (thin && u.snowm.w > 0.0) rel = snow_relief(0.0, W, amt, foot, 0.0);\n" \
    "  float p = snow_pat(W.xz + W.y * float2(0.37, -0.29), foot).x;\n" \
    "  if (!thin) rel = snow_patches(W, amt, p);\n" \
    "  return rel * snow_cut(amt, f, p);\n" \
    "}\n" \
    /* how much of a reflection shows at the pixel (P its place, dk the input that is the depth): all of it with no snow there, none \
     * from half a cover up (by the cover before the relief, as SNOW_REFL_HLSL has it). A character's, and the water's, are as they were */ \
    "float snow_bare(uint dk, float2 fpx, float3 P) {\n" \
    "  if (u.aoc.w > 0.0 && any(texel(10, int2(fpx)).rg > 0.5)) return 1.0;\n" \
    "  float3 N; float lump, rel, fg;\n" \
    "  return 1.0 - saturate(2.0 * snow_lies2(dk, fpx, P, N, lump, rel, fg) * u.snowfade.z);\n" \
    "}\n" \
    /* the colour of the surface a lamp lights at the pixel, a its own (SNOW_ALB_HLSL): the snow's by as much as lies there. Not on a \
     * character or the water */ \
    "float3 snow_alb(float3 a, float2 fpx, float z) {\n" \
    "  if (u.aoc.w > 0.0 && any(texel(10, int2(fpx)).rg > 0.5)) return a;\n" \
    "  float3 N; float lump, rel, fg, k = snow_lies2(0, fpx, view_pos(fpx, z), N, lump, rel, fg);\n" \
    "  return lerp(a, max(a, float3(0.68, 0.69, 0.7)), saturate(k * rel * u.snowfade.z));\n" \
    "}\n" \
    /* the lip at a pixel the snow doesn't lie on (P): what lies on the top over it, hung a little over the edge. The wall's \
     * own top edge is found, so the lip is the same from every camera: the wall is followed up its own face (U) for a \
     * foot (0.3 of height); where what shows there is behind the wall's plane the wall has ended under it, and eight \
     * halvings say where (something in front of the plane - an eave, a crate, a character - and nothing is known: no lip). \
     * The edge is `rise` over P, and its snow comes down the wall as far as a noise along the edge says (0.1 to 0.28). How \
     * much: what a top there holds, by the edge's own place in the world, as level as what shows right behind the edge (a \
     * steep roof: none; water, a character: none) - a stair's tread from below is hidden by its own riser. Never the snow \
     * read off the pixel behind the edge: with the camera level with a tread that is the tread in one column and the riser \
     * behind it in the next, and the lip came and went in blocks along the step (2026-12-19). (Before that it was the pixel a foot over P that was looked at, and the \
     * snow seen there copied: from a low camera that pixel is the next riser up, and the lip went or slid down the \
     * riser.) Not on a floor or an underside, not under a pixel's size */ \
    "float snow_lip(float2 fpx, float3 P) {\n" \
    "  float3 up = -u.snowy.xyz, Th, S; float foot, lip = 0.0; float2 hx, x;\n" \
    "  float3 G = snow_face(2, fpx, P, foot);\n" \
    "  float gu = dot(G, up);\n" \
    "  float3 U = up - G * gu; U *= rsqrt(max(dot(U, U), 1e-6));\n" \
    "  float uh = max(dot(U, up), 0.5), hi = 0.3 / uh, lo = 0.0, tol = 0.02 + 0.0015 * length(P);\n" \
    "  float off = snow_off(P + U * hi, G, Th, hx);\n" \
    "  if (gu > 0.7 || gu < -0.3 || distance(hx, fpx) < 1.5 || any(hx < u.vp.xy) || any(hx > u.vp.xy + u.vp.zw)) return 0.0;\n" \
    "  [branch] if (off < -tol) {\n" \
    "    bool front = false;\n" \
    "    [unroll] for (int k = 0; k < 8; ++k) {\n" \
    "      float m = 0.5 * (lo + hi), s = snow_off(P + U * m, G, S, x);\n" \
    "      if (s < -tol) { hi = m; Th = S; hx = x; } else { lo = m; front = front || s > tol; }\n" \
    "    }\n" \
    "    float m = 0.5 * (lo + hi), rise = m * uh;\n" \
    "    float3 E = P + U * m, W = snow_world(E), D = Th - E; float top;\n" \
    "    float hang = 0.1 + 0.18 * snow_noise((W.xz + W.y * float2(0.37, -0.29)) * 3.1 + 7.0);\n" \
    "    [branch] if (!front && rise < hang) {\n" \
    "      float2 hm = u.aoc.w > 0.0 ? texel(10, int2(hx)).rg : float2(0.0, 0.0);\n" /* (a character's top; the game's water's) */ \
    "      float d2 = dot(D, D); bool near_ = d2 < 0.03 && hm.r <= 0.5, known = true;\n" \
    "      if (near_ && u.sunuv.w > 0.0) known = normal_det(1.0, hx, Th).w > 0.0 || smooth_at(hx, Th).w > 0.0 || snow_bump(hx);\n" \
    /* (how steep what is behind the edge rises, from three pixels or a hand's breadth up: the pixel right behind it is less \
     * than a pixel's own error away, and a bevel came out level in one column and steep in the next) */ \
    "      float st = max(0.06, 3.0 * foot), so = snow_off(E + U * st, G, S, x), sl = 0.0;\n" \
    "      if (so < -tol) { D = S - E; sl = saturate(dot(D, up) * rsqrt(max(dot(D, D), 1e-8)) - 0.1); }\n" \
    /* (a lip hangs from a wall, not from the triangles of a rounded shape: a statue had one under each, shards all over it. A \
     * wall stands upright, or its smooth normal is its own facing all the way down it. An upright triangle of a rounded shape \
     * is told by its smooth normal at the edge: within some 35 degrees of its facing, where one averaged over a real corner, a \
     * stair's, is 45 off, and it goes on over the edge, or turns on the way down) */ \
    "      float wall = 1.0, so2 = snow_off(P + U * lo, G, S, x); float4 Na = smooth_at(x, S);\n" \
    "      [branch] if (Na.w > 0.0) {\n" \
    "        float4 Nb = near_ ? smooth_at(hx, Th) : float4(0.0, 0.0, 0.0, 0.0);\n" \
    "        float d = abs(dot(Na.xyz, G)), nu = abs(dot(Na.xyz, up)), tilt = smoothstep(0.08, 0.2, abs(gu)), turn = 0.0, same = 0.0;\n" \
    "        float fit = max(smoothstep(0.73, 0.82, d), tilt * (1.0 - smoothstep(0.78, 0.92, nu)));\n" \
    "        if (Nb.w > 0.0) same = smoothstep(0.88, 0.96, abs(dot(Na.xyz, Nb.xyz)));\n" \
    "        so2 = snow_off(E - U * 0.2, G, S, x); Nb = smooth_at(x, S); bool on = Nb.w > 0.0 && abs(so2) < 0.12;\n" \
    "        if (on) turn = length(Na.xyz - Nb.xyz);\n" \
    "        float own = smoothstep(0.965, 0.99, d) * (1.0 - smoothstep(0.06, 0.16, turn));\n" \
    /* (the pixels at the very edge, whose facing by the depth is half the wall's and half the top's) */ \
    "        own = max(own, smoothstep(0.9, 0.97, nu));\n" \
    "        if (on) own = max(own, (1.0 - smoothstep(0.1, 0.25, nu)) * (1.0 - smoothstep(0.02, 0.06, turn)));\n" \
    "        same = fit * max(same, smoothstep(0.05, 0.14, turn) * (1.0 - smoothstep(0.7, 1.0, turn)));\n" \
    /* (... and goes on sideways, one way at least, for a third of a yalm: a face's or a fang's small triangles don't) */ \
    "        float3 H = normalize(cross(G, up)) * 0.35; float ea = snow_off(P + H, G, S, x), eb = snow_off(P - H, G, S, x);\n" \
    "        float along = 1.0 - smoothstep(1.2 * tol, 2.0 * tol, min(abs(ea), abs(eb)));\n" \
    "        wall = (1.0 - same) * max(own, 1.0 - tilt) * max(along, smoothstep(0.9, 0.97, nu));\n" \
    "      }\n" \
    "      [branch] if (!known || (hm.g > 0.5 && hm.r <= 0.5)) top = 0.0;\n" \
    /* (thin on every top, paved or not: whether it is can't be told where the camera is level with it) */ \
    "      else top = snow_top(W, foot, sqrt(1.0 - sl * sl), true);\n" \
    "      lip = wall * top * (1.0 - smoothstep(0.6 * hang, hang, rise));\n" \
    "    }\n" \
    "  }\n" \
    "  return lip;\n" \
    "}\n" \
    /* how bright the ground round the pixel is (the square of its mean root), for weather.snow.opacity over 1: the snow lit by \
     * the ground's light - a lamp's pool - and not by its texture. Twelve taps over some 0.9 of a yalm, none of them on \
     * another surface's depth or a character */ \
    "float snow_ground(float2 fpx, float z, float lp) {\n" \
    "  float r = clamp(0.45 * abs(u.proj.x) * u.vp.z / max(abs(z), 0.1), 3.0, 60.0), s = sqrt(max(lp, 0.0)), n = 1.0;\n" \
    "  [loop] for (int k = 0; k < 12; ++k) {\n" \
    "    float a = 2.3999632 * k; float2 q = fpx + float2(cos(a), sin(a)) * (r * sqrt((k + 0.5) / 12.0));\n" \
    "    int2 t = int2(clamp(q, u.vp.xy, u.vp.xy + u.vp.zw - 1.0));\n" \
    "    float tz = view_z(texel(2, t).r);\n" \
    "    if (tz == 0.0 || abs(tz - z) > 0.8 + 0.08 * abs(z) || (u.aoc.w > 0.0 && texel(10, t).r > 0.5)) continue;\n" \
    "    s += sqrt(max(dot(texel(6, t).rgb, LUMA), 0.0)); n += 1.0;\n" \
    "  }\n" \
    "  s /= n; return s * s;\n" \
    "}\n" \
    /* whether the surface at P (facing N) is wide enough for snow to lie on, 0 to 1: looked at 0.15 of a yalm off it both ways \
     * along six lines, how many have it on either side still. A tooth's or a claw's are one or two, a corner's three, and a \
     * step's edge or a back against the sky has it along all six. What stands in front counts as neither; not told where the ring is under a few pixels, nor of leaves and paving. \
     * On the surface is on its smooth plane or on the triangle's own (G): where the normals lean far off a level face, its own \
     * points a hand off were off the smooth plane, and Carpenters' Landing's barge deck was bare in shapes that moved with the camera */ \
    "float snow_wide(float2 fpx, float3 P, float3 N) {\n" \
    "  float r = 0.15 * abs(u.proj.y) * 0.5 * u.vp.w / max(abs(P.z), 0.1), far_ = smoothstep(2.0, 4.0, r), on = 0.0, n = 0.0;\n" \
    "  float l2 = dot(detail_at(fpx).xyz, detail_at(fpx).xyz);\n" \
    "  if (far_ <= 0.0 || u.sunuv.w <= 0.0 || l2 < 2.0 || l2 > 12.25) return 1.0;\n" \
    "  float tol = 0.07 + 0.0015 * length(P), foot; float3 G = snow_face(2, fpx, P, foot);\n" \
    "  [loop] for (int k = 0; k < 6; ++k) {\n" \
    "    float a = 0.5235988 * k + 0.2; float2 d = float2(cos(a), sin(a)) * r; bool seen = true, has = false;\n" \
    "    [unroll] for (int s = -1; s <= 1; s += 2) {\n" \
    "      float2 q = floor(fpx + d * s) + 0.5; float3 Q = pos_at(2, q); bool sky = abs(Q.z) < 1e-6;\n" \
    "      if (any(q < u.vp.xy) || any(q > u.vp.xy + u.vp.zw) || (!sky && abs(Q.z) < abs(P.z) - 0.4)) seen = false;\n" \
    "      else if (!sky && min(abs(dot(Q - P, N)), abs(dot(Q - P, G))) < tol) has = true;\n" \
    "    }\n" \
    "    if (has || seen) { n += 1.0; on += has ? 1.0 : 0.0; }\n" \
    "  }\n" \
    "  return n < 3.0 ? 1.0 : lerp(1.0, smoothstep(0.34, 0.5, on / n), far_);\n" \
    "}\n" \
    /* the scene's colour c at the pixel with its snow, and in alpha how much of it is snow (the occlusion leaves that much) */ \
    "float4 snow_coat(float3 c, float2 fpx, float z) {\n" \
    "  float3 P = view_pos(fpx, z), up = -u.snowy.xyz, N;\n" \
    "  float cover, lump = 0.5, lip = 0.0, rel = 1.0, fg;\n" \
    "  bool grs = u.snowq.w > 0.5 && texel(8, int2(fpx)).r != texel(2, int2(fpx)).r;\n" \
    "  float2 cm = u.aoc.w > 0.0 ? texel(10, int2(fpx)).rg : float2(0.0, 0.0);\n" \
    "  bool chr = !grs && cm.r > 0.5;\n" \
    /* (water, the game's or VanaCore's, or the bed seen through it: the mask's green, gfx_d3d12_cmask.h wmask_usable. Asked \
     * before the grass and the characters: VanaCore's water is drawn after both and writes its depth, so a pixel of it isn't \
     * the depth before the grass either, and the legs under it are still marked. A tuft or a character in front of water \
     * clears the mark as it's drawn) */ \
    "  if (cm.g > 0.5) return float4(c, 0.0);\n" \
    "  if (grs) {\n" \
    "    N = up; fg = 1.0;\n" \
    "    cover = 0.9 * snow_top(snow_world(P), 2.0 * abs(z) / max(abs(u.proj.x) * u.vp.z, 1e-3), 1.0, false);\n" \
    "  } else if (chr) {\n" \
    "    float foot;\n" \
    "    N = snow_face(2, fpx, P, foot);\n" \
    "    float4 Ns = smooth_at(fpx, P);\n" \
    "    if (Ns.w > 0.0 && dot(Ns.xyz, Ns.xyz) > 1e-6) N = normalize(dot(Ns.xyz, P) > 0.0 ? -Ns.xyz : Ns.xyz);\n" \
    "    float3 W = snow_world(P);\n" \
    "    int who; float amt = snow_on(W, who);\n" \
    "    if (amt <= 0.001) return float4(c, 0.0);\n" \
    "    amt *= snow_open(W, foot, true);\n" \
    "    float th = lerp(1.25, 0.56, amt);\n" \
    "    cover = 0.85 * smoothstep(th - 0.12, th + 0.14, dot(N, up));\n" \
    /* (none under its own body or another's: an open mouth's tongue faces the sky, under the whole of the head) */ \
    "    [branch] if (cover > 0.0) cover *= snow_under(W, who);\n" \
    "  } else {\n" \
    "    cover = snow_lies2(2, fpx, P, N, lump, rel, fg);\n" \
    "    if (cover < 0.0) return float4(c, 0.0);\n" \
    /* (the lip only on a face it can hang down, snow_lip's own test, and asked here: level ground the snow half covers - \
     * while it settles or thaws, and all of Stone Relief's paving up close - went through the lip's search at every pixel, \
     * some 5 ms of a frame at 2560x1600, 2026-12-04) */ \
    "    [branch] if (cover < 0.98 && u.snow.x > 0.001 && fg <= 0.7 && fg >= -0.3) lip = snow_lip(fpx, P);\n" \
    "    [branch] if (cover * rel + lip > 0.01) { float w = snow_wide(fpx, P, N); cover *= w; lip *= w; }\n" \
    "  }\n" \
    "  lip = saturate(lip - cover);\n" \
    /* (weather.snow.opacity over 1, on the world: 1 no ground seen through, but only where the snow lies thick. Its thin \
     * stretches, the joints and the bare patches are as ever: solid all over, a plaza was one flat white sheet, 2026-12-18) */ \
    "  float full = chr ? 0.0 : u.snowfade.w * smoothstep(0.4, 0.9, cover * rel + lip);\n" \
    "  cover = cover * rel + lip;\n" \
    "  if (cover <= 0.0) return float4(c, 0.0);\n" \
    "  float3 Nn = normalize(lerp(N, up, 0.5));\n" \
    "  float ndl = u.sun.w > 0.0 ? saturate(dot(Nn, u.sun.xyz) * 0.6 + 0.4) : 0.0;\n" \
    "  float3 L = u.snowc.rgb + u.suncol.rgb * (ndl * u.snowm.z);\n" \
    "  float lm = max(max(L.r, L.g), max(L.b, 1e-3));\n" \
    "  float lp = dot(c, LUMA), lq = lp, show = 1.0;\n" \
    /* (... what is far brighter than the ground round it, a spell or a falling flake, still shows over the snow) */ \
    "  [branch] if (full > 0.0) {\n" \
    "    float lg = snow_ground(fpx, z, lp);\n" \
    "    lq = lerp(lp, lg, full); show = lerp(1.0, smoothstep(2.5, 4.0, lp / max(lg, 1e-3)), full);\n" \
    "  }\n" \
    /* (0.78: at eight tenths it stood out of a dusk as the brightest thing in it, at seven it was grey by day; the night's own \
     * dimming is in u.snowc and u.snowm.z; the lamps' own ceiling on a pale surface is fx_elc's light_ease) */ \
    /* (and 0.98, eased off below, since 2026-12-18, the night's dimming in place: "it should naturally be more white") */ \
    "  float lit = min(max(dot(L, LUMA) * 1.04, sqrt(max(lq, 0.0)) * 0.93), 0.98);\n" \
    "  float3 S = float3(0.97, 0.985, 1.0) * lerp(float3(1.0, 1.0, 1.0), L / lm, 0.5) * lit * (1.0 + (0.1 + 0.1 * full) * (lump - 0.5));\n" \
    /* (the world's keeps a share of what it lies on: ground that is snow already - a snowfield's own texture, the prints \
     * pressed into it - shows through, and it lies thinner on dark rock; the lip's underside a little darker) */ \
    "  if (!chr) S *= lerp(0.86 + 0.14 * saturate(lp / max(lit, 1e-3)), 1.0, full) * (1.0 - 0.12 * lip / cover);\n" \
    "  S *= u.snowb.x;\n" /* (weather.snow.brightness; eased off over 0.85, so its mottle isn't lost in flat white) */ \
    "  S = lerp(S, 1.0 - 0.15 * exp((0.85 - S) / 0.15), step(0.85, S));\n" \
    /* (weather.snow.opacity: the whole coat fainter, the world's and the characters', so the occlusion, the player's light, \
     * the prints and the paths take it for as much less snow) */ \
    "  cover = saturate(cover * u.snowfade.z * (1.0 + (grs ? 0.1 * full : 0.0)));\n" \
    "  return float4(lerp(c, max(c * show, S), cover), cover);\n" \
    "}\n" \
    SNOWP_FUNCS_HLSL

/* fx_comp, its shadows' share read (sun): settled snow at the foot of a wall between it and a low sun is in the wall's shadow. The
 * maps hold a point off its surface by their texels, over a yalm for ground the sun only grazes, and so from behind a wall one
 * polygon thick: that strip came out lit, its edges the ground's triangles. The bare ground's own shade hid it; the snow, pale
 * whichever way it faces, was a bright band with straight edges (Giddeus at dusk, 2026-12-24) */
#define SNOW_SHADE_HLSL "  [branch] if (snowk > 0.01 && u.smap.x > 0.0 && u.sun.w > 0.0) sun = min(sun, 1.0 - u.smap.x * snowk * snow_wall(i.pos.xy, z));\n"

/* fx_comp, once the pixel's colour c and view z are read: the coat, before the occlusion and the shadows; snowk how much of
 * the pixel is snow now, which the occlusion leaves alone (fx_comp's own line) */
#define SNOW_COAT_HLSL \
    SNOWP_PRE_HLSL \
    "  float snowk = 0.0;\n" \
    "  if (u.snow.x + u.snow.y > 0.0 && z != 0.0) { float4 sc = snow_coat(c.rgb, i.pos.xy, z); c.rgb = sc.rgb; snowk = sc.a; }\n" \
    SNOWP_COAT_HLSL
