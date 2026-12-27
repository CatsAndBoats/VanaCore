/* gfx_d3d12_slight_hlsl.h: VanaCore's spell lights, their part of the effects' HLSL (gfx_d3d12.c FX_HLSL_2), Direct3D 12's.
 * Kept apart for the length of gfx_d3d12.c.
 *
 * [graphics.effects] elight_spell (el_run). A spell or an ability on a character (d3d8.c character_effect) is a light where
 * it is cast, in the world: it reaches round the caster, down onto the ground under them and behind them, where the bleed
 * round the sprite (elight_actor, fx_elc's levels) reaches only what is near it on the screen and at about its depth.
 *
 * Where each light is comes from the game (gfx_shared.c gfx_spell_lights), and it is a point light as every other is
 * (gfx_d3d12_lights.h; u.lpos's first 4, w its reach, 0 off). What colour comes from the effect's own picture here, so a
 * spell lights the world in the colour it is drawn in.
 *
 * sl_px: a view-space point's scene pixel (xy) and its distance (z). The same projection as fx_elc's to_px, which is
 * defined after this part of the source.
 *
 * fx_els: one pixel for each light, its colour. The spells' and abilities' additive draws alone, on black (input 0,
 * el_part(2)), read where the light is on the screen: nine taps over half the light's own size there (its reach at its
 * distance, 4 to 96 pixels across), so a bubble's rim counts with its middle and a core blown past white doesn't make
 * every spell's light white. rgb = the colour at unit brightness times how bright it is, eased - a core many times past
 * white lights a little harder, not many times harder. The colour is kept from the frame before (input 1, the other of
 * the pair el_run writes and reads in turn) where the light is off the screen or nothing was drawn at it: a cast ends on
 * a frame, and the light fades out over the third of a second after it in the colour it had. Nothing drawn at it on the
 * screen, its colour fades too (5% a frame), so a light whose draws go on elsewhere doesn't stay lit (2026-12-02).
 *
 * The lamp lights ([graphics.effects] elight_lamp) of the zone's flames (d3d8_lamps.h; u.lpos 4 to 19) are the same: fx_els's
 * pixels 4 to 19 (the zone's own point lights, u.lpos 20 on, have their own colours), their colours read from all the effects' picture (input 2) over 2.5 world units round
 * the lamp, eased over frames, and only the hue of it (its brightest channel 1): how bright a flame's light is doesn't come from
 * how its flame looks on the screen (gfx_d3d12_lights.h pl_gather). The light both give is worked out in a layer (gfx_d3d12_lamp_hlsl.h fx_lamp) and read
 * from it by fx_elc (light_layer). */
#pragma once

#define FX_SLIGHT_HLSL \
    "float3 sl_px(float3 R) {\n" \
    "  float rd = R.z * u.hand.x;\n" \
    "  float2 ndc = float2(R.x * u.proj.x + R.z * u.proj.z, R.y * u.proj.y + R.z * u.proj.w) / max(rd, 1e-4);\n" \
    "  return float3(u.vp.xy + float2(ndc.x * 0.5 + 0.5, 0.5 - ndc.y * 0.5) * u.vp.zw, rd);\n" \
    "}\n" \
    "float4 fx_els(FO i) : SV_Target {\n" \
    "  uint k = (uint)i.pos.x;\n" \
    "  float4 was = texel(1, int2(k, 0));\n" \
    "  bool lamp = k >= 4u;\n" \
    "  float4 L = u.lpos[min(k, 51u)];\n" \
    "  if (k >= 52u || L.w <= 0.0) return float4(0.0, 0.0, 0.0, 0.0);\n" \
    /* (a flame not yet drawn on the screen - found off it, or from the zone's cache - has a flame's warm colour till it is: \
      * it had none and gave no light, so a lamp beside or behind the camera stayed dark till looked at, Josh 2026-12-09) */ \
    "  if (lamp && !(was.a > 0.0)) was = float4(1.0, 0.63, 0.31, 0.5);\n" \
    "  float3 at = sl_px(L.xyz);\n" \
    "  float rpx = clamp((lamp ? 2.5 : L.w) * u.proj.y * 0.5 * u.vp.w / max(at.z, 1e-4), 4.0, 96.0) * 0.5;\n" \
    "  if (!(at.z > 0.05) || any(at.xy < u.vp.xy - rpx) || any(at.xy >= u.vp.xy + u.vp.zw + rpx)) return was;\n" \
    "  float3 sum = float3(0.0, 0.0, 0.0);\n" \
    "  [unroll] for (int t = 0; t < 9; ++t) {\n" \
    "    float2 o = float2(float(t % 3) - 1.0, float(t / 3) - 1.0) * rpx;\n" \
    "    float2 q = (floor(clamp(at.xy + o, u.vp.xy, u.vp.xy + u.vp.zw - 1.0)) + 0.5) / u.size.xy;\n" /* (their size may be half: el_small) */ \
    "    if (lamp) sum += tap(2, q).rgb; else sum += tap(0, q).rgb;\n" \
    "  }\n" \
    "  float3 c = sum / 9.0;\n" \
    "  float l = dot(c, LUMA);\n" \
    /* (nothing drawn at a spell's light on the screen: its colour fades, by a twentieth a frame. A light kept lit by draws that \
      * are elsewhere, as a dead monster's spot was by those round it, stayed as bright as the spell that killed it) */ \
    "  if (!(l > 1e-4)) return lamp ? was : was * 0.95;\n" \
    "  if (!lamp) return float4((c / l) * (l / (1.0 + l)), 1.0);\n" \
    /* (a lamp's: its flame's hue alone, its brightest channel 1. How bright the light is is the light's own (pl_gather), the same \
     * from anywhere. It was also as bright as the flame was on the screen, l / (0.15 + l): Lower Jeuno's Auction House lanterns, \
     * small and half under their canopy, lit next to nothing, a flame not drawn yet lit at the full, and each changed as the \
     * camera moved, Josh 2026-12-10) */ \
    "  float4 now = float4(c / max(max(c.r, max(c.g, c.b)), 1e-5), 1.0);\n" \
    /* (a lamp's colour eased over about a second, 0.02 a frame: at 0.2 it followed the flame's sprites as they played and as the camera \
     * framed them, and a fireplace's light flickered over the room, Josh 2026-12-09. Slower the fainter the flame is there: a \
     * glimpse of it, or of another effect by it, is little to tell its hue by) */ \
    "  return lerp(was, now, 0.02 * saturate(l / 0.15));\n" \
    "}\n" \
    /* the light at a scene pixel from the layer (fx_lamp, input 8; half the size): the four texels round it, those at its own \
     * distance */ \
    "float3 light_layer(float2 rp, float dist) {\n" \
    "  float2 h = (rp - u.vp.xy) / u.vp.zw * u.llc3.yz - 0.5, f = frac(h);\n" \
    "  int2 b = int2(floor(h));\n" \
    "  float3 sum = float3(0.0, 0.0, 0.0);\n" \
    "  float ws = 0.0;\n" \
    "  [unroll] for (int n = 0; n < 4; ++n) {\n" \
    "    int2 o = int2(n & 1, n >> 1);\n" \
    "    float4 t = texel(8, clamp(b + o, int2(0, 0), int2(u.llc3.yz) - 1));\n" \
    "    t.a = abs(t.a);\n" \
    "    float w = t.a > 0.0 ? ((o.x ? f.x : 1.0 - f.x) * (o.y ? f.y : 1.0 - f.y) + 1e-3) / (0.01 + abs(t.a - dist) / dist) : 0.0;\n" \
    "    sum += t.rgb * w, ws += w;\n" \
    "  }\n" \
    "  return max(sum / max(ws, 1e-6), float3(0.0, 0.0, 0.0));\n" /* (one texel alone can be under 0, fx_lamp: the rays' share off it) */ \
    "}\n" \
    /* tuft_at: whether VanaCore's grass is what shows at a scene pixel: its depth (input dk) isn't the depth before the grass (wk) and is \
     * the depth before VanaCore's water (sk), which is drawn after the grass and writes its own (tuft_inputs; with no water that \
     * one reads 0) */ \
    "bool tuft_at(uint dk, uint wk, uint sk, int2 p) {\n" \
    "  float d = texel(dk, p).r, s = texel(sk, p).r;\n" \
    "  return d != texel(wk, p).r && view_z(d) != 0.0 && (s == 0.0 || s == d);\n" \
    "}\n" \
    /* the surface's own colour at a scene pixel (fx_elc; s the picture there, for the grass's: tuft_u), w 1 with one known and 0 without */ \
    "float4 alb_one(int2 p, float3 s) {\n" \
    "  float4 a = u.llc2.x > 0.0 ? ALB_AT(p) : float4(0.0, 0.0, 0.0, 0.0);\n" \
    "  if (u.ltuft.w > 0.0 && a.a <= 0.5 && tuft_at(0, 9, 11, p)) return float4(saturate(s / u.ltuft.rgb), 1.0);\n" \
    "  return a.a > 0.5 ? float4(a.rgb, 1.0) : float4(0.0, 0.0, 0.0, 0.0);\n" \
    "}\n" \
    /* ... under a pixel of DLSS's output (dlss5_elight_post), whose place in the scene is rp: the nine scene pixels round it, each by \
     * how near it is (a quadratic B-spline: one coming in or going out as the jitter moves the scene weighs nothing then, so a \
     * fine pattern holds still), w the share of them with one known. \
     * The lamps went by the output's own picture there, and a see-through wing over someone took the light meant for them at the \
     * wing's brightness: their shape stood out on it, with DLSS 5 alone (a summon's wing over a player, 2026-12-27) */ \
    "float4 alb_soft(float2 rp, float3 s) {\n" \
    "  float4 sum = float4(0.0, 0.0, 0.0, 0.0);\n" \
    "  [branch] if (u.llc2.x > 0.0) {\n" \
    "    [loop] for (int n = 0; n < 9; ++n) {\n" \
    "      int2 p = int2(rp) + int2(n % 3, n / 3) - 1;\n" \
    "      float2 d = abs(float2(p) + 0.5 - rp), f = max(1.5 - d, 0.0), w = d < 0.5 ? 0.75 - d * d : 0.5 * f * f;\n" \
    "      float4 a = alb_one(p, s);\n" \
    "      sum += float4(a.rgb * a.a, a.a) * (w.x * w.y);\n" \
    "    }\n" \
    "  }\n" \
    "  return sum.a > 0.0 ? float4(sum.rgb / sum.a, saturate(sum.a)) : float4(0.0, 0.0, 0.0, 0.0);\n" \
    "}\n" \
    /* the layer's light `la` as fx_elc adds it to a surface that is `have` with what came before it: eased, in its own colour, \
     * so the surface's brightest channel ends at 0.8 at most. It had no ceiling and grows with the surface's brightness, so \
     * pale ground under a lamp - settled snow most of all - went past white to flat white, every channel (Lower Jeuno at \
     * night, 2026-12-04). Dark and middling ground, far from the ceiling, is lit as before */ \
    "float3 light_ease(float3 la, float3 have) {\n" \
    "  float lm = max(la.r, max(la.g, la.b)), room = max(0.8 - max(have.r, max(have.g, have.b)), 0.03);\n" \
    "  return la / pow(1.0 + pow(lm / room, 4.0), 0.25);\n" \
    "}\n"
