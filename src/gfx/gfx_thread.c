/* The back end on a thread of its own ([graphics.effects] gfxthread, off by default; issue #73).
 *
 * Why: with a crowd the game's thread is what holds the frame back (issue #60): it translates the game's Direct3D 8 calls
 * (d3d8.c) and then makes every draw on the back end (gfx_d3d12.c: its pipeline, bindings, uniforms, the sun's casters, the
 * motion redraws), and the graphics card waits for it. The back end's share, some 6 ms of a 19 ms frame with 100 people in Al
 * Zahbi, can be made on a second thread while the game's goes on with the next draws and the next frame.
 *
 * What: while it's on, gfx_dispatch.c's calls go to gfx_thread_backend, this file's table, in place of Direct3D 12's (gfx_backend.h).
 * Each call that answers nothing (a draw, the targets, a clear, a copy, a scene's end, a Present...) is written into a ring
 * with what it points at copied, and one thread makes them on the real back end in the order they came. A call that answers
 * something waits for the ring to empty and is made on the calling thread as before (a texture or buffer made, a texture
 * read, a snapshot of the scene), except the few made every frame or every draw, which are answered from what the thread
 * says after each Present it makes (Pub: the frame, whether DLSS runs, the floors wanted...), a frame late at most. DLSS's
 * sub-pixel step (gfx_dlss_jitter, asked by most draws) is worked out here, for the frame being recorded, and sent with it.
 *
 * - A draw goes as the 64-byte pieces of its GfxDraw that differ from the last one sent from the same address (most of its
 *   4,176 bytes are the same from one draw to the next), with copies of the memory it points at that the game writes again:
 *   its vertices (data[]), its CPU copies (cpu[]) and indices when no static buffer is behind them. The thread draws it from
 *   a GfxDraw of its own, the same one for the same address, so what the back end compares by address (mask_draw's g_mo_own,
 *   mobatch's g_enc.d) sees the same as before.
 * - A static buffer's memory is read where it is (cpu[] and the indices of the caster and motion passes): before the game
 *   writes into it or frees it (d3d8.c Buffer_Lock, obj_release) gfx_thread_buf_wait waits until the thread is past the
 *   draws that read it (and past that frame's end, for what the back end keeps of a frame). A shader's tokens likewise
 *   (gfx_thread_sync before d3d8.c deletes one).
 * - The ring's bytes are taken back only up to the frame the thread is making, so what the back end keeps of a draw's
 *   memory for the rest of its frame (the sun's casters) stays as it was, as the game's memory did. A record too big for it,
 *   or no room with the thread idle, is made directly, the thread idle.
 * - The game's thread waits at its Present while the thread is more than frames_ahead frames behind (1 by default; 0 no
 *   limit): else, where the graphics card is the limit, it runs ahead of the screen and the input lags (about 80 ms at
 *   250 FPS with 20 frames queued, in the issue's tests).
 * - What the back end reads outside the table goes through here too: gfx_shared.c's lights (queued), the player's light
 *   pool and height fog (as the thread's last scene laid them), the settings core sets and the back end's own vanacore_gfx_*
 *   (gfx_thread_sync first).
 *
 * Only the thread that presents (the game's) writes the ring. A call from any other thread (FFXI's loader making a buffer)
 * goes straight to the back end, as it always has, made while the thread stands (gfx_thread_other.h); one from the thread
 * itself (the back end calling gfx_* in turn) too.
 * With the front end on a thread of its own as well ([graphics.effects] fethread, d3d8_fe.h), that one presents and writes the
 * ring, and "the game's thread" below is it; the game's own writes it only in the calls it waited for that thread to make,
 * so there's one writer at a time still (fe_here). An other thread's call is then kept apart by that thread's gate instead.
 * Direct3D 12 only: Direct3D 11's FSR steps its jitter its own way. vanacore.log says every 10 s how far ahead the game's
 * thread was, how long it waited and what for. */
#include "gfx_thread.h"
#include "d3d8_fethread.h" /* d3d8_fe_here, d3d8_fe_finish: the front end on its own thread too */
#include "gfx_bytes.h"
#include "gfx_shared.h"
#include "vanacore_gfx.h" /* VanaGfxFrame: the frame's stats, published (gfx_thread_frame_stats) */
#include <emmintrin.h>
#include <intrin.h> /* _ReturnAddress: where VanaCore's own calls that waited came from, for the log */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>

/* gfx_d3d12.c's, for this file: what gfx_dlss_jitter works its step out from (0 while it gives none), the step this file
 * worked out for the frame being drawn, and a texture level's size */
int gfx12_jitter_params(uint32_t* phases, uint32_t* w, uint32_t* h);
void gfx12_jitter_set(const float jit[2]);
void gfx12_tex_level_size(const GfxTex* t, uint32_t level, uint32_t* w, uint32_t* h);
int gfx12_snap_stable(int which, const GfxTex* color);
uint32_t gfx12_tex_upload_bytes(const GfxTex* t, uint32_t level, uint32_t pitch);
void gfx12_mirror_size(const GfxTex* color, const GfxScene* s, float scale, uint32_t* w, uint32_t* h);
int gfx12_mirror_stable(const GfxTex* color, const GfxScene* s, float scale);

#define RING (1u << 24)     /* bytes, a power of two */
#define REC_ALIGN 16u
#define SPINS 2000          /* looks before a side with nothing to do sleeps (some tens of microseconds) */
#define DRAW_SLOTS 128      /* the GfxDraw addresses the thread keeps a copy for (a power of two) */
#define CHUNK 64u
#define NCHUNK ((sizeof(GfxDraw) + CHUNK - 1) / CHUNK)
#define MASK_WORDS ((NCHUNK + 31) / 32)
#define STAMPS 8192         /* static buffers read in place, a power of two */
#define READS 8             /* async texture reads kept (the sky's probe) */
#define PRESENT_WAIT_MS 250 /* a Present that never comes (a lost device): the game's thread goes on */

enum
{
    OP_SKIP, OP_DRAW, OP_TARGETS, OP_CLEAR, OP_COPY, OP_BATCH, OP_SCENE_DONE, OP_WORLD_DEPTH, OP_SHOT_WANT, OP_SEEN_BEGIN,
    OP_SEEN_END, OP_FLOORS, OP_RAIN, OP_SNOW, OP_GLOW, OP_GLOW_GRASS, OP_SKY, OP_SKY_WANT, OP_FX_SET, OP_FX_REBUILD, OP_PRESENT,
    OP_LAYER, OP_BACKDROPS, OP_LAYER_BELOW, OP_TEX_DESTROY, OP_BUF_DESTROY, OP_BUF_UPLOAD, OP_JITTER, OP_LIGHT, OP_READ,
    OP_SNAP, OP_MIRROR, OP_TEX_UPLOAD, OP_SIGHT, OP_COUNT
};

/* the reasons the game's thread waited for the ring to empty, for the log */
enum
{
    W_INIT, W_VSYNC, W_ADAPTER, W_VMEM, W_RESIZE, W_BUF_CREATE, W_TEX_CREATE, W_TEX_UPLOAD, W_TEX_RECT, W_TEX_READ, W_SNAPSHOT,
    W_SNAPSHOT2, W_SHOT, W_MIRROR, W_RT_GEOMETRY, W_SNOW_PRINTS, W_SUN_RECORD, W_WORK_PART, W_DLSS_SET, W_FRAMEGEN, W_WAIT_INFO,
    W_TRACE, W_FINISH, W_SYNC_PIPES, W_FAILURES, W_SHUTDOWN, W_BACKDROPS, W_BIG, W_EXTERNAL, W_STAMP, W_COUNT
};
static const char* const WAIT_NAME[W_COUNT] = { "init", "set_vsync", "adapter_name", "video_memory", "resize", "buf_create",
    "tex_create", "tex_upload", "tex_upload_rect", "tex_read", "scene_snapshot", "scene_snapshot2", "scene_shot", "scene_mirror",
    "scene_rt_geometry", "scene_snow_prints", "sun_record", "work_part", "dlss_set", "dlss_framegen", "wait_progress",
    "trace_dump", "finish", "set_sync_pipelines", "failures", "shutdown", "present_backdrops", "a call too big for the ring",
    "VanaCore's own calls", "a static buffer written" };

typedef struct Rec
{
    uint16_t op, a; /* a: the op's own small argument (a draw's slot) */
    uint32_t size;  /* the whole record's bytes, this included (REC_ALIGN) */
} Rec;

typedef struct AGen /* most ops' arguments */
{
    void* p[4];
    float f[4];
    int32_t i[4];
} AGen;

typedef GfxThreadCopy ACopy;

typedef struct AClear
{
    uint32_t nrects, flags, color, stencil, has_vp, vp[6];
    float z;
} AClear; /* then nrects x 4 int32 */

/* a draw's pointers as the thread is to set them in its copy: a copy's place in the record (0 none), else the front end's */
typedef struct ADraw
{
    uint32_t mask[MASK_WORDS];
    uint32_t data_at[GFX_NSTREAMS], cpu_at[GFX_NSTREAMS], idx_at;
    const void* cpu_fe[GFX_NSTREAMS];
    const void* idx_fe;
} ADraw; /* then the changed pieces, then the copies */

typedef struct Pub /* what the thread says after each Present it makes (and the game's thread after each wait) */
{
    uint64_t frame;
    unsigned waiting;
    uint32_t failures, jit_phases, jit_w, jit_h;
    int lost, dlss_st, fg_st, sky_ready, floors, rain, jit_on, pool_ok[2];
    float reach, stretch;
    GfxTex* sky_copy;
    float pool[2][16];
    char dlss_msg[256], fg_msg[256];
    VanaGfxFrame stats; /* (vanacore_gfx_frame_stats': /vana stats asks every frame) */
    int stats_ok;
} Pub;

typedef struct Read /* an async read of a small target (the sky's occlusion probe), kept for the game's thread */
{
    GfxTex* t;
    uint32_t face, level, pitch, bytes;
    uint8_t* buf;
    int ready;
} Read;

static const GfxBackend* g_real; /* the back end the calls are made on */
static int g_want;               /* [graphics.effects] gfxthread */
static int g_ahead = 1;          /* [graphics.effects] frames_ahead */
static int g_on;                 /* the calls go to the thread (the game's thread's view) */
static DWORD g_fe_tid;           /* the game's thread: the ring's one writer */
static __declspec(thread) int t_thread; /* 1 on the back end's thread */

static uint8_t* g_ring;
static HANDLE g_thread, g_wake, g_progress;
static volatile LONG g_pw;        /* written up to here (the game's thread) */
static volatile LONG g_done;      /* made up to here (the thread) */
static volatile LONG g_free;      /* the ring free up to here: the start of the frame the thread is making */
static volatile LONG g_presented; /* Presents made */
static volatile LONG g_sleeping, g_fe_waiting;
static volatile LONG g_res_seen, g_res_bd = -1; /* seen_end's and present_backdrops' last answers */
static volatile LONG g_snap_bad[2]; /* the thread didn't take a snapshot the game's thread answered for: answered again */
static volatile LONG g_mir_bad;    /* ... or the mirror didn't come out as answered */
static volatile LONG g_busy_us, g_present_us; /* the thread's time making calls, and in the back end's Present, for the log */

/* the game's thread's own */
static struct
{
    uint32_t w;        /* the write position */
    uint32_t presents; /* Presents queued */
    uint64_t frame;    /* gfx_frame's answer: the frame being recorded */
    uint32_t rec_size; /* the record being written */
    const GfxDraw* slot_key[DRAW_SLOTS];
    uint32_t slot_used[DRAW_SLOTS], uses;
    uint8_t fresh[DRAW_SLOTS];
    GfxDraw* shadow; /* [DRAW_SLOTS]: what each slot's copy on the thread holds, as the front end's values */
    struct { GfxBuf* b; uint32_t pos, frame; } stamp[STAMPS];
    uint32_t nstamps;
    uint64_t jit_frame;
    uint32_t jit_n;
    int jit_have;
    float jit[2];
    /* for the log */
    uint32_t waits[W_COUNT], frames, ahead_sum, ahead_most;
    uint64_t wait_ns, present_wait_ns, said_at;
    struct { const void* at; uint32_t n; } ext[6]; /* gfx_thread_sync's callers that waited, the most kept */
    struct { GfxTex *color, *cc, *dc; uint32_t w, h; int ok; } snap[2]; /* the scene snapshots' last answers (snap) */
    struct { const GfxTex* color; GfxTex* tex; uint32_t w, h; int ok; } mir; /* ... and the water's mirror's (th_scene_mirror) */
} P;

static GfxDraw* g_copy; /* [DRAW_SLOTS] the thread's */
static Pub g_pub;       /* the game's thread's copy, taken at its Presents and waits */
static Pub g_pub_back;  /* the thread's */
static SRWLOCK g_pub_lock = SRWLOCK_INIT;
static Read g_read[READS];
static SRWLOCK g_read_lock = SRWLOCK_INIT;

static uint64_t now_ns(void)
{
    static LARGE_INTEGER f;
    LARGE_INTEGER c;
    if (!f.QuadPart)
        QueryPerformanceFrequency(&f);
    QueryPerformanceCounter(&c);
    return (uint64_t)((double)c.QuadPart * 1e9 / (double)f.QuadPart);
}

/* the game's thread, while the calls go to the thread (else the call is made as it always was). With the front end on a thread
 * of its own, that one, or the game's once that one has made all it was sent */
static int fe_here(void)
{
    if (!g_on || t_thread)
        return 0;
    if (d3d8_fe_here())
        return 1;
    if (GetCurrentThreadId() != g_fe_tid)
        return 0;
    d3d8_fe_finish();
    return 1;
}

/* ... for a call that only asks what's published (g_pub): the same two threads, with no wait for the front end's. VanaCore's core asks
 * some every frame on the game's thread while that one draws (DLSS's state, what's still starting). Numbers are read as they
 * are; more than one at once under g_pub_lock, as pub_take writes it */
static int fe_asks(void)
{
    return g_on && !t_thread && (GetCurrentThreadId() == g_fe_tid || d3d8_fe_here());
}

/* until *v has reached target (positions and counts run on and wrap: compared by their difference) */
static int reached(const volatile LONG* v, uint32_t target) { return (int32_t)((uint32_t)*v - target) >= 0; }

static void kick(void)
{
    if (g_sleeping)
        SetEvent(g_wake);
}

/* the game's thread waits for *v to reach target, at most ms (0 for as long as it takes); 0 when it gave up */
static int wait_for(const volatile LONG* v, uint32_t target, DWORD ms)
{
    if (reached(v, target))
        return 1;
    const uint64_t t0 = now_ns();
    for (int spin = 0;; ++spin)
    {
        if (reached(v, target))
            break;
        if (spin < SPINS)
        {
            _mm_pause();
            continue;
        }
        InterlockedExchange(&g_fe_waiting, 1);
        InterlockedExchange(&g_pw, (LONG)P.w); /* (published, with a fence, so the thread's check below can't miss it) */
        SetEvent(g_wake);
        if (!reached(v, target))
            WaitForSingleObject(g_progress, 1);
        g_fe_waiting = 0;
        if (ms && now_ns() - t0 > (uint64_t)ms * 1000000u)
        {
            P.wait_ns += now_ns() - t0;
            return 0;
        }
    }
    P.wait_ns += now_ns() - t0;
    return 1;
}

static void pub_make(Pub* p);

/* everything queued made: the game's thread may call the back end itself */
static void drain(int why)
{
    if (g_done == (LONG)P.w)
        return;
    P.waits[why]++;
    wait_for(&g_done, P.w, 0);
}

/* A call that answers: made on the caller's thread once the ring is empty, as without the thread; what the thread publishes
 * is taken again after it, as the call may have changed it */
#define SYNC(why, call)                                                                                                        \
    do                                                                                                                         \
    {                                                                                                                          \
        if (!fe_here())                                                                                                        \
            return g_real->call;                                                                                               \
        drain(why);                                                                                                            \
    } while (0)

/* --- the ring ---------------------------------------------------------------------------------------------------------- */

/* room for need bytes past the write position: 0 when there's none even with the thread idle (the call is then made here) */
static int room(uint32_t need)
{
    if ((uint32_t)(P.w + need - (uint32_t)g_free) <= RING)
        return 1;
    drain(W_BIG); /* (a Present among what's queued frees its frame's bytes) */
    return (uint32_t)(P.w + need - (uint32_t)g_free) <= RING;
}

/* a record of op with bytes of arguments begun: where they go, NULL when it's to be made directly (too big, or no room) */
static uint8_t* rec_begin(uint32_t op, uint32_t a, uint32_t bytes)
{
    const uint32_t size = (uint32_t)((sizeof(Rec) + bytes + REC_ALIGN - 1) & ~(REC_ALIGN - 1));
    if (size > RING / 4)
        return NULL;
    const uint32_t at = P.w & (RING - 1), tail = RING - at;
    if (!room(size <= tail ? size : tail + size))
        return NULL;
    if (size > tail)
    {
        Rec* skip = (Rec*)(g_ring + at);
        skip->op = OP_SKIP, skip->a = 0, skip->size = tail;
        P.w += tail;
    }
    Rec* r = (Rec*)(g_ring + (P.w & (RING - 1)));
    r->op = (uint16_t)op, r->a = (uint16_t)a, r->size = size;
    P.rec_size = size;
    return (uint8_t*)(r + 1);
}

static void rec_end(void)
{
    P.w += P.rec_size;
    g_pw = (LONG)P.w; /* (a volatile store: the record's bytes are seen before it) */
    kick();
}

/* a record of plain arguments: 1 queued, 0 to be made directly (the ring empty first) */
static int rec_put(uint32_t op, const void* args, uint32_t bytes)
{
    uint8_t* p = rec_begin(op, 0, bytes);
    if (!p)
        return 0;
    if (bytes)
        memcpy(p, args, bytes);
    rec_end();
    return 1;
}

/* ... the ring emptied when it couldn't be queued: then the caller makes it */
static int queued(uint32_t op, const void* args, uint32_t bytes)
{
    if (rec_put(op, args, bytes))
        return 1;
    drain(W_BIG);
    return 0;
}

#include "gfx_thread_other.h" /* other_stand, other_drain, other_turn_on; gfx_thread_other_in, gfx_thread_other_out */

/* --- static buffers read in place --------------------------------------------------------------------------------------- */

static uint32_t stamp_slot(const GfxBuf* b) { return (uint32_t)(((uintptr_t)b >> 4) * 2654435761u) & (STAMPS - 1); }

/* b read where it lies by the record ending at pos */
static void stamp(GfxBuf* b, uint32_t pos)
{
    if (!b)
        return;
    if (P.nstamps >= STAMPS * 3 / 4) /* full: every stamp past once the ring is empty */
    {
        drain(W_STAMP);
        memset(P.stamp, 0, sizeof P.stamp);
        P.nstamps = 0;
    }
    uint32_t i = stamp_slot(b);
    while (P.stamp[i].b && P.stamp[i].b != b)
        i = (i + 1) & (STAMPS - 1);
    if (!P.stamp[i].b)
        P.stamp[i].b = b, P.nstamps++;
    P.stamp[i].pos = pos, P.stamp[i].frame = P.presents;
}

/* gfx.h: before a static buffer's memory is written or freed */
void gfx_thread_buf_wait(const GfxBuf* b)
{
    if (b && !fe_here())
        other_drain();
    if (!b || !fe_here())
        return;
    uint32_t i = stamp_slot(b);
    while (P.stamp[i].b && P.stamp[i].b != b)
        i = (i + 1) & (STAMPS - 1);
    if (!P.stamp[i].b)
        return;
    /* read in an earlier frame: that frame's end made (the back end may keep it till then); in this one, the draw made */
    const int done = P.stamp[i].frame != P.presents ? reached(&g_presented, P.stamp[i].frame + 1) : reached(&g_done, P.stamp[i].pos);
    if (done)
        return;
    P.waits[W_STAMP]++;
    if (P.stamp[i].frame != P.presents)
        wait_for(&g_presented, P.stamp[i].frame + 1, PRESENT_WAIT_MS);
    else
        wait_for(&g_done, P.stamp[i].pos, 0);
}

static void ext_note(const void* at)
{
    int least = 0;
    for (int i = 0; i < 6; ++i)
    {
        if (P.ext[i].at == at || !P.ext[i].at)
        {
            P.ext[i].at = at, P.ext[i].n++;
            return;
        }
        if (P.ext[i].n < P.ext[least].n)
            least = i;
    }
    P.ext[least].at = at, P.ext[least].n = 1;
}

/* gfx.h: everything queued made (a shader's tokens about to be freed; VanaCore setting what the back end reads) */
__declspec(noinline) void gfx_thread_sync(void)
{
    if (!g_on && GetCurrentThreadId() == d3d8_game_thread())
        d3d8_fe_finish(); /* (no thread of the back end's, but the front end's may be calling it: [graphics.effects] fethread alone) */
    if (!fe_here())
    {
        other_drain();
        return;
    }
    if (g_done != (LONG)P.w)
        ext_note(_ReturnAddress());
    drain(W_EXTERNAL);
}

/* d3d8_fe.h's: everything published made, for a call the game makes on a third thread. Nobody writes the ring meanwhile (that
 * thread is in the front end's gate), and the producer's own counts aren't touched here */
void gfx_thread_rest(void)
{
    if (!g_on || t_thread)
        return;
    kick();
    // cppcheck-suppress knownConditionTrueFalse ; the thread moves g_done on meanwhile
    for (int spin = 0; !reached(&g_done, (uint32_t)g_pw); ++spin)
        if (spin < SPINS)
            _mm_pause();
        else
            Sleep(0);
}

/* --- draws ---------------------------------------------------------------------------------------------------------------- */

/* the thread's copy for the draw at d: the same for the same address while it's in use; *fresh when it's new (sent whole) */
static uint32_t slot_of(const GfxDraw* d, int* fresh)
{
    const uint32_t h = (uint32_t)(((uintptr_t)d >> 3) * 2654435761u) >> 25; /* (7 bits: DRAW_SLOTS) */
    uint32_t victim = h;
    P.uses++;
    for (uint32_t k = 0; k < 8; ++k)
    {
        const uint32_t s = (h + k) & (DRAW_SLOTS - 1);
        if (P.slot_key[s] == d)
        {
            P.slot_used[s] = P.uses, *fresh = P.fresh[s];
            P.fresh[s] = 0;
            return s;
        }
        if (P.slot_used[s] < P.slot_used[victim])
            victim = s;
    }
    P.slot_key[victim] = d, P.slot_used[victim] = P.uses, P.fresh[victim] = 0;
    *fresh = 1;
    return victim;
}

static uint32_t index_count(uint32_t prim, uint32_t count)
{
    switch (prim)
    {
    case GFX_POINTLIST: return count;
    case GFX_LINELIST: return count * 2;
    case GFX_LINESTRIP: return count + 1;
    case GFX_TRIANGLELIST: return count * 3;
    default: return count + 2; /* (a strip, a fan) */
    }
}

static uint32_t a4(uint32_t n) { return (n + 3u) & ~3u; }

/* the bytes of the copies a draw brings, and where each goes past at (ADraw's offsets, from the record's arguments) */
static uint32_t draw_copies(const GfxDraw* d, ADraw* a, uint32_t at)
{
    for (int s = 0; s < GFX_NSTREAMS; ++s)
    {
        a->data_at[s] = 0, a->cpu_at[s] = 0, a->cpu_fe[s] = NULL;
        if (d->data[s])
            a->data_at[s] = at, at += a4(d->size[s]);
        if (!d->cpu[s])
            continue;
        if (d->cpu[s] == d->data[s] && d->cpu_size[s] <= d->size[s])
            a->cpu_at[s] = a->data_at[s];
        else if (d->buf[s])
            a->cpu_fe[s] = d->cpu[s]; /* a static buffer's memory: read where it is */
        else
            a->cpu_at[s] = at, at += a4(d->cpu_size[s]);
    }
    a->idx_at = 0, a->idx_fe = NULL;
    if (d->indices && d->ibuf)
        a->idx_fe = d->indices;
    else if (d->indices)
        a->idx_at = at, at += a4(index_count(d->prim, d->count) * d->index_size);
    return at;
}

static void draw_direct(const GfxDraw* d, uint32_t slot)
{
    drain(W_BIG);
    P.fresh[slot] = 1; /* (the thread's copy wasn't brought up to it) */
    g_real->draw(d);
}

static void th_draw(const GfxDraw* d)
{
    if (!fe_here())
    {
        other_drain(); /* (an other thread's: the game's quads it sends on, gfx_dispatch.c, go after the draws queued before them) */
        g_real->draw(d);
        return;
    }
    int fresh;
    const uint32_t slot = slot_of(d, &fresh);
    if (d->ninst && d->inst)
    {
        draw_direct(d, slot); /* (the back end's own batch makes these, never the front end) */
        return;
    }
    ADraw a;
    memset(a.mask, 0, sizeof a.mask);
    const uint8_t *now = (const uint8_t*)d, *was = (const uint8_t*)&P.shadow[slot];
    uint32_t pieces = 0;
    for (uint32_t c = 0; c < NCHUNK; ++c)
    {
        const uint32_t off = c * CHUNK, n = off + CHUNK <= sizeof(GfxDraw) ? CHUNK : (uint32_t)sizeof(GfxDraw) - off;
        if (fresh || !gfx_bytes_same(now + off, was + off, n))
            a.mask[c >> 5] |= 1u << (c & 31), pieces += n;
    }
    const uint32_t head = (uint32_t)sizeof a + pieces, bytes = draw_copies(d, &a, head);
    uint8_t* p = rec_begin(OP_DRAW, slot, bytes);
    if (!p)
    {
        draw_direct(d, slot);
        return;
    }
    uint8_t* q = p + sizeof a;
    for (uint32_t c = 0; c < NCHUNK; ++c)
        if (a.mask[c >> 5] & (1u << (c & 31)))
        {
            const uint32_t off = c * CHUNK, n = off + CHUNK <= sizeof(GfxDraw) ? CHUNK : (uint32_t)sizeof(GfxDraw) - off;
            memcpy(q, now + off, n), memcpy((uint8_t*)&P.shadow[slot] + off, now + off, n);
            q += n;
        }
    memcpy(p, &a, sizeof a);
    for (int s = 0; s < GFX_NSTREAMS; ++s)
    {
        if (a.data_at[s])
            memcpy(p + a.data_at[s], d->data[s], d->size[s]);
        if (a.cpu_at[s] && a.cpu_at[s] != a.data_at[s])
            memcpy(p + a.cpu_at[s], d->cpu[s], d->cpu_size[s]);
    }
    if (a.idx_at)
        memcpy(p + a.idx_at, d->indices, index_count(d->prim, d->count) * d->index_size);
    const uint32_t end = P.w + P.rec_size;
    for (int s = 0; s < GFX_NSTREAMS; ++s)
        if (a.cpu_fe[s])
            stamp(d->buf[s], end);
    if (a.idx_fe)
        stamp(d->ibuf, end);
    rec_end();
}

/* the thread: the draw's copy brought up to it and drawn */
static void run_draw(const Rec* r)
{
    const uint8_t* p = (const uint8_t*)(r + 1);
    ADraw a;
    memcpy(&a, p, sizeof a);
    GfxDraw* d = &g_copy[r->a];
    const uint8_t* q = p + sizeof a;
    for (uint32_t c = 0; c < NCHUNK; ++c)
        if (a.mask[c >> 5] & (1u << (c & 31)))
        {
            const uint32_t off = c * CHUNK, n = off + CHUNK <= sizeof(GfxDraw) ? CHUNK : (uint32_t)sizeof(GfxDraw) - off;
            memcpy((uint8_t*)d + off, q, n);
            q += n;
        }
    for (int s = 0; s < GFX_NSTREAMS; ++s)
    {
        d->data[s] = a.data_at[s] ? p + a.data_at[s] : NULL;
        d->cpu[s] = a.cpu_at[s] ? p + a.cpu_at[s] : a.cpu_fe[s];
    }
    d->indices = a.idx_at ? p + a.idx_at : a.idx_fe;
    g_real->draw(d);
}

/* --- what's published --------------------------------------------------------------------------------------------------- */

static void pub_make(Pub* p)
{
    p->frame = g_real->frame();
    p->waiting = g_real->waiting();
    p->lost = g_real->lost();
    p->failures = g_real->failures();
    p->dlss_st = g_real->dlss_state(p->dlss_msg, sizeof p->dlss_msg);
    p->fg_st = g_real->dlss_framegen_state(p->fg_msg, sizeof p->fg_msg);
    p->reach = g_real->seek_reach(&p->stretch);
    p->sky_ready = g_real->sky(NULL);
    p->sky_copy = g_real->sky_copy(0);
    p->floors = g_real->scene_floors_wanted();
    p->rain = g_real->scene_rain_mask_wanted();
    p->jit_on = gfx12_jitter_params(&p->jit_phases, &p->jit_w, &p->jit_h);
    p->pool_ok[0] = gfx_player_pool(p->pool[0]); /* (gfx_shared.c's own, read here: not the game's thread) */
    p->pool_ok[1] = gfx_height_fog(p->pool[1]);
    p->stats_ok = vanacore_gfx_frame_stats(&p->stats);
}

/* the game's thread, the back end idle: what's published made here, for both */
static void pub_here(void)
{
    memset(P.snap, 0, sizeof P.snap); /* (the targets and their copies may be made again: snap asks again) */
    memset(&P.mir, 0, sizeof P.mir);
    t_thread = 1; /* (gfx_shared.c's own pool and fog read, not the published ones) */
    pub_make(&g_pub);
    t_thread = 0;
    AcquireSRWLockExclusive(&g_pub_lock);
    g_pub_back = g_pub;
    ReleaseSRWLockExclusive(&g_pub_lock);
}

static void pub_take(void)
{
    AcquireSRWLockExclusive(&g_pub_lock); /* (g_pub may be asked for on the game's thread meanwhile: fe_asks) */
    g_pub = g_pub_back;
    ReleaseSRWLockExclusive(&g_pub_lock);
}

/* --- the thread ---------------------------------------------------------------------------------------------------------- */

static void run_present(const Rec* r)
{
    const AGen* a = (const AGen*)(r + 1);
    const uint64_t t0 = now_ns();
    g_real->present((GfxTex*)a->p[0]);
    gfx_present_made();
    InterlockedExchangeAdd(&g_present_us, (LONG)((now_ns() - t0) / 1000u));
    Pub p;
    pub_make(&p);
    AcquireSRWLockExclusive(&g_pub_lock);
    const int pool_ok[2] = { g_pub_back.pool_ok[0], g_pub_back.pool_ok[1] };
    float pool[2][16];
    memcpy(pool, g_pub_back.pool, sizeof pool);
    g_pub_back = p;
    /* (the pool and fog as the frame's scene laid them, not as its Present left them: none till the next scene) */
    g_pub_back.pool_ok[0] = pool_ok[0], g_pub_back.pool_ok[1] = pool_ok[1];
    memcpy(g_pub_back.pool, pool, sizeof pool);
    ReleaseSRWLockExclusive(&g_pub_lock);
}

static void run_scene_done(const Rec* r)
{
    const GfxTex* const* color = (const GfxTex* const*)(r + 1);
    gfx_player_pool_forget();
    g_real->scene_done((GfxTex*)*color, (const GfxScene*)((const uint8_t*)(r + 1) + 16));
    float pool[2][16];
    const int ok0 = gfx_player_pool(pool[0]), ok1 = gfx_height_fog(pool[1]);
    AcquireSRWLockExclusive(&g_pub_lock);
    g_pub_back.pool_ok[0] = ok0, g_pub_back.pool_ok[1] = ok1;
    memcpy(g_pub_back.pool, pool, sizeof pool);
    ReleaseSRWLockExclusive(&g_pub_lock);
}

#include "gfx_thread_kept.h" /* run_read, run_snap, run_mirror; snap, th_scene_mirror, th_tex_read_async */

static void run_light(const Rec* r)
{
    const AGen* a = (const AGen*)(r + 1);
    const float* p = (const float*)(a + 1);
    if (r->a == 0)
        gfx_spell_light_add(p);
    else if (r->a == 1)
        gfx_lamp_light_add(p, a->f[0], a->f[1]);
    else
        gfx_lamp_chars_set(p, (unsigned)a->i[0] / 4u);
}

static void run_clear(const Rec* r)
{
    const AClear* a = (const AClear*)(r + 1);
    g_real->clear(a->nrects, a->nrects ? (const int32_t*)(a + 1) : NULL, a->flags, a->color, a->z, a->stencil,
        a->has_vp ? a->vp : NULL);
}

#include "gfx_thread_glow.h" /* th_glow, th_glow_over_grass, run_glow */

static void run_rest(const Rec* r)
{
    const AGen* a = (const AGen*)(r + 1);
    const ACopy* c = (const ACopy*)(r + 1);
    const float* extra = (const float*)(a + 1);
    switch (r->op)
    {
    case OP_COPY:
        g_real->copy(c->src, c->sface, c->slevel, c->sx, c->sy, c->w, c->h, c->dst, c->dface, c->dlevel, c->dx, c->dy);
        break;
    case OP_WORLD_DEPTH: g_real->scene_world_depth((GfxTex*)a->p[0]); break;
    case OP_SHOT_WANT: g_real->scene_shot_want(a->i[0]); break;
    case OP_SEEN_BEGIN: g_real->seen_begin(); break;
    case OP_SEEN_END: g_res_seen = (LONG)g_real->seen_end(); break;
    case OP_FLOORS: g_real->scene_floors((GfxTex*)a->p[0], (GfxTex*)a->p[1], a->i[0]); break;
    case OP_RAIN: g_real->scene_rain_mask((GfxTex*)a->p[0], a->f[0], a->f[1], a->f[2]); break;
    case OP_SNOW:
        g_real->scene_snow(a->f[0], a->f[1], (GfxTex*)a->p[0], (GfxTex*)a->p[1], (GfxTex*)a->p[2], a->i[0] ? extra : NULL, a->i[1] ? extra + GFX_SNOW_AT : NULL);
        break;
    case OP_GLOW: run_glow(a); break;
    case OP_GLOW_GRASS: g_real->glow_over_grass((GfxTex*)a->p[0], (GfxTex*)a->p[1], a->i[0] ? a->f : NULL); break;
    case OP_SKY: g_real->sky((const GfxSky*)(r + 1)); break;
    case OP_SKY_WANT: g_real->sky_copy(1); break;
    case OP_FX_SET: g_real->fx_set((const char*)(a + 1), a->f[0]); break;
    case OP_FX_REBUILD: g_real->fx_rebuild(); break;
    case OP_LAYER: g_real->present_layer((GfxTex*)a->p[0]); break;
    case OP_BACKDROPS: g_res_bd = g_real->present_backdrops(a->i[0] ? extra : NULL, a->i[1]); break;
    case OP_LAYER_BELOW: g_real->present_layer_below((GfxTex*)a->p[0]); break;
    case OP_TEX_DESTROY: g_real->tex_destroy((GfxTex*)a->p[0]); break;
    case OP_BUF_DESTROY: g_real->buf_destroy((GfxBuf*)a->p[0]); break;
    case OP_BUF_UPLOAD: g_real->buf_upload((GfxBuf*)a->p[0], extra, (uint32_t)a->i[0]); break;
    case OP_TEX_UPLOAD: g_real->tex_upload((GfxTex*)a->p[0], (uint32_t)a->i[0], (uint32_t)a->i[1], extra, (uint32_t)a->i[2]); break;
    case OP_JITTER: gfx12_jitter_set(a->f); break;
    case OP_LIGHT: run_light(r); break;
    case OP_READ: run_read(r); break;
    case OP_SIGHT: g_real->sight((GfxTex*)a->p[0], (uint32_t)a->i[0], (uint32_t)a->i[1], (uint32_t)a->i[2]); break;
    case OP_SNAP: run_snap(r); break;
    case OP_MIRROR: run_mirror(r); break;
    default: break;
    }
}

static void run(const Rec* r)
{
    switch (r->op)
    {
    case OP_DRAW: run_draw(r); break;
    case OP_TARGETS:
    {
        const AGen* a = (const AGen*)(r + 1);
        g_real->set_targets((GfxTex*)a->p[0], (uint32_t)a->i[0], (uint32_t)a->i[1], (GfxTex*)a->p[1]);
        break;
    }
    case OP_CLEAR: run_clear(r); break;
    case OP_BATCH: g_real->batch(((const AGen*)(r + 1))->i[0]); break;
    case OP_SCENE_DONE: run_scene_done(r); break;
    case OP_PRESENT: run_present(r); break;
    case OP_SKIP: break;
    default: run_rest(r); break;
    }
}

static DWORD WINAPI thread_main(void* arg)
{
    (void)arg;
    t_thread = 1;
    uint32_t r = (uint32_t)g_done, since = 0;
    uint64_t busy_at = 0;
    for (;;)
    {
        if (g_other_want)
            other_stand(r);
        const uint32_t w = (uint32_t)g_pw;
        if (r == w)
        {
            if (busy_at)
                InterlockedExchangeAdd(&g_busy_us, (LONG)((now_ns() - busy_at) / 1000u)), busy_at = 0;
            g_done = (LONG)r;
            if (g_fe_waiting)
                SetEvent(g_progress);
            int spin = 0;
            while (spin++ < SPINS && (uint32_t)g_pw == r && !g_other_want)
                _mm_pause();
            if ((uint32_t)g_pw != r || g_other_want)
                continue;
            InterlockedExchange(&g_sleeping, 1);
            if ((uint32_t)g_pw == r && !g_other_want)
                WaitForSingleObject(g_wake, INFINITE);
            g_sleeping = 0;
            continue;
        }
        const Rec* rec = (const Rec*)(g_ring + (r & (RING - 1)));
        if (!busy_at)
            busy_at = now_ns();
        run(rec);
        r += rec->size;
        if (rec->op == OP_PRESENT)
        {
            g_free = (LONG)r, g_done = (LONG)r;
            InterlockedIncrement(&g_presented);
            SetEvent(g_progress);
            since = 0;
        }
        else if (++since >= 32 || g_fe_waiting)
        {
            since = 0;
            g_done = (LONG)r;
            if (g_fe_waiting)
                SetEvent(g_progress);
        }
    }
}

/* --- on and off ------------------------------------------------------------------------------------------------------------ */

static int start(void)
{
    if (g_thread)
        return 1;
    g_ring = (uint8_t*)VirtualAlloc(NULL, RING, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    g_copy = (GfxDraw*)calloc(DRAW_SLOTS, sizeof(GfxDraw));
    P.shadow = (GfxDraw*)calloc(DRAW_SLOTS, sizeof(GfxDraw));
    g_wake = CreateEventW(NULL, FALSE, FALSE, NULL);
    g_progress = CreateEventW(NULL, FALSE, FALSE, NULL);
    if (g_ring && g_copy && P.shadow && g_wake && g_progress && other_start())
        g_thread = CreateThread(NULL, 2 * 1024 * 1024, thread_main, NULL, STACK_SIZE_PARAM_IS_A_RESERVATION, NULL);
    if (g_thread)
        return 1;
    if (g_ring)
        VirtualFree(g_ring, 0, MEM_RELEASE);
    free(g_copy), free(P.shadow);
    if (g_wake)
        CloseHandle(g_wake);
    if (g_progress)
        CloseHandle(g_progress);
    g_ring = NULL, g_copy = NULL, P.shadow = NULL, g_wake = g_progress = NULL;
    return 0;
}

/* gfx_d3d12.c's (list, submit): with the thread on, the back end is used on it, or on the game's thread with the ring empty (a call
 * that waited for it); another use, which may record or send between the thread's, logged with where it came from: the first 8
 * places, once each. Diagnostic: the log only, a few compares a call */
void gfx_thread_owner_check(void)
{
    if (!g_on || t_thread || ((uint32_t)g_done == (uint32_t)g_pw && (GetCurrentThreadId() == g_fe_tid || d3d8_fe_here())) ||
        GetCurrentThreadId() == g_other_tid) /* (an other thread's call with the thread standing: gfx_thread_other.h) */
        return;
    void* at[6] = { 0 };
    const USHORT n = RtlCaptureStackBackTrace(1, 6, at, NULL);
    static void* said[8];
    static volatile LONG nsaid;
    for (LONG i = 0; i < nsaid && i < 8; ++i)
        if (said[i] == at[1])
            return;
    const LONG k = InterlockedIncrement(&nsaid) - 1;
    if (k >= 8)
        return;
    said[k] = at[1];
    HMODULE m = NULL;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCWSTR)at[0], &m);
    char where[160];
    int w = 0;
    where[0] = 0;
    for (USHORT i = 0; i < n && w < (int)sizeof where - 16; ++i)
        w += snprintf(where + w, sizeof where - w, " +0x%X", (unsigned)((uintptr_t)at[i] - (uintptr_t)m));
    rt_log("[recomp] gfx: gfxthread: the back end used on %s thread while the thread had calls to make (VanaCore.Core.dll%s)\n",
        GetCurrentThreadId() == g_fe_tid ? "the game's" : "another", where);
}

static void say(void)
{
    const uint64_t t = now_ns();
    if (!P.said_at)
        P.said_at = t;
    if (t - P.said_at < 10000000000ull || !P.frames)
        return;
    char why[600];
    int n = 0;
    why[0] = 0;
    for (int i = 0; i < W_COUNT && n < (int)sizeof why - 64; ++i)
        if (P.waits[i])
            n += snprintf(why + n, sizeof why - n, "%s%s %u", n ? ", " : "", WAIT_NAME[i], P.waits[i]);
    for (int i = 0; i < 6 && P.ext[i].at && n < (int)sizeof why - 64; ++i) /* (VanaCore.Core.map names them) */
    {
        HMODULE m = NULL;
        GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCWSTR)P.ext[i].at, &m);
        n += snprintf(why + n, sizeof why - n, "%sVanaCore.Core.dll+0x%X %u", i ? ", " : "; own calls from ",
            (unsigned)((const uint8_t*)P.ext[i].at - (const uint8_t*)m), P.ext[i].n);
    }
    const LONG busy = InterlockedExchange(&g_busy_us, 0), in_present = InterlockedExchange(&g_present_us, 0);
    rt_log("[recomp] gfx: gfxthread: %u frames, the thread busy %.2f ms a frame (%.2f of it in Present), the game's thread %.2f "
           "frames ahead on average (%u at most), waiting %.2f ms a frame at its Present and %.2f ms for the ring to empty (%s)\n",
        P.frames, busy / 1e3 / P.frames, in_present / 1e3 / P.frames, (double)P.ahead_sum / P.frames, P.ahead_most,
        P.present_wait_ns / 1e6 / P.frames,
        (P.wait_ns > P.present_wait_ns ? P.wait_ns - P.present_wait_ns : 0) / 1e6 / P.frames, n ? why : "never");
    memset(P.waits, 0, sizeof P.waits), memset(P.ext, 0, sizeof P.ext);
    P.frames = P.ahead_sum = P.ahead_most = 0, P.wait_ns = P.present_wait_ns = 0, P.said_at = t;
}

int gfx_thread_set(const char* key, float v)
{
    if (!strcmp(key, "gfxthread"))
        g_want = v == v && v != 0.0f;
    else if (!strcmp(key, "frames_ahead"))
        g_ahead = v == v ? (int)(v < 0.0f ? 0.0f : v > 8.0f ? 8.0f : v) : 1;
    else
        return 0;
    return 1;
}

int gfx_frames_ahead(void) { return g_ahead; }

const GfxBackend* gfx_thread_switch(const GfxBackend* real)
{
    if (g_on && (!g_want || real != g_real))
    {
        drain(W_SHUTDOWN);
        g_on = 0;
        rt_log("[recomp] gfx: gfxthread: off, the back end's calls made on the game's thread again\n");
        return real;
    }
    if (!g_on && g_want && real == &gfx12_backend)
    {
        static int failed;
        if (failed || !start())
        {
            if (!failed++)
                rt_log("[recomp] gfx: gfxthread: its thread couldn't be made: the game's does the work, as without it\n");
            return real;
        }
        g_real = real, g_fe_tid = d3d8_game_thread();
        memset(P.fresh, 1, sizeof P.fresh);
        P.frame = real->frame(), P.jit_frame = 0;
        pub_here();
        other_turn_on();
        rt_log("[recomp] gfx: gfxthread: the back end's calls are made on a thread of their own ([graphics.effects] gfxthread, "
               "frames_ahead=%d)\n", g_ahead);
    }
    if (g_on)
        say();
    return g_on ? &gfx_thread_backend : real;
}

/* --- the table -------------------------------------------------------------------------------------------------------------- */

static int th_init(void* window, int vsync)
{
    SYNC(W_INIT, init(window, vsync));
    const int ok = g_real->init(window, vsync);
    pub_here();
    return ok;
}
static void th_set_vsync(int on)
{
    if (!fe_here())
    {
        g_real->set_vsync(on);
        return;
    }
    drain(W_VSYNC);
    g_real->set_vsync(on);
}
static const char* th_adapter_name(void)
{
    SYNC(W_ADAPTER, adapter_name());
    return g_real->adapter_name();
}
static int th_video_memory(unsigned long long* used, unsigned long long* budget)
{
    SYNC(W_VMEM, video_memory(used, budget));
    return g_real->video_memory(used, budget);
}
static void th_resize(uint32_t w, uint32_t h)
{
    if (fe_here())
        drain(W_RESIZE);
    g_real->resize(w, h);
    if (fe_here())
        pub_here();
}
static GfxBuf* th_buf_create(uint32_t size)
{
    SYNC(W_BUF_CREATE, buf_create(size));
    return g_real->buf_create(size);
}
static void th_buf_destroy(GfxBuf* b)
{
    AGen a = { { b } };
    if (!fe_here())
        other_drain();
    if (!fe_here() || !queued(OP_BUF_DESTROY, &a, sizeof a))
        g_real->buf_destroy(b);
}
static void th_buf_upload(GfxBuf* b, const void* data, uint32_t size)
{
    uint8_t* p = fe_here() ? rec_begin(OP_BUF_UPLOAD, 0, (uint32_t)sizeof(AGen) + size) : NULL;
    if (!p)
    {
        if (fe_here())
            drain(W_BIG);
        g_real->buf_upload(b, data, size);
        return;
    }
    AGen a = { { b } };
    a.i[0] = (int32_t)size;
    memcpy(p, &a, sizeof a);
    if (size)
        memcpy(p + sizeof a, data, size);
    rec_end();
}
static GfxTex* th_tex_create(int type, uint32_t d3dfmt, uint32_t w, uint32_t h, uint32_t levels, int use)
{
    SYNC(W_TEX_CREATE, tex_create(type, d3dfmt, w, h, levels, use));
    return g_real->tex_create(type, d3dfmt, w, h, levels, use);
}
static void th_tex_destroy(GfxTex* t)
{
    if (!fe_here())
    {
        other_drain(); /* (an other thread's: the draws queued before its call read it) */
        g_real->tex_destroy(t);
        return;
    }
    for (int i = 0; i < 2; ++i)
        if (P.snap[i].color == t || P.snap[i].cc == t || P.snap[i].dc == t)
            P.snap[i].ok = 0; /* (another texture may be made where it was) */
    if (P.mir.color == t || P.mir.tex == t)
        P.mir.ok = 0;
    AcquireSRWLockExclusive(&g_read_lock);
    for (int i = 0; i < READS; ++i)
        if (g_read[i].t == t)
            free(g_read[i].buf), memset(&g_read[i], 0, sizeof g_read[i]);
    ReleaseSRWLockExclusive(&g_read_lock);
    AGen a = { { t } };
    if (!queued(OP_TEX_DESTROY, &a, sizeof a))
        g_real->tex_destroy(t);
}
/* a whole level's pixels: copied with the call (a texture the game writes every frame, Lower Jeuno's), else made here with the
 * thread idle (a big one, as a zone loads) */
static void th_tex_upload(GfxTex* t, uint32_t face, uint32_t level, const void* src, uint32_t pitch)
{
    const uint32_t bytes = fe_here() && src ? gfx12_tex_upload_bytes(t, level, pitch) : 0;
    uint8_t* p = bytes && bytes <= RING / 8 ? rec_begin(OP_TEX_UPLOAD, 0, (uint32_t)sizeof(AGen) + bytes) : NULL;
    if (!p)
    {
        if (fe_here())
            drain(W_TEX_UPLOAD);
        g_real->tex_upload(t, face, level, src, pitch);
        return;
    }
    AGen a = { { t } };
    a.i[0] = (int32_t)face, a.i[1] = (int32_t)level, a.i[2] = (int32_t)pitch;
    memcpy(p, &a, sizeof a);
    memcpy(p + sizeof a, src, bytes);
    rec_end();
}
void gfx_thread_upload_rect(void)
{
    if (fe_here())
        drain(W_TEX_RECT);
}
static void th_tex_read(GfxTex* t, uint32_t face, uint32_t level, void* dst, uint32_t pitch)
{
    if (fe_here())
        drain(W_TEX_READ);
    g_real->tex_read(t, face, level, dst, pitch);
}

int gfx_thread_copy(const GfxThreadCopy* c) { return fe_here() && queued(OP_COPY, c, sizeof *c); }
static void th_set_targets(GfxTex* color, uint32_t face, uint32_t level, GfxTex* depth)
{
    AGen a = { { color, depth } };
    a.i[0] = (int32_t)face, a.i[1] = (int32_t)level;
    if (!fe_here() || !queued(OP_TARGETS, &a, sizeof a))
        g_real->set_targets(color, face, level, depth);
}
static void th_clear(uint32_t nrects, const int32_t* rects, uint32_t flags, uint32_t color, float z, uint32_t stencil,
    const uint32_t vp[6])
{
    const uint32_t n = rects ? nrects : 0;
    uint8_t* p = fe_here() ? rec_begin(OP_CLEAR, 0, (uint32_t)sizeof(AClear) + n * 16u) : NULL;
    if (!p)
    {
        if (fe_here())
            drain(W_BIG);
        g_real->clear(nrects, rects, flags, color, z, stencil, vp);
        return;
    }
    AClear a = { n, flags, color, stencil, vp != NULL, { 0 }, z };
    if (vp)
        memcpy(a.vp, vp, sizeof a.vp);
    memcpy(p, &a, sizeof a);
    if (n)
        memcpy(p + sizeof a, rects, n * 16u);
    rec_end();
}
static void th_batch(int open)
{
    AGen a = { { 0 } };
    a.i[0] = open;
    if (!fe_here() || !queued(OP_BATCH, &a, sizeof a))
        g_real->batch(open);
}
static void th_scene_done(GfxTex* color, const GfxScene* s)
{
    uint8_t* p = fe_here() ? rec_begin(OP_SCENE_DONE, 0, 16u + (uint32_t)sizeof(GfxScene)) : NULL;
    if (!p)
    {
        if (fe_here())
            drain(W_BIG), gfx_player_pool_forget();
        g_real->scene_done(color, s);
        return;
    }
    memcpy(p, &color, sizeof color);
    memcpy(p + 16, s, sizeof *s);
    rec_end();
}
static void th_scene_world_depth(GfxTex* depth)
{
    AGen a = { { depth } };
    if (!fe_here() || !queued(OP_WORLD_DEPTH, &a, sizeof a))
        g_real->scene_world_depth(depth);
}
static void th_scene_shot_want(int on)
{
    AGen a = { { 0 } };
    a.i[0] = on;
    if (!fe_here() || !queued(OP_SHOT_WANT, &a, sizeof a))
        g_real->scene_shot_want(on);
}
static int th_scene_shot(uint32_t* w, uint32_t* h, uint32_t* d3dfmt, void* pixels, uint32_t pitch)
{
    SYNC(W_SHOT, scene_shot(w, h, d3dfmt, pixels, pitch));
    return g_real->scene_shot(w, h, d3dfmt, pixels, pitch);
}
static void th_seen_begin(void)
{
    if (!fe_here() || !queued(OP_SEEN_BEGIN, NULL, 0))
        g_real->seen_begin();
}
/* (the answer is already some frames old, read back from the GPU: here the thread's last) */
static uint32_t th_seen_end(void)
{
    if (!fe_here() || !queued(OP_SEEN_END, NULL, 0))
        return g_real->seen_end();
    return (uint32_t)g_res_seen;
}
static void th_scene_floors(GfxTex* id, GfxTex* depth, int state)
{
    AGen a = { { id, depth } };
    a.i[0] = state;
    if (!fe_here() || !queued(OP_FLOORS, &a, sizeof a))
        g_real->scene_floors(id, depth, state);
}
static int th_scene_floors_wanted(void) { return fe_asks() ? g_pub.floors : g_real->scene_floors_wanted(); }
static void th_scene_rt_geometry(const void* data, uint32_t bytes, uint32_t node_bytes, int scene, uint32_t attr_at,
    GfxTex* const* tex, uint32_t ntex)
{
    if (fe_here())
        drain(W_RT_GEOMETRY);
    g_real->scene_rt_geometry(data, bytes, node_bytes, scene, attr_at, tex, ntex);
}
static void th_scene_rain_mask(GfxTex* mask, float wet, float reflect, float puddles)
{
    AGen a = { { mask } };
    a.f[0] = wet, a.f[1] = reflect, a.f[2] = puddles;
    if (!fe_here() || !queued(OP_RAIN, &a, sizeof a))
        g_real->scene_rain_mask(mask, wet, reflect, puddles);
}
static int th_scene_rain_mask_wanted(void) { return fe_asks() ? g_pub.rain : g_real->scene_rain_mask_wanted(); }
static void th_scene_snow(float world, float chars, GfxTex* leaves, GfxTex* roofs, GfxTex* rooms, const float* at, const float* ents)
{
    const uint32_t extra = (GFX_SNOW_AT + 4u * GFX_SNOW_ENTS) * 4u;
    uint8_t* p = fe_here() ? rec_begin(OP_SNOW, 0, (uint32_t)sizeof(AGen) + extra) : NULL;
    if (!p)
    {
        if (fe_here())
            drain(W_BIG);
        g_real->scene_snow(world, chars, leaves, roofs, rooms, at, ents);
        return;
    }
    AGen a = { { leaves, roofs, rooms } };
    a.f[0] = world, a.f[1] = chars, a.i[0] = at != NULL, a.i[1] = ents != NULL;
    memcpy(p, &a, sizeof a);
    if (at)
        memcpy(p + sizeof a, at, GFX_SNOW_AT * 4u);
    if (ents)
        memcpy(p + sizeof a + GFX_SNOW_AT * 4u, ents, 4u * GFX_SNOW_ENTS * 4u);
    rec_end();
}
static int th_scene_snow_prints(GfxTex* prints, GfxTex* paths, const float* at)
{
    SYNC(W_SNOW_PRINTS, scene_snow_prints(prints, paths, at));
    return g_real->scene_snow_prints(prints, paths, at);
}
static float th_seek_reach(float* stretch)
{
    if (!fe_asks())
        return g_real->seek_reach(stretch);
    if (stretch)
        *stretch = g_pub.stretch;
    return g_pub.reach;
}
static int th_sun_record(const char* path, uint32_t max_mb)
{
    SYNC(W_SUN_RECORD, sun_record(path, max_mb));
    return g_real->sun_record(path, max_mb);
}
/* drawn: as the back end said it could last (sky.c only logs what it answers; the game's dome is taken either way) */
static int th_sky(const GfxSky* s)
{
    if (!fe_here())
        return g_real->sky(s);
    if (!s)
        return g_pub.sky_ready;
    if (!queued(OP_SKY, s, sizeof *s))
        return g_real->sky(s);
    return g_pub.sky_ready;
}
static GfxTex* th_sky_copy(int want)
{
    if (!fe_here())
        return g_real->sky_copy(want);
    if (want)
        rec_put(OP_SKY_WANT, NULL, 0);
    return g_pub.sky_copy;
}
static int th_work_part(int work, int was)
{
    SYNC(W_WORK_PART, work_part(work, was));
    return g_real->work_part(work, was);
}
static void th_dlss_set(int quality, const wchar_t* helper, const wchar_t* log)
{
    if (fe_here())
        drain(W_DLSS_SET);
    g_real->dlss_set(quality, helper, log);
    if (fe_here())
        pub_here();
}

static float halton(uint32_t i, uint32_t b)
{
    float f = 1.0f, r = 0.0f;
    while (i > 0)
    {
        f /= (float)b;
        r += f * (float)(i % b);
        i /= b;
    }
    return r;
}

/* DLSS's or FSR's sub-pixel step for the frame being recorded, as gfx_dlss_jitter works it out (Halton 2, 3), from what the
 * back end last said; sent with the frame so the back end's upscaler takes the same */
static int th_dlss_jitter(float* ndc)
{
    if (!fe_here())
        return g_real->dlss_jitter(ndc);
    if (P.jit_frame != P.frame)
    {
        P.jit_frame = P.frame, P.jit_have = 0;
        if (g_pub.jit_on && g_pub.jit_w && g_pub.jit_h)
        {
            const uint32_t i = P.jit_n++ % (g_pub.jit_phases ? g_pub.jit_phases : 8u) + 1;
            AGen a = { { 0 } };
            a.f[0] = P.jit[0] = halton(i, 2) - 0.5f, a.f[1] = P.jit[1] = halton(i, 3) - 0.5f;
            P.jit_have = rec_put(OP_JITTER, &a, sizeof a);
        }
    }
    if (!P.jit_have)
        return 0;
    ndc[0] = 2.0f * P.jit[0] / (float)g_pub.jit_w;
    ndc[1] = -2.0f * P.jit[1] / (float)g_pub.jit_h;
    return 1;
}
/* a state published and its words */
static int pub_message(char* to, int size, const char* message, const int* state)
{
    AcquireSRWLockShared(&g_pub_lock);
    if (to && size > 0)
        snprintf(to, size, "%s", message);
    const int st = *state;
    ReleaseSRWLockShared(&g_pub_lock);
    return st;
}
static int th_dlss_state(char* message, int size)
{
    if (!fe_asks())
        return g_real->dlss_state(message, size);
    return pub_message(message, size, g_pub.dlss_msg, &g_pub.dlss_st);
}
static void th_dlss_framegen(int count)
{
    if (fe_here())
        drain(W_FRAMEGEN);
    g_real->dlss_framegen(count);
}
static int th_dlss_framegen_state(char* message, int size)
{
    if (!fe_asks())
        return g_real->dlss_framegen_state(message, size);
    return pub_message(message, size, g_pub.fg_msg, &g_pub.fg_st);
}
static unsigned th_waiting(void) { return fe_asks() ? g_pub.waiting : g_real->waiting(); }
static int th_wait_progress(unsigned bit, unsigned* done, unsigned* total)
{
    SYNC(W_WAIT_INFO, wait_progress(bit, done, total));
    return g_real->wait_progress(bit, done, total);
}
static int th_wait_step(unsigned bit, char* words, int size)
{
    SYNC(W_WAIT_INFO, wait_step(bit, words, size));
    return g_real->wait_step(bit, words, size);
}
static void th_fx_set(const char* key, float v)
{
    const size_t n = strlen(key) + 1;
    uint8_t* p = fe_here() && n <= 128 ? rec_begin(OP_FX_SET, 0, (uint32_t)(sizeof(AGen) + n)) : NULL;
    if (!p)
    {
        if (fe_here())
            drain(W_BIG);
        g_real->fx_set(key, v);
        return;
    }
    AGen a = { { 0 } };
    a.f[0] = v;
    memcpy(p, &a, sizeof a);
    memcpy(p + sizeof a, key, n);
    rec_end();
}
static void th_fx_rebuild(void)
{
    if (!fe_here() || !queued(OP_FX_REBUILD, NULL, 0))
        g_real->fx_rebuild();
}
static void th_trace_dump(const char* path)
{
    if (fe_here())
        drain(W_TRACE);
    g_real->trace_dump(path);
}
static uint64_t th_frame(void) { return fe_here() ? P.frame : g_real->frame(); }

/* the frame handed on; the game's thread goes on once the thread has presented all but the last frames_ahead */
static void th_present(GfxTex* backbuffer)
{
    AGen a = { { backbuffer } };
    if (!fe_here() || !queued(OP_PRESENT, &a, sizeof a))
    {
        g_real->present(backbuffer);
        gfx_present_made();
        if (fe_here()) /* (made here, the thread idle: the frame's bytes are free) */
            g_free = (LONG)P.w, P.frame = g_real->frame(), pub_here();
        return;
    }
    P.presents++, P.frame++;
    InterlockedExchange(&g_pw, (LONG)P.w);
    SetEvent(g_wake);
    const uint32_t behind = P.presents - (uint32_t)g_presented;
    P.frames++, P.ahead_sum += behind;
    if (behind > P.ahead_most)
        P.ahead_most = behind;
    if (g_ahead > 0 && behind > (uint32_t)g_ahead)
    {
        const uint64_t t0 = now_ns(), was = P.wait_ns;
        wait_for(&g_presented, P.presents - (uint32_t)g_ahead, PRESENT_WAIT_MS);
        P.wait_ns = was;
        P.present_wait_ns += now_ns() - t0, P.wait_ns += now_ns() - t0;
    }
    pub_take();
}
static void th_present_layer(GfxTex* layer)
{
    AGen a = { { layer } };
    if (!fe_here() || !queued(OP_LAYER, &a, sizeof a))
        g_real->present_layer(layer);
}
static int th_present_backdrops(const float* rects, int n)
{
    if (!fe_here())
        return g_real->present_backdrops(rects, n);
    if (g_res_bd < 0) /* the first: asked of the back end itself (whether it draws them at all) */
    {
        drain(W_BACKDROPS);
        g_res_bd = g_real->present_backdrops(rects, n);
        return g_res_bd;
    }
    const uint32_t count = rects && n > 0 ? (uint32_t)n : 0;
    uint8_t* p = rec_begin(OP_BACKDROPS, 0, (uint32_t)sizeof(AGen) + count * 24u);
    if (!p)
    {
        drain(W_BIG);
        return g_real->present_backdrops(rects, n);
    }
    AGen a = { { 0 } };
    a.i[0] = rects != NULL, a.i[1] = n;
    memcpy(p, &a, sizeof a);
    if (count)
        memcpy(p + sizeof a, rects, count * 24u);
    rec_end();
    return g_res_bd;
}
static void th_present_layer_below(GfxTex* layer)
{
    AGen a = { { layer } };
    if (!fe_here() || !queued(OP_LAYER_BELOW, &a, sizeof a))
        g_real->present_layer_below(layer);
}
static void th_finish(void)
{
    if (fe_here())
        drain(W_FINISH);
    g_real->finish();
}
static void th_set_sync_pipelines(int on)
{
    if (fe_here())
        drain(W_SYNC_PIPES);
    g_real->set_sync_pipelines(on);
}
static uint32_t th_failures(void) { return fe_asks() ? g_pub.failures : g_real->failures(); }
static int th_lost(void) { return g_real->lost(); } /* (a flag the back end sets: read as it is now, from any thread) */
static int th_shutdown(void)
{
    SYNC(W_SHUTDOWN, shutdown());
    const int r = g_real->shutdown();
    g_res_bd = -1;
    pub_here();
    return r;
}

/* VanaCore's ImGui viewports: the game's thread's own (not the front end's queue: these don't touch a frame's recording) */
static void th_viewport_present(const GfxVpDraw* d, void* hwnd, uint32_t w, uint32_t h) { g_real->viewport_present(d, hwnd, w, h); }
static void th_viewport_forget(void* hwnd) { g_real->viewport_forget(hwnd); }
static int th_viewports_ready(void) { return g_real->viewports_ready(); }

const GfxBackend gfx_thread_backend = { th_init, th_set_vsync, th_adapter_name, th_video_memory, th_resize, th_buf_create,
    th_buf_destroy, th_buf_upload, th_tex_create, th_tex_destroy, th_tex_upload, NULL /* (gfx_thread_upload_rect) */, th_tex_read,
    th_tex_read_async, th_sight, NULL /* (gfx_thread_copy) */, th_set_targets, th_clear, th_draw, th_batch, th_scene_done, th_scene_world_depth,
    th_scene_snapshot, th_scene_snapshot2, th_scene_shot_want, th_scene_shot, th_scene_mirror, th_seen_begin, th_seen_end,
    th_scene_floors, th_scene_floors_wanted, th_scene_rt_geometry, th_scene_rain_mask, th_scene_rain_mask_wanted, th_scene_snow,
    th_scene_snow_prints, th_seek_reach, th_sun_record, th_glow, th_glow_over_grass, th_sky, th_sky_copy, th_work_part,
    th_dlss_set, th_dlss_jitter, th_dlss_state, th_dlss_framegen, th_dlss_framegen_state, th_waiting, th_wait_progress,
    th_wait_step, th_fx_set, th_fx_rebuild, th_trace_dump, th_frame, th_present, th_present_layer, th_present_backdrops,
    th_present_layer_below, th_viewport_present, th_viewport_forget, th_viewports_ready, th_finish, th_set_sync_pipelines, th_failures, th_lost, th_shutdown };

/* --- gfx_shared.c's ------------------------------------------------------------------------------------------------------ */

int gfx_thread_light(int kind, const float* p, uint32_t n, float a, float b)
{
    if (!fe_here() || !p)
        return 0;
    uint8_t* q = rec_begin(OP_LIGHT, (uint32_t)kind, (uint32_t)sizeof(AGen) + n * 4u);
    if (!q)
    {
        drain(W_BIG);
        return 0;
    }
    AGen g = { { 0 } };
    g.f[0] = a, g.f[1] = b, g.i[0] = (int32_t)n;
    memcpy(q, &g, sizeof g);
    memcpy(q + sizeof g, p, n * 4u);
    rec_end();
    return 1;
}

int gfx_thread_frame_stats(VanaGfxFrame* out, int* ret)
{
    if (!fe_asks())
        return 0;
    AcquireSRWLockShared(&g_pub_lock);
    if ((*ret = g_pub.stats_ok) != 0)
        *out = g_pub.stats;
    ReleaseSRWLockShared(&g_pub_lock);
    return 1;
}

int gfx_thread_pool(int which, float m[16], int* ret)
{
    if (!fe_asks())
        return 0;
    AcquireSRWLockShared(&g_pub_lock);
    *ret = g_pub.pool_ok[which];
    if (*ret)
        memcpy(m, g_pub.pool[which], 16 * sizeof(float));
    ReleaseSRWLockShared(&g_pub_lock);
    return 1;
}
