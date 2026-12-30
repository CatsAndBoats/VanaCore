/* d3d8_ride_trees.h: an include unit of d3d8.c. The trees of a ride's scenery (ride_piece 2) in the scene's depth.
 *
 * The game blends every see-through model an effect moves, with no alpha test, and writes no depth for it. Whatever reads the depth
 * took a leaf for what stood behind it: the sky, the fog, the shade and the shadows of the far hills were laid over the trees, and
 * the land, drawn after the trees more than 512 yalms off, went over those. So each such draw goes into the depth as well once it is
 * drawn, no colour, where its picture is solid: as a zone's own trees are, by their alpha test. Window glass is under the cut and
 * stays out of the depth. */
#pragma once

#define RIDE_AWAY 5000.0f /* a stretch out of its turn waits 120,000 yalms off to the side, never seen */

/* After each draw (draw_packet) */
static void ride_tree_depth(GfxDraw* d)
{
    const float* W = g_dev.cur.xf[24];
    if (ride_piece(d, &g_dev.cur) != 2 || !d->depth.zenable || W[12] * W[12] + W[13] * W[13] + W[14] * W[14] > RIDE_AWAY * RIDE_AWAY)
        return;
    uint32_t face, level;
    const Obj* rt = obj(g_dev.rt);
    if (!rt || surface_gpu(rt, &face, &level) != g_scene.rt)
        return;
    const uint8_t mask = d->pipe.write_mask, func = d->fs.alpha_func, caster = d->caster, mover = d->mover;
    const float cut = d->u.params[1];
    d->pipe.write_mask = 0, d->depth.zwrite = 1, d->fs.alpha_func = 5, d->u.params[1] = SCENERY_CUT; /* D3DCMP_GREATER */
    d->caster = 0, d->mover = 0; /* (its shadow is the draw's before) */
    gfx_draw(d);
    d->pipe.write_mask = mask, d->depth.zwrite = 0, d->fs.alpha_func = func, d->u.params[1] = cut;
    d->caster = caster, d->mover = mover;
}
