/* The Direct3D 8 front end's thread ([graphics.effects] fethread) as the rest of VanaCore.Gfx sees it: native.c, which hands it
 * the game's calls and VanaCore's own, and gfx_thread.c, whose queue it writes. d3d8_fe.h says how and why it works. All of
 * these are no-ops, or make the call at once, while it's off. */
#pragma once

#include "native/thunk.h" /* Shim, Guest */
#include <stdint.h>

extern int g_gfx_fethread; /* [graphics.effects] fethread: taken up at the game's next Present */

/* --- the game's calls (native.c native_dispatch) --- */
/* 1 when the call was made, queued or answered; 0 for the caller to make it, as without the thread */
int d3d8_fe_call(uint32_t index, Shim fn, Guest* g);
/* this is the front end's thread */
int d3d8_fe_here(void);

/* --- VanaCore's own calls into the front end (native.c's vanacore_gfx_*, on the game's thread) --- */
/* One that answers something, or is given memory: everything queued made first, then it's made by the caller */
void d3d8_fe_sync(void);
/* One that answers nothing and takes only numbers: made in turn with the game's calls around it. fn takes the n (8 at most)
 * words as its arguments: ints, uint32_ts, and floats as fbits gives them - 32-bit x86's cdecl passes each as one word */
void d3d8_fe_turn(void* fn, const uint32_t* words, uint32_t n);
/* ... and one given memory that's read once: a copy of it goes with the call. 1 queued, 0 for the caller to make it */
int d3d8_fe_queue(void (*fn)(const uint32_t* a, const void* blob), const uint32_t* a, uint32_t n, const void* blob, uint32_t bytes);
#define IN_TURN(fn, ...)                                                                                                       \
    do                                                                                                                         \
    {                                                                                                                          \
        const uint32_t words_[] = { __VA_ARGS__ };                                                                             \
        d3d8_fe_turn((void*)(fn), words_, sizeof words_ / sizeof words_[0]);                                                   \
    } while (0)
#define IN_TURN0(fn) d3d8_fe_turn((void*)(fn), NULL, 0)

/* --- gfx_thread.c's --- */
/* the thread the game makes its Direct3D 8 calls on: with the front end's thread on, the one it was started from */
unsigned long d3d8_game_thread(void);
/* The game's thread is about to call the back end itself: the front end's thread finished first, so that one thread at a time
 * writes the back end's queue. Nothing when it has finished already (the usual case: a call that waited for it got here) */
void d3d8_fe_finish(void);

/* --- native.c's, for d3d8_fe.h --- */
const char* native_stub_name(uint32_t index); /* a Direct3D 8 method's, "IDirect3DDevice8::SetTexture" */
/* the lock a multithreaded device's calls are made under: whoever writes the front end's queue holds it */
void native_d3d8_lock(void);
void native_d3d8_unlock(void);
