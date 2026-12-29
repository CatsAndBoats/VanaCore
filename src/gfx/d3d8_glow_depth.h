/* d3d8.c's glowing and see-through characters in the world's depth (glow_depth): an include unit of d3d8.c, before
 * draw_packet. It uses that file's statics and is no file of its own.
 *
 * The game draws a summon or trust with a glow, and any character it shows see-through (fading out as a summon is released,
 * fading in as one arrives, Invisible, near the camera), alone into a full-size picture of its own (g_glow_src) that shares the
 * world's depth, then lays that picture over the scene as one screen quad whose diffuse alpha is the body's own (0x80 solid,
 * less see-through; MODULATE2X, alpha test, SRCALPHA/INVSRCALPHA). In VanaCore the world's depth never had it: every effect
 * that reads the depth took its pixels for whatever stood behind it, and Fenrir looked see-through to True Sky's clouds. So each
 * of its 3D draws is drawn again into the world's depth, no colour, with the world's camera.
 *
 * But only a solid body's. A see-through one in the depth had the effects work out the ground behind it at the body's distance
 * where the ground showed through it: its shadows, occlusion, fog, depth of field and Living Sand there were the body's, and
 * the temporal pass, which keeps no history for what moved, laid their raw grain over the sand and grass seen through a
 * fading summon until it was gone (a player's report: a summon released in the Dunes by day). The body's alpha comes only
 * with its quad, after its draws, so each body's quad is noted (glow_body_laid) and the frame after takes its depth by it:
 * one frame late as a body starts to fade, and none on the first frame a body is seen.
 *
 * In the depth it's a character of the world's, and it's handed over as one (GfxDraw.caster, scene_caster): else the sun's shading
 * had no smooth normals for it (vn_replay draws the casters') and shaded it polygon by polygon, flat triangles with hard edges where
 * the characters beside it are round (the avatars of a Rhapsodies cutscene, 2026-12-19). It casts its shadow with them too.
 *
 * Each body's distance from the camera goes with its glow (glow_body_away), for the grass in front of it (gfx_glow_over_grass). */
#pragma once

#define GLOW_BODIES 16    /* bodies noted a frame */
#define GLOW_BODY_SOLID 0x80 /* the quad's diffuse alpha for a solid body (MODULATE2X: 0x80 is all of it) */

typedef struct
{
    uint32_t key;  /* the body's first 3D draw's texture (guest pointer): which body it is from frame to frame */
    uint8_t alpha; /* its quad's diffuse alpha */
    uint8_t used;  /* (the frame before's: taken by a body this frame) */
} GlowBody;

static GlowBody g_glow_bodies[2][GLOW_BODIES]; /* [0] this frame's, [1] the frame before's */
static int g_glow_nbodies[2];
static int g_glow_body = -1;       /* this frame's body being drawn into the picture (an index into [0]), -1 none */
static int g_glow_body_depth;      /* ... and whether its draws go into the world's depth */

static float g_glow_away[3];       /* how far its vertices are: the nearest, then their sum and number */

/* The distances of a draw's vertices (16 of them at most, spread over it) added to its body's */
static void glow_body_reach(const GfxDraw* d)
{
    const GfxElem* e = &d->vs.el[GFX_R_POSITION];
    if (d->vs.prog || !e->used || e->stream >= GFX_NSTREAMS || (e->type != GFX_FLOAT3 && e->type != GFX_FLOAT4))
        return;
    const uint8_t* p = (const uint8_t*)d->cpu[e->stream];
    const uint32_t bytes = d->cpu_size[e->stream], stride = (uint32_t)d->u.stride[e->stream];
    const int32_t at = d->u.offset[GFX_R_POSITION];
    if (!p || !stride || at < 0 || bytes < (uint32_t)at + 12u)
        return;
    const uint32_t n = (bytes - (uint32_t)at - 12u) / stride + 1u, step = n > 16 ? n / 16 : 1;
    const float* m = d->u.wvp;
    for (uint32_t i = 0; i < n; i += step)
    {
        float v[3];
        memcpy(v, p + at + (size_t)i * stride, sizeof v);
        float w = v[0] * m[3] + v[1] * m[7] + v[2] * m[11] + m[15];
        if (!(w < 1e5f)) /* (a NaN too) */
            continue;
        w = w > 0.05f ? w : 0.05f; /* (beside the camera or behind it) */
        g_glow_away[0] = g_glow_away[2] == 0.0f || w < g_glow_away[0] ? w : g_glow_away[0];
        g_glow_away[1] += w, g_glow_away[2] += 1.0f;
    }
}

/* How far from the camera the body in the picture starts, and its middle is (gfx_glow's away); NULL not known */
static const float* glow_body_away(void)
{
    static float away[2];
    if (g_glow_away[2] == 0.0f)
        return NULL;
    away[0] = g_glow_away[0], away[1] = g_glow_away[1] / g_glow_away[2];
    return away;
}

/* The frame before's alpha for the body whose first draw has `key` (the first not yet taken, for two of one model), or -1 */
static int glow_body_before(uint32_t key)
{
    for (int i = 0; i < g_glow_nbodies[1]; ++i)
    {
        GlowBody* b = &g_glow_bodies[1][i];
        if (!b->used && b->key == key)
            return b->used = 1, b->alpha;
    }
    return -1;
}

/* A 3D draw into the picture: the first since the last quad starts a body, its depth taken if it was solid the frame before */
static void glow_body_drawn(void)
{
    if (g_glow_body >= 0)
        return;
    memset(g_glow_away, 0, sizeof g_glow_away);
    if (g_glow_nbodies[0] >= GLOW_BODIES)
    {
        g_glow_body_depth = 0;
        return;
    }
    const uint32_t key = g_dev.cur.tex[0];
    g_glow_body = g_glow_nbodies[0]++;
    g_glow_bodies[0][g_glow_body].key = key, g_glow_bodies[0][g_glow_body].alpha = 0, g_glow_bodies[0][g_glow_body].used = 0;
    g_glow_body_depth = glow_body_before(key) >= GLOW_BODY_SOLID;
}

/* A screen-space draw from the picture into another target, not the small one it's shrunk into: the body's quad, its alpha
 * noted for the frame after */
static void glow_body_laid(const GfxDraw* d, const Obj* into)
{
    if (!d->vs.rhw || g_dev.cur.tex[0] != g_glow_src || !into || into->guest == g_glow_src || into->guest == g_glow_dst)
        return;
    uint32_t c = 0xFFFFFFFFu; /* (no diffuse: D3D's white) */
    const GfxElem* e = &d->vs.el[GFX_R_DIFFUSE];
    if (e->used && e->type == GFX_D3DCOLOR && d->cpu[e->stream])
        memcpy(&c, (const uint8_t*)d->cpu[e->stream] + d->u.offset[GFX_R_DIFFUSE], 4);
    if (g_glow_body >= 0)
        g_glow_bodies[0][g_glow_body].alpha = (uint8_t)(c >> 24);
    g_glow_body = -1;
}

/* At Present: this frame's bodies are the frame before's for the next */
static void glow_depth_present(void)
{
    memcpy(g_glow_bodies[1], g_glow_bodies[0], sizeof g_glow_bodies[0]);
    g_glow_nbodies[1] = g_glow_nbodies[0], g_glow_nbodies[0] = 0, g_glow_body = -1;
}

/* After each draw (draw_packet): a solid body's 3D into the picture drawn again into the world's depth, no colour, as the world's
 * characters are: a caster when one of theirs would be */
static void glow_depth(GfxDraw* d)
{
    if (!g_glow_src)
        return;
    const Obj* rt = obj(g_dev.rt);
    const Obj* into = rt ? pixels_of(rt) : NULL;
    if (d->vs.rhw)
    {
        glow_body_laid(d, into);
        return;
    }
    const Obj* scene = obj(g_scene_obj);
    /* (not the world's own target: a heat haze shrinks the scene itself the same way, and g_glow_src is then the world's) */
    if (!into || into->guest != g_glow_src || !scene || g_dev.rt == g_scene_obj || pixels_of(scene) == into)
        return;
    glow_body_drawn();
    glow_body_reach(d);
    if (!g_glow_body_depth || !d->depth.zenable || !d->depth.zwrite || !g_grass_depth || !g_scene.world || g_scene.done ||
        rt->width != scene->width || rt->height != scene->height)
        return;
    const uint8_t was_mask = d->pipe.write_mask;
    float was_jit[2];
    memcpy(was_jit, d->u.pad0, sizeof was_jit);
    float jit[2];
    if (gfx_dlss_jitter(jit)) /* as the world's draws are moved (scene_note) */
        memcpy(&d->u.pad0[0], &jit[0], 4), memcpy(&d->u.pad0[1], &jit[1], 4);
    d->pipe.write_mask = 0;
    scene_caster(d, g_scene.world, &g_dev.cur, &g_scene.s, 0, 0); /* (d3d8_casters.h) */
    gfx_set_targets(g_scene.world, 0, 0, g_grass_depth);
    gfx_draw(d);
    d->pipe.write_mask = was_mask, d->caster = 0, d->mover = 0;
    memcpy(d->u.pad0, was_jit, sizeof was_jit);
    apply_targets();
}
