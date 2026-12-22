/* gfx_d3d12_snowtops.h: an include unit of gfx_d3d12.c (in its scope: g_casters, SunMap, lamp_caster). The settling snow's characters
 * from straight above, for what a body keeps the snow off of itself: the composite's coat went by the facing alone, so a Morbol
 * mount's tongue and the inside of its mouth, open wide under the whole of its head, were as white as its back (2026-12-22).
 *
 * One depth map, SNOW_TOPS square: a square of SNOW_TOPS_TILE for each of the followed characters (gfx_scene_snow's ents, in their
 * order) that has snow on it now, looking down on as much round it as wears its snow (gfx_d3d12_snow_hlsl.h snow_on: a yalm past its
 * body). Every character's draw reaching into the square is drawn there, so a mount is under its rider too. A texel holds how high
 * the highest surface over it is, and the coat leaves out a pixel with something well over it (snow_under). A character that sheds
 * its snow (it moves, it fights) costs none of this. */
#pragma once

#define SNOW_TOPS 1024 /* (gfx_d3d12_snow_hlsl.h snow_under has these as numbers: 4 by 4 squares of 256, SNOW_TOPS_PAST and SNOW_TOPS_HIGH) */
#define SNOW_TOPS_TILE 256
#define SNOW_TOPS_PAST 1.2f /* yalms past the character's body a square takes in */
#define SNOW_TOPS_HIGH 64.0f /* ... and how far over and under the camera */

static int g_snow_tops; /* how many of the followed characters have snow on them (gfx_scene_snow) */

/* whether the characters' draws are kept for it (caster_wanted) */
static int snow_tops_wanted(void) { return g_snow_tops > 0; }

static void snow_tops_note(const float ents[GFX_SNOW_ENTS][4])
{
    g_snow_tops = 0;
    for (int k = 0; k < GFX_SNOW_ENTS; ++k)
        g_snow_tops += ents[k][2] > 0.0f && ents[k][3] > 0.0f;
}

/* the world to the square of the character e (x, z, its snow, its body's radius), row vectors: x and z across it, z the depth, the
 * world's y (down) from SNOW_TOPS_HIGH over the camera (cam_y) to as far under it */
static void snow_tops_matrix(const float e[4], float cam_y, float m[16])
{
    const float k = 1.0f / (e[3] + SNOW_TOPS_PAST), q = 0.5f / SNOW_TOPS_HIGH;
    memset(m, 0, 16 * sizeof(float));
    m[0] = k, m[12] = -k * e[0];
    m[9] = -k, m[13] = k * e[1];
    m[6] = q, m[14] = q * (SNOW_TOPS_HIGH - cam_y);
    m[15] = 1.0f;
}

/* a character's draw that reaches over the square of e */
static int snow_tops_takes(const Caster* cs, const float* clip_world, const float e[4])
{
    float at[3];
    if (!cs->chr || cs->mfx || cs->fixed || cs->dead || !ball_at(cs, clip_world, at))
        return 0;
    const float reach = e[3] + SNOW_TOPS_PAST + cs->ball_r;
    return fabsf(at[0] - e[0]) < reach && fabsf(at[2] - e[1]) < reach;
}

/* The map drawn for this scene (vinv: its view's inverse), and its heap slot + 1 for the coat; 0 with none drawn: nothing is
 * kept off then */
static float snow_tops(const GfxScene* s, const float vinv[16], const float ents[GFX_SNOW_ENTS][4])
{
    float invP[16], clip_world[16];
    if (!g_snow_tops || !g_ncasters || !mat_inverse(invP, s->proj) || !sun_target(&g_fx.snowt, SNOW_TOPS))
        return 0.0f;
    mat_mul(clip_world, invP, vinv);
    const int part_was = gpu_part_cur();
    gpu_part(GP_SUN_CHARS);
    ID3D12GraphicsCommandList* l = list();
    sun_state(&g_fx.snowt, D3D12_RESOURCE_STATE_DEPTH_WRITE);
    D3D12_CPU_DESCRIPTOR_HANDLE dsv = heap_cpu(&g_dsv, g_fx.snowt.dsv);
    ID3D12GraphicsCommandList_ClearDepthStencilView(l, dsv, D3D12_CLEAR_FLAG_DEPTH, 1.0f, 0, 0, NULL);
    ID3D12GraphicsCommandList_OMSetRenderTargets(l, 0, NULL, FALSE, &dsv);
    g_targets_bound = 0;
    drawn_forget();
    for (int k = 0; k < GFX_SNOW_ENTS; ++k)
    {
        const float* e = ents[k];
        if (!(e[2] > 0.0f) || !(e[3] > 0.0f))
            continue;
        const LONG x = (LONG)(k & 3) * SNOW_TOPS_TILE, y = (LONG)(k >> 2) * SNOW_TOPS_TILE;
        const D3D12_VIEWPORT v = { (float)x, (float)y, SNOW_TOPS_TILE, SNOW_TOPS_TILE, 0, 1 };
        const D3D12_RECT sc = { x, y, x + SNOW_TOPS_TILE, y + SNOW_TOPS_TILE };
        ID3D12GraphicsCommandList_RSSetViewports(l, 1, &v);
        ID3D12GraphicsCommandList_RSSetScissorRects(l, 1, &sc);
        float m[16], M[16];
        snow_tops_matrix(e, vinv[13], m);
        mat_mul(M, clip_world, m);
        ID3D12GraphicsCommandList_SetGraphicsRoot32BitConstants(l, ROOT_SUN, 16, M, 0);
        for (uint32_t c = 0; c < g_ncasters; ++c)
            if (snow_tops_takes(&g_casters[c], clip_world, e))
                lamp_caster(l, &g_casters[c], "a character from above, for the snow on it", SNOW_TOPS);
    }
    g_targets_bound = 0;
    drawn_forget();
    sun_state(&g_fx.snowt, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
    gpu_part(part_was);
    return (float)(g_fx.snowt.srv + 1);
}
