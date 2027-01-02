/* The test of a model that came packed (d3d8_packed.h): d3d8_test.c includes this, after its helpers. It is no file of its own. */
#pragma once

#include "packed_mesh.h"

/* n numbers as packed: each less the one before, its sign in its lowest bit, in planes of a byte */
static uint8_t* packed_put(uint8_t* to, const int32_t* v, uint32_t n, uint32_t planes, int32_t from)
{
    for (uint32_t i = 0; i < n; ++i)
    {
        const int32_t d = v[i] - (i ? v[i - 1] : from);
        const uint32_t z = (uint32_t)d << 1 ^ (uint32_t)(d >> 31);
        for (uint32_t k = 0; k < planes; ++k)
            to[k * n + i] = (uint8_t)(z >> 8 * k);
    }
    return to + planes * n;
}

/* The top-left quarter of the picture in orange: four vertices and two triangles, packed (its stream stored as it is). Its bytes, a
 * whole number of vertices of them */
static uint32_t packed_quad(uint8_t out[10 * PACKED_STRIDE])
{
    static const int32_t at[3][4] = { { -1024, 0, -1024, 0 }, { 1024, 1024, 0, 0 }, { 512, 512, 512, 512 } }, none[4] = { 0 };
    static const uint8_t back[3][2] = { { 0, 1 }, { 0, 2 }, { 0, 0 } }, orange[4] = { 0x00, 0x80, 0xFF, 0xFF }; /* (0 1 2, 2 1 3) */
    PackedHead h = { PACKED_MAGIC, PACKED_VERSION, 4, 2, 0, 1.0f / 1024.0f, 1.0f / 4096.0f, { -1024, 1024, 512 }, { -1, 0, 0.5f }, { 0, 1, 0.5f }, { 0 } };
    memset(out, 0, 10 * PACKED_STRIDE);
    const uint32_t raw = packed_raw(&h);
    uint8_t* p = out + sizeof h;
    *p++ = 1, *p++ = (uint8_t)raw, *p++ = (uint8_t)(raw >> 8), *p++ = (uint8_t)~raw, *p++ = (uint8_t)(~raw >> 8);
    for (int k = 0; k < 3; ++k, p += 6)
        memcpy(p, back[k], 2);
    for (int k = 0; k < 3; ++k)
        p = packed_put(p, at[k], 4, 3, h.origin[k]);
    for (int k = 0; k < 4; ++k)
        p = packed_put(p, none, 4, k < 2 ? 2 : 4, 0);
    for (int k = 0; k < 4; ++k, p += 4)
        p[0] = orange[k];
    h.packed = raw + 5;
    memcpy(out, &h, sizeof h);
    return ((uint32_t)(p - out) + PACKED_STRIDE - 1) / PACKED_STRIDE;
}

static void packed_fill(uint32_t vb, const void* from, uint32_t size)
{
    const uint32_t pp = galloc(4);
    call(vb, B_Lock, 4, 0, 0, pp, 0);
    memcpy(GUEST_PTR(rd32(pp)), from, size);
    call(vb, B_Unlock, 0);
}

static void packed_see(const char* what, uint32_t vb, uint32_t tris, uint32_t want)
{
    clear(0xFF000000u);
    call(g_dev, D_SetStreamSource, 3, 0, vb, PACKED_STRIDE);
    call(g_dev, D_BeginScene, 0);
    call(g_dev, D_DrawPrimitive, 3, 4 /* TRIANGLELIST */, 0, tris);
    call(g_dev, D_EndScene, 0);
    const uint32_t in = pixel(4, 4), side = pixel(20, 4), under = pixel(4, 20);
    CHECK(in == want && side == 0 && under == 0, "a packed model, %s: %06x %06x %06x (want %06x 0 0)", what, in, side, under, want);
}

/* A packed model drawn from the card's own buffers: unpacked at its draw, or at a Present before it; its bytes spoiled, nothing; written
 * over with vertices, those; and unpacked again on the device made after a lost one (can_lose) */
static void test_packed(int can_lose)
{
    uint8_t bytes[10 * PACKED_STRIDE], bad[10 * PACKED_STRIDE], whole[6 * PACKED_STRIDE];
    const uint32_t n = packed_quad(bytes), id = galloc(64);
    const float one[16] = { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1 };
    memcpy(GUEST_PTR(id), one, 64);
    memcpy(bad, bytes, sizeof bad), bad[sizeof(PackedHead) + 1] ^= 0xFF; /* (the stored block's length) */
    static const float corner[6][2] = { { -1, 1 }, { 0, 1 }, { -1, 0 }, { -1, 0 }, { 0, 1 }, { 0, 0 } };
    memset(whole, 0, sizeof whole);
    for (int i = 0; i < 6; ++i)
    {
        const float v[6] = { corner[i][0], corner[i][1], 0.5f, 0, 0, 1 };
        const uint32_t green = 0xFF00FF00u;
        memcpy(whole + i * PACKED_STRIDE, v, 24), memcpy(whole + i * PACKED_STRIDE + 24, &green, 4);
    }
    uint32_t vb[2];
    for (int i = 0; i < 2; ++i)
        call(g_dev, D_CreateVertexBuffer, 5, sizeof bytes, 0x8, 0x152, 1, g_out), vb[i] = rd32(g_out);
    for (int i = 0; i < 3; ++i)
        call(g_dev, D_SetTransform, 2, i ? i + 1 : 256, id);
    call(g_dev, D_SetRenderState, 2, 137, 0); /* LIGHTING */
    call(g_dev, D_SetRenderState, 2, 22, 1);  /* CULL none */
    call(g_dev, D_SetRenderState, 2, 27, 0);  /* ALPHABLENDENABLE */
    call(g_dev, D_SetTexture, 2, 0, 0);
    call(g_dev, D_SetTextureStageState, 3, 0, 1, 2 /* SELECTARG1 */), call(g_dev, D_SetTextureStageState, 3, 0, 2, 0 /* DIFFUSE */);
    call(g_dev, D_SetVertexShader, 1, 0x152);
    packed_fill(vb[0], bytes, sizeof bytes);
    packed_see("at its first draw", vb[0], n / 3, 0xFF8000);
    packed_see("drawn again", vb[0], n / 3, 0xFF8000);
    packed_fill(vb[1], bytes, sizeof bytes);
    call(g_dev, D_Present, 4, 0, 0, 0, 0);
    packed_see("unpacked at a Present", vb[1], n / 3, 0xFF8000);
    packed_fill(vb[1], bad, sizeof bad);
    packed_see("spoiled", vb[1], n / 3, 0);
    packed_fill(vb[1], whole, sizeof whole);
    packed_see("written over with vertices", vb[1], 2, 0x00FF00);
    if (can_lose)
    {
        CHECK(gfx12_lose_device() && vanacore_gfx_device_lost() && vanacore_gfx_device_recover(0) == 1, "a packed model: the device not lost and made again");
        packed_see("on the device made again", vb[0], n / 3, 0xFF8000);
    }
    call(g_dev, D_SetStreamSource, 3, 0, 0, 0);
    call(vb[0], D_Release, 0), call(vb[1], D_Release, 0);
}
