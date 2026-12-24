/* Whose the game's next 16x16 visibility probe is (vanacore_gfx_sight, core/sight.cpp). The game is told that every character and
 * door shows (lock_rect, fe_surface_lock), so it never waits for the GPU, and what doesn't show is left to the depth test; the
 * probe's own answer is read behind it for what the game takes it for besides: what can be targeted. An include unit of d3d8.c. */
#pragma once

/* the game's thread's: the ticket the next probe's lock takes, and whether one took the last */
static uint32_t g_sight_ticket;
static int g_sight_taken;

int d3d8_sight(uint32_t ticket)
{
    const int taken = g_sight_taken;
    g_sight_ticket = ticket, g_sight_taken = 0;
    return taken;
}

static uint32_t sight_take_ticket(void)
{
    const uint32_t ticket = g_sight_ticket;
    if (ticket)
        g_sight_ticket = 0, g_sight_taken = 1;
    return ticket;
}

/* the probe in s read for the ticket (in the draws' turn) */
static void sight_read(const Obj* s, uint32_t ticket)
{
    uint32_t face, level;
    GfxTex* t = s && ticket ? surface_gpu(s, &face, &level) : NULL;
    if (t)
        gfx_sight(t, face, level, ticket);
}
