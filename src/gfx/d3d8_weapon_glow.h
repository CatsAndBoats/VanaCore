/* d3d8.c's glow on a character's weapons and armour, in colours an addon gives (vana.world.glow; core\weaponglow.cpp): an include unit of
 * d3d8.c, before draw_packet. It uses that file's statics and is no file of its own.
 *
 * The game's thread says which draws are a glowing weapon's (d3d8_weapon_glow, round the game's draw of its mesh). Each that writes
 * the depth is drawn as ever and kept, its vertices copied; at the scene's end (weapon_glow_scene) they're drawn again flat in the
 * glow's colour into a picture of VanaCore's own, black else, against the scene's finished depth: what hides a weapon hides its
 * glow, whenever it was drawn. That picture blurred is then added to the scene (weapon_glow_lay, gfx_glow's added light), so the
 * glow follows the weapon's shape: after the scene's effects, since the settled snow they lay covers what is on the ground, and a
 * glow laid before them was cut off wherever snow was behind it (2026-12-24). Each size of glow has a picture of its own, blurred
 * that much wider or tighter: one picture has one blur. The light sabers, trails and sparks (d3d8_weapon_fx.h) go into the usual size's. A see-through character's weapons (drawn into the glow's picture, g_glow_src: d3d8_glow_depth.h) are kept too.
 *
 * Nothing is kept, made or drawn while no addon has a glow on. */
#pragma once

#define WGLOW_MOST 1536       /* draws kept a frame: a weapon or a piece of armour is a few to some twenty */
#define WGLOW_SIZES 4         /* sizes of glow a frame: any more go with the nearest */
#define WGLOW_BYTES (1u << 20) /* the most bytes copied of one of a draw's streams */
#define WGLOW_IDLE 600        /* frames without one after which the memory and the picture are let go */

typedef struct WeaponGlowDraw
{
    GfxDraw d;
    float strength;
    int pic; /* the picture its glow goes into */
    int parted; /* only what's between these two places glows (d3d8_weapon_glow_part) */
    float part[2][3];
    void* copy[GFX_NSTREAMS]; /* its vertices, the slot's own memory (kept from frame to frame) */
    uint32_t copy_cap[GFX_NSTREAMS];
    void* icopy;
    uint32_t icopy_cap;
} WeaponGlowDraw;

static struct
{
    float rgb[3], strength, size; /* the weapon being drawn's (rgb[0] under 0: its texture's), strength 0 none, size 1 the usual */
    int parted;       /* ... and the part of it that glows, 0 all of it */
    float part[2][3];
    WeaponGlowDraw* kept[WGLOW_MOST]; /* made as they're needed */
    uint32_t n, idle;
    struct
    {
        float most, size; /* the strongest in it, 0 none this frame; how far its glow reaches */
        GfxTex* tex;      /* w x h */
        uint32_t w, h;
    } pic[WGLOW_SIZES]; /* the usual size's, and the others' */
    int npic;  /* how many sizes the frame has, the usual always the first */
    int finer; /* how many levels finer than the usual the blurs are made (vana.world.glow's resolution): -1 to 2 */
} g_wglow;

/* A weapon's own colour as light, for its trail (vana.world.trail's follow, on a glow in its textures' own colours) */
static struct
{
    int hand;        /* whose weapon the draws are of now (1 or 2), 0 when it isn't wanted */
    float sum[2][4]; /* each hand's: its textures' colours times the triangles drawn with them, and how many of those */
    struct { uint64_t hash; float rgb[3]; } known[32]; /* by texture (its hash), the oldest overwritten */
    uint32_t next;
} g_wown;

static float weapon_fx_glow_most(void); /* d3d8_weapon_fx.h */
static void weapon_fx_glow(const GfxScene* s, float most);
static int weapon_fx_present(void);
static void weapon_trails_lost(void); /* d3d8_weapon_trails.h */

/* From the game's thread, in turn: the draws from here on are of a weapon glowing in this colour (r under 0: its texture's own; strength 0 to 4), 0 of none; size: how far
 * the glow reaches, times the usual */
void d3d8_weapon_glow(float r, float g, float b, float strength, float size)
{
    g_wown.hand = 0;
    g_wglow.parted = 0;
    g_wglow.size = size;
    g_wglow.rgb[0] = r, g_wglow.rgb[1] = g, g_wglow.rgb[2] = b, g_wglow.strength = strength;
}

void d3d8_weapon_glow_part(float x0, float y0, float z0, float x1, float y1, float z1)
{
    const float part[2][3] = { { x0, y0, z0 }, { x1, y1, z1 } };
    memcpy(g_wglow.part, part, sizeof part);
    g_wglow.parted = 1;
}

void d3d8_weapon_glow_finer(int finer) { g_wglow.finer = finer < -1 ? -1 : finer > 2 ? 2 : finer; }

void d3d8_weapon_own(int hand, int more)
{
    g_wown.hand = hand == 1 || hand == 2 ? hand : 0;
    if (g_wown.hand && !more)
        memset(g_wown.sum[hand - 1], 0, sizeof g_wown.sum[0]);
}

/* A texture's colour as the light it gives off: the average of its texels, the bright and the coloured ones counting the most (the dark
 * between them gives none), as bright as it goes. 0 when it can't be read, or is black */
static int weapon_own_read(const Obj* t, float rgb[3])
{
    enum { ACROSS = 32 };
    const Obj* s = t->nsubs && t->subs ? obj(t->subs[0]) : NULL;
    float sum[3] = { 0.0f, 0.0f, 0.0f };
    for (uint32_t i = 0; s && s->mem && i < ACROSS * ACROSS; ++i)
    {
        uint8_t c[3];
        if (!grass_texel(s->format, GUEST_PTR(s->mem), fmt_pitch(s->format, s->width), s->width, s->height, (i % ACROSS * 2 + 1) * s->width / (2 * ACROSS), (i / ACROSS * 2 + 1) * s->height / (2 * ACROSS), c))
            return 0;
        const float most = (float)(c[0] > c[1] ? c[0] > c[2] ? c[0] : c[2] : c[1] > c[2] ? c[1] : c[2]);
        const float least = (float)(c[0] < c[1] ? c[0] < c[2] ? c[0] : c[2] : c[1] < c[2] ? c[1] : c[2]);
        for (int k = 0; k < 3; ++k)
            sum[k] += (float)c[k] * (0.25f * most + (most - least));
    }
    const float top = gfx_maxf(sum[0], gfx_maxf(sum[1], sum[2]));
    for (int k = 0; top > 0.0f && k < 3; ++k)
        rgb[k] = sum[k] / top;
    return top > 0.0f;
}

/* After each draw: one of a weapon whose own colour is wanted counted in it */
static void weapon_own_note(const GfxDraw* d)
{
    if (!g_wown.hand || d->vs.rhw || d->fs.prog || !d->depth.zenable || !d->depth.zwrite)
        return;
    Obj* t = obj(g_dev.cur.tex[0]);
    const uint64_t hash = t ? texture_hash(t) : 0;
    uint32_t i = 0;
    while (hash && i < 32 && g_wown.known[i].hash != hash)
        ++i;
    if (hash && i == 32)
    {
        i = g_wown.next++ % 32;
        g_wown.known[i].hash = hash;
        if (!weapon_own_read(t, g_wown.known[i].rgb))
            g_wown.known[i].rgb[0] = -1.0f;
    }
    if (!hash || g_wown.known[i].rgb[0] < 0.0f)
        return;
    float* sum = g_wown.sum[g_wown.hand - 1];
    for (int k = 0; k < 3; ++k)
        sum[k] += g_wown.known[i].rgb[k] * (float)d->count;
    sum[3] += (float)d->count;
}

/* That hand's weapon's own colour, 0xRRGGBB; `usual` when none of its textures could be read */
static uint32_t weapon_own_ink(int hand, uint32_t usual)
{
    const float* sum = hand == 1 || hand == 2 ? g_wown.sum[hand - 1] : NULL;
    const float top = sum && sum[3] > 0.0f ? gfx_maxf(sum[0], gfx_maxf(sum[1], sum[2])) : 0.0f;
    if (top <= 0.0f)
        return usual;
    uint32_t ink = 0;
    for (int k = 0; k < 3; ++k)
        ink = ink << 8 | (uint32_t)(sum[k] / top * 255.0f + 0.5f);
    return ink;
}

/* The picture for a glow of this size: the one of its size, a new one, or once all are taken the nearest */
static int weapon_glow_pic(float size)
{
    int near_ = 0;
    if (!g_wglow.npic)
        g_wglow.npic = 1, g_wglow.pic[0].size = 1.0f;
    for (int p = 0; p < g_wglow.npic; ++p)
    {
        if (fabsf(g_wglow.pic[p].size - size) < 0.01f)
            return p;
        if (fabsf(g_wglow.pic[p].size - size) < fabsf(g_wglow.pic[near_].size - size))
            near_ = p;
    }
    if (g_wglow.npic >= WGLOW_SIZES)
        return near_;
    g_wglow.pic[g_wglow.npic].size = size;
    return g_wglow.npic++;
}

/* The draw's vertices and indices copied into the slot: the game writes its own over before the scene ends. 0 when they can't be */
static int weapon_glow_copy(WeaponGlowDraw* k, const GfxDraw* d)
{
    for (int s = 0; s < GFX_NSTREAMS; ++s)
    {
        const void* from = d->data[s] ? d->data[s] : d->buf[s] ? d->cpu[s] : NULL;
        const uint32_t n = d->data[s] ? d->size[s] : d->cpu_size[s];
        if (!from && !d->buf[s])
            continue;
        void* v = from && n && n <= WGLOW_BYTES ? water_copy_room(&k->copy[s], &k->copy_cap[s], n) : NULL;
        if (!v)
            return 0;
        memcpy(v, from, n);
        k->d.data[s] = k->d.cpu[s] = v, k->d.size[s] = k->d.cpu_size[s] = n;
        k->d.buf[s] = NULL, k->d.buf_off[s] = 0;
    }
    if (d->indices)
    {
        const uint32_t n = water_prim_indices(d->prim, d->count) * (d->index_size ? d->index_size : 2);
        void* v = n <= WGLOW_BYTES ? water_copy_room(&k->icopy, &k->icopy_cap, n) : NULL;
        if (!v)
            return 0;
        memcpy(v, d->indices, n);
        k->d.indices = v, k->d.ibuf = NULL, k->d.ibuf_off = 0;
    }
    return 1;
}

/* Made flat: the colour alone (the texture factor's), or under 0 its texture's as the game shows it in full light, its alpha as the
 * game has it for the alpha test, no light, fog or blend, tested against the depth and not written to it, and none of what marks a
 * draw as the scene's */
static void weapon_glow_flat(GfxDraw* d, const float rgb[3])
{
    const int own = rgb[0] < 0.0f;
    for (int i = 0; i < 8 && i < d->fs.nstages; ++i)
        d->fs.st[i].cop = 2, d->fs.st[i].ca1 = own && i ? 1 : 3; /* SELECTARG1, CURRENT or TFACTOR */
    if (own && d->fs.nstages && d->fs.st[0].tex)
        d->fs.st[0].cop = 5, d->fs.st[0].ca1 = 2, d->fs.st[0].ca2 = 3; /* MODULATE2X, TEXTURE, TFACTOR */
    for (int c = 0; c < 3; ++c)
        d->u.tfactor[c] = own ? 1.0f : rgb[c];
    if (!d->fs.alpha_func || d->fs.alpha_func == 8) /* no alpha test: whole, whatever its texture's alpha is for */
    {
        for (int i = 0; i < 8 && i < d->fs.nstages; ++i)
            d->fs.st[i].aop = 2, d->fs.st[i].aa1 = 3; /* SELECTARG1, TFACTOR */
        d->u.tfactor[3] = 1.0f;
    }
    d->vs.lighting = d->vs.specular = 0;
    d->fs.fog = d->fs.specular_add = d->fs.nmap = d->fs.pool = d->fs.hfog = d->fs.wet = d->fs.pom = d->fs.gear_view = 0;
    memset(&d->pipe, 0, sizeof d->pipe);
    d->pipe.write_mask = 0xF; /* (its alpha: where the weapon is, however dark its texture) */
    d->depth.zwrite = d->depth.stencil = 0, d->depth.zfunc = 4; /* LESSEQUAL */
    d->zbias += 1; /* a hair nearer than itself */
    d->caster = d->overlay = d->is_char = d->model = d->sought = 0;
    d->piece = 0, d->piece_draw = 0;
}

/* Whether the draw goes where the world's do (1), or into a see-through character's own picture, which is laid over it (2) */
static int weapon_glow_into(void)
{
    uint32_t face = 0, level = 0;
    const Obj* rt = obj(g_dev.rt);
    const Obj* into = rt ? pixels_of(rt) : NULL;
    const GfxTex* world = g_scene.world ? g_scene.world : g_scene.rt;
    if (!into || !world || !g_scene.draws || g_scene.done || g_scene.world_done)
        return 0;
    if (surface_gpu(rt, &face, &level) == world)
        return !face && !level;
    const Obj* scene = obj(g_scene_obj);
    return g_glow_src && into->guest == g_glow_src && scene && rt->width == scene->width && rt->height == scene->height ? 2 : 0;
}

/* After each draw (draw_packet): a glowing weapon's kept */
static void weapon_glow_keep(const GfxDraw* d)
{
    weapon_own_note(d);
    if (g_wglow.strength <= 0.0f || d->vs.rhw || d->fs.prog || !d->depth.zenable || !d->depth.zwrite || g_wglow.n >= WGLOW_MOST)
        return;
    const int into = weapon_glow_into();
    WeaponGlowDraw** slot = &g_wglow.kept[g_wglow.n];
    if (!into || (!*slot && !(*slot = (WeaponGlowDraw*)calloc(1, sizeof **slot))))
        return;
    WeaponGlowDraw* k = *slot;
    k->d = *d, k->strength = g_wglow.strength, k->pic = weapon_glow_pic(g_wglow.size);
    k->parted = g_wglow.parted;
    memcpy(k->part, g_wglow.part, sizeof k->part);
    if (!weapon_glow_copy(k, d))
        return;
    weapon_glow_flat(&k->d, g_wglow.rgb);
    float jit[2];
    if (into == 2 && gfx_dlss_jitter(jit)) /* as the world's draws are moved, and so its depth (scene_note) */
        memcpy(&k->d.u.pad0[0], &jit[0], 4), memcpy(&k->d.u.pad0[1], &jit[1], 4);
    ++g_wglow.n;
}

/* A texture going away: what's kept no longer reads it (count 0: gfx_draw skips it) */
static void weapon_glow_drop(const GfxTex* t)
{
    for (uint32_t i = 0; t && i < g_wglow.n; ++i)
        for (int j = 0; j < 8; ++j)
            if (g_wglow.kept[i]->d.tex[j] == t)
                g_wglow.kept[i]->d.count = 0;
}

/* The device lost, or none glowing for a while: the pictures let go */
static void weapon_glow_lost(void)
{
    weapon_trails_lost();
    for (int p = 0; p < WGLOW_SIZES; ++p)
        gfx_tex_destroy(g_wglow.pic[p].tex), g_wglow.pic[p].tex = NULL, g_wglow.pic[p].most = 0.0f;
    g_wglow.n = 0, g_wglow.npic = 0;
}

/* Picture p, the scene's size (w x h) */
static GfxTex* weapon_glow_picture(int p, uint32_t w, uint32_t h)
{
    GfxTex** tex = &g_wglow.pic[p].tex;
    if (*tex && (g_wglow.pic[p].w != w || g_wglow.pic[p].h != h))
        gfx_tex_destroy(*tex), *tex = NULL;
    if (!*tex)
        *tex = gfx_tex_create(GFX_TEX_2D, 21 /* D3DFMT_A8R8G8B8 */, w, h, 1, GFX_USE_RT), g_wglow.pic[p].w = w, g_wglow.pic[p].h = h;
    return *tex;
}

/* What isn't between the part's two places cut off the draw, by two of the clip planes (d3d8_clip.h). They're taken to clip space from
 * the scene's view space, where the numbers are small: from the world's, a zone's far corner would have the cut shake */
static void weapon_glow_cut(WeaponGlowDraw* k)
{
    const float *view = g_scene.s.view, *part[2] = { k->part[0], k->part[1] };
    float inv[16], at[2][3], way[3];
    if (!k->parted || !g_scene.cam || k->d.vs.ttf[6] || k->d.vs.ttf[7] || !inv4(g_scene.s.proj, inv))
        return;
    for (int i = 0; i < 2; ++i)
        for (int c = 0; c < 3; ++c)
            at[i][c] = part[i][0] * view[c] + part[i][1] * view[4 + c] + part[i][2] * view[8 + c] + view[12 + c];
    for (int c = 0; c < 3; ++c)
        way[c] = at[1][c] - at[0][c];
    memset(k->d.u.texm[6], 0, 2 * sizeof k->d.u.texm[6]);
    for (int i = 0; i < 2; ++i)
    {
        const float s = i ? -1.0f : 1.0f; /* what's past the first, and before the second */
        const float plane[4] = { s * way[0], s * way[1], s * way[2], -s * (way[0] * at[i][0] + way[1] * at[i][1] + way[2] * at[i][2]) };
        clip_plane_put(&k->d, i, inv, plane);
    }
    k->d.vs.clip = 1;
}

/* The frame's glowing weapons of picture p into it. Each one's colour goes in as its share of the strongest, whose strength the whole
 * is then added at: a faint glow keeps all its shades */
static void weapon_glow_fill(int p, GfxTex* depth, uint32_t w, uint32_t h)
{
    float most = p == 0 ? weapon_fx_glow_most() : 0.0f;
    for (uint32_t i = 0; i < g_wglow.n; ++i)
        if (g_wglow.kept[i]->pic == p)
            most = gfx_maxf(most, g_wglow.kept[i]->strength);
    if (most <= 0.0f || !weapon_glow_picture(p, w, h))
        return;
    const uint32_t vp[6] = { 0, 0, w, h, 0, 0x3F800000u };
    gfx_set_targets(g_wglow.pic[p].tex, 0, 0, depth);
    gfx_clear(0, NULL, 1, 0, 1.0f, 0, vp);
    for (uint32_t i = 0; i < g_wglow.n; ++i)
    {
        WeaponGlowDraw* k = g_wglow.kept[i];
        if (k->pic != p)
            continue;
        for (int c = 0; c < 3; ++c)
            k->d.u.tfactor[c] *= k->strength / most;
        weapon_glow_cut(k);
        gfx_draw(&k->d);
    }
    if (p == 0)
        weapon_fx_glow(&g_scene.s, most);
    g_wglow.pic[p].most = most;
}

/* At the scene's end (scene_finish), before its effects: the frame's glowing weapons into their pictures */
static void weapon_glow_scene(GfxTex* color, GfxTex* depth)
{
    uint32_t w = 0, h = 0, face = 0, level = 0;
    const Obj* scene = obj(g_scene_obj);
    for (int p = 0; p < WGLOW_SIZES; ++p)
        g_wglow.pic[p].most = 0.0f;
    if ((!g_wglow.n && weapon_fx_glow_most() <= 0.0f) || !color || !depth || !scene || surface_gpu(scene, &face, &level) != color)
        return;
    d3d8_scene_size(&w, &h);
    if (!w || !h)
        return;
    weapon_glow_pic(1.0f); /* (the first is the usual size's, whatever is kept) */
    for (int p = 0; p < g_wglow.npic; ++p)
        weapon_glow_fill(p, depth, w, h);
    gfx_set_targets(color, 0, 0, depth);
}

/* ... and after them, before the game's own effects are drawn over the scene: the pictures' glow added to it */
static void weapon_glow_lay(GfxTex* color, GfxTex* depth)
{
    for (int p = 0; p < WGLOW_SIZES; ++p)
    {
        const float most = g_wglow.pic[p].most;
        if (most <= 0.0f || !g_wglow.pic[p].tex)
            continue;
        g_wglow.pic[p].most = 0.0f;
        gfx_set_targets(color, 0, 0, depth);
        const float tint[4] = { g_wglow.pic[p].size, (float)g_wglow.finer, 0.0f, -most }; /* (under 0: added light, gfx.h gfx_glow) */
        gfx_glow(g_wglow.pic[p].tex, tint, NULL);
    }
}

/* At Present: the frame's are done with, and after a while without any, their memory and the pictures */
static void weapon_glow_present(void)
{
    g_wglow.idle = weapon_fx_present() || g_wglow.n ? 0 : g_wglow.idle + 1;
    g_wglow.n = 0, g_wglow.npic = 0;
    if (g_wglow.idle != WGLOW_IDLE)
        return;
    weapon_glow_lost();
    for (uint32_t i = 0; i < WGLOW_MOST && g_wglow.kept[i]; ++i)
    {
        for (int s = 0; s < GFX_NSTREAMS; ++s)
            free(g_wglow.kept[i]->copy[s]);
        free(g_wglow.kept[i]->icopy), free(g_wglow.kept[i]), g_wglow.kept[i] = NULL;
    }
}
