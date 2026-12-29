/* The test of a ride's moving scenery in the sun's shadows (GfxDraw.mover without sought): gfx_test.c includes this, after its
 * helpers. It is no file of its own. */
#pragma once

/* a quad from the buffer b, which the game keeps: a post (sought 0) or a piece of the zone from the caster pass (sought 2) */
static void ride_quad(GfxBuf* b, int mover, int caster, int sought, float alpha)
{
    GfxDraw d;
    defaults(&d);
    memcpy(d.u.wvp, g_sproj, 64);
    if (sought)
        identity(d.u.wvp); /* (in world space) */
    d.u.vp[2] = d.u.vp[3] = SS;
    memcpy(d.vp, SVP, sizeof SVP);
    d.vs.el[0] = (GfxElem){ 1, 0, GFX_FLOAT3, 0 };
    d.u.stride[0] = 12;
    d.fs.st[0] = (GfxStage){ 2, 3, 1, 1, 2, 3, 1, 1, 1, 0, 0, 2 }; /* SELECTARG1(TFACTOR), the alpha too */
    d.u.tfactor[3] = alpha;
    d.u.params[1] = 128.0f;
    d.pipe.blend = 1, d.pipe.op = 1; /* as the game draws an effect's model: ONE, ZERO, or by its alpha, writing no depth */
    d.pipe.src = mover == 2 ? 5 : 2, d.pipe.dst = mover == 2 ? 6 : 1;
    d.depth.zenable = 1, d.depth.zwrite = mover != 2, d.depth.zfunc = 4;
    d.caster = (uint8_t)caster, d.mover = (uint8_t)mover, d.sought = (uint8_t)sought, d.piece = sought ? 77 : 0;
    d.buf[0] = b, d.size[0] = 48;
    d.prim = GFX_TRIANGLESTRIP, d.count = 2;
    gfx_draw(&d);
}

/* While the caster pass draws the zone (its own draws alone cast then, sun_pass_only), a post from a kept buffer casts when it's a
 * ride's: a solid one, and a see-through sheet where it's solid enough; a pane of glass doesn't, nor the zone's own draw of a post
 * (the pass has it). None is kept: the frame it isn't drawn its shadow is gone. */
static void test_scene_ride(void)
{
    static const struct { const char* what; int mover, caster; float alpha; int shaded, needs_pass; } T[] = {
        { "a solid one", 1, 1, 1.0f, 1, 0 }, { "none drawn after it", 0, 0, 0.0f, 0, 0 },
        { "a tree's sheet", 2, 0, 1.0f, 1, 0 }, { "none drawn after that", 0, 0, 0.0f, 0, 0 },
        { "a pane of glass", 2, 0, 0.36f, 0, 0 }, { "the zone's own", 0, 1, 1.0f, 0, 1 },
    };
    const float beyond[3] = { 0, 0.5f, 1 };
    float post[4][3] = { { -1, 0, -10 }, { 1, 0, -10 }, { -1, -3, -10 }, { 1, -3, -10 } };
    float away[4][3] = { { 90, 0, -10 }, { 91, 0, -10 }, { 90, -3, -10 }, { 91, -3, -10 } };
    GfxBuf *b = gfx_buf_create(sizeof post), *z = gfx_buf_create(sizeof away);
    gfx_buf_upload(b, post, sizeof post), gfx_buf_upload(z, away, sizeof away);
    gfx_fx_set("sun_casters", 0.0f);
    gfx_fx_set("temporal", 0.0f);
    const int pass = !gfx_selected_d3d11(); /* (Direct3D 11 has no caster pass: it drops its draws) */
    for (size_t i = 0; i < sizeof T / sizeof T[0]; ++i)
    {
        if (T[i].needs_pass && !pass)
            continue;
        fx_only("sun", 1.0f);
        scene_begin(1, 0xFF000000u);
        float floor[4][3] = { { -8, -3, 30 }, { 8, -3, 30 }, { -8, -3, 0.6f }, { 8, -3, 0.6f } };
        scene_quad(floor, 0xFFFFFFFFu);
        ride_quad(z, 0, 1, 2, 1.0f);
        if (T[i].alpha > 0.0f)
            ride_quad(b, T[i].mover, T[i].caster, 0, T[i].alpha);
        scene_end(beyond, 0);
        const uint32_t before = spx(64, 91, 0), beside = spx(100, 91, 0);
        CHECK(beside >= 245, "ride (%s): open floor %u (want lit)", T[i].what, beside);
        CHECK(T[i].shaded ? before <= 160 : before >= 245, "ride (%s): the floor before it %u (want %s)", T[i].what, before,
            T[i].shaded ? "shaded" : "lit");
        gfx_present(NULL);
    }
    gfx_fx_set("sun_casters", 1.0f); /* as the tests after this had it */
    gfx_fx_set("temporal", 0.85f);
    gfx_buf_destroy(b), gfx_buf_destroy(z);
}
