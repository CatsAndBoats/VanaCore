/* The test of depth in a zone's far corners: d3d8_test.c includes this, after its helpers. It is no file of its own. */
#pragma once
#include <math.h>

/* A layer 3 mm behind another, 10 yalms from the camera in a far corner of a zone, never comes through it: the depth worked out from
 * the view's z alone (gfx_hlsl.c emit_view_depth). From world times view times projection it was up to 1 to 2 cm out there, another
 * amount at each vertex, and cloth under a collar flickered through it a triangle at a time as the camera moved (issue 102) */
static void test_far_layers(void)
{
    const float at[3] = { 800.0f, -20.0f, 700.0f }, n = 0.1f, f = 65535.0f;
    uint32_t m = galloc(64), v = galloc(4 * 16);
    float id[16] = { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1 };
    const float proj[16] = { 2, 0, 0, 0, 0, 2, 0, 0, 0, 0, f / (n - f), -1, 0, 0, n * f / (n - f), 0 }; /* (right-handed, FFXI's) */
    memcpy(GUEST_PTR(m), id, 64);
    call(g_dev, D_SetTransform, 2, 256, m);
    memcpy(GUEST_PTR(m), proj, 64);
    call(g_dev, D_SetTransform, 2, 3, m);
    call(g_dev, 26 /* CreateDepthStencilSurface */, 5, W, H, 75 /* D24S8 */, 0, g_out); /* (test_background_depth leaves none set) */
    const uint32_t depth = rd32(g_out);
    call(g_dev, D_SetRenderTarget, 2, g_bb, depth);
    call(g_dev, D_SetRenderState, 2, 137, 0); /* LIGHTING */
    call(g_dev, D_SetRenderState, 2, 22, 1);  /* CULL none */
    call(g_dev, D_SetRenderState, 2, 7, 1);   /* ZENABLE */
    call(g_dev, D_SetRenderState, 2, 14, 1);  /* ZWRITEENABLE */
    call(g_dev, D_SetRenderState, 2, 23, 4);  /* ZFUNC LESSEQUAL */
    call(g_dev, D_SetTexture, 2, 0, 0);
    call(g_dev, D_SetTextureStageState, 3, 0, 1, 2 /* SELECTARG1 */);
    call(g_dev, D_SetTextureStageState, 3, 0, 2, 0 /* DIFFUSE */);
    call(g_dev, D_SetVertexShader, 1, 0x42);
    int through = 0;
    for (int a = 0; a < 24; ++a)
    {
        const float c = cosf(0.2f + 0.26f * (float)a), s = sinf(0.2f + 0.26f * (float)a);
        const float right[3] = { c, 0, -s }, back[3] = { s, 0, c }; /* the camera's axes in the world (up is y) */
        float view[16] = { right[0], 0, back[0], 0, 0, 1, 0, 0, right[2], 0, back[2], 0, 0, -at[1], 0, 1 };
        view[12] = -(at[0] * right[0] + at[2] * right[2]);
        view[14] = -(at[0] * back[0] + at[2] * back[2]);
        memcpy(GUEST_PTR(m), view, 64);
        call(g_dev, D_SetTransform, 2, 2, m);
        clear(0xFF000000u);
        call(g_dev, D_BeginScene, 0);
        for (int k = 0; k < 2; ++k) /* the front one, then the one behind, split along the other diagonal */
        {
            const float z = k ? -10.003f : -10.0f;
            const uint32_t color = k ? 0xFFFF0000u : 0xFF00FF00u;
            float q[4][4];
            for (int i = 0; i < 4; ++i)
            {
                const float x = ((i & 1) != k) ? 6.0f : -6.0f, y = (i & 2) ? -6.0f : 6.0f;
                q[i][0] = at[0] + right[0] * x + back[0] * z, q[i][1] = at[1] + y, q[i][2] = at[2] + right[2] * x + back[2] * z;
                memcpy(&q[i][3], &color, 4);
            }
            memcpy(GUEST_PTR(v), q, sizeof q);
            call(g_dev, D_DrawPrimitiveUP, 4, 5, 2, v, 16);
        }
        call(g_dev, D_EndScene, 0);
        for (int i = 0; i < 9; ++i)
            through += pixel(5 + 11 * (i % 3), 4 + 11 * (i / 3)) != 0x00FF00;
    }
    CHECK(through == 0, "far layers: the one behind came through at %d of 216 places", through);
    memcpy(GUEST_PTR(m), id, 64);
    call(g_dev, D_SetTransform, 2, 2, m);
    call(g_dev, D_SetTransform, 2, 3, m);
    call(g_dev, D_SetRenderState, 2, 7, 0);
    call(g_dev, D_SetRenderTarget, 2, g_bb, 0);
    call(depth, S_Release, 0);
}
