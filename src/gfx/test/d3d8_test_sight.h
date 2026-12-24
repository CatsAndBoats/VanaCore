/* The test of the game's visibility probes read behind the answer it gets (d3d8_sight.h): d3d8_test.c includes this, after its
 * helpers. It is no file of its own. */
#pragma once

__declspec(dllimport) void __stdcall Sleep(unsigned long ms); /* (d3d8_test.c has no windows.h) */

typedef struct
{
    uint32_t scratch, small, copy, depth; /* surfaces: the picture the box is drawn in, 16x16 of it, the copy the game locks */
    uint32_t scratch_tex, v, lr;
} Sight;

static uint32_t sight_target(uint32_t n, uint32_t* tex)
{
    call(g_dev, D_CreateTexture, 7, n, n, 1, 1 /* RENDERTARGET */, 21, 0, g_out);
    *tex = rd32(g_out);
    call(*tex, T_GetSurfaceLevel, 2, 0, g_out);
    return rd32(g_out);
}

static void sight_quad(const Sight* s, float l, float r, float z, uint32_t color)
{
    const UiVert q[4] = { { l, 0, z, 1, color, 0, 0 }, { r, 0, z, 1, color, 1, 0 }, { l, H, z, 1, color, 0, 1 }, { r, H, z, 1, color, 1, 1 } };
    memcpy(GUEST_PTR(s->v), q, sizeof q);
    call(g_dev, D_DrawPrimitiveUP, 4, 5 /* TRIANGLESTRIP */, 2, s->v, (uint32_t)sizeof(UiVert));
}

/* The game's probe of a box over the whole picture at depth z (FFXiMain 0x1006C340, 0x1006C6C0), for a ticket (0: nobody's): 1 when
 * the game is told that all of it shows and a read took the ticket */
static int sight_probe(const Sight* s, float z, uint32_t ticket)
{
    vanacore_gfx_sight(ticket);
    call(g_dev, D_SetTexture, 2, 0, 0);
    call(g_dev, D_SetTextureStageState, 3, 0, 2, 0 /* COLORARG1 DIFFUSE */);
    call(g_dev, D_SetRenderTarget, 2, s->scratch, s->depth);
    call(g_dev, D_SetRenderState, 2, 14, 0); /* ZWRITEENABLE */
    call(g_dev, D_SetRenderState, 2, 7, 0);  /* ZENABLE */
    sight_quad(s, 0, W, z, 0xFF000000u);
    call(g_dev, D_SetRenderState, 2, 7, 1);
    sight_quad(s, 0, W, z, 0xFFFFFFFFu);
    call(g_dev, D_SetRenderState, 2, 7, 0);
    call(g_dev, D_SetRenderTarget, 2, s->small, 0);
    call(g_dev, D_SetTexture, 2, 0, s->scratch_tex);
    call(g_dev, D_SetTextureStageState, 3, 0, 2, 2 /* TEXTURE */);
    const UiVert q[4] = { { 0, 0, 0, 1, ~0u, 0, 0 }, { 16, 0, 0, 1, ~0u, 1, 0 }, { 0, 16, 0, 1, ~0u, 0, 1 }, { 16, 16, 0, 1, ~0u, 1, 1 } };
    memcpy(GUEST_PTR(s->v), q, sizeof q);
    call(g_dev, D_DrawPrimitiveUP, 4, 5, 2, s->v, (uint32_t)sizeof(UiVert));
    call(g_dev, D_CopyRects, 5, s->small, 0, 0, s->copy, 0);
    call(s->copy, S_LockRect, 3, s->lr, 0, 0x10 /* READONLY */);
    int shows = 1;
    for (uint32_t y = 0; y < 16; ++y)
        for (uint32_t x = 0; x < 16; ++x)
            shows &= rd32(rd32(s->lr + 4) + y * rd32(s->lr) + 4 * x) == 0xFFFFFFFFu;
    call(s->copy, S_UnlockRect, 0);
    return shows && vanacore_gfx_sight(0) == (ticket != 0);
}

/* the world's depth: a wall at 0.5 from the left to x, nothing right of it */
static void sight_wall(const Sight* s, float x)
{
    call(g_dev, D_SetRenderTarget, 2, s->scratch, s->depth);
    clear(0xFF000000u);
    call(g_dev, D_SetTexture, 2, 0, 0);
    call(g_dev, D_SetTextureStageState, 3, 0, 2, 0);
    call(g_dev, D_SetRenderState, 2, 7, 1);
    call(g_dev, D_SetRenderState, 2, 14, 1);
    if (x > 0)
        sight_quad(s, 0, x, 0.5f, 0xFF808080u);
}

/* What the frames since have told, by ticket (1 to 63): -1 nothing, 0 hidden, 1 shows. Presents until all `want` are in, or 200 */
static int sight_answers(int* told, int want)
{
    unsigned got[64];
    int n = 0;
    for (int i = 0; i < 64; ++i)
        told[i] = -1;
    for (int f = 0; f < 200 && (n < want || f < 4); ++f)
    {
        call(g_dev, D_Present, 4, 0, 0, 0, 0);
        for (unsigned k = vanacore_gfx_sight_answers(got, 64); k-- > 0; ++n)
            if (got[k] >> 1 < 64)
                told[got[k] >> 1] = (int)(got[k] & 1);
        Sleep(1);
    }
    return n;
}

/* pp: the device's parameters. The back buffer is made twice as wide for it: a 16x16 target of the back buffer's shape is taken for
 * the menu's and drawn at its size (native_size), which the game's never is */
static void test_sight(uint32_t pp)
{
    Sight s;
    uint32_t tex;
    int told[64];
    wr32(pp, 2 * W);
    CHECK(call(g_dev, D_Reset, 1, pp) == 0, "sight: Reset to %ux%u", 2 * W, H);
    s.scratch = sight_target(W, &s.scratch_tex), s.small = sight_target(16, &tex), s.copy = sight_target(16, &tex);
    call(g_dev, 26 /* CreateDepthStencilSurface */, 5, W, H, 75 /* D24S8 */, 0, g_out);
    s.depth = rd32(g_out), s.v = galloc(4 * sizeof(UiVert)), s.lr = galloc(8);
    call(g_dev, D_SetVertexShader, 1, 0x144);
    call(g_dev, D_SetRenderState, 2, 22, 1);  /* CULL none */
    call(g_dev, D_SetRenderState, 2, 23, 4);  /* ZFUNC LESSEQUAL */
    call(g_dev, D_SetRenderState, 2, 27, 0);  /* ALPHABLENDENABLE */
    call(g_dev, D_SetTextureStageState, 3, 0, 1, 2 /* SELECTARG1 */);
    sight_answers(told, 0);

    /* one frame: 40 behind a wall (odd) or in front of it (even), through the same surfaces; each its own answer, none waited for */
    call(g_dev, D_BeginScene, 0);
    sight_wall(&s, W);
    int right = 1;
    for (uint32_t i = 1; i <= 40; ++i)
        right &= sight_probe(&s, i & 1 ? 0.75f : 0.25f, i);
    call(g_dev, D_EndScene, 0);
    int n = sight_answers(told, 40), wrong = 0;
    for (int i = 1; i <= 40; ++i)
        wrong += told[i] != !(i & 1);
    CHECK(right && n == 40 && !wrong, "sight: told the game %d, %d answers of 40, %d wrong", right, n, wrong);

    /* a sliver past the wall's end shows; the wall gone, so does the whole of it; nobody's probe is never told */
    call(g_dev, D_BeginScene, 0);
    sight_wall(&s, W - 4);
    right = sight_probe(&s, 0.75f, 50);
    sight_wall(&s, W);
    right &= sight_probe(&s, 0.75f, 51) & sight_probe(&s, 0.75f, 0);
    sight_wall(&s, 0);
    right &= sight_probe(&s, 0.75f, 52);
    call(g_dev, D_EndScene, 0);
    n = sight_answers(told, 3);
    CHECK(right && n == 3 && told[50] == 1 && told[51] == 0 && told[52] == 1, "sight: told the game %d, %d answers of 3: a sliver %d, "
        "hidden %d, in the open %d", right, n, told[50], told[51], told[52]);

    /* a ticket no probe reads (a box off the screen) isn't taken, and nothing comes of it */
    vanacore_gfx_sight(60);
    CHECK(!vanacore_gfx_sight(0) && !sight_answers(told, 0), "sight: an answer for a ticket no probe read");

    /* far more in a frame than there's room for: none wrong, none waited for, and it goes on after */
    call(g_dev, D_BeginScene, 0);
    sight_wall(&s, W);
    for (uint32_t i = 0; i < 1500; ++i)
        right &= sight_probe(&s, i % 3 ? 0.75f : 0.25f, 1 + i % 3);
    call(g_dev, D_EndScene, 0);
    n = sight_answers(told, 2000); /* (200 frames: none is left for the next) */
    CHECK(right && n > 0 && n <= 1500 && told[1] == 1 && told[2] == 0 && told[3] == 0, "sight: %d answers of 1500, %d %d %d", n, told[1],
        told[2], told[3]);
    call(g_dev, D_BeginScene, 0);
    right = sight_probe(&s, 0.75f, 61);
    call(g_dev, D_EndScene, 0);
    n = sight_answers(told, 1);
    CHECK(right && n == 1 && told[61] == 0, "sight: after too many: %d answers, %d", n, told[61]);

    call(g_dev, D_SetTexture, 2, 0, 0);
    call(g_dev, D_SetRenderTarget, 2, g_bb, 0);
    call(g_dev, D_SetRenderState, 2, 7, 0);
    call(g_dev, D_SetRenderState, 2, 14, 1);
    wr32(pp, W);
    CHECK(call(g_dev, D_Reset, 1, pp) == 0, "sight: Reset to %ux%u", W, H);
}
