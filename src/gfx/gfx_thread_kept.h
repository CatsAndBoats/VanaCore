/* gfx_thread.c's calls answered on the game's thread from what the back end gave the last time, and made in the thread's turn:
 * the water's and Living Sand's copies of the scene (snap), the water's mirror (th_scene_mirror) and the sky's small reads
 * (th_tex_read_async), each asked every frame. Without them the game's thread waited for the ring to empty at each, which took
 * most of the thread's gain (Lower Jeuno: the mirror, 9 ms a frame). An include unit of gfx_thread.c, after the ring, the
 * stamps and the published values: it is no file of its own. */
#pragma once

/* --- on the thread ---------------------------------------------------------------------------------------------------- */

static void run_read(const Rec* r)
{
    const AGen* a = (const AGen*)(r + 1);
    Read* rd = &g_read[a->i[0]];
    const uint32_t bytes = (uint32_t)a->i[3];
    uint8_t* tmp = (uint8_t*)malloc(bytes);
    if (!tmp)
        return;
    g_real->tex_read_async((GfxTex*)a->p[0], (uint32_t)a->i[1], (uint32_t)a->i[2], tmp, (uint32_t)(uintptr_t)a->p[1]);
    AcquireSRWLockExclusive(&g_read_lock);
    if (rd->t == a->p[0] && rd->buf && rd->bytes == bytes)
        memcpy(rd->buf, tmp, bytes), rd->ready = 1;
    ReleaseSRWLockExclusive(&g_read_lock);
    free(tmp);
}

/* a scene snapshot answered on the game's thread with the copies the back end kept for the target (snap): taken in its turn
 * if the back end would keep them as they are (none made again or let go, which the draws after it read), else the game's thread
 * asks again next time and the copies stay a frame old */
static void run_snap(const Rec* r)
{
    const AGen* a = (const AGen*)(r + 1);
    const int which = a->i[0];
    GfxTex *cc = NULL, *dc = NULL;
    uint32_t w, h;
    if (!gfx12_snap_stable(which, (const GfxTex*)a->p[0]))
    {
        g_snap_bad[which] = 1;
        return;
    }
    if (which)
        g_real->scene_snapshot2((GfxTex*)a->p[0], &cc, &dc, &w, &h);
    else
        g_real->scene_snapshot((GfxTex*)a->p[0], &cc, &dc, &w, &h);
    if (cc != a->p[1] || dc != a->p[2])
        g_snap_bad[which] = 1;
}

/* the water's mirror answered on the game's thread with the target the last one gave (th_scene_mirror): drawn in its turn if
 * the back end draws into that target as it is (else the water reads it as it was, and the game's thread asks again) */
static void run_mirror(const Rec* r)
{
    const AGen* a = (const AGen*)(r + 1);
    const GfxScene* s = (const GfxScene*)(a + 1);
    const GfxTex* want = (const GfxTex*)a->p[1];
    if (want && !gfx12_mirror_stable((const GfxTex*)a->p[0], s, a->f[1]))
        g_mir_bad = 1;
    else if (g_real->scene_mirror((const GfxTex*)a->p[0], s, a->f[0], a->f[1], a->f[2]) != want)
        g_mir_bad = 1;
}

/* --- on the game's thread ------------------------------------------------------------------------------------------- */

/* the newest finished copy, as the back end's own: here the copy the thread last finished (a frame or two old) */
static void th_tex_read_async(GfxTex* t, uint32_t face, uint32_t level, void* dst, uint32_t pitch)
{
    uint32_t w = 0, h = 0;
    if (fe_here())
        gfx12_tex_level_size(t, level, &w, &h);
    const uint32_t bytes = pitch * h;
    if (!fe_here() || !bytes || bytes > 256 * 1024)
    {
        if (fe_here())
            drain(W_TEX_READ);
        g_real->tex_read_async(t, face, level, dst, pitch);
        return;
    }
    int at = -1;
    AcquireSRWLockExclusive(&g_read_lock);
    for (int i = 0; i < READS && at < 0; ++i)
        if (g_read[i].t == t && g_read[i].face == face && g_read[i].level == level && g_read[i].pitch == pitch)
            at = i;
    for (int i = 0; i < READS && at < 0; ++i)
        if (!g_read[i].t && (g_read[i].buf = (uint8_t*)malloc(bytes)) != NULL)
        {
            at = i;
            g_read[i].t = t, g_read[i].face = face, g_read[i].level = level, g_read[i].pitch = pitch, g_read[i].bytes = bytes;
            g_read[i].ready = 0;
        }
    if (at >= 0 && g_read[at].ready)
        memcpy(dst, g_read[at].buf, bytes);
    else
        memset(dst, 0xFF, bytes); /* (none finished yet: seen, as a probe the game can't read is taken) */
    ReleaseSRWLockExclusive(&g_read_lock);
    AGen a = { { t, (void*)(uintptr_t)pitch } };
    a.i[0] = at, a.i[1] = (int32_t)face, a.i[2] = (int32_t)level, a.i[3] = (int32_t)bytes;
    if (at >= 0)
        rec_put(OP_READ, &a, sizeof a);
}

/* a character's visibility probe: queued in its turn, its answer told whenever the back end has it (gfx_sight_take) */
static void th_sight(GfxTex* t, uint32_t face, uint32_t level, uint32_t ticket)
{
    AGen a = { { t } };
    a.i[0] = (int32_t)face, a.i[1] = (int32_t)level, a.i[2] = (int32_t)ticket;
    if (!fe_here() || !queued(OP_SIGHT, &a, sizeof a))
        g_real->sight(t, face, level, ticket);
}

/* The water's and Living Sand's copies of the scene, asked every frame: the same copies as the last time for the same target
 * (the back end keeps them for its size), taken in the thread's turn (run_snap); the ring emptied and the call made here the
 * first time, and again when the target or its size changed or the thread couldn't take one */
static int snap(int which, GfxTex* color, GfxTex** cc, GfxTex** dc, uint32_t* w, uint32_t* h)
{
    if (!fe_here())
        return which ? g_real->scene_snapshot2(color, cc, dc, w, h) : g_real->scene_snapshot(color, cc, dc, w, h);
    uint32_t cw = 0, ch = 0;
    if (color)
        gfx12_tex_level_size(color, 0, &cw, &ch);
    const int bad = InterlockedExchange(&g_snap_bad[which], 0) != 0;
    if (P.snap[which].ok && !bad && P.snap[which].color == color && P.snap[which].w == cw && P.snap[which].h == ch)
    {
        AGen a = { { color, P.snap[which].cc, P.snap[which].dc } };
        a.i[0] = which;
        if (rec_put(OP_SNAP, &a, sizeof a))
        {
            *cc = P.snap[which].cc, *dc = P.snap[which].dc, *w = cw, *h = ch;
            return 1;
        }
    }
    drain(which ? W_SNAPSHOT2 : W_SNAPSHOT);
    g_snap_bad[which] = 0;
    const int ok = which ? g_real->scene_snapshot2(color, cc, dc, w, h) : g_real->scene_snapshot(color, cc, dc, w, h);
    P.snap[which].ok = ok && *cc && *dc && *w == cw && *h == ch;
    P.snap[which].color = color, P.snap[which].cc = *cc, P.snap[which].dc = *dc, P.snap[which].w = cw, P.snap[which].h = ch;
    return ok;
}
static int th_scene_snapshot(GfxTex* color, GfxTex** cc, GfxTex** dc, uint32_t* w, uint32_t* h)
{
    return snap(0, color, cc, dc, w, h);
}
static int th_scene_snapshot2(GfxTex* color, GfxTex** cc, GfxTex** dc, uint32_t* w, uint32_t* h)
{
    return snap(1, color, cc, dc, w, h);
}

/* The water's mirror, asked every frame there's water: the target the last one gave for the same scene target and size, drawn
 * in the thread's turn (run_mirror); the ring emptied and the call made here the first time, and again when the target, its size
 * or what it gave changed */
static GfxTex* th_scene_mirror(const GfxTex* color, const GfxScene* s, float level, float scale, float reach)
{
    if (!fe_here())
        return g_real->scene_mirror(color, s, level, scale, reach);
    uint32_t w = 0, h = 0;
    if (color && s)
        gfx12_mirror_size(color, s, scale, &w, &h);
    const int bad = InterlockedExchange(&g_mir_bad, 0) != 0;
    uint8_t* p = P.mir.ok && !bad && P.mir.color == color && P.mir.w == w && P.mir.h == h
        ? rec_begin(OP_MIRROR, 0, (uint32_t)(sizeof(AGen) + sizeof(GfxScene)))
        : NULL;
    if (p)
    {
        AGen a = { { (void*)color, P.mir.tex } };
        a.f[0] = level, a.f[1] = scale, a.f[2] = reach;
        memcpy(p, &a, sizeof a);
        memcpy(p + sizeof a, s, sizeof *s);
        rec_end();
        return P.mir.tex;
    }
    drain(W_MIRROR);
    g_mir_bad = 0;
    GfxTex* t = g_real->scene_mirror(color, s, level, scale, reach);
    P.mir.ok = color && s, P.mir.color = color, P.mir.tex = t, P.mir.w = w, P.mir.h = h;
    return t;
}
