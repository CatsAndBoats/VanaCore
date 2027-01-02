/* ride_walls.h: the walls of a tunnel that goes past a ride, for the camera. Here how they're kept and met; which tunnels
 * are about, and where, is ride_walls.c's, told by d3d8_packed.h.
 *
 * Why: a ride's tunnels are effects that move past a train standing still. The game's collision has nothing of them, so the camera
 * went through their walls and showed the tunnel from outside, the land's underside and the sky.
 *
 * A packed model (packed_mesh.h) may bring them, in its own space, after its stream: how many rings there are and how many points each
 * has (two uint32_t), then the rings' points, x y z floats, each ring round the tunnel and back to its first point, one ring after the
 * other along it. A ring and the next, a point and the next, make two triangles; they face out of the tunnel. */
#pragma once

#include <math.h>
#include <stdint.h>
#include <string.h>

#define RIDE_WALL_RINGS 512u
#define RIDE_WALL_ROUND 64u

typedef struct RideWalls
{
    uint32_t rings, round;
    const float* at; /* rings * round * 3 */
} RideWalls;

/* The walls in `size` bytes at `data` (4-aligned); 0 when they are none */
static inline int ride_walls(const void* data, uint32_t size, RideWalls* w)
{
    uint32_t n[2];
    if (!data || size < sizeof n)
        return 0;
    memcpy(n, data, sizeof n);
    if (n[0] < 2u || n[0] > RIDE_WALL_RINGS || n[1] < 3u || n[1] > RIDE_WALL_ROUND || size < sizeof n + n[0] * n[1] * 12u)
        return 0;
    w->rings = n[0], w->round = n[1], w->at = (const float*)data + 2;
    return 1;
}

/* How far along from + t * way the triangle a b c is met, t over 0 and under `most`: its t, or `most`. *out 1 when it's met going out
 * of the tunnel, 0 coming in */
static inline float ride_wall_met(const float from[3], const float way[3], const float* a, const float* b, const float* c, float most, int* out)
{
    const float u[3] = { b[0] - a[0], b[1] - a[1], b[2] - a[2] }, v[3] = { c[0] - a[0], c[1] - a[1], c[2] - a[2] };
    const float o[3] = { from[0] - a[0], from[1] - a[1], from[2] - a[2] };
    const float n[3] = { u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0] };
    const float along = n[0] * way[0] + n[1] * way[1] + n[2] * way[2];
    if (along == 0.0f)
        return most;
    const float t = -(n[0] * o[0] + n[1] * o[1] + n[2] * o[2]) / along;
    if (!(t > 0.0f) || !(t < most))
        return most;
    const float q[3] = { o[1] * way[2] - o[2] * way[1], o[2] * way[0] - o[0] * way[2], o[0] * way[1] - o[1] * way[0] };
    const float s = (v[0] * q[0] + v[1] * q[1] + v[2] * q[2]) / -along, r = (u[0] * q[0] + u[1] * q[1] + u[2] * q[2]) / along;
    if (s < -1e-5f || r < -1e-5f || s + r > 1.00002f) /* (a hair over each edge: no ray goes between two triangles) */
        return most;
    *out = along > 0.0f;
    return t;
}

/* The first of the walls between `from` and `to`, in their own space: its share of the way, under `most`, and *out as
 * ride_wall_met's; `most` with none */
static inline float ride_walls_first(const RideWalls* w, const float from[3], const float to[3], float most, int* out)
{
    const float way[3] = { to[0] - from[0], to[1] - from[1], to[2] - from[2] };
    for (uint32_t r = 0; r + 1 < w->rings; ++r)
        for (uint32_t k = 0; k < w->round; ++k)
        {
            const float *ring = w->at + (size_t)r * w->round * 3u, *next = ring + (size_t)w->round * 3u;
            const uint32_t i = k * 3u, j = (k + 1u) % w->round * 3u;
            most = ride_wall_met(from, way, ring + i, next + i, next + j, most, out);
            most = ride_wall_met(from, way, ring + i, next + j, ring + j, most, out);
        }
    return most;
}

/* A tunnel is drawn: its walls (`size` bytes, which stay till ride_tunnel_gone), and where. W its world matrix, which places it in the
 * camera's space, as the game draws an effect; C the camera's view. Both are a turn and a place */
void ride_tunnel_at(const void* walls, uint32_t size, const float* W, const float* C);
/* ... its walls are about to be freed (NULL: none) */
void ride_tunnel_gone(const void* walls);
/* ... a frame is shown */
void ride_tunnels_present(void);
