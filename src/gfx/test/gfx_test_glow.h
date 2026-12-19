/* The tests of VanaCore's glow round avatars and trusts (gfx_glow, gfx_glow_over_grass): gfx_test.c includes this, after its
 * helpers. It is no file of its own. */
#pragma once

/* VanaCore's glow (gfx_glow): a character's picture - a 1024 target, transparent but for a solid white square in
 * its middle - glowed onto the scene (128x128) in an orange tint: lit over the square, a fading orange just
 * outside it, nothing farther out, and the orange red's, not blue's */
static void test_scene_glow(void)
{
    fx_only(NULL, 0);
    GfxTex* pic = gfx_tex_create(GFX_TEX_2D, 21, 1024, 1024, 1, GFX_USE_RT);
    static const uint32_t pvp[6] = { 0, 0, 1024, 1024, 0, 0x3F800000u };
    gfx_set_targets(pic, 0, 0, NULL);
    gfx_clear(0, NULL, 1, 0x00000000u, 1.0f, 0, pvp);
    const int32_t square[4] = { 448, 448, 576, 576 };
    gfx_clear(1, square, 1, 0xFFFFFFFFu, 1.0f, 0, pvp);
    gfx_set_targets(g_srt, 0, 0, g_sds);
    gfx_clear(0, NULL, 3, 0xFF000000u, 1.0f, 0, SVP);
    const float tint[4] = { 1.0f, 0.5f, 0.0f, 1.5f };
    gfx_glow(pic, tint, NULL);
    gfx_tex_read(g_srt, 0, 0, g_spx, SS * 4);
    /* the square spans 56..72 at this size */
    uint32_t in = spx(64, 64, 16), near_r = spx(73, 64, 16), near_b = spx(73, 64, 0), far = spx(90, 64, 16);
    CHECK(in >= 200, "glow: over the square %u (want lit)", in);
    CHECK(near_r >= 15 && near_r < in && near_b <= 5, "glow: just outside it red %u, blue %u (want a fading orange)", near_r, near_b);
    CHECK(far <= 5, "glow: far from it %u (want none)", far);
    /* ... then VanaCore's grass drawn over it (a green patch over the square's lower part, nearer than the scene's depth, after the
     * depth before it was kept) and the glow laid again over it (gfx_glow_over_grass): lit again over the square and orange beside
     * it on the grass, the grass far from it green, and what the grass doesn't cover glowed once, as before */
    gfx_scene_world_depth(g_sds);
    const int32_t grass[4] = { 40, 66, 100, 80 };
    gfx_clear(1, grass, 3, 0xFF00C000u, 0.5f, 0, SVP);
    gfx_glow_over_grass(g_srt, g_sds, NULL);
    gfx_tex_read(g_srt, 0, 0, g_spx, SS * 4);
    const uint32_t g_in = spx(64, 69, 16), g_near = spx(73, 69, 16), g_far = spx(95, 76, 16), g_far_g = spx(95, 76, 8);
    CHECK(g_in >= 150, "glow over the grass: over the square %u (want lit again, not the grass's green)", g_in);
    CHECK(g_near >= 10, "glow over the grass: just outside the square %u (want its orange over the grass)", g_near);
    CHECK(g_far <= 5 && g_far_g >= 150, "glow over the grass: far from it red %u, green %u (want the grass alone)", g_far, g_far_g);
    const uint32_t still = spx(73, 64, 16);
    CHECK(still + 2 >= near_r && still <= near_r + 2, "glow over the grass: beside the square off the grass %u (want %u, as before)", still,
        near_r);
    gfx_present(NULL);
    gfx_tex_destroy(pic);
}

/* ... and on grass in front of what glows: none. The body starts 10 units off, its middle 12 (gfx_glow's away); one patch of grass
 * is 2 off and one 20 (a depth is 1 less 1 over the distance: lens) */
static void test_scene_glow_grass_front(void)
{
    fx_only(NULL, 0);
    GfxTex* pic = gfx_tex_create(GFX_TEX_2D, 21, 1024, 1024, 1, GFX_USE_RT);
    static const uint32_t pvp[6] = { 0, 0, 1024, 1024, 0, 0x3F800000u };
    gfx_set_targets(pic, 0, 0, NULL);
    gfx_clear(0, NULL, 1, 0x00000000u, 1.0f, 0, pvp);
    const int32_t square[4] = { 448, 448, 576, 576 };
    gfx_clear(1, square, 1, 0xFFFFFFFFu, 1.0f, 0, pvp);
    gfx_set_targets(g_srt, 0, 0, g_sds);
    gfx_clear(0, NULL, 3, 0xFF000000u, 1.0f, 0, SVP);
    const float tint[4] = { 1.0f, 0.5f, 0.0f, 1.5f }, away[2] = { 10.0f, 12.0f }, lens[4] = { 1.0f, -1.0f, 0.0f, 1.0f };
    gfx_glow(pic, tint, away);
    gfx_scene_world_depth(g_sds);
    const int32_t front[4] = { 40, 56, 100, 63 }, behind[4] = { 40, 65, 100, 72 };
    gfx_clear(1, front, 3, 0xFF00C000u, 0.5f, 0, SVP);
    gfx_clear(1, behind, 3, 0xFF00C000u, 0.95f, 0, SVP);
    gfx_glow_over_grass(g_srt, g_sds, lens);
    gfx_tex_read(g_srt, 0, 0, g_spx, SS * 4);
    const uint32_t f = spx(64, 60, 16), fg = spx(64, 60, 8), b = spx(64, 69, 16);
    CHECK(f <= 5 && fg >= 150, "glow behind the grass: red %u, green %u on the grass in front of it (want the grass alone)", f, fg);
    CHECK(b >= 150, "glow before the grass: red %u on the grass behind it (want lit)", b);
    gfx_present(NULL);
    gfx_tex_destroy(pic);
}
