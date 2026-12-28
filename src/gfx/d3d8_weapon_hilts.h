/* d3d8_weapon_fx.h's light sabers' hilts (vana.world.saber's `hilt`): an include unit of it, after its rods. It uses that file's
 * statics and is no file of its own.
 *
 * Each is a small model made here out of turned parts, strips, boxes and rings, of a thousand or so faces, the first time it's drawn;
 * and again more plainly for one that's far away, where it's a few pixels wide. It's lit a vertex at a time as metal is: the streak of
 * light that runs along anything turned on a lathe, a fainter one on its far side, dark between them, and its own blade's light on the
 * end nearest it. No picture is used. */
#pragma once

#define WFX_HILTS 256 /* the most a frame */

/* What a part's made of: its colour, how much it shines as metal does, and how sharp a light is on it */
enum { HILT_STEEL, HILT_CHROME, HILT_GUN, HILT_BLACK, HILT_BRASS, HILT_COPPER, HILT_LEATHER, HILT_RED, HILT_VOID, HILT_MADE_OF };
static const struct { float rgb[3], metal, gloss; } HILT_OF[HILT_MADE_OF] = {
    { { 0.66f, 0.68f, 0.72f }, 1.0f, 0.5f },  { { 0.86f, 0.88f, 0.92f }, 1.0f, 1.0f },  { { 0.23f, 0.24f, 0.27f }, 1.0f, 0.7f },
    { { 0.050f, 0.050f, 0.056f }, 0.0f, 0.25f }, { { 0.86f, 0.62f, 0.27f }, 1.0f, 0.7f }, { { 0.80f, 0.42f, 0.25f }, 1.0f, 0.7f },
    { { 0.25f, 0.13f, 0.065f }, 0.0f, 0.10f }, { { 0.75f, 0.05f, 0.03f }, 0.0f, 0.8f }, { { 0.015f, 0.015f, 0.018f }, 0.0f, 0.0f },
};

/* ---- the models ---- */

/* A corner: along the hilt from the hand to the blade, and across it, in yalms; which way it faces; what it's of; how much light gets
 * to it */
typedef struct HiltVert
{
    float p[3], n[3];
    uint8_t of, open, pad[2];
} HiltVert;
typedef struct HiltMesh
{
    HiltVert* v; /* fours */
    uint32_t n, cap;
    int round; /* how many sides a round part has */
} HiltMesh;
/* Where a part stands: from, the way it goes, and two ways across */
typedef struct HiltFrame { float o[3], a[3], x[3], y[3]; } HiltFrame;
/* A turned part's outline: how far along, how far out; and from here on what it's of, how open to the light, and how much farther
 * along its x side is than its middle, to cut it at a slant */
typedef struct HiltTurn { float a, r; int of; float open, slant; } HiltTurn;

static const HiltFrame HILT_ALONG = { { 0, 0, 0 }, { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } };

static void hilt_face(HiltMesh* m, const float p[4][3], const float n[4][3], int of, const float open[4])
{
    if (m->n + 4 > m->cap)
    {
        const uint32_t cap = m->cap * 2 + 2048;
        HiltVert* v = (HiltVert*)realloc(m->v, (size_t)cap * sizeof *v);
        if (!v)
            return;
        m->v = v, m->cap = cap;
    }
    for (int k = 0; k < 4; ++k)
    {
        HiltVert* v = &m->v[m->n++];
        memcpy(v->p, p[k], sizeof v->p), memcpy(v->n, n[k], sizeof v->n);
        v->of = (uint8_t)of, v->open = (uint8_t)(saturate_f(open[k]) * 255.0f);
    }
}
static void hilt_out(float* o, const HiltFrame* f, float a, float x, float y, int point)
{
    for (int c = 0; c < 3; ++c)
        o[c] = (point ? f->o[c] : 0.0f) + f->a[c] * a + f->x[c] * x + f->y[c] * y;
}

/* Which way the outline faces between two of its points: along, and out */
static void hilt_facing(const HiltTurn* t, float o[2])
{
    const float da = t[1].a - t[0].a, dr = t[1].r - t[0].r, l = sqrtf(da * da + dr * dr);
    o[0] = l > 1e-6f ? -dr / l : 0.0f, o[1] = l > 1e-6f ? da / l : 0.0f;
}
/* A part turned on a lathe. Where its outline bends gently it's rounded, else it has an edge */
static void hilt_turned(HiltMesh* m, const HiltFrame* f, const HiltTurn* t, int count)
{
    for (int i = 0; i + 1 < count; ++i)
    {
        float way[3][2], at[2][2];
        hilt_facing(t + i, way[1]);
        memcpy(way[0], way[1], sizeof way[0]), memcpy(way[2], way[1], sizeof way[2]);
        if (i > 0)
            hilt_facing(t + i - 1, way[0]);
        if (i + 2 < count)
            hilt_facing(t + i + 1, way[2]);
        for (int k = 0; k < 2; ++k)
        {
            const float* other = way[k * 2];
            const int soft = other[0] * way[1][0] + other[1] * way[1][1] > 0.8f;
            for (int c = 0; c < 2; ++c)
                at[k][c] = soft ? 0.5f * (other[c] + way[1][c]) : way[1][c];
        }
        for (int s = 0; s < m->round; ++s)
        {
            float p[4][3], n[4][3];
            const float open[4] = { t[i].open, t[i].open, t[i].open, t[i].open };
            for (int k = 0; k < 4; ++k)
            {
                const int end = k == 1 || k == 2, turn = s + (k >> 1);
                const float w = 6.2831853f * (float)turn / (float)m->round, cx = cosf(w), cy = sinf(w);
                hilt_out(p[k], f, t[i + end].a + t[i + end].slant * cx, t[i + end].r * cx, t[i + end].r * cy, 1);
                hilt_out(n[k], f, at[end][0], at[end][1] * cx, at[end][1] * cy, 0);
            }
            hilt_face(m, p, n, t[i].of, open);
        }
    }
}

/* A block on the hilt's side at `turn` round it (radians): from a0 to a1 along, `wide` across, its foot `r` from the middle and `high`
 * above that; its top narrower by `bevel` all round */
typedef struct HiltBlock { float a0, a1, turn, wide, r, high, bevel; int of; } HiltBlock;
static void hilt_block(HiltMesh* m, const HiltBlock* b)
{
    const float a0 = b->a0, a1 = b->a1, r = b->r;
    const float u[2] = { cosf(b->turn), sinf(b->turn) };
    float c[8][3], p[4][3], n[4][3];
    const float open[4] = { 1, 1, 1, 1 }, sides[4] = { 0.55f, 1, 1, 0.55f };
    for (int k = 0; k < 8; ++k)
    {
        const float in = k >= 4 ? b->bevel : 0.0f, h = k >= 4 ? r + b->high : r;
        const float a = (k & 3) == 0 || (k & 3) == 3 ? a0 + in : a1 - in, w = (k & 3) < 2 ? -0.5f * b->wide + in : 0.5f * b->wide - in;
        c[k][0] = a, c[k][1] = u[0] * h - u[1] * w, c[k][2] = u[1] * h + u[0] * w;
    }
    for (int side = 0; side < 5; ++side)
    {
        const int next = (side + 1) & 3;
        const int of4[4] = { side < 4 ? side : 4, side < 4 ? side + 4 : 5, side < 4 ? next + 4 : 6, side < 4 ? next : 7 };
        for (int k = 0; k < 4; ++k)
            memcpy(p[k], c[of4[k]], sizeof p[k]);
        float e0[3], e1[3], way[3];
        for (int k = 0; k < 3; ++k)
            e0[k] = p[1][k] - p[0][k], e1[k] = p[3][k] - p[0][k];
        wfx_cross(way, e0, e1), wfx_unit(way);
        const float mid[3] = { p[0][0] - 0.5f * (a0 + a1), p[0][1] - u[0] * r * 0.9f, p[0][2] - u[1] * r * 0.9f };
        const float sign = wfx_dot(way, mid) < 0.0f ? -1.0f : 1.0f;
        for (int k = 0; k < 4; ++k)
            for (int j = 0; j < 3; ++j)
                n[k][j] = way[j] * sign;
        hilt_face(m, p, n, b->of, side < 4 ? sides : open);
    }
}
/* `count` such blocks round it */
static void hilt_strips(HiltMesh* m, int count, float a0, float a1, float r, float high, float share, int of)
{
    const float wide = 6.2831853f * r / (float)count * share;
    for (int i = 0; i < count; ++i)
        hilt_block(m, &(HiltBlock){ a0, a1, 6.2831853f * ((float)i + 0.5f) / (float)count, wide, r - 0.001f, high + 0.001f, 0.0012f, of });
}
/* A round part standing out of its side, turned to that outline */
static void hilt_stud(HiltMesh* m, float a, float turn, const HiltTurn* t, int count)
{
    const float u[2] = { cosf(turn), sinf(turn) };
    const HiltFrame f = { { a, 0, 0 }, { 0, u[0], u[1] }, { 1, 0, 0 }, { 0, -u[1], u[0] } };
    hilt_turned(m, &f, t, count);
}
static void hilt_button(HiltMesh* m, float a, float turn, float r, float high, float wide, int of)
{
    const HiltTurn t[5] = { { r, wide * 1.35f, HILT_GUN, 0.7f, 0 }, { r + high * 0.4f, wide * 1.35f, HILT_GUN, 0.7f, 0 }, { r + high * 0.4f, wide, of, 1, 0 },
                            { r + high, wide * 0.85f, of, 1, 0 }, { r + high, 0, of, 1, 0 } };
    hilt_stud(m, a, turn, t, 5);
}
/* A ring to hang it by: its middle, how big, how thick */
static void hilt_ring(HiltMesh* m, float a, float big, float thick, int of)
{
    const int round = m->round > 16 ? 16 : 10, sides = m->round > 16 ? 6 : 4;
    const float open[4] = { 1, 1, 1, 1 };
    for (int i = 0; i < round; ++i)
        for (int s = 0; s < sides; ++s)
        {
            float p[4][3], n[4][3];
            for (int k = 0; k < 4; ++k)
            {
                const float w = 6.2831853f * (float)(i + (k >> 1)) / (float)round, q = 6.2831853f * (float)(s + (k == 1 || k == 2)) / (float)sides;
                const float way[3] = { cosf(w) * cosf(q), sinf(w) * cosf(q), sinf(q) };
                p[k][0] = a + cosf(w) * big + way[0] * thick, p[k][1] = sinf(w) * big + way[1] * thick, p[k][2] = way[2] * thick;
                memcpy(n[k], way, sizeof way);
            }
            hilt_face(m, p, n, of, open);
        }
}

#define HILT_TURNED(m, ...)                                                       \
    do                                                                            \
    {                                                                             \
        const HiltTurn turned_[] = { __VA_ARGS__ };                               \
        hilt_turned(m, &HILT_ALONG, turned_, (int)(sizeof turned_ / sizeof turned_[0])); \
    } while (0)

/* Grooves from a0 to a1: `count` of them between ridges of r, cut to `deep`; `lean` as a slant, one way and then the other, as a cord
 * wound round it */
typedef struct HiltGrooves { float a0, a1; int count; float r, deep, lean; int ridge, groove; } HiltGrooves;
static void hilt_grooves(HiltMesh* m, const HiltGrooves* g)
{
    const float step = (g->a1 - g->a0) / (float)g->count, r = g->r, deep = g->deep;
    const int ridge = g->ridge;
    for (int i = 0; i < g->count; ++i)
    {
        const float a = g->a0 + step * (float)i, s0 = (i & 1) ? g->lean : -g->lean;
        const HiltTurn t[4] = { { a + step * 0.12f, deep - 0.001f, ridge, 0.7f, s0 }, { a + step * 0.26f, r, ridge, 1, s0 },
                                { a + step * 0.86f, r, ridge, 0.7f, s0 }, { a + step, deep - 0.001f, ridge, 1, s0 } };
        hilt_turned(m, &HILT_ALONG, t, 4);
    }
    HILT_TURNED(m, { g->a0, deep, g->groove, 0.45f, 0 }, { g->a1, deep, g->groove, 1, 0 });
}

/* The mouth the blade comes out of: over the lip at `a`, `r` across, and down inside */
#define HILT_MOUTH(a, r, of, slant) \
    { (a), (r), of, 1, slant }, { (a) + 0.002f, (r) - 0.0025f, of, 1, slant }, { (a) + 0.002f, (r) - 0.005f, HILT_GUN, 0.6f, slant }, \
    { (a) - 0.035f, (r) - 0.006f, HILT_VOID, 1, 0 }, { (a) - 0.035f, 0, HILT_VOID, 1, 0 }

/* A steel tube with rubber strips, a control box and a flared mouth cut at a slant */
static void hilt_classic(HiltMesh* m)
{
    HILT_TURNED(m, { -0.170f, 0, HILT_GUN, 1, 0 }, { -0.170f, 0.017f, HILT_STEEL, 1, 0 }, { -0.166f, 0.0225f, HILT_STEEL, 1, 0 }, { -0.154f, 0.0225f, HILT_STEEL, 0.6f, 0 },
                { -0.153f, 0.0200f, HILT_GUN, 0.5f, 0 }, { -0.149f, 0.0200f, HILT_STEEL, 0.6f, 0 }, { -0.148f, 0.0225f, HILT_STEEL, 1, 0 }, { -0.140f, 0.0225f, HILT_STEEL, 0.7f, 0 },
                { -0.138f, 0.0205f, HILT_STEEL, 0.75f, 0 }, { -0.034f, 0.0205f, HILT_CHROME, 1, 0 }, { -0.032f, 0.0225f, HILT_CHROME, 1, 0 }, { -0.022f, 0.0225f, HILT_CHROME, 0.7f, 0 },
                { -0.020f, 0.0205f, HILT_STEEL, 1, 0 }, { 0.070f, 0.0205f, HILT_GUN, 0.5f, 0 }, { 0.071f, 0.0180f, HILT_GUN, 0.5f, 0 }, { 0.076f, 0.0180f, HILT_CHROME, 0.7f, 0 },
                { 0.077f, 0.0225f, HILT_CHROME, 1, 0 }, { 0.084f, 0.0225f, HILT_GUN, 0.5f, 0 }, { 0.085f, 0.0180f, HILT_GUN, 0.5f, 0 }, { 0.090f, 0.0180f, HILT_STEEL, 0.7f, 0 },
                { 0.092f, 0.0230f, HILT_STEEL, 1, 0 }, { 0.112f, 0.0240f, HILT_CHROME, 1, 0.003f }, { 0.122f, 0.0290f, HILT_CHROME, 1, 0.008f }, HILT_MOUTH(0.146f, 0.0290f, HILT_CHROME, 0.013f));
    hilt_strips(m, 7, -0.134f, -0.042f, 0.0205f, 0.0042f, 0.60f, HILT_BLACK);
    hilt_block(m, &(HiltBlock){ 0.000f, 0.058f, 0, 0.020f, 0.0175f, 0.0085f, 0.0018f, HILT_BLACK });
    hilt_block(m, &(HiltBlock){ 0.005f, 0.026f, 0, 0.0115f, 0.0255f, 0.0014f, 0.0008f, HILT_BRASS });
    hilt_button(m, 0.043f, 0, 0.0250f, 0.0040f, 0.0040f, HILT_RED);
    hilt_block(m, &(HiltBlock){ 0.018f, 0.044f, 3.1416f, 0.010f, 0.0195f, 0.0045f, 0.0012f, HILT_GUN });
    hilt_ring(m, -0.181f, 0.0110f, 0.0018f, HILT_CHROME);
}

/* Slim and bent: chrome and black, for one hand. (hilt_made bends it) */
static void hilt_curved(HiltMesh* m)
{
    HILT_TURNED(m, { -0.182f, 0, HILT_CHROME, 1, 0 }, { -0.181f, 0.0080f, HILT_CHROME, 1, 0 }, { -0.177f, 0.0140f, HILT_CHROME, 1, 0 }, { -0.170f, 0.0180f, HILT_CHROME, 1, 0 },
                { -0.160f, 0.0195f, HILT_CHROME, 1, 0 }, { -0.152f, 0.0190f, HILT_BRASS, 0.6f, 0 }, { -0.151f, 0.0170f, HILT_BRASS, 0.8f, 0 }, { -0.147f, 0.0170f, HILT_CHROME, 0.8f, 0 },
                { -0.146f, 0.0185f, HILT_CHROME, 1, 0 }, { -0.136f, 0.0180f, HILT_BLACK, 1, 0 }, { -0.120f, 0.0178f, HILT_BLACK, 1, 0 }, { -0.100f, 0.0174f, HILT_BLACK, 1, 0 },
                { -0.080f, 0.0170f, HILT_BLACK, 1, 0 }, { -0.060f, 0.0168f, HILT_BLACK, 1, 0 }, { -0.040f, 0.0168f, HILT_BLACK, 1, 0 }, { -0.020f, 0.0170f, HILT_BLACK, 1, 0 },
                { 0.000f, 0.0172f, HILT_CHROME, 1, 0 }, { 0.002f, 0.0190f, HILT_CHROME, 1, 0 }, { 0.040f, 0.0195f, HILT_CHROME, 1, 0 }, { 0.070f, 0.0200f, HILT_BRASS, 0.6f, 0 },
                { 0.071f, 0.0175f, HILT_BRASS, 0.8f, 0 }, { 0.077f, 0.0175f, HILT_CHROME, 0.8f, 0 }, { 0.078f, 0.0205f, HILT_CHROME, 1, 0 }, { 0.100f, 0.0215f, HILT_CHROME, 1, 0.002f },
                { 0.118f, 0.0240f, HILT_CHROME, 1, 0.008f }, HILT_MOUTH(0.140f, 0.0265f, HILT_CHROME, 0.018f));
    for (int i = 0; i < 5; ++i) /* bands round the black */
    {
        const float a = -0.122f + 0.024f * (float)i;
        HILT_TURNED(m, { a, 0.0165f, HILT_CHROME, 0.8f, 0 }, { a + 0.0008f, 0.0188f, HILT_CHROME, 1, 0 }, { a + 0.0042f, 0.0188f, HILT_CHROME, 0.8f, 0 }, { a + 0.005f, 0.0165f, HILT_CHROME, 1, 0 });
    }
    hilt_block(m, &(HiltBlock){ 0.012f, 0.056f, 0, 0.0085f, 0.0175f, 0.0060f, 0.0018f, HILT_GUN });
    hilt_button(m, 0.022f, 0, 0.0230f, 0.0030f, 0.0028f, HILT_BRASS);
    hilt_button(m, 0.044f, 0, 0.0230f, 0.0030f, 0.0028f, HILT_RED);
}

/* A thin copper neck behind a wide mouth, a heavy ribbed grip */
static void hilt_necked(HiltMesh* m)
{
    HILT_TURNED(m, { -0.166f, 0, HILT_GUN, 1, 0 }, { -0.166f, 0.0150f, HILT_CHROME, 1, 0 }, { -0.163f, 0.0190f, HILT_CHROME, 1, 0 }, { -0.156f, 0.0245f, HILT_CHROME, 1, 0 },
                { -0.146f, 0.0245f, HILT_CHROME, 0.8f, 0 }, { -0.142f, 0.0215f, HILT_STEEL, 0.7f, 0 }, { -0.138f, 0.0215f, HILT_STEEL, 1, 0 });
    hilt_grooves(m, &(HiltGrooves){ -0.138f, -0.016f, 10, 0.0240f, 0.0195f, 0, HILT_BLACK, HILT_GUN });
    HILT_TURNED(m, { -0.016f, 0.0195f, HILT_STEEL, 0.8f, 0 }, { -0.015f, 0.0245f, HILT_STEEL, 1, 0 }, { 0.048f, 0.0245f, HILT_STEEL, 0.9f, 0 }, { 0.056f, 0.0180f, HILT_STEEL, 0.6f, 0 },
                { 0.060f, 0.0125f, HILT_COPPER, 0.65f, 0 }, { 0.066f, 0.0125f, HILT_COPPER, 0.6f, 0 }, { 0.067f, 0.0145f, HILT_COPPER, 1, 0 }, { 0.071f, 0.0145f, HILT_COPPER, 0.6f, 0 },
                { 0.072f, 0.0125f, HILT_COPPER, 0.6f, 0 }, { 0.077f, 0.0125f, HILT_COPPER, 0.6f, 0 }, { 0.078f, 0.0145f, HILT_COPPER, 1, 0 }, { 0.082f, 0.0145f, HILT_COPPER, 0.6f, 0 },
                { 0.083f, 0.0125f, HILT_COPPER, 0.6f, 0 }, { 0.096f, 0.0125f, HILT_CHROME, 0.6f, 0 }, { 0.103f, 0.0180f, HILT_CHROME, 1, 0 }, { 0.112f, 0.0270f, HILT_CHROME, 1, 0 },
                { 0.118f, 0.0310f, HILT_CHROME, 1, 0 }, { 0.126f, 0.0320f, HILT_GUN, 0.6f, 0 }, { 0.127f, 0.0290f, HILT_GUN, 0.6f, 0 }, { 0.131f, 0.0290f, HILT_CHROME, 0.8f, 0 },
                { 0.132f, 0.0320f, HILT_CHROME, 1, 0 }, HILT_MOUTH(0.142f, 0.0315f, HILT_CHROME, 0));
    hilt_block(m, &(HiltBlock){ -0.006f, 0.042f, 0, 0.0220f, 0.0215f, 0.0070f, 0.0020f, HILT_GUN });
    hilt_button(m, 0.006f, 0, 0.0280f, 0.0036f, 0.0040f, HILT_RED);
    hilt_block(m, &(HiltBlock){ 0.016f, 0.036f, 0, 0.0100f, 0.0280f, 0.0016f, 0.0008f, HILT_BRASS });
    hilt_block(m, &(HiltBlock){ -0.004f, 0.036f, 2.2f, 0.0080f, 0.0235f, 0.0030f, 0.0010f, HILT_CHROME });
    hilt_block(m, &(HiltBlock){ -0.004f, 0.036f, 4.08f, 0.0080f, 0.0235f, 0.0030f, 0.0010f, HILT_CHROME });
}

/* Black and gunmetal, with fins and a shroud of long teeth round the mouth */
static void hilt_dark(HiltMesh* m)
{
    HILT_TURNED(m, { -0.176f, 0, HILT_GUN, 1, 0 }, { -0.176f, 0.0130f, HILT_GUN, 1, 0 }, { -0.166f, 0.0235f, HILT_GUN, 1, 0 }, { -0.150f, 0.0235f, HILT_GUN, 0.6f, 0 },
                { -0.148f, 0.0190f, HILT_RED, 0.6f, 0 }, { -0.144f, 0.0190f, HILT_GUN, 0.6f, 0 }, { -0.142f, 0.0220f, HILT_GUN, 1, 0 }, { -0.134f, 0.0220f, HILT_BLACK, 1, 0 },
                { -0.132f, 0.0200f, HILT_BLACK, 0.8f, 0 }, { -0.026f, 0.0200f, HILT_GUN, 1, 0 }, { -0.024f, 0.0235f, HILT_GUN, 1, 0 }, { 0.050f, 0.0235f, HILT_GUN, 0.7f, 0 },
                { 0.056f, 0.0190f, HILT_RED, 0.6f, 0 }, { 0.060f, 0.0190f, HILT_BLACK, 0.6f, 0 }, { 0.064f, 0.0225f, HILT_BLACK, 1, 0 }, { 0.108f, 0.0225f, HILT_GUN, 1, 0 },
                HILT_MOUTH(0.130f, 0.0225f, HILT_GUN, 0));
    hilt_strips(m, 6, -0.130f, -0.030f, 0.0200f, 0.0055f, 0.46f, HILT_GUN);
    for (int i = 0; i < 6; ++i) /* the teeth, every other one longer */
        hilt_block(m, &(HiltBlock){ 0.066f, (i & 1) ? 0.146f : 0.166f, 1.0471976f * (float)i, 0.0135f, 0.0215f, 0.0060f, 0.0022f, (i & 1) ? HILT_GUN : HILT_STEEL });
    for (int i = 0; i < 3; ++i) /* the fins */
        hilt_block(m, &(HiltBlock){ -0.172f, -0.128f, 2.0943951f * (float)i, 0.0060f, 0.0200f, 0.0120f, 0.0020f, HILT_GUN });
    hilt_block(m, &(HiltBlock){ -0.016f, 0.044f, 0, 0.0200f, 0.0205f, 0.0075f, 0.0020f, HILT_BLACK });
    for (int i = 0; i < 3; ++i)
        hilt_block(m, &(HiltBlock){ -0.008f + 0.012f * (float)i, -0.001f + 0.012f * (float)i, 0, 0.0110f, 0.0275f, 0.0016f, 0.0007f, HILT_RED });
    hilt_button(m, 0.034f, 0, 0.0275f, 0.0036f, 0.0040f, HILT_CHROME);
}

/* Brass, and a leather cord wound round the grip */
static void hilt_ancient(HiltMesh* m)
{
    HILT_TURNED(m, { -0.184f, 0, HILT_BRASS, 1, 0 }, { -0.183f, 0.0080f, HILT_BRASS, 1, 0 }, { -0.179f, 0.0160f, HILT_BRASS, 1, 0 }, { -0.172f, 0.0215f, HILT_BRASS, 1, 0 },
                { -0.164f, 0.0230f, HILT_BRASS, 1, 0 }, { -0.156f, 0.0215f, HILT_BRASS, 0.8f, 0 }, { -0.150f, 0.0165f, HILT_BRASS, 0.55f, 0 }, { -0.145f, 0.0165f, HILT_BRASS, 0.7f, 0 },
                { -0.143f, 0.0220f, HILT_BRASS, 1, 0 }, { -0.137f, 0.0220f, HILT_BRASS, 0.7f, 0 }, { -0.135f, 0.0195f, HILT_LEATHER, 0.6f, 0 }, { -0.133f, 0.0195f, HILT_LEATHER, 0.6f, 0 });
    hilt_grooves(m, &(HiltGrooves){ -0.132f, 0.010f, 14, 0.0218f, 0.0190f, 0.0022f, HILT_LEATHER, HILT_LEATHER });
    HILT_TURNED(m, { 0.010f, 0.0190f, HILT_BRASS, 0.7f, 0 }, { 0.012f, 0.0225f, HILT_BRASS, 1, 0 }, { 0.018f, 0.0225f, HILT_BRASS, 0.7f, 0 }, { 0.020f, 0.0200f, HILT_GUN, 0.8f, 0 },
                { 0.062f, 0.0200f, HILT_BRASS, 0.7f, 0 }, { 0.064f, 0.0225f, HILT_BRASS, 1, 0 }, { 0.070f, 0.0225f, HILT_BRASS, 0.7f, 0 }, { 0.074f, 0.0185f, HILT_BRASS, 0.6f, 0 },
                { 0.080f, 0.0185f, HILT_BRASS, 0.8f, 0 }, { 0.090f, 0.0215f, HILT_BRASS, 1, 0 }, { 0.104f, 0.0265f, HILT_BRASS, 1, 0 }, { 0.112f, 0.0285f, HILT_BRASS, 1, 0 },
                { 0.118f, 0.0285f, HILT_GUN, 0.6f, 0 }, { 0.119f, 0.0265f, HILT_GUN, 0.6f, 0 }, { 0.123f, 0.0265f, HILT_BRASS, 0.8f, 0 }, { 0.124f, 0.0285f, HILT_BRASS, 1, 0 },
                HILT_MOUTH(0.142f, 0.0280f, HILT_BRASS, 0));
    hilt_strips(m, 8, 0.022f, 0.060f, 0.0200f, 0.0020f, 0.45f, HILT_BRASS);
    hilt_button(m, 0.041f, 0, 0.0200f, 0.0065f, 0.0060f, HILT_RED);
    hilt_ring(m, -0.194f, 0.0100f, 0.0018f, HILT_BRASS);
}

/* Rough, with a smaller mouth to each side (core\weaponfx.cpp gives those their own short blades) */
static void hilt_cross(HiltMesh* m)
{
    HILT_TURNED(m, { -0.172f, 0, HILT_GUN, 1, 0 }, { -0.172f, 0.0190f, HILT_GUN, 1, 0 }, { -0.168f, 0.0230f, HILT_GUN, 1, 0 }, { -0.146f, 0.0230f, HILT_GUN, 0.6f, 0 },
                { -0.145f, 0.0195f, HILT_STEEL, 0.5f, 0 }, { -0.139f, 0.0195f, HILT_GUN, 0.6f, 0 }, { -0.138f, 0.0215f, HILT_BLACK, 1, 0 }, { -0.040f, 0.0215f, HILT_STEEL, 1, 0 },
                { -0.038f, 0.0235f, HILT_STEEL, 1, 0 }, { -0.030f, 0.0235f, HILT_GUN, 0.6f, 0 }, { -0.029f, 0.0205f, HILT_GUN, 0.9f, 0 }, { 0.054f, 0.0205f, HILT_STEEL, 1, 0 },
                { 0.056f, 0.0250f, HILT_STEEL, 1, 0 }, { 0.064f, 0.0265f, HILT_GUN, 1, 0 }, { 0.108f, 0.0265f, HILT_STEEL, 1, 0 }, { 0.114f, 0.0240f, HILT_STEEL, 1, 0 },
                { 0.122f, 0.0240f, HILT_GUN, 0.6f, 0 }, { 0.123f, 0.0215f, HILT_GUN, 0.6f, 0 }, { 0.127f, 0.0215f, HILT_STEEL, 0.8f, 0 }, { 0.128f, 0.0245f, HILT_STEEL, 1, 0 },
                HILT_MOUTH(0.144f, 0.0245f, HILT_STEEL, 0));
    static const HiltTurn arm[] = { { 0.0200f, 0.0180f, HILT_GUN, 0.7f, 0 }, { 0.0360f, 0.0165f, HILT_STEEL, 1, 0 }, { 0.0370f, 0.0185f, HILT_STEEL, 1, 0 }, { 0.0430f, 0.0185f, HILT_GUN, 0.6f, 0 },
                                    { 0.0440f, 0.0155f, HILT_GUN, 0.7f, 0 }, { 0.0480f, 0.0155f, HILT_STEEL, 0.8f, 0 }, { 0.0500f, 0.0170f, HILT_STEEL, 1, 0 }, { 0.0640f, 0.0165f, HILT_STEEL, 1, 0 },
                                    { 0.0650f, 0.0125f, HILT_GUN, 0.6f, 0 }, { 0.0480f, 0.0120f, HILT_VOID, 1, 0 }, { 0.0480f, 0, HILT_VOID, 1, 0 } };
    hilt_stud(m, 0.086f, 1.5707963f, arm, (int)(sizeof arm / sizeof arm[0]));
    hilt_stud(m, 0.086f, 4.7123890f, arm, (int)(sizeof arm / sizeof arm[0]));
    hilt_strips(m, 5, -0.132f, -0.046f, 0.0215f, 0.0035f, 0.35f, HILT_GUN);
    hilt_block(m, &(HiltBlock){ -0.024f, 0.048f, 0, 0.0170f, 0.0180f, 0.0080f, 0.0018f, HILT_GUN });
    hilt_block(m, &(HiltBlock){ -0.018f, 0.012f, 0, 0.0090f, 0.0258f, 0.0014f, 0.0006f, HILT_COPPER });
    hilt_button(m, 0.030f, 0, 0.0255f, 0.0036f, 0.0038f, HILT_RED);
    hilt_block(m, &(HiltBlock){ -0.160f, 0.058f, 2.5f, 0.0050f, 0.0205f, 0.0060f, 0.0014f, HILT_COPPER }); /* a cable down its back */
    for (int i = 0; i < 2; ++i)
        hilt_block(m, &(HiltBlock){ 0.070f, 0.102f, 3.1415927f * (float)i, 0.0180f, 0.0250f, 0.0040f, 0.0014f, HILT_GUN });
}

/* What a weapon of energy has beside a hilt (core\weaponshapes.cpp). A shaft, a yalm long: it's drawn as long as it's to be */
static void hilt_shaft(HiltMesh* m)
{
    HILT_TURNED(m, { 0, 0, HILT_GUN, 1, 0 }, { 0, 0.0125f, HILT_GUN, 1, 0 }, { 0.06f, 0.0125f, HILT_STEEL, 0.7f, 0 }, { 0.06f, 0.0142f, HILT_STEEL, 1, 0 }, { 0.075f, 0.0142f, HILT_GUN, 0.7f, 0 },
                { 0.075f, 0.0125f, HILT_GUN, 1, 0 }, { 0.925f, 0.0125f, HILT_STEEL, 0.7f, 0 }, { 0.925f, 0.0142f, HILT_STEEL, 1, 0 }, { 0.94f, 0.0142f, HILT_GUN, 0.7f, 0 }, { 0.94f, 0.0125f, HILT_GUN, 1, 0 },
                { 1, 0.0125f, HILT_GUN, 1, 0 }, { 1, 0, HILT_GUN, 1, 0 });
    hilt_strips(m, 4, 0.09f, 0.91f, 0.0125f, 0.0012f, 0.35f, HILT_BLACK);
}
static void hilt_mouth(HiltMesh* m)
{
    HILT_TURNED(m, { 0.052f, 0, HILT_GUN, 1, 0 }, { 0.054f, 0.0150f, HILT_STEEL, 1, 0 }, { 0.060f, 0.0190f, HILT_STEEL, 1, 0 }, { 0.074f, 0.0190f, HILT_GUN, 0.6f, 0 }, { 0.075f, 0.0165f, HILT_GUN, 0.6f, 0 },
                { 0.080f, 0.0165f, HILT_STEEL, 0.7f, 0 }, { 0.081f, 0.0200f, HILT_STEEL, 1, 0 }, { 0.104f, 0.0215f, HILT_CHROME, 1, 0 }, { 0.118f, 0.0265f, HILT_CHROME, 1, 0 }, HILT_MOUTH(0.144f, 0.0270f, HILT_CHROME, 0));
}
static void hilt_sleeve(HiltMesh* m) /* (its middle at 0) */
{
    HILT_TURNED(m, { -0.070f, 0, HILT_GUN, 1, 0 }, { -0.070f, 0.0150f, HILT_STEEL, 1, 0 }, { -0.064f, 0.0205f, HILT_STEEL, 1, 0 }, { -0.050f, 0.0215f, HILT_GUN, 0.6f, 0 }, { -0.049f, 0.0180f, HILT_GUN, 0.6f, 0 },
                { -0.043f, 0.0180f, HILT_GUN, 0.7f, 0 }, { -0.042f, 0.0230f, HILT_GUN, 1, 0 }, { 0.042f, 0.0230f, HILT_GUN, 0.6f, 0 }, { 0.043f, 0.0180f, HILT_GUN, 0.6f, 0 }, { 0.049f, 0.0180f, HILT_STEEL, 0.7f, 0 },
                { 0.050f, 0.0215f, HILT_STEEL, 1, 0 }, { 0.064f, 0.0205f, HILT_STEEL, 1, 0 }, { 0.070f, 0.0150f, HILT_GUN, 1, 0 }, { 0.070f, 0, HILT_GUN, 1, 0 });
    hilt_strips(m, 4, -0.036f, 0.036f, 0.0230f, 0.0022f, 0.45f, HILT_STEEL);
}

/* That hilt's model, plain for one that's far off, made once; empty without the memory */
static const HiltMesh* hilt_made(int design, int plain)
{
    static void (*const MAKE[VANACORE_GFX_HILT_MODELS])(HiltMesh*) = { hilt_classic, hilt_curved, hilt_necked, hilt_dark, hilt_ancient, hilt_cross, hilt_shaft, hilt_mouth, hilt_sleeve };
    static HiltMesh made[VANACORE_GFX_HILT_MODELS][2];
    HiltMesh* m = &made[design][plain];
    if (m->n)
        return m;
    m->round = plain ? 10 : 24;
    MAKE[design](m);
    for (uint32_t i = 0; design == VANACORE_GFX_HILT_CURVED && i < m->n; ++i)
    {
        HiltVert* v = &m->v[i];
        const float back = gfx_maxf(0.02f - v->p[0], 0.0f), lean = 2.0f * 0.95f * back; /* (as far as it's off at its end: 4 hundredths) */
        v->p[1] -= 0.95f * back * back;
        v->n[0] -= lean * v->n[1];
        wfx_unit(v->n);
    }
    return m;
}

/* ---- drawn ---- */

static struct
{
    float hilt[WFX_HILTS][VANACORE_GFX_HILT_FLOATS];
    uint32_t n;
} g_whilt;
static uint32_t* wfx_hilts(void) { return &g_whilt.n; }

void d3d8_weapon_hilts(const float* hilts, uint32_t count)
{
    const uint32_t room = WFX_HILTS - g_whilt.n;
    count = count < room ? count : room;
    memcpy(g_whilt.hilt[g_whilt.n], hilts, count * sizeof g_whilt.hilt[0]);
    g_whilt.n += count;
}

/* x to the 2^doublings */
static float hilt_power(float x, int doublings)
{
    for (x = gfx_maxf(x, 0.0f); doublings > 0; --doublings)
        x *= x;
    return x;
}

/* The lights on a hilt this frame: where each streak lies, as the half way between it and the eye, and that with most of what runs
 * along the hilt taken out: turned metal is scratched round and round, and shows a light all along it */
typedef struct HiltLight { float round[2][3], flat[2][3]; } HiltLight;
static HiltLight hilt_light(const WfxEye* e, const float* mid, const float* along)
{
    static const float FROM[2][3] = { { -0.55f, 0.62f, -0.55f }, { 0.85f, 0.10f, 0.15f } }; /* right, up and ahead of the camera */
    HiltLight l;
    float to[3] = { e->eye[0] - mid[0], e->eye[1] - mid[1], e->eye[2] - mid[2] };
    wfx_unit(to);
    for (int i = 0; i < 2; ++i)
    {
        for (int c = 0; c < 3; ++c)
            l.flat[i][c] = to[c] + e->right[c] * FROM[i][0] + e->up[c] * FROM[i][1] + e->ahead[c] * FROM[i][2];
        wfx_unit(l.flat[i]);
        const float on = wfx_dot(l.flat[i], along) * 0.9f;
        for (int c = 0; c < 3; ++c)
            l.round[i][c] = l.flat[i][c] - along[c] * on;
        wfx_unit(l.round[i]);
    }
    return l;
}

/* A corner's colour: facing n in the world, `end` of it along the hilt; `blade`: its own blade's light there */
static uint32_t hilt_ink(const WfxEye* e, const HiltLight* l, const HiltVert* v, const float* n, const float blade[3])
{
    const float (*h)[3] = fabsf(v->n[0]) > 0.6f ? l->flat : l->round;
    const float metal = HILT_OF[v->of].metal, gloss = HILT_OF[v->of].gloss, open = (float)v->open / 255.0f;
    const float up = -n[1], key = wfx_dot(n, h[0]), far_ = wfx_dot(n, h[1]); /* (height runs down) */
    const float wide = hilt_power(key, 2), streak = hilt_power(key, 5), sharp = hilt_power(key, 7), rim = hilt_power(far_, 4);
    const float body = metal > 0.0f ? 0.13f + 0.10f * up + 0.34f * wide + 0.62f * streak + 0.38f * rim : 0.42f + 0.24f * up + 0.36f * wide;
    const float shine = gloss * (metal > 0.0f ? 0.42f * sharp : 0.20f * streak + 0.30f * sharp + 0.05f * rim);
    float rgba[4] = { 0, 0, 0, 1 };
    for (int c = 0; c < 3; ++c)
    {
        const float own = HILT_OF[v->of].rgb[c];
        rgba[c] = (own * gfx_maxf(body, 0.03f) + shine) * open * e->light[c] + blade[c] * (0.25f + 0.75f * own) * open;
    }
    return wfx_ink(rgba, 1.0f);
}

static void wfx_hilt(const WfxEye* e, const float* h)
{
    const float side[3] = { h[6], h[7], h[8] };
    float along[3] = { h[3], h[4], h[5] }, over[3], blade[4];
    const float yalm = wfx_unit(along), wide = h[9] * yalm;
    float to[3] = { h[0] - e->eye[0], h[1] - e->eye[1], h[2] - e->eye[2] };
    const float off = wfx_unit(to);
    if (yalm <= 1e-4f)
        return;
    wfx_cross(over, along, side);
    const int design = (int)h[10] >= 0 && (int)h[10] < VANACORE_GFX_HILT_MODELS ? (int)h[10] : 0;
    const HiltMesh* m = hilt_made(design, 0.022f * wide < 6.0f * e->pixel * off);
    const HiltLight light = hilt_light(e, h, along);
    wfx_rgba(blade, h + 11, h[12]);
    for (uint32_t i = 0; i + 3 < m->n; i += 4)
    {
        const HiltVert* v = &m->v[i];
        float p[4][4], n[3];
        for (int k = 0; k < 4; ++k)
            for (int c = 0; c < 3; ++c)
                p[k][c] = h[c] + along[c] * v[k].p[0] * yalm + (side[c] * v[k].p[1] + over[c] * v[k].p[2]) * wide;
        const float mid[3] = { 0.5f * (p[0][0] + p[2][0]) - e->eye[0], 0.5f * (p[0][1] + p[2][1]) - e->eye[1], 0.5f * (p[0][2] + p[2][2]) - e->eye[2] };
        const float an[3] = { v[0].n[0] + v[2].n[0], v[0].n[1] + v[2].n[1], v[0].n[2] + v[2].n[2] };
        for (int c = 0; c < 3; ++c)
            n[c] = along[c] * an[0] + side[c] * an[1] + over[c] * an[2];
        if (wfx_dot(n, mid) > 0.0f)
            continue; /* (it faces away) */
        for (int k = 0; k < 4; ++k)
        {
            const float near_ = v[k].p[0] > 0.16f ? 0.0f : 0.16f - v[k].p[0]; /* (from the blade) */
            const float falls = (v[k].of == HILT_VOID ? 1.4f : 0.55f) / (1.0f + near_ * near_ * 900.0f) * (0.55f + 0.45f * v[k].n[0]);
            const float lit[3] = { blade[0] * falls, blade[1] * falls, blade[2] * falls };
            for (int c = 0; c < 3; ++c)
                n[c] = along[c] * v[k].n[0] + side[c] * v[k].n[1] + over[c] * v[k].n[2];
            const uint32_t ink = hilt_ink(e, &light, &v[k], n, lit);
            memcpy(&p[k][3], &ink, sizeof ink);
        }
        wfx_quad(p[0], p[1], p[2], p[3]);
    }
}
