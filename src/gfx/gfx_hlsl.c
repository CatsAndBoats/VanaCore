/* HLSL (Shader Model 5.1) for a draw's keys (gfx.h): the Direct3D 12 back end's counterpart of
 * gfx_msl.c, with the same fixed-function pipeline - transform, lighting, fog, texture coordinate
 * generation and transforms, the texture stage cascade, alpha test - as one vertex and one pixel
 * function per key pair, and vs.1.x / ps.1.x shaders translated (gfx_hlsl_shaders.c). Pure C: the
 * D3D12 side (gfx_d3d12.c) compiles the text and caches the result by key.
 *
 * Conventions the functions follow (the root signature is gfx_d3d12.c's):
 *   - matrices are D3D's bytes in a column_major float4x4, so `mul(m, v)` is D3D's v * M;
 *   - D3D8 puts pixel centers on integer coordinates and D3D12 on half-integers: every clip-space
 *     position moves by half a pixel (the "position fixup"), as on Metal;
 *   - vertex fetch is by hand from the stream buffers (raw buffers t0..t3), stride and per-register
 *     offset in the uniforms, so one function serves any offsets and strides;
 *   - the uniforms are b0 in both stages; textures and samplers are indices into the descriptor
 *     heaps (b1), Texture2D in space1 and TextureCube in space2. */
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "gfx.h"
#include "gfx_hlsl.h"

_Static_assert(sizeof(GfxU) == 3536, "GfxU must match the HLSL struct U");

void sb_printf(Sb* b, const char* fmt, ...)
{
    va_list ap;
    for (;;)
    {
        size_t room = b->cap - b->len;
        va_start(ap, fmt);
        int n = b->cap ? vsnprintf(b->s + b->len, room, fmt, ap) : -1;
        va_end(ap);
        if (n >= 0 && (size_t)n < room)
        {
            b->len += (size_t)n;
            return;
        }
        b->cap = b->cap ? b->cap * 2 : 8192;
        if (n >= 0 && b->cap < b->len + (size_t)n + 1)
            b->cap = b->len + (size_t)n + 1;
        b->s = (char*)realloc(b->s, b->cap);
    }
}

#ifdef VANACORE
int gfx_hlsl_d3d11;

/* PRELUDE's texture and sampler declarations for Direct3D 11 (gfx_hlsl_d3d11): a register per stage */
static const char PRELUDE_D3D11_RESOURCES[] =
    "Texture2D tx2_0 : register(t4); Texture2D tx2_1 : register(t5); Texture2D tx2_2 : register(t6); Texture2D tx2_3 : register(t7);\n"
    "Texture2D tx2_4 : register(t8); Texture2D tx2_5 : register(t9); Texture2D tx2_6 : register(t10); Texture2D tx2_7 : register(t11);\n"
    "TextureCube txc_0 : register(t12); TextureCube txc_1 : register(t13); TextureCube txc_2 : register(t14); TextureCube txc_3 : register(t15);\n"
    "TextureCube txc_4 : register(t16); TextureCube txc_5 : register(t17); TextureCube txc_6 : register(t18); TextureCube txc_7 : register(t19);\n"
    "SamplerState smp_0 : register(s0); SamplerState smp_1 : register(s1); SamplerState smp_2 : register(s2); SamplerState smp_3 : register(s3);\n"
    "SamplerState smp_4 : register(s4); SamplerState smp_5 : register(s5); SamplerState smp_6 : register(s6); SamplerState smp_7 : register(s7);\n";
#endif

static const char PRELUDE[] =
    "#define INFINITY asfloat(0x7F800000u)\n"
    "struct Light { float4 diffuse, specular, ambient, pos, dir, att, spot; };\n"
    "struct U {\n"
    "  float4x4 wvp, wv, wvit;\n"
    "  float4x4 texm[8];\n"
    "  float4 mat_d, mat_a, mat_s, mat_e, params, ambient, tfactor, fogcolor, params2, vp;\n"
    "  int4 vofs, stride;\n"
    "  int4 offset[5];\n"
    "  Light light[8];\n"
    "  float4 vsc[96];\n"
    "  float4 psc[8];\n"
    "};\n"
    "cbuffer CU : register(b0) { U u; };\n"
    "cbuffer Bind : register(b1) { uint4 ti[2]; uint4 si[2]; };\n"
    "cbuffer Sun : register(b2) { float4x4 sun_m; float4 sun_f; };\n"
    "ByteAddressBuffer s0 : register(t0);\n"
    "ByteAddressBuffer s1 : register(t1);\n"
    "ByteAddressBuffer s2 : register(t2);\n"
    "ByteAddressBuffer s3 : register(t3);\n"
    "Texture2D tx2[] : register(t0, space1);\n"
    "TextureCube txc[] : register(t0, space2);\n"
    "SamplerState smp[] : register(s0);\n"
    "float4 ld_color(ByteAddressBuffer b, int a) { uint c = b.Load(a); return float4((c >> 16) & 255, (c >> 8) & 255, c & 255, c >> 24) / 255.0; }\n"
    "float4 ld_ubyte4(ByteAddressBuffer b, int a) { uint c = b.Load(a); return float4(c & 255, (c >> 8) & 255, (c >> 16) & 255, c >> 24); }\n"
    "float4 ld_short2(ByteAddressBuffer b, int a) { int c = asint(b.Load(a)); return float4((c << 16) >> 16, c >> 16, 0, 1); }\n"
    "float4 ld_short4(ByteAddressBuffer b, int a) { int2 c = asint(b.Load2(a)); return float4((c.x << 16) >> 16, c.x >> 16, (c.y << 16) >> 16, c.y >> 16); }\n";

/* lit per pixel: the vertex function passes on what the lighting starts from (the normal, the
 * position and the material colors), and the pixel function lights - the same equations, but a
 * highlight no longer depends on where the vertices fall. pixel 1: the directional lights (the sun,
 * the moon) per pixel, the point and spot lights per vertex as the game made them - its torches
 * flicker, and a pool of light per pixel pulses with them; pixel 2: all of them per pixel.
 * (gfx_msl.c's) */
static int pixel_lit(const GfxVsKey* k) { return k->pixel && k->lighting && !k->rhw && !k->flat && !k->prog; }
static int point_per_vertex(const GfxVsKey* k)
{
    if (k->pixel != 1)
        return 0;
    for (int i = 0; i < k->nlights; ++i)
        if (k->light_type[i] != 3)
            return 1;
    return 0;
}

/* the vertex function's output: what the pixel function reads. water: a zone's water tile (GfxFsKey.water) also passes
 * on where the pixel stands in the world and in view space; pool (GfxFsKey.pool), where it stands in view space */
static void emit_vout(Sb* b, const GfxVsKey* k, int water, int pool, int lens)
{
    int ntex = k->ntex;
    const char* fl = k->flat ? "nointerpolation " : "";
    sb_printf(b, "struct VOut {\n  float4 pos : SV_Position;\n  %sfloat4 d : COLOR0;\n  %sfloat4 s : COLOR1;\n", fl, fl);
    if (pixel_lit(k))
        sb_printf(b, "  float3 n : LN;\n  float4 pe : LPE;\n  float4 md : LMD;\n  float4 ma : LMA;\n  float4 ms : LMS;\n  float4 me : LME;\n%s",
            point_per_vertex(k) ? "  float4 pa : LPA;\n  float4 pd : LPD;\n  float4 ps : LPS;\n" : "");
    for (int i = 0; i < ntex; ++i)
        sb_printf(b, "  float4 t%d : TEXCOORD%d;\n", i, i);
    if (k->cpos)
        sb_printf(b, "  float4 cp : CLIPP;\n");
    if (k->cpos >= 2) /* the normal's clip-space direction (gfx_hlsl_shaders.c) */
        sb_printf(b, "  float4 cn : CLIPN;\n");
    if (k->motion && !(k->motion & GFX_MO_MASK)) /* VanaCore's motion pass: the clip-space position this frame (without DLSS's jitter) and the frame before */
        sb_printf(b, "  float4 mc : MOTC;\n  float4 mp : MOTP;\n");
    if (water)
        sb_printf(b, "  float3 wp : WATP;\n  float3 wpe : WATE;\n");
    if (pool)
        sb_printf(b, "  float3 pp : POOLP;\n");
    if (lens) /* the rain pass's: the cells round this one with a droplet on the lens, a bit each, and this cell (gfx_hlsl_rain.h) */
        sb_printf(b, "  nointerpolation uint3 lens : LENS;\n");
    sb_printf(b, "  float fog : FOG;\n  float ez : EZ;\n%s};\n",
        k->clip ? "  float4 cd0 : SV_ClipDistance0;\n  float4 cd1 : SV_ClipDistance1;\n" : "");
}

/* v# for an element: a float4 read from its stream (shared with gfx_hlsl_shaders.c's vs.1.x) */
void gfx_hlsl_fetch(Sb* b, const GfxVsKey* k, int reg);
void gfx_hlsl_fetch(Sb* b, const GfxVsKey* k, int reg)
{
    const GfxElem* e = &k->el[reg];
    if (!e->used)
    {
        sb_printf(b, "  float4 v%d = float4(0, 0, 0, 1);\n", reg);
        return;
    }
    sb_printf(b, "  int ad%d = vi * u.stride[%d] + u.offset[%d][%d];\n", reg, e->stream, reg >> 2, reg & 3);
    int s = e->stream;
    switch (e->type)
    {
    case GFX_FLOAT1: sb_printf(b, "  float4 v%d = float4(asfloat(s%d.Load(ad%d)), 0, 0, 1);\n", reg, s, reg); break;
    case GFX_FLOAT2: sb_printf(b, "  float4 v%d = float4(asfloat(s%d.Load2(ad%d)), 0, 1);\n", reg, s, reg); break;
    case GFX_FLOAT3: sb_printf(b, "  float4 v%d = float4(asfloat(s%d.Load3(ad%d)), 1);\n", reg, s, reg); break;
    case GFX_FLOAT4: sb_printf(b, "  float4 v%d = asfloat(s%d.Load4(ad%d));\n", reg, s, reg); break;
    case GFX_D3DCOLOR: sb_printf(b, "  float4 v%d = ld_color(s%d, ad%d);\n", reg, s, reg); break;
    case GFX_UBYTE4: sb_printf(b, "  float4 v%d = ld_ubyte4(s%d, ad%d);\n", reg, s, reg); break;
    case GFX_SHORT2: sb_printf(b, "  float4 v%d = ld_short2(s%d, ad%d);\n", reg, s, reg); break;
    case GFX_SHORT4: sb_printf(b, "  float4 v%d = ld_short4(s%d, ad%d);\n", reg, s, reg); break;
    default: sb_printf(b, "  float4 v%d = float4(0, 0, 0, 1);\n", reg); break;
    }
}

static int elem_components(uint8_t type)
{
    switch (type)
    {
    case GFX_FLOAT1: return 1;
    case GFX_FLOAT2:
    case GFX_SHORT2: return 2;
    case GFX_FLOAT3: return 3;
    default: return 4;
    }
}

/* an unlit vertex's baked colour, scaled and raised (d3d8_night.h baked_light: mat_e.x the scale, mat_e.y the least, where mat_e.w is
 * under 0) */
void gfx_hlsl_baked(Sb* b, const char* c)
{
    sb_printf(b, "  if (u.mat_e.w < 0.0) {\n    %s.rgb = saturate(%s.rgb * u.mat_e.x);\n"
                 "    %s.rgb = saturate(%s.rgb + max(u.mat_e.y - max(%s.r, max(%s.g, %s.b)), 0.0));\n  }\n", c, c, c, c, c, c, c);
}

static void emit_vs_signature(Sb* b, const GfxVsKey* k)
{
    if (!k->inst)
    {
        sb_printf(b, "VOut vs_main(uint vid : SV_VertexID) {\n  VOut o = (VOut)0;\n  int vi = int(vid) + u.vofs.x;\n");
        return;
    }
    /* drawn for many pieces at once (GfxVsKey.inst): this piece's transforms from the stream the back end put them in
     * (GfxInst, GFX_INST_BYTES each), a column at a time as the uniforms keep them (column_major), in place of u's */
    sb_printf(b, "VOut vs_main(uint vid : SV_VertexID, uint iid : SV_InstanceID) {\n  VOut o = (VOut)0;\n"
                 "  int vi = int(vid) + u.vofs.x;\n  uint ib = iid * %du;\n", GFX_INST_BYTES);
    static const char* const NAME[3] = { "iwvp", "iwv", "iwvit" };
    for (int m = 0; m < 3; ++m)
        sb_printf(b,
            "  float4x4 %s = transpose(float4x4(asfloat(s%d.Load4(ib + %d)), asfloat(s%d.Load4(ib + %d)), "
            "asfloat(s%d.Load4(ib + %d)), asfloat(s%d.Load4(ib + %d))));\n",
            NAME[m], k->inst - 1, m * 64, k->inst - 1, m * 64 + 16, k->inst - 1, m * 64 + 32, k->inst - 1, m * 64 + 48);
}

/* the transforms the vertex function reads: the uniforms', or this piece's when drawn for many (emit_vs_signature) */
static const char* vs_wvp(const GfxVsKey* k) { return k->inst ? "iwvp" : "u.wvp"; }
static const char* vs_wv(const GfxVsKey* k) { return k->inst ? "iwv" : "u.wv"; }
static const char* vs_wvit(const GfxVsKey* k) { return k->inst ? "iwvit" : "u.wvit"; }

/* drawn into the sun's maps (GfxVsKey.shadow 1, 2): depth alone, no colour. Not the water's mirror (GFX_VS_MIRROR), whose
 * position goes through the same matrix and whose colour is the draw's own */
static int depth_only(const GfxVsKey* k) { return k->shadow && k->shadow != GFX_VS_MIRROR; }
/* a window's panes (GfxFsKey.glass): over the lit pixel function's colour in the scene's own draw; rays: traced, Direct3D 12 */
static int glass_on(const GfxFsKey* k, const GfxVsKey* vk)
{
    return k->glass && k->st[6].tex && !k->prog && pixel_lit(vk) && !depth_only(vk) && !vk->motion && k->nmap && k->nmap < 4;
}
static int glass_rays(const GfxFsKey* k, const GfxVsKey* vk)
{
#ifdef VANACORE
    if (gfx_hlsl_d3d11)
        return 0;
#endif
    return glass_on(k, vk) && k->glass == 2 && !k->water;
}

/* drawn from the sun: whatever clip-space position the function makes (the camera's, from the
 * transforms or a vertex shader's constants) goes on through the camera's inverse into the sun's
 * view - one matrix, so any draw of the scene can be drawn again into the shadow map. The pixel
 * centers' fixup is undone first: it is the camera's viewport's, not the map's. */
void gfx_hlsl_vs_return(Sb* b, const GfxVsKey* k)
{
    /* the user clip planes (d3d8_clip.h), on the position before the pixel centres' fixup; not from the sun or in the mirror,
     * which leave the distances 0: nothing cut */
    if (k->clip && !k->shadow)
        sb_printf(b, "  float4 cq = o.pos + float4(-o.pos.w / u.vp.z, o.pos.w / u.vp.w, 0, 0);\n"
                     "  o.cd0 = mul(u.texm[6], cq);\n  o.cd1 = mul(u.texm[7], cq);\n");
    if (k->shadow)
        sb_printf(b, "  o.pos.x -= o.pos.w / u.vp.z;\n  o.pos.y += o.pos.w / u.vp.w;\n  o.pos = mul(sun_m, o.pos);\n");
    /* VanaCore's DLSS: the scene's draws moved by this frame's sub-pixel step (gfx_dlss_jitter, in vofs.yz;
     * 0 for every other draw) - not into the sun's map. A decal (D3DRS_ZBIAS, d3d8.c) is given the depth of a
     * point vofs.w nearer the camera: the projection's z is w less the near plane (FFXI's far plane is too far
     * to count), so the near plane is w - z, and depth (1 - near / w) moves near * vofs.w / w^2. */
    else
    {
        sb_printf(b, "  o.pos.xy += float2(asfloat(u.vofs.y), asfloat(u.vofs.z)) * o.pos.w;\n");
        sb_printf(b, "  if (u.vofs.w != 0 && o.pos.w > 0.0) o.pos.z -= asfloat(u.vofs.w) * (o.pos.w - o.pos.z) / o.pos.w;\n");
    }
    sb_printf(b, "  return o;\n}\n");
}

/* clip-space position fixup: D3D8's pixel centers onto D3D12's */
static void emit_fixup(Sb* b)
{
    sb_printf(b, "  o.pos.x += o.pos.w / u.vp.z;\n  o.pos.y -= o.pos.w / u.vp.w;\n");
}

/* a D3DMATERIALCOLORSOURCE: the vertex color when the vertex has it, else the material's */
static const char* mcs(const GfxVsKey* k, int src, const char* mat)
{
    return src == 1 && k->el[GFX_R_DIFFUSE].used ? "v5" : src == 2 && k->el[GFX_R_SPECULAR].used ? "v6" : mat;
}

static void emit_fog_factor(Sb* b, const char* dst, int mode, const char* dist)
{
    switch (mode)
    {
    case 1: sb_printf(b, "  %s = saturate(exp(-u.params2.x * %s));\n", dst, dist); break;
    case 2: sb_printf(b, "  %s = saturate(exp(-(u.params2.x * %s) * (u.params2.x * %s)));\n", dst, dist, dist); break;
    case 3: sb_printf(b, "  %s = saturate((u.params.w - %s) / (u.params.w - u.params.z));\n", dst, dist); break;
    default: sb_printf(b, "  %s = 1.0;\n", dst); break;
    }
}

/* D3D's lighting from N and pe (view space) and the material colors cd, ca, cs, ce in scope, into
 * lit_d and lit_s. which: 0 every light; 1 the directional ones, with the rest's from the vertex function (vin.pa, ps:
 * everything but the directional lights, lit and clamped per vertex as D3D clamps it - so the game's torches light as the
 * game drew them: unclamped and spread across a triangle, a vertex by a torch lit far past white lit the whole face, and
 * stepped as the game swapped the torches it gives each draw while the camera moved; from XI on Anything,
 * rubymatrix/xi-on-anything 98ebf00); 2 the rest alone, leaving amb, dif and spc for it to pass on */
static void emit_lighting(Sb* b, const GfxVsKey* k, int pixel, int which)
{
    if (which == 2)
        sb_printf(b, "  float3 amb = float3(0, 0, 0), dif = float3(0, 0, 0), spc = float3(0, 0, 0);\n");
    else if (which == 1)
        sb_printf(b, "  float3 amb = float3(0, 0, 0), dif = float3(0, 0, 0), spc = float3(0, 0, 0);\n");
    else
        sb_printf(b, "  float3 amb = u.ambient.rgb, dif = float3(0, 0, 0), spc = float3(0, 0, 0);\n");
    if (k->specular)
        sb_printf(b, "  float3 V = %s;\n", k->localviewer ? "normalize(-pe)" : "float3(0, 0, -1)");
    for (int i = 0; i < k->nlights; ++i)
    {
        int t = k->light_type[i];
        if ((which == 1 && t != 3) || (which == 2 && t == 3))
            continue;
        sb_printf(b, "  {\n    Light L = u.light[%d];\n", i);
        if (t == 3)
            sb_printf(b, "    float3 l = L.dir.xyz;\n    float a = 1.0;\n");
        else
        {
            sb_printf(b,
                "    float3 lv = L.pos.xyz - pe;\n    float d = length(lv);\n    float3 l = lv / max(d, 1e-20);\n"
                "    float a = d > L.pos.w ? 0.0 : 1.0 / max(L.att.x + L.att.y * d + L.att.z * d * d, 1e-20);\n");
            /* per pixel, D3D's hard edge at the range is a ring, and its attenuation near the light (far
             * over 1, where no vertex ever was) a white spot - both flash as the game's lights flicker
             * and move: the last quarter of the range fades, and the light is at most its colour */
            if (pixel)
                sb_printf(b, "    a = min(a, 1.0) * saturate((L.pos.w - d) / max(0.25 * L.pos.w, 1e-6));\n");
            if (t == 2)
                sb_printf(b,
                    "    float rho = dot(-l, L.dir.xyz);\n"
                    "    a *= rho > L.spot.x ? 1.0 : rho <= L.spot.y ? 0.0 : pow(saturate((rho - L.spot.y) / (L.spot.x - L.spot.y)), L.dir.w);\n");
        }
        sb_printf(b, "    amb += L.ambient.rgb * a;\n    float ndl = max(dot(N, l), 0.0);\n    dif += L.diffuse.rgb * (ndl * a);\n");
        if (k->specular)
            sb_printf(b, "    if (ndl > 0.0) spc += L.specular.rgb * (pow(max(dot(N, normalize(V + l)), 0.0), u.params.x) * a);\n");
        sb_printf(b, "  }\n");
    }
    if (which == 1)
        sb_printf(b,
            "  float4 lit_d = saturate(float4(vin.pa.rgb + ca.rgb * amb + cd.rgb * dif, cd.a));\n"
            "  float4 lit_s = saturate(float4(vin.ps.rgb + cs.rgb * spc, cs.a));\n");
    else if (which == 0)
        sb_printf(b,
            "  float4 lit_d = saturate(float4(ce.rgb + ca.rgb * amb + cd.rgb * dif, cd.a));\n"
            "  float4 lit_s = saturate(float4(cs.rgb * spc, cs.a));\n");
}

/* The position's z and w worked out again from its view-space z (pe) and the projection's own numbers (d3d8_build.h view_depth;
 * none there: left as wvp made them). A character's vertices are in the world already, hundreds of yalms from its middle, so wvp
 * takes numbers in the hundreds from one another for each of z and w, and each rounds its own way. The depth is 1 - near / w, near
 * a tenth of a yalm: what z and w differed by came out as up to 1 to 2 cm at 10 yalms in a zone's far parts, another amount at each
 * vertex and each frame, and the cloth under a collar flickered through it a triangle at a time (issue 102). From the one number the
 * two round alike, a fraction of a millimetre. Not from the sun or in the water's mirror, which put the camera's position through a
 * matrix of their own (and the sun's draws have no normal matrix: gfx_d3d12.c sun_u_copy) */
static void emit_view_depth(Sb* b, const GfxVsKey* k)
{
    if (k->shadow)
        return;
    const char* m = vs_wvit(k);
    sb_printf(b, "  if (%s._m23 != 0.0) o.pos.zw = pe.z * float2(%s._m03, %s._m23) + float2(%s._m13, %s._m33);\n", m, m, m, m, m);
}

static void emit_ff_vs(Sb* b, const GfxVsKey* k, int water, int pool, int lens)
{
    emit_vs_signature(b, k);
    for (int r = 0; r < GFX_NREGS; ++r) /* unused registers are constants the compiler drops */
        gfx_hlsl_fetch(b, k, r);
    if (k->rhw)
    {
        sb_printf(b,
            "  float w = v0.w != 0.0 ? 1.0 / v0.w : 1.0;\n"
            "  float2 ndc = float2((v0.x - u.vp.x) / u.vp.z * 2.0 - 1.0, 1.0 - (v0.y - u.vp.y) / u.vp.w * 2.0);\n"
            "  o.pos = float4(ndc * w, v0.z * w, w);\n"
            "  float3 pe = float3(0, 0, w);\n"
            "  o.ez = w;\n");
        if (lens) /* the cell of the lens the vertex's quad covers is in its colour (d3d8_rain.h rain_lens_grid) */
            sb_printf(b, "  o.lens = rain_lens_cells(floor(v5.rg * 255.0 + 0.5));\n");
    }
    else
    {
        sb_printf(b,
            "  float4 P = float4(v0.xyz, 1.0);\n"
            "  o.pos = mul(%s, P);\n"
            "  float3 pe = mul(%s, P).xyz;\n"
            "  o.ez = pe.z;\n",
            vs_wvp(k), vs_wv(k));
        emit_view_depth(b, k);
        /* VanaCore's motion pass (gfx_d3d12.c mo_draw): where the vertex was the frame before, through that frame's transform
         * (in the Sun buffer, which only the sun's maps read otherwise): from this frame's position (GFX_MO_SAME), or the
         * frame before's, float3 each in a stream of its own */
        if (k->motion && !(k->motion & GFX_MO_MASK))
        {
            const int src = k->motion & GFX_MO_SRC;
            sb_printf(b, "  o.mc = o.pos;\n");
            if (src >= 1 && src <= GFX_NSTREAMS)
                sb_printf(b, "  o.mp = mul(sun_m, float4(asfloat(s%d.Load3(vi * 12)), 1.0));\n", src - 1);
            else
                sb_printf(b, "  o.mp = mul(sun_m, P);\n");
        }
        /* the water's world position: through the draw's world matrix, which rides in texture matrix 3 (d3d8_water.h water_shade;
         * no stage of the water's uses it), so a turned or scaled model's water takes the waves' coordinates from the world as a
         * tile does; and where it stands in view space */
        if (water)
            sb_printf(b, "  o.wp = mul(u.texm[3], P).xyz; o.wpe = pe;\n");
        if (pool)
            sb_printf(b, "  o.pp = pe;\n");
    }
    if (!(k->rhw && k->centered))
        emit_fixup(b);
    int need_normal = k->lighting || 0;
    for (int i = 0; i < k->ntex; ++i)
        need_normal |= (k->tci[i] >> 4) == 1 || (k->tci[i] >> 4) == 3;
    if (need_normal && !k->rhw)
    {
        sb_printf(b, "  float3 N = mul(%s, float4(v3.xyz, 0.0)).xyz;\n", vs_wvit(k));
        if (k->normalize)
            sb_printf(b, "  N = normalize(N);\n");
    }
    else
        sb_printf(b, "  float3 N = float3(0, 0, 1);\n");

    const char* dif_in = k->el[GFX_R_DIFFUSE].used ? "v5" : "float4(1, 1, 1, 1)";
    const char* spe_in = k->el[GFX_R_SPECULAR].used ? "v6" : "float4(0, 0, 0, 0)";
    if (k->lighting && !k->rhw)
    {
        sb_printf(b, "  float4 cd = %s, ca = %s, cs = %s, ce = %s;\n", mcs(k, k->src_diffuse, "u.mat_d"),
            mcs(k, k->src_ambient, "u.mat_a"), mcs(k, k->src_specular, "u.mat_s"), mcs(k, k->src_emissive, "u.mat_e"));
        if (pixel_lit(k)) /* the length of N too: without NORMALIZENORMALS a scaled one lights more */
        {
            sb_printf(b, "  o.n = N;\n  o.pe = float4(pe, length(N));\n  o.md = cd; o.ma = ca; o.ms = cs; o.me = ce;\n"
                         "  o.d = cd;\n  o.s = cs;\n");
            if (point_per_vertex(k))
            {
                sb_printf(b, "  {\n");
                emit_lighting(b, k, 0, 2);
                sb_printf(b, "  o.pa = float4(saturate(ce.rgb + ca.rgb * (u.ambient.rgb + amb) + cd.rgb * dif), 0);\n"
                             "  o.pd = float4(0, 0, 0, 0); o.ps = float4(saturate(cs.rgb * spc), 0);\n  }\n");
            }
        }
        else
        {
            emit_lighting(b, k, 0, 0);
            sb_printf(b, "  o.d = lit_d;\n  o.s = lit_s;\n");
        }
    }
    else
    {
        sb_printf(b, "  o.d = %s;\n  o.s = %s;\n", dif_in, spe_in);
        if (!k->rhw)
            gfx_hlsl_baked(b, "o.d");
    }

    if (k->fog_vertex && !k->rhw)
    {
        sb_printf(b, "  float fd = %s;\n", k->range_fog ? "length(pe)" : "abs(pe.z)");
        emit_fog_factor(b, "o.fog", k->fog_vertex, "fd");
    }
    else
        sb_printf(b, "  o.fog = %s.a;\n", k->el[GFX_R_SPECULAR].used ? "v6" : "float4(1, 1, 1, 1)");

    for (int i = 0; i < k->ntex; ++i)
    {
        int idx = k->tci[i] & 7, gen = k->tci[i] >> 4, count = k->ttf[i] & 7;
        if (k->rhw)
            gen = 0;
        switch (gen)
        {
        case 1: sb_printf(b, "  float4 c%d = float4(N, 1.0);\n", i); break;
        case 2: sb_printf(b, "  float4 c%d = float4(pe, 1.0);\n", i); break;
        /* VanaCore's own (no D3D mode): the vertex's position as the mesh has it - a pack's world-laid paving (d3d8_kerb.h uvw_*),
         * its texture matrix the piece's world matrix and the map, nothing of the camera's in it */
        case 8: sb_printf(b, "  float4 c%d = float4(v0.xyz, 1.0);\n", i); break;
        case 3: sb_printf(b, "  float4 c%d = float4(reflect(%s, N), 1.0);\n", i, k->localviewer ? "normalize(pe)" : "float3(0, 0, 1)"); break;
        default:
        {
            int reg = GFX_R_TEXCOORD0 + idx;
            if (!k->el[reg].used)
                sb_printf(b, "  float4 c%d = float4(0, 0, 0, 1);\n", i);
            else if (count)
            {
                /* D3D fills the component after the last one given with 1, which is how a 2D
                 * texture matrix carries its translation in the third row */
                int n = elem_components(k->el[reg].type);
                char y[16] = "1.0", z[16] = "1.0", w[16] = "1.0";
                if (n > 1)
                    snprintf(y, sizeof y, "v%d.y", reg);
                if (n > 2)
                    snprintf(z, sizeof z, "v%d.z", reg);
                if (n > 3)
                    snprintf(w, sizeof w, "v%d.w", reg);
                sb_printf(b, "  float4 c%d = float4(v%d.x, %s, %s, %s);\n", i, reg, y, z, w);
            }
            else
                sb_printf(b, "  float4 c%d = v%d;\n", i, reg);
            break;
        }
        }
        if (count && !k->rhw)
            sb_printf(b, "  c%d = mul(u.texm[%d], c%d);\n", i, i, i);
        sb_printf(b, "  o.t%d = c%d;\n", i, i);
    }
    gfx_hlsl_vs_return(b, k);
}

/* --- pixel: the texture stage cascade --------------------------------------------------------------- */
static void arg_expr(char* out, size_t n, int a)
{
    const char* base;
    switch (a & 0xF)
    {
    case 0: base = "vin.d"; break;
    case 1: base = "cur"; break;
    case 2: base = "tex"; break;
    case 3: base = "u.tfactor"; break;
    case 4: base = "vin.s"; break;
    case 5: base = "tmp"; break;
    default: base = "cur"; break;
    }
    char v[64];
    if (a & 0x20)
        snprintf(v, sizeof v, "%s.aaaa", base);
    else
        snprintf(v, sizeof v, "%s", base);
    if (a & 0x10)
        snprintf(out, n, "(1.0 - %s)", v);
    else
        snprintf(out, n, "%s", v);
}

/* D3DTEXTUREOP on float4 arguments; the caller keeps .rgb or .a */
static void op_expr(char* out, size_t n, int op, const char* a1, const char* a2, const char* a0)
{
    switch (op)
    {
    case 2: snprintf(out, n, "%s", a1); break;
    case 3: snprintf(out, n, "%s", a2); break;
    case 4: snprintf(out, n, "(%s * %s)", a1, a2); break;
    case 5: snprintf(out, n, "(%s * %s * 2.0)", a1, a2); break;
    case 6: snprintf(out, n, "(%s * %s * 4.0)", a1, a2); break;
    case 7: snprintf(out, n, "(%s + %s)", a1, a2); break;
    case 8: snprintf(out, n, "(%s + %s - 0.5)", a1, a2); break;
    case 9: snprintf(out, n, "((%s + %s - 0.5) * 2.0)", a1, a2); break;
    case 10: snprintf(out, n, "(%s - %s)", a1, a2); break;
    case 11: snprintf(out, n, "(%s + %s - %s * %s)", a1, a2, a1, a2); break;
    case 12: snprintf(out, n, "lerp(%s, %s, vin.d.a)", a2, a1); break;
    case 13: snprintf(out, n, "lerp(%s, %s, tex.a)", a2, a1); break;
    case 14: snprintf(out, n, "lerp(%s, %s, u.tfactor.a)", a2, a1); break;
    case 15: snprintf(out, n, "(%s + %s * (1.0 - tex.a))", a1, a2); break;
    case 16: snprintf(out, n, "lerp(%s, %s, cur.a)", a2, a1); break;
    case 17: snprintf(out, n, "%s", a1); break; /* PREMODULATE: the next stage's texture is not known here */
    case 18: snprintf(out, n, "(%s + %s.a * %s)", a1, a1, a2); break;
    case 19: snprintf(out, n, "(%s * %s + %s.a)", a1, a2, a1); break;
    case 20: snprintf(out, n, "((1.0 - %s.a) * %s + %s)", a1, a2, a1); break;
    case 21: snprintf(out, n, "((1.0 - %s) * %s + %s.a)", a1, a2, a1); break;
    case 24: snprintf(out, n, "(float4)(saturate(dot((%s.rgb - 0.5) * 2.0, (%s.rgb - 0.5) * 2.0)))", a1, a2); break;
    case 25: snprintf(out, n, "(%s + %s * %s)", a0, a1, a2); break;
    case 26: snprintf(out, n, "(%s * %s + (1.0 - %s) * %s)", a0, a1, a0, a2); break;
    default: snprintf(out, n, "%s", a1); break; /* the bump ops: the environment map is not emulated */
    }
}

/* whether op uses the argument arg (0 Arg1, 1 Arg2, 2 Arg0): as op_expr does */
static int op_reads_arg(int op, int arg)
{
    switch (op)
    {
    case 3: return arg == 1;
    case 25:
    case 26: return 1;
    case 4: case 5: case 6: case 7: case 8: case 9: case 10: case 11: case 12: case 13: case 14: case 15: case 16:
    case 18: case 19: case 20: case 21: case 24: return arg <= 1;
    default: return arg == 0;
    }
}

/* whether a stage's operations read its texture (TEXTURE as an argument they use, or a blend by its alpha) */
static int stage_reads_texture(const GfxStage* s)
{
    const uint8_t col[3] = { s->ca1, s->ca2, s->ca0 }, alp[3] = { s->aa1, s->aa2, s->aa0 };
    if (s->cop == 13 || s->cop == 15 || s->aop == 13 || s->aop == 15) /* blends by the texture's alpha */
        return 1;
    for (int i = 0; i < 3; ++i)
        if ((op_reads_arg(s->cop, i) && (col[i] & 0xF) == 2) || (s->aop > 1 && op_reads_arg(s->aop, i) && (alp[i] & 0xF) == 2))
            return 1;
    return 0;
}

/* texture slot i sampled at coord: the slot's heap indices are root constants */
void gfx_hlsl_sample(Sb* b, const char* dst, int i, int cube, const char* coord);
/* GfxFsKey.uvrect of the pixel function being written: stage 0's, the normal map's and the height map's samples go through
 * uvr_w (the rectangle's wrap) with the coordinates' own gradients (g_uvr_d1, g_uvr_d2: unwrapped, so the mips stay right
 * across the wrap). Per thread, as gfx_hlsl_shaders.c's g_prev: gfx_hlsl_generate runs on the pipeline jobs' pool threads at
 * once, and one thread's rectangle showing in another's pixel function wrote uvr_w and g_uvr_d1 where it never declared them */
#ifdef _MSC_VER
static __declspec(thread) int g_hlsl_uvrect;
#else
static _Thread_local int g_hlsl_uvrect;
#endif
void gfx_hlsl_sample(Sb* b, const char* dst, int i, int cube, const char* coord)
{
    if (g_hlsl_uvrect && !cube && (i == 0 || i == 6 || i == 7))
    {
#ifdef VANACORE
        if (gfx_hlsl_d3d11)
        {
            sb_printf(b, "  %s = tx2_%d.SampleGrad(smp_%d, uvr_w(%s), g_uvr_d1, g_uvr_d2);\n", dst, i, i, coord);
            return;
        }
#endif
        char c = "xyzw"[i & 3];
        sb_printf(b, "  %s = tx2[ti[%d].%c].SampleGrad(smp[si[%d].%c], uvr_w(%s), g_uvr_d1, g_uvr_d2);\n", dst, i >> 2, c, i >> 2, c, coord);
        return;
    }
#ifdef VANACORE
    if (gfx_hlsl_d3d11)
    {
        sb_printf(b, "  %s = %s_%d.Sample(smp_%d, %s);\n", dst, cube ? "txc" : "tx2", i, i, coord);
        return;
    }
#endif
    char c = "xyzw"[i & 3];
    sb_printf(b, "  %s = %s[ti[%d].%c].Sample(smp[si[%d].%c], %s);\n", dst, cube ? "txc" : "tx2", i >> 2, c, i >> 2, c, coord);
}

/* stage 6's height (a DXT5's alpha, 1 the top) at coord, with the gradients the coordinates had before the parallax moved them
 * (a sample in a loop has none of its own) */
static void hgt_expr(char* out, size_t n, const char* coord)
{
#ifdef VANACORE
    if (gfx_hlsl_d3d11)
    {
        snprintf(out, n, g_hlsl_uvrect ? "tx2_6.SampleGrad(smp_6, uvr_w(%s), du1, du2).a" : "tx2_6.SampleGrad(smp_6, %s, du1, du2).a", coord);
        return;
    }
#endif
    snprintf(out, n, g_hlsl_uvrect ? "tx2[ti[1].z].SampleGrad(smp[si[1].z], uvr_w(%s), du1, du2).a" : "tx2[ti[1].z].SampleGrad(smp[si[1].z], %s, du1, du2).a", coord);
}

/* VanaCore's parallax (GfxFsKey.pom): stage 0's coordinates walked into stage 6's height map along the view ray, the stones'
 * tops at the surface and the joints carved below it (u.fogcolor.w of the texture's width deep), so what stands nearer
 * hides what is behind it; the coordinates the draw then reads (vin.t0) are where the ray met the stone. With pom_shadow, a
 * few steps from there toward the sun (sun: u.tfactor for the game's own shaders, the directional light for the lit pixel
 * function) find whether a nearer stone shades it (nm_shadow).
 * Tg and Bg are the coordinates' gradients over the face's plane (emit_normal_map's dp1, dp2, du1, du2); nm_dip how deep it
 * ended (0 the stones' tops, 1 the joints' bottom) */
static void emit_pom(Sb* b, const char* sun)
{
    char h0[160], h1[160], h2[160], h3[160];
    hgt_expr(h0, sizeof h0, "pc");
    hgt_expr(h1, sizeof h1, "pc");
    hgt_expr(h2, sizeof h2, "pp");
    hgt_expr(h3, sizeof h3, "ph + lO * (dh * f)");
    /* ... by the face's own plane (Nf, from the position's gradients), not the game's normal: that is smoothed round a wall's
     * corner, up to 45 degrees off either face near it, and the walk taken along it slid the bricks into a jumbled column down
     * every corner (Ru'Lude, 2026-12-09). The normal map still bends the smooth one */
    sb_printf(b, "    {\n"
                 "      float3 V = normalize(-pe);\n"
                 "      float3 Nf = cross(dp1, dp2);\n"
                 "      Nf = dot(Nf, Nf) > 1e-36 ? normalize(Nf) : Ng;\n"
                 "      if (dot(Nf, V) < 0.0) Nf = -Nf;\n"
                 "      float3 q2 = cross(dp2, Nf), q1 = cross(Nf, dp1);\n"
                 "      float qd = dot(dp1, q2);\n"
                 "      qd = abs(qd) > 1e-24 ? qd : 1e-24;\n"
                 "      float3 Tg = (q2 * du1.x + q1 * du2.x) / qd, Bg = (q2 * du1.y + q1 * du2.y) / qd;\n"
                 "      float vn = dot(V, Nf);\n"
                 "      if (vn > 0.03) {\n"
                 /* ... less of it the shallower the view (all of it from about 19 degrees off the surface up, none edge on): at
                  * a grazing angle the walk covers many stones a pixel, and the fan cobbles came out a jumble that
                  * flickered as the camera moved (Lower Jeuno, 2026-12-31) */
                 "        float Dw = u.fogcolor.w / max(length(Tg), 1e-12) * smoothstep(0.03, 0.33, vn);\n"
                 "        float2 dO = -float2(dot(Tg, V), dot(Bg, V)) / max(vn, 0.2) * Dw;\n"
                 "        float ns = lerp(28.0, 8.0, vn);\n"
                 "        float st = 1.0 / ns;\n"
                 "        float2 duv = dO * st;\n"
                 "        float2 pc = uv;\n"
                 "        float ld = 0.0, hd = 1.0 - %s;\n"
                 "        [loop] for (int pi = 0; pi < 32 && ld < hd; ++pi) { pc += duv; ld += st; hd = 1.0 - %s; }\n"
                 "        float2 pp = pc - duv;\n"
                 "        float aft = hd - ld, bef = (1.0 - %s) - (ld - st);\n"
                 "        float w = saturate(aft / min(aft - bef, -1e-5));\n"
                 "        float2 ph = lerp(pc, pp, w);\n"
                 "        float dh = lerp(ld, ld - st, w);\n",
        h0, h1, h2);
    if (sun)
        sb_printf(b, "        float3 Ls = normalize(%s);\n"
                     "        float ln = dot(Ls, Nf);\n"
                     "        if (ln > 0.02 && dh > 0.002) {\n"
                     "          float2 lO = float2(dot(Tg, Ls), dot(Bg, Ls)) / max(ln, 0.15) * Dw;\n"
                     "          float occ = 0.0;\n"
                     "          [loop] for (int sj = 1; sj <= 10; ++sj) {\n"
                     "            float f = sj / 10.0;\n"
                     "            occ = max(occ, ((dh * (1.0 - f)) - (1.0 - %s)) * (1.0 - 0.5 * f));\n"
                     "          }\n"
                     "          nm_shadow = 1.0 - 0.55 * saturate(occ * 12.0);\n"
                     "        }\n",
            sun, h3);
    sb_printf(b, "        nm_dip = saturate(dh);\n"
                 "        uv = ph;\n"
                 "        vin.t0.xy = ph;\n"
                 "      }\n"
                 "    }\n");
}

/* VanaCore's normal maps: the surface normal N (view space, at pe) bent by the BC5 map in stage 7, read at stage 0's
 * coordinates. The game has no tangents, so the frame comes from how the position and the coordinates change from
 * pixel to pixel (Schueler's cotangent frame): it follows any mesh, and costs a few operations a pixel. Coordinates run
 * down the image (D3D's V), so a map with Y up (OpenGL's, chaiNNer's) is turned over here; nmap 3 reads a Y-down map as is.
 * With the parallax (pom), the coordinates move first (emit_pom) and the map is read where they end */
static void emit_normal_map(Sb* b, int nmap, int pom, const char* sun)
{
    sb_printf(b, "%s  {\n    float4 nmv;\n"
                 "    float2 uv = vin.t0.xy;\n"
                 "    float3 dp1 = ddx(pe), dp2 = ddy(pe);\n"
                 "    float2 du1 = %s, du2 = %s;\n"
                 "    float nl = length(N);\n"
                 "    float3 Ng = N / max(nl, 1e-6);\n"
                 "    float3 dp2p = cross(dp2, Ng), dp1p = cross(Ng, dp1);\n"
                 "    float det = dot(dp1, dp2p);\n"
                 "    float3 T = (dp2p * du1.x + dp1p * du2.x) * (det < 0.0 ? -1.0 : 1.0);\n"
                 "    float3 B = (dp2p * du1.y + dp1p * du2.y) * (det < 0.0 ? -1.0 : 1.0);\n"
                 "    float im = rsqrt(max(max(dot(T, T), dot(B, B)), 1e-20));\n",
              pom ? "  float nm_dip = 0.0;\n" : "", g_hlsl_uvrect ? "g_uvr_d1" : "ddx(uv)", g_hlsl_uvrect ? "g_uvr_d2" : "ddy(uv)");
    if (pom)
    {
        emit_pom(b, sun);
#ifdef VANACORE
        if (gfx_hlsl_d3d11)
            sb_printf(b, g_hlsl_uvrect ? "    nmv = tx2_7.SampleGrad(smp_7, uvr_w(uv), du1, du2);\n" : "    nmv = tx2_7.SampleGrad(smp_7, uv, du1, du2);\n");
        else
#endif
            sb_printf(b, g_hlsl_uvrect ? "    nmv = tx2[ti[1].w].SampleGrad(smp[si[1].w], uvr_w(uv), du1, du2);\n" : "    nmv = tx2[ti[1].w].SampleGrad(smp[si[1].w], uv, du1, du2);\n");
    }
    else
        gfx_hlsl_sample(b, "nmv", 7, 0, "uv");
    sb_printf(b, "    float2 xy = (nmv.rg * 2.0 - 1.0) * u.params2.y;\n"
                 "    float z = sqrt(saturate(1.0 - dot(xy, xy)));\n"
                 "    N = normalize(T * (im * xy.x) + B * (im * %sxy.y) + Ng * z) * nl;\n  }\n",
        nmap == 3 || nmap == 5 ? "" : "-");
}

/* the detail pass with the parallax (pom_refl): its bent normal shorter the deeper in the stones, 1 at their tops to a half at the
 * joints' bottom, for the reflections (gfx_pom.h GFX_FX_POM_REFL_HLSL; normal_det takes it back to a unit) */
#define POM_DIP(pom, nmap) ((pom) && (nmap) >= 4 ? " * (1.0 - 0.5 * nm_dip)" : "")

/* The game's own pixel shaders (the zone's walls and ground: baked colour, no lighting of its own for VanaCore to bend).
 * Where each pixel stands in view space is worked out from the vertex shader's clip-space position (VOut.cp) and the
 * projection's scales (u.params2.zw, d3d8.c); the surface it is on from how that changes pixel to pixel; and the map bends it
 * as emit_normal_map does. The shader's colour is then lit again by the sun (u.tfactor.xyz, toward it): scaled by how much more
 * (or less) the bent normal faces it than the flat one, so a flat map changes nothing and the game's own look stays. With the
 * parallax's shadow, darker where a nearer stone stands between it and the sun. The view's z has the projection's hand
 * (u.tfactor.w; FFXI's -1): as w alone every normal was mirrored, and a floor tilted by twice the camera's pitch lost its
 * reflections (fx_ssr's floor tests) and its shadows (fx_ao), with the game's Bump Mapping on, 2026-11-30 */
static void emit_normal_relight(Sb* b, int nmap, int pom, int shadow)
{
    sb_printf(b, "  float nm_gain = 1.0;\n  float nm_shadow = 1.0;\n  float3 nm_view = float3(0.5, 0.5, 1.0);\n  float3 nm_N = float3(0.0, 0.0, 0.0);\n"
                 "  if (u.params2.z > 0.0) {\n"
                 "    float3 pe = float3(vin.cp.xy * u.params2.zw, vin.cp.w * u.tfactor.w);\n"
                 "    float3 N = normalize(cross(ddx(pe), ddy(pe)));\n"
                 "    if (dot(N, pe) > 0.0) N = -N;\n"
                 "    float3 Ng0 = N;\n");
    emit_normal_map(b, nmap, pom, shadow ? "u.tfactor.xyz" : NULL);
    sb_printf(b, "    float3 L = normalize(u.tfactor.xyz);\n"
                 "    nm_gain = clamp(1.0 + 0.8 * (dot(N, L) - dot(Ng0, L)), 0.3, 1.8) * nm_shadow;\n"
                 "    nm_view = N * 0.5 + 0.5;\n"
                 "    nm_N = N%s;\n"
                 "  }\n", POM_DIP(pom, nmap));
}

/* The pixel function's start. Drawn into the sun's shadow map (an alpha-tested caster), it writes
 * no color: only its alpha test. Lit per pixel, the colors the vertex function would have given
 * are lit here. */
static void emit_fs_signature(Sb* b, const GfxFsKey* k, const GfxVsKey* vk)
{
    int pix = pixel_lit(vk);
    const int us = k->uvrect & 0x7f, force = (k->uvrect & 0x80) != 0;
    g_hlsl_uvrect = us && !k->prog && vk->ntex >= us + 2;
    if (g_hlsl_uvrect) /* the rectangle's wrap (GfxFsKey.uvrect): inside it, the world's coordinates; outside, the game's as they are */
        sb_printf(b, "static float g_uvr_in = 0.0;\nstatic float4 g_uvr_r = float4(0.0, 0.0, 1.0, 1.0);\n"
                     "static float2 g_uvr_d1 = float2(0.0, 0.0), g_uvr_d2 = float2(0.0, 0.0);\n"
                     "float2 uvr_w(float2 c) { return g_uvr_in > 0.5 ? g_uvr_r.xy + frac((c - g_uvr_r.xy) / g_uvr_r.zw) * g_uvr_r.zw : c; }\n"
                     /* a "fixedwalls" wall's tone from place to place (g_uvr_tint, over the finished colour in emit_ff_fs): one
                      * texture at one size on every wall of a town read as wallpaper; three sizes of soft noise over the
                      * wall (about 26, 6 and 2 yalms for an 8-yalm texture), from cool and dark to warm and light */
                     "static float3 g_uvr_tint = float3(1.0, 1.0, 1.0);\n"
                     "float uvr_h(float2 p) { return frac(sin(dot(p, float2(127.1, 311.7))) * 43758.5453); }\n"
                     "float uvr_n(float2 p) { float2 i = floor(p), f = frac(p); f = f * f * (3.0 - 2.0 * f);\n"
                     "  return lerp(lerp(uvr_h(i), uvr_h(i + float2(1.0, 0.0)), f.x), lerp(uvr_h(i + float2(0.0, 1.0)), uvr_h(i + float2(1.0, 1.0)), f.x), f.y); }\n"
                     "float3 uvr_macro(float2 p) { float n = uvr_n(p * 0.31) * 0.55 + uvr_n(p * 1.3 + 7.3) * 0.3 + uvr_n(p * 4.7 + 3.1) * 0.15;\n"
                     "  return lerp(float3(0.82, 0.85, 0.90), float3(1.15, 1.10, 1.03), n); }\n");
    /* VanaCore's water takes its triangle's number too, for the triangles debug view (emit_fs_tail) */
    const int wtri = k->water && !k->prog && !vk->prog && !vk->rhw && !depth_only(vk);
    sb_printf(b, depth_only(vk) ? "void fs_main(VOut %s) {\n" : "float4 fs_main(VOut %s%s) : SV_Target {\n", pix ? "vin0" : "vin",
        wtri ? ", uint wprim : SV_PrimitiveID" : "");
    if (g_hlsl_uvrect)
    {
        /* in the rectangle by the game's own coordinates (a margin for a triangle's edge lying on the rectangle's), then
         * continuous world coordinates in its texels, wrapped at each sample; their gradients taken before any branch */
        const char* v = pix ? "vin0" : "vin";
        /* ... and a floor: the world's coordinates (x and z) spread both ways across it, one way only down a wall, where laid by
         * them the texture ran straight down in streaks (Garlaige's walls, cut from the same corner of the atlas). A wall's is 0
         * exactly; a floor's falls as it's seen more edge-on, and at 0.35 pixels of the floor near the cut flipped between the
         * world's tiles and the game's as the camera turned - the floor at the player's feet moved */
        /* ... but that was the angle between the two gradients alone, whatever their lengths: a wall a hair off plumb seen square
         * on (one gradient along it, the other a sliver across) passed as a floor and was laid in streaks, a plumb one's rounding
         * noise flickered over 0.03 (static), and a steep chamfer passed too. Now the surface's own normal, from the world's x,
         * height (the next slot's z, d3d8_kerb.h uvw_begin) and z: a floor within about 47 degrees of level, Lower Jeuno's ramps
         * (40) kept, Ru'Lude's frieze chamfers (55 and more) left to the game (2026-12-09) */
        sb_printf(b, "  g_uvr_r = float4(%s.t%d.zw, %s.t%d.xy);\n"
                     "  float uvr_flat = 0.0; float3 uvr_fn = float3(0.0, 1.0, 0.0);\n"
                     "  { float2 a = ddx(%s.t%d.xy), c = ddy(%s.t%d.xy);\n"
                     "    float3 fn = cross(float3(a.x, ddx(%s.t%d.z), a.y), float3(c.x, ddy(%s.t%d.z), c.y));\n"
                     "    uvr_flat = abs(fn.y) / (length(fn) + 1e-20); uvr_fn = fn;\n"
                     "    float2 g = frac(%s.t0.xy) + 1e-4; float m = 4e-3;\n"
                     /* (a "keepfine" texture, the next slot's w 1.25: a piece the game lays finer than the map by half
                      * again or more keeps the game's coordinates. Upper Jeuno's round doorsteps are the street's slab
                      * stone at half its size; laid by the street's map their tops ran on as the street's own slabs, the
                      * step a crack across them (2027-01-01). Coarser pieces still take the map: the same stone at 16 and
                      * 31 yalms a repeat is what it is for) */
                     "    float2 ka = ddx(%s.t0.xy), kc = ddy(%s.t0.xy), wa = a * g_uvr_r.zw, wc = c * g_uvr_r.zw;\n"
                     "    bool fine = %sabs(%s.t%d.w - 1.25) < 0.1 && dot(ka, ka) + dot(kc, kc) > 2.25 * (dot(wa, wa) + dot(wc, wc));\n"
                     /* (a "fixedwalls" texture, the next slot's w 2 and over: a floor within about 41 degrees of level, a
                      * stair's sloping side with its landing; steeper, a wall's shoulder or coping, laid as a wall below.
                      * At 26 degrees the stairs' sides were walls, their rows by the height twice as long down the slope:
                      * one blurred block a flight) */
                     "    g_uvr_in = !fine && uvr_flat > (%s.t%d.w > 1.5 ? 0.75 : 0.68) &&\n"
                     "      (%s(all(g >= g_uvr_r.xy - m) && all(g <= g_uvr_r.xy + g_uvr_r.zw + m))) ? 1.0 : 0.0; }\n",
            v, us, v, us + 1, v, us, v, us, v, us + 1, v, us + 1, v, v, v, force ? "false && " : "", v, us + 1, v, us + 1,
            force ? "true || " : "");
        /* the gradients of both, before either is chosen: in a 2x2 block across the join of two pieces some pixels took the world's
         * coordinates and some the game's, and their difference made the gradient - a line of wrong mips and a bent normal map down
         * every join, crawling as the camera moved */
        /* ... and a wall (within about 11 degrees of plumb) of a texture laid whole: laid by the world too, its rows by the
         * height and its columns along the world's axis it runs nearest. The game lays each piece of a wall with its own offset,
         * a scale a little off its neighbours' and some on a slant (Ru'Lude's bricks: 1/8 of the texture a yalm, and 0.121, 0.148
         * beside it; 1/32 for the cliff's blocks), so the courses stepped at every join. The game's scales up the wall (kv: v's
         * change over the height's) and along it (ka: u's over the axis') are kept, each snapped to a power of two, and their signs
         * (the texture the game's way round); where the game runs the texture's u up the wall instead, it's left as it lays it.
         * Height and the axes are in the map's units (the next slot's z) */
        sb_printf(b, "  { float2 gd1 = ddx(%s.t0.xy), gd2 = ddy(%s.t0.xy);\n"
                     "    float2 wd1 = ddx(%s.t%d.xy) * g_uvr_r.zw, wd2 = ddy(%s.t%d.xy) * g_uvr_r.zw;\n"
                     "    float hz = %s.t%d.z; float2 gh = float2(ddx(hz), ddy(hz));\n"
                     "    float hh = dot(gh, gh);\n"
                     "    float kv = dot(float2(gd1.y, gd2.y), gh) / max(hh, 1e-30), ku = dot(float2(gd1.x, gd2.x), gh) / max(hh, 1e-30);\n"
                     "    float ks = (kv < 0.0 ? -1.0 : 1.0) * exp2(round(log2(max(abs(kv), 1e-30))));\n"
                     /* the wall's run: of the two axes and the two diagonals, the one nearest it (a tie always to the same one).
                      * By the axes alone, a corner's 45-degree chamfer fell between them pixel by pixel - a pale smear down the
                      * corner - and a diagonal wall's bricks came out 1.4 times as long (Upper Jeuno, 2026-12-31) */
                     "    bool wfix = %s.t%d.w > 1.5;\n"
                     "    float wq = wfix ? %s.t%d.w - 2.0 : 1.0;\n"
                     "    float2 wt = float2(-uvr_fn.z / wq, uvr_fn.x); wt /= max(length(wt), 1e-20);\n"
                     "    float2 wdir = float2(1.0, 0.0); float wbest = abs(wt.x) * 1.003;\n"
                     "    { float w1 = abs(wt.y) * 1.002, w2 = abs(wt.x + wt.y) * 0.70711 * 1.001, w3 = abs(wt.x - wt.y) * 0.70711;\n"
                     "      if (w1 > wbest) { wbest = w1; wdir = float2(0.0, 1.0); }\n"
                     "      if (w2 > wbest) { wbest = w2; wdir = float2(0.70711, 0.70711); }\n"
                     "      if (w3 > wbest) { wbest = w3 * 1.0; wdir = float2(0.70711, -0.70711); } }\n"
                     /* ("fixedwalls": a wall off those four by more than a degree or two runs by its own direction, exactly.
                      * By the nearest of the four, a leaning face's joints went off sideways with the height wherever the
                      * wall wasn't dead along it - diagonal bricks on a parapet's cap - and straightening them face by face
                      * moved the cap's joints off its side's. By the wall's own run, one set of joint planes cuts every
                      * face of it; the cost is a jump at each corner of a many-sided tower, as at any corner) */
                     /* ... to the nearest 3.75 degrees, not as measured: the run comes from the pixel's own gradients, a
                      * fraction of a degree off from pixel to pixel and with every turn of the camera, and a wall's place
                      * along a run that wavers slid by a third of a brick - the joints smeared into streaks and crawled as
                      * the camera turned (Upper Jeuno, 2026-12-31). The steps hold every wall a town is built of (15, 22.5,
                      * 30, 45 degrees and their halves) exactly, and one between them to under 2 degrees */
                     "    if (wfix && wbest < 0.9995) {\n"
                     "      float2 wn = wt.x < -1e-6 || (abs(wt.x) <= 1e-6 && wt.y < 0.0) ? -wt : wt;\n"
                     "      float wa = round(atan2(wn.y, wn.x) * 15.2788745) * 0.0654498469;\n"
                     "      wdir = float2(cos(wa), sin(wa)); }\n"
                     "    float along = dot(float2(%s.t%d.x, %s.t%d.y * wq), wdir);\n"
                     "    float2 ga = float2(dot(float2(wd1.x, wd1.y * wq), wdir), dot(float2(wd2.x, wd2.y * wq), wdir));\n"
                     /* the game's scales over the run and the height, solved from both gradients (ka, kv, ku again): each
                      * projected on its own took in the other's share with the view's angle, and where that carried one
                      * across a power of two the wall's texture doubled or halved as the camera turned */
                     "    float kdet = ga.x * gh.y - ga.y * gh.x;\n"
                     "    float ka = dot(float2(gd1.x, gd2.x), ga) / max(dot(ga, ga), 1e-30);\n"
                     "    if (abs(kdet) > 1e-3 * length(ga) * length(gh)) {\n"
                     "      ka = (gd1.x * gh.y - gd2.x * gh.x) / kdet; ku = (ga.x * gd2.x - ga.y * gd1.x) / kdet;\n"
                     "      kv = (ga.x * gd2.y - ga.y * gd1.y) / kdet; ks = (kv < 0.0 ? -1.0 : 1.0) * exp2(round(log2(max(abs(kv), 1e-30)))); }\n"
                     "    float ksu = abs(ka) > 1e-6 ? (ka < 0.0 ? -1.0 : 1.0) * exp2(round(log2(abs(ka)))) : abs(ks);\n"
                     /* ("fixedwalls", the slot's w 2: the map's own scale, and every wall - one the game lays sideways or
                      * squeezed into a sliver too, which the crisp bricks beside it showed up, and a leaning one, up to where
                      * the floors begin: a tower's battered base kept the game's brick size under the plumb wall's, a squashed
                      * course where they met, Upper Jeuno 2026-12-31) */
                     /* ... and the one way round on every wall: the game mirrors the texture from one piece to the next, and
                      * by its sign two pieces of one straight wall ran their bricks against each other (seam_check.py) */
                     "    if (wfix) { ks = 1.0; ksu = 1.0; }\n"
                     "    float wl = g_uvr_in < 0.5 && uvr_flat < (wfix ? 0.75 : 0.2) && hh > 1e-14 && (wfix || (abs(kv) > 1e-4 && abs(ku) <= abs(kv))) &&\n"
                     "      all(abs(g_uvr_r - float4(0.0, 0.0, 1.0, 1.0)) < 1e-4) ? 1.0 : 0.0;\n"
                     "    g_uvr_d1 = g_uvr_in > 0.5 ? wd1 : wl > 0.5 ? float2(ksu * ga.x, ks * gh.x) : gd1;\n"
                     "    g_uvr_d2 = g_uvr_in > 0.5 ? wd2 : wl > 0.5 ? float2(ksu * ga.y, ks * gh.y) : gd2;\n"
                     "    if (wl > 0.5) %s.t0.xy = float2(ksu * along, ks * hz);\n"
                     "    if (wl > 0.5 && wfix) g_uvr_tint = uvr_macro(float2(along, hz));\n"
                     /* ... and its level faces ("fixedwalls"): a ledge's or a parapet's top. By the map's own axes, the stones
                      * on top of every wall that doesn't run along them lay diagonally to its edges - most of Upper Jeuno,
                      * whose streets run 30 degrees off the axes (seam_check.py: tops turned off the game's rows). The rows
                      * run the way the game's own u does on the piece (fg: its gradient over the map's coordinates, the same
                      * way round for either sign), by the axes and diagonals when within a degree or two of them, at the
                      * map's scales, from the world's origin as the walls' are */
                     "    if (wfix && g_uvr_in > 0.5) {\n"
                     "      float2 fi1 = float2(wd1.x, wd1.y * wq), fi2 = float2(wd2.x, wd2.y * wq);\n"
                     "      float fdet = fi1.x * fi2.y - fi1.y * fi2.x;\n"
                     "      float2 fg = abs(fdet) > 1e-30 ? float2(gd1.x * fi2.y - gd2.x * fi1.y, fi1.x * gd2.x - fi2.x * gd1.x) / fdet : float2(1.0, 0.0);\n"
                     "      float2 fd = dot(fg, fg) > 1e-24 ? normalize(fg) : float2(1.0, 0.0);\n"
                     "      if (fd.x < -1e-6 || (abs(fd.x) <= 1e-6 && fd.y < 0.0)) fd = -fd;\n"
                     "      { float fa = round(atan2(fd.y, fd.x) * 15.2788745) * 0.0654498469;\n" /* (in 3.75-degree steps, as the walls') */
                     "        fd = float2(cos(fa), sin(fa)); }\n"
                     "      float2 fp = float2(-fd.y, fd.x), fpi = float2(%s.t%d.x, %s.t%d.y * wq);\n"
                     "      %s.t0.xy = float2(dot(fpi, fd), dot(fpi, fp) / wq);\n"
                     "      g_uvr_d1 = float2(dot(fi1, fd), dot(fi1, fp) / wq); g_uvr_d2 = float2(dot(fi2, fd), dot(fi2, fp) / wq);\n"
                     "      g_uvr_tint = uvr_macro(float2(dot(fpi, fd), dot(fpi, fp)));\n"
                     "      g_uvr_in = 0.0; } }\n"
                     "  if (g_uvr_in > 0.5) %s.t0.xy = g_uvr_r.xy + %s.t%d.xy * g_uvr_r.zw;\n",
            v, v, v, us, v, us, v, us + 1, v, us + 1, v, us + 1, v, us, v, us, v, v, us, v, us, v, v, v, us);
    }
    if (pix)
    {
        sb_printf(b, "  VOut vin = vin0;\n  float3 nm_N = float3(0.0, 0.0, 0.0);\n  float nm_shadow = 1.0;\n%s%s  {\n  float3 N = vin.n * (rsqrt(max(dot(vin.n, vin.n), 1e-20)) * %s);\n"
                     "  float3 pe = vin.pe.xyz;\n  float4 cd = vin.md, ca = vin.ma, cs = vin.ms, ce = vin.me;\n",
            k->wet ? "  float3 wet_N = float3(0.0, 0.0, 1.0), wet_pe = float3(0.0, 0.0, 1.0);\n" : "",
            k->glass ? "  float3 gl_N = float3(0.0, 0.0, 1.0), gl_pe = float3(0.0, 0.0, 1.0);\n" : "", vk->normalize ? "1.0" : "vin.pe.w");
        char sun[32] = "";
        for (int i = 0; i < vk->nlights && !sun[0]; ++i) /* the parallax's shade: from the first directional light, the sun */
            if (vk->light_type[i] == 3)
                snprintf(sun, sizeof sun, "u.light[%d].dir.xyz", i);
        const int pom = k->nmap && k->nmap < 6 ? k->pom : 0, shade = pom && k->pom_shadow && sun[0];
        if (k->nmap && k->nmap < 6) /* (6: no map, the smooth-normal pass; 7 the surface-colour pass) */
            emit_normal_map(b, k->nmap, pom, shade ? sun : NULL);
        if (k->wet) /* the rain's wet look (gfx_hlsl_rain.h emit_wet) starts from the lit normal and the position */
            sb_printf(b, "  wet_N = N; wet_pe = pe;\n");
        if (k->glass) /* the glass (emit_glass): the pane's bent normal and the position */
            sb_printf(b, "  gl_N = N; gl_pe = pe;\n");
        if ((k->nmap >= 4 && k->nmap <= 6) || k->nmap == 8) /* (8: shiny gear's layer, as 6) the detail pass: the bent normal goes out (emit_fs_tail); the smooth-normal pass, the normal itself */
            sb_printf(b, "  nm_N = normalize(N)%s;\n", POM_DIP(pom, k->nmap));
        emit_lighting(b, vk, 1, point_per_vertex(vk) ? 1 : 0);
        if (shade) /* a nearer stone between it and the sun */
            sb_printf(b, "  lit_d.rgb *= nm_shadow; lit_s.rgb *= nm_shadow;\n");
        sb_printf(b, "  vin.d = lit_d; vin.s = lit_s;\n");
        if (k->nmap == 2) /* the bent normal as a colour: the lighting is its own, this shows the map is read */
            sb_printf(b, "  vin.d = float4(normalize(N) * 0.5 + 0.5, 1.0); vin.s = float4(0, 0, 0, 0);\n");
        if (k->nmap == 7) /* the surface-colour pass (gfx_d3d12.c alb_replay): the material's own colour, no light on it */
            sb_printf(b, "  vin.d = saturate(cd); vin.s = float4(0, 0, 0, 0);\n");
        sb_printf(b, "  }\n");
    }
}

/* GfxFsKey.pool: a world draw after the effects ran (d3d8_casters.h late_pool) given the player light's pool as the composite
 * (gfx_d3d12.c fx_comp, player_light) gives the draws before it, over its finished colour: by day what is outside the pool darker
 * by plight2.w, at night the lamp's light in it. Texture matrix 5 holds it (gfx_player_pool): the feet in view space and the
 * radius, the lamp's colour and the day's share, the world's up in view space. Where the composite takes a pixel's facing from
 * the depth, this takes the surface as level, as the water's layers are */
static void emit_pool(Sb* b, const char* col)
{
    sb_printf(b,
        "  {\n"
        "    float4x4 pool_t = transpose(u.texm[5]);\n"
        "    float pool_r = pool_t[0].w;\n"
        "    if (pool_r > 0.0) {\n"
        "      float pool_h = max(0.8 * pool_r, 3.0), pool_D = sqrt(pool_h * pool_h + pool_r * pool_r);\n"
        "      float3 pool_v = vin.pp - (pool_t[0].xyz + pool_t[2].xyz * pool_h);\n"
        "      float pool_d = length(pool_v), pool_m = 0.0;\n"
        "      float3 pool_dir = pool_v / max(pool_d, 1e-4);\n"
        "      if (pool_d > 1e-4 && pool_d <= 1.25 * pool_D)\n"
        "        pool_m = smoothstep(pool_h / pool_D, pool_h * rsqrt(pool_h * pool_h + 0.09 * pool_r * pool_r), dot(pool_dir, -pool_t[2].xyz)) *\n"
        "                 (1.0 - smoothstep(0.5, 1.0, pool_d / (1.25 * pool_D)));\n"
        "      float pool_k = pool_m * (1.0 - smoothstep(0.35, 0.9, max(%s.r, max(%s.g, %s.b))));\n"
        "      float3 pool_l = pool_t[1].rgb * (pool_k * lerp(0.75, 1.0, saturate(dot(pool_t[2].xyz, -pool_dir))));\n"
        "      %s.rgb *= (1.0 + pool_l) * lerp(1.0 - pool_t[1].w, 1.0, pool_m);\n"
        "    }\n"
        "  }\n",
        col, col, col, col);
}

/* GfxFsKey.hfog: a world draw after the effects ran (d3d8_casters.h late_pool) given the height fog as the composite (gfx_d3d12.c,
 * its fog) laid it over the draws before, over its finished colour: the density falling off with the height above the camera,
 * integrated along the view ray, and the sun's glow scattered in (Henyey-Greenstein). Texture matrix 4 holds it (gfx_height_fog):
 * the fog's colour and density, then its floor (falloff x fog_floor), most fog (in thousandths) with g after the point, its
 * bottom (times the falloff) and the glow's red; up times the falloff and its green; the way to the sun, 1 + fog_start long, and
 * its blue. None of it is nearer the camera than fog_start, and none under its bottom (hf_q: the share of the ray over it, to x
 * from y): what a ray goes through to there is taken off (fx_comp's fog_len). Where the composite takes the pixel's place from the depth, this takes the draw's own
 * (vin.pp, view space). Below the camera it thickens only down to the floor, as the composite's does: without that the water
 * seen from above went to the most fog there is while the shore beside it kept the composite's (2026-12-04).
 * mode: GfxFsKey.hfog */
static void emit_hfog(Sb* b, const char* col, int mode)
{
    sb_printf(b,
        "  {\n"
        "    float4x4 hf_t = transpose(u.texm[4]);\n"
        "    float3 hf_P = vin.pp;\n"
        "    float hf_d = length(hf_P), hf_sl = length(hf_t[3].xyz), hf_h = dot(hf_P, hf_t[2].xyz), hf_hb = hf_t[1].z;\n"
        "    float2 hf_q = float2(1.0, 0.0);\n"
        "    if (hf_hb <= 0.0) { if (hf_h < hf_hb) hf_q.x = hf_hb / hf_h; } else if (hf_h <= hf_hb) hf_q.x = 0.0; else hf_q.y = hf_hb / hf_h;\n"
        "    float2 hf_r = float2(0.0, max(clamp(hf_sl - 1.0, 0.0, hf_d), hf_q.y * hf_d));\n"
        "    hf_r.x = max(hf_q.x * hf_d, hf_r.y);\n"
        "    float2 hf_bd = hf_h * hf_r / max(hf_d, 1e-5);\n"
        "    float hf_e = exp(hf_t[1].x);\n"
        "    [unroll] for (int hf_i = 0; hf_i < 2; ++hf_i) {\n"
        "      float hf_b = hf_bd[hf_i], hf_k = abs(hf_b) > 1e-4 ? (1.0 - exp(-hf_b)) / hf_b : 1.0;\n"
        "      if (hf_b < -hf_t[1].x) hf_k = (hf_e - 1.0 + (-hf_b - hf_t[1].x) * hf_e) / -hf_b;\n"
        "      hf_r[hf_i] *= hf_k;\n"
        "    }\n"
        "    float hf_f = min(1.0 - exp(-hf_t[0].a * (hf_r.x - hf_r.y)), floor(hf_t[1].y) * 0.001);\n"
        "    float hf_g = frac(hf_t[1].y), hf_cs = dot(hf_P / max(hf_d, 1e-5), hf_t[3].xyz / max(hf_sl, 1e-5));\n"
        "    float hf_s = pow((1.0 - hf_g) * (1.0 - hf_g) / max(1.0 + hf_g * hf_g - 2.0 * hf_g * hf_cs, 1e-5), 1.5);\n"
        "    float3 hf_c = hf_t[0].rgb + float3(hf_t[1].w, hf_t[2].w, hf_t[3].w) * hf_s;\n");
    if (mode == 2) /* adding light: the fog takes it away, as it hides what's behind */
        sb_printf(b, "    %s.rgb *= 1.0 - hf_f;\n", col);
    else if (mode == 3) /* premultiplied: the fog's share of what it covers */
        sb_printf(b, "    %s.rgb = lerp(%s.rgb, hf_c * saturate(%s.a), hf_f);\n", col, col, col);
    else
        sb_printf(b, "    %s.rgb = lerp(%s.rgb, hf_c, hf_f);\n", col, col);
    sb_printf(b, "  }\n");
}

/* shiny gear's layer's return (nmap 8, emit_fs_tail; vn: the smooth normal is had) */
static void emit_gear_layer(Sb* b, int vn)
{
    if (vn)
        sb_printf(b, "  if (dot(vn_n, vn_n) < 1e-20 || dot(vn_g, vn_g) < 1e-30) discard;\n"
                     "  vn_n = normalize(vn_n);\n"
                     "  if (dot(vn_g, vn_p) > 0.0) vn_g = -vn_g;\n"
                     "  if (dot(vn_n, vn_g) < 0.0) vn_n = -vn_n;\n"
                     "  return float4(vn_n, gear_shine);\n}\n");
    else
        sb_printf(b, "  discard;\n  return float4(0.0, 0.0, 0.0, 0.0);\n}\n");
}

/* wfog: the fog's colour is the water's wfog (emit_water_fs declares it), not the zone's */
static void emit_fs_tail(Sb* b, const GfxFsKey* k, const GfxVsKey* vk, const char* col, int wfog)
{
    /* VanaCore's smooth-normal pass (nmap 6, gfx_d3d12.c vn_replay): the vertex normal in view space - a vertex shader's from its
     * clip-space direction (VOut.cn) through the projection's 1/P00, 1/P11 and P23 (sun_f.xyz: the scene's, FFXI's right-handed);
     * a lit fixed-function draw's the one it's lit by (nm_N, emit_fs_signature) - turned to the side of the face the camera sees
     * (the face's own normal from where its pixels are: before the alpha test, whose discard would leave the derivatives without
     * neighbours) */
    const int vn = (k->nmap == 6 || k->nmap == 8) && !depth_only(vk) ? (vk->cpos >= 2 ? 2 : pixel_lit(vk) ? 1 : 0) : 0;
    if (vn == 2)
        sb_printf(b, "  float3 vn_p = vin.cp.xyw * sun_f.xyz;\n"
                     "  float3 vn_g = cross(ddx(vn_p), ddy(vn_p));\n"
                     "  float3 vn_n = vin.cn.xyw * sun_f.xyz;\n");
    else if (vn == 1)
        sb_printf(b, "  float3 vn_p = vin.pe.xyz;\n"
                     "  float3 vn_g = cross(ddx(vn_p), ddy(vn_p));\n"
                     "  float3 vn_n = nm_N;\n");
    /* a pack's paper (GfxFsKey.paper): the sheet whole where its texture is, before the alpha test and the blend */
    if (k->paper)
        sb_printf(b, "  %s.a = saturate(%s.a * 3.0);\n", col, col);
    if (k->alpha_func && k->alpha_func != 8)
    {
        static const char* const cmp[] = { "", "false", "<", "==", "<=", ">", "!=", ">=", "true" };
        if (k->alpha_func == 1)
            sb_printf(b, "  clip(-1.0);\n");
        else if (k->alpha_func < 8)
            sb_printf(b, "  if (!(round(saturate(%s.a) * 255.0) %s u.params.y)) discard;\n", col, cmp[k->alpha_func]);
    }
    if (depth_only(vk)) /* depth alone */
    {
        /* shadow 2, a caster fading out of the map (gfx_d3d12.c sun_fade): the share sun_f.x of its texels kept, by an 8x8
         * ordered pattern fixed to the world (sun_f.yz: the map's texel offset, so it holds still as the map follows the
         * camera). The maps' soft lookups average it into a fainter shadow. */
        if (vk->shadow == 2)
            sb_printf(b, "  int2 sunf_q = int2(floor(vin.pos.x) + sun_f.y, sun_f.z - floor(vin.pos.y));\n"
                         "  int sunf_x = sunf_q.x ^ sunf_q.y, sunf_y = sunf_q.y;\n"
                         "  int sunf_b = ((sunf_x & 1) << 5) | ((sunf_y & 1) << 4) | ((sunf_x & 2) << 2) | ((sunf_y & 2) << 1) |\n"
                         "    ((sunf_x & 4) >> 1) | ((sunf_y & 4) >> 2);\n"
                         "  if (float(sunf_b) + 0.5 >= sun_f.x * 64.0) discard;\n");
        sb_printf(b, "}\n");
        return;
    }
    /* VanaCore's motion pass (gfx_d3d12.c mo_draw): each pixel's motion, as a share of the viewport to where it was the frame
     * before (fx_dlssmv makes it DLSS's render pixels: u.vp here is in the game's pixels, not the scene's drawn ones), and its
     * distance from the camera (view z) and sun_f.y (2: an effect's model whose depth fx_dlssz hands on), in place of its
     * colour - where the draw shows: a blended one's pixels with alpha, or adding light, of sun_f.x or more (a fifth: the clear quad round a spark isn't the spark; less for an effect's model
     * with frame generation, fg_fx_motion) */
    /* the plants' mask for FSR (gfx_d3d12.c mask_draw): where the draw shows past its alpha test, 1 and its view z */
    if (vk->motion & GFX_MO_WEIGH) /* the reflections' effects' depth (GFX_MO_WEIGH): its weight times its view z, and its weight */
    {
        if (vk->motion & GFX_MO_ADD)
            sb_printf(b, "  float mw_w = max(saturate(%s.r), max(saturate(%s.g), saturate(%s.b)))%s%s%s;\n", col, col, col,
                vk->motion & GFX_MO_ALPHA ? " * saturate(" : "", vk->motion & GFX_MO_ALPHA ? col : "", vk->motion & GFX_MO_ALPHA ? ".a)" : "");
        else
            sb_printf(b, "  float mw_w = 4.0 * saturate(%s.a);\n", col);
        sb_printf(b, "  return float4(mw_w * abs(vin.ez), mw_w, 0.0, 0.0);\n}\n");
        return;
    }
    if (vk->motion & GFX_MO_MASK)
    {
        sb_printf(b, "  return float4(1.0, abs(vin.ez), 0.0, 0.0);\n}\n");
        return;
    }
    if (vk->motion)
    {
        if (vk->motion & GFX_MO_ADD) /* the light it adds: its colour, times its alpha where that's the source's factor */
        {
            sb_printf(b, "  float mo_w = max(saturate(%s.r), max(saturate(%s.g), saturate(%s.b)));\n", col, col, col);
            if (vk->motion & GFX_MO_ALPHA)
                sb_printf(b, "  mo_w *= saturate(%s.a);\n", col);
            sb_printf(b, "  if (mo_w < sun_f.x) discard;\n");
        }
        else if (vk->motion & GFX_MO_ALPHA)
            sb_printf(b, "  if (saturate(%s.a) < sun_f.x) discard;\n", col);
        sb_printf(b,
            "  if (vin.mp.w <= 1e-5 || vin.mc.w <= 1e-5) return float4(0.0, 0.0, abs(vin.ez), sun_f.y);\n"
            "  return float4((vin.mp.xy / vin.mp.w - vin.mc.xy / vin.mc.w) * float2(0.5, -0.5), abs(vin.ez), sun_f.y);\n}\n");
        return;
    }
    /* ... stored longer than a normal map's, so the effects tell them apart (fx normal_det, smooth_at): twice its length where the
     * game lights the surface by it (a fixed-function draw), three times where it doesn't (a zone shader's: its baked colour);
     * two longer again where the caster is cut out and two-sided (sun_f.w, gfx_d3d12.c vn_replay: leaves, for the snow) */
    /* VanaCore's surface-colour pass (nmap 7, gfx_d3d12.c alb_replay): the colour the stages make of the surface with no light on it
     * (emit_fs_signature, emit_ff_fs), unfogged, alpha 1 where it is drawn: what the lamp lights light (fx_elc) */
    if (k->nmap == 7)
    {
        sb_printf(b, "  return float4(saturate(%s.rgb), 1.0);\n}\n", col);
        return;
    }
    /* a see-through draw over the detail target (nmap 9, gfx_d3d12.c draw_one): nothing where it is more solid than clear, the
     * surface behind it left as it was where it is mostly clear (a notice's soft edge) */
    if (k->nmap == 9)
    {
        sb_printf(b, "  if (saturate(%s.a) < 0.5) discard;\n  return float4(0.0, 0.0, 0.0, 0.0);\n}\n", col);
        return;
    }
    /* shiny gear's layer (nmap 8, gfx_d3d12_gear.h gear_replay): the model's smooth normal, as above but a normal's length, and
     * the strength the game's reflection stage adds its picture by (gear_shine, emit_ff_fs) */
    if (k->nmap == 8)
    {
        emit_gear_layer(b, vn);
        return;
    }
    if (k->nmap == 6)
    {
        if (vn)
            sb_printf(b, "  if (dot(vn_n, vn_n) < 1e-20 || dot(vn_g, vn_g) < 1e-30) discard;\n"
                         "  vn_n = normalize(vn_n);\n"
                         "  if (dot(vn_g, vn_p) > 0.0) vn_g = -vn_g;\n"
                         "  if (dot(vn_n, vn_g) < 0.0) vn_n = -vn_n;\n"
                         "  return float4(vn_n * (%s + (sun_f.w > 0.5 ? 2.0 : 0.0)), vin.ez);\n}\n", vn == 2 ? "3.0" : "2.0");
        else
            sb_printf(b, "  discard;\n  return float4(0.0, 0.0, 0.0, 0.0);\n}\n");
        return;
    }
    if (k->nmap >= 4) /* the detail pass (d3d12 nout_begin): the bent normal and the view z, after the alpha test above */
    {
        sb_printf(b, "  return float4(nm_N, vin.ez);\n}\n");
        return;
    }
    if (k->fog)
    {
        if (k->fog == 4)
            sb_printf(b, "  float f = saturate(vin.fog);\n");
        else
        {
            sb_printf(b, "  float f;\n  float fd = abs(vin.ez);\n");
            emit_fog_factor(b, "f", k->fog, "fd");
        }
        /* VanaCore's water fogs to its own wfog (gfx_hlsl_water.h emit_water_depth: open water to the sky over the horizon) */
        sb_printf(b, "  %s.rgb = lerp(%s, %s.rgb, f);\n", col, wfog ? "wfog" : "u.fogcolor.rgb", col);
    }
    if (k->pool && !k->prog && !vk->prog && !vk->rhw) /* after the fog, as the composite's is over the game's fogged picture */
        emit_pool(b, col);
    if (k->hfog && !k->prog && !vk->prog && !vk->rhw) /* after the pool, as the composite lays its fog after it */
        emit_hfog(b, col, k->hfog);
    /* VanaCore's water's triangles debug view (d3d8_water_tris.h: texture matrix 2's byte 15): 1 each triangle a flat colour of its
     * own by its number, shaded by its face's slope, opaque and unfogged; 2 its edges (the wireframe drawn over it) */
    if (wfog)
        sb_printf(b,
            "  { float wtri = u.texm[2][3][3];\n"
            "    if (wtri > 1.5) return float4(0.02, 0.02, 0.02, 1.0);\n"
            "    if (wtri > 0.5) {\n"
            "      uint wh = wprim * 2654435761u; wh ^= wh >> 15; wh *= 2246822519u; wh ^= wh >> 13;\n"
            "      float3 wc = 0.3 + 0.7 * float3(float(wh & 255u), float((wh >> 8) & 255u), float((wh >> 16) & 255u)) / 255.0;\n"
            "      float3 wn = cross(ddx(vin.wp), ddy(vin.wp));\n"
            "      float wl = dot(wn, wn) > 1e-20 ? abs(normalize(wn).y) : 1.0;\n"
            "      return float4(wc * (0.4 + 0.6 * wl), 1.0); } }\n");
    /* debug view 37, Shiny gear (gfx_gear.h): the draw in grey, yellow where the game's reflection is on it, by its strength
     * (any at all shows). The alpha test, coverage and the blend still use the game's final alpha. Views 1 and 2 alone: 3 is
     * shiny gear's own draw, in its own colours (in grey too, a plate's gold trim was silver with Shiny Gear on) */
    if ((k->gear_view == 1 || k->gear_view == 2) && !strcmp(col, "cur"))
        sb_printf(b, "  { float gear_l = dot(cur.rgb, float3(0.299, 0.587, 0.114));\n"
                     "    cur.rgb = %s; }\n",
            k->gear_view == 2 ? "gear_shine > 0.004 ? lerp(gear_l.xxx, float3(1.0, 0.85, 0.1), 0.35 + 0.65 * gear_shine) : gear_l.xxx"
                              : "gear_l.xxx");
    sb_printf(b, "  return %s;\n}\n", col);
}

#include "gfx_hlsl_water.h" /* emit_water_functions, emit_water_fs: VanaCore's water (GfxFsKey.water) */
#include "gfx_hlsl_rain.h"  /* emit_rain_functions, emit_wet: the characters wet in the rain (GfxFsKey.wet) */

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

#include "gfx_hlsl_wisp.h"  /* emit_wisp_fs: the weathers' dust, mist and leaves (GfxFsKey.rain 4) */
#include "gfx_hlsl_sand.h"  /* emit_sand_functions, emit_sand_fs: Living Sand's passes (GfxFsKey.sand) */

static void emit_ff_fs(Sb* b, const GfxFsKey* k, const GfxVsKey* vk)
{
    emit_fs_signature(b, k, vk);
    if (k->sand && !depth_only(vk)) /* Living Sand's surface, shimmer or grains (gfx_hlsl_sand.h) */
    {
        emit_sand_fs(b, k->sand);
        emit_fs_tail(b, k, vk, "col", 0);
        return;
    }
    if ((k->rain == 1 || k->rain == 3) && !depth_only(vk)) /* VanaCore's rain pass over the scene, or its wet ground's mask (gfx_hlsl_rain.h) */
    {
        emit_rain_fs(b, k->rain == 3);
        emit_fs_tail(b, k, vk, "col", 0);
        return;
    }
    if (k->rain == 4 && !depth_only(vk))
    {
        emit_wisp_fs(b);
        emit_fs_tail(b, k, vk, "col", 0);
        return;
    }
    if (k->water == GFX_WATER_RAYS && !depth_only(vk) && !vk->rhw) /* what the water mirrors, into the rays' target: it returns */
    {
        emit_water_rays_fs(b, vk, k->fog, k->st[3].tex != 0);
        return;
    }
    if (k->water && !depth_only(vk) && !vk->rhw)
    {
        emit_water_fs(b, vk, k->water, k->fog, water_look(k));
        emit_fs_tail(b, k, vk, "col", 1);
        return;
    }
    /* the surface-colour pass (nmap 7): an unlit draw's baked colour as the game gave it, not as Indoor Light scaled it (gfx_hlsl_baked) */
    if (k->nmap == 7 && !vk->lighting && !vk->prog && !vk->rhw)
        sb_printf(b, "  if (u.mat_e.w < 0.0 && u.mat_e.x > 1e-3) vin.d.rgb = saturate(vin.d.rgb / u.mat_e.x);\n");
    sb_printf(b, "  float4 cur = vin.d, tmp = float4(0, 0, 0, 0), tex = float4(1, 1, 1, 1);\n");
    for (int i = 0; i < k->nstages; ++i)
    {
        const GfxStage* s = &k->st[i];
        char coord[64];
        if (i == 1 && (k->gear_view == 2 || k->nmap == 8)) /* the alpha the reflection stage adds its picture by (gfx_gear.h) */
            sb_printf(b, "  float gear_shine = saturate(cur.a);\n");
        if (s->tex == 1)
        {
            if (s->projected)
            {
                const char* w = s->ncoord == 3 ? "z" : s->ncoord == 4 ? "w" : "y";
                snprintf(coord, sizeof coord, "vin.t%d.xy / vin.t%d.%s", i, i, w);
            }
            else
                snprintf(coord, sizeof coord, "vin.t%d.xy", i);
            gfx_hlsl_sample(b, "tex", i, 0, coord);
        }
        else if (s->tex == 2)
        {
            snprintf(coord, sizeof coord, "vin.t%d.xyz", i);
            gfx_hlsl_sample(b, "tex", i, 1, coord);
        }
        else if (stage_reads_texture(s))
            /* a stage the game left on with no texture bound, reading TEXTURE: skipped, as Direct3D does one (the stage is
             * off: CURRENT, the vertex colour at stage 0, carries on). A stage 0 of the default MODULATE with nothing bound
             * is how untextured vertex-coloured draws are made. White made Ashita's Minimap a white disc whenever the game's
             * login scene or an effect left stage 2 on (MODULATEALPHA_ADDCOLOR of CURRENT and TEXTURE): it adds the mask's
             * alpha to the whole map; black (a null texture in a pixel shader) made a stage 0 draw black. Normal frames have
             * no such stage past stage 0 (checked over ~6000 draws). */
            continue;
        char a1[64], a2[64], a0[64], ce[512], ae[512];
        arg_expr(a1, sizeof a1, s->ca1);
        arg_expr(a2, sizeof a2, s->ca2);
        arg_expr(a0, sizeof a0, s->ca0);
        op_expr(ce, sizeof ce, s->cop, a1, a2, a0);
        if (i == 1 && k->gear_view == 3) /* shiny gear: the game's reflection picture left out, its alpha as the stage has it (gfx_gear.h) */
            snprintf(ce, sizeof ce, "cur");
        const char* dst = s->result == 5 ? "tmp" : "cur";
        if (s->cop == 24) /* DOTPRODUCT3 goes to every channel, alpha too */
        {
            sb_printf(b, "  %s = saturate(%s);\n", dst, ce);
            continue;
        }
        if (s->aop > 1)
        {
            arg_expr(a1, sizeof a1, s->aa1);
            arg_expr(a2, sizeof a2, s->aa2);
            arg_expr(a0, sizeof a0, s->aa0);
            op_expr(ae, sizeof ae, s->aop, a1, a2, a0);
            sb_printf(b, "  { float3 c = saturate(%s.rgb); float a = saturate(%s.a); %s = float4(c, a); }\n", ce, ae, dst);
        }
        else /* alpha disabled: the alpha carries on unchanged */
            sb_printf(b, "  { float3 c = saturate(%s.rgb); %s = float4(c, %s.a); }\n", ce, dst, i ? "cur" : "vin.d");
    }
    if (k->nmap == 8 && k->nstages < 2) /* (no such stage: gear_replay draws none like it) */
        sb_printf(b, "  float gear_shine = 0.0;\n");
    if (k->specular_add)
        sb_printf(b, "  cur.rgb = saturate(cur.rgb + vin.s.rgb);\n");
    if (k->rain == 2 && !depth_only(vk)) /* the rain's splashes, where the scene is (gfx_hlsl_rain.h) */
        emit_rain_soft(b);
    /* the rain's wet look over the finished colour (gfx_hlsl_rain.h): a character lit per pixel into the scene - not the sun's,
     * motion or normal passes, whose keys carry the flag along */
    if (k->wet && pixel_lit(vk) && !depth_only(vk) && !vk->motion && k->nmap < 4)
        emit_wet(b, vk);
    if (g_hlsl_uvrect && !depth_only(vk) && !vk->motion && k->nmap < 4) /* a fixedwalls wall's tone (emit_fs_signature) */
        sb_printf(b, "  cur.rgb *= g_uvr_tint;\n");
    if (glass_on(k, vk))
        emit_glass(b, vk, glass_rays(k, vk));
    /* [graphics] characters.brightness below 1 (d3d8.c character_light): the characters' finished colour times it, handed over as
     * 1 - k in the ambient's spare alpha (0 for every other draw). After every clamp above, so it is the game's picture dimmed:
     * the light dimmed before them let the clamps stop hiding what the game's light does from frame to frame (white sleeves
     * flickering on a running character) */
    if (vk->lighting && k->nmap != 7)
        sb_printf(b, "  cur.rgb *= 1.0 - u.ambient.w;\n");
    if (k->text_shadow) /* the glyph's ink, whether the sheet keeps it in its alpha or its colour (FFXI adds its text's colour) */
        sb_printf(b, "  cur = float4(0.0, 0.0, 0.0, saturate(min(tex.a, max(tex.r, max(tex.g, tex.b)))) * u.tfactor.a);\n");
    emit_fs_tail(b, k, vk, "cur", 0);
}

char* gfx_hlsl_generate(const GfxVsKey* vk, const GfxFsKey* fk, const uint32_t* vs_tokens, const uint32_t* ps_tokens)
{
    Sb b = { 0 };
#ifdef VANACORE
    if (gfx_hlsl_d3d11)
    {
        /* PRELUDE with Direct3D 11's registers in place of Direct3D 12's heap tables (the Bind buffer and
         * the unbounded arrays); the uniforms, the Sun buffer and the streams as they are */
        static const char tables_end[] = "SamplerState smp[] : register(s0);\n";
        const char* bind = strstr(PRELUDE, "cbuffer Bind");
        const char* sun = strstr(PRELUDE, "cbuffer Sun");
        const char* tables = strstr(PRELUDE, "Texture2D tx2[]");
        const char* rest = strstr(PRELUDE, tables_end) + sizeof tables_end - 1;
        sb_printf(&b, "%.*s", (int)(bind - PRELUDE), PRELUDE);
        sb_printf(&b, "%.*s", (int)(tables - sun), sun);
        sb_printf(&b, "%s%s", PRELUDE_D3D11_RESOURCES, rest);
    }
    else
#endif
        sb_printf(&b, "%s", PRELUDE);
    /* VanaCore's water (GfxFsKey.water): a fixed-function draw whose pixels are lit here, not per pixel by the effects' lights */
    GfxVsKey water_vk;
    int water = fk->water && !vk->prog && !fk->prog && !vk->rhw;
    if (water)
    {
        water_vk = *vk;
        water_vk.pixel = 0;
        vk = &water_vk;
    }
    /* the player light's pool (GfxFsKey.pool): a fixed-function draw's view-space position goes on to the pixel function */
    /* ... and the height fog's (GfxFsKey.hfog) */
    const int pool = (fk->pool || fk->hfog) && !vk->prog && !fk->prog && !vk->rhw;
    /* VanaCore's rain pass (GfxFsKey.rain): its functions come before the vertex function, which looks for the lens's droplets */
    const int rain = fk->rain && !fk->prog && !vk->prog && !depth_only(vk), lens = rain && fk->rain == 1 && vk->rhw;
    emit_vout(&b, vk, water, pool, lens);
    if (rain)
        emit_rain_functions(&b), emit_rain_pass_functions(&b);
    if (rain && fk->rain == 4)
        emit_wisp_functions(&b);
    if (vk->prog)
    {
        if (!gfx_hlsl_vs1(&b, vk, vs_tokens))
            goto fail;
    }
    else
        emit_ff_vs(&b, vk, water, pool, lens);
    if (water && !depth_only(vk)) /* the water's own functions, before the pixel function (gfx_hlsl_water.h) */
    {
        emit_water_functions(&b);
        if (fk->water == GFX_WATER_RAYS)
            emit_water_rays_functions(&b);
    }
    if (!water && glass_rays(fk, vk)) /* the walk through the zone's tree, for a window's panes (emit_glass) */
        emit_water_rays_functions(&b);
    if (fk->wet && !fk->prog && pixel_lit(vk) && !depth_only(vk) && !vk->motion && fk->nmap < 4) /* the rain's (gfx_hlsl_rain.h) */
        emit_rain_functions(&b);
    if (fk->sand && !fk->prog && !vk->prog && !depth_only(vk)) /* Living Sand's (gfx_hlsl_sand.h) */
        emit_sand_functions(&b, fk->sand);
    if (fk->prog)
    {
        emit_fs_signature(&b, fk, vk);
        int relight = fk->nmap && fk->nmap < 6 && vk->cpos && !depth_only(vk);
        if (relight)
            emit_normal_relight(&b, fk->nmap, fk->pom, fk->nmap <= 3 && fk->pom && fk->pom_shadow);
        if (!gfx_hlsl_ps1(&b, fk, ps_tokens))
            goto fail;
        if (relight)
            sb_printf(&b, "  r0.rgb = %s;\n", fk->nmap == 2 ? "nm_view" : "saturate(r0.rgb * nm_gain)");
        emit_fs_tail(&b, fk, vk, "r0", 0);
    }
    else
        emit_ff_fs(&b, fk, vk);
    g_hlsl_uvrect = 0;
    return b.s;
fail:
    g_hlsl_uvrect = 0;
    free(b.s);
    return NULL;
}

/* --- the device's own functions: the back buffer to the window, and the frame-rate overlay -------------- */
const char gfx_hlsl_util[] =
    "cbuffer Bind : register(b1) { uint4 ti[2]; uint4 si[2]; };\n"
    "Texture2D tx2[] : register(t0, space1);\n"
    "SamplerState smp[] : register(s0);\n"
    "struct PO { float4 pos : SV_Position; float2 uv : TEXCOORD0; };\n"
    "PO present_vs(uint vid : SV_VertexID) {\n"
    "  float2 p = float2((vid << 1) & 2, vid & 2);\n"
    "  PO o; o.pos = float4(p * float2(2, -2) + float2(-1, 1), 0, 1); o.uv = p; return o;\n"
    "}\n"
    "float4 present_fs(PO i) : SV_Target {\n"
    "  return float4(tx2[ti[0].x].Sample(smp[si[0].x], i.uv).rgb, 1.0);\n"
    "}\n"
    /* VanaCore's interface layer over the frame: premultiplied, as drawn */
    "float4 present_layer_fs(PO i) : SV_Target {\n"
    "  return tx2[ti[0].x].Sample(smp[si[0].x], i.uv);\n"
    "}\n"
    /* frosted glass: the blurred frame (the whole of it, as present_fs draws the frame) inside a rounded rectangle: x, y, width,
     * height and corner radius in target pixels in ti[0].y .. ti[1].y (floats); an alpha for the edge, drawn over the frame.
     * The picture is two blurs of it (ti[0].x and ti[1].z) blended by ti[1].w (a float): the strength, in the blur's levels */
    "float4 backdrop_fs(PO i) : SV_Target {\n"
    "  float4 r = float4(asfloat(ti[0].y), asfloat(ti[0].z), asfloat(ti[0].w), asfloat(ti[1].x));\n"
    "  float rad = asfloat(ti[1].y);\n"
    "  float2 q = abs(i.pos.xy - (r.xy + r.zw * 0.5)) - (r.zw * 0.5 - rad);\n"
    "  float d = length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - rad;\n"
    "  float3 a = tx2[ti[0].x].Sample(smp[si[0].x], i.uv).rgb, b = tx2[ti[1].z].Sample(smp[si[0].x], i.uv).rgb;\n"
    "  return float4(lerp(a, b, asfloat(ti[1].w)), saturate(0.5 - d));\n"
    "}\n"
    /* what the blur starts from when VanaCore's windows below the glass are to be blurred too: the frame (input 0, ti[0].x) with
     * that layer (premultiplied, input 1, ti[0].y) over it, shrunk to a half by fx_down's four taps */
    "float4 backdrop_comp_fs(PO i) : SV_Target {\n"
    "  uint fw, fh, lw, lh;\n"
    "  tx2[ti[0].x].GetDimensions(fw, fh);\n"
    "  tx2[ti[0].y].GetDimensions(lw, lh);\n"
    "  float2 tf = 1.0 / float2(fw, fh), tl = 1.0 / float2(lw, lh);\n"
    "  float3 sum = 0.0;\n"
    "  [unroll] for (int k = 0; k < 4; ++k) {\n"
    "    float2 d = float2((k & 1) ? 1.0 : -1.0, (k & 2) ? 1.0 : -1.0);\n"
    "    float4 l = tx2[ti[0].y].Sample(smp[si[0].x], i.uv + d * tl);\n"
    "    sum += l.rgb + tx2[ti[0].x].Sample(smp[si[0].x], i.uv + d * tf).rgb * (1.0 - l.a);\n"
    "  }\n"
    "  return float4(sum * 0.25, 1.0);\n"
    "}\n"
    /* the same, sharpened by k (0..1, ti[0].y): contrast-adaptive, a negative lobe over the four
     * neighbors that shrinks where the neighborhood is already near black or white (no halos on hard
     * edges); gfx_metal.m's present_cas_fs */
    "float4 present_cas_fs(PO i) : SV_Target {\n"
    "  uint w, h; tx2[ti[0].x].GetDimensions(w, h);\n"
    "  float2 tx = 1.0 / float2(w, h);\n"
    "  float k = asfloat(ti[0].y);\n"
    "  SamplerState s = smp[si[0].x];\n"
    "  float3 c = tx2[ti[0].x].Sample(s, i.uv).rgb;\n"
    "  float3 n = tx2[ti[0].x].Sample(s, i.uv - float2(0, tx.y)).rgb, so = tx2[ti[0].x].Sample(s, i.uv + float2(0, tx.y)).rgb;\n"
    "  float3 we = tx2[ti[0].x].Sample(s, i.uv - float2(tx.x, 0)).rgb, e = tx2[ti[0].x].Sample(s, i.uv + float2(tx.x, 0)).rgb;\n"
    "  float3 mn = min(c, min(min(n, so), min(we, e))), mx = max(c, max(max(n, so), max(we, e)));\n"
    "  float3 amp = sqrt(saturate(min(mn, 2.0 - mx) / max(mx, 1e-4)));\n"
    "  float3 lobe = -amp * lerp(0.125, 0.2, saturate(k));\n"
    "  return float4(saturate((c + (n + so + we + e) * lobe) / (1.0 + 4.0 * lobe)), 1.0);\n"
    "}\n"
    /* the frame-rate overlay: a 5x7 bitmap font drawn per pixel, no texture */
    "cbuffer OU : register(b0) { float4 rect; float scale; uint n; float2 size; uint4 text[8]; };\n"
    "static const uint FONT[17 * 7] = {\n"
    "  0x0E,0x11,0x13,0x15,0x19,0x11,0x0E, 0x04,0x0C,0x04,0x04,0x04,0x04,0x0E, 0x0E,0x11,0x01,0x02,0x04,0x08,0x1F,\n"
    "  0x1F,0x02,0x04,0x02,0x01,0x11,0x0E, 0x02,0x06,0x0A,0x12,0x1F,0x02,0x02, 0x1F,0x10,0x1E,0x01,0x01,0x11,0x0E,\n"
    "  0x06,0x08,0x10,0x1E,0x11,0x11,0x0E, 0x1F,0x01,0x02,0x04,0x08,0x08,0x08, 0x0E,0x11,0x11,0x0E,0x11,0x11,0x0E,\n"
    "  0x0E,0x11,0x11,0x0F,0x01,0x02,0x0C, 0x1F,0x10,0x10,0x1E,0x10,0x10,0x10, 0x1E,0x11,0x11,0x1E,0x10,0x10,0x10,\n"
    "  0x0F,0x10,0x10,0x0E,0x01,0x01,0x1E, 0x00,0x00,0x1A,0x15,0x15,0x11,0x11, 0x00,0x00,0x0E,0x10,0x0E,0x01,0x1E,\n"
    "  0x00,0x00,0x00,0x00,0x00,0x0C,0x0C, 0x00,0x00,0x00,0x00,0x00,0x00,0x00 };\n"
    "float4 overlay_vs(uint vid : SV_VertexID) : SV_Position {\n"
    "  float2 c = rect.xy + float2((vid & 1) ? rect.z : 0.0, (vid & 2) ? rect.w : 0.0);\n"
    "  return float4(c.x / size.x * 2.0 - 1.0, 1.0 - c.y / size.y * 2.0, 0, 1);\n"
    "}\n"
    "float4 overlay_fs(float4 pos : SV_Position) : SV_Target {\n"
    "  float2 p = (pos.xy - rect.xy) / scale - 2.0;\n"
    "  int cell = int(floor(p.x / 6.0)), gx = int(floor(p.x)) - cell * 6, gy = int(floor(p.y));\n"
    "  if (p.x >= 0.0 && cell < int(n) && gx < 5 && gy >= 0 && gy < 7) {\n"
    "    uint ch = text[cell >> 2][cell & 3];\n"
    "    if ((FONT[ch * 7 + uint(gy)] >> (4 - gx)) & 1) return float4(1.0, 0.85, 0.2, 1.0);\n"
    "  }\n"
    "  return float4(0, 0, 0, 0.55);\n"
    "}\n";
