/* gfx_d3d12_seen.h: an include unit of gfx_d3d12.c (in its scope: g_dev, g_list, g_list_open, list, pending, completed,
 * make_buffer, BATCH_SETTLE). It is no file of its own. gfx.h's gfx_seen_begin and gfx_seen_end: whether what is drawn between
 * them shows at all - a pixel of it passed the depth test - asked of the GPU by an occlusion query and read back once the GPU is
 * past it, a frame or two later.
 *
 * Why: VanaCore's water draws the frame's whole world again, mirrored, for the water to reflect (gfx_scene_mirror), and in a town
 * by the sea the sea is in the frame all the time and behind the buildings most of it: Lower Jeuno's crowd by the auction house
 * (2,550 draws a frame, 2026-12-10) was drawn again for a sea nobody saw, 1.4 ms of the GPU's 33 a frame and about 1 of the CPU's.
 * The water pass asks this of its own draws and leaves the mirror out while they come back unseen (d3d8_water_mirror.h).
 *
 * A query lives on one command list: when the list is sent before gfx_seen_end (submit: a long scene goes to the GPU in pieces)
 * it is ended there, with part of the draws untested, and its answer is taken as seen. */
#pragma once

#define SEEN_Q 4 /* queries in flight (the GPU is never more than FRAMES behind) */

static struct
{
    ID3D12QueryHeap* heap;
    ID3D12Resource* rb;      /* 8 bytes a query, readback memory, kept mapped */
    const uint64_t* cpu;
    uint64_t serial[SEEN_Q]; /* the submission a query's answer is resolved in (0: free) */
    uint8_t split[SEEN_Q];   /* its list was sent before gfx_seen_end: taken as seen */
    int open;                /* the query begun on the open list, + 1 (0 none) */
    int failed;              /* no query heap to be had: nothing asked, everything seen */
    uint32_t none;           /* answers in a row with nothing seen */
    uint64_t asked;          /* the frame (g_serial) last asked in */
} g_seen;

/* the device's end, or its loss */
static void seen_drop(void)
{
    if (g_seen.heap)
        ID3D12QueryHeap_Release(g_seen.heap);
    if (g_seen.rb)
        ID3D12Resource_Release(g_seen.rb);
    memset(&g_seen, 0, sizeof g_seen);
}

/* the answers the GPU is done with, oldest first */
static void seen_collect(void)
{
    const uint64_t done = completed();
    for (;;)
    {
        int at = -1;
        for (int i = 0; i < SEEN_Q; ++i)
            if (g_seen.serial[i] && g_seen.serial[i] <= done && (at < 0 || g_seen.serial[i] < g_seen.serial[at]))
                at = i;
        if (at < 0)
            return;
        g_seen.none = g_seen.split[at] || !g_seen.cpu || g_seen.cpu[at] ? 0 : g_seen.none + 1;
        g_seen.serial[at] = 0, g_seen.split[at] = 0;
    }
}

/* the open query ended on the list it was begun on and its answer copied for the CPU; split: by submit, before gfx_seen_end */
static void seen_close(int split)
{
    if (!g_seen.open)
        return;
    const int q = g_seen.open - 1;
    g_seen.open = 0;
    if (!g_list_open)
        return;
    ID3D12GraphicsCommandList_EndQuery(g_list, g_seen.heap, D3D12_QUERY_TYPE_BINARY_OCCLUSION, (UINT)q);
    ID3D12GraphicsCommandList_ResolveQueryData(g_list, g_seen.heap, D3D12_QUERY_TYPE_BINARY_OCCLUSION, (UINT)q, 1, g_seen.rb, 8ull * q);
    g_seen.serial[q] = pending(), g_seen.split[q] = (uint8_t)split;
}

static void seen_split(void) { seen_close(1); }

void gfx_seen_begin(void)
{
    if (!g_dev || g_seen.open || g_seen.failed)
        return;
    BATCH_SETTLE(); /* the draws kept so far aren't the ones asked about */
    if (g_cmd_draws >= SPLIT_DRAWS / 2)
        submit(0); /* room on the list for what is asked about: a list sent in the middle of it is an answer lost */
    seen_collect();
    if (g_seen.asked + 1 < g_serial)
        g_seen.none = 0; /* not asked the frame before: the count starts over */
    g_seen.asked = g_serial;
    if (!g_seen.heap)
    {
        const D3D12_QUERY_HEAP_DESC qh = { D3D12_QUERY_HEAP_TYPE_OCCLUSION, SEEN_Q, 0 };
        if (FAILED(ID3D12Device_CreateQueryHeap(g_dev, &qh, &IID_ID3D12QueryHeap, (void**)&g_seen.heap)))
            g_seen.heap = NULL;
        g_seen.rb = g_seen.heap ? make_buffer(8 * SEEN_Q, D3D12_HEAP_TYPE_READBACK, D3D12_RESOURCE_STATE_COPY_DEST) : NULL;
        if (!g_seen.rb || FAILED(ID3D12Resource_Map(g_seen.rb, 0, NULL, (void**)&g_seen.cpu)) || !g_seen.cpu)
        {
            seen_drop();
            g_seen.failed = 1;
            return;
        }
    }
    for (int i = 0; i < SEEN_Q; ++i)
        if (!g_seen.serial[i])
        {
            ID3D12GraphicsCommandList_BeginQuery(list(), g_seen.heap, D3D12_QUERY_TYPE_BINARY_OCCLUSION, (UINT)i);
            g_seen.open = i + 1;
            return;
        }
}

uint32_t gfx_seen_end(void)
{
    if (g_seen.open)
    {
        BATCH_SETTLE(); /* the draws kept since are the ones asked about */
        seen_close(0);
    }
    return g_seen.none;
}
