/* VanaCore's Living Sand (sand.c): the ground the zone's collision calls sand, drawn again over the game's with fine wind
 * ripples carved into it, grains glinting in the sun, the shore's wet band, footprints pressed in where players, NPCs and
 * monsters walk (lit and carved as the ripples are, filling in again with time and wind), grains kicked up at each step,
 * sand blown off the dunes' crests, its own glow in a low sun, heat shimmer and haze over the far sand by day, and in dust and
 * sand storms a rolling wall of dust on the horizon and the storms' whirlwinds drawn again. [graphics] sand, off by default. */
#pragma once

#include "gfx.h"
#include "grass.h"

#ifdef __cplusplus
extern "C" {
#endif

/* [graphics] sand*: enabled; ripples (0 to 2) how strongly the wind ripples show, depth (0 to 2) how deep they and the prints are
 * carved; glints (0 to 2) the grains' sparkle; prints (0 off, 1 on) the footprints, fade the seconds one takes to fill in (wind
 * fills it faster); kick (0 to 2) the grains thrown up at each step; drift (0 to 2) sand blowing along the ground and off the
 * crests; shimmer (0 to 2) the heat's over the far sand by day; wet (0 to 2) the shore's and the rain's darker, glossy sand;
 * quality 0 (no parallax, one size of glint) or 1; view a debug view (0 none, 1 the sand found, 2 the bent normal, 3 the prints'
 * heights, 4 where the ripples stand: red the coarse kind, green the fine, blue the sand left smooth); haze (0 to 2) the far dunes in a warm haze of dust that glows toward the sun; glow (0 to 2) the sand's own light:
 * the sun's sheen along the ripples, the crests lit through against it, a fine gold shimmer of grains in its path, motes of
 * dust alight in the air toward it; twisters (0 off, 1 on) the storms' whirlwinds drawn again as churning funnels of dust in place of the game's flat ones */
typedef struct SandSettings
{
    int enabled;
    float ripples, depth, glints;
    int prints;
    float fade, kick, drift, shimmer, wet;
    int quality, view;
    float haze; /* (0 to 2) the desert's warm haze over the far dunes, glowing toward the sun */
    float glow; /* (0 to 2) the sun's sheen, the lit crests, the gold shimmer and motes */
    int twisters; /* (0 off, 1 on) the storms' whirlwinds: churning funnels of dust in place of the game's flat ones */
    float grain;  /* (0 to 2) the sand's own fine grain laid over the game's blurred sand, near the camera */
} SandSettings;

/* What the weather and the place give the sand each frame (d3d8_sand.h, from the rain's and the weathers' state): the weather
 * (0x057's id, -1 not known), the wind's heading (radians in the ground plane) and strength (0 calm, 1 a sand storm's), how wet
 * the rain has the world (0 to 1), and whether the camera is indoors (no wind, no shimmer) */
typedef struct SandEnv
{
    int weather;
    float wind_dir, wind;
    float wet;
    float indoors;
} SandEnv;

void sand_configure(const SandSettings* settings);
/* The zone the player is in, each frame (0 while there's none): a zone's sand is let go as it changes. */
void sand_set_zone(int zone);
/* The zone's floors (the grass's hand-over, grass_set_floors): the sand ground among them is laid out once and kept on the GPU,
 * with each corner's smooth normal, how near the water it lies and whether it's on a dune's crest. zone 0, or none: let go.
 * While the sand is off nothing is laid out (the floors come for the grass, the water, the snow, the rain all the same). */
void sand_set_floors(const GrassFloors* floors);
/* 1: the sand is on in a zone whose floors came while it was off, so none of it is laid out: the floors are to be handed over
 * again, to the sand alone (the core reads them again: grass_floors::update_sand) */
int sand_floors_wanted(void);
/* The characters and fixtures near the player, each frame: 4 floats each, (x, height, y) and a hitbox size or -1 for a fixture */
void sand_set_characters(const float* xyzr, unsigned count);
/* A character's draw (d3d8.c's is_char), before it's drawn: its model's lowest vertices are kept as its feet, for the prints */
void sand_character_draw(const GfxDraw* d);
/* The graphics device lost and made again: the textures and buffers went with it; the floors come again as for a new zone. */
void sand_device_lost(void);
/* The frame's 3D scene is finished in colour, drawn with depth (after the snow's trails, before the grass): the sand's surface over
 * it, the prints pressed in this frame, the grains and dust in the air (hidden by what the scene's depth has in front). The game
 * draws some of its ground after its characters, so the surface can't be drawn any sooner: what of a character writes no depth
 * (a see-through part) lies at the ground's and is left alone only where the copy's colour isn't taken from beside it (the side
 * taps read sand at the pixel's own depth alone). */
void sand_scene(GfxTex* color, GfxTex* depth, const GfxScene* s, const SandEnv* env);
/* ... and after the water, the rain and the weathers: the heat's shimmer over it all. */
void sand_late(GfxTex* color, GfxTex* depth, const GfxScene* s, const SandEnv* env);
/* One of the game's own twisters, from its funnel's draw (d3d8_sand.h tells it): its foot and its top in the view's space, its
 * width at the top, how much of it the game shows (its draw's fade, 0 to 1). 1: Living Sand draws the funnel itself this frame and the game's draw is to be left out; 0: draw the game's. */
int sand_twisters_active(void);
int sand_twister(const float* foot, const float* top, float r_top, float alpha);
/* 1 while the sand is on and has a zone's sand ground: what the settings panel says ("Sand ground here") */
int sand_here(void);

#ifdef __cplusplus
}
#endif
