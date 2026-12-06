/* Living Sand's twisters ([graphics] sand.twisters): the deserts' whirlwinds in a dust or sand storm, their funnels drawn again.
 * The game's twister is a small funnel mesh stretched some 110 yalms tall with one scrolling picture of dust (a flat brown ribbon
 * from any side), and puffs of dust thrown up round its foot. With twisters on, d3d8_sand.h tells the funnel's draw by its
 * picture, hands over where it stands (sand_twister) and leaves it out; the puffs round the foot stay the game's. The shimmer's
 * pass draws a funnel in its place (gfx_hlsl_sand.h k_sand_twister): where a view ray passes its line, churning dust wound with
 * streaks that climb round it, a narrow rope at the foot flaring wide into the storm above, lit from the sun's side. The game
 * moves them; up to TW_MOST are drawn so (any more stay the game's own).
 * sand.c includes this before sand_air.h; it is no file of its own. */
#pragma once

#define TW_MOST 3 /* twisters drawn at once (the pass's values hold three) */

typedef struct Twister
{
    float foot[3], top[3]; /* in the view's space, as the game's draw gave them: the pass turns them to the world by its own
                            * frame's view (the same frame's: the camera's turning never shakes them) */
    float r_top;           /* the game's funnel's width at its top, yalms */
    float alpha;           /* how much of it the game shows (its draw's own fade), 0 to 1 */
} Twister;

/* a twister as the pass draws it: in the world (y down), eased from frame to frame. The game's pieces come and go (a frame
 * with none between two fades, a taller one for a while as two overlap): drawn as each frame gave them, the funnel blinked out
 * for a frame and jumped in height. One not seen is held where it stood and thins out over a quarter second. */
typedef struct TwisterHeld
{
    float foot[3], top[3], r_top;
    float strength; /* 0 none (the place is free) to 1 */
} TwisterHeld;

static struct
{
    Twister now[TW_MOST], drawn[TW_MOST]; /* this frame's as the game's draws come; the frame's whole set, for the pass */
    unsigned nnow, ndrawn;
    TwisterHeld held[TW_MOST];
    uint32_t late_frame, frame; /* the frame the sand's own pass last ran in, and this one */
} g_tw;

/* 1 while Living Sand draws the funnels (the game's are left out only then): the sand on with twisters, its passes running */
static int twister_on(void) { return g.set.enabled && g.set.twisters && g.ntris && g_tw.frame - g_tw.late_frame <= 2; }

/* One of the game's funnels, from its draw: 1 if it's taken (and the game's is to be left out). The game makes a twister of
 * funnel pieces that come and go, each fading in and out, two of them overlapping for a while along the one line: a piece by
 * the line of one already taken this frame is the same twister's, and lengthens it (each drawn as a funnel of its own, a second
 * one stood stacked on the first for those frames, bent another way). */
static int twister_take(const float* foot, const float* top, float r_top, float alpha)
{
    if (!twister_on())
        return 0;
    for (unsigned k = 0; k < g_tw.nnow; ++k)
    {
        Twister* o = &g_tw.now[k];
        float ax[3], l2 = 0.0f, tf = 0.0f, tt = 0.0f, off = 0.0f;
        for (int c = 0; c < 3; ++c)
            ax[c] = o->top[c] - o->foot[c], l2 += ax[c] * ax[c];
        if (!(l2 > 1e-4f))
            continue;
        for (int c = 0; c < 3; ++c) /* where the piece's foot and top lie along that line (0 its foot, 1 its top) */
            tf += (foot[c] - o->foot[c]) * ax[c] / l2, tt += (top[c] - o->foot[c]) * ax[c] / l2;
        for (int c = 0; c < 3; ++c)
            off += sq(foot[c] - (o->foot[c] + ax[c] * tf));
        if (off > 0.04f * l2 + sq(o->r_top + r_top)) /* (its foot a fifth of the height off the line, or more: another twister) */
            continue;
        const float lo = fminf(0.0f, fminf(tf, tt)), hi = fmaxf(1.0f, fmaxf(tf, tt));
        for (int c = 0; c < 3; ++c)
        {
            const float f = o->foot[c];
            o->foot[c] = f + ax[c] * lo, o->top[c] = f + ax[c] * hi;
        }
        o->r_top = fmaxf(o->r_top, r_top), o->alpha = fmaxf(o->alpha, alpha);
        return 1;
    }
    if (g_tw.nnow >= TW_MOST)
        return 0;
    Twister* t = &g_tw.now[g_tw.nnow++];
    memcpy(t->foot, foot, 12), memcpy(t->top, top, 12);
    t->r_top = r_top, t->alpha = alpha;
    return 1;
}

/* the frame's end (the sand's late pass): what was taken from this frame's draws is the pass's to draw */
static void twister_frame(void)
{
    memcpy(g_tw.drawn, g_tw.now, sizeof g_tw.drawn);
    g_tw.ndrawn = g_tw.nnow, g_tw.nnow = 0;
    ++g_tw.frame;
}

static unsigned twister_held(void)
{
    unsigned n = 0;
    for (int k = 0; k < TW_MOST; ++k)
        n += g_tw.held[k].strength > 0.004f ? 1u : 0u;
    return n;
}

/* this frame's twisters into the held ones, by the pass's own camera and view (the same frame's as the game's draws): each to
 * the held one standing nearest (within 40 yalms), which eases to it; a new one takes a free place as it is; a held one none
 * came for thins out */
static void twister_update(const float* cam, const float* rinv, float dt)
{
    int taken[TW_MOST] = { 0 };
    const float k_pos = fminf(dt / 0.15f, 1.0f), k_str = fminf(dt / 0.25f, 1.0f);
    for (unsigned i = 0; i < g_tw.ndrawn; ++i)
    {
        const Twister* t = &g_tw.drawn[i];
        float f[3], u[3];
        for (int c = 0; c < 3; ++c)
        {
            f[c] = cam[c] + t->foot[0] * rinv[c] + t->foot[1] * rinv[3 + c] + t->foot[2] * rinv[6 + c];
            u[c] = cam[c] + t->top[0] * rinv[c] + t->top[1] * rinv[3 + c] + t->top[2] * rinv[6 + c];
        }
        int at = -1, spare = -1;
        float best = 40.0f * 40.0f;
        for (int k = 0; k < TW_MOST; ++k)
        {
            const TwisterHeld* h = &g_tw.held[k];
            if (taken[k])
                continue;
            if (h->strength <= 0.004f)
            {
                spare = spare < 0 ? k : spare;
                continue;
            }
            const float d = sq(h->foot[0] - f[0]) + sq(h->foot[2] - f[2]);
            if (d < best)
                best = d, at = k;
        }
        const float want = saturatef(t->alpha * 5.0f); /* (whole from a fifth of the game's own fade up) */
        if (at >= 0)
        {
            TwisterHeld* h = &g_tw.held[at];
            for (int c = 0; c < 3; ++c)
                h->foot[c] += (f[c] - h->foot[c]) * k_pos, h->top[c] += (u[c] - h->top[c]) * k_pos;
            h->r_top += (t->r_top - h->r_top) * k_pos, h->strength += (want - h->strength) * k_str;
            taken[at] = 1;
        }
        else if (spare >= 0)
        {
            TwisterHeld* h = &g_tw.held[spare];
            memcpy(h->foot, f, 12), memcpy(h->top, u, 12);
            h->r_top = t->r_top, h->strength = fmaxf(want * k_str, 0.005f);
            taken[spare] = 1;
        }
    }
    for (int k = 0; k < TW_MOST; ++k)
        if (!taken[k])
            g_tw.held[k].strength -= g_tw.held[k].strength * k_str;
}

/* the pass's values (texm[5] to [7], a twister each: its foot (the world, y up) and width there; its top and width there; how
 * much of it stands, its own number). The funnel drawn is wider than the game's and a quarter taller: its top spreads and thins
 * out into the storm's sky. */
static void twister_uniforms(GfxDraw* d)
{
    for (int k = 0; k < TW_MOST; ++k)
    {
        float* m = d->u.texm[5 + k];
        memset(m, 0, sizeof(float) * 16);
        const TwisterHeld* h = &g_tw.held[k];
        if (h->strength <= 0.004f)
            continue;
        const float* f = h->foot;
        const float* u = h->top;
        const float r = clampf(h->r_top, 2.0f, 40.0f);
        m[0] = f[0], m[1] = -f[1], m[2] = f[2], m[3] = 0.4f * r;
        m[4] = f[0] + (u[0] - f[0]) * 1.25f, m[5] = -(f[1] + (u[1] - f[1]) * 1.25f), m[6] = f[2] + (u[2] - f[2]) * 1.25f, m[7] = 3.2f * r;
        m[9] = h->strength, m[10] = (float)k * 7.3f;
    }
}
