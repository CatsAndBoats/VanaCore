/* The scene drawn into once the upscaler has taken it (dlss_on_draw). An include unit of gfx_d3d12.c, before the colour grade's functions:
 * it uses that file's statics and is no file of its own.
 *
 * DLSS, FSR and the colour grade run at the first draw that reads the scene. Where the game (or an addon) reads it, then goes on
 * drawing 3D into it, what they made was let go of and the frame shown from the scene itself: no upscaler, its edges jagged, and no
 * colour grade - the whole picture went pale and rough, and back, as such a draw came and went (a player's report, 2026-12-19, DLSS
 * at its full size). Now an effect (blended, writing no depth) goes onto the upscaler's output as well as into the scene, and the
 * output is kept. Anything solid still ends the output: the scene then has the colour grade laid on it at the next draw that reads
 * it, so its colours stay. */
#pragma once

static void grade_scene(GfxTex* color, const GfxScene* s, int fmt);

static uint64_t g_late_ended;  /* the frame whose output a solid draw ended: its scene is to be graded where it is (late_grade) */
static uint64_t g_late_graded; /* the last frame the grade was laid on the scene itself (grade_scene) */
static char g_late_ran[128];   /* diagnostic: the draw the upscaler ran at this frame (late_say) */

/* Diagnostic, for that report: what read the scene early, and what was drawn into it after, in the log, 4 times a session */
static void late_ran_at(const GfxDraw* d)
{
    snprintf(g_late_ran, sizeof g_late_ran, "%s, %u primitives, into %ux%u", d->overlay ? "the interface" : d->vs.rhw ? "a flat draw" : "a 3D draw",
        d->count, g_rt ? g_rt->w : 0, g_rt ? g_rt->h : 0);
}

static void late_say(const GfxDraw* d, int kept)
{
    static int said;
    if (said >= 4)
        return;
    said++;
    fprintf(stderr, "[recomp] gfx: diagnostic: the scene was drawn into after the upscaler took it (at %s): %s, %u primitives, blend %d %d/%d, "
        "depth %d write %d, shader %d, texture %ux%u; the upscaler's picture %s\n", g_late_ran, d->vs.rhw ? "flat" : "3D", d->count, d->pipe.blend,
        d->pipe.src, d->pipe.dst, d->depth.zenable, d->depth.zwrite, d->vs.prog != 0, d->tex[0] ? d->tex[0]->w : 0, d->tex[0] ? d->tex[0]->h : 0,
        kept ? "kept" : "left out");
}

/* A draw that is no interface's into the scene the upscaler has taken, about to be drawn there too: onto its output as well where it
 * can be, else the output is ended, and the scene noted again for the grade alone */
static void late_draw(const GfxDraw* d)
{
    int over = d->pipe.blend && !d->depth.zwrite && !d->depth.stencil && (!d->depth.zenable || g_dlss_replay_depth);
    for (int i = 0; i < 8; ++i)
        over &= !d->tex[i] || (d->tex[i] != g_dlss.scene && d->tex[i] != g_dlss.out); /* (the output can't be read and drawn into) */
    late_say(d, over);
    if (over)
    {
        static GfxDraw still;
        still = *d;
        still.u.pad0[0] = still.u.pad0[1] = 0; /* the output has none of the upscaler's sub-pixel step */
        dlss_draw_over(&still);
        return;
    }
    g_dlss.out_serial = 0;
    if (g_dlss.pend_color == g_dlss.scene && g_late_graded != g_serial)
        g_late_ended = g_dlss.pend_serial = g_serial;
}

/* dlss_run's, first: the scene of an output that was ended, graded where it is and read as it is. 1 when it was one */
static int late_grade(GfxTex* color)
{
    if (g_late_ended != g_serial)
        return 0;
    g_late_ended = 0;
    grade_scene(color, &g_dlss.pend_s, g_dlss.pend_fmt);
    return 1;
}
