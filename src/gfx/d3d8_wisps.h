/* The weathers' soft sprites (d3d8_weather.h's WX_MOTE, WX_WISP and WX_LEAF): the dust and the mist the wind carries, the specks of
 * fine dust in it and the leaves, drawn by a pixel function of their own (gfx_hlsl_wisp.h, GfxFsKey.rain 4) over a copy of the
 * scene's depth. They were streaks and fans of plain colour, and read as square brown pixels flying past. A wisp is a body in the
 * world: an ellipsoid lying along the wind, which the pixel function looks through. Its quad only covers it, so going round it
 * shows its other side; as a picture facing the camera it turned on the spot with every turn of the view (2026-12-19).
 * Without the depth's copy (g_wx_soft.ready 0) a wisp and a speck are the plain dots of the other weathers, a leaf a diamond.
 * d3d8_weather.h includes this; it is no file of its own. */
#pragma once

typedef struct WxVert
{
    float p[3];
    uint32_t colour;
    float q[4];    /* where on the quad (a wisp: in its body's own space), the kind and the seed (gfx_hlsl_wisp.h) */
    float clip[3]; /* the corner's clip x, y and w */
    float longer;  /* how many times as long as it's wide */
    float eye[4];  /* a wisp: the camera in its body's space */
} WxVert;

#define WX_SOFT_VERTS 49152u /* 8192 sprites in view */
static struct
{
    WxVert v[WX_SOFT_VERTS];
    uint32_t n;
    int ready;        /* this scene's copies are there (weather_pass) */
    float vpm[16];    /* the scene's view and projection */
    float pixel;      /* a pixel's size at a yalm's depth */
    float haze[3];    /* the fog's colour, which a wisp is partly */
} g_wx_soft;

static int wx_soft_any(void) { return g_wx_amt[1] > 0.001f || g_wx_amt[2] > 0.001f; }

/* the scene's matrices and colours for the frame's sprites */
static void wx_soft_begin(const GfxScene* s)
{
    g_wx_soft.n = 0;
    mat_mul(g_wx_soft.vpm, s->view, s->proj);
    g_wx_soft.pixel = 2.0f * g_wx_view[1] / (s->vp[3] ? (float)s->vp[3] : 1.0f);
    memcpy(g_wx_soft.haze, s->fogcolor, sizeof g_wx_soft.haze);
}

/* what a quad is of: 0 a speck, 1 a wisp, 2 a leaf; its seed; a wisp's length in widths, the camera in its body's space and the
 * quad's half axes there */
typedef struct WxBody
{
    int kind;
    float seed, longer, eye[3], u[3], v[3];
} WxBody;

/* a quad round p, `along` and `across` its half axes */
static void wx_quad(const float p[3], const float along[3], const float across[3], const WxBody* body, uint32_t colour)
{
    static const float corner[6][2] = { { -1, -1 }, { 1, -1 }, { 1, 1 }, { -1, -1 }, { 1, 1 }, { -1, 1 } };
    const float* m = g_wx_soft.vpm;
    if (g_wx_soft.n + 6 > WX_SOFT_VERTS)
        return;
    for (int i = 0; i < 6; ++i)
    {
        WxVert* o = &g_wx_soft.v[g_wx_soft.n++];
        const float x = corner[i][0], y = corner[i][1];
        for (int a = 0; a < 3; ++a)
        {
            o->p[a] = p[a] + along[a] * x + across[a] * y;
            o->q[a] = body->u[a] * x + body->v[a] * y;
            o->eye[a] = body->eye[a];
        }
        o->q[3] = (float)body->kind + 0.05f + 0.9f * body->seed, o->eye[3] = 0.0f;
        o->colour = colour;
        for (int a = 0; a < 3; ++a)
        {
            const int c = a == 2 ? 3 : a;
            o->clip[a] = o->p[0] * m[c] + o->p[1] * m[4 + c] + o->p[2] * m[8 + c] + m[12 + c];
        }
        o->longer = body->longer;
    }
}

/* a flat sprite, a speck or a leaf */
static void wx_flat(const float p[3], const float along[3], const float across[3], int kind, float seed, uint32_t colour)
{
    const WxBody body = { kind, seed, 1.0f, { 0 }, { 1, 0, 0 }, { 0, 1, 0 } };
    wx_quad(p, along, across, &body, colour);
}

/* a speck (its radius r, drawn out by how far it moves in a 120th of a second), `dist` from the camera, moving at vel; c its
 * colour and a its alpha */
static void wx_speck(const WxPart* q, float r, const float vel[3], const float eye[3], float dist, const float c[3], float a)
{
    float n[3], along[3], across[3];
    for (int i = 0; i < 3; ++i)
        n[i] = (q->p[i] - eye[i]) / fmaxf(dist, 1e-3f);
    const float into = vel[0] * n[0] + vel[1] * n[1] + vel[2] * n[2];
    for (int i = 0; i < 3; ++i)
        along[i] = vel[i] - n[i] * into;
    float l = sqrtf(along[0] * along[0] + along[1] * along[1] + along[2] * along[2]);
    const float moves = l; /* how fast it goes across the view */
    if (l < 1e-3f)         /* (still, or straight at it: level) */
        along[0] = -n[2], along[1] = 0.0f, along[2] = n[0], l = fmaxf(sqrtf(n[0] * n[0] + n[2] * n[2]), 1e-3f);
    for (int i = 0; i < 3; ++i)
        along[i] /= l;
    across[0] = n[1] * along[2] - n[2] * along[1], across[1] = n[2] * along[0] - n[0] * along[2], across[2] = n[0] * along[1] - n[1] * along[0];
    const float least = 1.1f * g_wx_soft.pixel * dist; /* never under a pixel or so: fainter in place of smaller */
    a *= saturate_f((dist - 1.0f) / 2.5f);             /* (one at the lens is a big blob) */
    if (r < least)
        a *= fmaxf(r / least, 0.35f), r = least;
    for (int i = 0; i < 3; ++i)
        along[i] *= r + moves * 0.008f, across[i] *= r;
    wx_flat(q->p, along, across, 0, q->seed, wx_colour(c, a));
}

/* a wisp: an ellipsoid r across, `stretch` times as long along the wind's heading and flatter than it's wide, set in the world
 * whatever the camera does. In its body's space (a ball of radius 1) the quad goes through its middle square to the line from the
 * camera, as big as the ball's outline is from there. Faded out as the camera comes up to it: inside there's no outline */
static void wx_wisp(const WxPart* q, float r, float stretch, const float head[2], const float eye[3], float c[3], float a)
{
    const float half[3] = { r * stretch, r * 0.7f, r };
    const float axis[3][3] = { { head[0], 0.0f, head[1] }, { 0.0f, 1.0f, 0.0f }, { -head[1], 0.0f, head[0] } };
    WxBody b = { 1, q->seed, stretch, { 0 }, { 0 }, { 0 } };
    for (int i = 0; i < 3; ++i)
        for (int k = 0; k < 3; ++k)
            b.eye[i] += (eye[k] - q->p[k]) * axis[i][k] / half[i];
    const float f = sqrtf(b.eye[0] * b.eye[0] + b.eye[1] * b.eye[1] + b.eye[2] * b.eye[2]);
    a *= saturate_f((f - 1.15f) / 0.9f);
    if (a < 0.004f)
        return;
    const float m[3] = { b.eye[0] / f, b.eye[1] / f, b.eye[2] / f };
    const float flat = sqrtf(m[0] * m[0] + m[2] * m[2]), outline = 1.02f * f / sqrtf(f * f - 1.0f);
    if (flat > 0.05f)
        b.u[0] = -m[2] / flat, b.u[2] = m[0] / flat;
    else /* (straight over or under it) */
        b.u[0] = 1.0f, b.u[1] = -m[0] / m[1];
    b.v[0] = m[1] * b.u[2] - m[2] * b.u[1], b.v[1] = m[2] * b.u[0] - m[0] * b.u[2], b.v[2] = m[0] * b.u[1] - m[1] * b.u[0];
    float along[3] = { 0 }, across[3] = { 0 };
    for (int i = 0; i < 3; ++i)
    {
        b.u[i] *= outline, b.v[i] *= outline;
        for (int k = 0; k < 3; ++k)
            along[k] += b.u[i] * half[i] * axis[i][k], across[k] += b.v[i] * half[i] * axis[i][k];
    }
    for (int i = 0; i < 3; ++i) /* a haze takes the air's colour */
        c[i] += (g_wx_soft.haze[i] - c[i]) * 0.35f;
    wx_quad(q->p, along, across, &b, wx_colour(c, a));
}

/* the frame's sprites in one blended draw (base: wx_draw's, its targets, matrices and fog) */
static void wx_soft_draw(const GfxScene* s, GfxDraw* base)
{
    if (!g_wx_soft.n || !g_wx_soft.ready)
        return;
    water_pass_draw(base, g_water_late.c, g_water_late.d, g_water_late.w, g_water_late.h, s);
    base->fs.water = 0, base->fs.rain = 4;
    base->tex[6] = NULL, base->fs.st[6].tex = 0; /* (the depth's copy alone) */
    base->u.texm[6][0] = (float)g_wx_clock;
    base->vs.el[GFX_R_TEXCOORD0] = (GfxElem){ 1, 0, GFX_FLOAT4, 0 };
    base->vs.el[GFX_R_TEXCOORD0 + 1] = (GfxElem){ 1, 0, GFX_FLOAT4, 0 };
    base->vs.el[GFX_R_TEXCOORD0 + 2] = (GfxElem){ 1, 0, GFX_FLOAT4, 0 };
    base->vs.ntex = 3, base->vs.tci[0] = 0, base->vs.tci[1] = 1, base->vs.tci[2] = 2;
    base->depth.zfunc = 8; /* always: the pixel function holds each against the depth's copy, a wisp by where its body is */
    base->u.offset[GFX_R_DIFFUSE] = (int32_t)offsetof(WxVert, colour);
    base->u.offset[GFX_R_TEXCOORD0] = (int32_t)offsetof(WxVert, q);
    base->u.offset[GFX_R_TEXCOORD0 + 1] = (int32_t)offsetof(WxVert, clip);
    base->u.offset[GFX_R_TEXCOORD0 + 2] = (int32_t)offsetof(WxVert, eye);
    base->u.stride[0] = (int32_t)sizeof(WxVert);
    base->data[0] = g_wx_soft.v, base->size[0] = g_wx_soft.n * (uint32_t)sizeof(WxVert);
    base->count = g_wx_soft.n / 3;
    gfx_draw(base);
}
