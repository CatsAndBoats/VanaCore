/* The test of the sea a ride goes past (d3d8_water_ride.h): d3d8_test.c includes this, after its helpers. It is no file of its own. */
#pragma once

/* a quad of four corners at a height, from a buffer the game keeps, coloured; water 1: made as the game loads a water model */
static uint32_t ride_buffer(const float q[4][3], uint32_t color, int water)
{
    const int was = d3d8_water_loading(water);
    call(g_dev, D_CreateVertexBuffer, 5, 4 * 16, 0x8u /* WRITEONLY */, 0x42, 1u, g_out);
    const uint32_t vb = rd32(g_out), pp = galloc(4);
    call(vb, B_Lock, 4, 0, 0, pp, 0);
    float v[4][4];
    for (int i = 0; i < 4; ++i)
        memcpy(v[i], q[i], 12), memcpy(&v[i][3], &color, 4);
    memcpy(GUEST_PTR(rd32(pp)), v, sizeof v);
    call(vb, B_Unlock, 0);
    d3d8_water_loading(was);
    return vb;
}

static void ride_draw(uint32_t vb, const float world[16], const float view[16], int blend, int zwrite, int see_through)
{
    const uint32_t m = galloc(64);
    memcpy(GUEST_PTR(m), world, 64), call(g_dev, D_SetTransform, 2, 256, m);
    memcpy(GUEST_PTR(m), view, 64), call(g_dev, D_SetTransform, 2, 2, m);
    call(g_dev, D_SetRenderState, 2, 27, (uint32_t)blend);          /* ALPHABLENDENABLE */
    call(g_dev, D_SetRenderState, 2, 19, see_through ? 5u : 2u);    /* SRCBLEND: SRCALPHA, ONE */
    call(g_dev, D_SetRenderState, 2, 20, see_through ? 6u : 1u);    /* DESTBLEND: INVSRCALPHA, ZERO */
    call(g_dev, D_SetRenderState, 2, 14, (uint32_t)zwrite);
    call(g_dev, D_SetStreamSource, 3, 0, vb, 16);
    call(g_dev, D_DrawPrimitive, 3, 5, 0, 2);
}

/* A level sheet of a water model an effect slides past a ride, drawn round the camera: made VanaCore's water in a ride's zone, the
 * whole of it, and a tree's sheet in front of it, which writes no depth, stays in front. Laid at the scene's end the water went
 * over the tree. With VanaCore's water off the sheet is the game's own. */
static void test_ride_sea(void)
{
    call(g_dev, D_CreateTexture, 7, W, H, 1, 1 /* RENDERTARGET */, 22, 0, g_out);
    const uint32_t scene = rd32(g_out);
    call(scene, T_GetSurfaceLevel, 2, 0, g_out);
    const uint32_t surf = rd32(g_out);
    call(g_dev, 26 /* CreateDepthStencilSurface */, 5, W, H, 75 /* D24S8 */, 0, g_out);
    const uint32_t depth = rd32(g_out);
    /* the camera 10 over the sea (the world's y points down), looking 45 degrees down on it */
    const float at[3] = { 800.0f, -10.0f, 700.0f }, k = 0.70710678f, n = 0.1f, f = 2000.0f;
    const float turn[16] = { 1, 0, 0, 0, 0, -k, -k, 0, 0, -k, k, 0, 0, 0, 0, 1 };
    float view[16];
    memcpy(view, turn, sizeof view);
    for (int c = 0; c < 3; ++c)
        view[12 + c] = -(at[0] * turn[c] + at[1] * turn[4 + c] + at[2] * turn[8 + c]);
    const float proj[16] = { 2, 0, 0, 0, 0, 2, 0, 0, 0, 0, f / (n - f), -1, 0, 0, n * f / (n - f), 0 };
    const float id[16] = { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1 };
    /* the sheet 2 down in its own model, turned and slid by its effect, its place from the camera: 10 under it */
    const float c = cosf(0.4f), s = sinf(0.4f);
    const float slid[16] = { c, 0, -s, 0, 0, 1, 0, 0, s, 0, c, 0, 30.0f, 8.0f, -20.0f, 1 };
    const float sheet[4][3] = { { -300, 2, -300 }, { 300, 2, -300 }, { -300, 2, 300 }, { 300, 2, 300 } };
    /* the tree: 5 before the camera, over the left half of the picture (from the camera; an effect's place too) */
    const float o[3] = { 0, 5 * k, -5 * k };
    const float tree[4][3] = { { -8, o[1] - 8 * k, o[2] - 8 * k }, { 0, o[1] - 8 * k, o[2] - 8 * k }, { -8, o[1] + 8 * k, o[2] + 8 * k },
                               { 0, o[1] + 8 * k, o[2] + 8 * k } };
    /* a bit of the zone's own, for the scene's camera: small, on the camera's right */
    const float deck[4][3] = { { at[0] + 4.0f, -5, at[2] - 5 }, { at[0] + 4.2f, -5, at[2] - 5 }, { at[0] + 4.0f, -5, at[2] - 4.8f },
                               { at[0] + 4.2f, -5, at[2] - 4.8f } };
    const uint32_t sea_vb = ride_buffer(sheet, 0xFF00FF00u, 1), tree_vb = ride_buffer(tree, 0xFFFF0000u, 0), deck_vb = ride_buffer(deck, 0xFFFFFFFFu, 0);
    float tree_at[16];
    memcpy(tree_at, id, sizeof tree_at), tree_at[14] = -0.001f; /* (an effect has a place) */
    const uint32_t m = galloc(64), lr = galloc(8);
    memcpy(GUEST_PTR(m), proj, 64), call(g_dev, D_SetTransform, 2, 3, m);
    call(g_dev, D_SetRenderState, 2, 137, 0); /* LIGHTING */
    call(g_dev, D_SetRenderState, 2, 22, 1);  /* CULL none */
    call(g_dev, D_SetRenderState, 2, 7, 1);   /* ZENABLE */
    call(g_dev, D_SetRenderState, 2, 23, 4);  /* ZFUNC LESSEQUAL */
    call(g_dev, D_SetRenderState, 2, 171, 1); /* BLENDOP ADD */
    call(g_dev, D_SetTexture, 2, 0, 0);
    call(g_dev, D_SetTextureStageState, 3, 0, 1, 2 /* SELECTARG1 */), call(g_dev, D_SetTextureStageState, 3, 0, 2, 0 /* DIFFUSE */);
    call(g_dev, D_SetTextureStageState, 3, 0, 4, 2 /* ALPHAOP SELECTARG1 */), call(g_dev, D_SetTextureStageState, 3, 0, 5, 0);
    call(g_dev, D_SetVertexShader, 1, 0x42);
    WaterSettings ws = { 0 };
    ws.waves = ws.speed = ws.size = ws.reflection = ws.glint = ws.brightness = ws.colour = ws.shallowness = 1.0f;
    ws.glint_size = ws.ripples = ws.ripple_size = ws.refraction = ws.shore = ws.foam = 1.0f, ws.clarity = 4.0f;
    ws.detect = 2, ws.pass = 1, ws.sea = 1, ws.style = 1;
    d3d8_set_moving_scenery(1);
    for (int on = 0; on < 2; ++on)
    {
        ws.enabled = on, d3d8_set_water(&ws);
        for (int frame = 0; frame < 4; ++frame) /* (the sheet the first frame, VanaCore's sea in its place after) */
        {
            call(g_dev, D_BeginScene, 0);
            call(g_dev, D_SetRenderTarget, 2, surf, depth);
            clear(0xFF000000u);
            ride_draw(deck_vb, id, view, 0, 1, 0);
            ride_draw(sea_vb, slid, turn, 1, 1, 0);
            ride_draw(tree_vb, tree_at, turn, 1, 0, 1);
            call(g_dev, D_EndScene, 0);
            call(g_dev, D_SetRenderTarget, 2, g_bb, 0);
            call(g_dev, D_Present, 4, 0, 0, 0, 0);
            call(surf, S_LockRect, 3, lr, 0, 0x10 /* READONLY */);
            const uint32_t bits = rd32(lr + 4) + (H / 2) * rd32(lr), left = rd32(bits + 4 * 6) & 0xFFFFFF, right = rd32(bits + 4 * 22) & 0xFFFFFF;
            call(surf, S_UnlockRect, 0);
            CHECK(left == 0xFF0000, "ride's sea (water %d, frame %d): the tree before it %06x (want ff0000)", on, frame, left);
            if (on)
                CHECK(right != 0x00FF00 && right != 0, "ride's sea (frame %d): %06x (want VanaCore's water)", frame, right);
            else
                CHECK(right == 0x00FF00, "ride's sea (water off, frame %d): %06x (want the game's own sheet, 00ff00)", frame, right);
        }
    }
    ws.enabled = 0, d3d8_set_water(&ws);
    d3d8_set_moving_scenery(0);
    memcpy(GUEST_PTR(m), id, 64);
    call(g_dev, D_SetTransform, 2, 2, m), call(g_dev, D_SetTransform, 2, 3, m), call(g_dev, D_SetTransform, 2, 256, m);
    call(g_dev, D_SetRenderState, 2, 27, 0), call(g_dev, D_SetRenderState, 2, 14, 1), call(g_dev, D_SetRenderState, 2, 7, 0);
    call(g_dev, D_SetStreamSource, 3, 0, 0, 0);
    call(sea_vb, D_Release, 0), call(tree_vb, D_Release, 0), call(deck_vb, D_Release, 0);
    call(depth, S_Release, 0), call(surf, S_Release, 0), call(scene, D_Release, 0);
}

/* The sky turned with a ride's scenery (d3d8_ride_sky.h): a sun the game puts out to the right, 800 from the camera, is before the camera
 * from the frame after the land came turned a quarter round; a carriage with a turn of its own and fewer vertices has no say in it.
 * In any other zone the sun stays where the game put it. */
static void test_ride_sky(void)
{
    call(g_dev, D_CreateTexture, 7, W, H, 1, 1 /* RENDERTARGET */, 22, 0, g_out);
    const uint32_t scene = rd32(g_out);
    call(scene, T_GetSurfaceLevel, 2, 0, g_out);
    const uint32_t surf = rd32(g_out);
    call(g_dev, 26 /* CreateDepthStencilSurface */, 5, W, H, 75 /* D24S8 */, 0, g_out);
    const uint32_t depth = rd32(g_out), m = galloc(64), lr = galloc(8);
    const float n = 0.1f, f = 2000.0f;
    const float proj[16] = { 2, 0, 0, 0, 0, 2, 0, 0, 0, 0, f / (n - f), -1, 0, 0, n * f / (n - f), 0 };
    const float id[16] = { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1 };
    const float land_at[16] = { 0, 0, -1, 0, 0, 1, 0, 0, 1, 0, 0, 0, 0, 50.0f, 0, 1 }; /* +x to -z, which the camera looks along */
    const float car_at[16] = { 0, 0, 1, 0, 0, 1, 0, 0, -1, 0, 0, 0, 0, 60.0f, 0, 1 };
    const float sun_at[16] = { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 800.0f, 0, 0, 1 };
    const float flat[4][3] = { { -5, 0, -5 }, { 5, 0, -5 }, { -5, 0, 5 }, { 5, 0, 5 } };
    const float disc[4][3] = { { 0, -300, -300 }, { 0, 300, -300 }, { 0, -300, 300 }, { 0, 300, 300 } };
    const uint32_t land_vb = ride_buffer(flat, 0xFF00FF00u, 0), sun_vb = ride_buffer(disc, 0xFFFF0000u, 0);
    memcpy(GUEST_PTR(m), proj, 64), call(g_dev, D_SetTransform, 2, 3, m);
    call(g_dev, D_SetRenderState, 2, 137, 0), call(g_dev, D_SetRenderState, 2, 22, 1); /* LIGHTING, CULL none */
    call(g_dev, D_SetRenderState, 2, 7, 1), call(g_dev, D_SetRenderState, 2, 23, 4);   /* ZENABLE, ZFUNC LESSEQUAL */
    call(g_dev, D_SetRenderState, 2, 171, 1);                                          /* BLENDOP ADD */
    call(g_dev, D_SetTexture, 2, 0, 0);
    call(g_dev, D_SetTextureStageState, 3, 0, 1, 2 /* SELECTARG1 */), call(g_dev, D_SetTextureStageState, 3, 0, 2, 0 /* DIFFUSE */);
    call(g_dev, D_SetTextureStageState, 3, 0, 4, 2 /* ALPHAOP SELECTARG1 */), call(g_dev, D_SetTextureStageState, 3, 0, 5, 0);
    call(g_dev, D_SetVertexShader, 1, 0x42);
    for (int ride = 1; ride >= 0; --ride)
    {
        d3d8_set_moving_scenery(ride ? 2 : 0); /* (2: its shadows off, which the sky has nothing to do with) */
        for (int frame = 0; frame < 4; ++frame)
        {
            call(g_dev, D_BeginScene, 0);
            call(g_dev, D_SetRenderTarget, 2, surf, depth);
            clear(0xFF000000u);
            call(g_dev, D_SetRenderState, 2, 28, 1), call(g_dev, D_SetRenderState, 2, 35, 3); /* FOGENABLE, FOGTABLEMODE linear */
            ride_draw(land_vb, land_at, id, 1, 1, 0), ride_draw(land_vb, car_at, id, 1, 1, 0), ride_draw(land_vb, land_at, id, 1, 1, 0);
            call(g_dev, D_SetRenderState, 2, 28, 0), call(g_dev, D_SetRenderState, 2, 35, 0);
            memcpy(GUEST_PTR(m), sun_at, 64), call(g_dev, D_SetTransform, 2, 256, m);
            call(g_dev, D_SetRenderState, 2, 14, 0), call(g_dev, D_SetRenderState, 2, 20, 2); /* no depth write; DESTBLEND ONE */
            call(g_dev, D_SetStreamSource, 3, 0, sun_vb, 16);
            call(g_dev, D_DrawPrimitive, 3, 5, 0, 2);
            call(g_dev, D_EndScene, 0);
            call(g_dev, D_SetRenderTarget, 2, g_bb, 0);
            call(g_dev, D_Present, 4, 0, 0, 0, 0);
            call(surf, S_LockRect, 3, lr, 0, 0x10 /* READONLY */);
            const uint32_t mid = rd32(rd32(lr + 4) + (H / 2) * rd32(lr) + 4 * (W / 2)) & 0xFFFFFF;
            call(surf, S_UnlockRect, 0);
            if (!ride || frame)
                CHECK((mid >> 16 > 0x80) == ride, "ride's sky (ride %d, frame %d): %06x before the camera (want the sun %s)", ride, frame, mid,
                    ride ? "there" : "elsewhere");
        }
    }
    CHECK(!d3d8_sky_turned(), "ride's sky: turned still in a zone with no ride");
    memcpy(GUEST_PTR(m), id, 64);
    call(g_dev, D_SetTransform, 2, 2, m), call(g_dev, D_SetTransform, 2, 3, m), call(g_dev, D_SetTransform, 2, 256, m);
    call(g_dev, D_SetRenderState, 2, 27, 0), call(g_dev, D_SetRenderState, 2, 14, 1), call(g_dev, D_SetRenderState, 2, 7, 0);
    call(g_dev, D_SetStreamSource, 3, 0, 0, 0);
    call(land_vb, D_Release, 0), call(sun_vb, D_Release, 0);
    call(depth, S_Release, 0), call(surf, S_Release, 0), call(scene, D_Release, 0);
}
