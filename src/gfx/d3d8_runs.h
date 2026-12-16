/* The characters' draws handed over to be joined ([graphics.effects] charbatch): d3d8.c includes this before draw_packet,
 * after obj and the device state, whose names it uses. It is no file of its own.
 *
 * The back ends' dispatch keeps such a draw and joins the next one like it to it (gfx_draw_run, gfx_dispatch_runs.h), so the
 * draw's vertices and indices are read later than the game's call: when the next draw that isn't like it comes, or anything
 * else the back end is asked. That holds only for memory that stays as it is till then. Here: the bound index buffer's own and
 * the bound vertex buffers' own, which the game changes through a lock (Buffer_Lock sends what's kept first) and frees through
 * the buffer's release (obj_destroy: gfx_tex_destroy and gfx_buf_destroy send it). Never a ...UP draw's memory, gone after the
 * call, nor a copy VanaCore made of a draw's vertices or indices (a giant tree's band, a window's corners, packed streams),
 * rewritten for the next.
 *
 * A character's draws alone (GfxDraw.is_char): the game draws a character's mesh a run of triangles at a time with the same
 * state set again before each, where the zone's draws and the effects' differ from one to the next. Lower Jeuno, 2026-12-12:
 * about half of some 1,400 character draws a frame joined, 46.5 to 50.2 fps. */
#pragma once

/* bytes at p, all inside buffer b's own memory */
static int run_inside(const void* p, uint32_t bytes, const Obj* b)
{
    if (!p || !b || !buf_mem(b) || bytes > b->size)
        return 0;
    const uint8_t* m = (const uint8_t*)GUEST_PTR(buf_mem(b));
    return (const uint8_t*)p >= m && (const uint8_t*)p + bytes <= m + b->size;
}

/* gfx_draw for the game's draw as draw_packet made it: a character's indexed triangle list from the bound buffers may wait */
static void run_draw(const GfxDraw* d, uint32_t up_data)
{
    int ok = !up_data && d->is_char && d->prim == GFX_TRIANGLELIST && d->indices && d->index_size &&
        d->count <= 0x100000u && run_inside(d->indices, 3 * d->count * d->index_size, obj(g_dev.cur.ib));
    for (int s = 0; ok && s < GFX_NSTREAMS; ++s)
        if (d->cpu[s] || d->data[s])
            ok = (!d->data[s] || d->data[s] == d->cpu[s]) && run_inside(d->cpu[s], d->cpu_size[s], obj(g_dev.cur.stream[s]));
    if (ok)
        gfx_draw_run(d);
    else
        gfx_draw(d);
}
