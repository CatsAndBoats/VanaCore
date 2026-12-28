/* Footprints (vana.world.footprints; core\footprints.cpp says where each one lies and how old it is): an include unit of
 * d3d8_weapon_fx.h, after d3d8_weapon_motes.h. It uses their statics and is no file of its own.
 *
 * A print comes as triangles already cut to the ground it's on. Painted ones are laid into the world at the scene's end, before its
 * effects, so shadows fall on them; ones of light after the effects, and into the weapons' glow's picture. Their pictures are made
 * here, once each, or are a player's own (d3d8_print_picture). */
#pragma once

#define WFX_PRINTS 8192 /* the most triangles a frame */
#define WFX_PRINT_SIZE ((uint32_t)VANACORE_GFX_PRINT_SIZE)
#define WFX_PRINT_MIPS 7u

static struct
{
    float tri[WFX_PRINTS][VANACORE_GFX_PRINT_FLOATS];
    uint32_t n;
    GfxTex* tex[VANACORE_GFX_PRINTS + VANACORE_GFX_PRINTS_OWN];
    uint32_t* own[VANACORE_GFX_PRINTS_OWN]; /* a player's pictures, WFX_PRINT_SIZE square, 0xAARRGGBB */
} g_wprint;

void d3d8_prints(const float* prints, uint32_t count)
{
    const uint32_t room = WFX_PRINTS - g_wprint.n;
    count = count < room ? count : room;
    memcpy(g_wprint.tri[g_wprint.n], prints, count * sizeof g_wprint.tri[0]);
    g_wprint.n += count;
}

static uint32_t* wfx_prints(void) { return &g_wprint.n; }
static float wfx_prints_most(void)
{
    float most = 0.0f;
    for (uint32_t i = 0; i < g_wprint.n; ++i)
        most = gfx_maxf(most, g_wprint.tri[i][17]);
    return most;
}

/* ---- the pictures ----
 * Each says how far a place is from its edge, inside below 0: x -0.5 to 0.5, the big toe's side below 0; y -0.5 at the heel to 0.5 */

static float wfx_oval(float x, float y, float cx, float cy, float rx, float ry, float turn)
{
    const float cs = cosf(turn), sn = sinf(turn), dx = x - cx, dy = y - cy;
    const float u = (dx * cs + dy * sn) / rx, v = (dy * cs - dx * sn) / ry, d = sqrtf(u * u + v * v);
    const float slope = sqrtf(u * u / (rx * rx) + v * v / (ry * ry));
    return slope > 1e-4f ? (d - 1.0f) * d / slope : -gfx_minf(rx, ry);
}
/* A stroke from a to b, as wide as r0 at one end and r1 at the other */
static float wfx_stroke(float x, float y, float ax, float ay, float bx, float by, float r0, float r1)
{
    const float dx = bx - ax, dy = by - ay, t = saturate_f(((x - ax) * dx + (y - ay) * dy) / (dx * dx + dy * dy));
    return wfx_dist(x - ax - dx * t, y - ay - dy * t) - r0 - (r1 - r0) * t;
}
/* Two made one, their join rounded */
static float wfx_join(float a, float b, float soft)
{
    const float k = gfx_maxf(soft - fabsf(a - b), 0.0f) / soft;
    return gfx_minf(a, b) - k * k * soft * 0.25f;
}
static float wfx_print_boot(float x, float y)
{
    const float sole = wfx_join(wfx_oval(x, y, 0.005f, 0.17f, 0.158f, 0.275f, 0.08f), wfx_oval(x, y, 0.02f, -0.10f, 0.085f, 0.20f, 0.0f), 0.10f);
    const float heel = wfx_join(wfx_oval(x, y, 0.012f, -0.335f, 0.125f, 0.135f, 0.0f), wfx_oval(x, y, 0.012f, -0.27f, 0.110f, 0.07f, 0.0f), 0.05f);
    const float step = fabsf(y + 0.215f) - 0.014f; /* the gap before the heel */
    /* its tread: chevrons, and a rim round them */
    const float cell = (y + fabsf(x - 0.005f) * 0.55f) * 15.0f, bar = (0.27f - fabsf(cell - floorf(cell) - 0.5f)) / 15.0f;
    const float all = y > -0.215f ? sole : heel, inside = gfx_maxf(all + 0.030f, bar);
    return gfx_maxf(gfx_maxf(all, -step), -inside);
}
static float wfx_print_foot(float x, float y)
{
    float d = wfx_join(wfx_oval(x, y, 0.0f, 0.12f, 0.150f, 0.135f, -0.35f), wfx_oval(x, y, 0.052f, -0.10f, 0.084f, 0.24f, 0.05f), 0.12f);
    d = wfx_join(d, wfx_oval(x, y, 0.022f, -0.335f, 0.098f, 0.125f, 0.0f), 0.12f);
    d = gfx_minf(d, wfx_oval(x, y, -0.105f, 0.350f, 0.062f, 0.084f, 0.05f));
    d = gfx_minf(d, wfx_oval(x, y, -0.010f, 0.368f, 0.040f, 0.054f, 0.0f));
    d = gfx_minf(d, wfx_oval(x, y, 0.066f, 0.336f, 0.036f, 0.048f, -0.1f));
    d = gfx_minf(d, wfx_oval(x, y, 0.130f, 0.284f, 0.033f, 0.043f, -0.2f));
    return gfx_minf(d, wfx_oval(x, y, 0.176f, 0.218f, 0.029f, 0.038f, -0.3f));
}
static float wfx_print_paw(float x, float y)
{
    const float at = fabsf(x);
    float d = wfx_join(wfx_oval(at, y, 0.0f, -0.10f, 0.155f, 0.135f, 0.0f), wfx_oval(at, y, 0.115f, -0.20f, 0.090f, 0.085f, 0.3f), 0.08f);
    d = gfx_maxf(d, 0.045f - wfx_dist(x, (y + 0.315f)));
    d = gfx_minf(d, wfx_oval(at, y, 0.098f, 0.225f, 0.073f, 0.112f, -0.10f));
    return gfx_minf(d, wfx_oval(at, y, 0.268f, 0.055f, 0.066f, 0.100f, 0.40f));
}
/* A bird's: three long toes and one behind, each of its joints a little wider, with a claw */
static float wfx_print_bird(float x, float y)
{
    static const float TOE[4][3] = { { 0.0f, 0.60f, 0.050f }, { 0.72f, 0.50f, 0.046f }, { -0.72f, 0.50f, 0.046f }, { 3.02f, 0.235f, 0.040f } };
    float d = wfx_oval(x, y, 0.0f, -0.18f, 0.070f, 0.066f, 0.0f);
    for (int i = 0; i < 4; ++i)
    {
        const float sn = sinf(TOE[i][0]), cs = cosf(TOE[i][0]), across = x * cs - (y + 0.18f) * sn, along = x * sn + (y + 0.18f) * cs;
        const float t = saturate_f(along / TOE[i][1]), wide = TOE[i][2] * (1.0f - 0.35f * t) * (0.80f + 0.28f * fabsf(sinf(t * 7.6f)));
        d = wfx_join(d, wfx_stroke(across, along, 0.0f, 0.0f, 0.0f, TOE[i][1] * 0.80f, wide, wide), 0.02f);
        d = gfx_minf(d, wfx_stroke(across, along, 0.0f, TOE[i][1] * 0.86f, 0.0f, TOE[i][1] * 1.06f, 0.022f, 0.002f));
    }
    return d;
}
/* A great beast's: a broad pad, three thick toes, and their claws clear of them */
static float wfx_print_claw(float x, float y)
{
    float d = wfx_oval(x, y, 0.0f, -0.20f, 0.165f, 0.165f, 0.0f);
    for (int i = -1; i < 2; ++i)
    {
        const float a = 0.62f * (float)i, sn = sinf(a), cs = cosf(a), across = x * cs - (y + 0.20f) * sn, along = x * sn + (y + 0.20f) * cs, far_ = i ? 0.90f : 1.0f;
        d = wfx_join(d, wfx_stroke(across, along, 0.0f, 0.10f, 0.0f, 0.36f * far_, 0.078f, 0.066f), 0.045f);
        d = gfx_minf(d, wfx_stroke(across, along, 0.0f, 0.505f * far_, 0.0f, 0.665f * far_, 0.040f, 0.002f));
    }
    return d;
}
static float wfx_print_hoof(float x, float y)
{
    const float out = wfx_oval(x, y, 0.0f, 0.02f, 0.335f, 0.400f, 0.0f), in = wfx_oval(x, y, 0.0f, -0.06f, 0.195f, 0.300f, 0.0f);
    float d = gfx_maxf(gfx_maxf(out, -in), gfx_minf(-0.335f - y, 1.0f)), frog = 1.0f;
    d = gfx_maxf(d, -(y + 0.335f) * 0.8f);
    for (int i = 0; i < 6; ++i) /* its nails */
    {
        const float a = 0.55f + 0.42f * (float)(i % 3), side = i < 3 ? 1.0f : -1.0f;
        d = gfx_maxf(d, 0.019f - wfx_dist(x - side * 0.265f * sinf(a), y - 0.345f * cosf(a) + 0.01f));
    }
    if (y < -0.02f && y > -0.34f)
        frog = fabsf(x) - 0.10f * (-0.02f - y) / 0.30f - 0.005f;
    return gfx_minf(d, frog);
}
static float wfx_print_heart(float x, float y)
{
    const float u = fabsf(x) * 1.35f, v = y * 1.35f + 0.53f;
    const float d = u + v > 1.0f ? wfx_dist(u - 0.25f, v - 0.75f) - 0.35355f
                                 : sqrtf(gfx_minf(u * u + (v - 1.0f) * (v - 1.0f), (u - 0.5f * gfx_maxf(u + v, 0.0f)) * (u - 0.5f * gfx_maxf(u + v, 0.0f)) + (v - 0.5f * gfx_maxf(u + v, 0.0f)) * (v - 0.5f * gfx_maxf(u + v, 0.0f)))) * (u - v > 0.0f ? 1.0f : -1.0f);
    return d / 1.35f;
}
/* `points` of them, from `in` to `out` of the middle, the first one up */
static float wfx_points(float x, float y, int points, float in, float out)
{
    const float half = 3.14159265f / (float)points, turn = atan2f(x, y) / (2.0f * half), a = fabsf(turn - floorf(turn + 0.5f)) * 2.0f * half, r = wfx_dist(x, y);
    const float px = r * sinf(a), py = r * cosf(a), qx = in * sinf(half), qy = in * cosf(half), ex = qx, ey = qy - out, l = wfx_dist(ex, ey);
    return (ex * (py - out) - ey * px) / l;
}
static float wfx_print_star(float x, float y) { return wfx_points(x, y + 0.03f, 5, 0.195f, 0.460f) - 0.018f; }
static float wfx_print_flower(float x, float y)
{
    const float r = wfx_dist(x, y), a = atan2f(x, y), petal = fabsf(cosf(a * 2.5f));
    const float d = r - 0.17f - 0.265f * powf(petal, 0.55f), heart = fabsf(r - 0.112f) - 0.014f, vein = gfx_maxf(gfx_maxf(0.150f - r, r - 0.265f), fabsf(sinf(a * 2.5f)) * r - 0.010f);
    return gfx_maxf(gfx_maxf(d, -heart), -vein);
}
static float wfx_print_skull(float x, float y)
{
    const float at = fabsf(x);
    float d = wfx_join(wfx_oval(at, y, 0.0f, 0.10f, 0.325f, 0.325f, 0.0f), gfx_maxf(at - 0.170f, fabsf(y + 0.27f) - 0.135f) - 0.03f, 0.10f);
    d = gfx_maxf(d, -wfx_oval(at, y, 0.138f, 0.030f, 0.092f, 0.102f, 0.25f));
    d = gfx_maxf(d, -gfx_maxf(at - 0.052f * saturate_f((-0.075f - y) / 0.09f), fabsf(y + 0.125f) - 0.05f));
    return gfx_maxf(d, -gfx_maxf(gfx_minf(fabsf(at - 0.052f), fabsf(at - 0.145f)) - 0.011f, y + 0.275f));
}
static float wfx_print_flake(float x, float y)
{
    const float third = 1.0471976f, turn = atan2f(x, y) / third, a = (turn - floorf(turn + 0.5f)) * third, r = wfx_dist(x, y), across = fabsf(r * sinf(a)), along = r * cosf(a);
    float d = wfx_stroke(across, along, 0.0f, 0.0f, 0.0f, 0.44f, 0.021f, 0.015f);
    d = gfx_minf(d, wfx_stroke(across, along, 0.0f, 0.20f, 0.105f, 0.315f, 0.016f, 0.012f));
    d = gfx_minf(d, wfx_stroke(across, along, 0.0f, 0.32f, 0.075f, 0.405f, 0.014f, 0.010f));
    return gfx_minf(d, fabsf(along - 0.105f) - 0.014f);
}
static float wfx_print_note(float x, float y)
{
    float d = gfx_minf(wfx_oval(x, y, -0.170f, -0.310f, 0.125f, 0.090f, 0.38f), wfx_oval(x, y, 0.185f, -0.245f, 0.125f, 0.090f, 0.38f));
    d = gfx_minf(d, wfx_stroke(x, y, -0.070f, -0.29f, -0.070f, 0.30f, 0.021f, 0.021f));
    d = gfx_minf(d, wfx_stroke(x, y, 0.285f, -0.22f, 0.285f, 0.37f, 0.021f, 0.021f));
    const float beam = 0.335f + (x + 0.070f) * 0.197f;
    return gfx_minf(d, gfx_maxf(gfx_maxf(-0.091f - x, x - 0.306f), fabsf(y - beam + 0.035f) - 0.055f));
}
static float wfx_print_crystal(float x, float y)
{
    const float at = fabsf(x), top = (at * 1.25f + y - 0.46f) * 0.625f, low = (at * 1.05f - y - 0.46f) * 0.69f, d = gfx_maxf(gfx_maxf(at - 0.215f, top), low);
    const float cut = gfx_minf(gfx_minf(y < 0.19f && y > -0.235f ? fabsf(at - 0.082f) : 1.0f, y >= 0.17f ? fabsf(at * 1.0f - (0.46f - y) * 0.30f) : 1.0f), y <= -0.215f ? fabsf(at - (0.46f + y) * 0.36f) : 1.0f);
    const float belt = gfx_minf(fabsf(y - 0.19f - 0.08f * at), fabsf(y + 0.235f + 0.08f * at));
    return gfx_maxf(d, 0.009f - gfx_minf(cut, belt));
}
static float wfx_print_moon(float x, float y) { return gfx_maxf(wfx_dist(x - 0.06f, y) - 0.42f, 0.36f - wfx_dist(x + 0.135f, y - 0.06f)); }
/* (water's rings: what's left of it is made by its size and age) */
static float wfx_print_ring(float x, float y) { return fabsf(wfx_dist(x, y) - 0.42f) - 0.012f; }

/* The rim is the brighter, for a print of light, and the inside a little uneven, for one of paint */
static uint32_t wfx_print_px(int which, float x, float y)
{
    static float (*const AT[VANACORE_GFX_PRINTS])(float, float) = { wfx_print_boot, wfx_print_foot, wfx_print_paw, wfx_print_bird, wfx_print_claw, wfx_print_hoof, wfx_print_heart, wfx_print_star,
                                                                    wfx_print_flower, wfx_print_skull, wfx_print_flake, wfx_print_note, wfx_print_crystal, wfx_print_moon, wfx_print_ring };
    const float d = AT[which](x, y), ring = which == VANACORE_GFX_PRINT_RING ? 0.045f : 0.0f;
    const float all = ring > 0.0f ? powf(saturate_f(1.0f - gfx_maxf(d, 0.0f) / ring), 2.0f) : saturate_f(0.5f - d * (float)WFX_PRINT_SIZE * 0.7f);
    const float rim = saturate_f(1.0f + d / 0.030f), n = 0.6f * wfx_noise(91, x * 9.0f + 9.0f, y * 9.0f + 9.0f, 64) + 0.4f * wfx_noise(92, x * 28.0f + 28.0f, y * 28.0f + 28.0f, 256);
    return (uint32_t)(all * 255.0f + 0.5f) << 24 | (uint32_t)(saturate_f((0.68f + 0.32f * rim * rim) * (0.86f + 0.28f * n)) * 255.0f + 0.5f) * 0x010101u;
}

static GfxTex* wfx_print_picture(int which)
{
    const int own = which - VANACORE_GFX_PRINTS;
    GfxTex** t = &g_wprint.tex[which];
    if (*t || (own >= 0 && !g_wprint.own[own]) || !(*t = gfx_tex_create(GFX_TEX_2D, 21 /* D3DFMT_A8R8G8B8 */, WFX_PRINT_SIZE, WFX_PRINT_SIZE, WFX_PRINT_MIPS, GFX_USE_SAMPLE)))
        return *t;
    uint32_t* px = (uint32_t*)malloc((size_t)WFX_PRINT_SIZE * WFX_PRINT_SIZE * 4);
    if (!px)
        return gfx_tex_destroy(*t), *t = NULL;
    for (uint32_t i = 0; own < 0 && i < WFX_PRINT_SIZE * WFX_PRINT_SIZE; ++i)
        px[i] = wfx_print_px(which, ((float)(i % WFX_PRINT_SIZE) + 0.5f) / (float)WFX_PRINT_SIZE - 0.5f, 0.5f - ((float)(i / WFX_PRINT_SIZE) + 0.5f) / (float)WFX_PRINT_SIZE);
    if (own >= 0)
        memcpy(px, g_wprint.own[own], (size_t)WFX_PRINT_SIZE * WFX_PRINT_SIZE * 4);
    wfx_mips(*t, px, WFX_PRINT_SIZE, WFX_PRINT_SIZE, WFX_PRINT_MIPS);
    free(px);
    return *t;
}

void d3d8_print_picture(uint32_t slot, const uint32_t* px)
{
    if (slot >= VANACORE_GFX_PRINTS_OWN)
        return;
    const size_t size = (size_t)WFX_PRINT_SIZE * WFX_PRINT_SIZE * 4;
    if (!g_wprint.own[slot] && !(g_wprint.own[slot] = (uint32_t*)malloc(size)))
        return;
    memcpy(g_wprint.own[slot], px, size);
    gfx_tex_destroy(g_wprint.tex[VANACORE_GFX_PRINTS + slot]), g_wprint.tex[VANACORE_GFX_PRINTS + slot] = NULL;
}

static void wfx_prints_lost(void)
{
    for (int i = 0; i < VANACORE_GFX_PRINTS + VANACORE_GFX_PRINTS_OWN; ++i)
        gfx_tex_destroy(g_wprint.tex[i]), g_wprint.tex[i] = NULL;
}

/* ---- the draws ---- */

/* One's corners into g_wtrail, a little nearer than they are: on the ground it's drawn over it, not half in it */
static void wfx_print(const WfxEye* e, const float* p, float bright, float share, int paint)
{
    float rgba[4], v[3][6];
    wfx_rgba(rgba, p + 15, bright);
    for (int k = 0; k < 3; ++k)
    {
        const float* at = p + k * 5;
        float near_[3] = { e->eye[0] - at[0], e->eye[1] - at[1], e->eye[2] - at[2] };
        const float nearer = gfx_minf(0.012f + 0.004f * wfx_unit(near_), 0.10f);
        wfx_at(v[k], at, near_, nearer, NULL, 0.0f, wfx_ink(rgba, share * (paint ? 1.0f : wfx_clear(e, at))));
        v[k][4] = at[3], v[k][5] = at[4];
    }
    wfx_patch(v[0], v[1], v[2], v[2]);
}
static void wfx_prints_draw(const GfxScene* s, int which, int added, int paint, int late)
{
    GfxTex* picture = g_wtrail.n ? wfx_print_picture(which) : NULL;
    if (picture)
    {
        GfxDraw* d = wfx_made(s, added ? VANACORE_GFX_BEAM_ADDED : VANACORE_GFX_BEAM_OVER, late);
        d->vs.el[GFX_R_TEXCOORD0] = (GfxElem){ 1, 0, GFX_FLOAT2, 0 };
        d->u.offset[GFX_R_TEXCOORD0] = 16, d->vs.ntex = 1;
        d->tex[0] = picture;
        d->samp[0].addr_u = d->samp[0].addr_v = d->samp[0].addr_w = 3;      /* CLAMP */
        d->samp[0].mag = 2, d->samp[0].min = 3, d->samp[0].mip = 2;         /* LINEAR, ANISOTROPIC: it's seen from low down */
        d->samp[0].max_aniso = 8;
        GfxStage* st = d->fs.st;
        st[0].tex = 1, st[0].ncoord = 2;
        st[0].cop = st[0].aop = 4, st[0].ca1 = st[0].aa1 = 2, st[0].ca2 = st[0].aa2 = 0; /* MODULATE: TEXTURE, DIFFUSE */
        if (paint && s->fog[2] != 0.0f)
            d->fs.fog = 3, d->u.params[2] = s->fog[0], d->u.params[3] = s->fog[1];
        wfx_send(d, g_wtrail.v, g_wtrail.n, 6);
    }
    g_wtrail.n = 0;
}

/* The frame's: painted, before the scene's effects; or of light: laid over what's there, so it shows on snow and by day, and added to
 * it; or that light into the glow's picture (`glow`: the strongest asked for) */
enum { WFX_PRINTS_PAINT, WFX_PRINTS_UNDER, WFX_PRINTS_LIT };
static void wfx_print_draws(const GfxScene* s, const WfxEye* e, int part, float glow, int late)
{
    for (int which = 0; g_wprint.n && which < VANACORE_GFX_PRINTS + VANACORE_GFX_PRINTS_OWN; ++which)
    {
        for (uint32_t i = 0; i < g_wprint.n; ++i)
        {
            const float* p = g_wprint.tri[i];
            const int paint = p[17] < 0.0f, ring = which == VANACORE_GFX_PRINT_RING;
            if ((int)p[16] != which || paint != (part == WFX_PRINTS_PAINT) || (ring && part == WFX_PRINTS_UNDER))
                continue;
            wfx_print(e, p, glow > 0.0f ? p[17] / glow : 1.0f, part == WFX_PRINTS_UNDER ? 0.55f : 1.0f, paint);
        }
        wfx_prints_draw(s, which, part == WFX_PRINTS_LIT, part == WFX_PRINTS_PAINT, late);
    }
}
