/* The Direct3D 8 front end on a thread of its own ([graphics.effects] fethread; off by default; issue #73). An include unit of
 * d3d8.c, after its methods and before their table.
 *
 * Why: gfxthread (gfx_thread.c) takes the back end's work off the game's thread. Of what's left there, about a third is FFXI's
 * own work and most of the rest is VanaCore turning its Direct3D 8 calls into draws (draw_packet, build_draw, the hooks): 38,000
 * calls a frame with 100 people in Al Zahbi, almost all of them setters and draws that answer nothing. Here those are made on a
 * second thread. It works with gfxthread on or off; with both, a frame goes game's thread -> this one -> the back end's.
 *
 * How: native.c hands every Direct3D 8 call to d3d8_fe_call first. FE_METHOD says what becomes of each:
 * - recorded (the setters, the draws, a clear, the present): its stack's arguments, and copies of what its pointers point at,
 *   go into a ring (g_fe.ring, one writer, one reader). The thread runs VanaCore's own method on a stack made from them, so the
 *   methods stay as they are;
 * - answered (the getters FFXI asks every frame, a description, a reference counted): from what the game's thread keeps;
 * - waited for (all others: a texture made or written, a static buffer locked, a shader): the thread finishes what's queued
 *   (fe_drain) and the method is made on the game's thread, as without it. The safe way for anything not listed, so a method
 *   nobody thought of is slow, not wrong.
 * VanaCore's own calls (native.c's vanacore_gfx_*) are the same: in turn (IN_TURN, d3d8_fe_queue), or waited for (d3d8_fe_sync).
 * A new one starts with d3d8_fe_sync(), unless it answers nothing (IN_TURN) or only reads a number or two that the front end sets.
 *
 * FFXI calls Direct3D from a second thread too, as it loads (textures, buffers), on a device not made for that. Such a call is kept
 * apart from the game's by a gate (fe_gate_in) and then made like one of them, so "the game's thread" below is whichever is in it.
 *
 * Who has what while it's on:
 * - g_dev, the state the draws are made from, and everything the methods and the hooks keep: this thread. The game's touches it
 *   only after fe_drain.
 * - g_fe.st, a copy of the device's state as of the last call recorded: the game's thread. Its getters read it, and state blocks
 *   are made from it. The same setters keep it (fe_queue); after a call made on the game's thread it's taken again (fe_take_state).
 * - An object's references: the game's thread alone counts them, for what is bound in g_fe.st (fe_bind); this one's bind counts
 *   nothing. When the last goes the object is destroyed on this thread, in turn, after the draws that use it (fe_destroy_later).
 * - The objects' table: both, under obj_lock. An object's place in it never moves.
 * - A dynamic buffer's memory: Obj.mem is the game's, Obj.wmem this thread's view of it (buf_mem). An unlock sends the bytes written
 *   (FE_WRITE). A lock with D3DLOCK_DISCARD hands the game a new block, and this thread takes the same block up in turn (FE_TAKE)
 *   and frees the one before: nothing is copied, and the lock doesn't wait. The back end keeps no pointer into it past the draw:
 *   it copies a dynamic stream at the draw (with gfxthread on, gfx_thread.c's draw_copies does).
 * - A static buffer's memory: the game's, read by this thread and the back end's as it lies. Its lock waits for both (fe_drain,
 *   then Buffer_Lock's gfx_thread_buf_wait).
 * - The back end's queue (gfx_thread.c's ring): whichever of the two is running. This thread is idle while the game's makes a call
 *   it waited for, so there is one writer at a time; d3d8_fe_finish is what makes sure.
 *
 * How far ahead: the game's thread waits at its Present until all but the last frames_ahead of its frames have been presented by
 * the back end (fe_hold). Counted there, not here, so that with both threads on the two together are that far ahead at most.
 *
 * What differs with it on: the sky's occlusion probe is read a frame later (fe_surface_lock). vanacore.log says every 10 s how much was
 * queued, and how often the game's thread waited and for which methods. */
#pragma once

#include "d3d8_fethread.h"
#include "gfx_thread.h" /* gfx_frames_ahead, gfx_presents_made, gfx_presents_wait */
#include <intrin.h>
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
/* (d3d8.c's own HRESULTs kept: windows.h defines the same three its way) */
#pragma push_macro("E_OUTOFMEMORY")
#pragma push_macro("E_NOINTERFACE")
#pragma push_macro("E_FAIL")
#undef E_OUTOFMEMORY
#undef E_NOINTERFACE
#undef E_FAIL
#include <windows.h>
#undef E_OUTOFMEMORY
#undef E_NOINTERFACE
#undef E_FAIL
#pragma pop_macro("E_FAIL")
#pragma pop_macro("E_NOINTERFACE")
#pragma pop_macro("E_OUTOFMEMORY")

#define FE_RING (16u << 20) /* bytes; a power of two */
#define FE_SPINS 4000
#define FE_TELL 64
#define FE_TELL_BYTES (64u << 10)
#define FE_MAXARGS 12
#define FE_BIG (FE_RING / 4) /* a record larger than this isn't queued: the thread is waited for and the call made here */
#define FE_WAITERS 40 /* the most of VanaCore's own functions the log keeps apart */
#define FE_PRESENT_MS 250 /* a Present that never comes: the game goes on */
/* RET's, from the functions that answer whether they made the call (fe_make) */
#define FE_RET(v, n) do { g->eax = (uint32_t)(v); g->esp += 4u + 4u * (n); return 1; } while (0)

int g_gfx_fethread = 0;

enum
{
    FE_WRAP, FE_CALL, FE_WRITE, FE_DESTROY, FE_PROBE, FE_FN, FE_TAKE, FE_SIGHT
};

#define FE_WORDS 8 /* the most arguments one of VanaCore's own calls takes */

/* a function called with more words than it takes ignores the rest: cdecl's caller pops them */
typedef void(__cdecl* FePlain)(uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t);
static void fe_plain(FePlain fn, const uint32_t* a) { fn(a[0], a[1], a[2], a[3], a[4], a[5], a[6], a[7]); }

/* one of VanaCore's own calls into the front end, queued: its words for plain (d3d8_fe_turn), or handed to fn with a copy of what
 * they point at, which follows (d3d8_fe_queue) */
typedef struct FeFn
{
    void (*fn)(const uint32_t* a, const void* blob);
    FePlain plain;
    uint32_t blob;
    uint32_t a[FE_WORDS];
} FeFn;

typedef struct FeHead
{
    uint32_t op, size;
    uint32_t pad[2];
} FeHead;

typedef struct FeCall
{
    Shim fn;
    uint32_t nargs;
    uint32_t w[FE_MAXARGS + 1];
} FeCall;

typedef struct FeWrite
{
    uint32_t guest, off, size;
} FeWrite;

/* what becomes of a method while the thread runs (g_fe.kind by its stub's index, looked up by name the first time) */
enum
{
    FEK_UNKNOWN, /* not looked at yet */
    FEK_PASS,    /* not Direct3D 8's (native.c's other stubs): made as it comes */
    FEK_SYNC,    /* waits for the thread, made here */
    FEK_RUN,     /* made here at once: it reads what doesn't change, or what the game's thread keeps (references) */
    FEK_QUEUE,   /* recorded: answers D3D_OK */
    FEK_GET,     /* answered from the copy of the state */
    FEK_LOCK,    /* a buffer's: a dynamic one's here, a static one's waits */
    FEK_UNLOCK,
    FEK_PRESENT,
    FEK_COPYRECTS, /* queued between two render targets (the game's occlusion probes' copy), else waits */
    FEK_SLOCK,     /* a surface's: an occlusion probe's read answered here, else waits */
    FEK_SUNLOCK,
    FEK_TLOCK,     /* a texture's: a read-only one of a texture in memory answered here, else waits */
    FEK_TUNLOCK,
    FEK_NEWBLOCK,  /* CreateStateBlock: made here from the copy of the state */
    FEK_DELBLOCK,  /* DeleteStateBlock: its references let go here, the block freed on the thread */
    FEK_CURSOR     /* ShowCursor: answered from the copy, recorded */
};

/* the queued and answered methods, and what each one's pointer argument points at */
enum
{
    FEM_NONE, FEM_RS, FEM_TSS, FEM_TEX, FEM_STREAM, FEM_INDICES, FEM_LIGHT, FEM_LIGHTEN, FEM_VS, FEM_PS, FEM_XF, FEM_MULXF,
    FEM_MAT, FEM_VP, FEM_VSC, FEM_PSC, FEM_RT, FEM_APPLY, FEM_DRAW, FEM_DIP, FEM_UP, FEM_IUP, FEM_CLEAR, FEM_SCENE,
    FEM_GET_XF, FEM_GET_STREAM, FEM_GET_TEX, FEM_GET_RS, FEM_GET_TSS, FEM_GET_INDICES, FEM_GET_VP, FEM_GET_RT, FEM_GET_DS,
    FEM_GET_MAT, FEM_GET_VS, FEM_GET_PS, FEM_GET_LIGHT, FEM_GET_LIGHTEN
};

static const struct
{
    const char* name;
    uint8_t kind, what, nargs;
} FE_METHOD[] = {
    { "IDirect3DDevice8::SetRenderState", FEK_QUEUE, FEM_RS, 3 },
    { "IDirect3DDevice8::SetTextureStageState", FEK_QUEUE, FEM_TSS, 4 },
    { "IDirect3DDevice8::SetTexture", FEK_QUEUE, FEM_TEX, 3 },
    { "IDirect3DDevice8::SetStreamSource", FEK_QUEUE, FEM_STREAM, 4 },
    { "IDirect3DDevice8::SetIndices", FEK_QUEUE, FEM_INDICES, 3 },
    { "IDirect3DDevice8::SetLight", FEK_QUEUE, FEM_LIGHT, 3 },
    { "IDirect3DDevice8::LightEnable", FEK_QUEUE, FEM_LIGHTEN, 3 },
    { "IDirect3DDevice8::SetVertexShader", FEK_QUEUE, FEM_VS, 2 },
    { "IDirect3DDevice8::SetPixelShader", FEK_QUEUE, FEM_PS, 2 },
    { "IDirect3DDevice8::SetTransform", FEK_QUEUE, FEM_XF, 3 },
    { "IDirect3DDevice8::MultiplyTransform", FEK_QUEUE, FEM_MULXF, 3 },
    { "IDirect3DDevice8::SetMaterial", FEK_QUEUE, FEM_MAT, 2 },
    { "IDirect3DDevice8::SetViewport", FEK_QUEUE, FEM_VP, 2 },
    { "IDirect3DDevice8::SetVertexShaderConstant", FEK_QUEUE, FEM_VSC, 4 },
    { "IDirect3DDevice8::SetPixelShaderConstant", FEK_QUEUE, FEM_PSC, 4 },
    { "IDirect3DDevice8::SetRenderTarget", FEK_QUEUE, FEM_RT, 3 },
    { "IDirect3DDevice8::ApplyStateBlock", FEK_QUEUE, FEM_APPLY, 2 },
    { "IDirect3DDevice8::DrawPrimitive", FEK_QUEUE, FEM_DRAW, 4 },
    { "IDirect3DDevice8::DrawIndexedPrimitive", FEK_QUEUE, FEM_DIP, 6 },
    { "IDirect3DDevice8::DrawPrimitiveUP", FEK_QUEUE, FEM_UP, 5 },
    { "IDirect3DDevice8::DrawIndexedPrimitiveUP", FEK_QUEUE, FEM_IUP, 9 },
    { "IDirect3DDevice8::Clear", FEK_QUEUE, FEM_CLEAR, 7 },
    { "IDirect3DDevice8::BeginScene", FEK_QUEUE, FEM_SCENE, 1 },
    { "IDirect3DDevice8::EndScene", FEK_QUEUE, FEM_SCENE, 1 },
    { "IDirect3DDevice8::Present", FEK_PRESENT, FEM_NONE, 5 },
    { "IDirect3DDevice8::GetTransform", FEK_GET, FEM_GET_XF, 3 },
    { "IDirect3DDevice8::GetStreamSource", FEK_GET, FEM_GET_STREAM, 4 },
    { "IDirect3DDevice8::GetTexture", FEK_GET, FEM_GET_TEX, 3 },
    { "IDirect3DDevice8::GetRenderState", FEK_GET, FEM_GET_RS, 3 },
    { "IDirect3DDevice8::GetTextureStageState", FEK_GET, FEM_GET_TSS, 4 },
    { "IDirect3DDevice8::GetIndices", FEK_GET, FEM_GET_INDICES, 3 },
    { "IDirect3DDevice8::GetViewport", FEK_GET, FEM_GET_VP, 2 },
    { "IDirect3DDevice8::GetRenderTarget", FEK_GET, FEM_GET_RT, 2 },
    { "IDirect3DDevice8::GetDepthStencilSurface", FEK_GET, FEM_GET_DS, 2 },
    { "IDirect3DDevice8::GetMaterial", FEK_GET, FEM_GET_MAT, 2 },
    { "IDirect3DDevice8::GetVertexShader", FEK_GET, FEM_GET_VS, 2 },
    { "IDirect3DDevice8::GetPixelShader", FEK_GET, FEM_GET_PS, 2 },
    { "IDirect3DDevice8::GetLight", FEK_GET, FEM_GET_LIGHT, 3 },
    { "IDirect3DDevice8::GetLightEnable", FEK_GET, FEM_GET_LIGHTEN, 3 },
    { "IDirect3DDevice8::TestCooperativeLevel", FEK_RUN, FEM_NONE, 1 },
    { "IDirect3DDevice8::GetAvailableTextureMem", FEK_RUN, FEM_NONE, 1 },
    { "IDirect3DDevice8::GetBackBuffer", FEK_RUN, FEM_NONE, 4 },
    { "IDirect3DDevice8::GetDirect3D", FEK_RUN, FEM_NONE, 2 },
    { "IDirect3DDevice8::GetDeviceCaps", FEK_RUN, FEM_NONE, 2 },
    { "IDirect3D8::GetDeviceCaps", FEK_RUN, FEM_NONE, 4 },
    { "IDirect3D8::CheckDeviceFormat", FEK_RUN, FEM_NONE, 7 },
    { "IDirect3DTexture8::GetSurfaceLevel", FEK_RUN, FEM_NONE, 3 },
    { "IDirect3DTexture8::GetLevelDesc", FEK_RUN, FEM_NONE, 3 },
    { "IDirect3DTexture8::GetLevelCount", FEK_RUN, FEM_NONE, 1 },
    { "IDirect3DCubeTexture8::GetCubeMapSurface", FEK_RUN, FEM_NONE, 4 },
    { "IDirect3DCubeTexture8::GetLevelDesc", FEK_RUN, FEM_NONE, 3 },
    { "IDirect3DCubeTexture8::GetLevelCount", FEK_RUN, FEM_NONE, 1 },
    { "IDirect3DSurface8::GetDesc", FEK_RUN, FEM_NONE, 2 },
    { "IDirect3DVertexBuffer8::GetDesc", FEK_RUN, FEM_NONE, 2 },
    { "IDirect3DIndexBuffer8::GetDesc", FEK_RUN, FEM_NONE, 2 },
    /* what never changes of a resource (its kind, the device, how many levels), what the game's thread alone sets (the priority,
     * the LOD), private data (let go of on the game's thread too: fe_destroy_later) and references, which are the game's
     * thread's: an addon that hooks SetTexture asks some of these of every texture the game binds (GetType alone 1,000-5,800 a
     * frame, 3-28 ms waited for the thread) */
    { "IDirect3DTexture8::GetPrivateData", FEK_RUN, FEM_NONE, 4 },
    { "IDirect3DCubeTexture8::GetPrivateData", FEK_RUN, FEM_NONE, 4 },
    { "IDirect3DVertexBuffer8::GetPrivateData", FEK_RUN, FEM_NONE, 4 },
    { "IDirect3DIndexBuffer8::GetPrivateData", FEK_RUN, FEM_NONE, 4 },
    { "IDirect3DSurface8::GetPrivateData", FEK_RUN, FEM_NONE, 4 },
    { "IDirect3DTexture8::QueryInterface", FEK_RUN, FEM_NONE, 3 },
    { "IDirect3DTexture8::GetDevice", FEK_RUN, FEM_NONE, 2 },
    { "IDirect3DTexture8::GetType", FEK_RUN, FEM_NONE, 1 },
    { "IDirect3DTexture8::GetPriority", FEK_RUN, FEM_NONE, 1 },
    { "IDirect3DTexture8::PreLoad", FEK_RUN, FEM_NONE, 1 },
    { "IDirect3DTexture8::GetLOD", FEK_RUN, FEM_NONE, 1 },
    { "IDirect3DCubeTexture8::QueryInterface", FEK_RUN, FEM_NONE, 3 },
    { "IDirect3DCubeTexture8::GetDevice", FEK_RUN, FEM_NONE, 2 },
    { "IDirect3DCubeTexture8::GetType", FEK_RUN, FEM_NONE, 1 },
    { "IDirect3DCubeTexture8::GetPriority", FEK_RUN, FEM_NONE, 1 },
    { "IDirect3DCubeTexture8::PreLoad", FEK_RUN, FEM_NONE, 1 },
    { "IDirect3DCubeTexture8::GetLOD", FEK_RUN, FEM_NONE, 1 },
    { "IDirect3DVertexBuffer8::QueryInterface", FEK_RUN, FEM_NONE, 3 },
    { "IDirect3DVertexBuffer8::GetDevice", FEK_RUN, FEM_NONE, 2 },
    { "IDirect3DVertexBuffer8::GetType", FEK_RUN, FEM_NONE, 1 },
    { "IDirect3DVertexBuffer8::GetPriority", FEK_RUN, FEM_NONE, 1 },
    { "IDirect3DVertexBuffer8::PreLoad", FEK_RUN, FEM_NONE, 1 },
    { "IDirect3DIndexBuffer8::QueryInterface", FEK_RUN, FEM_NONE, 3 },
    { "IDirect3DIndexBuffer8::GetDevice", FEK_RUN, FEM_NONE, 2 },
    { "IDirect3DIndexBuffer8::GetType", FEK_RUN, FEM_NONE, 1 },
    { "IDirect3DIndexBuffer8::GetPriority", FEK_RUN, FEM_NONE, 1 },
    { "IDirect3DIndexBuffer8::PreLoad", FEK_RUN, FEM_NONE, 1 },
    { "IDirect3DSurface8::QueryInterface", FEK_RUN, FEM_NONE, 3 },
    { "IDirect3DSurface8::GetDevice", FEK_RUN, FEM_NONE, 2 },
    { "IDirect3DSurface8::GetContainer", FEK_RUN, FEM_NONE, 3 },
    { "IDirect3DVertexBuffer8::Lock", FEK_LOCK, FEM_NONE, 5 },
    { "IDirect3DIndexBuffer8::Lock", FEK_LOCK, FEM_NONE, 5 },
    { "IDirect3DVertexBuffer8::Unlock", FEK_UNLOCK, FEM_NONE, 1 },
    { "IDirect3DIndexBuffer8::Unlock", FEK_UNLOCK, FEM_NONE, 1 },
    { "IDirect3DDevice8::CopyRects", FEK_COPYRECTS, FEM_NONE, 6 },
    { "IDirect3DDevice8::CreateStateBlock", FEK_NEWBLOCK, FEM_NONE, 3 },
    { "IDirect3DDevice8::DeleteStateBlock", FEK_DELBLOCK, FEM_NONE, 2 },
    { "IDirect3DDevice8::ShowCursor", FEK_CURSOR, FEM_NONE, 2 },
    { "IDirect3DSurface8::LockRect", FEK_SLOCK, FEM_NONE, 4 },
    { "IDirect3DTexture8::LockRect", FEK_TLOCK, FEM_NONE, 5 },
    { "IDirect3DTexture8::UnlockRect", FEK_TUNLOCK, FEM_NONE, 2 },
    { "IDirect3DSurface8::UnlockRect", FEK_SUNLOCK, FEM_NONE, 1 },
};

static struct Fe
{
    uint8_t* ring;
    HANDLE thread, work, room;
    uint64_t at;            /* the game's thread's: written to here */
    uint64_t seen;          /* the game's thread's: done as it last read it (the ring's room, read again only when short) */
    volatile LONG64 ready;  /* ... told to the thread */
    volatile LONG64 done;   /* the thread's: made to here */
    volatile LONG asleep, waiting, quit;
    int on;
    int gone; /* the thread ended without being asked to (fe_wait_done): never started again */
    DWORD tid, game; /* the thread's id, and the game's it was started from */
    uint32_t untold;
    uint64_t told_at;
    uint8_t kind[FE_METHODS], what[FE_METHODS], nargs[FE_METHODS];
    /* the device's state as the game's thread has set it (the getters'), and the targets */
    State st;
    uint32_t rt, ds;
    int cursor;
    /* for the log */
    uint64_t syncs, sync_ns, written, writes, logged_at, frames, log_t;
    uint32_t sync_by[FE_METHODS];
    struct { const char* by; uint32_t n; uint64_t ns; } own[FE_WAITERS]; /* ... VanaCore's own calls that waited (d3d8_fe_sync) */
    uint32_t others, other_by[FE_METHODS]; /* ... and the calls that came on another thread than the game's (fe_other) */
    int other_said;
    int stale; /* a call of VanaCore's was made on the game's thread (d3d8_fe_sync): the copy of the state to take again */
    int probe_sky; /* the sky's occlusion probe was drawn (DrawPrimitiveUP's test, from the copy of the state): its read next */
    LONG presents; /* the game's Presents, in the back end's count (fe_hold) */
} g_fe;
/* (fe_ld64 reads these whole only where they're aligned) */
_Static_assert(__alignof(struct Fe) % 8 == 0 && offsetof(struct Fe, ready) % 8 == 0 && offsetof(struct Fe, done) % 8 == 0,
               "g_fe's positions are aligned to 8 bytes");

/* a 64-bit position read or written whole without a locked instruction (an aligned 8-byte SSE load or store is atomic on
 * x86, and x86 keeps loads in order with loads and stores with stores): InterlockedCompareExchange64 is a locked cmpxchg8b in
 * a 32-bit process, too dear for each record */
static uint64_t fe_ld64(volatile LONG64* p)
{
    _ReadWriteBarrier();
    uint64_t v;
    _mm_storel_epi64((__m128i*)&v, _mm_loadl_epi64((const __m128i*)(const void*)p));
    _ReadWriteBarrier();
    return v;
}

/* (the thread's id read from its TEB, as GetCurrentThreadId does, without the call: this runs for each of the game's calls) */
static int fe_here(void) { return g_fe.on && __readfsdword(0x24) == g_fe.tid; }

static uint64_t fe_now(void)
{
    LARGE_INTEGER c, f;
    QueryPerformanceCounter(&c), QueryPerformanceFrequency(&f);
    return (uint64_t)((double)c.QuadPart * 1e9 / (double)f.QuadPart);
}

/* The thread is gone without having been asked to end: the process is closing (Windows ends the other threads first, and what's let
 * go of after that still makes calls). What's queued is lost, and the calls are made where they come from here on. Nothing is
 * logged: the thread may have held the log's lock */
static void fe_lost(void)
{
    g_fe.on = 0, g_fe.tid = 0, g_fe.gone = 1;
    InterlockedExchange64(&g_fe.done, (LONG64)g_fe.at);
}

/* a wait's turn round: 1 when there's nothing to wait for any more, the thread gone (fe_lost called) */
static int fe_wait_turn(int spin)
{
    if (spin < FE_SPINS)
        _mm_pause();
    else if (spin < FE_SPINS + 200 || g_fe.quit) /* (quit: fe_stop is ending the thread: that's no loss) */
        Sleep(0);
    else if (WaitForSingleObject(g_fe.thread, 1) == WAIT_OBJECT_0)
    {
        fe_lost();
        return 1;
    }
    return 0;
}

/* --- the gate: one thread at a time among those that make calls --- */
static struct
{
    volatile LONG busy;  /* the game's thread is in a call: how deep. Only it writes this */
    volatile LONG wants; /* another is in one, or waits for the game's to be out of its */
    CRITICAL_SECTION other; /* one of the others at a time */
    int made, depth;        /* ... and how deep in it that one is */
} g_gate;

static int fe_game(void) { return __readfsdword(0x24) == g_fe.game; }

/* The game's thread comes through here for each of its 38,000 calls a frame, the other only as it loads, so the cost is all the
 * other's: the game's writes that it's in and then looks whether another wants in, with no locked instruction between the two, and
 * the other, once it has said that it does, has Windows empty every processor's store buffer (FlushProcessWriteBuffers) before it
 * looks whether the game's is in. Whichever was first, one of them sees the other */
static void fe_gate_in(void)
{
    if (fe_game())
    {
        for (;;)
        {
            g_gate.busy = g_gate.busy + 1;
            _ReadWriteBarrier();
            if (!g_gate.wants || g_gate.busy > 1)
                return;
            g_gate.busy = 0;
            for (int spin = 0; g_gate.wants; ++spin)
                if (fe_wait_turn(spin))
                    g_gate.wants = 0; /* (the process is closing, and the other thread ended in here) */
        }
    }
    EnterCriticalSection(&g_gate.other);
    if (g_gate.depth++)
        return;
    InterlockedExchange(&g_gate.wants, 1);
    FlushProcessWriteBuffers();
    for (int spin = 0; g_gate.busy && !fe_wait_turn(spin); ++spin)
        ;
}

static void fe_gate_out(void)
{
    _ReadWriteBarrier(); /* (what was written inside is seen before this: x86 keeps stores in order) */
    if (fe_game())
    {
        g_gate.busy = g_gate.busy - 1;
        return;
    }
    if (!--g_gate.depth)
        g_gate.wants = 0;
    LeaveCriticalSection(&g_gate.other);
}

/* waits until the thread has made everything up to `to`: for as long as it takes while it runs, as going on without it would
 * have two threads in the same state, but no longer than it lives */
static void fe_wait_done(uint64_t to)
{
    const HANDLE either[2] = { g_fe.room, g_fe.thread };
    for (int spin = 0; fe_ld64(&g_fe.done) < to; ++spin)
    {
        if (spin < FE_SPINS)
        {
            _mm_pause();
            continue;
        }
        InterlockedExchange(&g_fe.waiting, 1);
        const int gone = (uint64_t)InterlockedCompareExchange64(&g_fe.done, 0, 0) < to &&
            WaitForMultipleObjects(2, either, FALSE, 1) == WAIT_OBJECT_0 + 1;
        InterlockedExchange(&g_fe.waiting, 0);
        if (gone)
        {
            fe_lost();
            return;
        }
    }
}

static void fe_send(void)
{
    InterlockedExchange64(&g_fe.ready, (LONG64)g_fe.at);
    g_fe.untold = 0, g_fe.told_at = g_fe.at;
    if (InterlockedCompareExchange(&g_fe.asleep, 0, 0))
        SetEvent(g_fe.work);
}

static void fe_sent(void)
{
    if (++g_fe.untold >= FE_TELL || g_fe.at - g_fe.told_at >= FE_TELL_BYTES)
        fe_send();
}

static uint8_t* fe_put(uint32_t op, uint32_t bytes)
{
    const uint32_t need = (uint32_t)((sizeof(FeHead) + bytes + 15u) & ~15u);
    uint32_t off = (uint32_t)(g_fe.at & (FE_RING - 1));
    if (off + need > FE_RING)
    {
        const uint32_t pad = FE_RING - off;
        fe_send();
        fe_wait_done(g_fe.at + pad - FE_RING);
        FeHead* w = (FeHead*)(g_fe.ring + off);
        w->op = FE_WRAP, w->size = pad;
        g_fe.at += pad, off = 0;
        fe_send();
    }
    if (g_fe.at + need - g_fe.seen > FE_RING && g_fe.at + need - (g_fe.seen = fe_ld64(&g_fe.done)) > FE_RING)
    {
        fe_send();
        fe_wait_done(g_fe.at + need - FE_RING);
    }
    FeHead* h = (FeHead*)(g_fe.ring + off);
    h->op = op, h->size = need;
    g_fe.at += need;
    return (uint8_t*)(h + 1);
}

/* everything queued made: the thread idle till more comes */
static void fe_drain(void)
{
    if (!g_fe.on || fe_here() || fe_ld64(&g_fe.done) == g_fe.at)
        return;
    fe_send();
    fe_wait_done(g_fe.at);
}

/* the copy of the state, taken again from the device's (the thread idle: after a call made here) */
static void fe_take_state(void)
{
    memcpy(&g_fe.st, &g_dev.cur, sizeof g_fe.st);
    g_fe.rt = g_dev.rt, g_fe.ds = g_dev.ds, g_fe.cursor = g_dev.cursor;
}

/* n bytes written into the thread's copy of a dynamic buffer (on the thread, or with it idle) */
static void fe_write(Obj* b, uint32_t off, const void* from, uint32_t n)
{
    if (off > b->size || n > b->size - off)
        return;
    gfx_kept_flush(); /* (a draw kept from this memory is sent as it was: Buffer_Lock's) */
    if (!b->wmem)
        b->wmem = gheap_alloc(b->size ? b->size : 16, 1);
    if (b->wmem)
        memcpy(GUEST_PTR(b->wmem + off), from, n);
}

/* --- on the thread ------------------------------------------------------------------------------------------------------ */
static void fe_run(const FeHead* h)
{
    const uint8_t* p = (const uint8_t*)(h + 1);
    switch (h->op)
    {
    case FE_CALL:
    {
        const FeCall* c = (const FeCall*)p;
        uint32_t stk[FE_MAXARGS + 2];
        stk[0] = 0; /* (the return address) */
        memcpy(stk + 1, c->w, 4u * c->nargs);
        Guest g;
        memset(&g, 0, sizeof g);
        g.esp = (uint32_t)(uintptr_t)stk;
        c->fn(&g);
        break;
    }
    case FE_WRITE:
    {
        const FeWrite* w = (const FeWrite*)p;
        Obj* b = obj(w->guest);
        if (b)
            fe_write(b, w->off, w + 1, w->size);
        break;
    }
    case FE_TAKE:
    {
        /* a discard lock's new block (fe_lock): this buffer's memory from here on, the one before it let go of - the
         * game is done with it, and so is every draw before this one (a draw kept from it sent first, as FE_WRITE) */
        const uint32_t* t = (const uint32_t*)p;
        Obj* b = obj(t[0]);
        if (!b)
            break; /* (can't be: a destroy comes after, in turn) */
        gfx_kept_flush();
        if (b->wmem && b->wmem != t[1])
            gheap_free(b->wmem);
        b->wmem = t[1];
        break;
    }
    case FE_DESTROY:
    {
        Obj* o = obj(*(const uint32_t*)p);
        if (o)
            obj_destroy(o);
        break;
    }
    case FE_FN:
    {
        const FeFn* f = (const FeFn*)p;
        if (f->plain)
            fe_plain(f->plain, f->a);
        else
            f->fn(f->a, f->blob ? (const void*)(f + 1) : NULL);
        break;
    }
    case FE_PROBE:
    {
        /* the sky's occlusion probe read as lock_rect reads it (the newest finished copy), into the surface's wmem: the game's
         * thread hands that over at the next probe's lock (fe_surface_lock) */
        Obj* s = obj(*(const uint32_t*)p);
        uint32_t face, level;
        GfxTex* gt = s ? surface_gpu(s, &face, &level) : NULL;
        if (!gt)
            break;
        if (!s->wmem)
            s->wmem = gheap_alloc(fmt_pitch(s->format, s->width) * s->height, 1);
        if (s->wmem)
            gfx_tex_read_async(gt, face, level, GUEST_PTR(s->wmem), fmt_pitch(s->format, s->width));
        break;
    }
    case FE_SIGHT: sight_read(obj(((const uint32_t*)p)[0]), ((const uint32_t*)p)[1]); break;
    }
}

static DWORD WINAPI fe_thread(void* arg)
{
    (void)arg;
    uint64_t rd = (uint64_t)InterlockedCompareExchange64(&g_fe.done, 0, 0);
    for (int spin = 0;;)
    {
        const uint64_t ready = fe_ld64(&g_fe.ready);
        if (rd == ready)
        {
            if (InterlockedCompareExchange(&g_fe.quit, 0, 0))
                break;
            if (++spin < FE_SPINS)
            {
                _mm_pause();
                continue;
            }
            InterlockedExchange(&g_fe.asleep, 1);
            if ((uint64_t)InterlockedCompareExchange64(&g_fe.ready, 0, 0) == rd && !InterlockedCompareExchange(&g_fe.quit, 0, 0))
                WaitForSingleObject(g_fe.work, 2);
            InterlockedExchange(&g_fe.asleep, 0);
            spin = 0;
            continue;
        }
        spin = 0;
        for (uint32_t n = 1; rd < ready; ++n)
        {
            const FeHead* h = (const FeHead*)(g_fe.ring + (rd & (FE_RING - 1)));
            if (h->op != FE_WRAP)
                fe_run(h);
            rd += h->size;
            /* (made known every 32 records, at the end of what was sent, and at once to a game's thread that waits) */
            if ((n & 31u) == 0 || rd == ready || g_fe.waiting)
            {
                InterlockedExchange64(&g_fe.done, (LONG64)rd);
                if (InterlockedCompareExchange(&g_fe.waiting, 0, 0))
                    SetEvent(g_fe.room);
            }
        }
    }
    return 0;
}

/* DeleteStateBlock's, on the thread: the block freed (its references were let go on the game's thread: bind counts none here) */
static void fe_block_free(const uint32_t* a, const void* blob)
{
    (void)blob;
    Block* b = block_of(a[0]);
    if (!b)
        return;
    block_free(b);
    g_dev.blocks[a[0] - 1] = NULL;
}

/* obj_release's: an object whose last reference went on the game's thread, destroyed on this thread after what came before */
static int fe_destroy_later(const Obj* o)
{
    if (!g_fe.on || fe_here())
        return 0;
    fe_gate_in();
    private_free_all(o->guest); /* (here, where it's asked for: GetPrivateData needn't wait then) */
    for (uint32_t i = 0; i < o->nsubs; ++i)
        private_free_all(o->subs[i]); /* (its surfaces go with it) */
    *(uint32_t*)fe_put(FE_DESTROY, 4) = o->guest;
    fe_sent();
    fe_gate_out();
    return 1;
}

/* --- on the game's thread: recording ------------------------------------------------------------------------------------ */
static uint32_t fe_vertices(uint32_t prim, uint32_t n)
{
    switch (prim)
    {
    case 1: return n;
    case 2: return 2 * n;
    case 3: return n + 1;
    case 4: return 3 * n;
    default: return n + 2;
    }
}

/* a call's arguments, and copies of what its pointer arguments point at (each: which argument, how many bytes) */
static void fe_record(Shim fn, const Guest* g, uint32_t nargs, const uint32_t* parg, const uint32_t* pbytes, int np)
{
    uint32_t extra = 0;
    for (int i = 0; i < np; ++i)
        extra += (pbytes[i] + 15u) & ~15u;
    /* (as long as its arguments: a SetRenderState is 48 bytes with the head) */
    const uint32_t call = (uint32_t)offsetof(FeCall, w) + 4u * nargs;
    uint8_t* p = fe_put(FE_CALL, call + (np ? 16u + extra : 0u));
    FeCall* c = (FeCall*)p;
    c->fn = fn, c->nargs = nargs;
    for (uint32_t i = 0; i < nargs; ++i)
        c->w[i] = ARG(i);
    uint8_t* out = p + call;
    out = (uint8_t*)(((uintptr_t)out + 15u) & ~(uintptr_t)15u);
    for (int i = 0; i < np; ++i)
    {
        const uint32_t from = c->w[parg[i]];
        if (!from || !pbytes[i])
            continue;
        memcpy(out, GUEST_PTR(from), pbytes[i]);
        c->w[parg[i]] = (uint32_t)(uintptr_t)out;
        out += (pbytes[i] + 15u) & ~15u;
    }
    fe_sent();
}

/* the copy of the state's binding of an object: its reference counted here, as bind does without the thread */
static void fe_bind(uint32_t* slot, uint32_t p)
{
    if (*slot == p)
        return;
    if (p)
        obj_addref(p);
    const uint32_t old = *slot;
    *slot = p;
    if (old)
        obj_release(old);
}

/* 1 for a set of what the state has already (the copy of it is the thread's as of the last call recorded): not recorded, as the
 * method would change nothing. The game sets the same states again before every few draws: in Sea Serpent Grotto about
 * 12,000 calls a frame */
static int fe_same(uint32_t what, const Guest* g)
{
    const State* s = &g_fe.st;
    return (what == FEM_RS && ARG(1) < 256 && s->rs[ARG(1)] == ARG(2)) ||
        (what == FEM_TSS && ARG(1) < 8 && ARG(2) < 32 && s->tss[ARG(1)][ARG(2)] == ARG(3)) ||
        (what == FEM_TEX && ARG(1) < 8 && s->tex[ARG(1)] == ARG(2)) ||
        (what == FEM_XF && ARG(2) && xf_index(ARG(1)) >= 0 && !memcmp(s->xf[xf_index(ARG(1))], ARGP(2), 64));
}

/* which of a call's arguments point at something, and how many bytes of it the method reads: how many there are (2 at most) */
static int fe_pointers(uint32_t what, const Guest* g, uint32_t pa[2], uint32_t pb[2])
{
    int np = 0;
    switch (what)
    {
    case FEM_LIGHT: pa[0] = 2, pb[0] = 104, np = 1; break;
    case FEM_XF:
    case FEM_MULXF: pa[0] = 2, pb[0] = 64, np = 1; break;
    case FEM_MAT: pa[0] = 1, pb[0] = 68, np = 1; break;
    case FEM_VP: pa[0] = 1, pb[0] = 24, np = 1; break;
    case FEM_VSC:
    case FEM_PSC: pa[0] = 2, pb[0] = 16u * (ARG(3) <= NVSC ? ARG(3) : 0), np = 1; break;
    case FEM_CLEAR: pa[0] = 2, pb[0] = ARG(2) ? 16u * ARG(1) : 0, np = 1; break;
    case FEM_UP:
        pa[0] = 3, pb[0] = fe_vertices(ARG(1), ARG(2)) * ARG(4), np = 1;
        if (!(g_fe.st.vs & 1) && (g_fe.st.vs & 0xE) == 4 && ARG(3) && rd32(ARG(3) + 8) == 0x3f7ffffeu)
            g_fe.probe_sky = 1; /* (DrawPrimitiveUP's g_probe_sky: transformed vertices at the sky's depth) */
        break;
    case FEM_IUP:
    {
        /* the vertices as far as the indices reach (the game's NumVertices isn't to be trusted: DrawIndexedPrimitive's) */
        const uint32_t n = fe_vertices(ARG(1), ARG(4)), isz = ARG(6) == FMT_INDEX32 ? 4u : 2u;
        uint32_t most = ARG(2) + ARG(3);
        for (uint32_t i = 0; ARG(5) && i < n; ++i)
        {
            const uint32_t v = isz == 4 ? rd32(ARG(5) + 4 * i) : rd16(ARG(5) + 2 * i);
            most = v + 1 > most ? v + 1 : most;
        }
        pa[0] = 5, pb[0] = n * isz;
        pa[1] = 7, pb[1] = most * ARG(8), np = 2;
        break;
    }
    }
    return np;
}

/* a shader's own constants (D3DVSD_CONST in its declaration), loaded with it as SetVertexShader does */
static void fe_shader_constants(State* s, uint32_t handle)
{
    const Shader* sh = vs_of(handle);
    for (uint32_t i = 0; sh && i < sh->ndecl && sh->decl[i] != 0xFFFFFFFFu; ++i)
    {
        const uint32_t tok = sh->decl[i];
        if (tok >> 29 == 4)
        {
            const uint32_t count = (tok >> 25) & 0xF, reg = tok & 0x7F;
            for (uint32_t k = 0; k < count && reg + k < NVSC && i + 1 + 4 * k + 3 < sh->ndecl; ++k)
                memcpy(s->vsc[reg + k], &sh->decl[i + 1 + 4 * k], 16), raise_top(&g_vsc_top, reg + k + 1);
            i += 4 * count;
        }
        else if (tok >> 29 == 5)
            i += (tok >> 24) & 0x1F;
    }
}

/* the copy of the state after a call, as the method sets the device's (a state block isn't recorded while the thread runs:
 * fe_make) */
static void fe_keep(uint32_t what, const Guest* g)
{
    State* s = &g_fe.st;
    switch (what)
    {
    case FEM_RS:
        if (ARG(1) < 256)
            s->rs[ARG(1)] = ARG(2);
        break;
    case FEM_TSS:
        if (ARG(1) < 8 && ARG(2) < 32)
            s->tss[ARG(1)][ARG(2)] = ARG(3);
        break;
    case FEM_TEX:
        if (ARG(1) < 8)
            fe_bind(&s->tex[ARG(1)], ARG(2));
        break;
    case FEM_STREAM:
        if (ARG(1) < NSTREAMS)
            fe_bind(&s->stream[ARG(1)], ARG(2)), s->stride[ARG(1)] = ARG(3);
        break;
    case FEM_INDICES: fe_bind(&s->ib, ARG(1)), s->base_vertex = ARG(2); break;
    case FEM_LIGHT:
        if (ARG(1) < MAX_LIGHTS)
            memcpy(s->light[ARG(1)].v, ARGP(2), 104), raise_top(&g_light_top, ARG(1) + 1);
        break;
    case FEM_LIGHTEN:
        if (ARG(1) < MAX_LIGHTS)
        {
            if (!s->light[ARG(1)].v[0])
                default_light(&s->light[ARG(1)]);
            s->light[ARG(1)].enabled = ARG(2) != 0;
            raise_top(&g_light_top, ARG(1) + 1);
        }
        break;
    case FEM_VS: s->vs = ARG(1), fe_shader_constants(s, ARG(1)); break;
    case FEM_PS: s->ps = ARG(1); break;
    case FEM_XF:
    {
        const int i = xf_index(ARG(1));
        if (i >= 0)
            memcpy(s->xf[i], ARGP(2), 64), raise_top(&g_xf_top, (uint32_t)i + 1);
        break;
    }
    case FEM_MULXF:
    {
        const int i = xf_index(ARG(1));
        if (i < 0)
            break;
        float a[16], r[16];
        memcpy(a, ARGP(2), 64);
        const float* b = s->xf[i];
        for (int y = 0; y < 4; ++y)
            for (int x = 0; x < 4; ++x)
                r[y * 4 + x] = a[y * 4] * b[x] + a[y * 4 + 1] * b[4 + x] + a[y * 4 + 2] * b[8 + x] + a[y * 4 + 3] * b[12 + x];
        memcpy(s->xf[i], r, 64);
        raise_top(&g_xf_top, (uint32_t)i + 1);
        break;
    }
    case FEM_MAT: memcpy(s->mat, ARGP(1), 68); break;
    case FEM_VP: memcpy(s->vp, ARGP(1), 24); break;
    case FEM_VSC:
        if (ARG(1) < NVSC && ARG(3) <= NVSC - ARG(1))
            memcpy(s->vsc[ARG(1)], ARGP(2), 16u * ARG(3)), raise_top(&g_vsc_top, ARG(1) + ARG(3));
        break;
    case FEM_PSC:
        if (ARG(1) < NPSC && ARG(3) <= NPSC - ARG(1))
            memcpy(s->psc[ARG(1)], ARGP(2), 16u * ARG(3));
        break;
    case FEM_RT:
        if (ARG(1))
        {
            fe_bind(&g_fe.rt, ARG(1));
            const Obj* rt = obj(ARG(1));
            if (rt)
                s->vp[0] = s->vp[1] = 0, s->vp[2] = rt->width, s->vp[3] = rt->height, s->vp[4] = 0, s->vp[5] = f2u(1.0f);
        }
        fe_bind(&g_fe.ds, ARG(2));
        break;
    case FEM_APPLY:
    {
        Block* b = block_of(ARG(1));
        if (b)
            state_copy(s, &b->s, &b->m); /* (its bindings counted here: bind counts on the game's thread) */
        break;
    }
    case FEM_UP:
        fe_bind(&s->stream[0], 0), s->stride[0] = 0;
        break;
    case FEM_IUP: fe_bind(&s->stream[0], 0), s->stride[0] = 0, fe_bind(&s->ib, 0); break;
    }
}

/* a call recorded, and the copy of the state set as the method sets the device's */
static void fe_queue(uint32_t what, Shim fn, Guest* g, uint32_t nargs)
{
    if (fe_same(what, g))
        RET(D3D_OK, nargs);
    uint32_t pa[2] = { 0, 0 }, pb[2] = { 0, 0 };
    const int np = fe_pointers(what, g, pa, pb);
    uint32_t big = (uint32_t)sizeof(FeCall) + 16u;
    for (int i = 0; i < np; ++i)
        big += (pb[i] + 15u) & ~15u;
    if (big > FE_BIG) /* (an UP draw larger than the ring holds at once: made here, the copy of the state taken again after) */
    {
        fe_drain();
        fn(g);
        fe_take_state();
        return;
    }
    fe_record(fn, g, nargs, pa, pb, np);
    fe_keep(what, g);
    RET(D3D_OK, nargs);
}

/* a getter, answered from the copy of the state as the method answers from the device's */
static void fe_get(uint32_t what, Guest* g, uint32_t nargs)
{
    const State* s = &g_fe.st;
    switch (what)
    {
    case FEM_GET_XF:
    {
        const int i = xf_index(ARG(1));
        if (i < 0)
            RET(D3DERR_INVALIDCALL, 3);
        memcpy(ARGP(2), s->xf[i], 64);
        break;
    }
    case FEM_GET_STREAM:
        if (ARG(1) >= NSTREAMS)
            RET(D3DERR_INVALIDCALL, 4);
        if (s->stream[ARG(1)])
            obj_addref(s->stream[ARG(1)]);
        wr32(ARG(2), s->stream[ARG(1)]);
        wr32(ARG(3), s->stride[ARG(1)]);
        break;
    case FEM_GET_TEX:
        if (ARG(1) >= 8)
            RET(D3DERR_INVALIDCALL, 3);
        if (s->tex[ARG(1)])
            obj_addref(s->tex[ARG(1)]);
        wr32(ARG(2), s->tex[ARG(1)]);
        break;
    case FEM_GET_RS:
        if (ARG(1) >= 256)
            RET(D3DERR_INVALIDCALL, 3);
        wr32(ARG(2), s->rs[ARG(1)]);
        break;
    case FEM_GET_TSS:
        if (ARG(1) >= 8 || ARG(2) >= 32)
            RET(D3DERR_INVALIDCALL, 4);
        wr32(ARG(3), s->tss[ARG(1)][ARG(2)]);
        break;
    case FEM_GET_INDICES:
        if (s->ib)
            obj_addref(s->ib);
        wr32(ARG(1), s->ib);
        wr32(ARG(2), s->base_vertex);
        break;
    case FEM_GET_VP: memcpy(ARGP(1), s->vp, 24); break;
    case FEM_GET_RT:
        if (g_fe.rt)
            obj_addref(g_fe.rt);
        wr32(ARG(1), g_fe.rt);
        break;
    case FEM_GET_DS:
        if (!g_fe.ds)
        {
            wr32(ARG(1), 0);
            RET(D3DERR_NOTFOUND, 2);
        }
        obj_addref(g_fe.ds);
        wr32(ARG(1), g_fe.ds);
        break;
    case FEM_GET_MAT: memcpy(ARGP(1), s->mat, 68); break;
    case FEM_GET_VS: wr32(ARG(1), s->vs); break;
    case FEM_GET_PS: wr32(ARG(1), s->ps); break;
    case FEM_GET_LIGHT:
        if (ARG(1) >= MAX_LIGHTS)
            RET(D3DERR_INVALIDCALL, 3);
        memcpy(ARGP(2), s->light[ARG(1)].v, 104);
        break;
    case FEM_GET_LIGHTEN:
        if (ARG(1) >= MAX_LIGHTS)
            RET(D3DERR_INVALIDCALL, 3);
        wr32(ARG(2), s->light[ARG(1)].enabled ? 1u : 0u);
        break;
    }
    RET(D3D_OK, nargs);
}

/* --- on and off, at a present ------------------------------------------------------------------------------------------- */
static int fe_start(void)
{
    if (!g_fe.ring)
        g_fe.ring = (uint8_t*)VirtualAlloc(NULL, FE_RING, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    if (!g_fe.work)
        g_fe.work = CreateEventW(NULL, FALSE, FALSE, NULL), g_fe.room = CreateEventW(NULL, FALSE, FALSE, NULL);
    if (!g_fe.ring || !g_fe.work || !g_fe.room || g_dev.rec || g_fe.gone)
        return 0;
    g_fe.at = 0, g_fe.seen = 0, g_fe.ready = 0, g_fe.done = 0, g_fe.quit = 0, g_fe.asleep = 0, g_fe.waiting = 0, g_fe.untold = 0, g_fe.told_at = 0;
    g_fe.logged_at = 0;
    g_fe.presents = gfx_presents_made(), g_fe.game = GetCurrentThreadId();
    if (!g_gate.made)
        InitializeCriticalSection(&g_gate.other), g_gate.made = 1;
    fe_take_state();
    /* the dynamic buffers' memory as the thread's copy to start from (one written once and drawn for long is drawn from it) */
    for (uint32_t i = 1; i < g_nobjs; ++i)
    {
        Obj* o = OBJ_AT(i);
        if (o->kind != O_VB && o->kind != O_IB)
            continue;
        if (!(o->usage & USAGE_DYNAMIC) || !o->mem || o->handed) /* (handed: its wmem is mem already) */
            continue;
        if (!o->wmem)
            o->wmem = gheap_alloc(o->size ? o->size : 16, 1);
        if (o->wmem)
            memcpy(GUEST_PTR(o->wmem), GUEST_PTR(o->mem), o->size);
    }
    g_fe.thread = CreateThread(NULL, 1024 * 1024, fe_thread, NULL, STACK_SIZE_PARAM_IS_A_RESERVATION, &g_fe.tid);
    if (!g_fe.thread)
        return 0;
    g_fe.on = 1;
    rt_log("[recomp] d3d8: fethread: the game's Direct3D 8 calls are made on a thread of their own ([graphics.effects] fethread)\n");
    return 1;
}

static void fe_stop(void)
{
    if (!g_fe.on)
        return;
    fe_drain();
    InterlockedExchange(&g_fe.quit, 1);
    SetEvent(g_fe.work);
    WaitForSingleObject(g_fe.thread, INFINITE);
    CloseHandle(g_fe.thread), g_fe.thread = NULL;
    g_fe.on = 0, g_fe.tid = 0;
    rt_log("[recomp] d3d8: fethread: off: the game's Direct3D 8 calls are made on its own thread again\n");
}

/* the methods counted most in by, how often a frame each; the counts start again */
static void fe_log_methods(char* out, size_t size, uint32_t* by)
{
    int at = 0;
    out[0] = 0;
    for (int k = 0; k < 6; ++k)
    {
        uint32_t best = 0, bi = 0;
        for (uint32_t i = 0; i < FE_METHODS; ++i)
            if (by[i] > best)
                best = by[i], bi = i;
        if (!best)
            break;
        at += snprintf(out + at, size - (size_t)at, "%s%s %.1f", k ? ", " : "", native_stub_name(bi), (double)best / g_fe.frames);
        by[bi] = 0;
    }
    memset(by, 0, FE_METHODS * sizeof *by);
}

/* ... and of VanaCore's own functions, by the time they took: how often a frame, and the milliseconds a frame */
static void fe_log_own(char* out, size_t size)
{
    int at = 0;
    out[0] = 0;
    for (int k = 0; k < 6; ++k)
    {
        int best = -1;
        for (int i = 0; i < FE_WAITERS; ++i)
            if (g_fe.own[i].n && (best < 0 || g_fe.own[i].ns > g_fe.own[best].ns))
                best = i;
        if (best < 0)
            break;
        at += snprintf(out + at, size - (size_t)at, "%s%s %.2f %.3f ms", k ? ", " : "; VanaCore's: ", g_fe.own[best].by,
            (double)g_fe.own[best].n / g_fe.frames, (double)g_fe.own[best].ns / 1e6 / g_fe.frames);
        g_fe.own[best].n = 0;
    }
    memset(g_fe.own, 0, sizeof g_fe.own);
}

static void fe_log(void)
{
    const uint64_t t = fe_now();
    g_fe.frames++;
    if (!g_fe.log_t)
        g_fe.log_t = t;
    if (t - g_fe.log_t < 10000000000ull)
        return;
    char methods[384], own[512];
    fe_log_methods(methods, sizeof methods, g_fe.sync_by);
    fe_log_own(own, sizeof own);
    rt_log("[recomp] d3d8: fethread: %.2f MB queued a frame (%.2f MB of it %.0f buffers' unlocks); the game's thread waited for it %.1f "
           "times a frame, %.3f ms a frame (%s%s)\n", (double)(g_fe.at - g_fe.logged_at) / 1048576.0 / g_fe.frames,
        (double)g_fe.written / 1048576.0 / g_fe.frames, (double)g_fe.writes / g_fe.frames, (double)g_fe.syncs / g_fe.frames,
        (double)g_fe.sync_ns / 1e6 / g_fe.frames, methods, own);
    if (g_fe.others)
    {
        fe_log_methods(methods, sizeof methods, g_fe.other_by);
        rt_log("[recomp] d3d8: fethread: %.1f calls a frame came on another thread than the game's (%s)\n", (double)g_fe.others / g_fe.frames, methods);
        g_fe.others = 0;
    }
    g_fe.syncs = g_fe.sync_ns = g_fe.written = g_fe.writes = 0, g_fe.frames = 0, g_fe.log_t = t, g_fe.logged_at = g_fe.at;
}

/* a dynamic buffer's unlock: what the game wrote sent to the thread's copy, in turn */
static void fe_unlocked(Obj* b)
{
    if (b->handed || !b->mem || (b->fe_locked && b->fe_ro))
        return; /* (written in the block the thread reads, or only read) */
    const uint32_t off = b->fe_locked ? b->fe_off : 0; /* (not locked here: before the thread was on. All of it then) */
    const uint32_t n = b->fe_locked ? b->fe_size : b->size;
    if (!n)
        return;
    if (n > FE_BIG) /* (more than the ring takes at once: written here, the thread idle) */
    {
        fe_drain();
        fe_write(b, off, GUEST_PTR(b->mem + off), n);
        return;
    }
    FeWrite* w = (FeWrite*)fe_put(FE_WRITE, (uint32_t)sizeof *w + n);
    w->guest = b->guest, w->off = off, w->size = n;
    memcpy(w + 1, GUEST_PTR(b->mem + off), n);
    g_fe.written += n, g_fe.writes++;
    fe_sent();
}

/* At the game's Present, once it's sent: waits until the back end has presented all but the last frames_ahead of the game's frames
 * (0: no limit). Without it the game runs ahead of the screen where the graphics card is the limit, and the input lags */
static void fe_hold(void)
{
    const LONG made = gfx_presents_made();
    if (made - g_fe.presents > 0) /* (VanaCore's own, made on the game's thread: a loading screen) */
        g_fe.presents = made;
    g_fe.presents++;
    const int ahead = gfx_frames_ahead();
    if (ahead > 0 && !gfx_presents_wait(g_fe.presents - ahead, FE_PRESENT_MS))
        g_fe.presents = gfx_presents_made() + ahead; /* (one never came: a lost device. Counted as made) */
}

/* --- the methods that are neither recorded nor answered as they come: 1 made here, 0 to be waited for (d3d8_fe_call) --- */
/* a buffer's lock: a dynamic one's answered here */
static int fe_lock(Guest* g)
{
    Obj* b = obj(ARG(0));
    if (!b || !(b->usage & USAGE_DYNAMIC) || ARG(1) > b->size)
        return 0; /* (a static buffer: the draws queued read the game's memory, here and in the back end) */
    if (!obj_mem_or_log(b, "Lock"))
    {
        wr32(ARG(3), 0);
        FE_RET(E_OUTOFMEMORY, 5);
    }
    const uint32_t flags = ARG(4);
    if ((flags & (LOCK_DISCARD | LOCK_READONLY)) == LOCK_DISCARD)
    {
        /* what the buffer held needn't be kept: a new block for the game, taken up by the thread in turn (with 100 people about
         * 700 a frame, 4.4 MB, that the unlock would copy into the ring and the thread out of it). The block before is the
         * thread's to free once the buffer has been handed one; until then the thread has a copy of its own, and the
         * game's is freed here */
        const uint32_t fresh = gheap_alloc(b->size ? b->size : 16, 0);
        if (!fresh)
            return 0;
        if (!b->handed)
            gheap_free(b->mem);
        b->mem = fresh, b->handed = 1;
        uint32_t* t = (uint32_t*)fe_put(FE_TAKE, 8);
        t[0] = b->guest, t[1] = fresh;
        fe_sent();
    }
    else if (b->handed && !(flags & (LOCK_NOOVERWRITE | LOCK_READONLY)))
        fe_drain(), gfx_kept_flush(); /* (a plain lock may write over what a queued draw reads, or one kept to be joined: the block is
                                       * the thread's too) */
    b->fe_locked = 1, b->fe_ro = (flags & LOCK_READONLY) != 0;
    if (!b->fe_ro)
        water_buffer_mark(b);
    b->fe_off = ARG(1), b->fe_size = ARG(2) && ARG(2) <= b->size - ARG(1) ? ARG(2) : b->size - ARG(1);
    wr32(ARG(3), b->mem + ARG(1));
    FE_RET(D3D_OK, 5);
}

/* CopyRects between two render targets recorded: the occlusion probes' copy */
static int fe_copy_rects(Shim fn, Guest* g)
{
    const Obj* sp = obj(ARG(1));
    const Obj* dp = obj(ARG(4));
    if (!sp || !dp || !(sp->usage & (USAGE_RENDERTARGET | USAGE_DEPTHSTENCIL)) || !(dp->usage & (USAGE_RENDERTARGET | USAGE_DEPTHSTENCIL)))
        return 0; /* (a copy into or out of memory: the game reads or wrote it) */
    const uint32_t n = ARG(2) ? ARG(3) : 1;
    const uint32_t pa[2] = { 2, 5 }, pb[2] = { ARG(2) ? 16u * n : 0, ARG(5) ? 8u * n : 0 };
    fe_record(fn, g, 6, pa, pb, 2);
    FE_RET(D3D_OK, 6);
}

/* a surface's memory answered as lock_rect does: its pitch, and where the rectangle (0 all of it) starts */
static void fe_locked_rect(const Obj* s, uint32_t bits, uint32_t pitch, uint32_t out, uint32_t rect)
{
    if (rect)
    {
        const uint32_t l = rd32(rect), tp = rd32(rect + 4), blk = fmt_block(s->format);
        bits += blk ? (tp / 4) * pitch + (l / 4) * blk : tp * pitch + l * fmt_bytes(s->format);
    }
    wr32(out, pitch);
    wr32(out + 4, bits);
}

/* a surface's lock: an occlusion probe's read answered here */
static int fe_surface_lock(Guest* g)
{
    /* the game's 16x16 occlusion probe (lock_rect): a read-only lock of a 16x16 render target, read as visible - or, the sky's,
     * the newest copy the thread read (FE_PROBE), a frame later than without the thread */
    Obj* s = obj(ARG(0));
    if (!s || !(ARG(3) & LOCK_READONLY) || s->width != 16 || s->height != 16 || !(s->usage & USAGE_RENDERTARGET) ||
        (s->usage & USAGE_DEPTHSTENCIL) || pixels_of(s)->pw)
        return 0;
    const uint32_t pitch = fmt_pitch(s->format, s->width);
    const uint32_t bits = obj_mem_or_log(s, "LockRect");
    if (!bits)
        return 0;
    s->fe_locked = 1;
    if (g_fe.probe_sky)
    {
        if (s->wmem)
            memcpy(GUEST_PTR(bits), GUEST_PTR(s->wmem), (size_t)pitch * s->height);
        *(uint32_t*)fe_put(FE_PROBE, 4) = s->guest;
        fe_sent();
    }
    else
    {
        const uint32_t ticket = sight_take_ticket();
        if (ticket)
        {
            uint32_t* a = (uint32_t*)fe_put(FE_SIGHT, 8);
            a[0] = s->guest, a[1] = ticket;
            fe_sent();
        }
        memset(GUEST_PTR(bits), 0xFF, (size_t)pitch * s->height);
    }
    g_fe.probe_sky = 0;
    fe_locked_rect(s, bits, pitch, ARG(1), ARG(2));
    FE_RET(D3D_OK, 4);
}

/* a texture's lock: a read of one in memory answered here */
static int fe_texture_lock(Guest* g)
{
    /* a read of a texture whose pixels are in memory (no render target): only calls that wait for the thread write there
     * (a lock, UpdateTexture, CopyRects out of or into memory), so nothing queued can change them. An addon that tells the
     * game's textures apart by what is in them reads one or two a frame, and each wait was for the whole queue */
    const Obj* s = sub(ARG(0), 0, ARG(1));
    if (!s || !ARG(2) || !(ARG(4) & LOCK_READONLY) || (s->usage & (USAGE_RENDERTARGET | USAGE_DEPTHSTENCIL)) || !s->mem)
        return 0;
    const uint32_t pitch = fmt_pitch(s->format, s->width);
    const uint32_t bits = s->mem;
    fe_locked_rect(s, bits, pitch, ARG(2), ARG(3));
    FE_RET(D3D_OK, 5);
}

static int fe_texture_unlock(Guest* g)
{
    const Obj* s = sub(ARG(0), 0, ARG(1));
    if (!s || (s->usage & (USAGE_RENDERTARGET | USAGE_DEPTHSTENCIL)))
        return 0;
    FE_RET(D3D_OK, 2); /* (unlock_rect sends back only what the GPU owns) */
}

/* CreateStateBlock */
static int fe_new_block(Guest* g)
{
    /* IDirect3DDevice8_CreateStateBlock's, from the copy of the state (what the device's will be when the thread is here) */
    const uint32_t type = ARG(1);
    if (type < 1 || type > 3 || g_dev.nblocks >= BLOCKS_KEPT)
        return 0;
    Block* b = block_made(&g_fe.st, type); /* (its bindings counted here) */
    if (!b)
        return 0;
    wr32(ARG(2), block_token(b));
    FE_RET(D3D_OK, 3);
}

/* DeleteStateBlock */
static int fe_delete_block(Guest* g)
{
    /* its references let go here (the game's thread counts them); the block itself freed on the thread, after the applies of
     * it already queued - its slot taken again only once that's done (block_token sees it NULL then) */
    const Block* b = block_of(ARG(1));
    if (!b)
        return 0;
    for (int k = 0; k < 8; ++k)
        if (b->s.tex[k])
            obj_release(b->s.tex[k]);
    for (int k = 0; k < NSTREAMS; ++k)
        if (b->s.stream[k])
            obj_release(b->s.stream[k]);
    if (b->s.ib)
        obj_release(b->s.ib);
    const uint32_t a[1] = { ARG(1) };
    d3d8_fe_queue(fe_block_free, a, 1, NULL, 0);
    FE_RET(D3D_OK, 2);
}

/* ShowCursor: answered from the copy, recorded */
static int fe_cursor(Shim fn, Guest* g)
{
    const int was = g_fe.cursor;
    g_fe.cursor = ARG(1) != 0;
    const uint32_t none[1] = { 0 };
    fe_record(fn, g, 2, none, none, 0);
    FE_RET((uint32_t)was, 2);
}

static int fe_surface_unlock(Guest* g)
{
    Obj* s = obj(ARG(0));
    if (!s || !s->fe_locked)
        return 0;
    s->fe_locked = 0;
    FE_RET(D3D_OK, 1); /* (a probe's: read only, nothing to send back) */
}

static int fe_unlock(Guest* g)
{
    Obj* b = obj(ARG(0));
    if (!b || !(b->usage & USAGE_DYNAMIC))
        return 0;
    fe_unlocked(b);
    b->fe_locked = 0;
    FE_RET(D3D_OK, 1);
}

static int fe_present(Shim fn, Guest* g)
{
    const uint32_t none[1] = { 0 };
    fe_record(fn, g, 5, none, none, 0);
    fe_send();
    fe_hold();
    fe_log();
    if (!g_gfx_fethread)
        fe_stop();
    FE_RET(D3D_OK, 5);
}

/* what becomes of the method at a stub's index (FE_METHOD), by its name */
static int fe_kind(uint32_t index)
{
    const char* name = native_stub_name(index);
    if (!name || strncmp(name, "IDirect3D", 9))
        return FEK_PASS;
    for (size_t i = 0; i < sizeof FE_METHOD / sizeof FE_METHOD[0]; ++i)
        if (!strcmp(name, FE_METHOD[i].name))
        {
            g_fe.what[index] = FE_METHOD[i].what, g_fe.nargs[index] = FE_METHOD[i].nargs;
            return FE_METHOD[i].kind;
        }
    /* an object's references are the game's thread's (the device's and IDirect3D8's go by what they hold) */
    const int counts = strstr(name, "::AddRef") || strstr(name, "::Release");
    return counts && !strstr(name, "IDirect3D8::") && !strstr(name, "Device8::") ? FEK_RUN : FEK_SYNC;
}

/* a call made here if it can be: 0 when it's to be waited for */
static int fe_make(uint32_t index, int kind, Shim fn, Guest* g)
{
    if (g_dev.rec && kind != FEK_RUN) /* a state block being recorded: everything made here, in turn (rare: at a zone's load) */
        return 0;
    switch (kind)
    {
    case FEK_RUN: fn(g); return 1;
    case FEK_QUEUE: fe_queue(g_fe.what[index], fn, g, g_fe.nargs[index]); return 1;
    case FEK_GET: fe_get(g_fe.what[index], g, g_fe.nargs[index]); return 1;
    case FEK_PRESENT: return fe_present(fn, g);
    case FEK_LOCK: return fe_lock(g);
    case FEK_UNLOCK: return fe_unlock(g);
    case FEK_COPYRECTS: return fe_copy_rects(fn, g);
    case FEK_SLOCK: return fe_surface_lock(g);
    case FEK_SUNLOCK: return fe_surface_unlock(g);
    case FEK_TLOCK: return fe_texture_lock(g);
    case FEK_TUNLOCK: return fe_texture_unlock(g);
    case FEK_NEWBLOCK: return fe_new_block(g);
    case FEK_DELBLOCK: return fe_delete_block(g);
    case FEK_CURSOR: return fe_cursor(fn, g);
    default: return 0;
    }
}

/* a call on another thread than the game's, in the gate: the first one logged as it comes, and how many of which every 10 s */
static void fe_other(uint32_t index)
{
    g_fe.others++, g_fe.other_by[index]++;
    if (g_fe.other_said)
        return;
    g_fe.other_said = 1;
    rt_log("[recomp] d3d8: fethread: calls come on another thread too (the first %s, thread %lu; the game's is %lu): kept apart\n",
        native_stub_name(index), __readfsdword(0x24), g_fe.game);
}

/* d3d8_fe_call's, in the gate, the thread on */
static void fe_call(uint32_t index, int kind, Shim fn, Guest* g)
{
    const int other = !fe_game();
    if (other)
        fe_other(index);
    if (g_fe.stale) /* VanaCore's own call into the front end was made here since: the copy of the state taken again */
    {
        fe_drain();
        fe_take_state();
        g_fe.stale = 0;
    }
    if (fe_make(index, kind, fn, g))
        return;
    const uint64_t t0 = fe_now();
    fe_drain();
    if (other)
        gfx_thread_rest(); /* (the back end takes calls from the game's thread and this one: not from a third while its own is at work) */
    fn(g); /* (the thread idle: the device's state is the game's) */
    fe_take_state();
    if (!other)
        g_fe.syncs++, g_fe.sync_ns += fe_now() - t0, g_fe.sync_by[index]++;
}

/* native.c's, for each Direct3D 8 call: 1 when it's made here (recorded, answered, or waited for and made), 0 for the caller
 * to make it as without the thread */
int d3d8_fe_call(uint32_t index, Shim fn, Guest* g)
{
    if (index >= FE_METHODS || fe_here())
        return 0; /* (one of VanaCore's own on the thread: made there, as it comes) */
    if (g_fe.kind[index] == FEK_UNKNOWN)
        g_fe.kind[index] = (uint8_t)fe_kind(index);
    const int kind = g_fe.kind[index];
    if (kind == FEK_PASS)
        return 0;
    if (!g_fe.on)
    {
        if (kind != FEK_PRESENT || !g_gfx_fethread)
            return 0;
        fn(g);
        fe_start();
        return 1;
    }
    fe_gate_in();
    const int on = g_fe.on; /* (the game's may have ended the thread while this one waited) */
    if (on)
        fe_call(index, kind, fn, g);
    fe_gate_out();
    return on;
}

/* --- d3d8_fethread.h's -------------------------------------------------------------------------------------------------- */
void d3d8_fe_finish_for(const char* by)
{
    if (!g_fe.on || fe_here() || (fe_game() && fe_ld64(&g_fe.done) == g_fe.at))
        return;
    native_d3d8_lock();
    fe_gate_in();
    const uint64_t t0 = fe_now();
    fe_drain();
    const uint64_t ns = fe_now() - t0;
    g_fe.syncs++, g_fe.sync_ns += ns;
    int i = 0;
    while (i < FE_WAITERS - 1 && g_fe.own[i].by && g_fe.own[i].by != by)
        ++i;
    g_fe.own[i].by = by, g_fe.own[i].n++, g_fe.own[i].ns += ns; /* (the last for all that come after it) */
    fe_gate_out();
    native_d3d8_unlock();
}

void d3d8_fe_sync_for(const char* by)
{
    if (!g_fe.on || fe_here())
        return;
    d3d8_fe_finish_for(by);
    g_fe.stale = 1; /* (the call it's for may change the device's state: the copy taken again at the game's next call) */
}

int d3d8_fe_queue(void (*fn)(const uint32_t* a, const void* blob), const uint32_t* a, uint32_t n, const void* blob, uint32_t bytes)
{
    if (!g_fe.on || fe_here() || n > FE_WORDS || (blob && bytes > FE_BIG))
        return 0;
    native_d3d8_lock();
    fe_gate_in();
    FeFn* f = (FeFn*)fe_put(FE_FN, (uint32_t)sizeof(FeFn) + (blob ? bytes : 0));
    f->fn = fn, f->plain = NULL, f->blob = blob != NULL;
    memset(f->a, 0, sizeof f->a);
    if (n)
        memcpy(f->a, a, 4u * n);
    if (blob && bytes)
        memcpy(f + 1, blob, bytes);
    fe_sent();
    fe_gate_out();
    native_d3d8_unlock();
    return 1;
}

void d3d8_fe_turn(void* fn, const uint32_t* words, uint32_t n)
{
    uint32_t a[FE_WORDS] = { 0 };
    if (n)
        memcpy(a, words, 4u * (n < FE_WORDS ? n : FE_WORDS));
    if (!g_fe.on || fe_here())
    {
        fe_plain((FePlain)fn, a);
        return;
    }
    native_d3d8_lock();
    fe_gate_in();
    FeFn* f = (FeFn*)fe_put(FE_FN, (uint32_t)sizeof(FeFn));
    f->fn = NULL, f->plain = (FePlain)fn, f->blob = 0;
    memcpy(f->a, a, sizeof f->a);
    fe_sent();
    fe_gate_out();
    native_d3d8_unlock();
}

int d3d8_fe_viewport(uint32_t xywh[4])
{
    if (!g_fe.on || g_fe.stale || !fe_game())
        return 0;
    memcpy(xywh, g_fe.st.vp, 4 * sizeof *xywh);
    return 1;
}

int d3d8_fe_here(void) { return fe_here(); }
unsigned long d3d8_game_thread(void) { return g_fe.on ? g_fe.game : GetCurrentThreadId(); }
