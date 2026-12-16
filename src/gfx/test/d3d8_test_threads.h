/* The test of two threads calling Direct3D 8 at once: d3d8_test.c includes this, after its helpers. It is no file of its own. */
#pragma once

/* FFXI calls Direct3D from its loader's thread while its own draws, on a device not made for that (d3d8_fe.h's gate): textures and
 * buffers made, filled and let go of there, a few thousand, while this thread draws and presents */
static volatile long g_second_done, g_second_bad;

static unsigned __stdcall second_thread(void* arg)
{
    const uint32_t out = (uint32_t)(uintptr_t)arg, lr = out + 16;
    for (uint32_t i = 0; i < 3000; ++i)
    {
        wr32(out, 0);
        if (call(g_dev, D_CreateTexture, 7, 8, 8, 1, 0, 21, 1 /* MANAGED */, out) || !rd32(out))
        {
            g_second_bad++;
            continue;
        }
        const uint32_t tex = rd32(out);
        if (call(tex, T_LockRect, 4, 0, lr, 0, 0) || !rd32(lr + 4))
            g_second_bad++;
        else
            memset(GUEST_PTR(rd32(lr + 4)), (int)i, 32);
        call(tex, T_UnlockRect, 1, 0);
        wr32(out, 0);
        if (!call(g_dev, D_CreateVertexBuffer, 5, 256, 0x208 /* DYNAMIC | WRITEONLY */, 0x42, 0, out) && rd32(out))
        {
            const uint32_t vb = rd32(out);
            for (int k = 0; k < 3; ++k)
            {
                if (call(vb, B_Lock, 4, 0, 0, lr, k == 1 ? 0u : 0x2000u /* a plain one between two that discard */) || !rd32(lr))
                    g_second_bad++;
                else
                    memset(GUEST_PTR(rd32(lr)), (int)i, 256);
                call(vb, B_Unlock, 0);
            }
            if (call(vb, D_Release, 0))
                g_second_bad++;
        }
        else
            g_second_bad++;
        if (call(tex, D_Release, 0))
            g_second_bad++;
    }
    g_second_done = 1;
    return 0;
}

static void test_second_thread(void)
{
    if (!g_gfx_fethread)
        return; /* (nothing keeps two threads apart without it, as with Windows' own) */
    const uint32_t out = galloc(32), v = galloc(4 * sizeof(UiVert));
    call(g_dev, D_Present, 4, 0, 0, 0, 0); /* (the thread is on from here) */
    call(g_dev, D_SetTexture, 2, 0, 0);
    call(g_dev, D_SetVertexShader, 1, 0x144);
    call(g_dev, D_SetTextureStageState, 3, 0, 1, 2 /* SELECTARG1 */);
    call(g_dev, D_SetTextureStageState, 3, 0, 2, 0 /* DIFFUSE */);
    g_second_done = g_second_bad = 0;
    const uintptr_t thread = _beginthreadex(NULL, 0, second_thread, (void*)(uintptr_t)out, 0, NULL);
    CHECK(thread != 0, "two threads: the second one wasn't made");
    if (!thread)
        return;
    int wrong = 0;
    for (uint32_t i = 0; !g_second_done; ++i)
    {
        const uint32_t c = 0xFF000000u | i * 0x010305u;
        const UiVert q[4] = { { 0, 0, 0.5f, 1, c, 0, 0 }, { W, 0, 0.5f, 1, c, 1, 0 }, { 0, H, 0.5f, 1, c, 0, 1 }, { W, H, 0.5f, 1, c, 1, 1 } };
        memcpy(GUEST_PTR(v), q, sizeof q);
        call(g_dev, D_BeginScene, 0);
        for (uint32_t k = 0; k < 50; ++k)
        {
            call(g_dev, D_SetRenderState, 2, 60 /* TEXTUREFACTOR */, i ^ k);
            call(g_dev, D_GetRenderState, 2, 60, g_out);
            wrong += rd32(g_out) != (i ^ k);
            call(g_dev, D_DrawPrimitiveUP, 4, 5 /* TRIANGLESTRIP */, 2, v, (uint32_t)sizeof(UiVert));
        }
        call(g_dev, D_EndScene, 0);
        if (i % 16 == 0)
            wrong += pixel(16, 16) != (c & 0xFFFFFF);
        call(g_dev, D_Present, 4, 0, 0, 0, 0);
    }
    CHECK(!wrong && !g_second_bad, "two threads: %d wrong here, %ld on the second", wrong, g_second_bad);
}
