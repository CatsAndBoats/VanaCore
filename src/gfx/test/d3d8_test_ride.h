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
    call(g_dev, D_SetRenderState, 2, 19, see_through == 1 ? 5u : 2u); /* SRCBLEND: SRCALPHA, ONE */
    call(g_dev, D_SetRenderState, 2, 20, see_through == 1 ? 6u : see_through ? 2u : 1u); /* DESTBLEND: INVSRCALPHA, ONE (2: added), ZERO */
    call(g_dev, D_SetRenderState, 2, 14, (uint32_t)zwrite);
    call(g_dev, D_SetStreamSource, 3, 0, vb, 16);
    call(g_dev, D_DrawPrimitive, 3, 5, 0, 2);
}

/* A level sheet of a water model an effect slides past a ride, drawn round the camera: made VanaCore's water in a ride's zone, the
 * whole of it, and a tree's sheet in front of it, which writes no depth, stays in front. Laid at the scene's end the water went
 * over the tree. With VanaCore's water off the sheet is the game's own. A sheet waiting far off to the side is no sea: nothing is
 * laid where the ride is. The land beside it is mirrored in it, wherever the corner is its draw begins at. */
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
    float slid[16] = { c, 0, -s, 0, 0, 1, 0, 0, s, 0, c, 0, 30.0f, 8.0f, -20.0f, 1 };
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
    for (int on = 0; on < 3; ++on) /* (2: on, the sheet away) */
    {
        ws.enabled = on > 0, d3d8_set_water(&ws);
        slid[12] = on == 2 ? 120000.0f : 30.0f;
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
            if (on == 2)
                CHECK(right == 0, "ride's sea away (frame %d): %06x (want nothing)", frame, right);
            else if (on)
                CHECK(right != 0x00FF00 && right != 0, "ride's sea (frame %d): %06x (want VanaCore's water)", frame, right);
            else
                CHECK(right == 0x00FF00, "ride's sea (water off, frame %d): %06x (want the game's own sheet, 00ff00)", frame, right);
        }
    }
    /* a shore 40 ahead, one draw whose first corner is 700 off to the side, past the mirror's reach: it's in the water all the same */
    const float shore[4][3] = { { -700, 8, -40 }, { 30, 8, -40 }, { -700, -90, -40 }, { 30, -90, -40 } };
    const uint32_t shore_vb = ride_buffer(shore, 0xFFFF0000u, 0);
    ws.enabled = 1, ws.mirror = ws.mirror_night = 2.0f, ws.mirror_scale = 0.5f, ws.mirror_reach = 300.0f, ws.shine = 1.0f;
    d3d8_set_water(&ws), slid[12] = 30.0f;
    const float fog[2] = { 3000.0f, 5000.0f };
    memcpy(GUEST_PTR(m), fog, 8), call(g_dev, D_SetRenderState, 2, 36, rd32(m)), call(g_dev, D_SetRenderState, 2, 37, rd32(m + 4)); /* FOGSTART, FOGEND */
    call(g_dev, D_SetRenderState, 2, 28, 1), call(g_dev, D_SetRenderState, 2, 35, 3); /* FOGENABLE (the world's), FOGTABLEMODE linear */
    uint32_t red = 0;
    for (int frame = 0; frame < 40 && red < 0x30; ++frame) /* (its pipelines are built meanwhile) */
    {
        call(g_dev, D_BeginScene, 0);
        call(g_dev, D_SetRenderTarget, 2, surf, depth);
        clear(0xFF000000u);
        ride_draw(deck_vb, id, view, 0, 1, 0);
        ride_draw(shore_vb, tree_at, turn, 1, 1, 0);
        ride_draw(sea_vb, slid, turn, 1, 1, 0);
        ride_draw(tree_vb, tree_at, turn, 1, 0, 1);
        call(g_dev, D_EndScene, 0);
        call(g_dev, D_SetRenderTarget, 2, g_bb, 0);
        call(g_dev, D_Present, 4, 0, 0, 0, 0);
        call(surf, S_LockRect, 3, lr, 0, 0x10 /* READONLY */);
        red = (rd32(rd32(lr + 4) + (H / 2) * rd32(lr) + 4 * 22) >> 16) & 0xFF;
        call(surf, S_UnlockRect, 0);
        Sleep(5);
    }
    CHECK(red >= 0x30, "ride's sea: the shore's red in it %02x (want 30 or more)", red);
    call(g_dev, D_SetRenderState, 2, 28, 0), call(g_dev, D_SetRenderState, 2, 35, 0);
    ws.enabled = 0, d3d8_set_water(&ws);
    d3d8_set_moving_scenery(0);
    memcpy(GUEST_PTR(m), id, 64);
    call(g_dev, D_SetTransform, 2, 2, m), call(g_dev, D_SetTransform, 2, 3, m), call(g_dev, D_SetTransform, 2, 256, m);
    call(g_dev, D_SetRenderState, 2, 27, 0), call(g_dev, D_SetRenderState, 2, 14, 1), call(g_dev, D_SetRenderState, 2, 7, 0);
    call(g_dev, D_SetStreamSource, 3, 0, 0, 0);
    call(shore_vb, D_Release, 0), call(sea_vb, D_Release, 0), call(tree_vb, D_Release, 0), call(deck_vb, D_Release, 0);
    call(depth, S_Release, 0), call(surf, S_Release, 0), call(scene, D_Release, 0);
}

/* the turn of a camera looking along f (a unit long, not straight up or down), rolled by `roll`: its axes are the columns */
static void ride_look(float m[16], const float f[3], float roll)
{
    const float z[3] = { -f[0], -f[1], -f[2] }, len = sqrtf(z[0] * z[0] + z[2] * z[2]);
    const float x[3] = { z[2] / len, 0.0f, -z[0] / len };
    const float y[3] = { z[1] * x[2] - z[2] * x[1], z[2] * x[0] - z[0] * x[2], z[0] * x[1] - z[1] * x[0] };
    const float c = cosf(roll), s = sinf(roll);
    memset(m, 0, 64), m[15] = 1.0f;
    for (int r = 0; r < 3; ++r)
        m[r * 4] = x[r] * c + y[r] * s, m[r * 4 + 1] = y[r] * c - x[r] * s, m[r * 4 + 2] = z[r];
}

/* r = a b (4x4, by rows) */
static void ride_mul(float r[16], const float a[16], const float b[16])
{
    for (int i = 0; i < 16; ++i)
        r[i] = a[i & ~3] * b[i & 3] + a[(i & ~3) + 1] * b[4 + (i & 3)] + a[(i & ~3) + 2] * b[8 + (i & 3)] + a[(i & ~3) + 3] * b[12 + (i & 3)];
}

/* The sky turned with a ride's scenery (d3d8_ride_sky.h): a sun the game puts out to the right, 800 from the camera, is where the land's
 * turn has it from the frame after, whichever way the camera looks and rolls. The scenery is drawn as the game draws an effect,
 * with no view and the camera's turn in its world matrix, and the sun both that way and with a view of the camera's turn. The camera is
 * told by a piece of the zone's own, or with none in the picture (deck 0) by the view the game sets. Carriages with turns of their own
 * and more vertices than the land, but small, have no say. In any other zone the sun stays where the game put it. */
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
    const float flat[4][3] = { { -50, 0, -50 }, { 50, 0, -50 }, { -50, 0, 50 }, { 50, 0, 50 } };
    const float small[4][3] = { { -2, 0, -15 }, { 2, 0, -15 }, { -2, 0, 15 }, { 2, 0, 15 } };
    const float disc[4][3] = { { 0, -100, -100 }, { 0, 100, -100 }, { 0, -100, 100 }, { 0, 100, 100 } };
    const uint32_t land_vb = ride_buffer(flat, 0xFF00FF00u, 0), sun_vb = ride_buffer(disc, 0xFFFF0000u, 0), car_vb = ride_buffer(small, 0xFF0000FFu, 0);
    memcpy(GUEST_PTR(m), proj, 64), call(g_dev, D_SetTransform, 2, 3, m);
    call(g_dev, D_SetRenderState, 2, 137, 0), call(g_dev, D_SetRenderState, 2, 22, 1); /* LIGHTING, CULL none */
    call(g_dev, D_SetRenderState, 2, 7, 1), call(g_dev, D_SetRenderState, 2, 23, 4);   /* ZENABLE, ZFUNC LESSEQUAL */
    call(g_dev, D_SetRenderState, 2, 171, 1);                                          /* BLENDOP ADD */
    call(g_dev, D_SetTexture, 2, 0, 0);
    call(g_dev, D_SetTextureStageState, 3, 0, 1, 2 /* SELECTARG1 */), call(g_dev, D_SetTextureStageState, 3, 0, 2, 0 /* DIFFUSE */);
    call(g_dev, D_SetTextureStageState, 3, 0, 4, 2 /* ALPHAOP SELECTARG1 */), call(g_dev, D_SetTextureStageState, 3, 0, 5, 0);
    call(g_dev, D_SetVertexShader, 1, 0x42);
    /* the land's turn round the height and its tilt, the camera's roll; which way the sun is drawn; the zone's own piece there or not */
    static const struct { float turn, tilt, roll; int plain, deck, ride; } cases[] = {
        { 1.57f, 0.0f, 0.0f, 0, 1, 1 }, { 1.57f, 0.0f, 0.9f, 0, 1, 1 }, { 0.6f, 0.1f, 0.0f, 1, 1, 1 }, { 2.8f, -0.1f, 3.1f, 1, 0, 1 },
        { 4.0f, 0.1f, -1.2f, 0, 0, 1 }, { 1.57f, 0.0f, 0.0f, 0, 1, 0 },
    };
    for (unsigned k = 0; k < sizeof cases / sizeof cases[0]; ++k)
    {
        const float a = cases[k].turn, b = cases[k].tilt, eye[3] = { 30.0f, -5.0f, 12.0f };
        const float round[16] = { cosf(a), 0, -sinf(a), 0, 0, 1, 0, 0, sinf(a), 0, cosf(a), 0, 0, 0, 0, 1 };
        const float tilt[16] = { cosf(b), sinf(b), 0, 0, -sinf(b), cosf(b), 0, 0, 0, 0, 1, 0, 0, 0, 0, 1 };
        float land[16], car[16], cam[16], view[16], w[16], away[16];
        ride_mul(land, tilt, round); /* its first row: where the sun, at +x, goes */
        ride_look(cam, land, cases[k].roll);
        memcpy(view, cam, sizeof view);
        for (int c = 0; c < 3; ++c)
            view[12 + c] = -(eye[0] * cam[c] + eye[1] * cam[4 + c] + eye[2] * cam[8 + c]);
        memcpy(car, round, sizeof car), car[0] = -car[0], car[2] = -car[2], car[8] = -car[8], car[10] = -car[10];
        land[13] = 40.0f, car[13] = 44.0f; /* from the camera: under it */
        d3d8_set_moving_scenery(cases[k].ride ? 2 : 0); /* (2: its shadows off, which the sky has nothing to do with) */
        for (int frame = 0; frame < 4; ++frame)
        {
            call(g_dev, D_BeginScene, 0);
            call(g_dev, D_SetRenderTarget, 2, surf, depth);
            clear(0xFF000000u);
            memcpy(GUEST_PTR(m), view, 64), call(g_dev, D_SetTransform, 2, 2, m);
            call(g_dev, D_SetRenderState, 2, 28, 1), call(g_dev, D_SetRenderState, 2, 35, 3); /* FOGENABLE, FOGTABLEMODE linear */
            memcpy(away, id, sizeof away), away[12] = eye[0], away[13] = eye[1] + 50.0f, away[14] = eye[2];
            if (cases[k].deck)
                ride_draw(car_vb, away, view, 0, 1, 0);
            ride_mul(w, land, cam), ride_draw(land_vb, w, id, 1, 1, 0);
            ride_mul(w, car, cam), ride_draw(car_vb, w, id, 1, 1, 0), ride_draw(car_vb, w, id, 1, 1, 0);
            call(g_dev, D_SetRenderState, 2, 28, 0), call(g_dev, D_SetRenderState, 2, 35, 0);
            memcpy(away, id, sizeof away), away[12] = 800.0f, away[13] = away[14] = 0.0f;
            ride_mul(w, away, cam);
            memcpy(GUEST_PTR(m), cases[k].plain ? away : w, 64), call(g_dev, D_SetTransform, 2, 256, m);
            memcpy(GUEST_PTR(m), cases[k].plain ? cam : id, 64), call(g_dev, D_SetTransform, 2, 2, m);
            call(g_dev, D_SetRenderState, 2, 14, 0), call(g_dev, D_SetRenderState, 2, 20, 2); /* no depth write; DESTBLEND ONE */
            call(g_dev, D_SetStreamSource, 3, 0, sun_vb, 16);
            call(g_dev, D_DrawPrimitive, 3, 5, 0, 2);
            call(g_dev, D_EndScene, 0);
            call(g_dev, D_SetRenderTarget, 2, g_bb, 0);
            call(g_dev, D_Present, 4, 0, 0, 0, 0);
            call(surf, S_LockRect, 3, lr, 0, 0x10 /* READONLY */);
            const uint32_t mid = rd32(rd32(lr + 4) + (H / 2) * rd32(lr) + 4 * (W / 2)) & 0xFFFFFF;
            call(surf, S_UnlockRect, 0);
            if (!cases[k].ride || frame > 1)
                CHECK((mid >> 16 > 0x80) == cases[k].ride, "ride's sky (case %u, frame %d): %06x before the camera (want the sun %s)", k, frame, mid,
                    cases[k].ride ? "there" : "elsewhere");
        }
    }
    CHECK(!d3d8_sky_turned(), "ride's sky: turned still in a zone with no ride");
    memcpy(GUEST_PTR(m), id, 64);
    call(g_dev, D_SetTransform, 2, 2, m), call(g_dev, D_SetTransform, 2, 3, m), call(g_dev, D_SetTransform, 2, 256, m);
    call(g_dev, D_SetRenderState, 2, 27, 0), call(g_dev, D_SetRenderState, 2, 14, 1), call(g_dev, D_SetRenderState, 2, 7, 0);
    call(g_dev, D_SetStreamSource, 3, 0, 0, 0);
    call(land_vb, D_Release, 0), call(sun_vb, D_Release, 0), call(car_vb, D_Release, 0);
    call(depth, S_Release, 0), call(surf, S_Release, 0), call(scene, D_Release, 0);
}

/* A tunnel's walls for the camera (ride_walls.h): a packed model that brings them, drawn as the game draws an effect, stops a way from
 * inside it where its wall is in the world, and one from outside nowhere; not drawn for a few Presents, or let go, it stops nothing */
static void test_ride_walls(void)
{
    enum { RINGS = 3, ROUND = 4, WALLS = 8 + RINGS * ROUND * 12, SIZE = 20 * PACKED_STRIDE };
    static const float side[ROUND][2] = { { 5, 5 }, { 5, -5 }, { -5, -5 }, { -5, 5 } }; /* (facing out) */
    static uint8_t bytes[SIZE];
    const uint32_t n[2] = { RINGS, ROUND };
    PackedHead h;
    memset(bytes, 0, sizeof bytes);
    packed_quad(bytes);
    memcpy(&h, bytes, sizeof h), h.walls = WALLS, memcpy(bytes, &h, sizeof h);
    uint8_t* to = bytes + ((sizeof h + h.packed + 3u) & ~3u);
    memcpy(to, n, sizeof n), to += sizeof n;
    for (int r = 0; r < RINGS; ++r)
        for (int k = 0; k < ROUND; ++k, to += 12)
        {
            const float at[3] = { side[k][0], side[k][1], -20.0f + 20.0f * (float)r };
            memcpy(to, at, sizeof at);
        }
    call(g_dev, D_CreateVertexBuffer, 5, SIZE, 0x8, 0x152, 1, g_out);
    const uint32_t vb = rd32(g_out), m = galloc(64);
    packed_fill(vb, bytes, sizeof bytes);
    const float id[16] = { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1 };
    const float a = 0.7f, eye[3] = { 30.0f, -5.0f, 12.0f }, stand[3] = { 28.0f, -3.0f, 9.0f }, look[3] = { 0.6f, 0.0f, 0.8f };
    const float turn[9] = { cosf(a), 0, -sinf(a), 0, 1, 0, sinf(a), 0, cosf(a) };
    float cam[16], view[16], land[16] = { turn[0], turn[1], turn[2], 0, turn[3], turn[4], turn[5], 0, turn[6], turn[7], turn[8], 0, 0, 0, 0, 1 }, w[16];
    ride_look(cam, look, 0.4f);
    memcpy(view, cam, sizeof view);
    for (int c = 0; c < 3; ++c)
        view[12 + c] = -(eye[0] * cam[c] + eye[1] * cam[4 + c] + eye[2] * cam[8 + c]), land[12 + c] = stand[c] - eye[c];
    ride_mul(w, land, cam);
    static const float way[3][2][3] = { { { 1, 0, 0 }, { 9, 3, 2 } }, { { 9, 0, 0 }, { 1, 0, 0 } }, { { 1, 0, 0 }, { 4, 0, 30 } } }; /* out, in, out of its end */
    float from[3][3], end[3][3], share = 0.0f;
    for (int i = 0; i < 3; ++i)
        for (int c = 0; c < 3; ++c)
        {
            from[i][c] = stand[c], end[i][c] = stand[c];
            for (int r = 0; r < 3; ++r)
                from[i][c] += way[i][0][r] * turn[3 * r + c], end[i][c] += way[i][1][r] * turn[3 * r + c];
        }
    d3d8_set_moving_scenery(2);
    call(g_dev, D_BeginScene, 0);
    memcpy(GUEST_PTR(m), view, 64), call(g_dev, D_SetTransform, 2, 2, m); /* (the camera's, which the game sets each frame) */
    memcpy(GUEST_PTR(m), id, 64), call(g_dev, D_SetTransform, 2, 2, m), call(g_dev, D_SetTransform, 2, 3, m);
    memcpy(GUEST_PTR(m), w, 64), call(g_dev, D_SetTransform, 2, 256, m);
    call(g_dev, D_SetVertexShader, 1, 0x152);
    call(g_dev, D_SetStreamSource, 3, 0, vb, PACKED_STRIDE);
    call(g_dev, D_DrawPrimitive, 3, 4, 0, SIZE / PACKED_STRIDE / 3);
    call(g_dev, D_EndScene, 0);
    d3d8_fe_sync(); /* (fethread: the draw made by now) */
    const int met = d3d8_ride_wall(from[0], end[0], &share);
    CHECK(met && fabsf(share - 0.5f) < 0.001f, "a ride's tunnel: its wall %s at %f of the way (want 0.5)", met ? "met" : "not met", share);
    CHECK(!d3d8_ride_wall(from[1], end[1], &share), "a ride's tunnel: its wall met from outside, at %f", share);
    CHECK(!d3d8_ride_wall(from[2], end[2], &share), "a ride's tunnel: a wall met out of its open end, at %f", share);
    for (int i = 0; i < 4; ++i)
        call(g_dev, D_Present, 4, 0, 0, 0, 0);
    d3d8_fe_sync();
    CHECK(!d3d8_ride_wall(from[0], end[0], &share), "a ride's tunnel: its wall still there when it's drawn no more");
    d3d8_set_moving_scenery(0);
    for (int i = 0; i < 3; ++i)
        memcpy(GUEST_PTR(m), id, 64), call(g_dev, D_SetTransform, 2, i ? i + 1 : 256, m);
    call(g_dev, D_SetStreamSource, 3, 0, 0, 0);
    call(vb, D_Release, 0);
}

/* A ride's trees in the scene's depth (d3d8_ride_trees.h): the game draws a see-through sheet an effect moves before the land behind
 * it when it is far, and with no depth of its own the land went over it. A solid sheet stays in front; one as faint as window glass
 * doesn't hold anything back, and in any other zone nothing changes. */
static void test_ride_trees(void)
{
    call(g_dev, D_CreateTexture, 7, W, H, 1, 1 /* RENDERTARGET */, 22, 0, g_out);
    const uint32_t scene = rd32(g_out);
    call(scene, T_GetSurfaceLevel, 2, 0, g_out);
    const uint32_t surf = rd32(g_out);
    call(g_dev, 26 /* CreateDepthStencilSurface */, 5, W, H, 75 /* D24S8 */, 0, g_out);
    const uint32_t depth = rd32(g_out), m = galloc(64), lr = galloc(8);
    call(g_dev, D_CreateTexture, 7, 4, 4, 1, 0, 21, 1, g_out);
    const uint32_t tex = rd32(g_out);
    const float n = 0.1f, f = 2000.0f;
    const float proj[16] = { 2, 0, 0, 0, 0, 2, 0, 0, 0, 0, f / (n - f), -1, 0, 0, n * f / (n - f), 0 };
    const float id[16] = { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1 };
    const float wall[4][3] = { { -50, -50, 0 }, { 50, -50, 0 }, { -50, 50, 0 }, { 50, 50, 0 } };
    const uint32_t land_vb = ride_buffer(wall, 0xFF00FF00u, 0), leaf_vb = ride_buffer(wall, 0xFFFF0000u, 0), pane_vb = ride_buffer(wall, 0x40FF0000u, 0);
    memcpy(GUEST_PTR(m), proj, 64), call(g_dev, D_SetTransform, 2, 3, m);
    call(g_dev, D_SetRenderState, 2, 22, 1), call(g_dev, D_SetRenderState, 2, 7, 1); /* CULL none, ZENABLE */
    call(g_dev, D_SetRenderState, 2, 23, 4), call(g_dev, D_SetRenderState, 2, 171, 1); /* ZFUNC LESSEQUAL, BLENDOP ADD */
    call(g_dev, D_SetTexture, 2, 0, tex);
    call(g_dev, D_SetTextureStageState, 3, 0, 1, 2 /* SELECTARG1 */), call(g_dev, D_SetTextureStageState, 3, 0, 2, 0 /* DIFFUSE */);
    call(g_dev, D_SetTextureStageState, 3, 0, 4, 2 /* ALPHAOP SELECTARG1 */), call(g_dev, D_SetTextureStageState, 3, 0, 5, 0);
    call(g_dev, D_SetVertexShader, 1, 0x42);
    const float fog[2] = { 1e5f, 1e6f }; /* past it all: the states' own 0 and 1 fog the land black */
    memcpy(GUEST_PTR(m), fog, 8), call(g_dev, D_SetRenderState, 2, 36, rd32(m)), call(g_dev, D_SetRenderState, 2, 37, rd32(m + 4)); /* FOGSTART, FOGEND */
    static const struct { int ride, pane, land; } cases[] = { { 2, 0, 0 }, { 1, 0, 0 }, { 2, 1, 1 }, { 0, 0, 1 } }; /* land: it goes over the sheet */
    for (unsigned k = 0; k < sizeof cases / sizeof cases[0]; ++k)
    {
        float at[16];
        memcpy(at, id, sizeof at);
        d3d8_set_moving_scenery(cases[k].ride);
        call(g_dev, D_BeginScene, 0);
        call(g_dev, D_SetRenderTarget, 2, surf, depth);
        clear(0xFF000000u);
        call(g_dev, D_SetRenderState, 2, 28, 1), call(g_dev, D_SetRenderState, 2, 35, 3); /* FOGENABLE, FOGTABLEMODE linear */
        call(g_dev, D_SetRenderState, 2, 137, 1); /* LIGHTING: a tree is lit */
        at[14] = -600.0f, ride_draw(land_vb, at, id, 1, 1, 0); /* (the scene's own first draw, far behind) */
        at[14] = -10.0f, ride_draw(cases[k].pane ? pane_vb : leaf_vb, at, id, 1, 0, 1);
        call(g_dev, D_SetRenderState, 2, 137, 0);
        at[14] = -20.0f, ride_draw(land_vb, at, id, 1, 1, 0);
        call(g_dev, D_SetRenderState, 2, 28, 0), call(g_dev, D_SetRenderState, 2, 35, 0);
        call(g_dev, D_EndScene, 0);
        call(g_dev, D_SetRenderTarget, 2, g_bb, 0);
        call(g_dev, D_Present, 4, 0, 0, 0, 0);
        call(surf, S_LockRect, 3, lr, 0, 0x10 /* READONLY */);
        const uint32_t mid = rd32(rd32(lr + 4) + (H / 2) * rd32(lr) + 4 * (W / 2)) & 0xFFFFFF;
        call(surf, S_UnlockRect, 0);
        CHECK(((mid >> 8 & 0xFF) > 0x80) == cases[k].land, "ride's trees (case %u): %06x (want %s)", k, mid,
            cases[k].land ? "the land drawn after" : "the tree before it");
    }
    d3d8_set_moving_scenery(0);
    call(g_dev, D_SetRenderState, 2, 36, 0), call(g_dev, D_SetRenderState, 2, 37, 0x3F800000u);
    memcpy(GUEST_PTR(m), id, 64);
    call(g_dev, D_SetTransform, 2, 2, m), call(g_dev, D_SetTransform, 2, 3, m), call(g_dev, D_SetTransform, 2, 256, m);
    call(g_dev, D_SetRenderState, 2, 27, 0), call(g_dev, D_SetRenderState, 2, 14, 1), call(g_dev, D_SetRenderState, 2, 7, 0);
    call(g_dev, D_SetTexture, 2, 0, 0), call(g_dev, D_SetStreamSource, 3, 0, 0, 0);
    call(land_vb, D_Release, 0), call(leaf_vb, D_Release, 0), call(pane_vb, D_Release, 0), call(tex, D_Release, 0);
    call(depth, S_Release, 0), call(surf, S_Release, 0), call(scene, D_Release, 0);
}

/* A ride's lamplight painted on its floors (d3d8_casters.h ride_light_sheet): a sheet of light added over a platform is no light for
 * what stands by it (el 4 in the draw log); a flame's small one is still one, and so is the sheet in a zone that isn't a ride. */
static void test_ride_light(void)
{
    static const char path[] = "build\\ride_light.txt", go[] = "build\\ride_light.txt.go";
    call(g_dev, D_CreateTexture, 7, W, H, 1, 1 /* RENDERTARGET */, 22, 0, g_out);
    const uint32_t scene = rd32(g_out);
    call(scene, T_GetSurfaceLevel, 2, 0, g_out);
    const uint32_t surf = rd32(g_out);
    call(g_dev, 26 /* CreateDepthStencilSurface */, 5, W, H, 75 /* D24S8 */, 0, g_out);
    const uint32_t depth = rd32(g_out), m = galloc(64);
    const float n = 0.1f, f = 2000.0f;
    const float proj[16] = { 2, 0, 0, 0, 0, 2, 0, 0, 0, 0, f / (n - f), -1, 0, 0, n * f / (n - f), 0 };
    float at[16] = { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1 };
    const float id[16] = { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1 };
    const float wide[4][3] = { { -20, -20, 0 }, { 20, -20, 0 }, { -20, 20, 0 }, { 20, 20, 0 } };
    const float small[4][3] = { { -1, -1, 0 }, { 1, -1, 0 }, { -1, 1, 0 }, { 1, 1, 0 } };
    const uint32_t wide_vb = ride_buffer(wide, 0xFF402010u, 0), small_vb = ride_buffer(small, 0xFF402010u, 0);
    memcpy(GUEST_PTR(m), proj, 64), call(g_dev, D_SetTransform, 2, 3, m);
    call(g_dev, D_SetRenderState, 2, 137, 0), call(g_dev, D_SetRenderState, 2, 22, 1); /* LIGHTING, CULL none */
    call(g_dev, D_SetRenderState, 2, 7, 1), call(g_dev, D_SetRenderState, 2, 171, 1);  /* ZENABLE, BLENDOP ADD */
    call(g_dev, D_SetTexture, 2, 0, 0), call(g_dev, D_SetVertexShader, 1, 0x42);
    static const struct { int ride, small, none; } cases[] = { { 2, 0, 1 }, { 1, 0, 1 }, { 2, 1, 0 }, { 0, 0, 0 } }; /* none: no light of its own */
    d3d8_set_drawlog(path);
    for (unsigned k = 0; k < sizeof cases / sizeof cases[0]; ++k)
    {
        d3d8_set_moving_scenery(cases[k].ride);
        FILE* file = fopen(go, "w");
        if (file)
            fclose(file);
        for (int frame = 0; frame < 2; ++frame) /* (the second one is written down) */
        {
            call(g_dev, D_BeginScene, 0);
            call(g_dev, D_SetRenderTarget, 2, surf, depth);
            clear(0xFF000000u);
            at[14] = -600.0f, ride_draw(wide_vb, at, id, 0, 1, 0);
            at[14] = -30.0f, ride_draw(cases[k].small ? small_vb : wide_vb, at, id, 1, 0, 2);
            call(g_dev, D_EndScene, 0);
            call(g_dev, D_SetRenderTarget, 2, g_bb, 0);
            call(g_dev, D_Present, 4, 0, 0, 0, 0);
        }
        int draws = 0, none = 0;
        char line[2048];
        file = fopen(path, "r");
        while (file && fgets(line, sizeof line, file))
            draws += line[0] == '#', none += line[0] == '#' && strstr(line, " el 4") != NULL;
        if (file)
            fclose(file);
        CHECK(draws >= 2, "ride's lamplight (case %u): %d draws in the log (want 2)", k, draws);
        CHECK(none == cases[k].none, "ride's lamplight (case %u): %d sheets that are no light (want %d)", k, none, cases[k].none);
    }
    d3d8_set_drawlog(NULL);
    remove(path), remove(go);
    d3d8_set_moving_scenery(0);
    memcpy(GUEST_PTR(m), id, 64);
    call(g_dev, D_SetTransform, 2, 2, m), call(g_dev, D_SetTransform, 2, 3, m), call(g_dev, D_SetTransform, 2, 256, m);
    call(g_dev, D_SetRenderState, 2, 27, 0), call(g_dev, D_SetRenderState, 2, 14, 1), call(g_dev, D_SetRenderState, 2, 7, 0);
    call(g_dev, D_SetStreamSource, 3, 0, 0, 0);
    call(wide_vb, D_Release, 0), call(small_vb, D_Release, 0);
    call(depth, S_Release, 0), call(surf, S_Release, 0), call(scene, D_Release, 0);
}
