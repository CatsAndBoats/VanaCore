/* gfx_d3d12_pipe_kept.h: an include unit of gfx_d3d12.c (in its scope: PipeKey, PipeEntry, g_device_gen, g_mout). It is no file
 * of its own. The pipelines looked up last, asked before the map of them all (pipeline_for).
 *
 * Draws in a row mostly share a pipeline, and where they don't they take turns among a few: a character's skin, hair and gear,
 * one after the other, and the same again for the next character. The map hashes the whole key, finds its slot and compares
 * it, and with only the last key remembered that was every such draw: in a crowd the render thread's hottest function, 1.15 ms
 * of a 29 ms frame at Lower Jeuno's home point (2026-12-11). The last PIPE_KEPT keys are compared first, the one found last
 * before the others. Two sets of them: the scene's draws', and the moving things' redraws' (g_mout: kept with each of the
 * scene's - mo_keep - so in one set each would push the other's out). */
#pragma once

#define PIPE_KEPT 8

static struct
{
    PipeKey key[2][PIPE_KEPT];
    PipeEntry* e[2][PIPE_KEPT]; /* NULL: nothing kept there */
    uint8_t last[2], next[2];   /* the one found last, and the oldest: the next to make way */
    uint32_t gen;               /* the device (g_device_gen) the entries are of */
} g_pipe_kept;

/* the entry kept for k, or NULL */
static PipeEntry* pipe_kept_find(const PipeKey* k)
{
    if (g_pipe_kept.gen != g_device_gen) /* the device torn down: the entries went with their map */
        memset(g_pipe_kept.e, 0, sizeof g_pipe_kept.e), g_pipe_kept.gen = g_device_gen;
    const int m = g_mout != 0, at = g_pipe_kept.last[m];
    if (g_pipe_kept.e[m][at] && gfx_bytes_same(k, &g_pipe_kept.key[m][at], sizeof *k))
        return g_pipe_kept.e[m][at];
    for (int i = 0; i < PIPE_KEPT; ++i)
        if (i != at && g_pipe_kept.e[m][i] && gfx_bytes_same(k, &g_pipe_kept.key[m][i], sizeof *k))
        {
            g_pipe_kept.last[m] = (uint8_t)i;
            return g_pipe_kept.e[m][i];
        }
    return NULL;
}

/* k's entry, just found in the map, kept in the oldest one's place */
static void pipe_kept_put(const PipeKey* k, PipeEntry* e)
{
    const int m = g_mout != 0, at = g_pipe_kept.next[m];
    g_pipe_kept.key[m][at] = *k, g_pipe_kept.e[m][at] = e;
    g_pipe_kept.last[m] = (uint8_t)at, g_pipe_kept.next[m] = (uint8_t)((at + 1) % PIPE_KEPT);
}
