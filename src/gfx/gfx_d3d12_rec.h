/* The driver's recording on a thread of its own ([graphics.effects] drawthread; gfx_d3d12.c includes this once, before
 * frame_begin).
 *
 * Why (issue #60): every draw's calls into the command list - its pipeline, its bindings, the draw itself - go into Direct3D
 * 12 and the graphics driver on the game's thread. A hundred people in Al Zahbi: about 2.9 ms of a 19 ms frame there, the GPU
 * idle for more than half of it, waiting for draws.
 *
 * What: while it's on, g_list is not the device's list but a stand-in with the same methods (g_rec.face, g_rec_vtbl). Each
 * writes its call into a ring of bytes, its arrays and structures copied, and returns; one thread reads them in order and makes
 * the same calls on the real list. Nothing else moves: the draws are built, their vertices and uniforms copied to the upload
 * ring and the resources' states tracked on the game's thread, as before, so the list that comes out is the same list.
 *
 * The list is the thread's whole while it's on: its reset, its closing and its sending to the game's queue are written down too
 * (rec_open, rec_send), so the game's thread doesn't stop for it at a submit, and the last of a frame may be recorded while the
 * next one's logic runs. g_fence says when the GPU is past a list as before; one not sent yet is one it isn't past. What then
 * depends on a list having been sent waits for that first (rec_drain): the game's queue's other work (rec_queue), a wait for the
 * GPU (wait_fence), the device's teardown. The present queue's wait for a frame (show_present) needn't: it's another queue, and
 * g_fence lets it go when the list is sent. (Without a present queue of its own this stays off.)
 *
 * What a call reads when it's recorded, not when the GPU runs it, must still be there when the thread makes it. Objects are:
 * they're released past the list's fence (defer). A render target's or depth buffer's view isn't: its slot may be written
 * again, so writing one waits first (rec_drain, in the two macros under rec_drain).
 *
 * Off ([graphics.effects] drawthread=0; it's on by default), g_list is the device's own list and none of this runs. The setting is taken up at a frame's start. Not
 * used while the GPU crash data is on ([logging] gpu): its notes are told from the list's own marks.
 *
 * g_rec_vtbl holds the methods this renderer uses. One it doesn't have is NULL: a new call on g_list needs its own here. */
#pragma once

#define REC_RING (1u << 20) /* bytes; a power of two. A draw is some 200 */
#define REC_TELL 16384u     /* bytes written before the thread is told of them */
#define REC_SPINS 2000      /* looks before a side that has nothing to do sleeps (some tens of microseconds) */

enum
{
    REC_SKIP, /* the ring's end: the next call is at its start */
    REC_HEAPS, REC_ROOTSIG, REC_TABLE, REC_CONSTANTS, REC_CBV, REC_SRV, REC_PSO, REC_TOPOLOGY, REC_INDICES, REC_VIEWPORTS,
    REC_SCISSORS, REC_TARGETS, REC_STENCIL_REF, REC_CLEAR_RT, REC_CLEAR_DS, REC_DRAW, REC_DRAW_INDEXED, REC_BARRIERS,
    REC_COPY_BUFFER, REC_COPY_TEXTURE, REC_COPY_RESOURCE, REC_QUERY_BEGIN, REC_QUERY_END, REC_QUERY_RESOLVE, REC_OPEN, REC_SEND
};

/* a call in the ring: this, then its arguments (8-byte aligned), the whole size bytes */
typedef struct RecHead
{
    uint32_t op, size;
} RecHead;

typedef struct { uint32_t n; ID3D12DescriptorHeap* heap[2]; } RecHeaps;
typedef struct { uint32_t slot; D3D12_GPU_DESCRIPTOR_HANDLE at; } RecTable;
typedef struct { uint32_t slot, n, first, v[1]; } RecConstants; /* v: n of them */
typedef struct { uint64_t va; uint32_t slot; } RecRoot;
typedef struct { D3D12_INDEX_BUFFER_VIEW v; int null; } RecIndices;
typedef struct { uint32_t n; D3D12_VIEWPORT v[1]; } RecViewports;
typedef struct { uint32_t n; D3D12_RECT r[1]; } RecRects;
typedef struct { uint32_t n; BOOL range; int has_ds; D3D12_CPU_DESCRIPTOR_HANDLE ds, rt[1]; } RecTargets;
typedef struct { D3D12_CPU_DESCRIPTOR_HANDLE at; float c[4]; uint32_t n; D3D12_RECT r[1]; } RecClearRt;
typedef struct { D3D12_CPU_DESCRIPTOR_HANDLE at; D3D12_CLEAR_FLAGS flags; float z; uint32_t stencil, n; D3D12_RECT r[1]; } RecClearDs;
typedef struct { uint32_t n, pieces, first, first_piece; int32_t base; } RecDraw;
typedef struct { uint32_t n; D3D12_RESOURCE_BARRIER b[1]; } RecBarriers;
typedef struct { ID3D12Resource *dst, *src; uint64_t dst_at, src_at, size; } RecCopy;
typedef struct { D3D12_TEXTURE_COPY_LOCATION dst, src; uint32_t x, y, z; int has_box; D3D12_BOX box; } RecCopyTex;
typedef struct { ID3D12QueryHeap* heap; D3D12_QUERY_TYPE type; uint32_t at, n; ID3D12Resource* to; uint64_t to_at; } RecQuery;

static struct
{
    ID3D12GraphicsCommandList face; /* what g_list points at while the thread records */
    ID3D12GraphicsCommandList* real; /* the device's list */
    uint8_t* ring;
    HANDLE thread, work, room;
    /* places in the ring, in bytes since the start (they wrap with uint32_t, as the ring's size divides it) */
    uint32_t at, told;         /* the game's thread's: written to here; the thread told of them to here */
    volatile LONG ready, done; /* the same for the other side to see; what the thread has made the calls of */
    volatile LONG asleep;      /* the thread waits for work */
    volatile LONG waiting;     /* the game's thread waits for done to move */
    volatile LONG quit;
    int on;     /* this frame's lists are recorded on the thread */
    int failed; /* the thread couldn't be made, or went: not tried again until the next device */
    int gone;   /* ... it went, what it had left not made: the process is ending */
    uint64_t waited_ns;        /* the game's thread's waits, for the log */
    volatile LONG busy_us;     /* the thread's work, for the log */
    uint32_t frames, lists, said;
} g_rec;

static int rec_before(uint32_t a, uint32_t b) { return (int32_t)(a - b) < 0; }

/* --- the thread ------------------------------------------------------------------------------------------------- */
static void rec_play_state(ID3D12GraphicsCommandList* l, uint32_t op, const void* p)
{
    switch (op)
    {
    case REC_HEAPS: ID3D12GraphicsCommandList_SetDescriptorHeaps(l, ((const RecHeaps*)p)->n, ((const RecHeaps*)p)->heap); break;
    case REC_ROOTSIG: ID3D12GraphicsCommandList_SetGraphicsRootSignature(l, *(ID3D12RootSignature* const*)p); break;
    case REC_TABLE: ID3D12GraphicsCommandList_SetGraphicsRootDescriptorTable(l, ((const RecTable*)p)->slot, ((const RecTable*)p)->at); break;
    case REC_CONSTANTS:
    {
        const RecConstants* c = (const RecConstants*)p;
        ID3D12GraphicsCommandList_SetGraphicsRoot32BitConstants(l, c->slot, c->n, c->v, c->first);
        break;
    }
    case REC_CBV: ID3D12GraphicsCommandList_SetGraphicsRootConstantBufferView(l, ((const RecRoot*)p)->slot, ((const RecRoot*)p)->va); break;
    case REC_SRV: ID3D12GraphicsCommandList_SetGraphicsRootShaderResourceView(l, ((const RecRoot*)p)->slot, ((const RecRoot*)p)->va); break;
    case REC_PSO: ID3D12GraphicsCommandList_SetPipelineState(l, *(ID3D12PipelineState* const*)p); break;
    case REC_TOPOLOGY: ID3D12GraphicsCommandList_IASetPrimitiveTopology(l, *(const D3D12_PRIMITIVE_TOPOLOGY*)p); break;
    case REC_INDICES: ID3D12GraphicsCommandList_IASetIndexBuffer(l, ((const RecIndices*)p)->null ? NULL : &((const RecIndices*)p)->v); break;
    case REC_VIEWPORTS: ID3D12GraphicsCommandList_RSSetViewports(l, ((const RecViewports*)p)->n, ((const RecViewports*)p)->v); break;
    case REC_SCISSORS: ID3D12GraphicsCommandList_RSSetScissorRects(l, ((const RecRects*)p)->n, ((const RecRects*)p)->r); break;
    case REC_STENCIL_REF: ID3D12GraphicsCommandList_OMSetStencilRef(l, *(const uint32_t*)p); break;
    case REC_TARGETS:
    {
        const RecTargets* t = (const RecTargets*)p;
        ID3D12GraphicsCommandList_OMSetRenderTargets(l, t->n, t->n ? t->rt : NULL, t->range, t->has_ds ? &t->ds : NULL);
        break;
    }
    default: break;
    }
}

static void rec_play_work(ID3D12GraphicsCommandList* l, uint32_t op, const void* p)
{
    const RecDraw* d = (const RecDraw*)p;
    const RecCopy* c = (const RecCopy*)p;
    const RecQuery* q = (const RecQuery*)p;
    switch (op)
    {
    case REC_DRAW: ID3D12GraphicsCommandList_DrawInstanced(l, d->n, d->pieces, d->first, d->first_piece); break;
    case REC_DRAW_INDEXED: ID3D12GraphicsCommandList_DrawIndexedInstanced(l, d->n, d->pieces, d->first, d->base, d->first_piece); break;
    case REC_BARRIERS: ID3D12GraphicsCommandList_ResourceBarrier(l, ((const RecBarriers*)p)->n, ((const RecBarriers*)p)->b); break;
    case REC_COPY_BUFFER: ID3D12GraphicsCommandList_CopyBufferRegion(l, c->dst, c->dst_at, c->src, c->src_at, c->size); break;
    case REC_COPY_RESOURCE: ID3D12GraphicsCommandList_CopyResource(l, c->dst, c->src); break;
    case REC_QUERY_BEGIN: ID3D12GraphicsCommandList_BeginQuery(l, q->heap, q->type, q->at); break;
    case REC_QUERY_END: ID3D12GraphicsCommandList_EndQuery(l, q->heap, q->type, q->at); break;
    case REC_QUERY_RESOLVE: ID3D12GraphicsCommandList_ResolveQueryData(l, q->heap, q->type, q->at, q->n, q->to, q->to_at); break;
    case REC_COPY_TEXTURE:
    {
        const RecCopyTex* t = (const RecCopyTex*)p;
        ID3D12GraphicsCommandList_CopyTextureRegion(l, &t->dst, t->x, t->y, t->z, &t->src, t->has_box ? &t->box : NULL);
        break;
    }
    case REC_CLEAR_RT:
    {
        const RecClearRt* r = (const RecClearRt*)p;
        ID3D12GraphicsCommandList_ClearRenderTargetView(l, r->at, r->c, r->n, r->n ? r->r : NULL);
        break;
    }
    case REC_CLEAR_DS:
    {
        const RecClearDs* r = (const RecClearDs*)p;
        ID3D12GraphicsCommandList_ClearDepthStencilView(l, r->at, r->flags, r->z, (UINT8)r->stencil, r->n, r->n ? r->r : NULL);
        break;
    }
    case REC_OPEN: ID3D12GraphicsCommandList_Reset(l, *(ID3D12CommandAllocator* const*)p, NULL); break;
    case REC_SEND:
        ID3D12GraphicsCommandList_Close(l);
        if (!g_lost_said) /* (submit's: nothing sent to a lost device) */
        {
            ID3D12CommandList* cl = (ID3D12CommandList*)l;
            ID3D12CommandQueue_ExecuteCommandLists(g_queue, 1, &cl);
            ID3D12CommandQueue_Signal(g_queue, g_fence, *(const uint64_t*)p);
        }
        break;
    default: break;
    }
}

static DWORD WINAPI rec_thread(LPVOID unused)
{
    (void)unused;
    uint32_t at = (uint32_t)InterlockedCompareExchange(&g_rec.done, 0, 0);
    for (;;)
    {
        uint32_t ready = (uint32_t)InterlockedCompareExchange(&g_rec.ready, 0, 0);
        for (int i = 0; ready == at && i < REC_SPINS; ++i)
            YieldProcessor(), ready = (uint32_t)g_rec.ready;
        if (ready == at)
        {
            if (InterlockedCompareExchange(&g_rec.quit, 0, 0))
                return 0;
            /* asleep said first, then a last look: the other side writes ready first, then looks at asleep */
            InterlockedExchange(&g_rec.asleep, 1);
            if ((uint32_t)InterlockedCompareExchange(&g_rec.ready, 0, 0) == at && !InterlockedCompareExchange(&g_rec.quit, 0, 0))
                WaitForSingleObject(g_rec.work, INFINITE);
            InterlockedExchange(&g_rec.asleep, 0);
            continue;
        }
        (void)InterlockedCompareExchange(&g_rec.ready, 0, 0); /* (what was written before ready is seen from here) */
        const uint64_t t0 = gfx_now_ns();
        while (at != ready)
        {
            const RecHead* h = (const RecHead*)(g_rec.ring + (at & (REC_RING - 1)));
            if (h->op < REC_CLEAR_RT)
                rec_play_state(g_rec.real, h->op, h + 1);
            else
                rec_play_work(g_rec.real, h->op, h + 1);
            at += h->size;
        }
        InterlockedExchange(&g_rec.done, (LONG)at);
        InterlockedExchangeAdd(&g_rec.busy_us, (LONG)((gfx_now_ns() - t0) / 1000));
        if (InterlockedExchange(&g_rec.waiting, 0))
            SetEvent(g_rec.room);
    }
}

/* --- the game's thread's side ------------------------------------------------------------------------------------ */
/* the thread told of what's written so far */
static void rec_tell(void)
{
    if (g_rec.told == g_rec.at)
        return;
    g_rec.told = g_rec.at;
    InterlockedExchange(&g_rec.ready, (LONG)g_rec.at);
    if (InterlockedExchange(&g_rec.asleep, 0))
        SetEvent(g_rec.work);
}

/* until the thread has made the calls up to `to` */
static void rec_wait(uint32_t to)
{
    if (!rec_before((uint32_t)InterlockedCompareExchange(&g_rec.done, 0, 0), to))
        return;
    rec_tell();
    const uint64_t t0 = gfx_now_ns();
    for (int i = 0; i < REC_SPINS && rec_before((uint32_t)g_rec.done, to); ++i)
        YieldProcessor();
    HANDLE h[2] = { g_rec.room, g_rec.thread };
    for (;;)
    {
        InterlockedExchange(&g_rec.waiting, 1);
        if (!rec_before((uint32_t)InterlockedCompareExchange(&g_rec.done, 0, 0), to))
            break;
        if (WaitForMultipleObjects(2, h, FALSE, INFINITE) == WAIT_OBJECT_0 + 1)
        {
            /* the thread is gone (the process is ending, which stops every other one first): what it had left isn't made */
            g_rec.failed = g_rec.gone = 1;
            InterlockedExchange(&g_rec.done, (LONG)g_rec.at);
            break;
        }
    }
    InterlockedExchange(&g_rec.waiting, 0);
    g_rec.waited_ns += gfx_now_ns() - t0;
}

/* every call written so far made, every list submitted sent. 0 when the thread is gone, and what it had left never will be */
static int rec_drain(void)
{
    if (g_rec.thread && !g_rec.gone)
        rec_wait(g_rec.at);
    return !g_rec.gone;
}

/* the queue for something of its own (a fence's signal or wait): the game's takes it after the lists submitted before it */
static ID3D12CommandQueue* rec_queue(ID3D12CommandQueue* q)
{
    if (q == g_queue)
        rec_drain();
    return q;
}

#undef ID3D12CommandQueue_Signal
#undef ID3D12CommandQueue_Wait
#define ID3D12CommandQueue_Signal(q, f, v) rec_signal(rec_queue(q), f, v)
#define ID3D12CommandQueue_Wait(q, f, v) rec_queue_wait(rec_queue(q), f, v)
static HRESULT rec_signal(ID3D12CommandQueue* q, ID3D12Fence* f, uint64_t v) { return q->lpVtbl->Signal(q, f, v); }
static HRESULT rec_queue_wait(ID3D12CommandQueue* q, ID3D12Fence* f, uint64_t v) { return q->lpVtbl->Wait(q, f, v); }

/* a view's slot written: a clear or a set of targets still in the ring may read what was in it (D3D12 reads those views as the
 * call is made) */
static void rec_make_rtv(ID3D12Device* dev, ID3D12Resource* r, const D3D12_RENDER_TARGET_VIEW_DESC* v, D3D12_CPU_DESCRIPTOR_HANDLE at)
{
    rec_drain();
    ID3D12Device_CreateRenderTargetView(dev, r, v, at);
}

static void rec_make_dsv(ID3D12Device* dev, ID3D12Resource* r, const D3D12_DEPTH_STENCIL_VIEW_DESC* v, D3D12_CPU_DESCRIPTOR_HANDLE at)
{
    rec_drain();
    ID3D12Device_CreateDepthStencilView(dev, r, v, at);
}

#undef ID3D12Device_CreateRenderTargetView
#undef ID3D12Device_CreateDepthStencilView
#define ID3D12Device_CreateRenderTargetView(dev, r, v, at) rec_make_rtv(dev, r, v, at)
#define ID3D12Device_CreateDepthStencilView(dev, r, v, at) rec_make_dsv(dev, r, v, at)

/* room for a call with `bytes` of arguments, to be filled before the next: the ring's */
static void* rec_put(uint32_t op, size_t bytes)
{
    const uint32_t size = (uint32_t)(sizeof(RecHead) + bytes + 7) & ~7u;
    if (g_rec.at - g_rec.told >= REC_TELL) /* (the calls before this one, filled by now) */
        rec_tell();
    const uint32_t left = REC_RING - (g_rec.at & (REC_RING - 1)), skip = size > left ? left : 0;
    if (rec_before((uint32_t)g_rec.done + REC_RING, g_rec.at + skip + size))
        rec_wait(g_rec.at + skip + size - REC_RING);
    if (skip)
    {
        *(RecHead*)(g_rec.ring + (g_rec.at & (REC_RING - 1))) = (RecHead){ REC_SKIP, skip };
        g_rec.at += skip;
    }
    RecHead* h = (RecHead*)(g_rec.ring + (g_rec.at & (REC_RING - 1)));
    h->op = op, h->size = size;
    g_rec.at += size;
    return h + 1;
}

#define REC_THIS ID3D12GraphicsCommandList* l
#define REC_CALL static void STDMETHODCALLTYPE

REC_CALL rec_heaps(REC_THIS, UINT n, ID3D12DescriptorHeap* const* heaps)
{
    (void)l;
    RecHeaps* r = (RecHeaps*)rec_put(REC_HEAPS, sizeof *r);
    r->n = n < 2 ? n : 2; /* (Direct3D 12 takes two at most: one of each shader-visible kind) */
    for (uint32_t i = 0; i < r->n; ++i)
        r->heap[i] = heaps[i];
}
REC_CALL rec_rootsig(REC_THIS, ID3D12RootSignature* s) { (void)l; *(ID3D12RootSignature**)rec_put(REC_ROOTSIG, sizeof s) = s; }
REC_CALL rec_table(REC_THIS, UINT slot, D3D12_GPU_DESCRIPTOR_HANDLE at)
{
    (void)l;
    *(RecTable*)rec_put(REC_TABLE, sizeof(RecTable)) = (RecTable){ slot, at };
}
REC_CALL rec_constants(REC_THIS, UINT slot, UINT n, const void* v, UINT first)
{
    (void)l;
    RecConstants* r = (RecConstants*)rec_put(REC_CONSTANTS, offsetof(RecConstants, v) + 4u * n);
    r->slot = slot, r->n = n, r->first = first;
    memcpy(r->v, v, 4u * n);
}
REC_CALL rec_constant(REC_THIS, UINT slot, UINT v, UINT first) { rec_constants(l, slot, 1, &v, first); }
REC_CALL rec_cbv(REC_THIS, UINT slot, D3D12_GPU_VIRTUAL_ADDRESS va) { (void)l; *(RecRoot*)rec_put(REC_CBV, sizeof(RecRoot)) = (RecRoot){ va, slot }; }
REC_CALL rec_srv(REC_THIS, UINT slot, D3D12_GPU_VIRTUAL_ADDRESS va) { (void)l; *(RecRoot*)rec_put(REC_SRV, sizeof(RecRoot)) = (RecRoot){ va, slot }; }
REC_CALL rec_pso(REC_THIS, ID3D12PipelineState* p) { (void)l; *(ID3D12PipelineState**)rec_put(REC_PSO, sizeof p) = p; }
REC_CALL rec_topology(REC_THIS, D3D12_PRIMITIVE_TOPOLOGY t) { (void)l; *(D3D12_PRIMITIVE_TOPOLOGY*)rec_put(REC_TOPOLOGY, sizeof t) = t; }
REC_CALL rec_indices(REC_THIS, const D3D12_INDEX_BUFFER_VIEW* v)
{
    (void)l;
    RecIndices* r = (RecIndices*)rec_put(REC_INDICES, sizeof *r);
    r->null = !v;
    if (v)
        r->v = *v;
}
REC_CALL rec_viewports(REC_THIS, UINT n, const D3D12_VIEWPORT* v)
{
    (void)l;
    RecViewports* r = (RecViewports*)rec_put(REC_VIEWPORTS, offsetof(RecViewports, v) + n * sizeof *v);
    r->n = n;
    memcpy(r->v, v, n * sizeof *v);
}
REC_CALL rec_scissors(REC_THIS, UINT n, const D3D12_RECT* v)
{
    (void)l;
    RecRects* r = (RecRects*)rec_put(REC_SCISSORS, offsetof(RecRects, r) + n * sizeof *v);
    r->n = n;
    memcpy(r->r, v, n * sizeof *v);
}
REC_CALL rec_targets(REC_THIS, UINT n, const D3D12_CPU_DESCRIPTOR_HANDLE* rt, BOOL range, const D3D12_CPU_DESCRIPTOR_HANDLE* ds)
{
    (void)l;
    const uint32_t given = rt ? (range ? (n ? 1u : 0u) : n) : 0; /* (a range is its first handle) */
    RecTargets* r = (RecTargets*)rec_put(REC_TARGETS, offsetof(RecTargets, rt) + given * sizeof *rt);
    r->n = rt ? n : 0, r->range = range, r->has_ds = ds != NULL;
    if (ds)
        r->ds = *ds;
    if (given)
        memcpy(r->rt, rt, given * sizeof *rt);
}
REC_CALL rec_stencil_ref(REC_THIS, UINT v) { (void)l; *(uint32_t*)rec_put(REC_STENCIL_REF, sizeof v) = v; }
REC_CALL rec_clear_rt(REC_THIS, D3D12_CPU_DESCRIPTOR_HANDLE at, const FLOAT c[4], UINT n, const D3D12_RECT* v)
{
    (void)l;
    const uint32_t rects = v ? n : 0;
    RecClearRt* r = (RecClearRt*)rec_put(REC_CLEAR_RT, offsetof(RecClearRt, r) + rects * sizeof *v);
    r->at = at, r->n = rects;
    memcpy(r->c, c, sizeof r->c);
    if (rects)
        memcpy(r->r, v, rects * sizeof *v);
}
REC_CALL rec_clear_ds(REC_THIS, D3D12_CPU_DESCRIPTOR_HANDLE at, D3D12_CLEAR_FLAGS flags, FLOAT z, UINT8 stencil, UINT n, const D3D12_RECT* v)
{
    (void)l;
    const uint32_t rects = v ? n : 0;
    RecClearDs* r = (RecClearDs*)rec_put(REC_CLEAR_DS, offsetof(RecClearDs, r) + rects * sizeof *v);
    r->at = at, r->flags = flags, r->z = z, r->stencil = stencil, r->n = rects;
    if (rects)
        memcpy(r->r, v, rects * sizeof *v);
}
REC_CALL rec_draw(REC_THIS, UINT n, UINT pieces, UINT first, UINT first_piece)
{
    (void)l;
    *(RecDraw*)rec_put(REC_DRAW, sizeof(RecDraw)) = (RecDraw){ n, pieces, first, first_piece, 0 };
}
REC_CALL rec_draw_indexed(REC_THIS, UINT n, UINT pieces, UINT first, INT base, UINT first_piece)
{
    (void)l;
    *(RecDraw*)rec_put(REC_DRAW_INDEXED, sizeof(RecDraw)) = (RecDraw){ n, pieces, first, first_piece, base };
}
REC_CALL rec_barriers(REC_THIS, UINT n, const D3D12_RESOURCE_BARRIER* b)
{
    (void)l;
    RecBarriers* r = (RecBarriers*)rec_put(REC_BARRIERS, offsetof(RecBarriers, b) + n * sizeof *b);
    r->n = n;
    memcpy(r->b, b, n * sizeof *b);
}
REC_CALL rec_copy_buffer(REC_THIS, ID3D12Resource* dst, UINT64 dst_at, ID3D12Resource* src, UINT64 src_at, UINT64 size)
{
    (void)l;
    *(RecCopy*)rec_put(REC_COPY_BUFFER, sizeof(RecCopy)) = (RecCopy){ dst, src, dst_at, src_at, size };
}
REC_CALL rec_copy_resource(REC_THIS, ID3D12Resource* dst, ID3D12Resource* src)
{
    (void)l;
    *(RecCopy*)rec_put(REC_COPY_RESOURCE, sizeof(RecCopy)) = (RecCopy){ dst, src, 0, 0, 0 };
}
REC_CALL rec_copy_texture(REC_THIS, const D3D12_TEXTURE_COPY_LOCATION* dst, UINT x, UINT y, UINT z, const D3D12_TEXTURE_COPY_LOCATION* src,
                          const D3D12_BOX* box)
{
    (void)l;
    RecCopyTex* r = (RecCopyTex*)rec_put(REC_COPY_TEXTURE, sizeof *r);
    r->dst = *dst, r->src = *src, r->x = x, r->y = y, r->z = z, r->has_box = box != NULL;
    if (box)
        r->box = *box;
}
REC_CALL rec_query_begin(REC_THIS, ID3D12QueryHeap* h, D3D12_QUERY_TYPE type, UINT at)
{
    (void)l;
    *(RecQuery*)rec_put(REC_QUERY_BEGIN, sizeof(RecQuery)) = (RecQuery){ h, type, at, 0, NULL, 0 };
}
REC_CALL rec_query_end(REC_THIS, ID3D12QueryHeap* h, D3D12_QUERY_TYPE type, UINT at)
{
    (void)l;
    *(RecQuery*)rec_put(REC_QUERY_END, sizeof(RecQuery)) = (RecQuery){ h, type, at, 0, NULL, 0 };
}
REC_CALL rec_query_resolve(REC_THIS, ID3D12QueryHeap* h, D3D12_QUERY_TYPE type, UINT at, UINT n, ID3D12Resource* to, UINT64 to_at)
{
    (void)l;
    *(RecQuery*)rec_put(REC_QUERY_RESOLVE, sizeof(RecQuery)) = (RecQuery){ h, type, at, n, to, to_at };
}

static ID3D12GraphicsCommandListVtbl g_rec_vtbl = {
    .SetDescriptorHeaps = rec_heaps,
    .SetGraphicsRootSignature = rec_rootsig,
    .SetGraphicsRootDescriptorTable = rec_table,
    .SetGraphicsRoot32BitConstants = rec_constants,
    .SetGraphicsRoot32BitConstant = rec_constant,
    .SetGraphicsRootConstantBufferView = rec_cbv,
    .SetGraphicsRootShaderResourceView = rec_srv,
    .SetPipelineState = rec_pso,
    .IASetPrimitiveTopology = rec_topology,
    .IASetIndexBuffer = rec_indices,
    .RSSetViewports = rec_viewports,
    .RSSetScissorRects = rec_scissors,
    .OMSetRenderTargets = rec_targets,
    .OMSetStencilRef = rec_stencil_ref,
    .ClearRenderTargetView = rec_clear_rt,
    .ClearDepthStencilView = rec_clear_ds,
    .DrawInstanced = rec_draw,
    .DrawIndexedInstanced = rec_draw_indexed,
    .ResourceBarrier = rec_barriers,
    .CopyBufferRegion = rec_copy_buffer,
    .CopyTextureRegion = rec_copy_texture,
    .CopyResource = rec_copy_resource,
    .BeginQuery = rec_query_begin,
    .EndQuery = rec_query_end,
    .ResolveQueryData = rec_query_resolve,
};

/* the thread stopped and everything of its let go (the device's teardown, its list closed) */
static void rec_stop(void)
{
    g_rec.on = 0, g_rec.failed = g_rec.gone = 0, g_rec.real = NULL;
    if (g_rec.thread)
    {
        InterlockedExchange(&g_rec.quit, 1);
        SetEvent(g_rec.work);
        if (WaitForSingleObject(g_rec.thread, 5000) != WAIT_OBJECT_0)
        {
            g_rec.failed = g_rec.gone = 1; /* (stuck in the driver: left as it is, its ring with it) */
            return;
        }
        CloseHandle(g_rec.thread), g_rec.thread = NULL;
    }
    if (g_rec.work)
        CloseHandle(g_rec.work), g_rec.work = NULL;
    if (g_rec.room)
        CloseHandle(g_rec.room), g_rec.room = NULL;
    free(g_rec.ring), g_rec.ring = NULL;
    g_rec.at = g_rec.told = 0, g_rec.ready = g_rec.done = 0;
    g_rec.asleep = g_rec.waiting = g_rec.quit = 0;
}

static int rec_start(void)
{
    if (g_rec.thread || g_rec.failed)
        return !g_rec.failed;
    g_rec.ring = (uint8_t*)malloc(REC_RING);
    g_rec.work = CreateEventA(NULL, FALSE, FALSE, NULL);
    g_rec.room = CreateEventA(NULL, FALSE, FALSE, NULL);
    if (g_rec.ring && g_rec.work && g_rec.room)
        g_rec.thread = CreateThread(NULL, 512 * 1024, rec_thread, NULL, STACK_SIZE_PARAM_IS_A_RESERVATION, NULL);
    if (!g_rec.thread)
    {
        rec_stop();
        g_rec.failed = 1;
        rt_log("[recomp] gfx: drawthread: its thread couldn't be made: the game's does the work, as without it\n");
        return 0;
    }
    g_rec.face.lpVtbl = &g_rec_vtbl;
    rt_log("[recomp] gfx: drawthread: the driver's recording is on a thread of its own ([graphics.effects] drawthread)\n");
    return 1;
}

/* A frame's start, with no list open: whether its lists are recorded on the thread; and now and then how long the game's thread
 * waited for it (five lines a session at most) */
static void rec_frame(void)
{
    if (g_rec.on && ++g_rec.frames >= 3600)
    {
        if (g_rec.said < 5)
        {
            ++g_rec.said;
            rt_log("[recomp] gfx: drawthread: %u command lists a frame, the game's thread waiting %.2f ms a frame for them, %.2f ms of work "
                   "a frame on its own\n",
                g_rec.lists / g_rec.frames, (double)g_rec.waited_ns / 1e6 / g_rec.frames,
                (double)(uint32_t)g_rec.busy_us / 1e3 / g_rec.frames);
        }
        g_rec.frames = g_rec.lists = 0, g_rec.waited_ns = 0;
        InterlockedExchange(&g_rec.busy_us, 0);
    }
    const int on = g_gfx_drawthread && !g_dred && g_pqueue && g_pqueue != g_queue && rec_start();
    if (g_rec.on && !on) /* the list is the game's thread's again */
        rec_drain();
    g_rec.on = on;
}

/* list(): this frame's list opened with its allocator, on whichever thread records it; g_list is what to record to */
static void rec_open(ID3D12CommandAllocator* alloc)
{
    if (!g_rec.on)
    {
        ID3D12GraphicsCommandList_Reset(g_list, alloc, NULL);
        return;
    }
    g_rec.real = g_list, g_list = &g_rec.face;
    g_rec.lists++;
    *(ID3D12CommandAllocator**)rec_put(REC_OPEN, sizeof alloc) = alloc;
}

/* submit(): the open list closed and sent, g_fence to reach `fence` after it; 0 when it's the game's thread's to do */
static int rec_send(uint64_t fence)
{
    if (g_list != &g_rec.face)
        return 0;
    *(uint64_t*)rec_put(REC_SEND, sizeof fence) = fence;
    rec_tell(); /* at once: what waits for the GPU waits for this */
    g_list = g_rec.real;
    return 1;
}
