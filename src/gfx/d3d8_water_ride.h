/* d3d8_water_ride.h: an include unit of d3d8_water.h (in its scope: g_scene, g_water_set, g_sea, water_affine_inv). The sea a ride
 * goes past (the monorail's: graphics_rides.h). The train stands still there and the game slides the sea by it, one flat sheet
 * an effect moves, so three things are otherwise than in a zone with a sea:
 *   - its level is the sheet's, and there is a sea only in the frames the sheet is drawn in: in the tunnels and the ride's other
 *     places VanaCore's sea plane isn't there (sea_level, sea_tiles);
 *   - the waves go by the sea's own place, not the world's: laid by the world they'd stand still beside the train with the
 *     islands sliding through them (ride_sea_still);
 *   - it's laid before the scene's see-through sheets, not at the scene's end: the ride's trees and the train's glass write no
 *     depth, and water drawn after them went over every one with the sea behind it (ride_sea_lay). */
#pragma once

#define RIDE_SEA_LEAST 200.0f /* a level sheet of a water model this far across is the ride's sea */
#define RIDE_SEA_NEAR 400.0f  /* ... while the camera is over it, or no farther than this from its edge */
static struct
{
    uint32_t seen;  /* the frame (g_scene.frame) its sheet was last drawn in */
    uint32_t laid;  /* ... and the water pass was last run before the scene's sheets (ride_sea_lay) */
    float y;        /* its level in the world */
    float still[16]; /* from the scenery, as if it stood still (the sheet's own coordinates), to the world this frame */
    float back[16];  /* ... and back */
} g_ride_sea;

/* 1: a ride's sea has been drawn this frame */
static int ride_sea_now(void) { return g_ride_sea.seen && g_ride_sea.seen == g_scene.frame; }
/* 1: ... and the water pass has run for it */
static int ride_sea_laid(void) { return ride_sea_now() && g_ride_sea.laid == g_scene.frame; }

/* A water model's level sheet (lo, hi: its box in the world, W: its world matrix there, water_frames): the ride's sea, if it's
 * one an effect moves in a ride's zone, wide enough and where the ride is. A place out of its turn waits 120,000 yalms off to the
 * side, and the game still draws its sheet there when the camera looks that way: taken for the sea, it laid VanaCore's plane over
 * the snow area's valley, on and off as the camera turned or rose (2026-12-30) */
static void ride_sea_note(const float lo[3], const float hi[3], const float W[16])
{
    float eye[16];
    if (!g_ride_zone || g_water_folded <= 0 || (hi[0] - lo[0] < RIDE_SEA_LEAST && hi[2] - lo[2] < RIDE_SEA_LEAST) ||
        !water_affine_inv(eye, g_scene.s.view) || eye[12] < lo[0] - RIDE_SEA_NEAR || eye[12] > hi[0] + RIDE_SEA_NEAR ||
        eye[14] < lo[2] - RIDE_SEA_NEAR || eye[14] > hi[2] + RIDE_SEA_NEAR || !water_affine_inv(g_ride_sea.back, W))
        return;
    memcpy(g_ride_sea.still, W, sizeof g_ride_sea.still);
    g_ride_sea.y = hi[1], g_ride_sea.seen = g_scene.frame;
}

/* A draw made water (water_shade) of the ride's sea: the place its waves, foam and ripples go by is the scenery's, not the
 * world's (texture matrix 3), and the way from there into the view (matrix 4) takes the scenery's movement in */
static void ride_sea_still(GfxDraw* d)
{
    if (!ride_sea_now() || !d->fs.water)
        return;
    float m[16];
    mat_mul(m, d->u.texm[3], g_ride_sea.back), memcpy(d->u.texm[3], m, sizeof m);
    mat_mul(m, g_ride_sea.still, d->u.texm[4]), memcpy(d->u.texm[4], m, sizeof m);
}

/* Before a draw goes out: the frame's water laid now, if the ride's sea is in the frame and this is the first see-through sheet
 * after it. The land and the track are drawn by then (the game draws an effect with a depth bias of its own first) */
static void ride_sea_lay(const GfxDraw* d)
{
    if (!ride_sea_now() || ride_sea_laid() || g_scene.done || g_scene.world_done || d->vs.rhw || !d->pipe.blend || d->depth.zwrite ||
        !d->depth.zenable)
        return;
    uint32_t f, l;
    const Obj* rt = obj(g_dev.rt);
    if (!rt || surface_gpu(rt, &f, &l) != g_scene.rt)
        return;
    gfx_work(GFX_WORK_WATER);
    water_pass(g_scene.rt, g_grass_depth, &g_scene.s);
    gfx_work(-1);
    g_ride_sea.laid = g_scene.frame; /* (the draw binds its own targets after: apply_targets) */
}
