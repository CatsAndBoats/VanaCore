/* The back end on a thread of its own ([graphics.effects] gfxthread; gfx_thread.c says how and why). gfx_dispatch.c goes to
 * gfx_thread_backend in place of the chosen back end's table while it's on; gfx.h declares what the front end calls of it
 * (gfx_thread_sync, gfx_thread_buf_wait). */
#pragma once

#include "gfx_backend.h"

extern const GfxBackend gfx_thread_backend;

/* [graphics.effects] gfxthread and frames_ahead (gfx_fx_set): 1 when key is one of them */
int gfx_thread_set(const char* key, float v);
/* At each of the game's Presents, after it's handed on: the table the calls go to from the next frame, the thread's while
 * gfxthread is on and real is Direct3D 12's, else real itself (everything queued made first) */
const GfxBackend* gfx_thread_switch(const GfxBackend* real);

/* frames_ahead as it's set: how many frames the game may be ahead of the last one presented, 0 no limit */
int gfx_frames_ahead(void);
/* (gfx_dispatch.c) a Present of the back end's made, on whichever thread; how many have been; and until there have been count,
 * at most ms: 0 when it gave up. d3d8_fe.h's fe_hold goes by them */
void gfx_present_made(void);
long gfx_presents_made(void);
int gfx_presents_wait(long count, uint32_t ms);
/* everything sent to the thread made, for a call on a thread that's neither the game's nor the front end's (d3d8_fe.h's gate, which
 * keeps those two out meanwhile) */
void gfx_thread_rest(void);

/* gfx_shared.c's lights the draws add (kind 0 a spell's place, 1 a lamp's with a and b its far2 and radius, 2 the characters'
 * places, n floats): queued with the draws, 1 when it was (the call is made on the thread, in its turn) */
int gfx_thread_light(int kind, const float* p, uint32_t n, float a, float b);
/* ... and the player's light pool (which 0) or the height fog (1) as the last scene the thread made laid it: 1 when answered
 * here (*ret what gfx_player_pool or gfx_height_fog says), 0 when the caller reads gfx_shared.c's own */
int gfx_thread_pool(int which, float m[16], int* ret);

/* gfx_dispatch.c's copy and tex_upload_rect, made there on the chosen back end's own (the table has none for them, their
 * arguments too many for one function, tools\lint): the copy queued (1), else the caller makes it; the ring emptied first */
typedef struct GfxThreadCopy
{
    GfxTex *src, *dst;
    uint32_t sface, slevel, sx, sy, w, h, dface, dlevel, dx, dy;
} GfxThreadCopy;
int gfx_thread_copy(const GfxThreadCopy* c);
void gfx_thread_upload_rect(void);
