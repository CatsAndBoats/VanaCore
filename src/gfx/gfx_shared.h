/* What the two back ends' scene effects do the same way (gfx_d3d11.c, gfx_d3d12.c), kept once here: the sun's glide, the
 * shader tokens the shadow casters keep, the shadow casters' copies' budget and FSR 1's sizes. Not renamed per back end
 * (gfx_rename.h): one copy for both. The game's thread. */
#pragma once

#include <stdint.h>

#include "gfx.h"

/* The answers of the game's visibility probes (gfx.h gfx_sight), from the back end's thread to the game's: _told adds one, _take
 * hands over up to `most` of those not taken yet, oldest first, each its ticket * 2 + 1 if anything was lit. One that finds no
 * room is dropped. _lit: whether anything of the 16x16 32-bit pixels at p is, as the game counts them (FFXiMain 0x1006C6C0: the
 * first byte's top bit, every second pixel of every second row). */
#define GFX_SIGHT_N 16u
void gfx_sight_told(uint32_t ticket, int lit);
uint32_t gfx_sight_take(uint32_t* out, uint32_t most);
int gfx_sight_lit(const uint8_t* p, uint32_t row);

/* The sun as the shadows follow it (from XI on Anything, rubymatrix/xi-on-anything, gfx_d3d12.c): the game moves it on in
 * steps (a quarter degree each game minute, every 2.4 s), and the shadows glide from where they are to each over the next 2.5
 * seconds rather than jump their whole edge - long ones at dawn and dusk most. at: where they are now (the back end's sunw),
 * from where toward to, p of the way there (1: there). */
typedef struct GfxSunGlide
{
    float from[3], to[3], p;
    uint64_t was_ns; /* the last frame's time (gfx_sun_glide_on) */
} GfxSunGlide;

/* A direction v (the world's) from the sky as the game has it to where a ride's turn has it now (GfxSkyTurn, gfx.h); back 1 the other
 * way. As it is while there's no turn */
static inline void gfx_sky_turn(const GfxSkyTurn* t, float v[3], int back)
{
    const float a[3] = { v[0], v[1], v[2] }, *m = t->m;
    for (int j = 0; t->serial && j < 3; ++j)
        v[j] = back ? a[0] * m[3 * j] + a[1] * m[3 * j + 1] + a[2] * m[3 * j + 2] : a[0] * m[j] + a[1] * m[3 + j] + a[2] * m[6 + j];
}
/* The sun, `at` as the game has it: into world with the scene's turn in it, and from there into its view */
static inline void gfx_sun_placed(const GfxScene* s, const float at[3], float world[3], float view[3])
{
    for (int j = 0; j < 3; ++j)
        world[j] = at[j];
    gfx_sky_turn(&s->sky_turn, world, 0);
    for (int j = 0; j < 3; ++j)
        view[j] = world[0] * s->view[j] + world[1] * s->view[4 + j] + world[2] * s->view[8 + j];
}

/* The game's sun direction w taken: the glide toward it starts from `at`. At once (now, or a turn past about 6 degrees: the
 * game's light turning over to the moon at 06:00 and 18:00, a new place) `at` jumps there, as before the glide. */
void gfx_sun_glide(GfxSunGlide* g, float at[3], const float* w, int now);
/* A frame of the glide: `at` moved on by the time since the last (2.5 s the whole way, whatever the frame rate) */
void gfx_sun_glide_on(GfxSunGlide* g, float at[3]);

/* The sun's shadows round sunrise (sun_dusk), for a Vana'diel minute of the day (0 to 1440): the game's light is the moon's
 * going out through 05:00 to 06:00 (its colour reaches nothing) and the sun's comes on at full at 06:00, so the zone had no
 * shadows until then and then all of them at once. Returns the strength the shadows have from 05:30 to 06:00 with no light of the
 * game's to give it (GFX_DAWN_DAY, the day factor), going out over the six minutes after 06:00, by which time the game's own
 * light has taken over; *ramp is what the shadows' strength is multiplied by through 05:30 to 06:30 (0 to 1 as a smoothstep, 1
 * outside it), so neither the floor nor the game's light coming on shows as a step. 0 and 1 where the minute isn't known (<= 0).
 * At dusk *ramp also goes 1 to 0 through 17:30 to 18:00 and back to 1 by 18:30 (the day 0 there): the game's light turns 180
 * degrees, sun to moon, at 18:00, and the shadows turn with it while there are none. */
#define GFX_DAWN_DAY 0.85f
float gfx_dawn(float minute, float* ramp);

/* Round the game's two turns of its light, sun to moon at 18:00 and moon to sun at 06:00 (180 degrees in a frame, the sun's light
 * coming on at full): 0 at each turn, 1 GFX_TURN_HALF Vana'diel minutes either side and beyond, a smoothstep between; 1 where the
 * minute isn't known (<= 0). The shadows' strength with "Shadows at night" on (gfx_sun_light's night_turns) and the game's own
 * sun and moon light (d3d8_sun.c d3d8_brighten) go by it, so neither turn shows */
#define GFX_TURN_HALF 30.0f
float gfx_light_turn(float minute);

/* gfx_scene_done's sun_dusk round sunrise, gfx_dawn's two factors (day: the strength the shadows have, ramp: what everything they
 * are is multiplied by). minute 0 (sun_dusk off, or no minute known) gives day 0 and ramp 1. While day is above 0 the shadows
 * fall from where the sun is about to be (its bearing at 06:00, the world's +x, as low as `low`, the sine DUSK_LOW): sw (the
 * light's direction in the world's axes, wy the sign of the world's up) is set to it and *height to `low`, so the maps keep
 * the bearing the game's light has when it takes over. */
typedef struct
{
    float day, ramp;
} GfxDawn;
GfxDawn gfx_dawn_sun(float minute, float low, float wy, float sw[3], float* height);

/* the direction the shadows fall from, sw (in the world's axes) through the view's rotation, normalized, into out[0..2] */
void gfx_sun_shadow_dir(float out[3], const float sw[3], const float* view);

/* The light the sun's shadows fall from this frame, and their strength (both back ends' gfx_scene_done). From the lit draws' sun
 * (sunw, in the world; up the world's up, eased): at dusk and dawn FFXI's light stays strong while it sets past the horizon (it
 * goes on lighting the world from under it), so with sun_dusk the shadows keep its bearing but fall from no lower than
 * GFX_DUSK_LOW over the horizon - long - and fade only once it's well under (GFX_DUSK_GONE; not lower: flat ground under a sun
 * that low shades itself in the map), and they're brought in round sunrise (gfx_dawn_sun). The strength `day` comes in as the
 * sun's height gives it and goes out scaled by the cloud (sun_direct: the sun's share of the scene's light, eased into `direct`
 * frame to frame while `measured`: the sun is the game's own this frame and not held; dl and al its luminances, for the trace),
 * the dawn, and a room (GfxScene.indoors, by moghouse). Or, sun_free, the light is where the panel puts it (sun_free_az a
 * bearing round the horizon, sun_free_el a height over it, degrees), at full strength whatever the hour, the cloud or the room:
 * for testing shadows at the angle a report was at. */
#define GFX_DUSK_LOW 0.3f   /* a sine: about 17 degrees up */
#define GFX_DUSK_GONE -0.5f /* ... 30 down */
typedef struct GfxSunLightIn
{
    const GfxScene* s;  /* its view (the world's up from its up row), minute, indoors and light */
    const float* sunw;  /* toward the sun in the world, as the lit draws gave it */
    const float* up;    /* the world's up, eased */
    float sun_free, sun_free_az, sun_free_el, sun_dusk, sun_direct, moghouse; /* [graphics.effects] */
    int measured, eased; /* the cloud's share is measured this frame, and eased toward (else taken) */
    float sun_tilt;      /* [graphics.effects] sun_tilt: degrees toward the south (gfx_shared.c sun_tilt) */
    float sun_moon;      /* [graphics.effects] sun_moon: 0 no shadows from the moon outdoors at night (gfx_shared.c moon_shadows) */
    int chars;           /* the characters cast the sun's shadows (gfx_shadow_reaches) */
} GfxSunLightIn;
typedef struct GfxSunLight
{
    float sw[3];  /* toward the light the shadows fall from, in the world */
    float height; /* its sine over the horizon, after the dusk clamp and the dawn */
    float day;    /* in: the strength the sun's height gives; out: scaled by the cloud, the dawn and the room */
    float direct; /* in and out: the cloud's share, eased (unchanged unless measured) */
    float dl, al; /* the sun's and the ambient's luminance when measured */
    int free_sun; /* the light placed by hand (sun_free) */
} GfxSunLight;
void gfx_sun_light(const GfxSunLightIn* in, GfxSunLight* out);

/* The card Direct3D 12 made its device on, kept for the process: its adapter's LUID (the two halves) and its make (vendor,
 * device and subsystem ids). A device made after a lost one (native.c vanacore_gfx_device_recover), Direct3D 12's again or
 * Direct3D 11's in its place, goes on this card, not on DXGI's high-performance pick of the moment: right after a hang that
 * was the processor's own graphics, and the game ran at 0-3 fps (an RX 7900 XTX, 2026-11-01 and 11-02; on 11-02 the LUID
 * kept wasn't listed either). gfx_card_known is 0 before Direct3D 12 made a device, as when renderer=d3d11 from the start,
 * and after gfx_card_forget (any card will do). */
void gfx_card_remember(uint32_t low, int32_t high, uint32_t vendor, uint32_t device, uint32_t subsys);
int gfx_card_known(void);
void gfx_card_forget(void);
/* The remembered card among the adapters of `factory` (an IDXGIFactory1 or later), as an IDXGIAdapter1* with a reference for the
 * caller: the one with its LUID, else one of its make (a card Windows restarted comes back under a new LUID). NULL when none is
 * remembered or the card isn't listed (yet: AMD's driver takes seconds to come back). The adapters listed go in the log when
 * the card isn't found by its LUID, once for each different list. */
void* gfx_card_find(void* factory);

/* A shader's tokens as shadow casters hold them: the game's own are freed by DeleteVertexShader/DeletePixelShader (a zone
 * change), but an entry of the sun's cache or a snap may build its shaders from them long after. One copy per program (its
 * hash, as the shaders' keys have it; `pixel` 1 for a pixel shader), kept for the session. t itself for a fixed function
 * (prog 0) or no tokens. */
const uint32_t* gfx_tokens_kept(uint32_t prog, int pixel, const uint32_t* t);

/* A shadow caster's vertices or indices from a buffer the game rewrites between draws are copied as they are when drawn
 * (from XI on Anything, rubymatrix/xi-on-anything, runtime/portable/gfx_d3d12.c: caster_snapshot): up to
 * GFX_CASTER_COPY_MOST bytes a stream, GFX_CASTER_COPY_FRAME a frame. True if n more bytes fit this frame's (`serial`), and
 * they're counted. */
#define GFX_CASTER_COPY_MOST (1u << 20)
#define GFX_CASTER_COPY_FRAME (8u << 20) /* a buffer rewritten for 300 frames costs no more than this */
int gfx_caster_copy_ok(uint32_t n, uint64_t serial);

/* FSR 1 (VanaCore's own, in AMD's FSR's place): for the scene `s` drawn into a target cw x ch at `factor` (the render size
 * over the output's), the viewport's part of the target (vp: x, y, width, height), its size (in_w x in_h) and the size it's
 * shown at (out_w x out_h). 0 when this frame's scene isn't one to make larger: a scene larger than it's shown (the game's
 * 4096 glow picture, a frame mid-resize), or one drawn at its full size by a mode that draws it smaller (the frame FSR came
 * on in). */
int gfx_fsr1_sizes(const GfxScene* s, uint32_t cw, uint32_t ch, float factor, float vp[4], uint32_t* in_w, uint32_t* in_h,
    uint32_t* out_w, uint32_t* out_h);

/* 1 when the fence between the game and VanaCore.Dlss.exe is not shared but waited for on the CPU (dlss_ipc.h, cpu_sync):
 * under Wine and Proton, which can't open a fence from another process (the helper dies in vkImportSemaphoreWin32HandleKHR).
 * VANA_DLSS_FENCE=cpu asks for it on Windows too (to try it), =gpu keeps the shared fence under Wine. */
int gfx_dlss_cpu_sync_wanted(void);

/* 1 while the helper is the player's own program ([graphics] dlss.exe) in place of VanaCore.Dlss.exe: which cards it runs on
 * and which DLLs it needs are its own to say (its state and message), so neither back end checks them before starting it */
int gfx_dlss_custom(void);
void gfx_dlss_custom_set(int on);

/* VanaCore's player light ([graphics.effects] player_light, the composite's player_light): a light hung over the player, shining
 * down, a pool of light round them: through the Vana'diel night it lights the pool, by day what is round the pool goes darker.
 * From the scene `s` (its focus, view, night_clock for the light and the darkening, whatever Night is; night for the light's gain: more with Dark night on)
 * and the settings (strength 0 off, to 2; radius of the pool in world units; warm 0 white to 1 a torch's orange; day how dark round the pool by day, 0 to 1, whatever the strength): plight = the player's feet in view space, w the
 * pool's radius (0: none this frame: off, no player); plight2 = its colour times its gain (0 by day), w the share of the light
 * taken off round the pool (0 at night). The light hangs max(0.8 radius, 3) over them. */
void gfx_player_light(const GfxScene* s, float strength, float radius, float warm, float day, float plight[4], float plight2[4]);
/* its strength at night, or by day: `own` that time's setting (player_light_at_night, player_light_by_day; under 0: not set, as
 * player_light's), 0 to 2; 0 with the light off (`on`, player_light, 0) */
float gfx_player_light_at(float on, float own);
/* ... and as a point light of its own (Direct3D 12's, gfx_d3d12_lights.h pl_own), which lights where the composite's night lamp
 * doesn't: by day as by_day has it, less as the night comes in, and in a dungeon or a Mog House, which has no night, as at_night
 * has it. By day it is GFX_PLAYER_BY_DAY times as strong, having the daylight to show against */
#define GFX_PLAYER_BY_DAY 2.0f
float gfx_player_light_own(const GfxScene* s, float on, float at_night, float by_day);

/* VanaCore's spell lights ([graphics.effects] elight_spell; the effects' light, fx_els and fx_elc): a spell or an ability on
 * a character is a light where it is cast, and not only the screen-space bleed round its sprite (elight_actor). d3d8.c says
 * where each of its additive draws is in the world (character_effect); here they are gathered into at most GFX_SPELL_LIGHTS
 * places, the draws within SPELL_LIGHT_MERGE world units of one another counting as one light, and each place eased in and
 * out so a light doesn't blink with the frames its particles happen to be drawn in. The light's colour and brightness are
 * not here: they are read from the effect's own picture on the GPU (el_part(2), fx_els), so a spell lights the world in the
 * colour it is drawn in.
 *
 * want: the back end says each frame whether it is going to read them (el_run). Off, add does nothing and the places are
 * let go: nothing reads them, so nothing would ever clear what the draws kept adding.
 * add: a draw's place in the world. lights: the places as they are now, each x, y, z and w = how far it is faded in (0..1;
 * a place at 0 is let go), each in its own slot and not packed - the GPU keeps a light's colour by slot - and the live
 * ones counted in the return; called once a frame, since it eases by the time since the last call. forget: all of them
 * (the light turned off, or its targets let go). */
#define GFX_SPELL_LIGHTS 4
#define SPELL_LIGHT_MERGE 3.0f
void gfx_spell_lights_want(int on);
void gfx_spell_light_add(const float p[3]);
unsigned gfx_spell_lights(float out[GFX_SPELL_LIGHTS][4]);
void gfx_spell_lights_forget(void);

/* VanaCore's lamp lights ([graphics.effects] elight_lamp; the same passes as the spell lights), two kinds:
 * - the zone's own point lights, as its DAT has them (gfx_zone_lights_set: core/zonelights.cpp), where they are and in the colour they
 *   are, lit whether or not the game draws their flames. pick: the `most` nearest `cam` (the world's) within GFX_LAMP_FAR, each
 *   where it is and w how bright (its power, faded out toward the first one left out, else toward GFX_LAMP_FAR, so none pops),
 *   its colour and how far it reaches (`reach` for the 10 units most of the game's have); the count. (Always 24 till
 *   2026-12-20: Lower Jeuno's farther street lamps stayed dark whatever Lamp Count said.)
 * - a flame the zone has no light for (a lantern, a brazier): an additive draw no wider than a lamp (d3d8_lamps.h lamp_note) at
 *   one of the zone's own effects' places and not by one of its lights. A character's effect is at none of them, wherever it is
 *   drawn: told by what stood near it, a Lich's Ice Spikes lit the room as a lamp (2026-12-01). Gathered as the spell
 *   lights are, the draws within LAMP_LIGHT_MERGE of one another one flame. Every flame found is REMEMBERED for the zone (up to
 *   LAMP_FLAMES_MOST; the game draws a flame only in view) and the GFX_LAMP_LIGHTS nearest the camera are lit, a new one taking
 *   the place of the farthest only when well nearer than it (8 lit, the first found, till 2026-12-09: most of Lower Jeuno's
 *   lamps never lit). A flame is put out once it has gone 3 seconds undrawn near and ahead of the camera (a street lamp by day),
 *   and lit again when drawn. Its place across is the zone's effect's; its height its draws' over their first second.
 * add: a draw's place in the world. lights: as gfx_spell_lights, given where the camera is and which way it looks; a place taken
 * this frame comes out once at w = 0, so the GPU lets the colour it kept for the slot's last lamp go. */
#define GFX_LAMP_LIGHTS 48 /* the most: [graphics.effects] elight_lamp_count picks how many (8, 16, 30 or 48) */
#define LAMP_FLAMES_MOST 256
#define GFX_ZONE_LIGHTS 24
#define LAMP_LIGHT_MERGE 2.5f
#define LAMP_LIGHT_LIFT 0.35f /* a flame's light this far over its draws' middle, in world units */
/* every light the back end lights by, one point light each whatever made it (gfx_d3d12.c PointLight): the spells', the flames',
 * then the zone's own (and the player's) in that order, the first 52 with their colour read from the effects' picture (76 in all:
 * the effects' HLSL has the number). The zone's own past their 24 take the flames' places no flame holds, in their own colours */
#define GFX_POINT_LIGHTS (GFX_SPELL_LIGHTS + GFX_LAMP_LIGHTS + GFX_ZONE_LIGHTS)
void gfx_zone_lights_set(const float* lights, unsigned count, const float* places, unsigned nplaces);
/* ... and where the effects of the sub-area the game shows are (a house's or a shop's rooms, from a DAT of their own:
 * core/zone_casters.cpp), for gfx_zone_effect_near alone */
void gfx_sub_places_set(const float* places, unsigned nplaces);
/* How near p is one of the zone's or its sub-area's own effects' places, squared, across the ground: within 1.5 across and 2 up or
 * down, else 1e30. Which thread: the one the game's draws are prepared on (the places are set with it idle) */
float gfx_zone_effect_near(const float p[3]);
/* Placed lights (vanacore_gfx_set_placed_lights: core/lights.cpp, data\lights.json and addons' vana.world.lights): point lights as the
 * zone's own are, GFX_PLACED_FLOATS floats each - where (the world as the game draws it; [1] NaN: a copy's light's height), how far it
 * reaches (NaN: a copy's light's), its colour ([4] NaN: a copy's light's), its intensity, its shadows' strength, its disc's radius and
 * its characters' shadows' reach (each < 0: as every light has it), and 1 for a copy: it takes after the zone's own light nearest it
 * across the ground, within GFX_PLACED_COPY (none: no light), and lights only while that one does (a street lamp's by its hours).
 * pick takes them with the zone's own, the nearest the camera; a placed one's id is GFX_PLACED_ID + its index, and gfx_placed_light
 * gives its floats (NULL for one of the zone's) */
#define GFX_PLACED_LIGHTS 64
#define GFX_PLACED_FLOATS 13 /* [12]: a copy's zone light's own brightness from now on, times this (1: as it is) */
#define GFX_PLACED_ID 0x8000u
#define GFX_PLACED_COPY 12.0f
void gfx_placed_lights_set(const float* lights, unsigned count);
const float* gfx_placed_light(unsigned id);
int gfx_placed_shadows_wanted(void);
/* Water Style Game ([graphics] water.style 0 with water on, d3d8_water.h d3d8_set_water): the game's own water reflects by the
 * scene effects' reflections (Direct3D 12's fx_ssr, gfx_d3d12_water_hlsl.h). gfx_water_refl: its strength (water.mirror; 0 none),
 * how far it reflects in yalms (water.mirror.reach; 0 as far as the reflections reach) and its ripples (water.mirror.waves) */
void gfx_set_water_refl(float strength, float reach, float ripples);
const float* gfx_water_refl(void);
/* VanaCore's own water (Custom) mirrors by rays too (d3d8_water_rays.h): whether it's asked for (d3d8_set_water: water.mirror over
 * 0), and whether the back end has what the rays need, the zone's meshes' tree or the sky map (Direct3D 12 with Reflections' Method
 * at Ray Tracing, gfx_d3d12_wrays.h; else 0). From the frame before: both are made after the water is drawn */
void gfx_set_water_rays(int wanted);
int gfx_water_rays(void);
void gfx_set_water_rays_ready(int ready);
int gfx_water_rays_ready(void);
/* A placed flame entry ([11] 2: lights.json's "flame") within GFX_PLACED_FLAME of the flame light at `at` (the world's) across the
 * ground, the nearest: its tint (rgb, 1 1 1 when it has no colour) and its intensity times the flame's (w). Returns its entry, NULL if none. */
#define GFX_PLACED_FLAME 3.0f
const float* gfx_placed_flame(const float at[3], float out[4]);
/* A placed "lamps" entry's ([11] 3) scales for every one of the place's own lights and flames: brightness, reach (1 1: none) */
void gfx_placed_lamps(float out[3]); /* intensity, reach, shadow strength (0 unless opted in) */
/* ... pick's `ids` (may be NULL): each picked light's index among the zone's, the same light from frame to frame. `most`: how many
 * it picks, up to GFX_ZONE_PICK: the zone's own GFX_ZONE_LIGHTS places and the Lamp Count places no flame holds (gfx_lamp_slot_taken) */
#define GFX_ZONE_PICK (GFX_ZONE_LIGHTS + GFX_LAMP_LIGHTS)
/* the farthest from the camera a lamp is lit, world units: the zone's own (faded out over the last fifth) and a flame found */
#define GFX_LAMP_FAR 150.0f
unsigned gfx_zone_lights_pick(float at[GFX_ZONE_PICK][4], float color[GFX_ZONE_PICK][4], unsigned ids[GFX_ZONE_PICK], const float cam[3],
    float reach, unsigned most);
/* ... lit (1): the back end lights by them and this zone has some, so they stand in for the game's own point lights, which are the same */
int gfx_zone_lights_lit(void);
void gfx_lamp_lights_want(int on);
/* (radius: how far across the draw's middle it is, world units: a flame's light is as bright as its biggest draw is wide, a small
 * lantern's a fifth of a hearth's, LAMP_SIZE_FULL) */
void gfx_lamp_light_add(const float p[3], float far2, float radius);
unsigned gfx_lamp_lights(float out[GFX_LAMP_LIGHTS][4], const float cam[3], const float ahead[3], unsigned most);
/* ... whether a flame holds lamp light place i now (lit, coming in or going out); one none holds is free for one of the zone's own */
int gfx_lamp_slot_taken(unsigned i);
/* The flames found in this zone (drawn a second in all), each where its light stands (x, height, y as the world is drawn), into
 * `out` (4 floats each: and its size, the radius of its widest draw; up to `most`): the count. And flames found before (core/zonelights.cpp's cache), each kept if it is at
 * one of the zone's effects' places, lit from now as if drawn (in a flame's warm colour till it is) */
unsigned gfx_lamp_flames(float* out, unsigned most);
void gfx_lamp_flames_seed(const float* xyz, unsigned count);
/* Whether the zone's street lamps are lit now (its DAT's lights' hours; core/zonelights.cpp): a flame not drawn since this last
 * changed gives light only while they are, so one from the cache isn't lit by day (the game draws a street lamp's only at night) */
void gfx_lamp_flames_hours(int lit);
/* What each lamp light goes by ("link"): a street lamp by its own hours, as the zone's DAT has them; a light with none - a flame, a
 * placed light, one of the zone's that is always lit - by the street lamp nearest it, or with none in the zone by the clock. So
 * they all come on and go out together, outdoors; under a roof (`in`, 0 to 1) those without hours stay whole.
 * gfx_lamp_link_set: each frame, the clock's share, the weather's (they come on by day that far under a dark one) and `in`; the
 * most any light has of it now (0: no lamp is lit). gfx_lamp_weather_set: how dark the weather is (vanacore_gfx_set_lamp_weather) */
float gfx_lamp_link_set(float clock, float weather, float in);
void gfx_lamp_weather_set(float dark);
float gfx_lamp_weather(void);
void gfx_lamp_lights_forget(void);
/* ... and who stands in a lamp's light: the characters near the player as the game has them (d3d8_set_characters: where each
 * stands and its hitbox's size; fixtures and characters the game doesn't draw left out), kept here for the back end. chars:
 * the GFX_LAMP_CANDIDATES nearest `cam` (the world's), each where it stands and w = its body's radius as a shadow is cast from
 * it; the count. The back end keeps GFX_LAMP_CHARS of them, those the lights fall on most (gfx_d3d12.c lamp_chars): the 8
 * nearest the camera were taken whether lit or not, and in a town a lamp's NPC across the square cast nothing (2026-12-02).
 * A character's shadow in a lamp's light is cast from this, not found on the screen: marched through the depth it was blocks
 * that swung as the camera moved, since the screen knows only the side of a body the camera sees and nothing of how deep it is. */
#define GFX_LAMP_CHARS 16
#define GFX_LAMP_CANDIDATES 64
void gfx_lamp_chars_set(const float* xyzr, unsigned count);
unsigned gfx_lamp_chars(const float cam[3], float out[GFX_LAMP_CANDIDATES][4]);

/* The ink lines on VanaCore's grass ([graphics.effects] outline_grass, outline_width_grass, outline_depth_grass, outline_fade_grass;
 * the composite's toon4), with the grass apart from the world's (outline_nograss): toon4 = how dark (a share of the lines'
 * strength, toon.x; 0 none), their width in pixels on a scene vh lines high (as wide on a 1080-line screen), the silhouette's
 * threshold and the distance they're gone by. A width, threshold or fade of 0 is the world's (toon.y, toon.z, toon2.x). */
void gfx_grass_lines(float strength, float width, float depth, float fade, float vh, const float toon[4], const float toon2[4],
    float toon4[4]);

/* The scene effects' shader build (fx_build in gfx_d3d11.c and gfx_d3d12.c), watched: the 30-odd functions compile in seconds
 * with Microsoft's d3dcompiler_47.dll and in minutes with Wine's own (vkd3d-shader's HLSL compiler, Proton's too), and until
 * they're built the effects draw nothing (no shadows, occlusion, grade, zone lines, sparkles, addons' ground rings) with
 * nothing said: that went unseen on a Mac (CrossOver) through a hundred versions. begin notes the start and says so when the
 * compiler is Wine's; tick (from fx_ready while it builds) says once when it has gone past 20 s; end logs ready or failed
 * with the time taken. gfx_hlsl_compiler_is_wine: "Wine builtin DLL", winebuild's mark in d3dcompiler_47.dll's DOS stub.
 * begin returns 1 when the build takes its shaders from the disk only (gfx_shadercache.h SHADER_DISK), compiling none: Wine's
 * own compiler never finished them in any log we have, and ground at them in the background until the game slowed to 1-4 FPS
 * and stopped, about 20 minutes into every session (an old laptop under GE-Proton, 2026-12-20; the build began again at each
 * start, and from nothing at each new version). With Microsoft's d3dcompiler_47 in the prefix it builds as it does on Windows. */
int gfx_hlsl_compiler_is_wine(void);
int gfx_fx_build_begin(const char* backend);
void gfx_fx_build_tick(void);
void gfx_fx_build_end(int ok);

/* The start-up rebuild's own thread pool (prewarm_shaders in gfx_d3d11.c, prewarm_pipelines in gfx_d3d12.c): half the
 * processors, 1 to 4 threads. The rebuild queued every cached key on the default pool at once, and Wine's starts a new worker
 * for each submission while the others are busy, up to 500: under Proton 654 pairs were hundreds of vkd3d-shader compiles side
 * by side in the 32-bit address space, and a login in the first 50 s ran out of memory (LuaJIT's "not enough memory", a
 * bad_alloc, the crash dump not written: Arnd, 2026-11-18 to 21). gfx_warm_env is the pool's PTP_CALLBACK_ENVIRON for
 * TrySubmitThreadpoolCallback, NULL (the default pool) when it couldn't be made; gfx_warm_threads its maximum (0 then). */
void* gfx_warm_env(void);
unsigned gfx_warm_threads(void);

/* An effects build's shaders compiled side by side (gfx_fx_compile_all): each D3DCompile takes most of a second, and the
 * build made its fifty one after another (near a minute whenever the cache missed: a new build, Recompile shaders). */
typedef struct GfxFxShader
{
    const char* src;
    const char* entry;
    const char* target;
    const char* words; /* what it is, for the notice (the back end's g_fx.at) */
    void** out;        /* where its blob goes (an ID3DBlob*), NULL when it didn't compile */
} GfxFxShader;
typedef void* (*GfxFxCompile)(const char* src, const char* entry, const char* target, void* ctx);
/* Compiles list[0..n) with `compile` on gfx_warm_threads' count of threads (this one among them; 2 at most on Wine's
 * compiler, for the 32-bit address space), below normal priority beside this one so the game's frames keep theirs. Each
 * started sets *at to its words, each done adds one to *step; returns once all are done. */
void gfx_fx_compile_all(GfxFxShader* list, int n, GfxFxCompile compile, void* ctx, volatile long* step, void* volatile* at);
