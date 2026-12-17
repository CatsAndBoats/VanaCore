/* A Direct3D 8 call from another thread than the game's while [graphics.effects] gfxthread is on: gfx_thread.c includes this,
 * after the ring's helpers and before what waits on the thread. It is no file of its own.
 *
 * FFXI calls Direct3D 8 from a second thread too as it starts (its loader: textures and buffers made, filled and let go of), on
 * a device not made for that. Such a call doesn't go through the ring (the game's thread is its one writer): it's made on the
 * back end itself, as it always was, but now while the thread stands between two of its calls, so the back end is never used on
 * two threads at once. native.c puts gfx_thread_other_in and _out round each such call. The thread stands at its next call's
 * start; where the call lets go of something the queued draws may read (a texture or a buffer destroyed, a buffer's memory
 * written or freed, a shader's tokens: other_drain), it first makes everything queued before the call came, as without the
 * thread it would have been made before it. The game's thread pays a compare a call (native.c); the thread looks at one number
 * between its calls. */
#pragma once

static SRWLOCK g_other_lock = SRWLOCK_INIT; /* one other thread at a time; the game's takes it to turn the thread on */
static volatile LONG g_other_want;          /* the turn of the other thread waiting for the thread to stand, 0 none */
static volatile LONG g_other_at;            /* ... once it has made everything written up to here */
static volatile LONG g_other_stood;         /* the turn the thread stands for */
static LONG g_other_turns;
static volatile DWORD g_other_tid;          /* the thread whose call is made meanwhile (gfx_thread_owner_check) */
static HANDLE g_other_go, g_other_ack;      /* the thread may go on; it stands */
static __declspec(thread) int t_other;      /* this thread's depth in gfx_thread_other_in (a call made from inside one) */
static __declspec(thread) int t_stood;      /* ... and the thread stands for it */
static __declspec(thread) LONG t_other_at;  /* ... and where the ring was written to when its call came */

static int other_start(void)
{
    if (!g_other_go)
        g_other_go = CreateEventW(NULL, FALSE, FALSE, NULL), g_other_ack = CreateEventW(NULL, FALSE, FALSE, NULL);
    return g_other_go && g_other_ack;
}

/* The thread, between two of its calls (r: where the next one starts): it stands while an other thread's call is made, if that
 * one has asked and everything it asked to be made first is */
static void other_stand(uint32_t r)
{
    const LONG turn = g_other_want;
    if (!turn || (int32_t)(r - (uint32_t)g_other_at) < 0)
        return;
    g_done = (LONG)r;
    InterlockedExchange(&g_other_stood, turn);
    SetEvent(g_other_ack);
    while (g_other_want == turn)
        WaitForSingleObject(g_other_go, 1);
}

/* the other thread, with g_other_lock: the thread made to stand once it has made everything written up to at */
static void other_wait(LONG at)
{
    LONG turn = ++g_other_turns;
    if (!turn)
        turn = g_other_turns = 1;
    g_other_at = at;
    InterlockedExchange(&g_other_want, turn); /* (after g_other_at, with a fence: the thread reads them in that order) */
    SetEvent(g_wake);                         /* (asleep or about to be: the event stays set till it waits) */
    SetEvent(g_other_go);                     /* (standing for this thread's last turn: it goes on to this one) */
    while (g_other_stood != turn)
        if (WaitForSingleObject(g_other_ack, 1) == WAIT_TIMEOUT && WaitForSingleObject(g_thread, 0) == WAIT_OBJECT_0)
            break; /* (the thread is gone: the process is closing) */
}

/* an other thread's call is about to let go of something a draw queued before it may read: those made first */
static void other_drain(void)
{
    if (t_stood && !reached(&g_done, (uint32_t)t_other_at))
        other_wait(t_other_at);
}

/* gfx.h: before and after a Direct3D 8 call on another thread than the one that made the device (native.c) */
void gfx_thread_other_in(void)
{
    if (t_thread || t_other++) /* (the thread itself; or a call from inside one: the thread stands already) */
        return;
    AcquireSRWLockExclusive(&g_other_lock);
    if (!g_on || GetCurrentThreadId() == g_fe_tid) /* (the ring's own writer never waits for the thread to stand) */
        return;
    g_other_tid = GetCurrentThreadId();
    t_other_at = g_pw;
    other_wait(g_done); /* (at the next call's start: g_done is never past it) */
    t_stood = 1;
}

void gfx_thread_other_out(void)
{
    if (t_thread || --t_other)
        return;
    if (t_stood)
    {
        t_stood = 0, g_other_tid = 0;
        InterlockedExchange(&g_other_want, 0);
        SetEvent(g_other_go);
    }
    ReleaseSRWLockExclusive(&g_other_lock);
}

/* The game's thread turning the thread on: not while an other thread's call made without it is still being made. A call that
 * doesn't come out (it waits for something the game's thread holds) is waited for 250 ms at most: the thread then goes on as it
 * did before this was here */
static void other_turn_on(void)
{
    int got = t_other != 0; /* (the lock is this thread's already: native.c took it for one of its calls) */
    for (int ms = 0; !got && ms < 250; ++ms)
        if (!(got = TryAcquireSRWLockExclusive(&g_other_lock)))
            Sleep(1);
    g_on = 1;
    if (got && !t_other)
        ReleaseSRWLockExclusive(&g_other_lock);
}
