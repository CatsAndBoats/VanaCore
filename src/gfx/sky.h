/* VanaCore's sky (sky.c, [graphics] sky): drawn in place of the game's dome. True Sky's first phase (research/true-sky.md): the
 * dome's own colours drawn again by VanaCore, so the atmosphere, clouds and rain can be built on it. Direct3D 12 (gfx_sky). */
#pragma once

#include "gfx.h"

#ifdef __cplusplus
extern "C" {
#endif

/* [graphics] sky: enabled; log 1: a line in the log as the sky takes the dome, or lets it be (sky.log); clouds 1: VanaCore's
 * clouds (sky.clouds) and their amount (times the weather's cover), speed, size and height, and how many
 * high streaks (times the weather's), each a least and a most, picked between at each zone-in (sky_zone); their brightness;
 * parallax 1: three decks of them, the higher the slower (sky.clouds.parallax); gameclouds 1: the game's own cloud layers kept over them
 * (sky.gameclouds; 0 left out while VanaCore's are drawn: sky_hides) */
typedef struct SkySettings
{
    int enabled;
    int log;
    int clouds;
    float amount[2], speed[2], size[2], height[2], streaks[2];
    float brightness;
    int parallax;
    int gameclouds;
    int below; /* clouds under the camera too: 0 never, 1 in the Sky zones (sky_zone), 2 in every zone */
    int hide_upper; /* in the Sky zones, the clouds overhead left out (their wisps too): the ones below stay */
    float below_sun; /* how much of the sun's light the clouds below take with the sun overhead (0 to 1) */
    int below_streaks; /* the high wisps over the clouds below too */
    float cloudlets, veils; /* how many small clouds in rows and thin streaked sheets at dawn and dusk (each times the weather's) */
    float sunset;      /* the low sun's colours on the clouds (0 none to 2) */
    int dusk;          /* a dawn's or dusk's clouds: -1 by chance, 1 the thin sheets', 0 the main clouds' (sky.clouds.held) */
} SkySettings;

void sky_configure(const SkySettings* settings);
/* Each frame: the weather shown (0x057's id: the server's, or a Weather preview's; -1 not known, taken as clear), which sets how
 * much of the sky the clouds cover and how dark they are; by_hand: one picked (VanaCam's, a Weather preview), which the clouds
 * change to in a couple of seconds instead of some twenty */
void sky_weather(int weather, int by_hand);
/* The clouds as they're drawn now, for a moment kept and shown again (VanaCam): this zone's amount, size, height and streaks, and
 * whose the dawn or dusk is (as SkySettings.dusk; -1 none is on). 0: VanaCore's clouds aren't on */
int sky_clouds_now(float out[5]);
/* The zone the player is in (d3d8_set_grass_zone), for the clouds under the camera in the Sky zones (sky.clouds.below) */
void sky_zone(int zone);
/* A weather's sky borrowed from another zone's files (d3d8_weather_look.h): the dome's colours laid over the game's by `k` (0 none
 * to 1 all), from 8 slices' colours (0 to 1) at their heights (0 the horizon, 1 the zenith). While k is over 0 the dome is taken
 * and drawn by VanaCore as [graphics] sky does, whatever that's set to (Direct3D 12; Direct3D 11 keeps the game's dome), but VanaCore's clouds
 * only with that on: with it off the game's own stay */
void sky_set_look(const float slice[8][3], const float elev[8], float k);

/* The matrices a draw is made with (Direct3D's world, view and projection, 16 floats each, by rows) */
typedef struct SkyCamera
{
    const float *world, *view, *proj;
} SkyCamera;

/* A 3D draw into the frame's world (d3d8.c draw_packet), before it's drawn: number its place among the world's draws this frame (1
 * the first), round_camera 1 when its view and world matrices move nothing (the camera at their origin). The game's dome is the
 * world's first draws but for a few at some camera angles, triangle strips of colour round the camera from the horizon up (phase
 * 0's captures): each one's vertices are taken into the sky's rings and the draw is skipped (1). The first draw after them that
 * isn't one gets 2, and so does each one after it till the sky is drawn: draw it (sky_flush) just before, into its target. 0:
 * nothing to do. cam: what it's drawn with (the dome's first strip's are kept) */
int sky_scene_draw(const GfxDraw* d, uint32_t prim, uint32_t nverts, uint32_t number, int round_camera, const SkyCamera* cam);
/* The sky drawn into the target bound now (the world's), from the dome's rings taken this frame. `view`: the view matrix of the
 * draw it goes before (the world's first), whose turn the sky takes in place of the dome's: with [camera] view.fresh the game's
 * view is built again between the two, and the dome's is the frame before's (sky.c view_now). NULL: the dome's */
void sky_flush(const float* view);
/* The world's scene ends (d3d8.c scene_finish), before anything is laid over it: the sky drawn into it if it's still due, the dome
 * having been the last of the world's draws. view: the world's, as sky_flush's */
void sky_scene_end(GfxTex* rt, GfxTex* depth, const float* view);
/* An addon's or a plugin's 3D draw into the world's target as a scene begins or ends (d3d8.c d3d8_addon_scene): not one of the
 * world's, so not counted among them, but there before the dome's. The next sky drawn goes behind it */
void sky_addon_draw(void);
/* A 3D draw (d3d8.c), its view and world matrices: 1 when it's one of the game's cloud layers and VanaCore's clouds were drawn
 * this frame: left out, as the game's (dishes wider than a zone round the camera, drawn after the world, blended and mostly
 * opaque) cover the whole sky over them. 0 draw it */
int sky_hides(const GfxDraw* d, uint32_t nverts, const float* view, const float* world);

/* 1 for a draw that is a part of the game's sky, whatever draws it: a strip of its dome, its sun or its moon (with their glow),
 * its stars or a layer of its clouds. view, world: its matrices. For a ride, where the sky turns (d3d8_ride_sky.h) */
int sky_part(const GfxDraw* d, uint32_t prim, uint32_t nverts, const float* view, const float* world);

/* 1 for the game's sun, moon or stars (d, with its view and world matrices and its vertex count) while VanaCore's clouds are
 * drawn: they dim it (GfxDraw.sky_obj) */
int sky_object(const GfxDraw* d, const float* view, const float* world, uint32_t nverts);

#ifdef __cplusplus
}
#endif
