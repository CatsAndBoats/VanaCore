/* gfx_thread.c's calls for VanaCore's glow round avatars and trusts (gfx_glow, gfx_glow_over_grass): an include unit of it, before
 * run_rest, and no file of its own. */
#pragma once

static void th_glow(GfxTex* src, const float* tint, const float* away)
{
    AGen a = { { src } };
    if (tint)
        memcpy(a.f, tint, sizeof a.f), a.i[0] = 1;
    if (away) /* (two floats, in the integers left) */
        memcpy(&a.i[2], away, 2 * sizeof(float)), a.i[1] = 1;
    if (!fe_here() || !queued(OP_GLOW, &a, sizeof a))
        g_real->glow(src, tint, away);
}
static void th_glow_over_grass(GfxTex* color, GfxTex* depth, const float* lens)
{
    AGen a = { { color, depth } };
    if (lens)
        memcpy(a.f, lens, sizeof a.f), a.i[0] = 1;
    if (!fe_here() || !queued(OP_GLOW_GRASS, &a, sizeof a))
        g_real->glow_over_grass(color, depth, lens);
}

/* OP_GLOW on the back end's thread */
static void run_glow(const AGen* a)
{
    float away[2];
    memcpy(away, &a->i[2], sizeof away);
    g_real->glow((GfxTex*)a->p[0], a->i[0] ? a->f : NULL, a->i[1] ? away : NULL);
}
