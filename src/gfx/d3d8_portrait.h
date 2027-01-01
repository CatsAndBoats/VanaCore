/* d3d8.c's pictures of a character alone, for an addon's window (vana.world.portrait; core\portrait.cpp): an include unit of d3d8.c,
 * after d3d8_weapon_glow.h, whose way of keeping draws it has. It uses that file's statics and is no file of its own.
 *
 * The game's thread says whose model is about to be drawn and how each picture of it looks (d3d8_portrait), which piece each of its
 * meshes is (d3d8_portrait_part) and when the model is done (d3d8_portrait_end). Its draws go on as ever and are kept, their vertices
 * copied: a character's are in the world already, so they can be drawn again through any camera. Those of a model drawn for its
 * pictures alone (d3d8_portrait_alone: a character standing idle, core\idlepose.cpp) are kept and go nowhere else. At the scene's end (portrait_scene)
 * they're drawn into the picture through one of its own, in a light of its own that's the same by day and night, nothing behind them.
 *
 * The picture is a texture the addon's side made, for it to draw as any other: an ordinary one to the rest of the front end, whose
 * back end's half is swapped here for one that can be drawn into. Nothing is kept, made or drawn while no addon has a picture. */
#pragma once

#define PORTRAIT_MOST 1024      /* draws kept a frame: a character is some 30 to 150 */
#define PORTRAIT_IDLE 600       /* frames without one after which the kept draws' memory is let go */
#define PORTRAIT_TAN 0.1763f    /* half the picture's height over its distance: 20 degrees, a portrait's lens */
#define PORTRAIT_GROW 0.25f     /* how much of the way out to what the character fills the picture's room goes in a frame */
#define PORTRAIT_SHRINK 0.01f   /* ... and back in: slower than a step or a swing, so those don't move the camera */
#define PORTRAIT_STAGES 6       /* (a draw's stages 6 and 7 may hold VanaCore's own textures: build_draw) */

typedef struct PortraitDraw
{
    WeaponGlowDraw g;
    float world[16];
    uint32_t of; /* whose: a bit for each picture */
} PortraitDraw;

/* As vanacore_gfx_portrait's floats come */
typedef struct PortraitLook
{
    float at[3], heading, angle, pitch, zoom, light, head, restart;
} PortraitLook;

/* Ahead of the character, the height and to its side, from where it stands: what a part of it fills */
typedef struct PortraitRoom
{
    float lo[3], hi[3];
    int any;
} PortraitRoom;

typedef struct Portrait
{
    uint32_t guest;     /* the addon's texture, 0 none */
    GfxTex *pic, *depth; /* its back end's half, as made here, and a depth for it */
    uint32_t w, h;
    PortraitLook look;
    float view[16], proj[16]; /* the scene's, as its draws had them: which way round they are */
    PortraitRoom room[2];     /* the body's and the head's, this frame */
    PortraitRoom eased;       /* what it has filled lately (any: it's something) */
    float shown[5];           /* the middle of that, half its height and half its width */
    int asked;                /* this frame has draws of it */
} Portrait;

typedef struct PortraitCamera
{
    float view[16], proj[16];
    GfxLight light[2];
} PortraitCamera;

static struct
{
    uint32_t now; /* the pictures the model being drawn is in, a bit each */
    int part;
    int alone; /* it's drawn for them alone */
    PortraitDraw* kept[PORTRAIT_MOST]; /* made as they're needed */
    uint32_t n, idle;
    Portrait of[VANACORE_GFX_PORTRAITS];
} g_portrait;
static volatile uint32_t g_portrait_drawn[VANACORE_GFX_PORTRAITS]; /* the texture each has been drawn into, 0 none (read by the game's thread) */

/* From the game's thread, in turn: the model about to be drawn is in this picture */
void d3d8_portrait(uint32_t slot, uint32_t texture, const float* look)
{
    if (slot >= VANACORE_GFX_PORTRAITS)
        return;
    Portrait* p = &g_portrait.of[slot];
    const PortraitLook was = p->look;
    memcpy(&p->look, look, sizeof p->look);
    if (p->asked) /* (a mount is another model with its rider's: both from where the first stands) */
        memcpy(p->look.at, was.at, sizeof was.at), p->look.heading = was.heading;
    if (p->guest != texture)
        gfx_tex_destroy(p->depth), p->pic = p->depth = NULL;
    if (p->guest != texture || p->look.restart > 0.0f)
        p->eased.any = 0;
    p->guest = texture;
    if (!p->asked)
        memset(p->room, 0, sizeof p->room);
    g_portrait.now |= 1u << slot, g_portrait.part = VANACORE_GFX_PORTRAIT_BODY;
}

void d3d8_portrait_part(int part) { g_portrait.part = part; }
void d3d8_portrait_alone(int on) { g_portrait.alone = on; }
void d3d8_portrait_end(void) { g_portrait.now = 0, g_portrait.alone = 0; }

/* The picture's texture is about to be let go */
void d3d8_portrait_drop(uint32_t slot)
{
    if (slot >= VANACORE_GFX_PORTRAITS)
        return;
    gfx_tex_destroy(g_portrait.of[slot].depth);
    memset(&g_portrait.of[slot], 0, sizeof g_portrait.of[slot]);
    g_portrait_drawn[slot] = 0;
    for (uint32_t i = 0; i < g_portrait.n; ++i)
        g_portrait.kept[i]->of &= ~(1u << slot);
}

uint32_t d3d8_portrait_drawn(uint32_t slot) { return slot < VANACORE_GFX_PORTRAITS ? g_portrait_drawn[slot] : 0; }

/* What the draw's vertices fill, added to its part of the picture's room */
static void portrait_measure(Portrait* p, const PortraitDraw* k)
{
    const GfxDraw* d = &k->g.d;
    const GfxElem* e = &d->vs.el[GFX_R_POSITION];
    const uint8_t* from = e->used && e->type == GFX_FLOAT3 ? (const uint8_t*)d->cpu[e->stream] : NULL;
    const uint32_t stride = from ? (uint32_t)d->u.stride[e->stream] : 0, offset = from ? (uint32_t)d->u.offset[GFX_R_POSITION] : 0;
    const float ahead[2] = { cosf(p->look.heading), -sinf(p->look.heading) };
    PortraitRoom* room = &p->room[g_portrait.part == VANACORE_GFX_PORTRAIT_HEAD];
    for (uint32_t at = offset; stride && at + 12 <= d->cpu_size[e->stream]; at += stride)
    {
        float v[3], in[3];
        memcpy(v, from + at, sizeof v);
        xform(in, v, 1.0f, k->world);
        const float x = in[0] - p->look.at[0], z = in[2] - p->look.at[2];
        const float to[3] = { x * ahead[0] + z * ahead[1], in[1] - p->look.at[1], z * ahead[0] - x * ahead[1] };
        for (int c = 0; c < 3; ++c)
        {
            room->lo[c] = room->any ? gfx_minf(room->lo[c], to[c]) : to[c];
            room->hi[c] = room->any ? gfx_maxf(room->hi[c], to[c]) : to[c];
        }
        room->any = 1;
    }
}

/* One more stage after the draw's own: its colour as it is, its alpha added to itself, or (whole) 1 */
static void portrait_stage(GfxFsKey* fs, int whole)
{
    GfxStage* s = &fs->st[fs->nstages++];
    memset(s, 0, sizeof *s);
    s->cop = 2, s->ca1 = 1;                                         /* SELECTARG1, CURRENT */
    s->aop = 7, s->aa1 = 1, s->aa2 = (uint8_t)(whole ? 0x11 : 1); /* ADD, CURRENT, CURRENT (its complement) */
    s->ncoord = 2, s->result = 1;
}

/* The picture's alpha is where the character is. A solid draw's own isn't that: the game's textures are solid at half of it, and some
 * have something else in it. So it's 1 wherever the draw passes its alpha test, which is moved up with the alpha */
static void portrait_alpha(GfxDraw* d)
{
    d->pipe.write_mask = 0xF;
    if (d->pipe.blend)
    {
        d->pipe.over = 1; /* (its alpha as how much it covers) */
        return;
    }
    const int func = d->fs.alpha_func, above = func == 5 || func == 7; /* GREATER, GREATEREQUAL */
    if (!func || func == 8 || (func == 7 && d->u.params[1] <= 0.0f))
    {
        if (d->fs.nstages < PORTRAIT_STAGES)
            portrait_stage(&d->fs, 1);
        return;
    }
    while (above && d->fs.nstages < PORTRAIT_STAGES && d->u.params[1] < 250.0f)
        portrait_stage(&d->fs, 0), d->u.params[1] *= 2.0f;
    d->u.params[1] = gfx_minf(d->u.params[1], 254.0f);
}

/* None of what the scene gives a draw, or marks it as the scene's with */
static void portrait_plain(GfxDraw* d)
{
    d->fs.fog = d->fs.nmap = d->fs.pool = d->fs.hfog = d->fs.wet = d->fs.pom = d->fs.pom_shadow = d->fs.gear_view = 0;
    d->vs.fog_vertex = d->vs.range_fog = d->vs.clip = 0;
    d->depth.stencil = 0;
    d->caster = d->overlay = d->is_char = d->model = d->sought = d->mover = d->rain_fx = d->fx_wide = d->el_lantern = d->el_early = 0;
    d->small_rt = 1, d->piece = 0, d->piece_draw = 0, d->label = 0, d->fill = 0;
    memset(d->u.pad0, 0, sizeof d->u.pad0); /* (DLSS's jitter) */
    if (!d->vs.lighting)
        memset(d->u.mat_e, 0, sizeof d->u.mat_e); /* (a baked colour as the game has it, not as the night does: d3d8_night.h) */
}

/* After each draw (draw_packet): one of a model that's in a picture kept */
static void portrait_keep(const GfxDraw* d)
{
    if (!g_portrait.now || d->vs.rhw || d->vs.prog || d->fs.prog || !d->depth.zenable || !(d->depth.zwrite || d->vs.lighting) ||
        gfx_draw_boxed(d) || g_portrait.n >= PORTRAIT_MOST || !(g_portrait.alone || weapon_glow_into()))
        return;
    PortraitDraw** slot = &g_portrait.kept[g_portrait.n];
    if (!*slot && !(*slot = (PortraitDraw*)calloc(1, sizeof **slot)))
        return;
    PortraitDraw* k = *slot;
    k->g.d = *d, k->of = g_portrait.now;
    memcpy(k->world, g_dev.cur.xf[24], sizeof k->world);
    if (!weapon_glow_copy(&k->g, d))
        return;
    portrait_plain(&k->g.d);
    portrait_alpha(&k->g.d);
    for (int i = 0; i < VANACORE_GFX_PORTRAITS; ++i)
    {
        Portrait* p = &g_portrait.of[i];
        if (!(g_portrait.now >> i & 1))
            continue;
        memcpy(p->view, g_dev.cur.xf[2], sizeof p->view), memcpy(p->proj, g_dev.cur.xf[3], sizeof p->proj);
        p->asked = 1;
        if (g_portrait.part != VANACORE_GFX_PORTRAIT_HELD)
            portrait_measure(p, k);
    }
    ++g_portrait.n;
}

/* draw_packet's draw_streams: 0 too for a draw that's for the pictures alone, kept for them here */
static int portrait_streams(GfxDraw* d, uint32_t prim, uint32_t count, uint32_t first, uint32_t nverts, uint32_t up_data, uint32_t up_stride)
{
    if (!draw_streams(d, first, nverts, up_data, up_stride))
        return 0;
    if (!g_portrait.alone)
        return 1;
    d->prim = prim, d->count = count;
    portrait_keep(d);
    return 0;
}

/* A texture going away: what's kept no longer reads it */
static void portrait_forget(const GfxTex* t)
{
    for (uint32_t i = 0; t && i < g_portrait.n; ++i)
        for (int j = 0; j < 8; ++j)
            if (g_portrait.kept[i]->g.d.tex[j] == t)
                g_portrait.kept[i]->g.d.count = 0;
}

/* The device lost: the pictures are made and drawn again on the next (their textures the objects' own, let go with them) */
static void portrait_lost(void)
{
    for (int i = 0; i < VANACORE_GFX_PORTRAITS; ++i)
    {
        gfx_tex_destroy(g_portrait.of[i].depth);
        g_portrait.of[i].pic = g_portrait.of[i].depth = NULL, g_portrait.of[i].asked = 0;
        g_portrait_drawn[i] = 0;
    }
    g_portrait.n = 0;
}

/* The picture to draw into, and its depth; 0 without them */
static int portrait_target(Portrait* p)
{
    Obj* o = obj(p->guest);
    if (!o || o->kind != O_TEXTURE)
        return 0;
    if (!p->pic || o->gpu != p->pic)
    {
        gfx_tex_destroy(o->gpu), gfx_tex_destroy(p->depth);
        p->w = o->width, p->h = o->height;
        p->pic = o->gpu = gfx_tex_create(GFX_TEX_2D, FMT_A8R8G8B8, p->w, p->h, 1, GFX_USE_RT);
        p->depth = gfx_tex_create(GFX_TEX_2D, 75 /* D3DFMT_D24S8 */, p->w, p->h, 1, GFX_USE_DEPTH);
    }
    return p->pic && p->depth;
}

/* Where the picture's middle is and how much it shows: the room the character has filled lately, so that it's whole and a breath, a
 * step or a swing moves them in the picture, not the camera. 0 with nothing known */
static int portrait_frame(Portrait* p)
{
    PortraitRoom r = p->room[p->look.head > 0.0f && p->room[1].any];
    const PortraitRoom* other = &p->room[1];
    if (!r.any && !(r = *other).any)
        return 0;
    if (p->look.head <= 0.0f && other->any) /* all of it */
        for (int c = 0; c < 3; ++c)
            r.lo[c] = gfx_minf(r.lo[c], other->lo[c]), r.hi[c] = gfx_maxf(r.hi[c], other->hi[c]);
    else if (p->look.head > 0.0f && !other->any) /* (a monster's head isn't told apart: the top of it) */
        r.hi[1] = r.lo[1] + 0.35f * (r.hi[1] - r.lo[1]);
    PortraitRoom* e = &p->eased;
    for (int c = 0; c < 3; ++c)
    {
        if (!gfx_finite(r.lo[c]) || !gfx_finite(r.hi[c]))
            return e->any;
        e->lo[c] = e->any ? e->lo[c] + (r.lo[c] - e->lo[c]) * (r.lo[c] < e->lo[c] ? PORTRAIT_GROW : PORTRAIT_SHRINK) : r.lo[c];
        e->hi[c] = e->any ? e->hi[c] + (r.hi[c] - e->hi[c]) * (r.hi[c] > e->hi[c] ? PORTRAIT_GROW : PORTRAIT_SHRINK) : r.hi[c];
        p->shown[c] = 0.5f * (e->lo[c] + e->hi[c]);
    }
    p->shown[3] = gfx_maxf(0.5f * (e->hi[1] - e->lo[1]), 0.02f);
    p->shown[4] = gfx_maxf(0.5f * gfx_maxf(e->hi[0] - e->lo[0], e->hi[2] - e->lo[2]), 0.02f);
    return e->any = 1;
}

static float portrait_dot(const float* a, const float* b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
static void portrait_cross(const float* a, const float* b, float* o)
{
    o[0] = a[1] * b[2] - a[2] * b[1], o[1] = a[2] * b[0] - a[0] * b[2], o[2] = a[0] * b[1] - a[1] * b[0];
}

/* A directional light from there, as light_make has them */
static void portrait_light(GfxLight* l, const float* axes[3], const float from[3], float bright)
{
    memset(l, 0, sizeof *l);
    const float len = sqrtf(portrait_dot(from, from));
    for (int c = 0; c < 3; ++c)
        l->dir[c] = portrait_dot(from, axes[c]) / len, l->diffuse[c] = bright, l->specular[c] = 0.5f * bright;
    l->diffuse[3] = l->specular[3] = 1.0f;
}

/* The picture's camera: round the character from where it faces, the same way round as the scene's (its handedness and which way its
 * axes go on the screen), so that nothing is mirrored and the same faces are culled. Heights go down */
static void portrait_camera(const Portrait* p, PortraitCamera* c)
{
    const PortraitLook* l = &p->look;
    const float turn = l->heading + l->angle, cp = cosf(l->pitch), sp = sinf(l->pitch);
    const float back[3] = { cosf(turn) * cp, -sp, -sinf(turn) * cp };                           /* from the character to it */
    const float up[3] = { -cosf(turn) * sp, -cp, sinf(turn) * sp };
    const float sx = p->proj[0] < 0.0f ? -1.0f : 1.0f, sy = p->proj[5] < 0.0f ? -1.0f : 1.0f, sz = p->proj[11] < 0.0f ? -1.0f : 1.0f;
    const float aspect = (float)p->w / (float)p->h, head = l->head > 0.0f ? 1.0f : 0.0f;
    const float half = gfx_maxf(p->shown[3], p->shown[4] / aspect) * (head > 0.0f ? 1.35f : 1.08f) / l->zoom;
    const float away = half / PORTRAIT_TAN + p->shown[4], ca = cosf(l->heading), sa = -sinf(l->heading);
    const float middle[3] = { l->at[0] + p->shown[0] * ca - p->shown[2] * sa, l->at[1] + p->shown[1] + head * 0.2f * p->shown[3],
                              l->at[2] + p->shown[0] * sa + p->shown[2] * ca };
    float x[3], y[3], z[3], eye[3], vx[3], vy[3], vz[3], cross[3];
    for (int i = 0; i < 3; ++i)
    {
        y[i] = up[i] * sy, z[i] = -back[i] * sz, eye[i] = middle[i] + back[i] * away;
        vx[i] = p->view[i * 4], vy[i] = p->view[i * 4 + 1], vz[i] = p->view[i * 4 + 2];
    }
    portrait_cross(vy, vz, cross);
    const float hand = portrait_dot(vx, cross) < 0.0f ? -1.0f : 1.0f;
    portrait_cross(y, z, x);
    memset(c, 0, sizeof *c);
    for (int i = 0; i < 3; ++i)
        x[i] *= hand, c->view[i * 4] = x[i], c->view[i * 4 + 1] = y[i], c->view[i * 4 + 2] = z[i];
    c->view[12] = -portrait_dot(eye, x), c->view[13] = -portrait_dot(eye, y), c->view[14] = -portrait_dot(eye, z), c->view[15] = 1.0f;
    const float near_ = away * 0.2f, far_ = away * 3.0f + 10.0f, depth = far_ / (far_ - near_);
    c->proj[0] = sx / (PORTRAIT_TAN * aspect), c->proj[5] = sy / PORTRAIT_TAN;
    c->proj[10] = sz * depth, c->proj[11] = sz, c->proj[14] = -near_ * depth;
    /* from above and to the left of the camera, and a little from the right */
    const float* axes[3] = { x, y, z };
    float key[3], fill[3];
    for (int i = 0; i < 3; ++i)
    {
        const float right = x[i] * sx, above = y[i] * sy;
        key[i] = back[i] + 0.8f * above - 0.7f * right, fill[i] = back[i] + 0.1f * above + 1.2f * right;
    }
    portrait_light(&c->light[0], axes, key, 0.32f * l->light);
    portrait_light(&c->light[1], axes, fill, 0.10f * l->light);
}

/* A kept draw through the picture's camera and in its light */
static void portrait_draw(const PortraitDraw* k, const PortraitCamera* c, float light)
{
    static GfxDraw d;
    d = k->g.d;
    mat_mul(d.u.wv, k->world, c->view);
    mat_mul(d.u.wvp, d.u.wv, c->proj);
    normal_matrix(d.u.wvit, d.u.wv);
    view_depth(d.u.wvit, c->proj);
    if (d.vs.lighting)
    {
        memset(d.vs.light_type, 0, sizeof d.vs.light_type);
        d.vs.nlights = 2, d.vs.light_type[0] = d.vs.light_type[1] = 3; /* directional */
        memcpy(d.u.light, c->light, sizeof c->light);
        d.u.ambient[0] = d.u.ambient[1] = d.u.ambient[2] = 0.34f * light, d.u.ambient[3] = 0.0f;
    }
    gfx_draw(&d);
}

/* At the scene's end (scene_finish): the frame's pictures */
static void portrait_scene(GfxTex* color, GfxTex* depth)
{
    if (!g_portrait.n)
        return;
    for (int i = 0; i < VANACORE_GFX_PORTRAITS; ++i)
    {
        Portrait* p = &g_portrait.of[i];
        if (!p->asked || !portrait_target(p) || !portrait_frame(p))
            continue;
        PortraitCamera camera;
        portrait_camera(p, &camera);
        const uint32_t vp[6] = { 0, 0, p->w, p->h, 0, 0x3F800000u };
        gfx_set_targets(p->pic, 0, 0, p->depth);
        gfx_clear(0, NULL, 3 /* the target and the depth */, 0, 1.0f, 0, vp);
        for (uint32_t k = 0; k < g_portrait.n; ++k)
            if (g_portrait.kept[k]->of >> i & 1)
            {
                memcpy(g_portrait.kept[k]->g.d.vp, vp, sizeof vp);
                portrait_draw(g_portrait.kept[k], &camera, p->look.light);
            }
        p->asked = 0;
        g_portrait_drawn[i] = p->guest;
    }
    g_portrait.n = 0;
    gfx_set_targets(color, 0, 0, depth);
}

/* At Present: what wasn't drawn is done with, and after a while without any the kept draws' memory goes */
static void portrait_present(void)
{
    int asked = 0;
    for (int i = 0; i < VANACORE_GFX_PORTRAITS; ++i)
        asked |= g_portrait.of[i].guest != 0, g_portrait.of[i].asked = 0;
    g_portrait.n = 0, g_portrait.now = 0, g_portrait.alone = 0;
    g_portrait.idle = asked ? 0 : g_portrait.idle + 1;
    if (g_portrait.idle != PORTRAIT_IDLE)
        return;
    for (uint32_t i = 0; i < PORTRAIT_MOST && g_portrait.kept[i]; ++i)
    {
        for (int s = 0; s < GFX_NSTREAMS; ++s)
            free(g_portrait.kept[i]->g.copy[s]);
        free(g_portrait.kept[i]->g.icopy), free(g_portrait.kept[i]), g_portrait.kept[i] = NULL;
    }
}
