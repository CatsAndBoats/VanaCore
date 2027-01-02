/* The tunnels that go past a ride, and the camera's way checked against their walls (ride_walls.h). The draws come on the front end's
 * thread, the camera asks on the game's: all under one lock. */
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include "d3d8.h"
#include "ride_walls.h"

#define TUNNELS_MOST 16
#define TUNNEL_LASTS 2u /* Presents since it was drawn: past them it's gone */

typedef struct Tunnel
{
    const void* walls; /* NULL: free */
    uint32_t size, frame;
    float turn[9], at[3]; /* a place in the world into the tunnel's own space: p * turn + at */
} Tunnel;

static SRWLOCK g_lock = SRWLOCK_INIT;
static uint32_t g_frame; /* Presents */
static Tunnel g_tunnels[TUNNELS_MOST];

static int tunnel_about(const Tunnel* t) { return t->walls && g_frame - t->frame <= TUNNEL_LASTS; }

void ride_tunnel_at(const void* walls, uint32_t size, const float* W, const float* C)
{
    AcquireSRWLockExclusive(&g_lock);
    Tunnel* t = NULL;
    for (int i = 0; i < TUNNELS_MOST && (!t || t->walls != walls); ++i)
        if (g_tunnels[i].walls == walls || (!t && !tunnel_about(&g_tunnels[i])))
            t = &g_tunnels[i];
    if (t)
    {
        t->walls = walls, t->size = size, t->frame = g_frame;
        for (int k = 0; k < 3; ++k)
        {
            const float* w = W + 4 * k;
            for (int r = 0; r < 3; ++r)
                t->turn[3 * r + k] = C[4 * r] * w[0] + C[4 * r + 1] * w[1] + C[4 * r + 2] * w[2];
            t->at[k] = (C[12] - W[12]) * w[0] + (C[13] - W[13]) * w[1] + (C[14] - W[14]) * w[2];
        }
    }
    ReleaseSRWLockExclusive(&g_lock);
}

void ride_tunnel_gone(const void* walls)
{
    if (!walls)
        return;
    AcquireSRWLockExclusive(&g_lock);
    for (int i = 0; i < TUNNELS_MOST; ++i)
        if (g_tunnels[i].walls == walls)
            g_tunnels[i].walls = NULL;
    ReleaseSRWLockExclusive(&g_lock);
}

void ride_tunnels_present(void)
{
    AcquireSRWLockExclusive(&g_lock);
    ++g_frame;
    ReleaseSRWLockExclusive(&g_lock);
}

/* (d3d8.h) The first of the tunnels' walls on the way. Met coming in, `from` is outside that tunnel, and its walls are none of the
 * camera's */
int d3d8_ride_wall(const float from[3], const float to[3], float* share)
{
    float most = 1.0f;
    int out = 0;
    AcquireSRWLockShared(&g_lock);
    for (int i = 0; i < TUNNELS_MOST; ++i)
    {
        const Tunnel* t = &g_tunnels[i];
        RideWalls w;
        if (!tunnel_about(t) || !ride_walls(t->walls, t->size, &w))
            continue;
        float a[3], b[3];
        for (int k = 0; k < 3; ++k)
        {
            a[k] = from[0] * t->turn[k] + from[1] * t->turn[3 + k] + from[2] * t->turn[6 + k] + t->at[k];
            b[k] = to[0] * t->turn[k] + to[1] * t->turn[3 + k] + to[2] * t->turn[6 + k] + t->at[k];
        }
        most = ride_walls_first(&w, a, b, most, &out);
    }
    ReleaseSRWLockShared(&g_lock);
    *share = most;
    return most < 1.0f && out;
}
