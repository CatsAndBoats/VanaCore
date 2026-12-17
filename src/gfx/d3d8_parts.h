/* A plugin's drawing told apart into its parts (vanacore_gfx_set_mover_parts): d3d8.c includes this after g_movers, whose
 * names it uses. It is no file of its own. */
#pragma once

/* A plugin's drawing in parts (d3d8_set_mover_parts: XIUI+'s elements, each where its layout puts it): a draw goes with the
 * part whose place holds half or more of it; else with the part whose last frame's box it's in or within 24 px of (a list
 * grown past its saved size takes a row a frame), unless its middle is in an editor's place (kind 1: XIUI+'s own config
 * window); else with the place that holds the most of it. Held half or more by two places (a hidden element's place over a
 * shown one's): the one whose place it covers half of (an element's own background, its first draw), else the one holding
 * the most of it (XIUI+'s Experience bar, wholly in its own place, not its Player's over it), and held as much: the part
 * the draw before went with (a plugin draws an element whole, then the next), else the place it fits best (the most of
 * the two boxes shared). Never with a part it's more than a quarter again as
 * big as (the editor's grid over the whole screen). Its box is noted for that part and it's moved by the part's move; a
 * draw in none is the plugin's own, as before. */
#define MOVER_PARTS 64
#define PART_REACH 24.0f
static struct
{
    int count;
    float place[MOVER_PARTS][4]; /* x0, y0, x1, y1, unmoved */
    float move[MOVER_PARTS][3];  /* ax, ay, scale */
    int kind[MOVER_PARTS];       /* 0 a part, 1 an editor's place */
    int current;                 /* the part the draw before went with this frame, or -1 */
    float now[MOVER_PARTS][4], last[2][MOVER_PARTS][4]; /* (last: two, as g_movers': g_movers_done) */
    unsigned char drawn_now[MOVER_PARTS], drawn_last[2][MOVER_PARTS];
} g_parts[MOVERS];

void d3d8_set_mover_parts(int slot, int count, const float* parts)
{
    if (slot < 0 || slot >= MOVERS)
        return;
    count = count < 0 ? 0 : count > MOVER_PARTS ? MOVER_PARTS : count;
    for (int i = 0; i < count; ++i, parts += 8)
    {
        memcpy(g_parts[slot].place[i], parts, sizeof g_parts[slot].place[i]);
        memcpy(g_parts[slot].move[i], parts + 4, sizeof g_parts[slot].move[i]);
        g_parts[slot].kind[i] = (int)parts[7];
    }
    g_parts[slot].count = count;
}

int d3d8_mover_part_box(int slot, int part, float* box)
{
    const long done = g_movers_done;
    if (slot < 0 || slot >= MOVERS || part < 0 || part >= g_parts[slot].count || part >= MOVER_PARTS || !g_parts[slot].drawn_last[done][part])
        return 0;
    memcpy(box, g_parts[slot].last[done][part], sizeof g_parts[slot].last[done][part]);
    return 1;
}

static void movers_present(void)
{
    const long to = g_movers_done ^ 1;
    for (int i = 0; i < MOVERS; ++i)
    {
        memcpy(g_movers[i].last[to], g_movers[i].now, sizeof g_movers[i].now);
        g_movers[i].drawn_last[to] = g_movers[i].drawn_now;
        g_movers[i].drawn_now = 0;
        memcpy(g_parts[i].last[to], g_parts[i].now, sizeof g_parts[i].now);
        memcpy(g_parts[i].drawn_last[to], g_parts[i].drawn_now, sizeof g_parts[i].drawn_now);
        memset(g_parts[i].drawn_now, 0, sizeof g_parts[i].drawn_now);
        g_parts[i].current = -1;
    }
    _InterlockedExchange(&g_movers_done, to);
}

/* How far (x, y) is outside box b: 0 inside */
static float box_gap(const float* b, float x, float y)
{
    const float dx = x < b[0] ? b[0] - x : x > b[2] ? x - b[2] : 0.0f;
    const float dy = y < b[1] ? b[1] - y : y > b[3] ? y - b[3] : 0.0f;
    return dx > dy ? dx : dy;
}

/* The area of box a inside box b */
static float box_overlap(const float* a, const float* b)
{
    const float w = (a[2] < b[2] ? a[2] : b[2]) - (a[0] > b[0] ? a[0] : b[0]);
    const float h = (a[3] < b[3] ? a[3] : b[3]) - (a[1] > b[1] ? a[1] : b[1]);
    return w > 0.0f && h > 0.0f ? w * h : 0.0f;
}

/* Of the parts holding half or more of a draw (with `top` under a half, those holding the most): the one whose place it
 * covers the most of, half or more; else of those holding the most of it (within a thousandth of `top`), the part the
 * draw before went with, else the best fit (the shared area over the two boxes' whole, its intersection over union), the
 * smaller place on a tie (a line or a point, which fits none) */
static int part_of_tied(int slot, const float drawn[4], const float* share, float top)
{
    const float floor = top >= 0.5f ? 0.5f : top - 0.001f;
    const float da = (drawn[2] - drawn[0]) * (drawn[3] - drawn[1]);
    int covered = -1, pick = -1, current = 0;
    float cover = 0.5f, fit = 0.0f, area = 0.0f;
    for (int i = 0; i < g_parts[slot].count; ++i)
    {
        if (share[i] <= 0.0f || share[i] < floor)
            continue;
        const float* p = g_parts[slot].place[i];
        const float pa = (p[2] - p[0]) * (p[3] - p[1]);
        const float o = box_overlap(drawn, p);
        const float c = pa > 0.0f ? o / pa : 0.0f, f = da + pa - o > 0.0f ? o / (da + pa - o) : 0.0f;
        if (c >= cover)
            covered = i, cover = c;
        if (share[i] < top - 0.001f)
            continue;
        current |= i == g_parts[slot].current;
        if (pick < 0 || f > fit + 0.0001f || (f >= fit - 0.0001f && pa < area))
            pick = i, fit = f, area = pa;
    }
    return covered >= 0 ? covered : current ? g_parts[slot].current : pick;
}

/* The part of slot's drawing a draw (its box) is in, or -1 */
static int mover_part(int slot, const float drawn[4])
{
    const float x = (drawn[0] + drawn[2]) * 0.5f, y = (drawn[1] + drawn[3]) * 0.5f;
    const float w = drawn[2] - drawn[0], h = drawn[3] - drawn[1];
    float share[MOVER_PARTS];
    unsigned char fits[MOVER_PARTS]; /* a part, and not one it's too big for */
    int near = -1, editor = 0;
    float top = 0.0f, near_gap = PART_REACH;
    for (int i = 0; i < g_parts[slot].count; ++i)
    {
        const float* p = g_parts[slot].place[i];
        share[i] = 0.0f, fits[i] = 0;
        if (g_parts[slot].kind[i] != 0)
            continue;
        const float* l = g_parts[slot].last[g_movers_done][i];
        const int seen = g_parts[slot].drawn_last[g_movers_done][i];
        const float pw = p[2] - p[0], ph = p[3] - p[1];
        const float lw = seen ? l[2] - l[0] : 0.0f, lh = seen ? l[3] - l[1] : 0.0f;
        if (w > (pw > lw ? pw : lw) * 1.25f + 48.0f || h > (ph > lh ? ph : lh) * 1.25f + 48.0f)
            continue;
        fits[i] = 1;
        /* (a line or a point: in or out by its middle) */
        share[i] = w * h > 0.0f ? box_overlap(drawn, p) / (w * h) : box_gap(p, x, y) == 0.0f ? 1.0f : 0.0f;
        top = share[i] > top ? share[i] : top;
    }
    /* no place holds half of it (a plugin's 1,000 draws a frame are nearly all held): the part it's near, the editors' places */
    for (int i = 0; top < 0.5f && i < g_parts[slot].count; ++i)
    {
        const float* p = g_parts[slot].place[i];
        if (g_parts[slot].kind[i] != 0)
            editor |= box_gap(p, x, y) == 0.0f;
        if (!fits[i])
            continue;
        const float gap = box_gap(g_parts[slot].drawn_last[g_movers_done][i] ? g_parts[slot].last[g_movers_done][i] : p, x, y);
        if (gap <= near_gap && (near < 0 || gap < near_gap))
            near = i, near_gap = gap;
    }
    int part = -1;
    if (top >= 0.5f || ((near < 0 || editor) && top > 0.0f))
        part = part_of_tied(slot, drawn, share, top);
    else if (near >= 0 && !editor)
        part = near;
    g_parts[slot].current = part;
    return part;
}
