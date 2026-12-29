/* The sun the shadows fall from (d3d8_sun.c): picked from the directional lights the world's lit draws use. */
#pragma once
#include <stdint.h>

#include "gfx.h"

/* A lit draw's vote for the directional light that points from w (world, unit) toward the light, with its diffuse colour; `draw` is
 * the draw's number in the scene. A light's first vote counts for more (weight 1; its others 0.5). */
void d3d8_sun_vote(const float w[3], const float color[4], float weight, uint32_t draw);
/* Once a frame (`frame`), before the world's effects: the votes counted, the sun picked, into the scene (its camera's view): its
 * direction, colour and first draw, the GfxScene.indoors, warping and vana_minute. Returns how many lights were voted for this frame. */
uint32_t d3d8_sun_pick(GfxScene* sc, uint32_t frame);
/* The light the last d3d8_sun_pick put into the scene (the sun, or the moon by night): its world direction toward it (unit) and its
 * diffuse colour, held while the pick has none. 0 before the first pick (VanaCore's water: d3d8_water.h water_shade) */
int d3d8_sun_world(float dir[3], float color[4]);
/* The sky's turn on a ride, for the frame from here on (d3d8_ride_sky.h; GfxSkyTurn.m, gfx.h); NULL none. The sun goes into the scene
 * turned with it (d3d8_sun_pick); d3d8_sun_world's is the game's own still. d3d8_sky_turned: GfxSkyTurn.serial. d3d8_sky_turn: a
 * direction of the world's as the game has it to where it is now */
void d3d8_sky_turn_set(const float turn[9]);
uint32_t d3d8_sky_turned(void);
void d3d8_sky_turn(float v[3]);
/* How far into the Vana'diel night it is, outdoors, 0 by day to 1 ([graphics.effects] night: d3d8.c night_light), as the last
 * d3d8_sun_pick eased it */
float d3d8_night(void);
/* Indoors, 0 to 1 ([graphics.effects] indoor_bright and indoor_dark: d3d8_night.h night_light): a Mog House, a zone lit by a fixed
 * light alone (its DAT, or its sun not moving with the clock for 10 seconds), as the last d3d8_sun_pick eased it */
float d3d8_inside(void);
/* 1 in a zone its DAT says is lit by a fixed light alone (d3d8_set_fixed_light): a cave, a dungeon, a room, with no sky and so no
 * horizon (d3d8_water_level.h sea_level) */
int d3d8_fixed_light(void);
/* 1 in a Mog House's room, not on its patio, which is outdoors (VanaCore's snow: d3d8_weather.h wx_no_snow) */
int d3d8_in_room(void);
/* 1 anywhere in a Mog House, its patio too (no snow settles there: d3d8_snowfall.h sf_tick) */
int d3d8_in_moghouse(void);
/* indoor_light as it is here, either way (1 lower in a Mog House): brighter, 0 to 5, and darker, 0 to 1, each x d3d8_inside */
float d3d8_indoor_bright(void);
float d3d8_indoor_dark(void);
/* The world's lit draws' light raised by night_bright, night_bright_ambient (through the night), day_bright (through the sun's
 * hours) and indoor_bright (indoors), and lowered by indoor_dark (indoors): kd the directional lights' factor, ka the ambient's,
 * 1 each for none (d3d8_night.h night_light; GfxScene.brighten for sun_direct, which takes the raising alone) */
void d3d8_brighten(float* kd, float* ka);
